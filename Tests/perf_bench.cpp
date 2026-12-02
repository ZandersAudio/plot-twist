#define ANKERL_NANOBENCH_IMPLEMENT
#include <nanobench.h>

#include <juce_audio_utils/juce_audio_utils.h>

#include "PluginProcessor.h"

#include <cstdio>
#include <vector>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = 48000.0;
    const int bs = 512;

    PlotTwistAudioProcessor proc;
    proc.setPlayConfigDetails (0, 2, sr, bs);
    proc.prepareToPlay (sr, bs);

    juce::AudioBuffer<float> buffer (2, bs);
    juce::Random random { 3 };
    std::vector<juce::MidiBuffer> blocks (64);
    int pitch = 60;
    for (auto& midi : blocks)
        for (int k = 0; k < 8; ++k)
        {
            const int at = k * bs / 8;
            pitch = juce::jlimit (40, 90, pitch + random.nextInt (7) - 3);
            midi.addEvent (juce::MidiMessage::noteOn (1, pitch, (juce::uint8) 90), at);
            midi.addEvent (juce::MidiMessage::noteOn (1, pitch - 4, (juce::uint8) 80), at);
            midi.addEvent (juce::MidiMessage::noteOff (1, pitch, (juce::uint8) 0), juce::jmin (bs - 1, at + 30));
        }

    size_t next = 0;
    juce::MidiBuffer midi;
    ankerl::nanobench::Bench bench;
    bench.title ("Surprise @48k/512, 8 chords per block").unit ("block").warmup (64).minEpochIterations (400);
    bench.run ("processBlock", [&]
    {
        midi = blocks[next];
        next = (next + 1) % blocks.size();
        proc.processBlock (buffer, midi);
        ankerl::nanobench::doNotOptimizeAway (midi.getNumEvents());
    });

    const double ns = bench.results().back().median (ankerl::nanobench::Result::Measure::elapsed) * 1.0e9;
    const double budgetNs = (double) bs / sr * 1.0e9;
    const double loadPct = ns / budgetNs * 100.0;

    juce::String json;
    json << "[\n"
         << "  { \"name\": \"processBlock\",      \"unit\": \"ns/block\", \"value\": " << juce::String (ns, 3) << " },\n"
         << "  { \"name\": \"Load @48k/512\",     \"unit\": \"%\",        \"value\": " << juce::String (loadPct, 3) << " }\n"
         << "]\n";
    const juce::String out = argc > 1 ? juce::String (argv[1]) : juce::String ("bench_result.json");
    juce::File::getCurrentWorkingDirectory().getChildFile (out).replaceWithText (json);
    std::printf ("processBlock=%.0f ns (%.2f%% RT load)\n", ns, loadPct);
    return 0;
}
