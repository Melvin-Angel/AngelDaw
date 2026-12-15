#include "InstrumentDeviceView.h"

#include "../../audio/dsp/FallbackSynth.h"
#include "../../audio/native/drums/DrumSynthPresets.h"
#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>

namespace angeldaw {

DrumRackDeviceView::DrumRackDeviceView(const std::string& trackId, const DrumRackModel& model)
    : trackId_(trackId), model_(model), collapsed_(model.collapsed) {
    collapseBtn_.setButtonText(collapsed_ ? juce::String::fromUTF8("\xe2\x96\xb8") : juce::String::fromUTF8("\xe2\x96\xbe"));
    collapseBtn_.setTooltip("Fold / Unfold Drum Rack");
    collapseBtn_.onClick = [this]() {
        collapsed_ = !collapsed_;
        collapseBtn_.setButtonText(collapsed_ ? juce::String::fromUTF8("\xe2\x96\xb8") : juce::String::fromUTF8("\xe2\x96\xbe"));
        kitBtn_.setTooltip("Load Synthesized Drum Rack Kit (8 Kits)");
    kitBtn_.setColour(juce::TextButton::buttonColourId, Palette::accentAmber.withAlpha(0.24f));
    kitBtn_.setColour(juce::TextButton::textColourOffId, Palette::accentAmber);
    kitBtn_.onClick = [this]() {
        juce::PopupMenu menu;
        const auto& kits = getDrumRackKitPresets();
        for (int i = 0; i < static_cast<int>(kits.size()); ++i) {
            menu.addItem(i + 1, kits[static_cast<size_t>(i)].name + " (" + kits[static_cast<size_t>(i)].style + ")");
        }
        juce::Component::SafePointer<DrumRackDeviceView> safeThis(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&kitBtn_), [safeThis](int res) {
            if (safeThis && res > 0 && safeThis->onLoadKitRequested) {
                safeThis->onLoadKitRequested(res - 1);
            }
        });
    };
    addAndMakeVisible(kitBtn_);

    seqBtn_.setButtonText(collapsed_ ? juce::String::fromUTF8("\xe2\x86\x97") : "Seq");
        setTooltip(collapsed_ ? "Drum Rack" : "");
        if (onCollapseToggled) onCollapseToggled(collapsed_);
        resized();
        if (onLayoutChanged) onLayoutChanged();
    };
    addAndMakeVisible(collapseBtn_);

    if (collapsed_) setTooltip("Drum Rack");

    titleLabel_.setText("[INST] Drum Rack", juce::dontSendNotification);
    titleLabel_.setFont(juce::FontOptions(11.5f, juce::Font::bold));
    titleLabel_.setColour(juce::Label::textColourId, Palette::accentTeal);
    titleLabel_.setInterceptsMouseClicks(false, false);
    addAndMakeVisible(titleLabel_);

    kitBtn_.setTooltip("Load Synthesized Drum Rack Kit (8 Kits)");
    kitBtn_.setColour(juce::TextButton::buttonColourId, Palette::accentAmber.withAlpha(0.24f));
    kitBtn_.setColour(juce::TextButton::textColourOffId, Palette::accentAmber);
    kitBtn_.onClick = [this]() {
        juce::PopupMenu menu;
        const auto& kits = getDrumRackKitPresets();
        for (int i = 0; i < static_cast<int>(kits.size()); ++i) {
            menu.addItem(i + 1, kits[static_cast<size_t>(i)].name + " (" + kits[static_cast<size_t>(i)].style + ")");
        }
        juce::Component::SafePointer<DrumRackDeviceView> safeThis(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&kitBtn_), [safeThis](int res) {
            if (safeThis && res > 0 && safeThis->onLoadKitRequested) {
                safeThis->onLoadKitRequested(res - 1);
            }
        });
    };
    addAndMakeVisible(kitBtn_);

    seqBtn_.setButtonText(collapsed_ ? juce::String::fromUTF8("\xe2\x86\x97") : "Seq");
    seqBtn_.setTooltip("Open Step Sequencer (Shift+D)");
    seqBtn_.setColour(juce::TextButton::buttonColourId, Palette::accentTeal.withAlpha(0.28f));
    seqBtn_.onClick = [this]() {
        if (onOpenSequencerRequested) onOpenSequencerRequested();
    };
    addAndMakeVisible(seqBtn_);

    autoMapBtn_.setClickingTogglesState(true);
    autoMapBtn_.setToggleState(model_.autoMapControllerPads, juce::dontSendNotification);
    autoMapBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::accentAmber.withAlpha(0.75f));
    autoMapBtn_.setTooltip("Auto-map incoming MIDI controller pads across Drum Rack rows");
    autoMapBtn_.onClick = [this]() {
        model_.autoMapControllerPads = autoMapBtn_.getToggleState();
        if (onAutoMapToggled) onAutoMapToggled(model_.autoMapControllerPads);
        repaint();
    };
    addAndMakeVisible(autoMapBtn_);

    removeBtn_.setTooltip("Remove Drum Rack (Revert to Stock Synth)");
    removeBtn_.onClick = [this]() {
        if (onRemoveDrumRackRequested) onRemoveDrumRackRequested();
    };
    addAndMakeVisible(removeBtn_);
}

