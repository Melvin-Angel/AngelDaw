#include "MultiCompDevice.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

juce::AudioProcessorValueTreeState::ParameterLayout MultiCompDevice::createLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"mode", 1}, "Mode",
        juce::StringArray{"VCA", "FET", "Opto", "Electro"}, 0));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"threshold", 1}, "Threshold",
        juce::NormalisableRange<float>(-48.0f, 0.0f, 0.1f), -18.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"ratio", 1}, "Ratio",
        juce::NormalisableRange<float>(1.2f, 20.0f, 0.05f, 0.5f), 4.0f,
        juce::AudioParameterFloatAttributes().withLabel(":1")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"attack", 1}, "Attack",
        juce::NormalisableRange<float>(0.02f, 100.0f, 0.01f, 0.35f), 10.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"release", 1}, "Release",
        juce::NormalisableRange<float>(10.0f, 1000.0f, 0.5f, 0.4f), 120.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"knee", 1}, "Knee",
        juce::NormalisableRange<float>(0.0f, 12.0f, 0.1f), 3.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"makeup", 1}, "Makeup",
        juce::NormalisableRange<float>(-12.0f, 24.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"auto_gain", 1}, "Auto-Gain", false));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"sc_hpf", 1}, "SC HPF",
        juce::NormalisableRange<float>(20.0f, 500.0f, 0.5f, 0.4f), 20.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"ext_sc", 1}, "Ext Sidechain", false));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"lookahead", 1}, "Lookahead",
        juce::NormalisableRange<float>(0.0f, 5.0f, 0.05f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"all_buttons", 1}, "All-Buttons", false));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"arc_release", 1}, "ARC", false));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"gate_thresh", 1}, "Gate",
        juce::NormalisableRange<float>(-72.0f, 0.0f, 0.5f), -72.0f,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction([](float v, int) {
                return (v <= -71.5f) ? juce::String("Off") : (juce::String(v, 1) + " dB");
            })));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"ceiling_limit", 1}, "Ceiling", false));

    addStandardMixOutputParams(layout, 100.0f, 0.0f);
    return layout;
}

MultiCompDevice::MultiCompDevice()
    : NativeDeviceBase(createLayout(), /*hasSidechainBus=*/true, /*useBaseMixAndOutput=*/true) {
    threshParam_ = registerSmoothedParam("threshold", 0.015);
    ratioParam_ = registerSmoothedParam("ratio", 0.015);
    attackParam_ = registerSmoothedParam("attack", 0.015);
    releaseParam_ = registerSmoothedParam("release", 0.015);
    kneeParam_ = registerSmoothedParam("knee", 0.015);
    makeupParam_ = registerSmoothedParam("makeup", 0.015);
    gateThreshParam_ = registerSmoothedParam("gate_thresh", 0.015);
}

void MultiCompDevice::prepareNative(double sampleRate, int /*maxBlockSize*/) {
    const int maxLookahead = static_cast<int>(std::ceil(sampleRate * 0.006)) + 8;
    lookaheadCap_ = std::max(64, maxLookahead);
    lookaheadL_.assign(static_cast<size_t>(lookaheadCap_), 0.0f);
    lookaheadR_.assign(static_cast<size_t>(lookaheadCap_), 0.0f);
    lookaheadWritePos_ = 0;
    lastLookaheadSamples_ = -1;
    lastScHpfHz_ = -1.0f;
}

void MultiCompDevice::resetNative() {
    std::fill(lookaheadL_.begin(), lookaheadL_.end(), 0.0f);
    std::fill(lookaheadR_.begin(), lookaheadR_.end(), 0.0f);
    lookaheadWritePos_ = 0;
    scHpfL_.reset();
    scHpfR_.reset();
    envFast_ = 0.0f;
    envSlow_ = 0.0f;
    vcaRmsSq_ = 0.0f;
    optoGrFastDb_ = 0.0f;
    optoGrSlowDb_ = 0.0f;
    electroGrDb_ = 0.0f;
    gateEnv_ = 0.0f;
    gateGainSmoothed_ = 1.0f;
    arcActivity_ = 0.0f;
    lastCompGain_ = 1.0f;
    smoothedLookaheadSamples_ = 0.0f;
    satAdaa_[0].reset();
    satAdaa_[1].reset();
    currentGrDb_.store(0.0f, std::memory_order_relaxed);
    detectorDb_.store(-90.0f, std::memory_order_relaxed);
    setGainReductionDb(0.0f);
}

