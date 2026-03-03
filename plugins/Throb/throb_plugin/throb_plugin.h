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

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <vibe_core/vibe_core.h>

#include "include/PluginProcessor.h"
#include "include/PluginEditor.h"

// #include all additional header files below
