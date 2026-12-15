#include "DrumPadSourceCard.h"
#include "../../audio/native/drums/DrumSynthPresets.h"
#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
bool isAudioFile(const juce::File& f) {
    const auto ext = f.getFileExtension().toLowerCase();
    return ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac" || ext == ".mp3" || ext == ".ogg";
}
} // namespace

DrumPadSourceCard::DrumPadSourceCard() {
    headerLabel_.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    headerLabel_.setColour(juce::Label::textColourId, Palette::textPrimary);
    addAndMakeVisible(headerLabel_);

    sourceToggleBtn_.onClick = [this]() {
        slot_.sourceType = (slot_.sourceType == PadSourceType::DrumSynth)
            ? PadSourceType::Sample
            : PadSourceType::DrumSynth;
        updateModeVisibility();
        if (onPadEdited) onPadEdited(slot_);
        if (onAuditionRequested) onAuditionRequested(slot_.midiNote);
        repaint();
    };
    addAndMakeVisible(sourceToggleBtn_);

    loadBtn_.onClick = [this]() { openSwapMenuOrChooser(); };
    addAndMakeVisible(loadBtn_);

    modelBadge_.setFont(juce::FontOptions(10.0f, juce::Font::bold));
    modelBadge_.setColour(juce::Label::textColourId, Palette::accentAmber);
    modelBadge_.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(modelBadge_);

    prevPresetBtn_.onClick = [this]() { stepSynthPreset(-1); };
    nextPresetBtn_.onClick = [this]() { stepSynthPreset(1); };
    addAndMakeVisible(prevPresetBtn_);
    addAndMakeVisible(nextPresetBtn_);

    presetNameLabel_.setFont(juce::FontOptions(10.5f, juce::Font::bold));
    presetNameLabel_.setColour(juce::Label::textColourId, Palette::textPrimary);
    presetNameLabel_.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(presetNameLabel_);

    mutateBtn_.setColour(juce::TextButton::buttonColourId, Palette::accentAmber.withAlpha(0.22f));
    mutateBtn_.setColour(juce::TextButton::textColourOffId, Palette::accentAmber);
    mutateBtn_.onClick = [this]() {
        static uint32_t sSeed = 101u;
        DrumSynthCore::mutateParams(slot_.drumSynth, sSeed++ * 747796405u + 1u);
        syncFromPad(trackId_, padIndex_, slot_);
        if (onPadEdited) onPadEdited(slot_);
        if (onAuditionRequested) onAuditionRequested(slot_.midiNote);
    };
    addAndMakeVisible(mutateBtn_);

    setupKnob(synthKnobs_[0], "Tune",  -24.0, 24.0,   0.5, Palette::accentAmber);
    setupKnob(synthKnobs_[1], "Decay",  20.0, 2500.0, 1.0, Palette::accentAmber);
    setupKnob(synthKnobs_[2], "Punch",   0.0, 100.0,  1.0, Palette::accentAmber);
    setupKnob(synthKnobs_[3], "Tone",    0.0, 100.0,  1.0, Palette::accentTeal);
    setupKnob(synthKnobs_[4], "Grit",    0.0, 100.0,  1.0, Palette::accentAmber);
    setupKnob(synthKnobs_[5], "Gain",  -24.0, 12.0,   0.2, Palette::accentTeal);

    for (int i = 0; i < 6; ++i) {
        synthKnobs_[i].slider.onValueChange = [this, i]() {
            if (updating_) return;
            const float v = static_cast<float>(synthKnobs_[i].slider.getValue());
            if (i == 0) slot_.drumSynth.tuneSemis = v;
            else if (i == 1) slot_.drumSynth.decayMs = v;
            else if (i == 2) slot_.drumSynth.punch = v;
            else if (i == 3) slot_.drumSynth.tone = v;
            else if (i == 4) slot_.drumSynth.grit = v;
            else if (i == 5) slot_.drumSynth.gainDb = v;
            if (onPadEdited) onPadEdited(slot_);
        };
    }

    sampleFileLabel_.setFont(juce::FontOptions(10.5f, juce::Font::plain));
    sampleFileLabel_.setColour(juce::Label::textColourId, Palette::accentTeal);
    sampleFileLabel_.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(sampleFileLabel_);

    reverseBtn_.setClickingTogglesState(true);
    reverseBtn_.onClick = [this]() {
        if (updating_) return;
        slot_.sampleReverse = reverseBtn_.getToggleState();
        if (onPadEdited) onPadEdited(slot_);
    };
    addAndMakeVisible(reverseBtn_);

    chokeBox_.addItem("Choke: Off", 1);
    for (int c = 1; c <= 4; ++c) {
        chokeBox_.addItem("Choke: " + juce::String(c), c + 1);
    }
    chokeBox_.onChange = [this]() {
        if (updating_) return;
        slot_.chokeGroup = std::max(0, chokeBox_.getSelectedId() - 1);
        if (onPadEdited) onPadEdited(slot_);
    };
    addAndMakeVisible(chokeBox_);

    setupKnob(sampleKnobs_[0], "Pitch", -24.0, 24.0,   0.5, Palette::accentTeal);
    setupKnob(sampleKnobs_[1], "Start",   0.0, 90.0,   1.0, Palette::accentTeal);
    setupKnob(sampleKnobs_[2], "Decay",  20.0, 2500.0, 1.0, Palette::accentTeal);
    setupKnob(sampleKnobs_[3], "Gain",  -24.0, 12.0,   0.2, Palette::accentAmber);

    for (int i = 0; i < 4; ++i) {
        sampleKnobs_[i].slider.onValueChange = [this, i]() {
            if (updating_) return;
            const float v = static_cast<float>(sampleKnobs_[i].slider.getValue());
            if (i == 0) slot_.pitchSemitones = v;
            else if (i == 1) slot_.sampleStartNorm = v * 0.01f;
            else if (i == 2) slot_.sampleDecayMs = v;
            else if (i == 3) slot_.gainDb = v;
            if (onPadEdited) onPadEdited(slot_);
        };
    }

    updateModeVisibility();
}

