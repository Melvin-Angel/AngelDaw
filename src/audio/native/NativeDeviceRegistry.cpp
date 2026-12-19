#include "NativeDeviceRegistry.h"

#include "devices/AngelBassDevice.h"
#include "devices/AngelDrumsDevice.h"
#include "devices/AngelSynthDevice.h"
#include "devices/AngelTuneDevice.h"
#include "devices/AutoFilterDevice.h"
#include "devices/DeEsserDevice.h"
#include "devices/DownsamplerDevice.h"
#include "devices/DuckShaperDevice.h"
#include "devices/DrumBussDevice.h"
#include "devices/DynamicEqDevice.h"
#include "devices/FormantMorphDevice.h"
#include "devices/FreqShifterDevice.h"
#include "devices/GranularCloudDevice.h"
#include "devices/HalfTimeDevice.h"
#include "devices/ModulationSuiteDevice.h"
#include "devices/MidiFxNativeDevices.h"
#include "devices/MultiCompDevice.h"
#include "devices/NoiseGateDevice.h"
#include "devices/TransientShaperDevice.h"
#include "devices/MultiDelayDevice.h"
#include "devices/MultiReverbDevice.h"
#include "devices/MultiSamplerDevice.h"
#include "devices/NewNativeFxDevices.h"
#include "devices/OttMultibandDevice.h"
#include "devices/PhaseDisperserDevice.h"
#include "devices/QuickSamplerDevice.h"
#include "devices/RoarDistortionDevice.h"
#include "devices/StereoImagerDevice.h"
#include "devices/TapeColorDevice.h"
#include "devices/TremoloAutoPanDevice.h"
#include "devices/TruePeakLimiterDevice.h"
#include "devices/VocalDoublerDevice.h"

