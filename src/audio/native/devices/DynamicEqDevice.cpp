#include "DynamicEqDevice.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace angeldaw {

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr double kPiD = 3.14159265358979323846;

const juce::StringArray kBandTypeChoices{
    "Bell",
    "Low Shelf",
    "High Shelf",
    "Low Cut 12",
    "Low Cut 24",
    "Low Cut 48",
    "High Cut 12",
    "High Cut 24",
    "High Cut 48",
    "Notch",
    "Band Pass"
};

const juce::StringArray kChannelModeChoices{
    "Stereo",
    "Mid",
    "Side",
    "Left",
    "Right"
};

constexpr std::array<float, DynamicEqDevice::kNumBands> kDefaultBandFreqs{
    60.0f, 160.0f, 400.0f, 1000.0f, 2500.0f, 6000.0f, 10000.0f, 16000.0f
};
} // namespace

juce::String DynamicEqDevice::bandParamId(int band, const char* suffix) {
    return "b" + juce::String(band) + "_" + suffix;
}

juce::AudioProcessorValueTreeState::ParameterLayout DynamicEqDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    for (int i = 0; i < kNumBands; ++i) {
        const juce::String prefix = "Band " + juce::String(i + 1) + " ";
        const bool defaultEnabled = (i < 4);

        layout.add(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID{bandParamId(i, "enabled"), 1},
            prefix + "Enabled",
            defaultEnabled));

        layout.add(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID{bandParamId(i, "type"), 1},
            prefix + "Type",
            kBandTypeChoices,
            0)); // Bell

        juce::NormalisableRange<float> freqRange(20.0f, 20000.0f, 0.1f);
        freqRange.setSkewForCentre(1000.0f);
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{bandParamId(i, "freq"), 1},
            prefix + "Freq",
            freqRange,
            kDefaultBandFreqs[static_cast<size_t>(i)],
            juce::AudioParameterFloatAttributes().withLabel("Hz")));

        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{bandParamId(i, "gain"), 1},
            prefix + "Gain",
            juce::NormalisableRange<float>(-24.0f, 24.0f, 0.05f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel("dB")));

        juce::NormalisableRange<float> qRange(0.1f, 18.0f, 0.01f);
        qRange.setSkewForCentre(1.0f);
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{bandParamId(i, "q"), 1},
            prefix + "Q",
            qRange,
            1.0f));

        layout.add(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID{bandParamId(i, "dyn_enable"), 1},
            prefix + "Dyn Enable",
            false));

        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{bandParamId(i, "dyn_thresh"), 1},
            prefix + "Dyn Thresh",
            juce::NormalisableRange<float>(-60.0f, 0.0f, 0.1f),
            -18.0f,
            juce::AudioParameterFloatAttributes().withLabel("dB")));

        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{bandParamId(i, "dyn_range"), 1},
            prefix + "Dyn Range",
            juce::NormalisableRange<float>(-24.0f, 24.0f, 0.1f),
            -6.0f,
            juce::AudioParameterFloatAttributes().withLabel("dB")));

        juce::NormalisableRange<float> attRange(0.5f, 100.0f, 0.1f);
        attRange.setSkewForCentre(10.0f);
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{bandParamId(i, "attack"), 1},
            prefix + "Attack",
            attRange,
            10.0f,
            juce::AudioParameterFloatAttributes().withLabel("ms")));

        juce::NormalisableRange<float> relRange(10.0f, 500.0f, 0.5f);
        relRange.setSkewForCentre(80.0f);
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{bandParamId(i, "release"), 1},
            prefix + "Release",
            relRange,
            100.0f,
            juce::AudioParameterFloatAttributes().withLabel("ms")));

        layout.add(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID{bandParamId(i, "ch_mode"), 1},
            prefix + "Channel",
            kChannelModeChoices,
            0)); // Stereo

        layout.add(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID{bandParamId(i, "solo"), 1},
            prefix + "Solo",
            false));

        layout.add(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID{bandParamId(i, "ext_sc"), 1},
            prefix + "Ext Sidechain",
            false));
    }

    addStandardMixOutputParams(layout, 100.0f, 0.0f);
    return layout;
}

