#pragma once

#include "Filters.h"

#include <array>
#include <vector>

namespace vv
{
    // The reverb used to build the reverse swells (offline, on the render thread).
    //
    // Same family as the Vintage Maker Space reverb: input high-pass -> 4 Schroeder
    // all-pass diffusers per channel -> 8-line feedback delay network with Hadamard
    // mixing, per-line damping and a slow delay modulation against metallic ringing.
    // Returns the wet signal only.
    class SwellReverb
    {
    public:
        struct Voicing
        {
            std::array<float, 8> lineMs { 31.7f, 37.1f, 41.3f, 47.9f, 53.3f, 59.9f, 67.1f, 73.7f };
            std::array<float, 4> diffuserMs { 4.7f, 3.6f, 12.7f, 9.3f };
            float diffuserGain = 0.70f;
            float lineScale = 1.0f;   // scales every line ("Size" of the room)
            float rt60 = 3.0f;        // seconds
            float dampingHz = 7000.0f;
            float highPassHz = 150.0f;
        };

        // Allocates. Offline use only.
        void prepare (double sampleRate, const Voicing& voicing);
        void reset() noexcept;
        void process (float inL, float inR, float& wetL, float& wetR) noexcept;

    private:
        static constexpr int numLines = 8;
        static constexpr int numDiffusers = 4;

        struct Ring
        {
            std::vector<float> data;
            int mask = 0;
            int write = 0;

            void prepare (int minSize);
            void clear() noexcept;
            void push (float x) noexcept { data[(std::size_t) write] = x; write = (write + 1) & mask; }
            float readInt (int delay) const noexcept { return data[(std::size_t) ((write - delay) & mask)]; }
            float read (float delay) const noexcept;
        };

        double sampleRate = 44100.0;
        Voicing voice;

        Ring diffuser[2][numDiffusers];
        int diffuserSamples[numDiffusers] {};
        Biquad highPass[2];

        Ring line[numLines];
        float lineSamples[numLines] {};
        float gain[numLines] {};
        OnePole damping[numLines];
        float lfoPhase[numLines] {};
        float lfoStep[numLines] {};
        float modDepth = 0.0f;
        float outputScale = 1.0f;
    };
}
