#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace PlotTwist
{
    namespace Viewpoint
    {
        inline constexpr int maxInterval = 24;
        inline constexpr int intervalSymbols = 2 * maxInterval + 1;
        inline constexpr int degreeSymbols = 12;
        inline constexpr int ioiSteps = 3;
        inline constexpr int maxIoiBin = 9;
        inline constexpr int ioiSymbols = 2 * maxIoiBin + 1;

        inline int interval (int fromPitch, int toPitch) noexcept
        {
            return std::clamp (toPitch - fromPitch, -maxInterval, maxInterval) + maxInterval;
        }

        inline int degree (int pitch, int tonic) noexcept
        {
            return (((pitch - tonic) % 12) + 12) % 12;
        }

        inline int ioiRatio (double ioi, double previousIoi) noexcept
        {
            if (ioi <= 0.0 || previousIoi <= 0.0)
                return maxIoiBin;
            const auto bin = (int) std::lround ((double) ioiSteps * std::log2 (ioi / previousIoi));
            return std::clamp (bin, -maxIoiBin, maxIoiBin) + maxIoiBin;
        }
    }

    struct NoteHistory
    {
        static constexpr int capacity = 8;

        std::array<int, capacity> pitch {};
        std::array<double, capacity> onset {};
        int count = 0;

        void clear() noexcept { count = 0; }

        void push (int p, double t) noexcept
        {
            for (int i = capacity - 1; i > 0; --i)
            {
                pitch[(size_t) i] = pitch[(size_t) (i - 1)];
                onset[(size_t) i] = onset[(size_t) (i - 1)];
            }
            pitch[0] = p;
            onset[0] = t;
            count = std::min (count + 1, capacity);
        }

        int intervalContext (int* out) const noexcept
        {
            const int n = std::max (0, count - 1);
            for (int i = 0; i < n; ++i)
                out[i] = Viewpoint::interval (pitch[(size_t) (i + 1)], pitch[(size_t) i]);
            return n;
        }

        int degreeContext (int tonic, int* out) const noexcept
        {
            for (int i = 0; i < count; ++i)
                out[i] = Viewpoint::degree (pitch[(size_t) i], tonic);
            return count;
        }

        double lastIoi() const noexcept { return count >= 2 ? onset[0] - onset[1] : 0.0; }

        int ioiContext (int* out) const noexcept
        {
            const int n = std::max (0, count - 2);
            for (int i = 0; i < n; ++i)
                out[i] = Viewpoint::ioiRatio (onset[(size_t) i] - onset[(size_t) (i + 1)],
                                              onset[(size_t) (i + 1)] - onset[(size_t) (i + 2)]);
            return n;
        }
    };

    struct NoteSymbols
    {
        bool hasInterval = false;
        bool hasIoi = false;
        int interval = 0;
        int degree = 0;
        int ioi = 0;
        std::array<int, NoteHistory::capacity> intervalContext {};
        std::array<int, NoteHistory::capacity> degreeContext {};
        std::array<int, NoteHistory::capacity> ioiContext {};
        int intervalAvailable = 0;
        int degreeAvailable = 0;
        int ioiAvailable = 0;

        static NoteSymbols make (const NoteHistory& history, int tonic, int pitch, double onset) noexcept
        {
            NoteSymbols s;
            s.hasInterval = history.count >= 1;
            s.hasIoi = history.count >= 2;
            s.degree = Viewpoint::degree (pitch, tonic);
            s.degreeAvailable = history.degreeContext (tonic, s.degreeContext.data());
            if (s.hasInterval)
            {
                s.interval = Viewpoint::interval (history.pitch[0], pitch);
                s.intervalAvailable = history.intervalContext (s.intervalContext.data());
            }
            if (s.hasIoi)
            {
                s.ioi = Viewpoint::ioiRatio (onset - history.onset[0], history.lastIoi());
                s.ioiAvailable = history.ioiContext (s.ioiContext.data());
            }
            return s;
        }
    };
}
