#include "QuickSamplerDevice.h"
#include "../../../ui/theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
float syncChoiceToBeats(int idx) noexcept {
    switch (idx) {
        case 0: return 0.25f;       // 1/16
        case 1: return 0.5f;        // 1/8
        case 2: return 1.0f;        // 1/4
        case 3: return 2.0f;        // 1/2
        case 4: return 4.0f;        // 1/1
        case 5: return 8.0f;        // 2/1
        case 6: return 1.0f / 3.0f; // 1/8T
        case 7: return 2.0f / 3.0f; // 1/4T
        case 8: return 0.75f;       // 1/8D
        case 9: return 1.5f;        // 1/4D
        default: return 1.0f;
    }
}
} // namespace

QuickSamplerDevice::QuickSamplerDevice()
    : NativeDeviceBase(createParameterLayout(), false, false) {}

juce::Colour QuickSamplerDevice::getAccentColour() const {
    return Palette::accentAmber;
}

juce::AudioProcessorValueTreeState::ParameterLayout QuickSamplerDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"mode", 1}, "Mode",
        juce::StringArray{"Classic", "1-Shot", "Slice"}, 0));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"sample_start", 1}, "Start",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.0001f), 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"sample_end", 1}, "End",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.0001f), 1.0f));
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"reverse", 1}, "Reverse", false));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"gain", 1}, "Gain",
        juce::NormalisableRange<float>(-24.0f, 12.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"pan", 1}, "Pan",
        juce::NormalisableRange<float>(-1.0f, 1.0f, 0.01f), 0.0f));

    // Pitch / Classic
    layout.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{"root_key", 1}, "Sample Key", 0, 127, 60,
        juce::AudioParameterIntAttributes().withStringFromValueFunction([](int v, int) {
            static const char* kNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            const int clamped = std::clamp(v, 0, 127);
            const int note = clamped % 12;
            const int oct = (clamped / 12) - 2; // C3 = 60, C1 = 36
            return juce::String(kNames[note]) + juce::String(oct);
        })));
    layout.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{"transpose", 1}, "Transpose", -24, 24, 0));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"detune", 1}, "Detune",
        juce::NormalisableRange<float>(-50.0f, 50.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("ct")));
    layout.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{"polyphony", 1}, "Voices", 1, 32, 16));
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"mono_legato", 1}, "Mono/Legato", false));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"glide", 1}, "Glide",
        juce::NormalisableRange<float>(0.0f, 500.0f, 0.5f, 0.5f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    // Loop
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"loop_mode", 1}, "Loop Mode",
        juce::StringArray{"Off", "Forward", "PingPong"}, 0));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"loop_start", 1}, "Loop Start",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.0001f), 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"loop_end", 1}, "Loop End",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.0001f), 1.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"loop_xfade", 1}, "Loop Xfade",
        juce::NormalisableRange<float>(0.0f, 200.0f, 0.5f, 0.5f), 5.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    // Amp ADSR
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"amp_attack", 1}, "Attack",
        juce::NormalisableRange<float>(0.5f, 5000.0f, 0.1f, 0.35f), 2.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"amp_decay", 1}, "Decay",
        juce::NormalisableRange<float>(1.0f, 5000.0f, 0.1f, 0.35f), 200.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"amp_sustain", 1}, "Sustain",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 100.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"amp_release", 1}, "Release",
        juce::NormalisableRange<float>(1.0f, 5000.0f, 0.1f, 0.35f), 60.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    // 1-Shot
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"oneshot_gate", 1}, "Gate Mode", false));
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"oneshot_choke", 1}, "Cut Itself", true));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"fade_in", 1}, "Fade In",
        juce::NormalisableRange<float>(0.0f, 500.0f, 0.1f, 0.5f), 1.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"fade_out", 1}, "Fade Out",
        juce::NormalisableRange<float>(0.0f, 500.0f, 0.1f, 0.5f), 2.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"pitch_env_amt", 1}, "Pitch Env",
        juce::NormalisableRange<float>(-24.0f, 24.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("st")));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"pitch_env_decay", 1}, "Pitch Decay",
        juce::NormalisableRange<float>(1.0f, 1000.0f, 0.5f, 0.4f), 45.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    // Slice
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"slice_method", 1}, "Slice Mode",
        juce::StringArray{"Transient", "Beat", "Region", "Manual"}, 0));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"slice_sensitivity", 1}, "Sensitivity",
        juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f), 50.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));
    layout.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{"slice_count", 1}, "Slices", 2, 64, 16));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"slice_play_mode", 1}, "Play Mode",
        juce::StringArray{"Mono", "Poly", "Thru"}, 0));

    // ZDF Filter
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"filter_enabled", 1}, "Filter On", true));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"filter_type", 1}, "Filter Type",
        juce::StringArray{"LP 12dB", "LP 24dB", "HP 12dB", "HP 24dB", "BP 12dB", "Notch"}, 1));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"cutoff", 1}, "Cutoff",
        juce::NormalisableRange<float>(20.0f, 20000.0f, 0.1f, 0.25f), 18000.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"res", 1}, "Resonance",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 15.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"drive", 1}, "Drive",
        juce::NormalisableRange<float>(0.0f, 24.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"key_track", 1}, "Key Track",
        juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    // Filter ADSR
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"filt_attack", 1}, "Filt Attack",
        juce::NormalisableRange<float>(0.5f, 5000.0f, 0.1f, 0.35f), 5.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"filt_decay", 1}, "Filt Decay",
        juce::NormalisableRange<float>(1.0f, 5000.0f, 0.1f, 0.35f), 250.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"filt_sustain", 1}, "Filt Sustain",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 50.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"filt_release", 1}, "Filt Release",
        juce::NormalisableRange<float>(1.0f, 5000.0f, 0.1f, 0.35f), 150.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"filt_env_amt", 1}, "Filt Env Amt",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.5f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    // LFO
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"lfo_target", 1}, "LFO Target",
        juce::StringArray{"None", "Pitch", "Filter", "Volume", "Pan"}, 0));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"lfo_shape", 1}, "LFO Shape",
        juce::StringArray{"Sine", "Tri", "Saw", "Square", "S&H"}, 0));
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"lfo_sync", 1}, "LFO Sync", false));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"lfo_rate", 1}, "LFO Rate",
        juce::NormalisableRange<float>(0.05f, 20.0f, 0.01f, 0.4f), 2.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"lfo_rate_sync", 1}, "LFO Sync Rate",
        juce::StringArray{"1/16", "1/8", "1/4", "1/2", "1/1", "2/1", "1/8T", "1/4T", "1/8D", "1/4D"}, 2));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"lfo_depth", 1}, "LFO Depth",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    // Velocity
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"vel_to_vol", 1}, "Vel -> Vol",
        juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f), 80.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"vel_to_filter", 1}, "Vel -> Filt",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 1.0f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"vel_to_start", 1}, "Vel -> Start",
        juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    // Warp / Time-Stretch
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"warp_mode", 1}, "Warp Mode",
        juce::StringArray{"Repitch", "Warp Beats", "Warp Complex"}, 0));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"source_bpm", 1}, "Source BPM",
        juce::NormalisableRange<float>(40.0f, 240.0f, 0.1f), 120.0f));

    // LFO 2
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"lfo2_target", 1}, "LFO 2 Target",
        juce::StringArray{"None", "Pitch", "Filter", "Volume", "Pan"}, 0));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"lfo2_shape", 1}, "LFO 2 Shape",
        juce::StringArray{"Sine", "Tri", "Saw", "Square", "S&H"}, 0));
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"lfo2_sync", 1}, "LFO 2 Sync", false));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"lfo2_rate", 1}, "LFO 2 Rate",
        juce::NormalisableRange<float>(0.05f, 20.0f, 0.01f, 0.4f), 0.7f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"lfo2_rate_sync", 1}, "LFO 2 Sync Rate",
        juce::StringArray{"1/16", "1/8", "1/4", "1/2", "1/1", "2/1", "1/8T", "1/4T", "1/8D", "1/4D"}, 3));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"lfo2_depth", 1}, "LFO 2 Depth",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    // Built-in compact FX strip
    auto pctRangeFx = juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"fx_chorus", 1}, "Chorus", pctRangeFx, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"fx_delay", 1}, "Delay", pctRangeFx, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"fx_reverb", 1}, "Reverb", pctRangeFx, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"fx_lofi", 1}, "Bitcrush", pctRangeFx, 0.0f));

    return layout;
}

