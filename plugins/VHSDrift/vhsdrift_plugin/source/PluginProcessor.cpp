namespace vibe_knobs {
juce::AudioProcessorValueTreeState::ParameterLayout PluginProcessor::createParameterLayout() {
  std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

  params.push_back(std::make_unique<juce::AudioParameterFloat>(
      juce::ParameterID{"drift", 1}, "Drift",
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
      
  // Initialize LFOs
  wowLfo.initialise([](float x) { return std::sin(x); });
  flutterLfo.initialise([](float x) { return std::sin(x); });
  
  // Pink noise approximation
  noiseGen.initialise([](float x) { 
      return (juce::Random::getSystemRandom().nextFloat() * 2.0f - 1.0f) * 0.1f; 
  });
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
  float drift = apvts.getRawParameterValue("drift")->load();
  smoothedDrift.setTargetValue(drift);
  float currentDrift = smoothedDrift.getNextValue();
  float mappedDrift = vibe_core::SweetSpotCurve::map(currentDrift, 0.75f, 1.5f);
  
  // Head bump (low frequency emphasis)
  float bumpGainDb = juce::jmap(mappedDrift, 0.0f, 4.5f);
  float bumpFreq = juce::jmap(mappedDrift, 60.0f, 110.0f);
  *headBumpFilter.state = *juce::dsp::IIR::Coefficients<float>::makePeakFilter(
      currentSampleRate, bumpFreq, 1.2f, juce::Decibels::decibelsToGain(bumpGainDb));
      
  // High cut (simulating tape frequency response)
  float cutFreq = juce::jmap(mappedDrift, 20000.0f, 4000.0f);
  *highCutFilter.state = *juce::dsp::IIR::Coefficients<float>::makeLowPass(
      currentSampleRate, cutFreq, 0.707f);
      
  // Update LFO frequencies
  wowLfo.setFrequency(juce::jmap(mappedDrift, 0.5f, 2.5f));
  flutterLfo.setFrequency(juce::jmap(mappedDrift, 5.0f, 15.0f));
}

void PluginProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
  currentSampleRate = sampleRate;
  
  juce::dsp::ProcessSpec spec;
  spec.sampleRate = sampleRate;
  spec.maximumBlockSize = samplesPerBlock;
  spec.numChannels = getTotalNumOutputChannels();

  autoGain.prepare(spec);
  limiter.prepare(spec);
  
  headBumpFilter.prepare(spec);
  highCutFilter.prepare(spec);
  
  delayLine.prepare(spec);
  delayLine.setMaximumDelayInSamples(sampleRate * 0.1); // Max 100ms
  
  wowLfo.prepare(spec);
  wowLfo.initialise([](float x) { return std::sin(x); });
  
  flutterLfo.prepare(spec);
  flutterLfo.initialise([](float x) { return std::sin(x); });
  
  noiseGen.prepare(spec);
  noiseGen.initialise([](float) { return (juce::Random::getSystemRandom().nextFloat() * 2.0f) - 1.0f; });
  
  softClip.prepare(spec);
  softClip.functionToUse = [](float x) {
      return std::tanh(x);
  };
  
  smoothedDrift.reset(sampleRate, 0.05);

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

  float currentDrift = smoothedDrift.getCurrentValue();
  float mappedDrift = vibe_core::SweetSpotCurve::map(currentDrift, 0.75f, 1.5f);

  juce::dsp::AudioBlock<float> block(buffer);
  juce::dsp::ProcessContextReplacing<float> context(block);

  // Apply EQ
  headBumpFilter.process(context);
  highCutFilter.process(context);

  // Apply wow & flutter (pitch modulation via delay)
  // Base delay of 5ms so we can modulate up and down
  float baseDelayMs = 5.0f;
  
  float wowDepth = juce::jmap(mappedDrift, 0.0f, 1.5f);
  float flutterDepth = juce::jmap(mappedDrift, 0.0f, 0.3f);
  
  float noiseLevel = juce::jmap(mappedDrift, 0.0f, 0.01f);
  float dropoutProb = juce::jmap(mappedDrift, 0.0f, 0.005f);

  // Process sample by sample for modulation
  for (int channel = 0; channel < totalNumInputChannels; ++channel) {
      auto* channelData = buffer.getWritePointer(channel);
      
      for (int i = 0; i < buffer.getNumSamples(); ++i) {
          // Push sample to delay line
          delayLine.pushSample(channel, channelData[i]);
          
          // Calculate modulated delay time
          // We only advance the LFOs once per sample (on channel 0)
          float wow = wowLfo.processSample(0.0f);
          float flutter = flutterLfo.processSample(0.0f);
          
          float delayMs = baseDelayMs + (wow * wowDepth) + (flutter * flutterDepth);
          float delaySamples = delayMs * (currentSampleRate / 1000.0);
          
          // Pop delayed sample
          float processedSample = delayLine.popSample(channel, delaySamples, true);
          
          // Add noise
          if (mappedDrift > 0.01f) {
              float noise = noiseGen.processSample(0.0f);
              processedSample += noise * noiseLevel;
          }
          
          // Simulate dropouts (tiny volume drops)
          if (mappedDrift > 0.5f && juce::Random::getSystemRandom().nextFloat() < dropoutProb) {
              // Sudden volume drop
              processedSample *= 0.5f;
          }
          
          channelData[i] = processedSample;
      }
  }

  // Soft compression/clipping
  softClip.process(context);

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
