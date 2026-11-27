#include "ChoiceSelector.h"

#include "../Theme/Palette.h"

namespace vv::ui
{
    ChoiceSelector::ChoiceSelector (juce::AudioProcessorValueTreeState& state, const char* parameterId, juce::String captionText,
                                    int numColumns)
        : parameter (state.getParameter (parameterId)), caption (std::move (captionText)), columns (juce::jmax (1, numColumns))
    {
        setTitle (caption);

        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (parameter))
            options = choice->choices;

        attachment = std::make_unique<juce::ParameterAttachment> (*parameter, [this] (float value)
        {
            selected = juce::jlimit (0, juce::jmax (0, options.size() - 1), (int) std::lround (value));
            repaint();
        });
        attachment->sendInitialUpdate();
    }

    juce::Rectangle<int> ChoiceSelector::getOptionsArea() const
    {
        const int height = juce::jmax (1, getHeight() - textHeight);
        return juce::Rectangle<int> (getWidth() - 8, juce::jmin (height, 22 * getNumRows()))
                   .withCentre ({ getWidth() / 2, height / 2 });
    }

    void ChoiceSelector::paint (juce::Graphics& g)
    {
        const auto area = getOptionsArea().toFloat();
        const int rows = getNumRows();
        const float rowHeight = area.getHeight() / (float) rows;
        const float columnWidth = area.getWidth() / (float) columns;

        g.setColour (colour::recess);
        g.fillRoundedRectangle (area, 4.0f);
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.drawRoundedRectangle (area, 4.0f, 1.0f);

        for (int i = 0; i < options.size(); ++i)
        {
            auto row = juce::Rectangle<float> (area.getX() + columnWidth * (float) (i % columns) + 2.0f,
                                               area.getY() + rowHeight * (float) (i / columns) + 1.0f,
                                               columnWidth - 4.0f, rowHeight - 2.0f);
            const bool on = i == selected;

            if (on)
            {
                g.setColour (colour::amber.withAlpha (0.18f));
                g.fillRoundedRectangle (row, 3.0f);
                g.setColour (colour::amber);
                g.fillEllipse (row.getX() + 5.0f, row.getCentreY() - 2.5f, 5.0f, 5.0f);
            }

            g.setColour (on ? colour::cream : colour::creamDim);
            g.setFont (makeFont (11.0f, on ? "Bold" : "Regular"));
            g.drawFittedText (options[i], row.withTrimmedLeft (10.0f).withTrimmedRight (1.0f).toNearestInt(), juce::Justification::centred, 1, 0.75f);
        }

        g.setColour (colour::cream);
        g.setFont (makeFont (11.5f, "Bold"));
        g.drawText (caption.toUpperCase(), getLocalBounds().withTop (getHeight() - textHeight).removeFromTop (16),
                    juce::Justification::centred, false);
    }

    void ChoiceSelector::mouseDown (const juce::MouseEvent& e)
    {
        if (e.mods.isPopupMenu())
        {
            showHostContextMenu (*this, parameter);
            return;
        }

        const auto area = getOptionsArea();
        if (options.isEmpty() || ! area.contains (e.getPosition()))
            return;

        const int row = juce::jlimit (0, getNumRows() - 1, (e.y - area.getY()) * getNumRows() / juce::jmax (1, area.getHeight()));
        const int column = juce::jlimit (0, columns - 1, (e.x - area.getX()) * columns / juce::jmax (1, area.getWidth()));
        const int index = row * columns + column;

        if (index < options.size())
            attachment->setValueAsCompleteGesture ((float) index);
    }
}
