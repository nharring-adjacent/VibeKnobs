namespace vibe_knobs {
juce::AudioProcessorValueTreeState::ParameterLayout PluginProcessor::createParameterLayout() {
  std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

  params.push_back(std::make_unique<juce::AudioParameterFloat>(
      juce::ParameterID{"crush", 1}, "Crush",
      juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.0f));

  return {params.begin(), params.end()};
}

PluginProcessor::PluginProcessor()
    : AudioProcessor(
          BusesProperties()
#if !JUCE_IS_MIDI_EFFECT
#if !JUCE_IS_SYNTH
              .withInput("Input", juce::AudioChannelSet::stereo(), true)
#endif
              .withOutput("Output", juce::AudioChannelSet::stereo(), true)
#endif
      ),
      apvts(*this, nullptr, "Parameters", createParameterLayout()) {
      
    // 2x oversampling (factor 1 = 2^1)
    oversampling = std::make_unique<juce::dsp::Oversampling<float>>(2, 1, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true);
}

const juce::String PluginProcessor::getName() const {
  return JUCE_PLUGIN_NAME;
}

bool PluginProcessor::acceptsMidi() const {
#if JUCE_NEEDS_MIDI_INPUT
  return true;
#else
  return false;
#endif
}

bool PluginProcessor::producesMidi() const {
#if JUCE_NEEDS_MIDI_OUTPUT
  return true;
#else
  return false;
#endif
}

bool PluginProcessor::isMidiEffect() const {
#if JUCE_IS_MIDI_EFFECT
  return true;
#else
  return false;
#endif
}

double PluginProcessor::getTailLengthSeconds() const {
  return 0.0;
}

int PluginProcessor::getNumPrograms() {
  return 1;  // NB: some hosts don't cope very well if you tell them there are 0
             // programs, so this should be at least 1, even if you're not
             // really implementing programs.
}

int PluginProcessor::getCurrentProgram() {
  return 0;
}

void PluginProcessor::setCurrentProgram(int index) {
  juce::ignoreUnused(index);
}

const juce::String PluginProcessor::getProgramName(int index) {
  juce::ignoreUnused(index);
  return {};
}

void PluginProcessor::changeProgramName(int index,
                                        const juce::String& newName) {
  juce::ignoreUnused(index, newName);
}

void PluginProcessor::updateParameters() {
  float crush = apvts.getRawParameterValue("crush")->load();
  smoothedCrush.setTargetValue(crush);
  float currentCrush = smoothedCrush.getNextValue();
  float mappedCrush = vibe_core::SweetSpotCurve::map(currentCrush, 0.8f, 2.0f);
  
  double sampleRateToUse = currentSampleRate;
  if (oversampling != nullptr) {
      sampleRateToUse *= oversampling->getOversamplingFactor();
  }
  
  // Resonant lowpass to filter out harsh aliasing
  float cutFreq = juce::jmap(mappedCrush, 20000.0f, 1000.0f);
  float resonance = juce::jmap(mappedCrush, 0.707f, 2.5f);
  *resLowpassFilter.state = *juce::dsp::IIR::Coefficients<float>::makeLowPass(
      sampleRateToUse, cutFreq, resonance);
}

void PluginProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
  currentSampleRate = sampleRate;
  
  juce::dsp::ProcessSpec spec;
  spec.sampleRate = sampleRate;
  spec.maximumBlockSize = samplesPerBlock;
  spec.numChannels = getTotalNumOutputChannels();

  autoGain.prepare(spec);
  limiter.prepare(spec);
  
  oversampling->initProcessing(samplesPerBlock);
  
  juce::dsp::ProcessSpec oversampledSpec = spec;
  oversampledSpec.sampleRate = sampleRate * oversampling->getOversamplingFactor();
  oversampledSpec.maximumBlockSize = (juce::uint32)(samplesPerBlock * oversampling->getOversamplingFactor());
  
  resLowpassFilter.prepare(oversampledSpec);
  
  lastSample.resize(getTotalNumOutputChannels(), 0.0f);
  phase = 0.0f;
  
  smoothedCrush.reset(sampleRate, 0.05);
  
  setLatencySamples(juce::roundToInt(oversampling->getLatencyInSamples()));
  
  updateParameters();
}

void PluginProcessor::releaseResources() {
  oversampling->reset();
}

bool PluginProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
#if JUCE_IS_MIDI_EFFECT
  juce::ignoreUnused(layouts);
  return true;
#else
  if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono() &&
      layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
    return false;

