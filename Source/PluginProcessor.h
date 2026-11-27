#pragma once

#include "Core/CaptureRecorder.h"
#include "Core/ClipExchange.h"
#include "Core/LevelMeter.h"
#include "Core/PreviewPlayer.h"
#include "Core/Settings.h"
#include "Core/SmoothedValue.h"
#include "Plugin/RenderWorker.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <memory>
#include <vector>

// Vintage Voxer: two separate tools in one plugin.
//
//   BACKVERB    capture -> reverse reverb swell -> preview -> drag the WAV into the DAW
//   STUTTERVOX  capture -> pick a word -> on-beat stutter -> preview -> drag the WAV
//
// The two sections never mix: each has its own capture, its own render and its own
// preview, and only one section captures or previews at a time. The input always
// passes through unchanged (muted while a preview plays, if "Mute input" is on).
//
// Threads:
//   audio    - records the input (CaptureRecorder), plays previews (PreviewPlayer).
//              No allocation, no locks: clips arrive through ClipExchange.
//   message  - a 30 Hz timer takes finished captures, watches the parameters and sends
//              render jobs, publishes finished renders. The editor calls the public API.
//   render   - RenderWorker builds the clips (reverb, stutter) in the background.
class VintageVoxerAudioProcessor final : public juce::AudioProcessor,
                                         private juce::Timer
{
public:
    VintageVoxerAudioProcessor();
    ~VintageVoxerAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- message thread (the editor) -------------------------------------------------

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }

    void toggleCapture (vv::Section);
    void togglePreview (vv::Section);
    void selectWord (int index);
    void stepWord (int delta);

    bool isCapturing (vv::Section) const noexcept;
    double getCaptureSeconds (vv::Section) const noexcept;
    double getMaxCaptureSeconds() const noexcept { return maxCaptureSeconds; }
    float getCaptureLevel (vv::Section) const noexcept;
    bool isPreviewing (vv::Section) const noexcept;
    float getPreviewProgress (vv::Section) const noexcept;
    bool isRendering (vv::Section) const;

    std::shared_ptr<const vv::Clip> getCapture (vv::Section s) const noexcept { return captures[(std::size_t) s]; }
    std::shared_ptr<const vv::Clip> getResult (vv::Section s) const noexcept { return results[(std::size_t) s]; }
    std::shared_ptr<const std::vector<vv::WordSegment>> getWords() const noexcept { return words; }
    int getSelectedWord() const noexcept { return selectedWord; }

    // Grows whenever a capture, a result or the word list changes (the editor redraws).
    std::uint64_t getChangeCount() const noexcept { return changeCount; }

    double getHostBpm() const noexcept { return hostBpm.load (std::memory_order_relaxed); }
    const juce::String& getStatus() const noexcept { return status; }
    const vv::LevelMeter& getOutputMeter() const noexcept { return outputMeter; }

    // Writes the current result as a 24-bit WAV in the export folder (reused while the
    // result does not change). Returns the file, or an empty File when there is nothing.
    juce::File exportResult (vv::Section);
    static juce::File getExportFolder();

    static constexpr double maxCaptureSeconds = 20.0;

private:
    void timerCallback() override;
    void takeFinishedCaptures();
    void scheduleRenders();
    void collectRenders();
    void setStatus (const juce::String& text);
    void markChanged() noexcept { ++changeCount; }

    juce::AudioProcessorValueTreeState state;

    // Audio thread (and lock-free reads)
    std::array<vv::CaptureRecorder, vv::numSections> recorders;
    std::array<vv::PreviewPlayer, vv::numSections> players;
    std::array<vv::ClipExchange<vv::Clip>, vv::numSections> exchanges;
    std::array<std::vector<float>, 2> scratch;
    vv::LinearSmoothedValue inputGain, outputGain;
    vv::LevelMeter outputMeter;
    std::atomic<double> hostBpm { 120.0 };
    std::atomic<bool> prepared { false };

    // Message thread
    vv::RenderWorker worker;
    std::array<std::shared_ptr<const vv::Clip>, vv::numSections> captures, results;
    std::shared_ptr<const std::vector<vv::WordSegment>> words;
    int selectedWord = 0;
    std::uint64_t changeCount = 1;
    juce::String status;

    vv::BackverbSettings lastBackverb;
    vv::StutterSettings lastStutter;
    double lastBpm = 0.0;
    std::array<bool, vv::numSections> dirty {};
    std::array<double, vv::numSections> dirtySince {};
    std::array<std::uint64_t, vv::numSections> generation {};
    std::array<std::uint64_t, vv::numSections> exportedGeneration {};
    std::array<std::uint64_t, vv::numSections> resultGeneration {};
    std::array<juce::File, vv::numSections> exportedFile;

    // Expires with the processor; lets a state change posted to the message thread
    // notice that the plugin has gone.
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VintageVoxerAudioProcessor)
};
