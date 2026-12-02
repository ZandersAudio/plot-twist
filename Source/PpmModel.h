#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace PlotTwist
{
    inline constexpr int maxModelOrder = 7;

    inline std::uint64_t contextKey (const int* recentFirst, int order) noexcept
    {
        std::uint64_t key = (std::uint64_t) (order + 1);
        for (int i = 0; i < order; ++i)
            key |= (std::uint64_t) (recentFirst[i] & 0x7f) << (4 + 7 * i);
        return key;
    }

    template <int AlphabetSize>
    struct Distribution
    {
        std::array<float, AlphabetSize> p {};

        void setUniform() noexcept { p.fill (1.0f / (float) AlphabetSize); }

        void normalise() noexcept
        {
            float sum = 0.0f;
            for (auto v : p)
                sum += v;
            if (sum <= 0.0f)
            {
                setUniform();
                return;
            }
            for (auto& v : p)
                v /= sum;
        }

        float relativeEntropy() const noexcept
        {
            double h = 0.0;
            for (auto v : p)
                if (v > 0.0f)
                    h -= (double) v * std::log2 ((double) v);
            return (float) (h / std::log2 ((double) AlphabetSize));
        }
    };

    template <int AlphabetSize>
    inline void blendInterpolated (Distribution<AlphabetSize>& lower, const float* counts, float total, int distinct) noexcept
    {
        if (total <= 1.0e-6f || distinct <= 0)
            return;
        const float u = (float) distinct;
        const float norm = 1.0f / (total + u);
        for (int s = 0; s < AlphabetSize; ++s)
            lower.p[(size_t) s] = (counts[s] + u * lower.p[(size_t) s]) * norm;
    }

    template <int AlphabetSize>
    class AdaptiveModel
    {
    public:
        AdaptiveModel (int maximumOrder, int capacityLog2)
            : maxOrder (std::clamp (maximumOrder, 0, maxModelOrder)),
              mask ((1u << capacityLog2) - 1u),
              table ((size_t) 1 << capacityLog2)
        {
        }

        int getMaxOrder() const noexcept { return maxOrder; }

        void setHalfLife (double notes) noexcept
        {
            decayPerEvent = notes > 0.0 ? std::exp2 (-1.0 / notes) : 1.0;
        }

        void clear() noexcept
        {
            ++generation;
            events = 0;
        }

        void predict (const int* recentFirst, int available, Distribution<AlphabetSize>& out) const noexcept
        {
            out.setUniform();
            const int top = std::min (maxOrder, available);
            std::array<float, AlphabetSize> counts {};
            for (int order = 0; order <= top; ++order)
            {
                const auto* entry = find (contextKey (recentFirst, order));
                if (entry == nullptr)
                    continue;
                const float factor = decayFactor (*entry);
                float total = 0.0f;
                int distinct = 0;
                for (int s = 0; s < AlphabetSize; ++s)
                {
                    const float c = entry->counts[(size_t) s] * factor;
                    counts[(size_t) s] = c;
                    total += c;
                    if (c > countFloor)
                        ++distinct;
                }
                blendInterpolated (out, counts.data(), total, distinct);
            }
        }

        void update (const int* recentFirst, int available, int symbol) noexcept
        {
            if (symbol < 0 || symbol >= AlphabetSize)
                return;
            const int top = std::min (maxOrder, available);
            for (int order = 0; order <= top; ++order)
            {
                auto& entry = slotFor (contextKey (recentFirst, order));
                const float factor = decayFactor (entry);
                entry.total = 0.0f;
                for (auto& c : entry.counts)
                {
                    c *= factor;
                    if (c < countFloor)
                        c = 0.0f;
                    entry.total += c;
                }
                entry.counts[(size_t) symbol] += 1.0f;
                entry.total += 1.0f;
                entry.stamp = events;
            }
            ++events;
        }

        float countFor (const int* recentFirst, int order, int symbol) const noexcept
        {
            const auto* entry = find (contextKey (recentFirst, order));
            return entry != nullptr ? entry->counts[(size_t) symbol] * decayFactor (*entry) : 0.0f;
        }

    private:
        struct Entry
        {
            std::uint64_t key = 0;
            std::uint32_t generation = 0;
            std::uint32_t stamp = 0;
            float total = 0.0f;
            std::array<float, AlphabetSize> counts {};
        };

        static constexpr int probeLength = 16;
        static constexpr float countFloor = 1.0e-3f;

        static std::uint32_t hash (std::uint64_t key) noexcept
        {
            key ^= key >> 33;
            key *= 0xff51afd7ed558ccdULL;
            key ^= key >> 33;
            return (std::uint32_t) key;
        }

        float decayFactor (const Entry& e) const noexcept
        {
            if (decayPerEvent >= 1.0)
                return 1.0f;
            return (float) std::pow (decayPerEvent, (double) (events - e.stamp));
        }

        bool live (const Entry& e) const noexcept { return e.generation == generation && e.key != 0; }

        const Entry* find (std::uint64_t key) const noexcept
        {
            const auto start = hash (key);
            for (int i = 0; i < probeLength; ++i)
            {
                const auto& e = table[(size_t) ((start + (std::uint32_t) i) & mask)];
                if (! live (e))
                    return nullptr;
                if (e.key == key)
                    return &e;
            }
            return nullptr;
        }

        Entry& slotFor (std::uint64_t key) noexcept
        {
            const auto start = hash (key);
            Entry* weakest = nullptr;
            float weakestTotal = 0.0f;
            for (int i = 0; i < probeLength; ++i)
            {
                auto& e = table[(size_t) ((start + (std::uint32_t) i) & mask)];
                if (! live (e))
                    return claim (e, key);
                if (e.key == key)
                    return e;
                const float total = e.total * decayFactor (e);
                if (weakest == nullptr || total < weakestTotal)
                {
                    weakest = &e;
                    weakestTotal = total;
                }
            }
            return claim (*weakest, key);
        }

        Entry& claim (Entry& e, std::uint64_t key) noexcept
        {
            e.key = key;
            e.generation = generation;
            e.stamp = events;
            e.total = 0.0f;
            e.counts.fill (0.0f);
            return e;
        }

        int maxOrder;
        std::uint32_t mask;
        std::vector<Entry> table;
        std::uint32_t generation = 1;
        std::uint32_t events = 0;
        double decayPerEvent = 1.0;
    };

    template <int AlphabetSize>
    class FrozenModel
    {
    public:
        class Builder
        {
        public:
            explicit Builder (int maximumOrder) : maxOrder (std::clamp (maximumOrder, 0, maxModelOrder)) {}

            void add (const int* recentFirst, int available, int symbol)
            {
                if (symbol < 0 || symbol >= AlphabetSize)
                    return;
                const int top = std::min (maxOrder, available);
                for (int order = 0; order <= top; ++order)
                    pairs.push_back ((contextKey (recentFirst, order) << 8) | (std::uint64_t) symbol);
            }

            FrozenModel build()
            {
                std::sort (pairs.begin(), pairs.end());
                FrozenModel model;
                model.maxOrder = maxOrder;
                size_t i = 0;
                while (i < pairs.size())
                {
                    const auto key = pairs[i] >> 8;
                    model.keys.push_back (key);
                    model.begins.push_back ((std::uint32_t) model.symbols.size());
                    float total = 0.0f;
                    while (i < pairs.size() && (pairs[i] >> 8) == key)
                    {
                        const auto symbol = (std::uint8_t) (pairs[i] & 0xff);
                        std::uint32_t count = 0;
                        while (i < pairs.size() && pairs[i] == ((key << 8) | symbol))
                        {
                            ++count;
                            ++i;
                        }
                        model.symbols.push_back (symbol);
                        model.counts.push_back ((float) count);
                        total += (float) count;
                    }
                    model.totals.push_back (total);
                }
                model.begins.push_back ((std::uint32_t) model.symbols.size());
                pairs.clear();
                pairs.shrink_to_fit();
                return model;
            }

        private:
            int maxOrder;
            std::vector<std::uint64_t> pairs;
        };

        int getMaxOrder() const noexcept { return maxOrder; }
        size_t numContexts() const noexcept { return keys.size(); }

        void predict (const int* recentFirst, int available, Distribution<AlphabetSize>& out) const noexcept
        {
            out.setUniform();
            const int top = std::min (maxOrder, available);
            std::array<float, AlphabetSize> dense {};
            for (int order = 0; order <= top; ++order)
            {
                const auto it = std::lower_bound (keys.begin(), keys.end(), contextKey (recentFirst, order));
                if (it == keys.end() || *it != contextKey (recentFirst, order))
                    continue;
                const auto index = (size_t) (it - keys.begin());
                dense.fill (0.0f);
                const auto first = begins[index];
                const auto last = begins[index + 1];
                for (auto k = first; k < last; ++k)
                    dense[symbols[k]] = counts[k];
                blendInterpolated (out, dense.data(), totals[index], (int) (last - first));
            }
        }

    private:
        int maxOrder = 0;
        std::vector<std::uint64_t> keys;
        std::vector<std::uint32_t> begins;
        std::vector<std::uint8_t> symbols;
        std::vector<float> counts;
        std::vector<float> totals;
    };
}