std::vector<NativeDeviceBase::FactoryPreset> QuickSamplerDevice::getFactoryPresets() const {
    return {
        { "Init Classic", {
            {"mode", 0.0f}, {"amp_attack", 2.0f}, {"amp_decay", 200.0f}, {"amp_sustain", 100.0f}, {"amp_release", 60.0f},
            {"filter_enabled", 1.0f}, {"cutoff", 18000.0f}, {"res", 15.0f}, {"filt_env_amt", 0.0f}
        }},
        { "808 One-Shot", {
            {"mode", 1.0f}, {"oneshot_gate", 0.0f}, {"oneshot_choke", 1.0f}, {"pitch_env_amt", 12.0f}, {"pitch_env_decay", 35.0f},
            {"filter_enabled", 1.0f}, {"cutoff", 12000.0f}, {"drive", 4.5f}
        }},
        { "Chopped Break", {
            {"mode", 2.0f}, {"slice_method", 0.0f}, {"slice_play_mode", 0.0f},
            {"filter_enabled", 1.0f}, {"cutoff", 16000.0f}, {"res", 18.0f}
        }},
        { "Warm Pad Loop", {
            {"mode", 0.0f}, {"loop_mode", 2.0f}, {"loop_xfade", 40.0f},
            {"amp_attack", 250.0f}, {"amp_release", 600.0f},
            {"cutoff", 2400.0f}, {"res", 25.0f}, {"filt_env_amt", 30.0f},
            {"lfo_target", 2.0f}, {"lfo_rate", 0.35f}, {"lfo_depth", 22.0f}
        }}
    };
}

