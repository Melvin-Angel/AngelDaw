#include "MultiReverbUi.h"
#include "../../audio/native/devices/MultiReverbDevice.h"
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

bool isSupportedIrExtension(const juce::String& path) {
    const auto ext = juce::File(path).getFileExtension().toLowerCase();
    return ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac";
}
} // namespace

// =============================================================================
// MultiReverbStripViz
// =============================================================================

MultiReverbStripViz::MultiReverbStripViz(NativeDeviceBase& device) : device_(device) {}

void MultiReverbStripViz::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat();
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(b, 4.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(b.reduced(0.5f), 4.0f, 1.0f);

    auto inner = b.reduced(4.0f);
    const int mode = static_cast<int>(std::lround(getRawParam(device_, "mode", 1.0f)));
    const float decay = std::clamp(getRawParam(device_, "decay", 2.4f), 0.2f, 15.0f);
    const float preMs = std::clamp(getRawParam(device_, "pre_delay", 18.0f), 0.0f, 200.0f);
    const bool freeze = getRawParam(device_, "freeze", 0.0f) >= 0.5f;
    const float grDb = device_.getTelemetry().grDb;

    const juce::Colour accent = (mode == 3) ? Palette::accentAmber : Palette::accentTeal;
    const float preFrac = std::clamp(preMs / 200.0f, 0.0f, 0.3f);
    const float startX = inner.getX() + preFrac * inner.getWidth();
    const float envW = inner.getRight() - startX - 6.0f;

    if (mode == 4) {
        if (auto* rev = dynamic_cast<MultiReverbDevice*>(&device_)) {
            const auto irEnv = rev->getIrEnvelopeSnapshot();
            juce::Path p;
            p.startNewSubPath(startX, inner.getBottom());
            for (int i = 0; i < MultiReverbDevice::kIrEnvelopeBins; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(MultiReverbDevice::kIrEnvelopeBins - 1);
                const float x = startX + t * envW;
                const float y = inner.getBottom() - irEnv[static_cast<size_t>(i)] * (inner.getHeight() - 3.0f);
                p.lineTo(x, y);
            }
            p.lineTo(startX + envW, inner.getBottom());
            p.closeSubPath();
            g.setColour(Palette::accentTeal.withAlpha(0.24f));
            g.fillPath(p);
            g.setColour(Palette::accentTeal);
            g.strokePath(p, juce::PathStrokeType(1.2f));
        }
    } else {
        juce::Path env;
        env.startNewSubPath(startX, inner.getBottom());
        env.lineTo(startX, inner.getY() + 2.0f);
        constexpr int kPts = 24;
        for (int i = 1; i <= kPts; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kPts);
            const float yNorm = freeze ? 0.92f : std::exp(-t * (6.5f / std::max(0.3f, decay)));
            const float x = startX + t * envW;
            const float y = inner.getBottom() - yNorm * (inner.getHeight() - 3.0f);
            env.lineTo(x, y);
        }
        env.lineTo(startX + envW, inner.getBottom());
        env.closeSubPath();

        g.setColour(accent.withAlpha(0.24f));
        g.fillPath(env);
        g.setColour(accent);
        g.strokePath(env, juce::PathStrokeType(1.25f));
    }

    if (grDb > 0.1f) {
        const float normGr = std::clamp(grDb / 18.0f, 0.0f, 1.0f);
        g.setColour(Palette::accentAmber);
        g.fillRoundedRectangle(inner.getRight() - 4.0f, inner.getY(), 3.0f, inner.getHeight() * normGr, 1.0f);
    }
}

// =============================================================================
// MultiReverbPopOutView
// =============================================================================

