#include "AudioCleanupWindow.h"
#include "../theme/AngelDawLookAndFeel.h"
#include "../theme/WindowChromeHelper.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <map>
#include <mutex>
#include <set>
#include <thread>

namespace angeldaw {

namespace {

class WaveformCompareStrip : public juce::Component {
public:
    WaveformCompareStrip() {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void setBuffers(std::shared_ptr<const juce::AudioBuffer<float>> dry,
                    std::shared_ptr<const juce::AudioBuffer<float>> cleaned) {
        dry_ = std::move(dry);
        cleaned_ = std::move(cleaned);
        rebuildPeaks();
        repaint();
    }

    void setPlayheadNormalized(double norm01) {
        const double clamped = std::clamp(norm01, 0.0, 1.0);
        if (std::abs(playheadNorm_ - clamped) > 0.001) {
            playheadNorm_ = clamped;
            repaint();
        }
    }

    void setShowingCleaned(bool cleanedActive) {
        if (showingCleaned_ != cleanedActive) {
            showingCleaned_ = cleanedActive;
            repaint();
        }
    }

    void paint(juce::Graphics& g) override {
        const auto bounds = getLocalBounds().toFloat();
        g.setColour(Palette::recessedBg);
        g.fillRoundedRectangle(bounds, 4.0f);
        g.setColour(Palette::border);
        g.drawRoundedRectangle(bounds.reduced(0.5f), 4.0f, 1.0f);

        if (dryPeaks_.empty()) {
            g.setColour(Palette::textMuted);
            g.setFont(AngelDawLookAndFeel::fontSmall());
            g.drawText("No audio clip selected for preview", bounds, juce::Justification::centred);
            return;
        }

        const float midY = bounds.getCentreY();
        const float halfH = (bounds.getHeight() - 10.0f) * 0.5f;
        const int nBins = static_cast<int>(dryPeaks_.size());
        const float w = bounds.getWidth() - 8.0f;
        const float x0 = bounds.getX() + 4.0f;

        // Draw Dry envelope in muted amber/slate
        g.setColour(showingCleaned_ ? Palette::textMuted.withAlpha(0.35f) : Palette::accentAmber.withAlpha(0.82f));
        for (int i = 0; i < nBins; ++i) {
            const float x = x0 + (static_cast<float>(i) / static_cast<float>(std::max(1, nBins))) * w;
            const float barW = std::max(1.0f, w / static_cast<float>(nBins) - 0.5f);
            const float h = std::max(1.0f, dryPeaks_[static_cast<size_t>(i)] * halfH);
            g.fillRect(x, midY - h, barW, h * 2.0f);
        }

        // Draw Cleaned envelope in teal
        if (!cleanedPeaks_.empty()) {
            g.setColour(showingCleaned_ ? Palette::accentTeal.withAlpha(0.88f) : Palette::accentTeal.withAlpha(0.35f));
            for (int i = 0; i < nBins && i < static_cast<int>(cleanedPeaks_.size()); ++i) {
                const float x = x0 + (static_cast<float>(i) / static_cast<float>(std::max(1, nBins))) * w;
                const float barW = std::max(1.0f, w / static_cast<float>(nBins) - 0.5f);
                const float h = std::max(1.0f, cleanedPeaks_[static_cast<size_t>(i)] * halfH);
                g.fillRect(x, midY - h, barW, h * 2.0f);
            }
        }

        // Playhead line
        const float px = x0 + static_cast<float>(playheadNorm_) * w;
        g.setColour(Palette::textPrimary);
        g.drawLine(px, bounds.getY() + 2.0f, px, bounds.getBottom() - 2.0f, 1.5f);

        // Legend badge
        g.setFont(AngelDawLookAndFeel::fontMicro(true));
        g.setColour(showingCleaned_ ? Palette::accentTeal : Palette::accentAmber);
        g.drawText(showingCleaned_ ? "CLEANED" : "DRY",
                   bounds.reduced(6.0f, 3.0f),
                   juce::Justification::topRight);
    }

    void mouseDown(const juce::MouseEvent& e) override {
        const float x0 = 4.0f;
        const float w = std::max(1.0f, static_cast<float>(getWidth()) - 8.0f);
        const double norm = std::clamp(static_cast<double>(e.position.x - x0) / static_cast<double>(w), 0.0, 1.0);
        if (onSeekNormalized) onSeekNormalized(norm);
    }

    std::function<void(double norm01)> onSeekNormalized;

private:
    void rebuildPeaks() {
        dryPeaks_.clear();
        cleanedPeaks_.clear();
        if (!dry_ || dry_->getNumSamples() <= 0) return;

        constexpr int kBins = 180;
        auto extract = [kBins](const juce::AudioBuffer<float>& buf) {
            std::vector<float> peaks(kBins, 0.0f);
            const int total = buf.getNumSamples();
            const int chans = buf.getNumChannels();
            for (int b = 0; b < kBins; ++b) {
                const int s0 = (b * total) / kBins;
                const int s1 = std::max(s0 + 1, ((b + 1) * total) / kBins);
                float pk = 0.0f;
                const int stride = std::max(1, (s1 - s0) / 64);
                for (int ch = 0; ch < chans; ++ch) {
                    const float* ptr = buf.getReadPointer(ch);
                    for (int s = s0; s < s1; s += stride) {
                        pk = std::max(pk, std::abs(ptr[s]));
                    }
                }
                peaks[static_cast<size_t>(b)] = std::clamp(pk, 0.0f, 1.0f);
            }
            return peaks;
        };

        dryPeaks_ = extract(*dry_);
        if (cleaned_ && cleaned_->getNumSamples() > 0) {
            cleanedPeaks_ = extract(*cleaned_);
        }
    }

    std::shared_ptr<const juce::AudioBuffer<float>> dry_;
    std::shared_ptr<const juce::AudioBuffer<float>> cleaned_;
    std::vector<float> dryPeaks_;
    std::vector<float> cleanedPeaks_;
    double playheadNorm_ = 0.0;
    bool showingCleaned_ = true;
};

struct TargetClipRef {
    std::string trackId;
    std::string trackName;
    std::string clipId;
    std::string clipName;
    std::string relativeFilePath;
};

} // namespace

class AudioCleanupWindow::ContentComponent : public juce::Component,
                                            private juce::Timer {
public:
    ContentComponent(ProjectModel& project,
                     AudioEngine& audioEngine,
                     AudioCleanupWindow::Callbacks callbacks,
                     std::function<void()> onCloseRequested)
        : project_(project),
          audioEngine_(audioEngine),
          callbacks_(std::move(callbacks)),
          onCloseRequested_(std::move(onCloseRequested)) {
        setSize(680, 620);

        // Scope selector
        scopeLabel_.setFont(AngelDawLookAndFeel::fontSmall(true));
        scopeLabel_.setColour(juce::Label::textColourId, Palette::textMuted);
        addAndMakeVisible(scopeLabel_);

        scopeCombo_.addItem("Selected Clip(s)", 1);
        scopeCombo_.addItem("Entire Track", 2);
        scopeCombo_.addItem("All Recorded Takes", 3);
        scopeCombo_.setSelectedId(1, juce::dontSendNotification);
        scopeCombo_.onChange = [this]() {
            trackCombo_.setEnabled(scopeCombo_.getSelectedId() == 2);
            refreshTargetsAndPreview(true);
        };
        addAndMakeVisible(scopeCombo_);

        trackLabel_.setFont(AngelDawLookAndFeel::fontSmall(true));
        trackLabel_.setColour(juce::Label::textColourId, Palette::textMuted);
        addAndMakeVisible(trackLabel_);

        trackCombo_.onChange = [this]() {
            if (scopeCombo_.getSelectedId() == 2) {
                refreshTargetsAndPreview(true);
            }
        };
        addAndMakeVisible(trackCombo_);

        targetSummaryLabel_.setFont(AngelDawLookAndFeel::fontSmall());
        targetSummaryLabel_.setColour(juce::Label::textColourId, Palette::accentTeal);
        addAndMakeVisible(targetSummaryLabel_);

        // Noise Profile section
        profileHeaderLabel_.setFont(AngelDawLookAndFeel::fontHeader());
        profileHeaderLabel_.setColour(juce::Label::textColourId, Palette::textPrimary);
        addAndMakeVisible(profileHeaderLabel_);

        profileCombo_.onChange = [this]() { onProfileSelected(); };
        addAndMakeVisible(profileCombo_);

        autoCaptureBtn_.setColour(juce::TextButton::buttonColourId, Palette::cardBg);
        autoCaptureBtn_.onClick = [this]() { captureNoiseFromPrimaryTarget(); };
        addAndMakeVisible(autoCaptureBtn_);

        saveProfileBtn_.setColour(juce::TextButton::buttonColourId, Palette::cardBg);
        saveProfileBtn_.onClick = [this]() { promptSaveProfile(); };
        addAndMakeVisible(saveProfileBtn_);

        deleteProfileBtn_.setColour(juce::TextButton::buttonColourId, Palette::cardBg);
        deleteProfileBtn_.onClick = [this]() { deleteSelectedSavedProfile(); };
        addAndMakeVisible(deleteProfileBtn_);

        humStatusBadge_.setFont(AngelDawLookAndFeel::fontSmall(true));
        humStatusBadge_.setColour(juce::Label::textColourId, Palette::accentAmber);
        addAndMakeVisible(humStatusBadge_);

        // Stage 1: Hum & Rumble
        stage1Header_.setFont(AngelDawLookAndFeel::fontHeader());
        stage1Header_.setColour(juce::Label::textColourId, Palette::textPrimary);
        addAndMakeVisible(stage1Header_);

        humEnableToggle_.setToggleState(params_.humRemovalEnabled, juce::dontSendNotification);
        humEnableToggle_.onClick = [this]() {
            params_.humRemovalEnabled = humEnableToggle_.getToggleState();
            schedulePreviewRender();
        };
        addAndMakeVisible(humEnableToggle_);

        humModeCombo_.addItem("Auto (50/60 Hz)", 1);
        humModeCombo_.addItem("50 Hz (EU)", 2);
        humModeCombo_.addItem("60 Hz (US)", 3);
        humModeCombo_.setSelectedId(1, juce::dontSendNotification);
        humModeCombo_.onChange = [this]() {
            params_.humMode = humModeCombo_.getSelectedId() - 1;
            schedulePreviewRender();
        };
        addAndMakeVisible(humModeCombo_);

        auto setupSlider = [this](juce::Slider& s, juce::Label& lbl, const juce::String& text,
                                  double minV, double maxV, double step, double initV,
                                  const juce::String& suffix, std::function<void(double)> onChange) {
            lbl.setText(text, juce::dontSendNotification);
            lbl.setFont(AngelDawLookAndFeel::fontSmall());
            lbl.setColour(juce::Label::textColourId, Palette::textMuted);
            addAndMakeVisible(lbl);

            s.setSliderStyle(juce::Slider::LinearHorizontal);
            s.setTextBoxStyle(juce::Slider::TextBoxRight, false, 56, 20);
            s.setRange(minV, maxV, step);
            s.setValue(initV, juce::dontSendNotification);
            s.setTextValueSuffix(suffix);
            s.onValueChange = [this, &s, onChange]() {
                onChange(s.getValue());
                schedulePreviewRender();
            };
            addAndMakeVisible(s);
        };

        setupSlider(humHarmonicsSlider_, humHarmonicsLabel_, "Harmonics", 1.0, 6.0, 1.0, params_.humHarmonics, "",
                    [this](double v) { params_.humHarmonics = static_cast<int>(std::llround(v)); });
        setupSlider(humQSlider_, humQLabel_, "Notch Q", 20.0, 60.0, 1.0, params_.humQ, "",
                    [this](double v) { params_.humQ = static_cast<float>(v); });

        rumbleEnableToggle_.setToggleState(params_.rumbleHpfEnabled, juce::dontSendNotification);
        rumbleEnableToggle_.onClick = [this]() {
            params_.rumbleHpfEnabled = rumbleEnableToggle_.getToggleState();
            schedulePreviewRender();
        };
        addAndMakeVisible(rumbleEnableToggle_);

        setupSlider(rumbleHzSlider_, rumbleHzLabel_, "HPF Cutoff", 40.0, 120.0, 1.0, params_.rumbleHpfHz, " Hz",
                    [this](double v) { params_.rumbleHpfHz = static_cast<float>(v); });

        // Stage 2: Spectral Denoise
        stage2Header_.setFont(AngelDawLookAndFeel::fontHeader());
        stage2Header_.setColour(juce::Label::textColourId, Palette::textPrimary);
        addAndMakeVisible(stage2Header_);

        spectralEnableToggle_.setToggleState(params_.spectralDenoiseEnabled, juce::dontSendNotification);
        spectralEnableToggle_.onClick = [this]() {
            params_.spectralDenoiseEnabled = spectralEnableToggle_.getToggleState();
            schedulePreviewRender();
        };
        addAndMakeVisible(spectralEnableToggle_);

        setupSlider(reductionSlider_, reductionLabel_, "Reduction", 0.0, 30.0, 0.5, params_.reductionDb, " dB",
                    [this](double v) { params_.reductionDb = static_cast<float>(v); });
        setupSlider(sensitivitySlider_, sensitivityLabel_, "Sensitivity", 0.5, 3.0, 0.05, params_.sensitivity, "x",
                    [this](double v) { params_.sensitivity = static_cast<float>(v); });
        setupSlider(smoothingSlider_, smoothingLabel_, "Smoothing", 0.0, 1.0, 0.05, params_.smoothing, "",
                    [this](double v) { params_.smoothing = static_cast<float>(v); });

        // Preview & A/B Audition
        waveformStrip_.onSeekNormalized = [this](double norm) {
            audioEngine_.setCleanupPreviewPositionNormalized(norm);
        };
        addAndMakeVisible(waveformStrip_);

        playPreviewBtn_.setColour(juce::TextButton::buttonColourId, Palette::cardBg);
        playPreviewBtn_.onClick = [this]() { togglePreviewPlay(); };
        addAndMakeVisible(playPreviewBtn_);

        dryBtn_.setClickingTogglesState(true);
        dryBtn_.setRadioGroupId(901);
        dryBtn_.setColour(juce::TextButton::buttonColourId, Palette::cardBg);
        dryBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::accentAmber);
        dryBtn_.setColour(juce::TextButton::textColourOnId, Palette::recessedBg);
        dryBtn_.onClick = [this]() {
            audioEngine_.setCleanupPreviewCleaned(false);
            waveformStrip_.setShowingCleaned(false);
        };
        addAndMakeVisible(dryBtn_);

        cleanedBtn_.setClickingTogglesState(true);
        cleanedBtn_.setRadioGroupId(901);
        cleanedBtn_.setToggleState(true, juce::dontSendNotification);
        cleanedBtn_.setColour(juce::TextButton::buttonColourId, Palette::cardBg);
        cleanedBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::accentTeal);
        cleanedBtn_.setColour(juce::TextButton::textColourOnId, Palette::recessedBg);
        cleanedBtn_.onClick = [this]() {
            audioEngine_.setCleanupPreviewCleaned(true);
            waveformStrip_.setShowingCleaned(true);
        };
        addAndMakeVisible(cleanedBtn_);

