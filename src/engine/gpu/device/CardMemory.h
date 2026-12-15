#pragma once

#include <algorithm>

// Dafin: is the graphics card's memory taken by other programs? No Qt, so the rule is tested on its
// own (tests/tst_cardmemory.cpp).
//
// Hardware decoding keeps its frames in the card's memory: ~2 GB for a 4K project with many cuts
// (several decoders open ahead, each with a pool of surfaces). When another program has already
// filled the card, Windows moves memory in and out of it all the time, and the decoders and the
// whole window (the playhead included) stand still for seconds. Software decoding needs ~0.2 GB
// there. So in Auto the decoders go to the CPU while the card has no room, and back afterwards.
//
// Windows' own figure (DXGI's Budget) does not show this: with 0.4 GB free on an 8 GB card it still
// offered a new program 6 GB. The driver's does, and taking Dafin's own use out of it keeps
// Dafin's decoders from switching themselves on and off.
namespace drift::gpu {

struct CardMemory
{
    long long totalBytes = 0; // 0 = unknown: never short
    long long usedBytes = 0;  // by every program
    long long ownBytes = 0;   // by this process
};

struct CardMemoryRule
{
    bool isShort = false;
    long long sinceMs = 0; // when isShort last changed, on the caller's clock
};

inline constexpr long long kDecodeRoomBytes = 2304LL << 20; // 2.25 GB
inline constexpr long long kCardMemoryHoldMs = 60'000;

// What hardware decoding wants to find; a smaller card is asked for a share of what it has, so one
// that is merely small keeps decoding as before.
inline long long decodeRoomNeeded(long long totalBytes)
{
    return std::min(kDecodeRoomBytes, totalBytes / 5 * 2);
}

// Takes one reading. True when isShort changed.
inline bool updateCardMemoryRule(CardMemoryRule &rule, const CardMemory &memory, long long nowMs)
{
    if (memory.totalBytes <= 0) {
        const bool changed = rule.isShort;
        rule = CardMemoryRule{false, nowMs};
        return changed;
    }
    const long long others = std::max(0LL, memory.usedBytes - memory.ownBytes);
    const long long room = memory.totalBytes - others;
    const long long freeBytes = memory.totalBytes - memory.usedBytes;
    const long long needed = decodeRoomNeeded(memory.totalBytes);

    if (!rule.isShort) {
        // Dafin's own use also counts what Windows moved out of a full card, so `others` reads low
        // exactly then: a full card that others hold a good part of is short too.
        const bool full = freeBytes < memory.totalBytes / 16 && others > memory.totalBytes / 4;
        if (room >= needed && !full)
            return false;
    } else {
        // Only once there is clearly room again, and not right after switching.
        if (nowMs - rule.sinceMs < kCardMemoryHoldMs || room < needed / 4 * 5
            || freeBytes < memory.totalBytes / 8)
            return false;
    }
    rule.isShort = !rule.isShort;
    rule.sinceMs = nowMs;
    return true;
}

// Reads the card (Windows with an NVIDIA card; elsewhere nothing is known and it is never short) and
// applies the rule. True when the answer changed. Any thread; ~0.1 ms after the first call.
// Tests and support: DAFIN_SIMULATE_CARD_MB="total,used,own" pretends these figures.
bool sampleCardMemory();

// The last answer, read afresh when it is older than a few seconds (the export worker has no monitor).
bool cardMemoryShort();

} // namespace drift::gpu