#if !JUCE_IS_SYNTH
  if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
    return false;
#endif

  return true;
#endif
}

void PluginProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                   juce::MidiBuffer& midiMessages) {
  juce::ignoreUnused(midiMessages);
  juce::ScopedNoDenormals noDenormals;

  auto totalNumInputChannels = getTotalNumInputChannels();
  auto totalNumOutputChannels = getTotalNumOutputChannels();

  for (auto i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
    buffer.clear(i, 0, buffer.getNumSamples());

  if (buffer.getNumSamples() == 0 || totalNumInputChannels == 0) return;

  if (lastSample.size() != totalNumInputChannels) {
      lastSample.resize(totalNumInputChannels, 0.0f);
  }

  updateParameters();

  autoGain.measureInput(buffer);

  float currentCrush = smoothedCrush.getCurrentValue();
  float mappedCrush = vibe_core::SweetSpotCurve::map(currentCrush, 0.8f, 2.0f);

  juce::dsp::AudioBlock<float> block(buffer);
  juce::dsp::AudioBlock<float> oversampledBlock = oversampling->processSamplesUp(block);
  juce::dsp::ProcessContextReplacing<float> context(oversampledBlock);

  // Bit crushing and sample rate reduction parameters
  float bits = juce::jmap(mappedCrush, 24.0f, 4.0f);
  float rateRatio = juce::jmap(mappedCrush, 1.0f, 0.05f); // 1 = normal, 0.05 = heavily reduced

  // Adjust rate ratio for oversampling
  rateRatio /= oversampling->getOversamplingFactor();

  float steps = std::pow(2.0f, bits);

  for (size_t channel = 0; channel < oversampledBlock.getNumChannels(); ++channel) {
      auto* channelData = oversampledBlock.getChannelPointer(channel);
      
      // We process channel 0 to advance the phase, then reuse that phase for other channels
      // Note: Phase should really only be advanced ONCE per sample frame across all channels.
      // So we'll save the initial phase for this block.
      float initialPhase = phase;
      
      for (size_t i = 0; i < oversampledBlock.getNumSamples(); ++i) {
          float sample = channelData[i];
          
          // Sample rate reduction (Sample and Hold)
          if (channel == 0) {
              phase += rateRatio;
              if (phase >= 1.0f) {
                  phase -= 1.0f;
                  lastSample[channel] = sample;
                  
                  // Bit crushing
                  float crushed = std::floor(lastSample[channel] * steps) / steps;
                  lastSample[channel] = crushed;
              }
          } else {
              // For other channels, we follow the holds made by channel 0
              // Recompute phase temporarily to sync channels
              float tempPhase = initialPhase + (i * rateRatio);
              if (std::fmod(tempPhase, 1.0f) < rateRatio || tempPhase >= 1.0f) {
                  lastSample[channel] = sample;
                  
                  // Bit crushing
                  float crushed = std::floor(lastSample[channel] * steps) / steps;
                  lastSample[channel] = crushed;
              }
          }
          
          // Crossfade between clean and crushed based on mappedCrush slightly
          // but mostly it just kicks in
          channelData[i] = lastSample[channel];
      }
  }
  
  // Advance phase for next block
  phase += oversampledBlock.getNumSamples() * rateRatio;
  phase = std::fmod(phase, 1.0f);

  // Apply resonant filter
  resLowpassFilter.process(context);
  
  oversampling->processSamplesDown(block);

  autoGain.apply(buffer);
  juce::dsp::ProcessContextReplacing<float> outContext(block);
  limiter.process(outContext);
}

bool PluginProcessor::hasEditor() const {
  return true;  // (change this to false if you choose to not supply an editor)
}

juce::AudioProcessorEditor* PluginProcessor::createEditor() {
  return new PluginEditor(*this);
}

void PluginProcessor::getStateInformation(juce::MemoryBlock& destData) {
  // You should use this method to store your parameters in the memory block.
  // You could do that either as raw data, or use the XML or ValueTree classes
  // as intermediaries to make it easy to save and load complex data.
  juce::ignoreUnused(destData);
}

void PluginProcessor::setStateInformation(const void* data, int sizeInBytes) {
  // You should use this method to restore your parameters from this memory
  // block, whose contents will have been created by the getStateInformation()
  // call.
  juce::ignoreUnused(data, sizeInBytes);
}
}  // namespace vibe_knobs

// This creates new instances of the plugin.
// This function definition must be in the global namespace.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
  return new vibe_knobs::PluginProcessor();
}
