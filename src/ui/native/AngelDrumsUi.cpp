#include "AngelDrumsUi.h"
#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>

namespace angeldaw {

// =============================================================================
// AngelDrumsStripViz
// =============================================================================
AngelDrumsStripViz::AngelDrumsStripViz(AngelDrumsDevice& device)
    : device_(device) {}

void AngelDrumsStripViz::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(b, 4.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(b, 4.0f, 1.0f);

    std::array<float, 128> samples{};
    const int count = device_.copyScopeSamples(samples.data(), static_cast<int>(samples.size()));
    const float midY = b.getCentreY();
    const float ampH = b.getHeight() * 0.40f;

    if (count > 2) {
        juce::Path p;
        for (int i = 0; i < count; ++i) {
            const float x = b.getX() + 3.0f + (b.getWidth() - 6.0f) * static_cast<float>(i) / static_cast<float>(count - 1);
            const float y = midY - std::clamp(samples[static_cast<size_t>(i)], -1.0f, 1.0f) * ampH;
            if (i == 0) p.startNewSubPath(x, y);
            else p.lineTo(x, y);
        }
        g.setColour(Palette::accentAmber);
        g.strokePath(p, juce::PathStrokeType(1.5f));
    } else {
        g.setColour(Palette::border);
        g.drawHorizontalLine(static_cast<int>(midY), b.getX() + 4.0f, b.getRight() - 4.0f);
    }

    const auto params = device_.getCurrentDrumParams();
    g.setColour(Palette::accentAmber);
    g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    g.drawText(drumSynthModelBadge(params.model), b.reduced(4, 2), juce::Justification::topRight, false);
}

// =============================================================================
// AngelDrumsPopOutView
// =============================================================================
AngelDrumsPopOutView::AngelDrumsPopOutView(std::shared_ptr<AngelDrumsDevice> device)
    : device_(std::move(device)) {

    for (int i = 0; i < 8; ++i) {
        const auto m = static_cast<DrumSynthModel>(i);
        modelTabs_[i].setButtonText(drumSynthModelBadge(m));
        modelTabs_[i].onClick = [this, i]() {
            if (device_) {
                if (auto* p = device_->getApvts().getParameter("model")) {
                    p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(i)));
                }
            }
            modelFilter_ = (modelFilter_ == i) ? -1 : i;
            rebuildFilteredPresets();
        };
        addAndMakeVisible(modelTabs_[i]);
    }

    prevPresetBtn_.onClick = [this]() { stepPreset(-1); };
    nextPresetBtn_.onClick = [this]() { stepPreset(1); };
    addAndMakeVisible(prevPresetBtn_);
    addAndMakeVisible(nextPresetBtn_);

    activePresetLabel_.setFont(juce::FontOptions(12.0f, juce::Font::bold));
    activePresetLabel_.setColour(juce::Label::textColourId, Palette::textPrimary);
    activePresetLabel_.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(activePresetLabel_);

    auditionBtn_.setColour(juce::TextButton::buttonColourId, Palette::accentTeal.withAlpha(0.24f));
    auditionBtn_.setColour(juce::TextButton::textColourOffId, Palette::accentTeal);
    auditionBtn_.onClick = [this]() {
        if (device_) device_->triggerPreviewNote(60, 0.90f);
    };
    addAndMakeVisible(auditionBtn_);

    mutateBtn_.setColour(juce::TextButton::buttonColourId, Palette::accentAmber.withAlpha(0.24f));
    mutateBtn_.setColour(juce::TextButton::textColourOffId, Palette::accentAmber);
    mutateBtn_.onClick = [this]() {
        if (device_) {
            device_->mutatePreset(0);
            device_->triggerPreviewNote(60, 0.90f);
        }
    };
    addAndMakeVisible(mutateBtn_);

    presetList_.setModel(this);
    presetList_.setRowHeight(23);
    presetList_.setColour(juce::ListBox::backgroundColourId, Palette::recessedBg);
    presetList_.setColour(juce::ListBox::outlineColourId, Palette::border);
    addAndMakeVisible(presetList_);

    auto& apvts = device_->getApvts();
    tuneKnob_  = std::make_unique<NativeRotaryKnob>(apvts, "tune",  "Tune st",  Palette::accentAmber);
    decayKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "decay", "Decay ms", Palette::accentAmber);
    punchKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "punch", "Punch %",  Palette::accentAmber);
    toneKnob_  = std::make_unique<NativeRotaryKnob>(apvts, "tone",  "Tone %",   Palette::accentTeal);
    gritKnob_  = std::make_unique<NativeRotaryKnob>(apvts, "grit",  "Grit %",   Palette::accentAmber);
    gainKnob_  = std::make_unique<NativeRotaryKnob>(apvts, "gain",  "Gain dB",  Palette::accentTeal);

    addAndMakeVisible(*tuneKnob_);
    addAndMakeVisible(*decayKnob_);
    addAndMakeVisible(*punchKnob_);
    addAndMakeVisible(*toneKnob_);
    addAndMakeVisible(*gritKnob_);
    addAndMakeVisible(*gainKnob_);

    static constexpr const char* kCharLabels[3] = { "Circuit A", "Circuit B", "Circuit C" };
    for (int i = 0; i < 3; ++i) {
        charPills_[i].setButtonText(kCharLabels[i]);
        charPills_[i].onClick = [this, i]() {
            if (device_) {
                if (auto* p = device_->getApvts().getParameter("character")) {
                    p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(i)));
                }
                device_->triggerPreviewNote(60, 0.90f);
            }
        };
        addAndMakeVisible(charPills_[i]);
    }

    static constexpr const char* kGritLabels[3] = { "Warm Tube", "Hard Clip", "Lo-Fi" };
    for (int i = 0; i < 3; ++i) {
        gritModePills_[i].setButtonText(kGritLabels[i]);
        gritModePills_[i].onClick = [this, i]() {
            if (device_) {
                if (auto* p = device_->getApvts().getParameter("grit_mode")) {
                    p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(i)));
                }
                device_->triggerPreviewNote(60, 0.90f);
            }
        };
        addAndMakeVisible(gritModePills_[i]);
    }

    rebuildFilteredPresets();
    setSize(700, 400);
    startTimerHz(30);
}

