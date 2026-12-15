#include "NoiseGateUi.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
void drawScrollingGateGraph(juce::Graphics& g,
                            juce::Rectangle<float> bounds,
                            NoiseGateDevice& device,
                            bool compact) {
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(bounds, compact ? 3.0f : 4.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(bounds.reduced(0.5f), compact ? 3.0f : 4.0f, 1.0f);

    auto inner = bounds.reduced(compact ? 4.0f : 8.0f);
    constexpr float kMinDb = -80.0f;
    constexpr float kMaxDb = 0.0f;
    auto dbToY = [&](float db) -> float {
        const float norm = std::clamp((db - kMinDb) / (kMaxDb - kMinDb), 0.0f, 1.0f);
        return inner.getBottom() - norm * inner.getHeight();
    };

    // Subtle dB grid lines
    if (!compact) {
        g.setColour(Palette::border.withAlpha(0.30f));
        for (int db = -60; db <= -12; db += 12) {
            const float gy = dbToY(static_cast<float>(db));
            g.drawHorizontalLine(juce::roundToInt(gy), inner.getX(), inner.getRight());
        }
    }

    const int n = NoiseGateDevice::kHistorySize;
    const int writeIdx = device.getHistoryWriteIndex();

    juce::Path inputFill;
    juce::Path gateLine;
    for (int i = 0; i < n; ++i) {
        const int idx = (writeIdx + i) & (n - 1);
        const float inDb = device.getInputHistoryDb(idx);
        const float gainDb = device.getGainHistoryDb(idx);
        const float x = inner.getX() + (static_cast<float>(i) / static_cast<float>(n - 1)) * inner.getWidth();
        const float yIn = dbToY(inDb);
        const float yGate = dbToY(std::max(kMinDb, gainDb));

        if (i == 0) {
            inputFill.startNewSubPath(x, inner.getBottom());
            inputFill.lineTo(x, yIn);
            gateLine.startNewSubPath(x, yGate);
        } else {
            inputFill.lineTo(x, yIn);
            gateLine.lineTo(x, yGate);
        }
    }
    inputFill.lineTo(inner.getRight(), inner.getBottom());
    inputFill.closeSubPath();

    // Shaded input level history
    g.setColour(Palette::accentTeal.withAlpha(0.28f));
    g.fillPath(inputFill);

    // Gate gain envelope line (amber when attenuating)
    g.setColour(Palette::accentAmber.withAlpha(0.85f));
    g.strokePath(gateLine, juce::PathStrokeType(compact ? 1.3f : 1.8f));

    // Threshold (teal dashed) & Return (dim dashed) lines
    auto& apvts = device.getApvts();
    const float threshDb = apvts.getRawParameterValue("threshold")->load(std::memory_order_relaxed);
    const float returnDb = apvts.getRawParameterValue("return_db")->load(std::memory_order_relaxed);
    const float closeDb = std::max(kMinDb, threshDb - returnDb);

    const float dashLengths[2] = { 4.0f, 3.0f };
    const float yThresh = dbToY(threshDb);
    g.setColour(Palette::accentTeal);
    g.drawDashedLine(juce::Line<float>(inner.getX(), yThresh, inner.getRight(), yThresh), dashLengths, 2, 1.2f);

    if (returnDb > 0.1f) {
        const float yClose = dbToY(closeDb);
        g.setColour(Palette::textMuted.withAlpha(0.65f));
        g.drawDashedLine(juce::Line<float>(inner.getX(), yClose, inner.getRight(), yClose), dashLengths, 2, 1.0f);
    }

    // Open/Closed LED indicator in top-right
    const bool open = device.isGateOpen();
    const float ledR = compact ? 3.5f : 4.5f;
    g.setColour(open ? Palette::accentTeal : Palette::accentAmber.withAlpha(0.45f));
    g.fillEllipse(inner.getRight() - ledR * 2.0f - 2.0f, inner.getY() + 2.0f, ledR * 2.0f, ledR * 2.0f);
}
} // namespace

void NoiseGatePopOutView::GateGraphCanvas::paint(juce::Graphics& g) {
    drawScrollingGateGraph(g, getLocalBounds().toFloat(), device_, false);
}

