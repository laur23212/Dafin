// Plain C++ (no Qt): when Dafin asks for the NVIDIA card on a Linux hybrid laptop
// (engine/gpu/device/GpuOffload.h).
#include "engine/gpu/device/GpuOffload.h"

#include <cstdio>

using namespace drift::gpu;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

static OffloadFacts hybrid()
{
    OffloadFacts f;
    f.nvidiaDriver = true;
    f.otherGpu = true;
    return f;
}

int main()
{
    CHECK(shouldOffload(hybrid()));
    CHECK(!shouldOffload(OffloadFacts{}));

    // One GPU, or a desktop already running on the NVIDIA card: nothing to redirect.
    { auto f = hybrid(); f.otherGpu = false; CHECK(!shouldOffload(f)); CHECK(!hybridWithNvidia(f)); }
    { auto f = hybrid(); f.nvidiaDriver = false; CHECK(!shouldOffload(f)); CHECK(!hybridWithNvidia(f)); }
    { auto f = hybrid(); f.nvidiaIsPrimary = true; CHECK(!shouldOffload(f)); CHECK(!hybridWithNvidia(f)); }

    // The user's own choice wins, and the setting stays on offer.
    { auto f = hybrid(); f.powerSaving = true; CHECK(!shouldOffload(f)); CHECK(hybridWithNvidia(f)); }
    { auto f = hybrid(); f.chosenByLauncher = true; CHECK(!shouldOffload(f)); CHECK(hybridWithNvidia(f)); }

    // Fallbacks never go back to the card that may have failed.
    { auto f = hybrid(); f.softwareGl = true; CHECK(!shouldOffload(f)); }
    { auto f = hybrid(); f.safeMode = true; CHECK(!shouldOffload(f)); }
    { auto f = hybrid(); f.disabled = true; CHECK(!shouldOffload(f)); }

    std::printf(failures ? "%d failure(s)\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
