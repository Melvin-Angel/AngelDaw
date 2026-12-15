#pragma once

#include "../../audio/AudioEngine.h"
#include "../../model/DrumRackModel.h"
#include "../../model/ProjectModel.h"

#include <functional>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

class DrumSequencerPanel : public juce::Component,
                           public juce::FileDragAndDropTarget,
                           public juce::DragAndDropTarget,
                           private juce::Timer {
public:
    DrumSequencerPanel(ProjectModel& project, AudioEngine& audioEngine);
    ~DrumSequencerPanel() override;

    void setTargetTrack(const std::string& trackId);
    const std::string& getTargetTrackId() const noexcept { return trackId_; }
    void setActiveFxRowIndex(int rowIndex);
    void setRowExpanded(int rowIndex, bool expanded) {
        if (expanded) expandedRows_.insert(rowIndex);
        else expandedRows_.erase(rowIndex);
        rebuildLayout();
        repaint();
    }

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;
    bool isInterestedInDragSource(const SourceDetails& details) override;
    void itemDropped(const SourceDetails& details) override;

    std::function<void()> onPopOutRequested;
    std::function<void()> onPatternMutated;
    std::function<void(const std::string& actionName)> onBeforeEdit;
    std::function<void(const std::string& actionName)> onAfterEdit;
    std::function<void(const std::string& trackId, int rowIndex)> onSelectRowFxRequested;
    std::function<void(const std::string& trackId)> onSelectRackFxRequested;

private:
    struct RowLayout {
        int rowIndex = 0;
        int yTop = 0;
        int rowHeight = 32;
        int pianoRollTop = 0;
        int pianoRollHeight = 0; // > 0 when expanded
    };

    void timerCallback() override;
    TrackModel* getTrack();
    const TrackModel* getTrack() const;
    MidiClip* getOrCreatePatternClip(bool createIfMissing);
    const MidiClip* getPatternClip() const;

    void rebuildLayout();
    double getStepBeats() const noexcept;
    int getTotalSteps() const noexcept;
    int getRowIndexAtY(int y, bool* outInPianoRoll = nullptr) const;
    int getStepIndexAtX(int x) const;
    float yToSemitoneOffset(int y, const RowLayout& rl) const;
    int semitoneOffsetToY(float semi, const RowLayout& rl) const;

    void showRowContextMenu(int rowIndex, int stepIndex, juce::Point<int> screenPos);
    void loadSampleForRowPrompt(int rowIndex);
    void renameRowPrompt(int rowIndex);
    void addDrumRow();

    ProjectModel& project_;
    AudioEngine& audioEngine_;
    std::string trackId_;
    int activeFxRowIndex_ = -1; // -1 = Rack FX, >=0 = Row FX

    static constexpr int kToolbarHeight = 34;
    static constexpr int kRowControlsWidth = 268;
    static constexpr int kRollComboWidth = 60;
    static constexpr int kLeftMargin = kRowControlsWidth + kRollComboWidth;
    static constexpr int kRowHeight = 32;
    static constexpr int kExpandedRollHeight = 168;

    double gridStepBeats_ = 0.25; // 1/16th default
    std::unordered_set<int> expandedRows_;
    std::vector<RowLayout> layouts_;
    int scrollY_ = 0;

    enum class DragMode { None, PaintSteps, EraseSteps, PianoRollDraw, PianoRollMove, RowGain, RowPan };
    DragMode dragMode_ = DragMode::None;
    int dragRow_ = -1;
    int lastDragStep_ = -1;
    int dragStartY_ = 0;
    float dragStartVal_ = 0.0f;
    std::string dragNoteId_;
    bool undoCaptured_ = false;
    int lastPlayheadStep_ = -1;

    // Toolbar controls
    juce::Label titleLabel_;
    juce::TextButton playBtn_{juce::String::fromUTF8("\xe2\x96\xb6")};
    juce::TextButton stopBtn_{juce::String::fromUTF8("\xe2\x96\xa0")};
    juce::Slider swingSlider_;
    juce::Label swingLabel_;
    juce::Slider velSlider_;
    juce::Label velLabel_;
    juce::TextButton len1Btn_{"1 Bar"};
    juce::TextButton len2Btn_{"2 Bars"};
    juce::TextButton len4Btn_{"4 Bars"};
    juce::ComboBox gridCombo_;
    juce::TextButton addRowBtn_{"+ Row"};
    juce::TextButton rackFxBtn_{"Rack FX"};
    juce::TextButton popOutBtn_{juce::String::fromUTF8("\xe2\x86\x97")};

    std::unique_ptr<juce::FileChooser> fileChooser_;
};

} // namespace angeldaw
