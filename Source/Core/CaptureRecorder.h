#pragma once

#include "Clip.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <vector>

namespace vv
{
    // Records the plugin's input while CAPTURE is on.
    //
    // The buffer is allocated in prepare() (never on the audio thread). Ownership of
    // the samples moves between the threads through the state:
    //
    //   idle ──start()──▶ recording ──stop()──▶ stopping ──(audio)──▶ finished ──take()──▶ idle
    //                         └──────────── buffer full (audio) ──────────▶┘
    //
    // The audio thread writes only in "recording"; the message thread reads only in
    // "finished". So the samples are never read and written at the same time.
    class CaptureRecorder
    {
    public:
        enum class State : int { idle, recording, stopping, finished };

        // Not real-time safe (allocates). Call when audio is not running (prepareToPlay).
        void prepare (double newSampleRate, double maxSeconds)
        {
            sampleRate = newSampleRate;
            const auto capacity = (std::size_t) std::max (1.0, std::ceil (maxSeconds * newSampleRate));
            for (auto& c : data)
                c.assign (capacity, 0.0f);

            written.store (0, std::memory_order_relaxed);
            state.store (State::idle, std::memory_order_release);
        }

        // ---- message thread -----------------------------------------------------

        // Starts a new capture. bpm is stored with it (the tempo the stutter grid uses).
        bool start (double tempoBpm) noexcept
        {
            const auto s = state.load (std::memory_order_acquire);
            if (s == State::recording || s == State::stopping || data[0].empty())
                return false;

            bpm = tempoBpm;
            written.store (0, std::memory_order_relaxed);
            livePeak.store (0.0f, std::memory_order_relaxed);
            state.store (State::recording, std::memory_order_release);
            return true;
        }

        void stop() noexcept
        {
            auto expected = State::recording;
            state.compare_exchange_strong (expected, State::stopping, std::memory_order_acq_rel);
        }

        // Abandons a capture in progress (or a finished one nobody took).
        void cancel() noexcept
        {
            stop();
            // The audio thread turns stopping into finished at its next block; a
            // finished capture is simply dropped by the next start().
        }

        // When finished: copies the recorded samples into a Clip and returns to idle.
        // Returns false when there is nothing finished to take.
        bool take (Clip& out)
        {
            if (state.load (std::memory_order_acquire) != State::finished)
                return false;

            const int n = written.load (std::memory_order_relaxed);
            out.sampleRate = sampleRate;
            out.bpm = bpm;
            out.markerSample = -1;
            for (std::size_t ch = 0; ch < 2; ++ch)
                out.channel[ch].assign (data[ch].begin(), data[ch].begin() + n);

            state.store (State::idle, std::memory_order_release);
            return true;
        }

        State getState() const noexcept { return state.load (std::memory_order_acquire); }
        bool isRecording() const noexcept
        {
            const auto s = getState();
            return s == State::recording || s == State::stopping;
        }

        // Any thread.
        double getRecordedSeconds() const noexcept { return (double) written.load (std::memory_order_relaxed) / sampleRate; }
        double getMaxSeconds() const noexcept { return (double) data[0].size() / sampleRate; }
        float getLivePeak() const noexcept { return livePeak.load (std::memory_order_relaxed); }

        // ---- audio thread -------------------------------------------------------

        // left/right may be the same pointer (mono). Never allocates.
        void process (const float* left, const float* right, int numSamples) noexcept
        {
            const auto s = state.load (std::memory_order_acquire);

            if (s == State::stopping)
            {
                state.store (State::finished, std::memory_order_release);
                return;
            }

            if (s != State::recording)
                return;

            const int capacity = (int) data[0].size();
            int pos = written.load (std::memory_order_relaxed);
            const int count = std::min (numSamples, capacity - pos);
            float peak = livePeak.load (std::memory_order_relaxed) * 0.9f;

            for (int i = 0; i < count; ++i)
            {
                float l = left[i], r = right[i];
                if (! std::isfinite (l)) l = 0.0f;
                if (! std::isfinite (r)) r = 0.0f;
                data[0][(std::size_t) (pos + i)] = l;
                data[1][(std::size_t) (pos + i)] = r;
                peak = std::max (peak, std::max (std::fabs (l), std::fabs (r)));
            }

            pos += count;
            written.store (pos, std::memory_order_relaxed);
            livePeak.store (peak, std::memory_order_relaxed);

            if (pos >= capacity)
                state.store (State::finished, std::memory_order_release);
        }

    private:
        std::vector<float> data[2];
        double sampleRate = 44100.0;
        double bpm = 120.0;
        std::atomic<int> written { 0 };
        std::atomic<float> livePeak { 0.0f };
        std::atomic<State> state { State::idle };
    };
}
