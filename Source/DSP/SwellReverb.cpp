#include "SwellReverb.h"

#include <algorithm>
#include <cmath>

namespace vv
{
    namespace
    {
        constexpr double twoPi = 6.283185307179586;

        // Hadamard output signs: two orthogonal rows, so left and right decorrelate.
        constexpr float rowL[8] = { 1, 1, 1, 1, -1, -1, -1, -1 };
        constexpr float rowR[8] = { 1, -1, 1, -1, 1, -1, 1, -1 };
    }

    void SwellReverb::Ring::prepare (int minSize)
    {
        std::size_t n = 16;
        while ((int) n < minSize + 8)
            n <<= 1;

        data.assign (n, 0.0f);
        mask = (int) n - 1;
        write = 0;
    }

    void SwellReverb::Ring::clear() noexcept
    {
        std::fill (data.begin(), data.end(), 0.0f);
        write = 0;
    }

    float SwellReverb::Ring::read (float delay) const noexcept
    {
        const int whole = (int) delay;
        const float frac = delay - (float) whole;
        const float a = data[(std::size_t) ((write - whole) & mask)];
        const float b = data[(std::size_t) ((write - whole - 1) & mask)];
        return a + frac * (b - a);
    }

    void SwellReverb::prepare (double newSampleRate, const Voicing& voicing)
    {
        sampleRate = newSampleRate;
        voice = voicing;

        for (int d = 0; d < numDiffusers; ++d)
        {
            diffuserSamples[d] = std::max (2, (int) std::lround ((double) voice.diffuserMs[(std::size_t) d] * 0.001 * sampleRate));
            for (auto& ch : diffuser)
                ch[d].prepare (diffuserSamples[d] + 4);
        }

        for (auto& hp : highPass)
            hp.setHighPass (sampleRate, voice.highPassHz);

        const float rt60 = std::max (0.05f, voice.rt60);
        modDepth = (float) (0.0005 * sampleRate); // 0.5 ms

        // Damping loss at 1 kHz is taken out of the loop gain, so the damping only
        // shortens the decay of the highs (as in the Vintage Maker reverb).
        OnePole probe;
        probe.setCutoff (sampleRate, voice.dampingHz);
        const double w = twoPi * 1000.0 / sampleRate;
        const double a = 1.0 - (double) probe.coef;
        const double re = 1.0 - a * std::cos (w), im = a * std::sin (w);
        const float dampMidGain = (float) ((double) probe.coef / std::sqrt (re * re + im * im));

        for (int i = 0; i < numLines; ++i)
        {
            const float seconds = voice.lineMs[(std::size_t) i] * voice.lineScale * 0.001f;
            lineSamples[i] = seconds * (float) sampleRate;
            line[i].prepare ((int) std::ceil (lineSamples[i] + 2.0f * modDepth) + 4);
            gain[i] = std::min (0.9995f, std::exp (-6.907755f * seconds / rt60) / dampMidGain);
            damping[i].setCutoff (sampleRate, voice.dampingHz);
            lfoStep[i] = (float) ((0.29 + 0.071 * i) / sampleRate);
        }

        outputScale = 0.6f * std::pow (std::max (rt60, 0.2f), -0.25f);
        reset();
    }

    void SwellReverb::reset() noexcept
    {
        for (auto& ch : diffuser)
            for (auto& r : ch)
                r.clear();

        for (auto& hp : highPass)
            hp.reset();

        for (int i = 0; i < numLines; ++i)
        {
            line[i].clear();
            damping[i].reset();
            lfoPhase[i] = 0.125f * (float) i;
        }
    }

    void SwellReverb::process (float inL, float inR, float& wetL, float& wetR) noexcept
    {
        float x[2] = { inL, inR };

        for (int ch = 0; ch < 2; ++ch)
        {
            float v = highPass[ch].process (x[ch]);

            for (int d = 0; d < numDiffusers; ++d)
            {
                Ring& r = diffuser[ch][d];
                const float delayed = r.readInt (diffuserSamples[d]);
                const float u = v + voice.diffuserGain * delayed;
                r.push (u);
                v = delayed - voice.diffuserGain * u;
            }

            x[ch] = v;
        }

        float y[numLines];
        for (int i = 0; i < numLines; ++i)
        {
            lfoPhase[i] += lfoStep[i];
            if (lfoPhase[i] >= 1.0f)
                lfoPhase[i] -= 1.0f;

            const float delay = lineSamples[i] + modDepth * (1.0f + (float) std::sin (twoPi * lfoPhase[i]));
            y[i] = damping[i].process (line[i].read (delay));
        }

        float oL = 0.0f, oR = 0.0f;
        for (int i = 0; i < numLines; ++i)
        {
            oL += rowL[i] * y[i];
            oR += rowR[i] * y[i];
        }
        wetL = oL * outputScale;
        wetR = oR * outputScale;

        // Fast Walsh-Hadamard transform (orthonormal), then write back with the input.
        float h[numLines];
        for (int i = 0; i < numLines; ++i)
            h[i] = y[i] * gain[i];

        for (int len = 1; len < numLines; len <<= 1)
            for (int i = 0; i < numLines; i += len << 1)
                for (int j = i; j < i + len; ++j)
                {
                    const float p = h[j], q = h[j + len];
                    h[j] = p + q;
                    h[j + len] = p - q;
                }

        constexpr float norm = 0.35355339f; // 1 / sqrt (8)
        for (int i = 0; i < numLines; ++i)
            line[i].push (h[i] * norm + 0.5f * ((i & 1) ? x[1] : x[0]));
    }
}
