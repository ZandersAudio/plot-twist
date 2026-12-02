#pragma once

#include <array>
#include <cmath>
#include <cstdio>
#include <string>

namespace PlotTwist::Params
{
    enum class Id
    {
        depth,
        curve,
        attack,
        hold,
        release,
        memory,
        blend,
        ccNumber,
        invert,
        reset,
        surprise
    };

    enum class Kind
    {
        percent,
        milliseconds,
        notes,
        controller,
        toggle,
        momentary,
        output
    };

    struct Spec
    {
        Id id;
        const char* paramId;
        const char* name;
        const char* legend;
        Kind kind;
        float minimum;
        float maximum;
        float defaultValue;
        float centre;
        const char* tooltip;
    };

    inline constexpr int count = 11;

    inline constexpr std::array<Spec, count> specs { {
        { Id::depth, "depth", "Depth", "DEPTH", Kind::percent, 0.0f, 1.0f, 1.0f, 0.5f,
          "How far the surprise signal moves: 100% uses the full CC and parameter range." },
        { Id::curve, "curve", "Curve", "CURVE", Kind::percent, 0.0f, 1.0f, 0.0f, 0.5f,
          "0% is linear. Turning it up makes the response exponential, so only the biggest surprises get through." },
        { Id::attack, "attack", "Attack", "ATTACK", Kind::milliseconds, 0.0f, 1000.0f, 5.0f, 60.0f,
          "How quickly the signal rises to a new note's surprise." },
        { Id::hold, "hold", "Hold", "HOLD", Kind::milliseconds, 0.0f, 2000.0f, 100.0f, 250.0f,
          "How long a note's surprise is held, from its onset, before the signal starts to fall." },
        { Id::release, "release", "Release", "RELEASE", Kind::milliseconds, 10.0f, 5000.0f, 400.0f, 500.0f,
          "How slowly the signal falls back to zero after the hold." },
        { Id::memory, "memory", "Memory", "MEMORY", Kind::notes, 8.0f, 1024.0f, 128.0f, 128.0f,
          "How fast the short-term model forgets: what it learned fades to half after this many notes." },
        { Id::blend, "blend", "Blend", "BLEND", Kind::percent, 0.0f, 1.0f, 0.5f, 0.5f,
          "0% predicts from this session only, 100% from the bundled song corpus only." },
        { Id::ccNumber, "ccNumber", "CC Number", "CC", Kind::controller, 1.0f, 119.0f, 20.0f, 60.0f,
          "The MIDI controller number the surprise signal is sent on." },
        { Id::invert, "invert", "Invert", "INVERT", Kind::toggle, 0.0f, 1.0f, 0.0f, 0.5f,
          "Flips each note's surprise, so the predictable notes move the signal instead." },
        { Id::reset, "reset", "Reset Model", "RESET", Kind::momentary, 0.0f, 1.0f, 0.0f, 0.5f,
          "Forgets everything the short-term model has learned in this session." },
        { Id::surprise, "surprise", "Surprise", "SURPRISE", Kind::output, 0.0f, 1.0f, 0.0f, 0.5f,
          "The surprise signal itself, for hosts that can modulate from a plug-in's parameter. Don't automate it." },
    } };

    inline constexpr const Spec& spec (Id id) noexcept { return specs[(size_t) id]; }

    inline std::string format (Id id, float value)
    {
        const auto& s = spec (id);
        char text[32] {};
        switch (s.kind)
        {
            case Kind::percent:
            case Kind::output:
                std::snprintf (text, sizeof (text), "%d%%", (int) std::lround (value * 100.0f));
                break;
            case Kind::milliseconds:
                if (value < 999.5f)
                    std::snprintf (text, sizeof (text), "%d ms", (int) std::lround (value));
                else
                    std::snprintf (text, sizeof (text), "%.2f s", (double) value / 1000.0);
                break;
            case Kind::notes:
                std::snprintf (text, sizeof (text), "%d NOTES", (int) std::lround (value));
                break;
            case Kind::controller:
                std::snprintf (text, sizeof (text), "CC %d", (int) std::lround (value));
                break;
            case Kind::toggle:
            case Kind::momentary:
                std::snprintf (text, sizeof (text), "%s", value >= 0.5f ? "ON" : "OFF");
                break;
        }
        return text;
    }
}
