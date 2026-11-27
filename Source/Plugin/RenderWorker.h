#pragma once

#include "Core/Clip.h"
#include "Core/Settings.h"

#include <juce_core/juce_core.h>

#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

namespace vv
{
    // Background thread that renders the Backverb and StutterVox clips, so the message
    // thread (the interface) never waits for a reverb and the audio thread never renders.
    //
    // The message thread submits jobs and collects results; each section keeps only its
    // newest job (a newer one replaces a waiting one), and every job carries a
    // generation number so stale results can be recognised and dropped.
    class RenderWorker : private juce::Thread
    {
    public:
        struct Job
        {
            Section section = Section::backverb;
            std::uint64_t generation = 0;
            std::shared_ptr<const Clip> capture;
            std::shared_ptr<const std::vector<WordSegment>> words; // StutterVox only
            BackverbSettings backverb;
            StutterSettings stutter;
            double bpm = 120.0;
        };

        struct Result
        {
            Section section = Section::backverb;
            std::uint64_t generation = 0;
            std::shared_ptr<const Clip> clip;
        };

        RenderWorker();
        ~RenderWorker() override;

        // Message thread.
        void submit (Job job);
        std::vector<Result> collect();
        bool isBusy (Section section) const;

    private:
        void run() override;

        mutable std::mutex lock;
        std::optional<Job> waiting[numSections];
        bool rendering[numSections] {};
        std::vector<Result> finished;
    };
}
