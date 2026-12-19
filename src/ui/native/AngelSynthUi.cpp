#include "AngelSynthUi.h"
#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

// =============================================================================
// AngelSynthStripViz
// =============================================================================
AngelSynthStripViz::AngelSynthStripViz(AngelSynthDevice& device)
    : device_(device) {}

void AngelSynthStripViz::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(b, 4.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(b, 4.0f, 1.0f);

    std::array<float, 128> samples{};
    const int count = device_.copyScopeSamples(samples.data(), static_cast<int>(samples.size()));

    const float midY = b.getCentreY();
    const float ampH = b.getHeight() * 0.38f;
    g.setColour(Palette::accentTeal.withAlpha(0.85f));
    if (count > 2) {
        juce::Path p;
        for (int i = 0; i < count; ++i) {
            const float x = b.getX() + 3.0f + (b.getWidth() - 6.0f) * static_cast<float>(i) / static_cast<float>(count - 1);
            const float y = midY - std::clamp(samples[static_cast<size_t>(i)], -1.0f, 1.0f) * ampH;
            if (i == 0) p.startNewSubPath(x, y);
            else p.lineTo(x, y);
        }
        g.strokePath(p, juce::PathStrokeType(1.4f));
    } else {
        g.setColour(Palette::border);
        g.drawHorizontalLine(static_cast<int>(midY), b.getX() + 4.0f, b.getRight() - 4.0f);
    }

    const int voices = device_.getActiveVoiceCount();
    g.setColour(voices > 0 ? Palette::accentTeal : Palette::textMuted);
    g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    g.drawText("V:" + juce::String(voices), b.reduced(4, 2), juce::Justification::topRight, false);
}

