#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace vv
{
    // A piece of stereo audio produced off the audio thread: a capture, a rendered
    // Backverb swell or a rendered stutter. Plain value type; never touched by the
    // audio thread while it is being built.
    struct Clip
    {
        double sampleRate = 44100.0;
        double bpm = 120.0;                       // tempo the clip was captured or rendered at
        std::array<std::vector<float>, 2> channel; // always two channels (mono input is duplicated)

        // Where the "interesting" point is: for a Backverb swell, the sample where the
        // swell meets the captured sound; for a stutter with Backverb, where the stutter
        // starts. -1 = no marker.
        int markerSample = -1;

        int getNumSamples() const noexcept { return (int) channel[0].size(); }
        bool isEmpty() const noexcept { return channel[0].empty(); }
        double getLengthSeconds() const noexcept { return (double) getNumSamples() / sampleRate; }

        void resize (int numSamples)
        {
            for (auto& c : channel)
                c.assign ((std::size_t) std::max (0, numSamples), 0.0f);
        }

        float getPeak() const noexcept
        {
            float peak = 0.0f;
            for (auto& c : channel)
                for (float s : c)
                    peak = std::max (peak, std::fabs (s));
            return peak;
        }

        void applyGain (float gain) noexcept
        {
            for (auto& c : channel)
                for (float& s : c)
                    s *= gain;
        }
    };

    // A word (or syllable) found in a capture, in samples.
    struct WordSegment
    {
        int start = 0;
        int end = 0;

        int length() const noexcept { return end - start; }
        bool operator== (const WordSegment&) const = default;
    };
}
