#pragma once

#include <cmath>

namespace vv
{
    // Tempo arithmetic shared by both sections. A "bar" is 4/4 (four quarter notes).
    namespace tempo
    {
        inline constexpr double minBpm = 30.0;
        inline constexpr double maxBpm = 300.0;
        inline constexpr double defaultBpm = 120.0;

        inline double sanitiseBpm (double bpm) noexcept
        {
            if (! std::isfinite (bpm) || bpm <= 0.0)
                return defaultBpm;

            return bpm < minBpm ? minBpm : (bpm > maxBpm ? maxBpm : bpm);
        }

        inline double barSeconds (double bpm) noexcept { return 240.0 / sanitiseBpm (bpm); }

        // fractionOfBar: 0.25 = a quarter note, 1.0 / 16.0 = a sixteenth...
        inline double noteSeconds (double bpm, double fractionOfBar) noexcept { return barSeconds (bpm) * fractionOfBar; }

        inline int noteSamples (double bpm, double fractionOfBar, double sampleRate) noexcept
        {
            return (int) std::lround (noteSeconds (bpm, fractionOfBar) * sampleRate);
        }
    }
}