// =============================================================================
// AngelSynthPopOutView
// =============================================================================
AngelSynthPopOutView::AngelSynthPopOutView(std::shared_ptr<AngelSynthDevice> device)
    : device_(std::move(device)),
      monoToggle_(device_->getApvts(), "mono_legato", "Mono", Palette::accentTeal),
      masterGainKnob_(device_->getApvts(), "master_gain", "Gain", Palette::accentTeal) {

    auto styleTab = [](juce::TextButton& btn, bool active) {
        btn.setColour(juce::TextButton::buttonColourId, active ? Palette::accentTeal.withAlpha(0.25f) : Palette::recessedBg);
        btn.setColour(juce::TextButton::textColourOffId, active ? Palette::textPrimary : Palette::textMuted);
    };

    performTabBtn_.onClick = [this]() { setViewMode(ViewMode::Perform); };
    editTabBtn_.onClick = [this]() { setViewMode(ViewMode::Edit); };
    addAndMakeVisible(performTabBtn_);
    addAndMakeVisible(editTabBtn_);

    prevPresetBtn_.onClick = [this]() { stepPreset(-1); };
    nextPresetBtn_.onClick = [this]() { stepPreset(1); };
    addAndMakeVisible(prevPresetBtn_);
    addAndMakeVisible(nextPresetBtn_);

    activePresetLabel_.setFont(juce::FontOptions(12.5f, juce::Font::bold));
    activePresetLabel_.setColour(juce::Label::textColourId, Palette::textPrimary);
    activePresetLabel_.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(activePresetLabel_);

    mutateBtn_.setColour(juce::TextButton::buttonColourId, Palette::accentAmber.withAlpha(0.22f));
    mutateBtn_.setColour(juce::TextButton::textColourOffId, Palette::accentAmber);
    mutateBtn_.setTooltip("Subtle +/-15% musical variation of current sound");
    mutateBtn_.onClick = [this]() {
        if (device_) {
            device_->mutatePreset(0);
            repaint();
        }
    };
    addAndMakeVisible(mutateBtn_);

    inspireBtn_.setColour(juce::TextButton::buttonColourId, Palette::accentTeal.withAlpha(0.24f));
    inspireBtn_.setColour(juce::TextButton::textColourOffId, Palette::accentTeal);
    inspireBtn_.setTooltip("Generate a brand-new playable sound across 8 archetypes & 32 wavetables");
    inspireBtn_.onClick = [this]() {
        if (device_) {
            const std::string name = device_->inspirePreset(0);
            activePresetLabel_.setText(name, juce::dontSendNotification);
            presetDescLabel_.setText("Generated fresh patch — tweak macros or click Mutate to refine", juce::dontSendNotification);
            repaint();
        }
    };
    addAndMakeVisible(inspireBtn_);
    addAndMakeVisible(monoToggle_);
    addAndMakeVisible(masterGainKnob_);

    // Genre Pills
    static constexpr const char* kGenreNames[4] = { "All", "Afrobeats", "R&B", "Trap" };
    static constexpr SynthGenre kGenres[4] = { SynthGenre::All, SynthGenre::Afrobeats, SynthGenre::RnB, SynthGenre::Trap };
    for (int i = 0; i < 4; ++i) {
        genrePills_[i].setButtonText(kGenreNames[i]);
        genrePills_[i].onClick = [this, g = kGenres[i]]() {
            activeGenre_ = g;
            rebuildFilteredPresets();
        };
        addAndMakeVisible(genrePills_[i]);
        performComponents_.push_back(&genrePills_[i]);
    }

    // Category Pills
    static constexpr const char* kCatNames[6] = { "All", "Keys", "Pads", "Plucks", "Leads", "Strings" };
    static constexpr SynthCategory kCats[6] = {
        SynthCategory::All, SynthCategory::Keys, SynthCategory::Pads,
        SynthCategory::Plucks, SynthCategory::Leads, SynthCategory::Strings
    };
    for (int i = 0; i < 6; ++i) {
        catPills_[i].setButtonText(kCatNames[i]);
        catPills_[i].onClick = [this, c = kCats[i]]() {
            activeCategory_ = c;
            rebuildFilteredPresets();
        };
        addAndMakeVisible(catPills_[i]);
        performComponents_.push_back(&catPills_[i]);
    }

    searchBox_.setTextToShowWhenEmpty("Search presets...", Palette::textMuted);
    searchBox_.setColour(juce::TextEditor::backgroundColourId, Palette::recessedBg);
    searchBox_.setColour(juce::TextEditor::textColourId, Palette::textPrimary);
    searchBox_.setColour(juce::TextEditor::outlineColourId, Palette::border);
    searchBox_.onTextChange = [this]() { rebuildFilteredPresets(); };
    addAndMakeVisible(searchBox_);
    performComponents_.push_back(&searchBox_);

    presetList_.setModel(this);
    presetList_.setRowHeight(24);
    presetList_.setColour(juce::ListBox::backgroundColourId, Palette::recessedBg);
    presetList_.setColour(juce::ListBox::outlineColourId, Palette::border);
    addAndMakeVisible(presetList_);
    performComponents_.push_back(&presetList_);

    presetDescLabel_.setFont(juce::FontOptions(11.0f, juce::Font::plain));
    presetDescLabel_.setColour(juce::Label::textColourId, Palette::textMuted);
    addAndMakeVisible(presetDescLabel_);
    performComponents_.push_back(&presetDescLabel_);

    // 6 Perform Macros
    auto& apvts = device_->getApvts();
    struct MacroInfo { const char* id; const char* title; juce::Colour col; };
    const MacroInfo macros[6] = {
        { "macro_brightness", "Brightness", Palette::accentTeal },
        { "macro_shape",      "Shape",      Palette::accentTeal },
        { "macro_motion",     "Motion",     Palette::accentTeal },
        { "macro_texture",    "Texture",    Palette::accentAmber },
        { "macro_space",      "Space",      Palette::accentTeal },
        { "macro_warmth",     "Warmth",     Palette::accentAmber }
    };
    for (int i = 0; i < 6; ++i) {
        macroKnobs_[i] = std::make_unique<NativeRotaryKnob>(apvts, macros[i].id, macros[i].title, macros[i].col);
        addAndMakeVisible(*macroKnobs_[i]);
        performComponents_.push_back(macroKnobs_[i].get());
    }

    // EDIT View Controls
    auto addEdit = [&](auto& ptr, auto* raw) {
        ptr.reset(raw);
        addChildComponent(*ptr);
        editComponents_.push_back(ptr.get());
    };

    addEdit(oscACombo_, new NativeParamCombo(apvts, "osc_a_wave", "Osc A"));
    addEdit(oscBCombo_, new NativeParamCombo(apvts, "osc_b_wave", "Osc B"));
    addEdit(fmRatioCombo_, new NativeParamCombo(apvts, "fm_ratio", "FM Ratio"));
    addEdit(texModeCombo_, new NativeParamCombo(apvts, "texture_mode", "Texture"));
    addEdit(fltTypeCombo_, new NativeParamCombo(apvts, "filter_type", "Filter"));
    addEdit(lfoTargetCombo_, new NativeParamCombo(apvts, "lfo_target", "LFO Dest"));
    addEdit(lfoShapeCombo_, new NativeParamCombo(apvts, "lfo_shape", "LFO Shape"));

    addEdit(morphKnob_, new NativeRotaryKnob(apvts, "osc_morph", "Morph", Palette::accentTeal));
    addEdit(oscBSemiKnob_, new NativeRotaryKnob(apvts, "osc_b_semi", "OscB Semi", Palette::accentTeal));
    addEdit(oscBDetuneKnob_, new NativeRotaryKnob(apvts, "osc_b_detune", "OscB Ct", Palette::accentTeal));
    addEdit(unisonKnob_, new NativeRotaryKnob(apvts, "osc_unison", "Unison", Palette::accentTeal));
    addEdit(detuneKnob_, new NativeRotaryKnob(apvts, "osc_detune", "Detune", Palette::accentTeal));
    addEdit(spreadKnob_, new NativeRotaryKnob(apvts, "osc_spread", "Spread", Palette::accentTeal));
    addEdit(fmDepthKnob_, new NativeRotaryKnob(apvts, "fm_depth", "FM Depth", Palette::accentAmber));
    addEdit(fmDecayKnob_, new NativeRotaryKnob(apvts, "fm_decay_ms", "FM Dec", Palette::accentAmber));
    addEdit(pitchEnvStKnob_, new NativeRotaryKnob(apvts, "pitch_env_st", "Ptch Env", Palette::accentAmber));
    addEdit(pitchEnvMsKnob_, new NativeRotaryKnob(apvts, "pitch_env_ms", "Ptch ms", Palette::accentAmber));
    addEdit(subKnob_, new NativeRotaryKnob(apvts, "sub_level", "Sub", Palette::accentTeal));
    addEdit(texLvlKnob_, new NativeRotaryKnob(apvts, "texture_level", "Tex Lvl", Palette::accentAmber));

    addEdit(cutoffKnob_, new NativeRotaryKnob(apvts, "filter_cutoff", "Cutoff", Palette::accentTeal));
    addEdit(resKnob_, new NativeRotaryKnob(apvts, "filter_res", "Res", Palette::accentTeal));
    addEdit(fltEnvKnob_, new NativeRotaryKnob(apvts, "filter_env_amt", "Flt Env", Palette::accentAmber));
    addEdit(fltKeyTrackKnob_, new NativeRotaryKnob(apvts, "filter_key_track", "Key Trk", Palette::accentTeal));

    addEdit(ampAtkKnob_, new NativeRotaryKnob(apvts, "amp_attack", "Amp Atk", Palette::accentTeal));
    addEdit(ampDecKnob_, new NativeRotaryKnob(apvts, "amp_decay", "Amp Dec", Palette::accentTeal));
    addEdit(ampSusKnob_, new NativeRotaryKnob(apvts, "amp_sustain", "Amp Sus", Palette::accentTeal));
    addEdit(ampRelKnob_, new NativeRotaryKnob(apvts, "amp_release", "Amp Rel", Palette::accentTeal));

    addEdit(fltAtkKnob_, new NativeRotaryKnob(apvts, "flt_attack", "Flt Atk", Palette::accentAmber));
    addEdit(fltDecKnob_, new NativeRotaryKnob(apvts, "flt_decay", "Flt Dec", Palette::accentAmber));
    addEdit(fltSusKnob_, new NativeRotaryKnob(apvts, "flt_sustain", "Flt Sus", Palette::accentAmber));
    addEdit(fltRelKnob_, new NativeRotaryKnob(apvts, "flt_release", "Flt Rel", Palette::accentAmber));

    addEdit(lfoRateKnob_, new NativeRotaryKnob(apvts, "lfo_rate", "LFO Rate", Palette::accentTeal));
    addEdit(lfoDepthKnob_, new NativeRotaryKnob(apvts, "lfo_depth", "LFO Amt", Palette::accentTeal));
    addEdit(glideKnob_, new NativeRotaryKnob(apvts, "glide_ms", "Glide ms", Palette::accentTeal));

    addEdit(chorusKnob_, new NativeRotaryKnob(apvts, "fx_chorus", "Chorus", Palette::accentTeal));
    addEdit(delayKnob_, new NativeRotaryKnob(apvts, "fx_delay", "Delay", Palette::accentTeal));
    addEdit(reverbKnob_, new NativeRotaryKnob(apvts, "fx_reverb", "Reverb", Palette::accentTeal));
    addEdit(warmthKnob_, new NativeRotaryKnob(apvts, "fx_warmth", "Warmth", Palette::accentAmber));
    addEdit(phaserKnob_, new NativeRotaryKnob(apvts, "fx_phaser", "Phaser", Palette::accentTeal));
    addEdit(lofiKnob_, new NativeRotaryKnob(apvts, "fx_lofi", "Lo-Fi", Palette::accentAmber));

    // 4-Oscillator Hybrid Engine controls
    addEdit(osc1WarpModeCombo_, new NativeParamCombo(apvts, "osc1_warp_mode", "Warp"));
    addEdit(osc1WarpAmtKnob_, new NativeRotaryKnob(apvts, "osc1_warp_amt", "Warp Amt", Palette::accentAmber));
    addEdit(osc2ModeCombo_, new NativeParamCombo(apvts, "osc2_mode", "Osc2 Mode"));
    addEdit(osc2LevelKnob_, new NativeRotaryKnob(apvts, "osc2_level", "Osc2 Lvl", Palette::accentTeal));
    addEdit(osc3LevelKnob_, new NativeRotaryKnob(apvts, "osc3_level", "Osc3 Lvl", Palette::accentTeal));
    addEdit(osc3DecayKnob_, new NativeRotaryKnob(apvts, "osc3_decay_ms", "Osc3 Dec", Palette::accentAmber));
    addEdit(osc4LevelKnob_, new NativeRotaryKnob(apvts, "osc4_level", "Osc4 Lvl", Palette::accentTeal));
    addEdit(osc4BypassToggle_, new NativeParamToggle(apvts, "osc4_filter_bypass", "Osc4 Direct", Palette::accentAmber));

    styleTab(performTabBtn_, true);
    styleTab(editTabBtn_, false);

    rebuildFilteredPresets();
    setViewMode(ViewMode::Perform);
    setSize(840, 560);
    startTimerHz(30);
}

