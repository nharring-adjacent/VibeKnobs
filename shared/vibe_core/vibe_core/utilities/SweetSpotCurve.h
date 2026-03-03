#pragma once

#include "vibe_core.h"

namespace vibe_core
{

/**
 * Maps a linear 0.0 to 1.0 knob value to a non-linear curve.
 * Specifically designed so that most of the knob travel is in a usable "sweet spot",
 * with the last 15-20% reserved for more extreme settings.
 */
class SweetSpotCurve
{
public:
    SweetSpotCurve() = default;

    /**
     * Maps an input value [0.0, 1.0] to an output value [0.0, 1.0].
     * 
     * @param input The linear input value (e.g., from a parameter)
     * @param sweetSpotEnd The point (0.0 to 1.0) where the sweet spot ends and the extreme region begins. Default is 0.8 (80%).
     * @param curveAmount How pronounced the curve is. 1.0 is linear, > 1.0 bends the curve downwards (more resolution at low values).
     * @return The mapped value
     */
    static float map(float input, float sweetSpotEnd = 0.8f, float curveAmount = 2.0f)
    {
        input = juce::jlimit(0.0f, 1.0f, input);
        
        if (input <= sweetSpotEnd)
        {
            // Map [0, sweetSpotEnd] to a curved output
            float normalized = input / sweetSpotEnd;
            return std::pow(normalized, curveAmount) * sweetSpotEnd;
        }
        else
        {
            // Map [sweetSpotEnd, 1.0] to a steeper curve for the "chaos" region
            float normalized = (input - sweetSpotEnd) / (1.0f - sweetSpotEnd);
            // We use a power < 1 to make it ramp up quickly in the chaos region
            return sweetSpotEnd + std::pow(normalized, 0.5f) * (1.0f - sweetSpotEnd);
        }
    }
};

} // namespace vibe_core
