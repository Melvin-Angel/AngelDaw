#include "TruePeakLimiterUi.h"

#include <algorithm>
#include <array>

namespace angeldaw {

void TruePeakLimiterPopOutView::GrHistoryCanvas::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat();
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(b, 4.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(b.reduced(0.5f), 4.0f, 1.0f);

    auto inner = b.reduced(6.0f);
    const float ceilDb = device_.getApvts().getRawParameterValue("ceiling")->load(std::memory_order_relaxed);
    // Map 0..-18 dB top-to-bottom
    const float ceilNorm = std::clamp(-ceilDb / 18.0f, 0.0f, 1.0f);
    const float ceilY = inner.getY() + ceilNorm * inner.getHeight();

    // True-Peak Ceiling line
    g.setColour(Palette::accentRed.withAlpha(0.85f));
    g.drawHorizontalLine(juce::roundToInt(ceilY), inner.getX(), inner.getRight());
    g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    g.drawText("CEIL " + juce::String(ceilDb, 2) + " dBTP",
               inner.getX() + 4.0f, ceilY + 2.0f, 120.0f, 12.0f,
               juce::Justification::centredLeft, false);

    // Scrolling GR waveform history
    std::array<float, TruePeakLimiterDevice::kGrHistorySize> hist{};
    const int n = device_.copyGrHistory(hist.data(), TruePeakLimiterDevice::kGrHistorySize);
    if (n < 2) return;

    juce::Path grPath;
    juce::Path fillPath;
    fillPath.startNewSubPath(inner.getX(), inner.getY());

    for (int i = 0; i < n; ++i) {
        const float normX = static_cast<float>(i) / static_cast<float>(n - 1);
        const float grNorm = std::clamp(hist[static_cast<size_t>(i)] / 18.0f, 0.0f, 1.0f);
        const float x = inner.getX() + normX * inner.getWidth();
        const float y = inner.getY() + grNorm * inner.getHeight();
        if (i == 0) grPath.startNewSubPath(x, y);
        else grPath.lineTo(x, y);
        fillPath.lineTo(x, y);
    }
    fillPath.lineTo(inner.getRight(), inner.getY());
    fillPath.closeSubPath();

    g.setColour(Palette::accentAmber.withAlpha(0.22f));
    g.fillPath(fillPath);
    g.setColour(Palette::accentAmber);
    g.strokePath(grPath, juce::PathStrokeType(1.75f));
}

TruePeakLimiterPopOutView::TruePeakLimiterPopOutView(std::shared_ptr<TruePeakLimiterDevice> device)
    : device_(std::move(device)),
      historyCanvas_(*device_) {
    addAndMakeVisible(historyCanvas_);

    auto setupReadout = [this](juce::Label& lbl, juce::Colour col) {
        lbl.setJustificationType(juce::Justification::centred);
        lbl.setFont(juce::FontOptions(12.0f, juce::Font::bold));
        lbl.setColour(juce::Label::textColourId, col);
        addAndMakeVisible(lbl);
    };
    setupReadout(lufsLabel_, Palette::accentTeal);
    setupReadout(dbtpLabel_, Palette::textPrimary);
    setupReadout(grLabel_, Palette::accentAmber);

    auto& apvts = device_->getApvts();
    gainKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "gain", "GAIN", Palette::accentAmber);
    ceilingKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "ceiling", "CEILING", Palette::accentRed);
    releaseKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "release", "RELEASE", Palette::accentAmber);
    lookaheadKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "lookahead", "LOOKAHEAD", Palette::accentTeal);
    stereoLinkKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "stereo_link", "LINK", Palette::accentTeal);

    for (auto* k : {gainKnob_.get(), ceilingKnob_.get(), releaseKnob_.get(),
                    lookaheadKnob_.get(), stereoLinkKnob_.get()}) {
        addAndMakeVisible(*k);
    }

    modeCombo_ = std::make_unique<NativeParamCombo>(apvts, "mode", "MODE");
    autoRelBtn_ = std::make_unique<NativeParamToggle>(apvts, "auto_release", "AUTO REL", Palette::accentAmber);
    tp4xBtn_ = std::make_unique<NativeParamToggle>(apvts, "true_peak_4x", "4x TP", Palette::accentTeal);
    deltaBtn_ = std::make_unique<NativeParamToggle>(apvts, "delta", "DELTA", Palette::accentRed);

    addAndMakeVisible(*modeCombo_);
    addAndMakeVisible(*autoRelBtn_);
    addAndMakeVisible(*tp4xBtn_);
    addAndMakeVisible(*deltaBtn_);

    setSize(580, 330);
    startTimerHz(30);
}

