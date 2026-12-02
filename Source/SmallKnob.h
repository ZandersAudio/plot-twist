#pragma once

#include "PluginProcessor.h"
#include "Zanders/ZandersDraw.h"

#include <memory>

class SmallKnob final : public juce::Component
{
public:
    SmallKnob (PlotTwistAudioProcessor& p, PlotTwist::Params::Id parameterId, juce::LookAndFeel& looks)
        : id (parameterId)
    {
        const auto& spec = PlotTwist::Params::spec (id);
        knob.setSliderStyle (juce::Slider::RotaryVerticalDrag);
        knob.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
        knob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        knob.setMouseDragSensitivity (160);
        knob.setLookAndFeel (&looks);
        knob.setPaintingIsUnclipped (true);
        knob.setTooltip (spec.tooltip);
        knob.setTitle (spec.name);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.getState(), spec.paramId, knob);
        knob.setDoubleClickReturnValue (true, spec.defaultValue);
        knob.onValueChange = [this] { repaint(); };
        addAndMakeVisible (knob);
        setPaintingIsUnclipped (true);
    }

    ~SmallKnob() override { knob.setLookAndFeel (nullptr); }

    void setUiScale (float s) noexcept { uiScale = s; }
    juce::Slider& slider() noexcept { return knob; }
    PlotTwist::Params::Id parameterId() const noexcept { return id; }
    juce::String valueText() const { return PlotTwist::Params::format (id, (float) knob.getValue()); }

    void paint (juce::Graphics& g) override
    {
        const auto& t = Zanders::theme();
        const float s = uiScale;
        const auto bounds = getLocalBounds().toFloat();
        g.setFont (Zanders::Fonts::legend (11.0f * s, true, 0.16f));
        Zanders::Draw::engravedText (g, PlotTwist::Params::spec (id).legend, bounds.withHeight (14.0f * s),
                                     juce::Justification::centred, t.ink.regular, t, s);
        g.setFont (Zanders::Fonts::readout (10.0f * s));
        Zanders::Draw::engravedText (g, valueText(), bounds.withTrimmedTop (bounds.getHeight() - 14.0f * s),
                                     juce::Justification::centred, t.ink.muted, t, s);
    }

    void resized() override
    {
        const float s = uiScale;
        auto area = getLocalBounds().toFloat().withTrimmedTop (15.0f * s).withTrimmedBottom (15.0f * s);
        const float size = juce::jmin (area.getWidth(), area.getHeight());
        knob.setBounds (area.withSizeKeepingCentre (size, size).toNearestInt());
    }

private:
    PlotTwist::Params::Id id;
    juce::Slider knob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    float uiScale = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SmallKnob)
};
