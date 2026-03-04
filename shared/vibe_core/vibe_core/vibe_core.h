/*
==============================================================================

BEGIN_JUCE_MODULE_DECLARATION

   ID:            vibe_core
   vendor:        VibeKnobs
   version:       0.1.0
   name:          Vibe Core
   description:   Core utilities for 1-knob vibe plugins
   dependencies:  juce_audio_processors, juce_dsp

   website:       
   license:       Unlicense

END_JUCE_MODULE_DECLARATION

==============================================================================
*/

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "utilities/SweetSpotCurve.h"
#include "utilities/SafetyLimiter.h"
#include "utilities/AutoGain.h"
#include "testing/PerformanceTester.h"