void DrumPadSourceCard::setupKnob(MiniKnob& k, const juce::String& title, double minV, double maxV, double step, juce::Colour accent) {
    k.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 40, 11);
    k.slider.setRange(minV, maxV, step);
    k.slider.setColour(juce::Slider::rotarySliderFillColourId, accent);
    k.slider.setColour(juce::Slider::rotarySliderOutlineColourId, Palette::border);
    k.slider.setColour(juce::Slider::thumbColourId, accent.brighter(0.25f));
    k.slider.setColour(juce::Slider::textBoxTextColourId, Palette::textPrimary);
    k.slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    k.slider.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    addAndMakeVisible(k.slider);

    k.label.setText(title, juce::dontSendNotification);
    k.label.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    k.label.setColour(juce::Label::textColourId, Palette::textMuted);
    k.label.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(k.label);
}

void DrumPadSourceCard::setFolded(bool folded) {
    folded_ = folded;
    updateModeVisibility();
    resized();
    repaint();
}

void DrumPadSourceCard::syncFromPad(const std::string& trackId, int padIndex, const DrumSlotModel& slot) {
    trackId_ = trackId;
    padIndex_ = padIndex;
    slot_ = slot;

    updating_ = true;
    headerLabel_.setText(
        "Pad " + juce::String(padIndex + 1) + " (" + midiNoteName(slot.midiNote) + ") " + slot.name,
        juce::dontSendNotification);

    const bool isSynth = (slot_.sourceType == PadSourceType::DrumSynth);
    sourceToggleBtn_.setButtonText(isSynth ? "SYNTH" : "SAMPLE");
    sourceToggleBtn_.setColour(juce::TextButton::buttonColourId,
                               (isSynth ? Palette::accentAmber : Palette::accentTeal).withAlpha(0.25f));
    sourceToggleBtn_.setColour(juce::TextButton::textColourOffId,
                               isSynth ? Palette::accentAmber : Palette::accentTeal);
    loadBtn_.setButtonText(isSynth ? "Preset..." : "Load...");

    modelBadge_.setText(drumSynthModelBadge(slot_.drumSynth.model), juce::dontSendNotification);
    presetNameLabel_.setText(
        slot_.drumSynth.presetName.empty() ? drumSynthModelToString(slot_.drumSynth.model) : slot_.drumSynth.presetName,
        juce::dontSendNotification);

    synthKnobs_[0].slider.setValue(slot_.drumSynth.tuneSemis, juce::dontSendNotification);
    synthKnobs_[1].slider.setValue(slot_.drumSynth.decayMs, juce::dontSendNotification);
    synthKnobs_[2].slider.setValue(slot_.drumSynth.punch, juce::dontSendNotification);
    synthKnobs_[3].slider.setValue(slot_.drumSynth.tone, juce::dontSendNotification);
    synthKnobs_[4].slider.setValue(slot_.drumSynth.grit, juce::dontSendNotification);
    synthKnobs_[5].slider.setValue(slot_.drumSynth.gainDb, juce::dontSendNotification);

    const juce::String fname = slot_.sampleFilePath.empty()
        ? "Drop .wav/.flac or click Load..."
        : juce::File(slot_.sampleFilePath).getFileName();
    sampleFileLabel_.setText(fname, juce::dontSendNotification);
    reverseBtn_.setToggleState(slot_.sampleReverse, juce::dontSendNotification);
    chokeBox_.setSelectedId(std::clamp(slot_.chokeGroup + 1, 1, 5), juce::dontSendNotification);

    sampleKnobs_[0].slider.setValue(slot_.pitchSemitones, juce::dontSendNotification);
    sampleKnobs_[1].slider.setValue(slot_.sampleStartNorm * 100.0f, juce::dontSendNotification);
    sampleKnobs_[2].slider.setValue(slot_.sampleDecayMs, juce::dontSendNotification);
    sampleKnobs_[3].slider.setValue(slot_.gainDb, juce::dontSendNotification);
    updating_ = false;

    updateModeVisibility();
    resized();
    repaint();
}

