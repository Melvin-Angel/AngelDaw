#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>

namespace angeldaw {

inline constexpr uint32_t kSandboxMagic = 0x414E474Cu; // 'ANGL'
inline constexpr uint32_t kSandboxVersion = 1u;
inline constexpr int kSandboxMaxChannels = 8;
inline constexpr int kSandboxMaxBlockSize = 4096;
inline constexpr int kSandboxMaxMidiEvents = 256;
inline constexpr int kSandboxMaxMidiDataBytes = 16;
inline constexpr int kSandboxMaxParamUpdates = 128;
inline constexpr int kSandboxMaxControlPayload = 262144;

enum class SandboxControlCmd : int32_t {
    None = 0,
    Prepare = 1,
    SetState = 2,
    GetState = 3,
    ShowEditor = 4,
    HideEditor = 5,
    Quit = 6
};

struct SandboxMidiEvent {
    int32_t sampleOffset = 0;
    int32_t numBytes = 0;
    uint8_t data[kSandboxMaxMidiDataBytes]{};
};

struct SandboxParamUpdate {
    int32_t paramIndex = 0;
    float value = 0.0f;
};

struct SandboxSharedBlock {
    uint32_t magic = kSandboxMagic;
    uint32_t version = kSandboxVersion;

    std::atomic<uint64_t> reqSeq{0};
    std::atomic<uint64_t> respSeq{0};
    std::atomic<uint64_t> workerHeartbeatMs{0};
    std::atomic<int32_t> workerReady{0};        // 0 = init, 1 = ready, -1 = failed
    std::atomic<int32_t> workerShuttingDown{0};

    int32_t numChannels = 2;
    int32_t numSamples = 0;
    int32_t numInputChannels = 2;
    int32_t numOutputChannels = 2;
    int32_t latencySamples = 0;
    double sampleRate = 44100.0;
    int32_t preparedBlockSize = 512;
    int32_t nonRealtime = 0;

    float inputAudio[kSandboxMaxChannels][kSandboxMaxBlockSize]{};
    float outputAudio[kSandboxMaxChannels][kSandboxMaxBlockSize]{};

    int32_t numInputMidi = 0;
    SandboxMidiEvent inputMidi[kSandboxMaxMidiEvents]{};
    int32_t numOutputMidi = 0;
    SandboxMidiEvent outputMidi[kSandboxMaxMidiEvents]{};

    std::atomic<uint32_t> paramWriteIdx{0};
    std::atomic<uint32_t> paramReadIdx{0};
    SandboxParamUpdate paramRing[kSandboxMaxParamUpdates]{};

    std::atomic<int32_t> controlCmd{0};
    std::atomic<int32_t> controlStatus{0}; // 0 = idle/pending, 1 = ok, -1 = error
    std::atomic<int32_t> controlPayloadSize{0};
    int32_t controlIntArg0 = 0;
    double controlDoubleArg0 = 0.0;
    char controlPayload[kSandboxMaxControlPayload]{};
};

// Cross-platform shared memory region (OS-specific implementation isolated in .cpp)
class SharedMemoryRegion {
public:
    SharedMemoryRegion() = default;
    ~SharedMemoryRegion() { close(); }

    SharedMemoryRegion(const SharedMemoryRegion&) = delete;
    SharedMemoryRegion& operator=(const SharedMemoryRegion&) = delete;

    bool create(const std::string& name, size_t sizeBytes);
    bool open(const std::string& name, size_t sizeBytes);
    void close();

    void* data() const noexcept { return view_; }
    size_t size() const noexcept { return size_; }
    const std::string& name() const noexcept { return name_; }
    bool isOpen() const noexcept { return view_ != nullptr; }

private:
    void* handle_ = nullptr;
    void* view_ = nullptr;
    size_t size_ = 0;
    int fd_ = -1;
    std::string name_;
    bool isOwner_ = false;
};

} // namespace angeldaw
