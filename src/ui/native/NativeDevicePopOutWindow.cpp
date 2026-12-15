#include "NativeDevicePopOutWindow.h"
#include "../theme/AngelDawLookAndFeel.h"
#include "../theme/WindowChromeHelper.h"

#include "../../audio/native/devices/AngelBassDevice.h"
#include "../../audio/native/devices/AngelDrumsDevice.h"
#include "../../audio/native/devices/AngelSynthDevice.h"
#include "../../audio/native/devices/AngelTuneDevice.h"
#include "../../audio/native/devices/AutoFilterDevice.h"
#include "../../audio/native/devices/DownsamplerDevice.h"
#include "../../audio/native/devices/DrumBussDevice.h"
#include "../../audio/native/devices/DynamicEqDevice.h"
#include "../../audio/native/devices/HalfTimeDevice.h"
#include "../../audio/native/devices/ModulationSuiteDevice.h"
#include "../../audio/native/devices/MultiCompDevice.h"
#include "../../audio/native/devices/NoiseGateDevice.h"
#include "../../audio/native/devices/MultiDelayDevice.h"
#include "../../audio/native/devices/MultiReverbDevice.h"
#include "../../audio/native/devices/MultiSamplerDevice.h"
#include "../../audio/native/devices/OttMultibandDevice.h"
#include "../../audio/native/devices/QuickSamplerDevice.h"
#include "../../audio/native/devices/RoarDistortionDevice.h"
#include "../../audio/native/devices/TremoloAutoPanDevice.h"
#include "../../audio/native/devices/TruePeakLimiterDevice.h"

#include "AngelBassUi.h"
#include "AngelDrumsUi.h"
#include "AngelSynthUi.h"
#include "AngelTuneUi.h"
#include "AutoFilterUi.h"
#include "DownsamplerUi.h"
#include "DrumBussUi.h"
#include "DynamicEqUi.h"
#include "HalfTimeUi.h"
#include "ModulationSuiteUi.h"
#include "MultiCompUi.h"
#include "NoiseGateUi.h"
#include "MultiDelayUi.h"
#include "MultiReverbUi.h"
#include "MultiSamplerUi.h"
#include "OttMultibandUi.h"
#include "QuickSamplerUi.h"
#include "RoarDistortionUi.h"
#include "TremoloAutoPanUi.h"
#include "TruePeakLimiterUi.h"

