#include "RoarDistortionUi.h"
#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

// =============================================================================
// Live Transfer Curve Canvas for each Shaper Stage
// =============================================================================
class RoarDistortionPopOutView::TransferCurveCanvas : public juce::Component {
public:
    TransferCurveCanvas(juce::AudioProcessorValueTreeState& apvts, int stageIndex1Based)
        : apvts_(apvts), stage_(stageIndex1Based) {}

    void paint(juce::Graphics& g) override {
        auto b = getLocalBounds().toFloat();
        g.setColour(Palette::recessedBg);
        g.fillRoundedRectangle(b, 4.0f);
        g.setColour(Palette::border);
        g.drawRoundedRectangle(b.reduced(0.5f), 4.0f, 1.0f);

        auto plot = b.reduced(4.0f);
        const float midX = plot.getCentreX();
        const float midY = plot.getCentreY();

        // Crosshair + unity diagonal reference
        g.setColour(Palette::border.withAlpha(0.45f));
        g.drawHorizontalLine(juce::roundToInt(midY), plot.getX(), plot.getRight());
        g.drawVerticalLine(juce::roundToInt(midX), plot.getY(), plot.getBottom());
        g.drawLine(plot.getX(), plot.getBottom(), plot.getRight(), plot.getY(), 0.8f);

        const int shapeIdx = static_cast<int>(std::lround(getVal(RoarDistortionDevice::stageParamId(stage_, "shape"))));
        const float drive  = getVal(RoarDistortionDevice::stageParamId(stage_, "drive"));
        const float bias   = getVal(RoarDistortionDevice::stageParamId(stage_, "bias"));
        const float amount = getVal(RoarDistortionDevice::stageParamId(stage_, "amount"));

        const auto type = static_cast<RoarDistortionDevice::ShaperType>(std::clamp(shapeIdx, 0, 7));

        juce::Path p;
        const int numPts = 96;
        for (int i = 0; i < numPts; ++i) {
            const float normX = static_cast<float>(i) / static_cast<float>(numPts - 1);
            const float inVal = -1.0f + 2.0f * normX;
            const float outVal = std::clamp(
                RoarDistortionDevice::evaluateShaperSample(type, inVal, drive, bias, amount),
                -1.2f, 1.2f);
            const float normY = (outVal + 1.2f) / 2.4f;
            const float x = plot.getX() + normX * plot.getWidth();
            const float y = plot.getBottom() - normY * plot.getHeight();
            if (i == 0) p.startNewSubPath(x, y);
            else p.lineTo(x, y);
        }

        const juce::Colour col = (amount > 0.5f) ? Palette::accentAmber : Palette::textMuted;
        g.setColour(col);
        g.strokePath(p, juce::PathStrokeType(1.75f));
    }

private:
    float getVal(const juce::String& id) const noexcept {
        if (auto* v = apvts_.getRawParameterValue(id)) {
            return v->load(std::memory_order_relaxed);
        }
        return 0.0f;
    }

    juce::AudioProcessorValueTreeState& apvts_;
    int stage_ = 1;
};

