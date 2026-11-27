#pragma once

#include "Clip.h"

#include <cmath>
#include <cstdint>
#include <vector>

namespace vv
{
    // Encodes a clip as a 24-bit stereo PCM WAV file (the file dragged into the DAW).
    // JUCE-free so the exact bytes can be tested. Samples are clipped to [-1, 1].
    inline std::vector<std::uint8_t> encodeWav24 (const Clip& clip)
    {
        const std::uint32_t numChannels = 2;
        const std::uint32_t sampleRate = (std::uint32_t) std::lround (clip.sampleRate);
        const std::uint32_t bytesPerSample = 3;
        const std::uint32_t numFrames = (std::uint32_t) clip.getNumSamples();
        const std::uint32_t dataBytes = numFrames * numChannels * bytesPerSample;

        std::vector<std::uint8_t> out;
        out.reserve (44 + dataBytes);

        auto put32 = [&] (std::uint32_t v) { for (int i = 0; i < 4; ++i) out.push_back ((std::uint8_t) (v >> (8 * i))); };
        auto put16 = [&] (std::uint16_t v) { out.push_back ((std::uint8_t) v); out.push_back ((std::uint8_t) (v >> 8)); };
        auto tag = [&] (const char* t) { for (int i = 0; i < 4; ++i) out.push_back ((std::uint8_t) t[i]); };

        tag ("RIFF");
        put32 (36 + dataBytes);
        tag ("WAVE");
        tag ("fmt ");
        put32 (16);
        put16 (1); // PCM
        put16 ((std::uint16_t) numChannels);
        put32 (sampleRate);
        put32 (sampleRate * numChannels * bytesPerSample);
        put16 ((std::uint16_t) (numChannels * bytesPerSample));
        put16 (24);
        tag ("data");
        put32 (dataBytes);

        for (std::uint32_t i = 0; i < numFrames; ++i)
        {
            for (std::uint32_t ch = 0; ch < numChannels; ++ch)
            {
                float s = clip.channel[ch][i];
                if (! std::isfinite (s)) s = 0.0f;
                s = s > 1.0f ? 1.0f : (s < -1.0f ? -1.0f : s);
                const auto v = (std::int32_t) std::lround ((double) s * 8388607.0);
                const auto u = (std::uint32_t) v;
                out.push_back ((std::uint8_t) u);
                out.push_back ((std::uint8_t) (u >> 8));
                out.push_back ((std::uint8_t) (u >> 16));
            }
        }

        return out;
    }
}
