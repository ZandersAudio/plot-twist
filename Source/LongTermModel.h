#pragma once

#include "KeyFinder.h"
#include "LiederCorpus.h"
#include "PpmModel.h"
#include "Viewpoints.h"

#include <array>
#include <cstddef>
#include <vector>

namespace PlotTwist
{
    struct CorpusNote
    {
        int pitch = 0;
        int ioiTicks = 0;
    };

    template <typename Visitor>
    inline int forEachCorpusMelody (Visitor&& visit)
    {
        int melodies = 0;
        size_t i = 0;
        constexpr size_t size = sizeof (Corpus::data);
        std::vector<CorpusNote> notes;
        while (i + 1 < size)
        {
            const int n = (Corpus::data[i] << 8) | Corpus::data[i + 1];
            i += 2;
            if (n == 0 || i + (size_t) n * 3 > size)
                break;
            notes.clear();
            for (int k = 0; k < n; ++k, i += 3)
                notes.push_back ({ Corpus::data[i], (Corpus::data[i + 1] << 8) | Corpus::data[i + 2] });
            visit (notes);
            ++melodies;
        }
        return melodies;
    }

    inline Key melodyKey (const std::vector<CorpusNote>& notes)
    {
        std::array<float, 12> histogram {};
        for (size_t k = 0; k < notes.size(); ++k)
        {
            const int length = k + 1 < notes.size() ? notes[k + 1].ioiTicks : Corpus::ticksPerQuarter;
            histogram[(size_t) Viewpoint::degree (notes[k].pitch, 0)] += (float) length;
        }
        return KeyFinder::estimate (histogram);
    }

    class LongTermModel
    {
    public:
        static constexpr int maxOrder = 4;

        static const LongTermModel& shared()
        {
            static const LongTermModel model;
            return model;
        }

        const FrozenModel<Viewpoint::intervalSymbols>& intervals() const noexcept { return intervalModel; }
        const FrozenModel<Viewpoint::degreeSymbols>& degrees() const noexcept { return degreeModel; }
        const FrozenModel<Viewpoint::ioiSymbols>& iois() const noexcept { return ioiModel; }
        int melodies() const noexcept { return numMelodies; }

    private:
        LongTermModel()
        {
            FrozenModel<Viewpoint::intervalSymbols>::Builder intervalBuilder (maxOrder);
            FrozenModel<Viewpoint::degreeSymbols>::Builder degreeBuilder (maxOrder);
            FrozenModel<Viewpoint::ioiSymbols>::Builder ioiBuilder (maxOrder);

            numMelodies = forEachCorpusMelody ([&] (const std::vector<CorpusNote>& notes)
            {
                const int tonic = melodyKey (notes).tonic;
                NoteHistory history;
                double onset = 0.0;
                for (const auto& note : notes)
                {
                    onset += (double) note.ioiTicks / (double) Corpus::ticksPerQuarter;
                    const auto s = NoteSymbols::make (history, tonic, note.pitch, onset);
                    degreeBuilder.add (s.degreeContext.data(), s.degreeAvailable, s.degree);
                    if (s.hasInterval)
                        intervalBuilder.add (s.intervalContext.data(), s.intervalAvailable, s.interval);
                    if (s.hasIoi)
                        ioiBuilder.add (s.ioiContext.data(), s.ioiAvailable, s.ioi);
                    history.push (note.pitch, onset);
                }
            });

            intervalModel = intervalBuilder.build();
            degreeModel = degreeBuilder.build();
            ioiModel = ioiBuilder.build();
        }

        FrozenModel<Viewpoint::intervalSymbols> intervalModel;
        FrozenModel<Viewpoint::degreeSymbols> degreeModel;
        FrozenModel<Viewpoint::ioiSymbols> ioiModel;
        int numMelodies = 0;
    };
}