// =============================================================================
// Sample Management
// =============================================================================
bool QuickSamplerDevice::loadSampleFile(const juce::File& file, const std::string& relPath) {
    auto asset = SampleAsset::loadFromFile(file, relPath);
    if (!asset || !asset->isValid()) return false;
    setSampleAsset(std::move(asset));
    return true;
}

void QuickSamplerDevice::loadSampleAsync(const juce::File& file, const std::string& relPath) {
    SampleAssetLoader::getInstance().loadAsync(file, relPath, [this](std::shared_ptr<const SampleAsset> asset) {
        if (asset && asset->isValid()) {
            setSampleAsset(std::move(asset));
        }
    });
}

void QuickSamplerDevice::setSampleAsset(std::shared_ptr<const SampleAsset> asset) {
    {
        std::lock_guard<std::mutex> lock(assetWriteMutex_);
        const int cur = activeAssetSlot_.load(std::memory_order_relaxed);
        const int next = (cur + 1) % 4;
        assetSlots_[static_cast<size_t>(next)] = asset;
        activeAssetSlot_.store(next, std::memory_order_release);
    }

    if (asset && asset->isValid()) {
        if (auto* p = getApvts().getParameter("root_key")) {
            p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(asset->rootKeyMidi)));
        }
        buildDefaultSlicesForAsset(asset.get());
    }
    assetVersion_.fetch_add(1, std::memory_order_release);
}

std::shared_ptr<const SampleAsset> QuickSamplerDevice::getSampleAsset() const {
    const int idx = activeAssetSlot_.load(std::memory_order_acquire);
    return assetSlots_[static_cast<size_t>(idx)];
}

void QuickSamplerDevice::autoDetectRootKey() {
    auto asset = getSampleAsset();
    if (!asset || !asset->isValid()) return;
    if (auto* p = getApvts().getParameter("root_key")) {
        p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(asset->rootKeyMidi)));
    }
}

void QuickSamplerDevice::normalizeSample() {
    auto asset = getSampleAsset();
    if (!asset || !asset->isValid()) return;
    const float normGain = asset->computePeakNormalizeGain();
    if (std::abs(normGain - 1.0f) < 1e-3f) return;

    juce::AudioBuffer<float> scaled;
    scaled.makeCopyOf(asset->buffer);
    scaled.applyGain(normGain);
    auto normalized = SampleAsset::createFromBuffer(scaled, asset->sampleRate, asset->displayName, asset->rootKeyMidi);
    if (normalized) {
        // Preserve original filePath
        auto mutableCopy = std::make_shared<SampleAsset>(*normalized);
        mutableCopy->filePath = asset->filePath;
        setSampleAsset(std::static_pointer_cast<const SampleAsset>(mutableCopy));
    }
}

// =============================================================================
// Slicing
// =============================================================================
void QuickSamplerDevice::buildDefaultSlicesForAsset(const SampleAsset* asset) {
    if (!asset || !asset->isValid()) return;
    const int method = static_cast<int>(std::lround(getParamValue("slice_method", 0.0f)));
    const float param = (method == 0) ? getParamValue("slice_sensitivity", 50.0f)
                                      : getParamValue("slice_count", 16.0f);
    reslice(method, param);
}

std::vector<float> QuickSamplerDevice::getSliceMarkersNorm() const {
    const int idx = activeSliceSlot_.load(std::memory_order_acquire);
    const int count = sliceCounts_[static_cast<size_t>(idx)];
    const auto& arr = sliceSlots_[static_cast<size_t>(idx)];
    return std::vector<float>(arr.begin(), arr.begin() + std::clamp(count, 0, kMaxSlices));
}

