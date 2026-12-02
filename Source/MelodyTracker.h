#pragma once

#include "SurpriseEngine.h"

namespace PlotTwist
{
    class MelodyTracker
    {
    public:
        static constexpr double chordWindowSeconds = 0.030;

        struct Event
        {
            bool isMelody = false;
            bool replacesEarlier = false;
            int pitch = 0;
            double onset = 0.0;
            SurpriseResult result;
        };

        explicit MelodyTracker (SurpriseEngine& e) noexcept : engine (e) {}

        Event noteOn (int pitch, double time) noexcept
        {
            Event ev;
            if (pending && time - pendingOnset <= chordWindowSeconds)
            {
                if (pitch <= pendingPitch)
                    return ev;
                pendingPitch = pitch;
                ev.replacesEarlier = true;
            }
            else
            {
                flush();
                pending = true;
                pendingPitch = pitch;
                pendingOnset = time;
            }
            ev.isMelody = true;
            ev.pitch = pendingPitch;
            ev.onset = pendingOnset;
            ev.result = engine.predict (pendingPitch, pendingOnset);
            return ev;
        }

        void flush() noexcept
        {
            if (! pending)
                return;
            engine.commit (pendingPitch, pendingOnset);
            pending = false;
        }

        void reset() noexcept { pending = false; }

        bool hasPending() const noexcept { return pending; }

    private:
        SurpriseEngine& engine;
        bool pending = false;
        int pendingPitch = 0;
        double pendingOnset = 0.0;
    };
}