float MultiCompDevice::computeGainReductionDb(float envDb, float threshDb, float ratio, float kneeDb) noexcept {
    const float safeRatio = std::max(1.01f, ratio);
    const float slope = 1.0f - (1.0f / safeRatio);
    const float halfKnee = std::max(0.0f, kneeDb) * 0.5f;
    const float diff = envDb - threshDb;

    if (halfKnee <= 0.001f) {
        return (diff > 0.0f) ? (diff * slope) : 0.0f;
    }

    if (diff <= -halfKnee) {
        return 0.0f;
    }
    if (diff >= halfKnee) {
        return diff * slope;
    }
    const float x = diff + halfKnee;
    return slope * (x * x) / (4.0f * halfKnee);
}

void MultiCompDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                         juce::MidiBuffer& /*midiMessages*/,
                                         const MusicalContext& ctx) {
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numCh = std::min(2, buffer.getNumChannels());
    if (numSamples <= 0 || numCh <= 0) return;

    const double sr = std::max(8000.0, ctx.sampleRate);
    const int modeInt = std::clamp(static_cast<int>(std::lround(getParamValue("mode", 0.0f))), 0, 3);
    const auto topology = static_cast<Topology>(modeInt);

    const bool autoGain = getParamValue("auto_gain", 0.0f) > 0.5f;
    setAutoGainEnabled(autoGain);

    const bool extSc = getParamValue("ext_sc", 0.0f) > 0.5f;
    const bool allButtons = getParamValue("all_buttons", 0.0f) > 0.5f;
    const bool arcRelease = getParamValue("arc_release", 0.0f) > 0.5f;
    const bool ceilingLimit = getParamValue("ceiling_limit", 0.0f) > 0.5f;

    const float scHpfHz = std::clamp(getParamValue("sc_hpf", 20.0f), 20.0f, 500.0f);
    if (std::abs(scHpfHz - lastScHpfHz_) > 0.25f) {
        scHpfL_.setHighpass(sr, scHpfHz);
        scHpfR_.setHighpass(sr, scHpfHz);
        lastScHpfHz_ = scHpfHz;
    }

    const float lookaheadMs = std::clamp(getParamValue("lookahead", 0.0f), 0.0f, 5.0f);
    const int lookaheadSamples = std::clamp(
        static_cast<int>(std::lround(lookaheadMs * 0.001 * sr)),
        0,
        std::max(0, lookaheadCap_ - 2));

    if (lookaheadSamples != lastLookaheadSamples_) {
        setExtraLatencySamples(lookaheadSamples);
        lastLookaheadSamples_ = lookaheadSamples;
    }

    const auto* extBuf = extSc ? getExternalSidechainBuffer() : nullptr;
    const bool useExtSc = (extBuf != nullptr && extBuf->getNumChannels() > 0 && extBuf->getNumSamples() >= numSamples);
    const float* scInL = useExtSc ? extBuf->getReadPointer(0) : buffer.getReadPointer(0);
    const float* scInR = useExtSc
        ? (extBuf->getNumChannels() > 1 ? extBuf->getReadPointer(1) : scInL)
        : (numCh > 1 ? buffer.getReadPointer(1) : scInL);

    float* outL = buffer.getWritePointer(0);
    float* outR = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;

    // Precompute RMS coefficient for VCA hybrid detector (~8 ms window)
    const float rmsAlpha = 1.0f - std::exp(-1.0f / static_cast<float>(0.008 * sr));
    const float optoSlowRelCoeff = 1.0f - std::exp(-1.0f / static_cast<float>(0.650 * sr));
    const float lookaheadSmoothCoeff = 1.0f - std::exp(-1.0f / static_cast<float>(0.015 * sr));
    const float gateAttCoeff = 1.0f - std::exp(-1.0f / static_cast<float>(0.0015 * sr));
    const float gateRelCoeff = 1.0f - std::exp(-1.0f / static_cast<float>(0.140 * sr));
    const float gateGainSmoothCoeff = 1.0f - std::exp(-1.0f / static_cast<float>(0.002 * sr));
    const float arcAttCoeff = 1.0f - std::exp(-1.0f / static_cast<float>(0.120 * sr));
    const float arcRelCoeff = 1.0f - std::exp(-1.0f / static_cast<float>(0.450 * sr));
    const float targetLookaheadF = static_cast<float>(lookaheadSamples);

    auto processAdaaTanh = [](float x, float drive, AdaaTanhState& st) noexcept -> float {
        const float u = x * drive;
        const float au = std::abs(u);
        const float ad = (au + std::log(0.5f * (1.0f + std::exp(-2.0f * au)))) / (drive * drive);
        const float dx = x - st.prevX;
        float out = 0.0f;
        if (std::abs(dx) > 1.0e-4f) {
            out = (ad - st.prevAD) / dx;
        } else {
            const float xm = 0.5f * (x + st.prevX);
            out = std::tanh(xm * drive) / drive;
        }
        st.prevX = x;
        st.prevAD = ad;
        return out;
    };

    float blockMaxGr = 0.0f;
    float blockMaxDetDb = -90.0f;

    for (int i = 0; i < numSamples; ++i) {
        const float threshDb = threshParam_->getNext();
        float ratio = ratioParam_->getNext();
        float attackMs = attackParam_->getNext();
        float releaseMs = releaseParam_->getNext();
        float kneeDb = kneeParam_->getNext();
        const float makeupDb = makeupParam_->getNext();
        const float gateThreshDb = gateThreshParam_->getNext();

        // Topology-specific parameter shaping
        if (topology == Topology::FET) {
            attackMs = std::clamp(attackMs * 0.15f, 0.02f, 5.0f);
            if (allButtons) {
                ratio = std::max(ratio, 14.0f);
                kneeDb = std::min(kneeDb, 1.5f);
            }
        } else if (topology == Topology::Opto) {
            attackMs = std::max(attackMs, 8.0f);
            kneeDb = std::max(kneeDb, 6.0f);
        } else if (topology == Topology::Electro) {
            kneeDb = std::max(kneeDb, 4.0f);
        }

        // ARC (Auto Release Control): program-dependent release scaling
        float effReleaseMs = releaseMs;
        if (arcRelease) {
            const float arcScale = 0.35f + 1.85f * arcActivity_;
            effReleaseMs = std::clamp(releaseMs * arcScale, 12.0f, 1400.0f);
        }

        const float attCoeff = 1.0f - std::exp(-1.0f / static_cast<float>(std::max(0.00002, attackMs * 0.001) * sr));
        const float relCoeff = 1.0f - std::exp(-1.0f / static_cast<float>(std::max(0.005, effReleaseMs * 0.001) * sr));

        // Pre-compression soft downward expander (RVox-style Gate)
        const float inL = outL[i];
        const float inR = outR ? outR[i] : inL;
        const float gateDet = std::max(std::abs(inL), std::abs(inR));
        if (gateDet > gateEnv_) {
            gateEnv_ += gateAttCoeff * (gateDet - gateEnv_);
        } else {
            gateEnv_ += gateRelCoeff * (gateDet - gateEnv_);
        }

        float targetGateGain = 1.0f;
        if (gateThreshDb > -71.5f) {
            const float gateEnvDb = 20.0f * std::log10(std::max(gateEnv_, 1e-6f));
            constexpr float kGateKnee = 6.0f;
            constexpr float kHalfKnee = 3.0f;
            constexpr float kSlope = 1.5f; // 2.5:1 downward expander
            const float below = gateThreshDb - gateEnvDb;
            if (below > -kHalfKnee) {
                float attenDb = 0.0f;
                if (below >= kHalfKnee) {
                    attenDb = below * kSlope;
                } else {
                    const float u = below + kHalfKnee;
                    attenDb = kSlope * (u * u) / (2.0f * kGateKnee);
                }
                attenDb = std::min(attenDb, 36.0f);
                targetGateGain = std::pow(10.0f, -attenDb / 20.0f);
            }
        }
        gateGainSmoothed_ += gateGainSmoothCoeff * (targetGateGain - gateGainSmoothed_);

        // Sidechain signal with HPF (apply pre-comp gate when using internal sidechain)
        float sL = useExtSc ? scInL[i] : (scInL[i] * gateGainSmoothed_);
        float sR = useExtSc ? scInR[i] : (scInR[i] * gateGainSmoothed_);
        if (scHpfHz > 20.5f) {
            sL = scHpfL_.process(sL);
            sR = scHpfR_.process(sR);
        }

        // Subtle 25% feedback detection blend in FET/Opto/Electro when using internal sidechain
        if (!useExtSc && (topology == Topology::FET || topology == Topology::Opto || topology == Topology::Electro)) {
            const float detScale = 0.75f + 0.25f * std::clamp(lastCompGain_, 0.05f, 1.0f);
            sL *= detScale;
            sR *= detScale;
        }

        const float peakDet = std::max(std::abs(sL), std::abs(sR));
        float detLin = peakDet;

        if (topology == Topology::VCA) {
            const float sq = 0.5f * (sL * sL + sR * sR);
            vcaRmsSq_ += rmsAlpha * (sq - vcaRmsSq_);
            const float rmsDet = std::sqrt(std::max(0.0f, vcaRmsSq_));
            detLin = 0.55f * peakDet + 0.45f * rmsDet;
        } else if (topology == Topology::Opto) {
            const float sq = 0.5f * (sL * sL + sR * sR);
            vcaRmsSq_ += (rmsAlpha * 0.5f) * (sq - vcaRmsSq_);
            detLin = std::sqrt(std::max(0.0f, vcaRmsSq_)) * 1.15f;
        } else if (topology == Topology::Electro) {
            const float sq = 0.5f * (sL * sL + sR * sR);
            vcaRmsSq_ += rmsAlpha * (sq - vcaRmsSq_);
            const float rmsDet = std::sqrt(std::max(0.0f, vcaRmsSq_));
            detLin = 0.35f * peakDet + 0.65f * rmsDet;
        }

        float envDb = -120.0f;
        float grDb = 0.0f;

        if (topology == Topology::Opto) {
            // True dB-domain dual-stage Opto release (fast 55% + 650 ms optical tail 45%)
            envDb = 20.0f * std::log10(std::max(detLin, 1e-6f));
            const float rawGrDb = computeGainReductionDb(envDb, threshDb, ratio, kneeDb);
            if (rawGrDb > optoGrFastDb_) {
                optoGrFastDb_ += attCoeff * (rawGrDb - optoGrFastDb_);
            } else {
                optoGrFastDb_ += relCoeff * (rawGrDb - optoGrFastDb_);
            }
            if (rawGrDb > optoGrSlowDb_) {
                optoGrSlowDb_ += (attCoeff * 0.5f) * (rawGrDb - optoGrSlowDb_);
            } else {
                optoGrSlowDb_ += optoSlowRelCoeff * (rawGrDb - optoGrSlowDb_);
            }
            grDb = 0.55f * optoGrFastDb_ + 0.45f * optoGrSlowDb_;
        } else if (topology == Topology::Electro) {
            // RComp Electro: accelerating release as GR recovers toward 0 dB
            envDb = 20.0f * std::log10(std::max(detLin, 1e-6f));
            const float rawGrDb = computeGainReductionDb(envDb, threshDb, ratio, kneeDb);
            if (rawGrDb > electroGrDb_) {
                electroGrDb_ += attCoeff * (rawGrDb - electroGrDb_);
            } else {
                const float grNorm = std::clamp(electroGrDb_ / 12.0f, 0.0f, 1.0f);
                const float accelFactor = 2.6f - 1.85f * grNorm; // 2.6x near 0 dB -> 0.75x at deep GR
                const float effRel = std::min(0.99f, relCoeff * accelFactor);
                electroGrDb_ += effRel * (rawGrDb - electroGrDb_);
            }
            grDb = electroGrDb_;
        } else {
            // VCA / FET envelope follower
            if (detLin > envFast_) {
                envFast_ += attCoeff * (detLin - envFast_);
            } else {
                float effRel = relCoeff;
                if (topology == Topology::FET) {
                    const float ratioToEnv = std::clamp(detLin / std::max(envFast_, 1e-6f), 0.0f, 1.0f);
                    const float crestBoost = 1.75f - 1.0f * ratioToEnv;
                    effRel = std::min(0.99f, relCoeff * crestBoost);
                }
                envFast_ += effRel * (detLin - envFast_);
            }
            envDb = 20.0f * std::log10(std::max(envFast_, 1e-6f));
            grDb = computeGainReductionDb(envDb, threshDb, ratio, kneeDb);
        }

        // Update slow ARC program-activity tracker
        const float grNormArc = std::clamp(grDb / 12.0f, 0.0f, 1.0f);
        if (grNormArc > arcActivity_) {
            arcActivity_ += arcAttCoeff * (grNormArc - arcActivity_);
        } else {
            arcActivity_ += arcRelCoeff * (grNormArc - arcActivity_);
        }

        blockMaxGr = std::max(blockMaxGr, grDb);
        blockMaxDetDb = std::max(blockMaxDetDb, envDb);

        const float grLin = std::pow(10.0f, -grDb / 20.0f);
        lastCompGain_ = grLin;
        const float compGain = std::pow(10.0f, (makeupDb - grDb) / 20.0f);

        // Click-free fractional lookahead delay on gated main audio path
        float xL = inL * gateGainSmoothed_;
        float xR = inR * gateGainSmoothed_;

        smoothedLookaheadSamples_ += lookaheadSmoothCoeff * (targetLookaheadF - smoothedLookaheadSamples_);
        if (lookaheadCap_ > 2 && (smoothedLookaheadSamples_ > 0.01f || lookaheadSamples > 0)) {
            lookaheadL_[static_cast<size_t>(lookaheadWritePos_)] = xL;
            lookaheadR_[static_cast<size_t>(lookaheadWritePos_)] = xR;
            const float clampedDelay = std::clamp(smoothedLookaheadSamples_, 0.0f, static_cast<float>(lookaheadCap_ - 2));
            const int d0 = static_cast<int>(clampedDelay);
            const float frac = clampedDelay - static_cast<float>(d0);
            int r0 = lookaheadWritePos_ - d0;
            if (r0 < 0) r0 += lookaheadCap_;
            int r1 = r0 - 1;
            if (r1 < 0) r1 += lookaheadCap_;
            xL = lookaheadL_[static_cast<size_t>(r0)] + frac * (lookaheadL_[static_cast<size_t>(r1)] - lookaheadL_[static_cast<size_t>(r0)]);
            xR = lookaheadR_[static_cast<size_t>(r0)] + frac * (lookaheadR_[static_cast<size_t>(r1)] - lookaheadR_[static_cast<size_t>(r0)]);
            lookaheadWritePos_ = (lookaheadWritePos_ + 1) % lookaheadCap_;
        }

        // Topology harmonic character with 1st-order ADAA
        if (topology == Topology::FET) {
            const float drive = allButtons ? 1.35f : 1.12f;
            xL = processAdaaTanh(xL, drive, satAdaa_[0]);
            xR = processAdaaTanh(xR, drive, satAdaa_[1]);
        }

        xL *= compGain;
        xR *= compGain;

        if (topology == Topology::Opto) {
            xL = processAdaaTanh(xL, 1.06f, satAdaa_[0]);
            xR = processAdaaTanh(xR, 1.06f, satAdaa_[1]);
        } else if (topology == Topology::Electro) {
            xL = processAdaaTanh(xL, 1.08f, satAdaa_[0]);
            xR = processAdaaTanh(xR, 1.08f, satAdaa_[1]);
        }

        // RVox-style soft-knee peak ceiling (-0.5 dBFS)
        if (ceilingLimit) {
            constexpr float ceilLin = 0.944f;
            constexpr float kneeStart = 0.75f * ceilLin;
            constexpr float headroom = ceilLin - kneeStart;
            auto applyCeiling = [](float x) noexcept -> float {
                const float ax = std::abs(x);
                if (ax > kneeStart) {
                    return std::copysign(kneeStart + headroom * std::tanh((ax - kneeStart) / headroom), x);
                }
                return x;
            };
            xL = applyCeiling(xL);
            xR = applyCeiling(xR);
        }

        outL[i] = std::isfinite(xL) ? xL : 0.0f;
        if (outR) outR[i] = std::isfinite(xR) ? xR : 0.0f;
    }

    currentGrDb_.store(blockMaxGr, std::memory_order_relaxed);
    detectorDb_.store(blockMaxDetDb, std::memory_order_relaxed);
    setGainReductionDb(blockMaxGr);
}