DynamicEqDevice::DynamicEqDevice()
    : NativeDeviceBase(createParameterLayout(), /*hasSidechainBus=*/true, /*useBaseMixAndOutput=*/true) {
    auto& apvts = getApvts();
    for (int i = 0; i < kNumBands; ++i) {
        auto& bp = bandParams_[static_cast<size_t>(i)];
        bp.enabled   = apvts.getRawParameterValue(bandParamId(i, "enabled"));
        bp.type      = apvts.getRawParameterValue(bandParamId(i, "type"));
        bp.freq      = registerSmoothedParam(bandParamId(i, "freq"), 0.015);
        bp.gain      = registerSmoothedParam(bandParamId(i, "gain"), 0.015);
        bp.q         = registerSmoothedParam(bandParamId(i, "q"), 0.015);
        bp.dynEnable = apvts.getRawParameterValue(bandParamId(i, "dyn_enable"));
        bp.dynThresh = apvts.getRawParameterValue(bandParamId(i, "dyn_thresh"));
        bp.dynRange  = apvts.getRawParameterValue(bandParamId(i, "dyn_range"));
        bp.attackMs  = apvts.getRawParameterValue(bandParamId(i, "attack"));
        bp.releaseMs = apvts.getRawParameterValue(bandParamId(i, "release"));
        bp.chMode    = apvts.getRawParameterValue(bandParamId(i, "ch_mode"));
        bp.solo      = apvts.getRawParameterValue(bandParamId(i, "solo"));
        bp.extSc     = apvts.getRawParameterValue(bandParamId(i, "ext_sc"));
        bandDynGainDb_[static_cast<size_t>(i)].store(0.0f, std::memory_order_relaxed);
    }
}

void DynamicEqDevice::prepareNative(double /*sampleRate*/, int maxBlockSize) {
    const size_t cap = static_cast<size_t>(std::max(16, maxBlockSize));
    preMonoScratch_.assign(cap, 0.0f);
    soloAccumL_.assign(cap, 0.0f);
    soloAccumR_.assign(cap, 0.0f);
    resetNative();
}

void DynamicEqDevice::resetNative() {
    for (auto& d : bandDsp_) d.reset();
    for (auto& s : soloFilterL_) s.reset();
    for (auto& s : soloFilterR_) s.reset();
    for (auto& a : bandDynGainDb_) a.store(0.0f, std::memory_order_relaxed);
    soloMix_ = 0.0f;
}

