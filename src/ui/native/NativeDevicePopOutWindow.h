#pragma once

#include "../../audio/native/NativeDeviceBase.h"
#include "../theme/AngelIcons.h"

#include <functional>
#include <memory>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

/**
 * Factory functions implemented in NativeDevicePopOutWindow.cpp (AngelDaw GUI target)
 * so AngelDawCore stays decoupled from GUI views.
 */
std::unique_ptr<juce::Component> createNativeDevicePopOutComponent(std::shared_ptr<NativeDeviceBase> device);
std::unique_ptr<juce::Component> createNativeDeviceStripVisualizer(NativeDeviceBase& device);

/**
 * Dark-slate pop-out window for any NativeDeviceBase with:
 * - Header bar (power LED, title, key/BPM badge, preset selector, re-dock button, close button)
 * - Safe OS 'X' close via MessageManager::callAsync + SafePointer
 */
class NativeDevicePopOutWindow : public juce::DocumentWindow {
public:
    NativeDevicePopOutWindow(std::shared_ptr<NativeDeviceBase> device,
                             std::function<void()> onRedockRequested);
    ~NativeDevicePopOutWindow() override = default;

    void closeButtonPressed() override;

private:
    class ContentWrapper;
    std::function<void()> onRedockRequested_;
};

} // namespace angeldaw
