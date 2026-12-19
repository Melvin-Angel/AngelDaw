#include "AngelBassUi.h"
#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

// =============================================================================
// AngelBassStripViz
// =============================================================================
AngelBassStripViz::AngelBassStripViz(AngelBassDevice& device)
    : device_(device) {}

void AngelBassStripViz::paint(juce::Graphics& g) {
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

    int flavorIdx = 0;
    if (auto* p = device_.getApvts().getRawParameterValue("flavor")) {
        flavorIdx = std::clamp(static_cast<int>(p->load(std::memory_order_relaxed)), 0, 3);
    }
    static constexpr const char* kBadges[4] = { "808", "LOG", "SUB", "REESE" };
    g.setColour(Palette::accentAmber);
    g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    g.drawText(kBadges[flavorIdx], b.reduced(4, 2), juce::Justification::topRight, false);
}

// =============================================================================
// AngelBassPopOutView
// =============================================================================
AngelBassPopOutView::AngelBassPopOutView(std::shared_ptr<AngelBassDevice> device)
    : device_(std::move(device)) {

    static constexpr const char* kFlavorLabels[4] = { "808", "LOG DRUM", "SUB / MOOG", "REESE" };
    for (int i = 0; i < 4; ++i) {
        flavorTabs_[i].setButtonText(kFlavorLabels[i]);
        flavorTabs_[i].onClick = [this, i]() {
            if (device_) {
                if (auto* p = device_->getApvts().getParameter("flavor")) {
                    p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(i)));
                }
            }
            setFlavorFilter(flavorFilter_ == i ? -1 : i);
        };
        addAndMakeVisible(flavorTabs_[i]);
    }

    prevPresetBtn_.onClick = [this]() { stepPreset(-1); };
    nextPresetBtn_.onClick = [this]() { stepPreset(1); };
    addAndMakeVisible(prevPresetBtn_);
    addAndMakeVisible(nextPresetBtn_);

    activePresetLabel_.setFont(juce::FontOptions(12.5f, juce::Font::bold));
    activePresetLabel_.setColour(juce::Label::textColourId, Palette::textPrimary);
    activePresetLabel_.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(activePresetLabel_);

    mutateBtn_.setColour(juce::TextButton::buttonColourId, Palette::accentAmber.withAlpha(0.24f));
    mutateBtn_.setColour(juce::TextButton::textColourOffId, Palette::accentAmber);
    mutateBtn_.setTooltip("Subtle +/-14% musical variation of current bass");
    mutateBtn_.onClick = [this]() {
        if (device_) device_->mutatePreset(0);
    };
    addAndMakeVisible(mutateBtn_);

    inspireBtn_.setColour(juce::TextButton::buttonColourId, Palette::accentTeal.withAlpha(0.24f));
    inspireBtn_.setColour(juce::TextButton::textColourOffId, Palette::accentTeal);
    inspireBtn_.setTooltip("Generate a brand-new 808, Log Drum, Sub, Reese, or Neuro Bass in one click");
    inspireBtn_.onClick = [this]() {
        if (device_) {
            const std::string name = device_->inspirePreset(0);
            activePresetLabel_.setText(name, juce::dontSendNotification);
            presetDescLabel_.setText("Generated fresh bass — tweak dials or click Mutate to refine", juce::dontSendNotification);
            repaint();
        }
    };
    addAndMakeVisible(inspireBtn_);

    presetList_.setModel(this);
    presetList_.setRowHeight(24);
    presetList_.setColour(juce::ListBox::backgroundColourId, Palette::recessedBg);
    presetList_.setColour(juce::ListBox::outlineColourId, Palette::border);
    addAndMakeVisible(presetList_);

    presetDescLabel_.setFont(juce::FontOptions(10.5f, juce::Font::plain));
    presetDescLabel_.setColour(juce::Label::textColourId, Palette::textMuted);
    addAndMakeVisible(presetDescLabel_);

    auto& apvts = device_->getApvts();
    punchKnob_    = std::make_unique<NativeRotaryKnob>(apvts, "punch", "Punch / Knock", Palette::accentAmber);
    decayKnob_    = std::make_unique<NativeRotaryKnob>(apvts, "decay", "Decay ms", Palette::accentAmber);
    driveKnob_    = std::make_unique<NativeRotaryKnob>(apvts, "drive", "Drive / Grit", Palette::accentAmber);
    toneKnob_     = std::make_unique<NativeRotaryKnob>(apvts, "tone", "Tone Hz", Palette::accentTeal);
    widthKnob_    = std::make_unique<NativeRotaryKnob>(apvts, "width", "Width / Reese", Palette::accentTeal);
    glideKnob_    = std::make_unique<NativeRotaryKnob>(apvts, "glide_ms", "Glide ms", Palette::accentTeal);
    subBoostKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "sub_boost", "Sub Boost", Palette::accentAmber);
    gainKnob_     = std::make_unique<NativeRotaryKnob>(apvts, "output_gain", "Gain dB", Palette::accentTeal);
    subOctaveToggle_ = std::make_unique<NativeParamToggle>(apvts, "sub_octave", "Sub Oct", Palette::accentAmber);
    driveModeCombo_  = std::make_unique<NativeParamCombo>(apvts, "drive_mode", "Drive");
    filterModeCombo_ = std::make_unique<NativeParamCombo>(apvts, "filter_mode", "Filter");
    fltEnvKnob_      = std::make_unique<NativeRotaryKnob>(apvts, "filter_env_amt", "Flt Env", Palette::accentTeal);
    filterResKnob_   = std::make_unique<NativeRotaryKnob>(apvts, "filter_res", "Res", Palette::accentTeal);
    reeseMotionKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "reese_motion", "Motion", Palette::accentTeal);
    bassChorusKnob_  = std::make_unique<NativeRotaryKnob>(apvts, "bass_chorus", "Chorus", Palette::accentTeal);
    osc2LevelKnob_   = std::make_unique<NativeRotaryKnob>(apvts, "osc2_level", "Osc 2", Palette::accentAmber);
    osc3LevelKnob_   = std::make_unique<NativeRotaryKnob>(apvts, "osc3_level", "Osc 3", Palette::accentAmber);
    osc4LevelKnob_   = std::make_unique<NativeRotaryKnob>(apvts, "osc4_level", "Osc 4", Palette::accentAmber);

    addAndMakeVisible(*punchKnob_);
    addAndMakeVisible(*decayKnob_);
    addAndMakeVisible(*driveKnob_);
    addAndMakeVisible(*toneKnob_);
    addAndMakeVisible(*widthKnob_);
    addAndMakeVisible(*glideKnob_);
    addAndMakeVisible(*subBoostKnob_);
    addAndMakeVisible(*gainKnob_);
    addAndMakeVisible(*subOctaveToggle_);
    addAndMakeVisible(*driveModeCombo_);
    addAndMakeVisible(*filterModeCombo_);
    addAndMakeVisible(*fltEnvKnob_);
    addAndMakeVisible(*filterResKnob_);
    addAndMakeVisible(*reeseMotionKnob_);
    addAndMakeVisible(*bassChorusKnob_);
    addAndMakeVisible(*osc2LevelKnob_);
    addAndMakeVisible(*osc3LevelKnob_);
    addAndMakeVisible(*osc4LevelKnob_);

    rebuildFilteredPresets();
    setSize(760, 486);
    startTimerHz(30);
}

