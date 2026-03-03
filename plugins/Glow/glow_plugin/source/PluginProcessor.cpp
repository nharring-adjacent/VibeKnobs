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
  float mappedGlow = vibe_core::SweetSpotCurve::map(glow, 0.8f, 2.0f);
  
  float tiltDb = juce::jmap(mappedGlow, 0.0f, 6.0f);
  *tiltFilter.state = *juce::dsp::IIR::Coefficients<float>::makeHighShelf(
      currentSampleRate, 2000.0f, 0.707f, juce::Decibels::decibelsToGain(tiltDb));
      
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
  
  waveShaper.prepare(spec);
  waveShaper.functionToUse = [](float x) {
      return std::tanh(x);
  };
  
  tiltFilter.prepare(spec);
  highShelf.prepare(spec);
  
  envFollower.reset(sampleRate, 0.05);
  
  updateParameters();
}

void PluginProcessor::releaseResources() {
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

  float glow = apvts.getRawParameterValue("glow")->load();
  float mappedGlow = vibe_core::SweetSpotCurve::map(glow, 0.8f, 2.0f);

  juce::dsp::AudioBlock<float> block(buffer);
  juce::dsp::ProcessContextReplacing<float> context(block);

  float drive = juce::jmap(mappedGlow, 1.0f, 3.0f);
  buffer.applyGain(drive);
  waveShaper.process(context);
  buffer.applyGain(1.0f / drive);

  tiltFilter.process(context);

  float currentRms = 0.0f;
  for (int ch = 0; ch < totalNumInputChannels; ++ch) {
      currentRms += buffer.getRMSLevel(ch, 0, buffer.getNumSamples());
  }
  currentRms /= (float)totalNumInputChannels;
  
  envFollower.setTargetValue(currentRms);
  
  float dynamicCutDb = juce::jmap(envFollower.getNextValue(), 0.0f, 1.0f, 0.0f, -4.0f * mappedGlow);
  *highShelf.state = *juce::dsp::IIR::Coefficients<float>::makeHighShelf(
      currentSampleRate, 5000.0f, 0.707f, juce::Decibels::decibelsToGain(dynamicCutDb));
      
  highShelf.process(context);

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
  limiter.process(context);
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
