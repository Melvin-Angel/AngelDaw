#pragma once

#include "ClipModel.h"
#include "DeviceModel.h"
#include "DrumRackModel.h"

#include <string>
#include <optional>
#include <array>
#include <vector>

namespace angeldaw {

enum class TrackType {
    Audio = 0,
    Midi,
    Group,
    Return,
    Master
};

enum class MonitorMode {
    Off = 0,
    Auto,
    In
};

enum class BlackKeyMode : int { SnapToScale = 0, PassThrough, Mute };
enum class ChordShape : int { Triad = 0, Seventh, Sus2, Sus4, Add9, Octave };
enum class ChordVoicing : int { Root = 0, FirstInv, SecondInv, Drop2, BassOctave };
enum class PadBankMode : int { ScaleDegrees = 0, Progression };

struct PadChordSlot {
    std::optional<int> degreeOffset;
    std::optional<int> rootOffsetSemitones;
    std::optional<ChordShape> chordShape;
    std::optional<ChordVoicing> chordVoicing;
};

struct TrackMidiPerformanceConfig {
    bool scaleMapEnabled = false;
    bool followProjectScale = true;
    int customRootNote = 0;
    int customScaleId = 0;
    bool whiteKeysMapToScale = true;
    BlackKeyMode blackKeyMode = BlackKeyMode::SnapToScale;
    bool chordModeEnabled = false;
    ChordShape chordShape = ChordShape::Triad;
    ChordVoicing chordVoicing = ChordVoicing::Root;
    bool padChordsEnabled = false;
    PadBankMode padBankMode = PadBankMode::ScaleDegrees;
    int progressionPresetIndex = 0;
    float strumMs = 0.0f;
    float humanizePct = 0.0f;
    bool recordExpandedChords = true;
    std::array<PadChordSlot, 16> pads{};
};

struct SendState {
    std::string returnTrackId;
    float levelDb = -60.0f;        // <= -60.0f treated as -inf
    bool preFader = false;
};

enum class CurveShape : int {
    Standard = 0,
    SCurve   = 1,
    Step     = 2
};

struct AutomationPoint {
    double beat = 0.0;
    float value = 0.0f; // Volume automation in dB (-60.0 .. +6.0) or target range
    float curveTension = 0.0f; // -1.0 .. +1.0 (0.0 = linear)
    CurveShape curveShape = CurveShape::Standard;
};

inline float evaluateAutomationCurve(float t,
                                     float startVal,
                                     float endVal,
                                     float tension,
                                     CurveShape shape) noexcept {
    const float clampedT = std::clamp(t, 0.0f, 1.0f);
    if (shape == CurveShape::Step) {
        return (clampedT < 1.0f) ? startVal : endVal;
    }
    const float clampedTen = std::clamp(tension, -1.0f, 1.0f);
    float w = clampedT;
    if (shape == CurveShape::SCurve) {
        // Smooth cosine S-curve, modulated by tension
        const float s = 0.5f - 0.5f * std::cos(3.14159265358979323846f * clampedT);
        const float exp = std::pow(2.0f, -clampedTen * 2.0f);
        w = std::pow(std::clamp(s, 0.0f, 1.0f), exp);
    } else if (std::abs(clampedTen) > 1.0e-4f) {
        const float exp = std::pow(2.0f, -clampedTen * 2.5f);
        w = std::pow(clampedT, exp);
    }
    return startVal + w * (endVal - startVal);
}

enum class AutomationTargetType {
    Volume = 0,
    Pan,
    SendLevel,
    UtilityParam,
    PluginParam,
    GroupMacro
};

struct AutomationLaneModel {
    std::string id;
    AutomationTargetType targetType = AutomationTargetType::PluginParam;
    std::string targetSlotId; // plugin slotId or returnTrackId for SendLevel
    int paramIndex = 0;
    std::string displayName = "Parameter";
    float minValue = 0.0f;
    float maxValue = 1.0f;
    std::vector<AutomationPoint> points;
};

struct TakeLane {
    std::string id;
    std::string name = "Take";
    std::string colorHex;
    bool auditionSolo = false;
    std::vector<AudioClip> audioClips;
    std::vector<MidiClip> midiClips;
};

struct CompRegion {
    std::string id;
    std::string takeLaneId;
    double startBeat = 0.0;
    double endBeat = 0.0;
    double crossfadeMs = 7.5; // 5-10 ms equal-power micro-crossfade
};

struct TrackModel {
    std::string id;
    std::string name;
    TrackType type = TrackType::Audio;
    std::string colorHex = "#5A7D7C";

    std::string parentGroupId;     // Empty if top-level
    bool folded = false;           // Relevant for Group tracks

    bool mute = false;
    bool solo = false;
    bool recordArm = false;
    MonitorMode monitorMode = MonitorMode::Auto;
    std::string audioInputChannel = "Stereo In 1/2";
    std::string midiInputDevice = "All Ins";
    bool scaleAwarenessEnabled = true;
    TrackMidiPerformanceConfig midiPerformance;

    float inputGainDb = 0.0f;    // -24.0f to +24.0f pre-FX / pre-fader gain trim
    float volumeDb = 0.0f;         // -60.0f to +6.0f
    float pan = 0.0f;              // -1.0f to +1.0f
    int heightPx = 76;             // Resizable track height in Arrangement

    std::vector<SendState> sends;
    std::vector<PluginSlotModel> pluginSlots;
    std::vector<DeviceGroupModel> deviceGroups;
    UtilityParameters utility;
    std::vector<FxRackMacro> macros;
    DrumRackModel drumRack;
    bool instrumentCollapsed = false;

    std::vector<AudioClip> audioClips;
    std::vector<MidiClip> midiClips;
    std::vector<TakeLane> takeLanes;
    bool takeLanesExpanded = false;
    std::vector<CompRegion> compRegions;

    std::vector<AutomationPoint> volumeAutomation;
    std::vector<AutomationPoint> panAutomation;
    std::vector<AutomationLaneModel> automationLanes;
};

std::string trackTypeToString(TrackType t);
TrackType stringToTrackType(const std::string& s);

} // namespace angeldaw
