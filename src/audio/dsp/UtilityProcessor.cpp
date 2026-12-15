#include "UtilityProcessor.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

void UtilityProcessor::prepare(double sampleRate, int maxBlockSize) noexcept {
    sampleRate_ = std::max(8000.0, sampleRate);
    smoothedGain_.reset(sampleRate_, 0.015);
    smoothedWidth_.reset(sampleRate_, 0.015);
    smoothedMidSide_.reset(sampleRate_, 0.015);
    smoothedPan_.reset(sampleRate_, 0.015);

    juce::dsp::ProcessSpec stereoSpec;
    stereoSpec.sampleRate = sampleRate_;
    stereoSpec.maximumBlockSize = static_cast<juce::uint32>(std::max(1, maxBlockSize));
    stereoSpec.numChannels = 2;

    lrLowpass_.prepare(stereoSpec);
    lrLowpass_.setType(juce::dsp::LinkwitzRileyFilterType::lowpass);
    lrHighpass_.prepare(stereoSpec);
    lrHighpass_.setType(juce::dsp::LinkwitzRileyFilterType::highpass);

    juce::dsp::ProcessSpec monoSpec = stereoSpec;
    monoSpec.numChannels = 1;
    dcL_.prepare(monoSpec);
    dcR_.prepare(monoSpec);
    auto dcCoeffs = juce::dsp::IIR::Coefficients<float>::makeHighPass(sampleRate_, 10.0f, 0.70710678f);
    dcL_.coefficients = dcCoeffs;
    dcR_.coefficients = dcCoeffs;

    lastCrossoverHz_ = -1.0f;
    updateCrossover(bassMonoFreqHz_.load(std::memory_order_relaxed));
    reset();
}

void UtilityProcessor::reset() noexcept {
    lrLowpass_.reset();
    lrHighpass_.reset();
    dcL_.reset();
    dcR_.reset();
}

void UtilityProcessor::updateCrossover(float freqHz) noexcept {
    const float clamped = std::clamp(freqHz, 50.0f, std::min(500.0f, static_cast<float>(sampleRate_ * 0.45)));
    if (std::abs(clamped - lastCrossoverHz_) < 0.1f) return;
    lastCrossoverHz_ = clamped;
    lrLowpass_.setCutoffFrequency(clamped);
    lrHighpass_.setCutoffFrequency(clamped);
}

void UtilityProcessor::setParameters(const UtilityParameters& params) noexcept {
    gainDb_.store(std::clamp(params.gainDb, -100.0f, 35.0f), std::memory_order_relaxed);
    widthPercent_.store(std::clamp(params.widthPercent, 0.0f, 400.0f), std::memory_order_relaxed);
    mono_.store(params.mono, std::memory_order_relaxed);
    bassMonoEnabled_.store(params.bassMonoEnabled, std::memory_order_relaxed);
    bassMonoFreqHz_.store(std::clamp(params.bassMonoFreqHz, 50.0f, 500.0f), std::memory_order_relaxed);
    bassMonoListening_.store(params.bassMonoListening, std::memory_order_relaxed);
    invertPhaseL_.store(params.invertPhaseL, std::memory_order_relaxed);
    invertPhaseR_.store(params.invertPhaseR, std::memory_order_relaxed);
    pan_.store(std::clamp(params.pan, -1.0f, 1.0f), std::memory_order_relaxed);
    channelMode_.store(static_cast<int>(params.channelMode), std::memory_order_relaxed);
    stereoMode_.store(static_cast<int>(params.stereoMode), std::memory_order_relaxed);
    midSidePercent_.store(std::clamp(params.midSidePercent, -100.0f, 100.0f), std::memory_order_relaxed);
    dcFilterEnabled_.store(params.dcFilterEnabled, std::memory_order_relaxed);
    mute_.store(params.mute, std::memory_order_relaxed);
}

UtilityParameters UtilityProcessor::getParameters() const noexcept {
    UtilityParameters p;
    p.gainDb = gainDb_.load(std::memory_order_relaxed);
    p.widthPercent = widthPercent_.load(std::memory_order_relaxed);
    p.mono = mono_.load(std::memory_order_relaxed);
    p.bassMonoEnabled = bassMonoEnabled_.load(std::memory_order_relaxed);
    p.bassMonoFreqHz = bassMonoFreqHz_.load(std::memory_order_relaxed);
    p.bassMonoListening = bassMonoListening_.load(std::memory_order_relaxed);
    p.invertPhaseL = invertPhaseL_.load(std::memory_order_relaxed);
    p.invertPhaseR = invertPhaseR_.load(std::memory_order_relaxed);
    p.pan = pan_.load(std::memory_order_relaxed);
    p.channelMode = static_cast<UtilityChannelMode>(std::clamp(channelMode_.load(std::memory_order_relaxed), 0, 3));
    p.stereoMode = static_cast<UtilityStereoMode>(std::clamp(stereoMode_.load(std::memory_order_relaxed), 0, 1));
    p.midSidePercent = midSidePercent_.load(std::memory_order_relaxed);
    p.dcFilterEnabled = dcFilterEnabled_.load(std::memory_order_relaxed);
    p.mute = mute_.load(std::memory_order_relaxed);
    return p;
}

