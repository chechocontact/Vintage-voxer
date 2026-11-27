#pragma once

#include "../Components/DragTile.h"
#include "../Components/TransportButton.h"
#include "../Components/WaveformDisplay.h"
#include "ModuleSection.h"

#include <functional>
#include <memory>

namespace vv::ui
{
    struct VoxConfig
    {
        SectionConfig section;          // number, title, Output knob in the header
        const char* switchId = nullptr; // latching switch next to the transport (+ DRY / + WORD)
        juce::String switchText;
        juce::String resultCaption;     // "SWELL" / "STUTTER"
        bool wordKeys = false;          // previous / next word keys (StutterVox)
    };

    // One of the two tools: a Vintage Maker faceplate with a waveform window and a row
    // of transport keys above its knob groups.
    //
    //   [ waveform: CAPTURE lane / RESULT lane                                   ]
    //   [ CAPTURE ] [ PREVIEW ] [ + SWITCH ] [<][>]                [ DRAG TO DAW ]
    //   [ knob groups ...                                                         ]
    class VoxSection : public ModuleSection
    {
    public:
        VoxSection (juce::AudioProcessorValueTreeState& state, VoxConfig config, const juce::Image* faceTexture);

        std::function<void()> onCapture, onPreview;
        std::function<void (int)> onWordStep;

        WaveformDisplay& getDisplay() noexcept { return display; }
        DragTile& getDragTile() noexcept { return dragTile; }

        // 30 Hz, from the editor.
        void updateTransport (bool capturing, bool previewing, bool hasResult, float blinkPhase);

        void resized() override;

        static constexpr int reservedHeight = 340;

    private:
        VoxConfig voxConfig;
        WaveformDisplay display;
        TransportButton captureKey { "CAPTURE", TransportButton::Lamp::record };
        TransportButton previewKey { "PREVIEW", TransportButton::Lamp::amber };
        std::unique_ptr<TransportButton> switchKey;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> switchAttachment;
        ArrowKey previousWord { "Previous word", false }, nextWord { "Next word", true };
        DragTile dragTile;
    };
}
