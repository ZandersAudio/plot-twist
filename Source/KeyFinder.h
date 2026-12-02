#pragma once

#include <array>
#include <cmath>

namespace PlotTwist
{
    struct Key
    {
        int tonic = 0;
        bool minor = false;
        float correlation = 0.0f;
    };

    class KeyFinder
    {
    public:
        static Key estimate (const std::array<float, 12>& histogram) noexcept
        {
            static constexpr std::array<float, 12> major { 6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f,
                                                           2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f };
            static constexpr std::array<float, 12> minor { 6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f,
                                                           2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f };
            Key best;
            best.correlation = -2.0f;
            for (int mode = 0; mode < 2; ++mode)
            {
                const auto& profile = mode == 0 ? major : minor;
                for (int tonic = 0; tonic < 12; ++tonic)
                {
                    const float r = correlate (histogram, profile, tonic);
                    if (r > best.correlation)
                        best = { tonic, mode == 1, r };
                }
            }
            if (best.correlation < -1.0f)
                best = {};
            return best;
        }

        void setHalfLife (float notes) noexcept { decay = notes > 0.0f ? std::exp2 (-1.0f / notes) : 1.0f; }

        void reset() noexcept
        {
            histogram.fill (0.0f);
            seen = 0;
        }

        void add (int pitch, float weight = 1.0f) noexcept
        {
            for (auto& h : histogram)
                h *= decay;
            histogram[(size_t) (((pitch % 12) + 12) % 12)] += weight;
            ++seen;
        }

        Key estimate() const noexcept { return estimate (histogram); }

        float confidence() const noexcept
        {
            const auto key = estimate();
            const float notes = seen >= 8 ? 1.0f : (float) seen / 8.0f;
            return notes * (key.correlation > 0.0f ? key.correlation : 0.0f);
        }

        int notesSeen() const noexcept { return seen; }
        const std::array<float, 12>& getHistogram() const noexcept { return histogram; }

    private:
        static float correlate (const std::array<float, 12>& h, const std::array<float, 12>& profile, int tonic) noexcept
        {
            float meanH = 0.0f;
            float meanP = 0.0f;
            for (int i = 0; i < 12; ++i)
            {
                meanH += h[(size_t) i];
                meanP += profile[(size_t) i];
            }
            meanH /= 12.0f;
            meanP /= 12.0f;
            float num = 0.0f;
            float dh = 0.0f;
            float dp = 0.0f;
            for (int i = 0; i < 12; ++i)
            {
                const float a = h[(size_t) ((i + tonic) % 12)] - meanH;
                const float b = profile[(size_t) i] - meanP;
                num += a * b;
                dh += a * a;
                dp += b * b;
            }
            if (dh <= 1.0e-9f || dp <= 1.0e-9f)
                return -3.0f;
            return num / std::sqrt (dh * dp);
        }

        std::array<float, 12> histogram {};
        float decay = std::exp2 (-1.0f / 24.0f);
        int seen = 0;
    };
}