        // Footer
        statusLabel_.setFont(AngelDawLookAndFeel::fontSmall());
        statusLabel_.setColour(juce::Label::textColourId, Palette::textMuted);
        statusLabel_.setText("Non-destructive: writes 24-bit WAV to ./recordings/cleaned/ (Ctrl+Z to undo)",
                             juce::dontSendNotification);
        addAndMakeVisible(statusLabel_);

        applyBtn_.setColour(juce::TextButton::buttonColourId, Palette::accentTeal);
        applyBtn_.setColour(juce::TextButton::textColourOffId, Palette::recessedBg);
        applyBtn_.onClick = [this]() { applyCleanupBatch(); };
        addAndMakeVisible(applyBtn_);

        closeBtn_.setColour(juce::TextButton::buttonColourId, Palette::cardBg);
        closeBtn_.onClick = [this]() {
            audioEngine_.stopCleanupPreview();
            if (onCloseRequested_) onCloseRequested_();
        };
        addAndMakeVisible(closeBtn_);

        reloadSavedProfilesList();
        populateTrackCombo("");
        refreshTargetsAndPreview(true);
        startTimerHz(25);
    }

    ~ContentComponent() override {
        shuttingDown_.store(true, std::memory_order_release);
        stopTimer();
        audioEngine_.stopCleanupPreview();
        if (renderThread_.joinable()) {
            renderThread_.join();
        }
    }

