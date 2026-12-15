#include "OttMultibandDevice.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kButterworthQ = 0.7071067811865476;
} // namespace

void OttMultibandDevice::Biquad::setButterworthLP(double fs, float freqHz) noexcept {
    const double safeFs = std::max(8000.0, fs);
    const double f = std::clamp(static_cast<double>(freqHz), 20.0, safeFs * 0.45);
    const double w0 = 2.0 * kPi * f / safeFs;
    const double cosW0 = std::cos(w0);
    const double alpha = std::sin(w0) / (2.0 * kButterworthQ);
    const double invA0 = 1.0 / (1.0 + alpha);

    b0 = static_cast<float>(((1.0 - cosW0) * 0.5) * invA0);
    b1 = static_cast<float>((1.0 - cosW0) * invA0);
    b2 = b0;
    a1 = static_cast<float>((-2.0 * cosW0) * invA0);
    a2 = static_cast<float>((1.0 - alpha) * invA0);
}

void OttMultibandDevice::Biquad::setButterworthHP(double fs, float freqHz) noexcept {
    const double safeFs = std::max(8000.0, fs);
    const double f = std::clamp(static_cast<double>(freqHz), 20.0, safeFs * 0.45);
    const double w0 = 2.0 * kPi * f / safeFs;
    const double cosW0 = std::cos(w0);
    const double alpha = std::sin(w0) / (2.0 * kButterworthQ);
    const double invA0 = 1.0 / (1.0 + alpha);

    b0 = static_cast<float>(((1.0 + cosW0) * 0.5) * invA0);
    b1 = static_cast<float>(-(1.0 + cosW0) * invA0);
    b2 = b0;
    a1 = static_cast<float>((-2.0 * cosW0) * invA0);
    a2 = static_cast<float>((1.0 - alpha) * invA0);
}

void OttMultibandDevice::Biquad::setAllpass2(double fs, float freqHz) noexcept {
    const double safeFs = std::max(8000.0, fs);
    const double f = std::clamp(static_cast<double>(freqHz), 20.0, safeFs * 0.45);
    const double w0 = 2.0 * kPi * f / safeFs;
    const double cosW0 = std::cos(w0);
    const double alpha = std::sin(w0) / (2.0 * kButterworthQ);
    const double invA0 = 1.0 / (1.0 + alpha);

    b0 = static_cast<float>((1.0 - alpha) * invA0);
    b1 = static_cast<float>((-2.0 * cosW0) * invA0);
    b2 = static_cast<float>((1.0 + alpha) * invA0);
    a1 = b1;
    a2 = b0;
}

juce::AudioProcessorValueTreeState::ParameterLayout OttMultibandDevice::createLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // Global macros
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"depth", 1}, "Depth",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 45.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"time", 1}, "Time",
        juce::NormalisableRange<float>(10.0f, 1000.0f, 1.0f, 0.4f), 100.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"up_amount", 1}, "Upward Amt",
        juce::NormalisableRange<float>(0.0f, 200.0f, 1.0f), 100.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"down_amount", 1}, "Downward Amt",
        juce::NormalisableRange<float>(0.0f, 200.0f, 1.0f), 100.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"in_gain", 1}, "In Gain",
        juce::NormalisableRange<float>(-18.0f, 18.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"out_gain", 1}, "Out Gain",
        juce::NormalisableRange<float>(-18.0f, 18.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    // Crossovers
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"xover_low_mid", 1}, "Low/Mid",
        juce::NormalisableRange<float>(30.0f, 500.0f, 1.0f, 0.45f), 88.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"xover_mid_high", 1}, "Mid/High",
        juce::NormalisableRange<float>(800.0f, 10000.0f, 10.0f, 0.45f), 2500.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    // Per-band parameters: Low, Mid, High
    auto addBandParams = [&layout](const juce::String& prefix, const juce::String& label,
                                   float defUp, float defDown) {
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{prefix + "_up_thresh", 1}, label + " Up Thresh",
            juce::NormalisableRange<float>(-60.0f, -12.0f, 0.2f), defUp,
            juce::AudioParameterFloatAttributes().withLabel("dB")));

        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{prefix + "_down_thresh", 1}, label + " Down Thresh",
            juce::NormalisableRange<float>(-40.0f, 0.0f, 0.2f), defDown,
            juce::AudioParameterFloatAttributes().withLabel("dB")));

        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{prefix + "_gain", 1}, label + " Gain",
            juce::NormalisableRange<float>(-18.0f, 18.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel("dB")));

        layout.add(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID{prefix + "_solo", 1}, label + " Solo", false));

        layout.add(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID{prefix + "_mute", 1}, label + " Mute", false));
    };

    addBandParams("low", "Low", -40.0f, -12.0f);
    addBandParams("mid", "Mid", -38.0f, -10.0f);
    addBandParams("high", "High", -36.0f, -10.0f);

    return layout;
}

