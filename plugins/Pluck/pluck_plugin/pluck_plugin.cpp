/*
==============================================================================

BEGIN_JUCE_MODULE_DECLARATION

   ID:            pluck_plugin
   vendor:        VibeKnobs
   version:       0.1.0
   name:          Pluck Plugin
   description:   Pluck (soft -> snappy -> spiked) plugin
   dependencies:  juce_audio_processors, vibe_core

   website:       
   license:       Unlicense

END_JUCE_MODULE_DECLARATION

==============================================================================
*/

#include "pluck_plugin.h"

#include "source/PluginProcessor.cpp"
#include "source/PluginEditor.cpp"
