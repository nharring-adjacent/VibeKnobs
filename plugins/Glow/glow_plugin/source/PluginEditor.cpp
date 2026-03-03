namespace vibe_knobs {
PluginEditor::PluginEditor(PluginProcessor& p)
    : AudioProcessorEditor(&p), processorRef(p) {
    
  glowKnob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
  glowKnob.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
  addAndMakeVisible(glowKnob);

  glowAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
      processorRef.getApvts(), "glow", glowKnob);

  setSize(300, 400);
}

PluginEditor::~PluginEditor() {
}

void PluginEditor::paint(juce::Graphics& g) {
  g.fillAll(juce::Colours::black);

  g.setColour(juce::Colours::white);
  g.setFont(24.0f);
  
  auto bounds = getLocalBounds();
  g.drawFittedText("GLOW", bounds.removeFromTop(100),
                   juce::Justification::centred, 1);
                   
  g.setFont(14.0f);
  g.setColour(juce::Colours::lightgrey);
  g.drawFittedText("warmth -> shine", bounds.removeFromBottom(100),
                   juce::Justification::centred, 1);
}

void PluginEditor::resized() {
  auto bounds = getLocalBounds();
  bounds.reduce(50, 100);
  
  glowKnob.setBounds(bounds);
}
}  // namespace vibe_knobs
