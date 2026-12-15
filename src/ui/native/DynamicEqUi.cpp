#include "DynamicEqUi.h"
#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
const std::array<juce::Colour, DynamicEqDevice::kNumBands> kBandColours{
    juce::Colour(0xff4EA8A1), // 1: Teal
    juce::Colour(0xffE09F3E), // 2: Amber
    juce::Colour(0xff6FA86E), // 3: Green
    juce::Colour(0xff68A0D8), // 4: Sky Blue
    juce::Colour(0xffB983D6), // 5: Lavender
    juce::Colour(0xffE07A5F), // 6: Coral
    juce::Colour(0xffD4B45C), // 7: Gold
    juce::Colour(0xffD9534F)  // 8: Red
};

constexpr float kMinFreq = 20.0f;
constexpr float kMaxFreq = 20000.0f;
constexpr float kMinDb   = -24.0f;
constexpr float kMaxDb   = 24.0f;

float freqToNorm(float hz) noexcept {
    const float clamped = std::clamp(hz, kMinFreq, kMaxFreq);
    return (std::log10(clamped) - std::log10(kMinFreq)) /
           (std::log10(kMaxFreq) - std::log10(kMinFreq));
}

float normToFreq(float norm) noexcept {
    const float t = std::clamp(norm, 0.0f, 1.0f);
    return std::pow(10.0f, std::log10(kMinFreq) + t * (std::log10(kMaxFreq) - std::log10(kMinFreq)));
}
} // namespace

// =============================================================================
// Interactive FFT + EQ Magnitude Canvas
// =============================================================================
class DynamicEqPopOutView::EqCanvas : public juce::Component {
public:
    static constexpr int kFftOrder = 12; // 4096
    static constexpr int kFftSize  = 1 << kFftOrder;

    EqCanvas(DynamicEqPopOutView& owner, DynamicEqDevice* device)
        : owner_(owner),
          device_(device),
          fft_(kFftOrder),
          window_(kFftSize, juce::dsp::WindowingFunction<float>::hann) {
        preBins_.fill(-90.0f);
        postBins_.fill(-90.0f);
    }

    void updateFft() {
        if (!device_) return;
        sampleRate_ = device_->getPreparedSampleRate();
        if (sampleRate_ <= 0.0) return;

        std::array<float, kFftSize> timeBuf{};
        if (device_->copyPreFftSamples(timeBuf.data(), kFftSize) > 0) {
            computeSpectrum(timeBuf, preBins_);
        }
        if (device_->copyFftSamples(timeBuf.data(), kFftSize) > 0) {
            computeSpectrum(timeBuf, postBins_);
        }
        repaint();
    }

