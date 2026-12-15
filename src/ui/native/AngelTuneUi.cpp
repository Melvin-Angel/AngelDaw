#include "AngelTuneUi.h"
#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
juce::String noteNameOnly(int midi) {
    static constexpr const char* kNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return kNames[((midi % 12) + 12) % 12];
}
} // namespace

// =============================================================================
// AngelTuneStripViz
// =============================================================================
AngelTuneStripViz::AngelTuneStripViz(AngelTuneDevice& device)
    : device_(device) {}

void AngelTuneStripViz::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(b, 4.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(b, 4.0f, 1.0f);

    const auto tel = device_.getTuneTelemetry();
    const float midX = b.getCentreX();

    // Cents deflection bar (-100 .. +100 cents)
    auto meterBar = b.reduced(8.0f, 4.0f).removeFromBottom(12.0f);
    g.setColour(Palette::panelBg);
    g.fillRoundedRectangle(meterBar, 3.0f);
    g.setColour(Palette::border);
    g.drawVerticalLine(static_cast<int>(midX), meterBar.getY(), meterBar.getBottom());

    if (tel.isVoiced) {
        const float norm = std::clamp(tel.correctionCents / 100.0f, -1.0f, 1.0f);
        const float fillX = midX + norm * (meterBar.getWidth() * 0.45f);
        const float x0 = std::min(midX, fillX);
        const float w = std::max(2.0f, std::abs(fillX - midX));
        g.setColour(Palette::accentTeal);
        g.fillRoundedRectangle(x0, meterBar.getY() + 2.0f, w, meterBar.getHeight() - 4.0f, 2.0f);
    }

    // Detected -> Target note readout
    const juce::String noteTxt = tel.isVoiced
        ? (noteNameOnly(juce::roundToInt(tel.detectedMidi)) + " -> " + noteNameOnly(juce::roundToInt(tel.targetMidi)))
        : (noteNameOnly(tel.activeKeyRoot) + " | IDLE");
    g.setColour(tel.isVoiced ? Palette::accentTeal : Palette::textMuted);
    g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    g.drawText(noteTxt, b.reduced(6.0f, 4.0f).withTrimmedBottom(14.0f), juce::Justification::centred, false);
}

// =============================================================================
// AngelTunePopOutView
// =============================================================================
AngelTunePopOutView::AngelTunePopOutView(std::shared_ptr<AngelTuneDevice> device)
    : device_(std::move(device)),
      followKeyToggle_(device_->getApvts(), "follow_project_key", "Follow Key", Palette::accentTeal),
      keyCombo_(device_->getApvts(), "key_root", "Key"),
      scaleCombo_(device_->getApvts(), "scale_type", "Scale"),
      retuneKnob_(device_->getApvts(), "retune_ms", "Retune", Palette::accentTeal),
      flexKnob_(device_->getApvts(), "flex_tune", "Flex-Tune", Palette::accentTeal),
      humanizeKnob_(device_->getApvts(), "humanize", "Humanize", Palette::accentTeal),
      smoothKnob_(device_->getApvts(), "smoothing", "Smoothing", Palette::accentTeal),
      formantKnob_(device_->getApvts(), "formant_st", "Formant", Palette::accentAmber),
      preserveFormantsToggle_(device_->getApvts(), "preserve_formants", "Preserve", Palette::accentAmber),
      octaveCombo_(device_->getApvts(), "octave", "Octave"),
      transposeKnob_(device_->getApvts(), "transpose", "Transpose", Palette::accentAmber),
      detuneKnob_(device_->getApvts(), "detune", "Detune", Palette::accentTeal),
      mixKnob_(device_->getApvts(), "mix", "Mix", Palette::accentTeal),
      gainKnob_(device_->getApvts(), "output_gain", "Output", Palette::accentTeal) {

    addAndMakeVisible(followKeyToggle_);
    addAndMakeVisible(keyCombo_);
    addAndMakeVisible(scaleCombo_);

    lowLatBtn_.onClick = [this]() {
        if (auto* p = device_->getApvts().getParameter("quality_mode")) {
            p->setValueNotifyingHost(0.0f);
        }
    };
    stdQualBtn_.onClick = [this]() {
        if (auto* p = device_->getApvts().getParameter("quality_mode")) {
            p->setValueNotifyingHost(1.0f);
        }
    };
    addAndMakeVisible(lowLatBtn_);
    addAndMakeVisible(stdQualBtn_);

    latencyLabel_.setFont(juce::FontOptions(10.5f, juce::Font::bold));
    latencyLabel_.setColour(juce::Label::textColourId, Palette::accentAmber);
    latencyLabel_.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(latencyLabel_);

    static constexpr const char* kNoteNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    for (int i = 0; i < 12; ++i) {
        noteButtons_[static_cast<size_t>(i)] = std::make_unique<NativeParamToggle>(
            device_->getApvts(), "note_" + juce::String(i), kNoteNames[i], Palette::accentTeal);
        addAndMakeVisible(*noteButtons_[static_cast<size_t>(i)]);
    }

    addAndMakeVisible(retuneKnob_);
    addAndMakeVisible(flexKnob_);
    addAndMakeVisible(humanizeKnob_);
    addAndMakeVisible(smoothKnob_);

    addAndMakeVisible(formantKnob_);
    addAndMakeVisible(preserveFormantsToggle_);
    addAndMakeVisible(octaveCombo_);
    addAndMakeVisible(transposeKnob_);

    addAndMakeVisible(detuneKnob_);
    addAndMakeVisible(mixKnob_);
    addAndMakeVisible(gainKnob_);

    setSize(780, 460);
    startTimerHz(30);
}

