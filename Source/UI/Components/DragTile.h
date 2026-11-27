#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace vv::ui
{
    // "DRAG TO DAW": drag from this tile and drop on a track of the DAW. On the first
    // movement it asks the owner for the file (onPrepareFile writes the WAV) and starts an
    // external file drag. A click shows the file in its folder instead.
    class DragTile : public juce::Component
    {
    public:
        DragTile();

        std::function<juce::File()> onPrepareFile;

        void setReady (bool isReady);

        void paint (juce::Graphics&) override;
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;

    private:
        bool ready = false;
        bool dragStarted = false;
        bool pressed = false;
    };
}
