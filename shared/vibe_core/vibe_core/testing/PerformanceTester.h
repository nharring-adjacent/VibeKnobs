#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_core/juce_core.h>
#include <limits>

namespace vibe_knobs {
namespace testing {

/**
 * Utility for measuring the performance (CPU time) of an AudioProcessor's processBlock function.
 */
class PerformanceTester {
public:
    struct Results {
        double averageMicrosecondsPerBlock;
        double maxMicrosecondsPerBlock;
        double minMicrosecondsPerBlock;
        double estimatedCpuPercentage; // Assumes processing needs to finish within the buffer duration
        int numBlocksProcessed;
        int bufferSize;
        double sampleRate;
        
        juce::String toString() const {
            return juce::String("Perf Results (") + juce::String(numBlocksProcessed) + " blocks of " + 
                   juce::String(bufferSize) + " samples @ " + juce::String(sampleRate) + "Hz):\n" +
                   "  Avg Time: " + juce::String(averageMicrosecondsPerBlock, 2) + " us/block\n" +
                   "  Min Time: " + juce::String(minMicrosecondsPerBlock, 2) + " us/block\n" +
                   "  Max Time: " + juce::String(maxMicrosecondsPerBlock, 2) + " us/block\n" +
                   "  Est. CPU Usage: " + juce::String(estimatedCpuPercentage, 3) + "%\n";
        }
    };

    /**
     * Run a performance test on an AudioProcessor.
     * @param processor The plugin to test
     * @param sampleRate The sample rate to simulate
     * @param bufferSize The number of samples per block to simulate
     * @param numBlocks The number of audio blocks to process
     * @param warmupBlocks The number of blocks to process before starting measurements
     */
    static Results runPerformanceTest(juce::AudioProcessor& processor,
                                      double sampleRate = 48000.0,
                                      int bufferSize = 256,
                                      int numBlocks = 1000,
                                      int warmupBlocks = 10) 
    {
        processor.prepareToPlay(sampleRate, bufferSize);
        
        int numInputChannels = processor.getTotalNumInputChannels();
        int numOutputChannels = processor.getTotalNumOutputChannels();
        int maxChannels = juce::jmax(numInputChannels, numOutputChannels);
        
        // Ensure at least 2 channels for stereo processing
        if (maxChannels == 0) maxChannels = 2;

        juce::AudioBuffer<float> buffer(maxChannels, bufferSize);
        juce::MidiBuffer midiMessages;

        // Fill with some low-level noise to ensure denormal handling is active
        juce::Random random(12345);
        for (int ch = 0; ch < maxChannels; ++ch) {
            auto* writePtr = buffer.getWritePointer(ch);
            for (int i = 0; i < bufferSize; ++i) {
                writePtr[i] = random.nextFloat() * 0.002f - 0.001f;
            }
        }

        // Warmup (get caches hot, let envelopes settle)
        for (int i = 0; i < warmupBlocks; ++i) {
            processor.processBlock(buffer, midiMessages);
        }

        double totalMicroseconds = 0.0;
        double minMicroseconds = std::numeric_limits<double>::max();
        double maxMicroseconds = 0.0;

        // Measurement phase
        for (int i = 0; i < numBlocks; ++i) {
            auto start = juce::Time::getHighResolutionTicks();
            
            processor.processBlock(buffer, midiMessages);
            
            auto end = juce::Time::getHighResolutionTicks();
            double microseconds = juce::Time::highResolutionTicksToSeconds(end - start) * 1000000.0;
            
            totalMicroseconds += microseconds;
            minMicroseconds = juce::jmin(minMicroseconds, microseconds);
            maxMicroseconds = juce::jmax(maxMicroseconds, microseconds);
        }

        processor.releaseResources();

        double averageMicroseconds = totalMicroseconds / numBlocks;
        
        // Calculate estimated CPU usage
        // e.g. 256 samples @ 48kHz = 5.33ms of audio time
        double blockDurationSeconds = (double)bufferSize / sampleRate;
        double blockDurationMicroseconds = blockDurationSeconds * 1000000.0;
        double estimatedCpuPercentage = (averageMicroseconds / blockDurationMicroseconds) * 100.0;

        return {
            averageMicroseconds,
            maxMicroseconds,
            minMicroseconds,
            estimatedCpuPercentage,
            numBlocks,
            bufferSize,
            sampleRate
        };
    }
};

} // namespace testing
} // namespace vibe_knobs
