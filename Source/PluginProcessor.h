#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "MelodyTracker.h"
#include "ParameterSpecs.h"
#include "RtSafety.h"
#include "SurpriseEngine.h"
#include "SurpriseShaper.h"

#include <array>
#include <atomic>

class PlotTwistAudioProcessor final : public juce::AudioProcessor,
                                      private juce::Timer
{
public:
    struct VisualEvent
    {
        enum class Type
        {
            noteOn,
            noteOff,
            melody
        };

        Type type = Type::noteOn;
        int pitch = 0;
        float surprise = 0.0f;
        double time = 0.0;
    };

    struct CurvePoint
    {
        double time = 0.0;
        float value = 0.0f;
    };

    static constexpr int controlStep = 32;
    static constexpr int curveStep = 256;

    PlotTwistAudioProcessor();
    ~PlotTwistAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }
    const juce::AudioProcessorValueTreeState& getState() const noexcept { return state; }

    juce::RangedAudioParameter& parameter (PlotTwist::Params::Id id) const;
    float parameterValue (PlotTwist::Params::Id id) const;

    int readVisualEvents (VisualEvent* destination, int maximum);
    int readCurve (CurvePoint* destination, int maximum);

    double getClockSeconds() const noexcept { return clockSeconds.load (std::memory_order_relaxed); }
    float getOutput() const noexcept { return output.load (std::memory_order_relaxed); }
    float getLastSurprise() const noexcept { return lastSurprise.load (std::memory_order_relaxed); }
    int getNotesHeard() const noexcept { return notesHeard.load (std::memory_order_relaxed); }

    void requestReset() noexcept { resetRequested.store (true, std::memory_order_release); }
    void publishOutputParameter();

    static BusesProperties makeBuses();
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    void timerCallback() override { publishOutputParameter(); }

    void readSettings() noexcept;
    void handleMidi (const juce::MidiMessageMetadata& meta, int clampedSample) noexcept;
    void render (int from, int to, juce::MidiBuffer& out) noexcept;
    void pushVisual (VisualEvent::Type type, int pitch, float surprise, double time) noexcept;
    void pushCurve (double time, float value) noexcept;
    void runBlock (int numSamples, juce::MidiBuffer& midi) noexcept PLOTTWIST_RT_NONBLOCKING;

    juce::AudioProcessorValueTreeState state;
    std::array<std::atomic<float>*, (size_t) PlotTwist::Params::count> raw {};

    PlotTwist::SurpriseEngine engine;
    PlotTwist::MelodyTracker tracker { engine };
    PlotTwist::SurpriseShaper shaper;

    juce::MidiBuffer scratch;
    double sampleRate = 44100.0;
    juce::int64 samplesElapsed = 0;
    int channel = 1;
    int ccNumber = 20;
    int lastSentCc = -1;
    int lastSentNumber = -1;
    int curveCountdown = 0;
    bool resetHeld = false;

    std::atomic<double> clockSeconds { 0.0 };
    std::atomic<float> output { 0.0f };
    std::atomic<float> lastSurprise { 0.0f };
    std::atomic<int> notesHeard { 0 };
    std::atomic<bool> resetRequested { false };
    float publishedOutput = -1.0f;

    juce::AbstractFifo visualFifo { 1024 };
    std::array<VisualEvent, 1024> visualEvents {};
    juce::AbstractFifo curveFifo { 4096 };
    std::array<CurvePoint, 4096> curvePoints {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PlotTwistAudioProcessor)
};
