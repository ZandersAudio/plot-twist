#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace PlotTwist
{
    enum class SurpriseBand
    {
        low,
        mid,
        high
    };

    inline SurpriseBand bandFor (float surprise) noexcept
    {
        if (surprise >= 0.85f)
            return SurpriseBand::high;
        if (surprise >= 0.6f)
            return SurpriseBand::mid;
        return SurpriseBand::low;
    }

    inline float ledLevel (float intensity) noexcept
    {
        if (intensity <= 0.0f)
            return 0.0f;
        return std::min (1.0f, 0.2f + 1.6f * intensity);
    }

    class PianoRollModel
    {
    public:
        static constexpr int noteCapacity = 512;
        static constexpr int curveCapacity = 8192;
        static constexpr double groupWindow = 0.030;
        static constexpr double defaultSpan = 8.0;
        static constexpr int minimumRange = 24;

        struct Note
        {
            int pitch = 0;
            double onset = 0.0;
            double release = -1.0;
            float surprise = 0.0f;
            bool melody = false;
        };

        struct CurvePoint
        {
            double time = 0.0;
            float value = 0.0f;
        };

        void clear() noexcept
        {
            noteCount = 0;
            noteHead = 0;
            curveCount = 0;
            curveHead = 0;
            low = 48.0f;
            high = 72.0f;
        }

        void noteOn (int pitch, double time) noexcept
        {
            auto& n = notes[(size_t) noteHead];
            n = { pitch, time, -1.0, 0.0f, false };
            noteHead = (noteHead + 1) % noteCapacity;
            noteCount = std::min (noteCount + 1, noteCapacity);
        }

        void noteOff (int pitch, double time) noexcept
        {
            for (int i = 0; i < noteCount; ++i)
            {
                auto& n = noteAt (i);
                if (n.pitch == pitch && n.release < 0.0 && n.onset <= time)
                {
                    n.release = time;
                    return;
                }
            }
        }

        void melody (int pitch, double onset, float surprise) noexcept
        {
            Note* chosen = nullptr;
            for (int i = 0; i < noteCount; ++i)
            {
                auto& n = noteAt (i);
                if (std::abs (n.onset - onset) > groupWindow)
                {
                    if (n.onset < onset - groupWindow)
                        break;
                    continue;
                }
                if (n.pitch == pitch && chosen == nullptr)
                    chosen = &n;
                else
                    n.melody = false;
            }
            if (chosen != nullptr)
            {
                chosen->melody = true;
                chosen->surprise = surprise;
            }
        }

        void addCurvePoint (double time, float value) noexcept
        {
            curve[(size_t) curveHead] = { time, value };
            curveHead = (curveHead + 1) % curveCapacity;
            curveCount = std::min (curveCount + 1, curveCapacity);
        }

        int numNotes() const noexcept { return noteCount; }
        const Note& noteAt (int newestFirst) const noexcept { return notes[(size_t) index (noteHead, newestFirst, noteCapacity)]; }
        Note& noteAt (int newestFirst) noexcept { return notes[(size_t) index (noteHead, newestFirst, noteCapacity)]; }

        int numCurvePoints() const noexcept { return curveCount; }
        const CurvePoint& curveAt (int newestFirst) const noexcept { return curve[(size_t) index (curveHead, newestFirst, curveCapacity)]; }

        void fitPitchRange (double now, double span, float smoothing) noexcept
        {
            int lo = 128;
            int hi = -1;
            for (int i = 0; i < noteCount; ++i)
            {
                const auto& n = noteAt (i);
                const double end = n.release < 0.0 ? now : n.release;
                if (end < now - span)
                    continue;
                lo = std::min (lo, n.pitch);
                hi = std::max (hi, n.pitch);
            }
            if (hi < 0)
                return;
            float targetLow = (float) lo - 2.0f;
            float targetHigh = (float) hi + 2.0f;
            if (targetHigh - targetLow < (float) minimumRange)
            {
                const float mid = 0.5f * (targetLow + targetHigh);
                targetLow = mid - 0.5f * (float) minimumRange;
                targetHigh = mid + 0.5f * (float) minimumRange;
            }
            const float k = std::clamp (smoothing, 0.0f, 1.0f);
            low += (targetLow - low) * k;
            high += (targetHigh - high) * k;
        }

        float lowPitch() const noexcept { return low; }
        float highPitch() const noexcept { return high; }

        static float timeToX (double time, double now, double span, float left, float width) noexcept
        {
            return left + width * (float) (1.0 - (now - time) / span);
        }

        float pitchToY (float pitch, float top, float height) const noexcept
        {
            const float range = std::max (1.0f, high - low);
            return top + height * (1.0f - (pitch - low) / range);
        }

        float rowHeight (float height) const noexcept { return height / std::max (1.0f, high - low); }

    private:
        static int index (int head, int newestFirst, int capacity) noexcept
        {
            return ((head - 1 - newestFirst) % capacity + capacity) % capacity;
        }

        std::array<Note, noteCapacity> notes {};
        std::array<CurvePoint, curveCapacity> curve {};
        int noteCount = 0;
        int noteHead = 0;
        int curveCount = 0;
        int curveHead = 0;
        float low = 48.0f;
        float high = 72.0f;
    };
}
