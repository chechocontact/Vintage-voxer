#include "VoxSection.h"

namespace vv::ui
{
    namespace
    {
        SectionConfig withReserve (SectionConfig c)
        {
            c.topReserve = VoxSection::reservedHeight;
            return c;
        }
    }

    VoxSection::VoxSection (juce::AudioProcessorValueTreeState& state, VoxConfig config, const juce::Image* faceTexture)
        : ModuleSection (state, withReserve (config.section), faceTexture),
          voxConfig (std::move (config)),
          display (voxConfig.resultCaption, voxConfig.wordKeys)
    {
        addAndMakeVisible (display);

        addAndMakeVisible (captureKey);
        captureKey.onClick = [this] { if (onCapture) onCapture(); };

        addAndMakeVisible (previewKey);
        previewKey.onClick = [this] { if (onPreview) onPreview(); };

        if (voxConfig.switchId != nullptr)
        {
            switchKey = std::make_unique<TransportButton> (voxConfig.switchText, TransportButton::Lamp::amber);
            switchKey->setClickingTogglesState (true);
            addAndMakeVisible (*switchKey);
            switchAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, voxConfig.switchId, *switchKey);
        }

        if (voxConfig.wordKeys)
        {
            addAndMakeVisible (previousWord);
            addAndMakeVisible (nextWord);
            previousWord.onClick = [this] { if (onWordStep) onWordStep (-1); };
            nextWord.onClick = [this] { if (onWordStep) onWordStep (1); };
        }

        addAndMakeVisible (dragTile);
    }

    void VoxSection::updateTransport (bool capturing, bool previewing, bool hasResult, float blinkPhase)
    {
        captureKey.setDisplay (capturing ? "STOP" : "CAPTURE", capturing, capturing);
        captureKey.setBlinkPhase (blinkPhase);

        previewKey.setDisplay (previewing ? "STOP" : "PREVIEW", previewing, false);
        previewKey.setEnabled (hasResult || previewing);
        dragTile.setReady (hasResult && ! capturing);
    }

    void VoxSection::resized()
    {
        ModuleSection::resized();

        auto area = getReservedArea();
        auto row = area.removeFromBottom (52);
        area.removeFromBottom (10);
        display.setBounds (area.withTrimmedTop (4));

        dragTile.setBounds (row.removeFromRight (168));
        captureKey.setBounds (row.removeFromLeft (122));
        row.removeFromLeft (8);
        previewKey.setBounds (row.removeFromLeft (122));
        row.removeFromLeft (8);

        if (switchKey != nullptr)
        {
            switchKey->setBounds (row.removeFromLeft (112));
            row.removeFromLeft (8);
        }

        if (voxConfig.wordKeys)
        {
            previousWord.setBounds (row.removeFromLeft (36));
            row.removeFromLeft (4);
            nextWord.setBounds (row.removeFromLeft (36));
        }
    }
}