    void setInitialTarget(CleanupScope scope, const std::string& trackId) {
        scopeCombo_.setSelectedId(static_cast<int>(scope) + 1, juce::dontSendNotification);
        trackCombo_.setEnabled(scope == CleanupScope::EntireTrack);
        populateTrackCombo(trackId);
        refreshTargetsAndPreview(true);
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(Palette::canvasBg);

        auto drawCard = [&g](juce::Rectangle<int> r) {
            g.setColour(Palette::panelBg);
            g.fillRoundedRectangle(r.toFloat(), 6.0f);
            g.setColour(Palette::border);
            g.drawRoundedRectangle(r.toFloat().reduced(0.5f), 6.0f, 1.0f);
        };

        drawCard(scopeCardBounds_);
        drawCard(profileCardBounds_);
        drawCard(stage1CardBounds_);
        drawCard(stage2CardBounds_);
        drawCard(previewCardBounds_);
    }

    void resized() override {
        auto area = getLocalBounds().reduced(12);

        // Scope card
        scopeCardBounds_ = area.removeFromTop(64);
        {
            auto r = scopeCardBounds_.reduced(10, 8);
            auto row1 = r.removeFromTop(24);
            scopeLabel_.setBounds(row1.removeFromLeft(50));
            scopeCombo_.setBounds(row1.removeFromLeft(165));
            row1.removeFromLeft(12);
            trackLabel_.setBounds(row1.removeFromLeft(46));
            trackCombo_.setBounds(row1.removeFromLeft(200));
            r.removeFromTop(4);
            targetSummaryLabel_.setBounds(r);
        }
        area.removeFromTop(8);

        // Profile card
        profileCardBounds_ = area.removeFromTop(82);
        {
            auto r = profileCardBounds_.reduced(10, 8);
            auto top = r.removeFromTop(20);
            profileHeaderLabel_.setBounds(top.removeFromLeft(200));
            humStatusBadge_.setBounds(top);
            r.removeFromTop(6);
            auto row = r.removeFromTop(26);
            profileCombo_.setBounds(row.removeFromLeft(230));
            row.removeFromLeft(8);
            autoCaptureBtn_.setBounds(row.removeFromLeft(110));
            row.removeFromLeft(6);
            saveProfileBtn_.setBounds(row.removeFromLeft(110));
            row.removeFromLeft(6);
            deleteProfileBtn_.setBounds(row.removeFromLeft(72));
        }
        area.removeFromTop(8);

        // Stage 1 + Stage 2 side by side
        auto stagesRow = area.removeFromTop(186);
        stage1CardBounds_ = stagesRow.removeFromLeft((stagesRow.getWidth() - 8) / 2);
        stagesRow.removeFromLeft(8);
        stage2CardBounds_ = stagesRow;

        {
            auto r = stage1CardBounds_.reduced(10, 8);
            stage1Header_.setBounds(r.removeFromTop(20));
            r.removeFromTop(6);
            auto row1 = r.removeFromTop(24);
            humEnableToggle_.setBounds(row1.removeFromLeft(118));
            humModeCombo_.setBounds(row1);
            r.removeFromTop(6);
            auto row2 = r.removeFromTop(24);
            humHarmonicsLabel_.setBounds(row2.removeFromLeft(80));
            humHarmonicsSlider_.setBounds(row2);
            r.removeFromTop(6);
            auto row3 = r.removeFromTop(24);
            humQLabel_.setBounds(row3.removeFromLeft(80));
            humQSlider_.setBounds(row3);
            r.removeFromTop(6);
            auto row4 = r.removeFromTop(24);
            rumbleEnableToggle_.setBounds(row4.removeFromLeft(112));
            rumbleHzLabel_.setBounds(row4.removeFromLeft(66));
            rumbleHzSlider_.setBounds(row4);
        }

        {
            auto r = stage2CardBounds_.reduced(10, 8);
            stage2Header_.setBounds(r.removeFromTop(20));
            r.removeFromTop(6);
            spectralEnableToggle_.setBounds(r.removeFromTop(24));
            r.removeFromTop(8);
            auto row1 = r.removeFromTop(24);
            reductionLabel_.setBounds(row1.removeFromLeft(84));
            reductionSlider_.setBounds(row1);
            r.removeFromTop(8);
            auto row2 = r.removeFromTop(24);
            sensitivityLabel_.setBounds(row2.removeFromLeft(84));
            sensitivitySlider_.setBounds(row2);
            r.removeFromTop(8);
            auto row3 = r.removeFromTop(24);
            smoothingLabel_.setBounds(row3.removeFromLeft(84));
            smoothingSlider_.setBounds(row3);
        }

        area.removeFromTop(8);

        // Preview card
        previewCardBounds_ = area.removeFromTop(146);
        {
            auto r = previewCardBounds_.reduced(10, 8);
            waveformStrip_.setBounds(r.removeFromTop(90));
            r.removeFromTop(8);
            auto controls = r.removeFromTop(28);
            playPreviewBtn_.setBounds(controls.removeFromLeft(120));
            controls.removeFromLeft(12);
            dryBtn_.setBounds(controls.removeFromLeft(90));
            controls.removeFromLeft(6);
            cleanedBtn_.setBounds(controls.removeFromLeft(90));
        }

        area.removeFromTop(8);

        // Footer
        auto footer = area.removeFromBottom(32);
        closeBtn_.setBounds(footer.removeFromRight(84));
        footer.removeFromRight(8);
        applyBtn_.setBounds(footer.removeFromRight(140));
        footer.removeFromRight(10);
        statusLabel_.setBounds(footer);
    }

private:
    void timerCallback() override {
        if (previewDirty_ && !renderInProgress_.load(std::memory_order_acquire)) {
            const int64_t now = juce::Time::currentTimeMillis();
            if (now - lastParamChangeMs_ >= 90) {
                previewDirty_ = false;
                launchBackgroundPreviewRender();
            }
        }

        const bool playing = audioEngine_.isCleanupPreviewPlaying();
        playPreviewBtn_.setButtonText(playing ? "Stop Audition" : "Play Audition");
        waveformStrip_.setPlayheadNormalized(audioEngine_.getCleanupPreviewPositionNormalized());
    }

