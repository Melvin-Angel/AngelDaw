#pragma once

#include "TrackModel.h"
#include "../audio/MidiLearnManager.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace angeldaw {

class ProjectCommand {
public:
    virtual ~ProjectCommand() = default;
    virtual std::string name() const = 0;
    virtual void execute(class ProjectModel& project) = 0;
    virtual void undo(class ProjectModel& project) = 0;
};

struct ClipEditPatch {
    bool setWarped = false;
    bool warped = true;

    bool setWarpMode = false;
    WarpMode warpMode = WarpMode::Complex;

    bool setScaleAdherence = false;
    bool scaleAdherenceEnabled = true;

    bool setSourceKeyOverride = false;
    bool hasSourceKeyOverride = false;
    KeySignature sourceKeyOverride { PitchClass::C, ScaleType::NaturalMinor };

    bool setPitchSemitones = false;
    int pitchSemitones = 0;

    bool setGainDb = false;
    float gainDb = 0.0f;

    bool setSourceBpm = false;
    double sourceBpm = 120.0;

    bool setDetectedBpm = false;
    double detectedBpm = 120.0;

    bool setDetectedKey = false;
    KeySignature detectedKey { PitchClass::C, ScaleType::NaturalMinor };

    bool setSegments = false;
    std::vector<AudioSegment> segments;

    bool setWarpMarkers = false;
    std::vector<WarpMarker> warpMarkers;

    bool setLengthBeats = false;
    double lengthBeats = 16.0;
};

struct ArrangementLocator {
    std::string id;
    double beat = 0.0;
    std::string name = "Locator";
};

struct TimeSignatureChange {
    double beat = 0.0;
    int numerator = 4;
    int denominator = 4;
};

struct KeyChangeScopeSummary {
    int shiftingClips = 0;
    int untouchedClips = 0;
    std::vector<std::string> shiftingTrackNames;
    std::vector<std::string> untouchedTrackNames;

    std::string formatDisplayText() const;
};

class ProjectModel {
public:
    ProjectModel();

    static std::string generateId(const std::string& prefix = "id");

    // Project metadata
    std::string projectName = "Untitled";
    double bpm = 140.0;
    int timeSigNumerator = 4;
    int timeSigDenominator = 4;
    KeySignature projectKey { PitchClass::C, ScaleType::NaturalMinor };
    double loopStartBeat = 0.0;
    double loopLengthBeats = 16.0;
    bool loopEnabled = true;

    float globalSwingPercent = 0.0f;
    std::string globalGrooveId;
    std::vector<AutomationPoint> tempoAutomation;
    std::vector<TimeSignatureChange> timeSignatureChanges;

    double getBpmAtBeat(double beat) const noexcept;
    std::pair<int, int> getTimeSigAtBeat(double beat) const noexcept;
    int64_t beatToSample(double beat, double sampleRate) const noexcept;
    double sampleToBeat(int64_t sample, double sampleRate) const noexcept;

    std::vector<TrackModel> tracks;   // Audio, Midi, Group tracks
    std::vector<TrackModel> returns;  // Return tracks (A Reverb, B Delay, etc.)
    TrackModel master;                // Master bus
    std::vector<ArrangementLocator> locators;
    std::vector<MidiCcMapping> midiMappings;

    // Track lookup helpers
    TrackModel* findTrackById(const std::string& trackId);
    const TrackModel* findTrackById(const std::string& trackId) const;
    int getTrackNestingDepth(const std::string& trackId) const;
    bool isTrackOrAncestorFolded(const std::string& trackId) const;

    // Clip lookup helpers
    AudioClip* findAudioClipById(const std::string& clipId, TrackModel** outTrack = nullptr);
    MidiClip* findMidiClipById(const std::string& clipId, TrackModel** outTrack = nullptr);

    // Resolves same-track overlapping clips (Ableton/Logic style: trims/splits/replaces underlying clips)
    void resolveTrackClipOverlaps(TrackModel& track, const std::string& priorityClipId);

    // Track & Group operations
    TrackModel& addTrack(TrackType type, const std::string& name, const std::string& colorHex = "#5A7D7C");
    TrackModel& addDrumRackTrack(const std::string& name = "Drum Rack", const std::string& colorHex = "#D49A45");
    bool enableDrumRackOnTrack(const std::string& trackId, bool enable);
    std::vector<std::string> deleteTrackAndChildren(const std::string& trackId);
    TrackModel& addReturnTrack(const std::string& name, const std::string& colorHex = "#8C7853");
    std::string groupTracks(const std::vector<std::string>& trackIds, const std::string& groupName = "Group");
    void ungroupTrack(const std::string& groupId, std::vector<std::string>* outRemovedSlotIds = nullptr);
    bool moveTrack(const std::string& trackId,
                   const std::string& targetTrackId,
                   bool dropIntoGroup,
                   bool insertAfter);

    // Scale & Key operations
    void setTrackScaleAwareness(const std::string& trackId, bool enabled);
    void applyClipEdit(const std::vector<std::string>& clipIds, const ClipEditPatch& patch, EditScope scope);
    void setProjectKey(const KeySignature& newKey, bool transposeScaleAwareClips);
    KeyChangeScopeSummary summarizeKeyChangeScope() const;

    // Arrangement Time Commands
    void insertSilence(double startBeat, double lengthBeats);
    void deleteTimeRange(double startBeat, double lengthBeats);
    void duplicateTimeRange(double startBeat, double lengthBeats);

    // Undo / Redo Command Bus
    void executeCommand(std::unique_ptr<ProjectCommand> cmd);
    bool canUndo() const noexcept { return !undoStack_.empty(); }
    bool canRedo() const noexcept { return !redoStack_.empty(); }
    void undo();
    void redo();
    void clearHistory();

    // Default blank & demo project factories
    static void attachDefaultNativeMasterAndReturns(ProjectModel& p);
    static ProjectModel createBlankProject();
    static ProjectModel createDefaultDemoProject();

private:
    std::vector<std::unique_ptr<ProjectCommand>> undoStack_;
    std::vector<std::unique_ptr<ProjectCommand>> redoStack_;
};

} // namespace angeldaw
