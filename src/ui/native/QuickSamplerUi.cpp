#include "QuickSamplerUi.h"
#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
juce::String midiNoteName(int midi) {
    static const char* kNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int note = ((midi % 12) + 12) % 12;
    const int oct = (midi / 12) - 2; // C1 = 36
    return juce::String(kNames[note]) + juce::String(oct);
}

void styleActionButton(juce::TextButton& btn, juce::Colour accent = Palette::accentAmber, bool active = false) {
    btn.setColour(juce::TextButton::buttonColourId, active ? accent.withAlpha(0.25f) : Palette::recessedBg);
    btn.setColour(juce::TextButton::buttonOnColourId, accent.withAlpha(0.35f));
    btn.setColour(juce::TextButton::textColourOffId, active ? Palette::textPrimary : Palette::textMuted);
    btn.setColour(juce::TextButton::textColourOnId, Palette::textPrimary);
}
} // namespace

// =============================================================================
// QuickSamplerStripViz
// =============================================================================
QuickSamplerStripViz::QuickSamplerStripViz(QuickSamplerDevice& device) : device_(device) {}

void QuickSamplerStripViz::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat();
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(b, 4.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(b.reduced(0.5f), 4.0f, 1.0f);

    auto inner = b.reduced(3.0f);
    const auto asset = device_.getSampleAsset();

    if (asset && asset->isValid() && !asset->peakMax.empty()) {
        const int bins = static_cast<int>(asset->peakMax.size());
        const float midY = inner.getCentreY();
        const float halfH = inner.getHeight() * 0.44f;

        g.setColour(Palette::accentAmber.withAlpha(0.85f));
        for (int i = 0; i < bins; ++i) {
            const float nx = static_cast<float>(i) / static_cast<float>(std::max(1, bins - 1));
            const float x = inner.getX() + nx * inner.getWidth();
            const float yTop = midY - asset->peakMax[static_cast<size_t>(i)] * halfH;
            const float yBot = midY - asset->peakMin[static_cast<size_t>(i)] * halfH;
            g.drawVerticalLine(static_cast<int>(std::round(x)),
                               std::min(yTop, yBot),
                               std::max(yTop, yBot) + 0.5f);
        }

        // Playheads
        std::array<float, SamplerVoiceCore::kMaxPlayheadTelemetry> ph{};
        device_.copyPlayheads(ph);
        g.setColour(Palette::accentTeal);
        for (float norm : ph) {
            if (norm >= 0.0f && norm <= 1.0f) {
                const float px = inner.getX() + norm * inner.getWidth();
                g.drawVerticalLine(static_cast<int>(std::round(px)), inner.getY(), inner.getBottom());
            }
        }
    } else {
        g.setColour(Palette::textMuted);
        g.setFont(Typography::fontMicro());
        g.drawText("Drop Sample", inner, juce::Justification::centred);
    }

    // Mode badge
    const int mode = static_cast<int>(std::lround(
        device_.getApvts().getRawParameterValue("mode")->load()));
    const juce::String badge = (mode == 1) ? "1-SHOT" : (mode == 2 ? "SLICE" : "CLASSIC");
    auto badgeRect = inner.removeFromTop(12.0f).removeFromRight(46.0f);
    g.setColour(Palette::panelBg.withAlpha(0.85f));
    g.fillRoundedRectangle(badgeRect, 2.5f);
    g.setColour(Palette::accentAmber);
    g.setFont(Typography::fontMicro(true));
    g.drawText(badge, badgeRect, juce::Justification::centred);
}

// =============================================================================
// SlicePadStrip
// =============================================================================
QuickSamplerPopOutView::SlicePadStrip::SlicePadStrip(QuickSamplerDevice& device)
    : device_(device) {}

void QuickSamplerPopOutView::SlicePadStrip::setActiveSliceCount(int count) {
    if (sliceCount_ != count) {
        sliceCount_ = count;
        repaint();
    }
}

int QuickSamplerPopOutView::SlicePadStrip::padIndexAt(juce::Point<int> pos) const noexcept {
    const int w = getWidth();
    if (w <= 0) return -1;
    const float padW = static_cast<float>(w) / 16.0f;
    const int idx = static_cast<int>(static_cast<float>(pos.x) / padW);
    return (idx >= 0 && idx < 16) ? idx : -1;
}