    void populateTrackCombo(const std::string& preferredTrackId) {
        trackCombo_.clear(juce::dontSendNotification);
        trackIds_.clear();
        std::string targetId = preferredTrackId;
        if (targetId.empty() && callbacks_.getSelectedTrackId) {
            targetId = callbacks_.getSelectedTrackId();
        }
        int selectIdx = 1;
        int itemId = 1;
        for (const auto& t : project_.tracks) {
            if (t.type != TrackType::Audio) continue;
            trackIds_.push_back(t.id);
            trackCombo_.addItem(t.name, itemId);
            if (t.id == targetId) selectIdx = itemId;
            ++itemId;
        }
        if (!trackIds_.empty()) {
            trackCombo_.setSelectedId(selectIdx, juce::dontSendNotification);
        }
    }

    std::vector<TargetClipRef> gatherTargetClips() const {
        std::vector<TargetClipRef> result;
        const int scopeId = scopeCombo_.getSelectedId();

        if (scopeId == 1) {
            std::set<std::string> selectedSet;
            if (callbacks_.getSelectedClipIds) {
                for (const auto& cid : callbacks_.getSelectedClipIds()) selectedSet.insert(cid);
            }
            for (const auto& t : project_.tracks) {
                for (const auto& c : t.audioClips) {
                    if (selectedSet.count(c.id)) {
                        result.push_back({ t.id, t.name, c.id, c.name, c.relativeFilePath });
                    }
                }
            }
            // Fallback: if nothing selected, pick first audio clip on selected track
            if (result.empty() && callbacks_.getSelectedTrackId) {
                const auto tid = callbacks_.getSelectedTrackId();
                if (const auto* t = project_.findTrackById(tid)) {
                    if (!t->audioClips.empty()) {
                        const auto& c = t->audioClips.front();
                        result.push_back({ t->id, t->name, c.id, c.name, c.relativeFilePath });
                    }
                }
            }
        } else if (scopeId == 2) {
            const int idx = trackCombo_.getSelectedId() - 1;
            if (idx >= 0 && idx < static_cast<int>(trackIds_.size())) {
                if (const auto* t = project_.findTrackById(trackIds_[static_cast<size_t>(idx)])) {
                    for (const auto& c : t->audioClips) {
                        result.push_back({ t->id, t->name, c.id, c.name, c.relativeFilePath });
                    }
                }
            }
        } else {
            for (const auto& t : project_.tracks) {
                for (const auto& c : t.audioClips) {
                    if (c.relativeFilePath.find("recordings") != std::string::npos) {
                        result.push_back({ t.id, t.name, c.id, c.name, c.relativeFilePath });
                    }
                }
            }
        }
        return result;
    }