// =============================================================================
// RoarDistortionPopOutView
// =============================================================================
RoarDistortionPopOutView::RoarDistortionPopOutView(std::shared_ptr<NativeDeviceBase> device)
    : device_(std::move(device)),
      roarDevice_(dynamic_cast<RoarDistortionDevice*>(device_.get())) {
    if (device_) {
        auto& apvts = device_->getApvts();

        routingCombo_      = std::make_unique<NativeParamCombo>(apvts, "routing", "Routing Topology");
        oversamplingCombo_ = std::make_unique<NativeParamCombo>(apvts, "oversampling", "Oversampling");
        autoGainToggle_    = std::make_unique<NativeParamToggle>(apvts, "auto_gain", "Auto-Gain", Palette::accentAmber);
        addAndMakeVisible(*routingCombo_);
        addAndMakeVisible(*oversamplingCombo_);
        addAndMakeVisible(*autoGainToggle_);

        for (int i = 0; i < RoarDistortionDevice::kNumStages; ++i) {
            const int sIdx = i + 1;
            auto& card = stageCards_[static_cast<size_t>(i)];
            card.curve  = std::make_unique<TransferCurveCanvas>(apvts, sIdx);
            card.shape  = std::make_unique<NativeParamCombo>(apvts, RoarDistortionDevice::stageParamId(sIdx, "shape"), "Stage " + juce::String(sIdx));
            card.drive  = std::make_unique<NativeRotaryKnob>(apvts, RoarDistortionDevice::stageParamId(sIdx, "drive"), "Drive", Palette::accentAmber);
            card.bias   = std::make_unique<NativeRotaryKnob>(apvts, RoarDistortionDevice::stageParamId(sIdx, "bias"), "Bias", Palette::accentAmber);
            card.amount = std::make_unique<NativeRotaryKnob>(apvts, RoarDistortionDevice::stageParamId(sIdx, "amount"), "Amount", Palette::accentAmber);

            addAndMakeVisible(*card.curve);
            addAndMakeVisible(*card.shape);
            addAndMakeVisible(*card.drive);
            addAndMakeVisible(*card.bias);
            addAndMakeVisible(*card.amount);
        }

        fbTimeKnob_     = std::make_unique<NativeRotaryKnob>(apvts, "fb_time", "FB Time", Palette::accentAmber);
        fbAmountKnob_   = std::make_unique<NativeRotaryKnob>(apvts, "fb_amount", "Feedback", Palette::accentAmber);
        fbLpKnob_       = std::make_unique<NativeRotaryKnob>(apvts, "fb_lp", "FB LP", Palette::accentAmber);
        fbHpKnob_       = std::make_unique<NativeRotaryKnob>(apvts, "fb_hp", "FB HP", Palette::accentAmber);
        fbInvertToggle_ = std::make_unique<NativeParamToggle>(apvts, "fb_invert", "Invert", Palette::accentRed);
        addAndMakeVisible(*fbTimeKnob_);
        addAndMakeVisible(*fbAmountKnob_);
        addAndMakeVisible(*fbLpKnob_);
        addAndMakeVisible(*fbHpKnob_);
        addAndMakeVisible(*fbInvertToggle_);

        postLcKnob_   = std::make_unique<NativeRotaryKnob>(apvts, "post_lc", "Low Cut", Palette::accentTeal);
        postHcKnob_   = std::make_unique<NativeRotaryKnob>(apvts, "post_hc", "High Cut", Palette::accentTeal);
        postTiltKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "post_tilt", "Tilt EQ", Palette::accentTeal);
        addAndMakeVisible(*postLcKnob_);
        addAndMakeVisible(*postHcKnob_);
        addAndMakeVisible(*postTiltKnob_);

        mixKnob_    = std::make_unique<NativeRotaryKnob>(apvts, "mix", "Mix", Palette::accentAmber);
        outputKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "output_gain", "Output", Palette::accentAmber);
        addAndMakeVisible(*mixKnob_);
        addAndMakeVisible(*outputKnob_);
        addAndMakeVisible(scope_);
    }

    setSize(780, 440);
    startTimerHz(30);
}

RoarDistortionPopOutView::~RoarDistortionPopOutView() {
    stopTimer();
}

void RoarDistortionPopOutView::timerCallback() {
    for (auto& c : stageCards_) {
        if (c.curve) c.curve->repaint();
    }
    if (device_) {
        std::array<float, 256> buf{};
        const int n = device_->copyScopeSamples(buf.data(), static_cast<int>(buf.size()));
        if (n > 0) {
            scope_.setSamples(buf.data(), n);
        }
    }
}

void RoarDistortionPopOutView::paint(juce::Graphics& g) {
    g.fillAll(Palette::canvasBg);

    auto b = getLocalBounds().reduced(6).toFloat();
    b.removeFromTop(48.0f); // top bar

    // 3 Shaper Stage card backgrounds
    auto stagesArea = b.removeFromTop(210.0f);
    const float cardW = (stagesArea.getWidth() - 12.0f) / 3.0f;
    for (int i = 0; i < RoarDistortionDevice::kNumStages; ++i) {
        auto card = juce::Rectangle<float>(
            stagesArea.getX() + static_cast<float>(i) * (cardW + 6.0f),
            stagesArea.getY(),
            cardW,
            stagesArea.getHeight());
        g.setColour(Palette::cardBg);
        g.fillRoundedRectangle(card, 6.0f);
        g.setColour(Palette::border);
        g.drawRoundedRectangle(card.reduced(0.5f), 6.0f, 1.0f);
    }

    b.removeFromTop(6.0f);

    // Bottom 3 cards: Feedback (44%), Tone (28%), Output (28%)
    const float fbW = b.getWidth() * 0.44f;
    const float toneW = b.getWidth() * 0.27f;
    auto fbRect = b.removeFromLeft(fbW);
    b.removeFromLeft(6.0f);
    auto toneRect = b.removeFromLeft(toneW);
    b.removeFromLeft(6.0f);
    auto outRect = b;

    for (auto r : {fbRect, toneRect, outRect}) {
        g.setColour(Palette::cardBg);
        g.fillRoundedRectangle(r, 6.0f);
        g.setColour(Palette::border);
        g.drawRoundedRectangle(r.reduced(0.5f), 6.0f, 1.0f);
    }

    g.setColour(Palette::textMuted);
    g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
    g.drawText("FEEDBACK LOOP", fbRect.reduced(8.0f, 4.0f).removeFromTop(16.0f), juce::Justification::left);
    g.drawText("POST TONE", toneRect.reduced(8.0f, 4.0f).removeFromTop(16.0f), juce::Justification::left);
    g.drawText("OUTPUT", outRect.reduced(8.0f, 4.0f).removeFromTop(16.0f), juce::Justification::left);
}

