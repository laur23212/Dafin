#pragma once

// Dafin, pure C++ (no Qt): when the system's enlarged display or text scaling leaves the editor
// too little room, so the interface size has to be measured from the screen instead.

namespace drift::uiscale {

// shortSide is the screen's short side in real pixels; osScale is the system's scale (1.6 for
// 160% text scaling on Linux). The layout is designed for 1080 rows; 1000 leaves some slack.
// A system that isn't enlarged is left alone, however small the screen is.
inline bool needsFit(int shortSide, double osScale)
{
    return shortSide > 0 && osScale > 1.001 && shortSide / osScale < 1000.0;
}

} // namespace drift::uiscale
