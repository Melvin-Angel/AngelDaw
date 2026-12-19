#pragma once

#include "../NativeDeviceBase.h"
#include "../midi/MidiFxDevices.h"

namespace angeldaw {

class MidiArpeggiatorDevice : public NativeDeviceBase {
public:
    MidiArpeggiatorDevice();
    std::string getDeviceId() const override { return "angeldaw.midi_arpeggiator"; }
    std::string getDeviceDisplayName() const override { return "MIDI Arpeggiator"; }
    std::string getDeviceCategory() const override { return "MIDI FX"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xFF9B72CF); }
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages, const MusicalContext& ctx) override;
    void resetNative() override;
private:
    MidiArpeggiatorFx fx_;
};

class MidiNoteRepeatDevice : public NativeDeviceBase {
public:
    MidiNoteRepeatDevice();
    std::string getDeviceId() const override { return "angeldaw.midi_note_repeat"; }
    std::string getDeviceDisplayName() const override { return "MIDI Note Repeat"; }
    std::string getDeviceCategory() const override { return "MIDI FX"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xFF9B72CF); }
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages, const MusicalContext& ctx) override;
    void resetNative() override;
private:
    MidiNoteRepeatFx fx_;
};

class MidiEchoDevice : public NativeDeviceBase {
public:
    MidiEchoDevice();
    std::string getDeviceId() const override { return "angeldaw.midi_echo"; }
    std::string getDeviceDisplayName() const override { return "MIDI Echo"; }
    std::string getDeviceCategory() const override { return "MIDI FX"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xFF9B72CF); }
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages, const MusicalContext& ctx) override;
    void resetNative() override;
private:
    MidiEchoFx fx_;
};

class MidiChordStrumDevice : public NativeDeviceBase {
public:
    MidiChordStrumDevice();
    std::string getDeviceId() const override { return "angeldaw.midi_chord_strum"; }
    std::string getDeviceDisplayName() const override { return "MIDI Chord Strum"; }
    std::string getDeviceCategory() const override { return "MIDI FX"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xFF9B72CF); }
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages, const MusicalContext& ctx) override;
    void resetNative() override;
private:
    MidiChordStrumFx fx_;
};

} // namespace angeldaw