DynamicEqDevice::TptSvfCoeffs DynamicEqDevice::computeCoeffs(BandType type,
                                                              float freqHz,
                                                              float gainDb,
                                                              float q,
                                                              double sampleRate) noexcept {
    TptSvfCoeffs c;
    const float fs = static_cast<float>(std::max(8000.0, sampleRate));
    const float fc = std::clamp(freqHz, 10.0f, 0.48f * fs);
    const float safeQ = std::clamp(q, 0.1f, 18.0f);
    const float g0 = std::tan(kPi * fc / fs);

    switch (type) {
        case BandType::Bell: {
            const float A = std::pow(10.0f, std::clamp(gainDb, -36.0f, 36.0f) / 40.0f);
            const float k = 1.0f / (safeQ * A);
            c.a1 = 1.0f / (1.0f + g0 * (g0 + k));
            c.a2 = g0 * c.a1;
            c.a3 = g0 * c.a2;
            c.m0 = 1.0f;
            c.m1 = k * (A * A - 1.0f);
            c.m2 = 0.0f;
            break;
        }
        case BandType::LowShelf: {
            const float A = std::pow(10.0f, std::clamp(gainDb, -36.0f, 36.0f) / 40.0f);
            const float g = g0 / std::sqrt(A);
            const float k = 1.0f / safeQ;
            c.a1 = 1.0f / (1.0f + g * (g + k));
            c.a2 = g * c.a1;
            c.a3 = g * c.a2;
            c.m0 = 1.0f;
            c.m1 = k * (A - 1.0f);
            c.m2 = (A * A - 1.0f);
            break;
        }
        case BandType::HighShelf: {
            const float A = std::pow(10.0f, std::clamp(gainDb, -36.0f, 36.0f) / 40.0f);
            const float g = g0 * std::sqrt(A);
            const float k = 1.0f / safeQ;
            c.a1 = 1.0f / (1.0f + g * (g + k));
            c.a2 = g * c.a1;
            c.a3 = g * c.a2;
            c.m0 = A * A;
            c.m1 = k * (1.0f - A) * A;
            c.m2 = (1.0f - A * A);
            break;
        }
        case BandType::LowCut12:
        case BandType::LowCut24:
        case BandType::LowCut48: {
            const float k = 1.0f / safeQ;
            c.a1 = 1.0f / (1.0f + g0 * (g0 + k));
            c.a2 = g0 * c.a1;
            c.a3 = g0 * c.a2;
            c.m0 = 1.0f;
            c.m1 = -k;
            c.m2 = -1.0f;
            break;
        }
        case BandType::HighCut12:
        case BandType::HighCut24:
        case BandType::HighCut48: {
            const float k = 1.0f / safeQ;
            c.a1 = 1.0f / (1.0f + g0 * (g0 + k));
            c.a2 = g0 * c.a1;
            c.a3 = g0 * c.a2;
            c.m0 = 0.0f;
            c.m1 = 0.0f;
            c.m2 = 1.0f;
            break;
        }
        case BandType::Notch: {
            const float k = 1.0f / safeQ;
            c.a1 = 1.0f / (1.0f + g0 * (g0 + k));
            c.a2 = g0 * c.a1;
            c.a3 = g0 * c.a2;
            c.m0 = 1.0f;
            c.m1 = -k;
            c.m2 = 0.0f;
            break;
        }
        case BandType::BandPass: {
            const float k = 1.0f / safeQ;
            c.a1 = 1.0f / (1.0f + g0 * (g0 + k));
            c.a2 = g0 * c.a1;
            c.a3 = g0 * c.a2;
            c.m0 = 0.0f;
            c.m1 = k; // normalized 0 dB peak
            c.m2 = 0.0f;
            break;
        }
    }
    return c;
}

float DynamicEqDevice::evaluateBandMagnitudeDb(BandType type,
                                               float bandFreqHz,
                                               float bandGainDb,
                                               float bandQ,
                                               float evalFreqHz,
                                               double sampleRate) noexcept {
    const double fs = std::max(8000.0, sampleRate);
    const double fc = std::clamp(static_cast<double>(bandFreqHz), 10.0, 0.48 * fs);
    const double f  = std::clamp(static_cast<double>(evalFreqHz), 10.0, 0.49 * fs);
    const double Q  = std::clamp(static_cast<double>(bandQ), 0.1, 18.0);

    // Pre-warped analog frequency ratio for exact TPT SVF match
    const double w  = std::tan(kPiD * f / fs);
    const double w0 = std::tan(kPiD * fc / fs);
    const std::complex<double> s(0.0, w / w0);
    const std::complex<double> s2 = s * s;

    auto magToDb = [](double mag) {
        return static_cast<float>(20.0 * std::log10(std::max(mag, 1.0e-6)));
    };

    switch (type) {
        case BandType::Bell: {
            const double A = std::pow(10.0, std::clamp(static_cast<double>(bandGainDb), -36.0, 36.0) / 40.0);
            const std::complex<double> num = s2 + (A / Q) * s + 1.0;
            const std::complex<double> den = s2 + (1.0 / (A * Q)) * s + 1.0;
            return magToDb(std::abs(num / den));
        }
        case BandType::LowShelf: {
            const double A = std::pow(10.0, std::clamp(static_cast<double>(bandGainDb), -36.0, 36.0) / 40.0);
            const double sqA = std::sqrt(A);
            const std::complex<double> num = A * (s2 + (sqA / Q) * s + A);
            const std::complex<double> den = A * s2 + (sqA / Q) * s + 1.0;
            return magToDb(std::abs(num / den));
        }
        case BandType::HighShelf: {
            const double A = std::pow(10.0, std::clamp(static_cast<double>(bandGainDb), -36.0, 36.0) / 40.0);
            const double sqA = std::sqrt(A);
            const std::complex<double> num = A * (A * s2 + (sqA / Q) * s + 1.0);
            const std::complex<double> den = s2 + (sqA / Q) * s + A;
            return magToDb(std::abs(num / den));
        }
        case BandType::LowCut12:
        case BandType::LowCut24:
        case BandType::LowCut48: {
            const int stages = (type == BandType::LowCut48) ? 4 : (type == BandType::LowCut24 ? 2 : 1);
            const std::complex<double> h = s2 / (s2 + (1.0 / Q) * s + 1.0);
            return static_cast<float>(stages) * magToDb(std::abs(h));
        }
        case BandType::HighCut12:
        case BandType::HighCut24:
        case BandType::HighCut48: {
            const int stages = (type == BandType::HighCut48) ? 4 : (type == BandType::HighCut24 ? 2 : 1);
            const std::complex<double> h = 1.0 / (s2 + (1.0 / Q) * s + 1.0);
            return static_cast<float>(stages) * magToDb(std::abs(h));
        }
        case BandType::Notch: {
            const std::complex<double> h = (s2 + 1.0) / (s2 + (1.0 / Q) * s + 1.0);
            return magToDb(std::abs(h));
        }
        case BandType::BandPass: {
            const std::complex<double> h = ((1.0 / Q) * s) / (s2 + (1.0 / Q) * s + 1.0);
            return magToDb(std::abs(h));
        }
    }
    return 0.0f;
}

