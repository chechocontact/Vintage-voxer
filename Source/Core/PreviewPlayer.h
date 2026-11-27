#pragma once

#include "Clip.h"

#include <atomic>
#include <cmath>

namespace vv
{
    // Plays a rendered clip through the plugin output (the PREVIEW button).
    //
    // The message thread asks with requestPlay() / requestStop(); the audio thread
    // does the work in process(). Playback loops, with a short gap, until stopped, so
    // the result can be heard while the controls are adjusted. Starting and stopping
    // ramp the level (no clicks). The clip may have another sample rate than the
    // session: it is resampled with linear interpolation.
    class PreviewPlayer
    {
    public:
        static constexpr double loopGapSeconds = 0.5;
        static constexpr double rampSeconds = 0.005;

        // Audio side not running.
        void prepare (double newHostSampleRate) noexcept
        {
            hostSampleRate = newHostSampleRate;
            rampStep = (float) (1.0 / std::max (1.0, rampSeconds * hostSampleRate));
            position = 0.0;
            level = 0.0f;
            state = 0;
            playing.store (false, std::memory_order_relaxed);
            progress.store (-1.0f, std::memory_order_relaxed);
        }

        // ---- message thread ----
        void requestPlay() noexcept { command.store (playCommand, std::memory_order_release); }
        void requestStop() noexcept { command.store (stopCommand, std::memory_order_release); }

        // ---- any thread ----
        bool isPlaying() const noexcept { return playing.load (std::memory_order_relaxed); }
        // Position in the clip, 0..1, or -1 when not playing (or in the loop gap).
        float getProgress() const noexcept { return progress.load (std::memory_order_relaxed); }

        // ---- audio thread ----
        // Adds the clip to out. clipChanged: the clip object is new since the last block
        // (playback restarts from the top so the new version is heard at once).
        void process (const Clip* clip, bool clipChanged, float* outL, float* outR, int numSamples) noexcept
        {
            const int cmd = command.exchange (noCommand, std::memory_order_acq_rel);
            if (cmd == playCommand)
            {
                state = 1;
                position = 0.0;
                level = 0.0f;
            }
            else if (cmd == stopCommand && state == 1)
            {
                state = 2; // ramp down, then stop
            }

            if (clipChanged && state == 1)
                position = 0.0;

            if (state == 0 || clip == nullptr || clip->isEmpty())
            {
                state = (clip == nullptr || clip->isEmpty()) ? 0 : state;
                level = 0.0f;
                playing.store (state != 0, std::memory_order_relaxed);
                progress.store (-1.0f, std::memory_order_relaxed);
                return;
            }

            const int length = clip->getNumSamples();
            const double ratio = clip->sampleRate / hostSampleRate;
            const double gap = loopGapSeconds * clip->sampleRate;
            const double period = (double) length + gap;
            const float* l = clip->channel[0].data();
            const float* r = clip->channel[1].data();

            for (int i = 0; i < numSamples; ++i)
            {
                if (state == 2)
                {
                    level -= rampStep;
                    if (level <= 0.0f)
                    {
                        level = 0.0f;
                        state = 0;
                        break;
                    }
                }
                else if (level < 1.0f)
                {
                    level = std::min (1.0f, level + rampStep);
                }

                if (position < (double) (length - 1))
                {
                    const int idx = (int) position;
                    const float frac = (float) (position - (double) idx);
                    outL[i] += level * (l[idx] + frac * (l[idx + 1] - l[idx]));
                    outR[i] += level * (r[idx] + frac * (r[idx + 1] - r[idx]));
                }

                position += ratio;
                if (position >= period)
                    position -= period;
            }

            playing.store (state != 0, std::memory_order_relaxed);
            progress.store (state != 0 && position < (double) length ? (float) (position / (double) length) : -1.0f,
                            std::memory_order_relaxed);
        }

    private:
        static constexpr int noCommand = 0, playCommand = 1, stopCommand = 2;

        std::atomic<int> command { noCommand };
        std::atomic<bool> playing { false };
        std::atomic<float> progress { -1.0f };

        // audio thread only
        double hostSampleRate = 44100.0;
        double position = 0.0;
        float level = 0.0f;
        float rampStep = 0.01f;
        int state = 0; // 0 stopped, 1 playing, 2 stopping
    };
}
