#include "MultiDelayUi.h"
#include "../../audio/native/devices/MultiDelayDevice.h"
#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
float getRawParam(const NativeDeviceBase& dev, const juce::String& id, float fallback) noexcept {
    if (auto* p = dev.getApvts().getRawParameterValue(id)) {
        return p->load(std::memory_order_relaxed);
    }
    return fallback;
}
} // namespace

// =============================================================================
// MultiDelayStripViz
// =============================================================================

MultiDelayStripViz::MultiDelayStripViz(NativeDeviceBase& device) : device_(device) {}

void MultiDelayStripViz::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat();
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(b, 4.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(b.reduced(0.5f), 4.0f, 1.0f);

    auto inner = b.reduced(4.0f);
    const int mode = static_cast<int>(std::lround(getRawParam(device_, "mode", 0.0f)));
    const float fb = std::clamp(getRawParam(device_, "feedback", 42.0f) * 0.01f, 0.0f, 1.0f);
    const float grDb = device_.getTelemetry().grDb;

    const juce::Colour tapCol = (mode == 1) ? Palette::accentAmber : Palette::accentTeal;
    const float midY = inner.getCentreY();
    g.setColour(Palette::border.withAlpha(0.4f));
    g.drawHorizontalLine(juce::roundToInt(midY), inner.getX(), inner.getRight());

    constexpr int kTaps = 8;
    const float stepX = (inner.getWidth() - 10.0f) / static_cast<float>(kTaps);
    float amp = 1.0f;
    for (int i = 0; i < kTaps; ++i) {
        const float x = inner.getX() + 4.0f + static_cast<float>(i) * stepX;
        const float h = std::max(3.0f, amp * (inner.getHeight() * 0.42f));
        const bool isLeft = (mode != 2) || ((i & 1) == 0);
        const float y = isLeft ? (midY - h) : midY;

        g.setColour(tapCol.withAlpha(0.35f + 0.65f * amp));
        g.fillRoundedRectangle(x, y, std::max(3.0f, stepX * 0.55f), h, 1.5f);
        amp *= std::max(0.25f, fb);
    }

    // Ducking GR bar on right edge
    if (grDb > 0.1f) {
        const float normGr = std::clamp(grDb / 18.0f, 0.0f, 1.0f);
        const float barH = inner.getHeight() * normGr;
        g.setColour(Palette::accentAmber);
        g.fillRoundedRectangle(inner.getRight() - 4.0f, inner.getY(), 3.0f, barH, 1.0f);
    }
}

// =============================================================================
// MultiDelayPopOutView
// =============================================================================