float DynamicEqDevice::evaluateTotalMagnitudeDb(float evalFreqHz, bool includeDynamic) const noexcept {
    float totalDb = 0.0f;
    const double sr = getPreparedSampleRate();
    for (int i = 0; i < kNumBands; ++i) {
        const auto& bp = bandParams_[static_cast<size_t>(i)];
        if (!bp.enabled || bp.enabled->load(std::memory_order_relaxed) < 0.5f) {
            continue;
        }
        const auto type = static_cast<BandType>(
            std::clamp(static_cast<int>(std::lround(bp.type->load(std::memory_order_relaxed))), 0, 10));
        const float freq = bp.freq->getTarget();
        const float q    = bp.q->getTarget();
        float gain       = bp.gain->getTarget();
        if (includeDynamic && bp.dynEnable && bp.dynEnable->load(std::memory_order_relaxed) >= 0.5f) {
            gain += getBandDynamicGainDb(i);
        }
        totalDb += evaluateBandMagnitudeDb(type, freq, gain, q, evalFreqHz, sr);
    }
    return totalDb;
}

void DynamicEqDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                         juce::MidiBuffer& /*midiMessages*/,
                                         const MusicalContext& ctx) {
    const int numSamples = buffer.getNumSamples();
    const int numCh = std::min(2, buffer.getNumChannels());
    if (numSamples <= 0 || numCh <= 0) return;

    const double sr = std::max(8000.0, ctx.sampleRate);
    float* chL = buffer.getWritePointer(0);
    float* chR = (numCh > 1) ? buffer.getWritePointer(1) : chL;

    const int safeN = std::min(numSamples, static_cast<int>(preMonoScratch_.size()));
    for (int i = 0; i < safeN; ++i) {
        preMonoScratch_[static_cast<size_t>(i)] = 0.5f * (chL[i] + chR[i]);
    }

    // Check if any enabled band has Solo active
    bool anySolo = false;
    for (int b = 0; b < kNumBands; ++b) {
        const auto& bp = bandParams_[static_cast<size_t>(b)];
        if (bp.enabled->load(std::memory_order_relaxed) >= 0.5f &&
            bp.solo->load(std::memory_order_relaxed) >= 0.5f) {
            anySolo = true;
            break;
        }
    }

    const bool runSolo = anySolo || (soloMix_ > 1.0e-4f);
    if (runSolo) {
        std::fill_n(soloAccumL_.data(), safeN, 0.0f);
        std::fill_n(soloAccumR_.data(), safeN, 0.0f);
    }

    const auto* extSc = getExternalSidechainBuffer();
    const bool hasExtSc = (extSc != nullptr && extSc->getNumChannels() > 0 && extSc->getNumSamples() >= numSamples);
    const float* scL = hasExtSc ? extSc->getReadPointer(0) : nullptr;
    const float* scR = (hasExtSc && extSc->getNumChannels() > 1) ? extSc->getReadPointer(1) : scL;

    float maxDynGr = 0.0f;

    for (int b = 0; b < kNumBands; ++b) {
        auto& bp = bandParams_[static_cast<size_t>(b)];
        auto& dsp = bandDsp_[static_cast<size_t>(b)];

        if (bp.enabled->load(std::memory_order_relaxed) < 0.5f) {
            bp.freq->skip(numSamples);
            bp.gain->skip(numSamples);
            bp.q->skip(numSamples);
            bandDynGainDb_[static_cast<size_t>(b)].store(0.0f, std::memory_order_relaxed);
            continue;
        }

        const auto type = static_cast<BandType>(
            std::clamp(static_cast<int>(std::lround(bp.type->load(std::memory_order_relaxed))), 0, 10));
        const auto chMode = static_cast<ChannelMode>(
            std::clamp(static_cast<int>(std::lround(bp.chMode->load(std::memory_order_relaxed))), 0, 4));
        const bool dynOn = bp.dynEnable->load(std::memory_order_relaxed) >= 0.5f;
        const bool soloOn = bp.solo->load(std::memory_order_relaxed) >= 0.5f;
        const bool useExtSc = hasExtSc && (bp.extSc->load(std::memory_order_relaxed) >= 0.5f);

        const float threshDb = bp.dynThresh->load(std::memory_order_relaxed);
        const float rangeDb  = bp.dynRange->load(std::memory_order_relaxed);
        const float attMs    = std::max(0.5f, bp.attackMs->load(std::memory_order_relaxed));
        const float relMs    = std::max(5.0f, bp.releaseMs->load(std::memory_order_relaxed));

        const float attCoeff = std::exp(-1.0f / static_cast<float>(attMs * 0.001 * sr));
        const float relCoeff = std::exp(-1.0f / static_cast<float>(relMs * 0.001 * sr));
        const float dynSmoothCoeff = 1.0f - std::exp(-1.0f / static_cast<float>(0.003 * sr));

        int numStages = 1;
        if (type == BandType::LowCut24 || type == BandType::HighCut24) numStages = 2;
        else if (type == BandType::LowCut48 || type == BandType::HighCut48) numStages = 4;

        float lastDynOffsetDb = 0.0f;

        for (int i = 0; i < numSamples; ++i) {
            const float freq = bp.freq->getNext();
            const float staticGain = bp.gain->getNext();
            const float q = bp.q->getNext();

            const float inL = chL[i];
            const float inR = (numCh > 1) ? chR[i] : inL;

            // Dynamic sidechain detector
            float dynOffsetDb = 0.0f;
            if (dynOn) {
                const float detInL = useExtSc ? scL[i] : inL;
                const float detInR = useExtSc ? scR[i] : inR;

                float detSig = 0.0f;
                switch (chMode) {
                    case ChannelMode::Stereo: detSig = 0.5f * (detInL + detInR); break;
                    case ChannelMode::Mid:    detSig = 0.5f * (detInL + detInR); break;
                    case ChannelMode::Side:   detSig = 0.5f * (detInL - detInR); break;
                    case ChannelMode::Left:   detSig = detInL; break;
                    case ChannelMode::Right:  detSig = detInR; break;
                }

                const auto scType = (type == BandType::LowCut12 || type == BandType::LowCut24 || type == BandType::LowCut48)
                                        ? BandType::LowCut12
                                        : (type == BandType::HighCut12 || type == BandType::HighCut24 || type == BandType::HighCut48)
                                              ? BandType::HighCut12
                                              : BandType::BandPass;
                const auto scCoeffs = computeCoeffs(scType, freq, 0.0f, q, sr);
                const float filteredDet = std::abs(dsp.scFilter.process(detSig, scCoeffs));

                if (filteredDet > dsp.envelope) {
                    dsp.envelope = attCoeff * dsp.envelope + (1.0f - attCoeff) * filteredDet;
                } else {
                    dsp.envelope = relCoeff * dsp.envelope + (1.0f - relCoeff) * filteredDet;
                }

                const float envDb = 20.0f * std::log10(std::max(dsp.envelope, 1.0e-7f));
                constexpr float kHalfKnee = 2.0f; // 4 dB soft knee
                const float diff = envDb - threshDb;
                if (diff > -kHalfKnee) {
                    const float effOver = (diff >= kHalfKnee)
                        ? diff
                        : ((diff + kHalfKnee) * (diff + kHalfKnee) / (4.0f * kHalfKnee));
                    const float over = std::clamp(effOver / 24.0f, 0.0f, 1.0f);
                    dynOffsetDb = over * rangeDb;
                }
                dsp.smoothedDynGainDb += dynSmoothCoeff * (dynOffsetDb - dsp.smoothedDynGainDb);
                lastDynOffsetDb = dsp.smoothedDynGainDb;
            } else {
                dsp.envelope *= relCoeff;
                dsp.smoothedDynGainDb += dynSmoothCoeff * (0.0f - dsp.smoothedDynGainDb);
            }

            const float effectiveGain = std::clamp(staticGain + lastDynOffsetDb, -36.0f, 36.0f);
            const auto coeffs = computeCoeffs(type, freq, effectiveGain, q, sr);

            if (runSolo && soloOn && i < safeN) {
                const auto soloCoeffs = computeCoeffs(BandType::BandPass, freq, 0.0f, q, sr);
                soloAccumL_[static_cast<size_t>(i)] += soloFilterL_[static_cast<size_t>(b)].process(inL, soloCoeffs);
                soloAccumR_[static_cast<size_t>(i)] += soloFilterR_[static_cast<size_t>(b)].process(inR, soloCoeffs);
            }

            // Route by ChannelMode
            if (chMode == ChannelMode::Stereo) {
                float yL = inL;
                float yR = inR;
                for (int st = 0; st < numStages; ++st) {
                    yL = dsp.stagesL[static_cast<size_t>(st)].process(yL, coeffs);
                    if (numCh > 1) {
                        yR = dsp.stagesR[static_cast<size_t>(st)].process(yR, coeffs);
                    }
                }
                chL[i] = yL;
                if (numCh > 1) chR[i] = yR;
            } else if (chMode == ChannelMode::Mid) {
                float mid  = 0.5f * (inL + inR);
                const float side = 0.5f * (inL - inR);
                for (int st = 0; st < numStages; ++st) {
                    mid = dsp.stagesL[static_cast<size_t>(st)].process(mid, coeffs);
                }
                chL[i] = mid + side;
                if (numCh > 1) chR[i] = mid - side;
            } else if (chMode == ChannelMode::Side) {
                const float mid = 0.5f * (inL + inR);
                float side = 0.5f * (inL - inR);
                for (int st = 0; st < numStages; ++st) {
                    side = dsp.stagesR[static_cast<size_t>(st)].process(side, coeffs);
                }
                chL[i] = mid + side;
                if (numCh > 1) chR[i] = mid - side;
            } else if (chMode == ChannelMode::Left) {
                float yL = inL;
                for (int st = 0; st < numStages; ++st) {
                    yL = dsp.stagesL[static_cast<size_t>(st)].process(yL, coeffs);
                }
                chL[i] = yL;
            } else { // Right
                if (numCh > 1) {
                    float yR = inR;
                    for (int st = 0; st < numStages; ++st) {
                        yR = dsp.stagesR[static_cast<size_t>(st)].process(yR, coeffs);
                    }
                    chR[i] = yR;
                }
            }
        }

        bandDynGainDb_[static_cast<size_t>(b)].store(lastDynOffsetDb, std::memory_order_relaxed);
        if (lastDynOffsetDb < 0.0f) {
            maxDynGr = std::max(maxDynGr, -lastDynOffsetDb);
        }
    }

    if (runSolo) {
        const float soloSmoothCoeff = 1.0f - std::exp(-1.0f / static_cast<float>(0.010 * sr));
        const float targetSolo = anySolo ? 1.0f : 0.0f;
        for (int i = 0; i < safeN; ++i) {
            soloMix_ += soloSmoothCoeff * (targetSolo - soloMix_);
            chL[i] = chL[i] * (1.0f - soloMix_) + soloAccumL_[static_cast<size_t>(i)] * soloMix_;
            if (numCh > 1) {
                chR[i] = chR[i] * (1.0f - soloMix_) + soloAccumR_[static_cast<size_t>(i)] * soloMix_;
            }
        }
    }

    setGainReductionDb(maxDynGr);

    for (int i = 0; i < safeN; ++i) {
        const float postMono = 0.5f * (chL[i] + chR[i]);
        pushFftSample(preMonoScratch_[static_cast<size_t>(i)], postMono);
    }
}