void UtilityProcessor::setParameterNormalized(int paramIndex, float normalizedValue) noexcept {
    const float t = std::clamp(normalizedValue, 0.0f, 1.0f);
    switch (paramIndex) {
        case kGainDb:            gainDb_.store(-60.0f + t * 95.0f, std::memory_order_relaxed); break;
        case kWidthPercent:      widthPercent_.store(t * 400.0f, std::memory_order_relaxed); break;
        case kMidSidePercent:    midSidePercent_.store(-100.0f + t * 200.0f, std::memory_order_relaxed); break;
        case kPan:               pan_.store(-1.0f + t * 2.0f, std::memory_order_relaxed); break;
        case kBassMonoFreqHz:    bassMonoFreqHz_.store(50.0f + t * 450.0f, std::memory_order_relaxed); break;
        case kMono:              mono_.store(t >= 0.5f, std::memory_order_relaxed); break;
        case kBassMonoEnabled:   bassMonoEnabled_.store(t >= 0.5f, std::memory_order_relaxed); break;
        case kBassMonoListening: bassMonoListening_.store(t >= 0.5f, std::memory_order_relaxed); break;
        case kInvertPhaseL:      invertPhaseL_.store(t >= 0.5f, std::memory_order_relaxed); break;
        case kInvertPhaseR:      invertPhaseR_.store(t >= 0.5f, std::memory_order_relaxed); break;
        case kDcFilterEnabled:   dcFilterEnabled_.store(t >= 0.5f, std::memory_order_relaxed); break;
        case kMute:              mute_.store(t >= 0.5f, std::memory_order_relaxed); break;
        case kChannelMode:       channelMode_.store(static_cast<int>(std::round(t * 3.0f)), std::memory_order_relaxed); break;
        case kStereoMode:        stereoMode_.store(t >= 0.5f ? 1 : 0, std::memory_order_relaxed); break;
        default: break;
    }
}

const char* UtilityProcessor::getParameterName(int paramIndex) noexcept {
    switch (paramIndex) {
        case kGainDb:            return "Utility Gain (dB)";
        case kWidthPercent:      return "Utility Width (%)";
        case kMidSidePercent:    return "Utility Mid/Side (%)";
        case kPan:               return "Utility Pan";
        case kBassMonoFreqHz:    return "Utility Bass Mono Freq";
        case kMono:              return "Utility Mono";
        case kBassMonoEnabled:   return "Utility Bass Mono";
        case kBassMonoListening: return "Utility Bass Listen";
        case kInvertPhaseL:      return "Utility Phase L";
        case kInvertPhaseR:      return "Utility Phase R";
        case kDcFilterEnabled:   return "Utility DC Filter";
        case kMute:              return "Utility Mute";
        case kChannelMode:       return "Utility Channel Mode";
        case kStereoMode:        return "Utility Stereo Mode";
        default:                 return "Utility Param";
    }
}

std::pair<float, float> UtilityProcessor::getParameterRange(int paramIndex) noexcept {
    switch (paramIndex) {
        case kGainDb:         return { -60.0f, 35.0f };
        case kWidthPercent:   return { 0.0f, 400.0f };
        case kMidSidePercent: return { -100.0f, 100.0f };
        case kPan:            return { -1.0f, 1.0f };
        case kBassMonoFreqHz: return { 50.0f, 500.0f };
        default:              return { 0.0f, 1.0f };
    }
}

