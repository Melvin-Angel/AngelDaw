#include "ModulationSuiteUi.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
constexpr float kTwoPi = 6.28318530717958647692f;

void drawModulationVisualizer(juce::Graphics& g,
                              juce::Rectangle<float> bounds,
                              const ModulationSuiteDevice::UiTelemetry& t) {
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(bounds, 4.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 4.0f, 1.0f);

    auto inner = bounds.reduced(6.0f, 5.0f);
    const float w = inner.getWidth();
    const float h = inner.getHeight();
    const float midY = inner.getCentreY();

    g.setColour(Palette::border.withAlpha(0.45f));
    g.drawHorizontalLine(juce::roundToInt(midY), inner.getX(), inner.getRight());

    if (t.mode == 0) {
        // Chorus: draw 2/4/6 oscillating voice taps along 0..36 ms
        const int voices = std::clamp(t.voices, 2, 6);
        const float maxMs = 36.0f;
        const float basePhase = std::atan2(t.lfoL, 0.001f + std::sqrt(std::max(0.0f, 1.0f - t.lfoL * t.lfoL)));
        juce::ignoreUnused(basePhase);

        for (int v = 0; v < voices; ++v) {
            const float offsetFrac = static_cast<float>(v) / static_cast<float>(voices);
            const float modL = std::sin(std::asin(std::clamp(t.lfoL, -1.0f, 1.0f)) + kTwoPi * offsetFrac);
            const float modR = std::sin(std::asin(std::clamp(t.lfoR, -1.0f, 1.0f)) + kTwoPi * offsetFrac);

            const float msL = std::clamp(t.delayMs + modL * t.depth * 4.5f, 1.0f, maxMs);
            const float msR = std::clamp(t.delayMs + modR * t.depth * 4.5f, 1.0f, maxMs);

            const float xL = inner.getX() + (msL / maxMs) * w;
            const float xR = inner.getX() + (msR / maxMs) * w;

            g.setColour(Palette::accentTeal.withAlpha(0.85f));
            g.drawLine(xL, inner.getY() + 2.0f, xL, midY - 2.0f, 2.0f);
            g.fillEllipse(xL - 3.0f, midY - 6.0f, 6.0f, 6.0f);

            g.setColour(Palette::accentAmber.withAlpha(0.85f));
            g.drawLine(xR, midY + 2.0f, xR, inner.getBottom() - 2.0f, 2.0f);
            g.fillEllipse(xR - 3.0f, midY, 6.0f, 6.0f);
        }
    } else if (t.mode == 1) {
        // Flanger: live comb-filter magnitude response
        const float delaySecL = std::max(0.0001f, (t.delayMs * (0.5f + 0.45f * t.lfoL * t.depth)) * 0.001f);
        const float delaySecR = std::max(0.0001f, (t.delayMs * (0.5f + 0.45f * t.lfoR * t.depth)) * 0.001f);
        const float fb = std::clamp(t.feedback, -0.95f, 0.95f);

        auto drawComb = [&](float dSec, juce::Colour col) {
            juce::Path p;
            const int pts = 96;
            for (int i = 0; i < pts; ++i) {
                const float normX = static_cast<float>(i) / static_cast<float>(pts - 1);
                const float freq = 40.0f * std::pow(250.0f, normX); // 40 Hz .. 10 kHz
                const float omegaT = kTwoPi * freq * dSec;
                const float cosW = std::cos(omegaT);
                const float mag = 1.0f / std::sqrt(std::max(0.05f, 1.0f + fb * fb - 2.0f * fb * cosW));
                const float normY = std::clamp(mag / 3.0f, 0.05f, 0.95f);
                const float x = inner.getX() + normX * w;
                const float y = inner.getBottom() - normY * h;
                if (i == 0) p.startNewSubPath(x, y);
                else p.lineTo(x, y);
            }
            g.setColour(col);
            g.strokePath(p, juce::PathStrokeType(1.5f));
        };

        drawComb(delaySecR, Palette::accentAmber.withAlpha(0.8f));
        drawComb(delaySecL, Palette::accentTeal);

        if (t.throughZero) {
            g.setColour(Palette::accentTeal.withAlpha(0.9f));
            g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
            g.drawText("TZ", inner.reduced(2.0f), juce::Justification::topRight, false);
        }
    } else {
        // Phaser: all-pass notch positions across 20 Hz .. 20 kHz
        const int numNotches = std::max(1, t.stages / 2);
        const float octaves = t.range * t.depth * 2.5f;
        const float fL = std::clamp(t.centerFreq * std::pow(2.0f, t.lfoL * octaves), 30.0f, 18000.0f);
        const float fR = std::clamp(t.centerFreq * std::pow(2.0f, t.lfoR * octaves), 30.0f, 18000.0f);

        const float logMin = std::log10(20.0f);
        const float logMax = std::log10(20000.0f);

        auto drawNotches = [&](float baseFreq, float yTop, float yBot, juce::Colour col) {
            g.setColour(col);
            for (int n = 0; n < numNotches; ++n) {
                const float spread = (numNotches > 1)
                                         ? (static_cast<float>(n) - 0.5f * static_cast<float>(numNotches - 1)) * 0.55f
                                         : 0.0f;
                const float nf = std::clamp(baseFreq * std::pow(2.0f, spread), 25.0f, 19000.0f);
                const float normX = std::clamp((std::log10(nf) - logMin) / (logMax - logMin), 0.0f, 1.0f);
                const float x = inner.getX() + normX * w;
                g.drawLine(x, yTop, x, yBot, 2.0f);
                g.fillEllipse(x - 2.5f, 0.5f * (yTop + yBot) - 2.5f, 5.0f, 5.0f);
            }
        };

        drawNotches(fL, inner.getY() + 3.0f, midY - 2.0f, Palette::accentTeal);
        drawNotches(fR, midY + 2.0f, inner.getBottom() - 3.0f, Palette::accentAmber.withAlpha(0.85f));
    }
}
} // namespace

