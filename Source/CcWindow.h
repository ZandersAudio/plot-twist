#pragma once

#include "PluginProcessor.h"
#include "Zanders/ZandersDraw.h"

class CcWindow final : public juce::Component,
                       public juce::SettableTooltipClient
{
public:
    explicit CcWindow (PlotTwistAudioProcessor& p) : processor (p)
    {
        setTitle ("CC number");
        setTooltip (PlotTwist::Params::spec (PlotTwist::Params::Id::ccNumber).tooltip);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void refresh()
    {
        if (const int v = value(); v != shown)
        {
            shown = v;
            repaint();
        }
    }

    void setUiScale (float s) noexcept { uiScale = s; }

    int value() const { return juce::roundToInt (processor.parameterValue (PlotTwist::Params::Id::ccNumber)); }

    void step (int delta)
    {
        setValue (value() + delta);
    }

    void setValue (int cc)
    {
        auto& p = processor.parameter (PlotTwist::Params::Id::ccNumber);
        const int clamped = juce::jlimit (1, 119, cc);
        p.beginChangeGesture();
        p.setValueNotifyingHost (p.convertTo0to1 ((float) clamped));
        p.endChangeGesture();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = Zanders::theme();
        const float s = uiScale;
        const auto r = getLocalBounds().toFloat();
        Zanders::Draw::recess (g, r, 3.0f * s, t.cut.window, t, s);

        const float zone = 1.05f * r.getHeight();
        const auto left = r.withWidth (zone);
        const auto right = r.withTrimmedLeft (r.getWidth() - zone);
        if (hover != Zone::none)
        {
            const auto lit = hover == Zone::previous ? left : hover == Zone::next ? right : r.reduced (zone, 0.0f);
            g.setColour (juce::Colours::white.withAlpha (pressed ? 0.08f : 0.05f));
            g.fillRoundedRectangle (lit, 3.0f * s);
        }

        chevron (g, left.getCentre(), true, hover == Zone::previous ? t.key.legend : t.cut.idle, s);
        chevron (g, right.getCentre(), false, hover == Zone::next ? t.key.legend : t.cut.idle, s);

        g.setFont (Zanders::Fonts::legend (11.0f * r.getHeight() / 18.0f, true, 0.12f));
        g.setColour (t.key.legend);
        g.drawText (PlotTwist::Params::format (PlotTwist::Params::Id::ccNumber, (float) value()),
                    r.reduced (zone, 0.0f), juce::Justification::centred, false);
    }

    void mouseMove (const juce::MouseEvent& e) override { setHover (zoneAt (e.position.x)); }
    void mouseExit (const juce::MouseEvent&) override { setHover (Zone::none); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        pressed = true;
        dragStart = value();
        if (zoneAt (e.position.x) == Zone::previous)
            step (-1);
        else if (zoneAt (e.position.x) == Zone::next)
            step (1);
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (zoneAt ((float) e.getMouseDownX()) == Zone::name)
            setValue (dragStart - e.getDistanceFromDragStartY() / juce::jmax (1, juce::roundToInt (4.0f * uiScale)));
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        pressed = false;
        repaint();
    }

    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
    {
        if (std::abs (wheel.deltaY) > 0.0f)
            step (wheel.deltaY > 0.0f ? 1 : -1);
    }

private:
    enum class Zone { none, previous, name, next };

    Zone zoneAt (float x) const
    {
        const float zone = 1.05f * (float) getHeight();
        if (x < zone)
            return Zone::previous;
        if (x > (float) getWidth() - zone)
            return Zone::next;
        return Zone::name;
    }

    void setHover (Zone z)
    {
        if (z == hover)
            return;
        hover = z;
        repaint();
    }

    static void chevron (juce::Graphics& g, juce::Point<float> c, bool pointsLeft, juce::Colour colour, float s)
    {
        juce::Path p;
        const float w = 4.0f * s;
        const float h = 8.0f * s;
        const float dir = pointsLeft ? 1.0f : -1.0f;
        p.startNewSubPath (c.x + dir * w * 0.5f, c.y - h * 0.5f);
        p.lineTo (c.x - dir * w * 0.5f, c.y);
        p.lineTo (c.x + dir * w * 0.5f, c.y + h * 0.5f);
        g.setColour (colour);
        g.strokePath (p, juce::PathStrokeType (1.5f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    PlotTwistAudioProcessor& processor;
    Zone hover = Zone::none;
    bool pressed = false;
    int dragStart = 20;
    int shown = -1;
    float uiScale = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CcWindow)
};