void QuickSamplerPopOutView::SlicePadStrip::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat();
    const float gap = 3.0f;
    const float padW = (b.getWidth() - gap * 15.0f) / 16.0f;

    for (int i = 0; i < 16; ++i) {
        const float x = b.getX() + static_cast<float>(i) * (padW + gap);
        juce::Rectangle<float> r(x, b.getY(), padW, b.getHeight());
        const bool hasSlice = (i < sliceCount_);
        const bool pressed = (i == pressedPad_);

        g.setColour(pressed ? Palette::accentAmber.withAlpha(0.35f)
                            : (hasSlice ? Palette::cardBg : Palette::recessedBg));
        g.fillRoundedRectangle(r, 4.0f);

        g.setColour(pressed ? Palette::accentAmber
                            : (hasSlice ? Palette::accentAmber.withAlpha(0.55f) : Palette::border));
        g.drawRoundedRectangle(r.reduced(0.5f), 4.0f, 1.0f);

        g.setColour(hasSlice ? Palette::textPrimary : Palette::textMuted.withAlpha(0.5f));
        g.setFont(Typography::fontMicro(true));
        auto top = r.removeFromTop(r.getHeight() * 0.55f);
        g.drawText("S" + juce::String(i + 1), top, juce::Justification::centredBottom);
        g.setColour(Palette::textMuted);
        g.setFont(Typography::fontMicro(false));
        g.drawText(midiNoteName(36 + i), r, juce::Justification::centredTop);
    }
}

void QuickSamplerPopOutView::SlicePadStrip::mouseDown(const juce::MouseEvent& e) {
    const int idx = padIndexAt(e.getPosition());
    if (idx >= 0) {
        pressedPad_ = idx;
        device_.triggerPreviewNote(36 + idx, 0.85f);
        repaint();
    }
}

void QuickSamplerPopOutView::SlicePadStrip::mouseUp(const juce::MouseEvent&) {
    if (pressedPad_ >= 0) {
        device_.releasePreviewNote(36 + pressedPad_);
        pressedPad_ = -1;
        repaint();
    }
}