ModulationSuiteStripViz::ModulationSuiteStripViz(ModulationSuiteDevice& device)
    : device_(device) {}

void ModulationSuiteStripViz::paint(juce::Graphics& g) {
    drawModulationVisualizer(g, getLocalBounds().toFloat(), device_.getUiTelemetry());
}

ModulationSuitePopOutView::ModulationSuitePopOutView(std::shared_ptr<ModulationSuiteDevice> device)
    : device_(std::move(device)),
      syncToggle_(device_->getApvts(), "sync", "Sync", Palette::accentTeal),
      rateKnob_(device_->getApvts(), "rate", "Rate", Palette::accentTeal),
      divisionCombo_(device_->getApvts(), "division", "Division"),
      depthKnob_(device_->getApvts(), "depth", "Depth", Palette::accentTeal),
      feedbackKnob_(device_->getApvts(), "feedback", "Feedback", Palette::accentAmber),
      hpWetKnob_(device_->getApvts(), "hp_wet", "HP Wet", Palette::accentTeal),
      mixKnob_(device_->getApvts(), "mix", "Mix", Palette::accentTeal),
      outputKnob_(device_->getApvts(), "output_gain", "Output", Palette::accentTeal),
      chorusVoicesCombo_(device_->getApvts(), "chorus_voices", "Voices"),
      chorusDelayKnob_(device_->getApvts(), "chorus_delay", "Delay", Palette::accentTeal),
      widthKnob_(device_->getApvts(), "width", "Width", Palette::accentTeal),
      warmthKnob_(device_->getApvts(), "warmth", "Warmth", Palette::accentAmber),
      flangerDelayKnob_(device_->getApvts(), "flanger_delay", "Delay", Palette::accentTeal),
      throughZeroToggle_(device_->getApvts(), "through_zero", "Through-Zero", Palette::accentTeal),
      dampKnob_(device_->getApvts(), "damp", "Damp", Palette::accentAmber),
      phaserStagesCombo_(device_->getApvts(), "phaser_stages", "Stages"),
      centerFreqKnob_(device_->getApvts(), "center_freq", "Center Freq", Palette::accentTeal),
      rangeKnob_(device_->getApvts(), "range", "Range", Palette::accentTeal),
      stereoPhaseKnob_(device_->getApvts(), "stereo_phase", "Stereo Phase", Palette::accentAmber) {
    chorusTab_.onClick = [this]() { selectMode(0); };
    flangerTab_.onClick = [this]() { selectMode(1); };
    phaserTab_.onClick = [this]() { selectMode(2); };
    addAndMakeVisible(chorusTab_);
    addAndMakeVisible(flangerTab_);
    addAndMakeVisible(phaserTab_);

    addAndMakeVisible(syncToggle_);
    addAndMakeVisible(rateKnob_);
    addAndMakeVisible(divisionCombo_);
    addAndMakeVisible(depthKnob_);
    addAndMakeVisible(feedbackKnob_);
    addAndMakeVisible(hpWetKnob_);
    addAndMakeVisible(mixKnob_);
    addAndMakeVisible(outputKnob_);

    addAndMakeVisible(chorusVoicesCombo_);
    addAndMakeVisible(chorusDelayKnob_);
    addAndMakeVisible(widthKnob_);
    addAndMakeVisible(warmthKnob_);

    addAndMakeVisible(flangerDelayKnob_);
    addAndMakeVisible(throughZeroToggle_);
    addAndMakeVisible(dampKnob_);

    addAndMakeVisible(phaserStagesCombo_);
    addAndMakeVisible(centerFreqKnob_);
    addAndMakeVisible(rangeKnob_);
    addAndMakeVisible(stereoPhaseKnob_);

    setSize(600, 360);
    startTimerHz(30);
}