void QuickSamplerDevice::setSliceMarkersNorm(const std::vector<float>& markers) {
    std::vector<float> sorted;
    sorted.reserve(std::min<size_t>(markers.size(), kMaxSlices));
    for (float m : markers) {
        sorted.push_back(std::clamp(m, 0.0f, 0.999f));
    }
    std::sort(sorted.begin(), sorted.end());
    sorted.erase(std::unique(sorted.begin(), sorted.end(), [](float a, float b) {
        return std::abs(a - b) < 0.002f;
    }), sorted.end());

    if (sorted.empty()) {
        sorted.push_back(0.0f);
    }

    std::lock_guard<std::mutex> lock(sliceWriteMutex_);
    const int cur = activeSliceSlot_.load(std::memory_order_relaxed);
    const int next = 1 - cur;
    const int n = std::min(static_cast<int>(sorted.size()), kMaxSlices);
    for (int i = 0; i < n; ++i) {
        sliceSlots_[static_cast<size_t>(next)][static_cast<size_t>(i)] = sorted[static_cast<size_t>(i)];
    }
    sliceCounts_[static_cast<size_t>(next)] = n;
    activeSliceSlot_.store(next, std::memory_order_release);
}

void QuickSamplerDevice::reslice(int sliceMethod, float sensitivityOrCount, double bpm) {
    auto asset = getSampleAsset();
    if (!asset || !asset->isValid() || asset->getNumSamples() <= 0) {
        setSliceMarkersNorm({ 0.0f });
        return;
    }

    const int n = asset->getNumSamples();
    std::vector<float> markers;

    if (sliceMethod == static_cast<int>(SliceMethod::Transient)) {
        const float sens = std::clamp(sensitivityOrCount, 0.0f, 100.0f) * 0.01f;
        const int maxKeep = std::max(1, static_cast<int>(std::round(2.0f + sens * static_cast<float>(kMaxSlices - 2))));
        markers.push_back(0.0f);
        for (int s : asset->transientSamples) {
            const float norm = static_cast<float>(s) / static_cast<float>(n);
            if (norm > 0.01f && norm < 0.99f) {
                markers.push_back(norm);
            }
            if (static_cast<int>(markers.size()) >= maxKeep) break;
        }
    } else if (sliceMethod == static_cast<int>(SliceMethod::Beat)) {
        // True BPM/beat-grid slicing using project BPM and sample duration
        const double useBpm = (bpm > 20.0) ? bpm : lastBpm_.load(std::memory_order_relaxed);
        const double durationSec = static_cast<double>(n) / std::max(8000.0, asset->sampleRate);
        const double secPerBeat = 60.0 / std::clamp(useBpm, 20.0, 300.0);
        const int subdiv = std::clamp(static_cast<int>(std::lround(sensitivityOrCount)), 1, kMaxSlices);
        // Map slice_count (2..64) to beat subdivision density while staying anchored to BPM grid
        double stepBeats = 1.0;
        if (subdiv <= 4) stepBeats = 2.0;
        else if (subdiv <= 8) stepBeats = 1.0;
        else if (subdiv <= 16) stepBeats = 0.5;
        else if (subdiv <= 32) stepBeats = 0.25;
        else stepBeats = 0.125;

        const double stepSec = std::max(0.02, stepBeats * secPerBeat);
        const int maxBeats = std::min(kMaxSlices, std::max(1, static_cast<int>(std::ceil(durationSec / stepSec))));
        for (int i = 0; i < maxBeats; ++i) {
            const float norm = static_cast<float>((static_cast<double>(i) * stepSec) / durationSec);
            if (norm < 0.995f) {
                markers.push_back(norm);
            }
        }
        if (markers.empty()) markers.push_back(0.0f);
    } else if (sliceMethod == static_cast<int>(SliceMethod::Region)) {
        const int count = std::clamp(static_cast<int>(std::lround(sensitivityOrCount)), 2, kMaxSlices);
        for (int i = 0; i < count; ++i) {
            markers.push_back(static_cast<float>(i) / static_cast<float>(count));
        }
    } else {
        // Manual: keep existing if non-empty
        markers = getSliceMarkersNorm();
        if (markers.empty()) markers.push_back(0.0f);
    }

    setSliceMarkersNorm(markers);
}

std::vector<QuickSamplerDevice::SliceDefinition> QuickSamplerDevice::getSliceDefinitions() const {
    const auto markers = getSliceMarkersNorm();
    std::vector<SliceDefinition> defs;
    defs.reserve(markers.size());
    for (size_t i = 0; i < markers.size(); ++i) {
        SliceDefinition d;
        d.startNorm = markers[i];
        d.endNorm = (i + 1 < markers.size()) ? markers[i + 1] : 1.0f;
        d.name = "Slice " + std::to_string(i + 1);
        defs.push_back(std::move(d));
    }
    return defs;
}

