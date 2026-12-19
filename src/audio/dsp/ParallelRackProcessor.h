#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>

namespace angeldaw {

/**
 * Zero-allocation Parallel & 3-Band LR4 Multiband Rack Processor helper.
 * Supports exact per-branch PDC alignment delay lines and Linkwitz-Riley 4th-order
 * crossover reconstruction for Ableton-style Parallel / Multiband FX Racks.
 */
class ParallelRackProcessor {
public:
    struct Lr4BandState {
        // 2 cascaded 2nd-order Butterworth stages -> LR4 (24 dB/oct, flat magnitude sum)
        float lp1_z1 = 0.0f, lp1_z2 = 0.0f;
        float lp2_z1 = 0.0f, lp2_z2 = 0.0f;
        float hp1_z1 = 0.0f, hp1_z2 = 0.0f;
        float hp2_z1 = 0.0f, hp2_z2 = 0.0f;
        void reset() noexcept {
            lp1_z1 = lp1_z2 = lp2_z1 = lp2_z2 = 0.0f;
            hp1_z1 = hp1_z2 = hp2_z1 = hp2_z2 = 0.0f;
        }
    };

    struct BiquadCoeffs {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    };

    void prepare(double sampleRate, int maxDelaySamples = 8192) {
        sampleRate_ = std::max(8000.0, sampleRate);
        maxDelay_ = std::max(64, maxDelaySamples);
        for (auto& d : delayBufsL_) d.assign(static_cast<size_t>(maxDelay_), 0.0f);
        for (auto& d : delayBufsR_) d.assign(static_cast<size_t>(maxDelay_), 0.0f);
        reset();
    }

    void reset() noexcept {
        for (auto& s : xoverLowL_) s.reset();
        for (auto& s : xoverLowR_) s.reset();
        for (auto& s : xoverHighL_) s.reset();
        for (auto& s : xoverHighR_) s.reset();
        for (auto& d : delayBufsL_) std::fill(d.begin(), d.end(), 0.0f);
        for (auto& d : delayBufsR_) std::fill(d.begin(), d.end(), 0.0f);
        writePos_.fill(0);
    }

    static BiquadCoeffs makeButterworthLp(double sr, float freqHz) noexcept {
        const float w0 = 6.28318530717958647692f * std::clamp(freqHz, 20.0f, static_cast<float>(sr * 0.45)) / static_cast<float>(sr);
        const float c = std::cos(w0);
        const float alpha = std::sin(w0) * 0.70710678f;
        const float a0 = 1.0f + alpha;
        return { (1.0f - c) * 0.5f / a0, (1.0f - c) / a0, (1.0f - c) * 0.5f / a0, -2.0f * c / a0, (1.0f - alpha) / a0 };
    }

    static BiquadCoeffs makeButterworthHp(double sr, float freqHz) noexcept {
        const float w0 = 6.28318530717958647692f * std::clamp(freqHz, 20.0f, static_cast<float>(sr * 0.45)) / static_cast<float>(sr);
        const float c = std::cos(w0);
        const float alpha = std::sin(w0) * 0.70710678f;
        const float a0 = 1.0f + alpha;
        return { (1.0f + c) * 0.5f / a0, -(1.0f + c) / a0, (1.0f + c) * 0.5f / a0, -2.0f * c / a0, (1.0f - alpha) / a0 };
    }

    static float runBiquad(float x, const BiquadCoeffs& c, float& z1, float& z2) noexcept {
        const float y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }

    /** Splits stereo input into 3 LR4 bands (low, mid, high). */
    void split3Band(const juce::AudioBuffer<float>& in,
                    juce::AudioBuffer<float>& lowOut,
                    juce::AudioBuffer<float>& midOut,
                    juce::AudioBuffer<float>& highOut,
                    float lowMidHz,
                    float midHighHz) noexcept {
        const int n = in.getNumSamples();
        const auto lpLow = makeButterworthLp(sampleRate_, lowMidHz);
        const auto hpLow = makeButterworthHp(sampleRate_, lowMidHz);
        const auto lpHi = makeButterworthLp(sampleRate_, midHighHz);
        const auto hpHi = makeButterworthHp(sampleRate_, midHighHz);

        const float* inL = in.getReadPointer(0);
        const float* inR = in.getNumChannels() > 1 ? in.getReadPointer(1) : inL;

        for (int i = 0; i < n; ++i) {
            auto splitCh = [&](float x, Lr4BandState& sL, Lr4BandState& sH, float& lo, float& mi, float& hi) {
                const float l1 = runBiquad(x, lpLow, sL.lp1_z1, sL.lp1_z2);
                lo = runBiquad(l1, lpLow, sL.lp2_z1, sL.lp2_z2);
                const float h1 = runBiquad(x, hpLow, sL.hp1_z1, sL.hp1_z2);
                const float rem = runBiquad(h1, hpLow, sL.hp2_z1, sL.hp2_z2);
                const float m1 = runBiquad(rem, lpHi, sH.lp1_z1, sH.lp1_z2);
                mi = runBiquad(m1, lpHi, sH.lp2_z1, sH.lp2_z2);
                const float hi1 = runBiquad(rem, hpHi, sH.hp1_z1, sH.hp1_z2);
                hi = runBiquad(hi1, hpHi, sH.hp2_z1, sH.hp2_z2);
            };
            float lL, mL, hL, lR, mR, hR;
            splitCh(inL[i], xoverLowL_[0], xoverHighL_[0], lL, mL, hL);
            splitCh(inR[i], xoverLowR_[0], xoverHighR_[0], lR, mR, hR);
            lowOut.setSample(0, i, lL);
            midOut.setSample(0, i, mL);
            highOut.setSample(0, i, hL);
            if (lowOut.getNumChannels() > 1) lowOut.setSample(1, i, lR);
            if (midOut.getNumChannels() > 1) midOut.setSample(1, i, mR);
            if (highOut.getNumChannels() > 1) highOut.setSample(1, i, hR);
        }
    }

    /** Aligns a parallel branch by `delaySamples` (zero-allocation circular buffer). */
    void applyBranchDelay(int branchIdx, juce::AudioBuffer<float>& buf, int delaySamples) noexcept {
        if (branchIdx < 0 || branchIdx >= 4 || delaySamples <= 0) return;
        const int d = std::clamp(delaySamples, 0, maxDelay_ - 1);
        auto& dL = delayBufsL_[static_cast<size_t>(branchIdx)];
        auto& dR = delayBufsR_[static_cast<size_t>(branchIdx)];
        int& wp = writePos_[static_cast<size_t>(branchIdx)];
        const int n = buf.getNumSamples();
        float* L = buf.getWritePointer(0);
        float* R = buf.getNumChannels() > 1 ? buf.getWritePointer(1) : nullptr;
        for (int i = 0; i < n; ++i) {
            dL[static_cast<size_t>(wp)] = L[i];
            if (R) dR[static_cast<size_t>(wp)] = R[i];
            int rp = wp - d;
            if (rp < 0) rp += maxDelay_;
            L[i] = dL[static_cast<size_t>(rp)];
            if (R) R[i] = dR[static_cast<size_t>(rp)];
            if (++wp >= maxDelay_) wp = 0;
        }
    }

private:
    double sampleRate_ = 44100.0;
    int maxDelay_ = 8192;
    std::array<Lr4BandState, 1> xoverLowL_{}, xoverLowR_{}, xoverHighL_{}, xoverHighR_{};
    std::array<std::vector<float>, 4> delayBufsL_{}, delayBufsR_{};
    std::array<int, 4> writePos_{};
};

} // namespace angeldaw
