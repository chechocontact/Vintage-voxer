#pragma once

#include "PluginProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

// The Vintage Voxer interface: the Vintage Maker cabinet (wood, metal faceplates,
// cream engraving, amber lamps) holding two separate tools side by side,
// 01 BACKVERB and 02 STUTTERVOX. The editor only calls the processor's
// message-thread API and the APVTS attachments of its controls; it holds no audio.
class VintageVoxerEditor final : public juce::AudioProcessorEditor,
                                 private juce::Timer
{
public:
    explicit VintageVoxerEditor (VintageVoxerAudioProcessor&);
    ~VintageVoxerEditor() override;

    void resized() override;

private:
    class Content;

    void timerCallback() override;

    std::unique_ptr<Content> content;
};
