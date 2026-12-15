#include "AutoFilterUi.h"
#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
float freqToNormX(float freqHz) noexcept {
    const float f = std::clamp(freqHz, 20.0f, 20000.0f);
    return (std::log10(f) - std::log10(20.0f)) / (std::log10(20000.0f) - std::log10(20.0f));
}

float normXToFreq(float normX) noexcept {
    const float t = std::clamp(normX, 0.0f, 1.0f);
    const float logMin = std::log10(20.0f);
    const float logMax = std::log10(20000.0f);
    return std::pow(10.0f, logMin + t * (logMax - logMin));
}

float dbToNormY(float db) noexcept {
    // Map -24 dB .. +24 dB -> 1.0 (bottom) .. 0.0 (top)
    return 1.0f - std::clamp((db + 24.0f) / 48.0f, 0.0f, 1.0f);
}

float resPctToNormY(float resPct) noexcept {
    return 1.0f - std::clamp(resPct / 100.0f, 0.0f, 1.0f);
}

float normYToResPct(float normY) noexcept {
    return (1.0f - std::clamp(normY, 0.0f, 1.0f)) * 100.0f;
}
} // namespace

AutoFilterPopOutView::AutoFilterPopOutView(std::shared_ptr<AutoFilterDevice> device)
    : device_(std::move(device)),
      filterTypeCombo_(device_->getApvts(), "filter_type", "Type"),
      cutoffKnob_(device_->getApvts(), "cutoff", "Cutoff", Palette::accentTeal),
      resonanceKnob_(device_->getApvts(), "resonance", "Res", Palette::accentTeal),
      driveKnob_(device_->getApvts(), "drive", "Drive", Palette::accentAmber),
      oversamplingToggle_(device_->getApvts(), "oversampling", "2x OS", Palette::accentTeal),
      lfoShapeCombo_(device_->getApvts(), "lfo_shape", "Shape"),
      lfoSyncToggle_(device_->getApvts(), "lfo_sync", "Sync", Palette::accentTeal),
      lfoSyncRateCombo_(device_->getApvts(), "lfo_rate_sync", "Rate"),
      lfoRateHzKnob_(device_->getApvts(), "lfo_rate_hz", "Rate", Palette::accentTeal),
      lfoDepthKnob_(device_->getApvts(), "lfo_depth", "Depth", Palette::accentTeal),
      lfoStereoPhaseKnob_(device_->getApvts(), "lfo_stereo_phase", "Phase", Palette::accentTeal),
      envAttackKnob_(device_->getApvts(), "env_attack", "Attack", Palette::accentTeal),
      envReleaseKnob_(device_->getApvts(), "env_release", "Release", Palette::accentTeal),
      envAmountKnob_(device_->getApvts(), "env_amount", "Amount", Palette::accentTeal),
      envSidechainToggle_(device_->getApvts(), "env_sidechain", "Sidechain", Palette::accentAmber),
      mixKnob_(device_->getApvts(), "mix", "Mix", Palette::accentTeal),
      outputKnob_(device_->getApvts(), "output_gain", "Output", Palette::accentTeal) {
    addAndMakeVisible(filterTypeCombo_);
    addAndMakeVisible(cutoffKnob_);
    addAndMakeVisible(resonanceKnob_);
    addAndMakeVisible(driveKnob_);
    addAndMakeVisible(oversamplingToggle_);

    addAndMakeVisible(lfoShapeCombo_);
    addAndMakeVisible(lfoSyncToggle_);
    addAndMakeVisible(lfoSyncRateCombo_);
    addAndMakeVisible(lfoRateHzKnob_);
    {
        const bool syncOn = device_->getApvts().getRawParameterValue("lfo_sync")->load() >= 0.5f;
        lfoSyncRateCombo_.setVisible(syncOn);
        lfoRateHzKnob_.setVisible(!syncOn);
    }
    addAndMakeVisible(lfoDepthKnob_);
    addAndMakeVisible(lfoStereoPhaseKnob_);

    addAndMakeVisible(envAttackKnob_);
    addAndMakeVisible(envReleaseKnob_);
    addAndMakeVisible(envAmountKnob_);
    addAndMakeVisible(envSidechainToggle_);

    addAndMakeVisible(mixKnob_);
    addAndMakeVisible(outputKnob_);

    setSize(680, 410);
    startTimerHz(30);
}

AutoFilterPopOutView::~AutoFilterPopOutView() {
    stopTimer();
}

juce::Rectangle<float> AutoFilterPopOutView::getCurveBounds() const noexcept {
    auto b = getLocalBounds().toFloat().reduced(8.0f);
    return b.removeFromTop(168.0f);
}

