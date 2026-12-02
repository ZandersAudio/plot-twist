#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace PlotTwist;

namespace
{
    juce::NormalisableRange<float> rangeFor (const Params::Spec& s)
    {
        if (s.kind == Params::Kind::controller)
            return { s.minimum, s.maximum, 1.0f };
        juce::NormalisableRange<float> r { s.minimum, s.maximum, s.kind == Params::Kind::notes ? 1.0f : 0.0f };
        if (s.kind == Params::Kind::milliseconds || s.kind == Params::Kind::notes)
            r.setSkewForCentre (s.centre);
        return r;
    }

    juce::String unitFor (const Params::Spec& s)
    {
        switch (s.kind)
        {
            case Params::Kind::milliseconds: return "ms";
            case Params::Kind::notes:        return "notes";
            case Params::Kind::percent:
            case Params::Kind::output:       return "%";
            case Params::Kind::controller:
            case Params::Kind::toggle:
            case Params::Kind::momentary:    break;
        }
        return {};
    }
}

PlotTwistAudioProcessor::BusesProperties PlotTwistAudioProcessor::makeBuses()
{
    if (juce::PluginHostType::getPluginLoadedAs() == juce::AudioProcessor::wrapperType_AudioUnit)
        return BusesProperties();
    return BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true);
}

juce::AudioProcessorValueTreeState::ParameterLayout PlotTwistAudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (const auto& s : Params::specs)
    {
        const juce::ParameterID id { s.paramId, 1 };
        if (s.kind == Params::Kind::toggle || s.kind == Params::Kind::momentary)
        {
            layout.add (std::make_unique<juce::AudioParameterBool> (id, s.name, s.defaultValue >= 0.5f));
            continue;
        }
        if (s.kind == Params::Kind::controller)
        {
            layout.add (std::make_unique<juce::AudioParameterInt> (
                id, s.name, (int) s.minimum, (int) s.maximum, (int) s.defaultValue,
                juce::AudioParameterIntAttributes().withStringFromValueFunction (
                    [specId = s.id] (int v, int) { return juce::String (Params::format (specId, (float) v)); })));
            continue;
        }
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            id, s.name, rangeFor (s), s.defaultValue,
            juce::AudioParameterFloatAttributes()
                .withLabel (unitFor (s))
                .withStringFromValueFunction ([specId = s.id] (float v, int) { return juce::String (Params::format (specId, v)); })));
    }
    return layout;
}

PlotTwistAudioProcessor::PlotTwistAudioProcessor()
    : AudioProcessor (makeBuses()),
      state (*this, nullptr, "PlotTwist", createLayout())
{
    for (const auto& s : Params::specs)
        raw[(size_t) s.id] = state.getRawParameterValue (s.paramId);
    startTimerHz (60);
}

PlotTwistAudioProcessor::~PlotTwistAudioProcessor()
{
    stopTimer();
}

bool PlotTwistAudioProcessor::isMidiEffect() const
{
    return wrapperType == wrapperType_AudioUnit;
}

juce::RangedAudioParameter& PlotTwistAudioProcessor::parameter (Params::Id id) const
{
    return *state.getParameter (Params::spec (id).paramId);
}

float PlotTwistAudioProcessor::parameterValue (Params::Id id) const
{
    return raw[(size_t) id]->load (std::memory_order_relaxed);
}

void PlotTwistAudioProcessor::prepareToPlay (double newSampleRate, int)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
    shaper.prepare (sampleRate);
    scratch.ensureSize (32768);
    lastSentCc = -1;
    curveCountdown = 0;
    readSettings();
}

void PlotTwistAudioProcessor::releaseResources() {}

bool PlotTwistAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.inputBuses.size() > 0 && ! layouts.getMainInputChannelSet().isDisabled())
        return false;
    if (layouts.outputBuses.isEmpty())
        return true;
    const auto out = layouts.getMainOutputChannelSet();
    return out.isDisabled() || out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void PlotTwistAudioProcessor::readSettings() noexcept
{
    ShaperSettings s;
    s.depth = parameterValue (Params::Id::depth);
    s.curve = parameterValue (Params::Id::curve);
    s.attackMs = parameterValue (Params::Id::attack);
    s.holdMs = parameterValue (Params::Id::hold);
    s.releaseMs = parameterValue (Params::Id::release);
    s.invert = parameterValue (Params::Id::invert) >= 0.5f;
    shaper.setSettings (s);
    engine.setMemory (parameterValue (Params::Id::memory));
    engine.setBlend (parameterValue (Params::Id::blend));
    ccNumber = juce::jlimit (1, 119, (int) std::lround (parameterValue (Params::Id::ccNumber)));
}

void PlotTwistAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    runBlock (buffer.getNumSamples(), midi);
}

