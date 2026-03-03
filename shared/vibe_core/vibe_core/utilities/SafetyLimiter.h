#pragma once

#include "vibe_core.h"

namespace vibe_core
{

/**
 * A safety limiter that lives at the very end of the signal chain to catch stray peaks
 * and prevent punishing the user when they push the knob into the "chaos" region.
 */
class SafetyLimiter
{
public:
    SafetyLimiter()
    {
        limiter.setThreshold(-0.5f); // Soft clipping starts here
        limiter.setRelease(10.0f);   // Fast release
    }

    void prepare(const juce::dsp::ProcessSpec& spec)
    {
        limiter.prepare(spec);
    }

    void process(juce::dsp::ProcessContextReplacing<float>& context)
    {
        limiter.process(context);
    }

    void reset()
    {
        limiter.reset();
    }

    /**
     * Optional threshold adjustment if we want it to kick in earlier/later
     * @param thresholdDb value in decibels
     */
    void setThreshold(float thresholdDb)
    {
        limiter.setThreshold(thresholdDb);
    }

private:
    juce::dsp::Limiter<float> limiter;
};

} // namespace vibe_core
