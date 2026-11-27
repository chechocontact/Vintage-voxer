#pragma once

#include "Core/Clip.h"
#include "Core/Settings.h"

#include <vector>

namespace vv::stutter
{
    // Builds a StutterVox clip (render thread; allocates).
    //
    //   - the chosen word is cut into `repeats` slices of one step each (1/16 or 1/8
    //     note at the capture's tempo); Gate sets how much of each step sounds
    //   - Shape fades the repeats in or out, Pan throws them alternately left and right
    //   - the effect (Phone, Chorus or Backverb) colours the repeats only
    //   - with "withWord" the whole word follows the repeats
    //   - the clip length is a whole number of steps, so it sits on the grid when it is
    //     dropped on a beat. With the Backverb effect the clip starts with a 1/4-bar
    //     swell, and markerSample is where the first repeat starts.
    //
    // Returns an empty clip when the word index is out of range.
    Clip render (const Clip& capture, const std::vector<WordSegment>& words, const StutterSettings& settings, double bpm);

    // Microfades applied to each slice, to avoid clicks (exposed for the tests).
    inline constexpr double sliceFadeInSeconds = 0.0015;
    inline constexpr double sliceFadeOutSeconds = 0.004;
    inline constexpr double wordTailSeconds = 0.020;
}
