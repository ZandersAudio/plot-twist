#pragma once

#include "KeyFinder.h"
#include "LongTermModel.h"
#include "PpmModel.h"
#include "Viewpoints.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace PlotTwist
{
    template <int A>
    inline void combineGeometric (Distribution<A>& out, const Distribution<A>* const* parts, const float* weights, int count) noexcept
    {
        float weightSum = 0.0f;
        for (int i = 0; i < count; ++i)
            weightSum += weights[i];
        if (weightSum <= 0.0f)
        {
            out.setUniform();
            return;
        }
        for (int s = 0; s < A; ++s)
        {
            double logP = 0.0;
            for (int i = 0; i < count; ++i)
                if (weights[i] > 0.0f)
                    logP += (double) weights[i] * std::log (std::max (1.0e-12, (double) parts[i]->p[(size_t) s]));
            out.p[(size_t) s] = (float) std::exp (logP / (double) weightSum);
        }
        out.normalise();
    }

    template <int A>
    inline void combineArithmetic (Distribution<A>& out, const Distribution<A>* const* parts, const float* weights, int count) noexcept
    {
        float weightSum = 0.0f;
        for (int i = 0; i < count; ++i)
            weightSum += weights[i];
        if (weightSum <= 0.0f)
        {
            out.setUniform();
            return;
        }
        for (int s = 0; s < A; ++s)
        {
            float p = 0.0f;
            for (int i = 0; i < count; ++i)
                p += weights[i] * parts[i]->p[(size_t) s];
            out.p[(size_t) s] = p / weightSum;
        }
    }

    inline float entropyWeight (float relativeEntropy, float bias) noexcept
    {
        return std::pow (std::max (relativeEntropy, 0.05f), -bias);
    }

    struct SurpriseResult
    {
        float surprise = 0.0f;
        float pitchBits = 0.0f;
        float onsetBits = 0.0f;
        bool hasOnset = false;
    };

    class SurpriseEngine
    {
    public:
        static constexpr int shortTermOrder = 5;
        static constexpr double phraseGapSeconds = 4.0;
        static constexpr float combinationBias = 1.0f;
        static constexpr float fullScaleBits = 12.0f;
        static constexpr float defaultMemoryNotes = 128.0f;
        static constexpr float defaultBlend = 0.5f;

        SurpriseEngine()
            : longTerm (&LongTermModel::shared()),
              intervalStm (shortTermOrder, 12),
              degreeStm (shortTermOrder, 11),
              ioiStm (shortTermOrder, 11)
        {
            setMemory (defaultMemoryNotes);
            reset();
        }

        void setMemory (float halfLifeNotes) noexcept
        {
            intervalStm.setHalfLife (halfLifeNotes);
            degreeStm.setHalfLife (halfLifeNotes);
            ioiStm.setHalfLife (halfLifeNotes);
        }

        void setBlend (float longTermShare) noexcept { blend = std::clamp (longTermShare, 0.0f, 1.0f); }
        float getBlend() const noexcept { return blend; }

        void reset() noexcept
        {
            intervalStm.clear();
            degreeStm.clear();
            ioiStm.clear();
            history.clear();
            keyFinder.reset();
            notes = 0;
        }

        int notesHeard() const noexcept { return notes; }
        Key currentKey() const noexcept { return keyFinder.estimate(); }

        SurpriseResult predict (int pitch, double onsetSeconds) const noexcept
        {
            const auto& h = phraseFor (onsetSeconds);
            const auto key = keyFinder.estimate();
            const auto s = NoteSymbols::make (h, key.tonic, pitch, onsetSeconds);

            Distribution<Viewpoint::degreeSymbols> degree;
            predictViewpoint (degreeStm, longTerm->degrees(), s.degreeContext.data(), s.degreeAvailable, degree);
            const float keyTrust = std::clamp (keyFinder.confidence(), 0.05f, 1.0f);

            SurpriseResult r;
            constexpr float pitchRange = (float) Viewpoint::intervalSymbols;
            if (s.hasInterval)
            {
                Distribution<Viewpoint::intervalSymbols> interval;
                predictViewpoint (intervalStm, longTerm->intervals(), s.intervalContext.data(), s.intervalAvailable, interval);

                Distribution<Viewpoint::intervalSymbols> degreeAsPitch;
                std::array<int, 12> perDegree {};
                const int previous = h.pitch[0];
                for (int i = 0; i < Viewpoint::intervalSymbols; ++i)
                    ++perDegree[(size_t) Viewpoint::degree (previous + i - Viewpoint::maxInterval, key.tonic)];
                for (int i = 0; i < Viewpoint::intervalSymbols; ++i)
                {
                    const auto d = (size_t) Viewpoint::degree (previous + i - Viewpoint::maxInterval, key.tonic);
                    degreeAsPitch.p[(size_t) i] = degree.p[d] / (float) perDegree[d];
                }

                const Distribution<Viewpoint::intervalSymbols>* parts[] { &interval, &degreeAsPitch };
                const float weights[] { entropyWeight (interval.relativeEntropy(), combinationBias),
                                        keyTrust * entropyWeight (degreeAsPitch.relativeEntropy(), combinationBias) };
                Distribution<Viewpoint::intervalSymbols> pitchDistribution;
                combineGeometric (pitchDistribution, parts, weights, 2);
                r.pitchBits = bits (pitchDistribution.p[(size_t) s.interval]);
            }
            else
            {
                r.pitchBits = bits (degree.p[(size_t) s.degree]) + std::log2 (pitchRange / 12.0f);
            }

            if (s.hasIoi)
            {
                Distribution<Viewpoint::ioiSymbols> ioi;
                predictViewpoint (ioiStm, longTerm->iois(), s.ioiContext.data(), s.ioiAvailable, ioi);
                r.onsetBits = bits (ioi.p[(size_t) s.ioi]);
                r.hasOnset = true;
            }

            r.surprise = std::clamp ((r.pitchBits + r.onsetBits) / fullScaleBits, 0.0f, 1.0f);
            return r;
        }

        void commit (int pitch, double onsetSeconds) noexcept
        {
            if (history.count > 0 && onsetSeconds - history.onset[0] > phraseGapSeconds)
                history.clear();
            const auto key = keyFinder.estimate();
            const auto s = NoteSymbols::make (history, key.tonic, pitch, onsetSeconds);
            degreeStm.update (s.degreeContext.data(), s.degreeAvailable, s.degree);
            if (s.hasInterval)
                intervalStm.update (s.intervalContext.data(), s.intervalAvailable, s.interval);
            if (s.hasIoi)
                ioiStm.update (s.ioiContext.data(), s.ioiAvailable, s.ioi);
            history.push (pitch, onsetSeconds);
            keyFinder.add (pitch);
            ++notes;
        }

    private:
        static float bits (float p) noexcept { return (float) -std::log2 (std::max (1.0e-12, (double) p)); }

        const NoteHistory& phraseFor (double onsetSeconds) const noexcept
        {
            if (history.count > 0 && onsetSeconds - history.onset[0] > phraseGapSeconds)
                return emptyHistory;
            return history;
        }

        template <int A>
        void predictViewpoint (const AdaptiveModel<A>& stm, const FrozenModel<A>& ltm, const int* context, int available,
                               Distribution<A>& out) const noexcept
        {
            Distribution<A> shortTerm;
            Distribution<A> longTermPrediction;
            stm.predict (context, available, shortTerm);
            ltm.predict (context, available, longTermPrediction);
            const Distribution<A>* parts[] { &shortTerm, &longTermPrediction };
            const float weights[] { (1.0f - blend) * entropyWeight (shortTerm.relativeEntropy(), combinationBias),
                                    blend * entropyWeight (longTermPrediction.relativeEntropy(), combinationBias) };
            combineArithmetic (out, parts, weights, 2);
        }

        const LongTermModel* longTerm;
        AdaptiveModel<Viewpoint::intervalSymbols> intervalStm;
        AdaptiveModel<Viewpoint::degreeSymbols> degreeStm;
        AdaptiveModel<Viewpoint::ioiSymbols> ioiStm;
        NoteHistory history;
        NoteHistory emptyHistory;
        KeyFinder keyFinder;
        float blend = defaultBlend;
        int notes = 0;
    };
}
