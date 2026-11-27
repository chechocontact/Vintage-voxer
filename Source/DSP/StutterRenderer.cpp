#include "StutterRenderer.h"

#include "BackverbRenderer.h"
#include "Core/Tempo.h"
#include "Filters.h"

#include <algorithm>
#include <cmath>

namespace vv::stutter
{
    namespace
    {
        constexpr double twoPi = 6.283185307179586;

        float decibelsToGain (float db) noexcept { return std::pow (10.0f, db / 20.0f); }

        float shapeGain (StutterShape shape, int index, int count) noexcept
        {
            if (count <= 1)
                return 1.0f;

            const float t = (float) index / (float) (count - 1); // 0 .. 1 over the repeats
            switch (shape)
            {
                case StutterShape::fadeIn: return 0.15f + 0.85f * t;
                case StutterShape::fadeOut: return 1.0f - 0.85f * t;
                case StutterShape::off: break;
            }
            return 1.0f;
        }

        // Copies `length` samples of the capture into `out` at `offset` with gain, pan
        // (-1..1, balance law) and microfades.
        void placeSlice (const Clip& capture, int sourceStart, int length, Clip& out, int offset,
                         float gain, float pan, int fadeIn, int fadeOut)
        {
            const float gl = pan > 0.0f ? 1.0f - pan : 1.0f;
            const float gr = pan < 0.0f ? 1.0f + pan : 1.0f;
            fadeIn = std::min (fadeIn, length / 4);
            fadeOut = std::min (fadeOut, length / 4);

            for (int i = 0; i < length; ++i)
            {
                const int src = sourceStart + i;
                const int dst = offset + i;
                if (src >= capture.getNumSamples() || dst >= out.getNumSamples())
                    break;

                float g = gain;
                if (fadeIn > 0 && i < fadeIn)
                    g *= (float) i / (float) fadeIn;
                if (fadeOut > 0 && i >= length - fadeOut)
                    g *= (float) (length - i) / (float) fadeOut;

                out.channel[0][(std::size_t) dst] += capture.channel[0][(std::size_t) src] * g * gl;
                out.channel[1][(std::size_t) dst] += capture.channel[1][(std::size_t) src] * g * gr;
            }
        }

        // "Phone": a narrow telephone band with a little grit.
        void applyPhone (Clip& clip, int length, float amount)
        {
            Biquad hp1, hp2, lp1, lp2;
            hp1.setHighPass (clip.sampleRate, 450.0, 0.9);
            hp2.setHighPass (clip.sampleRate, 450.0, 0.9);
            lp1.setLowPass (clip.sampleRate, 3000.0, 0.9);
            lp2.setLowPass (clip.sampleRate, 3000.0, 0.9);
            const float drive = 2.5f;
            const float norm = 1.0f / std::tanh (drive);

            for (int i = 0; i < length; ++i)
            {
                const float l = clip.channel[0][(std::size_t) i];
                const float r = clip.channel[1][(std::size_t) i];
                float m = 0.5f * (l + r);
                m = lp2.process (lp1.process (hp2.process (hp1.process (m))));
                m = std::tanh (m * drive) * norm * 0.9f;

                clip.channel[0][(std::size_t) i] = l + amount * (m - l);
                clip.channel[1][(std::size_t) i] = r + amount * (m - r);
            }
        }

        // "Chorus": three modulated voices, spread across the stereo field.
        void applyChorus (Clip& clip, int length, float amount)
        {
            const double sr = clip.sampleRate;
            std::array<std::vector<float>, 2> dry;
            for (std::size_t ch = 0; ch < 2; ++ch)
                dry[ch].assign (clip.channel[ch].begin(), clip.channel[ch].begin() + length);

            const double baseDelay = 0.015 * sr;
            const double modDepth = 0.005 * sr;
            const double rates[3] = { 0.61, 0.83, 1.13 };
            const double phases[3] = { 0.0, 0.33, 0.67 };

            auto readAt = [&] (const std::vector<float>& d, double pos) -> float
            {
                if (pos < 0.0)
                    return 0.0f;
                const int i = (int) pos;
                const float frac = (float) (pos - (double) i);
                const float a = i < (int) d.size() ? d[(std::size_t) i] : 0.0f;
                const float b = i + 1 < (int) d.size() ? d[(std::size_t) i + 1] : 0.0f;
                return a + frac * (b - a);
            };

            for (int i = 0; i < length; ++i)
            {
                float wet[2] = { 0.0f, 0.0f };
                for (int v = 0; v < 3; ++v)
                {
                    const double lfo = std::sin (twoPi * (rates[v] * (double) i / sr + phases[v]));
                    const double delay = baseDelay + modDepth * (1.0 + lfo) * 0.5;
                    const double pos = (double) i - delay;
                    const float l = readAt (dry[0], pos), r = readAt (dry[1], pos);
                    // voice 0 left, voice 1 right, voice 2 both
                    if (v == 0) wet[0] += l;
                    else if (v == 1) wet[1] += r;
                    else { wet[0] += 0.5f * r; wet[1] += 0.5f * l; }
                }

                const float mix = 0.6f * amount;
                clip.channel[0][(std::size_t) i] = dry[0][(std::size_t) i] * (1.0f - 0.35f * amount) + wet[0] * mix;
                clip.channel[1][(std::size_t) i] = dry[1][(std::size_t) i] * (1.0f - 0.35f * amount) + wet[1] * mix;
            }
        }
    }