AngelTunePopOutView::~AngelTunePopOutView() {
    stopTimer();
}

juce::String AngelTunePopOutView::midiToNoteStr(float midi) {
    static constexpr const char* kNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int n = std::clamp(juce::roundToInt(midi), 0, 127);
    return juce::String(kNames[n % 12]) + juce::String((n / 12) - 2);
}

void AngelTunePopOutView::timerCallback() {
    if (!device_) return;
    const bool follow = device_->getApvts().getRawParameterValue("follow_project_key")->load() >= 0.5f;
    keyCombo_.setEnabled(!follow);
    scaleCombo_.setEnabled(!follow);

    const int qMode = static_cast<int>(device_->getApvts().getRawParameterValue("quality_mode")->load());
    lowLatBtn_.setColour(juce::TextButton::buttonColourId, qMode == 0 ? Palette::accentTeal.withAlpha(0.28f) : Palette::recessedBg);
    lowLatBtn_.setColour(juce::TextButton::textColourOffId, qMode == 0 ? Palette::accentTeal : Palette::textMuted);
    stdQualBtn_.setColour(juce::TextButton::buttonColourId, qMode == 1 ? Palette::accentTeal.withAlpha(0.28f) : Palette::recessedBg);
    stdQualBtn_.setColour(juce::TextButton::textColourOffId, qMode == 1 ? Palette::accentTeal : Palette::textMuted);

    const auto tel = device_->getTuneTelemetry();
    latencyLabel_.setText("PDC: " + juce::String(tel.latencyMs, 1) + " ms", juce::dontSendNotification);
    repaint(traceBounds_);
}

