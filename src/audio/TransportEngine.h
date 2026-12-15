#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>

namespace angeldaw {

enum class MetronomeTone {
    Digital = 0,
    Woodblock,
    SoftClick
};

struct MetronomeSettings {
    float volume = 0.7f;
    MetronomeTone tone = MetronomeTone::Digital;
    bool accentDownbeat = true;
};

class TransportEngine {
public:
    TransportEngine() = default;

    void setSampleRate(double sr) noexcept;
    double getSampleRate() const noexcept { return sampleRate_.load(std::memory_order_relaxed); }

    void setBpm(double bpm) noexcept;
    double getBpm() const noexcept { return bpm_.load(std::memory_order_relaxed); }

    void setLoopRegion(double startBeat, double lengthBeats, bool enabled) noexcept;
    bool isLoopEnabled() const noexcept { return loopEnabled_.load(std::memory_order_relaxed); }
    double getLoopStartBeat() const noexcept { return loopStartBeat_.load(std::memory_order_relaxed); }
    double getLoopLengthBeats() const noexcept { return loopLengthBeats_.load(std::memory_order_relaxed); }

    bool isPlaying() const noexcept { return playing_.load(std::memory_order_acquire); }
    bool isRecording() const noexcept { return recording_.load(std::memory_order_acquire); }
    void setRecording(bool rec) noexcept { recording_.store(rec, std::memory_order_release); }

    // Count-In (0, 1, 2, or 4 bars) & Punch-In/Out
    void setCountInBars(int bars) noexcept {
        const int valid = (bars == 1 || bars == 2 || bars == 4) ? bars : 0;
        countInBars_.store(valid, std::memory_order_relaxed);
    }
    int getCountInBars() const noexcept { return countInBars_.load(std::memory_order_relaxed); }

    void setMetronomeSettings(const MetronomeSettings& s) noexcept {
        metroVolume_.store(std::clamp(s.volume, 0.0f, 1.0f), std::memory_order_relaxed);
        metroTone_.store(static_cast<int>(s.tone), std::memory_order_relaxed);
        metroAccentDownbeat_.store(s.accentDownbeat, std::memory_order_relaxed);
    }
    MetronomeSettings getMetronomeSettings() const noexcept {
        MetronomeSettings s;
        s.volume = metroVolume_.load(std::memory_order_relaxed);
        const int t = std::clamp(metroTone_.load(std::memory_order_relaxed), 0, 2);
        s.tone = static_cast<MetronomeTone>(t);
        s.accentDownbeat = metroAccentDownbeat_.load(std::memory_order_relaxed);
        return s;
    }
    void startCountIn(int bars, int timeSigNumerator) noexcept;
    bool isCountingIn() const noexcept { return countInSamplesRemaining_.load(std::memory_order_acquire) > 0; }
    int64_t advanceCountIn(int numSamples) noexcept; // returns remaining samples; 0 means count-in finished

    void setPunchEnabled(bool punchIn, bool punchOut) noexcept {
        punchInEnabled_.store(punchIn, std::memory_order_relaxed);
        punchOutEnabled_.store(punchOut, std::memory_order_relaxed);
    }
    void setPunchRange(double inBeat, double outBeat) noexcept {
        punchInBeat_.store(std::max(0.0, inBeat), std::memory_order_relaxed);
        punchOutBeat_.store(std::max(0.25, outBeat), std::memory_order_relaxed);
    }
    bool isPunchInEnabled() const noexcept { return punchInEnabled_.load(std::memory_order_relaxed); }
    bool isPunchOutEnabled() const noexcept { return punchOutEnabled_.load(std::memory_order_relaxed); }
    bool isWithinPunchWindow(double beat) const noexcept;

    uint64_t getLoopWrapCount() const noexcept { return loopWrapCount_.load(std::memory_order_acquire); }
    uint64_t getAllNotesOffEpoch() const noexcept { return allNotesOffEpoch_.load(std::memory_order_acquire); }
    uint64_t getSeekEpoch() const noexcept { return seekEpoch_.load(std::memory_order_acquire); }

    void play() noexcept;
    void pause() noexcept;
    void stopAndReturnToLastStart() noexcept;

    // Single-press Space: toggle play/pause.
    // Double-press Space within `doublePressThresholdMs` (default 300 ms):
    // stops/pauses and jumps playhead back to `lastPlayStartSample`.
    void handleSpaceKeyPress(int64_t nowMs, int64_t doublePressThresholdMs = 300) noexcept;

    void setPlayheadSample(int64_t sample) noexcept;
    int64_t getPlayheadSample() const noexcept { return playheadSample_.load(std::memory_order_acquire); }
    int64_t getLastPlayStartSample() const noexcept { return lastPlayStartSample_.load(std::memory_order_acquire); }

    double getPlayheadBeats() const noexcept;
    void setPlayheadBeats(double beats) noexcept;

    // Called from audio thread to advance playhead sample-accurately (handling loop wrap)
    void advancePlayhead(int numSamples) noexcept;

private:
    std::atomic<double> sampleRate_{44100.0};
    std::atomic<double> bpm_{140.0};
    std::atomic<bool> playing_{false};
    std::atomic<bool> recording_{false};

    std::atomic<int64_t> playheadSample_{0};
    std::atomic<int64_t> lastPlayStartSample_{0};
    std::atomic<int64_t> lastSpacePressMs_{-10000};

    std::atomic<bool> loopEnabled_{true};
    std::atomic<double> loopStartBeat_{0.0};
    std::atomic<double> loopLengthBeats_{16.0};
    std::atomic<uint64_t> loopWrapCount_{0};
    std::atomic<uint64_t> allNotesOffEpoch_{0};
    std::atomic<uint64_t> seekEpoch_{0};

    std::atomic<int> countInBars_{0};
    std::atomic<int64_t> countInSamplesRemaining_{0};
    std::atomic<float> metroVolume_{0.7f};
    std::atomic<int> metroTone_{0};
    std::atomic<bool> metroAccentDownbeat_{true};
    std::atomic<bool> punchInEnabled_{false};
    std::atomic<bool> punchOutEnabled_{false};
    std::atomic<double> punchInBeat_{0.0};
    std::atomic<double> punchOutBeat_{16.0};
};

} // namespace angeldaw
