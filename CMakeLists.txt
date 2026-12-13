cmake_minimum_required(VERSION 3.22)

project(FeedbackBloom VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory(JUCE)

juce_add_plugin(FeedbackBloom
    COMPANY_NAME "Feedback Bloom"
    BUNDLE_ID "com.feedbackbloom.feedbackbloom"
    PLUGIN_MANUFACTURER_CODE Fdbk
    PLUGIN_CODE Fbl1
    FORMATS AU VST3 Standalone
    PRODUCT_NAME "Feedback Bloom"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Distortion
    COPY_PLUGIN_AFTER_BUILD TRUE)

target_sources(FeedbackBloom
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)

target_compile_definitions(FeedbackBloom
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(FeedbackBloom
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Offline render test + UI snapshot (not part of the plugin). Compiles the plugin sources directly,
# and can also load the built VST3 to check that it instantiates and renders the same way.
juce_add_console_app(RenderTest PRODUCT_NAME "RenderTest")
target_sources(RenderTest PRIVATE Tests/RenderTest.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(RenderTest PRIVATE
    JucePlugin_Name="Feedback Bloom" JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(RenderTest PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
