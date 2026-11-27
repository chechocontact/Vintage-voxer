#include "DragTile.h"

#include "../Theme/Palette.h"

#include <cmath>

namespace vv::ui
{
    DragTile::DragTile()
    {
        setTitle ("Drag to DAW");
        setDescription ("Drag the rendered clip onto a track of your DAW. Click to show the file in its folder.");
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    }

    void DragTile::setReady (bool isReady)
    {
        if (ready != isReady)
        {
            ready = isReady;
            setMouseCursor (ready ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
            repaint();
        }
    }

    void DragTile::paint (juce::Graphics& g)
    {
        const auto area = getLocalBounds().toFloat().reduced (1.0f, 2.0f).withTrimmedBottom (2.0f);
        const bool hot = ready && (isMouseOver() || pressed);

        // A recessed well with a lit edge when the clip can be dragged.
        g.setColour (colour::recess);
        g.fillRoundedRectangle (area, 5.0f);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.drawRoundedRectangle (area.reduced (1.5f), 4.0f, 2.0f);
        g.setColour (ready ? colour::amber.withAlpha (hot ? 0.95f : 0.55f) : colour::creamDim.withAlpha (0.25f));
        g.drawRoundedRectangle (area.reduced (0.5f), 5.0f, hot ? 1.6f : 1.1f);

        // Clip glyph: a little amber waveform on a "region".
        auto glyph = area.removeFromLeft (50.0f).reduced (10.0f, 11.0f);
        g.setColour ((ready ? colour::amber : colour::creamDim).withAlpha (ready ? 0.22f : 0.12f));
        g.fillRoundedRectangle (glyph, 3.0f);
        g.setColour (ready ? colour::amber : colour::creamDim.withAlpha (0.5f));
        const int bars = 9;
        for (int i = 0; i < bars; ++i)
        {
            const float t = (float) i / (float) (bars - 1);
            const float h = glyph.getHeight() * (0.18f + 0.7f * std::pow (t, 1.6f)); // a swell
            const float x = glyph.getX() + 4.0f + t * (glyph.getWidth() - 8.0f);
            g.drawLine (x, glyph.getCentreY() - h * 0.5f, x, glyph.getCentreY() + h * 0.5f, 2.0f);
        }

        g.setColour (ready ? colour::cream : colour::creamDim.withAlpha (0.6f));
        g.setFont (makeFont (13.5f, "Bold"));
        g.drawFittedText ("DRAG TO DAW", area.withTrimmedRight (8.0f).toNearestInt(), juce::Justification::centred, 1, 0.85f);
    }

    void DragTile::mouseDown (const juce::MouseEvent&)
    {
        pressed = true;
        dragStarted = false;
        repaint();
    }

    void DragTile::mouseDrag (const juce::MouseEvent& e)
    {
        if (! ready || dragStarted || e.getDistanceFromDragStart() < 5 || onPrepareFile == nullptr)
            return;

        dragStarted = true;
        const auto file = onPrepareFile();
        if (file.existsAsFile())
            juce::DragAndDropContainer::performExternalDragDropOfFiles (juce::StringArray (file.getFullPathName()), false, this);
    }

    void DragTile::mouseUp (const juce::MouseEvent&)
    {
        // A plain click: write the file (if needed) and show it in Explorer.
        if (ready && ! dragStarted && onPrepareFile != nullptr)
        {
            const auto file = onPrepareFile();
            if (file.existsAsFile())
                file.revealToUser();
        }

        pressed = false;
        dragStarted = false;
        repaint();
    }
}
