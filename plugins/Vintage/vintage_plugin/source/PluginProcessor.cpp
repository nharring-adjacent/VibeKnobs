namespace vibe_knobs {
juce::AudioProcessorValueTreeState::ParameterLayout PluginProcessor::createParameterLayout() {
  std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

  params.push_back(std::make_unique<juce::AudioParameterFloat>(
      juce::ParameterID{"vintage", 1}, "Vintage",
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
      
  // 2x oversampling
  oversampling = std::make_unique<juce::dsp::Oversampling<float>>(2, 1, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true);
      
  noiseOsc.initialise([](float) {
      return (juce::Random::getSystemRandom().nextFloat() * 2.0f) - 1.0f;
  });
  
  wowLfo.initialise([](float x) { return std::sin(x); });
  flutterLfo.initialise([](float x) { return std::sin(x); });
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
  float vintage = apvts.getRawParameterValue("vintage")->load();
  smoothedVintage.setTargetValue(vintage);
  float currentVintage = smoothedVintage.getNextValue();
  float mappedVintage = vibe_core::SweetSpotCurve::map(currentVintage, 0.75f, 1.5f);
  
  double sampleRateToUse = currentSampleRate;
  if (oversampling != nullptr) {
      sampleRateToUse *= oversampling->getOversamplingFactor();
  }
  
  // Bandwidth limitation
  float hpFreq = juce::jmap(mappedVintage, 20.0f, 400.0f);
  float lpFreq = juce::jmap(mappedVintage, 20000.0f, 3000.0f);
  
  *highpass.state = *juce::dsp::IIR::Coefficients<float>::makeHighPass(sampleRateToUse, hpFreq, 0.707f);
  *lowpass.state = *juce::dsp::IIR::Coefficients<float>::makeLowPass(sampleRateToUse, lpFreq, 0.707f);
  
  // Mid push
  float midGain = juce::jmap(mappedVintage, 0.0f, 6.0f);
  *midPush.state = *juce::dsp::IIR::Coefficients<float>::makePeakFilter(
      sampleRateToUse, 1500.0f, 0.707f, juce::Decibels::decibelsToGain(midGain));
      
  // Modulate LFO rates slightly based on the knob
  wowLfo.setFrequency(juce::jmap(mappedVintage, 0.5f, 1.5f));
  flutterLfo.setFrequency(juce::jmap(mappedVintage, 5.0f, 15.0f));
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
  
  saturator.prepare(oversampledSpec);
  saturator.functionToUse = [](float x) {
      // Asymmetrical soft clip
      return std::tanh(x + 0.1f * x * x);
  };
  
  highpass.prepare(oversampledSpec);
  lowpass.prepare(oversampledSpec);
  midPush.prepare(oversampledSpec);
  
  // Keep delay and LFOs at original sample rate since they process before oversampling
  wowFlutterDelay.prepare(spec);
  wowFlutterDelay.setMaximumDelayInSamples(sampleRate * 0.05); // 50ms max delay
  
  noiseOsc.prepare(spec);
  wowLfo.prepare(spec);
  flutterLfo.prepare(spec);
  
  smoothedVintage.reset(sampleRate, 0.05);
  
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

  float currentVintage = smoothedVintage.getCurrentValue();
  float mappedVintage = vibe_core::SweetSpotCurve::map(currentVintage, 0.75f, 1.5f);

  juce::dsp::AudioBlock<float> block(buffer);
  juce::dsp::ProcessContextReplacing<float> context(block);

  // 1. Wow and Flutter (Pitch modulation via delay)
  if (mappedVintage > 0.05f) {
      float baseDelayMs = 10.0f; // 10ms base delay
      float wowDepth = juce::jmap(mappedVintage, 0.0f, 2.0f); // Up to 2ms wow
      float flutterDepth = juce::jmap(mappedVintage, 0.0f, 0.5f); // Up to 0.5ms flutter
      
      for (int ch = 0; ch < totalNumInputChannels; ++ch) {
          auto* channelData = buffer.getWritePointer(ch);
          for (int i = 0; i < buffer.getNumSamples(); ++i) {
              float sample = channelData[i];
              
              // Push to delay
              wowFlutterDelay.pushSample(ch, sample);
              
              // Only advance LFOs once per frame
              float wLfo = 0.0f, fLfo = 0.0f;
              if (ch == 0) {
                  wLfo = wowLfo.processSample(0.0f);
                  fLfo = flutterLfo.processSample(0.0f);
              } else {
                  // Re-use last calculated LFO values for right channel to keep them locked
                  // Alternatively, could phase-offset for stereo width
              }
              
              float delayMs = baseDelayMs + (wLfo * wowDepth) + (fLfo * flutterDepth);
              float delaySamples = delayMs * (currentSampleRate / 1000.0);
              
              channelData[i] = wowFlutterDelay.popSample(ch, delaySamples, true);
          }
      }
  }

  // Oversample the non-linear saturator and EQs
  juce::dsp::AudioBlock<float> oversampledBlock = oversampling->processSamplesUp(block);
  juce::dsp::ProcessContextReplacing<float> oversampledContext(oversampledBlock);

  // 2. Saturation
  float drive = juce::jmap(mappedVintage, 1.0f, 4.0f);
  
  for (size_t ch = 0; ch < oversampledBlock.getNumChannels(); ++ch)
  {
      auto* ptr = oversampledBlock.getChannelPointer(ch);
      for (size_t i = 0; i < oversampledBlock.getNumSamples(); ++i)
          ptr[i] *= drive;
  }
  
  saturator.process(oversampledContext);
  
  float invDrive = 1.0f / drive;
  for (size_t ch = 0; ch < oversampledBlock.getNumChannels(); ++ch)
  {
      auto* ptr = oversampledBlock.getChannelPointer(ch);
      for (size_t i = 0; i < oversampledBlock.getNumSamples(); ++i)
          ptr[i] *= invDrive;
  }

  // 3. EQ / Bandwidth
  highpass.process(oversampledContext);
  lowpass.process(oversampledContext);
  midPush.process(oversampledContext);
  
  oversampling->processSamplesDown(block);

  // 4. Noise (apply to non-oversampled buffer to save CPU and it doesn't need anti-aliasing)
  float noiseLevel = juce::jmap(mappedVintage, 0.0f, 0.02f); // Gentle noise
  if (noiseLevel > 0.0f) {
      for (int ch = 0; ch < totalNumInputChannels; ++ch) {
          auto* channelData = buffer.getWritePointer(ch);
          for (int i = 0; i < buffer.getNumSamples(); ++i) {
              float n = noiseOsc.processSample(0.0f);
              // Simple pink-ish filter by basic integration could go here, 
              // but plain white noise is okay for now if mixed low
              channelData[i] += n * noiseLevel;
          }
      }
  }

  // 5. Mono fold as it gets extreme
  if (mappedVintage > 0.8f && totalNumInputChannels == 2) {
      float monoMix = juce::jmap(mappedVintage, 0.8f, 1.0f, 0.0f, 1.0f);
      monoMix = juce::jlimit(0.0f, 1.0f, monoMix);
      
      auto* left = buffer.getWritePointer(0);
      auto* right = buffer.getWritePointer(1);
      
      for (int i = 0; i < buffer.getNumSamples(); ++i) {
          float mid = (left[i] + right[i]) * 0.5f;
          
          left[i] = (left[i] * (1.0f - monoMix)) + (mid * monoMix);
          right[i] = (right[i] * (1.0f - monoMix)) + (mid * monoMix);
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
