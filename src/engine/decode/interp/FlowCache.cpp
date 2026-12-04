#include "engine/decode/interp/FlowCache.h"

#include <algorithm>

namespace drift::interp {

FlowAnalysisCache::FlowAnalysisCache(int capacity)
    : m_capacity(std::max(1, capacity))
{
    m_entries.reserve(static_cast<size_t>(m_capacity));
}

std::shared_ptr<const FlowPairAnalysis> FlowAnalysisCache::analysisFor(
    const FlowCacheKey &key, const std::function<FlowPairAnalysis()> &estimate)
{
    for (size_t i = 0; i < m_entries.size(); ++i) {
        if (m_entries[i].key == key) {
            ++m_hits;
            // Most recent first, so the slot that goes on the next miss is the one least
            // recently asked for.
            if (i != 0)
                std::rotate(m_entries.begin(), m_entries.begin() + static_cast<ptrdiff_t>(i),
                            m_entries.begin() + static_cast<ptrdiff_t>(i) + 1);
            return m_entries.front().analysis;
        }
    }

    ++m_misses;
    auto analysis = std::make_shared<const FlowPairAnalysis>(estimate ? estimate()
                                                                      : FlowPairAnalysis{});
    if (static_cast<int>(m_entries.size()) >= m_capacity)
        m_entries.pop_back();
    m_entries.insert(m_entries.begin(), Entry{key, analysis});
    return analysis;
}

void FlowAnalysisCache::clear()
{
    m_entries.clear();
}

} // namespace drift::interp
