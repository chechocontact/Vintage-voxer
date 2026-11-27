#include "BackverbRenderer.h"

#include "Core/Tempo.h"
#include "Filters.h"
#include "Segmentation.h"
#include "SwellReverb.h"

#include <algorithm>
#include <cmath>

namespace vv::backverb
{
    namespace
    {
        constexpr double twoPi = 6.283185307179586;
        constexpr float levelMatch = 0.8f;   // swell peak relative to the captured sound's peak
        constexpr double fadeInPortion = 0.18;
        constexpr double endFadeSeconds = 0.0015;

        // The decay is tied to the swell length, so a swell rises the same way at any tempo
        // and any Length: Size 0 decays ~65 dB across the swell, Size 1 ~22 dB (a longer,
        // fuller wash). Size also scales the room itself (lineScale).
        SwellReverb::Voicing voicingFor (const BackverbSettings& s, double swellSeconds)
        {
            SwellReverb::Voicing v;
            const float size = std::clamp (s.size, 0.0f, 1.0f);
            const float tone = std::clamp (s.tone, 0.0f, 1.0f);

            if (s.mode == BackverbMode::vocal)
            {
                // Plate-like: dense, quick build, no low-end mud under the voice.
                v.lineMs = { 23.3f, 27.7f, 31.1f, 35.9f, 39.7f, 44.3f, 49.1f, 53.9f };
                v.diffuserMs = { 3.1f, 4.3f, 7.9f, 11.3f };
                v.diffuserGain = 0.74f;
                v.highPassHz = 220.0f;
                v.rt60 = 0.85f;
            }
            else
            {
                // Hall-like: longer lines, more low end for chords, hits and drops.
                v.lineMs = { 43.1f, 49.7f, 56.3f, 63.7f, 71.9f, 79.3f, 88.9f, 97.1f };
                v.diffuserMs = { 4.7f, 6.1f, 13.7f, 17.9f };
                v.diffuserGain = 0.70f;
                v.highPassHz = 70.0f;
                v.rt60 = 1.15f;
            }

            v.rt60 *= std::clamp ((float) swellSeconds * (0.9f + 1.8f * size), 0.3f, 12.0f);
            v.lineScale = 0.7f + 0.6f * size;
            v.dampingHz = 1500.0f * std::pow (14000.0f / 1500.0f, tone);
            return v;
        }

        float peakOf (const Clip& c, int from, int to) noexcept
        {
            float peak = 0.0f;
            for (auto& ch : c.channel)
                for (int i = std::max (0, from); i < std::min (to, (int) ch.size()); ++i)
                    peak = std::max (peak, std::fabs (ch[(std::size_t) i]));
            return peak;
        }

        float decibelsToGain (float db) noexcept { return std::pow (10.0f, db / 20.0f); }
    }

