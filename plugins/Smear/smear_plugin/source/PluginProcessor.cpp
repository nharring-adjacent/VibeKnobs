namespace vibe_knobs {
juce::AudioProcessorValueTreeState::ParameterLayout PluginProcessor::createParameterLayout() {
  std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

  params.push_back(std::make_unique<juce::AudioParameterFloat>(
      juce::ParameterID{"smear", 1}, "Smear",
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
  float smear = apvts.getRawParameterValue("smear")->load();
  float mappedSmear = vibe_core::SweetSpotCurve::map(smear, 0.7f, 1.8f);
  
  // Smear is essentially a diffusion network.
  // Delay times go up to ~15ms, and with multiple stages and feedback (~0.7),
  // the tail can ring out for maybe half a second to a second.
  return juce::jmap(mappedSmear, 0.0f, 1.8f, 0.0f, 1.0f);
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
  float smear = apvts.getRawParameterValue("smear")->load();
  smoothedSmear.setTargetValue(smear);
  float currentSmear = smoothedSmear.getNextValue();
  float mappedSmear = vibe_core::SweetSpotCurve::map(currentSmear, 0.7f, 1.8f);
  
  // High shelf for transient softening based on env follower
  // The harder the attack, the more we soften
  // But we configure the base cut here.
  // Actually we'll dynamically set the high shelf in processBlock.
  
  // Set allpass parameters for scatter/blur
  // mappedSmear goes from 0.0 to maybe 1.8+
  float baseDelayMs = 1.5f;
  float maxDelayMs = juce::jmap(mappedSmear, 0.0f, 15.0f);
  float allpassGain = juce::jmap(mappedSmear, 0.0f, 0.7f);
  
  // Prime numbers for delays to avoid resonances
  float delayTimes[4] = { 1.3f, 2.9f, 4.7f, 7.1f };
  
  for (size_t i = 0; i < diffusers.size(); ++i) {
      float d = baseDelayMs + (delayTimes[i] / 7.1f) * maxDelayMs;
      diffusers[i].setParameters(d, allpassGain);
  }
  
  lfo.setFrequency(juce::jmap(mappedSmear, 0.1f, 3.0f));
}

void PluginProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
  currentSampleRate = sampleRate;
  
  juce::dsp::ProcessSpec spec;
  spec.sampleRate = sampleRate;
  spec.maximumBlockSize = samplesPerBlock;
  spec.numChannels = getTotalNumOutputChannels();

  autoGain.prepare(spec);
  limiter.prepare(spec);
  
  highShelf.prepare(spec);
  
  // Prepare diffusers
  for (auto& diff : diffusers) {
      diff.prepare(spec, 30.0f); // 30ms max delay for allpasses
  }
  
  lfo.prepare(spec);
  lfo.initialise([](float x) { return std::sin(x); });
  
  envFollower = 0.0f;
  
  smoothedSmear.reset(sampleRate, 0.05);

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

  float currentSmear = smoothedSmear.getCurrentValue();
  float mappedSmear = vibe_core::SweetSpotCurve::map(currentSmear, 0.7f, 1.8f);

  juce::dsp::AudioBlock<float> block(buffer);
  juce::dsp::ProcessContextReplacing<float> context(block);

  // 1. Transient Softening via envelope follower & dynamic high shelf
  float currentRms = 0.0f;
  for (int ch = 0; ch < totalNumInputChannels; ++ch) {
      currentRms += buffer.getRMSLevel(ch, 0, buffer.getNumSamples());
  }
  currentRms /= (float)totalNumInputChannels;
  
  // Very simple envelope follower (could be improved with attack/release, but this is a rough estimate of level)
  envFollower = 0.1f * currentRms + 0.9f * envFollower;
  
  float softenDepth = juce::jmap(mappedSmear, 0.0f, 6.0f); // Max 6dB cut
  float dynamicCutDb = -softenDepth * envFollower * 10.0f; // Scale by level
  dynamicCutDb = juce::jlimit(-12.0f, 0.0f, dynamicCutDb);
  
  *highShelf.state = *juce::dsp::IIR::Coefficients<float>::makeHighShelf(
      currentSampleRate, 4000.0f, 0.707f, juce::Decibels::decibelsToGain(dynamicCutDb));
      
  highShelf.process(context);

  // 2. Micro-delay scatter and spectral blur
  if (mappedSmear > 0.01f) {
      float modDepth = juce::jmap(mappedSmear, 0.0f, 0.5f); // ms modulation
      
      for (int ch = 0; ch < totalNumInputChannels; ++ch) {
          auto* channelData = buffer.getWritePointer(ch);
          
          for (int i = 0; i < buffer.getNumSamples(); ++i) {
              float sample = channelData[i];
              
              // Only advance LFO on channel 0 to keep it synced (or offset phase for wide)
              float lfoVal = 0.0f;
              if (ch == 0) {
                  lfoVal = lfo.processSample(0.0f);
              }
              
              // Apply series of allpass diffusers
              for (size_t d = 0; d < diffusers.size(); ++d) {
                  // Alternate modulation sign for different stages to decorrelate
                  float sign = (d % 2 == 0) ? 1.0f : -1.0f;
                  float currentMod = sign * lfoVal * modDepth * ((float)d / diffusers.size() + 0.5f);
                  
                  sample = diffusers[d].processSample(ch, sample, currentMod);
              }
              
              channelData[i] = sample;
          }
      }
  }
  
  // 3. Optional Mono fold at extreme near max if we want to get unstable (not strictly mono, but phase decorrelated)
  // The diffusers already scatter phase. To maintain some tightness early, we could blend dry/wet.
  // Actually, let's just blend the scatter effect to keep it tight early on.
  if (mappedSmear < 1.0f) {
      // It's mostly an insert effect, but a blend helps tight -> creamy
      // With Allpass, blend creates comb filtering, which is actually spectral blur!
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