QuickSamplerDevice::SliceOverride QuickSamplerDevice::getSliceOverride(int sliceIndex) const {
    const int clamped = std::clamp(sliceIndex, 0, kMaxSlices - 1);
    const int idx = activeSliceSlot_.load(std::memory_order_acquire);
    return sliceOverrideSlots_[static_cast<size_t>(idx)][static_cast<size_t>(clamped)];
}

void QuickSamplerDevice::setSliceOverride(int sliceIndex, const SliceOverride& ov) {
    const int clamped = std::clamp(sliceIndex, 0, kMaxSlices - 1);
    std::lock_guard<std::mutex> lock(sliceWriteMutex_);
    const int cur = activeSliceSlot_.load(std::memory_order_relaxed);
    const int next = 1 - cur;
    sliceSlots_[static_cast<size_t>(next)] = sliceSlots_[static_cast<size_t>(cur)];
    sliceCounts_[static_cast<size_t>(next)] = sliceCounts_[static_cast<size_t>(cur)];
    sliceOverrideSlots_[static_cast<size_t>(next)] = sliceOverrideSlots_[static_cast<size_t>(cur)];
    sliceOverrideSlots_[static_cast<size_t>(next)][static_cast<size_t>(clamped)] = ov;
    activeSliceSlot_.store(next, std::memory_order_release);
}

// =============================================================================
// UI Audition (lock-free ring queue)
// =============================================================================
void QuickSamplerDevice::triggerPreviewNote(int midiNote, float velocity) noexcept {
    const int w = previewWritePos_.load(std::memory_order_relaxed);
    const int next = (w + 1) % kPreviewQueueSize;
    if (next == previewReadPos_.load(std::memory_order_acquire)) return;
    previewQueue_[static_cast<size_t>(w)] = { midiNote, std::clamp(velocity, 0.01f, 1.0f), true };
    previewWritePos_.store(next, std::memory_order_release);
}

void QuickSamplerDevice::releasePreviewNote(int midiNote) noexcept {
    const int w = previewWritePos_.load(std::memory_order_relaxed);
    const int next = (w + 1) % kPreviewQueueSize;
    if (next == previewReadPos_.load(std::memory_order_acquire)) return;
    previewQueue_[static_cast<size_t>(w)] = { midiNote, 0.0f, false };
    previewWritePos_.store(next, std::memory_order_release);
}

// =============================================================================
// DSP Lifecycle & Rendering
// =============================================================================
void QuickSamplerDevice::prepareNative(double sampleRate, int maxBlockSize) {
    voiceCore_.prepare(sampleRate);
    masterFx_.prepare(sampleRate, maxBlockSize);
    pitchBendSemitones_ = 0.0f;
}

void QuickSamplerDevice::resetNative() {
    voiceCore_.reset();
    masterFx_.reset();
    pitchBendSemitones_ = 0.0f;
}

