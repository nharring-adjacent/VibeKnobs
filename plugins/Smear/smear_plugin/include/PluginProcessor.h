#pragma once

namespace vibe_knobs {

class SchroederAllpass {
public:
    SchroederAllpass() : delayLine(192000) {} // 4 seconds max
    
    void prepare(const juce::dsp::ProcessSpec& spec, float maxDelayMs) {
        delayLine.prepare(spec);
        delayLine.setMaximumDelayInSamples(maxDelayMs * spec.sampleRate / 1000.0);
        sampleRate = spec.sampleRate;
    }
    
    void setParameters(float delayMs, float gain) {
        delaySamples = delayMs * sampleRate / 1000.0f;
        g = gain;
    }
    
    float processSample(int channel, float input, float modMs = 0.0f) {
        float currentDelay = delaySamples + modMs * sampleRate / 1000.0f;
        float delayed = delayLine.popSample(channel, currentDelay, true);
        float output = -g * input + delayed;
        delayLine.pushSample(channel, input + g * delayed);
        return output;
    }
    
private:
    juce::dsp::DelayLine<float> delayLine;
    float delaySamples { 0.0f };
    float g { 0.5f };
    double sampleRate { 44100.0 };
};

class PluginProcessor : public juce::AudioProcessor {
public:
  PluginProcessor();

  void prepareToPlay(double sampleRate, int samplesPerBlock) override;
  void releaseResources() override;

  bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

  void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
  using AudioProcessor::processBlock;

  juce::AudioProcessorEditor* createEditor() override;
  bool hasEditor() const override;

  const juce::String getName() const override;

  bool acceptsMidi() const override;
  bool producesMidi() const override;
  bool isMidiEffect() const override;
  double getTailLengthSeconds() const override;

  int getNumPrograms() override;
  int getCurrentProgram() override;
  void setCurrentProgram(int index) override;
  const juce::String getProgramName(int index) override;
  void changeProgramName(int index, const juce::String& newName) override;

  void getStateInformation(juce::MemoryBlock& destData) override;
  void setStateInformation(const void* data, int sizeInBytes) override;

  juce::AudioProcessorValueTreeState& getApvts() { return apvts; }

private:
  juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
  juce::AudioProcessorValueTreeState apvts;

  // DSP Components
  vibe_core::AutoGain autoGain;
  vibe_core::SafetyLimiter limiter;

  // Transient softening
  juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>, juce::dsp::IIR::Coefficients<float>> highShelf;
  float envFollower { 0.0f };

  // Micro-delay scatter & blur
  std::array<SchroederAllpass, 4> diffusers;
  juce::dsp::Oscillator<float> lfo;
  
  // Smoothed parameters
  juce::SmoothedValue<float> smoothedSmear;
  double currentSampleRate { 44100.0 };

  void updateParameters();

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginProcessor)
};
}  // namespace vibe_knobs
