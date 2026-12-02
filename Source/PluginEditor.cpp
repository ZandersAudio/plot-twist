#include "PluginEditor.h"

using namespace PlotTwist;

namespace
{
    constexpr float panelPad = 26.0f;

    juce::Font wordmarkFont (float s) { return Zanders::Fonts::legend (17.0f * s, true, 0.04f); }

    constexpr std::array<Params::Id, 6> knobOrder { Params::Id::curve, Params::Id::attack, Params::Id::hold,
                                                    Params::Id::release, Params::Id::memory, Params::Id::blend };
}

PlotTwistAudioProcessorEditor::PlotTwistAudioProcessorEditor (PlotTwistAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processorRef (p),
      pianoRoll (p),
      ccWindow (p)
{
    setLookAndFeel (&looks);
    Zanders::ThemeManager::get().reloadSavedMode();
    Zanders::ThemeManager::get().addListener (this);

    themeSwitch.setComponentID ("theme");
    addAndMakeVisible (themeSwitch);

    pianoRoll.setComponentID ("pianoRoll");
    addAndMakeVisible (pianoRoll);

    const auto& depthSpec = Params::spec (Params::Id::depth);
    depth.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    depth.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
    depth.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    depth.setMouseDragSensitivity (220);
    depth.setName (depthSpec.name);
    depth.setTitle (depthSpec.name);
    depth.setTooltip (depthSpec.tooltip);
    depth.setPaintingIsUnclipped (true);
    Zanders::LookAndFeel::setDial (depth, true);
    depthAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.getState(), depthSpec.paramId, depth);
    depth.setDoubleClickReturnValue (true, depthSpec.defaultValue);
    depth.setComponentID ("depth");
    addAndMakeVisible (depth);

    for (size_t i = 0; i < knobs.size(); ++i)
    {
        knobs[i] = std::make_unique<SmallKnob> (p, knobOrder[i], looks);
        knobs[i]->setComponentID (Params::spec (knobOrder[i]).paramId);
        addAndMakeVisible (*knobs[i]);
    }

    ccWindow.setComponentID ("ccNumber");
    addAndMakeVisible (ccWindow);

    const auto& invertSpec = Params::spec (Params::Id::invert);
    invertKey.setButtonText (invertSpec.legend);
    invertKey.setTooltip (invertSpec.tooltip);
    invertKey.setClickingTogglesState (true);
    invertKey.setPaintingIsUnclipped (true);
    invertKey.setComponentID ("invert");
    invertAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.getState(), invertSpec.paramId, invertKey);
    addAndMakeVisible (invertKey);

    const auto& resetSpec = Params::spec (Params::Id::reset);
    resetKey.setButtonText (resetSpec.legend);
    resetKey.setTooltip (resetSpec.tooltip);
    resetKey.setPaintingIsUnclipped (true);
    resetKey.setComponentID ("reset");
    resetKey.onStateChange = [this]
    {
        const bool down = resetKey.isDown();
        if (down == resetDown)
            return;
        resetDown = down;
        resetKey.setToggleState (down, juce::dontSendNotification);
        auto& param = processorRef.parameter (Params::Id::reset);
        if (down)
            param.beginChangeGesture();
        param.setValueNotifyingHost (down ? 1.0f : 0.0f);
        if (! down)
            param.endChangeGesture();
    };
    addAndMakeVisible (resetKey);

    setOpaque (true);
    setResizable (true, true);
    if (auto* constrainer = getConstrainer())
        constrainer->setFixedAspectRatio ((double) designWidth / (double) designHeight);
    setResizeLimits ((int) designWidth, (int) designHeight, (int) (designWidth * 2.0f), (int) (designHeight * 2.0f));
    setSize ((int) designWidth, (int) designHeight);
    startTimerHz (60);
}

PlotTwistAudioProcessorEditor::~PlotTwistAudioProcessorEditor()
{
    stopTimer();
    if (auto* themes = Zanders::ThemeManager::getInstanceWithoutCreating())
        themes->removeListener (this);
    if (resetDown)
        processorRef.parameter (Params::Id::reset).setValueNotifyingHost (0.0f);
    setLookAndFeel (nullptr);
}

SmallKnob& PlotTwistAudioProcessorEditor::getKnob (Params::Id id)
{
    for (auto& k : knobs)
        if (k->parameterId() == id)
            return *k;
    return *knobs.front();
}

void PlotTwistAudioProcessorEditor::themeChanged()
{
    looks.applyTheme();
    sendLookAndFeelChange();
    repaint();
}

juce::String PlotTwistAudioProcessorEditor::outputText() const
{
    return "LAST " + juce::String (Params::format (Params::Id::surprise, processorRef.getLastSurprise()))
         + "   OUT " + juce::String (Params::format (Params::Id::surprise, processorRef.getOutput()));
}