void RoarDistortionPopOutView::resized() {
    auto b = getLocalBounds().reduced(6);

    // Top bar
    auto topBar = b.removeFromTop(44).reduced(2, 2);
    if (routingCombo_)      routingCombo_->setBounds(topBar.removeFromLeft(160));
    topBar.removeFromLeft(10);
    if (oversamplingCombo_) oversamplingCombo_->setBounds(topBar.removeFromLeft(120));
    topBar.removeFromLeft(10);
    if (autoGainToggle_)    autoGainToggle_->setBounds(topBar.removeFromLeft(96).withTrimmedTop(13));

    b.removeFromTop(4);

    // 3 Shaper Stage cards
    auto stagesArea = b.removeFromTop(210);
    const int cardW = (stagesArea.getWidth() - 12) / 3;
    for (int i = 0; i < RoarDistortionDevice::kNumStages; ++i) {
        auto card = juce::Rectangle<int>(
            stagesArea.getX() + i * (cardW + 6),
            stagesArea.getY(),
            cardW,
            stagesArea.getHeight()).reduced(8);

        auto& ui = stageCards_[static_cast<size_t>(i)];
        if (ui.shape) ui.shape->setBounds(card.removeFromTop(38));
        card.removeFromTop(6);
        if (ui.curve) ui.curve->setBounds(card.removeFromTop(76));
        card.removeFromTop(6);

        const int kw = card.getWidth() / 3;
        if (ui.drive)  ui.drive->setBounds(card.removeFromLeft(kw).reduced(2));
        if (ui.bias)   ui.bias->setBounds(card.removeFromLeft(kw).reduced(2));
        if (ui.amount) ui.amount->setBounds(card.removeFromLeft(kw).reduced(2));
    }

    b.removeFromTop(6);

    // Bottom 3 cards
    const int fbW = static_cast<int>(b.getWidth() * 0.44f);
    const int toneW = static_cast<int>(b.getWidth() * 0.27f);
    auto fbRect = b.removeFromLeft(fbW).reduced(8);
    b.removeFromLeft(6);
    auto toneRect = b.removeFromLeft(toneW).reduced(8);
    b.removeFromLeft(6);
    auto outRect = b.reduced(8);

    fbRect.removeFromTop(18);
    if (fbInvertToggle_) fbInvertToggle_->setBounds(fbRect.removeFromBottom(24).withWidth(76));
    fbRect.removeFromBottom(4);
    const int fbKw = fbRect.getWidth() / 4;
    if (fbTimeKnob_)   fbTimeKnob_->setBounds(fbRect.removeFromLeft(fbKw).reduced(2));
    if (fbAmountKnob_) fbAmountKnob_->setBounds(fbRect.removeFromLeft(fbKw).reduced(2));
    if (fbLpKnob_)     fbLpKnob_->setBounds(fbRect.removeFromLeft(fbKw).reduced(2));
    if (fbHpKnob_)     fbHpKnob_->setBounds(fbRect.removeFromLeft(fbKw).reduced(2));

    toneRect.removeFromTop(18);
    const int tKw = toneRect.getWidth() / 3;
    if (postLcKnob_)   postLcKnob_->setBounds(toneRect.removeFromLeft(tKw).reduced(2));
    if (postHcKnob_)   postHcKnob_->setBounds(toneRect.removeFromLeft(tKw).reduced(2));
    if (postTiltKnob_) postTiltKnob_->setBounds(toneRect.removeFromLeft(tKw).reduced(2));

    outRect.removeFromTop(18);
    scope_.setBounds(outRect.removeFromBottom(44).reduced(2));
    outRect.removeFromBottom(4);
    const int oKw = outRect.getWidth() / 2;
    if (mixKnob_)    mixKnob_->setBounds(outRect.removeFromLeft(oKw).reduced(2));
    if (outputKnob_) outputKnob_->setBounds(outRect.removeFromLeft(oKw).reduced(2));
}

// =============================================================================
// RoarDistortionStripViz
// =============================================================================
RoarDistortionStripViz::RoarDistortionStripViz(NativeDeviceBase& device)
    : device_(device) {
    addAndMakeVisible(scope_);
}

void RoarDistortionStripViz::paint(juce::Graphics& g) {
    const int n = device_.copyScopeSamples(sampleBuf_.data(), static_cast<int>(sampleBuf_.size()));
    if (n > 0) {
        scope_.setSamples(sampleBuf_.data(), n);
    }
    scope_.setBounds(getLocalBounds());
    g.fillAll(juce::Colours::transparentBlack);
}

} // namespace angeldaw
