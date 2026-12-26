// Plain C++ (no Qt): when Dafin picks its own interface size on an enlarged Linux desktop
// (app/platform/UiScaleFit.h).
#include "app/platform/UiScaleFit.h"

#include <cstdio>

using namespace drift::uiscale;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

int main()
{
    // Too little room: 13" 1920x1200 at 160%, 1080p at 125%, 2560x1600 at 200%.
    CHECK(needsFit(1200, 1.6));
    CHECK(needsFit(1080, 1.25));
    CHECK(needsFit(1600, 2.0));
    // 4K at 200% still has 1080 rows.
    CHECK(!needsFit(2160, 2.0));
    // A system that isn't enlarged is left alone.
    CHECK(!needsFit(768, 1.0));
    CHECK(!needsFit(1200, 1.0));
    // No screen.
    CHECK(!needsFit(0, 1.6));
    return failures ? 1 : 0;
}
