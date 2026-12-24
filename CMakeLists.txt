cmake_minimum_required(VERSION 3.22)
project(AirMike VERSION 1.0.1)

if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Mac: JUCE 7 does not compile with the macOS 15+ SDK; deployment target 15.0.
# Without full Xcode, build with:
#   cmake -S . -B build -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release
#   cmake --build build --config Release
set(CMAKE_OSX_DEPLOYMENT_TARGET "15.0" CACHE STRING "Minimum macOS version")

# JUCE via FetchContent: nothing to install besides Command Line Tools,
# CMake and Git. JUCE 8.0.14 (not 9: licence change).
include(FetchContent)
FetchContent_Declare(
    JUCE
    URL https://github.com/juce-framework/JUCE/archive/refs/tags/8.0.14.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(JUCE)

# AirMike v1.0.1: mic/preamp color + Mic Load impedance simulation +
# home/cheap mic rescue. UI title is "AirMike" (no brand prefix);
# COMPANY_NAME is metadata only.
juce_add_plugin(AirMike
    COMPANY_NAME "HBN Audio"
    COMPANY_WEBSITE "https://behance.net/pablorojas92"
    COMPANY_EMAIL "fitconpablitz@gmail.com"
    PLUGIN_MANUFACTURER_CODE Prbl
    PLUGIN_CODE AIRM
    FORMATS VST3 Standalone
    PRODUCT_NAME "AirMike"
    BUNDLE_ID "com.hbnaudio.airmike"
    PLUGIN_NAME "AirMike"
    DESCRIPTION "Mic and preamp color with Mic Load impedance simulation, home-mic rescue, circuit Bass/Treble, Air shelf and de-esser"
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES "Fx;EQ;Dynamics"
)

target_sources(AirMike PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)

target_compile_definitions(AirMike PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

# Linux build machines without X11 extension dev headers (Mac unaffected).
if(UNIX AND NOT APPLE)
    target_compile_definitions(AirMike PRIVATE
        JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0)
endif()

target_link_libraries(AirMike PRIVATE
    juce::juce_core
    juce::juce_data_structures
    juce::juce_events
    juce::juce_graphics
    juce::juce_gui_basics
    juce::juce_audio_basics
    juce::juce_audio_devices
    juce::juce_audio_formats
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)

# Offline test harness against the real processor.
juce_add_console_app(AirMikeTests
    PRODUCT_NAME "AirMikeTests")
target_sources(AirMikeTests PRIVATE
    Tests/TestMain.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)
target_compile_definitions(AirMikeTests PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)
if(UNIX AND NOT APPLE)
    target_compile_definitions(AirMikeTests PRIVATE
        JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0)
endif()
target_link_libraries(AirMikeTests PRIVATE
    juce::juce_core
    juce::juce_data_structures
    juce::juce_events
    juce::juce_graphics
    juce::juce_gui_basics
    juce::juce_audio_basics
    juce::juce_audio_devices
    juce::juce_audio_formats
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)