ModulationSuitePopOutView::~ModulationSuitePopOutView() {
    stopTimer();
}

void ModulationSuitePopOutView::selectMode(int modeIdx) {
    if (!device_) return;
    if (auto* p = device_->getApvts().getParameter("mode")) {
        p->beginChangeGesture();
        p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(modeIdx)));
        p->endChangeGesture();
    }
}

void ModulationSuitePopOutView::timerCallback() {
    if (!device_) return;
    telemetry_ = device_->getUiTelemetry();

    const int mode = static_cast<int>(std::lround(
        device_->getApvts().getRawParameterValue("mode")->load(std::memory_order_relaxed)));
    const bool syncOn = device_->getApvts().getRawParameterValue("sync")->load(std::memory_order_relaxed) >= 0.5f;

    rateKnob_.setVisible(!syncOn);
    divisionCombo_.setVisible(syncOn);

    auto styleTab = [](juce::TextButton& btn, bool active) {
        btn.setColour(juce::TextButton::buttonColourId,
                      active ? Palette::accentTeal.withAlpha(0.30f) : Palette::recessedBg);
        btn.setColour(juce::TextButton::textColourOffId,
                      active ? Palette::textPrimary : Palette::textMuted);
    };
    styleTab(chorusTab_, mode == 0);
    styleTab(flangerTab_, mode == 1);
    styleTab(phaserTab_, mode == 2);

    const bool isChorus = (mode == 0);
    const bool isFlanger = (mode == 1);
    const bool isPhaser = (mode == 2);

    chorusVoicesCombo_.setVisible(isChorus);
    chorusDelayKnob_.setVisible(isChorus);
    widthKnob_.setVisible(isChorus);
    warmthKnob_.setVisible(isChorus);

    flangerDelayKnob_.setVisible(isFlanger);
    throughZeroToggle_.setVisible(isFlanger);
    dampKnob_.setVisible(isFlanger);

    phaserStagesCombo_.setVisible(isPhaser);
    centerFreqKnob_.setVisible(isPhaser);
    rangeKnob_.setVisible(isPhaser);

    stereoPhaseKnob_.setVisible(isFlanger || isPhaser);

    repaint();
}

