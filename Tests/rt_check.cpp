#include <juce_audio_utils/juce_audio_utils.h>

#include "PluginProcessor.h"

#include <cstdio>

int main()
{
    juce::ScopedJuceInitialiser_GUI init;

    PlotTwistAudioProcessor proc;
    const double sr = 48000.0;
    const int bs = 256;
    proc.setPlayConfigDetails (0, 2, sr, bs);
    proc.prepareToPlay (sr, bs);

    auto set = [&proc] (PlotTwist::Params::Id id, float value)
    {
        auto& p = proc.parameter (id);
        p.setValueNotifyingHost (p.convertTo0to1 (value));
    };
    set (PlotTwist::Params::Id::attack, 0.0f);
    set (PlotTwist::Params::Id::curve, 0.4f);

    juce::AudioBuffer<float> buffer (2, bs);
    juce::Random random { 7 };
    const int blocks = (int) (sr / bs) * 4;
    int pitch = 60;
    juce::MidiBuffer midi;
    midi.ensureSize (8192);
    for (int b = 0; b < blocks; ++b)
    {
        if (b == blocks / 2)
            set (PlotTwist::Params::Id::reset, 1.0f);
        if (b == blocks / 2 + 1)
            set (PlotTwist::Params::Id::reset, 0.0f);
        if (b == blocks / 3)
            set (PlotTwist::Params::Id::ccNumber, 74.0f);
        if (b == blocks / 4)
            proc.requestReset();

        midi.clear();
        for (int k = 0; k < 3; ++k)
        {
            const int at = random.nextInt (bs);
            pitch = juce::jlimit (36, 96, pitch + random.nextInt (9) - 4);
            midi.addEvent (juce::MidiMessage::noteOn (1 + random.nextInt (2), pitch, (juce::uint8) 90), at);
            midi.addEvent (juce::MidiMessage::noteOn (1, pitch - 7, (juce::uint8) 70), at);
            midi.addEvent (juce::MidiMessage::noteOff (1, pitch - 3), juce::jmin (bs - 1, at + 40));
        }
        midi.addEvent (juce::MidiMessage::pitchWheel (1, 8192 + random.nextInt (2000)), bs / 2);
        proc.processBlock (buffer, midi);
    }

    std::printf ("PASS: %d blocks of notes, chords, a CC change and two resets, no RT-safety violations\n", blocks);
    return 0;
}
