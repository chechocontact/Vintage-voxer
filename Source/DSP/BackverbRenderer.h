#pragma once

#include "Core/Clip.h"
#include "Core/Settings.h"

namespace vv::backverb
{
    // Builds a Backverb clip from a capture (render thread; allocates).
    //
    //   1. find where the captured sound starts (onset) and drop the silence before it
    //   2. reverse the sound, run it through the swell reverb, keep the tail after the
    //      reversed sound ends, and reverse that tail again
    //   3. the result rises towards the onset: its last sample is the instant where the
    //      captured sound begins, so the clip ends exactly on the downbeat it leads into
    //   4. tempo-locked length (1/4, 1/2 or 1 bar; 1/2 bar whenever tremolo is on),
    //      optional tempo-synced tremolo, width, tone, level matched to the capture
    //
    // With "withDry" the clip continues with the captured sound from its onset, and
    // markerSample is where it starts. Without it, markerSample is the end of the swell.
    // Returns an empty clip when the capture is silent.
    Clip render (const Clip& capture, const BackverbSettings& settings, double bpm);

    // The swell alone, built from `source` starting at sample `from` (also used by the
    // StutterVox "Backverb" effect). The swell's peak is set to `targetPeak`.
    Clip renderSwell (const Clip& source, int from, int swellSamples, const BackverbSettings& settings,
                      double bpm, float targetPeak);

    // Longest piece of the capture fed to the reverb (the tail of a reverse reverb is
    // shaped by the first seconds of the sound; more would only cost time).
    inline constexpr double maxSourceSeconds = 6.0;
}
