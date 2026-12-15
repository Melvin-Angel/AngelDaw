#include "MultiCompUi.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
float evalTransferDb(float inDb, float threshDb, float ratio, float kneeDb) noexcept {
    const float safeRatio = std::max(1.01f, ratio);
    const float slope = 1.0f - (1.0f / safeRatio);
    const float halfKnee = std::max(0.0f, kneeDb) * 0.5f;
    const float diff = inDb - threshDb;
    float gr = 0.0f;
    if (halfKnee <= 0.001f) {
        gr = (diff > 0.0f) ? (diff * slope) : 0.0f;
    } else if (diff > -halfKnee && diff < halfKnee) {
        const float x = diff + halfKnee;
        gr = slope * (x * x) / (4.0f * halfKnee);
    } else if (diff >= halfKnee) {
        gr = diff * slope;
    }
    return inDb - gr;
}
} // namespace

void MultiCompPopOutView::TransferCurveCanvas::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat();
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(b, 4.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(b.reduced(0.5f), 4.0f, 1.0f);

    auto inner = b.reduced(8.0f);
    // Subtle dB grid (-48 to 0 dB)
    g.setColour(Palette::border.withAlpha(0.35f));
    for (int db = -36; db <= -12; db += 12) {
        const float norm = (static_cast<float>(db) + 48.0f) / 48.0f;
        const float gx = inner.getX() + norm * inner.getWidth();
        const float gy = inner.getBottom() - norm * inner.getHeight();
        g.drawVerticalLine(juce::roundToInt(gx), inner.getY(), inner.getBottom());
        g.drawHorizontalLine(juce::roundToInt(gy), inner.getX(), inner.getRight());
    }

    // Unity 1:1 reference line
    g.setColour(Palette::border.withAlpha(0.6f));
    g.drawLine(inner.getX(), inner.getBottom(), inner.getRight(), inner.getY(), 1.0f);

    auto& apvts = device_.getApvts();
    const float thresh = apvts.getRawParameterValue("threshold")->load(std::memory_order_relaxed);
    float ratio = apvts.getRawParameterValue("ratio")->load(std::memory_order_relaxed);
    float knee = apvts.getRawParameterValue("knee")->load(std::memory_order_relaxed);
    const int mode = static_cast<int>(std::lround(apvts.getRawParameterValue("mode")->load(std::memory_order_relaxed)));
    const bool allBtns = apvts.getRawParameterValue("all_buttons")->load(std::memory_order_relaxed) > 0.5f;

    if (mode == 1 && allBtns) {
        ratio = std::max(ratio, 14.0f);
        knee = std::min(knee, 1.5f);
    } else if (mode == 2) {
        knee = std::max(knee, 6.0f);
    } else if (mode == 3) {
        knee = std::max(knee, 4.0f);
    }

    juce::Path curve;
    constexpr int kPts = 64;
    for (int i = 0; i < kPts; ++i) {
        const float normX = static_cast<float>(i) / static_cast<float>(kPts - 1);
        const float inDb = -48.0f + normX * 48.0f;
        const float outDb = std::clamp(evalTransferDb(inDb, thresh, ratio, knee), -48.0f, 0.0f);
        const float normY = (outDb + 48.0f) / 48.0f;
        const float x = inner.getX() + normX * inner.getWidth();
        const float y = inner.getBottom() - normY * inner.getHeight();
        if (i == 0) curve.startNewSubPath(x, y);
        else curve.lineTo(x, y);
    }
    g.setColour(Palette::accentAmber);
    g.strokePath(curve, juce::PathStrokeType(2.0f));

    // Live input detector dot
    const float detDb = std::clamp(device_.getDetectorLevelDb(), -48.0f, 0.0f);
    const float detOutDb = std::clamp(evalTransferDb(detDb, thresh, ratio, knee), -48.0f, 0.0f);
    const float dotX = inner.getX() + ((detDb + 48.0f) / 48.0f) * inner.getWidth();
    const float dotY = inner.getBottom() - ((detOutDb + 48.0f) / 48.0f) * inner.getHeight();
    g.setColour(Palette::accentTeal);
    g.fillEllipse(dotX - 4.0f, dotY - 4.0f, 8.0f, 8.0f);
}

