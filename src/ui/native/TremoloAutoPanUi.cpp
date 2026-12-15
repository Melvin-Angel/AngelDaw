#include "TremoloAutoPanUi.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
void drawDualModCurves(juce::Graphics& g,
                       juce::Rectangle<float> bounds,
                       const float* histL,
                       const float* histR,
                       int count) {
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(bounds, 4.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 4.0f, 1.0f);

    if (count < 2) return;

    auto inner = bounds.reduced(4.0f, 4.0f);
    const float w = inner.getWidth();
    const float h = inner.getHeight();

    // Subtle unity / 50% grid lines
    g.setColour(Palette::border.withAlpha(0.4f));
    const float yMid = inner.getY() + h * 0.5f;
    g.drawHorizontalLine(juce::roundToInt(yMid), inner.getX(), inner.getRight());

    juce::Path pathL;
    juce::Path pathR;
    for (int i = 0; i < count; ++i) {
        const float x = inner.getX() + (static_cast<float>(i) / static_cast<float>(count - 1)) * w;
        const float yL = inner.getBottom() - std::clamp(histL[i] / 1.25f, 0.0f, 1.0f) * h;
        const float yR = inner.getBottom() - std::clamp(histR[i] / 1.25f, 0.0f, 1.0f) * h;
        if (i == 0) {
            pathL.startNewSubPath(x, yL);
            pathR.startNewSubPath(x, yR);
        } else {
            pathL.lineTo(x, yL);
            pathR.lineTo(x, yR);
        }
    }

    g.setColour(Palette::accentAmber.withAlpha(0.85f));
    g.strokePath(pathR, juce::PathStrokeType(1.5f));

    g.setColour(Palette::accentTeal);
    g.strokePath(pathL, juce::PathStrokeType(1.75f));
}
} // namespace

TremoloAutoPanStripViz::TremoloAutoPanStripViz(TremoloAutoPanDevice& device)
    : device_(device) {}

void TremoloAutoPanStripViz::paint(juce::Graphics& g) {
    std::array<float, TremoloAutoPanDevice::kModHistorySize> histL{};
    std::array<float, TremoloAutoPanDevice::kModHistorySize> histR{};
    const int n = device_.copyModHistory(histL.data(), histR.data(),
                                          TremoloAutoPanDevice::kModHistorySize);
    drawDualModCurves(g, getLocalBounds().toFloat(), histL.data(), histR.data(), n);
}

TremoloAutoPanPopOutView::TremoloAutoPanPopOutView(std::shared_ptr<TremoloAutoPanDevice> device)
    : device_(std::move(device)),
      syncToggle_(device_->getApvts(), "sync", "Sync", Palette::accentTeal),
      rateKnob_(device_->getApvts(), "rate", "Rate", Palette::accentTeal),
      divisionCombo_(device_->getApvts(), "division", "Division"),
      waveformCombo_(device_->getApvts(), "waveform", "Waveform"),
      shapeKnob_(device_->getApvts(), "shape", "Shape", Palette::accentTeal),
      smoothKnob_(device_->getApvts(), "smooth", "Smooth", Palette::accentTeal),
      phaseKnob_(device_->getApvts(), "phase", "Phase", Palette::accentAmber),
      amountKnob_(device_->getApvts(), "amount", "Amount", Palette::accentTeal),
      offsetKnob_(device_->getApvts(), "offset", "Offset", Palette::accentTeal),
      invertToggle_(device_->getApvts(), "invert", "Invert", Palette::accentAmber),
      bassMonoToggle_(device_->getApvts(), "bass_mono_safe", "Bass <120Hz Mono", Palette::accentTeal),
      mixKnob_(device_->getApvts(), "mix", "Mix", Palette::accentTeal),
      outputKnob_(device_->getApvts(), "output_gain", "Output", Palette::accentTeal) {
    tremoloPill_.setClickingTogglesState(false);
    tremoloPill_.onClick = [this]() { setPhaseDegrees(0.0f); };
    addAndMakeVisible(tremoloPill_);

    autoPanPill_.setClickingTogglesState(false);
    autoPanPill_.onClick = [this]() { setPhaseDegrees(180.0f); };
    addAndMakeVisible(autoPanPill_);

    addAndMakeVisible(syncToggle_);
    addAndMakeVisible(rateKnob_);
    addAndMakeVisible(divisionCombo_);
    addAndMakeVisible(waveformCombo_);
    addAndMakeVisible(shapeKnob_);
    addAndMakeVisible(smoothKnob_);

    addAndMakeVisible(phaseKnob_);
    addAndMakeVisible(amountKnob_);
    addAndMakeVisible(offsetKnob_);
    addAndMakeVisible(invertToggle_);
    addAndMakeVisible(bassMonoToggle_);
    addAndMakeVisible(mixKnob_);
    addAndMakeVisible(outputKnob_);

    histL_.fill(1.0f);
    histR_.fill(1.0f);

    setSize(580, 340);
    startTimerHz(30);
}

TremoloAutoPanPopOutView::~TremoloAutoPanPopOutView() {
    stopTimer();
}

void TremoloAutoPanPopOutView::setPhaseDegrees(float deg) {
    if (!device_) return;
    if (auto* p = device_->getApvts().getParameter("phase")) {
        p->beginChangeGesture();
        p->setValueNotifyingHost(p->convertTo0to1(deg));
        p->endChangeGesture();
    }
}

