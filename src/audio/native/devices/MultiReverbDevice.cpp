#include "MultiReverbDevice.h"
#include "../../../ui/theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <juce_audio_formats/juce_audio_formats.h>

namespace angeldaw {

namespace {
constexpr float kTwoPi = 6.28318530717958647692f;
constexpr float kPi    = 3.14159265358979323846f;
constexpr float kSvfK  = 1.41421356f;
constexpr float kInvSqrt8 = 0.35355339059327376f; // 1 / sqrt(8) for orthogonal Hadamard H_8
constexpr float kDuckThresholdDb = -22.0f;

int nextPowerOfTwo(int v) noexcept {
    int p = 1;
    while (p < v) p <<= 1;
    return p;
}

// Fast in-place 8-point orthogonal Walsh-Hadamard transform (no allocations)
inline void hadamard8(std::array<float, 8>& v) noexcept {
    for (int i = 0; i < 8; i += 2) {
        const float a = v[static_cast<size_t>(i)];
        const float b = v[static_cast<size_t>(i + 1)];
        v[static_cast<size_t>(i)]     = a + b;
        v[static_cast<size_t>(i + 1)] = a - b;
    }
    for (int i = 0; i < 8; i += 4) {
        for (int j = 0; j < 2; ++j) {
            const float a = v[static_cast<size_t>(i + j)];
            const float b = v[static_cast<size_t>(i + j + 2)];
            v[static_cast<size_t>(i + j)]     = a + b;
            v[static_cast<size_t>(i + j + 2)] = a - b;
        }
    }
    for (int j = 0; j < 4; ++j) {
        const float a = v[static_cast<size_t>(j)];
        const float b = v[static_cast<size_t>(j + 4)];
        v[static_cast<size_t>(j)]     = (a + b) * kInvSqrt8;
        v[static_cast<size_t>(j + 4)] = (a - b) * kInvSqrt8;
    }
}

struct XorShift32 {
    uint32_t state = 0x13572468u;
    explicit XorShift32(uint32_t seed) : state(seed ? seed : 0x13572468u) {}
    float nextBipolar() noexcept {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return static_cast<float>(static_cast<int32_t>(state)) * 4.6566128730773926e-10f; // [-1, 1]
    }
};
} // namespace

MultiReverbDevice::MultiReverbDevice()
    : NativeDeviceBase(createParameterLayout(), true /* hasSidechainBus */, true /* useBaseMixAndOutput */) {
    auto& apvts = getApvts();
    modeParam_         = apvts.getRawParameterValue("mode");
    freezeParam_       = apvts.getRawParameterValue("freeze");
    preDelaySyncParam_ = apvts.getRawParameterValue("pre_delay_sync");
    preDelayDivParam_  = apvts.getRawParameterValue("pre_delay_div");

    decaySmooth_       = registerSmoothedParam("decay", 0.020);
    preDelaySmooth_    = registerSmoothedParam("pre_delay", 0.015);
    sizeSmooth_        = registerSmoothedParam("size", 0.025);
    diffusionSmooth_   = registerSmoothedParam("diffusion", 0.015);
    modulationSmooth_  = registerSmoothedParam("modulation", 0.015);
    lowCutSmooth_      = registerSmoothedParam("low_cut", 0.015);
    highCutSmooth_     = registerSmoothedParam("high_cut", 0.015);
    widthSmooth_       = registerSmoothedParam("width", 0.015);
    shimmerSmooth_     = registerSmoothedParam("shimmer", 0.020);
    duckAmountSmooth_  = registerSmoothedParam("duck_amount", 0.015);
    duckReleaseSmooth_ = registerSmoothedParam("duck_release", 0.020);

    apvts.addParameterListener("ir_preset", this);
    apvts.addParameterListener("ir_reverse", this);
    apvts.addParameterListener("ir_trim", this);
}

MultiReverbDevice::~MultiReverbDevice() {
    auto& apvts = getApvts();
    apvts.removeParameterListener("ir_preset", this);
    apvts.removeParameterListener("ir_reverse", this);
    apvts.removeParameterListener("ir_trim", this);
}

juce::Colour MultiReverbDevice::getAccentColour() const {
    return Palette::accentTeal;
}

juce::AudioProcessorValueTreeState::ParameterLayout MultiReverbDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // Put 4 core float parameters first for NativeDeviceStripView's 4 core knobs
    juce::NormalisableRange<float> decayRange(0.2f, 30.0f, 0.05f);
    decayRange.setSkewForCentre(3.2f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"decay", 1}, "Decay", decayRange, 3.2f,
        juce::AudioParameterFloatAttributes().withLabel("s")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"pre_delay", 1}, "Pre-Delay",
        juce::NormalisableRange<float>(0.0f, 200.0f, 0.5f), 18.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"size", 1}, "Size",
        juce::NormalisableRange<float>(0.2f, 2.0f, 0.01f), 1.0f));

    addStandardMixOutputParams(layout, 28.0f, 0.0f);

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"mode", 1}, "Mode",
        juce::StringArray{"Room", "Hall", "Plate", "Shimmer", "Convolution"}, 1)); // Hall default

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"pre_delay_sync", 1}, "Pre-Delay Sync", false));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"pre_delay_div", 1}, "Pre-Delay Div",
        juce::StringArray{
            "1/32", "1/16T", "1/16", "1/16D",
            "1/8T", "1/8", "1/8D",
            "1/4T", "1/4", "1/4D",
            "1/2T", "1/2", "1/2D",
            "1 Bar", "2 Bars"
        }, 2)); // 1/16 default

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"diffusion", 1}, "Diffusion",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 75.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"modulation", 1}, "Modulation",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 30.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    juce::NormalisableRange<float> lcRange(20.0f, 800.0f, 1.0f);
    lcRange.setSkewForCentre(140.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"low_cut", 1}, "Low Cut", lcRange, 70.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    juce::NormalisableRange<float> hcRange(1000.0f, 20000.0f, 1.0f);
    hcRange.setSkewForCentre(5500.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"high_cut", 1}, "High Cut", hcRange, 8500.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"width", 1}, "Width",
        juce::NormalisableRange<float>(0.0f, 200.0f, 0.5f), 100.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"freeze", 1}, "Freeze", false));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"shimmer", 1}, "Shimmer",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 35.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"duck_amount", 1}, "Duck",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"duck_release", 1}, "Duck Rel",
        juce::NormalisableRange<float>(20.0f, 600.0f, 1.0f), 180.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    // Convolution IR parameters
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"ir_preset", 1}, "IR Preset",
        juce::StringArray{
            "Studio Vocal Booth",
            "Concert Hall",
            "Vintage Plate",
            "Spring Tank",
            "Tiled Chamber",
            "Dark Warehouse",
            "Custom IR"
        }, 1)); // Concert Hall default

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"ir_reverse", 1}, "IR Reverse", false));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"ir_trim", 1}, "IR Trim",
        juce::NormalisableRange<float>(10.0f, 100.0f, 0.5f), 100.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    return layout;
}

