#pragma once

#include "../../model/DrumRackModel.h"

#include <functional>
#include <string>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

/**
 * Always-visible per-pad Sound Source card displayed immediately to the left
 * of the selected Drum Rack pad's FX chain in FxChainPanel.
 * Switches cleanly between Sample and AngelDrums (DrumSynth) modes.
 */
class DrumPadSourceCard : public juce::Component,
                          public juce::FileDragAndDropTarget,
                          public juce::DragAndDropTarget {
public:
    DrumPadSourceCard();

    int getPreferredWidth() const noexcept { return folded_ ? 34 : 288; }
    bool isFolded() const noexcept { return folded_; }
    void setFolded(bool folded);

    void syncFromPad(const std::string& trackId, int padIndex, const DrumSlotModel& slot);

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

    bool isInterestedInDragSource(const SourceDetails& details) override;
    void itemDropped(const SourceDetails& details) override;

    std::function<void(const DrumSlotModel& updatedPad)> onPadEdited;
    std::function<void(int midiNote)> onAuditionRequested;
    std::function<void(const juce::File& sampleFile)> onSampleFileDropped;
    std::function<void(bool folded)> onFoldToggled;
    std::function<void()> onLayoutChanged;

private:
    struct MiniKnob {
        juce::Slider slider;
        juce::Label label;
    };

    void updateModeVisibility();
    void setupKnob(MiniKnob& k, const juce::String& title, double minV, double maxV, double step, juce::Colour accent);
    void openSwapMenuOrChooser();
    void stepSynthPreset(int delta);
    static juce::String midiNoteName(int note);

    std::string trackId_;
    int padIndex_ = 0;
    DrumSlotModel slot_;
    bool folded_ = false;
    bool updating_ = false;

    // Header
    juce::Label headerLabel_;
    juce::TextButton sourceToggleBtn_{ "SYNTH" };
    juce::TextButton loadBtn_{ "Load..." };

    // Synth controls
    juce::Label modelBadge_;
    juce::TextButton prevPresetBtn_{ "<" };
    juce::Label presetNameLabel_;
    juce::TextButton nextPresetBtn_{ ">" };
    juce::TextButton mutateBtn_{ "Mutate" };
    std::array<MiniKnob, 6> synthKnobs_; // Tune, Decay, Punch, Tone, Grit, Gain

    // Sample controls
    juce::Label sampleFileLabel_;
    juce::TextButton reverseBtn_{ "Rev" };
    juce::ComboBox chokeBox_;
    std::array<MiniKnob, 4> sampleKnobs_; // Pitch, Start, Decay, Gain
};

} // namespace angeldaw
