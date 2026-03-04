#include "VibeLookAndFeel.h"

namespace vibe_core {

void VibeLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                                       float sliderPos, const float rotaryStartAngle, const float rotaryEndAngle,
                                       juce::Slider& slider) {
    if (useKnobImage) {
        drawFilmstripKnob(g, x, y, width, height, sliderPos);
    } else if (useKnobSvg) {
        drawSvgKnob(g, x, y, width, height, sliderPos, rotaryStartAngle, rotaryEndAngle);
    } else {
        drawFallbackKnob(g, x, y, width, height, sliderPos, rotaryStartAngle, rotaryEndAngle, slider);
    }
}

void VibeLookAndFeel::drawFallbackKnob(juce::Graphics& g, int x, int y, int width, int height,
                                       float sliderPos, const float rotaryStartAngle, const float rotaryEndAngle,
                                       juce::Slider& slider) {
    auto radius = (float) juce::jmin(width / 2, height / 2) - 4.0f;
    auto centreX = (float) x + (float) width  * 0.5f;
    auto centreY = (float) y + (float) height * 0.5f;
    auto rx = centreX - radius;
    auto ry = centreY - radius;
    auto rw = radius * 2.0f;
    auto angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

    // Fill
    g.setColour(juce::Colours::darkgrey);
    g.fillEllipse(rx, ry, rw, rw);

    // Outline
    g.setColour(juce::Colours::white);
    g.drawEllipse(rx, ry, rw, rw, 2.0f);

    // Pointer
    juce::Path p;
    auto pointerLength = radius * 0.7f;
    auto pointerThickness = 3.0f;
    p.addRectangle(-pointerThickness * 0.5f, -radius, pointerThickness, pointerLength);
    p.applyTransform(juce::AffineTransform::rotation(angle).translated(centreX, centreY));

    g.setColour(juce::Colours::white);
    g.fillPath(p);
}

void VibeLookAndFeel::drawFilmstripKnob(juce::Graphics& g, int x, int y, int width, int height,
                                        float sliderPos) {
    if (knobNumFrames <= 0) return;
    
    int frameIndex = (int)std::floor(sliderPos * (knobNumFrames - 1));
    int frameHeight = knobImage.getHeight() / knobNumFrames;
    
    g.drawImage(knobImage, 
                x, y, width, height, 
                0, frameIndex * frameHeight, knobImage.getWidth(), frameHeight);
}

void VibeLookAndFeel::drawSvgKnob(juce::Graphics& g, int x, int y, int width, int height,
                                  float sliderPos, const float rotaryStartAngle, const float rotaryEndAngle) {
    if (knobSvg == nullptr) return;
    
    auto angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);
    auto centreX = (float) x + (float) width  * 0.5f;
    auto centreY = (float) y + (float) height * 0.5f;

    // We assume the SVG is drawn centered at (0,0) or fills its bounding box.
    // Let's use its bounding box to scale it.
    auto svgBounds = knobSvg->getDrawableBounds();
    auto scale = std::min((float)width / svgBounds.getWidth(), (float)height / svgBounds.getHeight());
    
    juce::AffineTransform transform = juce::AffineTransform::scale(scale)
        .translated(centreX - (svgBounds.getWidth() * scale * 0.5f), 
                    centreY - (svgBounds.getHeight() * scale * 0.5f))
        .rotated(angle, centreX, centreY);

    knobSvg->setTransform(transform);
    knobSvg->draw(g, 1.0f);
}

} // namespace vibe_core
