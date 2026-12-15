#include "MidiLearnManager.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

void MidiLearnManager::syncMappings(const std::vector<MidiCcMapping>& mappings) {
    const int curRead = activeReadBuf_.load(std::memory_order_acquire);
    const int writeBuf = 1 - curRead;

    const int count = std::min(static_cast<int>(mappings.size()), kMaxMappings);
    for (int i = 0; i < count; ++i) {
        const auto& m = mappings[static_cast<size_t>(i)];
        rtTables_[static_cast<size_t>(writeBuf)][static_cast<size_t>(i)] = {
            std::clamp(m.midiChannel, 0, 16),
            std::clamp(m.ccNumber, 0, 127),
            std::clamp(m.minNormalized, 0.0f, 1.0f),
            std::clamp(m.maxNormalized, 0.0f, 1.0f),
            m.pickupMode
        };
    }
    rtCounts_[static_cast<size_t>(writeBuf)] = count;

    {
        std::lock_guard<std::mutex> lock(metaMutex_);
        hostMappings_ = mappings;
        if (static_cast<int>(hostMappings_.size()) > kMaxMappings) {
            hostMappings_.resize(kMaxMappings);
        }
    }

    pickedUp_.fill(false);
    activeReadBuf_.store(writeBuf, std::memory_order_release);
}

void MidiLearnManager::armTarget(const MidiLearnArmedTarget& target) {
    {
        std::lock_guard<std::mutex> lock(metaMutex_);
        armedTarget_ = target;
    }
    learnedReady_.store(false, std::memory_order_release);
    hasArmedTarget_.store(true, std::memory_order_release);
}

std::optional<MidiLearnArmedTarget> MidiLearnManager::getArmedTarget() const {
    if (!hasArmedTarget_.load(std::memory_order_acquire)) return std::nullopt;
    std::lock_guard<std::mutex> lock(metaMutex_);
    return armedTarget_;
}

float MidiLearnManager::mapCcValue(float rawNorm01, float minNorm, float maxNorm) noexcept {
    const float r = std::clamp(rawNorm01, 0.0f, 1.0f);
    return std::clamp(minNorm + r * (maxNorm - minNorm), 0.0f, 1.0f);
}

bool MidiLearnManager::checkSoftPickup(float rawNorm01, float prevRawNorm01, float currentTargetNorm, bool alreadyPickedUp) noexcept {
    if (alreadyPickedUp) return true;
    if (std::abs(rawNorm01 - currentTargetNorm) <= 0.04f) return true;
    // Crossed over target between previous and current hardware value
    if ((prevRawNorm01 <= currentTargetNorm && rawNorm01 >= currentTargetNorm) ||
        (prevRawNorm01 >= currentTargetNorm && rawNorm01 <= currentTargetNorm)) {
        return true;
    }
    return false;
}

bool MidiLearnManager::evaluateSingleCcOnAudioThread(int channel, int ccNumber, float rawNorm01,
                                                     std::vector<MidiCcDispatchEvent>* optionalOut) noexcept {
    if (hasArmedTarget_.load(std::memory_order_acquire)) {
        learnedChannel_.store(channel, std::memory_order_relaxed);
        learnedCc_.store(ccNumber, std::memory_order_relaxed);
        learnedReady_.store(true, std::memory_order_release);
        hasArmedTarget_.store(false, std::memory_order_release);
        return false;
    }

    const int bufIdx = activeReadBuf_.load(std::memory_order_acquire);
    const int count = rtCounts_[static_cast<size_t>(bufIdx)];
    const auto& table = rtTables_[static_cast<size_t>(bufIdx)];
    bool matched = false;

    for (int i = 0; i < count; ++i) {
        const auto& m = table[static_cast<size_t>(i)];
        if (m.ccNumber != ccNumber) continue;
        if (m.midiChannel != 0 && m.midiChannel != channel) continue;

        const float prevRaw = prevHardwareNorm_[static_cast<size_t>(i)];
        prevHardwareNorm_[static_cast<size_t>(i)] = rawNorm01;

        if (m.pickupMode == MidiPickupMode::SoftPickup) {
            const float target = lastTargetNorm_[static_cast<size_t>(i)];
            if (!checkSoftPickup(rawNorm01, prevRaw, target, pickedUp_[static_cast<size_t>(i)])) {
                continue;
            }
            pickedUp_[static_cast<size_t>(i)] = true;
        }

        const float mapped = mapCcValue(rawNorm01, m.minNormalized, m.maxNormalized);
        lastTargetNorm_[static_cast<size_t>(i)] = mapped;
        matched = true;

        const int w = uiWriteIdx_.load(std::memory_order_relaxed);
        const int next = (w + 1) % kRingSize;
        if (next != uiReadIdx_.load(std::memory_order_acquire)) {
            uiRing_[static_cast<size_t>(w)] = { static_cast<uint32_t>(i), mapped };
            uiWriteIdx_.store(next, std::memory_order_release);
        }

        if (optionalOut) {
            // Only used in non-RT unit tests when caller explicitly provides a vector
            MidiCcDispatchEvent ev;
            ev.normalizedValue = mapped;
            optionalOut->push_back(ev);
        }
    }
    return matched;
}

void MidiLearnManager::processMidiBufferOnAudioThread(const juce::MidiBuffer& midi) noexcept {
    for (const auto meta : midi) {
        const auto msg = meta.getMessage();
        if (msg.isController()) {
            const int ch = msg.getChannel();
            const int cc = msg.getControllerNumber();
            const float norm = static_cast<float>(msg.getControllerValue()) / 127.0f;
            evaluateSingleCcOnAudioThread(ch, cc, norm, nullptr);
        }
    }
}

bool MidiLearnManager::consumeLearnedCc(int& outChannel, int& outCc, MidiLearnArmedTarget& outTarget) {
    if (!learnedReady_.exchange(false, std::memory_order_acq_rel)) return false;
    outChannel = learnedChannel_.load(std::memory_order_relaxed);
    outCc = learnedCc_.load(std::memory_order_relaxed);
    std::lock_guard<std::mutex> lock(metaMutex_);
    outTarget = armedTarget_;
    return true;
}

int MidiLearnManager::drainPendingUiUpdates(PendingUiUpdate* dst, int maxCount) noexcept {
    int copied = 0;
    int r = uiReadIdx_.load(std::memory_order_relaxed);
    const int w = uiWriteIdx_.load(std::memory_order_acquire);
    while (r != w && copied < maxCount) {
        dst[copied++] = uiRing_[static_cast<size_t>(r)];
        r = (r + 1) % kRingSize;
    }
    uiReadIdx_.store(r, std::memory_order_release);
    return copied;
}

} // namespace angeldaw