std::vector<NativeDeviceBase::FactoryPreset> MultiCompDevice::getFactoryPresets() const {
    return {
        {"Lead Vocal FET", {
            {"mode", 1.0f}, {"threshold", -20.0f}, {"ratio", 4.5f}, {"attack", 0.8f},
            {"release", 65.0f}, {"knee", 2.0f}, {"makeup", 4.0f}, {"auto_gain", 0.0f},
            {"sc_hpf", 90.0f}, {"ext_sc", 0.0f}, {"lookahead", 0.5f}, {"all_buttons", 0.0f},
            {"arc_release", 0.0f}, {"gate_thresh", -72.0f}, {"ceiling_limit", 0.0f},
            {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        {"Smooth Opto Vox", {
            {"mode", 2.0f}, {"threshold", -22.0f}, {"ratio", 3.0f}, {"attack", 12.0f},
            {"release", 240.0f}, {"knee", 8.0f}, {"makeup", 3.5f}, {"auto_gain", 0.0f},
            {"sc_hpf", 80.0f}, {"ext_sc", 0.0f}, {"lookahead", 0.0f}, {"all_buttons", 0.0f},
            {"arc_release", 0.0f}, {"gate_thresh", -72.0f}, {"ceiling_limit", 0.0f},
            {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        {"Drum Bus VCA Glue", {
            {"mode", 0.0f}, {"threshold", -16.0f}, {"ratio", 4.0f}, {"attack", 15.0f},
            {"release", 90.0f}, {"knee", 3.0f}, {"makeup", 2.5f}, {"auto_gain", 0.0f},
            {"sc_hpf", 75.0f}, {"ext_sc", 0.0f}, {"lookahead", 0.0f}, {"all_buttons", 0.0f},
            {"arc_release", 0.0f}, {"gate_thresh", -72.0f}, {"ceiling_limit", 0.0f},
            {"mix", 85.0f}, {"output_gain", 0.0f}
        }},
        {"808 Sidechain Pump", {
            {"mode", 0.0f}, {"threshold", -28.0f}, {"ratio", 8.0f}, {"attack", 1.5f},
            {"release", 160.0f}, {"knee", 1.5f}, {"makeup", 0.0f}, {"auto_gain", 0.0f},
            {"sc_hpf", 30.0f}, {"ext_sc", 1.0f}, {"lookahead", 1.5f}, {"all_buttons", 0.0f},
            {"arc_release", 0.0f}, {"gate_thresh", -72.0f}, {"ceiling_limit", 0.0f},
            {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        {"Parallel Smash", {
            {"mode", 1.0f}, {"threshold", -28.0f}, {"ratio", 12.0f}, {"attack", 0.3f},
            {"release", 80.0f}, {"knee", 1.0f}, {"makeup", 6.0f}, {"auto_gain", 0.0f},
            {"sc_hpf", 60.0f}, {"ext_sc", 0.0f}, {"lookahead", 0.0f}, {"all_buttons", 1.0f},
            {"arc_release", 0.0f}, {"gate_thresh", -72.0f}, {"ceiling_limit", 0.0f},
            {"mix", 45.0f}, {"output_gain", 0.0f}
        }},
        {"Clean Mastering VCA", {
            {"mode", 0.0f}, {"threshold", -12.0f}, {"ratio", 1.8f}, {"attack", 25.0f},
            {"release", 180.0f}, {"knee", 6.0f}, {"makeup", 1.0f}, {"auto_gain", 1.0f},
            {"sc_hpf", 40.0f}, {"ext_sc", 0.0f}, {"lookahead", 1.0f}, {"all_buttons", 0.0f},
            {"arc_release", 0.0f}, {"gate_thresh", -72.0f}, {"ceiling_limit", 0.0f},
            {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        {"RVox Upfront Vocal", {
            {"mode", 3.0f}, {"threshold", -22.0f}, {"ratio", 4.5f}, {"attack", 2.0f},
            {"release", 85.0f}, {"knee", 4.0f}, {"makeup", 0.0f}, {"auto_gain", 1.0f},
            {"sc_hpf", 90.0f}, {"ext_sc", 0.0f}, {"lookahead", 1.0f}, {"all_buttons", 0.0f},
            {"arc_release", 1.0f}, {"gate_thresh", -42.0f}, {"ceiling_limit", 1.0f},
            {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        {"RComp Warm ARC Bus", {
            {"mode", 2.0f}, {"threshold", -16.0f}, {"ratio", 2.5f}, {"attack", 12.0f},
            {"release", 140.0f}, {"knee", 6.0f}, {"makeup", 2.0f}, {"auto_gain", 0.0f},
            {"sc_hpf", 60.0f}, {"ext_sc", 0.0f}, {"lookahead", 0.0f}, {"all_buttons", 0.0f},
            {"arc_release", 1.0f}, {"gate_thresh", -72.0f}, {"ceiling_limit", 0.0f},
            {"mix", 100.0f}, {"output_gain", 0.0f}
        }}
    };
}

} // namespace angeldaw
