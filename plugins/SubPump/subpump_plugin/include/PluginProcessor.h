#pragma once

namespace vibe_knobs {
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

  juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>, juce::dsp::IIR::Coefficients<float>> highpassFilter;
  juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>, juce::dsp::IIR::Coefficients<float>> subLowpassFilter;
  
  // Saturation for harmonics
  juce::dsp::WaveShaper<float> subSaturator;

  // Pitch shifting (simple octave down via dual delay line crossfade or basic phase vocoder)
  // For simplicity and classic sub-synth feel, we can generate a sub-octave using an envelope follower and oscillator,
  // or a simple nonlinear trick like flipping sign every zero crossing. 
  // Let's use a zero-crossing based flip-flop for an authentic "dumb" sub generator.
  std::vector<float> prevSamples;
  std::vector<int> zeroCrossings;
  std::vector<float> subPhase;

  // Smoothed parameters
  juce::SmoothedValue<float> smoothedSubpump;

  // Helper variables
  double currentSampleRate { 44100.0 };

  void updateParameters();

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginProcessor)
};
}  // namespace vibe_knobs