void DrumPadSourceCard::updateModeVisibility() {
    const bool show = !folded_;
    const bool isSynth = (slot_.sourceType == PadSourceType::DrumSynth);

    headerLabel_.setVisible(show);
    sourceToggleBtn_.setVisible(show);
    loadBtn_.setVisible(show);

    modelBadge_.setVisible(show && isSynth);
    prevPresetBtn_.setVisible(show && isSynth);
    presetNameLabel_.setVisible(show && isSynth);
    nextPresetBtn_.setVisible(show && isSynth);
    mutateBtn_.setVisible(show && isSynth);
    for (auto& k : synthKnobs_) {
        k.slider.setVisible(show && isSynth);
        k.label.setVisible(show && isSynth);
    }

    sampleFileLabel_.setVisible(show && !isSynth);
    reverseBtn_.setVisible(show && !isSynth);
    chokeBox_.setVisible(show && !isSynth);
    for (auto& k : sampleKnobs_) {
        k.slider.setVisible(show && !isSynth);
        k.label.setVisible(show && !isSynth);
    }
}

void DrumPadSourceCard::stepSynthPreset(int delta) {
    const auto& all = getDrumSynthPresets();
    if (all.empty()) return;
    int cur = 0;
    for (int i = 0; i < static_cast<int>(all.size()); ++i) {
        if (all[static_cast<size_t>(i)].name == slot_.drumSynth.presetName) {
            cur = i;
            break;
        }
    }
    const int next = (cur + delta + static_cast<int>(all.size())) % static_cast<int>(all.size());
    slot_.drumSynth = all[static_cast<size_t>(next)].params;
    syncFromPad(trackId_, padIndex_, slot_);
    if (onPadEdited) onPadEdited(slot_);
    if (onAuditionRequested) onAuditionRequested(slot_.midiNote);
}

void DrumPadSourceCard::openSwapMenuOrChooser() {
    if (slot_.sourceType == PadSourceType::DrumSynth) {
        juce::PopupMenu menu;
        const auto& all = getDrumSynthPresets();
        for (int i = 0; i < static_cast<int>(all.size()); ++i) {
            const auto& p = all[static_cast<size_t>(i)];
            const bool tick = (p.name == slot_.drumSynth.presetName);
            menu.addItem(i + 1, juce::String("[") + drumSynthModelBadge(p.params.model) + "] " + p.name, true, tick);
        }
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&loadBtn_),
                           [this](int res) {
                               if (res > 0) {
                                   const auto& allP = getDrumSynthPresets();
                                   if (res - 1 < static_cast<int>(allP.size())) {
                                       slot_.drumSynth = allP[static_cast<size_t>(res - 1)].params;
                                       syncFromPad(trackId_, padIndex_, slot_);
                                       if (onPadEdited) onPadEdited(slot_);
                                       if (onAuditionRequested) onAuditionRequested(slot_.midiNote);
                                   }
                               }
                           });
    } else {
        auto chooser = std::make_shared<juce::FileChooser>(
            "Select Drum Sample", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                             [this, chooser](const juce::FileChooser& fc) {
                                 const auto file = fc.getResult();
                                 if (file.existsAsFile() && onSampleFileDropped) {
                                     onSampleFileDropped(file);
                                 }
                             });
    }
}

juce::String DrumPadSourceCard::midiNoteName(int note) {
    static constexpr const char* kNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int n = std::clamp(note, 0, 127);
    return juce::String(kNames[n % 12]) + juce::String((n / 12) - 2);
}

