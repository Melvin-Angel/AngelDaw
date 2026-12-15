#include "DrumBussUi.h"
#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
float gainToMeterNorm(float linearPeak) noexcept {
    const float db = juce::Decibels::gainToDecibels(std::max(linearPeak, 1e-5f), -60.0f);
    return std::clamp((db + 60.0f) / 60.0f, 0.0f, 1.0f);
}
} // namespace

DrumBussPopOutView::DrumBussPopOutView(std::shared_ptr<DrumBussDevice> device)
    : device_(std::move(device)),
      driveKnob_(device_->getApvts(), "drive_amount", "Drive", Palette::accentAmber),
      driveTypeCombo_(device_->getApvts(), "drive_type", "Curve"),
      crunchKnob_(device_->getApvts(), "crunch", "Crunch", Palette::accentAmber),
      dampKnob_(device_->getApvts(), "damp_hz", "Damp", Palette::accentAmber),
      transientsKnob_(device_->getApvts(), "transients", "Transients", Palette::accentAmber),
      attackKnob_(device_->getApvts(), "trans_attack", "Attack", Palette::accentAmber),
      sustainKnob_(device_->getApvts(), "trans_sustain", "Sustain", Palette::accentAmber),
      boomLevelKnob_(device_->getApvts(), "boom_level", "Boom", Palette::accentAmber),
      boomDecayKnob_(device_->getApvts(), "boom_decay", "Decay", Palette::accentAmber),
      boomFreqKnob_(device_->getApvts(), "boom_freq", "Freq", Palette::accentAmber),
      keyLockToggle_(device_->getApvts(), "boom_key_lock", "Lock Key", Palette::accentTeal),
      boomOctaveCombo_(device_->getApvts(), "boom_octave", "Octave"),
      mixKnob_(device_->getApvts(), "mix", "Mix", Palette::accentAmber),
      outputKnob_(device_->getApvts(), "output_gain", "Output", Palette::accentAmber) {
    addAndMakeVisible(driveKnob_);
    addAndMakeVisible(driveTypeCombo_);
    addAndMakeVisible(crunchKnob_);
    addAndMakeVisible(dampKnob_);

    addAndMakeVisible(transientsKnob_);
    addAndMakeVisible(attackKnob_);
    addAndMakeVisible(sustainKnob_);

    addAndMakeVisible(boomLevelKnob_);
    addAndMakeVisible(boomDecayKnob_);
    addAndMakeVisible(boomFreqKnob_);
    addAndMakeVisible(keyLockToggle_);
    addAndMakeVisible(boomOctaveCombo_);

    boomBadgeLabel_.setJustificationType(juce::Justification::centred);
    boomBadgeLabel_.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    boomBadgeLabel_.setColour(juce::Label::textColourId, Palette::accentTeal);
    addAndMakeVisible(boomBadgeLabel_);

    addAndMakeVisible(mixKnob_);
    addAndMakeVisible(outputKnob_);
    addAndMakeVisible(grMeter_);

    setSize(700, 290);
    startTimerHz(30);
}

DrumBussPopOutView::~DrumBussPopOutView() {
    stopTimer();
}

