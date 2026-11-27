#include "RenderWorker.h"

#include "DSP/BackverbRenderer.h"
#include "DSP/StutterRenderer.h"

namespace vv
{
    RenderWorker::RenderWorker() : juce::Thread ("Vintage Voxer render")
    {
        startThread();
    }

    RenderWorker::~RenderWorker()
    {
        signalThreadShouldExit();
        notify();
        stopThread (4000);
    }

    void RenderWorker::submit (Job job)
    {
        {
            const std::lock_guard<std::mutex> guard (lock);
            waiting[(int) job.section] = std::move (job);
        }
        notify();
    }

    std::vector<RenderWorker::Result> RenderWorker::collect()
    {
        const std::lock_guard<std::mutex> guard (lock);
        std::vector<Result> out;
        out.swap (finished);
        return out;
    }

    bool RenderWorker::isBusy (Section section) const
    {
        const std::lock_guard<std::mutex> guard (lock);
        return rendering[(int) section] || waiting[(int) section].has_value();
    }

    void RenderWorker::run()
    {
        while (! threadShouldExit())
        {
            std::optional<Job> job;
            {
                const std::lock_guard<std::mutex> guard (lock);
                for (int s = 0; s < numSections && ! job; ++s)
                {
                    if (waiting[s])
                    {
                        job = std::move (waiting[s]);
                        waiting[s].reset();
                        rendering[s] = true;
                    }
                }
            }

            if (! job)
            {
                wait (250);
                continue;
            }

            auto clip = std::make_shared<Clip>();
            if (job->capture != nullptr && ! job->capture->isEmpty())
            {
                if (job->section == Section::backverb)
                    *clip = backverb::render (*job->capture, job->backverb, job->bpm);
                else if (job->words != nullptr)
                    *clip = stutter::render (*job->capture, *job->words, job->stutter, job->bpm);
            }

            const std::lock_guard<std::mutex> guard (lock);
            rendering[(int) job->section] = false;
            finished.push_back ({ job->section, job->generation, std::move (clip) });
        }
    }
}
