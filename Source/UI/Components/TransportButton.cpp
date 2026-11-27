#include "TransportButton.h"

#include "../Theme/Palette.h"

#include <cmath>

namespace vv::ui
{
    namespace
    {
        void paintKey (juce::Graphics& g, juce::Rectangle<float> body, bool enabled, bool highlighted, bool down)
        {
            if (down)
                body = body.translated (0.0f, 1.0f);

            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.fillRoundedRectangle (body.translated (0.0f, 2.0f), 5.0f);

            g.setGradientFill (juce::ColourGradient (down ? colour::recess : juce::Colour (0xff3a3d41), 0.0f, body.getY(),
                                                     down ? juce::Colour (0xff222427) : colour::recess, 0.0f, body.getBottom(), false));
            g.fillRoundedRectangle (body, 5.0f);

            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.drawLine (body.getX() + 5.0f, body.getY() + 1.5f, body.getRight() - 5.0f, body.getY() + 1.5f, 1.0f);

            g.setColour ((highlighted && enabled ? colour::cream : colour::creamDim).withAlpha (enabled ? 1.0f : 0.4f));
            g.drawRoundedRectangle (body.reduced (0.5f), 5.0f, 1.2f);
        }
    }

    TransportButton::TransportButton (const juce::String& name, Lamp lampColour)
        : juce::Button (name), lamp (lampColour), text (name)
    {
        setTitle (name);
    }

    void TransportButton::setDisplay (const juce::String& label, bool lit, bool blink)
    {
        if (text != label || lampOn != lit || blinking != blink)
        {
            text = label;
            lampOn = lit;
            blinking = blink;
            setTitle (label);
            repaint();
        }
    }

    void TransportButton::setBlinkPhase (float phase01)
    {
        if (blinking && std::abs (phase01 - blinkPhase) > 0.02f)
        {
            blinkPhase = phase01;
            repaint();
        }
    }

    void TransportButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
    {
        const bool enabled = isEnabled();
        const auto body = getLocalBounds().toFloat().reduced (1.0f, 2.0f).withTrimmedBottom (2.0f);
        paintKey (g, body, enabled, highlighted, down);

        // Lamp on the left.
        const auto on = lamp == Lamp::record ? colour::record : colour::amber;
        const auto off = lamp == Lamp::record ? colour::recordDim : colour::amberDim;
        const bool lit = getClickingTogglesState() ? getToggleState() : lampOn; // switches follow their parameter
        const float pulse = blinking ? 0.55f + 0.45f * std::cos (blinkPhase * juce::MathConstants<float>::twoPi) : 1.0f;
        const auto lampArea = juce::Rectangle<float> (12.0f, 12.0f).withCentre ({ body.getX() + 22.0f, body.getCentreY() + (down ? 1.0f : 0.0f) });

        g.setColour (colour::recess);
        g.fillEllipse (lampArea.expanded (2.5f));
        if (lit)
        {
            g.setColour (on.withAlpha (0.30f * pulse));
            g.fillEllipse (lampArea.expanded (7.0f));
        }
        g.setColour (lit ? on.withMultipliedBrightness (0.6f + 0.4f * pulse) : off);
        g.fillEllipse (lampArea);

        // Label.
        g.setColour (colour::cream.withAlpha (enabled ? 1.0f : 0.4f));
        g.setFont (makeFont (15.0f, "Bold"));
        g.drawFittedText (text, body.withTrimmedLeft (36.0f).withTrimmedRight (8.0f).translated (0.0f, down ? 1.0f : 0.0f).toNearestInt(),
                          juce::Justification::centred, 1, 0.8f);
    }

    ArrowKey::ArrowKey (const juce::String& name, bool pointsRight) : juce::Button (name), right (pointsRight)
    {
        setTitle (name);
    }

    void ArrowKey::paintButton (juce::Graphics& g, bool highlighted, bool down)
    {
        const auto body = getLocalBounds().toFloat().reduced (1.0f, 2.0f).withTrimmedBottom (2.0f);
        paintKey (g, body, isEnabled(), highlighted, down);

        const auto c = body.getCentre().translated (0.0f, down ? 1.0f : 0.0f);
        const float s = 6.0f, d = right ? 1.0f : -1.0f;
        juce::Path arrow;
        arrow.addTriangle (c.x - d * s * 0.6f, c.y - s, c.x - d * s * 0.6f, c.y + s, c.x + d * s * 0.8f, c.y);
        g.setColour (colour::cream.withAlpha (isEnabled() ? 1.0f : 0.35f));
        g.fillPath (arrow);
    }
}