void DrumRackDeviceView::syncModel(const std::string& trackId, const DrumRackModel& model) {
    trackId_ = trackId;
    model_ = model;
    autoMapBtn_.setToggleState(model_.autoMapControllerPads, juce::dontSendNotification);
    repaint();
}

juce::String DrumRackDeviceView::midiNoteName(int note) {
    static const char* kNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    const int n = std::clamp(note, 0, 127);
    const int oct = (n / 12) - 2;
    return juce::String(kNames[n % 12]) + juce::String(oct);
}

juce::Rectangle<int> DrumRackDeviceView::getPadBounds(int padIndex) const {
    auto area = getLocalBounds().reduced(6);
    area.removeFromTop(24);
    area.removeFromBottom(18);
    // 4x4 MPC/MPK layout: pad 0..3 on bottom row, pad 12..15 on top row
    const int col = padIndex % 4;
    const int rowFromBottom = padIndex / 4;
    const int rowFromTop = 3 - rowFromBottom;
    const int cellW = std::max(1, area.getWidth() / 4);
    const int cellH = std::max(1, area.getHeight() / 4);
    return {
        area.getX() + col * cellW + 1,
        area.getY() + rowFromTop * cellH + 1,
        std::max(1, cellW - 2),
        std::max(1, cellH - 2)
    };
}

int DrumRackDeviceView::hitTestPadIndex(juce::Point<int> p) const {
    if (collapsed_) return -1;
    for (int i = 0; i < 16; ++i) {
        if (getPadBounds(i).contains(p)) return i;
    }
    return -1;
}

