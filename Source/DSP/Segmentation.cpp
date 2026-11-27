#include "Segmentation.h"

#include <algorithm>
#include <cmath>

namespace vv::segmentation
{
    namespace
    {
        constexpr float silenceDb = -60.0f;  // a capture quieter than this counts as silent
        constexpr float floorDb = -50.0f;    // never treat anything below this as sound
        constexpr float onsetRangeDb = 36.0f;
        constexpr float wordRangeDb = 30.0f;
        constexpr float dipDb = 12.0f;       // a dip this deep inside a phrase splits it
        constexpr float riseDb = 9.0f;       // ...once the level rises this much again
        constexpr int mergeGapFrames = 4;    // gaps shorter than 40 ms stay inside a word
        constexpr int minWordFrames = 6;     // 60 ms
        constexpr double prePadSeconds = 0.005;
        constexpr double postPadSeconds = 0.020;

        int frameLength (const Clip& clip) noexcept
        {
            return std::max (1, (int) std::lround (frameSeconds * clip.sampleRate));
        }

        // RMS level of each 10 ms frame, in dB (louder channel).
        std::vector<float> frameLevels (const Clip& clip)
        {
            const int n = clip.getNumSamples();
            const int frame = frameLength (clip);
            std::vector<float> levels;
            levels.reserve ((std::size_t) (n / frame + 1));

            for (int start = 0; start < n; start += frame)
            {
                const int end = std::min (n, start + frame);
                double sum = 0.0;
                for (int i = start; i < end; ++i)
                {
                    const float l = clip.channel[0][(std::size_t) i];
                    const float r = clip.channel[1][(std::size_t) i];
                    const float m = std::max (std::fabs (l), std::fabs (r));
                    sum += (double) m * (double) m;
                }

                const double rms = std::sqrt (sum / (double) std::max (1, end - start));
                levels.push_back (rms <= 1.0e-6 ? -120.0f : (float) (20.0 * std::log10 (rms)));
            }

            return levels;
        }

        float peakOf (const std::vector<float>& levels) noexcept
        {
            float peak = -120.0f;
            for (float l : levels)
                peak = std::max (peak, l);
            return peak;
        }
    }

    std::optional<int> findOnset (const Clip& clip)
    {
        const auto levels = frameLevels (clip);
        const float peak = peakOf (levels);
        if (levels.empty() || peak < silenceDb)
            return std::nullopt;

        const float threshold = std::max (floorDb, peak - onsetRangeDb);
        const int frame = frameLength (clip);

        for (std::size_t f = 0; f < levels.size(); ++f)
        {
            if (levels[f] >= threshold)
            {
                // Step back inside the frame to the first sample that is really there,
                // then keep a few milliseconds of the attack.
                const int frameStart = (int) f * frame;
                const int frameEnd = std::min (clip.getNumSamples(), frameStart + frame);
                const float linear = std::pow (10.0f, threshold / 20.0f) * 0.5f;
                int first = frameStart;
                for (int i = frameStart; i < frameEnd; ++i)
                {
                    const float m = std::max (std::fabs (clip.channel[0][(std::size_t) i]), std::fabs (clip.channel[1][(std::size_t) i]));
                    if (m >= linear)
                    {
                        first = i;
                        break;
                    }
                }

                return std::max (0, first - (int) std::lround (prePadSeconds * clip.sampleRate));
            }
        }

        return std::nullopt;
    }

    std::vector<WordSegment> detectWords (const Clip& clip)
    {
        std::vector<WordSegment> words;
        const auto levels = frameLevels (clip);
        const float peak = peakOf (levels);
        if (levels.empty() || peak < silenceDb)
            return words;

        const float threshold = std::max (floorDb, peak - wordRangeDb);
        const int numFrames = (int) levels.size();

        // 1. Runs of frames above the threshold, with short gaps closed.
        struct Run { int start, end; }; // frames, end exclusive
        std::vector<Run> runs;
        for (int f = 0; f < numFrames;)
        {
            if (levels[(std::size_t) f] < threshold)
            {
                ++f;
                continue;
            }

            int end = f;
            while (end < numFrames && levels[(std::size_t) end] >= threshold)
                ++end;

            if (! runs.empty() && f - runs.back().end < mergeGapFrames)
                runs.back().end = end;
            else
                runs.push_back ({ f, end });

            f = end;
        }

        // 2. Split long phrases at clear dips (connected speech has no silence between words).
        std::vector<Run> split;
        for (const auto& run : runs)
        {
            int segmentStart = run.start;
            float runMax = -120.0f;
            int dipFrame = -1;
            float dipLevel = 0.0f;

            for (int f = run.start; f < run.end; ++f)
            {
                const float l = levels[(std::size_t) f];

                if (dipFrame < 0)
                {
                    runMax = std::max (runMax, l);
                    if (l < runMax - dipDb && f - segmentStart >= minWordFrames)
                    {
                        dipFrame = f;
                        dipLevel = l;
                    }
                }
                else if (l < dipLevel)
                {
                    dipFrame = f;
                    dipLevel = l;
                }
                else if (l > dipLevel + riseDb)
                {
                    split.push_back ({ segmentStart, dipFrame });
                    segmentStart = dipFrame;
                    runMax = l;
                    dipFrame = -1;
                }
            }

            split.push_back ({ segmentStart, run.end });
        }

        // 3. To samples, drop crumbs, pad without overlapping the neighbours.
        const int frame = frameLength (clip);
        const int n = clip.getNumSamples();
        const int prePad = (int) std::lround (prePadSeconds * clip.sampleRate);
        const int postPad = (int) std::lround (postPadSeconds * clip.sampleRate);

        for (const auto& run : split)
        {
            if (run.end - run.start < minWordFrames)
                continue;

            WordSegment w;
            w.start = std::max (0, run.start * frame - prePad);
            w.end = std::min (n, run.end * frame + postPad);

            if (! words.empty() && w.start < words.back().end)
            {
                const int middle = (words.back().end + run.start * frame) / 2;
                words.back().end = std::max (words.back().start + 1, std::min (words.back().end, middle));
                w.start = std::max (w.start, words.back().end);
            }

            if (w.end > w.start)
                words.push_back (w);
        }

        return words;
    }
}
