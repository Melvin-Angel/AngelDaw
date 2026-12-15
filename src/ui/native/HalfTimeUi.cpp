#include "HalfTimeUi.h"
#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>

namespace angeldaw {

void HalfTimeDualWaveCanvas::updateFromDevice(const HalfTimeDevice& device) {
    validCount_ = device.copyDualWaveform(drySamples_.data(), wetSamples_.data(),
                                          HalfTimeDevice::kWaveHistorySize);
    loopPhase_ = device.getCurrentLoopPhase();
    repaint();
}

void HalfTimeDualWaveCanvas::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat();
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(b, 5.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(b.reduced(0.5f), 5.0f, 1.0f);

    const float midY = b.getCentreY();
    g.setColour(Palette::border.withAlpha(0.45f));
    g.drawHorizontalLine(juce::roundToInt(midY), b.getX() + 4.0f, b.getRight() - 4.0f);

    const float w = b.getWidth() - 8.0f;
    const float h = (b.getHeight() - 10.0f) * 0.44f;

    if (validCount_ >= 2) {
        juce::Path dryPath;
        juce::Path wetPath;
        for (int i = 0; i < validCount_; ++i) {
            const float x = b.getX() + 4.0f + (static_cast<float>(i) / static_cast<float>(validCount_ - 1)) * w;
            const float yDry = midY - std::clamp(drySamples_[static_cast<size_t>(i)], -1.1f, 1.1f) * h;
            const float yWet = midY - std::clamp(wetSamples_[static_cast<size_t>(i)], -1.1f, 1.1f) * h;
            if (i == 0) {
                dryPath.startNewSubPath(x, yDry);
                wetPath.startNewSubPath(x, yWet);
            } else {
                dryPath.lineTo(x, yDry);
                wetPath.lineTo(x, yWet);
            }
        }
        g.setColour(Palette::accentTeal.withAlpha(0.42f));
        g.strokePath(dryPath, juce::PathStrokeType(1.25f));

        g.setColour(Palette::accentAmber);
        g.strokePath(wetPath, juce::PathStrokeType(1.75f));
    }

    // Loop phase playhead indicator along bottom + subtle vertical line
    const float phaseX = b.getX() + 4.0f + std::clamp(loopPhase_, 0.0f, 1.0f) * w;
    g.setColour(Palette::accentAmber.withAlpha(0.55f));
    g.drawVerticalLine(juce::roundToInt(phaseX), b.getY() + 3.0f, b.getBottom() - 3.0f);

    // Legend
    g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
    g.setColour(Palette::accentTeal.withAlpha(0.8f));
    g.drawText("DRY", b.getX() + 8.0f, b.getY() + 4.0f, 32.0f, 12.0f, juce::Justification::left);
    g.setColour(Palette::accentAmber);
    g.drawText("HALF-TIME", b.getX() + 38.0f, b.getY() + 4.0f, 70.0f, 12.0f, juce::Justification::left);
}

HalfTimePopOutView::HalfTimePopOutView(std::shared_ptr<HalfTimeDevice> device)
    : device_(std::move(device)),
      loopCombo_(device_->getApvts(), "loop", "Loop"),
      modeCombo_(device_->getApvts(), "mode", "Mode"),
      smoothKnob_(device_->getApvts(), "smooth", "Smooth", Palette::accentAmber),
      fadeInKnob_(device_->getApvts(), "fade_in", "Fade In", Palette::accentAmber),
      fadeOutKnob_(device_->getApvts(), "fade_out", "Fade Out", Palette::accentAmber),
      lowSplitKnob_(device_->getApvts(), "low_split", "Low Split", Palette::accentAmber),
      highSplitKnob_(device_->getApvts(), "high_split", "High Split", Palette::accentAmber),
      mixKnob_(device_->getApvts(), "mix", "Mix", Palette::accentAmber),
      outputKnob_(device_->getApvts(), "output_gain", "Output", Palette::accentAmber) {
    addAndMakeVisible(waveCanvas_);
    addAndMakeVisible(loopCombo_);
    addAndMakeVisible(modeCombo_);
    addAndMakeVisible(smoothKnob_);
    addAndMakeVisible(fadeInKnob_);
    addAndMakeVisible(fadeOutKnob_);
    addAndMakeVisible(lowSplitKnob_);
    addAndMakeVisible(highSplitKnob_);
    addAndMakeVisible(mixKnob_);
    addAndMakeVisible(outputKnob_);

    setSize(580, 310);
    startTimerHz(30);
}

HalfTimePopOutView::~HalfTimePopOutView() {
    stopTimer();
}

void HalfTimePopOutView::paint(juce::Graphics& g) {
    g.fillAll(Palette::panelBg);
}

void HalfTimePopOutView::resized() {
    auto area = getLocalBounds().reduced(12);
    waveCanvas_.setBounds(area.removeFromTop(115));
    area.removeFromTop(10);

    auto topRow = area.removeFromTop(42);
    loopCombo_.setBounds(topRow.removeFromLeft(130));
    topRow.removeFromLeft(12);
    modeCombo_.setBounds(topRow.removeFromLeft(110));

    area.removeFromTop(10);
    auto knobRow = area;
    const int knobCount = 7;
    const int knobW = knobRow.getWidth() / knobCount;
    smoothKnob_.setBounds(knobRow.removeFromLeft(knobW).reduced(2));
    fadeInKnob_.setBounds(knobRow.removeFromLeft(knobW).reduced(2));
    fadeOutKnob_.setBounds(knobRow.removeFromLeft(knobW).reduced(2));
    lowSplitKnob_.setBounds(knobRow.removeFromLeft(knobW).reduced(2));
    highSplitKnob_.setBounds(knobRow.removeFromLeft(knobW).reduced(2));
    mixKnob_.setBounds(knobRow.removeFromLeft(knobW).reduced(2));
    outputKnob_.setBounds(knobRow.reduced(2));
}

void HalfTimePopOutView::timerCallback() {
    if (device_) {
        waveCanvas_.updateFromDevice(*device_);
    }
}

HalfTimeStripViz::HalfTimeStripViz(HalfTimeDevice& device)
    : device_(device) {
    addAndMakeVisible(waveCanvas_);
    startTimerHz(30);
}

HalfTimeStripViz::~HalfTimeStripViz() {
    stopTimer();
}

void HalfTimeStripViz::resized() {
    waveCanvas_.setBounds(getLocalBounds());
}

void HalfTimeStripViz::timerCallback() {
    waveCanvas_.updateFromDevice(device_);
}

} // namespace angeldaw
