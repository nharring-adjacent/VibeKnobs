/*
==============================================================================

BEGIN_JUCE_MODULE_DECLARATION

   ID:            smear_plugin
   vendor:        VibeKnobs
   version:       0.1.0
   name:          Smear Plugin
   description:   Smear (tight -> creamy -> blurred) plugin
   dependencies:  juce_audio_processors, vibe_core

   website:       
   license:       Unlicense

END_JUCE_MODULE_DECLARATION

==============================================================================
*/

#include "smear_plugin.h"

#include "source/PluginProcessor.cpp"
#include "source/PluginEditor.cpp"
