#include "TransportEngine.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

void TransportEngine::setSampleRate(double sr) noexcept {
    sampleRate_.store(std::max(8000.0, sr), std::memory_order_relaxed);
}

void TransportEngine::setBpm(double bpm) noexcept {
    const double clamped = std::clamp(bpm, 20.0, 999.0);
    const double oldBpm = bpm_.exchange(clamped, std::memory_order_acq_rel);
    if (oldBpm > 0.0 && std::abs(oldBpm - clamped) > 1e-6) {
        // Preserve musical beat position when tempo changes
        const double scale = oldBpm / clamped;
        const int64_t curSample = playheadSample_.load(std::memory_order_acquire);
        const int64_t newSample = std::max<int64_t>(0, static_cast<int64_t>(std::llround(static_cast<double>(curSample) * scale)));
        playheadSample_.store(newSample, std::memory_order_release);
        const int64_t curStart = lastPlayStartSample_.load(std::memory_order_acquire);
        const int64_t newStart = std::max<int64_t>(0, static_cast<int64_t>(std::llround(static_cast<double>(curStart) * scale)));
        lastPlayStartSample_.store(newStart, std::memory_order_release);
    }
}

void TransportEngine::setLoopRegion(double startBeat, double lengthBeats, bool enabled) noexcept {
    loopStartBeat_.store(std::max(0.0, startBeat), std::memory_order_relaxed);
    loopLengthBeats_.store(std::max(0.25, lengthBeats), std::memory_order_relaxed);
    loopEnabled_.store(enabled, std::memory_order_relaxed);
}

void TransportEngine::play() noexcept {
    playing_.store(true, std::memory_order_release);
}

void TransportEngine::pause() noexcept {
    playing_.store(false, std::memory_order_release);
    allNotesOffEpoch_.fetch_add(1, std::memory_order_release);
}

void TransportEngine::stopAndReturnToLastStart() noexcept {
    playing_.store(false, std::memory_order_release);
    recording_.store(false, std::memory_order_release);
    countInSamplesRemaining_.store(0, std::memory_order_release);
    playheadSample_.store(lastPlayStartSample_.load(std::memory_order_acquire), std::memory_order_release);
    allNotesOffEpoch_.fetch_add(1, std::memory_order_release);
    seekEpoch_.fetch_add(1, std::memory_order_release);
}

void TransportEngine::handleSpaceKeyPress(int64_t nowMs, int64_t doublePressThresholdMs) noexcept {
    const int64_t prevMs = lastSpacePressMs_.exchange(nowMs, std::memory_order_acq_rel);
    if (prevMs >= 0 && (nowMs - prevMs) <= doublePressThresholdMs) {
        // Double-press Space: jump back to the last placed playhead position and play from there
        playheadSample_.store(lastPlayStartSample_.load(std::memory_order_acquire), std::memory_order_release);
        allNotesOffEpoch_.fetch_add(1, std::memory_order_release);
        seekEpoch_.fetch_add(1, std::memory_order_release);
        playing_.store(true, std::memory_order_release);
        // Reset so a 3rd press doesn't re-trigger double-press immediately
        lastSpacePressMs_.store(-10000, std::memory_order_relaxed);
        return;
    }

    if (isPlaying()) {
        pause();
    } else {
        play();
    }
}

void TransportEngine::setPlayheadSample(int64_t sample) noexcept {
    const int64_t clamped = std::max<int64_t>(0, sample);
    playheadSample_.store(clamped, std::memory_order_release);
    lastPlayStartSample_.store(clamped, std::memory_order_release);
    seekEpoch_.fetch_add(1, std::memory_order_release);
    if (isPlaying()) {
        allNotesOffEpoch_.fetch_add(1, std::memory_order_release);
    }
}

double TransportEngine::getPlayheadBeats() const noexcept {
    const double sr = sampleRate_.load(std::memory_order_relaxed);
    const double bpm = bpm_.load(std::memory_order_relaxed);
    const double samplesPerBeat = (sr * 60.0) / bpm;
    return static_cast<double>(playheadSample_.load(std::memory_order_acquire)) / samplesPerBeat;
}

void TransportEngine::setPlayheadBeats(double beats) noexcept {
    const double sr = sampleRate_.load(std::memory_order_relaxed);
    const double bpm = bpm_.load(std::memory_order_relaxed);
    const double samplesPerBeat = (sr * 60.0) / bpm;
    setPlayheadSample(static_cast<int64_t>(std::llround(std::max(0.0, beats) * samplesPerBeat)));
}

void TransportEngine::advancePlayhead(int numSamples) noexcept {
    if (!playing_.load(std::memory_order_acquire) || numSamples <= 0) return;

    const int64_t prevPos = playheadSample_.load(std::memory_order_acquire);
    int64_t pos = prevPos + numSamples;
    if (loopEnabled_.load(std::memory_order_relaxed)) {
        const double sr = sampleRate_.load(std::memory_order_relaxed);
        const double bpm = bpm_.load(std::memory_order_relaxed);
        const double samplesPerBeat = (sr * 60.0) / bpm;
        const int64_t loopStart = static_cast<int64_t>(std::llround(loopStartBeat_.load(std::memory_order_relaxed) * samplesPerBeat));
        const int64_t loopEnd = static_cast<int64_t>(std::llround((loopStartBeat_.load(std::memory_order_relaxed) + loopLengthBeats_.load(std::memory_order_relaxed)) * samplesPerBeat));
        if (loopEnd > loopStart && prevPos < loopEnd && pos >= loopEnd) {
            pos = loopStart + ((pos - loopStart) % (loopEnd - loopStart));
            loopWrapCount_.fetch_add(1, std::memory_order_release);
            allNotesOffEpoch_.fetch_add(1, std::memory_order_release);
        }
    }
    playheadSample_.store(pos, std::memory_order_release);
}

void TransportEngine::startCountIn(int bars, int timeSigNumerator) noexcept {
    const int clampedBars = std::clamp(bars, 1, 4);
    const double sr = sampleRate_.load(std::memory_order_relaxed);
    const double bpm = bpm_.load(std::memory_order_relaxed);
    const double samplesPerBeat = (sr * 60.0) / bpm;
    const int64_t totalSamples = static_cast<int64_t>(std::llround(static_cast<double>(clampedBars * std::max(1, timeSigNumerator)) * samplesPerBeat));
    countInSamplesRemaining_.store(std::max<int64_t>(1, totalSamples), std::memory_order_release);
}

int64_t TransportEngine::advanceCountIn(int numSamples) noexcept {
    const int64_t cur = countInSamplesRemaining_.load(std::memory_order_acquire);
    if (cur <= 0) return 0;
    const int64_t next = std::max<int64_t>(0, cur - numSamples);
    countInSamplesRemaining_.store(next, std::memory_order_release);
    if (next == 0) {
        lastPlayStartSample_.store(playheadSample_.load(std::memory_order_acquire), std::memory_order_release);
        playing_.store(true, std::memory_order_release);
        recording_.store(true, std::memory_order_release);
    }
    return next;
}

bool TransportEngine::isWithinPunchWindow(double beat) const noexcept {
    const bool useIn = punchInEnabled_.load(std::memory_order_relaxed);
    const bool useOut = punchOutEnabled_.load(std::memory_order_relaxed);
    if (useIn && beat < punchInBeat_.load(std::memory_order_relaxed)) return false;
    if (useOut && beat >= punchOutBeat_.load(std::memory_order_relaxed)) return false;
    return true;
}

} // namespace angeldaw
