import os
import sys
import xml.etree.ElementTree as ET
from fractions import Fraction

TICKS_PER_QUARTER = 48
MAX_IOI = 65535

DURATIONS = {
    "long": Fraction(16),
    "breve": Fraction(8),
    "whole": Fraction(4),
    "half": Fraction(2),
    "quarter": Fraction(1),
    "eighth": Fraction(1, 2),
    "16th": Fraction(1, 4),
    "32nd": Fraction(1, 8),
    "64th": Fraction(1, 16),
    "128th": Fraction(1, 32),
}

GRACE_TAGS = {
    "acciaccatura", "appoggiatura", "grace4", "grace8", "grace16", "grace32",
    "grace8after", "grace16after", "grace32after",
}


def element_duration(el):
    kind = el.findtext("durationType")
    if kind == "measure":
        text = el.findtext("duration")
        if not text:
            return None
        num, den = text.split("/")
        return Fraction(int(num), int(den)) * 4
    base = DURATIONS.get(kind)
    if base is None:
        return None
    dots = int(el.findtext("dots") or 0)
    total = base
    add = base
    for _ in range(dots):
        add = add / 2
        total += add
    return total


def is_grace(chord):
    return any(chord.find(tag) is not None for tag in GRACE_TAGS)


def is_tie_continuation(note):
    for spanner in note.findall("Spanner"):
        if spanner.get("type") == "Tie" and spanner.find("prev") is not None:
            return True
    return False


def program_major(root):
    text = root.findtext("programVersion") or "0"
    try:
        return int(text.split(".")[0])
    except ValueError:
        return 0


def melody_from_score(path):
    root = ET.parse(path).getroot()
    if program_major(root) != 3:
        return None
    score = root.find("Score")
    if score is None:
        return None
    staff = None
    for candidate in score.findall("Staff"):
        if candidate.get("id") == "1":
            staff = candidate
            break
    if staff is None or staff.find(".//Lyrics") is None:
        return None

    notes = []
    position = Fraction(0)
    for measure in staff.findall("Measure"):
        voice = measure.find("voice")
        if voice is None:
            return None
        ratio = [Fraction(1)]
        for el in voice:
            if el.tag == "Tuplet":
                normal = int(el.findtext("normalNotes") or 1)
                actual = int(el.findtext("actualNotes") or 1)
                ratio.append(ratio[-1] * Fraction(normal, actual))
            elif el.tag == "endTuplet":
                if len(ratio) > 1:
                    ratio.pop()
            elif el.tag == "Rest":
                dur = element_duration(el)
                if dur is None:
                    return None
                position += dur * (ratio[-1] if el.findtext("durationType") != "measure" else 1)
            elif el.tag == "Chord":
                if is_grace(el):
                    continue
                dur = element_duration(el)
                if dur is None:
                    return None
                pitches = []
                continuation = False
                for note in el.findall("Note"):
                    pitch = note.findtext("pitch")
                    if pitch is None:
                        continue
                    if is_tie_continuation(note):
                        continuation = True
                    pitches.append(int(pitch))
                if pitches and not continuation:
                    notes.append((max(pitches), position))
                position += dur * ratio[-1]
    if len(notes) < 16:
        return None

    events = []
    previous = None
    for pitch, onset in notes:
        if previous is None:
            ioi = 0
        else:
            ioi = int(round((onset - previous) * TICKS_PER_QUARTER))
            if ioi <= 0:
                continue
            ioi = min(ioi, MAX_IOI)
        if not 0 < pitch < 128:
            continue
        events.append((pitch, ioi))
        previous = onset
    return events if len(events) >= 16 else None


def main():
    if len(sys.argv) != 4:
        print("usage: make_corpus.py <Lieder/scores> <output header> <output works list>")
        return 2
    scores_dir, header_path, works_path = sys.argv[1:]
    files = []
    for folder, _, names in os.walk(scores_dir):
        for name in names:
            if name.endswith(".mscx"):
                files.append(os.path.join(folder, name))
    files.sort()

    data = []
    works = []
    note_count = 0
    for path in files:
        try:
            events = melody_from_score(path)
        except ET.ParseError:
            events = None
        if not events:
            continue
        data += [len(events) >> 8, len(events) & 0xFF]
        for pitch, ioi in events:
            data += [pitch, ioi >> 8, ioi & 0xFF]
        note_count += len(events)
        works.append(os.path.relpath(path, scores_dir).replace(os.sep, "/"))
    data += [0, 0]

    with open(header_path, "w", encoding="utf-8", newline="\n") as out:
        out.write("#pragma once\n\n#include <cstddef>\n\nnamespace PlotTwist::Corpus\n{\n")
        out.write("    inline constexpr int ticksPerQuarter = %d;\n" % TICKS_PER_QUARTER)
        out.write("    inline constexpr int numMelodies = %d;\n" % len(works))
        out.write("    inline constexpr int numNotes = %d;\n" % note_count)
        out.write("    inline constexpr unsigned char data[] = {\n")
        for start in range(0, len(data), 32):
            out.write("        " + ",".join(str(v) for v in data[start:start + 32]) + ",\n")
        out.write("    };\n}\n")

    with open(works_path, "w", encoding="utf-8", newline="\n") as out:
        out.write("\n".join(works) + "\n")

    print("%d melodies, %d notes, %d bytes" % (len(works), note_count, len(data)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