MultiDelayPopOutView::MultiDelayPopOutView(std::shared_ptr<NativeDeviceBase> device)
    : device_(std::move(device)) {
    static const char* kTabNames[3] = { "DIGITAL", "TAPE", "PING-PONG" };
    for (int i = 0; i < 3; ++i) {
        modeTabs_[static_cast<size_t>(i)].setButtonText(kTabNames[i]);
        modeTabs_[static_cast<size_t>(i)].setClickingTogglesState(false);
        modeTabs_[static_cast<size_t>(i)].onClick = [this, i]() { setModeIndex(i); };
        addAndMakeVisible(modeTabs_[static_cast<size_t>(i)]);
    }

    if (device_) {
        auto& apvts = device_->getApvts();
        syncToggle_   = std::make_unique<NativeParamToggle>(apvts, "sync", "SYNC", Palette::accentTeal);
        divisionCombo_ = std::make_unique<NativeParamCombo>(apvts, "division", "DIVISION");
        linkToggle_   = std::make_unique<NativeParamToggle>(apvts, "link_lr", "LINK L/R", Palette::accentTeal);

        timeLKnob_    = std::make_unique<NativeRotaryKnob>(apvts, "time_l", "TIME L", Palette::accentTeal);
        timeRKnob_    = std::make_unique<NativeRotaryKnob>(apvts, "time_r", "TIME R", Palette::accentTeal);
        offsetKnob_   = std::make_unique<NativeRotaryKnob>(apvts, "stereo_offset", "OFFSET", Palette::accentTeal);
        feedbackKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "feedback", "FEEDBACK", Palette::accentTeal);
        widthKnob_    = std::make_unique<NativeRotaryKnob>(apvts, "width", "WIDTH", Palette::accentTeal);
        wowKnob_      = std::make_unique<NativeRotaryKnob>(apvts, "wow_flutter", "WOW/FLUT", Palette::accentAmber);

        hpKnob_       = std::make_unique<NativeRotaryKnob>(apvts, "hp_freq", "HP", Palette::accentTeal);
        lpKnob_       = std::make_unique<NativeRotaryKnob>(apvts, "lp_freq", "LP", Palette::accentTeal);

        duckAmtKnob_    = std::make_unique<NativeRotaryKnob>(apvts, "duck_amount", "DUCK", Palette::accentAmber);
        duckThreshKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "duck_threshold", "THRESH", Palette::accentAmber);
        duckRelKnob_    = std::make_unique<NativeRotaryKnob>(apvts, "duck_release", "RELEASE", Palette::accentAmber);

        mixKnob_     = std::make_unique<NativeRotaryKnob>(apvts, "mix", "MIX", Palette::accentTeal);
        outGainKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "output_gain", "OUTPUT", Palette::accentTeal);

        addAndMakeVisible(*syncToggle_);
        addAndMakeVisible(*divisionCombo_);
        addAndMakeVisible(*linkToggle_);
        addAndMakeVisible(*timeLKnob_);
        addAndMakeVisible(*timeRKnob_);
        addAndMakeVisible(*offsetKnob_);
        addAndMakeVisible(*feedbackKnob_);
        addAndMakeVisible(*widthKnob_);
        addAndMakeVisible(*wowKnob_);
        addAndMakeVisible(*hpKnob_);
        addAndMakeVisible(*lpKnob_);
        addAndMakeVisible(*duckAmtKnob_);
        addAndMakeVisible(*duckThreshKnob_);
        addAndMakeVisible(*duckRelKnob_);
        addAndMakeVisible(duckGrMeter_);
        addAndMakeVisible(*mixKnob_);
        addAndMakeVisible(*outGainKnob_);
    }

    duckGrLabel_.setText("0.0 dB", juce::dontSendNotification);
    duckGrLabel_.setFont(juce::FontOptions(10.0f, juce::Font::bold));
    duckGrLabel_.setColour(juce::Label::textColourId, Palette::accentAmber);
    duckGrLabel_.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(duckGrLabel_);

    updateModeTabStates();
    setSize(700, 390);
    startTimerHz(30);
}

MultiDelayPopOutView::~MultiDelayPopOutView() {
    stopTimer();
}

void MultiDelayPopOutView::setModeIndex(int idx) {
    if (!device_) return;
    if (auto* p = device_->getApvts().getParameter("mode")) {
        p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(idx)));
    }
    updateModeTabStates();
    repaint();
}

void MultiDelayPopOutView::updateModeTabStates() {
    const int mode = device_ ? static_cast<int>(std::lround(getRawParam(*device_, "mode", 0.0f))) : 0;
    for (int i = 0; i < 3; ++i) {
        const bool active = (i == mode);
        const juce::Colour accent = (i == 1) ? Palette::accentAmber : Palette::accentTeal;
        modeTabs_[static_cast<size_t>(i)].setColour(
            juce::TextButton::buttonColourId, active ? accent.withAlpha(0.28f) : Palette::recessedBg);
        modeTabs_[static_cast<size_t>(i)].setColour(
            juce::TextButton::textColourOffId, active ? Palette::textPrimary : Palette::textMuted);
    }

    const bool sync = device_ ? (getRawParam(*device_, "sync", 1.0f) >= 0.5f) : true;
    const bool link = device_ ? (getRawParam(*device_, "link_lr", 1.0f) >= 0.5f) : true;
    if (divisionCombo_) divisionCombo_->setEnabled(sync);
    if (timeLKnob_)     timeLKnob_->setEnabled(!sync);
    if (timeRKnob_)     timeRKnob_->setEnabled(!sync && !link);
    if (wowKnob_)       wowKnob_->setEnabled(mode == 1);
}

