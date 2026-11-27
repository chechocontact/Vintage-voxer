#pragma once

#include "Core/Settings.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace vv
{
    // Host parameters (APVTS) of both sections and the master strip, and their
    // conversion to the JUCE-free settings structs of the Core.
    namespace parameters
    {
        juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

        // Any thread (atomic parameter reads).
        BackverbSettings readBackverb (const juce::AudioProcessorValueTreeState& state);
        StutterSettings readStutter (const juce::AudioProcessorValueTreeState& state); // wordIndex left at 0
    }
}