    Clip render (const Clip& capture, const std::vector<WordSegment>& words, const StutterSettings& s, double bpm)
    {
        bpm = tempo::sanitiseBpm (bpm);
        Clip out;
        out.sampleRate = capture.sampleRate;
        out.bpm = bpm;

        if (s.wordIndex < 0 || s.wordIndex >= (int) words.size())
            return out;

        const auto word = words[(std::size_t) s.wordIndex];
        if (word.length() <= 0 || word.end > capture.getNumSamples())
            return out;

        const double sr = capture.sampleRate;
        const int step = std::max (1, tempo::noteSamples (bpm, stutterFractionOfBar (s.rate), sr));
        const int repeats = repeatCount (s.repeats);
        const float gate = std::clamp (s.gate, 0.25f, 1.0f);
        const int slice = std::max (1, std::min ((int) std::lround (gate * (float) step), word.length()));
        const int stutterLength = repeats * step;
        const int wordTail = (int) std::lround (wordTailSeconds * sr);
        const int wordLength = s.withWord ? word.length() + wordTail : 0;

        // Whole number of steps.
        int total = stutterLength + wordLength;
        total = ((total + step - 1) / step) * step;
        out.resize (total);

        const int fadeIn = (int) std::lround (sliceFadeInSeconds * sr);
        const int fadeOut = (int) std::lround (sliceFadeOutSeconds * sr);
        const float pan = std::clamp (s.pan, 0.0f, 1.0f);

        for (int r = 0; r < repeats; ++r)
        {
            const float side = (r % 2 == 0) ? -pan : pan;
            placeSlice (capture, word.start, slice, out, r * step, shapeGain (s.shape, r, repeats), side, fadeIn, fadeOut);
        }

        // Effects colour the repeats, not the word that follows.
        const float amount = std::clamp (s.amount, 0.0f, 1.0f);
        if (s.effect == StutterEffect::phone)
            applyPhone (out, stutterLength, amount);
        else if (s.effect == StutterEffect::chorus)
            applyChorus (out, stutterLength, amount);

        if (s.withWord)
            placeSlice (capture, word.start, word.length(), out, stutterLength, 1.0f, 0.0f, fadeIn,
                        (int) std::lround (0.012 * sr));

        out.applyGain (decibelsToGain (s.outputDb));

        if (s.effect != StutterEffect::backverb || amount <= 0.0f)
            return out;

        // Backverb: a 1/4-bar reverse swell rising into the first repeat.
        BackverbSettings bv;
        bv.size = 0.55f;
        bv.tone = 0.55f;
        bv.width = 0.6f;
        const int swellSamples = tempo::noteSamples (bpm, 0.25, sr);
        Clip stutterOnly = out;
        for (auto& ch : stutterOnly.channel)
            ch.resize ((std::size_t) stutterLength);

        const Clip swell = backverb::renderSwell (stutterOnly, 0, swellSamples, bv, bpm, stutterOnly.getPeak() * 0.8f * amount);

        Clip result;
        result.sampleRate = sr;
        result.bpm = bpm;
        result.resize (swellSamples + total);
        for (std::size_t ch = 0; ch < 2; ++ch)
        {
            for (int i = 0; i < swell.getNumSamples(); ++i)
                result.channel[ch][(std::size_t) i] = swell.channel[ch][(std::size_t) i];
            for (int i = 0; i < total; ++i)
                result.channel[ch][(std::size_t) (swellSamples + i)] += out.channel[ch][(std::size_t) i];
        }

        result.markerSample = swellSamples;
        return result;
    }
}