std::vector<NativeDeviceBase::FactoryPreset> DynamicEqDevice::getFactoryPresets() const {
    auto makeCleanPreset = [](std::string name,
                              std::initializer_list<std::pair<std::string, float>> overrides) -> FactoryPreset {
        std::vector<std::pair<std::string, float>> vals;
        vals.reserve(108);
        for (int i = 0; i < kNumBands; ++i) {
            const std::string p = "b" + std::to_string(i) + "_";
            vals.push_back({ p + "enabled", 0.0f });
            vals.push_back({ p + "type", 0.0f });
            vals.push_back({ p + "freq", kDefaultBandFreqs[static_cast<size_t>(i)] });
            vals.push_back({ p + "gain", 0.0f });
            vals.push_back({ p + "q", 1.0f });
            vals.push_back({ p + "dyn_enable", 0.0f });
            vals.push_back({ p + "dyn_thresh", -18.0f });
            vals.push_back({ p + "dyn_range", -6.0f });
            vals.push_back({ p + "attack", 10.0f });
            vals.push_back({ p + "release", 100.0f });
            vals.push_back({ p + "ch_mode", 0.0f });
            vals.push_back({ p + "solo", 0.0f });
            vals.push_back({ p + "ext_sc", 0.0f });
        }
        vals.push_back({ "mix", 100.0f });
        vals.push_back({ "output_gain", 0.0f });
        for (const auto& [k, v] : overrides) {
            bool found = false;
            for (auto& kv : vals) {
                if (kv.first == k) {
                    kv.second = v;
                    found = true;
                    break;
                }
            }
            if (!found) vals.push_back({ k, v });
        }
        return { std::move(name), std::move(vals) };
    };

    return {
        makeCleanPreset("Vocal Clarity", {
            {"b0_enabled", 1.0f}, {"b0_type", 4.0f}, {"b0_freq", 95.0f}, {"b0_gain", 0.0f}, {"b0_q", 0.71f}, {"b0_dyn_enable", 0.0f},
            {"b1_enabled", 1.0f}, {"b1_type", 0.0f}, {"b1_freq", 240.0f}, {"b1_gain", -2.5f}, {"b1_q", 1.4f}, {"b1_dyn_enable", 1.0f}, {"b1_dyn_thresh", -22.0f}, {"b1_dyn_range", -4.0f},
            {"b2_enabled", 1.0f}, {"b2_type", 0.0f}, {"b2_freq", 3200.0f}, {"b2_gain", 2.5f}, {"b2_q", 1.1f}, {"b2_dyn_enable", 0.0f},
            {"b3_enabled", 1.0f}, {"b3_type", 2.0f}, {"b3_freq", 10500.0f}, {"b3_gain", 3.0f}, {"b3_q", 0.71f}, {"b3_dyn_enable", 0.0f}
        }),
        makeCleanPreset("Vocal De-Esser 6.5 kHz", {
            {"b0_enabled", 1.0f}, {"b0_type", 4.0f}, {"b0_freq", 80.0f}, {"b0_gain", 0.0f}, {"b0_q", 0.71f}, {"b0_dyn_enable", 0.0f},
            {"b1_enabled", 1.0f}, {"b1_type", 0.0f}, {"b1_freq", 6500.0f}, {"b1_gain", 0.0f}, {"b1_q", 2.5f}, {"b1_dyn_enable", 1.0f}, {"b1_dyn_thresh", -26.0f}, {"b1_dyn_range", -10.0f}, {"b1_attack", 1.5f}, {"b1_release", 45.0f},
            {"b2_enabled", 1.0f}, {"b2_type", 0.0f}, {"b2_freq", 9200.0f}, {"b2_gain", 0.0f}, {"b2_q", 2.0f}, {"b2_dyn_enable", 1.0f}, {"b2_dyn_thresh", -28.0f}, {"b2_dyn_range", -6.0f}, {"b2_attack", 2.0f}, {"b2_release", 55.0f}
        }),
        makeCleanPreset("808 Mud Tamer", {
            {"b0_enabled", 1.0f}, {"b0_type", 3.0f}, {"b0_freq", 28.0f}, {"b0_gain", 0.0f}, {"b0_q", 0.71f}, {"b0_dyn_enable", 0.0f},
            {"b1_enabled", 1.0f}, {"b1_type", 0.0f}, {"b1_freq", 58.0f}, {"b1_gain", 2.0f}, {"b1_q", 1.2f}, {"b1_dyn_enable", 0.0f},
            {"b2_enabled", 1.0f}, {"b2_type", 0.0f}, {"b2_freq", 180.0f}, {"b2_gain", -1.5f}, {"b2_q", 1.6f}, {"b2_dyn_enable", 1.0f}, {"b2_dyn_thresh", -20.0f}, {"b2_dyn_range", -7.5f}, {"b2_attack", 5.0f}, {"b2_release", 90.0f},
            {"b3_enabled", 1.0f}, {"b3_type", 0.0f}, {"b3_freq", 850.0f}, {"b3_gain", 2.0f}, {"b3_q", 1.0f}, {"b3_dyn_enable", 0.0f}
        }),
        makeCleanPreset("Harsh Hat Tamer", {
            {"b0_enabled", 1.0f}, {"b0_type", 4.0f}, {"b0_freq", 350.0f}, {"b0_gain", 0.0f}, {"b0_q", 0.71f}, {"b0_dyn_enable", 0.0f},
            {"b1_enabled", 1.0f}, {"b1_type", 0.0f}, {"b1_freq", 4500.0f}, {"b1_gain", -1.0f}, {"b1_q", 2.2f}, {"b1_dyn_enable", 1.0f}, {"b1_dyn_thresh", -24.0f}, {"b1_dyn_range", -8.0f}, {"b1_attack", 1.0f}, {"b1_release", 40.0f},
            {"b2_enabled", 1.0f}, {"b2_type", 0.0f}, {"b2_freq", 8200.0f}, {"b2_gain", -1.5f}, {"b2_q", 2.8f}, {"b2_dyn_enable", 1.0f}, {"b2_dyn_thresh", -22.0f}, {"b2_dyn_range", -9.0f}, {"b2_attack", 0.8f}, {"b2_release", 35.0f}
        }),
        makeCleanPreset("Mid/Side Air", {
            {"b0_enabled", 1.0f}, {"b0_type", 4.0f}, {"b0_freq", 120.0f}, {"b0_gain", 0.0f}, {"b0_q", 0.71f}, {"b0_ch_mode", 2.0f}, {"b0_dyn_enable", 0.0f},
            {"b1_enabled", 1.0f}, {"b1_type", 0.0f}, {"b1_freq", 280.0f}, {"b1_gain", -1.5f}, {"b1_q", 1.1f}, {"b1_ch_mode", 1.0f}, {"b1_dyn_enable", 0.0f},
            {"b2_enabled", 1.0f}, {"b2_type", 2.0f}, {"b2_freq", 9000.0f}, {"b2_gain", 3.5f}, {"b2_q", 0.71f}, {"b2_ch_mode", 2.0f}, {"b2_dyn_enable", 0.0f},
            {"b3_enabled", 1.0f}, {"b3_type", 0.0f}, {"b3_freq", 2500.0f}, {"b3_gain", 1.2f}, {"b3_q", 0.9f}, {"b3_ch_mode", 1.0f}, {"b3_dyn_enable", 0.0f}
        }),
        makeCleanPreset("Clean HPF 80 Hz", {
            {"b0_enabled", 1.0f}, {"b0_type", 4.0f}, {"b0_freq", 80.0f}, {"b0_gain", 0.0f}, {"b0_q", 0.71f}, {"b0_ch_mode", 0.0f}, {"b0_dyn_enable", 0.0f}
        })
    };
}

} // namespace angeldaw