void AutoFilterPopOutView::timerCallback() {
    if (!device_) return;
    fftCanvas_.updateFromDevice(*device_);

    const bool syncOn = device_->getApvts().getRawParameterValue("lfo_sync")->load() >= 0.5f;
    lfoSyncRateCombo_.setVisible(syncOn);
    lfoRateHzKnob_.setVisible(!syncOn);

    repaint();
}

void AutoFilterPopOutView::mouseDown(const juce::MouseEvent& e) {
    const auto cb = getCurveBounds();
    if (cb.contains(e.position)) {
        draggingNode_ = true;
        updateParamsFromMouse(e.position);
    }
}

void AutoFilterPopOutView::mouseDrag(const juce::MouseEvent& e) {
    if (draggingNode_) {
        updateParamsFromMouse(e.position);
    }
}

void AutoFilterPopOutView::updateParamsFromMouse(juce::Point<float> pos) {
    if (!device_) return;
    const auto cb = getCurveBounds().reduced(6.0f);
    const float normX = std::clamp((pos.x - cb.getX()) / std::max(1.0f, cb.getWidth()), 0.0f, 1.0f);
    const float normY = std::clamp((pos.y - cb.getY()) / std::max(1.0f, cb.getHeight()), 0.0f, 1.0f);

    const float newCutoff = normXToFreq(normX);
    const float newRes = normYToResPct(normY);

    auto& apvts = device_->getApvts();
    if (auto* p = apvts.getParameter("cutoff")) {
        p->setValueNotifyingHost(p->convertTo0to1(newCutoff));
    }
    if (auto* p = apvts.getParameter("resonance")) {
        p->setValueNotifyingHost(p->convertTo0to1(newRes));
    }
}

