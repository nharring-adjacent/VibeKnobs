#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace vibe_core {

/**
 * A custom LookAndFeel that supports optionally drawing from provided images/SVGs
 * for the background and knobs. If not provided, it falls back to standard vectors.
 */
class VibeLookAndFeel : public juce::LookAndFeel_V4 {
public:
    VibeLookAndFeel() = default;
    ~VibeLookAndFeel() override = default;

    // --- Knob Drawing ---
    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, const float rotaryStartAngle, const float rotaryEndAngle,
                          juce::Slider& slider) override;

    // Optional assets
    void setKnobImage(const juce::Image& img, int numFrames) {
        knobImage = img;
        knobNumFrames = numFrames;
        useKnobImage = true;
    }
    
    void setKnobSvg(std::unique_ptr<juce::Drawable> svg) {
        knobSvg = std::move(svg);
        useKnobSvg = (knobSvg != nullptr);
    }

private:
    // Fallback vector drawing
    void drawFallbackKnob(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, const float rotaryStartAngle, const float rotaryEndAngle,
                          juce::Slider& slider);

    // Image-based drawing (vertical filmstrip)
    void drawFilmstripKnob(juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos);

    // SVG-based drawing (rotated vector)
    void drawSvgKnob(juce::Graphics& g, int x, int y, int width, int height,
                     float sliderPos, const float rotaryStartAngle, const float rotaryEndAngle);

    // Assets
    juce::Image knobImage;
    int knobNumFrames = 0;
    bool useKnobImage = false;

    std::unique_ptr<juce::Drawable> knobSvg;
    bool useKnobSvg = false;
};

} // namespace vibe_core