// =============================================================================
// QuickSamplerPopOutView
// =============================================================================
QuickSamplerPopOutView::QuickSamplerPopOutView(std::shared_ptr<QuickSamplerDevice> device)
    : device_(std::move(device)),
      reverseToggle_(device_->getApvts(), "reverse", "Reverse", Palette::accentAmber),
      slicePadStrip_(*device_),
      gainKnob_(device_->getApvts(), "gain", "Gain", Palette::accentAmber),
      panKnob_(device_->getApvts(), "pan", "Pan", Palette::accentAmber),
      rootKeyKnob_(device_->getApvts(), "root_key", "Sample Key", Palette::accentAmber),
      transposeKnob_(device_->getApvts(), "transpose", "Transp", Palette::accentAmber),
      detuneKnob_(device_->getApvts(), "detune", "Detune", Palette::accentAmber),
      glideKnob_(device_->getApvts(), "glide", "Glide", Palette::accentAmber),
      polyphonyKnob_(device_->getApvts(), "polyphony", "Voices", Palette::accentAmber),
      monoLegatoToggle_(device_->getApvts(), "mono_legato", "Mono/Leg", Palette::accentAmber),
      loopModeCombo_(device_->getApvts(), "loop_mode", "Loop"),
      loopXfadeKnob_(device_->getApvts(), "loop_xfade", "Xfade", Palette::accentAmber),
      ampAttackKnob_(device_->getApvts(), "amp_attack", "Attack", Palette::accentAmber),
      ampDecayKnob_(device_->getApvts(), "amp_decay", "Decay", Palette::accentAmber),
      ampSustainKnob_(device_->getApvts(), "amp_sustain", "Sustain", Palette::accentAmber),
      ampReleaseKnob_(device_->getApvts(), "amp_release", "Release", Palette::accentAmber),
      oneshotGateToggle_(device_->getApvts(), "oneshot_gate", "Gate", Palette::accentAmber),
      oneshotChokeToggle_(device_->getApvts(), "oneshot_choke", "Cut Self", Palette::accentAmber),
      fadeInKnob_(device_->getApvts(), "fade_in", "Fade In", Palette::accentAmber),
      fadeOutKnob_(device_->getApvts(), "fade_out", "Fade Out", Palette::accentAmber),
      pitchEnvAmtKnob_(device_->getApvts(), "pitch_env_amt", "Pitch Env", Palette::accentAmber),
      pitchEnvDecayKnob_(device_->getApvts(), "pitch_env_decay", "P.Decay", Palette::accentAmber),
      filterEnabledToggle_(device_->getApvts(), "filter_enabled", "Filter On", Palette::accentTeal),
      filterTypeCombo_(device_->getApvts(), "filter_type", "Type"),
      cutoffKnob_(device_->getApvts(), "cutoff", "Cutoff", Palette::accentTeal),
      resKnob_(device_->getApvts(), "res", "Res", Palette::accentTeal),
      driveKnob_(device_->getApvts(), "drive", "Drive", Palette::accentAmber),
      keyTrackKnob_(device_->getApvts(), "key_track", "KeyTrk", Palette::accentTeal),
      filtAttackKnob_(device_->getApvts(), "filt_attack", "Attack", Palette::accentTeal),
      filtDecayKnob_(device_->getApvts(), "filt_decay", "Decay", Palette::accentTeal),
      filtSustainKnob_(device_->getApvts(), "filt_sustain", "Sustain", Palette::accentTeal),
      filtReleaseKnob_(device_->getApvts(), "filt_release", "Release", Palette::accentTeal),
      filtEnvAmtKnob_(device_->getApvts(), "filt_env_amt", "Env Amt", Palette::accentTeal),
      lfoTargetCombo_(device_->getApvts(), "lfo_target", "Target"),
      lfoShapeCombo_(device_->getApvts(), "lfo_shape", "Shape"),
      lfoSyncToggle_(device_->getApvts(), "lfo_sync", "Sync", Palette::accentTeal),
      lfoRateKnob_(device_->getApvts(), "lfo_rate", "Rate", Palette::accentTeal),
      lfoSyncRateCombo_(device_->getApvts(), "lfo_rate_sync", "Sync Rate"),
      lfoDepthKnob_(device_->getApvts(), "lfo_depth", "Depth", Palette::accentTeal),
      velToVolKnob_(device_->getApvts(), "vel_to_vol", "Vel->Vol", Palette::accentAmber),
      velToFilterKnob_(device_->getApvts(), "vel_to_filter", "Vel->Filt", Palette::accentTeal),
      sliceMethodCombo_(device_->getApvts(), "slice_method", "Slice By"),
      sliceSensitivityKnob_(device_->getApvts(), "slice_sensitivity", "Sens", Palette::accentAmber),
      sliceCountKnob_(device_->getApvts(), "slice_count", "Slices", Palette::accentAmber),
      slicePlayModeCombo_(device_->getApvts(), "slice_play_mode", "Play Mode") {

    const char* modeNames[3] = { "CLASSIC", "1-SHOT", "SLICE" };
    for (int i = 0; i < 3; ++i) {
        modeButtons_[static_cast<size_t>(i)].setButtonText(modeNames[i]);
        modeButtons_[static_cast<size_t>(i)].onClick = [this, i] {
            if (auto* p = device_->getApvts().getParameter("mode")) {
                p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(i)));
            }
            updateModeVisibility();
        };
        addAndMakeVisible(modeButtons_[static_cast<size_t>(i)]);
    }

    sampleInfoLabel_.setText("No sample loaded — drop audio file or click Load...", juce::dontSendNotification);
    sampleInfoLabel_.setFont(Typography::fontSmall());
    sampleInfoLabel_.setColour(juce::Label::textColourId, Palette::textMuted);
    sampleInfoLabel_.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(sampleInfoLabel_);

    styleActionButton(loadBtn_, Palette::accentAmber);
    loadBtn_.onClick = [this] { openLoadFileChooser(); };
    addAndMakeVisible(loadBtn_);

    styleActionButton(autoRootBtn_, Palette::accentAmber);
    autoRootBtn_.onClick = [this] { device_->autoDetectRootKey(); };
    addAndMakeVisible(autoRootBtn_);

    addAndMakeVisible(reverseToggle_);

    styleActionButton(normalizeBtn_, Palette::accentAmber);
    normalizeBtn_.onClick = [this] { device_->normalizeSample(); };
    addAndMakeVisible(normalizeBtn_);

    styleActionButton(sliceToRackBtn_, Palette::accentTeal);
    sliceToRackBtn_.onClick = [this] {
        if (device_->onSliceToDrumRackRequested) {
            device_->onSliceToDrumRackRequested();
        }
    };
    addAndMakeVisible(sliceToRackBtn_);

    // Waveform callbacks
    waveform_.onFileDropped = [this](const juce::File& file) {
        device_->loadSampleAsync(file);
    };
    waveform_.onStartEndChanged = [this](float startNorm, float endNorm) {
        if (auto* pS = device_->getApvts().getParameter("sample_start")) {
            pS->setValueNotifyingHost(pS->convertTo0to1(startNorm));
        }
        if (auto* pE = device_->getApvts().getParameter("sample_end")) {
            pE->setValueNotifyingHost(pE->convertTo0to1(endNorm));
        }
    };
    waveform_.onLoopRangeChanged = [this](float ls, float le) {
        if (auto* pS = device_->getApvts().getParameter("loop_start")) {
            pS->setValueNotifyingHost(pS->convertTo0to1(ls));
        }
        if (auto* pE = device_->getApvts().getParameter("loop_end")) {
            pE->setValueNotifyingHost(pE->convertTo0to1(le));
        }
    };
    waveform_.onSliceMoved = [this](int idx, float newNorm) {
        auto markers = device_->getSliceMarkersNorm();
        if (idx >= 0 && idx < static_cast<int>(markers.size())) {
            markers[static_cast<size_t>(idx)] = newNorm;
            device_->setSliceMarkersNorm(markers);
            if (auto* p = device_->getApvts().getParameter("slice_method")) {
                p->setValueNotifyingHost(p->convertTo0to1(3.0f)); // Manual
            }
            updateWaveformFromDevice();
        }
    };
    waveform_.onSliceToggledAt = [this](float norm) {
        auto markers = device_->getSliceMarkersNorm();
        int removeIdx = -1;
        for (int i = 1; i < static_cast<int>(markers.size()); ++i) {
            if (std::abs(markers[static_cast<size_t>(i)] - norm) < 0.015f) {
                removeIdx = i;
                break;
            }
        }
        if (removeIdx >= 0) {
            markers.erase(markers.begin() + removeIdx);
        } else {
            markers.push_back(norm);
        }
        device_->setSliceMarkersNorm(markers);
        if (auto* p = device_->getApvts().getParameter("slice_method")) {
            p->setValueNotifyingHost(p->convertTo0to1(3.0f)); // Manual
        }
        updateWaveformFromDevice();
    };
    addAndMakeVisible(waveform_);
    addChildComponent(slicePadStrip_);

    // Rack tabs
    const char* tabNames[4] = { "SAMPLE / AMP", "FILTER / ENV", "LFO / MOD", "SLICE" };
    for (int i = 0; i < 4; ++i) {
        rackTabButtons_[static_cast<size_t>(i)].setButtonText(tabNames[i]);
        rackTabButtons_[static_cast<size_t>(i)].onClick = [this, i] {
            setActiveRackTab(static_cast<RackTab>(i));
        };
        addAndMakeVisible(rackTabButtons_[static_cast<size_t>(i)]);
    }

    // Add all rack controls
    for (auto* c : std::initializer_list<juce::Component*>{
             &gainKnob_, &panKnob_, &rootKeyKnob_, &transposeKnob_, &detuneKnob_, &glideKnob_,
             &polyphonyKnob_, &monoLegatoToggle_, &loopModeCombo_, &loopXfadeKnob_,
             &ampAttackKnob_, &ampDecayKnob_, &ampSustainKnob_, &ampReleaseKnob_,
             &oneshotGateToggle_, &oneshotChokeToggle_, &fadeInKnob_, &fadeOutKnob_,
             &pitchEnvAmtKnob_, &pitchEnvDecayKnob_,
             &filterEnabledToggle_, &filterTypeCombo_, &cutoffKnob_, &resKnob_, &driveKnob_, &keyTrackKnob_,
             &filtAttackKnob_, &filtDecayKnob_, &filtSustainKnob_, &filtReleaseKnob_, &filtEnvAmtKnob_,
             &lfoTargetCombo_, &lfoShapeCombo_, &lfoSyncToggle_, &lfoRateKnob_, &lfoSyncRateCombo_, &lfoDepthKnob_,
             &velToVolKnob_, &velToFilterKnob_,
             &sliceMethodCombo_, &sliceSensitivityKnob_, &sliceCountKnob_, &slicePlayModeCombo_,
             &resliceBtn_, &sliceTabToRackBtn_ }) {
        addChildComponent(c);
    }

    styleActionButton(resliceBtn_, Palette::accentAmber);
    resliceBtn_.onClick = [this] {
        const int method = static_cast<int>(std::lround(
            device_->getApvts().getRawParameterValue("slice_method")->load()));
        const float val = (method == 0)
            ? device_->getApvts().getRawParameterValue("slice_sensitivity")->load()
            : device_->getApvts().getRawParameterValue("slice_count")->load();
        device_->reslice(method, val);
        updateWaveformFromDevice();
    };

    styleActionButton(sliceTabToRackBtn_, Palette::accentTeal);
    sliceTabToRackBtn_.onClick = [this] {
        if (device_->onSliceToDrumRackRequested) {
            device_->onSliceToDrumRackRequested();
        }
    };

    setSize(820, 500);
    setActiveRackTab(RackTab::SampleAmp);
    updateModeVisibility();
    updateWaveformFromDevice();
    startTimerHz(30);
}

