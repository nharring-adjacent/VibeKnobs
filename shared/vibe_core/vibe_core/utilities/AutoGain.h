#pragma once

#include "vibe_core.h"

namespace vibe_core
{

/**
 * A simple auto-gain utility that attempts to keep the output level roughly consistent
 * with the input level, preventing the "louder is better" bias when users turn the knob.
 */
class AutoGain
{
public:
    AutoGain() = default;

    void prepare(const juce::dsp::ProcessSpec& spec)
    {
        sampleRate = spec.sampleRate;
        // 50ms smoothing for the gain adjustment
        gainSmoother.reset(sampleRate, 0.05);
        gainSmoother.setTargetValue(1.0f);
    }

    /**
     * Call this BEFORE processing to measure the input level
     */
    void measureInput(const juce::AudioBuffer<float>& buffer)
    {
        inputRms = 0.0f;
        auto numChannels = buffer.getNumChannels();
        auto numSamples = buffer.getNumSamples();

        if (numChannels == 0 || numSamples == 0) return;

        for (int ch = 0; ch < numChannels; ++ch)
        {
            inputRms += buffer.getRMSLevel(ch, 0, numSamples);
        }
        inputRms /= numChannels;
    }

    /**
     * Call this AFTER processing to apply compensating gain
     */
    void apply(juce::AudioBuffer<float>& buffer)
    {
        auto numChannels = buffer.getNumChannels();
        auto numSamples = buffer.getNumSamples();

        if (numChannels == 0 || numSamples == 0) return;

        float outputRms = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
        {
            outputRms += buffer.getRMSLevel(ch, 0, numSamples);
        }
        outputRms /= numChannels;

        // Calculate required gain to match input RMS
        float targetGain = 1.0f;
        if (outputRms > 0.0001f && inputRms > 0.0001f)
        {
            targetGain = inputRms / outputRms;
            // Limit the maximum gain applied (e.g., max +12dB or -12dB)
            targetGain = juce::jlimit(0.25f, 4.0f, targetGain);
        }

        gainSmoother.setTargetValue(targetGain);

        // Apply smoothed gain
        for (int samp = 0; samp < numSamples; ++samp)
        {
            float currentGain = gainSmoother.getNextValue();
            for (int ch = 0; ch < numChannels; ++ch)
            {
                buffer.setSample(ch, samp, buffer.getSample(ch, samp) * currentGain);
            }
        }
    }

    void reset()
    {
        gainSmoother.reset(sampleRate, 0.05);
        gainSmoother.setCurrentAndTargetValue(1.0f);
        inputRms = 0.0f;
    }

private:
    double sampleRate { 44100.0 };
    float inputRms { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> gainSmoother;
};

} // namespace vibe_core
