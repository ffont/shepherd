# A small JUCE synth with a Push page for Shepherd (see Source/PushUIExample.cpp).
#
#   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
#   cmake --build build
#
# The AU (macOS) is copied to ~/Library/Audio/Plug-Ins/Components, the VST3 to the usual folder.

cmake_minimum_required(VERSION 3.22)
project(PushUIExample VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(SHEPHERD_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../Shepherd")
add_subdirectory("${SHEPHERD_DIR}/3rdParty/JUCE" JUCE)

if(APPLE)
    set(formats AU VST3)
else()
    set(formats VST3)
endif()

juce_add_plugin(PushUIExample
    COMPANY_NAME "Shepherd"
    PLUGIN_MANUFACTURER_CODE Shep
    PLUGIN_CODE PuEx
    FORMATS ${formats}
    PRODUCT_NAME "Push UI Example"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    COPY_PLUGIN_AFTER_BUILD TRUE)

target_sources(PushUIExample PRIVATE Source/PushUIExample.cpp)
target_include_directories(PushUIExample PRIVATE "${SHEPHERD_DIR}/Source/push/pushui")
target_compile_definitions(PushUIExample PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(PushUIExample PRIVATE juce::juce_audio_utils juce::juce_audio_processors
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
