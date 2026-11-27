#pragma once

#include "../Components/ChoiceSelector.h"
#include "../Components/ParamKnob.h"
#include "../Components/ToggleControls.h"

#include <memory>
#include <vector>

namespace vv::ui
{
    struct SectionConfig
    {
        juce::String number;                 // "01"; empty for a plain control strip
        juce::String title;                  // "BACKVERB"
        const char* enableId = nullptr;      // LED parameter (nullptr = no LED)
        const char* mixId = nullptr;         // Dry/Wet parameter shown in the header (nullptr = none)
        int knobDiameter = 56;
        bool inlineHeader = false;           // title on the left, controls on the same rows
        juce::String mixCaption = "Dry/Wet"; // caption of the header knob
        int topReserve = 0;                  // body space kept free under the header (waveform, transport)
    };

    // One faceplate of the editor: header (number, name, LED, Dry/Wet) and framed,
    // named groups of controls. All controls are bound to parameters through the
    // APVTS; the section holds no audio state.
    class ModuleSection : public juce::Component
    {
    public:
        ModuleSection (juce::AudioProcessorValueTreeState& state, SectionConfig config, const juce::Image* faceTexture);

        void addGroup (const juce::String& title);
        void addKnob (const char* parameterId, const juce::String& caption);
        // columns > 1 lays the options out as a grid; such a selector takes `columns` cells of width.
        void addChoice (const char* parameterId, const juce::String& caption, int columns = 1);
        void addToggle (const char* parameterId, const juce::String& caption);

        void paint (juce::Graphics&) override;
        void resized() override;

        // Width the groups need, used to check that a layout fits.
        int getRequiredBodyWidth() const;

        // The area kept free by topReserve (in local coordinates), for subclasses.
        juce::Rectangle<int> getReservedArea() const;

    private:
        struct Cell
        {
            juce::Component* component = nullptr;
            int span = 1; // width in cell widths
        };

        struct Group
        {
            juce::String title;
            std::vector<Cell> cells;
            int widthInCells = 0; // sum of the spans of its cells
        };

        void addCell (std::unique_ptr<juce::Component> cell, int span = 1);
        int getCellWidth() const noexcept { return juce::jmax (64, config.knobDiameter + 10); }
        int getCellHeight() const noexcept { return config.knobDiameter + 30; }
        juce::Rectangle<int> getBodyArea() const;
        int getGroupWidth (const Group& group) const noexcept { return group.widthInCells * getCellWidth() + 2 * groupPadding; }
        std::vector<juce::Rectangle<int>> computeGroupBounds() const;

        static constexpr int groupPadding = 8;
        static constexpr int groupTitleHeight = 20;

        juce::AudioProcessorValueTreeState& apvts;
        SectionConfig config;
        const juce::Image* face;

        std::vector<Group> groups;
        std::vector<std::unique_ptr<juce::Component>> cells;
        std::unique_ptr<LedToggle> led;
        std::unique_ptr<ParamKnob> mix;
    };
}