void MultiDelayPopOutView::timerCallback() {
    if (!device_) return;
    updateModeTabStates();

    scopeCount_ = device_->copyScopeSamples(scopeBuf_.data(), static_cast<int>(scopeBuf_.size()));
    const float grDb = device_->getTelemetry().grDb;
    duckGrMeter_.setGainReductionDb(grDb);
    duckGrLabel_.setText("-" + juce::String(grDb, 1) + " dB", juce::dontSendNotification);
    repaint(displayBounds_);
}

void MultiDelayPopOutView::resized() {
    auto b = getLocalBounds().reduced(6);

    // Top row: Mode tabs
    auto tabRow = b.removeFromTop(26);
    const int tabW = 104;
    for (int i = 0; i < 3; ++i) {
        modeTabs_[static_cast<size_t>(i)].setBounds(tabRow.removeFromLeft(tabW));
        tabRow.removeFromLeft(6);
    }
    b.removeFromTop(6);

    // Live tap / decay display
    displayBounds_ = b.removeFromTop(92);
    b.removeFromTop(8);

    // Bottom cards: Top row (Timing + Filter) and Bottom row (Ducking + Output)
    auto midRow = b.removeFromTop(128);
    timingCard_ = midRow.removeFromLeft(static_cast<int>(midRow.getWidth() * 0.72f));
    midRow.removeFromLeft(8);
    filterCard_ = midRow;

    b.removeFromTop(8);
    auto botRow = b;
    duckCard_ = botRow.removeFromLeft(static_cast<int>(botRow.getWidth() * 0.64f));
    botRow.removeFromLeft(8);
    outputCard_ = botRow;

    // Layout Timing card
    {
        auto tc = timingCard_.reduced(8, 6);
        tc.removeFromTop(18);
        auto leftCol = tc.removeFromLeft(118);
        if (syncToggle_)    syncToggle_->setBounds(leftCol.removeFromTop(24));
        leftCol.removeFromTop(4);
        if (divisionCombo_) divisionCombo_->setBounds(leftCol.removeFromTop(34));
        leftCol.removeFromTop(4);
        if (linkToggle_)    linkToggle_->setBounds(leftCol.removeFromTop(22));

        tc.removeFromLeft(8);
        const int kw = tc.getWidth() / 6;
        if (timeLKnob_)    timeLKnob_->setBounds(tc.removeFromLeft(kw));
        if (timeRKnob_)    timeRKnob_->setBounds(tc.removeFromLeft(kw));
        if (offsetKnob_)   offsetKnob_->setBounds(tc.removeFromLeft(kw));
        if (feedbackKnob_) feedbackKnob_->setBounds(tc.removeFromLeft(kw));
        if (widthKnob_)    widthKnob_->setBounds(tc.removeFromLeft(kw));
        if (wowKnob_)      wowKnob_->setBounds(tc);
    }

    // Layout Filter card
    {
        auto fc = filterCard_.reduced(8, 6);
        fc.removeFromTop(18);
        const int kw = fc.getWidth() / 2;
        if (hpKnob_) hpKnob_->setBounds(fc.removeFromLeft(kw));
        if (lpKnob_) lpKnob_->setBounds(fc);
    }

    // Layout Auto-Ducking card
    {
        auto dc = duckCard_.reduced(8, 6);
        dc.removeFromTop(18);
        auto meterCol = dc.removeFromRight(58);
        duckGrLabel_.setBounds(meterCol.removeFromBottom(14));
        duckGrMeter_.setBounds(meterCol.reduced(16, 2));

        dc.removeFromRight(6);
        const int kw = dc.getWidth() / 3;
        if (duckAmtKnob_)    duckAmtKnob_->setBounds(dc.removeFromLeft(kw));
        if (duckThreshKnob_) duckThreshKnob_->setBounds(dc.removeFromLeft(kw));
        if (duckRelKnob_)    duckRelKnob_->setBounds(dc);
    }

    // Layout Output card
    {
        auto oc = outputCard_.reduced(8, 6);
        oc.removeFromTop(18);
        const int kw = oc.getWidth() / 2;
        if (mixKnob_)     mixKnob_->setBounds(oc.removeFromLeft(kw));
        if (outGainKnob_) outGainKnob_->setBounds(oc);
    }
}