AngelSynthPopOutView::~AngelSynthPopOutView() {
    stopTimer();
}

void AngelSynthPopOutView::setViewMode(ViewMode mode) {
    viewMode_ = mode;
    const bool isPerf = (mode == ViewMode::Perform);
    for (auto* c : performComponents_) c->setVisible(isPerf);
    for (auto* c : editComponents_) c->setVisible(!isPerf);

    performTabBtn_.setColour(juce::TextButton::buttonColourId, isPerf ? Palette::accentTeal.withAlpha(0.28f) : Palette::recessedBg);
    performTabBtn_.setColour(juce::TextButton::textColourOffId, isPerf ? Palette::textPrimary : Palette::textMuted);
    editTabBtn_.setColour(juce::TextButton::buttonColourId, !isPerf ? Palette::accentTeal.withAlpha(0.28f) : Palette::recessedBg);
    editTabBtn_.setColour(juce::TextButton::textColourOffId, !isPerf ? Palette::textPrimary : Palette::textMuted);

    resized();
    repaint();
}

void AngelSynthPopOutView::rebuildFilteredPresets() {
    const auto& all = getAngelSynthPresets();
    const juce::String query = searchBox_.getText().trim().toLowerCase();

    filteredIndices_.clear();
    for (int i = 0; i < static_cast<int>(all.size()); ++i) {
        const auto& p = all[static_cast<size_t>(i)];
        if (activeGenre_ != SynthGenre::All && p.genre != activeGenre_) continue;
        if (activeCategory_ != SynthCategory::All && p.category != activeCategory_) continue;
        if (query.isNotEmpty()) {
            const juce::String nameLower = juce::String(p.name).toLowerCase();
            if (!nameLower.contains(query)) continue;
        }
        filteredIndices_.push_back(i);
    }

    static constexpr SynthGenre kGenres[4] = { SynthGenre::All, SynthGenre::Afrobeats, SynthGenre::RnB, SynthGenre::Trap };
    for (int i = 0; i < 4; ++i) {
        const bool on = (activeGenre_ == kGenres[i]);
        genrePills_[i].setColour(juce::TextButton::buttonColourId, on ? Palette::accentTeal.withAlpha(0.26f) : Palette::recessedBg);
        genrePills_[i].setColour(juce::TextButton::textColourOffId, on ? Palette::accentTeal : Palette::textMuted);
    }
    static constexpr SynthCategory kCats[6] = {
        SynthCategory::All, SynthCategory::Keys, SynthCategory::Pads,
        SynthCategory::Plucks, SynthCategory::Leads, SynthCategory::Strings
    };
    for (int i = 0; i < 6; ++i) {
        const bool on = (activeCategory_ == kCats[i]);
        catPills_[i].setColour(juce::TextButton::buttonColourId, on ? Palette::accentAmber.withAlpha(0.24f) : Palette::recessedBg);
        catPills_[i].setColour(juce::TextButton::textColourOffId, on ? Palette::accentAmber : Palette::textMuted);
    }

    presetList_.updateContent();
    presetList_.repaint();
}

