namespace vibe_knobs {
juce::AudioProcessorValueTreeState::ParameterLayout PluginProcessor::createParameterLayout() {
  std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

  params.push_back(std::make_unique<juce::AudioParameterFloat>(
      juce::ParameterID{"bite", 1}, "Bite",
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
  float bite = apvts.getRawParameterValue("bite")->load();
  smoothedBite.setTargetValue(bite);
  float currentBite = smoothedBite.getNextValue();
  float mappedBite = vibe_core::SweetSpotCurve::map(currentBite, 0.5f, 1.5f);
  
  float midGainDb = juce::jmap(mappedBite, 0.0f, 12.0f);
  *midBand.state = *juce::dsp::IIR::Coefficients<float>::makePeakFilter(
      currentSampleRate, 2500.0f, 0.5f, juce::Decibels::decibelsToGain(midGainDb));
      
  float highCutDb = juce::jmap(mappedBite, 0.0f, -4.0f);
  *highShelf.state = *juce::dsp::IIR::Coefficients<float>::makeHighShelf(
      currentSampleRate, 7000.0f, 0.707f, juce::Decibels::decibelsToGain(highCutDb));
}

void PluginProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
  currentSampleRate = sampleRate;
  
  juce::dsp::ProcessSpec spec;
  spec.sampleRate = sampleRate;
  spec.maximumBlockSize = samplesPerBlock;
  spec.numChannels = getTotalNumOutputChannels();

  autoGain.prepare(spec);
  limiter.prepare(spec);
  
  midBand.prepare(spec);
  highShelf.prepare(spec);
  
  clipper.prepare(spec);
  clipper.functionToUse = [](float x) {
      // Asymmetric saturation for more even harmonics (crunch/bite)
      if (x > 0.0f) {
          return std::tanh(x);
      } else {
          return -std::tanh(-x * 1.5f) / 1.5f;
      }
  };
  
  smoothedBite.reset(sampleRate, 0.05);
  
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

  float currentBite = smoothedBite.getCurrentValue();
  float mappedBite = vibe_core::SweetSpotCurve::map(currentBite, 0.5f, 1.5f);

  juce::dsp::AudioBlock<float> block(buffer);
  juce::dsp::ProcessContextReplacing<float> context(block);

  // 1. Transient push
  float attack = 0.5f; 
  float release = 0.01f; 
  float delayAmount = 0.8f;

  if (mappedBite > 0.01f) {
      for (int ch = 0; ch < totalNumInputChannels; ++ch) {
          auto* channelData = buffer.getWritePointer(ch);
          
          for (int i = 0; i < buffer.getNumSamples(); ++i) {
              float absSample = std::abs(channelData[i]);
              
              if (absSample > envFollower) {
                  envFollower = attack * absSample + (1.0f - attack) * envFollower;
              } else {
                  envFollower = release * absSample + (1.0f - release) * envFollower;
              }
              
              delayedEnv = delayAmount * envFollower + (1.0f - delayAmount) * delayedEnv;
              
              float transient = juce::jmax(0.0f, envFollower - delayedEnv);
              float boost = 1.0f + transient * mappedBite * 5.0f;
              channelData[i] *= boost;
          }
      }
  }

  // 2. Mid-range focus EQ
  midBand.process(context);
  highShelf.process(context);

  // 3. Clipping / Distortion
  float drive = juce::jmap(mappedBite, 1.0f, 4.0f);
  buffer.applyGain(drive);
  
  float wetRatio = juce::jmap(mappedBite, 0.0f, 0.8f);
  
  if (wetRatio > 0.01f) {
      juce::AudioBuffer<float> dryBuffer;
      dryBuffer.makeCopyOf(buffer);
      
      clipper.process(context);
      
      for (int ch = 0; ch < totalNumInputChannels; ++ch) {
          auto* out = buffer.getWritePointer(ch);
          auto* dry = dryBuffer.getReadPointer(ch);
          for (int i = 0; i < buffer.getNumSamples(); ++i) {
              out[i] = dry[i] * (1.0f - wetRatio) + out[i] * wetRatio;
          }
      }
  }
  
  buffer.applyGain(1.0f / (1.0f + drive * 0.5f)); // Compensation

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
