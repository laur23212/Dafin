// Plain C++ (no Qt): when Dafin treats the graphics card as filled by other programs
// (engine/gpu/device/CardMemory.h). The figures of the first case were read on the laptop that
// reported the lag: an RTX 3070 (8 GB) with a transcription program holding the card.
#include "engine/gpu/device/CardMemory.h"

#include <cstdio>

using namespace drift::gpu;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

static CardMemory mb(long long total, long long used, long long own)
{
    return CardMemory{total << 20, used << 20, own << 20};
}

int main()
{
    // The reported case: short from the first reading, and it stays so after Dafin's decoders have
    // left the card, however long it lasts.
    {
        CardMemoryRule rule;
        CHECK(updateCardMemoryRule(rule, mb(8192, 7779, 0), 0));
        CHECK(rule.isShort);
        CHECK(!updateCardMemoryRule(rule, mb(8192, 7885, 175), 4'000));
        CHECK(!updateCardMemoryRule(rule, mb(8192, 7885, 175), 600'000));
        CHECK(rule.isShort);
    }
    // The other program starts while Dafin already decodes on the card. Dafin's own figure counts
    // what Windows moved out, so what is left for it looks like enough; the full card says otherwise.
    {
        CardMemoryRule rule;
        CHECK(!updateCardMemoryRule(rule, mb(8192, 2600, 2000), 0));
        CHECK(updateCardMemoryRule(rule, mb(8192, 7886, 2019), 4'000));
        CHECK(rule.isShort);
    }
    // Dafin alone, however much it uses: never short.
    {
        CardMemoryRule rule;
        CHECK(!updateCardMemoryRule(rule, mb(8192, 7900, 7400), 0));
        CHECK(!updateCardMemoryRule(rule, mb(4096, 4000, 3600), 4'000));
        CHECK(!updateCardMemoryRule(rule, mb(2048, 2000, 1700), 8'000));
        CHECK(!rule.isShort);
    }
    // Small cards with an ordinary desktop on them keep decoding as before.
    {
        CardMemoryRule rule;
        CHECK(!updateCardMemoryRule(rule, mb(2048, 400, 100), 0));
        CHECK(!updateCardMemoryRule(rule, mb(4096, 900, 100), 4'000));
        CHECK(!updateCardMemoryRule(rule, mb(6144, 1200, 100), 8'000));
        CHECK(!rule.isShort);
    }
    // Another program with part of the card: there is still room.
    {
        CardMemoryRule rule;
        CHECK(!updateCardMemoryRule(rule, mb(8192, 5000, 200), 0));
        CHECK(!rule.isShort);
    }
    // Room again: not within the hold time, not when it is barely enough, then yes.
    {
        CardMemoryRule rule;
        CHECK(updateCardMemoryRule(rule, mb(8192, 7779, 0), 1'000));
        CHECK(!updateCardMemoryRule(rule, mb(8192, 900, 175), 30'000));
        CHECK(rule.isShort);
        CHECK(!updateCardMemoryRule(rule, mb(8192, 5900, 175), 70'000));
        CHECK(rule.isShort);
        CHECK(updateCardMemoryRule(rule, mb(8192, 900, 175), 74'000));
        CHECK(!rule.isShort);
    }
    // Not known (no NVIDIA driver, or not Windows): nothing changes, and a reading that fails later
    // puts the card back in use.
    {
        CardMemoryRule rule;
        CHECK(!updateCardMemoryRule(rule, CardMemory{}, 0));
        CHECK(!rule.isShort);
        updateCardMemoryRule(rule, mb(8192, 7779, 0), 4'000);
        CHECK(updateCardMemoryRule(rule, CardMemory{}, 8'000));
        CHECK(!rule.isShort);
    }

    if (failures == 0)
        std::printf("tst_cardmemory: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
