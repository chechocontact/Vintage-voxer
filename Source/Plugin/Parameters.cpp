#include "Parameters.h"

#include "Core/ParameterIds.h"

#include <cmath>
#include <iterator>
#include <memory>

namespace vv::parameters
{
    namespace
    {
        using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

        template <std::size_t N>
        juce::StringArray toStringArray (const char* const (&items)[N])
        {
            juce::StringArray result;
            for (const char* item : items)
                result.add (item);
            return result;
        }

        template <std::size_t N>
        void addChoice (Layout& layout, const char* id, const juce::String& name, const char* const (&items)[N], int defaultIndex)
        {
            layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, toStringArray (items), defaultIndex));
        }

        void addPercent (Layout& layout, const char* id, const juce::String& name, float defaultValue, float minimum = 0.0f)
        {
            auto attributes = juce::AudioParameterFloatAttributes()
                                  .withLabel ("%")
                                  .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; })
                                  .withValueFromStringFunction ([] (const juce::String& text) { return text.getFloatValue() / 100.0f; });

            layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name,
                                                                     juce::NormalisableRange<float> (minimum, 1.0f, 0.001f),
                                                                     defaultValue, attributes));
        }

        void addDecibels (Layout& layout, const char* id, const juce::String& name, float minimum, float maximum, float defaultValue)
        {
            auto attributes = juce::AudioParameterFloatAttributes()
                                  .withLabel ("dB")
                                  .withStringFromValueFunction ([] (float v, int)
                                                                {
                                                                    const auto text = juce::String (v, 1) + " dB";
                                                                    return v > 0.05f ? "+" + text : text;
                                                                })
                                  .withValueFromStringFunction ([] (const juce::String& text) { return text.getFloatValue(); });

            layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name,
                                                                     juce::NormalisableRange<float> (minimum, maximum, 0.1f),
                                                                     defaultValue, attributes));
        }

        void addBool (Layout& layout, const char* id, const juce::String& name, bool defaultValue)
        {
            layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, defaultValue));
        }

        float get (const juce::AudioProcessorValueTreeState& state, const char* id) noexcept
        {
            if (auto* value = state.getRawParameterValue (id))
                return value->load (std::memory_order_relaxed);

            jassertfalse;
            return 0.0f;
        }

        template <typename Enum>
        Enum getChoice (const juce::AudioProcessorValueTreeState& state, const char* id, int count) noexcept
        {
            return (Enum) juce::jlimit (0, count - 1, (int) std::lround (get (state, id)));
        }
    }

    Layout createLayout()
    {
        Layout layout;

        // Backverb
        addChoice (layout, param::bvMode, "Backverb Mode", param::bvModeChoices, 0);
        addChoice (layout, param::bvLength, "Backverb Length", param::bvLengthChoices, 1);
        addPercent (layout, param::bvSize, "Backverb Size", 0.6f);
        addPercent (layout, param::bvTone, "Backverb Tone", 0.5f);
        addPercent (layout, param::bvWidth, "Backverb Width", 0.5f);
        addChoice (layout, param::bvTremolo, "Backverb Tremolo", param::bvTremoloChoices, 0);
        addPercent (layout, param::bvDepth, "Backverb Tremolo Depth", 0.5f);
        addDecibels (layout, param::bvOutput, "Backverb Output", param::sectionOutputMinDb, param::sectionOutputMaxDb, 0.0f);
        addBool (layout, param::bvWithDry, "Backverb Include Dry", false);

        // StutterVox
        addChoice (layout, param::svRepeats, "Stutter Repeats", param::svRepeatsChoices, 1);
        addChoice (layout, param::svRate, "Stutter Rate", param::svRateChoices, (int) StutterRate::sixteenth);
        addPercent (layout, param::svGate, "Stutter Gate", 0.85f, 0.25f);
        addChoice (layout, param::svShape, "Stutter Shape", param::svShapeChoices, 0);
        addPercent (layout, param::svPan, "Stutter Pan", 0.0f);
        addChoice (layout, param::svEffect, "Stutter Effect", param::svEffectChoices, 0);
        addPercent (layout, param::svAmount, "Stutter Effect Amount", 0.5f);
        addDecibels (layout, param::svOutput, "Stutter Output", param::sectionOutputMinDb, param::sectionOutputMaxDb, 0.0f);
        addBool (layout, param::svWithWord, "Stutter Include Word", true);

        // Master
        addDecibels (layout, param::outputGain, "Output", param::masterGainMinDb, param::masterGainMaxDb, 0.0f);
        addBool (layout, param::monitorMute, "Mute Input While Previewing", true);

        return layout;
    }

    BackverbSettings readBackverb (const juce::AudioProcessorValueTreeState& state)
    {
        BackverbSettings s;
        s.mode = getChoice<BackverbMode> (state, param::bvMode, (int) std::size (param::bvModeChoices));
        s.length = getChoice<SwellLength> (state, param::bvLength, (int) std::size (param::bvLengthChoices));
        s.size = get (state, param::bvSize);
        s.tone = get (state, param::bvTone);
        s.width = get (state, param::bvWidth);
        s.tremolo = getChoice<TremoloRate> (state, param::bvTremolo, (int) std::size (param::bvTremoloChoices));
        s.depth = get (state, param::bvDepth);
        s.outputDb = get (state, param::bvOutput);
        s.withDry = get (state, param::bvWithDry) > 0.5f;
        return s;
    }

    StutterSettings readStutter (const juce::AudioProcessorValueTreeState& state)
    {
        StutterSettings s;
        s.repeats = getChoice<StutterRepeats> (state, param::svRepeats, (int) std::size (param::svRepeatsChoices));
        s.rate = getChoice<StutterRate> (state, param::svRate, (int) std::size (param::svRateChoices));
        s.gate = get (state, param::svGate);
        s.shape = getChoice<StutterShape> (state, param::svShape, (int) std::size (param::svShapeChoices));
        s.pan = get (state, param::svPan);
        s.effect = getChoice<StutterEffect> (state, param::svEffect, (int) std::size (param::svEffectChoices));
        s.amount = get (state, param::svAmount);
        s.outputDb = get (state, param::svOutput);
        s.withWord = get (state, param::svWithWord) > 0.5f;
        return s;
    }
}