MultiReverbPopOutView::MultiReverbPopOutView(std::shared_ptr<NativeDeviceBase> device)
    : device_(std::move(device)) {
    static const char* kTabNames[5] = { "ROOM", "HALL", "PLATE", "SHIMMER", "CONVOLUTION" };
    for (int i = 0; i < 5; ++i) {
        modeTabs_[static_cast<size_t>(i)].setButtonText(kTabNames[i]);
        modeTabs_[static_cast<size_t>(i)].setClickingTogglesState(false);
        modeTabs_[static_cast<size_t>(i)].onClick = [this, i]() { setModeIndex(i); };
        addAndMakeVisible(modeTabs_[static_cast<size_t>(i)]);
    }

    if (device_) {
        auto& apvts = device_->getApvts();
        decayKnob_      = std::make_unique<NativeRotaryKnob>(apvts, "decay", "DECAY", Palette::accentTeal);
        preDelayKnob_   = std::make_unique<NativeRotaryKnob>(apvts, "pre_delay", "PRE-DELAY", Palette::accentTeal);
        sizeKnob_       = std::make_unique<NativeRotaryKnob>(apvts, "size", "SIZE", Palette::accentTeal);
        diffusionKnob_  = std::make_unique<NativeRotaryKnob>(apvts, "diffusion", "DIFFUSE", Palette::accentTeal);
        modulationKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "modulation", "MOD", Palette::accentTeal);
        shimmerKnob_    = std::make_unique<NativeRotaryKnob>(apvts, "shimmer", "SHIMMER", Palette::accentAmber);
        freezeToggle_   = std::make_unique<NativeParamToggle>(apvts, "freeze", "FREEZE", Palette::accentTeal);

        irPresetCombo_   = std::make_unique<NativeParamCombo>(apvts, "ir_preset", "IMPULSE RESPONSE");
        irReverseToggle_ = std::make_unique<NativeParamToggle>(apvts, "ir_reverse", "IR REVERSE", Palette::accentAmber);
        irTrimKnob_      = std::make_unique<NativeRotaryKnob>(apvts, "ir_trim", "IR TRIM", Palette::accentTeal);

        loadIrBtn_.setTooltip("Load Custom Impulse Response (.wav, .aiff, .flac)");
        loadIrBtn_.onClick = [this]() { browseAndLoadIr(); };

        lowCutKnob_  = std::make_unique<NativeRotaryKnob>(apvts, "low_cut", "LOW CUT", Palette::accentTeal);
        highCutKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "high_cut", "HIGH CUT", Palette::accentTeal);
        widthKnob_   = std::make_unique<NativeRotaryKnob>(apvts, "width", "WIDTH", Palette::accentTeal);

        duckAmtKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "duck_amount", "DUCK", Palette::accentAmber);
        duckRelKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "duck_release", "RELEASE", Palette::accentAmber);

        mixKnob_     = std::make_unique<NativeRotaryKnob>(apvts, "mix", "MIX", Palette::accentTeal);
        outGainKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "output_gain", "OUTPUT", Palette::accentTeal);

        addAndMakeVisible(*decayKnob_);
        addAndMakeVisible(*preDelayKnob_);
        addAndMakeVisible(*sizeKnob_);
        addAndMakeVisible(*diffusionKnob_);
        addAndMakeVisible(*modulationKnob_);
        addAndMakeVisible(*shimmerKnob_);
        addAndMakeVisible(*freezeToggle_);

        addChildComponent(*irPresetCombo_);
        addChildComponent(loadIrBtn_);
        addChildComponent(*irReverseToggle_);
        addChildComponent(*irTrimKnob_);

        addAndMakeVisible(*lowCutKnob_);
        addAndMakeVisible(*highCutKnob_);
        addAndMakeVisible(*widthKnob_);
        addAndMakeVisible(*duckAmtKnob_);
        addAndMakeVisible(*duckRelKnob_);
        addAndMakeVisible(duckGrMeter_);
        addAndMakeVisible(*mixKnob_);
        addAndMakeVisible(*outGainKnob_);
    }

    duckGrLabel_.setText("-0.0 dB", juce::dontSendNotification);
    duckGrLabel_.setFont(Typography::fontSmall(true));
    duckGrLabel_.setColour(juce::Label::textColourId, Palette::accentAmber);
    duckGrLabel_.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(duckGrLabel_);

    updateModeTabStates();
    setSize(700, 395);
    startTimerHz(30);
}

