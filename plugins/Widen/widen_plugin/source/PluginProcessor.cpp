namespace vibe_knobs {
juce::AudioProcessorValueTreeState::ParameterLayout PluginProcessor::createParameterLayout() {
  std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

  params.push_back(std::make_unique<juce::AudioParameterFloat>(
      juce::ParameterID{"widen", 1}, "Widen",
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
      
  lfoLeft.initialise([](float x) { return std::sin(x); });
  lfoRight.initialise([](float x) { return std::sin(x); });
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
  float widen = apvts.getRawParameterValue("widen")->load();
  smoothedWiden.setTargetValue(widen);
  float currentWiden = smoothedWiden.getNextValue();
  float mappedWiden = vibe_core::SweetSpotCurve::map(currentWiden, 0.8f, 2.0f);
  
  currentWidth = juce::jmap(mappedWiden, 1.0f, 2.5f);
  
  // Allpass filters for phase spreading
  // Using fixed allpass filters to create artificial phase differences
  float allpassFreq = juce::jmap(mappedWiden, 1000.0f, 500.0f);
  *allpassLeft.state = *juce::dsp::IIR::Coefficients<float>::makeAllPass(currentSampleRate, allpassFreq);
  *allpassRight.state = *juce::dsp::IIR::Coefficients<float>::makeAllPass(currentSampleRate, allpassFreq * 1.5f);
  
  lfoLeft.setFrequency(juce::jmap(mappedWiden, 0.1f, 1.5f));
  lfoRight.setFrequency(juce::jmap(mappedWiden, 0.15f, 1.2f));
}

void PluginProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
  currentSampleRate = sampleRate;
  
  juce::dsp::ProcessSpec spec;
  spec.sampleRate = sampleRate;
  spec.maximumBlockSize = samplesPerBlock;
  spec.numChannels = getTotalNumOutputChannels();

  autoGain.prepare(spec);
  limiter.prepare(spec);
  
  delayLeft.prepare(spec);
  delayLeft.setMaximumDelayInSamples(sampleRate * 0.1);
  delayRight.prepare(spec);
  delayRight.setMaximumDelayInSamples(sampleRate * 0.1);
  
  allpassLeft.prepare(spec);
  allpassRight.prepare(spec);
  
  lfoLeft.prepare(spec);
  lfoLeft.initialise([](float x) { return std::sin(x); });
  lfoRight.prepare(spec);
  lfoRight.initialise([](float x) { return std::sin(x); });
  
  smoothedWiden.reset(sampleRate, 0.05);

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

  float currentWiden = smoothedWiden.getCurrentValue();
  float mappedWiden = vibe_core::SweetSpotCurve::map(currentWiden, 0.8f, 2.0f);

  // If input is mono, we want to create a pseudo-stereo effect first
  // The simplest pseudo-stereo is the Haas effect (delay one side)
  // or complementary comb filtering.
  bool isMonoInput = (totalNumInputChannels == 1 && totalNumOutputChannels == 2);
  
  if (isMonoInput) {
      // Copy channel 0 to channel 1 for true stereo processing
      buffer.copyFrom(1, 0, buffer, 0, 0, buffer.getNumSamples());
      totalNumInputChannels = 2; // Treat as stereo from here out
  }

  juce::dsp::AudioBlock<float> block(buffer);
  juce::dsp::ProcessContextReplacing<float> context(block);
  
  // Phase decorrelation via allpass filters
  if (mappedWiden > 0.1f && totalNumInputChannels >= 2) {
      // Create separate blocks for L and R to apply different allpass filters
      juce::dsp::AudioBlock<float> leftBlock = block.getSingleChannelBlock(0);
      juce::dsp::ProcessContextReplacing<float> leftContext(leftBlock);
      allpassLeft.process(leftContext);
      
      juce::dsp::AudioBlock<float> rightBlock = block.getSingleChannelBlock(1);
      juce::dsp::ProcessContextReplacing<float> rightContext(rightBlock);
      allpassRight.process(rightContext);
  }

  if (totalNumInputChannels >= 2) {
      auto* left = buffer.getWritePointer(0);
      auto* right = buffer.getWritePointer(1);
      
      // Base delay for Haas effect
      float baseHaasMs = juce::jmap(mappedWiden, 0.0f, 15.0f);
      float modDepthMs = juce::jmap(mappedWiden, 0.0f, 2.0f);

      for (int i = 0; i < buffer.getNumSamples(); ++i) {
          float l = left[i];
          float r = right[i];
          
          // Mid/Side encoding
          float mid = (l + r) * 0.5f;
          float side = (l - r) * 0.5f;
          
          // Apply standard M/S width expansion
          side *= currentWidth;
          
          // Modulated delay on the side signal (chorus effect)
          if (mappedWiden > 0.0f) {
              delayLeft.pushSample(0, side);
              delayRight.pushSample(0, -side); // Invert side for the right channel delay
              
              float lfoL = (lfoLeft.processSample(0.0f) + 1.0f) * 0.5f; // 0 to 1
              float lfoR = (lfoRight.processSample(0.0f) + 1.0f) * 0.5f; // 0 to 1
              
              // Apply Haas to one side (e.g. left), and mod to both
              float delayLMs = baseHaasMs + (lfoL * modDepthMs);
              float delayRMs = (lfoR * modDepthMs);
              
              float delaySamplesL = delayLMs * (currentSampleRate / 1000.0);
              float delaySamplesR = delayRMs * (currentSampleRate / 1000.0);
              
              float delayedSideL = delayLeft.popSample(0, delaySamplesL, true);
              float delayedSideR = delayRight.popSample(0, delaySamplesR, true);
              
              // We mix the delayed side signals back in
              float sideBlend = juce::jmap(mappedWiden, 0.0f, 0.5f);
              l = mid + (side * (1.0f - sideBlend)) + (delayedSideL * sideBlend);
              r = mid - (side * (1.0f - sideBlend)) - (delayedSideR * sideBlend);
          } else {
              // Just basic M/S encoding
              l = mid + side;
              r = mid - side;
          }
          
          left[i] = l;
          right[i] = r;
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
