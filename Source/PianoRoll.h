#pragma once

#include "PianoRollModel.h"
#include "PluginProcessor.h"
#include "Zanders/ZandersDraw.h"

#include <array>

class PianoRoll final : public juce::Component,
                        public juce::SettableTooltipClient
{
public:
    explicit PianoRoll (PlotTwistAudioProcessor& p) : processor (p)
    {
        setTitle ("Piano roll");
        setTooltip ("The last eight seconds of notes, coloured by how surprising each one was, with the surprise signal drawn over them. Grey notes are chord notes under the melody.");
        setInterceptsMouseClicks (true, false);
    }

    void setUiScale (float s) noexcept { uiScale = s; }

    PlotTwist::PianoRollModel& model() noexcept { return roll; }

    void pull()
    {
        std::array<PlotTwistAudioProcessor::VisualEvent, 256> events;
        for (int n = processor.readVisualEvents (events.data(), (int) events.size()); n > 0;
             n = processor.readVisualEvents (events.data(), (int) events.size()))
        {
            for (int i = 0; i < n; ++i)
            {
                const auto& e = events[(size_t) i];
                using Type = PlotTwistAudioProcessor::VisualEvent::Type;
                if (e.type == Type::noteOn)
                    roll.noteOn (e.pitch, e.time);
                else if (e.type == Type::noteOff)
                    roll.noteOff (e.pitch, e.time);
                else
                    roll.melody (e.pitch, e.time, e.surprise);
            }
        }

        std::array<PlotTwistAudioProcessor::CurvePoint, 512> points;
        for (int n = processor.readCurve (points.data(), (int) points.size()); n > 0;
             n = processor.readCurve (points.data(), (int) points.size()))
            for (int i = 0; i < n; ++i)
                roll.addCurvePoint (points[(size_t) i].time, points[(size_t) i].value);

        now = processor.getClockSeconds();
        roll.fitPitchRange (now, PlotTwist::PianoRollModel::defaultSpan, 0.2f);
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = Zanders::theme();
        const float s = uiScale;
        const auto window = getLocalBounds().toFloat();
        Zanders::Draw::recess (g, window, 4.0f * s, t.cut.meterWindow, t, s, Zanders::Draw::CutStyle::meter);

        const auto plot = window.reduced (8.0f * s, 7.0f * s);
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (plot.toNearestInt());

        paintGrid (g, plot, t, s);
        paintNotes (g, plot, t, s);
        paintCurve (g, plot, t, s);
    }

private:
    static constexpr double span = PlotTwist::PianoRollModel::defaultSpan;

    juce::Colour colourFor (float surprise, const Zanders::Theme& t) const
    {
        switch (PlotTwist::bandFor (surprise))
        {
            case PlotTwist::SurpriseBand::high: return t.meter.high;
            case PlotTwist::SurpriseBand::mid:  return t.meter.mid;
            case PlotTwist::SurpriseBand::low:  break;
        }
        return t.meter.low;
    }

    void paintGrid (juce::Graphics& g, juce::Rectangle<float> plot, const Zanders::Theme& t, float s) const
    {
        g.setColour (t.cut.idle.withAlpha (0.12f));
        for (int pitch = (int) std::ceil (roll.lowPitch()); pitch <= (int) roll.highPitch(); ++pitch)
            if (pitch % 12 == 0)
                g.fillRect (juce::Rectangle (plot.getX(), roll.pitchToY ((float) pitch, plot.getY(), plot.getHeight()),
                                             plot.getWidth(), Zanders::Draw::hairline (s)));
        const double first = std::ceil (now - span);
        for (double second = first; second <= now; second += 1.0)
        {
            const float x = PlotTwist::PianoRollModel::timeToX (second, now, span, plot.getX(), plot.getWidth());
            g.fillRect (juce::Rectangle (x, plot.getY(), Zanders::Draw::hairline (s), plot.getHeight()));
        }
    }

    void paintNotes (juce::Graphics& g, juce::Rectangle<float> plot, const Zanders::Theme& t, float s) const
    {
        const float row = juce::jmax (2.0f * s, roll.rowHeight (plot.getHeight()) - 1.0f * s);
        for (int i = roll.numNotes() - 1; i >= 0; --i)
        {
            const auto& n = roll.noteAt (i);
            const double end = n.release < 0.0 ? now : n.release;
            if (end < now - span)
                continue;
            const float x0 = PlotTwist::PianoRollModel::timeToX (n.onset, now, span, plot.getX(), plot.getWidth());
            const float x1 = PlotTwist::PianoRollModel::timeToX (end, now, span, plot.getX(), plot.getWidth());
            const float y = roll.pitchToY ((float) n.pitch + 0.5f, plot.getY(), plot.getHeight()) - row * 0.5f;
            const auto bar = juce::Rectangle (x0, y, juce::jmax (3.0f * s, x1 - x0), row);

            if (! n.melody)
            {
                g.setColour (t.meter.lowOff);
                g.fillRoundedRectangle (bar, 1.0f * s);
                continue;
            }

            const auto colour = colourFor (n.surprise, t);
            const float level = PlotTwist::ledLevel (juce::jmax (0.05f, n.surprise));
            g.setColour (colour.withAlpha (0.22f * level));
            g.fillRoundedRectangle (bar.expanded (2.0f * s), 3.0f * s);
            g.setColour (colour.withAlpha (level));
            g.fillRoundedRectangle (bar, 1.0f * s);
        }
    }

    void paintCurve (juce::Graphics& g, juce::Rectangle<float> plot, const Zanders::Theme& t, float s) const
    {
        juce::Path path;
        bool started = false;
        for (int i = roll.numCurvePoints() - 1; i >= 0; --i)
        {
            const auto& p = roll.curveAt (i);
            if (p.time < now - span - 0.1)
                continue;
            const float x = PlotTwist::PianoRollModel::timeToX (p.time, now, span, plot.getX(), plot.getWidth());
            const float y = plot.getBottom() - p.value * plot.getHeight();
            if (! started)
                path.startNewSubPath (x, y);
            else
                path.lineTo (x, y);
            started = true;
        }
        if (! started)
            return;
        g.setColour (t.key.legend);
        g.strokePath (path, juce::PathStrokeType (1.5f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    PlotTwistAudioProcessor& processor;
    PlotTwist::PianoRollModel roll;
    double now = 0.0;
    float uiScale = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PianoRoll)
};
