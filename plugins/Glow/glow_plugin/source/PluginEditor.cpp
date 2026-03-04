namespace vibe_knobs {
PluginEditor::PluginEditor(PluginProcessor& p)
    : AudioProcessorEditor(&p), processorRef(p) {
    
#if VIBE_HAS_KNOB_PNG
    auto img = juce::ImageCache::getFromMemory(BinaryData::knob_png, BinaryData::knob_pngSize);
    // Assuming 128 frames for standard filmstrip, can be configurable later
    vibeLookAndFeel.setKnobImage(img, 128);
#elif VIBE_HAS_KNOB_SVG
    auto svg = juce::Drawable::createFromImageData(BinaryData::knob_svg, BinaryData::knob_svgSize);
    vibeLookAndFeel.setKnobSvg(std::move(svg));
#endif

  glowKnob.setLookAndFeel(&vibeLookAndFeel);
  glowKnob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
  glowKnob.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
  addAndMakeVisible(glowKnob);

  glowAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
      processorRef.getApvts(), "glow", glowKnob);

  setSize(300, 400);
}

PluginEditor::~PluginEditor() {
  glowKnob.setLookAndFeel(nullptr);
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