AngelBassPopOutView::~AngelBassPopOutView() {
    stopTimer();
}

void AngelBassPopOutView::setFlavorFilter(int flavorIdx) {
    flavorFilter_ = flavorIdx;
    rebuildFilteredPresets();
}

void AngelBassPopOutView::rebuildFilteredPresets() {
    const auto& all = getAngelBassPresets();
    filteredIndices_.clear();
    for (int i = 0; i < static_cast<int>(all.size()); ++i) {
        const auto& p = all[static_cast<size_t>(i)];
        if (flavorFilter_ >= 0) {
            const int pFlavor = static_cast<int>(p.category) - static_cast<int>(SynthCategory::Bass808);
            if (pFlavor != flavorFilter_) continue;
        }
        filteredIndices_.push_back(i);
    }

    int activeFlavor = 0;
    if (device_) {
        if (auto* v = device_->getApvts().getRawParameterValue("flavor")) {
            activeFlavor = std::clamp(static_cast<int>(v->load(std::memory_order_relaxed)), 0, 3);
        }
    }
    for (int i = 0; i < 4; ++i) {
        const bool on = (flavorFilter_ == i) || (flavorFilter_ < 0 && activeFlavor == i);
        flavorTabs_[i].setColour(juce::TextButton::buttonColourId, on ? Palette::accentAmber.withAlpha(0.26f) : Palette::recessedBg);
        flavorTabs_[i].setColour(juce::TextButton::textColourOffId, on ? Palette::accentAmber : Palette::textMuted);
    }

    presetList_.updateContent();
    presetList_.repaint();
}

