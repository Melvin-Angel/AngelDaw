#pragma once

#include "../../app/CommandManager.h"
#include "../../audio/AudioEngine.h"
#include "../../model/PianoRollTransforms.h"
#include "../../model/ProjectModel.h"
#include "PadChordsPanel.h"
#include "../theme/AngelIcons.h"

#include <functional>
#include <unordered_set>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

enum class PianoScaleViewMode {
    AllKeys = 0,
    HighlightScale,
    ScaleOnlyKeys
};

enum class PianoRollTool {
    Draw = 0,
    Paint,
    Slice,
    Delete,
    Select,
    Mute,
    Scrub
};

enum class ControlLaneProperty {
    Velocity = 0,
    Pan,
    FinePitch,
    ModWheel_CC1,
    Expression_CC11,
    Sustain_CC64,
    PitchBend
};

class PianoRollPanel : public juce::Component,
                       private juce::ScrollBar::Listener,
                       private juce::Timer {
public:
    explicit PianoRollPanel(ProjectModel& project, AudioEngine* audioEngine = nullptr);
    ~PianoRollPanel() override;

    void setTargetClip(const std::string& clipId);
    void setSelectedTrack(const std::string& trackId);
    void setScaleViewMode(PianoScaleViewMode mode);
    PianoScaleViewMode getScaleViewMode() const noexcept { return scaleMode_; }
    void setTool(PianoRollTool tool);
    PianoRollTool getTool() const noexcept { return activeTool_; }
    void setCommandManager(const AngelDawCommandManager* cm) noexcept { commandManager_ = cm; }

    // Adaptive grid calculation exposed for unit testing
    static double computeAutoGridBeats(double pixelsPerBeat) noexcept;
    double getEffectiveGridBeats() const noexcept;

    // Public note edit actions (for focus-aware shortcuts & quick-actions sidebar)
    void copySelectedNotes();
    void pasteNotes();
    void duplicateSelectedNotes();
    void chopSelectedNotesToGrid();
    void selectAllNotes();

    void paint(juce::Graphics& g) override;
    void resized() override;

    // FL Studio-style interactions + Zoom/Scroll
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;
    bool keyPressed(const juce::KeyPress& key) override;

    std::function<void()> onPopOutRequested;
    std::function<void()> onClipMutated;
    std::function<void(const std::string& actionName)> onBeforeClipEdit;
    std::function<void(const std::string& actionName)> onAfterClipEdit;
    std::function<void(const std::string& clipId, const std::string& trackId)> onSwitchToClipRequested;

private:
    struct DragNoteOrigin {
        std::string id;
        double startBeat = 0.0;
        int pitch = 60;
        double lengthBeats = 1.0;
    };

    void scrollBarMoved(juce::ScrollBar* bar, double newRangeStart) override;
    void timerCallback() override;
    void updateScrollBars();
    void rebuildVisiblePitches();
    void updateToolButtonStates();
    void applyTransform(const std::string& label, const std::function<void(MidiClip&)>& fn);
    void propagateAllSourceSync(const MidiClip& sourceClip);
    bool isMidiCcLane() const noexcept;
    int getActiveCcController() const noexcept;
    void showToolsMenu();
    void showGridContextMenu(juce::Point<int> screenPos, double beat, int pitch,
                             const std::string& clickedNoteId = {},
                             juce::Rectangle<int> noteScreenBounds = {});
    void showNotePropertiesCallout(const std::string& noteId, juce::Rectangle<int> screenAnchor);
    std::vector<int> resolveChordPitches(int rootPitch, ChordStampType type) const;
    void toggleSlideOnSelectedNotes();
    TrackModel* getPerformanceTrack() noexcept;
    void syncPerformanceControls();
    void commitPerformanceConfig(const char* label);
    void applyPerformanceConfig(const TrackMidiPerformanceConfig& config, const char* label);
    void triggerPad(int padIndex);
    void releasePad(int padIndex);

    int yToPitch(int y) const;
    int yToVisualRow(int y) const noexcept;
    int pitchToY(int pitch) const;
    int stepPitchByMode(int pitch, int steps) const noexcept;
    double xToBeat(int x) const;
    int beatToX(double beat) const;
    int getGridLeftX() const noexcept { return kQuickPanelWidth + kKeyboardWidth; }
    double snapBeat(double beat, bool bypassSnap = false) const;
    int constrainPitchIfLocked(int pitch) const;

    ProjectModel& project_;
    AudioEngine* audioEngine_ = nullptr;
    const AngelDawCommandManager* commandManager_ = nullptr;
    std::string clipId_;
    std::string selectedTrackId_;
    PianoScaleViewMode scaleMode_ = PianoScaleViewMode::HighlightScale;
    EditScope editScope_ = EditScope::InstanceOnly;

    PianoRollTool activeTool_ = PianoRollTool::Draw;
    ControlLaneProperty laneProperty_ = ControlLaneProperty::Velocity;
    ChordStampType chordStamp_ = ChordStampType::Off;
    bool slideDrawMode_ = false;
    bool ghostChannelsEnabled_ = true;
    bool scaleLockEnabled_ = true;
    double lastNoteLengthBeats_ = 0.5;

    bool autoGrid_ = true;
    double manualGridBeats_ = 0.25;

    // Zoom & scroll state
    double pixelsPerBeat_ = 48.0;
    double rowHeightPx_ = 14.0;
    double scrollXBeats_ = 0.0;
    double scrollYRows_ = 36.0; // Centered near C4

    std::vector<int> visiblePitches_; // Top-to-bottom visible MIDI pitches (127..0)
    std::unordered_set<std::string> selectedNoteIds_;
    std::vector<MidiNote> noteClipboard_;

    enum class DragMode { None, PendingEmptyClick, Drawing, Painting, Moving, Resizing, ResizingLeft, Marquee, Deleting, Slicing, MuteSweep, Scrubbing, ControlEdit, ControlRamp };
    DragMode dragMode_ = DragMode::None;
    std::string activeNoteId_;
    juce::Point<int> dragStart_;
    juce::Point<int> dragCurrent_;
    juce::Rectangle<int> marqueeRect_;
    double dragStartBeat_ = 0.0;
    int dragStartPitch_ = 60;
    int dragStartRow_ = 0;
    std::vector<DragNoteOrigin> dragOrigins_;
    bool undoCapturedForDrag_ = false;
    double lastPaintBeat_ = -1.0;
    int lastPaintPitch_ = -1;
    int lastScrubPitch_ = -1;

    static constexpr int kToolbarHeight = 78;
    static constexpr int kQuickPanelWidth = 132;
    static constexpr int kKeyboardWidth = 62;
    static constexpr int kControlLaneHeight = 56;
    static constexpr int kScrollBarSize = 12;

    // Row 1 controls
    juce::Label titleLabel_;
    juce::TextButton drawBtn_{"Draw"};
    juce::TextButton paintBtn_{"Brush"};
    juce::TextButton sliceBtn_{"Slice"};
    juce::TextButton delBtn_{"Del"};
    juce::TextButton selBtn_{"Sel"};
    juce::TextButton muteBtn_{"Mute"};
    juce::TextButton scrubBtn_{"Scrub"};
    IconButton slideBtn_{"Slide", AngelIcons::IconId::Slide};
    juce::TextButton ghostBtn_{"Ghost"};
    IconButton scaleLockBtn_{"ScaleLock", AngelIcons::IconId::ScaleLock};
    juce::TextButton popOutBtn_{juce::String::fromUTF8("\xe2\x86\x97")};

    // Row 2 controls
    juce::ComboBox chordCombo_;
    juce::TextButton toolsBtn_{"Tools"};
    juce::ComboBox gridCombo_;
    juce::TextButton zoomHOutBtn_{"-H"};
    juce::TextButton zoomHInBtn_{"+H"};
    juce::TextButton zoomVOutBtn_{"-V"};
    juce::TextButton zoomVInBtn_{"+V"};
    juce::ComboBox scaleModeCombo_;
    juce::ComboBox grooveCombo_;
    juce::TextButton scaleAdherenceBtn_{"Scale Adherence"};
    juce::TextButton scopeBtn_{"Instance"};

    juce::TextButton scaleMapBtn_{"Scale Map"};
    juce::TextButton followProjectKeyBtn_{"Project Key"};
    juce::ComboBox customRootCombo_;
    juce::ComboBox customScaleCombo_;
    juce::TextButton whiteKeyMapBtn_{"White=Scale"};
    juce::ComboBox blackKeyModeCombo_;
    juce::TextButton chordModeBtn_{"Chords"};
    juce::ComboBox performanceChordShapeCombo_;
    juce::ComboBox performanceVoicingCombo_;
    juce::TextButton padChordsBtn_{"Pad Chords"};
    juce::Slider performanceStrumSlider_;
    juce::Slider performanceHumanizeSlider_;
    juce::TextButton recordExpandedChordsBtn_{"Rec: Chord"};
    PadChordsPanel padChordsPanel_;
    std::array<int, 8> heldPadNotes_{};
    int heldPadNoteCount_ = 0;
    int heldPadIndex_ = -1;
    std::string heldPadTrackId_;
    bool syncingPerformanceControls_ = false;
    bool performanceGestureActive_ = false;

    // Control lane selector
    juce::ComboBox lanePropertyCombo_;

    // Ableton-style left Quick-Actions panel
    juce::TextButton qaQuantizeBtn_{"Quantize"};
    juce::TextButton qaChopBtn_{"Chop"};
    juce::TextButton qaHumanizeBtn_{"Humanize"};
    juce::TextButton qaLegatoBtn_{"Legato"};
    juce::TextButton qaDoubleBtn_{"2x Spd"};
    juce::TextButton qaHalveBtn_{"/2 Spd"};
    juce::TextButton qaStrumBtn_{"Strum"};
    juce::TextButton qaReverseBtn_{"Reverse"};
    juce::TextButton qaOctDownBtn_{"-12 st"};
    juce::TextButton qaOctUpBtn_{"+12 st"};
    juce::TextButton qaInvertBtn_{"Invert"};
    juce::TextButton qaDuplicateBtn_{"Dupe"};
    juce::TextButton qaVelDownBtn_{"Vel -"};
    juce::TextButton qaVelUpBtn_{"Vel +"};

    juce::ScrollBar vScrollBar_{true};
    juce::ScrollBar hScrollBar_{false};
};

} // namespace angeldaw