MultiCompPopOutView::MultiCompPopOutView(std::shared_ptr<MultiCompDevice> device)
    : device_(std::move(device)),
      curveCanvas_(*device_) {
    auto setupTab = [this](juce::TextButton& btn, int idx) {
        btn.setClickingTogglesState(false);
        btn.onClick = [this, idx]() { selectMode(idx); };
        addAndMakeVisible(btn);
    };
    setupTab(vcaTab_, 0);
    setupTab(fetTab_, 1);
    setupTab(optoTab_, 2);
    setupTab(electroTab_, 3);

    addAndMakeVisible(curveCanvas_);
    addAndMakeVisible(grMeter_);

    grLabel_.setText("0.0 dB", juce::dontSendNotification);
    grLabel_.setJustificationType(juce::Justification::centred);
    grLabel_.setFont(juce::FontOptions(10.5f, juce::Font::bold));
    grLabel_.setColour(juce::Label::textColourId, Palette::accentAmber);
    addAndMakeVisible(grLabel_);

    auto& apvts = device_->getApvts();
    const auto amber = Palette::accentAmber;
    const auto teal = Palette::accentTeal;

    threshKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "threshold", "THRESH", amber);
    ratioKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "ratio", "RATIO", amber);
    attackKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "attack", "ATTACK", amber);
    releaseKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "release", "RELEASE", amber);
    kneeKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "knee", "KNEE", amber);
    gateKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "gate_thresh", "GATE", teal);
    makeupKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "makeup", "MAKEUP", amber);
    scHpfKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "sc_hpf", "SC HPF", teal);
    lookaheadKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "lookahead", "LOOKAHEAD", teal);
    mixKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "mix", "MIX", teal);
    outputKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "output_gain", "OUTPUT", amber);

    for (auto* k : {threshKnob_.get(), ratioKnob_.get(), attackKnob_.get(), releaseKnob_.get(),
                    kneeKnob_.get(), gateKnob_.get(), makeupKnob_.get(), scHpfKnob_.get(),
                    lookaheadKnob_.get(), mixKnob_.get(), outputKnob_.get()}) {
        addAndMakeVisible(*k);
    }

    autoGainBtn_ = std::make_unique<NativeParamToggle>(apvts, "auto_gain", "AUTO GAIN", amber);
    extScBtn_ = std::make_unique<NativeParamToggle>(apvts, "ext_sc", "EXT SC", teal);
    allButtonsBtn_ = std::make_unique<NativeParamToggle>(apvts, "all_buttons", "ALL-BTNS", Palette::accentRed);
    arcBtn_ = std::make_unique<NativeParamToggle>(apvts, "arc_release", "ARC", amber);
    ceilingBtn_ = std::make_unique<NativeParamToggle>(apvts, "ceiling_limit", "CEILING", Palette::accentRed);
    addAndMakeVisible(*autoGainBtn_);
    addAndMakeVisible(*extScBtn_);
    addAndMakeVisible(*allButtonsBtn_);
    addAndMakeVisible(*arcBtn_);
    addAndMakeVisible(*ceilingBtn_);

    syncModeButtons();
    setSize(650, 326);
    startTimerHz(30);
}

MultiCompPopOutView::~MultiCompPopOutView() {
    stopTimer();
}

void MultiCompPopOutView::selectMode(int modeIdx) {
    if (!device_) return;
    if (auto* p = device_->getApvts().getParameter("mode")) {
        p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(modeIdx)));
    }
    syncModeButtons();
}

void MultiCompPopOutView::syncModeButtons() {
    if (!device_) return;
    const int mode = static_cast<int>(std::lround(
        device_->getApvts().getRawParameterValue("mode")->load(std::memory_order_relaxed)));

    auto styleTab = [mode](juce::TextButton& btn, int idx) {
        const bool active = (mode == idx);
        btn.setColour(juce::TextButton::buttonColourId, active ? Palette::accentAmber.withAlpha(0.28f) : Palette::recessedBg);
        btn.setColour(juce::TextButton::textColourOffId, active ? Palette::textPrimary : Palette::textMuted);
    };
    styleTab(vcaTab_, 0);
    styleTab(fetTab_, 1);
    styleTab(optoTab_, 2);
    styleTab(electroTab_, 3);
    allButtonsBtn_->setEnabled(mode == 1);
    allButtonsBtn_->setAlpha(mode == 1 ? 1.0f : 0.45f);
}

void MultiCompPopOutView::timerCallback() {
    if (!device_) return;
    syncModeButtons();
    const float gr = device_->getCurrentGrDb();
    grMeter_.setGainReductionDb(gr);
    grLabel_.setText("-" + juce::String(gr, 1) + " dB", juce::dontSendNotification);
    curveCanvas_.repaint();
}