void AutoFilterPopOutView::paint(juce::Graphics& g) {
    g.fillAll(Palette::canvasBg);

    const auto curveOuter = getCurveBounds();
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(curveOuter, 5.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(curveOuter.reduced(0.5f), 5.0f, 1.0f);

    const auto cb = curveOuter.reduced(6.0f);

    // Live FFT spectrum behind filter curve
    fftCanvas_.drawSpectrum(g, cb, Palette::textMuted.withAlpha(0.35f));

    // Frequency grid lines
    static constexpr float kGridFreqs[] = {50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f};
    static const char* kGridLabels[] = {"50", "100", "200", "500", "1k", "2k", "5k", "10k"};
    g.setFont(juce::FontOptions(9.5f));
    for (int i = 0; i < 8; ++i) {
        const float x = cb.getX() + freqToNormX(kGridFreqs[i]) * cb.getWidth();
        g.setColour(Palette::border.withAlpha(0.45f));
        g.drawVerticalLine(juce::roundToInt(x), cb.getY(), cb.getBottom());
        g.setColour(Palette::textMuted.withAlpha(0.75f));
        g.drawText(kGridLabels[i], static_cast<int>(x) + 2, static_cast<int>(cb.getBottom()) - 13,
                   28, 12, juce::Justification::left, false);
    }

    // 0 dB line
    const float zeroY = cb.getY() + dbToNormY(0.0f) * cb.getHeight();
    g.setColour(Palette::border.withAlpha(0.65f));
    g.drawHorizontalLine(juce::roundToInt(zeroY), cb.getX(), cb.getRight());

    if (device_) {
        auto& apvts = device_->getApvts();
        const auto filterType = static_cast<AutoFilterDevice::FilterType>(
            static_cast<int>(std::lround(apvts.getRawParameterValue("filter_type")->load())));
        const float cutoffHz = apvts.getRawParameterValue("cutoff")->load();
        const float resPct = apvts.getRawParameterValue("resonance")->load();
        const float modHzL = device_->getModulatedCutoffL();
        const float modHzR = device_->getModulatedCutoffR();
        const double sr = device_->getPreparedSampleRate();

        auto buildCurvePath = [&](float fc, juce::Path& path, juce::Path* fillPath) {
            constexpr int kPts = 140;
            for (int i = 0; i < kPts; ++i) {
                const float nx = static_cast<float>(i) / static_cast<float>(kPts - 1);
                const float f = normXToFreq(nx);
                const float db = AutoFilterDevice::computeFilterMagnitudeDb(filterType, f, fc, resPct, sr);
                const float x = cb.getX() + nx * cb.getWidth();
                const float y = cb.getY() + dbToNormY(db) * cb.getHeight();
                if (i == 0) {
                    path.startNewSubPath(x, y);
                    if (fillPath) {
                        fillPath->startNewSubPath(x, cb.getBottom());
                        fillPath->lineTo(x, y);
                    }
                } else {
                    path.lineTo(x, y);
                    if (fillPath) fillPath->lineTo(x, y);
                }
            }
            if (fillPath) {
                fillPath->lineTo(cb.getRight(), cb.getBottom());
                fillPath->closeSubPath();
            }
        };

        // Modulated ghost curve
        juce::Path modCurve;
        buildCurvePath(modHzL, modCurve, nullptr);
        g.setColour(Palette::accentTeal.withAlpha(0.32f));
        g.strokePath(modCurve, juce::PathStrokeType(1.5f));

        // Base filter curve + translucent fill
        juce::Path baseCurve, baseFill;
        buildCurvePath(cutoffHz, baseCurve, &baseFill);
        g.setColour(Palette::accentTeal.withAlpha(0.14f));
        g.fillPath(baseFill);
        g.setColour(Palette::accentTeal);
        g.strokePath(baseCurve, juce::PathStrokeType(2.0f));

        // Modulated ghost halo(s)
        const float nodeY = cb.getY() + resPctToNormY(resPct) * cb.getHeight();
        const float modXL = cb.getX() + freqToNormX(modHzL) * cb.getWidth();
        const float modXR = cb.getX() + freqToNormX(modHzR) * cb.getWidth();

        g.setColour(Palette::accentTeal.withAlpha(0.25f));
        g.fillEllipse(modXL - 11.0f, nodeY - 11.0f, 22.0f, 22.0f);
        g.setColour(Palette::accentTeal.withAlpha(0.55f));
        g.drawEllipse(modXL - 11.0f, nodeY - 11.0f, 22.0f, 22.0f, 1.25f);
        if (std::abs(modXR - modXL) > 2.0f) {
            g.setColour(Palette::accentAmber.withAlpha(0.45f));
            g.drawEllipse(modXR - 9.0f, nodeY - 9.0f, 18.0f, 18.0f, 1.25f);
        }

        // Draggable Cutoff / Res node
        const float nodeX = cb.getX() + freqToNormX(cutoffHz) * cb.getWidth();
        g.setColour(Palette::accentTeal);
        g.fillEllipse(nodeX - 5.5f, nodeY - 5.5f, 11.0f, 11.0f);
        g.setColour(Palette::textPrimary);
        g.drawEllipse(nodeX - 5.5f, nodeY - 5.5f, 11.0f, 11.0f, 1.5f);

        // Readout badge
        const juce::String freqText = (cutoffHz >= 1000.0f)
            ? juce::String(cutoffHz / 1000.0f, 2) + " kHz"
            : juce::String(cutoffHz, 0) + " Hz";
        g.setColour(Palette::textPrimary);
        g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        g.drawText(freqText + "  |  Res " + juce::String(resPct, 0) + "%",
                   cb.getX() + 4.0f, cb.getY() + 2.0f, 190.0f, 16.0f,
                   juce::Justification::centredLeft, false);
    }

    // Recessed cards below curve
    auto lower = getLocalBounds().toFloat().reduced(8.0f);
    lower.removeFromTop(176.0f);

    const float gap = 8.0f;
    const float w = lower.getWidth();
    const float wFilter = w * 0.31f;
    const float wLfo = w * 0.30f;
    const float wEnv = w * 0.24f;

    auto cardFilter = lower.removeFromLeft(wFilter);
    lower.removeFromLeft(gap);
    auto cardLfo = lower.removeFromLeft(wLfo);
    lower.removeFromLeft(gap);
    auto cardEnv = lower.removeFromLeft(wEnv);
    lower.removeFromLeft(gap);
    auto cardOut = lower;

    drawNativeCard(g, cardFilter, "FILTER & DRIVE", Palette::accentTeal);
    drawNativeCard(g, cardLfo, "LFO", Palette::accentTeal);
    drawNativeCard(g, cardEnv, "ENVELOPE", Palette::accentTeal);
    drawNativeCard(g, cardOut, "OUTPUT", Palette::accentTeal);
}

void AutoFilterPopOutView::resized() {
    auto lower = getLocalBounds().reduced(8);
    lower.removeFromTop(176);

    const int gap = 8;
    const int w = lower.getWidth();
    const int wFilter = static_cast<int>(w * 0.31f);
    const int wLfo = static_cast<int>(w * 0.30f);
    const int wEnv = static_cast<int>(w * 0.24f);

    auto cardFilter = lower.removeFromLeft(wFilter).reduced(8, 6);
    lower.removeFromLeft(gap);
    auto cardLfo = lower.removeFromLeft(wLfo).reduced(8, 6);
    lower.removeFromLeft(gap);
    auto cardEnv = lower.removeFromLeft(wEnv).reduced(8, 6);
    lower.removeFromLeft(gap);
    auto cardOut = lower.reduced(8, 6);

    // Card 1: FILTER & DRIVE
    cardFilter.removeFromTop(20);
    auto fTop = cardFilter.removeFromTop(36);
    filterTypeCombo_.setBounds(fTop.removeFromLeft(110));
    fTop.removeFromLeft(8);
    oversamplingToggle_.setBounds(fTop.removeFromTop(24).withTrimmedTop(8));
    cardFilter.removeFromTop(8);
    auto fKnobs = cardFilter;
    const int fkW = fKnobs.getWidth() / 3;
    cutoffKnob_.setBounds(fKnobs.removeFromLeft(fkW));
    resonanceKnob_.setBounds(fKnobs.removeFromLeft(fkW));
    driveKnob_.setBounds(fKnobs);

    // Card 2: LFO
    cardLfo.removeFromTop(20);
    auto lTop = cardLfo.removeFromTop(36);
    lfoShapeCombo_.setBounds(lTop.removeFromLeft(95));
    lTop.removeFromLeft(8);
    lfoSyncToggle_.setBounds(lTop.removeFromTop(24).withTrimmedTop(8));
    cardLfo.removeFromTop(8);
    auto lKnobs = cardLfo;
    const int lkW = lKnobs.getWidth() / 3;
    auto lRateSlot = lKnobs.removeFromLeft(lkW);
    lfoSyncRateCombo_.setBounds(lRateSlot.reduced(2, 16));
    lfoRateHzKnob_.setBounds(lRateSlot);
    lfoDepthKnob_.setBounds(lKnobs.removeFromLeft(lkW));
    lfoStereoPhaseKnob_.setBounds(lKnobs);

    // Card 3: ENVELOPE
    cardEnv.removeFromTop(20);
    auto eTop = cardEnv.removeFromTop(28);
    envSidechainToggle_.setBounds(eTop.reduced(16, 2));
    cardEnv.removeFromTop(10);
    auto eKnobs = cardEnv;
    const int ekW = eKnobs.getWidth() / 3;
    envAttackKnob_.setBounds(eKnobs.removeFromLeft(ekW));
    envReleaseKnob_.setBounds(eKnobs.removeFromLeft(ekW));
    envAmountKnob_.setBounds(eKnobs);

    // Card 4: OUTPUT
    cardOut.removeFromTop(24);
    const int okH = cardOut.getHeight() / 2;
    mixKnob_.setBounds(cardOut.removeFromTop(okH));
    outputKnob_.setBounds(cardOut);
}

// =============================================================================
// AutoFilterStripViz
// =============================================================================
AutoFilterStripViz::AutoFilterStripViz(AutoFilterDevice& device) : device_(device) {}

void AutoFilterStripViz::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat();
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(b, 4.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(b.reduced(0.5f), 4.0f, 1.0f);

    const auto inner = b.reduced(3.0f);
    auto& apvts = device_.getApvts();
    const auto filterType = static_cast<AutoFilterDevice::FilterType>(
        static_cast<int>(std::lround(apvts.getRawParameterValue("filter_type")->load())));
    const float cutoffHz = apvts.getRawParameterValue("cutoff")->load();
    const float resPct = apvts.getRawParameterValue("resonance")->load();
    const float modHz = device_.getModulatedCutoffL();
    const double sr = device_.getPreparedSampleRate();

    juce::Path curve;
    constexpr int kPts = 48;
    for (int i = 0; i < kPts; ++i) {
        const float nx = static_cast<float>(i) / static_cast<float>(kPts - 1);
        const float f = normXToFreq(nx);
        const float db = AutoFilterDevice::computeFilterMagnitudeDb(filterType, f, modHz, resPct, sr);
        const float x = inner.getX() + nx * inner.getWidth();
        const float y = inner.getY() + dbToNormY(db) * inner.getHeight();
        if (i == 0) curve.startNewSubPath(x, y);
        else curve.lineTo(x, y);
    }
    g.setColour(Palette::accentTeal);
    g.strokePath(curve, juce::PathStrokeType(1.5f));

    const float dotX = inner.getX() + freqToNormX(cutoffHz) * inner.getWidth();
    const float dotY = inner.getY() + resPctToNormY(resPct) * inner.getHeight();
    g.setColour(Palette::textPrimary);
    g.fillEllipse(dotX - 2.5f, dotY - 2.5f, 5.0f, 5.0f);
}

} // namespace angeldaw