void ModulationSuitePopOutView::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat();
    b.removeFromTop(34.0f); // Mode tabs row

    auto vizCard = b.removeFromTop(114.0f);
    const char* vizTitle = (telemetry_.mode == 0)
                               ? "CHORUS VOICE TAPS"
                               : (telemetry_.mode == 1 ? "FLANGER COMB RESPONSE" : "PHASER ALL-PASS NOTCHES");
    drawNativeCard(g, vizCard, vizTitle, Palette::accentTeal);
    auto vizBounds = vizCard.reduced(10.0f, 8.0f);
    vizBounds.removeFromTop(18.0f);
    drawModulationVisualizer(g, vizBounds, telemetry_);

    b.removeFromTop(8.0f);
    auto modeCard = b.removeFromTop(98.0f);
    const char* modeTitle = (telemetry_.mode == 0)
                                ? "CHORUS ENGINE"
                                : (telemetry_.mode == 1 ? "FLANGER ENGINE" : "PHASER ENGINE");
    drawNativeCard(g, modeCard, modeTitle, Palette::accentTeal);

    b.removeFromTop(8.0f);
    drawNativeCard(g, b, "LFO, FEEDBACK & OUTPUT", Palette::accentAmber);
}

void ModulationSuitePopOutView::resized() {
    auto b = getLocalBounds();
    auto tabRow = b.removeFromTop(30);
    const int tabW = tabRow.getWidth() / 3;
    chorusTab_.setBounds(tabRow.removeFromLeft(tabW).reduced(2, 2));
    flangerTab_.setBounds(tabRow.removeFromLeft(tabW).reduced(2, 2));
    phaserTab_.setBounds(tabRow.reduced(2, 2));

    b.removeFromTop(4);
    b.removeFromTop(114); // Visualizer card
    b.removeFromTop(8);

    // Mode-specific row
    auto modeRow = b.removeFromTop(98).reduced(10, 8);
    modeRow.removeFromTop(18);
    const int slotW = modeRow.getWidth() / 4;

    // Chorus layout
    auto cArea = modeRow;
    chorusVoicesCombo_.setBounds(cArea.removeFromLeft(slotW).reduced(6, 12));
    chorusDelayKnob_.setBounds(cArea.removeFromLeft(slotW).reduced(4, 0));
    widthKnob_.setBounds(cArea.removeFromLeft(slotW).reduced(4, 0));
    warmthKnob_.setBounds(cArea.reduced(4, 0));

    // Flanger layout
    auto fArea = modeRow;
    flangerDelayKnob_.setBounds(fArea.removeFromLeft(slotW).reduced(4, 0));
    throughZeroToggle_.setBounds(fArea.removeFromLeft(slotW).reduced(6, 18));
    dampKnob_.setBounds(fArea.removeFromLeft(slotW).reduced(4, 0));
    auto sharedPhaseSlot = fArea.reduced(4, 0);

    // Phaser layout
    auto pArea = modeRow;
    phaserStagesCombo_.setBounds(pArea.removeFromLeft(slotW).reduced(6, 12));
    centerFreqKnob_.setBounds(pArea.removeFromLeft(slotW).reduced(4, 0));
    rangeKnob_.setBounds(pArea.removeFromLeft(slotW).reduced(4, 0));
    stereoPhaseKnob_.setBounds(sharedPhaseSlot);

    b.removeFromTop(8);
    auto sharedRow = b.reduced(10, 8);
    sharedRow.removeFromTop(18);
    syncToggle_.setBounds(sharedRow.removeFromLeft(60).reduced(2, 16));
    auto rateOrDiv = sharedRow.removeFromLeft(96).reduced(2, 0);
    rateKnob_.setBounds(rateOrDiv);
    divisionCombo_.setBounds(rateOrDiv.reduced(2, 12));

    const int remW = sharedRow.getWidth() / 5;
    depthKnob_.setBounds(sharedRow.removeFromLeft(remW).reduced(2, 0));
    feedbackKnob_.setBounds(sharedRow.removeFromLeft(remW).reduced(2, 0));
    hpWetKnob_.setBounds(sharedRow.removeFromLeft(remW).reduced(2, 0));
    mixKnob_.setBounds(sharedRow.removeFromLeft(remW).reduced(2, 0));
    outputKnob_.setBounds(sharedRow.reduced(2, 0));
}

} // namespace angeldaw
