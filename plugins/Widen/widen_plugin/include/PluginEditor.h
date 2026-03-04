#pragma once

namespace vibe_knobs {
class PluginEditor : public juce::AudioProcessorEditor {
public:
  explicit PluginEditor(PluginProcessor&);
  ~PluginEditor() override;

  void paint(juce::Graphics&) override;
  void resized() override;

private:
  PluginProcessor& processorRef;
  vibe_core::VibeLookAndFeel vibeLookAndFeel;

  juce::Slider widenKnob;
  std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> widenAttachment;

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginEditor)
};
}  // namespace vibe_knobs
