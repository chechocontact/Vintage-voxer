cmake_minimum_required(VERSION 3.25)

# The one place the product version lives. It feeds the plugin (JUCE VERSION -> Windows file
# properties, VST3 and host version, the "V1.0" in the interface) and the installer.
project(VintageVoxer VERSION 1.0.0 LANGUAGES C CXX)

if(PROJECT_VERSION_PATCH EQUAL 0)
    set(VV_VERSION_DISPLAY "V${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}")
else()
    set(VV_VERSION_DISPLAY "V${PROJECT_VERSION}")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(VV_BUILD_PLUGIN "Build the JUCE VST3 plugin (downloads JUCE)" ON)
option(VV_BUILD_TESTS "Build the JUCE-free Core tests" ON)
option(VV_ENABLE_SANITIZERS "Build Core and tests with ASan/UBSan (GCC/Clang only)" OFF)

# ---------------------------------------------------------------------------
# VoxerCore: capture, rendering and preview, WITHOUT JUCE. Shared by plugin and tests.
# ---------------------------------------------------------------------------
add_library(VoxerCore STATIC
    Source/Core/CaptureRecorder.h
    Source/Core/Clip.h
    Source/Core/ClipExchange.h
    Source/Core/DenormalGuard.h
    Source/Core/LevelMeter.h
    Source/Core/ParameterIds.h
    Source/Core/PreviewPlayer.h
    Source/Core/Settings.h
    Source/Core/SmoothedValue.h
    Source/Core/Tempo.h
    Source/Core/WavEncoder.h
    Source/DSP/Filters.h
    Source/DSP/SwellReverb.h
    Source/DSP/SwellReverb.cpp
    Source/DSP/Segmentation.h
    Source/DSP/Segmentation.cpp
    Source/DSP/BackverbRenderer.h
    Source/DSP/BackverbRenderer.cpp
    Source/DSP/StutterRenderer.h
    Source/DSP/StutterRenderer.cpp
)

target_include_directories(VoxerCore PUBLIC Source)
set_target_properties(VoxerCore PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(MSVC)
    target_compile_options(VoxerCore PRIVATE /W4 /permissive-)
else()
    target_compile_options(VoxerCore PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
endif()

if(VV_ENABLE_SANITIZERS AND NOT MSVC)
    target_compile_options(VoxerCore PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(VoxerCore PUBLIC -fsanitize=address,undefined)
endif()

# ---------------------------------------------------------------------------
# Tests (console, no JUCE)
# ---------------------------------------------------------------------------
if(VV_BUILD_TESTS)
    enable_testing()

    add_executable(CoreTests Tests/CoreTests.cpp)
    target_link_libraries(CoreTests PRIVATE VoxerCore)

    if(MSVC)
        target_compile_options(CoreTests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(CoreTests PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    add_test(NAME CoreTests COMMAND CoreTests)
endif()

# ---------------------------------------------------------------------------
# VST3 plugin
# ---------------------------------------------------------------------------
if(VV_BUILD_PLUGIN)
    include(FetchContent)

    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        9.0.5
        GIT_SHALLOW    TRUE
        GIT_CONFIG     core.longpaths=true)

    FetchContent_MakeAvailable(JUCE)

    juce_add_plugin(VintageVoxer
        VERSION                  ${PROJECT_VERSION}
        DESCRIPTION              "Vintage Voxer - reverse reverb swells and on-beat vocal stutters"
        COMPANY_COPYRIGHT        "Copyright (c) 2026 Vintage Voxer"
        COMPANY_NAME             "Vintage Voxer"
        PRODUCT_NAME             "Vintage Voxer"
        BUNDLE_ID                com.vintagevoxer.VintageVoxer
        PLUGIN_MANUFACTURER_CODE Vvxr
        PLUGIN_CODE              Vvx1
        FORMATS                  VST3
        IS_SYNTH                 FALSE
        NEEDS_MIDI_INPUT         FALSE
        NEEDS_MIDI_OUTPUT        FALSE
        IS_MIDI_EFFECT           FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        VST3_CATEGORIES          Fx
        COPY_PLUGIN_AFTER_BUILD  FALSE)

    target_sources(VintageVoxer PRIVATE
        Source/PluginProcessor.h
        Source/PluginProcessor.cpp
        Source/PluginEditor.h
        Source/PluginEditor.cpp
        Source/Plugin/Parameters.h
        Source/Plugin/Parameters.cpp
        Source/Plugin/RenderWorker.h
        Source/Plugin/RenderWorker.cpp
        Source/UI/Theme/Palette.h
        Source/UI/Theme/Textures.h
        Source/UI/Theme/Textures.cpp
        Source/UI/Theme/VintageLookAndFeel.h
        Source/UI/Theme/VintageLookAndFeel.cpp
        Source/UI/Components/HostContextMenu.h
        Source/UI/Components/ParamKnob.h
        Source/UI/Components/ParamKnob.cpp
        Source/UI/Components/ChoiceSelector.h
        Source/UI/Components/ChoiceSelector.cpp
        Source/UI/Components/ToggleControls.h
        Source/UI/Components/ToggleControls.cpp
        Source/UI/Components/LevelSlider.h
        Source/UI/Components/LevelSlider.cpp
        Source/UI/Components/TransportButton.h
        Source/UI/Components/TransportButton.cpp
        Source/UI/Components/DragTile.h
        Source/UI/Components/DragTile.cpp
        Source/UI/Components/WaveformDisplay.h
        Source/UI/Components/WaveformDisplay.cpp
        Source/UI/Modules/ModuleSection.h
        Source/UI/Modules/ModuleSection.cpp
        Source/UI/Modules/VoxSection.h
        Source/UI/Modules/VoxSection.cpp)

    target_compile_definitions(VintageVoxer PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)

    target_link_libraries(VintageVoxer
        PRIVATE
            VoxerCore
            juce::juce_audio_utils
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)

    # Windows installer script (Inno Setup), with the product version filled in.
    configure_file(installer/VintageVoxer.iss.in ${CMAKE_BINARY_DIR}/installer/VintageVoxer.iss @ONLY)
endif()