void AngelBassPopOutView::selectPresetByGlobalIndex(int idx) {
    const auto& all = getAngelBassPresets();
    if (!device_ || idx < 0 || idx >= static_cast<int>(all.size())) return;
    device_->loadPreset(idx);
    const auto& p = all[static_cast<size_t>(idx)];
    activePresetLabel_.setText(p.name, juce::dontSendNotification);
    presetDescLabel_.setText(p.description, juce::dontSendNotification);
    rebuildFilteredPresets();
}

void AngelBassPopOutView::stepPreset(int delta) {
    if (!device_) return;
    const int total = static_cast<int>(getAngelBassPresets().size());
    if (total <= 0) return;
    const int cur = device_->getCurrentPresetIndex();
    selectPresetByGlobalIndex((cur + delta + total) % total);
}

int AngelBassPopOutView::getNumRows() {
    return static_cast<int>(filteredIndices_.size());
}

void AngelBassPopOutView::paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool /*rowIsSelected*/) {
    if (rowNumber < 0 || rowNumber >= static_cast<int>(filteredIndices_.size())) return;
    const int globalIdx = filteredIndices_[static_cast<size_t>(rowNumber)];
    const auto& p = getAngelBassPresets()[static_cast<size_t>(globalIdx)];
    const bool isCurrent = device_ && (device_->getCurrentPresetIndex() == globalIdx);

    if (isCurrent) {
        g.setColour(Palette::accentAmber.withAlpha(0.22f));
        g.fillRoundedRectangle(2.0f, 1.0f, static_cast<float>(width - 4), static_cast<float>(height - 2), 3.0f);
    }

    g.setColour(isCurrent ? Palette::textPrimary : Palette::textMuted);
    g.setFont(juce::FontOptions(11.5f, isCurrent ? juce::Font::bold : juce::Font::plain));
    g.drawText(p.name, 8, 0, width - 64, height, juce::Justification::centredLeft, true);

    g.setColour(Palette::accentAmber.withAlpha(0.85f));
    g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    g.drawText(synthCategoryToString(p.category), width - 58, 0, 52, height, juce::Justification::centredRight, false);
}

void AngelBassPopOutView::listBoxItemClicked(int row, const juce::MouseEvent&) {
    if (row >= 0 && row < static_cast<int>(filteredIndices_.size())) {
        selectPresetByGlobalIndex(filteredIndices_[static_cast<size_t>(row)]);
    }
}

void AngelBassPopOutView::timerCallback() {
    if (!device_) return;
    const int idx = device_->getCurrentPresetIndex();
    const auto& all = getAngelBassPresets();
    if (idx >= 0 && idx < static_cast<int>(all.size())) {
        const auto& p = all[static_cast<size_t>(idx)];
        if (activePresetLabel_.getText() != juce::String(p.name)) {
            activePresetLabel_.setText(p.name, juce::dontSendNotification);
            presetDescLabel_.setText(p.description, juce::dontSendNotification);
            presetList_.repaint();
        }
    }
    repaint(scopeBounds_);
}