void DrumRackDeviceView::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(Palette::cardBg);
    g.fillRoundedRectangle(b, 4.0f);
    g.setColour(Palette::accentTeal.withAlpha(0.65f));
    g.drawRoundedRectangle(b, 4.0f, 1.2f);

    auto hdr = b.removeFromTop(collapsed_ ? 46.0f : 24.0f);
    g.setColour(Palette::panelBg);
    g.fillRoundedRectangle(hdr, 3.0f);

    if (collapsed_) {
        g.setColour(Palette::accentTeal);
        g.fillEllipse(static_cast<float>(getWidth() - 10) * 0.5f, 8.0f, 10.0f, 10.0f);

        const int textTop = 50;
        const int textBottom = getHeight() - 28;
        const int availLen = textBottom - textTop;
        if (availLen > 12) {
            g.saveState();
            const float cx = static_cast<float>(getWidth()) * 0.5f;
            const float cy = static_cast<float>(textTop + textBottom) * 0.5f;
            g.addTransform(juce::AffineTransform::rotation(-juce::MathConstants<float>::halfPi, cx, cy));
            g.setColour(Palette::accentTeal);
            g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
            const juce::Rectangle<float> rotRect(cx - static_cast<float>(availLen) * 0.5f, cy - 10.0f,
                                                 static_cast<float>(availLen), 20.0f);
            g.drawText("Drum Rack", rotRect, juce::Justification::centred, true);
            g.restoreState();
        }
        return;
    }

    int assignedCount = 0;
    for (int i = 0; i < 16; ++i) {
        const int note = model_.baseMidiNote + i;
        const int rowIdx = model_.findSlotIndexForNote(note);
        const auto padRect = getPadBounds(i).toFloat();
        if (rowIdx >= 0) {
            ++assignedCount;
            const auto& slot = model_.slots[static_cast<size_t>(rowIdx)];
            auto col = juce::Colour::fromString("ff" + juce::String(slot.colorHex).trimCharactersAtStart("#"));
            if (col.isTransparent()) col = Palette::accentAmber;
            const bool isSel = (selectedPadNote_ == note) || (dragHoverPadIdx_ == i);
            g.setColour(col.withAlpha(isSel ? 0.55f : 0.32f));
            g.fillRoundedRectangle(padRect, 3.0f);
            g.setColour(dragHoverPadIdx_ == i ? Palette::accentAmber : (isSel ? Palette::textPrimary : col.withAlpha(0.85f)));
            g.drawRoundedRectangle(padRect, 3.0f, isSel ? 1.5f : 1.0f);

            g.setColour(Palette::textPrimary);
            g.setFont(juce::FontOptions(8.5f, juce::Font::bold));
            g.drawText(slot.name, padRect.reduced(2.0f, 1.0f), juce::Justification::topLeft, true);

            g.setColour(Palette::textMuted);
            g.setFont(juce::FontOptions(7.5f));
            g.drawText(midiNoteName(note), padRect.reduced(2.0f, 1.0f), juce::Justification::bottomRight, false);

            const bool isSample = (slot.sourceType == PadSourceType::Sample && !slot.sampleFilePath.empty());
            g.setColour(isSample ? Palette::accentTeal : Palette::accentAmber);
            g.setFont(juce::FontOptions(7.0f, juce::Font::bold));
            g.drawText(isSample ? "SMP" : "SYN", padRect.reduced(2.0f, 1.0f), juce::Justification::bottomLeft, false);
        } else {
            const bool isHover = (dragHoverPadIdx_ == i);
            g.setColour(isHover ? Palette::accentAmber.withAlpha(0.25f) : Palette::recessedBg.withAlpha(0.8f));
            g.fillRoundedRectangle(padRect, 3.0f);
            g.setColour(isHover ? Palette::accentAmber : Palette::border.withAlpha(0.55f));
            g.drawRoundedRectangle(padRect, 3.0f, isHover ? 1.5f : 1.0f);

            g.setColour(Palette::textMuted.withAlpha(0.55f));
            g.setFont(juce::FontOptions(7.5f));
            g.drawText(midiNoteName(note), padRect.reduced(2.0f, 1.0f), juce::Justification::bottomRight, false);
        }
    }

    auto footer = getLocalBounds().reduced(6).removeFromBottom(14);
    g.setColour(Palette::textMuted);
    g.setFont(juce::FontOptions(9.0f));
    g.drawText(juce::String(assignedCount) + "/16 Pads Assigned", footer, juce::Justification::centredLeft);
}

void DrumRackDeviceView::resized() {
    if (collapsed_) {
        titleLabel_.setVisible(false);
        kitBtn_.setVisible(false);
        removeBtn_.setVisible(false);
        autoMapBtn_.setVisible(false);
        collapseBtn_.setBounds((getWidth() - 22) / 2, 24, 22, 18);
        seqBtn_.setBounds((getWidth() - 24) / 2, getHeight() - 24, 24, 20);
        return;
    }

    titleLabel_.setVisible(true);
    kitBtn_.setVisible(true);
    removeBtn_.setVisible(true);
    auto area = getLocalBounds().reduced(4);
    auto hdr = area.removeFromTop(22);
    collapseBtn_.setBounds(hdr.removeFromLeft(18));
    removeBtn_.setBounds(hdr.removeFromRight(20));
    hdr.removeFromRight(2);
    seqBtn_.setBounds(hdr.removeFromRight(32));
    hdr.removeFromRight(2);
    kitBtn_.setBounds(hdr.removeFromRight(32));
    hdr.removeFromRight(4);
    titleLabel_.setBounds(hdr);

    autoMapBtn_.setVisible(true);
    auto footer = area.removeFromBottom(16);
    autoMapBtn_.setBounds(footer.removeFromRight(66));
}

