#include "DownsamplerUi.h"
#include "../theme/AngelDawLookAndFeel.h"

namespace angeldaw {

DownsamplerPopOutView::DownsamplerPopOutView(std::shared_ptr<DownsamplerDevice> device)
    : device_(std::move(device)),
      sampleRateKnob_(device_->getApvts(), "sample_rate", "Sample Rate", Palette::accentTeal),
      bitDepthKnob_(device_->getApvts(), "bit_depth", "Bit Depth", Palette::accentTeal),
      jitterKnob_(device_->getApvts(), "clock_jitter", "Jitter", Palette::accentTeal),
      driveKnob_(device_->getApvts(), "drive", "Drive", Palette::accentTeal),
      postHpKnob_(device_->getApvts(), "post_hp", "Post HP", Palette::accentTeal),
      postLpKnob_(device_->getApvts(), "post_lp", "Post LP", Palette::accentTeal),
      mixKnob_(device_->getApvts(), "mix", "Mix", Palette::accentTeal),
      outputKnob_(device_->getApvts(), "output_gain", "Output", Palette::accentTeal),
      preFilterToggle_(device_->getApvts(), "pre_filter", "Pre-Filter", Palette::accentTeal),
      ditherToggle_(device_->getApvts(), "dither", "Dither", Palette::accentTeal) {
    addAndMakeVisible(scope_);
    addAndMakeVisible(sampleRateKnob_);
    addAndMakeVisible(bitDepthKnob_);
    addAndMakeVisible(jitterKnob_);
    addAndMakeVisible(driveKnob_);
    addAndMakeVisible(postHpKnob_);
    addAndMakeVisible(postLpKnob_);
    addAndMakeVisible(mixKnob_);
    addAndMakeVisible(outputKnob_);
    addAndMakeVisible(preFilterToggle_);
    addAndMakeVisible(ditherToggle_);

    setSize(620, 320);
    startTimerHz(30);
}

DownsamplerPopOutView::~DownsamplerPopOutView() {
    stopTimer();
}

void DownsamplerPopOutView::paint(juce::Graphics& g) {
    g.fillAll(Palette::panelBg);
}

void DownsamplerPopOutView::resized() {
    auto area = getLocalBounds().reduced(12);
    scope_.setBounds(area.removeFromTop(108));
    area.removeFromTop(10);

    auto toggleRow = area.removeFromTop(28);
    preFilterToggle_.setBounds(toggleRow.removeFromLeft(110));
    toggleRow.removeFromLeft(10);
    ditherToggle_.setBounds(toggleRow.removeFromLeft(95));

    area.removeFromTop(10);
    auto knobRow = area;
    const int knobCount = 8;
    const int knobW = knobRow.getWidth() / knobCount;
    sampleRateKnob_.setBounds(knobRow.removeFromLeft(knobW).reduced(2));
    bitDepthKnob_.setBounds(knobRow.removeFromLeft(knobW).reduced(2));
    jitterKnob_.setBounds(knobRow.removeFromLeft(knobW).reduced(2));
    driveKnob_.setBounds(knobRow.removeFromLeft(knobW).reduced(2));
    postHpKnob_.setBounds(knobRow.removeFromLeft(knobW).reduced(2));
    postLpKnob_.setBounds(knobRow.removeFromLeft(knobW).reduced(2));
    mixKnob_.setBounds(knobRow.removeFromLeft(knobW).reduced(2));
    outputKnob_.setBounds(knobRow.reduced(2));
}

void DownsamplerPopOutView::timerCallback() {
    if (device_) {
        const int n = device_->copyScopeSamples(scopeScratch_.data(), static_cast<int>(scopeScratch_.size()));
        if (n > 0) {
            scope_.setSamples(scopeScratch_.data(), n);
        }
    }
}

DownsamplerStripViz::DownsamplerStripViz(DownsamplerDevice& device)
    : device_(device) {
    addAndMakeVisible(scope_);
    startTimerHz(30);
}

DownsamplerStripViz::~DownsamplerStripViz() {
    stopTimer();
}

void DownsamplerStripViz::resized() {
    scope_.setBounds(getLocalBounds());
}

void DownsamplerStripViz::timerCallback() {
    const int n = device_.copyScopeSamples(scopeScratch_.data(), static_cast<int>(scopeScratch_.size()));
    if (n > 0) {
        scope_.setSamples(scopeScratch_.data(), n);
    }
}

} // namespace angeldaw