QuickSamplerPopOutView::~QuickSamplerPopOutView() {
    stopTimer();
}

void QuickSamplerPopOutView::openLoadFileChooser() {
    fileChooser_ = std::make_unique<juce::FileChooser>(
        "Load Sample", juce::File(), "*.wav;*.aiff;*.aif;*.flac;*.ogg;*.mp3");
    fileChooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this](const juce::FileChooser& fc) {
                                  const auto f = fc.getResult();
                                  if (f.existsAsFile()) {
                                      device_->loadSampleAsync(f, f.getFullPathName().toStdString());
                                  }
                              });
}

void QuickSamplerPopOutView::setActiveRackTab(RackTab tab) {
    activeTab_ = tab;
    for (int i = 0; i < 4; ++i) {
        styleActionButton(rackTabButtons_[static_cast<size_t>(i)], Palette::accentAmber,
                          i == static_cast<int>(activeTab_));
    }
    updateModeVisibility();
    resized();
}

void QuickSamplerPopOutView::updateModeVisibility() {
    if (!device_) return;
    const int mode = static_cast<int>(std::lround(
        device_->getApvts().getRawParameterValue("mode")->load()));
    const bool isClassic = (mode == 0);
    const bool isOneShot = (mode == 1);
    const bool isSlice = (mode == 2);

    for (int i = 0; i < 3; ++i) {
        styleActionButton(modeButtons_[static_cast<size_t>(i)], Palette::accentAmber, i == mode);
    }

    slicePadStrip_.setVisible(isSlice);
    waveform_.setSliceMode(isSlice);
    sliceToRackBtn_.setEnabled(isSlice);

    const bool tab0 = (activeTab_ == RackTab::SampleAmp);
    const bool tab1 = (activeTab_ == RackTab::FilterEnv);
    const bool tab2 = (activeTab_ == RackTab::LfoMod);
    const bool tab3 = (activeTab_ == RackTab::Slice);

    // Tab 0
    gainKnob_.setVisible(tab0);
    panKnob_.setVisible(tab0);
    rootKeyKnob_.setVisible(tab0 && !isSlice);
    transposeKnob_.setVisible(tab0);
    detuneKnob_.setVisible(tab0);
    glideKnob_.setVisible(tab0 && isClassic);
    polyphonyKnob_.setVisible(tab0 && isClassic);
    monoLegatoToggle_.setVisible(tab0 && isClassic);
    loopModeCombo_.setVisible(tab0 && isClassic);
    loopXfadeKnob_.setVisible(tab0 && isClassic);
    ampAttackKnob_.setVisible(tab0 && !isOneShot);
    ampDecayKnob_.setVisible(tab0 && !isOneShot);
    ampSustainKnob_.setVisible(tab0 && !isOneShot);
    ampReleaseKnob_.setVisible(tab0 && !isOneShot);

    oneshotGateToggle_.setVisible(tab0 && isOneShot);
    oneshotChokeToggle_.setVisible(tab0 && isOneShot);
    fadeInKnob_.setVisible(tab0 && isOneShot);
    fadeOutKnob_.setVisible(tab0 && isOneShot);
    pitchEnvAmtKnob_.setVisible(tab0 && isOneShot);
    pitchEnvDecayKnob_.setVisible(tab0 && isOneShot);

    // Tab 1
    filterEnabledToggle_.setVisible(tab1);
    filterTypeCombo_.setVisible(tab1);
    cutoffKnob_.setVisible(tab1);
    resKnob_.setVisible(tab1);
    driveKnob_.setVisible(tab1);
    keyTrackKnob_.setVisible(tab1);
    filtAttackKnob_.setVisible(tab1);
    filtDecayKnob_.setVisible(tab1);
    filtSustainKnob_.setVisible(tab1);
    filtReleaseKnob_.setVisible(tab1);
    filtEnvAmtKnob_.setVisible(tab1);

    // Tab 2
    const bool lfoSync = device_->getApvts().getRawParameterValue("lfo_sync")->load() > 0.5f;
    lfoTargetCombo_.setVisible(tab2);
    lfoShapeCombo_.setVisible(tab2);
    lfoSyncToggle_.setVisible(tab2);
    lfoRateKnob_.setVisible(tab2 && !lfoSync);
    lfoSyncRateCombo_.setVisible(tab2 && lfoSync);
    lfoDepthKnob_.setVisible(tab2);
    velToVolKnob_.setVisible(tab2);
    velToFilterKnob_.setVisible(tab2);

    // Tab 3
    const int sliceMethod = static_cast<int>(std::lround(
        device_->getApvts().getRawParameterValue("slice_method")->load()));
    sliceMethodCombo_.setVisible(tab3);
    sliceSensitivityKnob_.setVisible(tab3 && sliceMethod == 0);
    sliceCountKnob_.setVisible(tab3 && (sliceMethod == 1 || sliceMethod == 2));
    slicePlayModeCombo_.setVisible(tab3);
    resliceBtn_.setVisible(tab3);
    sliceTabToRackBtn_.setVisible(tab3);
}

