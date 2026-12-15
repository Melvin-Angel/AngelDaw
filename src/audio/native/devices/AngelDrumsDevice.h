#pragma once

#include "../NativeDeviceBase.h"
#include "../drums/DrumSynthCore.h"
#include "../drums/DrumSynthPresets.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace angeldaw {

/**
 * Standalone playable Drum Synthesizer instrument ("angeldaw.angel_drums").
 * Wraps DrumSynthCore and tracks MIDI note pitch relative to C3 (MIDI 60)
 * so pitched kicks, toms, and Afro rims can be played in the Piano Roll.
 */
class AngelDrumsDevice : public NativeDeviceBase {
public:
    AngelDrumsDevice();
    ~AngelDrumsDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.angel_drums"; }
    std::string getDeviceDisplayName() const override { return "AngelDrums"; }
    std::string getDeviceCategory() const override { return "Instruments"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xFFE09F3E); }
    bool isNativeInstrument() const override { return true; }

    std::vector<FactoryPreset> getFactoryPresets() const override;

    void mutatePreset(uint32_t seed = 0);

    // Lock-free UI audition
    void triggerPreviewNote(int midiNote = 60, float velocity = 0.90f) noexcept;

    DrumSynthParams getCurrentDrumParams() const noexcept;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    struct PreviewEvent {
        int midiNote = 60;
        float velocity = 0.90f;
    };

    void flushPreviewQueue() noexcept;

    DrumSynthCore core_;

    static constexpr int kPreviewQueueSize = 32;
    std::array<PreviewEvent, kPreviewQueueSize> previewQueue_{};
    std::atomic<int> previewWriteIdx_{0};
    std::atomic<int> previewReadIdx_{0};
    uint32_t mutateCounter_ = 1u;
};

} // namespace angeldaw
