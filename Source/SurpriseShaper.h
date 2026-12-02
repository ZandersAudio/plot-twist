#pragma once

#include <algorithm>
#include <cmath>

namespace PlotTwist
{
    struct ShaperSettings
    {
        float depth = 1.0f;
        float curve = 0.0f;
        float attackMs = 5.0f;
        float holdMs = 100.0f;
        float releaseMs = 400.0f;
        bool invert = false;
    };

    inline float applyCurve (float x, float curve) noexcept
    {
        x = std::clamp (x, 0.0f, 1.0f);
        const float k = 6.0f * std::clamp (curve, 0.0f, 1.0f);
        if (k < 1.0e-4f)
            return x;
        return (std::exp (k * x) - 1.0f) / (std::exp (k) - 1.0f);
    }

    class SurpriseShaper
    {
    public:
        void prepare (double newSampleRate) noexcept
        {
            sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
            reset();
        }

        void reset() noexcept
        {
            envelope = 0.0f;
            target = 0.0f;
            holdLeft = 0.0;
        }

        void setSettings (const ShaperSettings& s) noexcept { settings = s; }
        const ShaperSettings& getSettings() const noexcept { return settings; }

        float peakFor (float surprise) const noexcept
        {
            const float s = std::clamp (surprise, 0.0f, 1.0f);
            return applyCurve (settings.invert ? 1.0f - s : s, settings.curve);
        }

        void trigger (float surprise) noexcept
        {
            target = peakFor (surprise);
            holdLeft = (double) std::max (0.0f, settings.holdMs) * 0.001 * sampleRate;
        }

        void advance (int numSamples) noexcept
        {
            if (numSamples <= 0)
                return;
            int remaining = numSamples;
            if (holdLeft > 0.0)
            {
                const int held = (int) std::min ((double) remaining, std::ceil (holdLeft));
                glide (held);
                holdLeft -= held;
                remaining -= held;
                if (holdLeft <= 0.0)
                {
                    holdLeft = 0.0;
                    target = 0.0f;
                }
            }
            else
            {
                target = 0.0f;
            }
            glide (remaining);
        }

        float envelopeValue() const noexcept { return envelope; }
        float output() const noexcept { return std::clamp (settings.depth * envelope, 0.0f, 1.0f); }

    private:
        void glide (int samples) noexcept
        {
            if (samples <= 0)
                return;
            const float ms = target > envelope ? settings.attackMs : settings.releaseMs;
            if (ms <= 0.0f)
            {
                envelope = target;
                return;
            }
            const double tau = (double) ms * 0.001 * sampleRate;
            const float k = (float) (1.0 - std::exp (-(double) samples / tau));
            envelope += (target - envelope) * k;
            if (std::abs (target - envelope) < 1.0e-5f)
                envelope = target;
        }

        ShaperSettings settings;
        double sampleRate = 44100.0;
        float envelope = 0.0f;
        float target = 0.0f;
        double holdLeft = 0.0;
    };
}