void UtilityProcessor::processBlock(juce::AudioBuffer<float>& buffer, int numSamples) noexcept {
    const int n = std::min(numSamples, buffer.getNumSamples());
    if (n <= 0 || buffer.getNumChannels() == 0) return;

    const bool isMuted = mute_.load(std::memory_order_relaxed);
    if (isMuted) {
        buffer.clear(0, n);
        return;
    }

    const float db = gainDb_.load(std::memory_order_relaxed);
    const float targetGain = (db <= -99.5f) ? 0.0f : std::pow(10.0f, db / 20.0f);
    const bool isMono = mono_.load(std::memory_order_relaxed);
    const auto chanMode = static_cast<UtilityChannelMode>(std::clamp(channelMode_.load(std::memory_order_relaxed), 0, 3));
    const auto stMode = static_cast<UtilityStereoMode>(std::clamp(stereoMode_.load(std::memory_order_relaxed), 0, 1));
    const float targetWidth = isMono ? 0.0f : (widthPercent_.load(std::memory_order_relaxed) / 100.0f);
    const float targetMs = midSidePercent_.load(std::memory_order_relaxed) / 100.0f; // -1..+1
    const bool bassMono = bassMonoEnabled_.load(std::memory_order_relaxed);
    const float bassHz = bassMonoFreqHz_.load(std::memory_order_relaxed);
    const bool bassListen = bassMonoListening_.load(std::memory_order_relaxed);
    const float invL = invertPhaseL_.load(std::memory_order_relaxed) ? -1.0f : 1.0f;
    const float invR = invertPhaseR_.load(std::memory_order_relaxed) ? -1.0f : 1.0f;
    const float targetPan = pan_.load(std::memory_order_relaxed);
    const bool useDc = dcFilterEnabled_.load(std::memory_order_relaxed);

    smoothedGain_.setTargetValue(targetGain);
    smoothedWidth_.setTargetValue(targetWidth);
    smoothedMidSide_.setTargetValue(targetMs);
    smoothedPan_.setTargetValue(targetPan);

    if (bassMono) {
        updateCrossover(bassHz);
    }

    if (buffer.getNumChannels() == 1) {
        float* ch0 = buffer.getWritePointer(0);
        for (int i = 0; i < n; ++i) {
            float s = ch0[i] * invL;
            if (useDc) s = dcL_.processSample(s);
            ch0[i] = s * smoothedGain_.getNextValue();
        }
        return;
    }

    float* left = buffer.getWritePointer(0);
    float* right = buffer.getWritePointer(1);

    for (int i = 0; i < n; ++i) {
        float inL = left[i] * invL;
        float inR = right[i] * invR;

        if (useDc) {
            inL = dcL_.processSample(inL);
            inR = dcR_.processSample(inR);
        }

        // Channel mode routing (Left / Stereo / Right / Swap)
        float l = inL;
        float r = inR;
        switch (chanMode) {
            case UtilityChannelMode::Left:   r = inL; break;
            case UtilityChannelMode::Right:  l = inR; break;
            case UtilityChannelMode::Swap:   l = inR; r = inL; break;
            case UtilityChannelMode::Stereo:
            default: break;
        }

        const float width = smoothedWidth_.getNextValue();
        const float msBal = smoothedMidSide_.getNextValue();
        const float gain = smoothedGain_.getNextValue();
        const float pan = smoothedPan_.getNextValue();

        // Bass Mono using 4th-order Linkwitz-Riley crossover
        if (bassMono) {
            const float lowL = lrLowpass_.processSample(0, l);
            const float lowR = lrLowpass_.processSample(1, r);
            const float lowMono = 0.5f * (lowL + lowR);

            if (bassListen) {
                l = lowMono;
                r = lowMono;
            } else {
                const float highL = lrHighpass_.processSample(0, l);
                const float highR = lrHighpass_.processSample(1, r);
                const float highMid = 0.5f * (highL + highR);
                const float highSide = 0.5f * (highL - highR);

                if (isMono) {
                    l = lowMono + highMid;
                    r = lowMono + highMid;
                } else if (stMode == UtilityStereoMode::MidSide) {
                    const float midGain = (msBal <= 0.0f) ? 1.0f : (1.0f - msBal);
                    const float sideGain = (msBal >= 0.0f) ? 1.0f : (1.0f + msBal);
                    l = lowMono + (highMid * midGain + highSide * sideGain);
                    r = lowMono + (highMid * midGain - highSide * sideGain);
                } else {
                    const float scaledSide = highSide * width;
                    l = lowMono + (highMid + scaledSide);
                    r = lowMono + (highMid - scaledSide);
                }
            }
        } else {
            const float mid = 0.5f * (l + r);
            const float side = 0.5f * (l - r);
            if (isMono) {
                l = mid;
                r = mid;
            } else if (stMode == UtilityStereoMode::MidSide) {
                const float midGain = (msBal <= 0.0f) ? 1.0f : (1.0f - msBal);
                const float sideGain = (msBal >= 0.0f) ? 1.0f : (1.0f + msBal);
                l = mid * midGain + side * sideGain;
                r = mid * midGain - side * sideGain;
            } else {
                const float scaledSide = side * width;
                l = mid + scaledSide;
                r = mid - scaledSide;
            }
        }

        // Equal-power stereo panner
        const float angle = (pan + 1.0f) * 0.25f * juce::MathConstants<float>::pi;
        const float panL = std::cos(angle) * juce::MathConstants<float>::sqrt2;
        const float panR = std::sin(angle) * juce::MathConstants<float>::sqrt2;

        left[i] = l * panL * gain;
        right[i] = r * panR * gain;
    }
}

} // namespace angeldaw
