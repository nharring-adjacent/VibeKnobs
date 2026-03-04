# CMakeLists.txt for VHSDrift plugin
project(VHSDrift)

# Adds a plugin target
juce_add_plugin(
  VHSDrift
  COMPANY_NAME
  "VibeKnobs"
  IS_SYNTH
  FALSE
  NEEDS_MIDI_INPUT
  FALSE
  NEEDS_MIDI_OUTPUT
  FALSE
  PLUGIN_MANUFACTURER_CODE
  Vibe
  PLUGIN_CODE
  Vhsd
  FORMATS
  AAX
  AU
  Standalone
  VST3
  PRODUCT_NAME
  "VHSDrift"
  VERSION
  0.1.0
  COPY_PLUGIN_AFTER_BUILD TRUE
)

target_compile_definitions(VHSDrift PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)

# We want to have a "library" target with PluginProcessor and PluginEditor to use in plugins and in tests.
juce_add_module(vhsdrift_plugin ALIAS_NAMESPACE vibe_knobs)

target_compile_definitions(
  vhsdrift_plugin
  INTERFACE JUCE_PLUGIN_NAME="$<TARGET_PROPERTY:VHSDrift,JUCE_PLUGIN_NAME>"
            JUCE_IS_MIDI_EFFECT=$<BOOL:$<TARGET_PROPERTY:VHSDrift,JUCE_IS_MIDI_EFFECT>>
            JUCE_IS_SYNTH=$<BOOL:$<TARGET_PROPERTY:VHSDrift,JUCE_IS_SYNTH>>
            JUCE_NEEDS_MIDI_INPUT=$<BOOL:$<TARGET_PROPERTY:VHSDrift,JUCE_NEEDS_MIDI_INPUT>>
            JUCE_NEEDS_MIDI_OUTPUT=$<BOOL:$<TARGET_PROPERTY:VHSDrift,JUCE_NEEDS_MIDI_OUTPUT>>
)

target_compile_options(vhsdrift_plugin INTERFACE "${PROJECT_WARNINGS_CXX}")

# We need to link the plugin targets with the module containing our code.
# Also link our shared vibe_core module
target_link_libraries(
  VHSDrift
  PRIVATE vibe_knobs::vhsdrift_plugin
          vibe_core::vibe_core
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags
)

# Also link vibe_core to the inner module so its sources can use it
target_link_libraries(
  vhsdrift_plugin
  INTERFACE vibe_core::vibe_core
)

# Adds all the targets configured in the "test" folder.
add_subdirectory(test)

# Auto-scan and embed UI resources
vibe_configure_resources(vhsdrift_plugin ${CMAKE_CURRENT_SOURCE_DIR})