namespace angeldaw {

namespace {
template <typename DeviceT>
NativeDeviceDescriptor makeDescriptor(const std::string& defaultRole) {
    auto tmp = std::make_shared<DeviceT>();
    NativeDeviceDescriptor d;
    d.id = tmp->getDeviceId();
    d.displayName = tmp->getDeviceDisplayName();
    d.category = tmp->getDeviceCategory();
    d.accentColour = tmp->getAccentColour();
    d.defaultRole = defaultRole;
    d.isInstrument = tmp->isNativeInstrument();
    d.factory = []() -> std::shared_ptr<NativeDeviceBase> {
        return std::make_shared<DeviceT>();
    };
    return d;
}
} // namespace

const std::vector<NativeDeviceDescriptor>& NativeDeviceRegistry::getAllDescriptors() {
    static const std::vector<NativeDeviceDescriptor> descriptors = []() {
        std::vector<NativeDeviceDescriptor> list;
        list.reserve(20);

        // Dynamics
        list.push_back(makeDescriptor<MultiCompDevice>("compressor"));
        list.push_back(makeDescriptor<NoiseGateDevice>("gate"));
        list.push_back(makeDescriptor<DeEsserDevice>("deesser"));
        list.push_back(makeDescriptor<TransientShaperDevice>("transient"));
        list.push_back(makeDescriptor<OttMultibandDevice>("multiband_comp"));
        list.push_back(makeDescriptor<TruePeakLimiterDevice>("limiter"));

        // EQ & Filter
        list.push_back(makeDescriptor<DynamicEqDevice>("eq"));
        list.push_back(makeDescriptor<AutoFilterDevice>("filter"));

        // Distortion
        list.push_back(makeDescriptor<RoarDistortionDevice>("saturation"));
        list.push_back(makeDescriptor<DrumBussDevice>("drum_buss"));

        // Space & Delay
        list.push_back(makeDescriptor<MultiDelayDevice>("delay"));
        list.push_back(makeDescriptor<MultiReverbDevice>("reverb"));

        // Modulation
        list.push_back(makeDescriptor<TremoloAutoPanDevice>("tremolo"));
        list.push_back(makeDescriptor<DuckShaperDevice>("duck_shaper"));
        list.push_back(makeDescriptor<ModulationSuiteDevice>("modulation"));

        // Creative & Lo-Fi / Vocal & Pitch
        list.push_back(makeDescriptor<HalfTimeDevice>("halftime"));
        list.push_back(makeDescriptor<DownsamplerDevice>("downsampler"));
        list.push_back(makeDescriptor<FormantMorphDevice>("formant"));
        list.push_back(makeDescriptor<PhaseDisperserDevice>("disperser"));
        list.push_back(makeDescriptor<TapeColorDevice>("tape"));
        list.push_back(makeDescriptor<GranularCloudDevice>("granular"));
        list.push_back(makeDescriptor<FreqShifterDevice>("freq_shifter"));
        list.push_back(makeDescriptor<StereoImagerDevice>("imager"));
        list.push_back(makeDescriptor<AngelTuneDevice>("pitch"));
        list.push_back(makeDescriptor<VocalDoublerDevice>("doubler"));

        // Additional Mastering, Spectral, Pitch & Utility FX (Phase 6)
        list.push_back(makeDescriptor<LinearPhaseEqDevice>("eq"));
        list.push_back(makeDescriptor<SoftClipperDevice>("clipper"));
        list.push_back(makeDescriptor<ResonanceSuppressorDevice>("resonance"));
        list.push_back(makeDescriptor<PitchHarmonizerDevice>("pitch"));
        list.push_back(makeDescriptor<VocoderDevice>("vocoder"));
        list.push_back(makeDescriptor<SignalScopeDevice>("utility"));

        // MIDI FX (Phase 6 — visible in Browser & + menu under "MIDI FX")
        list.push_back(makeDescriptor<MidiArpeggiatorDevice>("midi_fx"));
        list.push_back(makeDescriptor<MidiNoteRepeatDevice>("midi_fx"));
        list.push_back(makeDescriptor<MidiEchoDevice>("midi_fx"));
        list.push_back(makeDescriptor<MidiChordStrumDevice>("midi_fx"));

        // Instruments
        list.push_back(makeDescriptor<QuickSamplerDevice>("sampler"));
        list.push_back(makeDescriptor<MultiSamplerDevice>("multisampler"));
        list.push_back(makeDescriptor<AngelSynthDevice>("synth"));
        list.push_back(makeDescriptor<AngelBassDevice>("bass"));
        list.push_back(makeDescriptor<AngelDrumsDevice>("drums"));

        return list;
    }();
    return descriptors;
}

const NativeDeviceDescriptor* NativeDeviceRegistry::findDescriptor(const std::string& deviceId) {
    for (const auto& d : getAllDescriptors()) {
        if (d.id == deviceId) return &d;
    }
    return nullptr;
}

std::shared_ptr<NativeDeviceBase> NativeDeviceRegistry::createDevice(const std::string& deviceId) {
    if (const auto* d = findDescriptor(deviceId)) {
        if (d->factory) return d->factory();
    }
    return nullptr;
}

std::vector<DiscoveredPluginInfo> NativeDeviceRegistry::getDiscoveredNativePlugins() {
    std::vector<DiscoveredPluginInfo> out;
    const auto& descs = getAllDescriptors();
    out.reserve(descs.size());
    for (const auto& d : descs) {
        DiscoveredPluginInfo info;
        info.id = d.id;
        info.name = d.displayName;
        info.manufacturer = "AngelDaw Native";
        info.format = "Native";
        info.fileOrIdentifier = d.id;
        info.isInstrument = d.isInstrument;
        info.isBundledDefault = false;
        info.defaultRole = d.defaultRole;

        info.juceDesc.name = d.displayName;
        info.juceDesc.descriptiveName = d.displayName;
        info.juceDesc.pluginFormatName = "Native";
        info.juceDesc.category = d.category;
        info.juceDesc.manufacturerName = "AngelDaw";
        info.juceDesc.version = "1.0.0";
        info.juceDesc.fileOrIdentifier = d.id;
        info.juceDesc.uniqueId = static_cast<int>(std::hash<std::string>{}(d.id) & 0x7fffffff);
        info.juceDesc.isInstrument = d.isInstrument;
        info.juceDesc.numInputChannels = d.isInstrument ? 0 : 2;
        info.juceDesc.numOutputChannels = 2;

        out.push_back(std::move(info));
    }
    return out;
}

} // namespace angeldaw