void MultiDelayPopOutView::paint(juce::Graphics& g) {
    g.fillAll(Palette::canvasBg);

    // Live tap / decay display
    auto db = displayBounds_.toFloat();
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(db, 5.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(db.reduced(0.5f), 5.0f, 1.0f);

    if (device_) {
        auto inner = db.reduced(10.0f, 8.0f);
        const int mode = static_cast<int>(std::lround(getRawParam(*device_, "mode", 0.0f)));
        const float fb = std::clamp(getRawParam(*device_, "feedback", 42.0f) * 0.01f, 0.0f, 1.1f);
        const float hp = getRawParam(*device_, "hp_freq", 120.0f);
        const float lp = getRawParam(*device_, "lp_freq", 8000.0f);
        const float grDb = device_->getTelemetry().grDb;
        const float duckScale = std::pow(10.0f, -grDb / 20.0f);

        float msL = getRawParam(*device_, "time_l", 350.0f);
        float msR = getRawParam(*device_, "time_r", 350.0f);
        if (auto* md = dynamic_cast<MultiDelayDevice*>(device_.get())) {
            msL = md->getLastDelayMsL();
            msR = md->getLastDelayMsR();
        }

        const juce::Colour accent = (mode == 1) ? Palette::accentAmber : Palette::accentTeal;
        const float midY = inner.getCentreY();

        g.setColour(Palette::border.withAlpha(0.45f));
        g.drawHorizontalLine(juce::roundToInt(midY), inner.getX(), inner.getRight());

        // Draw live wet scope trace behind taps
        if (scopeCount_ > 1) {
            juce::Path p;
            for (int i = 0; i < scopeCount_; ++i) {
                const float x = inner.getX() + (static_cast<float>(i) / static_cast<float>(scopeCount_ - 1)) * inner.getWidth();
                const float y = midY - std::clamp(scopeBuf_[static_cast<size_t>(i)], -1.0f, 1.0f) * (inner.getHeight() * 0.38f);
                if (i == 0) p.startNewSubPath(x, y);
                else p.lineTo(x, y);
            }
            g.setColour(accent.withAlpha(0.28f));
            g.strokePath(p, juce::PathStrokeType(1.3f));
        }

        // Draw rhythmic L/R tap decay bars
        constexpr int kTaps = 12;
        const float slotW = inner.getWidth() / static_cast<float>(kTaps);
        float amp = 1.0f;
        for (int i = 0; i < kTaps; ++i) {
            const float x = inner.getX() + static_cast<float>(i) * slotW + 6.0f;
            const float barH = std::max(3.0f, amp * duckScale * (inner.getHeight() * 0.40f));
            const bool isLeft = (mode == 2) ? ((i & 1) == 0) : true;
            const bool isRight = (mode == 2) ? ((i & 1) == 1) : true;

            g.setColour(accent.withAlpha(0.35f + 0.65f * std::min(1.0f, amp)));
            if (isLeft) {
                g.fillRoundedRectangle(x, midY - barH, 6.0f, barH, 2.0f);
            }
            if (isRight) {
                g.fillRoundedRectangle(x + (mode == 2 ? 0.0f : 8.0f), midY, 6.0f, barH, 2.0f);
            }
            amp *= std::min(0.95f, fb);
        }

        // Top-right status readout
        g.setColour(Palette::textMuted);
        g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
        const juce::String info = "L " + juce::String(msL, 0) + " ms  |  R " + juce::String(msR, 0)
            + " ms  |  HP " + juce::String(hp, 0) + " Hz  |  LP " + juce::String(lp, 0) + " Hz";
        g.drawText(info, inner.removeFromTop(14.0f), juce::Justification::topRight, true);
    }

    drawNativeCard(g, timingCard_.toFloat(), "TIMING & CHARACTER", Palette::accentTeal);
    drawNativeCard(g, filterCard_.toFloat(), "PRE & FEEDBACK FILTER", Palette::accentTeal);
    drawNativeCard(g, duckCard_.toFloat(), "AUTO-DUCKING (DRY / SIDECHAIN)", Palette::accentAmber);
    drawNativeCard(g, outputCard_.toFloat(), "OUTPUT", Palette::accentTeal);
}

} // namespace angeldaw