OttMultibandDevice::OttMultibandDevice()
    : NativeDeviceBase(createLayout(), /*hasSidechainBus=*/false, /*useBaseMixAndOutput=*/false) {
    depthParam_ = registerSmoothedParam("depth", 0.015);
    inGainParam_ = registerSmoothedParam("in_gain", 0.015);
    outGainParam_ = registerSmoothedParam("out_gain", 0.015);
}

void OttMultibandDevice::prepareNative(double /*sampleRate*/, int /*maxBlockSize*/) {
    lastLowMidHz_ = -1.0f;
    lastMidHighHz_ = -1.0f;
}

void OttMultibandDevice::resetNative() {
    for (auto& ch : xover_) ch.reset();
    bandEnv_.fill(0.0f);
    lowBandRmsSq_ = 0.0f;
    bandGainLin_.fill(1.0f);
    bandActiveGain_.fill(1.0f);
    for (int b = 0; b < NumBands; ++b) {
        bandUpBoostDb_[static_cast<size_t>(b)].store(0.0f, std::memory_order_relaxed);
        bandDownCutDb_[static_cast<size_t>(b)].store(0.0f, std::memory_order_relaxed);
        bandLevelDb_[static_cast<size_t>(b)].store(-90.0f, std::memory_order_relaxed);
    }
    setGainReductionDb(0.0f);
}

void OttMultibandDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                            juce::MidiBuffer& /*midiMessages*/,
                                            const MusicalContext& ctx) {
    const int numSamples = buffer.getNumSamples();
    const int numCh = std::min(2, buffer.getNumChannels());
    if (numSamples <= 0 || numCh <= 0) return;

    const double sr = std::max(8000.0, ctx.sampleRate);

    float lowMidHz = std::clamp(getParamValue("xover_low_mid", 88.0f), 30.0f, 500.0f);
    float midHighHz = std::clamp(getParamValue("xover_mid_high", 2500.0f), 800.0f, 10000.0f);
    if (midHighHz < lowMidHz + 100.0f) {
        midHighHz = lowMidHz + 100.0f;
    }

    if (std::abs(lowMidHz - lastLowMidHz_) > 0.5f || std::abs(midHighHz - lastMidHighHz_) > 1.0f) {
        xover_[0].updateCoeffs(sr, lowMidHz, midHighHz);
        xover_[1].updateCoeffs(sr, lowMidHz, midHighHz);
        lastLowMidHz_ = lowMidHz;
        lastMidHighHz_ = midHighHz;
    }

    const float timeScale = std::clamp(getParamValue("time", 100.0f) * 0.01f, 0.1f, 10.0f);
    const float upAmt = std::clamp(getParamValue("up_amount", 100.0f) * 0.01f, 0.0f, 2.0f);
    const float downAmt = std::clamp(getParamValue("down_amount", 100.0f) * 0.01f, 0.0f, 2.0f);

    struct BandCfg {
        float upThresh;
        float downThresh;
        float outGainLin;
        bool solo;
        bool mute;
    };

    const std::array<BandCfg, NumBands> cfg = {{
        {
            getParamValue("low_up_thresh", -40.0f),
            getParamValue("low_down_thresh", -12.0f),
            std::pow(10.0f, getParamValue("low_gain", 0.0f) / 20.0f),
            getParamValue("low_solo", 0.0f) > 0.5f,
            getParamValue("low_mute", 0.0f) > 0.5f
        },
        {
            getParamValue("mid_up_thresh", -38.0f),
            getParamValue("mid_down_thresh", -10.0f),
            std::pow(10.0f, getParamValue("mid_gain", 0.0f) / 20.0f),
            getParamValue("mid_solo", 0.0f) > 0.5f,
            getParamValue("mid_mute", 0.0f) > 0.5f
        },
        {
            getParamValue("high_up_thresh", -36.0f),
            getParamValue("high_down_thresh", -10.0f),
            std::pow(10.0f, getParamValue("high_gain", 0.0f) / 20.0f),
            getParamValue("high_solo", 0.0f) > 0.5f,
            getParamValue("high_mute", 0.0f) > 0.5f
        }
    }};

    const bool anySolo = cfg[0].solo || cfg[1].solo || cfg[2].solo;
    const std::array<bool, NumBands> bandActive = {{
        !cfg[0].mute && (!anySolo || cfg[0].solo),
        !cfg[1].mute && (!anySolo || cfg[1].solo),
        !cfg[2].mute && (!anySolo || cfg[2].solo)
    }};

    // Base attack/release per band (Low slower, High faster), scaled by Time%
    const std::array<float, NumBands> attMs = { 18.0f * timeScale, 8.0f * timeScale, 3.0f * timeScale };
    const std::array<float, NumBands> relMs = { 160.0f * timeScale, 90.0f * timeScale, 55.0f * timeScale };

    std::array<float, NumBands> attCoeff{};
    std::array<float, NumBands> relCoeff{};
    for (int b = 0; b < NumBands; ++b) {
        attCoeff[static_cast<size_t>(b)] = 1.0f - std::exp(-1.0f / static_cast<float>(std::max(0.0005, attMs[static_cast<size_t>(b)] * 0.001) * sr));
        relCoeff[static_cast<size_t>(b)] = 1.0f - std::exp(-1.0f / static_cast<float>(std::max(0.005, relMs[static_cast<size_t>(b)] * 0.001) * sr));
    }

    float* chL = buffer.getWritePointer(0);
    float* chR = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;

    std::array<float, NumBands> maxUpBoost = {0.0f, 0.0f, 0.0f};
    std::array<float, NumBands> maxDownCut = {0.0f, 0.0f, 0.0f};
    std::array<float, NumBands> maxBandDb = {-90.0f, -90.0f, -90.0f};

    const float lowRmsAlpha = 1.0f - std::exp(-1.0f / static_cast<float>(0.012 * sr));
    const float bandSmoothCoeff = 1.0f - std::exp(-1.0f / static_cast<float>(0.012 * sr));

    auto softCeiling = [](float x) noexcept -> float {
        const float ax = std::abs(x);
        if (ax <= 1.0f) return x;
        return std::copysign(1.0f + 0.4125f * std::tanh((ax - 1.0f) / 0.4125f), x);
    };

    for (int i = 0; i < numSamples; ++i) {
        const float depth = std::clamp(depthParam_->getNext() * 0.01f, 0.0f, 1.0f);
        const float inGainLin = std::pow(10.0f, inGainParam_->getNext() / 20.0f);
        const float outGainLin = std::pow(10.0f, outGainParam_->getNext() / 20.0f);

        const float dryL = chL[i] * inGainLin;
        const float dryR = (chR ? chR[i] : chL[i]) * inGainLin;

        std::array<float, NumBands> bandL{};
        std::array<float, NumBands> bandR{};
        xover_[0].split(dryL, bandL[0], bandL[1], bandL[2]);
        xover_[1].split(dryR, bandR[0], bandR[1], bandR[2]);

        float wetL = 0.0f;
        float wetR = 0.0f;

        for (int b = 0; b < NumBands; ++b) {
            const size_t idx = static_cast<size_t>(b);
            bandGainLin_[idx] += bandSmoothCoeff * (cfg[idx].outGainLin - bandGainLin_[idx]);
            const float targetActive = bandActive[idx] ? 1.0f : 0.0f;
            bandActiveGain_[idx] += bandSmoothCoeff * (targetActive - bandActiveGain_[idx]);

            float det = std::max(std::abs(bandL[idx]), std::abs(bandR[idx]));
            if (b == 0) {
                const float sq = 0.5f * (bandL[0] * bandL[0] + bandR[0] * bandR[0]);
                lowBandRmsSq_ += lowRmsAlpha * (sq - lowBandRmsSq_);
                det = 0.5f * det + 0.5f * std::sqrt(std::max(0.0f, lowBandRmsSq_));
            }
            const float coeff = (det > bandEnv_[idx]) ? attCoeff[idx] : relCoeff[idx];
            bandEnv_[idx] += coeff * (det - bandEnv_[idx]);

            const float envDb = 20.0f * std::log10(std::max(bandEnv_[idx], 1e-6f));
            maxBandDb[idx] = std::max(maxBandDb[idx], envDb);

            // Soft-knee (4 dB) Downward compression (4:1 ratio scaled by downAmt)
            constexpr float kHalfKnee = 2.0f;
            float downCutDb = 0.0f;
            const float downDiff = envDb - cfg[idx].downThresh;
            if (downDiff > -kHalfKnee) {
                const float effOver = (downDiff >= kHalfKnee)
                    ? downDiff
                    : ((downDiff + kHalfKnee) * (downDiff + kHalfKnee) / (4.0f * kHalfKnee));
                downCutDb = std::clamp(effOver * 0.75f * downAmt, 0.0f, 36.0f);
            }

            // Soft-knee (4 dB) Upward compression (3.5:1 ratio scaled by upAmt, gated -72..-64 dB)
            float upBoostDb = 0.0f;
            const float upDiff = cfg[idx].upThresh - envDb;
            if (upDiff > -kHalfKnee && envDb > -72.0f) {
                const float gate = std::clamp((envDb + 72.0f) / 8.0f, 0.0f, 1.0f);
                const float effUnder = (upDiff >= kHalfKnee)
                    ? upDiff
                    : ((upDiff + kHalfKnee) * (upDiff + kHalfKnee) / (4.0f * kHalfKnee));
                upBoostDb = std::clamp(effUnder * 0.71f * upAmt * gate, 0.0f, 24.0f);
            }

            maxUpBoost[idx] = std::max(maxUpBoost[idx], upBoostDb);
            maxDownCut[idx] = std::max(maxDownCut[idx], downCutDb);

            const float totalBandGain = std::pow(10.0f, (upBoostDb - downCutDb) / 20.0f)
                                      * bandGainLin_[idx] * bandActiveGain_[idx];
            wetL += bandL[idx] * totalBandGain;
            wetR += bandR[idx] * totalBandGain;
        }

        // Phase-aligned dry sum eliminates LR4+AP2 crossover phase cancellation in parallel depth blend
        const float dryAlignedL = bandL[0] + bandL[1] + bandL[2];
        const float dryAlignedR = bandR[0] + bandR[1] + bandR[2];

        const float outL = softCeiling((dryAlignedL * (1.0f - depth) + wetL * depth) * outGainLin);
        chL[i] = std::isfinite(outL) ? outL : 0.0f;
        if (chR) {
            const float outR = softCeiling((dryAlignedR * (1.0f - depth) + wetR * depth) * outGainLin);
            chR[i] = std::isfinite(outR) ? outR : 0.0f;
        }
    }

    float overallDownGr = 0.0f;
    for (int b = 0; b < NumBands; ++b) {
        const size_t idx = static_cast<size_t>(b);
        bandUpBoostDb_[idx].store(maxUpBoost[idx], std::memory_order_relaxed);
        bandDownCutDb_[idx].store(maxDownCut[idx], std::memory_order_relaxed);
        bandLevelDb_[idx].store(maxBandDb[idx], std::memory_order_relaxed);
        overallDownGr = std::max(overallDownGr, maxDownCut[idx]);
    }
    setGainReductionDb(overallDownGr);
}

