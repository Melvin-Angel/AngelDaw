#pragma once

#include "NativeDeviceBase.h"
#include "../PluginHostManager.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace angeldaw {

struct NativeDeviceDescriptor {
    std::string id;
    std::string displayName;
    std::string category; // "Dynamics", "EQ & Filter", "Distortion", "Space & Delay", "Modulation", "Creative & Lo-Fi"
    juce::Colour accentColour;
    std::string defaultRole;
    bool isInstrument = false;
    std::function<std::shared_ptr<NativeDeviceBase>()> factory;
};

class NativeDeviceRegistry {
public:
    static const std::vector<NativeDeviceDescriptor>& getAllDescriptors();
    static const NativeDeviceDescriptor* findDescriptor(const std::string& deviceId);
    static std::shared_ptr<NativeDeviceBase> createDevice(const std::string& deviceId);
    static std::vector<DiscoveredPluginInfo> getDiscoveredNativePlugins();
};

} // namespace angeldaw