void MultiCompPopOutView::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat();
    drawNativeCard(g, b.reduced(2.0f), "MULTI-TOPOLOGY DYNAMICS", Palette::accentAmber);
}

void MultiCompPopOutView::resized() {
    auto b = getLocalBounds().reduced(10);
    b.removeFromTop(18); // Card title

    auto topBar = b.removeFromTop(26);
    vcaTab_.setBounds(topBar.removeFromLeft(52));
    topBar.removeFromLeft(4);
    fetTab_.setBounds(topBar.removeFromLeft(52));
    topBar.removeFromLeft(4);
    optoTab_.setBounds(topBar.removeFromLeft(56));
    topBar.removeFromLeft(4);
    electroTab_.setBounds(topBar.removeFromLeft(72));

    topBar.removeFromLeft(10);
    ceilingBtn_->setBounds(topBar.removeFromRight(66));
    topBar.removeFromRight(4);
    arcBtn_->setBounds(topBar.removeFromRight(48));
    topBar.removeFromRight(4);
    allButtonsBtn_->setBounds(topBar.removeFromRight(72));
    topBar.removeFromRight(4);
    extScBtn_->setBounds(topBar.removeFromRight(60));
    topBar.removeFromRight(4);
    autoGainBtn_->setBounds(topBar.removeFromRight(76));

    b.removeFromTop(8);

    auto mainRow = b;
    auto leftArea = mainRow.removeFromLeft(205);
    auto grCol = leftArea.removeFromRight(46);
    grLabel_.setBounds(grCol.removeFromBottom(18));
    grMeter_.setBounds(grCol.reduced(8, 2));
    leftArea.removeFromRight(6);
    curveCanvas_.setBounds(leftArea);

    mainRow.removeFromLeft(10);

    // Row 1: 6 knobs (THRESH, RATIO, ATTACK, RELEASE, KNEE, GATE)
    // Row 2: 5 knobs (MAKEUP, SC HPF, LOOKAHEAD, MIX, OUTPUT)
    auto row1 = mainRow.removeFromTop(mainRow.getHeight() / 2);
    auto row2 = mainRow;

    const int kw1 = row1.getWidth() / 6;
    threshKnob_->setBounds(row1.removeFromLeft(kw1));
    ratioKnob_->setBounds(row1.removeFromLeft(kw1));
    attackKnob_->setBounds(row1.removeFromLeft(kw1));
    releaseKnob_->setBounds(row1.removeFromLeft(kw1));
    kneeKnob_->setBounds(row1.removeFromLeft(kw1));
    gateKnob_->setBounds(row1);

    const int kw2 = row2.getWidth() / 5;
    makeupKnob_->setBounds(row2.removeFromLeft(kw2));
    scHpfKnob_->setBounds(row2.removeFromLeft(kw2));
    lookaheadKnob_->setBounds(row2.removeFromLeft(kw2));
    mixKnob_->setBounds(row2.removeFromLeft(kw2));
    outputKnob_->setBounds(row2);
}

void MultiCompStripViz::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat();
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(b, 3.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(b.reduced(0.5f), 3.0f, 1.0f);

    const float gr = device_.getCurrentGrDb();
    const float norm = std::clamp(gr / 24.0f, 0.0f, 1.0f);
    auto inner = b.reduced(3.0f);

    // Top-down GR bar on the right
    auto bar = inner.removeFromRight(12.0f);
    g.setColour(Palette::panelBg);
    g.fillRect(bar);
    if (norm > 0.01f) {
        g.setColour(Palette::accentAmber);
        g.fillRect(bar.getX(), bar.getY(), bar.getWidth(), bar.getHeight() * norm);
    }

    // Topology badge + GR readout
    const int mode = static_cast<int>(std::lround(
        device_.getApvts().getRawParameterValue("mode")->load(std::memory_order_relaxed)));
    const char* modeStr = (mode == 1) ? "FET" : (mode == 2 ? "OPTO" : (mode == 3 ? "ELECTRO" : "VCA"));
    g.setColour(Palette::textMuted);
    g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
    g.drawText(modeStr, inner.removeFromTop(14.0f), juce::Justification::centredLeft, false);

    g.setColour(Palette::accentAmber);
    g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    g.drawText("-" + juce::String(gr, 1) + " dB", inner, juce::Justification::centredLeft, false);
}

} // namespace angeldaw