    void paint(juce::Graphics& g) override {
        auto b = getLocalBounds().toFloat();
        g.setColour(Palette::recessedBg);
        g.fillRoundedRectangle(b, 6.0f);
        g.setColour(Palette::border);
        g.drawRoundedRectangle(b.reduced(0.5f), 6.0f, 1.0f);

        auto plot = b.reduced(10.0f, 10.0f);

        // Frequency grid lines
        static constexpr std::array<float, 10> kGridFreqs{
            30.0f, 60.0f, 125.0f, 250.0f, 500.0f, 1000.0f, 2000.0f, 4000.0f, 8000.0f, 16000.0f
        };
        static constexpr const char* kGridLabels[10]{
            "30", "60", "125", "250", "500", "1k", "2k", "4k", "8k", "16k"
        };

        g.setFont(juce::FontOptions(9.5f));
        for (size_t i = 0; i < kGridFreqs.size(); ++i) {
            const float x = plot.getX() + freqToNorm(kGridFreqs[i]) * plot.getWidth();
            g.setColour(Palette::border.withAlpha(0.4f));
            g.drawVerticalLine(juce::roundToInt(x), plot.getY(), plot.getBottom());
            g.setColour(Palette::textMuted.withAlpha(0.75f));
            g.drawText(kGridLabels[i], juce::roundToInt(x) - 14, juce::roundToInt(plot.getBottom()) - 12,
                       28, 12, juce::Justification::centred);
        }

        // dB grid lines
        static constexpr std::array<float, 5> kGridDbs{ -18.0f, -12.0f, -6.0f, 0.0f, 6.0f };
        for (float db : kGridDbs) {
            const float y = dbToY(db, plot);
            g.setColour(db == 0.0f ? Palette::border.withAlpha(0.85f) : Palette::border.withAlpha(0.35f));
            g.drawHorizontalLine(juce::roundToInt(y), plot.getX(), plot.getRight());
        }
        for (float db : {12.0f, 18.0f}) {
            const float y = dbToY(db, plot);
            g.setColour(Palette::border.withAlpha(0.35f));
            g.drawHorizontalLine(juce::roundToInt(y), plot.getX(), plot.getRight());
        }

        // Pre & Post FFT spectra
        drawFftCurve(g, plot, preBins_, Palette::textMuted.withAlpha(0.35f), false);
        drawFftCurve(g, plot, postBins_, Palette::accentTeal.withAlpha(0.65f), true);

        if (!device_) return;

        // Static & Dynamic EQ Magnitude Curves
        juce::Path staticCurve;
        juce::Path dynCurve;
        juce::Path dynFill;
        const float zeroY = dbToY(0.0f, plot);
        const int numPts = 180;

        for (int i = 0; i < numPts; ++i) {
            const float normX = static_cast<float>(i) / static_cast<float>(numPts - 1);
            const float freq = normToFreq(normX);
            const float x = plot.getX() + normX * plot.getWidth();

            const float staticDb = device_->evaluateTotalMagnitudeDb(freq, false);
            const float dynDb    = device_->evaluateTotalMagnitudeDb(freq, true);
            const float yStatic  = dbToY(staticDb, plot);
            const float yDyn     = dbToY(dynDb, plot);

            if (i == 0) {
                staticCurve.startNewSubPath(x, yStatic);
                dynCurve.startNewSubPath(x, yDyn);
                dynFill.startNewSubPath(x, zeroY);
                dynFill.lineTo(x, yDyn);
            } else {
                staticCurve.lineTo(x, yStatic);
                dynCurve.lineTo(x, yDyn);
                dynFill.lineTo(x, yDyn);
            }
        }
        dynFill.lineTo(plot.getRight(), zeroY);
        dynFill.closeSubPath();

        g.setColour(Palette::accentTeal.withAlpha(0.14f));
        g.fillPath(dynFill);
        g.setColour(Palette::textMuted.withAlpha(0.5f));
        g.strokePath(staticCurve, juce::PathStrokeType(1.2f));
        g.setColour(Palette::accentTeal.brighter(0.2f));
        g.strokePath(dynCurve, juce::PathStrokeType(2.0f));

        // 8 Band Nodes
        const int sel = owner_.getSelectedBand();
        auto& apvts = device_->getApvts();
        for (int i = 0; i < DynamicEqDevice::kNumBands; ++i) {
            const bool enabled = getVal(apvts, DynamicEqDevice::bandParamId(i, "enabled")) >= 0.5f;
            const float freq   = getVal(apvts, DynamicEqDevice::bandParamId(i, "freq"));
            const float gain   = getVal(apvts, DynamicEqDevice::bandParamId(i, "gain"));
            const float dynOff = enabled ? device_->getBandDynamicGainDb(i) : 0.0f;

            const float cx = plot.getX() + freqToNorm(freq) * plot.getWidth();
            const float cy = dbToY(gain, plot);
            const float cyDyn = dbToY(gain + dynOff, plot);
            const juce::Colour col = kBandColours[static_cast<size_t>(i)];

            // Dynamic modulation excursion line
            if (enabled && std::abs(dynOff) > 0.1f) {
                g.setColour(col.withAlpha(0.85f));
                g.drawLine(cx, cy, cx, cyDyn, 2.5f);
                g.fillEllipse(cx - 3.0f, cyDyn - 3.0f, 6.0f, 6.0f);
            }

            const float r = (i == sel) ? 10.0f : 8.0f;
            if (i == sel) {
                g.setColour(col.withAlpha(0.28f));
                g.fillEllipse(cx - (r + 4.0f), cy - (r + 4.0f), (r + 4.0f) * 2.0f, (r + 4.0f) * 2.0f);
            }

            g.setColour(enabled ? col : Palette::cardBg);
            g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);
            g.setColour(enabled ? Palette::canvasBg : col.withAlpha(0.55f));
            g.drawEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f, 1.5f);

