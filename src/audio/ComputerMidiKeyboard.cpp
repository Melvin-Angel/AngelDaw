#include "ComputerMidiKeyboard.h"

#include <algorithm>
#include <cctype>

namespace angeldaw {

int ComputerMidiKeyboard::mapCharToSemitoneOffset(juce::juce_wchar ch) noexcept {
    const char lower = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    switch (lower) {
        case 'a': return 0;  // C
        case 'w': return 1;  // C#
        case 's': return 2;  // D
        case 'e': return 3;  // D#
        case 'd': return 4;  // E
        case 'f': return 5;  // F
        case 't': return 6;  // F#
        case 'g': return 7;  // G
        case 'y': return 8;  // G#
        case 'h': return 9;  // A
        case 'u': return 10; // A#
        case 'j': return 11; // B
        case 'k': return 12; // C+1
        case 'o': return 13; // C#+1
        case 'l': return 14; // D+1
        case 'p': return 15; // D#+1
        case ';': return 16; // E+1
        default:  return -1;
    }
}

void ComputerMidiKeyboard::setEnabled(bool enabled, const std::function<void(const juce::MidiMessage&)>& emit) {
    if (enabled_ == enabled) return;
    enabled_ = enabled;
    if (!enabled_ && emit) {
        allNotesOff(emit);
    }
}

std::string ComputerMidiKeyboard::getOctaveLabel() const {
    return "C" + std::to_string(baseOctave_);
}

bool ComputerMidiKeyboard::handleKeyPressed(const juce::KeyPress& key, const std::function<void(const juce::MidiMessage&)>& emit) {
    if (!enabled_) return false;
    if (key.getModifiers().isCtrlDown() || key.getModifiers().isAltDown()) return false;

    const auto ch = key.getTextCharacter();
    const char lower = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));

    if (lower == 'z') {
        allNotesOff(emit);
        baseOctave_ = std::max(0, baseOctave_ - 1);
        return true;
    }
    if (lower == 'x') {
        allNotesOff(emit);
        baseOctave_ = std::min(7, baseOctave_ + 1);
        return true;
    }
    if (lower == 'c') {
        velocity_ = std::max(15, velocity_ - 15);
        return true;
    }
    if (lower == 'v') {
        velocity_ = std::min(127, velocity_ + 15);
        return true;
    }

    const int offset = mapCharToSemitoneOffset(ch);
    if (offset < 0) return false;

    const int keyCode = key.getKeyCode();
    if (heldKeyToNote_.find(keyCode) != heldKeyToNote_.end()) {
        return true; // Already held; ignore key-repeat
    }

    const int midiNote = std::clamp((baseOctave_ + 1) * 12 + offset, 0, 127);
    heldKeyToNote_[keyCode] = midiNote;
    if (emit) {
        emit(juce::MidiMessage::noteOn(1, midiNote, static_cast<juce::uint8>(velocity_)));
    }
    return true;
}

void ComputerMidiKeyboard::pollReleasedKeys(const std::function<void(const juce::MidiMessage&)>& emit) {
    if (heldKeyToNote_.empty()) return;
    for (auto it = heldKeyToNote_.begin(); it != heldKeyToNote_.end(); ) {
        if (!juce::KeyPress::isKeyCurrentlyDown(it->first)) {
            if (emit) {
                emit(juce::MidiMessage::noteOff(1, it->second));
            }
            it = heldKeyToNote_.erase(it);
        } else {
            ++it;
        }
    }
}

void ComputerMidiKeyboard::allNotesOff(const std::function<void(const juce::MidiMessage&)>& emit) {
    if (emit) {
        for (const auto& [kc, note] : heldKeyToNote_) {
            juce::ignoreUnused(kc);
            emit(juce::MidiMessage::noteOff(1, note));
        }
    }
    heldKeyToNote_.clear();
}

} // namespace angeldaw
