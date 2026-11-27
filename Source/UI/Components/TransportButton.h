#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace vv::ui
{
    // The big transport keys of each section (CAPTURE, PREVIEW): a machined key with a
    // lamp and an engraved label. The owner sets the lamp and the label every tick.
    // With setClickingTogglesState (true) it is a latching switch (+ DRY, + WORD) whose
    // lamp shows the toggle state (bound to a parameter by a ButtonAttachment).
    class TransportButton : public juce::Button
    {
    public:
        enum class Lamp { record, amber };

        TransportButton (const juce::String& name, Lamp lampColour);

        // lit: the lamp is on; blink: it pulses (recording).
        void setDisplay (const juce::String& label, bool lit, bool blink);
        void setBlinkPhase (float phase01);

        void paintButton (juce::Graphics&, bool highlighted, bool down) override;

    private:
        Lamp lamp;
        juce::String text;
        bool lampOn = false, blinking = false;
        float blinkPhase = 0.0f;
    };

    // Small square key with an arrow (previous / next word).
    class ArrowKey : public juce::Button
    {
    public:
        ArrowKey (const juce::String& name, bool pointsRight);
        void paintButton (juce::Graphics&, bool highlighted, bool down) override;

    private:
        bool right;
    };
}