void AngelBassPopOutView::paint(juce::Graphics& g) {
    g.fillAll(Palette::canvasBg);

    auto topBar = getLocalBounds().removeFromTop(44).toFloat();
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
        const float ampH = sb.getHeight() * 0.40f;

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

        const float corr = device_ ? device_->getSubMonoCorrelation() : 1.0f;
        g.setColour(corr > 0.9f ? Palette::accentTeal : Palette::accentAmber);
        g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
        g.drawText("MONO-SAFE SUB (<120Hz): " + juce::String(static_cast<int>(std::round(corr * 100.0f))) + "%",
                   sb.reduced(10, 6), juce::Justification::topRight, false);
    }
}

void AngelBassPopOutView::resized() {
    auto b = getLocalBounds();
    auto topBar = b.removeFromTop(44).reduced(10, 7);

    for (int i = 0; i < 4; ++i) {
        flavorTabs_[i].setBounds(topBar.removeFromLeft(78));
        topBar.removeFromLeft(4);
    }
    topBar.removeFromLeft(8);

    prevPresetBtn_.setBounds(topBar.removeFromLeft(28));
    topBar.removeFromLeft(4);
    activePresetLabel_.setBounds(topBar.removeFromLeft(155));
    topBar.removeFromLeft(4);
    nextPresetBtn_.setBounds(topBar.removeFromLeft(28));
    topBar.removeFromLeft(6);
    inspireBtn_.setBounds(topBar.removeFromRight(66));
    topBar.removeFromRight(5);
    mutateBtn_.setBounds(topBar.removeFromRight(62));

    auto body = b.reduced(8);
    auto leftPane = body.removeFromLeft(230);
    body.removeFromLeft(10);

    presetDescLabel_.setBounds(leftPane.removeFromBottom(28));
    leftPane.removeFromBottom(4);
    presetList_.setBounds(leftPane);

    scopeBounds_ = body.removeFromTop(104);
    body.removeFromTop(8);

    auto modeRow = body.removeFromBottom(36);
    driveModeCombo_->setBounds(modeRow.removeFromLeft(138).reduced(2));
    modeRow.removeFromLeft(6);
    filterModeCombo_->setBounds(modeRow.removeFromLeft(138).reduced(2));
    subOctaveToggle_->setBounds(modeRow.removeFromRight(88).withHeight(28).reduced(2));
    body.removeFromBottom(4);

    auto microRow = body.removeFromBottom(58);
    const int mw = microRow.getWidth() / 7;
    fltEnvKnob_->setBounds(microRow.removeFromLeft(mw).reduced(1));
    filterResKnob_->setBounds(microRow.removeFromLeft(mw).reduced(1));
    reeseMotionKnob_->setBounds(microRow.removeFromLeft(mw).reduced(1));
    bassChorusKnob_->setBounds(microRow.removeFromLeft(mw).reduced(1));
    osc2LevelKnob_->setBounds(microRow.removeFromLeft(mw).reduced(1));
    osc3LevelKnob_->setBounds(microRow.removeFromLeft(mw).reduced(1));
    osc4LevelKnob_->setBounds(microRow.reduced(1));
    body.removeFromBottom(4);

    auto row1 = body.removeFromTop(body.getHeight() / 2);
    auto row2 = body;
    const int kw = row1.getWidth() / 4;
    punchKnob_->setBounds(row1.removeFromLeft(kw).reduced(4));
    decayKnob_->setBounds(row1.removeFromLeft(kw).reduced(4));
    driveKnob_->setBounds(row1.removeFromLeft(kw).reduced(4));
    toneKnob_->setBounds(row1.reduced(4));

    widthKnob_->setBounds(row2.removeFromLeft(kw).reduced(4));
    glideKnob_->setBounds(row2.removeFromLeft(kw).reduced(4));
    subBoostKnob_->setBounds(row2.removeFromLeft(kw).reduced(4));
    gainKnob_->setBounds(row2.reduced(4));
}

} // namespace angeldaw
