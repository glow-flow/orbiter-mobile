#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace orbiter_tile {

constexpr int kAndroidMaxActiveTiles = 192;
constexpr int kAndroidMaxTileLevel = 10;

// Bounded FIFO ring-buffer queue with highest-level eviction when full.
// Preserves: 0 <= nqueue <= Capacity, (queue_out + nqueue) % Capacity == queue_in, no duplicates.
template <typename TilePtr, size_t Capacity>
class BoundedTileQueue {
public:
    static_assert(Capacity >= 2, "Capacity must be >= 2");

    bool contains(TilePtr t) const {
        for (size_t i = 0; i < nqueue; ++i) {
            if (buf[(queue_out + i) % Capacity] == t) return true;
        }
        return false;
    }

    template <typename GetLvlFn, typename OnEvictFn>
    bool enqueue(TilePtr t, GetLvlFn &&getLvl, OnEvictFn &&onEvict) {
        if (!t || contains(t)) return false;
        if (nqueue == Capacity) {
            // Find slot with strictly highest level > getLvl(t)
            size_t bestIdx = Capacity;
            int maxLvl = getLvl(t);
            for (size_t i = 0; i < nqueue; ++i) {
                size_t idx = (queue_out + i) % Capacity;
                int lv = getLvl(buf[idx]);
                if (lv > maxLvl) {
                    maxLvl = lv;
                    bestIdx = idx;
                }
            }
            if (bestIdx == Capacity) {
                return false;
            }
            onEvict(buf[bestIdx]);
            buf[bestIdx] = t;
            return true;
        }
        buf[queue_in] = t;
        queue_in = (queue_in + 1) % Capacity;
        ++nqueue;
        return true;
    }

    bool dequeue(TilePtr &out) {
        if (nqueue == 0) return false;
        out = buf[queue_out];
        buf[queue_out] = nullptr;
        queue_out = (queue_out + 1) % Capacity;
        --nqueue;
        return true;
    }

    bool unqueue(TilePtr t) {
        if (!t || nqueue == 0) return false;
        for (size_t i = 0; i < nqueue; ++i) {
            size_t idx = (queue_out + i) % Capacity;
            if (buf[idx] == t) {
                if (idx != queue_out) {
                    buf[idx] = buf[queue_out];
                }
                buf[queue_out] = nullptr;
                queue_out = (queue_out + 1) % Capacity;
                --nqueue;
                return true;
            }
        }
        return false;
    }

    size_t size() const { return nqueue; }
    size_t head() const { return queue_out; }
    size_t tail() const { return queue_in; }

private:
    TilePtr buf[Capacity]{};
    size_t queue_in = 0;
    size_t queue_out = 0;
    size_t nqueue = 0;
};

// Lightweight LRU eviction policy for active planet tiles (cap = 192).
struct TileLruEntry {
    int id = 0;
    int lvl = 0;
    uint64_t lastUsedFrame = 0;
    float camDistSq = 0.0f;
    bool invisible = false;
    bool pinned = false; // lvl <= 0, globtile, or currently loading
};

// Attempts to free `needed` slots so that `entries.size() + needed <= maxCap`.
// Never evicts pinned entries or entries used in `currentFrame`.
inline bool MakeRoomLru(std::vector<TileLruEntry> &entries, size_t needed,
                        uint64_t currentFrame, size_t maxCap = kAndroidMaxActiveTiles) {
    if (entries.size() + needed <= maxCap) return true;
    size_t toEvict = (entries.size() + needed) - maxCap;

    // Collect indices of evictable entries
    std::vector<size_t> cand;
    cand.reserve(entries.size());
    for (size_t i = 0; i < entries.size(); ++i) {
        if (!entries[i].pinned && entries[i].lastUsedFrame < currentFrame) {
            cand.push_back(i);
        }
    }
    if (cand.size() < toEvict) return false;

    // Worst-first order: invisible first, oldest frame, farthest camera, highest level
    auto worstFirst = [&](size_t a, size_t b) {
        const auto &ea = entries[a];
        const auto &eb = entries[b];
        if (ea.invisible != eb.invisible) return ea.invisible > eb.invisible;
        if (ea.lastUsedFrame != eb.lastUsedFrame) return ea.lastUsedFrame < eb.lastUsedFrame;
        if (ea.camDistSq != eb.camDistSq) return ea.camDistSq > eb.camDistSq;
        return ea.lvl > eb.lvl;
    };
    std::partial_sort(cand.begin(), cand.begin() + static_cast<std::ptrdiff_t>(toEvict),
                      cand.end(), worstFirst);

    // Mark and compact
    std::vector<bool> dead(entries.size(), false);
    for (size_t k = 0; k < toEvict; ++k) dead[cand[k]] = true;
    size_t w = 0;
    for (size_t r = 0; r < entries.size(); ++r) {
        if (!dead[r]) {
            if (w != r) entries[w] = entries[r];
            ++w;
        }
    }
    entries.resize(w);
    return true;
}

} // namespace orbiter_tile