SamplerVoiceParams QuickSamplerDevice::buildVoiceParams(const SampleAsset* asset) const noexcept {
    SamplerVoiceParams p;
    const int n = asset ? asset->getNumSamples() : 0;
    const double assetSr = asset ? asset->sampleRate : 44100.0;

    const int modeInt = static_cast<int>(std::lround(getParamValue("mode", 0.0f)));
    if (modeInt == 1) {
        p.playbackMode = getParamValue("oneshot_gate", 0.0f) > 0.5f
            ? SamplerVoiceParams::PlaybackMode::Gate
            : SamplerVoiceParams::PlaybackMode::OneShot;
    } else {
        p.playbackMode = SamplerVoiceParams::PlaybackMode::Classic;
    }

    p.reverse = getParamValue("reverse", 0.0f) > 0.5f;
    const float sNorm = std::clamp(getParamValue("sample_start", 0.0f), 0.0f, 0.99f);
    const float eNorm = std::clamp(getParamValue("sample_end", 1.0f), sNorm + 0.001f, 1.0f);
    p.startSample = (n > 0) ? static_cast<int>(sNorm * static_cast<float>(n)) : 0;
    p.endSample = (n > 0) ? static_cast<int>(eNorm * static_cast<float>(n)) : -1;

    p.loopMode = static_cast<SamplerVoiceParams::LoopMode>(
        static_cast<int>(std::lround(getParamValue("loop_mode", 0.0f))));
    const float lsNorm = std::clamp(getParamValue("loop_start", 0.0f), 0.0f, 0.99f);
    const float leNorm = std::clamp(getParamValue("loop_end", 1.0f), lsNorm + 0.001f, 1.0f);
    p.loopStartSample = (n > 0) ? static_cast<int>(lsNorm * static_cast<float>(n)) : 0;
    p.loopEndSample = (n > 0) ? static_cast<int>(leNorm * static_cast<float>(n)) : -1;
    p.loopCrossfadeSamples = static_cast<int>(getParamValue("loop_xfade", 5.0f) * 0.001 * assetSr);

    p.fadeInSamples = std::max(1, static_cast<int>(getParamValue("fade_in", 1.0f) * 0.001 * assetSr));
    p.fadeOutSamples = std::max(1, static_cast<int>(getParamValue("fade_out", 2.0f) * 0.001 * assetSr));

    p.rootKeyMidi = static_cast<int>(std::lround(getParamValue("root_key", 60.0f)));
    p.transposeSemitones = static_cast<int>(std::lround(getParamValue("transpose", 0.0f)));
    p.detuneCents = getParamValue("detune", 0.0f);

    p.monoLegato = getParamValue("mono_legato", 0.0f) > 0.5f;
    p.glideMs = getParamValue("glide", 0.0f);
    p.pitchBendSemitones = pitchBendSemitones_;

    p.filterEnabled = getParamValue("filter_enabled", 1.0f) > 0.5f;
    p.filterType = static_cast<SamplerVoiceParams::FilterType>(
        static_cast<int>(std::lround(getParamValue("filter_type", 1.0f))));
    p.filterCutoffHz = getParamValue("cutoff", 18000.0f);
    p.filterRes = getParamValue("res", 15.0f) * 0.01f;
    p.filterDriveDb = getParamValue("drive", 0.0f);
    p.filterKeyTrack = getParamValue("key_track", 0.0f) * 0.01f;

    p.ampAttackMs = getParamValue("amp_attack", 2.0f);
    p.ampDecayMs = getParamValue("amp_decay", 200.0f);
    p.ampSustain = getParamValue("amp_sustain", 100.0f) * 0.01f;
    p.ampReleaseMs = getParamValue("amp_release", 60.0f);

    p.filtAttackMs = getParamValue("filt_attack", 5.0f);
    p.filtDecayMs = getParamValue("filt_decay", 250.0f);
    p.filtSustain = getParamValue("filt_sustain", 50.0f) * 0.01f;
    p.filtReleaseMs = getParamValue("filt_release", 150.0f);
    p.filtEnvAmt = getParamValue("filt_env_amt", 0.0f) * 0.01f;

    p.pitchEnvAmtSt = getParamValue("pitch_env_amt", 0.0f);
    p.pitchEnvDecayMs = getParamValue("pitch_env_decay", 45.0f);

    p.warpMode = static_cast<SamplerVoiceParams::WarpMode>(
        std::clamp(static_cast<int>(std::lround(getParamValue("warp_mode", 0.0f))), 0, 2));
    p.sourceBpm = std::clamp(getParamValue("source_bpm", 120.0f), 40.0f, 240.0f);

    p.lfoTarget = static_cast<SamplerVoiceParams::LfoTarget>(
        static_cast<int>(std::lround(getParamValue("lfo_target", 0.0f))));
    p.lfoShape = static_cast<SamplerVoiceParams::LfoShape>(
        static_cast<int>(std::lround(getParamValue("lfo_shape", 0.0f))));
    p.lfoSync = getParamValue("lfo_sync", 0.0f) > 0.5f;
    p.lfoRateHz = getParamValue("lfo_rate", 2.0f);
    p.lfoBeats = syncChoiceToBeats(static_cast<int>(std::lround(getParamValue("lfo_rate_sync", 2.0f))));
    p.lfoDepth = getParamValue("lfo_depth", 0.0f) * 0.01f;

    p.lfo2Target = static_cast<SamplerVoiceParams::LfoTarget>(
        static_cast<int>(std::lround(getParamValue("lfo2_target", 0.0f))));
    p.lfo2Shape = static_cast<SamplerVoiceParams::LfoShape>(
        static_cast<int>(std::lround(getParamValue("lfo2_shape", 0.0f))));
    p.lfo2Sync = getParamValue("lfo2_sync", 0.0f) > 0.5f;
    p.lfo2RateHz = getParamValue("lfo2_rate", 0.7f);
    p.lfo2Beats = syncChoiceToBeats(static_cast<int>(std::lround(getParamValue("lfo2_rate_sync", 3.0f))));
    p.lfo2Depth = getParamValue("lfo2_depth", 0.0f) * 0.01f;

    p.velToVol = getParamValue("vel_to_vol", 80.0f) * 0.01f;
    p.velToFilter = getParamValue("vel_to_filter", 0.0f) * 0.01f;
    p.velToStart = getParamValue("vel_to_start", 0.0f) * 0.01f;

    p.gainLinear = std::pow(10.0f, getParamValue("gain", 0.0f) / 20.0f);
    p.pan = getParamValue("pan", 0.0f);
    p.maxPolyphony = std::clamp(static_cast<int>(std::lround(getParamValue("polyphony", 16.0f))), 1, 32);

    return p;
}