    void refreshTargetsAndPreview(bool autoCaptureIfNeeded) {
        targets_ = gatherTargetClips();
        std::set<std::string> uniqueFiles;
        for (const auto& t : targets_) {
            if (!t.relativeFilePath.empty()) uniqueFiles.insert(t.relativeFilePath);
        }

        if (targets_.empty()) {
            targetSummaryLabel_.setText("No audio clips matched the current scope.", juce::dontSendNotification);
            dryPreviewBuf_.reset();
            cleanedPreviewBuf_.reset();
            waveformStrip_.setBuffers(nullptr, nullptr);
            audioEngine_.stopCleanupPreview();
            applyBtn_.setEnabled(false);
            return;
        }

        applyBtn_.setEnabled(true);
        targetSummaryLabel_.setText(
            juce::String(targets_.size()) + " clip(s) targeted (" + juce::String(uniqueFiles.size())
            + " unique audio file" + (uniqueFiles.size() == 1 ? "" : "s") + ") - Preview: "
            + juce::String(targets_.front().clipName),
            juce::dontSendNotification);

        double sr = 48000.0;
        dryPreviewBuf_ = audioEngine_.getAudioCache().getRawBuffer(targets_.front().relativeFilePath, sr);
        previewSampleRate_ = std::max(8000.0, sr);

        if (autoCaptureIfNeeded && !usingSavedProfile_) {
            captureNoiseFromPrimaryTarget();
        } else {
            schedulePreviewRender();
        }
    }