float MultiReverbDevice::divisionIndexToBeats(int index) noexcept {
    static constexpr float kBeats[15] = {
        0.125f, 0.16666667f, 0.25f, 0.375f,
        0.33333333f, 0.5f, 0.75f,
        0.66666667f, 1.0f, 1.5f,
        1.33333333f, 2.0f, 3.0f,
        4.0f, 8.0f
    };
    return kBeats[std::clamp(index, 0, 14)];
}

void MultiReverbDevice::parameterChanged(const juce::String& parameterID, float) {
    if (parameterID == "ir_preset") {
        const int idx = static_cast<int>(std::lround(getParamValue("ir_preset", 1.0f)));
        if (idx < kNumFactoryIrs) {
            hasCustomIr_ = false;
        }
        rebuildActiveIr();
    } else if (parameterID == "ir_reverse" || parameterID == "ir_trim") {
        rebuildActiveIr();
    }
}

juce::AudioBuffer<float> MultiReverbDevice::generateFactoryIr(int index, double sampleRate) const {
    const double sr = std::max(8000.0, sampleRate);
    const int idx = std::clamp(index, 0, kNumFactoryIrs - 1);

    struct IrSpec {
        float lengthSec;
        float rt60Sec;
        float lpCutHz;
        float earlyDensity;
        float springChirp;
        uint32_t seed;
    };
    static constexpr IrSpec kSpecs[kNumFactoryIrs] = {
        { 0.55f, 0.45f, 9500.0f,  0.45f, 0.0f, 0x10102021u }, // 0: Studio Vocal Booth
        { 2.80f, 2.60f, 7500.0f,  0.22f, 0.0f, 0x20203031u }, // 1: Concert Hall
        { 2.00f, 1.80f, 12500.0f, 0.35f, 0.0f, 0x30304041u }, // 2: Vintage Plate
        { 1.55f, 1.40f, 5200.0f,  0.30f, 1.0f, 0x40405051u }, // 3: Spring Tank
        { 1.05f, 0.90f, 10500.0f, 0.42f, 0.0f, 0x50506061u }, // 4: Tiled Chamber
        { 4.00f, 3.80f, 3200.0f,  0.16f, 0.0f, 0x60607071u }  // 5: Dark Warehouse
    };

    const auto& sp = kSpecs[idx];
    const int numSamples = std::max(256, static_cast<int>(std::ceil(sp.lengthSec * sr)));
    juce::AudioBuffer<float> ir(2, numSamples);
    ir.clear();

    XorShift32 rngL(sp.seed);
    XorShift32 rngR(sp.seed ^ 0x9E3779B9u);

    const float decayRate = -6.907755f / std::max(0.05f, sp.rt60Sec * static_cast<float>(sr));
    const float lpAlpha = 1.0f - std::exp(-kTwoPi * std::min(sp.lpCutHz, static_cast<float>(sr * 0.45)) / static_cast<float>(sr));
    float lpL = 0.0f;
    float lpR = 0.0f;

    float* pL = ir.getWritePointer(0);
    float* pR = ir.getWritePointer(1);

    // Immediate impulse onset + early reflection taps
    pL[0] = 0.7f;
    pR[0] = 0.7f;
    for (int tap = 1; tap <= 8; ++tap) {
        const int posL = std::clamp(static_cast<int>((0.0025 * tap * tap) * sr), 1, numSamples - 1);
        const int posR = std::clamp(static_cast<int>((0.0028 * tap * tap + 0.0011) * sr), 1, numSamples - 1);
        const float amp = sp.earlyDensity / std::sqrt(static_cast<float>(tap));
        pL[posL] += amp * (tap % 2 == 0 ? 1.0f : -1.0f);
        pR[posR] += amp * (tap % 2 == 0 ? -1.0f : 1.0f);
    }

    for (int i = 1; i < numSamples; ++i) {
        const float env = std::exp(decayRate * static_cast<float>(i));
        float nL = rngL.nextBipolar() * env;
        float nR = rngR.nextBipolar() * env;

        if (sp.springChirp > 0.0f) {
            const float t = static_cast<float>(i) / static_cast<float>(sr);
            const float chirp = std::sin(kTwoPi * (140.0f + 420.0f * std::exp(-t * 4.0f)) * t);
            nL = 0.65f * nL + 0.35f * chirp * env;
            nR = 0.65f * nR - 0.35f * chirp * env;
        }

        lpL += lpAlpha * (nL - lpL);
        lpR += lpAlpha * (nR - lpR);
        pL[i] += lpL;
        pR[i] += lpR;
    }

    // Smooth 10 ms tail fade-out to zero
    const int fadeOut = std::min(numSamples / 4, static_cast<int>(0.010 * sr));
    for (int i = 0; i < fadeOut; ++i) {
        const float w = 0.5f * (1.0f + std::cos(kPi * static_cast<float>(i) / static_cast<float>(std::max(1, fadeOut))));
        pL[numSamples - 1 - i] *= (1.0f - w);
        pR[numSamples - 1 - i] *= (1.0f - w);
    }

    return ir;
}

