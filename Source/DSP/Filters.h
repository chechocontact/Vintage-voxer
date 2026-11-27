#pragma once

#include <cmath>

namespace vv
{
    // Small filters used by the offline renderers. Never allocate.

    // RBJ biquad (direct form I).
    class Biquad
    {
    public:
        void setLowPass (double sampleRate, double frequency, double q = 0.70710678) noexcept { design (sampleRate, frequency, q, false); }
        void setHighPass (double sampleRate, double frequency, double q = 0.70710678) noexcept { design (sampleRate, frequency, q, true); }

        void reset() noexcept { x1 = x2 = y1 = y2 = 0.0f; }

        float process (float x) noexcept
        {
            const float y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1; x1 = x;
            y2 = y1; y1 = (std::fabs (y) < 1.0e-20f) ? 0.0f : y;
            return y1;
        }

    private:
        void design (double sampleRate, double frequency, double q, bool highPass) noexcept
        {
            const double nyquist = 0.49 * sampleRate;
            const double f = frequency < 10.0 ? 10.0 : (frequency > nyquist ? nyquist : frequency);
            const double w = 6.283185307179586 * f / sampleRate;
            const double cw = std::cos (w), alpha = std::sin (w) / (2.0 * q);
            const double a0 = 1.0 + alpha;

            const double bb0 = highPass ? (1.0 + cw) * 0.5 : (1.0 - cw) * 0.5;
            const double bb1 = highPass ? -(1.0 + cw) : (1.0 - cw);

            b0 = (float) (bb0 / a0);
            b1 = (float) (bb1 / a0);
            b2 = b0;
            a1 = (float) (-2.0 * cw / a0);
            a2 = (float) ((1.0 - alpha) / a0);
        }

        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
        float x1 = 0.0f, x2 = 0.0f, y1 = 0.0f, y2 = 0.0f;
    };

    // One-pole low-pass.
    class OnePole
    {
    public:
        void setCutoff (double sampleRate, double frequency) noexcept
        {
            coef = (float) (1.0 - std::exp (-6.283185307179586 * frequency / sampleRate));
        }

        void reset() noexcept { state = 0.0f; }

        float process (float x) noexcept
        {
            state += coef * (x - state);
            if (std::fabs (state) < 1.0e-20f)
                state = 0.0f;
            return state;
        }

        float coef = 1.0f;
        float state = 0.0f;
    };
}