    void captureNoiseFromPrimaryTarget() {
        if (!dryPreviewBuf_ || dryPreviewBuf_->getNumSamples() <= 0) return;
        const auto quiet = cleanup::findQuietestRegion(*dryPreviewBuf_, previewSampleRate_, 450);
        activeProfile_ = cleanup::captureNoiseProfile(*dryPreviewBuf_, previewSampleRate_,
                                                      quiet.startSample, quiet.numSamples,
                                                      "Auto-Captured");
        usingSavedProfile_ = false;
        profileCombo_.setSelectedId(1, juce::dontSendNotification);
        updateHumBadge();
        schedulePreviewRender();
    }

    void updateHumBadge() {
        if (!activeProfile_.isValid()) {
            humStatusBadge_.setText("Hum: No profile", juce::dontSendNotification);
            return;
        }
        if (activeProfile_.detectedHumHz > 0.0f) {
            humStatusBadge_.setText("Detected Hum: " + juce::String(static_cast<int>(activeProfile_.detectedHumHz))
                                    + " Hz (" + juce::String(static_cast<int>(activeProfile_.sampleRate)) + " Hz)",
                                    juce::dontSendNotification);
        } else {
            humStatusBadge_.setText("Hum: None detected (" + juce::String(static_cast<int>(activeProfile_.sampleRate)) + " Hz)",
                                    juce::dontSendNotification);
        }
    }

    void reloadSavedProfilesList() {
        savedProfiles_ = cleanup::loadAllSavedNoiseProfiles();
        profileCombo_.clear(juce::dontSendNotification);
        profileCombo_.addItem("Auto-Captured (Active)", 1);
        int id = 2;
        for (const auto& p : savedProfiles_) {
            profileCombo_.addItem(p.name, id++);
        }
        profileCombo_.setSelectedId(1, juce::dontSendNotification);
    }

    void onProfileSelected() {
        const int id = profileCombo_.getSelectedId();
        if (id <= 1) {
            usingSavedProfile_ = false;
            captureNoiseFromPrimaryTarget();
            return;
        }
        const int idx = id - 2;
        if (idx >= 0 && idx < static_cast<int>(savedProfiles_.size())) {
            activeProfile_ = savedProfiles_[static_cast<size_t>(idx)];
            usingSavedProfile_ = true;
            updateHumBadge();
            schedulePreviewRender();
        }
    }

    void promptSaveProfile() {
        if (!activeProfile_.isValid()) return;
        auto* aw = new juce::AlertWindow("Save Noise Profile",
                                         "Enter a name for this noise profile (e.g., \"My Mic + Interface\"):",
                                         juce::MessageBoxIconType::QuestionIcon, this);
        aw->addTextEditor("profileName", "My Mic + Interface", "Profile Name:");
        aw->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
        aw->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        juce::Component::SafePointer<ContentComponent> safeThis(this);
        aw->enterModalState(true, juce::ModalCallbackFunction::create([safeThis, aw](int result) {
            std::unique_ptr<juce::AlertWindow> cleanup(aw);
            if (!safeThis || result != 1) return;
            const auto name = aw->getTextEditorContents("profileName").trim().toStdString();
            if (name.empty()) return;
            safeThis->activeProfile_.name = name;
            std::string err;
            if (cleanup::saveNoiseProfile(safeThis->activeProfile_, &err)) {
                safeThis->reloadSavedProfilesList();
                for (size_t i = 0; i < safeThis->savedProfiles_.size(); ++i) {
                    if (safeThis->savedProfiles_[i].name == name) {
                        safeThis->profileCombo_.setSelectedId(static_cast<int>(i) + 2, juce::dontSendNotification);
                        safeThis->usingSavedProfile_ = true;
                        break;
                    }
                }
                safeThis->statusLabel_.setText("Saved profile \"" + juce::String(name) + "\"", juce::dontSendNotification);
            } else {
                safeThis->statusLabel_.setText("Failed to save profile: " + juce::String(err), juce::dontSendNotification);
            }
        }), false);
    }

    void deleteSelectedSavedProfile() {
        const int id = profileCombo_.getSelectedId();
        if (id <= 1) return;
        const int idx = id - 2;
        if (idx < 0 || idx >= static_cast<int>(savedProfiles_.size())) return;
        const auto name = savedProfiles_[static_cast<size_t>(idx)].name;
        if (cleanup::deleteSavedNoiseProfile(name)) {
            usingSavedProfile_ = false;
            reloadSavedProfilesList();
            captureNoiseFromPrimaryTarget();
            statusLabel_.setText("Deleted profile \"" + juce::String(name) + "\"", juce::dontSendNotification);
        }
    }