void PlotTwistAudioProcessor::runBlock (int numSamples, juce::MidiBuffer& midi) noexcept
{
    readSettings();

    const bool resetNow = parameterValue (Params::Id::reset) >= 0.5f;
    const bool resetEdge = resetNow && ! resetHeld;
    resetHeld = resetNow;
    if (resetEdge || resetRequested.exchange (false, std::memory_order_acq_rel))
    {
        engine.reset();
        tracker.reset();
        notesHeard.store (0, std::memory_order_relaxed);
    }

    scratch.clear();
    int position = 0;
    const int last = juce::jmax (0, numSamples - 1);
    for (const auto meta : midi)
    {
        const int at = juce::jlimit (0, last, meta.samplePosition);
        render (position, at, scratch);
        position = juce::jmax (position, at);
        scratch.addEvent (meta.data, meta.numBytes, meta.samplePosition);
        handleMidi (meta, at);
    }
    render (position, numSamples, scratch);
    midi.swapWith (scratch);

    samplesElapsed += numSamples;
    clockSeconds.store ((double) samplesElapsed / sampleRate, std::memory_order_relaxed);
    output.store (shaper.output(), std::memory_order_relaxed);
    notesHeard.store (engine.notesHeard(), std::memory_order_relaxed);
}

void PlotTwistAudioProcessor::handleMidi (const juce::MidiMessageMetadata& meta, int clampedSample) noexcept
{
    if (meta.numBytes < 3)
        return;
    const auto status = (int) (meta.data[0] & 0xf0);
    const int pitch = meta.data[1] & 0x7f;
    const int velocity = meta.data[2] & 0x7f;
    const double time = (double) (samplesElapsed + clampedSample) / sampleRate;

    if (status == 0x90 && velocity > 0)
    {
        pushVisual (VisualEvent::Type::noteOn, pitch, 0.0f, time);
        const auto event = tracker.noteOn (pitch, time);
        if (! event.isMelody)
            return;
        channel = (meta.data[0] & 0x0f) + 1;
        shaper.trigger (event.result.surprise);
        lastSurprise.store (event.result.surprise, std::memory_order_relaxed);
        pushVisual (VisualEvent::Type::melody, event.pitch, event.result.surprise, event.onset);
    }
    else if (status == 0x80 || status == 0x90)
    {
        pushVisual (VisualEvent::Type::noteOff, pitch, 0.0f, time);
    }
}

void PlotTwistAudioProcessor::render (int from, int to, juce::MidiBuffer& out) noexcept
{
    int position = from;
    while (position < to)
    {
        const int step = juce::jmin (controlStep, to - position);
        shaper.advance (step);
        position += step;

        const float value = shaper.output();
        const int cc = juce::jlimit (0, 127, (int) std::lround (value * 127.0f));
        if (cc != lastSentCc || ccNumber != lastSentNumber)
        {
            const juce::uint8 bytes[3] { (juce::uint8) (0xb0 | ((channel - 1) & 0x0f)), (juce::uint8) ccNumber, (juce::uint8) cc };
            out.addEvent (bytes, 3, position - 1);
            lastSentCc = cc;
            lastSentNumber = ccNumber;
        }

        curveCountdown -= step;
        if (curveCountdown <= 0)
        {
            curveCountdown += curveStep;
            pushCurve ((double) (samplesElapsed + position) / sampleRate, value);
        }
    }
}

void PlotTwistAudioProcessor::pushVisual (VisualEvent::Type type, int pitch, float surprise, double time) noexcept
{
    const auto scope = visualFifo.write (1);
    if (scope.blockSize1 > 0)
        visualEvents[(size_t) scope.startIndex1] = { type, pitch, surprise, time };
}

void PlotTwistAudioProcessor::pushCurve (double time, float value) noexcept
{
    const auto scope = curveFifo.write (1);
    if (scope.blockSize1 > 0)
        curvePoints[(size_t) scope.startIndex1] = { time, value };
}

int PlotTwistAudioProcessor::readVisualEvents (VisualEvent* destination, int maximum)
{
    const auto scope = visualFifo.read (juce::jmin (maximum, visualFifo.getNumReady()));
    int n = 0;
    scope.forEach ([&] (int index) { destination[n++] = visualEvents[(size_t) index]; });
    return n;
}

int PlotTwistAudioProcessor::readCurve (CurvePoint* destination, int maximum)
{
    const auto scope = curveFifo.read (juce::jmin (maximum, curveFifo.getNumReady()));
    int n = 0;
    scope.forEach ([&] (int index) { destination[n++] = curvePoints[(size_t) index]; });
    return n;
}

void PlotTwistAudioProcessor::publishOutputParameter()
{
    const float value = getOutput();
    if (std::abs (value - publishedOutput) < 0.002f)
        return;
    publishedOutput = value;
    auto& p = parameter (Params::Id::surprise);
    p.setValueNotifyingHost (p.convertTo0to1 (value));
}

void PlotTwistAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    const auto copy = state.copyState();
    if (const auto xml = copy.createXml())
        copyXmlToBinary (*xml, destData);
}

void PlotTwistAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (state.state.getType()))
        return;
    state.replaceState (juce::ValueTree::fromXml (*xml));
    auto& reset = parameter (Params::Id::reset);
    reset.setValueNotifyingHost (0.0f);
}

juce::AudioProcessorEditor* PlotTwistAudioProcessor::createEditor()
{
    return new PlotTwistAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PlotTwistAudioProcessor();
}