void MultiReverbDevice::rebuildActiveIr() {
    const double sr = std::max(8000.0, sampleRate_);
    const int presetIdx = static_cast<int>(std::lround(getParamValue("ir_preset", 1.0f)));
    const bool reverse = getParamValue("ir_reverse", 0.0f) >= 0.5f;
    const float trimPct = std::clamp(getParamValue("ir_trim", 100.0f), 10.0f, 100.0f);

    juce::AudioBuffer<float> src;
    double srcSr = sr;
    if (hasCustomIr_ && presetIdx == kNumFactoryIrs && customIrBuffer_.getNumSamples() > 0) {
        src.makeCopyOf(customIrBuffer_);
        srcSr = customIrSampleRate_;
    } else {
        src = generateFactoryIr(std::clamp(presetIdx, 0, kNumFactoryIrs - 1), sr);
        srcSr = sr;
    }

    const int fullLen = src.getNumSamples();
    const int trimmedLen = std::max(64, static_cast<int>(std::lround(fullLen * (trimPct * 0.01f))));
    juce::AudioBuffer<float> shaped(2, trimmedLen);
    for (int ch = 0; ch < 2; ++ch) {
        const int srcCh = std::min(ch, src.getNumChannels() - 1);
        shaped.copyFrom(ch, 0, src, srcCh, 0, trimmedLen);
    }

    // Apply smooth 15 ms fade-out at trimmed boundary
    const int fadeLen = std::min(trimmedLen / 3, static_cast<int>(0.015 * srcSr));
    for (int i = 0; i < fadeLen; ++i) {
        const float g = 0.5f * (1.0f - std::cos(kPi * static_cast<float>(i) / static_cast<float>(std::max(1, fadeLen))));
        shaped.setSample(0, trimmedLen - 1 - i, shaped.getSample(0, trimmedLen - 1 - i) * g);
        shaped.setSample(1, trimmedLen - 1 - i, shaped.getSample(1, trimmedLen - 1 - i) * g);
    }

    if (reverse) {
        for (int ch = 0; ch < 2; ++ch) {
            float* ptr = shaped.getWritePointer(ch);
            std::reverse(ptr, ptr + trimmedLen);
        }
    }

    // Update 128-bin waveform envelope for UI
    float maxEnv = 1e-6f;
    std::array<float, kIrEnvelopeBins> envBins{};
    for (int b = 0; b < kIrEnvelopeBins; ++b) {
        const int s0 = (b * trimmedLen) / kIrEnvelopeBins;
        const int s1 = std::max(s0 + 1, ((b + 1) * trimmedLen) / kIrEnvelopeBins);
        float pk = 0.0f;
        for (int i = s0; i < s1 && i < trimmedLen; ++i) {
            pk = std::max(pk, std::max(std::abs(shaped.getSample(0, i)), std::abs(shaped.getSample(1, i))));
        }
        envBins[static_cast<size_t>(b)] = pk;
        maxEnv = std::max(maxEnv, pk);
    }
    for (int b = 0; b < kIrEnvelopeBins; ++b) {
        irEnvelope_[static_cast<size_t>(b)].store(envBins[static_cast<size_t>(b)] / maxEnv, std::memory_order_relaxed);
    }

    convolution_.loadImpulseResponse(
        std::move(shaped),
        srcSr,
        juce::dsp::Convolution::Stereo::yes,
        juce::dsp::Convolution::Trim::no,
        juce::dsp::Convolution::Normalise::yes);
}

void MultiReverbDevice::loadFactoryIr(int index) {
    hasCustomIr_ = false;
    if (auto* p = getApvts().getParameter("ir_preset")) {
        p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(std::clamp(index, 0, kNumFactoryIrs - 1))));
    }
    rebuildActiveIr();
}

bool MultiReverbDevice::loadCustomIrFile(const juce::File& file) {
    if (!file.existsAsFile()) return false;
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(fm.createReaderFor(file));
    if (!reader || reader->lengthInSamples <= 0) return false;

    const int maxSamples = static_cast<int>(std::min<int64_t>(reader->lengthInSamples, static_cast<int64_t>(reader->sampleRate * 12.0)));
    const int numCh = std::clamp(static_cast<int>(reader->numChannels), 1, 2);
    juce::AudioBuffer<float> loaded(numCh, maxSamples);
    reader->read(&loaded, 0, maxSamples, 0, true, numCh > 1);

    customIrBuffer_ = std::move(loaded);
    customIrSampleRate_ = std::max(8000.0, reader->sampleRate);
    customIrPath_ = file.getFullPathName().toStdString();
    hasCustomIr_ = true;

    if (auto* p = getApvts().getParameter("ir_preset")) {
        p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(kNumFactoryIrs)));
    }
    rebuildActiveIr();
    return true;
}