namespace angeldaw {

class NativeDevicePopOutWindow::ContentWrapper : public juce::Component,
                                                 private juce::Timer {
public:
    ContentWrapper(std::shared_ptr<NativeDeviceBase> device,
                   std::function<void()> onRedock)
        : device_(std::move(device)), onRedock_(std::move(onRedock)) {
        bypassBtn_.setTooltip("Bypass Device");
        bypassBtn_.setToggleState(true, juce::dontSendNotification);
        addAndMakeVisible(bypassBtn_);

        titleLabel_.setText(device_ ? device_->getDeviceDisplayName() : "AngelDaw Native", juce::dontSendNotification);
        titleLabel_.setFont(juce::FontOptions(14.0f, juce::Font::bold));
        titleLabel_.setColour(juce::Label::textColourId, Palette::textPrimary);
        addAndMakeVisible(titleLabel_);

        contextBadge_.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        contextBadge_.setColour(juce::Label::textColourId, Palette::accentTeal);
        contextBadge_.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(contextBadge_);

        if (device_) {
            const auto presets = device_->getFactoryPresets();
            int idx = 1;
            for (const auto& p : presets) {
                presetCombo_.addItem(p.name, idx++);
            }
            if (!presets.empty()) {
                presetCombo_.setSelectedId(device_->getCurrentPresetIndex() + 1, juce::dontSendNotification);
            }
            presetCombo_.setTooltip("Factory Presets");
            presetCombo_.onChange = [this]() {
                if (device_ && presetCombo_.getSelectedId() > 0) {
                    device_->loadPreset(presetCombo_.getSelectedId() - 1);
                }
            };
            addAndMakeVisible(presetCombo_);

            body_ = createNativeDevicePopOutComponent(device_);
            if (body_) {
                addAndMakeVisible(*body_);
            }
        }

        redockBtn_.setTooltip("Re-dock into FX Chain");
        redockBtn_.onClick = [this]() {
            if (onRedock_) {
                auto cb = onRedock_;
                juce::MessageManager::callAsync([cb]() { cb(); });
            }
        };
        addAndMakeVisible(redockBtn_);

        const int w = body_ ? std::max(520, body_->getWidth()) : 560;
        const int h = (body_ ? std::max(260, body_->getHeight()) : 300) + 38;
        setSize(w, h);
        startTimerHz(10);
    }

    ~ContentWrapper() override { stopTimer(); }

    void paint(juce::Graphics& g) override {
        g.fillAll(Palette::canvasBg);
        auto header = getLocalBounds().removeFromTop(36).toFloat();
        g.setColour(Palette::panelBg);
        g.fillRect(header);
        g.setColour(Palette::border);
        g.drawHorizontalLine(36, 0.0f, static_cast<float>(getWidth()));
    }

    void resized() override {
        auto b = getLocalBounds();
        auto header = b.removeFromTop(36).reduced(8, 6);
        bypassBtn_.setBounds(header.removeFromLeft(24));
        header.removeFromLeft(6);
        redockBtn_.setBounds(header.removeFromRight(24));
        header.removeFromRight(6);
        presetCombo_.setBounds(header.removeFromRight(170));
        header.removeFromRight(8);
        contextBadge_.setBounds(header.removeFromRight(120));
        titleLabel_.setBounds(header);

        if (body_) {
            body_->setBounds(b.reduced(6));
        }
    }

private:
    void timerCallback() override {
        if (!device_) return;
        const auto& ctx = device_->getMusicalContext();
        static const char* kNotes[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        const int root = std::clamp(ctx.projectKeyRootMidi, 0, 11);
        contextBadge_.setText(
            juce::String(kNotes[root]) + " | " + juce::String(ctx.bpm, 1) + " BPM",
            juce::dontSendNotification);
    }

    std::shared_ptr<NativeDeviceBase> device_;
    std::function<void()> onRedock_;
    AngelIcons::IconButton bypassBtn_{"Bypass", AngelIcons::IconId::Bypass};
    juce::Label titleLabel_;
    juce::Label contextBadge_;
    juce::ComboBox presetCombo_;
    AngelIcons::IconButton redockBtn_{"Re-dock", AngelIcons::IconId::PopIn};
    std::unique_ptr<juce::Component> body_;
};

NativeDevicePopOutWindow::NativeDevicePopOutWindow(std::shared_ptr<NativeDeviceBase> device,
                                                   std::function<void()> onRedockRequested)
    : juce::DocumentWindow(device ? device->getDeviceDisplayName() : "AngelDaw Native",
                           Palette::panelBg,
                           juce::DocumentWindow::closeButton),
      onRedockRequested_(std::move(onRedockRequested)) {
    setUsingNativeTitleBar(true);
    setResizable(true, false);
    auto* wrapper = new ContentWrapper(std::move(device), onRedockRequested_);
    setContentOwned(wrapper, true);
    setResizeLimits(wrapper->getWidth(), wrapper->getHeight(), 2400, 1600);
    centreWithSize(wrapper->getWidth(), wrapper->getHeight());
    setVisible(true);
    applyDarkTitleBar(this);
}

void NativeDevicePopOutWindow::closeButtonPressed() {
    setVisible(false);
    if (onRedockRequested_) {
        auto cb = onRedockRequested_;
        juce::MessageManager::callAsync([cb]() { cb(); });
    }
}

std::unique_ptr<juce::Component> createNativeDevicePopOutComponent(std::shared_ptr<NativeDeviceBase> device) {
    if (auto d = std::dynamic_pointer_cast<AutoFilterDevice>(device)) return std::make_unique<AutoFilterPopOutView>(d);
    if (auto d = std::dynamic_pointer_cast<DrumBussDevice>(device)) return std::make_unique<DrumBussPopOutView>(d);
    if (auto d = std::dynamic_pointer_cast<HalfTimeDevice>(device)) return std::make_unique<HalfTimePopOutView>(d);
    if (auto d = std::dynamic_pointer_cast<DownsamplerDevice>(device)) return std::make_unique<DownsamplerPopOutView>(d);
    if (auto d = std::dynamic_pointer_cast<TremoloAutoPanDevice>(device)) return std::make_unique<TremoloAutoPanPopOutView>(d);
    if (auto d = std::dynamic_pointer_cast<ModulationSuiteDevice>(device)) return std::make_unique<ModulationSuitePopOutView>(d);
    if (auto d = std::dynamic_pointer_cast<MultiCompDevice>(device)) return std::make_unique<MultiCompPopOutView>(d);
    if (auto d = std::dynamic_pointer_cast<NoiseGateDevice>(device)) return std::make_unique<NoiseGatePopOutView>(d);
    if (auto d = std::dynamic_pointer_cast<OttMultibandDevice>(device)) return std::make_unique<OttMultibandPopOutView>(d);
    if (auto d = std::dynamic_pointer_cast<TruePeakLimiterDevice>(device)) return std::make_unique<TruePeakLimiterPopOutView>(d);
    if (auto d = std::dynamic_pointer_cast<DynamicEqDevice>(device)) return std::make_unique<DynamicEqPopOutView>(d);
    if (auto d = std::dynamic_pointer_cast<RoarDistortionDevice>(device)) return std::make_unique<RoarDistortionPopOutView>(d);
    if (auto d = std::dynamic_pointer_cast<MultiDelayDevice>(device)) return std::make_unique<MultiDelayPopOutView>(d);
    if (auto d = std::dynamic_pointer_cast<MultiReverbDevice>(device)) return std::make_unique<MultiReverbPopOutView>(d);
    if (auto d = std::dynamic_pointer_cast<QuickSamplerDevice>(device)) return std::make_unique<QuickSamplerPopOutView>(d);
    if (auto d = std::dynamic_pointer_cast<MultiSamplerDevice>(device)) return std::make_unique<MultiSamplerPopOutView>(d);
    if (auto d = std::dynamic_pointer_cast<AngelSynthDevice>(device)) return std::make_unique<AngelSynthPopOutView>(d);
    if (auto d = std::dynamic_pointer_cast<AngelBassDevice>(device)) return std::make_unique<AngelBassPopOutView>(d);
    if (auto d = std::dynamic_pointer_cast<AngelDrumsDevice>(device)) return std::make_unique<AngelDrumsPopOutView>(d);
    if (auto d = std::dynamic_pointer_cast<AngelTuneDevice>(device)) return std::make_unique<AngelTunePopOutView>(d);

    auto fallback = std::make_unique<juce::Component>();
    fallback->setSize(520, 260);
    return fallback;
}

std::unique_ptr<juce::Component> createNativeDeviceStripVisualizer(NativeDeviceBase& device) {
    if (auto* d = dynamic_cast<AutoFilterDevice*>(&device)) return std::make_unique<AutoFilterStripViz>(*d);
    if (auto* d = dynamic_cast<DrumBussDevice*>(&device)) return std::make_unique<DrumBussStripViz>(*d);
    if (auto* d = dynamic_cast<HalfTimeDevice*>(&device)) return std::make_unique<HalfTimeStripViz>(*d);
    if (auto* d = dynamic_cast<DownsamplerDevice*>(&device)) return std::make_unique<DownsamplerStripViz>(*d);
    if (auto* d = dynamic_cast<TremoloAutoPanDevice*>(&device)) return std::make_unique<TremoloAutoPanStripViz>(*d);
    if (auto* d = dynamic_cast<ModulationSuiteDevice*>(&device)) return std::make_unique<ModulationSuiteStripViz>(*d);
    if (auto* d = dynamic_cast<MultiCompDevice*>(&device)) return std::make_unique<MultiCompStripViz>(*d);
    if (auto* d = dynamic_cast<NoiseGateDevice*>(&device)) return std::make_unique<NoiseGateStripViz>(*d);
    if (auto* d = dynamic_cast<OttMultibandDevice*>(&device)) return std::make_unique<OttMultibandStripViz>(*d);
    if (auto* d = dynamic_cast<TruePeakLimiterDevice*>(&device)) return std::make_unique<TruePeakLimiterStripViz>(*d);
    if (auto* d = dynamic_cast<DynamicEqDevice*>(&device)) return std::make_unique<DynamicEqStripViz>(*d);
    if (auto* d = dynamic_cast<RoarDistortionDevice*>(&device)) return std::make_unique<RoarDistortionStripViz>(*d);
    if (auto* d = dynamic_cast<MultiDelayDevice*>(&device)) return std::make_unique<MultiDelayStripViz>(*d);
    if (auto* d = dynamic_cast<MultiReverbDevice*>(&device)) return std::make_unique<MultiReverbStripViz>(*d);
    if (auto* d = dynamic_cast<QuickSamplerDevice*>(&device)) return std::make_unique<QuickSamplerStripViz>(*d);
    if (auto* d = dynamic_cast<MultiSamplerDevice*>(&device)) return std::make_unique<MultiSamplerStripViz>(*d);
    if (auto* d = dynamic_cast<AngelSynthDevice*>(&device)) return std::make_unique<AngelSynthStripViz>(*d);
    if (auto* d = dynamic_cast<AngelBassDevice*>(&device)) return std::make_unique<AngelBassStripViz>(*d);
    if (auto* d = dynamic_cast<AngelDrumsDevice*>(&device)) return std::make_unique<AngelDrumsStripViz>(*d);
    if (auto* d = dynamic_cast<AngelTuneDevice*>(&device)) return std::make_unique<AngelTuneStripViz>(*d);
    return nullptr;
}

} // namespace angeldaw
