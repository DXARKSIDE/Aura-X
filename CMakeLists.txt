# ==============================================================================
#  Aura X — "Shape Emotion Into Sound."
#  Hybrid synthesizer plugin. VST3 / AU / Standalone.
#
#  Layout:
#    aurax_dsp     — pure C++20 DSP core (header-only, no JUCE). Unit-testable
#                    anywhere, including CI containers with no audio stack.
#    AuraX         — JUCE plugin shell (processor, editor, parameters).
#    aurax_tests   — DSP unit tests (no JUCE required).
#
#  Configure:
#    cmake -B build -DCMAKE_BUILD_TYPE=Release
#    cmake --build build --target AuraX_VST3 AuraX_AU AuraX_Standalone
#  DSP tests only (no JUCE download):
#    cmake -B build -DAURAX_BUILD_PLUGIN=OFF && cmake --build build && ctest
# ==============================================================================
cmake_minimum_required(VERSION 3.22)
project(AuraX VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(AURAX_BUILD_PLUGIN "Build the JUCE plugin targets" ON)
option(AURAX_BUILD_TESTS  "Build DSP unit tests"          ON)

# ------------------------------------------------------------------ DSP core
add_library(aurax_dsp INTERFACE)
target_include_directories(aurax_dsp INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/source)
target_compile_features(aurax_dsp INTERFACE cxx_std_20)

if(MSVC)
    target_compile_options(aurax_dsp INTERFACE /fp:fast)
else()
    target_compile_options(aurax_dsp INTERFACE -ffast-math -fno-finite-math-only)
endif()

# ------------------------------------------------------------------ Plugin
if(AURAX_BUILD_PLUGIN)
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.4
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)

    juce_add_plugin(AuraX
        COMPANY_NAME           "Aura Audio"
        BUNDLE_ID              "com.auraaudio.aurax"
        PLUGIN_MANUFACTURER_CODE AurA
        PLUGIN_CODE            ArXs
        FORMATS                VST3 AU Standalone
        PRODUCT_NAME           "Aura X"
        IS_SYNTH               TRUE
        NEEDS_MIDI_INPUT       TRUE
        NEEDS_MIDI_OUTPUT      FALSE
        IS_MIDI_EFFECT         FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        COPY_PLUGIN_AFTER_BUILD TRUE
        VST3_CATEGORIES        Instrument Synth
        AU_MAIN_TYPE           kAudioUnitType_MusicDevice)

    target_sources(AuraX PRIVATE
        source/plugin/PluginProcessor.cpp
        source/plugin/PluginEditor.cpp)

    target_compile_definitions(AuraX PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)

    target_link_libraries(AuraX
        PRIVATE
            aurax_dsp
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endif()

# ------------------------------------------------------------------ Tests
if(AURAX_BUILD_TESTS)
    enable_testing()
    add_executable(aurax_tests
        tests/TestMain.cpp)
    target_link_libraries(aurax_tests PRIVATE aurax_dsp)
    add_test(NAME dsp COMMAND aurax_tests)
endif()