NoiseGatePopOutView::NoiseGatePopOutView(std::shared_ptr<NoiseGateDevice> device)
    : device_(std::move(device)),
      graphCanvas_(*device_) {
    addAndMakeVisible(graphCanvas_);

    statusBadge_.setText("CLOSED", juce::dontSendNotification);
    statusBadge_.setJustificationType(juce::Justification::centred);
    statusBadge_.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    statusBadge_.setColour(juce::Label::textColourId, Palette::accentAmber);
    addAndMakeVisible(statusBadge_);

    grLabel_.setText("0.0 dB", juce::dontSendNotification);
    grLabel_.setJustificationType(juce::Justification::centredRight);
    grLabel_.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    grLabel_.setColour(juce::Label::textColourId, Palette::textMuted);
    addAndMakeVisible(grLabel_);

    auto& apvts = device_->getApvts();
    const auto teal = Palette::accentTeal;
    const auto amber = Palette::accentAmber;

    threshKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "threshold", "THRESH", teal);
    returnKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "return_db", "RETURN", teal);
    floorKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "floor_db", "FLOOR", amber);
    attackKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "attack_ms", "ATTACK", amber);
    holdKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "hold_ms", "HOLD", amber);
    releaseKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "release_ms", "RELEASE", amber);
    lookaheadKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "lookahead_ms", "LOOKAHEAD", teal);
    flipBtn_ = std::make_unique<NativeParamToggle>(apvts, "flip", "FLIP", Palette::accentRed);

    scHpfKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "sc_hpf_hz", "SC HPF", teal);
    scLpfKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "sc_lpf_hz", "SC LPF", teal);
    scListenBtn_ = std::make_unique<NativeParamToggle>(apvts, "sc_listen", "SC LISTEN", amber);
    extScBtn_ = std::make_unique<NativeParamToggle>(apvts, "ext_sc", "EXT SC", teal);
    mixKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "mix", "MIX", teal);
    outputKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "output_gain", "OUTPUT", amber);

    for (auto* k : {threshKnob_.get(), returnKnob_.get(), floorKnob_.get(), attackKnob_.get(),
                    holdKnob_.get(), releaseKnob_.get(), lookaheadKnob_.get(),
                    scHpfKnob_.get(), scLpfKnob_.get(), mixKnob_.get(), outputKnob_.get()}) {
        addAndMakeVisible(*k);
    }
    addAndMakeVisible(*flipBtn_);
    addAndMakeVisible(*scListenBtn_);
    addAndMakeVisible(*extScBtn_);

    setSize(680, 400);
    startTimerHz(30);
}

NoiseGatePopOutView::~NoiseGatePopOutView() {
    stopTimer();
}

void NoiseGatePopOutView::timerCallback() {
    if (!device_) return;
    const bool open = device_->isGateOpen();
    statusBadge_.setText(open ? "OPEN" : "CLOSED", juce::dontSendNotification);
    statusBadge_.setColour(juce::Label::textColourId, open ? Palette::accentTeal : Palette::accentAmber);
    const float gr = device_->getCurrentGrDb();
    grLabel_.setText(gr > 0.1f ? ("-" + juce::String(gr, 1) + " dB") : "0.0 dB", juce::dontSendNotification);
    graphCanvas_.repaint();
}

void NoiseGatePopOutView::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat();
    drawNativeCard(g, b.reduced(2.0f), "NOISE GATE", Palette::accentTeal);
}

void NoiseGatePopOutView::resized() {
    auto b = getLocalBounds().reduced(10);
    b.removeFromTop(18); // Card title

    auto statusRow = b.removeFromTop(20);
    statusBadge_.setBounds(statusRow.removeFromLeft(72));
    grLabel_.setBounds(statusRow.removeFromRight(80));
    b.removeFromTop(4);

    // Top scrolling visualizer
    graphCanvas_.setBounds(b.removeFromTop(128));
    b.removeFromTop(10);

    // Row 1: Gate & Envelope (7 knobs + Flip toggle)
    auto row1 = b.removeFromTop(b.getHeight() / 2);
    auto flipArea = row1.removeFromRight(64).reduced(4, 24);
    flipBtn_->setBounds(flipArea);
    const int kw1 = row1.getWidth() / 7;
    threshKnob_->setBounds(row1.removeFromLeft(kw1));
    returnKnob_->setBounds(row1.removeFromLeft(kw1));
    floorKnob_->setBounds(row1.removeFromLeft(kw1));
    attackKnob_->setBounds(row1.removeFromLeft(kw1));
    holdKnob_->setBounds(row1.removeFromLeft(kw1));
    releaseKnob_->setBounds(row1.removeFromLeft(kw1));
    lookaheadKnob_->setBounds(row1);

    // Row 2: Sidechain & Output (4 knobs + 2 toggles)
    auto row2 = b;
    auto toggleCol = row2.removeFromRight(170);
    auto tLeft = toggleCol.removeFromLeft(82).reduced(4, 24);
    auto tRight = toggleCol.reduced(4, 24);
    scListenBtn_->setBounds(tLeft);
    extScBtn_->setBounds(tRight);

    const int kw2 = row2.getWidth() / 4;
    scHpfKnob_->setBounds(row2.removeFromLeft(kw2));
    scLpfKnob_->setBounds(row2.removeFromLeft(kw2));
    mixKnob_->setBounds(row2.removeFromLeft(kw2));
    outputKnob_->setBounds(row2);
}

void NoiseGateStripViz::paint(juce::Graphics& g) {
    drawScrollingGateGraph(g, getLocalBounds().toFloat(), device_, true);
}

} // namespace angeldaw
