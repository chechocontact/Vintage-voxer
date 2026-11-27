#pragma once

// Stable host parameter IDs. Never rename one: hosts store automation and
// projects by these strings. Shared by the plugin and the (JUCE-free) tests.
namespace vv::param
{
    // Backverb section
    inline constexpr const char* bvMode = "bv_mode";
    inline constexpr const char* bvLength = "bv_length";
    inline constexpr const char* bvSize = "bv_size";
    inline constexpr const char* bvTone = "bv_tone";
    inline constexpr const char* bvWidth = "bv_width";
    inline constexpr const char* bvTremolo = "bv_tremolo";
    inline constexpr const char* bvDepth = "bv_depth";
    inline constexpr const char* bvOutput = "bv_output";
    inline constexpr const char* bvWithDry = "bv_with_dry";

    // StutterVox section
    inline constexpr const char* svRepeats = "sv_repeats";
    inline constexpr const char* svRate = "sv_rate";
    inline constexpr const char* svGate = "sv_gate";
    inline constexpr const char* svShape = "sv_shape";
    inline constexpr const char* svPan = "sv_pan";
    inline constexpr const char* svEffect = "sv_effect";
    inline constexpr const char* svAmount = "sv_amount";
    inline constexpr const char* svOutput = "sv_output";
    inline constexpr const char* svWithWord = "sv_with_word";

    // Master
    inline constexpr const char* outputGain = "out_gain";
    inline constexpr const char* monitorMute = "monitor_mute";

    // Choice labels (index = enum value in Core/Settings.h).
    inline constexpr const char* bvModeChoices[] = { "Vocal", "Instrument" };
    inline constexpr const char* bvLengthChoices[] = { "1/4 Bar", "1/2 Bar", "1 Bar" };
    inline constexpr const char* bvTremoloChoices[] = { "Off", "1/8", "1/16", "1/32" };
    inline constexpr const char* svRepeatsChoices[] = { "2", "4", "8" };
    inline constexpr const char* svRateChoices[] = { "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/32T" };
    inline constexpr const char* svShapeChoices[] = { "Off", "Fade In", "Fade Out" };
    inline constexpr const char* svEffectChoices[] = { "None", "Phone", "Chorus", "Backverb" };

    // Gain ranges (dB).
    inline constexpr float sectionOutputMinDb = -24.0f;
    inline constexpr float sectionOutputMaxDb = 12.0f;
    inline constexpr float masterGainMinDb = -24.0f;
    inline constexpr float masterGainMaxDb = 24.0f;
}
