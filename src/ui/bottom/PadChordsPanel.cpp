#include "PadChordsPanel.h"

#include "../theme/AngelDawLookAndFeel.h"

namespace angeldaw {
namespace {
juce::String romanDegree(int degree) {
    static const char* labels[] = {"I", "ii", "iii", "IV", "V", "vi", "vii°"};
    const int d = ((degree % 7) + 7) % 7;
    juce::String result(labels[d]);
    if (degree >= 7) result += " +" + juce::String(degree / 7);
    return result;
}
}

PadChordsPanel::PadChordsPanel() {
    modeCombo_.addItem("Scale Degrees", 1);
    modeCombo_.addItem("Progression", 2);
    progressionCombo_.addItem("Minor Mood", 1);
    progressionCombo_.addItem("R&B Soul", 2);
    progressionCombo_.addItem("Afro Bounce", 3);
    progressionCombo_.addItem("Trap Dark", 4);
    const juce::StringArray shapes{"Triad", "7th", "Sus2", "Sus4", "Add9", "Octave"};
    for (int i = 0; i < shapes.size(); ++i) shapeCombo_.addItem(shapes[i], i + 1);
    const juce::StringArray voicings{"Root", "1st Inv", "2nd Inv", "Drop-2", "+Bass Oct"};
    for (int i = 0; i < voicings.size(); ++i) voicingCombo_.addItem(voicings[i], i + 1);
    addAndMakeVisible(modeCombo_);
    addAndMakeVisible(progressionCombo_);
    addAndMakeVisible(shapeCombo_);
    addAndMakeVisible(voicingCombo_);
    addAndMakeVisible(editToggle_);
    modeCombo_.onChange = [this] { config_.padBankMode = static_cast<PadBankMode>(modeCombo_.getSelectedId() - 1); commitConfiguration("Set Pad Mode"); };
    progressionCombo_.onChange = [this] { config_.progressionPresetIndex = progressionCombo_.getSelectedId() - 1; commitConfiguration("Set Progression"); };
    shapeCombo_.onChange = [this] { config_.chordShape = static_cast<ChordShape>(shapeCombo_.getSelectedId() - 1); commitConfiguration("Set Pad Chord Shape"); };
    voicingCombo_.onChange = [this] { config_.chordVoicing = static_cast<ChordVoicing>(voicingCombo_.getSelectedId() - 1); commitConfiguration("Set Pad Chord Voicing"); };
    startTimerHz(12);
}

void PadChordsPanel::setConfiguration(const TrackMidiPerformanceConfig& config) {
    config_ = config;
    modeCombo_.setSelectedId(static_cast<int>(config_.padBankMode) + 1, juce::dontSendNotification);
    progressionCombo_.setSelectedId(config_.progressionPresetIndex + 1, juce::dontSendNotification);
    shapeCombo_.setSelectedId(static_cast<int>(config_.chordShape) + 1, juce::dontSendNotification);
    voicingCombo_.setSelectedId(static_cast<int>(config_.chordVoicing) + 1, juce::dontSendNotification);
    progressionCombo_.setEnabled(config_.padBankMode == PadBankMode::Progression);
    repaint();
}

void PadChordsPanel::commitConfiguration(const char*) {
    progressionCombo_.setEnabled(config_.padBankMode == PadBankMode::Progression);
    if (onConfigurationChanged) onConfigurationChanged(config_);
    repaint();
}

void PadChordsPanel::paint(juce::Graphics& g) {
    g.fillAll(Palette::panelBg);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(0.5f), 5.0f, 1.0f);
    static constexpr int progressions[4][16] = {
        {0,5,2,6,3,6,5,0,0,5,2,6,3,6,5,0},
        {0,5,3,4,1,4,5,3,0,5,3,4,1,4,5,3},
        {0,3,5,4,0,3,5,4,6,4,5,3,0,3,5,4},
        {0,5,6,2,0,5,3,6,0,5,6,2,3,6,5,0}
    };
    const int cellW = std::max(1, gridBounds_.getWidth() / 4);
    const int cellH = std::max(1, gridBounds_.getHeight() / 4);
    for (int i = 0; i < 16; ++i) {
        auto bounds = juce::Rectangle<int>(gridBounds_.getX() + (i % 4) * cellW + 3,
            gridBounds_.getY() + (i / 4) * cellH + 3, cellW - 6, cellH - 6);
        const bool active = i == activePad_;
        g.setColour(active ? Palette::accentAmber : juce::Colour(0xff282D35));
        g.fillRoundedRectangle(bounds.toFloat(), 5.0f);
        g.setColour(Palette::border);
        g.drawRoundedRectangle(bounds.toFloat().reduced(0.5f), 5.0f, 1.0f);
        int degree = config_.padBankMode == PadBankMode::Progression
            ? progressions[std::clamp(config_.progressionPresetIndex, 0, 3)][i] : i;
        if (config_.pads[static_cast<size_t>(i)].degreeOffset)
            degree = *config_.pads[static_cast<size_t>(i)].degreeOffset;
        g.setColour(active ? juce::Colour(0xff191C20) : Palette::textMuted);
        g.setFont(juce::FontOptions(9.0f, juce::Font::bold));
        g.drawText("PAD " + juce::String(i + 1), bounds.removeFromTop(15), juce::Justification::centred);
        g.setColour(active ? juce::Colour(0xff191C20) : Palette::textPrimary);
        g.setFont(juce::FontOptions(15.0f, juce::Font::bold));
        g.drawText(romanDegree(degree), bounds, juce::Justification::centred);
    }
}