MultiReverbPopOutView::~MultiReverbPopOutView() {
    stopTimer();
}

bool MultiReverbPopOutView::isInterestedInFileDrag(const juce::StringArray& files) {
    for (const auto& f : files) {
        if (isSupportedIrExtension(f)) return true;
    }
    return false;
}

void MultiReverbPopOutView::filesDropped(const juce::StringArray& files, int, int) {
    auto* rev = dynamic_cast<MultiReverbDevice*>(device_.get());
    if (!rev) return;
    for (const auto& f : files) {
        if (isSupportedIrExtension(f)) {
            if (rev->loadCustomIrFile(juce::File(f))) {
                setModeIndex(4); // Switch to Convolution
                break;
            }
        }
    }
}

void MultiReverbPopOutView::browseAndLoadIr() {
    auto* rev = dynamic_cast<MultiReverbDevice*>(device_.get());
    if (!rev) return;
    fileChooser_ = std::make_unique<juce::FileChooser>(
        "Select Impulse Response", juce::File{}, "*.wav;*.aif;*.aiff;*.flac");
    juce::Component::SafePointer<MultiReverbPopOutView> safeThis(this);
    fileChooser_->launchAsync(
        juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [safeThis](const juce::FileChooser& fc) {
            if (!safeThis) return;
            const auto f = fc.getResult();
            if (f.existsAsFile()) {
                if (auto* r = dynamic_cast<MultiReverbDevice*>(safeThis->device_.get())) {
                    if (r->loadCustomIrFile(f)) {
                        safeThis->setModeIndex(4);
                    }
                }
            }
        });
}

void MultiReverbPopOutView::setModeIndex(int idx) {
    if (!device_) return;
    if (auto* p = device_->getApvts().getParameter("mode")) {
        p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(idx)));
    }
    updateModeTabStates();
    repaint();
}

void MultiReverbPopOutView::updateModeTabStates() {
    const int mode = device_ ? static_cast<int>(std::lround(getRawParam(*device_, "mode", 1.0f))) : 1;
    for (int i = 0; i < 5; ++i) {
        const bool active = (i == mode);
        const juce::Colour accent = (i == 3) ? Palette::accentAmber : Palette::accentTeal;
        modeTabs_[static_cast<size_t>(i)].setColour(
            juce::TextButton::buttonColourId, active ? accent.withAlpha(0.28f) : Palette::recessedBg);
        modeTabs_[static_cast<size_t>(i)].setColour(
            juce::TextButton::textColourOffId, active ? Palette::textPrimary : Palette::textMuted);
    }

    const bool isConv = (mode == 4);
    if (decayKnob_)      decayKnob_->setVisible(!isConv);
    if (sizeKnob_)       sizeKnob_->setVisible(!isConv);
    if (diffusionKnob_)  diffusionKnob_->setVisible(!isConv);
    if (modulationKnob_) modulationKnob_->setVisible(!isConv);
    if (shimmerKnob_)    { shimmerKnob_->setVisible(!isConv); shimmerKnob_->setEnabled(mode == 3); }
    if (freezeToggle_)   freezeToggle_->setVisible(!isConv);

    if (irPresetCombo_)   irPresetCombo_->setVisible(isConv);
    loadIrBtn_.setVisible(isConv);
    if (irReverseToggle_) irReverseToggle_->setVisible(isConv);
    if (irTrimKnob_)      irTrimKnob_->setVisible(isConv);
}

void MultiReverbPopOutView::timerCallback() {
    if (!device_) return;
    updateModeTabStates();

    scopeCount_ = device_->copyScopeSamples(scopeBuf_.data(), static_cast<int>(scopeBuf_.size()));
    const float grDb = device_->getTelemetry().grDb;
    duckGrMeter_.setGainReductionDb(grDb);
    duckGrLabel_.setText("-" + juce::String(grDb, 1) + " dB", juce::dontSendNotification);
    repaint(displayBounds_);
}

