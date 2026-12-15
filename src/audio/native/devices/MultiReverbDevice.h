#pragma once

#include "../NativeDeviceBase.h"

#include <array>
#include <atomic>
#include <juce_dsp/juce_dsp.h>
#include <string>
#include <vector>

namespace angeldaw {

/**
 * MultiReverbDevice ("angeldaw.multi_reverb")
 * High-density 8-channel Feedback Delay Network (FDN) reverb with Hadamard
 * orthogonal feedback matrix, 4-stage all-pass input diffusers, subtle delay-line
 * modulation, 5 modes (Room, Hall, Plate, Shimmer +12 st, Convolution),
 * Freeze, and Auto-Ducker.
 */
class MultiReverbDevice : public NativeDeviceBase,
                          private juce::AudioProcessorValueTreeState::Listener {
public:
    enum class ReverbMode : int {
        Room        = 0,
        Hall        = 1,
        Plate       = 2,
        Shimmer     = 3,
        Convolution = 4
    };

    static constexpr int kNumFactoryIrs = 6;
    static constexpr int kIrEnvelopeBins = 128;

    MultiReverbDevice();
    ~MultiReverbDevice() override;

    std::string getDeviceId() const override { return "angeldaw.multi_reverb"; }
    std::string getDeviceDisplayName() const override { return "Multi Reverb"; }
    std::string getDeviceCategory() const override { return "Space & Delay"; }
    juce::Colour getAccentColour() const override;
    double getTailLengthSeconds() const override { return 15.0; }

    std::vector<FactoryPreset> getFactoryPresets() const override;

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // Convolution IR management (message thread)
    void loadFactoryIr(int index);
    bool loadCustomIrFile(const juce::File& file);
    std::string getCustomIrName() const;
    std::string getCustomIrPath() const;
    std::array<float, kIrEnvelopeBins> getIrEnvelopeSnapshot() const noexcept;

    // Lock-free telemetry for UI
    float getLastDuckGrDb() const noexcept { return lastDuckGrDb_.load(std::memory_order_relaxed); }

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    static float divisionIndexToBeats(int index) noexcept;

    void parameterChanged(const juce::String& parameterID, float newValue) override;
    void rebuildActiveIr();
    juce::AudioBuffer<float> generateFactoryIr(int index, double sampleRate) const;

    static constexpr int kNumFdnChannels = 8;
    static constexpr int kNumDiffusers   = 4;

    struct SimpleSvf {
        float ic1eq = 0.0f;
        float ic2eq = 0.0f;
        void reset() noexcept { ic1eq = 0.0f; ic2eq = 0.0f; }

        void process(float x, float g, float k, float& lp, float& hp) noexcept {
            const float a1 = 1.0f / (1.0f + g * (g + k));
            const float a2 = g * a1;
            const float a3 = g * a2;
            const float v3 = x - ic2eq;
            const float v1 = a1 * ic1eq + a2 * v3;
            const float v2 = ic2eq + a2 * ic1eq + a3 * v3;
            ic1eq = 2.0f * v1 - ic1eq;
            ic2eq = 2.0f * v2 - ic2eq;
            lp = v2;
            hp = x - k * v1 - v2;
        }
    };

    struct AllpassLine {
        std::vector<float> buf;
        int mask = 0;
        int writePos = 0;
        int delaySamples = 64;

        void allocate(int capacityPow2) {
            buf.assign(static_cast<size_t>(capacityPow2), 0.0f);
            mask = capacityPow2 - 1;
            writePos = 0;
        }
        void clear() noexcept {
            std::fill(buf.begin(), buf.end(), 0.0f);
            writePos = 0;
        }
        float process(float x, float coeff, int delayLen) noexcept {
            const int d = std::clamp(delayLen, 1, mask - 1);
            const int readPos = (writePos - d) & mask;
            const float delayed = buf[static_cast<size_t>(readPos)];
            const float v = x + coeff * delayed;
            buf[static_cast<size_t>(writePos)] = v;
            writePos = (writePos + 1) & mask;
            return delayed - coeff * v;
        }
    };

    struct DelayLine {
        std::vector<float> buf;
        int mask = 0;
        int writePos = 0;

        void allocate(int capacityPow2) {
            buf.assign(static_cast<size_t>(capacityPow2), 0.0f);
            mask = capacityPow2 - 1;
            writePos = 0;
        }
        void clear() noexcept {
            std::fill(buf.begin(), buf.end(), 0.0f);
            writePos = 0;
        }
        void write(float x) noexcept {
            buf[static_cast<size_t>(writePos)] = x;
            writePos = (writePos + 1) & mask;
        }
        float readLinear(float delaySamples) const noexcept {
            const float clamped = std::clamp(delaySamples, 1.0f, static_cast<float>(mask - 2));
            const int i0 = static_cast<int>(clamped);
            const float frac = clamped - static_cast<float>(i0);
            const int p0 = (writePos - 1 - i0) & mask;
            const int p1 = (writePos - 2 - i0) & mask;
            const float s0 = buf[static_cast<size_t>(p0)];
            const float s1 = buf[static_cast<size_t>(p1)];
            return s0 + frac * (s1 - s0);
        }
    };

    double sampleRate_ = 44100.0;
    int maxBlockSize_ = 512;

    // Pre-delay stereo lines (up to 2.0 s for tempo sync)
    DelayLine preDelayL_;
    DelayLine preDelayR_;

    // Input EQ
    SimpleSvf inHpL_, inHpR_;
    SimpleSvf inLpL_, inLpR_;

    // 4-stage all-pass input diffusers per channel
    std::array<AllpassLine, kNumDiffusers> diffusersL_;
    std::array<AllpassLine, kNumDiffusers> diffusersR_;

    // 8-channel FDN delay lines & damping states
    std::array<DelayLine, kNumFdnChannels> fdnLines_;
    std::array<float, kNumFdnChannels> fdnDampState_{};
    std::array<float, kNumFdnChannels> fdnLfoPhase_{};

    // +12 st Shimmer pitch shifter (dual-head granular buffer)
    DelayLine shimmerBufL_;
    DelayLine shimmerBufR_;
    float shimmerGrainPhase_ = 0.0f;
    float shimmerGrainSamples_ = 1984.0f;

    // Auto-ducker envelope follower + pre-allocated detector scratch for Convolution mode
    float duckEnv_ = 0.0f;
    float duckAttackCoeff_ = 0.0f;
    std::vector<float> convScDetL_;
    std::vector<float> convScDetR_;

    // Convolution engine & IR state
    juce::dsp::Convolution convolution_;
    juce::AudioBuffer<float> customIrBuffer_;
    double customIrSampleRate_ = 44100.0;
    std::string customIrPath_;
    bool hasCustomIr_ = false;
    std::array<std::atomic<float>, kIrEnvelopeBins> irEnvelope_{};

    // Raw & smoothed parameter handles
    std::atomic<float>* modeParam_ = nullptr;
    std::atomic<float>* freezeParam_ = nullptr;
    std::atomic<float>* preDelaySyncParam_ = nullptr;
    std::atomic<float>* preDelayDivParam_ = nullptr;

    SmoothedParamHandle* decaySmooth_ = nullptr;
    SmoothedParamHandle* preDelaySmooth_ = nullptr;
    SmoothedParamHandle* sizeSmooth_ = nullptr;
    SmoothedParamHandle* diffusionSmooth_ = nullptr;
    SmoothedParamHandle* modulationSmooth_ = nullptr;
    SmoothedParamHandle* lowCutSmooth_ = nullptr;
    SmoothedParamHandle* highCutSmooth_ = nullptr;
    SmoothedParamHandle* widthSmooth_ = nullptr;
    SmoothedParamHandle* shimmerSmooth_ = nullptr;
    SmoothedParamHandle* duckAmountSmooth_ = nullptr;
    SmoothedParamHandle* duckReleaseSmooth_ = nullptr;

    std::atomic<float> lastDuckGrDb_{0.0f};
};

} // namespace angeldaw