    void schedulePreviewRender() {
        lastParamChangeMs_ = juce::Time::currentTimeMillis();
        previewDirty_ = true;
    }

    void launchBackgroundPreviewRender() {
        if (!dryPreviewBuf_ || dryPreviewBuf_->getNumSamples() <= 0) return;
        if (renderThread_.joinable()) {
            renderThread_.join();
        }
        const uint64_t gen = ++renderGen_;
        const auto dryCopy = dryPreviewBuf_;
        const double sr = previewSampleRate_;
        const auto paramsCopy = params_;
        const auto profCopy = activeProfile_;
        const bool hasProf = profCopy.isValid();
        renderInProgress_.store(true, std::memory_order_release);

        juce::Component::SafePointer<ContentComponent> safeThis(this);
        renderThread_ = std::thread([safeThis, gen, dryCopy, sr, paramsCopy, profCopy, hasProf]() {
            auto cleaned = std::make_shared<juce::AudioBuffer<float>>(*dryCopy);
            cleanup::processOffline(*cleaned, sr, paramsCopy, hasProf ? &profCopy : nullptr);

            juce::MessageManager::callAsync([safeThis, gen, dryCopy, cleaned, sr]() {
                if (!safeThis || safeThis->shuttingDown_.load(std::memory_order_acquire)) return;
                safeThis->renderInProgress_.store(false, std::memory_order_release);
                if (gen != safeThis->renderGen_.load(std::memory_order_acquire)) return;

                safeThis->cleanedPreviewBuf_ = cleaned;
                safeThis->waveformStrip_.setBuffers(dryCopy, cleaned);
                safeThis->audioEngine_.updateCleanupPreviewBuffers(dryCopy, cleaned, sr);
            });
        });
    }

    void togglePreviewPlay() {
        if (audioEngine_.isCleanupPreviewPlaying()) {
            audioEngine_.stopCleanupPreview();
            return;
        }
        if (!dryPreviewBuf_ || dryPreviewBuf_->getNumSamples() <= 0) return;
        if (!cleanedPreviewBuf_) {
            auto cleaned = std::make_shared<juce::AudioBuffer<float>>(*dryPreviewBuf_);
            cleanup::processOffline(*cleaned, previewSampleRate_, params_,
                                    activeProfile_.isValid() ? &activeProfile_ : nullptr);
            cleanedPreviewBuf_ = std::move(cleaned);
            waveformStrip_.setBuffers(dryPreviewBuf_, cleanedPreviewBuf_);
        }
        audioEngine_.startCleanupPreview(dryPreviewBuf_, cleanedPreviewBuf_, previewSampleRate_,
                                         cleanedBtn_.getToggleState());
    }

    void applyCleanupBatch() {
        if (targets_.empty()) return;
        audioEngine_.stopCleanupPreview();

        const auto projectDir = callbacks_.getProjectDir ? callbacks_.getProjectDir() : std::filesystem::path();
        if (callbacks_.onBeforeEdit) callbacks_.onBeforeEdit("Audio Cleanup");

        // Process each unique source file once
        std::map<std::string, std::string> cleanedRelPathByOrig;
        int filesWritten = 0;
        int clipsUpdated = 0;
        std::string lastError;

        for (const auto& t : targets_) {
            if (t.relativeFilePath.empty()) continue;
            if (cleanedRelPathByOrig.find(t.relativeFilePath) != cleanedRelPathByOrig.end()) continue;

            double sr = 48000.0;
            auto rawBuf = audioEngine_.getAudioCache().getRawBuffer(t.relativeFilePath, sr);
            if (!rawBuf || rawBuf->getNumSamples() <= 0) continue;

            juce::AudioBuffer<float> workBuf(*rawBuf);
            cleanup::processOffline(workBuf, sr, params_,
                                    activeProfile_.isValid() ? &activeProfile_ : nullptr);

            std::string newRelPath;
            std::string err;
            const auto outPath = cleanup::writeCleanedWavNextToProject(
                projectDir, t.relativeFilePath, workBuf, sr, newRelPath, &err);
            if (outPath.empty()) {
                lastError = err;
                continue;
            }

            auto sharedCleaned = std::make_shared<juce::AudioBuffer<float>>(std::move(workBuf));
            audioEngine_.getAudioCache().invalidatePath(newRelPath);
            audioEngine_.getAudioCache().registerBuffer(newRelPath, sharedCleaned, sr);
            cleanedRelPathByOrig[t.relativeFilePath] = newRelPath;
            ++filesWritten;
        }

        // Update targeted AudioClips in ProjectModel
        std::set<std::string> targetClipIds;
        for (const auto& t : targets_) targetClipIds.insert(t.clipId);

        for (auto& track : project_.tracks) {
            for (auto& clip : track.audioClips) {
                if (!targetClipIds.count(clip.id)) continue;
                auto it = cleanedRelPathByOrig.find(clip.relativeFilePath);
                if (it != cleanedRelPathByOrig.end()) {
                    clip.relativeFilePath = it->second;
                    ++clipsUpdated;
                }
            }
        }

        if (callbacks_.onAfterEdit) callbacks_.onAfterEdit("Audio Cleanup");
        if (callbacks_.onCleanupApplied) callbacks_.onCleanupApplied();

        if (clipsUpdated > 0) {
            statusLabel_.setText("Cleaned " + juce::String(clipsUpdated) + " clip(s) -> "
                                 + juce::String(filesWritten) + " WAV file(s) in ./recordings/cleaned/",
                                 juce::dontSendNotification);
            refreshTargetsAndPreview(false);
        } else {
            statusLabel_.setText(lastError.empty() ? "No clips were updated." : juce::String(lastError),
                                 juce::dontSendNotification);
        }
    }