void PlotTwistAudioProcessorEditor::timerCallback()
{
    pianoRoll.pull();
    pianoRoll.repaint();
    ccWindow.refresh();
    if (const auto text = outputText(); text != shownOutput)
    {
        shownOutput = text;
        repaint (layout.labels);
    }
}

void PlotTwistAudioProcessorEditor::paint (juce::Graphics& g)
{
    const auto& t = Zanders::theme();
    const float s = uiScale;
    g.fillAll (t.plate.edge);
    plate.draw (g, getLocalBounds(), t, s);
    paintHeader (g, s);
    paintReadouts (g, s);
    Zanders::Draw::engravedLineV (g, layout.dividerX, layout.dividerTop, layout.dividerBottom, t, s);
}

void PlotTwistAudioProcessorEditor::paintHeader (juce::Graphics& g, float s) const
{
    const auto& t = Zanders::theme();
    const auto area = layout.header.toFloat();
    const auto font = wordmarkFont (s);
    g.setFont (font);
    const juce::String house ("ZANDERS ");
    Zanders::Draw::engravedText (g, house, area, juce::Justification::centredLeft, t.ink.strong, t, s);
    Zanders::Draw::engravedText (g, "PlotTwist", area.withTrimmedLeft (Zanders::Fonts::width (font, house)),
                                 juce::Justification::centredLeft, t.ink.brand, t, s);
}

void PlotTwistAudioProcessorEditor::paintReadouts (juce::Graphics& g, float s) const
{
    const auto& t = Zanders::theme();
    const auto labels = layout.labels.toFloat();
    g.setFont (Zanders::Fonts::legend (11.0f * s, true, 0.16f));
    Zanders::Draw::engravedText (g, "SURPRISE", labels, juce::Justification::centredLeft, t.ink.regular, t, s);
    g.setFont (Zanders::Fonts::readout (10.0f * s));
    Zanders::Draw::engravedText (g, outputText(), labels, juce::Justification::centredRight, t.ink.muted, t, s);

    g.setFont (Zanders::Fonts::legend (11.0f * s, true, 0.16f));
    Zanders::Draw::engravedText (g, "SEND", layout.sendLabel.toFloat(), juce::Justification::centredLeft, t.ink.regular, t, s);
}

void PlotTwistAudioProcessorEditor::resized()
{
    uiScale = (float) getWidth() / designWidth;
    const float s = uiScale;
    const auto px = [s] (float v) { return juce::roundToInt (v * s); };

    looks.setUiScale (s);
    pianoRoll.setUiScale (s);
    ccWindow.setUiScale (s);
    for (auto& k : knobs)
        k->setUiScale (s);

    auto area = getLocalBounds().reduced (px (panelPad));

    layout.header = area.removeFromTop (px (20.0f));
    themeSwitch.setBounds (juce::Rectangle<int> (px (41.0f), px (16.0f))
                               .withCentre ({ layout.header.getRight() - px (20.5f), layout.header.getCentreY() }));

    area.removeFromTop (px (14.0f));
    layout.labels = area.removeFromTop (px (14.0f));
    area.removeFromTop (px (6.0f));
    pianoRoll.setBounds (area.removeFromTop (px (150.0f)));
    area.removeFromTop (px (20.0f));

    auto controls = area;
    const auto dial = controls.removeFromLeft (px (164.0f));
    depth.setBounds (dial.withHeight (px (164.0f)));

    controls.removeFromLeft (px (14.0f));
    layout.dividerX = (float) controls.getX();
    layout.dividerTop = (float) controls.getY() + 4.0f * s;
    layout.dividerBottom = (float) controls.getBottom() - 4.0f * s;
    controls.removeFromLeft (px (14.0f));

    auto rowOne = controls.removeFromTop (px (78.0f));
    controls.removeFromTop (px (8.0f));
    auto rowTwo = controls.removeFromTop (px (78.0f));

    const int cell = rowOne.getWidth() / 4;
    for (size_t i = 0; i < 4; ++i)
        knobs[i]->setBounds (rowOne.removeFromLeft (cell));
    for (size_t i = 4; i < 6; ++i)
        knobs[i]->setBounds (rowTwo.removeFromLeft (cell));
    for (size_t i = 0; i < knobs.size(); ++i)
        knobs[i]->resized();

    rowTwo.removeFromLeft (px (8.0f));
    layout.sendLabel = rowTwo.removeFromTop (px (14.0f));
    rowTwo.removeFromTop (px (6.0f));
    ccWindow.setBounds (rowTwo.removeFromTop (px (18.0f)));
    rowTwo.removeFromTop (px (12.0f));
    auto keys = rowTwo.removeFromTop (px (18.0f));
    const int keyWidth = (keys.getWidth() - px (8.0f)) / 2;
    invertKey.setBounds (keys.removeFromLeft (keyWidth));
    keys.removeFromLeft (px (8.0f));
    resetKey.setBounds (keys.removeFromLeft (keyWidth));
}
