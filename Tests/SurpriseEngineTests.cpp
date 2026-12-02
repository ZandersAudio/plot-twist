#include "KeyFinder.h"
#include "LongTermModel.h"
#include "MelodyTracker.h"
#include "ParameterSpecs.h"
#include "PpmModel.h"
#include "SurpriseEngine.h"
#include "SurpriseShaper.h"
#include "Viewpoints.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace
{
int failures = 0;

void check (bool condition, const std::string& message)
{
    std::printf ("  [%s] %s\n", condition ? "PASS" : "FAIL", message.c_str());
    if (! condition)
        ++failures;
}

bool approx (float a, float b, float tolerance) { return std::abs (a - b) <= tolerance; }

std::string num (float v)
{
    char text[32];
    std::snprintf (text, sizeof (text), "%.3f", (double) v);
    return text;
}

template <int A>
float sum (const PlotTwist::Distribution<A>& d)
{
    float total = 0.0f;
    for (auto v : d.p)
        total += v;
    return total;
}

constexpr std::array<int, 8> phrase { 60, 64, 67, 64, 60, 62, 59, 60 };

float playPhrase (PlotTwist::SurpriseEngine& e, double& t, float* maxOut = nullptr)
{
    float total = 0.0f;
    float peak = 0.0f;
    for (int p : phrase)
    {
        const auto r = e.predict (p, t);
        e.commit (p, t);
        total += r.surprise;
        peak = std::max (peak, r.surprise);
        t += 0.25;
    }
    if (maxOut != nullptr)
        *maxOut = peak;
    return total / (float) phrase.size();
}

void testViewpoints()
{
    std::printf ("viewpoints\n");
    using namespace PlotTwist::Viewpoint;
    check (interval (60, 60) == maxInterval, "unison is the centre interval symbol");
    check (interval (60, 67) == maxInterval + 7, "a fifth up is +7");
    check (interval (60, 100) == intervalSymbols - 1, "a leap past two octaves is clamped");
    check (interval (60, 20) == 0, "a fall past two octaves is clamped");
    check (degree (62, 2) == 0 && degree (61, 2) == 11 && degree (74, 2) == 0, "scale degree wraps relative to the tonic");
    check (ioiRatio (0.5, 0.5) == maxIoiBin, "equal onsets give ratio 1");
    check (ioiRatio (1.0, 0.5) == maxIoiBin + ioiSteps, "twice as long is one octave of ratio");
    check (ioiRatio (0.25, 0.5) == maxIoiBin - ioiSteps, "half as long is minus one octave of ratio");
    check (ioiRatio (100.0, 0.01) == ioiSymbols - 1, "huge ratios are clamped");
    check (ioiRatio (0.0, 0.5) == maxIoiBin, "a zero onset falls back to ratio 1");

    PlotTwist::NoteHistory h;
    for (int i = 0; i < 12; ++i)
        h.push (60 + i, 0.5 * i);
    check (h.count == PlotTwist::NoteHistory::capacity, "history keeps its capacity");
    std::array<int, 8> ctx {};
    check (h.intervalContext (ctx.data()) == PlotTwist::NoteHistory::capacity - 1 && ctx[0] == maxInterval + 1,
           "interval context is most recent first");
    check (h.ioiContext (ctx.data()) == PlotTwist::NoteHistory::capacity - 2 && ctx[0] == maxIoiBin,
           "steady onsets give ratio-1 context");
    h.clear();
    const auto first = PlotTwist::NoteSymbols::make (h, 0, 64, 0.0);
    check (! first.hasInterval && ! first.hasIoi && first.degree == 4, "the first note has only a scale degree");
}

void testPpm()
{
    std::printf ("ppm model\n");
    PlotTwist::AdaptiveModel<5> m (3, 6);
    PlotTwist::Distribution<5> d;
    const int ctx[] { 1, 2, 3 };
    m.predict (ctx, 3, d);
    check (approx (d.p[0], 0.2f, 1.0e-6f) && approx (sum (d), 1.0f, 1.0e-5f), "an empty model predicts uniformly");
    for (int i = 0; i < 10; ++i)
        m.update (ctx, 3, 4);
    m.predict (ctx, 3, d);
    check (d.p[4] > 0.9f, "a symbol seen in a context becomes likely (" + num (d.p[4]) + ")");
    check (approx (sum (d), 1.0f, 1.0e-4f), "predictions still sum to one");
    check (d.p[0] > 0.0f, "unseen symbols keep some probability");

    const int other[] { 0, 0, 0 };
    m.predict (other, 3, d);
    check (d.p[4] > 0.5f, "lower orders generalise to a new context");

    m.setHalfLife (4.0);
    const float before = m.countFor (ctx, 3, 4);
    for (int i = 0; i < 4; ++i)
        m.update (other, 3, 1);
    check (approx (m.countFor (ctx, 3, 4), before * 0.5f, 0.05f * before), "counts halve after the half-life");

    m.clear();
    m.predict (ctx, 3, d);
    check (approx (d.p[4], 0.2f, 1.0e-6f), "clear forgets everything");

    PlotTwist::AdaptiveModel<3> tiny (2, 2);
    for (int a = 0; a < 3; ++a)
        for (int b = 0; b < 3; ++b)
        {
            const int c[] { a, b };
            tiny.update (c, 2, (a + b) % 3);
        }
    PlotTwist::Distribution<3> t3;
    const int c0[] { 2, 2 };
    tiny.predict (c0, 2, t3);
    check (approx (sum (t3), 1.0f, 1.0e-4f), "a full table still predicts a distribution");

    PlotTwist::FrozenModel<5>::Builder builder (2);
    for (int i = 0; i < 6; ++i)
        builder.add (ctx, 3, 2);
    builder.add (ctx, 3, 3);
    builder.add (ctx, 3, 9);
    const auto frozen = builder.build();
    check (frozen.numContexts() == 3, "frozen model keeps one entry per context order");
    frozen.predict (ctx, 3, d);
    check (d.p[2] > d.p[3] && d.p[3] > d.p[0], "frozen model ranks by count");
    check (approx (sum (d), 1.0f, 1.0e-4f), "frozen predictions sum to one");
    check (frozen.getMaxOrder() == 2 && m.getMaxOrder() == 3, "orders are kept");
}

void testKeyFinder()
{
    std::printf ("key finder\n");
    PlotTwist::KeyFinder k;
    check (k.estimate().tonic == 0 && k.confidence() == 0.0f, "no notes: C with no confidence");
    for (int rep = 0; rep < 3; ++rep)
        for (int p : { 60, 62, 64, 65, 67, 69, 71, 72, 67, 64, 60 })
            k.add (p);
    const auto c = k.estimate();
    check (c.tonic == 0 && ! c.minor, "a C major scale and arpeggio is C major");
    check (k.confidence() > 0.5f, "and confidently so (" + num (k.confidence()) + ")");

    std::array<float, 12> aMinor {};
    for (int p : { 9, 9, 9, 0, 4, 4, 11, 2, 5, 9, 4, 8 })
        aMinor[(size_t) p] += 1.0f;
    const auto a = PlotTwist::KeyFinder::estimate (aMinor);
    check (a.tonic == 9 && a.minor, "an A minor melody with G# is A minor");

    k.reset();
    check (k.notesSeen() == 0, "reset forgets the notes");
    k.setHalfLife (1.0f);
    k.add (60);
    k.add (61);
    check (approx (k.getHistogram()[0], 0.5f, 1.0e-4f), "the histogram decays by its half-life");
}

void testCorpus()
{
    std::printf ("corpus\n");
    int melodies = 0;
    int notes = 0;
    int lowest = 128;
    int highest = 0;
    PlotTwist::forEachCorpusMelody ([&] (const std::vector<PlotTwist::CorpusNote>& m)
    {
        ++melodies;
        notes += (int) m.size();
        for (const auto& n : m)
        {
            lowest = std::min (lowest, n.pitch);
            highest = std::max (highest, n.pitch);
        }
    });
    check (melodies == PlotTwist::Corpus::numMelodies, "every bundled melody decodes (" + std::to_string (melodies) + ")");
    check (notes == PlotTwist::Corpus::numNotes, "every bundled note decodes (" + std::to_string (notes) + ")");
    check (lowest > 20 && highest < 110, "pitches are in a singing range");
    const auto& ltm = PlotTwist::LongTermModel::shared();
    check (ltm.melodies() == melodies, "the long-term model is trained on all of them");
    check (ltm.intervals().numContexts() > 1000 && ltm.degrees().numContexts() > 1000 && ltm.iois().numContexts() > 100,
           "the long-term model has learned contexts");

    std::vector<PlotTwist::CorpusNote> cMajor;
    for (int p : { 60, 62, 64, 65, 67, 65, 64, 62, 60 })
        cMajor.push_back ({ p, 48 });
    check (PlotTwist::melodyKey (cMajor).tonic == 0, "a corpus melody's key comes from its notes");
}

void testRepeatedPatternIsUnsurprising()
{
    std::printf ("repeated pattern scores low\n");
    PlotTwist::SurpriseEngine e;
    double t = 0.0;
    const float first = playPhrase (e, t);
    float lastPeak = 0.0f;
    float last = 0.0f;
    for (int rep = 0; rep < 7; ++rep)
        last = playPhrase (e, t, &lastPeak);
    check (first > 0.15f, "the first time through is surprising (" + num (first) + ")");
    check (last < 0.05f, "after a few repeats the mean surprise is low (" + num (last) + ")");
    check (lastPeak < 0.1f, "and no note in the repeat stands out (" + num (lastPeak) + ")");
    check (e.notesHeard() == 64, "every note was learned");
}

void testOutOfKeyLeapIsSurprising()
{
    std::printf ("out-of-key leap scores high\n");
    PlotTwist::SurpriseEngine e;
    double t = 0.0;
    for (int rep = 0; rep < 6; ++rep)
        playPhrase (e, t);
    const auto key = e.currentKey();
    check (key.tonic == 0 && ! key.minor, "the pattern is heard in C major");
    e.commit (60, t);
    t += 0.25;
    e.commit (64, t);
    t += 0.25;
    const auto expected = e.predict (67, t);
    const auto leap = e.predict (78, t);
    const auto step = e.predict (69, t);
    check (leap.surprise > 0.9f, "a leap to F#5 out of the key scores high (" + num (leap.surprise) + ")");
    check (expected.surprise < 0.1f, "the expected note scores low (" + num (expected.surprise) + ")");
    check (step.surprise > expected.surprise && step.surprise < leap.surprise,
           "an in-key step away from the pattern lands in between (" + num (step.surprise) + ")");
}

void testBlend()
{
    std::printf ("short-term / long-term blend\n");
    auto lastRepeat = [] (float blend)
    {
        PlotTwist::SurpriseEngine e;
        e.setBlend (blend);
        double t = 0.0;
        float last = 0.0f;
        for (int rep = 0; rep < 6; ++rep)
            last = playPhrase (e, t);
        return last;
    };
    const float shortOnly = lastRepeat (0.0f);
    const float longOnly = lastRepeat (1.0f);
    check (shortOnly < 0.05f, "short-term only learns the loop (" + num (shortOnly) + ")");
    check (longOnly > 0.1f, "long-term only never learns this session's loop (" + num (longOnly) + ")");

    PlotTwist::SurpriseEngine fresh;
    fresh.setBlend (1.0f);
    const auto cadence = fresh.predict (60, 0.0);
    check (cadence.surprise < 1.0f && cadence.surprise > 0.0f, "the corpus alone gives a graded first note");
    fresh.setBlend (2.0f);
    check (fresh.getBlend() == 1.0f, "blend is clamped");
}

void testMemoryAndReset()
{
    std::printf ("memory and reset\n");
    PlotTwist::SurpriseEngine e;
    e.setBlend (0.0f);
    e.setMemory (8.0f);
    double t = 0.0;
    for (int rep = 0; rep < 4; ++rep)
        playPhrase (e, t);
    for (int i = 0; i < 120; ++i)
    {
        e.commit (72 + (i % 3) * 5, t);
        t += 0.25;
    }
    const float forgotten = playPhrase (e, t);

    PlotTwist::SurpriseEngine keep;
    keep.setBlend (0.0f);
    keep.setMemory (1024.0f);
    double u = 0.0;
    for (int rep = 0; rep < 4; ++rep)
        playPhrase (keep, u);
    for (int i = 0; i < 120; ++i)
    {
        keep.commit (72 + (i % 3) * 5, u);
        u += 0.25;
    }
    const float remembered = playPhrase (keep, u);
    check (forgotten > remembered, "short memory forgets a pattern faster (" + num (forgotten) + " vs " + num (remembered) + ")");

    keep.reset();
    check (keep.notesHeard() == 0, "reset clears the notes heard");
    double v = 100.0;
    check (playPhrase (keep, v) > remembered, "after reset the pattern is surprising again");
}

void testPhraseGap()
{
    std::printf ("phrase gaps\n");
    PlotTwist::SurpriseEngine e;
    double t = 0.0;
    for (int rep = 0; rep < 4; ++rep)
        playPhrase (e, t);
    const auto afterGap = e.predict (60, t + 10.0);
    check (afterGap.hasOnset == false, "a note after a long pause starts a new phrase");
    e.commit (60, t + 10.0);
    check (e.notesHeard() == 33, "and is still learned");
}

void testMelodyTracker()
{
    std::printf ("melody tracker\n");
    PlotTwist::SurpriseEngine e;
    PlotTwist::MelodyTracker m (e);
    const auto a = m.noteOn (60, 0.0);
    check (a.isMelody && a.pitch == 60 && ! a.replacesEarlier, "a single note is the melody");
    const auto b = m.noteOn (67, 0.01);
    check (b.isMelody && b.pitch == 67 && b.replacesEarlier, "a higher note in the same onset replaces it");
    const auto c = m.noteOn (64, 0.02);
    check (! c.isMelody, "a lower note in the same onset is ignored");
    check (e.notesHeard() == 0 && m.hasPending(), "nothing is learned until the onset is over");
    const auto d = m.noteOn (62, 0.5);
    check (d.isMelody && d.pitch == 62 && e.notesHeard() == 1, "the next onset commits the chord's top note");
    m.flush();
    check (e.notesHeard() == 2 && ! m.hasPending(), "flush commits the pending note");
    m.noteOn (70, 1.0);
    m.reset();
    check (! m.hasPending(), "reset drops the pending note");
}

void testShaper()
{
    std::printf ("shaper\n");
    check (approx (PlotTwist::applyCurve (0.5f, 0.0f), 0.5f, 1.0e-6f), "curve 0 is linear");
    check (PlotTwist::applyCurve (0.5f, 1.0f) < 0.1f, "curve 1 is exponential");
    check (approx (PlotTwist::applyCurve (1.0f, 1.0f), 1.0f, 1.0e-5f) && approx (PlotTwist::applyCurve (0.0f, 0.7f), 0.0f, 1.0e-6f),
           "the curve keeps its end points");

    PlotTwist::SurpriseShaper s;
    s.prepare (48000.0);
    PlotTwist::ShaperSettings settings;
    settings.attackMs = 0.0f;
    settings.holdMs = 100.0f;
    settings.releaseMs = 50.0f;
    s.setSettings (settings);
    s.trigger (0.8f);
    s.advance (32);
    check (approx (s.output(), 0.8f, 1.0e-5f), "zero attack jumps straight to the surprise");
    s.advance (48000 / 10 - 64);
    check (approx (s.output(), 0.8f, 1.0e-5f), "the value holds for the hold time");
    s.advance (48000 / 20 + 64);
    check (s.output() < 0.8f * 0.4f, "then releases (" + num (s.output()) + ")");
    s.advance (48000);
    check (s.output() < 1.0e-3f, "and settles at zero");

    settings.attackMs = 200.0f;
    settings.holdMs = 1000.0f;
    s.setSettings (settings);
    s.trigger (1.0f);
    s.advance (480);
    const float rising = s.output();
    check (rising > 0.0f && rising < 0.2f, "a slow attack rises gradually (" + num (rising) + ")");

    settings.invert = true;
    settings.depth = 0.5f;
    s.setSettings (settings);
    check (approx (s.peakFor (0.2f), 0.8f, 1.0e-6f), "invert flips each note's surprise");
    s.reset();
    s.trigger (0.0f);
    settings.attackMs = 0.0f;
    s.setSettings (settings);
    s.advance (32);
    check (approx (s.output(), 0.5f, 1.0e-5f), "depth scales the output");
    s.advance (0);
    check (approx (s.envelopeValue(), 1.0f, 1.0e-5f), "the envelope itself is unscaled");
}

void testParameterSpecs()
{
    std::printf ("parameters\n");
    using namespace PlotTwist::Params;
    for (const auto& s : specs)
        check (s.defaultValue >= s.minimum && s.defaultValue <= s.maximum, std::string (s.paramId) + " default is in range");
    check (format (Id::depth, 1.0f) == "100%", "depth reads as a percentage");
    check (format (Id::attack, 5.0f) == "5 ms" && format (Id::release, 1500.0f) == "1.50 s", "times read in ms then seconds");
    check (format (Id::memory, 128.0f) == "128 NOTES", "memory reads in notes");
    check (format (Id::ccNumber, 20.0f) == "CC 20", "the controller reads as CC");
    check (format (Id::invert, 1.0f) == "ON" && format (Id::reset, 0.0f) == "OFF", "switches read ON / OFF");
    check (spec (Id::ccNumber).defaultValue == 20.0f && spec (Id::blend).defaultValue == 0.5f, "defaults match the manual");
}
}

int main()
{
    testViewpoints();
    testPpm();
    testKeyFinder();
    testCorpus();
    testRepeatedPatternIsUnsurprising();
    testOutOfKeyLeapIsSurprising();
    testBlend();
    testMemoryAndReset();
    testPhraseGap();
    testMelodyTracker();
    testShaper();
    testParameterSpecs();
    std::printf ("\n%s\n", failures == 0 ? "ALL TESTS PASSED" : "SOME TESTS FAILED");
    return failures == 0 ? 0 : 1;
}
