namespace vibe_knobs {
juce::AudioProcessorValueTreeState::ParameterLayout PluginProcessor::createParameterLayout() {
  std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

  params.push_back(std::make_unique<juce::AudioParameterFloat>(
      juce::ParameterID{"glow", 1}, "Glow",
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
  float glow = apvts.getRawParameterValue("glow")->load();
  smoothedGlow.setTargetValue(glow);
  float currentGlow = smoothedGlow.getNextValue();
  float mappedGlow = vibe_core::SweetSpotCurve::map(currentGlow, 0.8f, 2.0f);
  
  float tiltDb = juce::jmap(mappedGlow, 0.0f, 6.0f);
  double sampleRateToUse = currentSampleRate;
  if (oversampling != nullptr) {
      sampleRateToUse *= oversampling->getOversamplingFactor();
  }
  
  *tiltFilter.state = *juce::dsp::IIR::Coefficients<float>::makeHighShelf(
      sampleRateToUse, 2000.0f, 0.707f, juce::Decibels::decibelsToGain(tiltDb));
      
  currentWidth = juce::jmap(mappedGlow, 1.0f, 1.3f);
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
  
  // The processes inside oversampling will run at a higher sample rate
  juce::dsp::ProcessSpec oversampledSpec = spec;
  oversampledSpec.sampleRate = sampleRate * oversampling->getOversamplingFactor();
  oversampledSpec.maximumBlockSize = (juce::uint32)(samplesPerBlock * oversampling->getOversamplingFactor());

  waveShaper.prepare(oversampledSpec);
  waveShaper.functionToUse = [](float x) {
      return std::tanh(x);
  };
  
  tiltFilter.prepare(oversampledSpec);
  highShelf.prepare(oversampledSpec);
  
  envFollower.reset(oversampledSpec.sampleRate, 0.05);
  
  smoothedGlow.reset(sampleRate, 0.05);
  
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

  updateParameters();

  autoGain.measureInput(buffer);

  float currentGlow = smoothedGlow.getCurrentValue();
  float mappedGlow = vibe_core::SweetSpotCurve::map(currentGlow, 0.8f, 2.0f);

  juce::dsp::AudioBlock<float> block(buffer);
  juce::dsp::AudioBlock<float> oversampledBlock = oversampling->processSamplesUp(block);
  juce::dsp::ProcessContextReplacing<float> context(oversampledBlock);

  float drive = juce::jmap(mappedGlow, 1.0f, 3.0f);
  
  // Need to apply gain manually to the oversampled block
  for (size_t ch = 0; ch < oversampledBlock.getNumChannels(); ++ch)
  {
      auto* ptr = oversampledBlock.getChannelPointer(ch);
      for (size_t i = 0; i < oversampledBlock.getNumSamples(); ++i)
          ptr[i] *= drive;
  }
  
  waveShaper.process(context);
  
  float invDrive = 1.0f / drive;
  for (size_t ch = 0; ch < oversampledBlock.getNumChannels(); ++ch)
  {
      auto* ptr = oversampledBlock.getChannelPointer(ch);
      for (size_t i = 0; i < oversampledBlock.getNumSamples(); ++i)
          ptr[i] *= invDrive;
  }

  tiltFilter.process(context);

  float currentRms = 0.0f;
  for (size_t ch = 0; ch < oversampledBlock.getNumChannels(); ++ch) {
      float sumSquares = 0.0f;
      auto* ptr = oversampledBlock.getChannelPointer(ch);
      for (size_t i = 0; i < oversampledBlock.getNumSamples(); ++i) {
          sumSquares += ptr[i] * ptr[i];
      }
      currentRms += std::sqrt(sumSquares / oversampledBlock.getNumSamples());
  }
  currentRms /= (float)oversampledBlock.getNumChannels();
  
  envFollower.setTargetValue(currentRms);
  
  float dynamicCutDb = juce::jmap(envFollower.getNextValue(), 0.0f, 1.0f, 0.0f, -4.0f * mappedGlow);
  *highShelf.state = *juce::dsp::IIR::Coefficients<float>::makeHighShelf(
      currentSampleRate * oversampling->getOversamplingFactor(), 5000.0f, 0.707f, juce::Decibels::decibelsToGain(dynamicCutDb));
      
  highShelf.process(context);
  
  oversampling->processSamplesDown(block);

  if (totalNumInputChannels == 2) {
      auto* left = buffer.getWritePointer(0);
      auto* right = buffer.getWritePointer(1);
      for (int i = 0; i < buffer.getNumSamples(); ++i) {
          float mid = (left[i] + right[i]) * 0.5f;
          float side = (left[i] - right[i]) * 0.5f;
          
          side *= currentWidth;
          
          left[i] = mid + side;
          right[i] = mid - side;
      }
  }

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