void QuickSamplerPopOutView::updateWaveformFromDevice() {
    if (!device_) return;
    auto asset = device_->getSampleAsset();
    waveform_.setSampleAsset(asset);
    lastAssetVersion_ = device_->getAssetVersion();

    if (asset && asset->isValid()) {
        const double dur = static_cast<double>(asset->getNumSamples()) / std::max(1.0, asset->sampleRate);
        const int rootMidi = static_cast<int>(std::lround(
            device_->getApvts().getRawParameterValue("root_key")->load()));
        sampleInfoLabel_.setText(
            juce::String(asset->displayName) + "  |  Sample Key: " + midiNoteName(rootMidi)
                + "  |  " + juce::String(dur, 2) + " s",
            juce::dontSendNotification);
    } else {
        sampleInfoLabel_.setText("No sample loaded — drop audio file or click Load...", juce::dontSendNotification);
    }

    const auto markers = device_->getSliceMarkersNorm();
    waveform_.setSliceMarkersNorm(markers);
    slicePadStrip_.setActiveSliceCount(static_cast<int>(markers.size()));
}

void QuickSamplerPopOutView::timerCallback() {
    if (!device_) return;

    if (device_->getAssetVersion() != lastAssetVersion_) {
        updateWaveformFromDevice();
    }

    const auto& apvts = device_->getApvts();
    const int mode = static_cast<int>(std::lround(apvts.getRawParameterValue("mode")->load()));
    if (mode != lastMode_) {
        lastMode_ = mode;
        updateModeVisibility();
        resized();
    } else {
        // Keep sync/method conditional controls up to date
        updateModeVisibility();
    }

    const float sNorm = apvts.getRawParameterValue("sample_start")->load();
    const float eNorm = apvts.getRawParameterValue("sample_end")->load();
    waveform_.setStartEndNorm(sNorm, eNorm);

    const int loopMode = static_cast<int>(std::lround(apvts.getRawParameterValue("loop_mode")->load()));
    const float lsNorm = apvts.getRawParameterValue("loop_start")->load();
    const float leNorm = apvts.getRawParameterValue("loop_end")->load();
    waveform_.setLoopRangeNorm(mode == 0 && loopMode != 0, lsNorm, leNorm);

    std::array<float, SamplerVoiceCore::kMaxPlayheadTelemetry> ph{};
    device_->copyPlayheads(ph);
    waveform_.setPlayheads(ph);
}