TruePeakLimiterPopOutView::~TruePeakLimiterPopOutView() {
    stopTimer();
}

void TruePeakLimiterPopOutView::timerCallback() {
    if (!device_) return;
    lufsLabel_.setText("ST: " + juce::String(device_->getShortTermLufs(), 1) + " LUFS", juce::dontSendNotification);
    dbtpLabel_.setText("TP: " + juce::String(device_->getTruePeakDbtp(), 1) + " dBTP", juce::dontSendNotification);
    grLabel_.setText("GR: -" + juce::String(device_->getCurrentGrDb(), 1) + " dB", juce::dontSendNotification);
    historyCanvas_.repaint();
}

void TruePeakLimiterPopOutView::paint(juce::Graphics& g) {
    drawNativeCard(g, getLocalBounds().toFloat().reduced(2.0f), "TRUE PEAK BRICKWALL LIMITER", Palette::accentAmber);
}

void TruePeakLimiterPopOutView::resized() {
    auto b = getLocalBounds().reduced(10);
    b.removeFromTop(18);

    // Top row: scrolling GR waveform + readouts
    auto topArea = b.removeFromTop(120);
    auto readoutCol = topArea.removeFromRight(130);
    lufsLabel_.setBounds(readoutCol.removeFromTop(36));
    dbtpLabel_.setBounds(readoutCol.removeFromTop(36));
    grLabel_.setBounds(readoutCol);
    topArea.removeFromRight(8);
    historyCanvas_.setBounds(topArea);

    b.removeFromTop(10);

    // Bottom area: Big Gain & Ceiling dials on left, secondary knobs & toggles on right
    auto bigDials = b.removeFromLeft(220);
    gainKnob_->setBounds(bigDials.removeFromLeft(110));
    ceilingKnob_->setBounds(bigDials);

    b.removeFromLeft(10);
    auto rightTop = b.removeFromTop(88);
    const int skW = rightTop.getWidth() / 3;
    releaseKnob_->setBounds(rightTop.removeFromLeft(skW));
    lookaheadKnob_->setBounds(rightTop.removeFromLeft(skW));
    stereoLinkKnob_->setBounds(rightTop);

    b.removeFromTop(6);
    auto rightBot = b.removeFromTop(36);
    modeCombo_->setBounds(rightBot.removeFromLeft(120));
    rightBot.removeFromLeft(8);
    const int btnW = (rightBot.getWidth() - 12) / 3;
    autoRelBtn_->setBounds(rightBot.removeFromLeft(btnW));
    rightBot.removeFromLeft(6);
    tp4xBtn_->setBounds(rightBot.removeFromLeft(btnW));
    rightBot.removeFromLeft(6);
    deltaBtn_->setBounds(rightBot);
}

void TruePeakLimiterStripViz::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat();
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(b, 3.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(b.reduced(0.5f), 3.0f, 1.0f);

    auto inner = b.reduced(3.0f);
    std::array<float, TruePeakLimiterDevice::kGrHistorySize> hist{};
    const int n = device_.copyGrHistory(hist.data(), TruePeakLimiterDevice::kGrHistorySize);
    if (n >= 2) {
        juce::Path p;
        for (int i = 0; i < n; ++i) {
            const float x = inner.getX() + (static_cast<float>(i) / static_cast<float>(n - 1)) * inner.getWidth();
            const float y = inner.getY() + std::clamp(hist[static_cast<size_t>(i)] / 18.0f, 0.0f, 1.0f) * inner.getHeight();
            if (i == 0) p.startNewSubPath(x, y);
            else p.lineTo(x, y);
        }
        g.setColour(Palette::accentAmber);
        g.strokePath(p, juce::PathStrokeType(1.3f));
    }

    g.setColour(Palette::textPrimary);
    g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    g.drawText(juce::String(device_.getTruePeakDbtp(), 1) + " dBTP",
               inner.removeFromBottom(12.0f), juce::Justification::centredRight, false);
}

} // namespace angeldaw
