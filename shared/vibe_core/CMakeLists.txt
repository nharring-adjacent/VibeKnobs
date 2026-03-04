juce_add_module(
    vibe_core
    ALIAS_NAMESPACE vibe_core
)

target_compile_definitions(
    vibe_core
    INTERFACE
        # Any necessary definitions for the module
)

target_include_directories(
    vibe_core
    INTERFACE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(
    vibe_core
    INTERFACE
        juce::juce_audio_processors
        juce::juce_dsp
        juce::juce_audio_utils
        juce::juce_audio_devices
        juce::juce_gui_basics
)