void AngelTunePopOutView::paint(juce::Graphics& g) {
    g.fillAll(Palette::canvasBg);

    auto topBar = getLocalBounds().removeFromTop(44).toFloat();
    g.setColour(Palette::panelBg);
    g.fillRoundedRectangle(topBar.reduced(4.0f, 2.0f), 6.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(topBar.reduced(4.0f, 2.0f), 6.0f, 1.0f);

    // Live scrolling pitch trace
    if (!traceBounds_.isEmpty()) {
        auto tb = traceBounds_.toFloat();
        g.setColour(Palette::recessedBg);
        g.fillRoundedRectangle(tb, 6.0f);
        g.setColour(Palette::border);
        g.drawRoundedRectangle(tb, 6.0f, 1.0f);

        // Draw piano pitch gridlines (C3=48 .. C6=84)
        constexpr float minMidi = 48.0f;
        constexpr float maxMidi = 84.0f;
        for (int m = 48; m <= 84; ++m) {
            const float norm = (static_cast<float>(m) - minMidi) / (maxMidi - minMidi);
            const float y = tb.getBottom() - 6.0f - norm * (tb.getHeight() - 12.0f);
            g.setColour((m % 12 == 0) ? Palette::border.withAlpha(0.65f) : Palette::border.withAlpha(0.20f));
            g.drawHorizontalLine(static_cast<int>(y), tb.getX() + 4.0f, tb.getRight() - 4.0f);
        }

        const int count = device_ ? device_->copyPitchTrace(traceCache_.data(), AngelTuneDevice::kTraceSize) : 0;
        if (count > 2) {
            juce::Path rawPath, corrPath;
            bool rawStarted = false, corrStarted = false;
            for (int i = 0; i < count; ++i) {
                const auto& s = traceCache_[static_cast<size_t>(i)];
                if (!s.voiced) {
                    rawStarted = false;
                    corrStarted = false;
                    continue;
                }
                const float x = tb.getX() + 6.0f + (tb.getWidth() - 12.0f) * static_cast<float>(i) / static_cast<float>(count - 1);
                const float yRaw = tb.getBottom() - 6.0f - std::clamp((s.rawMidi - minMidi) / (maxMidi - minMidi), 0.0f, 1.0f) * (tb.getHeight() - 12.0f);
                const float yCor = tb.getBottom() - 6.0f - std::clamp((s.correctedMidi - minMidi) / (maxMidi - minMidi), 0.0f, 1.0f) * (tb.getHeight() - 12.0f);

                if (!rawStarted) { rawPath.startNewSubPath(x, yRaw); rawStarted = true; }
                else rawPath.lineTo(x, yRaw);

                if (!corrStarted) { corrPath.startNewSubPath(x, yCor); corrStarted = true; }
                else corrPath.lineTo(x, yCor);
            }
            g.setColour(Palette::textMuted.withAlpha(0.65f));
            g.strokePath(rawPath, juce::PathStrokeType(1.4f));
            g.setColour(Palette::accentTeal);
            g.strokePath(corrPath, juce::PathStrokeType(2.2f));
        }

        const auto tel = device_ ? device_->getTuneTelemetry() : AngelTuneDevice::TuneTelemetry{};
        g.setColour(tel.isVoiced ? Palette::accentTeal : Palette::textMuted);
        g.setFont(juce::FontOptions(11.5f, juce::Font::bold));
        const juce::String status = tel.isVoiced
            ? (midiToNoteStr(tel.detectedMidi) + " -> " + midiToNoteStr(tel.targetMidi) + " (" + juce::String(tel.correctionCents, 0) + " ct)")
            : "Waiting for vocal input...";
        g.drawText(status, tb.reduced(10, 6), juce::Justification::topLeft, false);
    }

    // Bottom 3 card frames
    auto bot = getLocalBounds().removeFromBottom(146).reduced(8);
    const int gap = 8;
    const int w1 = (bot.getWidth() - gap * 2) * 4 / 11;
    const int w2 = (bot.getWidth() - gap * 2) * 4 / 11;
    auto c1 = bot.removeFromLeft(w1).toFloat();
    bot.removeFromLeft(gap);
    auto c2 = bot.removeFromLeft(w2).toFloat();
    bot.removeFromLeft(gap);
    auto c3 = bot.toFloat();

    auto drawCard = [&](juce::Rectangle<float> r, const char* title) {
        g.setColour(Palette::panelBg);
        g.fillRoundedRectangle(r, 6.0f);
        g.setColour(Palette::border);
        g.drawRoundedRectangle(r, 6.0f, 1.0f);
        g.setColour(Palette::accentTeal);
        g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
        g.drawText(title, r.reduced(8, 4).removeFromTop(14), juce::Justification::centredLeft, false);
    };
    drawCard(c1, "TUNING");
    drawCard(c2, "TIMBRE");
    drawCard(c3, "OUTPUT");
}

void AngelTunePopOutView::resized() {
    auto b = getLocalBounds();
    auto topBar = b.removeFromTop(44).reduced(10, 6);

    followKeyToggle_.setBounds(topBar.removeFromLeft(90).reduced(0, 3));
    topBar.removeFromLeft(6);
    keyCombo_.setBounds(topBar.removeFromLeft(66));
    topBar.removeFromLeft(4);
    scaleCombo_.setBounds(topBar.removeFromLeft(130));
    topBar.removeFromLeft(12);
    lowLatBtn_.setBounds(topBar.removeFromLeft(96).reduced(0, 2));
    topBar.removeFromLeft(4);
    stdQualBtn_.setBounds(topBar.removeFromLeft(88).reduced(0, 2));
    latencyLabel_.setBounds(topBar);

    auto bot = b.removeFromBottom(146).reduced(8);
    auto noteBar = b.removeFromBottom(32).reduced(8, 2);
    const int nw = noteBar.getWidth() / 12;
    for (int i = 0; i < 12; ++i) {
        noteButtons_[static_cast<size_t>(i)]->setBounds(noteBar.removeFromLeft(nw).reduced(1));
    }

    traceBounds_ = b.reduced(8, 4);

    // Bottom 3 cards
    const int gap = 8;
    const int w1 = (bot.getWidth() - gap * 2) * 4 / 11;
    const int w2 = (bot.getWidth() - gap * 2) * 4 / 11;
    auto c1 = bot.removeFromLeft(w1).reduced(6, 6).withTrimmedTop(16);
    bot.removeFromLeft(gap);
    auto c2 = bot.removeFromLeft(w2).reduced(6, 6).withTrimmedTop(16);
    bot.removeFromLeft(gap);
    auto c3 = bot.reduced(6, 6).withTrimmedTop(16);

    const int k1 = c1.getWidth() / 4;
    retuneKnob_.setBounds(c1.removeFromLeft(k1).reduced(2));
    flexKnob_.setBounds(c1.removeFromLeft(k1).reduced(2));
    humanizeKnob_.setBounds(c1.removeFromLeft(k1).reduced(2));
    smoothKnob_.setBounds(c1.reduced(2));

    const int k2 = c2.getWidth() / 4;
    formantKnob_.setBounds(c2.removeFromLeft(k2).reduced(2));
    auto midCol = c2.removeFromLeft(k2).reduced(2);
    preserveFormantsToggle_.setBounds(midCol.removeFromTop(26).reduced(2, 2));
    octaveCombo_.setBounds(midCol.withTrimmedTop(4));
    transposeKnob_.setBounds(c2.reduced(2));

    const int k3 = c3.getWidth() / 3;
    detuneKnob_.setBounds(c3.removeFromLeft(k3).reduced(2));
    mixKnob_.setBounds(c3.removeFromLeft(k3).reduced(2));
    gainKnob_.setBounds(c3.reduced(2));
}

} // namespace angeldaw
