#pragma once

// Dafin: the timing behind a library card's hover preview (CardFramePlayer), kept free of Qt so
// it can be tested on its own. A card plays a loop of `frameCount` frames spread evenly over
// `duration` seconds, at the speed the clip will have on the timeline, starting `startAt` seconds
// in. Frames are drawn in the background in play order; playback waits until enough of them are
// ready that drawing the rest keeps ahead of the playhead, like a video player buffering, so the
// first loop is as smooth as the ones after it.

#include <algorithm>
#include <cmath>

namespace drift::cardpreview {

struct Loop
{
    double duration = 0.0; // seconds, > 0
    int frameCount = 1;    // >= 1
    double startAt = 0.0;  // seconds into the loop where playback begins

    double frameRate() const { return frameCount / duration; }
};

// `fps` frames a second over `duration`, at most `maxFrames` (a long animation is drawn at a lower
// rate rather than with unbounded memory), at least one.
inline Loop makeLoop(double duration, double fps, double startAt, int maxFrames)
{
    Loop loop;
    loop.duration = duration > 0.0 ? duration : 1.0;
    const double wanted = std::ceil(loop.duration * (fps > 0.0 ? fps : 30.0) - 1e-6);
    loop.frameCount = std::max(1, std::min(maxFrames > 0 ? maxFrames : 1, int(wanted)));
    loop.startAt = std::fmod(std::max(0.0, startAt), loop.duration);
    return loop;
}

// Seconds into the loop that frame `index` shows.
inline double frameTime(const Loop &loop, int index)
{
    return loop.duration * index / loop.frameCount;
}

// The frame on screen `elapsed` seconds after playback began.
inline int frameAt(const Loop &loop, double elapsed)
{
    const double t = std::fmod(loop.startAt + std::max(0.0, elapsed), loop.duration);
    const int index = int(std::floor(t / loop.duration * loop.frameCount + 1e-9));
    return std::clamp(index, 0, loop.frameCount - 1);
}

// The first frame playback shows.
inline int firstFrame(const Loop &loop)
{
    return frameAt(loop, 0.0);
}

// Whether playback can begin. `buffered` frames in play order from the first one are ready,
// `drawRate` is how many frames a second the background drawing has managed so far (0 when not
// known yet), `waited` is how long the card has been hovered. Frame k (k >= buffered) is ready
// about (k - buffered) / drawRate from now and is due k / frameRate after playback starts, so
// starting now never runs dry when buffered >= frames * (1 - drawRate / frameRate). A 15% margin
// absorbs the rate's wobble. After `maxWait` seconds it starts anyway (the rest then shows late
// frames held, never a blank card), and a fully drawn loop always starts at once.
inline bool readyToStart(const Loop &loop, int buffered, double drawRate, double waited, double maxWait = 1.5)
{
    if (buffered >= loop.frameCount)
        return true;
    if (buffered < 1)
        return false;
    if (waited >= maxWait)
        return true;
    if (drawRate <= 0.0)
        return false;
    const int minimum = std::min(loop.frameCount, 3);
    const double usable = drawRate * 0.85;
    if (usable >= loop.frameRate())
        return buffered >= minimum;
    const double needed = (loop.frameCount - 1) * (1.0 - usable / loop.frameRate());
    return buffered >= std::max(double(minimum), std::ceil(needed));
}

} // namespace drift::cardpreview