            g.setColour(enabled ? Palette::canvasBg : Palette::textMuted);
            g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
            g.drawText(juce::String(i + 1),
                       juce::roundToInt(cx - r), juce::roundToInt(cy - r),
                       juce::roundToInt(r * 2.0f), juce::roundToInt(r * 2.0f),
                       juce::Justification::centred);
        }
    }

    void mouseDown(const juce::MouseEvent& e) override {
        if (!device_) return;
        const auto plot = getLocalBounds().toFloat().reduced(10.0f, 10.0f);
        const int hit = hitTestBand(e.position, plot);
        if (hit >= 0) {
            draggingBand_ = hit;
            owner_.selectBand(hit);
            auto& apvts = device_->getApvts();
            if (auto* p = apvts.getParameter(DynamicEqDevice::bandParamId(hit, "freq"))) p->beginChangeGesture();
            if (auto* p = apvts.getParameter(DynamicEqDevice::bandParamId(hit, "gain"))) p->beginChangeGesture();
        }
    }

    void mouseDrag(const juce::MouseEvent& e) override {
        if (!device_ || draggingBand_ < 0) return;
        const auto plot = getLocalBounds().toFloat().reduced(10.0f, 10.0f);
        const float normX = std::clamp((e.position.x - plot.getX()) / std::max(1.0f, plot.getWidth()), 0.0f, 1.0f);
        const float normY = std::clamp(1.0f - (e.position.y - plot.getY()) / std::max(1.0f, plot.getHeight()), 0.0f, 1.0f);

        const float newFreq = normToFreq(normX);
        const float newGain = kMinDb + normY * (kMaxDb - kMinDb);

        auto& apvts = device_->getApvts();
        if (auto* pf = apvts.getParameter(DynamicEqDevice::bandParamId(draggingBand_, "freq"))) {
            pf->setValueNotifyingHost(pf->convertTo0to1(newFreq));
        }
        if (auto* pg = apvts.getParameter(DynamicEqDevice::bandParamId(draggingBand_, "gain"))) {
            pg->setValueNotifyingHost(pg->convertTo0to1(newGain));
        }
        repaint();
    }

    void mouseUp(const juce::MouseEvent&) override {
        if (!device_ || draggingBand_ < 0) return;
        auto& apvts = device_->getApvts();
        if (auto* p = apvts.getParameter(DynamicEqDevice::bandParamId(draggingBand_, "freq"))) p->endChangeGesture();
        if (auto* p = apvts.getParameter(DynamicEqDevice::bandParamId(draggingBand_, "gain"))) p->endChangeGesture();
        draggingBand_ = -1;
    }

    void mouseDoubleClick(const juce::MouseEvent& e) override {
        if (!device_) return;
        const auto plot = getLocalBounds().toFloat().reduced(10.0f, 10.0f);
        const int hit = hitTestBand(e.position, plot);
        if (hit >= 0) {
            owner_.selectBand(hit);
            if (auto* p = device_->getApvts().getParameter(DynamicEqDevice::bandParamId(hit, "enabled"))) {
                const bool cur = p->getValue() >= 0.5f;
                p->beginChangeGesture();
                p->setValueNotifyingHost(cur ? 0.0f : 1.0f);
                p->endChangeGesture();
                repaint();
            }
        }
    }

    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override {
        if (!device_) return;
        const auto plot = getLocalBounds().toFloat().reduced(10.0f, 10.0f);
        int targetBand = hitTestBand(e.position, plot);
        if (targetBand < 0) targetBand = owner_.getSelectedBand();

        if (auto* pq = device_->getApvts().getParameter(DynamicEqDevice::bandParamId(targetBand, "q"))) {
            const float curNorm = pq->getValue();
            const float nextNorm = std::clamp(curNorm + wheel.deltaY * 0.12f, 0.0f, 1.0f);
            pq->beginChangeGesture();
            pq->setValueNotifyingHost(nextNorm);
            pq->endChangeGesture();
            repaint();
        }
    }

