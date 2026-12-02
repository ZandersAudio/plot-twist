#pragma once

#include "CcWindow.h"
#include "PianoRoll.h"
#include "PluginProcessor.h"
#include "SmallKnob.h"
#include "Zanders/ZandersLookAndFeel.h"
#include "Zanders/ZandersThemeSwitch.h"

#include <array>
#include <memory>

class PlotTwistAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                            private juce::Timer,
                                            private Zanders::ThemeManager::Listener
{
public:
    static constexpr float designWidth = 620.0f;
    static constexpr float designHeight = 440.0f;

    explicit PlotTwistAudioProcessorEditor (PlotTwistAudioProcessor&);
    ~PlotTwistAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    float getUiScale() const noexcept { return uiScale; }
    PianoRoll& getPianoRoll() noexcept { return pianoRoll; }
    juce::Slider& getDepthSlider() noexcept { return depth; }
    CcWindow& getCcWindow() noexcept { return ccWindow; }
    juce::TextButton& getInvertKey() noexcept { return invertKey; }
    juce::TextButton& getResetKey() noexcept { return resetKey; }
    SmallKnob& getKnob (PlotTwist::Params::Id id);
    void tick() { timerCallback(); }

private:
    void timerCallback() override;
    void themeChanged() override;
    void paintHeader (juce::Graphics&, float s) const;
    void paintReadouts (juce::Graphics&, float s) const;
    juce::String outputText() const;

    PlotTwistAudioProcessor& processorRef;
    Zanders::LookAndFeel looks;
    Zanders::Draw::PlateCache plate;
    Zanders::ThemeSwitch themeSwitch;
    juce::TooltipWindow tooltips { this, 700 };

    PianoRoll pianoRoll;
    juce::Slider depth;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> depthAttachment;
    std::array<std::unique_ptr<SmallKnob>, 6> knobs;
    CcWindow ccWindow;
    juce::TextButton invertKey;
    juce::TextButton resetKey;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> invertAttachment;
    bool resetDown = false;

    struct Layout
    {
        juce::Rectangle<int> header;
        juce::Rectangle<int> labels;
        juce::Rectangle<int> sendLabel;
        float dividerX = 0.0f;
        float dividerTop = 0.0f;
        float dividerBottom = 0.0f;
    } layout;

    float uiScale = 1.0f;
    juce::String shownOutput;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PlotTwistAudioProcessorEditor)
};
