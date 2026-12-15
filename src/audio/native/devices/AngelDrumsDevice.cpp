#include "AngelDrumsDevice.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

juce::AudioProcessorValueTreeState::ParameterLayout AngelDrumsDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto pctRange = juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f);

    // First 6 surfaced in NativeDeviceStripView
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"tune", 1}, "Tune",
        juce::NormalisableRange<float>(-24.0f, 24.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"decay", 1}, "Decay",
        juce::NormalisableRange<float>(20.0f, 2500.0f, 1.0f, 0.4f), 260.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"punch", 1}, "Punch", pctRange, 82.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"tone", 1}, "Tone", pctRange, 52.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"grit", 1}, "Grit", pctRange, 26.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"gain", 1}, "Gain",
        juce::NormalisableRange<float>(-24.0f, 12.0f, 0.1f), 0.5f));

    juce::StringArray modelChoices;
    for (int i = 0; i < static_cast<int>(DrumSynthModel::Count); ++i) {
        modelChoices.add(drumSynthModelToString(static_cast<DrumSynthModel>(i)));
    }
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"model", 1}, "Model", modelChoices, 0));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"character", 1}, "Character",
        juce::StringArray{"Circuit A", "Circuit B", "Circuit C"}, 0));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"grit_mode", 1}, "Grit Mode",
        juce::StringArray{"Warm Tube", "Hard Clip", "Lo-Fi Crunch"}, 0));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"stereo_width", 1}, "Stereo Width", pctRange, 0.0f));

    return layout;
}

AngelDrumsDevice::AngelDrumsDevice()
    : NativeDeviceBase(createParameterLayout(), false, false) {
    loadPreset(0);
}

std::vector<NativeDeviceBase::FactoryPreset> AngelDrumsDevice::getFactoryPresets() const {
    const auto& src = getDrumSynthPresets();
    std::vector<FactoryPreset> out;
    out.reserve(src.size());
    for (const auto& p : src) {
        FactoryPreset fp;
        fp.name = p.name;
        fp.paramValues = {
            { "model",        static_cast<float>(static_cast<int>(p.params.model)) },
            { "tune",         p.params.tuneSemis },
            { "decay",        p.params.decayMs },
            { "punch",        p.params.punch },
            { "tone",         p.params.tone },
            { "grit",         p.params.grit },
            { "gain",         p.params.gainDb },
            { "character",    static_cast<float>(p.params.character) },
            { "grit_mode",    static_cast<float>(p.params.gritMode) },
            { "stereo_width", p.params.stereoWidth }
        };
        out.push_back(std::move(fp));
    }
    return out;
}

DrumSynthParams AngelDrumsDevice::getCurrentDrumParams() const noexcept {
    DrumSynthParams p;
    const int m = std::clamp(static_cast<int>(getParamValue("model", 0.0f)), 0, static_cast<int>(DrumSynthModel::Count) - 1);
    p.model = static_cast<DrumSynthModel>(m);
    p.tuneSemis = getParamValue("tune", 0.0f);
    p.decayMs = getParamValue("decay", 260.0f);
    p.punch = getParamValue("punch", 70.0f);
    p.tone = getParamValue("tone", 50.0f);
    p.grit = getParamValue("grit", 20.0f);
    p.gainDb = getParamValue("gain", 0.0f);
    p.character = std::clamp(static_cast<int>(getParamValue("character", 0.0f)), 0, 2);
    p.gritMode = std::clamp(static_cast<int>(getParamValue("grit_mode", 0.0f)), 0, 2);
    p.stereoWidth = getParamValue("stereo_width", 0.0f);
    return p;
}

void AngelDrumsDevice::mutatePreset(uint32_t seed) {
    auto p = getCurrentDrumParams();
    const uint32_t s = (seed != 0u) ? seed : (mutateCounter_++ * 747796405u + 2891336453u);
    DrumSynthCore::mutateParams(p, s);

    auto setP = [&](const juce::String& id, float val) {
        if (auto* param = getApvts().getParameter(id)) {
            param->setValueNotifyingHost(param->convertTo0to1(val));
        }
    };
    setP("tune", p.tuneSemis);
    setP("decay", p.decayMs);
    setP("punch", p.punch);
    setP("tone", p.tone);
    setP("grit", p.grit);
}

void AngelDrumsDevice::prepareNative(double sampleRate, int /*maxBlockSize*/) {
    core_.prepare(sampleRate);
}

void AngelDrumsDevice::resetNative() {
    core_.reset();
}

void AngelDrumsDevice::triggerPreviewNote(int midiNote, float velocity) noexcept {
    const int w = previewWriteIdx_.load(std::memory_order_relaxed);
    const int next = (w + 1) % kPreviewQueueSize;
    if (next != previewReadIdx_.load(std::memory_order_acquire)) {
        previewQueue_[static_cast<size_t>(w)] = { midiNote, std::clamp(velocity, 0.05f, 1.0f) };
        previewWriteIdx_.store(next, std::memory_order_release);
    }
}

void AngelDrumsDevice::flushPreviewQueue() noexcept {
    const auto params = getCurrentDrumParams();
    int r = previewReadIdx_.load(std::memory_order_relaxed);
    const int w = previewWriteIdx_.load(std::memory_order_acquire);
    while (r != w) {
        const auto& ev = previewQueue_[static_cast<size_t>(r)];
        const float pitchOffset = static_cast<float>(ev.midiNote - 60);
        core_.trigger(params, ev.velocity, pitchOffset);
        r = (r + 1) % kPreviewQueueSize;
    }
    previewReadIdx_.store(r, std::memory_order_release);
}

void AngelDrumsDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                            juce::MidiBuffer& midiMessages,
                                            const MusicalContext& /*ctx*/) {
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0 || buffer.getNumChannels() < 2) return;

    buffer.clear();
    flushPreviewQueue();

    const auto params = getCurrentDrumParams();
    for (const auto meta : midiMessages) {
        const auto msg = meta.getMessage();
        if (msg.isNoteOn()) {
            const float pitchOffset = static_cast<float>(msg.getNoteNumber() - 60);
            core_.trigger(params, msg.getFloatVelocity(), pitchOffset);
        } else if (msg.isAllNotesOff() || msg.isAllSoundOff()) {
            core_.choke();
        }
    }

    core_.renderBlock(buffer, 0, numSamples, true);

    float* chL = buffer.getWritePointer(0);
    float* chR = buffer.getWritePointer(1);
    for (int i = 0; i < numSamples; ++i) {
        if (!std::isfinite(chL[i])) chL[i] = 0.0f;
        if (!std::isfinite(chR[i])) chR[i] = 0.0f;
        if ((i & 1) == 0) {
            pushScopeSample(0.5f * (chL[i] + chR[i]));
        }
    }
}

} // namespace angeldaw