std::string MultiReverbDevice::getCustomIrName() const {
    if (!hasCustomIr_ || customIrPath_.empty()) return {};
    return juce::File(customIrPath_).getFileName().toStdString();
}

std::string MultiReverbDevice::getCustomIrPath() const {
    return customIrPath_;
}

std::array<float, MultiReverbDevice::kIrEnvelopeBins> MultiReverbDevice::getIrEnvelopeSnapshot() const noexcept {
    std::array<float, kIrEnvelopeBins> out{};
    for (int i = 0; i < kIrEnvelopeBins; ++i) {
        out[static_cast<size_t>(i)] = irEnvelope_[static_cast<size_t>(i)].load(std::memory_order_relaxed);
    }
    return out;
}

void MultiReverbDevice::getStateInformation(juce::MemoryBlock& destData) {
    getApvts().state.setProperty("customIrPath", juce::String(customIrPath_), nullptr);
    NativeDeviceBase::getStateInformation(destData);
}

void MultiReverbDevice::setStateInformation(const void* data, int sizeInBytes) {
    NativeDeviceBase::setStateInformation(data, sizeInBytes);
    const auto irPath = getApvts().state.getProperty("customIrPath").toString();
    if (irPath.isNotEmpty()) {
        juce::File f(irPath);
        if (f.existsAsFile()) {
            loadCustomIrFile(f);
            return;
        }
    }
    hasCustomIr_ = false;
    rebuildActiveIr();
}

void MultiReverbDevice::prepareNative(double sampleRate, int maxBlockSize) {
    sampleRate_ = std::max(8000.0, sampleRate);
    maxBlockSize_ = std::max(16, maxBlockSize);
    const double scale = sampleRate_ / 44100.0;

    // Pre-delay up to 2.0 s for free & tempo-synced pre-delay
    const int preDelayCap = nextPowerOfTwo(static_cast<int>(std::ceil(sampleRate_ * 2.1)) + 16);
    preDelayL_.allocate(preDelayCap);
    preDelayR_.allocate(preDelayCap);

    // 4-stage all-pass input diffusers
    static constexpr int kDiffBaseL[kNumDiffusers] = { 142, 107, 379, 277 };
    static constexpr int kDiffBaseR[kNumDiffusers] = { 163, 127, 401, 307 };
    for (int d = 0; d < kNumDiffusers; ++d) {
        const int maxLenL = static_cast<int>(std::ceil(kDiffBaseL[d] * scale * 2.2)) + 16;
        const int maxLenR = static_cast<int>(std::ceil(kDiffBaseR[d] * scale * 2.2)) + 16;
        diffusersL_[static_cast<size_t>(d)].allocate(nextPowerOfTwo(maxLenL));
        diffusersR_[static_cast<size_t>(d)].allocate(nextPowerOfTwo(maxLenR));
        diffusersL_[static_cast<size_t>(d)].delaySamples = std::max(8, static_cast<int>(std::lround(kDiffBaseL[d] * scale)));
        diffusersR_[static_cast<size_t>(d)].delaySamples = std::max(8, static_cast<int>(std::lround(kDiffBaseR[d] * scale)));
    }

    // 8 mutually prime FDN base lengths at 44.1 kHz
    static constexpr int kFdnBase[kNumFdnChannels] = {
        1249, 1487, 1741, 2017, 2311, 2609, 2903, 3191
    };
    for (int c = 0; c < kNumFdnChannels; ++c) {
        const int maxLen = static_cast<int>(std::ceil(kFdnBase[c] * scale * 2.5)) + 128;
        fdnLines_[static_cast<size_t>(c)].allocate(nextPowerOfTwo(maxLen));
        fdnLfoPhase_[static_cast<size_t>(c)] = kTwoPi * (static_cast<float>(c) / static_cast<float>(kNumFdnChannels));
    }

    // Shimmer +12 st granular buffer
    shimmerGrainSamples_ = static_cast<float>(std::max(256.0, 0.045 * sampleRate_));
    const int shimCap = nextPowerOfTwo(static_cast<int>(std::ceil(shimmerGrainSamples_ * 4.0f)) + 32);
    shimmerBufL_.allocate(shimCap);
    shimmerBufR_.allocate(shimCap);

    duckAttackCoeff_ = 1.0f - std::exp(-1.0f / static_cast<float>(0.002 * sampleRate_));
    convScDetL_.assign(static_cast<size_t>(maxBlockSize_), 0.0f);
    convScDetR_.assign(static_cast<size_t>(maxBlockSize_), 0.0f);

    juce::dsp::ProcessSpec spec{ sampleRate_, static_cast<juce::uint32>(maxBlockSize_), 2 };
    convolution_.prepare(spec);
    rebuildActiveIr();
}

void MultiReverbDevice::resetNative() {
    preDelayL_.clear();
    preDelayR_.clear();
    inHpL_.reset(); inHpR_.reset();
    inLpL_.reset(); inLpR_.reset();

    for (int d = 0; d < kNumDiffusers; ++d) {
        diffusersL_[static_cast<size_t>(d)].clear();
        diffusersR_[static_cast<size_t>(d)].clear();
    }
    for (int c = 0; c < kNumFdnChannels; ++c) {
        fdnLines_[static_cast<size_t>(c)].clear();
        fdnDampState_[static_cast<size_t>(c)] = 0.0f;
    }
    shimmerBufL_.clear();
    shimmerBufR_.clear();
    shimmerGrainPhase_ = 0.0f;
    convolution_.reset();

    duckEnv_ = 0.0f;
    setGainReductionDb(0.0f);
    lastDuckGrDb_.store(0.0f, std::memory_order_relaxed);
}

void MultiReverbDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                             juce::MidiBuffer& /*midiMessages*/,
                                             const MusicalContext& ctx) {
    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0) return;

    const int mode = modeParam_ ? static_cast<int>(std::lround(modeParam_->load(std::memory_order_relaxed))) : 1;
    const bool freeze = freezeParam_ ? (freezeParam_->load(std::memory_order_relaxed) >= 0.5f) : false;
    const bool preDelaySync = preDelaySyncParam_ ? (preDelaySyncParam_->load(std::memory_order_relaxed) >= 0.5f) : false;
    const int preDelayDivIdx = preDelayDivParam_ ? static_cast<int>(std::lround(preDelayDivParam_->load(std::memory_order_relaxed))) : 2;

    const float sr = static_cast<float>(sampleRate_);
    const float srScale = sr / 44100.0f;
    const double bpm = std::clamp(ctx.bpm, 20.0, 300.0);
    const float syncPreSamples = std::clamp(
        divisionIndexToBeats(preDelayDivIdx) * static_cast<float>((60.0 / bpm) * sampleRate_),
        0.0f, sr * 2.0f);

    const auto* scBuf = getExternalSidechainBuffer();
    const bool useExtSc = (scBuf != nullptr && scBuf->getNumSamples() >= numSamples && scBuf->getNumChannels() > 0);
    const float* scL = useExtSc ? scBuf->getReadPointer(0) : buffer.getReadPointer(0);
    const float* scR = useExtSc
        ? (scBuf->getNumChannels() > 1 ? scBuf->getReadPointer(1) : scL)
        : (buffer.getNumChannels() > 1 ? buffer.getReadPointer(1) : buffer.getReadPointer(0));

    float* outL = buffer.getWritePointer(0);
    float* outR = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : outL;

    // -------------------------------------------------------------------------
    // Convolution Mode: Pre-Delay + Input EQ -> juce::dsp::Convolution -> Width + Ducker
    // -------------------------------------------------------------------------
    if (mode == static_cast<int>(ReverbMode::Convolution)) {
        const int detLimit = std::min(numSamples, static_cast<int>(convScDetL_.size()));
        for (int i = 0; i < detLimit; ++i) {
            convScDetL_[static_cast<size_t>(i)] = scL[i];
            convScDetR_[static_cast<size_t>(i)] = scR[i];
        }

        float lastWidth = 1.0f;
        float lastDuckAmt = 0.0f;
        float lastDuckRelMs = 180.0f;

        for (int i = 0; i < numSamples; ++i) {
            const float inL = outL[i];
            const float inR = outR[i];

            decaySmooth_->skip(1);
            sizeSmooth_->skip(1);
            diffusionSmooth_->skip(1);
            modulationSmooth_->skip(1);
            shimmerSmooth_->skip(1);

            const float preDelayMs = std::clamp(preDelaySmooth_->getNext(), 0.0f, 200.0f);
            const float preSamples = preDelaySync ? syncPreSamples : (preDelayMs * 0.001f * sr);
            const float lowCutHz = std::clamp(lowCutSmooth_->getNext(), 20.0f, 800.0f);
            const float highCutHz = std::clamp(highCutSmooth_->getNext(), 1000.0f, std::min(20000.0f, sr * 0.45f));
            lastWidth = std::clamp(widthSmooth_->getNext() * 0.01f, 0.0f, 2.0f);
            lastDuckAmt = std::clamp(duckAmountSmooth_->getNext() * 0.01f, 0.0f, 1.0f);
            lastDuckRelMs = std::clamp(duckReleaseSmooth_->getNext(), 20.0f, 600.0f);

            preDelayL_.write(inL);
            preDelayR_.write(inR);
            float pdL = preSamples >= 1.0f ? preDelayL_.readLinear(preSamples) : inL;
            float pdR = preSamples >= 1.0f ? preDelayR_.readLinear(preSamples) : inR;

            const float hpG = std::tan(kPi * lowCutHz / sr);
            const float lpG = std::tan(kPi * highCutHz / sr);
            float dummyLp = 0.0f, dummyHp = 0.0f;
            inHpL_.process(pdL, hpG, kSvfK, dummyLp, pdL);
            inHpR_.process(pdR, hpG, kSvfK, dummyLp, pdR);
            inLpL_.process(pdL, lpG, kSvfK, pdL, dummyHp);
            inLpR_.process(pdR, lpG, kSvfK, pdR, dummyHp);

            outL[i] = pdL;
            if (buffer.getNumChannels() > 1) {
                outR[i] = pdR;
            }
        }

        const int chCount = std::min(2, buffer.getNumChannels());
        float* ptrs[2] = { outL, outR };
        juce::dsp::AudioBlock<float> block(ptrs, static_cast<size_t>(chCount), static_cast<size_t>(numSamples));
        juce::dsp::ProcessContextReplacing<float> context(block);
        convolution_.process(context);

        float maxGrDb = 0.0f;
        const float relCoeff = 1.0f - std::exp(-1.0f / std::max(1.0f, lastDuckRelMs * 0.001f * sr));
        for (int i = 0; i < numSamples; ++i) {
            float wetL = outL[i];
            float wetR = outR[i];

            if (lastWidth != 1.0f) {
                const float mid  = 0.5f * (wetL + wetR);
                const float side = 0.5f * (wetL - wetR) * lastWidth;
                wetL = mid + side;
                wetR = mid - side;
            }

            const float dL = (i < detLimit) ? convScDetL_[static_cast<size_t>(i)] : 0.0f;
            const float dR = (i < detLimit) ? convScDetR_[static_cast<size_t>(i)] : 0.0f;
            const float detSample = std::max(std::abs(dL), std::abs(dR));
            if (detSample > duckEnv_) {
                duckEnv_ += duckAttackCoeff_ * (detSample - duckEnv_);
            } else {
                duckEnv_ += relCoeff * (detSample - duckEnv_);
            }

            float grDb = 0.0f;
            if (lastDuckAmt > 0.001f && duckEnv_ > 1.0e-6f) {
                const float envDb = 20.0f * std::log10(duckEnv_);
                const float excessDb = envDb - kDuckThresholdDb;
                if (excessDb > 0.0f) {
                    grDb = std::min(24.0f, excessDb * lastDuckAmt);
                    const float duckGain = std::pow(10.0f, -grDb / 20.0f);
                    wetL *= duckGain;
                    wetR *= duckGain;
                }
            }
            maxGrDb = std::max(maxGrDb, grDb);

            outL[i] = wetL;
            if (buffer.getNumChannels() > 1) {
                outR[i] = wetR;
            }
            pushScopeSample(0.5f * (wetL + wetR));
        }

        setGainReductionDb(maxGrDb);
        lastDuckGrDb_.store(maxGrDb, std::memory_order_relaxed);
        return;
    }

    // -------------------------------------------------------------------------
    // Algorithmic FDN Modes (Room, Hall, Plate, Shimmer)
    // -------------------------------------------------------------------------
    static constexpr float kFdnBase[kNumFdnChannels] = {
        1249.0f, 1487.0f, 1741.0f, 2017.0f, 2311.0f, 2609.0f, 2903.0f, 3191.0f
    };
    static constexpr float kLfoRatesHz[kNumFdnChannels] = {
        0.37f, 0.43f, 0.51f, 0.59f, 0.67f, 0.73f, 0.83f, 0.91f
    };

    float modeSizeScale = 1.0f;
    float modeDampScale = 1.0f;
    float earlyMix = 0.14f;
    if (mode == static_cast<int>(ReverbMode::Room)) {
        modeSizeScale = 0.68f;
        modeDampScale = 0.90f;
        earlyMix = 0.24f;
    } else if (mode == static_cast<int>(ReverbMode::Plate)) {
        modeSizeScale = 0.85f;
        modeDampScale = 1.25f;
        earlyMix = 0.20f;
    } else if (mode == static_cast<int>(ReverbMode::Shimmer)) {
        modeSizeScale = 1.15f;
        modeDampScale = 1.05f;
        earlyMix = 0.12f;
    }

    const float grainInc = 1.0f / shimmerGrainSamples_;
    float maxGrDb = 0.0f;

    for (int i = 0; i < numSamples; ++i) {
        const float inL = outL[i];
        const float inR = outR[i];

        const float decaySec = std::clamp(decaySmooth_->getNext(), 0.2f, 30.0f);
        const float preDelayMs = std::clamp(preDelaySmooth_->getNext(), 0.0f, 200.0f);
        const float preSamples = preDelaySync ? syncPreSamples : (preDelayMs * 0.001f * sr);
        const float size = std::clamp(sizeSmooth_->getNext(), 0.2f, 2.0f) * modeSizeScale;
        const float diffCoeff = std::clamp(diffusionSmooth_->getNext() * 0.01f, 0.0f, 1.0f) * 0.74f;
        const float modAmt = std::clamp(modulationSmooth_->getNext() * 0.01f, 0.0f, 1.0f);
        const float lowCutHz = std::clamp(lowCutSmooth_->getNext(), 20.0f, 800.0f);
        const float highCutHz = std::clamp(highCutSmooth_->getNext(), 1000.0f, std::min(20000.0f, sr * 0.45f));
        const float width = std::clamp(widthSmooth_->getNext() * 0.01f, 0.0f, 2.0f);
        const float shimmerAmt = (mode == static_cast<int>(ReverbMode::Shimmer))
            ? std::clamp(shimmerSmooth_->getNext() * 0.01f, 0.0f, 1.0f)
            : 0.0f;
        const float duckAmt = std::clamp(duckAmountSmooth_->getNext() * 0.01f, 0.0f, 1.0f);
        const float duckRelMs = std::clamp(duckReleaseSmooth_->getNext(), 20.0f, 600.0f);

        // Pre-delay
        preDelayL_.write(freeze ? 0.0f : inL);
        preDelayR_.write(freeze ? 0.0f : inR);
        float pdL = preSamples >= 1.0f ? preDelayL_.readLinear(preSamples) : (freeze ? 0.0f : inL);
        float pdR = preSamples >= 1.0f ? preDelayR_.readLinear(preSamples) : (freeze ? 0.0f : inR);

        // Input EQ (Low Cut + High Cut)
        const float hpG = std::tan(kPi * lowCutHz / sr);
        const float lpG = std::tan(kPi * highCutHz / sr);
        float dummyLp = 0.0f, dummyHp = 0.0f;
        inHpL_.process(pdL, hpG, kSvfK, dummyLp, pdL);
        inHpR_.process(pdR, hpG, kSvfK, dummyLp, pdR);
        inLpL_.process(pdL, lpG, kSvfK, pdL, dummyHp);
        inLpR_.process(pdR, lpG, kSvfK, pdR, dummyHp);

        // 4-stage all-pass input diffusers (also provides immediate early onset at Pre-Delay)
        float diffL = pdL;
        float diffR = pdR;
        const float diffScale = std::clamp(size, 0.35f, 1.8f);
        for (int d = 0; d < kNumDiffusers; ++d) {
            const int lenL = static_cast<int>(diffusersL_[static_cast<size_t>(d)].delaySamples * diffScale);
            const int lenR = static_cast<int>(diffusersR_[static_cast<size_t>(d)].delaySamples * diffScale);
            diffL = diffusersL_[static_cast<size_t>(d)].process(diffL, diffCoeff, lenL);
            diffR = diffusersR_[static_cast<size_t>(d)].process(diffR, diffCoeff, lenR);
        }

        // Read 8 FDN delay lines with lush chorus-style LFO modulation
        std::array<float, kNumFdnChannels> fdnOut{};
        const float modDepthSamples = modAmt * 24.0f * srScale;

        for (int c = 0; c < kNumFdnChannels; ++c) {
            const float lfo = std::sin(fdnLfoPhase_[static_cast<size_t>(c)]);
            fdnLfoPhase_[static_cast<size_t>(c)] += kTwoPi * kLfoRatesHz[c] / sr;
            if (fdnLfoPhase_[static_cast<size_t>(c)] >= kTwoPi) {
                fdnLfoPhase_[static_cast<size_t>(c)] -= kTwoPi;
            }

            const float baseLen = kFdnBase[c] * srScale * size;
            const float tapLen = std::max(8.0f, baseLen + lfo * modDepthSamples);
            fdnOut[static_cast<size_t>(c)] = fdnLines_[static_cast<size_t>(c)].readLinear(tapLen);
        }

        // 1-pole damping LP in feedback loop
        const float dampFreq = std::clamp(highCutHz * modeDampScale, 800.0f, sr * 0.45f);
        const float dampCoeff = freeze ? 0.995f : (1.0f - std::exp(-kTwoPi * dampFreq / sr));

        std::array<float, kNumFdnChannels> damped = fdnOut;
        for (int c = 0; c < kNumFdnChannels; ++c) {
            if (!freeze) {
                fdnDampState_[static_cast<size_t>(c)] += dampCoeff * (damped[static_cast<size_t>(c)] - fdnDampState_[static_cast<size_t>(c)]);
                damped[static_cast<size_t>(c)] = fdnDampState_[static_cast<size_t>(c)];
            }
        }

        std::array<float, kNumFdnChannels> mixed = damped;
        hadamard8(mixed);

        // Shimmer +12 st pitch-shifter inside FDN feedback loop
        float shimL = 0.0f;
        float shimR = 0.0f;
        if (shimmerAmt > 0.001f) {
            const float busL = 0.25f * (mixed[0] + mixed[2] + mixed[4] + mixed[6]);
            const float busR = 0.25f * (mixed[1] + mixed[3] + mixed[5] + mixed[7]);
            shimmerBufL_.write(busL);
            shimmerBufR_.write(busR);

            const float pA = shimmerGrainPhase_;
            const float pB = (pA >= 0.5f) ? (pA - 0.5f) : (pA + 0.5f);
            const float delA = (1.0f - pA) * shimmerGrainSamples_ + 2.0f;
            const float delB = (1.0f - pB) * shimmerGrainSamples_ + 2.0f;
            const float wA = 0.5f * (1.0f - std::cos(kTwoPi * pA));
            const float wB = 1.0f - wA;

            shimL = shimmerBufL_.readLinear(delA) * wA + shimmerBufL_.readLinear(delB) * wB;
            shimR = shimmerBufR_.readLinear(delA) * wA + shimmerBufR_.readLinear(delB) * wB;

            shimmerGrainPhase_ += grainInc;
            if (shimmerGrainPhase_ >= 1.0f) shimmerGrainPhase_ -= 1.0f;
        }

        // Write back into FDN delay lines with RT60-calibrated feedback gains + lush unity injection
        for (int c = 0; c < kNumFdnChannels; ++c) {
            float g = 1.0f;
            if (!freeze) {
                const float delaySec = (kFdnBase[c] * srScale * size) / sr;
                g = std::pow(10.0f, (-3.0f * delaySec) / decaySec);
                g = std::clamp(g, 0.0f, 0.9985f);
            }

            const float inInject = freeze ? 0.0f : ((c & 1) == 0 ? diffL : diffR) * 0.62f;
            float fbSample = mixed[static_cast<size_t>(c)] * g;
            if (shimmerAmt > 0.001f) {
                const float shimTap = ((c & 1) == 0) ? shimL : shimR;
                fbSample = std::tanh(fbSample * (1.0f - 0.30f * shimmerAmt) + shimTap * (shimmerAmt * 0.72f));
            } else {
                // Subtle analog-style soft limiting prevents runaway resonance while keeping dense bloom
                fbSample = std::tanh(fbSample * 0.95f) * 1.0526f;
            }
            fdnLines_[static_cast<size_t>(c)].write(inInject + fbSample);
        }

        // Decorrelated stereo output tap (alternating polarity for huge lush stereo wash)
        const float tailL = 0.48f * (fdnOut[0] - fdnOut[2] + fdnOut[4] - fdnOut[6]);
        const float tailR = 0.48f * (fdnOut[1] + fdnOut[3] - fdnOut[5] - fdnOut[7]);
        float wetL = std::tanh((tailL + diffL * earlyMix) * 0.90f) * 1.11f;
        float wetR = std::tanh((tailR + diffR * earlyMix) * 0.90f) * 1.11f;

        if (width != 1.0f) {
            const float mid  = 0.5f * (wetL + wetR);
            const float side = 0.5f * (wetL - wetR) * width;
            wetL = mid + side;
            wetR = mid - side;
        }

        const float detSample = std::max(std::abs(scL[i]), std::abs(scR[i]));
        const float relCoeff = 1.0f - std::exp(-1.0f / std::max(1.0f, duckRelMs * 0.001f * sr));
        if (detSample > duckEnv_) {
            duckEnv_ += duckAttackCoeff_ * (detSample - duckEnv_);
        } else {
            duckEnv_ += relCoeff * (detSample - duckEnv_);
        }

        float grDb = 0.0f;
        if (duckAmt > 0.001f && duckEnv_ > 1.0e-6f) {
            const float envDb = 20.0f * std::log10(duckEnv_);
            const float excessDb = envDb - kDuckThresholdDb;
            if (excessDb > 0.0f) {
                grDb = std::min(24.0f, excessDb * duckAmt);
                const float duckGain = std::pow(10.0f, -grDb / 20.0f);
                wetL *= duckGain;
                wetR *= duckGain;
            }
        }
        maxGrDb = std::max(maxGrDb, grDb);

        outL[i] = wetL;
        if (buffer.getNumChannels() > 1) {
            outR[i] = wetR;
        }
        pushScopeSample(0.5f * (wetL + wetR));
    }

    setGainReductionDb(maxGrDb);
    lastDuckGrDb_.store(maxGrDb, std::memory_order_relaxed);
}