void DrumBussPopOutView::timerCallback() {
    if (!device_) return;
    const auto telem = device_->getTelemetry();
    grMeter_.setGainReductionDb(telem.grDb);

    dispOutL_ = (telem.outPeakL > dispOutL_) ? telem.outPeakL : (dispOutL_ * 0.84f + telem.outPeakL * 0.16f);
    dispOutR_ = (telem.outPeakR > dispOutR_) ? telem.outPeakR : (dispOutR_ * 0.84f + telem.outPeakR * 0.16f);

    const bool keyLock = device_->getApvts().getRawParameterValue("boom_key_lock")->load() >= 0.5f;
    boomFreqKnob_.setEnabled(!keyLock);
    boomFreqKnob_.setAlpha(keyLock ? 0.45f : 1.0f);
    boomOctaveCombo_.setEnabled(keyLock);
    boomOctaveCombo_.setAlpha(keyLock ? 1.0f : 0.45f);

    const float hz = device_->getActiveBoomFreqHz();
    if (keyLock) {
        static const char* kNotes[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        const int root = ((device_->getActiveBoomKeyMidi() % 12) + 12) % 12;
        boomBadgeLabel_.setColour(juce::Label::textColourId, Palette::accentTeal);
        boomBadgeLabel_.setText(
            "KEY " + juce::String(kNotes[root]) + " (" + juce::String(hz, 1) + " Hz)",
            juce::dontSendNotification);
    } else {
        boomBadgeLabel_.setColour(juce::Label::textColourId, Palette::accentAmber);
        boomBadgeLabel_.setText(juce::String(hz, 1) + " Hz", juce::dontSendNotification);
    }

    repaint();
}

void DrumBussPopOutView::paint(juce::Graphics& g) {
    g.fillAll(Palette::canvasBg);

    auto b = getLocalBounds().toFloat().reduced(8.0f);
    const float gap = 8.0f;
    const float w = b.getWidth();
    const float wDrive = w * 0.28f;
    const float wTrans = w * 0.23f;
    const float wBoom = w * 0.29f;

    auto cardDrive = b.removeFromLeft(wDrive);
    b.removeFromLeft(gap);
    auto cardTrans = b.removeFromLeft(wTrans);
    b.removeFromLeft(gap);
    auto cardBoom = b.removeFromLeft(wBoom);
    b.removeFromLeft(gap);
    auto cardOut = b;

    drawNativeCard(g, cardDrive, "DRIVE", Palette::accentAmber);
    drawNativeCard(g, cardTrans, "TRANSIENTS", Palette::accentAmber);
    drawNativeCard(g, cardBoom, "BOOM", Palette::accentAmber);
    drawNativeCard(g, cardOut, "OUTPUT", Palette::accentAmber);

    // Draw stereo output peak meters inside OUTPUT card
    if (!outMeterBounds_.isEmpty()) {
        g.setColour(Palette::recessedBg);
        g.fillRoundedRectangle(outMeterBounds_, 3.0f);
        g.setColour(Palette::border);
        g.drawRoundedRectangle(outMeterBounds_.reduced(0.5f), 3.0f, 1.0f);

        auto inner = outMeterBounds_.reduced(3.0f);
        const float barW = (inner.getWidth() - 2.0f) * 0.5f;
        const float normL = gainToMeterNorm(dispOutL_);
        const float normR = gainToMeterNorm(dispOutR_);

        auto drawBar = [&](float x, float norm) {
            const float h = inner.getHeight() * norm;
            g.setColour(norm > 0.92f ? Palette::accentRed : Palette::accentGreen);
            g.fillRoundedRectangle(x, inner.getBottom() - h, barW, h, 1.5f);
        };
        drawBar(inner.getX(), normL);
        drawBar(inner.getX() + barW + 2.0f, normR);
    }
}

void DrumBussPopOutView::resized() {
    auto b = getLocalBounds().reduced(8);
    const int gap = 8;
    const int w = b.getWidth();
    const int wDrive = static_cast<int>(w * 0.28f);
    const int wTrans = static_cast<int>(w * 0.23f);
    const int wBoom = static_cast<int>(w * 0.29f);

    auto cardDrive = b.removeFromLeft(wDrive).reduced(8, 6);
    b.removeFromLeft(gap);
    auto cardTrans = b.removeFromLeft(wTrans).reduced(8, 6);
    b.removeFromLeft(gap);
    auto cardBoom = b.removeFromLeft(wBoom).reduced(8, 6);
    b.removeFromLeft(gap);
    auto cardOut = b.reduced(8, 6);

    // DRIVE card
    cardDrive.removeFromTop(22);
    auto dRow1 = cardDrive.removeFromTop(cardDrive.getHeight() / 2);
    driveKnob_.setBounds(dRow1.removeFromLeft(dRow1.getWidth() / 2));
    driveTypeCombo_.setBounds(dRow1.reduced(2, 22));
    auto dRow2 = cardDrive;
    crunchKnob_.setBounds(dRow2.removeFromLeft(dRow2.getWidth() / 2));
    dampKnob_.setBounds(dRow2);

    // TRANSIENTS card
    cardTrans.removeFromTop(22);
    auto tTop = cardTrans.removeFromTop(cardTrans.getHeight() / 2);
    transientsKnob_.setBounds(tTop.withSizeKeepingCentre(82, tTop.getHeight()));
    auto tBot = cardTrans;
    attackKnob_.setBounds(tBot.removeFromLeft(tBot.getWidth() / 2));
    sustainKnob_.setBounds(tBot);

    // BOOM card
    cardBoom.removeFromTop(20);
    auto bBadgeRow = cardBoom.removeFromTop(22);
    keyLockToggle_.setBounds(bBadgeRow.removeFromLeft(76));
    bBadgeRow.removeFromLeft(4);
    boomBadgeLabel_.setBounds(bBadgeRow);
    cardBoom.removeFromTop(4);
    auto bMid = cardBoom.removeFromTop(92);
    const int bkW = bMid.getWidth() / 3;
    boomLevelKnob_.setBounds(bMid.removeFromLeft(bkW));
    boomDecayKnob_.setBounds(bMid.removeFromLeft(bkW));
    boomFreqKnob_.setBounds(bMid);
    cardBoom.removeFromTop(6);
    boomOctaveCombo_.setBounds(cardBoom.removeFromTop(34));

    // OUTPUT card
    cardOut.removeFromTop(22);
    auto meterArea = cardOut.removeFromRight(36);
    grMeter_.setBounds(meterArea.removeFromLeft(14).reduced(0, 4));
    meterArea.removeFromLeft(4);
    outMeterBounds_ = meterArea.reduced(0, 4).toFloat();
    cardOut.removeFromRight(6);
    const int okH = cardOut.getHeight() / 2;
    mixKnob_.setBounds(cardOut.removeFromTop(okH));
    outputKnob_.setBounds(cardOut);
}

// =============================================================================
// DrumBussStripViz
// =============================================================================
DrumBussStripViz::DrumBussStripViz(DrumBussDevice& device) : device_(device) {}

void DrumBussStripViz::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat();
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(b, 4.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(b.reduced(0.5f), 4.0f, 1.0f);

    const auto telem = device_.getTelemetry();
    dispL_ = (telem.outPeakL > dispL_) ? telem.outPeakL : (dispL_ * 0.84f + telem.outPeakL * 0.16f);
    dispR_ = (telem.outPeakR > dispR_) ? telem.outPeakR : (dispR_ * 0.84f + telem.outPeakR * 0.16f);
    dispGr_ = (telem.grDb > dispGr_) ? telem.grDb : (dispGr_ * 0.84f + telem.grDb * 0.16f);

    auto inner = b.reduced(5.0f, 4.0f);
    const float rowH = (inner.getHeight() - 4.0f) / 3.0f;

    auto drawHorizBar = [&](float y, float norm, juce::Colour col) {
        g.setColour(Palette::cardBg);
        g.fillRoundedRectangle(inner.getX(), y, inner.getWidth(), rowH, 1.5f);
        const float w = inner.getWidth() * std::clamp(norm, 0.0f, 1.0f);
        if (w > 1.0f) {
            g.setColour(col);
            g.fillRoundedRectangle(inner.getX(), y, w, rowH, 1.5f);
        }
    };

    const float nL = gainToMeterNorm(dispL_);
    const float nR = gainToMeterNorm(dispR_);
    const float nGr = std::clamp(dispGr_ / 24.0f, 0.0f, 1.0f);

    drawHorizBar(inner.getY(), nL, nL > 0.92f ? Palette::accentRed : Palette::accentGreen);
    drawHorizBar(inner.getY() + rowH + 2.0f, nR, nR > 0.92f ? Palette::accentRed : Palette::accentGreen);
    drawHorizBar(inner.getY() + (rowH + 2.0f) * 2.0f, nGr, Palette::accentAmber);
}

} // namespace angeldaw
