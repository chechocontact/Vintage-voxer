#pragma once

#include "Core/Clip.h"

#include <optional>
#include <vector>

namespace vv::segmentation
{
    // Analysis of a capture, done on the message thread or the render thread.

    // First sample where the sound starts (a few milliseconds before the first frame
    // that rises above the threshold). Empty when the clip is silent.
    std::optional<int> findOnset (const Clip& clip);

    // Words (or syllables) of a vocal capture: regions above a threshold relative to
    // the loudest part, split at short gaps and at clear dips inside longer phrases.
    // Sorted, non-overlapping.
    std::vector<WordSegment> detectWords (const Clip& clip);

    // The analysis frame (10 ms), exposed for the tests.
    inline constexpr double frameSeconds = 0.010;
}