void DrumRackDeviceView::mouseDown(const juce::MouseEvent& e) {
    if (e.mods.isPopupMenu()) {
        juce::PopupMenu menu;
        menu.addItem(1, collapsed_ ? "Unfold Device" : "Fold Device");
        menu.addItem(2, "Fold All Devices");
        menu.addItem(3, "Unfold All Devices");
        menu.addSeparator();
        menu.addItem(4, "Open Step Sequencer");
        juce::Component::SafePointer<DrumRackDeviceView> safeThis(this);
        const juce::Rectangle<int> anchor(e.getScreenX(), e.getScreenY(), 1, 1);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(anchor), [safeThis](int res) {
            if (!safeThis) return;
            if (res == 1) safeThis->collapseBtn_.triggerClick();
            else if (res == 2 && safeThis->onFoldAllRequested) safeThis->onFoldAllRequested();
            else if (res == 3 && safeThis->onUnfoldAllRequested) safeThis->onUnfoldAllRequested();
            else if (res == 4 && safeThis->onOpenSequencerRequested) safeThis->onOpenSequencerRequested();
        });
        return;
    }
    const int padIdx = hitTestPadIndex(e.getPosition());
    if (padIdx < 0) return;
    const int note = model_.baseMidiNote + padIdx;
    selectedPadNote_ = note;
    const int rowIdx = model_.findSlotIndexForNote(note);
    if (rowIdx >= 0) {
        if (onPadTriggered) onPadTriggered(note);
        if (onSelectRowFxRequested) onSelectRowFxRequested(rowIdx);
    }
    repaint();
}

void DrumRackDeviceView::mouseDoubleClick(const juce::MouseEvent& e) {
    if ((collapsed_ || e.y <= 26) && e.mods.isLeftButtonDown()) {
        collapseBtn_.triggerClick();
        return;
    }
    if (hitTestPadIndex(e.getPosition()) >= 0 && onOpenSequencerRequested) {
        onOpenSequencerRequested();
    }
}

bool DrumRackDeviceView::isInterestedInFileDrag(const juce::StringArray& files) {
    for (const auto& f : files) {
        const auto ext = juce::File(f).getFileExtension().toLowerCase();
        if (ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac" || ext == ".ogg" || ext == ".mp3") {
            return true;
        }
    }
    return false;
}

void DrumRackDeviceView::filesDropped(const juce::StringArray& files, int x, int y) {
    dragHoverPadIdx_ = -1;
    repaint();
    if (files.isEmpty()) return;
    const int padIdx = hitTestPadIndex({ x, y });
    if (padIdx < 0) return;
    const int note = model_.baseMidiNote + padIdx;
    if (onSampleDroppedOnPad) {
        onSampleDroppedOnPad(note, juce::File(files[0]));
    }
}

bool DrumRackDeviceView::isInterestedInDragSource(const SourceDetails& details) {
    const auto desc = details.description.toString();
    if (!desc.startsWith("file:")) return false;
    const auto path = desc.fromFirstOccurrenceOf("file:", false, false);
    return isInterestedInFileDrag(juce::StringArray(path));
}

void DrumRackDeviceView::itemDragMove(const SourceDetails& details) {
    const int newHover = hitTestPadIndex(details.localPosition);
    if (newHover != dragHoverPadIdx_) {
        dragHoverPadIdx_ = newHover;
        repaint();
    }
}

void DrumRackDeviceView::itemDragExit(const SourceDetails&) {
    if (dragHoverPadIdx_ != -1) {
        dragHoverPadIdx_ = -1;
        repaint();
    }
}

