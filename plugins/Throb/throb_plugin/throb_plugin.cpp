/*
==============================================================================

BEGIN_JUCE_MODULE_DECLARATION

   ID:            throb_plugin
   vendor:        VibeKnobs
   version:       0.1.0
   name:          Throb Plugin
   description:   Throb (steady -> pulse -> breathing) plugin
   dependencies:  juce_audio_processors, vibe_core

   website:       
   license:       Unlicense

END_JUCE_MODULE_DECLARATION

==============================================================================
*/

#include "throb_plugin.h"

#include "source/PluginProcessor.cpp"
#include "source/PluginEditor.cpp"