void PadChordsPanel::resized() {
    auto top = getLocalBounds().reduced(7).removeFromTop(25);
    modeCombo_.setBounds(top.removeFromLeft(116)); top.removeFromLeft(4);
    progressionCombo_.setBounds(top.removeFromLeft(100)); top.removeFromLeft(4);
    shapeCombo_.setBounds(top.removeFromLeft(72)); top.removeFromLeft(4);
    voicingCombo_.setBounds(top.removeFromLeft(84));
    editToggle_.setBounds(top.removeFromLeft(76));
    gridBounds_ = getLocalBounds().reduced(5).withTrimmedTop(31);
}

void PadChordsPanel::mouseDown(const juce::MouseEvent& event) {
    if (!gridBounds_.contains(event.getPosition())) return;
    const int cellW = std::max(1, gridBounds_.getWidth() / 4);
    const int cellH = std::max(1, gridBounds_.getHeight() / 4);
    const int col = std::clamp((event.x - gridBounds_.getX()) / cellW, 0, 3);
    const int row = std::clamp((event.y - gridBounds_.getY()) / cellH, 0, 3);
    const int pad = row * 4 + col;
    if (event.mods.isRightButtonDown() && editToggle_.getToggleState()) {
        juce::PopupMenu menu;
        menu.addSectionHeader("Scale Degree");
        for (int degree = 0; degree < 16; ++degree)
            menu.addItem(degree + 1, "Degree " + juce::String(degree + 1) + " (" + romanDegree(degree) + ")");
        menu.addSeparator();
        menu.addItem(100, "Reset Pad");
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this), [this, pad](int result) {
            auto& slot = config_.pads[static_cast<size_t>(pad)];
            if (result == 100) slot = {};
            else if (result >= 1 && result <= 16) slot.degreeOffset = result - 1;
            if (result != 0) commitConfiguration("Edit Pad");
        });
        return;
    }
    if (event.mods.isRightButtonDown()) return;
    pressedPad_ = pad;
    activePad_ = pad;
    repaint();
    if (onPadTriggered) onPadTriggered(pad);
}

void PadChordsPanel::mouseUp(const juce::MouseEvent&) {
    if (pressedPad_ >= 0 && onPadReleased)
        onPadReleased(pressedPad_);
    pressedPad_ = -1;
}

void PadChordsPanel::timerCallback() {
    if (activePad_ >= 0) { activePad_ = -1; repaint(); }
}

} // namespace angeldaw