void DrumRackDeviceView::itemDropped(const SourceDetails& details) {
    const int padIdx = hitTestPadIndex(details.localPosition);
    dragHoverPadIdx_ = -1;
    repaint();
    if (padIdx < 0) return;
    const auto desc = details.description.toString();
    if (!desc.startsWith("file:")) return;
    const juce::File file(desc.fromFirstOccurrenceOf("file:", false, false));
    if (file.existsAsFile() && onSampleDroppedOnPad) {
        onSampleDroppedOnPad(model_.baseMidiNote + padIdx, file);
    }
}

// ==============================================================================
// FallbackSynthDeviceView
// ==============================================================================

FallbackSynthDeviceView::FallbackSynthDeviceView(const std::string& trackId, const std::string& trackName, bool collapsed)
    : trackId_(trackId), trackName_(trackName), collapsed_(collapsed) {
    syncTrack(trackId, trackName);

    collapseBtn_.setButtonText(collapsed_ ? juce::String::fromUTF8("\xe2\x96\xb8") : juce::String::fromUTF8("\xe2\x96\xbe"));
    collapseBtn_.setTooltip("Fold / Unfold Stock Instrument");
    collapseBtn_.onClick = [this]() {
        collapsed_ = !collapsed_;
        collapseBtn_.setButtonText(collapsed_ ? juce::String::fromUTF8("\xe2\x96\xb8") : juce::String::fromUTF8("\xe2\x96\xbe"));
        setTooltip(collapsed_ ? ("Stock Synth (" + voiceLabel_ + ")") : "");
        if (onCollapseToggled) onCollapseToggled(collapsed_);
        resized();
        if (onLayoutChanged) onLayoutChanged();
    };
    addAndMakeVisible(collapseBtn_);
    if (collapsed_) setTooltip("Stock Synth (" + voiceLabel_ + ")");

    titleLabel_.setText("[INST] Stock Synth", juce::dontSendNotification);
    titleLabel_.setFont(juce::FontOptions(11.5f, juce::Font::bold));
    titleLabel_.setColour(juce::Label::textColourId, Palette::accentTeal);
    titleLabel_.setInterceptsMouseClicks(false, false);
    addAndMakeVisible(titleLabel_);

    drumRackBtn_.setTooltip("Replace with Drum Rack Instrument");
    drumRackBtn_.onClick = [this]() {
        if (onLoadDrumRackRequested) onLoadDrumRackRequested();
    };
    addAndMakeVisible(drumRackBtn_);
}

void FallbackSynthDeviceView::syncTrack(const std::string& trackId, const std::string& trackName) {
    trackId_ = trackId;
    trackName_ = trackName;
    switch (FallbackSynth::inferVoiceType(trackName_)) {
        case FallbackVoiceType::Bass808:  voiceLabel_ = "808 Bass (Glide)"; break;
        case FallbackVoiceType::Snare:    voiceLabel_ = "Snare Synth"; break;
        case FallbackVoiceType::HiHat:    voiceLabel_ = "Hi-Hat Synth"; break;
        case FallbackVoiceType::PolyKeys:
        default:                          voiceLabel_ = "PolyKeys Synth"; break;
    }
    repaint();
}

void FallbackSynthDeviceView::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(Palette::cardBg);
    g.fillRoundedRectangle(b, 4.0f);
    g.setColour(Palette::accentTeal.withAlpha(0.55f));
    g.drawRoundedRectangle(b, 4.0f, 1.2f);

    auto hdr = b.removeFromTop(collapsed_ ? 46.0f : 24.0f);
    g.setColour(Palette::panelBg);
    g.fillRoundedRectangle(hdr, 3.0f);

    if (collapsed_) {
        g.setColour(Palette::accentTeal);
        g.fillEllipse(static_cast<float>(getWidth() - 10) * 0.5f, 8.0f, 10.0f, 10.0f);

        const int textTop = 50;
        const int textBottom = getHeight() - 10;
        const int availLen = textBottom - textTop;
        if (availLen > 12) {
            g.saveState();
            const float cx = static_cast<float>(getWidth()) * 0.5f;
            const float cy = static_cast<float>(textTop + textBottom) * 0.5f;
            g.addTransform(juce::AffineTransform::rotation(-juce::MathConstants<float>::halfPi, cx, cy));
            g.setColour(Palette::accentTeal);
            g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
            const juce::Rectangle<float> rotRect(cx - static_cast<float>(availLen) * 0.5f, cy - 10.0f,
                                                 static_cast<float>(availLen), 20.0f);
            g.drawText(voiceLabel_, rotRect, juce::Justification::centred, true);
            g.restoreState();
        }
        return;
    }

    auto body = getLocalBounds().reduced(8).withTrimmedTop(28).withTrimmedBottom(28);
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(body.toFloat(), 3.0f);

    g.setColour(Palette::textPrimary);
    g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
    g.drawText(voiceLabel_, body.reduced(6, 4).removeFromTop(18), juce::Justification::centredLeft);

    g.setColour(Palette::textMuted);
    g.setFont(juce::FontOptions(9.5f));
    g.drawFittedText("Drop any VST3/CLAP instrument or Drum Rack onto track to replace.",
                     body.reduced(6, 2).withTrimmedTop(20), juce::Justification::topLeft, 3);
}

