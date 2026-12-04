#pragma once

#include "core/base/Time.h"
#include "engine/decode/interp/FlowField.h"

#include <QString>

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace drift::interp {

// Which pair of real frames an analysis belongs to.
//
// Slow motion asks for many output frames inside one source interval — eight of them at 0.125× —
// and every one of them needs the same flow between the same two frames. Only alpha changes. So
// the analysis is worth keeping between output frames, and the key has to say exactly what the
// numbers were computed from, or a cached field gets laid over different pictures:
//
//   - the file actually decoded (`readPath`): a preview proxy and the original hold the same
//     timestamps and different pixels, and a reverse proxy holds different frames at them;
//   - both timestamps, read space, as the decoder reported them;
//   - the decoded size and the orientation fix, since the field is in pixels of a picture of
//     that shape and a 180° turn keeps the size and flips every vector;
//   - the solver's settings fingerprint.
struct FlowCacheKey
{
    QString readPath;
    TimeUs ptsA = 0;
    TimeUs ptsB = 0;
    int width = 0;
    int height = 0;
    int rotation = 0;
    QString settings;

    bool operator==(const FlowCacheKey &other) const
    {
        return ptsA == other.ptsA && ptsB == other.ptsB && width == other.width
            && height == other.height && rotation == other.rotation
            && readPath == other.readPath && settings == other.settings;
    }
};

// A few recent flow analyses, most recent first.
//
// Small on purpose. One analysis at the default 480-pixel grid is a few megabytes, and the
// access pattern is a playhead moving through one pair at a time: while it sits between two
// frames every request hits, and when it crosses into the next pair the old one is never asked
// for again. A second slot covers two slowed clips stacked on the timeline (or a clip and its
// mask) taking turns, without letting a long export accumulate fields it has finished with.
//
// Not thread-safe. Each compositor thread keeps its own (see FrameCompositor.cpp), so the
// preview and an export never share or contend for one.
class FlowAnalysisCache
{
public:
    explicit FlowAnalysisCache(int capacity = 2);

    // The analysis for `key`, from the cache or from `estimate` on a miss. A miss's result is
    // kept even when it is invalid: the solver declining a pair is a stable answer about those
    // two frames, and asking it again for the next output frame would decline again at full cost.
    std::shared_ptr<const FlowPairAnalysis> analysisFor(
        const FlowCacheKey &key, const std::function<FlowPairAnalysis()> &estimate);

    void clear();
    int size() const { return static_cast<int>(m_entries.size()); }
    int capacity() const { return m_capacity; }
    // Diagnostics and tests: how many lookups ran the solver.
    std::int64_t misses() const { return m_misses; }
    std::int64_t hits() const { return m_hits; }

private:
    struct Entry
    {
        FlowCacheKey key;
        std::shared_ptr<const FlowPairAnalysis> analysis;
    };

    int m_capacity = 2;
    std::vector<Entry> m_entries;
    std::int64_t m_misses = 0;
    std::int64_t m_hits = 0;
};

} // namespace drift::interp