AngelDrumsPopOutView::~AngelDrumsPopOutView() {
    stopTimer();
}

void AngelDrumsPopOutView::rebuildFilteredPresets() {
    const auto& all = getDrumSynthPresets();
    filteredIndices_.clear();
    for (int i = 0; i < static_cast<int>(all.size()); ++i) {
        if (modelFilter_ >= 0 && static_cast<int>(all[static_cast<size_t>(i)].params.model) != modelFilter_) {
            continue;
        }
        filteredIndices_.push_back(i);
    }

    const int activeModel = device_ ? static_cast<int>(device_->getCurrentDrumParams().model) : 0;
    for (int i = 0; i < 8; ++i) {
        const bool on = (modelFilter_ == i) || (modelFilter_ < 0 && activeModel == i);
        modelTabs_[i].setColour(juce::TextButton::buttonColourId, on ? Palette::accentAmber.withAlpha(0.26f) : Palette::recessedBg);
        modelTabs_[i].setColour(juce::TextButton::textColourOffId, on ? Palette::accentAmber : Palette::textMuted);
    }

    presetList_.updateContent();
    presetList_.repaint();
}

void AngelDrumsPopOutView::selectPresetByGlobalIndex(int idx) {
    const auto& all = getDrumSynthPresets();
    if (!device_ || idx < 0 || idx >= static_cast<int>(all.size())) return;
    device_->loadPreset(idx);
    device_->triggerPreviewNote(60, 0.90f);
    activePresetLabel_.setText(all[static_cast<size_t>(idx)].name, juce::dontSendNotification);
    rebuildFilteredPresets();
}

void AngelDrumsPopOutView::stepPreset(int delta) {
    if (!device_) return;
    const int total = static_cast<int>(getDrumSynthPresets().size());
    if (total <= 0) return;
    const int cur = device_->getCurrentPresetIndex();
    selectPresetByGlobalIndex((cur + delta + total) % total);
}

int AngelDrumsPopOutView::getNumRows() {
    return static_cast<int>(filteredIndices_.size());
}

void AngelDrumsPopOutView::paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool /*rowIsSelected*/) {
    if (rowNumber < 0 || rowNumber >= static_cast<int>(filteredIndices_.size())) return;
    const int globalIdx = filteredIndices_[static_cast<size_t>(rowNumber)];
    const auto& p = getDrumSynthPresets()[static_cast<size_t>(globalIdx)];
    const bool isCurrent = device_ && (device_->getCurrentPresetIndex() == globalIdx);

    if (isCurrent) {
        g.setColour(Palette::accentAmber.withAlpha(0.22f));
        g.fillRoundedRectangle(2.0f, 1.0f, static_cast<float>(width - 4), static_cast<float>(height - 2), 3.0f);
    }

    g.setColour(isCurrent ? Palette::textPrimary : Palette::textMuted);
    g.setFont(juce::FontOptions(11.0f, isCurrent ? juce::Font::bold : juce::Font::plain));
    g.drawText(p.name, 8, 0, width - 72, height, juce::Justification::centredLeft, true);

    g.setColour(Palette::accentTeal.withAlpha(0.85f));
    g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    g.drawText(p.style, width - 68, 0, 62, height, juce::Justification::centredRight, false);
}

void AngelDrumsPopOutView::listBoxItemClicked(int row, const juce::MouseEvent&) {
    if (row >= 0 && row < static_cast<int>(filteredIndices_.size())) {
        selectPresetByGlobalIndex(filteredIndices_[static_cast<size_t>(row)]);
    }
}