void MultiReverbPopOutView::resized() {
    auto b = getLocalBounds().reduced(6);

    // Top row: Mode tabs
    auto tabRow = b.removeFromTop(26);
    const int tabW = 98;
    for (int i = 0; i < 5; ++i) {
        modeTabs_[static_cast<size_t>(i)].setBounds(tabRow.removeFromLeft(tabW));
        tabRow.removeFromLeft(6);
    }
    b.removeFromTop(6);

    // Live decay / IR / filter visualization
    displayBounds_ = b.removeFromTop(92);
    b.removeFromTop(8);

    // Middle row: Space / Convolution IR (full width)
    spaceCard_ = b.removeFromTop(128);
    b.removeFromTop(8);

    // Bottom row: Tone/Stereo | Auto-Ducking | Output
    auto botRow = b;
    toneCard_ = botRow.removeFromLeft(static_cast<int>(botRow.getWidth() * 0.40f));
    botRow.removeFromLeft(8);
    duckCard_ = botRow.removeFromLeft(static_cast<int>(botRow.getWidth() * 0.56f));
    botRow.removeFromLeft(8);
    outputCard_ = botRow;

    // Layout Space card (algorithmic controls)
    {
        auto sc = spaceCard_.reduced(8, 6);
        sc.removeFromTop(18);
        auto scCopy = sc;
        auto freezeCol = scCopy.removeFromRight(84);
        if (freezeToggle_) {
            freezeToggle_->setBounds(freezeCol.withSizeKeepingCentre(76, 28));
        }
        scCopy.removeFromRight(6);
        const int kw = scCopy.getWidth() / 6;
        if (decayKnob_)      decayKnob_->setBounds(scCopy.removeFromLeft(kw));
        if (preDelayKnob_)   preDelayKnob_->setBounds(scCopy.removeFromLeft(kw));
        if (sizeKnob_)       sizeKnob_->setBounds(scCopy.removeFromLeft(kw));
        if (diffusionKnob_)  diffusionKnob_->setBounds(scCopy.removeFromLeft(kw));
        if (modulationKnob_) modulationKnob_->setBounds(scCopy.removeFromLeft(kw));
        if (shimmerKnob_)    shimmerKnob_->setBounds(scCopy);

        // Convolution controls layout in same Space card
        auto cc = sc;
        cc.removeFromLeft(kw); // leave space for preDelayKnob_ (positioned in first slot or alongside)
        // Re-layout cleanly: [IR Preset + Load IR] | [IR Trim] | [IR Reverse] | [Pre-Delay]
        auto convArea = sc;
        auto leftCol = convArea.removeFromLeft(220);
        if (irPresetCombo_) {
            irPresetCombo_->setBounds(leftCol.removeFromTop(42));
        }
        leftCol.removeFromTop(6);
        loadIrBtn_.setBounds(leftCol.removeFromTop(26).withWidth(110));
        convArea.removeFromLeft(14);
        if (irTrimKnob_) irTrimKnob_->setBounds(convArea.removeFromLeft(110));
        convArea.removeFromLeft(12);
        if (irReverseToggle_) {
            irReverseToggle_->setBounds(convArea.removeFromLeft(100).withSizeKeepingCentre(92, 28));
        }
    }

    // Layout Tone & Stereo card
    {
        auto tc = toneCard_.reduced(8, 6);
        tc.removeFromTop(18);
        const int kw = tc.getWidth() / 3;
        if (lowCutKnob_)  lowCutKnob_->setBounds(tc.removeFromLeft(kw));
        if (highCutKnob_) highCutKnob_->setBounds(tc.removeFromLeft(kw));
        if (widthKnob_)   widthKnob_->setBounds(tc);
    }

    // Layout Auto-Ducking card
    {
        auto dc = duckCard_.reduced(8, 6);
        dc.removeFromTop(18);
        auto meterCol = dc.removeFromRight(56);
        duckGrLabel_.setBounds(meterCol.removeFromBottom(14));
        duckGrMeter_.setBounds(meterCol.reduced(16, 2));
        dc.removeFromRight(6);
        const int kw = dc.getWidth() / 2;
        if (duckAmtKnob_) duckAmtKnob_->setBounds(dc.removeFromLeft(kw));
        if (duckRelKnob_) duckRelKnob_->setBounds(dc);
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

void MultiReverbPopOutView::paint(juce::Graphics& g) {
    g.fillAll(Palette::canvasBg);

    auto db = displayBounds_.toFloat();
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(db, 5.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(db.reduced(0.5f), 5.0f, 1.0f);

    if (device_) {
        auto inner = db.reduced(10.0f, 8.0f);
        const int mode = static_cast<int>(std::lround(getRawParam(*device_, "mode", 1.0f)));
        const float decay = std::clamp(getRawParam(*device_, "decay", 2.4f), 0.2f, 15.0f);
        const float preMs = std::clamp(getRawParam(*device_, "pre_delay", 18.0f), 0.0f, 200.0f);
        const float lowCut = getRawParam(*device_, "low_cut", 120.0f);
        const float highCut = getRawParam(*device_, "high_cut", 8500.0f);
        const float shimmer = getRawParam(*device_, "shimmer", 35.0f);
        const bool freeze = getRawParam(*device_, "freeze", 0.0f) >= 0.5f;
        const float grDb = device_->getTelemetry().grDb;
        const float duckScale = std::pow(10.0f, -grDb / 20.0f);

        const juce::Colour accent = (mode == 3) ? Palette::accentAmber : Palette::accentTeal;

        auto decayArea = inner.removeFromLeft(inner.getWidth() * 0.64f);
        const float preFrac = std::clamp(preMs / 200.0f, 0.0f, 0.22f);
        const float startX = decayArea.getX() + preFrac * decayArea.getWidth();
        const float envW = decayArea.getRight() - startX;

        if (preFrac > 0.01f) {
            g.setColour(Palette::border);
            g.drawVerticalLine(juce::roundToInt(startX), decayArea.getY() + 14.0f, decayArea.getBottom());
        }

        if (mode == 4) {
            if (auto* rev = dynamic_cast<MultiReverbDevice*>(device_.get())) {
                const auto irEnv = rev->getIrEnvelopeSnapshot();
                juce::Path p;
                p.startNewSubPath(startX, decayArea.getBottom());
                for (int i = 0; i < MultiReverbDevice::kIrEnvelopeBins; ++i) {
                    const float t = static_cast<float>(i) / static_cast<float>(MultiReverbDevice::kIrEnvelopeBins - 1);
                    const float x = startX + t * envW;
                    const float y = decayArea.getBottom() - irEnv[static_cast<size_t>(i)] * duckScale * (decayArea.getHeight() - 16.0f);
                    p.lineTo(x, y);
                }
                p.lineTo(decayArea.getRight(), decayArea.getBottom());
                p.closeSubPath();
                g.setColour(Palette::accentTeal.withAlpha(0.22f));
                g.fillPath(p);
                g.setColour(Palette::accentTeal);
                g.strokePath(p, juce::PathStrokeType(1.5f));
            }
        } else {
            juce::Path env;
            env.startNewSubPath(startX, decayArea.getBottom());
            env.lineTo(startX, decayArea.getY() + 14.0f);
            constexpr int kPts = 48;
            for (int i = 1; i <= kPts; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(kPts);
                const float yNorm = (freeze ? 0.90f : std::exp(-t * (6.0f / std::max(0.3f, decay)))) * duckScale;
                const float x = startX + t * envW;
                const float y = decayArea.getBottom() - yNorm * (decayArea.getHeight() - 16.0f);
                env.lineTo(x, y);
            }
            env.lineTo(decayArea.getRight(), decayArea.getBottom());
            env.closeSubPath();

            g.setColour(accent.withAlpha(0.18f));
            g.fillPath(env);
            g.setColour(accent);
            g.strokePath(env, juce::PathStrokeType(1.5f));
        }

        if (scopeCount_ > 1) {
            const float midY = decayArea.getCentreY() + 6.0f;
            juce::Path p;
            for (int i = 0; i < scopeCount_; ++i) {
                const float x = decayArea.getX() + (static_cast<float>(i) / static_cast<float>(scopeCount_ - 1)) * decayArea.getWidth();
                const float y = midY - std::clamp(scopeBuf_[static_cast<size_t>(i)], -1.0f, 1.0f) * (decayArea.getHeight() * 0.30f);
                if (i == 0) p.startNewSubPath(x, y);
                else p.lineTo(x, y);
            }
            g.setColour(Palette::textPrimary.withAlpha(0.35f));
            g.strokePath(p, juce::PathStrokeType(1.1f));
        }

        inner.removeFromLeft(12.0f);
        auto filtArea = inner;
        g.setColour(Palette::border.withAlpha(0.5f));
        g.drawRect(filtArea.withTrimmedTop(14.0f), 1.0f);

        auto fPlot = filtArea.withTrimmedTop(16.0f).reduced(4.0f, 4.0f);
        const float logMin = std::log10(20.0f);
        const float logMax = std::log10(20000.0f);
        const float lcX = fPlot.getX() + ((std::log10(std::clamp(lowCut, 20.0f, 20000.0f)) - logMin) / (logMax - logMin)) * fPlot.getWidth();
        const float hcX = fPlot.getX() + ((std::log10(std::clamp(highCut, 20.0f, 20000.0f)) - logMin) / (logMax - logMin)) * fPlot.getWidth();

        juce::Path filtPath;
        filtPath.startNewSubPath(fPlot.getX(), fPlot.getBottom());
        filtPath.lineTo(lcX, fPlot.getY() + 4.0f);
        filtPath.lineTo(hcX, fPlot.getY() + 4.0f);
        filtPath.lineTo(fPlot.getRight(), fPlot.getBottom());
        filtPath.closeSubPath();

        g.setColour(accent.withAlpha(0.22f));
        g.fillPath(filtPath);
        g.setColour(accent);
        g.strokePath(filtPath, juce::PathStrokeType(1.4f));

        g.setColour(Palette::textMuted);
        g.setFont(Typography::fontSmall(true));
        juce::String readout;
        if (mode == 4) {
            auto* rev = dynamic_cast<MultiReverbDevice*>(device_.get());
            const auto customName = rev ? rev->getCustomIrName() : std::string{};
            readout = "CONVOLUTION  |  PRE " + juce::String(preMs, 0) + " ms  |  "
                + (customName.empty() ? juce::String("Factory IR") : juce::String(customName));
        } else {
            readout = "DECAY " + (freeze ? juce::String("FROZEN") : juce::String(decay, 2) + " s")
                + "  |  PRE " + juce::String(preMs, 0) + " ms";
            if (mode == 3) {
                readout += "  |  SHIMMER " + juce::String(shimmer, 0) + "%";
            }
        }
        g.drawText(readout, decayArea.removeFromTop(14.0f), juce::Justification::topLeft, true);
        g.drawText("EQ " + juce::String(lowCut, 0) + " - " + juce::String(highCut, 0) + " Hz",
                   filtArea.removeFromTop(14.0f), juce::Justification::topRight, true);
    }

    const int mode = device_ ? static_cast<int>(std::lround(getRawParam(*device_, "mode", 1.0f))) : 1;
    drawNativeCard(g, spaceCard_.toFloat(), mode == 4 ? "CONVOLUTION IR" : "SPACE & CHARACTER", Palette::accentTeal);
    drawNativeCard(g, toneCard_.toFloat(), "TONE & STEREO", Palette::accentTeal);
    drawNativeCard(g, duckCard_.toFloat(), "AUTO-DUCKING (DRY / SIDECHAIN)", Palette::accentAmber);
    drawNativeCard(g, outputCard_.toFloat(), "OUTPUT", Palette::accentTeal);
}

} // namespace angeldaw