    ProjectModel& project_;
    AudioEngine& audioEngine_;
    AudioCleanupWindow::Callbacks callbacks_;
    std::function<void()> onCloseRequested_;

    cleanup::CleanupParams params_;
    cleanup::NoiseProfile activeProfile_;
    std::vector<cleanup::NoiseProfile> savedProfiles_;
    bool usingSavedProfile_ = false;

    std::vector<std::string> trackIds_;
    std::vector<TargetClipRef> targets_;
    std::shared_ptr<const juce::AudioBuffer<float>> dryPreviewBuf_;
    std::shared_ptr<const juce::AudioBuffer<float>> cleanedPreviewBuf_;
    double previewSampleRate_ = 48000.0;

    bool previewDirty_ = false;
    int64_t lastParamChangeMs_ = 0;
    std::atomic<bool> renderInProgress_{false};
    std::atomic<uint64_t> renderGen_{0};
    std::atomic<bool> shuttingDown_{false};
    std::thread renderThread_;

    juce::Rectangle<int> scopeCardBounds_, profileCardBounds_, stage1CardBounds_, stage2CardBounds_, previewCardBounds_;

    juce::Label scopeLabel_{{}, "Target:"};
    juce::ComboBox scopeCombo_;
    juce::Label trackLabel_{{}, "Track:"};
    juce::ComboBox trackCombo_;
    juce::Label targetSummaryLabel_;

    juce::Label profileHeaderLabel_{{}, "Noise Profile"};
    juce::ComboBox profileCombo_;
    juce::TextButton autoCaptureBtn_{"Auto-Capture"};
    juce::TextButton saveProfileBtn_{"Save Profile..."};
    juce::TextButton deleteProfileBtn_{"Delete"};
    juce::Label humStatusBadge_;

    juce::Label stage1Header_{{}, "Stage 1: Zero-Phase Hum & Rumble"};
    juce::ToggleButton humEnableToggle_{"Hum Removal"};
    juce::ComboBox humModeCombo_;
    juce::Label humHarmonicsLabel_;
    juce::Slider humHarmonicsSlider_;
    juce::Label humQLabel_;
    juce::Slider humQSlider_;
    juce::ToggleButton rumbleEnableToggle_{"Rumble HPF"};
    juce::Label rumbleHzLabel_;
    juce::Slider rumbleHzSlider_;

    juce::Label stage2Header_{{}, "Stage 2: Spectral Denoise"};
    juce::ToggleButton spectralEnableToggle_{"Spectral Denoise"};
    juce::Label reductionLabel_;
    juce::Slider reductionSlider_;
    juce::Label sensitivityLabel_;
    juce::Slider sensitivitySlider_;
    juce::Label smoothingLabel_;
    juce::Slider smoothingSlider_;

    WaveformCompareStrip waveformStrip_;
    juce::TextButton playPreviewBtn_{"Play Audition"};
    juce::TextButton dryBtn_{"Dry"};
    juce::TextButton cleanedBtn_{"Cleaned"};

    juce::Label statusLabel_;
    juce::TextButton applyBtn_{"Apply Cleanup"};
    juce::TextButton closeBtn_{"Close"};
};

AudioCleanupWindow::AudioCleanupWindow(ProjectModel& project,
                                       AudioEngine& audioEngine,
                                       Callbacks callbacks)
    : DocumentWindow("Audio Cleanup", Palette::canvasBg, DocumentWindow::closeButton | DocumentWindow::minimiseButton),
      audioEngine_(audioEngine),
      onWindowClosed_(callbacks.onWindowClosed) {
    setUsingNativeTitleBar(true);
    setResizable(true, false);
    setResizeLimits(620, 560, 1100, 900);

    auto* content = new ContentComponent(project, audioEngine, std::move(callbacks), [this]() {
        closeButtonPressed();
    });
    content_ = content;
    setContentOwned(content, true);
    centreWithSize(680, 620);
    setVisible(true);
    applyDarkTitleBar(this);
}

AudioCleanupWindow::~AudioCleanupWindow() {
    audioEngine_.stopCleanupPreview();
}

void AudioCleanupWindow::setInitialTarget(CleanupScope scope, const std::string& trackId) {
    if (content_) {
        content_->setInitialTarget(scope, trackId);
    }
}

void AudioCleanupWindow::closeButtonPressed() {
    audioEngine_.stopCleanupPreview();
    if (onWindowClosed_) {
        auto cb = std::move(onWindowClosed_);
        juce::MessageManager::callAsync([cb]() { cb(); });
    } else {
        setVisible(false);
    }
}

} // namespace angeldaw