void QuickSamplerPopOutView::paint(juce::Graphics& g) {
    g.fillAll(Palette::panelBg);

    auto b = getLocalBounds().reduced(10);
    b.removeFromTop(30); // top bar
    b.removeFromTop(6);

    const bool isSlice = (lastMode_ == 2);
    const int waveH = isSlice ? 180 : 228;
    b.removeFromTop(waveH);
    if (isSlice) {
        b.removeFromTop(6);
        b.removeFromTop(42);
    }
    b.removeFromTop(8);
    b.removeFromTop(26); // rack tabs
    b.removeFromTop(4);

    // Lower rack card background
    g.setColour(Palette::cardBg);
    g.fillRoundedRectangle(b.toFloat(), 6.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(b.toFloat().reduced(0.5f), 6.0f, 1.0f);
}

void QuickSamplerPopOutView::resized() {
    auto b = getLocalBounds().reduced(10);

    // Top bar
    auto topBar = b.removeFromTop(30);
    for (int i = 0; i < 3; ++i) {
        modeButtons_[static_cast<size_t>(i)].setBounds(topBar.removeFromLeft(64).reduced(1));
    }
    topBar.removeFromLeft(8);
    sliceToRackBtn_.setBounds(topBar.removeFromRight(124).reduced(1));
    normalizeBtn_.setBounds(topBar.removeFromRight(76).reduced(1));
    reverseToggle_.setBounds(topBar.removeFromRight(66).reduced(1));
    autoRootBtn_.setBounds(topBar.removeFromRight(74).reduced(1));
    loadBtn_.setBounds(topBar.removeFromRight(62).reduced(1));
    topBar.removeFromRight(6);
    sampleInfoLabel_.setBounds(topBar);

    b.removeFromTop(6);

    const bool isSlice = (lastMode_ == 2);
    const int waveH = isSlice ? 180 : 228;
    waveform_.setBounds(b.removeFromTop(waveH));

    if (isSlice) {
        b.removeFromTop(6);
        slicePadStrip_.setBounds(b.removeFromTop(42));
    }

    b.removeFromTop(8);

    // Rack tabs
    auto tabRow = b.removeFromTop(26);
    for (int i = 0; i < 4; ++i) {
        rackTabButtons_[static_cast<size_t>(i)].setBounds(tabRow.removeFromLeft(116).reduced(1));
    }
    b.removeFromTop(4);

    auto rack = b.reduced(10);
    if (activeTab_ == RackTab::SampleAmp) {
        const int colW = rack.getWidth() / 8;
        auto row1 = rack.removeFromTop(rack.getHeight() / 2);
        auto row2 = rack;

        gainKnob_.setBounds(row1.removeFromLeft(colW));
        panKnob_.setBounds(row1.removeFromLeft(colW));
        transposeKnob_.setBounds(row1.removeFromLeft(colW));
        detuneKnob_.setBounds(row1.removeFromLeft(colW));
        if (lastMode_ == 0) {
            rootKeyKnob_.setBounds(row1.removeFromLeft(colW));
            polyphonyKnob_.setBounds(row1.removeFromLeft(colW));
            glideKnob_.setBounds(row1.removeFromLeft(colW));
            monoLegatoToggle_.setBounds(row1.reduced(6, 18));

            ampAttackKnob_.setBounds(row2.removeFromLeft(colW));
            ampDecayKnob_.setBounds(row2.removeFromLeft(colW));
            ampSustainKnob_.setBounds(row2.removeFromLeft(colW));
            ampReleaseKnob_.setBounds(row2.removeFromLeft(colW));
            loopModeCombo_.setBounds(row2.removeFromLeft(colW * 2).reduced(6, 14));
            loopXfadeKnob_.setBounds(row2.removeFromLeft(colW));
        } else if (lastMode_ == 1) {
            rootKeyKnob_.setBounds(row1.removeFromLeft(colW));
            oneshotGateToggle_.setBounds(row1.removeFromLeft(colW).reduced(4, 18));
            oneshotChokeToggle_.setBounds(row1.removeFromLeft(colW).reduced(4, 18));

            fadeInKnob_.setBounds(row2.removeFromLeft(colW));
            fadeOutKnob_.setBounds(row2.removeFromLeft(colW));
            pitchEnvAmtKnob_.setBounds(row2.removeFromLeft(colW));
            pitchEnvDecayKnob_.setBounds(row2.removeFromLeft(colW));
        } else {
            ampAttackKnob_.setBounds(row2.removeFromLeft(colW));
            ampDecayKnob_.setBounds(row2.removeFromLeft(colW));
            ampSustainKnob_.setBounds(row2.removeFromLeft(colW));
            ampReleaseKnob_.setBounds(row2.removeFromLeft(colW));
        }
    } else if (activeTab_ == RackTab::FilterEnv) {
        const int colW = rack.getWidth() / 6;
        auto row1 = rack.removeFromTop(rack.getHeight() / 2);
        auto row2 = rack;

        filterEnabledToggle_.setBounds(row1.removeFromLeft(colW).reduced(8, 18));
        filterTypeCombo_.setBounds(row1.removeFromLeft(colW).reduced(4, 14));
        cutoffKnob_.setBounds(row1.removeFromLeft(colW));
        resKnob_.setBounds(row1.removeFromLeft(colW));
        driveKnob_.setBounds(row1.removeFromLeft(colW));
        keyTrackKnob_.setBounds(row1.removeFromLeft(colW));

        filtAttackKnob_.setBounds(row2.removeFromLeft(colW));
        filtDecayKnob_.setBounds(row2.removeFromLeft(colW));
        filtSustainKnob_.setBounds(row2.removeFromLeft(colW));
        filtReleaseKnob_.setBounds(row2.removeFromLeft(colW));
        filtEnvAmtKnob_.setBounds(row2.removeFromLeft(colW));
    } else if (activeTab_ == RackTab::LfoMod) {
        const int colW = rack.getWidth() / 6;
        auto row1 = rack.removeFromTop(rack.getHeight() / 2);
        auto row2 = rack;

        lfoTargetCombo_.setBounds(row1.removeFromLeft(colW).reduced(4, 14));
        lfoShapeCombo_.setBounds(row1.removeFromLeft(colW).reduced(4, 14));
        lfoSyncToggle_.setBounds(row1.removeFromLeft(colW).reduced(8, 18));
        auto rateSlot = row1.removeFromLeft(colW);
        lfoRateKnob_.setBounds(rateSlot);
        lfoSyncRateCombo_.setBounds(rateSlot.reduced(4, 14));
        lfoDepthKnob_.setBounds(row1.removeFromLeft(colW));

        velToVolKnob_.setBounds(row2.removeFromLeft(colW));
        velToFilterKnob_.setBounds(row2.removeFromLeft(colW));
    } else if (activeTab_ == RackTab::Slice) {
        const int colW = rack.getWidth() / 5;
        auto row1 = rack.removeFromTop(rack.getHeight() / 2);
        sliceMethodCombo_.setBounds(row1.removeFromLeft(colW).reduced(6, 14));
        auto paramSlot = row1.removeFromLeft(colW);
        sliceSensitivityKnob_.setBounds(paramSlot);
        sliceCountKnob_.setBounds(paramSlot);
        slicePlayModeCombo_.setBounds(row1.removeFromLeft(colW).reduced(6, 14));
        resliceBtn_.setBounds(row1.removeFromLeft(colW).reduced(10, 18));
        sliceTabToRackBtn_.setBounds(row1.removeFromLeft(colW).reduced(6, 18));
    }
}

} // namespace angeldaw
