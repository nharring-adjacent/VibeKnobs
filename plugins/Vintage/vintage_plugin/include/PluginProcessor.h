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

  juce::dsp::WaveShaper<float> saturator;
  std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
  
  // High and Low pass filters for bandwidth limitation (phone/radio)
  juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>, juce::dsp::IIR::Coefficients<float>> lowpass;
  juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>, juce::dsp::IIR::Coefficients<float>> highpass;
  
  // Midrange resonant push
  juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>, juce::dsp::IIR::Coefficients<float>> midPush;

  // Simple noise generator
  juce::dsp::Oscillator<float> noiseOsc;
  
  // WOW and Flutter via delay line mod
  juce::dsp::DelayLine<float> wowFlutterDelay { 44100 };
  juce::dsp::Oscillator<float> wowLfo;
  juce::dsp::Oscillator<float> flutterLfo;

  // Helper variables
  double currentSampleRate { 44100.0 };
  
  // Smoothed parameters
  juce::SmoothedValue<float> smoothedVintage;

  void updateParameters();

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginProcessor)
};
}  // namespace vibe_knobs