std::vector<NativeDeviceBase::FactoryPreset> MultiReverbDevice::getFactoryPresets() const {
    return {
        {
            "Return 100% Wet Hall",
            {
                {"mode", 1.0f}, {"decay", 2.8f}, {"pre_delay", 22.0f}, {"size", 1.15f},
                {"diffusion", 80.0f}, {"modulation", 35.0f}, {"low_cut", 120.0f}, {"high_cut", 9000.0f},
                {"width", 110.0f}, {"freeze", 0.0f}, {"duck_amount", 0.0f},
                {"mix", 100.0f}, {"output_gain", 0.0f}
            }
        },
        {
            "Vocal Plate Ducked",
            {
                {"mode", 2.0f}, {"decay", 1.8f}, {"pre_delay", 28.0f}, {"size", 0.90f},
                {"diffusion", 85.0f}, {"modulation", 25.0f}, {"low_cut", 200.0f}, {"high_cut", 9500.0f},
                {"width", 115.0f}, {"freeze", 0.0f}, {"duck_amount", 65.0f}, {"duck_release", 180.0f},
                {"mix", 26.0f}, {"output_gain", 0.0f}
            }
        },
        {
            "Dark Trap Hall",
            {
                {"mode", 1.0f}, {"decay", 3.4f}, {"pre_delay", 15.0f}, {"size", 1.25f},
                {"diffusion", 75.0f}, {"modulation", 30.0f}, {"low_cut", 180.0f}, {"high_cut", 3400.0f},
                {"width", 120.0f}, {"freeze", 0.0f}, {"duck_amount", 45.0f}, {"duck_release", 160.0f},
                {"mix", 30.0f}, {"output_gain", 0.0f}
            }
        },
        {
            "Tight Drum Room",
            {
                {"mode", 0.0f}, {"decay", 0.65f}, {"pre_delay", 6.0f}, {"size", 0.55f},
                {"diffusion", 70.0f}, {"modulation", 15.0f}, {"low_cut", 140.0f}, {"high_cut", 11000.0f},
                {"width", 95.0f}, {"freeze", 0.0f}, {"duck_amount", 0.0f},
                {"mix", 20.0f}, {"output_gain", 0.0f}
            }
        },
        {
            "Celestial Shimmer",
            {
                {"mode", 3.0f}, {"decay", 6.5f}, {"pre_delay", 35.0f}, {"size", 1.40f},
                {"diffusion", 90.0f}, {"modulation", 55.0f}, {"low_cut", 160.0f}, {"high_cut", 12000.0f},
                {"width", 140.0f}, {"freeze", 0.0f}, {"shimmer", 60.0f}, {"duck_amount", 25.0f},
                {"mix", 42.0f}, {"output_gain", 0.0f}
            }
        },
        {
            "Convolution Concert Hall",
            {
                {"mode", 4.0f}, {"ir_preset", 1.0f}, {"ir_reverse", 0.0f}, {"ir_trim", 100.0f},
                {"pre_delay", 18.0f}, {"low_cut", 120.0f}, {"high_cut", 10000.0f},
                {"width", 115.0f}, {"duck_amount", 30.0f}, {"duck_release", 180.0f},
                {"mix", 32.0f}, {"output_gain", 0.0f}
            }
        },
        {
            "Ad-Lib Cave",
            {
                {"mode", 1.0f}, {"decay", 4.8f}, {"pre_delay", 45.0f}, {"size", 1.50f},
                {"diffusion", 85.0f}, {"modulation", 45.0f}, {"low_cut", 220.0f}, {"high_cut", 5500.0f},
                {"width", 135.0f}, {"freeze", 0.0f}, {"duck_amount", 50.0f}, {"duck_release", 200.0f},
                {"mix", 38.0f}, {"output_gain", 0.0f}
            }
        }
    };
}

} // namespace angeldaw