void FallbackSynthDeviceView::resized() {
    if (collapsed_) {
        titleLabel_.setVisible(false);
        drumRackBtn_.setVisible(false);
        collapseBtn_.setBounds((getWidth() - 22) / 2, 24, 22, 18);
        return;
    }
    titleLabel_.setVisible(true);
    auto area = getLocalBounds().reduced(4);
    auto hdr = area.removeFromTop(22);
    collapseBtn_.setBounds(hdr.removeFromLeft(18));
    hdr.removeFromLeft(2);
    titleLabel_.setBounds(hdr);

    drumRackBtn_.setVisible(true);
    drumRackBtn_.setBounds(area.removeFromBottom(22).reduced(4, 0));
}

void FallbackSynthDeviceView::mouseDown(const juce::MouseEvent& e) {
    if (e.mods.isPopupMenu()) {
        juce::PopupMenu menu;
        menu.addItem(1, collapsed_ ? "Unfold Device" : "Fold Device");
        menu.addItem(2, "Fold All Devices");
        menu.addItem(3, "Unfold All Devices");
        juce::Component::SafePointer<FallbackSynthDeviceView> safeThis(this);
        const juce::Rectangle<int> anchor(e.getScreenX(), e.getScreenY(), 1, 1);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(anchor), [safeThis](int res) {
            if (!safeThis) return;
            if (res == 1) safeThis->collapseBtn_.triggerClick();
            else if (res == 2 && safeThis->onFoldAllRequested) safeThis->onFoldAllRequested();
            else if (res == 3 && safeThis->onUnfoldAllRequested) safeThis->onUnfoldAllRequested();
        });
    }
}

void FallbackSynthDeviceView::mouseDoubleClick(const juce::MouseEvent& e) {
    if ((collapsed_ || e.y <= 26) && e.mods.isLeftButtonDown()) {
        collapseBtn_.triggerClick();
    }
}

bool FallbackSynthDeviceView::isInterestedInFileDrag(const juce::StringArray& files) {
    for (const auto& f : files) {
        const auto ext = juce::File(f).getFileExtension().toLowerCase();
        if (ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac" || ext == ".ogg" || ext == ".mp3") {
            return true;
        }
    }
    return false;
}

void FallbackSynthDeviceView::filesDropped(const juce::StringArray& files, int, int) {
    if (files.isEmpty()) return;
    if (onSampleDropped) onSampleDropped(juce::File(files[0]));
}

bool FallbackSynthDeviceView::isInterestedInDragSource(const SourceDetails& details) {
    const auto desc = details.description.toString();
    if (!desc.startsWith("file:")) return false;
    return isInterestedInFileDrag(juce::StringArray(desc.fromFirstOccurrenceOf("file:", false, false)));
}

void FallbackSynthDeviceView::itemDropped(const SourceDetails& details) {
    const auto desc = details.description.toString();
    if (!desc.startsWith("file:")) return;
    const juce::File f(desc.fromFirstOccurrenceOf("file:", false, false));
    if (f.existsAsFile() && onSampleDropped) onSampleDropped(f);
}

} // namespace angeldaw