void AngelSynthPopOutView::selectPresetByGlobalIndex(int idx) {
    const auto& all = getAngelSynthPresets();
    if (!device_ || idx < 0 || idx >= static_cast<int>(all.size())) return;
    device_->loadPreset(idx);
    const auto& p = all[static_cast<size_t>(idx)];
    activePresetLabel_.setText(p.name, juce::dontSendNotification);
    presetDescLabel_.setText(p.description, juce::dontSendNotification);
    presetList_.repaint();
}

void AngelSynthPopOutView::stepPreset(int delta) {
    if (!device_) return;
    const int total = static_cast<int>(getAngelSynthPresets().size());
    if (total <= 0) return;
    const int cur = device_->getCurrentPresetIndex();
    const int next = (cur + delta + total) % total;
    selectPresetByGlobalIndex(next);
}

int AngelSynthPopOutView::getNumRows() {
    return static_cast<int>(filteredIndices_.size());
}

void AngelSynthPopOutView::paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool /*rowIsSelected*/) {
    if (rowNumber < 0 || rowNumber >= static_cast<int>(filteredIndices_.size())) return;
    const int globalIdx = filteredIndices_[static_cast<size_t>(rowNumber)];
    const auto& p = getAngelSynthPresets()[static_cast<size_t>(globalIdx)];
    const bool isCurrent = device_ && (device_->getCurrentPresetIndex() == globalIdx);

    if (isCurrent) {
        g.setColour(Palette::accentTeal.withAlpha(0.22f));
        g.fillRoundedRectangle(2.0f, 1.0f, static_cast<float>(width - 4), static_cast<float>(height - 2), 3.0f);
    }

    g.setColour(isCurrent ? Palette::textPrimary : Palette::textMuted);
    g.setFont(juce::FontOptions(11.5f, isCurrent ? juce::Font::bold : juce::Font::plain));
    g.drawText(p.name, 8, 0, width - 104, height, juce::Justification::centredLeft, true);

    g.setColour(Palette::accentAmber.withAlpha(0.8f));
    g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    g.drawText(synthGenreToString(p.genre), width - 98, 0, 52, height, juce::Justification::centredRight, false);

    g.setColour(Palette::accentTeal.withAlpha(0.85f));
    g.drawText(synthCategoryToString(p.category), width - 44, 0, 38, height, juce::Justification::centredRight, false);
}