void TremoloAutoPanPopOutView::timerCallback() {
    if (!device_) return;

    device_->copyModHistory(histL_.data(), histR_.data(), TremoloAutoPanDevice::kModHistorySize);

    const bool syncOn = device_->getApvts().getRawParameterValue("sync")->load(std::memory_order_relaxed) >= 0.5f;
    rateKnob_.setVisible(!syncOn);
    divisionCombo_.setVisible(syncOn);

    const float phaseDeg = device_->getApvts().getRawParameterValue("phase")->load(std::memory_order_relaxed);
    const bool isTremolo = (phaseDeg < 15.0f || phaseDeg > 345.0f);
    const bool isAutoPan = (std::abs(phaseDeg - 180.0f) < 15.0f);

    tremoloPill_.setColour(juce::TextButton::buttonColourId,
                           isTremolo ? Palette::accentTeal.withAlpha(0.32f) : Palette::recessedBg);
    tremoloPill_.setColour(juce::TextButton::textColourOffId,
                           isTremolo ? Palette::textPrimary : Palette::textMuted);

    autoPanPill_.setColour(juce::TextButton::buttonColourId,
                           isAutoPan ? Palette::accentAmber.withAlpha(0.32f) : Palette::recessedBg);
    autoPanPill_.setColour(juce::TextButton::textColourOffId,
                           isAutoPan ? Palette::textPrimary : Palette::textMuted);

    repaint();
}

void TremoloAutoPanPopOutView::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat();
    auto scopeCard = b.removeFromTop(126.0f);
    drawNativeCard(g, scopeCard, "L / R MODULATION ENVELOPE", Palette::accentTeal);

    // Legend in card header
    g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
    g.setColour(Palette::accentTeal);
    g.drawText("L", juce::roundToInt(scopeCard.getRight() - 48.0f), juce::roundToInt(scopeCard.getY() + 6.0f), 16, 14, juce::Justification::centred);
    g.setColour(Palette::accentAmber);
    g.drawText("R", juce::roundToInt(scopeCard.getRight() - 28.0f), juce::roundToInt(scopeCard.getY() + 6.0f), 16, 14, juce::Justification::centred);

    auto vizBounds = scopeCard.reduced(10.0f, 8.0f);
    vizBounds.removeFromTop(18.0f);
    vizBounds.removeFromRight(126.0f);
    drawDualModCurves(g, vizBounds, histL_.data(), histR_.data(), TremoloAutoPanDevice::kModHistorySize);

    b.removeFromTop(8.0f);
    auto row1Card = b.removeFromTop(98.0f);
    drawNativeCard(g, row1Card, "LFO & WAVEFORM", Palette::accentTeal);

    b.removeFromTop(8.0f);
    drawNativeCard(g, b, "MODULATION & OUTPUT", Palette::accentAmber);
}

void TremoloAutoPanPopOutView::resized() {
    auto b = getLocalBounds();
    auto scopeArea = b.removeFromTop(126).reduced(10, 8);
    scopeArea.removeFromTop(18);
    auto pillsArea = scopeArea.removeFromRight(118);
    tremoloPill_.setBounds(pillsArea.removeFromTop(34).reduced(0, 2));
    pillsArea.removeFromTop(6);
    autoPanPill_.setBounds(pillsArea.removeFromTop(34).reduced(0, 2));

    b.removeFromTop(8);
    auto row1 = b.removeFromTop(98).reduced(10, 8);
    row1.removeFromTop(18);
    const int r1W = row1.getWidth();
    syncToggle_.setBounds(row1.removeFromLeft(66).reduced(2, 16));
    auto rateOrDiv = row1.removeFromLeft(110).reduced(4, 0);
    rateKnob_.setBounds(rateOrDiv);
    divisionCombo_.setBounds(rateOrDiv.reduced(2, 12));
    waveformCombo_.setBounds(row1.removeFromLeft(120).reduced(4, 12));
    const int rem1 = (r1W - 296) / 2;
    shapeKnob_.setBounds(row1.removeFromLeft(rem1).reduced(4, 0));
    smoothKnob_.setBounds(row1.reduced(4, 0));

    b.removeFromTop(8);
    auto row2 = b.reduced(10, 8);
    row2.removeFromTop(18);
    const int knobW = 76;
    phaseKnob_.setBounds(row2.removeFromLeft(knobW).reduced(2, 0));
    amountKnob_.setBounds(row2.removeFromLeft(knobW).reduced(2, 0));
    offsetKnob_.setBounds(row2.removeFromLeft(knobW).reduced(2, 0));

    auto toggleCol = row2.removeFromLeft(124).reduced(4, 4);
    invertToggle_.setBounds(toggleCol.removeFromTop(28).reduced(0, 2));
    toggleCol.removeFromTop(4);
    bassMonoToggle_.setBounds(toggleCol.removeFromTop(28).reduced(0, 2));

    const int tailW = row2.getWidth() / 2;
    mixKnob_.setBounds(row2.removeFromLeft(tailW).reduced(2, 0));
    outputKnob_.setBounds(row2.reduced(2, 0));
}

} // namespace angeldaw