private:
    static float getVal(juce::AudioProcessorValueTreeState& apvts, const juce::String& id) noexcept {
        if (auto* v = apvts.getRawParameterValue(id)) {
            return v->load(std::memory_order_relaxed);
        }
        return 0.0f;
    }

    static float dbToY(float db, juce::Rectangle<float> plot) noexcept {
        const float norm = std::clamp((db - kMinDb) / (kMaxDb - kMinDb), 0.0f, 1.0f);
        return plot.getBottom() - norm * plot.getHeight();
    }

    int hitTestBand(juce::Point<float> pt, juce::Rectangle<float> plot) const {
        if (!device_) return -1;
        auto& apvts = device_->getApvts();
        int best = -1;
        float bestDistSq = 18.0f * 18.0f;
        for (int i = 0; i < DynamicEqDevice::kNumBands; ++i) {
            const float freq = getVal(apvts, DynamicEqDevice::bandParamId(i, "freq"));
            const float gain = getVal(apvts, DynamicEqDevice::bandParamId(i, "gain"));
            const float cx = plot.getX() + freqToNorm(freq) * plot.getWidth();
            const float cy = dbToY(gain, plot);
            const float dx = pt.x - cx;
            const float dy = pt.y - cy;
            const float d2 = dx * dx + dy * dy;
            if (d2 < bestDistSq) {
                bestDistSq = d2;
                best = i;
            }
        }
        return best;
    }

    void computeSpectrum(std::array<float, kFftSize>& timeBuf, std::array<float, kFftSize / 2>& outBins) {
        window_.multiplyWithWindowingTable(timeBuf.data(), kFftSize);
        fftWork_.fill(0.0f);
        std::copy(timeBuf.begin(), timeBuf.end(), fftWork_.begin());
        fft_.performFrequencyOnlyForwardTransform(fftWork_.data());
        const float scale = 1.0f / static_cast<float>(kFftSize);
        for (int i = 0; i < kFftSize / 2; ++i) {
            const float mag = fftWork_[static_cast<size_t>(i)] * scale;
            const float db = juce::Decibels::gainToDecibels(mag, -90.0f);
            outBins[static_cast<size_t>(i)] = 0.72f * outBins[static_cast<size_t>(i)] + 0.28f * db;
        }
    }

    void drawFftCurve(juce::Graphics& g,
                      juce::Rectangle<float> plot,
                      const std::array<float, kFftSize / 2>& bins,
                      juce::Colour colour,
                      bool fillUnder) const {
        if (sampleRate_ <= 0.0) return;
        juce::Path p;
        juce::Path fill;
        const int numPts = 140;
        for (int i = 0; i < numPts; ++i) {
            const float normX = static_cast<float>(i) / static_cast<float>(numPts - 1);
            const float freq = normToFreq(normX);
            const int bin = std::clamp(static_cast<int>(freq * kFftSize / sampleRate_), 1, kFftSize / 2 - 1);
            const float db = bins[static_cast<size_t>(bin)];
            const float normY = std::clamp((db + 90.0f) / 90.0f, 0.0f, 1.0f);
            const float x = plot.getX() + normX * plot.getWidth();
            const float y = plot.getBottom() - normY * plot.getHeight();
            if (i == 0) {
                p.startNewSubPath(x, y);
                fill.startNewSubPath(x, plot.getBottom());
                fill.lineTo(x, y);
            } else {
                p.lineTo(x, y);
                fill.lineTo(x, y);
            }
        }
        if (fillUnder) {
            fill.lineTo(plot.getRight(), plot.getBottom());
            fill.closeSubPath();
            g.setColour(colour.withAlpha(0.12f));
            g.fillPath(fill);
        }
        g.setColour(colour);
        g.strokePath(p, juce::PathStrokeType(1.25f));
    }

    DynamicEqPopOutView& owner_;
    DynamicEqDevice* device_ = nullptr;
    juce::dsp::FFT fft_;
    juce::dsp::WindowingFunction<float> window_;
    std::array<float, kFftSize * 2> fftWork_{};
    std::array<float, kFftSize / 2> preBins_{};
    std::array<float, kFftSize / 2> postBins_{};
    double sampleRate_ = 44100.0;
    int draggingBand_ = -1;
};

// =============================================================================
// DynamicEqPopOutView
// =============================================================================
DynamicEqPopOutView::DynamicEqPopOutView(std::shared_ptr<NativeDeviceBase> device)
    : device_(std::move(device)),
      eqDevice_(dynamic_cast<DynamicEqDevice*>(device_.get())) {
    canvas_ = std::make_unique<EqCanvas>(*this, eqDevice_);
    addAndMakeVisible(*canvas_);

    for (int i = 0; i < DynamicEqDevice::kNumBands; ++i) {
        auto btn = std::make_unique<juce::TextButton>("B" + juce::String(i + 1));
        btn->setClickingTogglesState(false);
        btn->onClick = [this, i]() { selectBand(i); };
        addAndMakeVisible(*btn);
        bandButtons_[static_cast<size_t>(i)] = std::move(btn);
    }

    if (device_) {
        auto& apvts = device_->getApvts();
        mixKnob_    = std::make_unique<NativeRotaryKnob>(apvts, "mix", "Mix", Palette::accentTeal);
        outputKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "output_gain", "Output", Palette::accentTeal);
        addAndMakeVisible(*mixKnob_);
        addAndMakeVisible(*outputKnob_);
    }

    rebuildInspector();
    setSize(820, 460);
    startTimerHz(30);
}