void AngelSynthPopOutView::listBoxItemClicked(int row, const juce::MouseEvent&) {
    if (row >= 0 && row < static_cast<int>(filteredIndices_.size())) {
        selectPresetByGlobalIndex(filteredIndices_[static_cast<size_t>(row)]);
    }
}

void AngelSynthPopOutView::timerCallback() {
    if (!device_) return;
    const int idx = device_->getCurrentPresetIndex();
    const auto& all = getAngelSynthPresets();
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

void AngelSynthPopOutView::paint(juce::Graphics& g) {
    g.fillAll(Palette::canvasBg);

    auto topBar = getLocalBounds().removeFromTop(44).toFloat();
    g.setColour(Palette::panelBg);
    g.fillRoundedRectangle(topBar.reduced(4.0f, 2.0f), 6.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(topBar.reduced(4.0f, 2.0f), 6.0f, 1.0f);

    if (viewMode_ == ViewMode::Perform) {
        // Scope visualizer in Perform mode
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
                g.setColour(Palette::accentTeal);
                g.strokePath(p, juce::PathStrokeType(1.8f));
            }

            const int voices = device_ ? device_->getActiveVoiceCount() : 0;
            g.setColour(Palette::textMuted);
            g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
            g.drawText("ACTIVE VOICES: " + juce::String(voices) + " / 16", sb.reduced(10, 6), juce::Justification::topRight, false);
        }
    } else {
        // Edit view 4-card backgrounds
        auto b = getLocalBounds().withTrimmedTop(50).reduced(6);
        auto topRow = b.removeFromTop(b.getHeight() / 2 - 3);
        b.removeFromTop(6);
        auto card1 = topRow.removeFromLeft(topRow.getWidth() / 2 - 3).toFloat();
        topRow.removeFromLeft(6);
        auto card2 = topRow.toFloat();
        auto card3 = b.removeFromLeft(b.getWidth() / 2 - 3).toFloat();
        b.removeFromLeft(6);
        auto card4 = b.toFloat();

        auto drawCard = [&](juce::Rectangle<float> r, const char* title) {
            g.setColour(Palette::panelBg);
            g.fillRoundedRectangle(r, 6.0f);
            g.setColour(Palette::border);
            g.drawRoundedRectangle(r, 6.0f, 1.0f);
            g.setColour(Palette::accentTeal);
            g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
            g.drawText(title, r.reduced(10, 6).removeFromTop(16), juce::Justification::centredLeft, false);
        };
        drawCard(card1, "OSC 1 & 2 / WARP / FM / TEXTURE");
        drawCard(card2, "FILTER & ENVELOPES");
        drawCard(card3, "LFO & GLIDE");
        drawCard(card4, "INTERNAL MASTER FX & OSC 3-4");
    }
}