void AngelDrumsPopOutView::timerCallback() {
    if (!device_) return;
    const int idx = device_->getCurrentPresetIndex();
    const auto& all = getDrumSynthPresets();
    if (idx >= 0 && idx < static_cast<int>(all.size())) {
        const auto& p = all[static_cast<size_t>(idx)];
        if (activePresetLabel_.getText() != juce::String(p.name)) {
            activePresetLabel_.setText(p.name, juce::dontSendNotification);
            presetList_.repaint();
        }
        const auto dp = device_->getCurrentDrumParams();
        for (int i = 0; i < 3; ++i) {
            const bool cOn = (dp.character == i);
            charPills_[i].setColour(juce::TextButton::buttonColourId, cOn ? Palette::accentTeal.withAlpha(0.28f) : Palette::recessedBg);
            charPills_[i].setColour(juce::TextButton::textColourOffId, cOn ? Palette::accentTeal : Palette::textMuted);
            const bool gOn = (dp.gritMode == i);
            gritModePills_[i].setColour(juce::TextButton::buttonColourId, gOn ? Palette::accentAmber.withAlpha(0.28f) : Palette::recessedBg);
            gritModePills_[i].setColour(juce::TextButton::textColourOffId, gOn ? Palette::accentAmber : Palette::textMuted);
        }
    }
    repaint(scopeBounds_);
}

void AngelDrumsPopOutView::paint(juce::Graphics& g) {
    g.fillAll(Palette::canvasBg);

    auto topBar = getLocalBounds().removeFromTop(42).toFloat();
    g.setColour(Palette::panelBg);
    g.fillRoundedRectangle(topBar.reduced(4.0f, 2.0f), 6.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(topBar.reduced(4.0f, 2.0f), 6.0f, 1.0f);

    if (!scopeBounds_.isEmpty()) {
        auto sb = scopeBounds_.toFloat();
        g.setColour(Palette::recessedBg);
        g.fillRoundedRectangle(sb, 6.0f);
        g.setColour(Palette::border);
        g.drawRoundedRectangle(sb, 6.0f, 1.0f);

        const int count = device_ ? device_->copyScopeSamples(scopeCache_.data(), static_cast<int>(scopeCache_.size())) : 0;
        const float midY = sb.getCentreY();
        const float ampH = sb.getHeight() * 0.42f;

        g.setColour(Palette::border.withAlpha(0.45f));
        g.drawHorizontalLine(static_cast<int>(midY), sb.getX() + 6.0f, sb.getRight() - 6.0f);

        if (count > 2) {
            juce::Path p;
            for (int i = 0; i < count; ++i) {
                const float x = sb.getX() + 6.0f + (sb.getWidth() - 12.0f) * static_cast<float>(i) / static_cast<float>(count - 1);
                const float y = midY - std::clamp(scopeCache_[static_cast<size_t>(i)], -1.0f, 1.0f) * ampH;
                if (i == 0) p.startNewSubPath(x, y);
                else p.lineTo(x, y);
            }
            g.setColour(Palette::accentAmber);
            g.strokePath(p, juce::PathStrokeType(2.0f));
        }
    }
}

void AngelDrumsPopOutView::resized() {
    auto b = getLocalBounds();
    auto topBar = b.removeFromTop(42).reduced(8, 6);

    for (int i = 0; i < 8; ++i) {
        modelTabs_[i].setBounds(topBar.removeFromLeft(46));
        topBar.removeFromLeft(2);
    }
    topBar.removeFromLeft(6);
    prevPresetBtn_.setBounds(topBar.removeFromLeft(24));
    topBar.removeFromLeft(2);
    activePresetLabel_.setBounds(topBar.removeFromLeft(140));
    topBar.removeFromLeft(2);
    nextPresetBtn_.setBounds(topBar.removeFromLeft(24));
    mutateBtn_.setBounds(topBar.removeFromRight(62));
    topBar.removeFromRight(4);
    auditionBtn_.setBounds(topBar.removeFromRight(68));

    auto body = b.reduced(8);
    auto leftPane = body.removeFromLeft(230);
    body.removeFromLeft(10);
    presetList_.setBounds(leftPane);

    scopeBounds_ = body.removeFromTop(104);
    body.removeFromTop(6);

    auto pillRow = body.removeFromTop(22);
    auto charArea = pillRow.removeFromLeft(pillRow.getWidth() / 2 - 4);
    pillRow.removeFromLeft(8);
    const int cw = charArea.getWidth() / 3;
    const int gw = pillRow.getWidth() / 3;
    for (int i = 0; i < 3; ++i) {
        charPills_[i].setBounds(charArea.removeFromLeft(cw).reduced(1));
        gritModePills_[i].setBounds(pillRow.removeFromLeft(gw).reduced(1));
    }
    body.removeFromTop(6);

    auto row1 = body.removeFromTop(body.getHeight() / 2);
    auto row2 = body;
    const int kw = row1.getWidth() / 3;
    tuneKnob_->setBounds(row1.removeFromLeft(kw).reduced(4));
    decayKnob_->setBounds(row1.removeFromLeft(kw).reduced(4));
    punchKnob_->setBounds(row1.reduced(4));

    toneKnob_->setBounds(row2.removeFromLeft(kw).reduced(4));
    gritKnob_->setBounds(row2.removeFromLeft(kw).reduced(4));
    gainKnob_->setBounds(row2.reduced(4));
}

} // namespace angeldaw
