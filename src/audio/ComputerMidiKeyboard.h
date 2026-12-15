#pragma once

#include <functional>
#include <string>
#include <unordered_map>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

class ComputerMidiKeyboard {
public:
    void setEnabled(bool enabled, const std::function<void(const juce::MidiMessage&)>& emit = nullptr);
    bool isEnabled() const noexcept { return enabled_; }

    int getBaseOctave() const noexcept { return baseOctave_; }
    int getVelocity() const noexcept { return velocity_; }
    std::string getOctaveLabel() const;

    // Returns true if the key was consumed by the computer MIDI keyboard
    bool handleKeyPressed(const juce::KeyPress& key, const std::function<void(const juce::MidiMessage&)>& emit);
    void pollReleasedKeys(const std::function<void(const juce::MidiMessage&)>& emit);
    void allNotesOff(const std::function<void(const juce::MidiMessage&)>& emit);

    static int mapCharToSemitoneOffset(juce::juce_wchar ch) noexcept;

private:
    bool enabled_ = false;
    int baseOctave_ = 3; // C3 = MIDI 48
    int velocity_ = 100; // 1..127
    std::unordered_map<int, int> heldKeyToNote_; // keyCode -> midiNote
};

} // namespace angeldaw
