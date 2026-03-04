namespace vibe_knobs {
juce::AudioProcessorValueTreeState::ParameterLayout PluginProcessor::createParameterLayout() {
  std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

  params.push_back(std::make_unique<juce::AudioParameterFloat>(
      juce::ParameterID{"subpump", 1}, "SubPump",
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
  float subpump = apvts.getRawParameterValue("subpump")->load();
  smoothedSubpump.setTargetValue(subpump);
  float currentSubpump = smoothedSubpump.getNextValue();
  float mappedSub = vibe_core::SweetSpotCurve::map(currentSubpump, 0.75f, 1.5f);
  
  // Highpass the direct signal to make room for sub if turned up high
  float hpFreq = juce::jmap(mappedSub, 20.0f, 80.0f);
  *highpassFilter.state = *juce::dsp::IIR::Coefficients<float>::makeHighPass(
      currentSampleRate, hpFreq, 0.707f);
      
  // Lowpass the sub signal so it stays clean and out of the way
  float lpFreq = juce::jmap(mappedSub, 150.0f, 60.0f); // Lower as it gets more intense
  *subLowpassFilter.state = *juce::dsp::IIR::Coefficients<float>::makeLowPass(
      currentSampleRate, lpFreq, 0.707f);
}

void PluginProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
  currentSampleRate = sampleRate;

  juce::dsp::ProcessSpec spec;
  spec.sampleRate = sampleRate;
  spec.maximumBlockSize = samplesPerBlock;
  spec.numChannels = getTotalNumOutputChannels();

  autoGain.prepare(spec);
  limiter.prepare(spec);
  
  highpassFilter.prepare(spec);
  subLowpassFilter.prepare(spec);
  
  subSaturator.prepare(spec);
  subSaturator.functionToUse = [](float x) {
      return std::tanh(x * 2.0f); // Warm saturation for the sub
  };
  
  prevSamples.resize(getTotalNumOutputChannels(), 0.0f);
  zeroCrossings.resize(getTotalNumOutputChannels(), 0);
  subPhase.resize(getTotalNumOutputChannels(), 1.0f);
  
  smoothedSubpump.reset(sampleRate, 0.05);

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

  if (prevSamples.size() != totalNumInputChannels) {
      prevSamples.resize(totalNumInputChannels, 0.0f);
      zeroCrossings.resize(totalNumInputChannels, 0);
      subPhase.resize(totalNumInputChannels, 1.0f);
  }

  updateParameters();

  autoGain.measureInput(buffer);

  float currentSubpump = smoothedSubpump.getCurrentValue();
  float mappedSub = vibe_core::SweetSpotCurve::map(currentSubpump, 0.75f, 1.5f);
  
  float subGain = juce::jmap(mappedSub, 0.0f, 2.5f);

  // We need to keep the original signal to process it and the sub
  juce::AudioBuffer<float> subBuffer;
  subBuffer.makeCopyOf(buffer);

  // Process main signal (just highpass)
  juce::dsp::AudioBlock<float> mainBlock(buffer);
  juce::dsp::ProcessContextReplacing<float> mainContext(mainBlock);
  highpassFilter.process(mainContext);

  // Generate sub-octave using a dumb flip-flop at zero crossings
  for (int channel = 0; channel < totalNumInputChannels; ++channel) {
      auto* subData = subBuffer.getWritePointer(channel);
      
      for (int i = 0; i < buffer.getNumSamples(); ++i) {
          float sample = subData[i];
          
          // Detect zero crossing
          if ((prevSamples[channel] <= 0.0f && sample > 0.0f) || 
              (prevSamples[channel] >= 0.0f && sample < 0.0f)) {
              zeroCrossings[channel]++;
              
              // Every other zero crossing, we flip the polarity of the generated sub square wave
              if (zeroCrossings[channel] >= 2) {
                  subPhase[channel] *= -1.0f;
                  zeroCrossings[channel] = 0;
              }
          }
          
          // Use an envelope follower on the input to shape the square wave
          float env = std::abs(sample);
          
          // The sub signal is a square wave tracking the envelope
          subData[i] = subPhase[channel] * env * subGain;
          prevSamples[channel] = sample;
      }
  }

  // Filter and saturate the sub signal
  juce::dsp::AudioBlock<float> subBlock(subBuffer);
  juce::dsp::ProcessContextReplacing<float> subContext(subBlock);
  
  subLowpassFilter.process(subContext);
  subSaturator.process(subContext);

  // Mix sub back into main signal
  for (int channel = 0; channel < totalNumInputChannels; ++channel) {
      buffer.addFrom(channel, 0, subBuffer, channel, 0, buffer.getNumSamples());
  }

  autoGain.apply(buffer);
  limiter.process(mainContext);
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
