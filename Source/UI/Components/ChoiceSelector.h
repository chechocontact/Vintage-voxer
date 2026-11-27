#pragma once

#include "HostContextMenu.h"

#include <memory>

namespace vv::ui
{
    // Selector for a choice parameter: the options are stacked and one click picks one.
    // With columns > 1 they fill a grid row by row (used by the stutter Rate: straight
    // values on the left, triplets on the right).
    class ChoiceSelector : public juce::Component
    {
    public:
        ChoiceSelector (juce::AudioProcessorValueTreeState& state, const char* parameterId, juce::String captionText,
                        int numColumns = 1);

        void resized() override {}
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;

    private:
        static constexpr int textHeight = 30;

        juce::Rectangle<int> getOptionsArea() const;
        int getNumRows() const noexcept { return juce::jmax (1, (options.size() + columns - 1) / columns); }

        juce::RangedAudioParameter* parameter = nullptr;
        juce::StringArray options;
        juce::String caption;
        int columns = 1;
        int selected = 0;
        std::unique_ptr<juce::ParameterAttachment> attachment;
    };
}