std::vector<NativeDeviceBase::FactoryPreset> OttMultibandDevice::getFactoryPresets() const {
    return {
        {"Classic OTT 40%", {
            {"depth", 40.0f}, {"time", 100.0f}, {"up_amount", 100.0f}, {"down_amount", 100.0f},
            {"in_gain", 0.0f}, {"out_gain", 0.0f}, {"xover_low_mid", 88.0f}, {"xover_mid_high", 2500.0f},
            {"low_up_thresh", -40.0f}, {"low_down_thresh", -12.0f}, {"low_gain", 0.0f}, {"low_solo", 0.0f}, {"low_mute", 0.0f},
            {"mid_up_thresh", -38.0f}, {"mid_down_thresh", -10.0f}, {"mid_gain", 0.0f}, {"mid_solo", 0.0f}, {"mid_mute", 0.0f},
            {"high_up_thresh", -36.0f}, {"high_down_thresh", -10.0f}, {"high_gain", 0.0f}, {"high_solo", 0.0f}, {"high_mute", 0.0f}
        }},
        {"Drum Parallel Pop", {
            {"depth", 55.0f}, {"time", 60.0f}, {"up_amount", 130.0f}, {"down_amount", 120.0f},
            {"in_gain", 1.5f}, {"out_gain", -1.5f}, {"xover_low_mid", 100.0f}, {"xover_mid_high", 3200.0f},
            {"low_up_thresh", -38.0f}, {"low_down_thresh", -14.0f}, {"low_gain", 1.5f}, {"low_solo", 0.0f}, {"low_mute", 0.0f},
            {"mid_up_thresh", -40.0f}, {"mid_down_thresh", -12.0f}, {"mid_gain", 0.0f}, {"mid_solo", 0.0f}, {"mid_mute", 0.0f},
            {"high_up_thresh", -34.0f}, {"high_down_thresh", -12.0f}, {"high_gain", 2.0f}, {"high_solo", 0.0f}, {"high_mute", 0.0f}
        }},
        {"Vocal Presence Lift", {
            {"depth", 35.0f}, {"time", 140.0f}, {"up_amount", 110.0f}, {"down_amount", 85.0f},
            {"in_gain", 0.0f}, {"out_gain", 0.0f}, {"xover_low_mid", 140.0f}, {"xover_mid_high", 2800.0f},
            {"low_up_thresh", -44.0f}, {"low_down_thresh", -16.0f}, {"low_gain", -1.5f}, {"low_solo", 0.0f}, {"low_mute", 0.0f},
            {"mid_up_thresh", -36.0f}, {"mid_down_thresh", -12.0f}, {"mid_gain", 1.0f}, {"mid_solo", 0.0f}, {"mid_mute", 0.0f},
            {"high_up_thresh", -34.0f}, {"high_down_thresh", -14.0f}, {"high_gain", 2.0f}, {"high_solo", 0.0f}, {"high_mute", 0.0f}
        }},
        {"Synth Hyper-Glue", {
            {"depth", 75.0f}, {"time", 85.0f}, {"up_amount", 150.0f}, {"down_amount", 135.0f},
            {"in_gain", 2.0f}, {"out_gain", -2.0f}, {"xover_low_mid", 90.0f}, {"xover_mid_high", 2400.0f},
            {"low_up_thresh", -36.0f}, {"low_down_thresh", -10.0f}, {"low_gain", 0.5f}, {"low_solo", 0.0f}, {"low_mute", 0.0f},
            {"mid_up_thresh", -34.0f}, {"mid_down_thresh", -8.0f}, {"mid_gain", 0.5f}, {"mid_solo", 0.0f}, {"mid_mute", 0.0f},
            {"high_up_thresh", -32.0f}, {"high_down_thresh", -8.0f}, {"high_gain", 1.5f}, {"high_solo", 0.0f}, {"high_mute", 0.0f}
        }},
        {"Master Polish", {
            {"depth", 20.0f}, {"time", 220.0f}, {"up_amount", 65.0f}, {"down_amount", 70.0f},
            {"in_gain", 0.0f}, {"out_gain", 0.0f}, {"xover_low_mid", 85.0f}, {"xover_mid_high", 2600.0f},
            {"low_up_thresh", -42.0f}, {"low_down_thresh", -14.0f}, {"low_gain", 0.0f}, {"low_solo", 0.0f}, {"low_mute", 0.0f},
            {"mid_up_thresh", -40.0f}, {"mid_down_thresh", -12.0f}, {"mid_gain", 0.0f}, {"mid_solo", 0.0f}, {"mid_mute", 0.0f},
            {"high_up_thresh", -38.0f}, {"high_down_thresh", -12.0f}, {"high_gain", 0.5f}, {"high_solo", 0.0f}, {"high_mute", 0.0f}
        }}
    };
}

} // namespace angeldaw
