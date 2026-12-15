#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>

namespace angeldaw {

enum class MidiTargetType : int {
    TrackVolume = 0,
    TrackPan,
    TrackSend,
    UtilityParam,
    MacroKnob,
    DeviceParam
};

enum class MidiPickupMode : int {
    Immediate = 0,
    SoftPickup = 1
};

struct MidiCcMapping {
    std::string id;
    int midiChannel = 0; // 0 = Omni, 1..16
    int ccNumber = 0;    // 0..127
    MidiTargetType targetType = MidiTargetType::TrackVolume;
    std::string trackId;
    std::string deviceId; // slotId or groupId
    std::string paramId;  // param index/name, "gain"/"width"/"bass_mono"/"pan", or send index
    float minNormalized = 0.0f;
    float maxNormalized = 1.0f; // supports min > max invert
    MidiPickupMode pickupMode = MidiPickupMode::Immediate;
};

struct MidiLearnArmedTarget {
    MidiTargetType targetType = MidiTargetType::TrackVolume;
    std::string trackId;
    std::string deviceId;
    std::string paramId;
    std::string displayName;
};

struct MidiCcDispatchEvent {
    MidiTargetType targetType = MidiTargetType::TrackVolume;
    std::string trackId;
    std::string deviceId;
    std::string paramId;
    float normalizedValue = 0.0f;
};

/**
 * Real-time safe Hardware MIDI Learn & CC Dispatch manager.
 * Uses an atomic double-buffered mapping table so the audio/MIDI thread
 * reads active mappings with ZERO allocations and ZERO locks.
 */
class MidiLearnManager {
public:
    static constexpr int kMaxMappings = 256;
    static constexpr int kRingSize = 256;

    MidiLearnManager() = default;

    // Message thread: sync mappings from ProjectModel into the double-buffered RT table
    void syncMappings(const std::vector<MidiCcMapping>& mappings);

    // Learn mode & arming (message thread)
    void setLearnModeActive(bool active) noexcept { learnModeActive_.store(active, std::memory_order_release); }
    bool isLearnModeActive() const noexcept { return learnModeActive_.load(std::memory_order_acquire); }

    void armTarget(const MidiLearnArmedTarget& target);
    void cancelArm() noexcept { hasArmedTarget_.store(false, std::memory_order_release); }
    bool isArmed() const noexcept { return hasArmedTarget_.load(std::memory_order_acquire); }
    std::optional<MidiLearnArmedTarget> getArmedTarget() const;

    // Audio/MIDI thread: zero-allocation, zero-lock CC evaluation
    void processMidiBufferOnAudioThread(const juce::MidiBuffer& midi) noexcept;
    bool evaluateSingleCcOnAudioThread(int channel, int ccNumber, float rawNorm01,
                                       std::vector<MidiCcDispatchEvent>* optionalOut = nullptr) noexcept;

    // Message thread: poll learned CC binding & dispatched UI updates
    bool consumeLearnedCc(int& outChannel, int& outCc, MidiLearnArmedTarget& outTarget);

    struct PendingUiUpdate {
        uint32_t mappingIndex = 0;
        float normalizedValue = 0.0f;
    };
    int drainPendingUiUpdates(PendingUiUpdate* dst, int maxCount) noexcept;

    // Pure math helper (also unit-tested)
    static float mapCcValue(float rawNorm01, float minNorm, float maxNorm) noexcept;
    static bool checkSoftPickup(float rawNorm01, float prevRawNorm01, float currentTargetNorm, bool alreadyPickedUp) noexcept;

    // Callback for applying a dispatched CC on the message thread to ProjectModel + AudioEngine
    std::function<void(const MidiCcMapping& mapping, float normalizedValue)> onCcDispatched;

private:
    struct RtMapping {
        int midiChannel = 0;
        int ccNumber = 0;
        float minNormalized = 0.0f;
        float maxNormalized = 1.0f;
        MidiPickupMode pickupMode = MidiPickupMode::Immediate;
    };

    // Double-buffered RT table
    std::array<std::array<RtMapping, kMaxMappings>, 2> rtTables_{};
    std::array<int, 2> rtCounts_{ 0, 0 };
    std::atomic<int> activeReadBuf_{ 0 };

    // Per-mapping RT state (audio thread only)
    std::array<float, kMaxMappings> prevHardwareNorm_{};
    std::array<float, kMaxMappings> lastTargetNorm_{};
    std::array<bool, kMaxMappings> pickedUp_{};

    // Message-thread mirror of mappings
    mutable std::mutex metaMutex_;
    std::vector<MidiCcMapping> hostMappings_;
    MidiLearnArmedTarget armedTarget_;

    std::atomic<bool> learnModeActive_{ false };
    std::atomic<bool> hasArmedTarget_{ false };
    std::atomic<bool> learnedReady_{ false };
    std::atomic<int> learnedChannel_{ 0 };
    std::atomic<int> learnedCc_{ 0 };

    // Lock-free SPSC ring for UI/model updates (audio -> message thread)
    std::array<PendingUiUpdate, kRingSize> uiRing_{};
    std::atomic<int> uiWriteIdx_{ 0 };
    std::atomic<int> uiReadIdx_{ 0 };
};

} // namespace angeldaw
