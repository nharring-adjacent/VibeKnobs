namespace vibe_knobs {
juce::AudioProcessorValueTreeState::ParameterLayout PluginProcessor::createParameterLayout() {
  std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

  params.push_back(std::make_unique<juce::AudioParameterFloat>(
      juce::ParameterID{"throb", 1}, "Throb",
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
      
  lfo.initialise([](float x) { return std::sin(x); });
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
  float throb = apvts.getRawParameterValue("throb")->load();
  smoothedThrob.setTargetValue(throb);
  float currentThrob = smoothedThrob.getNextValue();
  float mappedThrob = vibe_core::SweetSpotCurve::map(currentThrob, 0.7f, 1.5f);
  
  lfo.setFrequency(juce::jmap(mappedThrob, 0.2f, 2.5f));
}

void PluginProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
  currentSampleRate = sampleRate;
  
  juce::dsp::ProcessSpec spec;
  spec.sampleRate = sampleRate;
  spec.maximumBlockSize = samplesPerBlock;
  spec.numChannels = getTotalNumOutputChannels();

  autoGain.prepare(spec);
  limiter.prepare(spec);
  
  lpFilter.prepare(spec);
  lpFilter.setType(juce::dsp::LinkwitzRileyFilterType::lowpass);
  lpFilter.setCutoffFrequency(300.0f);
  
  hpFilter.prepare(spec);
  hpFilter.setType(juce::dsp::LinkwitzRileyFilterType::highpass);
  hpFilter.setCutoffFrequency(300.0f);
  
  lfo.prepare(spec);
  lfo.initialise([](float x) { return std::sin(x); });
  
  envFollower = 0.0f;
  
  smoothedThrob.reset(sampleRate, 0.05);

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

  float currentThrob = smoothedThrob.getCurrentValue();
  float mappedThrob = vibe_core::SweetSpotCurve::map(currentThrob, 0.7f, 1.5f);

  juce::dsp::AudioBlock<float> block(buffer);
  juce::dsp::ProcessContextReplacing<float> context(block);

  // 1. Envelope follower
  float currentRms = 0.0f;
  for (int ch = 0; ch < totalNumInputChannels; ++ch) {
      currentRms += buffer.getRMSLevel(ch, 0, buffer.getNumSamples());
  }
  currentRms /= (float)totalNumInputChannels;
  
  // Smoothing for envelope
  float attack = 0.05f; // fast attack
  float release = juce::jmap(mappedThrob, 0.01f, 0.001f); // slower release when high throb
  if (currentRms > envFollower) {
      envFollower = attack * currentRms + (1.0f - attack) * envFollower;
  } else {
      envFollower = release * currentRms + (1.0f - release) * envFollower;
  }
  
  // 2. Multiband Split
  juce::AudioBuffer<float> lowBuffer;
  lowBuffer.makeCopyOf(buffer);
  juce::dsp::AudioBlock<float> lowBlock(lowBuffer);
  juce::dsp::ProcessContextReplacing<float> lowContext(lowBlock);
  lpFilter.process(lowContext);
  
  juce::AudioBuffer<float> highBuffer;
  highBuffer.makeCopyOf(buffer);
  juce::dsp::AudioBlock<float> highBlock(highBuffer);
  juce::dsp::ProcessContextReplacing<float> highContext(highBlock);
  hpFilter.process(highContext);

  // 3. Gain riding & Low emphasis
  float envAmount = juce::jlimit(0.0f, 1.0f, envFollower * 4.0f); // Boost envelope
  
  // Low gets a steady boost + slight pumping
  float lowGain = 1.0f + juce::jmap(mappedThrob, 0.0f, 0.5f) + (envAmount * juce::jmap(mappedThrob, 0.0f, 0.3f));
  
  // High ducks slightly on envelope to create "breathing"
  float highDucking = juce::jmap(mappedThrob, 0.0f, 0.8f);
  float highGain = 1.0f - (envAmount * highDucking);
  highGain = juce::jmax(0.2f, highGain);

  lowBuffer.applyGain(lowGain);
  highBuffer.applyGain(highGain);

  // Recombine
  for (int ch = 0; ch < totalNumInputChannels; ++ch) {
      buffer.copyFrom(ch, 0, lowBuffer, ch, 0, buffer.getNumSamples());
      buffer.addFrom(ch, 0, highBuffer, ch, 0, buffer.getNumSamples());
  }

  // 4. Stereo motion
  if (mappedThrob > 0.01f && totalNumInputChannels == 2) {
      float motionDepth = juce::jmap(mappedThrob, 0.0f, 0.3f);
      auto* left = buffer.getWritePointer(0);
      auto* right = buffer.getWritePointer(1);
      
      for (int i = 0; i < buffer.getNumSamples(); ++i) {
          float lfoVal = lfo.processSample(0.0f);
          
          float leftPan = 1.0f - (lfoVal * 0.5f + 0.5f) * motionDepth;
          float rightPan = 1.0f - (-lfoVal * 0.5f + 0.5f) * motionDepth;
          
          left[i] *= leftPan;
          right[i] *= rightPan;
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
