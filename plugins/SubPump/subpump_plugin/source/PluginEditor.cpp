namespace vibe_knobs {
PluginEditor::PluginEditor(PluginProcessor& p)
    : AudioProcessorEditor(&p), processorRef(p) {
    
#if VIBE_HAS_KNOB_PNG
    auto img = juce::ImageCache::getFromMemory(BinaryData::knob_png, BinaryData::knob_pngSize);
    vibeLookAndFeel.setKnobImage(img, 128);
#elif VIBE_HAS_KNOB_SVG
    auto svg = juce::Drawable::createFromImageData(BinaryData::knob_svg, BinaryData::knob_svgSize);
    vibeLookAndFeel.setKnobSvg(std::move(svg));
#endif

  subPumpKnob.setLookAndFeel(&vibeLookAndFeel);
    
  subPumpKnob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
  subPumpKnob.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
  addAndMakeVisible(subPumpKnob);

  subPumpAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
      processorRef.getApvts(), "subpump", subPumpKnob);

  setSize(300, 400);
}

PluginEditor::~PluginEditor() {
  subPumpKnob.setLookAndFeel(nullptr);
}

void PluginEditor::paint(juce::Graphics& g) {

#if VIBE_HAS_BG_PNG
    auto bgImg = juce::ImageCache::getFromMemory(BinaryData::bg_png, BinaryData::bg_pngSize);
    g.drawImageWithin(bgImg, 0, 0, getWidth(), getHeight(), juce::RectanglePlacement::stretchToFit);
#elif VIBE_HAS_BG_SVG
    auto bgSvg = juce::Drawable::createFromImageData(BinaryData::bg_svg, BinaryData::bg_svgSize);
    if (bgSvg != nullptr) {
        bgSvg->drawWithin(g, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit, 1.0f);
    }
#else
  g.fillAll(juce::Colours::black);
#endif

  g.setColour(juce::Colours::white);
  g.setFont(24.0f);
  
  auto bounds = getLocalBounds();
  g.drawFittedText("SUB PUMP", bounds.removeFromTop(100),
                   juce::Justification::centred, 1);
                   
  g.setFont(14.0f);
  g.setColour(juce::Colours::lightgrey);
  g.drawFittedText("thin -> thick sub", bounds.removeFromBottom(100),
                   juce::Justification::centred, 1);
}

void PluginEditor::resized() {
  auto bounds = getLocalBounds();
  bounds.reduce(50, 100);
  
  subPumpKnob.setBounds(bounds);
}
}  // namespace vibe_knobs