DynamicEqPopOutView::~DynamicEqPopOutView() {
    stopTimer();
}

void DynamicEqPopOutView::selectBand(int bandIndex) {
    const int clamped = std::clamp(bandIndex, 0, DynamicEqDevice::kNumBands - 1);
    if (selectedBand_ == clamped && freqKnob_ != nullptr) return;
    selectedBand_ = clamped;
    rebuildInspector();
    if (canvas_) canvas_->repaint();
    repaint();
}

void DynamicEqPopOutView::rebuildInspector() {
    if (!device_) return;
    auto& apvts = device_->getApvts();
    const juce::Colour col = kBandColours[static_cast<size_t>(selectedBand_)];

    for (int i = 0; i < DynamicEqDevice::kNumBands; ++i) {
        if (auto* b = bandButtons_[static_cast<size_t>(i)].get()) {
            const bool isSel = (i == selectedBand_);
            b->setColour(juce::TextButton::buttonColourId,
                         isSel ? kBandColours[static_cast<size_t>(i)].withAlpha(0.32f) : Palette::recessedBg);
            b->setColour(juce::TextButton::textColourOffId,
                         isSel ? Palette::textPrimary : Palette::textMuted);
        }
    }

    enabledToggle_   = std::make_unique<NativeParamToggle>(apvts, DynamicEqDevice::bandParamId(selectedBand_, "enabled"), "On", col);
    typeCombo_       = std::make_unique<NativeParamCombo>(apvts, DynamicEqDevice::bandParamId(selectedBand_, "type"), "Type");
    chModeCombo_     = std::make_unique<NativeParamCombo>(apvts, DynamicEqDevice::bandParamId(selectedBand_, "ch_mode"), "Channel");
    soloToggle_      = std::make_unique<NativeParamToggle>(apvts, DynamicEqDevice::bandParamId(selectedBand_, "solo"), "Solo", Palette::accentAmber);
    extScToggle_     = std::make_unique<NativeParamToggle>(apvts, DynamicEqDevice::bandParamId(selectedBand_, "ext_sc"), "Ext SC", Palette::accentTeal);
    dynEnableToggle_ = std::make_unique<NativeParamToggle>(apvts, DynamicEqDevice::bandParamId(selectedBand_, "dyn_enable"), "Dyn", col);

    freqKnob_    = std::make_unique<NativeRotaryKnob>(apvts, DynamicEqDevice::bandParamId(selectedBand_, "freq"), "Freq", col);
    gainKnob_    = std::make_unique<NativeRotaryKnob>(apvts, DynamicEqDevice::bandParamId(selectedBand_, "gain"), "Gain", col);
    qKnob_       = std::make_unique<NativeRotaryKnob>(apvts, DynamicEqDevice::bandParamId(selectedBand_, "q"), "Q", col);
    threshKnob_  = std::make_unique<NativeRotaryKnob>(apvts, DynamicEqDevice::bandParamId(selectedBand_, "dyn_thresh"), "Thresh", col);
    rangeKnob_   = std::make_unique<NativeRotaryKnob>(apvts, DynamicEqDevice::bandParamId(selectedBand_, "dyn_range"), "Range", col);
    attackKnob_  = std::make_unique<NativeRotaryKnob>(apvts, DynamicEqDevice::bandParamId(selectedBand_, "attack"), "Attack", col);
    releaseKnob_ = std::make_unique<NativeRotaryKnob>(apvts, DynamicEqDevice::bandParamId(selectedBand_, "release"), "Release", col);

    addAndMakeVisible(*enabledToggle_);
    addAndMakeVisible(*typeCombo_);
    addAndMakeVisible(*chModeCombo_);
    addAndMakeVisible(*soloToggle_);
    addAndMakeVisible(*extScToggle_);
    addAndMakeVisible(*dynEnableToggle_);
    addAndMakeVisible(*freqKnob_);
    addAndMakeVisible(*gainKnob_);
    addAndMakeVisible(*qKnob_);
    addAndMakeVisible(*threshKnob_);
    addAndMakeVisible(*rangeKnob_);
    addAndMakeVisible(*attackKnob_);
    addAndMakeVisible(*releaseKnob_);

    resized();
}

void DynamicEqPopOutView::timerCallback() {
    if (canvas_) {
        canvas_->updateFft();
    }
}