void AngelSynthPopOutView::resized() {
    auto b = getLocalBounds();
    auto topBar = b.removeFromTop(44).reduced(10, 7);

    performTabBtn_.setBounds(topBar.removeFromLeft(78));
    topBar.removeFromLeft(4);
    editTabBtn_.setBounds(topBar.removeFromLeft(64));
    topBar.removeFromLeft(14);

    prevPresetBtn_.setBounds(topBar.removeFromLeft(28));
    topBar.removeFromLeft(4);
    activePresetLabel_.setBounds(topBar.removeFromLeft(190));
    topBar.removeFromLeft(4);
    nextPresetBtn_.setBounds(topBar.removeFromLeft(28));
    topBar.removeFromLeft(8);

    mutateBtn_.setBounds(topBar.removeFromLeft(64));
    topBar.removeFromLeft(6);
    inspireBtn_.setBounds(topBar.removeFromLeft(68));
    topBar.removeFromLeft(8);
    monoToggle_.setBounds(topBar.removeFromLeft(60));
    masterGainKnob_.setBounds(topBar.removeFromRight(66));

    if (viewMode_ == ViewMode::Perform) {
        auto body = b.reduced(8);
        auto leftPane = body.removeFromLeft(360);
        body.removeFromLeft(10);

        auto genreRow = leftPane.removeFromTop(24);
        const int gw = genreRow.getWidth() / 4;
        for (int i = 0; i < 4; ++i) {
            genrePills_[i].setBounds(genreRow.removeFromLeft(gw).reduced(1));
        }
        leftPane.removeFromTop(4);

        auto catRow = leftPane.removeFromTop(22);
        const int cw = catRow.getWidth() / 6;
        for (int i = 0; i < 6; ++i) {
            catPills_[i].setBounds(catRow.removeFromLeft(cw).reduced(1));
        }
        leftPane.removeFromTop(6);

        searchBox_.setBounds(leftPane.removeFromTop(24));
        leftPane.removeFromTop(6);
        presetDescLabel_.setBounds(leftPane.removeFromBottom(22));
        leftPane.removeFromBottom(4);
        presetList_.setBounds(leftPane);

        scopeBounds_ = body.removeFromTop(140);
        body.removeFromTop(10);

        // 2x3 Perform Macro Grid
        auto row1 = body.removeFromTop(body.getHeight() / 2);
        auto row2 = body;
        const int mw = row1.getWidth() / 3;
        for (int i = 0; i < 3; ++i) {
            macroKnobs_[i]->setBounds(row1.removeFromLeft(mw).reduced(6));
            macroKnobs_[i + 3]->setBounds(row2.removeFromLeft(mw).reduced(6));
        }
    } else {
        scopeBounds_ = {};
        auto area = b.reduced(6);
        auto topRow = area.removeFromTop(area.getHeight() / 2 - 3);
        area.removeFromTop(6);
        auto c1 = topRow.removeFromLeft(topRow.getWidth() / 2 - 3).reduced(8).withTrimmedTop(22);
        topRow.removeFromLeft(6);
        auto c2 = topRow.reduced(8).withTrimmedTop(22);
        auto c3 = area.removeFromLeft(area.getWidth() / 2 - 3).reduced(8).withTrimmedTop(22);
        area.removeFromLeft(6);
        auto c4 = area.reduced(8).withTrimmedTop(22);

        // Card 1: Osc 1 & 2, Warp, FM, Texture
        auto r1a = c1.removeFromTop(34);
        oscACombo_->setBounds(r1a.removeFromLeft(112).reduced(2));
        oscBCombo_->setBounds(r1a.removeFromLeft(112).reduced(2));
        fmRatioCombo_->setBounds(r1a.removeFromLeft(80).reduced(2));
        texModeCombo_->setBounds(r1a.reduced(2));
        c1.removeFromTop(2);
        auto r1b = c1.removeFromTop(54);
        const int kw1b = r1b.getWidth() / 6;
        morphKnob_->setBounds(r1b.removeFromLeft(kw1b).reduced(1));
        oscBSemiKnob_->setBounds(r1b.removeFromLeft(kw1b).reduced(1));
        oscBDetuneKnob_->setBounds(r1b.removeFromLeft(kw1b).reduced(1));
        unisonKnob_->setBounds(r1b.removeFromLeft(kw1b).reduced(1));
        detuneKnob_->setBounds(r1b.removeFromLeft(kw1b).reduced(1));
        spreadKnob_->setBounds(r1b.reduced(1));
        auto r1c = c1.removeFromTop(54);
        const int kw1c = r1c.getWidth() / 6;
        fmDepthKnob_->setBounds(r1c.removeFromLeft(kw1c).reduced(1));
        fmDecayKnob_->setBounds(r1c.removeFromLeft(kw1c).reduced(1));
        pitchEnvStKnob_->setBounds(r1c.removeFromLeft(kw1c).reduced(1));
        pitchEnvMsKnob_->setBounds(r1c.removeFromLeft(kw1c).reduced(1));
        subKnob_->setBounds(r1c.removeFromLeft(kw1c).reduced(1));
        texLvlKnob_->setBounds(r1c.reduced(1));
        auto r1d = c1.removeFromTop(54);
        osc1WarpModeCombo_->setBounds(r1d.removeFromLeft(96).withHeight(34).reduced(2));
        osc1WarpAmtKnob_->setBounds(r1d.removeFromLeft(86).reduced(1));
        osc2ModeCombo_->setBounds(r1d.removeFromLeft(112).withHeight(34).reduced(2));
        osc2LevelKnob_->setBounds(r1d.reduced(1));

        // Card 2: Filter & Envs
        auto r2a = c2.removeFromTop(72);
        fltTypeCombo_->setBounds(r2a.removeFromLeft(96).withHeight(38).reduced(2));
        const int kw2a = r2a.getWidth() / 4;
        cutoffKnob_->setBounds(r2a.removeFromLeft(kw2a).reduced(1));
        resKnob_->setBounds(r2a.removeFromLeft(kw2a).reduced(1));
        fltEnvKnob_->setBounds(r2a.removeFromLeft(kw2a).reduced(1));
        fltKeyTrackKnob_->setBounds(r2a.reduced(1));
        auto r2b = c2.removeFromTop(66);
        const int kw2 = r2b.getWidth() / 4;
        ampAtkKnob_->setBounds(r2b.removeFromLeft(kw2).reduced(2));
        ampDecKnob_->setBounds(r2b.removeFromLeft(kw2).reduced(2));
        ampSusKnob_->setBounds(r2b.removeFromLeft(kw2).reduced(2));
        ampRelKnob_->setBounds(r2b.reduced(2));

        // Card 3: LFO, Glide & Filter Env
        auto r3a = c3.removeFromTop(72);
        lfoTargetCombo_->setBounds(r3a.removeFromLeft(84).withHeight(38).reduced(2));
        lfoShapeCombo_->setBounds(r3a.removeFromLeft(84).withHeight(38).reduced(2));
        const int kw3a = r3a.getWidth() / 3;
        lfoRateKnob_->setBounds(r3a.removeFromLeft(kw3a).reduced(1));
        lfoDepthKnob_->setBounds(r3a.removeFromLeft(kw3a).reduced(1));
        glideKnob_->setBounds(r3a.reduced(1));
        auto r3b = c3.removeFromTop(66);
        const int kw3 = r3b.getWidth() / 4;
        fltAtkKnob_->setBounds(r3b.removeFromLeft(kw3).reduced(2));
        fltDecKnob_->setBounds(r3b.removeFromLeft(kw3).reduced(2));
        fltSusKnob_->setBounds(r3b.removeFromLeft(kw3).reduced(2));
        fltRelKnob_->setBounds(r3b.reduced(2));

        // Card 4: Master FX + Osc 3 & 4
        auto r4a = c4.removeFromTop(88);
        const int kw4a = r4a.getWidth() / 6;
        chorusKnob_->setBounds(r4a.removeFromLeft(kw4a).reduced(2));
        delayKnob_->setBounds(r4a.removeFromLeft(kw4a).reduced(2));
        reverbKnob_->setBounds(r4a.removeFromLeft(kw4a).reduced(2));
        warmthKnob_->setBounds(r4a.removeFromLeft(kw4a).reduced(2));
        phaserKnob_->setBounds(r4a.removeFromLeft(kw4a).reduced(2));
        lofiKnob_->setBounds(r4a.reduced(2));
        c4.removeFromTop(6);
        auto r4b = c4.removeFromTop(82);
        const int kw4b = r4b.getWidth() / 4;
        osc3LevelKnob_->setBounds(r4b.removeFromLeft(kw4b).reduced(2));
        osc3DecayKnob_->setBounds(r4b.removeFromLeft(kw4b).reduced(2));
        osc4LevelKnob_->setBounds(r4b.removeFromLeft(kw4b).reduced(2));
        osc4BypassToggle_->setBounds(r4b.reduced(6).withSizeKeepingCentre(92, 28));
    }
}

} // namespace angeldaw