void DrumPadSourceCard::mouseDoubleClick(const juce::MouseEvent& e) {
    if (e.y < 26) {
        setFolded(!folded_);
        if (onFoldToggled) onFoldToggled(folded_);
        if (onLayoutChanged) onLayoutChanged();
    }
}

bool DrumPadSourceCard::isInterestedInFileDrag(const juce::StringArray& files) {
    for (const auto& f : files) {
        if (isAudioFile(juce::File(f))) return true;
    }
    return false;
}

void DrumPadSourceCard::filesDropped(const juce::StringArray& files, int, int) {
    for (const auto& f : files) {
        juce::File file(f);
        if (isAudioFile(file) && onSampleFileDropped) {
            onSampleFileDropped(file);
            return;
        }
    }
}

bool DrumPadSourceCard::isInterestedInDragSource(const SourceDetails& details) {
    const auto desc = details.description.toString();
    return desc.startsWith("plugin:angeldaw.angel_drums");
}

void DrumPadSourceCard::itemDropped(const SourceDetails& details) {
    if (details.description.toString().startsWith("plugin:angeldaw.angel_drums")) {
        slot_.sourceType = PadSourceType::DrumSynth;
        updateModeVisibility();
        if (onPadEdited) onPadEdited(slot_);
        repaint();
    }
}

void DrumPadSourceCard::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(Palette::panelBg);
    g.fillRoundedRectangle(b, 6.0f);
    g.setColour(slot_.sourceType == PadSourceType::DrumSynth ? Palette::accentAmber.withAlpha(0.55f) : Palette::accentTeal.withAlpha(0.55f));
    g.drawRoundedRectangle(b, 6.0f, 1.0f);

    if (folded_) {
        g.saveState();
        g.addTransform(juce::AffineTransform::rotation(-juce::MathConstants<float>::halfPi, b.getCentreX(), b.getCentreY()));
        g.setColour(Palette::textPrimary);
        g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        g.drawText(slot_.name, -60, static_cast<int>(b.getCentreY()) - 10, 120, 20, juce::Justification::centred, true);
        g.restoreState();
        return;
    }

    auto header = b.removeFromTop(24.0f);
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(header.reduced(1.0f), 4.0f);
}

void DrumPadSourceCard::resized() {
    if (folded_) return;

    auto b = getLocalBounds().reduced(5);
    auto header = b.removeFromTop(20);
    loadBtn_.setBounds(header.removeFromRight(56));
    header.removeFromRight(3);
    sourceToggleBtn_.setBounds(header.removeFromRight(54));
    header.removeFromRight(4);
    headerLabel_.setBounds(header);

    b.removeFromTop(4);

    if (slot_.sourceType == PadSourceType::DrumSynth) {
        auto bar = b.removeFromTop(20);
        modelBadge_.setBounds(bar.removeFromLeft(42));
        bar.removeFromLeft(2);
        prevPresetBtn_.setBounds(bar.removeFromLeft(20));
        mutateBtn_.setBounds(bar.removeFromRight(48));
        bar.removeFromRight(2);
        nextPresetBtn_.setBounds(bar.removeFromRight(20));
        presetNameLabel_.setBounds(bar);

        b.removeFromTop(4);
        auto row1 = b.removeFromTop(b.getHeight() / 2);
        auto row2 = b;
        const int kw = row1.getWidth() / 3;
        for (int i = 0; i < 3; ++i) {
            auto r1 = row1.removeFromLeft(kw).reduced(1);
            synthKnobs_[i].label.setBounds(r1.removeFromTop(12));
            synthKnobs_[i].slider.setBounds(r1);

            auto r2 = row2.removeFromLeft(kw).reduced(1);
            synthKnobs_[i + 3].label.setBounds(r2.removeFromTop(12));
            synthKnobs_[i + 3].slider.setBounds(r2);
        }
    } else {
        auto bar = b.removeFromTop(22);
        reverseBtn_.setBounds(bar.removeFromRight(36));
        bar.removeFromRight(3);
        chokeBox_.setBounds(bar.removeFromRight(76));
        bar.removeFromRight(4);
        sampleFileLabel_.setBounds(bar);

        b.removeFromTop(8);
        const int kw = b.getWidth() / 4;
        for (int i = 0; i < 4; ++i) {
            auto r = b.removeFromLeft(kw).reduced(2);
            sampleKnobs_[i].label.setBounds(r.removeFromTop(13));
            sampleKnobs_[i].slider.setBounds(r);
        }
    }
}

} // namespace angeldaw
