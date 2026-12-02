#include <juce_audio_utils/juce_audio_utils.h>

#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

using PlotTwist::Params::Id;

namespace
{
int failures = 0;

void check (bool condition, const std::string& message)
{
    std::printf ("  [%s] %s\n", condition ? "PASS" : "FAIL", message.c_str());
    if (! condition)
        ++failures;
}

constexpr double sampleRate = 48000.0;
constexpr int blockSize = 512;

void setParam (PlotTwistAudioProcessor& p, Id id, float value)
{
    auto& prm = p.parameter (id);
    prm.setValueNotifyingHost (prm.convertTo0to1 (value));
}

struct Captured
{
    int sample = 0;
    std::vector<juce::uint8> bytes;
};

struct Run
{
    std::vector<Captured> events;
    float maxAudio = 0.0f;

    std::vector<int> ccValues (int number) const
    {
        std::vector<int> values;
        for (const auto& e : events)
            if (e.bytes.size() == 3 && (e.bytes[0] & 0xf0) == 0xb0 && e.bytes[1] == number)
                values.push_back (e.bytes[2]);
        return values;
    }

    int peakCc (int number) const
    {
        const auto v = ccValues (number);
        return v.empty() ? -1 : *std::max_element (v.begin(), v.end());
    }
};

struct NoteAt
{
    double seconds;
    int pitch;
    int channel = 1;
};

Run play (PlotTwistAudioProcessor& p, const std::vector<NoteAt>& notes, double totalSeconds)
{
    Run run;
    juce::AudioBuffer<float> audio (2, blockSize);
    const auto total = (juce::int64) (totalSeconds * sampleRate);
    for (juce::int64 start = 0; start < total; start += blockSize)
    {
        juce::MidiBuffer midi;
        for (const auto& n : notes)
        {
            const auto on = (juce::int64) (n.seconds * sampleRate);
            const auto off = on + (juce::int64) (0.1 * sampleRate);
            if (on >= start && on < start + blockSize)
                midi.addEvent (juce::MidiMessage::noteOn (n.channel, n.pitch, (juce::uint8) 100), (int) (on - start));
            if (off >= start && off < start + blockSize)
                midi.addEvent (juce::MidiMessage::noteOff (n.channel, n.pitch), (int) (off - start));
        }
        audio.setSample (0, 0, 1.0f);
        p.processBlock (audio, midi);
        run.maxAudio = std::max (run.maxAudio, audio.getMagnitude (0, blockSize));
        for (const auto meta : midi)
            run.events.push_back ({ (int) (start + meta.samplePosition), { meta.data, meta.data + meta.numBytes } });
    }
    return run;
}

std::vector<NoteAt> repeatedPattern (int repeats, double start = 0.0)
{
    std::vector<NoteAt> notes;
    const int phrase[] { 60, 64, 67, 64, 60, 62, 59, 60 };
    double t = start;
    for (int r = 0; r < repeats; ++r)
        for (int pitch : phrase)
        {
            notes.push_back ({ t, pitch });
            t += 0.25;
        }
    return notes;
}

std::unique_ptr<PlotTwistAudioProcessor> makeProcessor()
{
    auto p = std::make_unique<PlotTwistAudioProcessor>();
    p->setPlayConfigDetails (0, 2, sampleRate, blockSize);
    p->prepareToPlay (sampleRate, blockSize);
    return p;
}

juce::Image render (juce::Component& c)
{
    juce::Image image (juce::Image::ARGB, c.getWidth(), c.getHeight(), true, juce::SoftwareImageType());
    juce::Graphics g (image);
    c.paintEntireComponent (g, true);
    return image;
}

bool hasDetail (const juce::Image& image)
{
    const auto reference = image.getPixelAt (0, 0);
    int differing = 0;
    for (int y = 0; y < image.getHeight(); y += 4)
        for (int x = 0; x < image.getWidth(); x += 4)
            if (image.getPixelAt (x, y) != reference)
                ++differing;
    return differing > 100;
}

void save (const juce::Image& image, const juce::String& name)
{
    const auto dir = juce::SystemStats::getEnvironmentVariable ("PLOTTWIST_RENDER_DIR", {});
    if (dir.isEmpty())
        return;
    juce::File file = juce::File (dir).getChildFile (name + ".png");
    file.deleteFile();
    juce::FileOutputStream out (file);
    juce::PNGImageFormat().writeImageToStream (image, out);
}

void testParameters()
{
    std::printf ("parameters\n");
    auto p = makeProcessor();
    for (const auto& s : PlotTwist::Params::specs)
    {
        auto* prm = p->getState().getParameter (s.paramId);
        check (prm != nullptr, std::string ("parameter ") + s.paramId + " exists");
        if (prm != nullptr)
            check (std::abs (prm->convertFrom0to1 (prm->getDefaultValue()) - s.defaultValue) < 1.0e-3f,
                   std::string (s.paramId) + " defaults to its spec");
    }
    check (p->getState().getParameter ("depth")->getText (1.0f, 16) == "100%", "depth shows a percentage");
    check (p->getState().getParameter ("ccNumber")->getCurrentValueAsText() == "CC 20", "the CC number shows as CC 20");
    check (p->getParameters().size() == PlotTwist::Params::count, "no stray parameters");
}

void testBusesAndFlags()
{
    std::printf ("buses and MIDI flags\n");
    auto p = makeProcessor();
    check (p->acceptsMidi() && p->producesMidi(), "takes MIDI in and sends MIDI out");
    check (! p->isMidiEffect(), "outside an AU it is a MIDI-out instrument");
    check (p->getTotalNumInputChannels() == 0, "no audio input");
    check (p->getTailLengthSeconds() == 0.0, "no tail");
    juce::AudioProcessor::BusesLayout stereo;
    stereo.outputBuses.add (juce::AudioChannelSet::stereo());
    check (p->checkBusesLayoutSupported (stereo), "stereo output is supported");
    juce::AudioProcessor::BusesLayout mono;
    mono.outputBuses.add (juce::AudioChannelSet::mono());
    check (p->checkBusesLayoutSupported (mono), "mono output is supported");
    juce::AudioProcessor::BusesLayout withInput = stereo;
    withInput.inputBuses.add (juce::AudioChannelSet::stereo());
    check (! p->isBusesLayoutSupported (withInput), "an audio input is refused");
    juce::AudioProcessor::BusesLayout none;
    check (p->isBusesLayoutSupported (none), "no buses at all (the AU MIDI FX layout) is supported");
    check (PlotTwistAudioProcessor::makeBuses().outputLayouts.size() == 1, "outside an AU it has one output bus");
    check (p->getName() == "ZandersPlotTwist", "the product name");
}

void testPassthrough()
{
    std::printf ("MIDI passthrough\n");
    auto p = makeProcessor();
    juce::MidiBuffer in;
    in.addEvent (juce::MidiMessage::noteOn (2, 64, (juce::uint8) 90), 3);
    in.addEvent (juce::MidiMessage::controllerEvent (2, 7, 99), 10);
    in.addEvent (juce::MidiMessage::pitchWheel (2, 9000), 100);
    in.addEvent (juce::MidiMessage::noteOff (2, 64, (juce::uint8) 40), 200);
    const juce::uint8 sysex[] { 0xf0, 0x7d, 0x01, 0x02, 0xf7 };
    in.addEvent (sysex, 5, 300);
    in.addEvent (juce::MidiMessage::noteOn (2, 50, (juce::uint8) 0), 400);

    std::vector<Captured> expected;
    for (const auto meta : in)
        expected.push_back ({ meta.samplePosition, { meta.data, meta.data + meta.numBytes } });

    juce::AudioBuffer<float> audio (2, blockSize);
    juce::MidiBuffer midi (in);
    p->processBlock (audio, midi);

    std::vector<Captured> passed;
    int ours = 0;
    for (const auto meta : midi)
    {
        if (meta.numBytes == 3 && (meta.data[0] & 0xf0) == 0xb0 && meta.data[1] == 20)
        {
            ++ours;
            continue;
        }
        passed.push_back ({ meta.samplePosition, { meta.data, meta.data + meta.numBytes } });
    }
    bool same = passed.size() == expected.size();
    for (size_t i = 0; same && i < passed.size(); ++i)
        same = passed[i].sample == expected[i].sample && passed[i].bytes == expected[i].bytes;
    check (same, "every incoming event comes out unchanged, at the same sample, in the same order");
    check (ours > 0, "plus the surprise CC");
    check (audio.getMagnitude (0, blockSize) == 0.0f, "the audio output is silent");
}

void testCcOutput()
{
    std::printf ("surprise CC\n");
    auto p = makeProcessor();
    setParam (*p, Id::attack, 0.0f);
    setParam (*p, Id::hold, 100.0f);
    setParam (*p, Id::release, 100.0f);

    auto notes = repeatedPattern (6);
    const double end = notes.back().seconds + 0.25;
    notes.push_back ({ end, 60, 3 });
    notes.push_back ({ end + 0.25, 64, 3 });
    notes.push_back ({ end + 0.5, 78, 3 });
    const auto run = play (*p, notes, end + 1.5);

    const auto values = run.ccValues (20);
    check (! values.empty(), "CC 20 is sent");
    check (std::all_of (values.begin(), values.end(), [] (int v) { return v >= 0 && v <= 127; }), "every value is 0-127");

    auto peakBetween = [&] (double from, double to)
    {
        int peak = 0;
        for (const auto& e : run.events)
            if (e.bytes.size() == 3 && (e.bytes[0] & 0xf0) == 0xb0 && e.bytes[1] == 20
                && e.sample >= (int) (from * sampleRate) && e.sample < (int) (to * sampleRate))
                peak = std::max (peak, (int) e.bytes[2]);
        return peak;
    };
    const int firstPass = peakBetween (0.0, 2.0);
    const int lastPass = peakBetween (10.0, 12.0);
    const int leap = peakBetween (end + 0.5, end + 0.75);
    check (firstPass > 40, "the first time through moves the CC (" + std::to_string (firstPass) + ")");
    check (lastPass < 15, "the sixth repeat barely moves it (" + std::to_string (lastPass) + ")");
    check (leap > 110, "the out-of-key leap drives it near the top (" + std::to_string (leap) + ")");

    bool onChannel3 = false;
    for (const auto& e : run.events)
        if (e.sample > (int) ((end + 0.5) * sampleRate) && e.bytes.size() == 3 && e.bytes[0] == 0xb2 && e.bytes[1] == 20)
            onChannel3 = true;
    check (onChannel3, "the CC follows the melody's MIDI channel");
    check (run.maxAudio == 0.0f, "the audio stays silent");
    check (p->getNotesHeard() >= 50, "the model learned the notes");
}

void testControls()
{
    std::printf ("controls\n");
    {
        auto p = makeProcessor();
        setParam (*p, Id::depth, 0.0f);
        const auto run = play (*p, repeatedPattern (1), 3.0);
        check (run.peakCc (20) == 0, "depth 0 holds the CC at zero");
    }
    {
        auto p = makeProcessor();
        setParam (*p, Id::ccNumber, 74.0f);
        const auto run = play (*p, repeatedPattern (1), 3.0);
        check (run.ccValues (20).empty() && run.peakCc (74) > 0, "the CC number picks the controller");
    }
    {
        auto p = makeProcessor();
        setParam (*p, Id::invert, 1.0f);
        setParam (*p, Id::attack, 0.0f);
        const auto run = play (*p, repeatedPattern (6), 13.0);
        int late = 0;
        for (const auto& e : run.events)
            if (e.sample > (int) (11.0 * sampleRate) && e.bytes.size() == 3 && (e.bytes[0] & 0xf0) == 0xb0 && e.bytes[1] == 20)
                late = std::max (late, (int) e.bytes[2]);
        check (late > 100, "invert makes the predictable repeats move the CC (" + std::to_string (late) + ")");
    }
    {
        auto p = makeProcessor();
        play (*p, repeatedPattern (2), 4.5);
        check (p->getNotesHeard() > 0, "notes are learned");
        setParam (*p, Id::reset, 1.0f);
        play (*p, {}, 0.05);
        check (p->getNotesHeard() == 0, "RESET forgets the session");
        play (*p, repeatedPattern (1), 2.5);
        const int afterOne = p->getNotesHeard();
        play (*p, {}, 0.05);
        check (p->getNotesHeard() == afterOne, "holding RESET resets only once");
        setParam (*p, Id::reset, 0.0f);
        p->requestReset();
        play (*p, {}, 0.05);
        check (p->getNotesHeard() == 0, "a reset request from the editor works too");
    }
}

void testOutputParameter()
{
    std::printf ("surprise parameter\n");
    auto p = makeProcessor();
    setParam (*p, Id::attack, 0.0f);
    setParam (*p, Id::hold, 2000.0f);
    play (*p, { { 0.0, 60 }, { 0.25, 61 } }, 0.5);
    check (p->getOutput() > 0.2f, "the output is up after a surprising note");
    p->publishOutputParameter();
    const float published = p->parameterValue (Id::surprise);
    check (std::abs (published - p->getOutput()) < 0.01f, "the Surprise parameter carries it to the host");
}

void testState()
{
    std::printf ("state\n");
    auto a = makeProcessor();
    setParam (*a, Id::depth, 0.4f);
    setParam (*a, Id::memory, 300.0f);
    setParam (*a, Id::ccNumber, 11.0f);
    setParam (*a, Id::invert, 1.0f);
    setParam (*a, Id::reset, 1.0f);
    juce::MemoryBlock block;
    a->getStateInformation (block);

    auto b = makeProcessor();
    b->setStateInformation (block.getData(), (int) block.getSize());
    check (std::abs (b->parameterValue (Id::depth) - 0.4f) < 1.0e-3f, "depth is restored");
    check (std::abs (b->parameterValue (Id::memory) - 300.0f) < 0.5f, "memory is restored");
    check (std::abs (b->parameterValue (Id::ccNumber) - 11.0f) < 1.0e-3f, "the CC number is restored");
    check (b->parameterValue (Id::invert) > 0.5f, "invert is restored");
    check (b->parameterValue (Id::reset) < 0.5f, "a saved RESET is not held on load");
    b->setStateInformation ("junk", 4);
    check (std::abs (b->parameterValue (Id::depth) - 0.4f) < 1.0e-3f, "junk state is ignored");
}

void testEditor()
{
    std::printf ("editor\n");
    auto& themes = Zanders::ThemeManager::get();
    const auto savedMode = themes.getMode();

    auto p = makeProcessor();
    setParam (*p, Id::attack, 0.0f);
    std::vector<NoteAt> notes = repeatedPattern (3);
    notes.push_back ({ 6.0, 72 });
    notes.push_back ({ 6.0, 64 });
    notes.push_back ({ 6.25, 78 });
    notes.push_back ({ 6.5, 61 });

    std::unique_ptr<juce::AudioProcessorEditor> base (p->createEditor());
    auto* editor = dynamic_cast<PlotTwistAudioProcessorEditor*> (base.get());
    check (editor != nullptr, "the editor is Plot Twist's");
    if (editor == nullptr)
        return;

    play (*p, notes, 7.0);
    editor->tick();
    const auto& roll = editor->getPianoRoll().model();
    check (roll.numNotes() == (int) notes.size(), "the piano roll shows every note");
    int melody = 0;
    for (int i = 0; i < roll.numNotes(); ++i)
        melody += roll.noteAt (i).melody ? 1 : 0;
    check (melody == (int) notes.size() - 1, "the chord's lower note isn't melody");
    check (roll.numCurvePoints() > 100, "the output curve is drawn");

    for (auto mode : { Zanders::ThemeMode::light, Zanders::ThemeMode::dark })
    {
        themes.setMode (mode);
        const juce::String name = mode == Zanders::ThemeMode::light ? "light" : "dark";
        editor->setSize ((int) PlotTwistAudioProcessorEditor::designWidth, (int) PlotTwistAudioProcessorEditor::designHeight);
        const auto oneX = render (*editor);
        save (oneX, "plottwist-" + name + "-1x");
        check (hasDetail (oneX), "renders at 1x in " + name.toStdString());
        editor->setSize ((int) PlotTwistAudioProcessorEditor::designWidth * 2, (int) PlotTwistAudioProcessorEditor::designHeight * 2);
        const auto twoX = render (*editor);
        save (twoX, "plottwist-" + name + "-2x");
        check (hasDetail (twoX) && std::abs (editor->getUiScale() - 2.0f) < 1.0e-3f, "renders at 2x in " + name.toStdString());
    }
    themes.setMode (savedMode);

    editor->setSize ((int) PlotTwistAudioProcessorEditor::designWidth, (int) PlotTwistAudioProcessorEditor::designHeight);
    check (editor->getPianoRoll().getWidth() > 500 && editor->getPianoRoll().getHeight() == 150, "the strip fills the width");
    check (editor->getDepthSlider().getWidth() == 164, "the DEPTH dial is the main knob");
    check (editor->getKnob (Id::memory).valueText() == "128 NOTES", "small knobs show their values");
    check (editor->getKnob (Id::depth).parameterId() == Id::curve, "asking for a knob that isn't small falls back");

    auto& cc = editor->getCcWindow();
    cc.step (1);
    check (std::abs (p->parameterValue (Id::ccNumber) - 21.0f) < 1.0e-3f, "the CC window steps the CC number");
    cc.setValue (500);
    check (std::abs (p->parameterValue (Id::ccNumber) - 119.0f) < 1.0e-3f, "and keeps it in range");
    cc.refresh();

    auto& invert = editor->getInvertKey();
    invert.triggerClick();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    check (p->parameterValue (Id::invert) > 0.5f, "the INVERT key toggles invert");

    auto& reset = editor->getResetKey();
    reset.setState (juce::Button::buttonDown);
    check (p->parameterValue (Id::reset) > 0.5f, "RESET is held while pressed");
    reset.setState (juce::Button::buttonNormal);
    check (p->parameterValue (Id::reset) < 0.5f, "and lets go when released");

    base.reset();
    check (true, "the editor closes cleanly");
}
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;
    testParameters();
    testBusesAndFlags();
    testPassthrough();
    testCcOutput();
    testControls();
    testOutputParameter();
    testState();
    testEditor();
    std::printf ("\n%s\n", failures == 0 ? "ALL TESTS PASSED" : "SOME TESTS FAILED");
    return failures == 0 ? 0 : 1;
}
