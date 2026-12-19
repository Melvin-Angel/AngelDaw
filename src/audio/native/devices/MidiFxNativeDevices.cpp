#include "MidiFxNativeDevices.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
double rateChoiceToBeats(int idx) noexcept {
    static constexpr double kRates[6] = { 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
    return kRates[std::clamp(idx, 0, 5)];
}
} // namespace

// 1. MidiArpeggiatorDevice
juce::AudioProcessorValueTreeState::ParameterLayout MidiArpeggiatorDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add(std::make_unique<juce::AudioParameterChoice>("mode", "Mode",
        juce::StringArray{"Off", "Up", "Down", "Up/Down", "Random", "Chord"}, 1));
    l.add(std::make_unique<juce::AudioParameterChoice>("rate", "Rate",
        juce::StringArray{"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"}, 3));
    l.add(std::make_unique<juce::AudioParameterInt>("octaves", "Octaves", 1, 4, 1));
    l.add(std::make_unique<juce::AudioParameterFloat>("gate", "Gate",
        juce::NormalisableRange<float>(10.0f, 95.0f, 1.0f), 65.0f));
    return l;
}
MidiArpeggiatorDevice::MidiArpeggiatorDevice() : NativeDeviceBase(createParameterLayout(), false, false) {}
void MidiArpeggiatorDevice::prepareNative(double sr, int) { fx_.prepare(sr); }
void MidiArpeggiatorDevice::resetNative() { fx_.reset(); }
void MidiArpeggiatorDevice::processNativeBlock(juce::AudioBuffer<float>& buf, juce::MidiBuffer& midi, const MusicalContext& ctx) {
    fx_.mode = static_cast<SynthArpeggiator::Mode>(std::clamp(static_cast<int>(std::lround(getParamValue("mode", 1.0f))), 0, 5));
    fx_.rateBeats = rateChoiceToBeats(static_cast<int>(std::lround(getParamValue("rate", 3.0f))));
    fx_.octaves = std::clamp(static_cast<int>(std::lround(getParamValue("octaves", 1.0f))), 1, 4);
    fx_.gate01 = std::clamp(getParamValue("gate", 65.0f) * 0.01f, 0.1f, 0.95f);
    fx_.processBlock(midi, buf.getNumSamples(), ctx.bpm > 20.0 ? ctx.bpm : 120.0);
}

// 2. MidiNoteRepeatDevice
juce::AudioProcessorValueTreeState::ParameterLayout MidiNoteRepeatDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add(std::make_unique<juce::AudioParameterChoice>("rate", "Rate",
        juce::StringArray{"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"}, 3));
    l.add(std::make_unique<juce::AudioParameterFloat>("gate", "Gate",
        juce::NormalisableRange<float>(10.0f, 95.0f, 1.0f), 55.0f));
    l.add(std::make_unique<juce::AudioParameterFloat>("vel_ramp", "Vel Ramp",
        juce::NormalisableRange<float>(-0.25f, 0.25f, 0.01f), 0.0f));
    return l;
}
MidiNoteRepeatDevice::MidiNoteRepeatDevice() : NativeDeviceBase(createParameterLayout(), false, false) {}
void MidiNoteRepeatDevice::prepareNative(double sr, int) { fx_.prepare(sr); }
void MidiNoteRepeatDevice::resetNative() { fx_.reset(); }
void MidiNoteRepeatDevice::processNativeBlock(juce::AudioBuffer<float>& buf, juce::MidiBuffer& midi, const MusicalContext& ctx) {
    fx_.rateBeats = rateChoiceToBeats(static_cast<int>(std::lround(getParamValue("rate", 3.0f))));
    fx_.gate01 = std::clamp(getParamValue("gate", 55.0f) * 0.01f, 0.1f, 0.95f);
    fx_.velocityRamp = getParamValue("vel_ramp", 0.0f);
    fx_.processBlock(midi, buf.getNumSamples(), ctx.bpm > 20.0 ? ctx.bpm : 120.0);
}

// 3. MidiEchoDevice
juce::AudioProcessorValueTreeState::ParameterLayout MidiEchoDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add(std::make_unique<juce::AudioParameterChoice>("rate", "Delay",
        juce::StringArray{"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"}, 1));
    l.add(std::make_unique<juce::AudioParameterInt>("repeats", "Repeats", 1, 8, 3));
    l.add(std::make_unique<juce::AudioParameterFloat>("decay", "Vel Decay",
        juce::NormalisableRange<float>(0.1f, 0.95f, 0.01f), 0.68f));
    l.add(std::make_unique<juce::AudioParameterInt>("pitch_step", "Pitch Step", -12, 12, 0));
    return l;
}
MidiEchoDevice::MidiEchoDevice() : NativeDeviceBase(createParameterLayout(), false, false) {}
void MidiEchoDevice::prepareNative(double sr, int) { fx_.prepare(sr); }
void MidiEchoDevice::resetNative() { fx_.reset(); }
void MidiEchoDevice::processNativeBlock(juce::AudioBuffer<float>& buf, juce::MidiBuffer& midi, const MusicalContext& ctx) {
    fx_.delayBeats = rateChoiceToBeats(static_cast<int>(std::lround(getParamValue("rate", 1.0f))));
    fx_.repeats = std::clamp(static_cast<int>(std::lround(getParamValue("repeats", 3.0f))), 1, 8);
    fx_.velocityDecay = getParamValue("decay", 0.68f);
    fx_.pitchStepSemis = std::clamp(static_cast<int>(std::lround(getParamValue("pitch_step", 0.0f))), -12, 12);
    fx_.processBlock(midi, buf.getNumSamples(), ctx.bpm > 20.0 ? ctx.bpm : 120.0);
}

// 4. MidiChordStrumDevice
juce::AudioProcessorValueTreeState::ParameterLayout MidiChordStrumDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add(std::make_unique<juce::AudioParameterChoice>("chord", "Chord",
        juce::StringArray{"Off", "Major", "Minor", "Maj7", "Min7", "Sus2"}, 4));
    l.add(std::make_unique<juce::AudioParameterFloat>("strum_ms", "Strum ms",
        juce::NormalisableRange<float>(0.0f, 120.0f, 0.5f), 12.0f));
    l.add(std::make_unique<juce::AudioParameterFloat>("vel_slope", "Vel Slope",
        juce::NormalisableRange<float>(-0.25f, 0.25f, 0.01f), -0.05f));
    return l;
}
MidiChordStrumDevice::MidiChordStrumDevice() : NativeDeviceBase(createParameterLayout(), false, false) {}
void MidiChordStrumDevice::prepareNative(double sr, int) { fx_.prepare(sr); }
void MidiChordStrumDevice::resetNative() {}
void MidiChordStrumDevice::processNativeBlock(juce::AudioBuffer<float>& buf, juce::MidiBuffer& midi, const MusicalContext&) {
    fx_.preset = static_cast<MidiChordStrumFx::ChordPreset>(std::clamp(static_cast<int>(std::lround(getParamValue("chord", 4.0f))), 0, 5));
    fx_.strumMs = getParamValue("strum_ms", 12.0f);
    fx_.velocitySlope = getParamValue("vel_slope", -0.05f);
    fx_.processBlock(midi, buf.getNumSamples());
}

} // namespace angeldaw