void QuickSamplerDevice::triggerNoteForMode(int midiNote,
                                              float velocity,
                                              const SampleAsset* asset,
                                              const SamplerVoiceParams& baseParams,
                                              const float* sliceMarkers,
                                              int sliceCount) noexcept {
    if (!asset || !asset->isValid()) return;
    const int modeInt = static_cast<int>(std::lround(getParamValue("mode", 0.0f)));

    if (modeInt == static_cast<int>(Mode::Classic)) {
        voiceCore_.noteOn(asset, midiNote, velocity, baseParams, 0, false, 0.0f);
        return;
    }

    if (modeInt == static_cast<int>(Mode::OneShot)) {
        const bool choke = getParamValue("oneshot_choke", 1.0f) > 0.5f;
        SamplerVoiceParams p = baseParams;
        p.rootKeyMidi = static_cast<int>(std::lround(getParamValue("root_key", 60.0f)));
        voiceCore_.noteOn(asset, midiNote, velocity, p, choke ? 1 : 0, false, 0.0f);
        return;
    }

    // Slice mode: mapped chromatically starting at C1 (MIDI 36)
    const int sliceIdx = midiNote - 36;
    if (sliceIdx < 0 || sliceIdx >= sliceCount || sliceCount <= 0) return;

    const int n = asset->getNumSamples();
    if (n <= 0) return;

    const auto playMode = static_cast<SlicePlayMode>(
        static_cast<int>(std::lround(getParamValue("slice_play_mode", 0.0f))));

    SamplerVoiceParams p = baseParams;
    p.playbackMode = SamplerVoiceParams::PlaybackMode::OneShot;
    p.loopMode = SamplerVoiceParams::LoopMode::Off;
    p.rootKeyMidi = midiNote;
    p.fixedPitch = true;

    const float sNorm = std::clamp(sliceMarkers[sliceIdx], 0.0f, 0.999f);
    const float eNorm = (playMode == SlicePlayMode::Thru)
        ? std::clamp(getParamValue("sample_end", 1.0f), sNorm + 0.001f, 1.0f)
        : ((sliceIdx + 1 < sliceCount) ? std::clamp(sliceMarkers[sliceIdx + 1], sNorm + 0.001f, 1.0f) : 1.0f);

    p.startSample = std::clamp(static_cast<int>(sNorm * static_cast<float>(n)), 0, std::max(0, n - 1));
    p.endSample = std::clamp(static_cast<int>(eNorm * static_cast<float>(n)), p.startSample + 1, n);

    const auto& ov = sliceOverrideSlots_[static_cast<size_t>(activeSliceSlot_.load(std::memory_order_acquire))][static_cast<size_t>(sliceIdx)];
    p.gainLinear *= std::pow(10.0f, ov.gainDb / 20.0f);
    p.pan = std::clamp(p.pan + ov.pan, -1.0f, 1.0f);
    p.reverse = p.reverse != ov.reverse;
    p.filterCutoffHz = std::clamp(p.filterCutoffHz * std::pow(2.0f, ov.filterCutoffOffsetOct), 20.0f, 20000.0f);
    if (std::abs(ov.pitchSemis) > 0.001f) {
        p.fixedPitch = false;
        p.transposeSemitones = std::clamp(p.transposeSemitones + static_cast<int>(std::lround(ov.pitchSemis)), -48, 48);
    }

    const int choke = (playMode == SlicePlayMode::Poly) ? 0 : ov.chokeGroup;
    voiceCore_.noteOn(asset, midiNote, velocity, p, choke, false, 0.0f);
}

void QuickSamplerDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                              juce::MidiBuffer& midiMessages,
                                              const MusicalContext& ctx) {
    buffer.clear();
    if (ctx.bpm > 20.0) {
        lastBpm_.store(ctx.bpm, std::memory_order_relaxed);
    }

    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0) return;

    const int assetIdx = activeAssetSlot_.load(std::memory_order_acquire);
    const SampleAsset* asset = assetSlots_[static_cast<size_t>(assetIdx)].get();

    const int sliceIdx = activeSliceSlot_.load(std::memory_order_acquire);
    const int sliceCount = sliceCounts_[static_cast<size_t>(sliceIdx)];
    const float* sliceMarkers = sliceSlots_[static_cast<size_t>(sliceIdx)].data();

    SamplerVoiceParams params = buildVoiceParams(asset);

    // Drain lock-free UI preview events at sample 0
    while (true) {
        const int r = previewReadPos_.load(std::memory_order_relaxed);
        const int w = previewWritePos_.load(std::memory_order_acquire);
        if (r == w) break;
        const auto ev = previewQueue_[static_cast<size_t>(r)];
        previewReadPos_.store((r + 1) % kPreviewQueueSize, std::memory_order_release);
        if (ev.isNoteOn) {
            triggerNoteForMode(ev.midiNote, ev.velocity, asset, params, sliceMarkers, sliceCount);
        } else {
            voiceCore_.noteOff(ev.midiNote, params);
        }
    }

    int cursor = 0;
    for (const auto metadata : midiMessages) {
        const int evSample = std::clamp(metadata.samplePosition, 0, numSamples);
        if (evSample > cursor) {
            voiceCore_.renderBlock(buffer, cursor, evSample - cursor, params, ctx);
            cursor = evSample;
        }

        const auto msg = metadata.getMessage();
        if (msg.isNoteOn()) {
            triggerNoteForMode(msg.getNoteNumber(), msg.getFloatVelocity(), asset, params, sliceMarkers, sliceCount);
        } else if (msg.isNoteOff()) {
            voiceCore_.noteOff(msg.getNoteNumber(), params);
        } else if (msg.isPitchWheel()) {
            const float norm = (static_cast<float>(msg.getPitchWheelValue()) - 8192.0f) / 8192.0f;
            pitchBendSemitones_ = std::clamp(norm, -1.0f, 1.0f) * 2.0f;
            params.pitchBendSemitones = pitchBendSemitones_;
        } else if (msg.isAllNotesOff() || msg.isAllSoundOff()) {
            voiceCore_.allNotesOff();
        }
    }

    if (cursor < numSamples) {
        voiceCore_.renderBlock(buffer, cursor, numSamples - cursor, params, ctx);
    }

    const float fxChorus = getParamValue("fx_chorus", 0.0f) * 0.01f;
    const float fxDelay  = getParamValue("fx_delay", 0.0f) * 0.01f;
    const float fxReverb = getParamValue("fx_reverb", 0.0f) * 0.01f;
    const float fxLofi   = getParamValue("fx_lofi", 0.0f) * 0.01f;
    if (fxChorus > 0.001f || fxDelay > 0.001f || fxReverb > 0.001f || fxLofi > 0.001f) {
        masterFx_.processBlock(buffer, fxChorus, fxDelay, fxReverb, 0.0f, ctx.bpm > 20.0 ? ctx.bpm : 120.0, 0.0f, fxLofi);
    }
}

// =============================================================================
// State Persistence
// =============================================================================
void QuickSamplerDevice::getStateInformation(juce::MemoryBlock& destData) {
    auto state = getApvts().copyState();
    state.setProperty("presetIndex", getCurrentPresetIndex(), nullptr);
    state.setProperty("deviceId", juce::String(getDeviceId()), nullptr);

    if (auto asset = getSampleAsset()) {
        state.setProperty("samplePath", juce::String(asset->filePath), nullptr);
    }

    const auto markers = getSliceMarkersNorm();
    juce::StringArray markerStrs;
    for (float m : markers) {
        markerStrs.add(juce::String(m, 5));
    }
    state.setProperty("sliceMarkers", markerStrs.joinIntoString(","), nullptr);

    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void QuickSamplerDevice::setStateInformation(const void* data, int sizeInBytes) {
    NativeDeviceBase::setStateInformation(data, sizeInBytes);

    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (!xml || !xml->hasTagName(getApvts().state.getType())) return;
    auto tree = juce::ValueTree::fromXml(*xml);

    const juce::String markersStr = tree.getProperty("sliceMarkers", "").toString();
    if (markersStr.isNotEmpty()) {
        juce::StringArray tokens;
        tokens.addTokens(markersStr, ",", "");
        std::vector<float> markers;
        for (const auto& t : tokens) {
            markers.push_back(t.getFloatValue());
        }
        if (!markers.empty()) {
            setSliceMarkersNorm(markers);
        }
    }

    const juce::String samplePath = tree.getProperty("samplePath", "").toString();
    if (samplePath.isNotEmpty()) {
        juce::File f(samplePath);
        if (f.existsAsFile()) {
            loadSampleAsync(f, samplePath.toStdString());
        }
    }
}

} // namespace angeldaw