void DynamicEqPopOutView::paint(juce::Graphics& g) {
    g.fillAll(Palette::canvasBg);
    auto b = getLocalBounds().toFloat();
    auto inspector = b.removeFromBottom(142.0f).reduced(2.0f);
    g.setColour(Palette::cardBg);
    g.fillRoundedRectangle(inspector, 6.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(inspector.reduced(0.5f), 6.0f, 1.0f);
}

void DynamicEqPopOutView::resized() {
    auto b = getLocalBounds().reduced(4);
    auto inspector = b.removeFromBottom(140).reduced(8, 6);

    if (canvas_) {
        canvas_->setBounds(b.reduced(0, 2));
    }

    // Top row of inspector: 8 band buttons + Solo / Ext SC / Enabled
    auto topRow = inspector.removeFromTop(24);
    for (int i = 0; i < DynamicEqDevice::kNumBands; ++i) {
        if (bandButtons_[static_cast<size_t>(i)]) {
            bandButtons_[static_cast<size_t>(i)]->setBounds(topRow.removeFromLeft(36).reduced(1, 0));
        }
    }
    topRow.removeFromLeft(10);
    if (enabledToggle_)   enabledToggle_->setBounds(topRow.removeFromLeft(44).reduced(1, 0));
    if (soloToggle_)      soloToggle_->setBounds(topRow.removeFromLeft(48).reduced(1, 0));
    if (extScToggle_)     extScToggle_->setBounds(topRow.removeFromLeft(58).reduced(1, 0));
    if (dynEnableToggle_) dynEnableToggle_->setBounds(topRow.removeFromLeft(48).reduced(1, 0));

    inspector.removeFromTop(6);

    // Bottom row of inspector: Type + ChMode combos, 7 band knobs, and Mix/Output
    auto combos = inspector.removeFromLeft(122);
    if (typeCombo_)   typeCombo_->setBounds(combos.removeFromTop(42));
    combos.removeFromTop(6);
    if (chModeCombo_) chModeCombo_->setBounds(combos.removeFromTop(42));

    inspector.removeFromLeft(8);
    if (outputKnob_) outputKnob_->setBounds(inspector.removeFromRight(64).reduced(2));
    if (mixKnob_)    mixKnob_->setBounds(inspector.removeFromRight(64).reduced(2));

    const int knobW = std::max(54, inspector.getWidth() / 7);
    if (freqKnob_)    freqKnob_->setBounds(inspector.removeFromLeft(knobW).reduced(2));
    if (gainKnob_)    gainKnob_->setBounds(inspector.removeFromLeft(knobW).reduced(2));
    if (qKnob_)       qKnob_->setBounds(inspector.removeFromLeft(knobW).reduced(2));
    if (threshKnob_)  threshKnob_->setBounds(inspector.removeFromLeft(knobW).reduced(2));
    if (rangeKnob_)   rangeKnob_->setBounds(inspector.removeFromLeft(knobW).reduced(2));
    if (attackKnob_)  attackKnob_->setBounds(inspector.removeFromLeft(knobW).reduced(2));
    if (releaseKnob_) releaseKnob_->setBounds(inspector.removeFromLeft(knobW).reduced(2));
}

// =============================================================================
// DynamicEqStripViz
// =============================================================================
DynamicEqStripViz::DynamicEqStripViz(NativeDeviceBase& device)
    : device_(device),
      eqDevice_(dynamic_cast<DynamicEqDevice*>(&device)) {
}

void DynamicEqStripViz::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat();
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(b, 4.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(b.reduced(0.5f), 4.0f, 1.0f);

    auto plot = b.reduced(3.0f);
    fftHelper_.updateFromDevice(device_);
    fftHelper_.drawSpectrum(g, plot, Palette::accentTeal.withAlpha(0.55f));

    if (!eqDevice_) return;

    juce::Path curve;
    const int numPts = 64;
    for (int i = 0; i < numPts; ++i) {
        const float normX = static_cast<float>(i) / static_cast<float>(numPts - 1);
        const float freq = normToFreq(normX);
        const float db = eqDevice_->evaluateTotalMagnitudeDb(freq, true);
        const float normY = std::clamp((db - kMinDb) / (kMaxDb - kMinDb), 0.0f, 1.0f);
        const float x = plot.getX() + normX * plot.getWidth();
        const float y = plot.getBottom() - normY * plot.getHeight();
        if (i == 0) curve.startNewSubPath(x, y);
        else curve.lineTo(x, y);
    }
    g.setColour(Palette::accentTeal.brighter(0.25f));
    g.strokePath(curve, juce::PathStrokeType(1.5f));
}

} // namespace angeldaw