    Clip renderSwell (const Clip& source, int from, int swellSamples, const BackverbSettings& s, double bpm, float targetPeak)
    {
        Clip swell;
        swell.sampleRate = source.sampleRate;
        swell.bpm = bpm;

        const int n = source.getNumSamples();
        from = std::clamp (from, 0, n);
        swellSamples = std::max (0, swellSamples);
        const int srcLen = std::min (n - from, (int) std::lround (maxSourceSeconds * source.sampleRate));
        if (srcLen <= 0 || swellSamples <= 0)
            return swell;

        // Reverse -> reverb -> keep the tail after the reversed sound ends.
        SwellReverb reverb;
        const auto voice = voicingFor (s, (double) swellSamples / source.sampleRate);
        reverb.prepare (source.sampleRate, voice);

        std::array<std::vector<float>, 2> tail;
        for (auto& t : tail)
            t.assign ((std::size_t) swellSamples, 0.0f);

        const int total = srcLen + swellSamples;
        for (int k = 0; k < total; ++k)
        {
            float inL = 0.0f, inR = 0.0f;
            if (k < srcLen)
            {
                const auto idx = (std::size_t) (from + srcLen - 1 - k);
                inL = source.channel[0][idx];
                inR = source.channel[1][idx];
            }

            float wl, wr;
            reverb.process (inL, inR, wl, wr);

            if (k >= srcLen)
            {
                tail[0][(std::size_t) (k - srcLen)] = wl;
                tail[1][(std::size_t) (k - srcLen)] = wr;
            }
        }

        // Reverse the tail: the swell now rises towards the onset.
        swell.resize (swellSamples);
        for (int i = 0; i < swellSamples; ++i)
        {
            swell.channel[0][(std::size_t) i] = tail[0][(std::size_t) (swellSamples - 1 - i)];
            swell.channel[1][(std::size_t) i] = tail[1][(std::size_t) (swellSamples - 1 - i)];
        }

        // Tone: a gentle low-pass after the reverb, following its damping.
        OnePole toneFilter[2];
        for (auto& f : toneFilter)
            f.setCutoff (source.sampleRate, std::min (18000.0, (double) voice.dampingHz * 1.6));

        const float sideGain = 2.0f * std::clamp (s.width, 0.0f, 1.0f);
        const double sr = source.sampleRate;
        const int fadeIn = std::max (1, (int) std::lround (fadeInPortion * swellSamples));
        const int endFade = std::max (1, (int) std::lround (endFadeSeconds * sr));

        const bool tremolo = s.tremolo != TremoloRate::off;
        const double period = tempo::noteSeconds (bpm, tremoloFractionOfBar (s.tremolo)) * sr;
        const float depth = std::clamp (s.depth, 0.0f, 1.0f);
        const float chop = 1.0f + 3.0f * depth;

        for (int i = 0; i < swellSamples; ++i)
        {
            float l = toneFilter[0].process (swell.channel[0][(std::size_t) i]);
            float r = toneFilter[1].process (swell.channel[1][(std::size_t) i]);

            // Width (mid/side).
            const float mid = 0.5f * (l + r);
            const float side = 0.5f * (l - r) * sideGain;
            l = mid + side;
            r = mid - side;

            float g = 1.0f;

            // Soft start: the far end of a reverse tail is a faint wash; fade it in.
            if (i < fadeIn)
            {
                const float t = (float) i / (float) fadeIn;
                g *= t * t * (3.0f - 2.0f * t);
            }

            // A tiny fade at the very end so the clip never ends with a click.
            if (i >= swellSamples - endFade)
                g *= (float) (swellSamples - i) / (float) endFade;

            // Tempo-synced tremolo, phase-locked so a pulse peaks on the onset.
            if (tremolo && period > 1.0)
            {
                const double beforeOnset = (double) (swellSamples - i);
                const float pulse = (float) (0.5 + 0.5 * std::cos (twoPi * beforeOnset / period));
                g *= 1.0f - depth * (1.0f - std::pow (pulse, chop));
            }

            swell.channel[0][(std::size_t) i] = l * g;
            swell.channel[1][(std::size_t) i] = r * g;
        }

        const float peak = swell.getPeak();
        if (peak > 1.0e-9f && std::isfinite (peak))
            swell.applyGain (targetPeak / peak);
        else
            swell.applyGain (0.0f);

        swell.markerSample = swellSamples;
        return swell;
    }

    Clip render (const Clip& capture, const BackverbSettings& s, double bpm)
    {
        bpm = tempo::sanitiseBpm (bpm);
        const auto onset = segmentation::findOnset (capture);
        if (! onset)
        {
            Clip empty;
            empty.sampleRate = capture.sampleRate;
            empty.bpm = bpm;
            return empty;
        }

        const double sr = capture.sampleRate;
        const int swellSamples = tempo::noteSamples (bpm, swellBars (s), sr);
        const int n = capture.getNumSamples();
        const float sourcePeak = peakOf (capture, *onset, n);
        const float outGain = decibelsToGain (s.outputDb);

        Clip swell = renderSwell (capture, *onset, swellSamples, s, bpm, sourcePeak * levelMatch * outGain);

        if (! s.withDry)
            return swell;

        // Swell followed by the captured sound, so the clip can be dropped one swell
        // length before the original and replace it.
        Clip result;
        result.sampleRate = sr;
        result.bpm = bpm;
        result.resize (swellSamples + (n - *onset));
        for (std::size_t ch = 0; ch < 2; ++ch)
        {
            std::copy (swell.channel[ch].begin(), swell.channel[ch].end(), result.channel[ch].begin());
            for (int i = *onset; i < n; ++i)
                result.channel[ch][(std::size_t) (swellSamples + i - *onset)] = capture.channel[ch][(std::size_t) i] * outGain;
        }

        result.markerSample = swellSamples;
        return result;
    }
}
