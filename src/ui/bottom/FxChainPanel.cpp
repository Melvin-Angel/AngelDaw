#include "FxChainPanel.h"

#include "../../audio/native/devices/QuickSamplerDevice.h"
#include "../native/NativeDevicePopOutWindow.h"
#include "../theme/AngelDawLookAndFeel.h"
#include "../theme/WindowChromeHelper.h"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <unordered_map>

namespace angeldaw {

// ============================================================================
// MacroRackStrip (1-8 FX Rack Macro Knobs)
// ============================================================================
MacroRackStrip::MacroRackStrip() {
    for (int i = 0; i < 8; ++i) {
        auto& cell = cells_[static_cast<size_t>(i)];
        cell.slider.setSliderStyle(juce::Slider::RotaryVerticalDrag);
        cell.slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        cell.slider.setRange(0.0, 1.0, 0.005);
        cell.slider.setDoubleClickReturnValue(true, 0.5);
        cell.slider.setValue(0.5, juce::dontSendNotification);
        cell.slider.onValueChange = [this, i]() {
            if (!updating_ && onMacroValueChanged) {
                onMacroValueChanged(i, static_cast<float>(cells_[static_cast<size_t>(i)].slider.getValue()));
            }
        };
        addAndMakeVisible(cell.slider);

        cell.label.setText("M" + juce::String(i + 1), juce::dontSendNotification);
        cell.label.setFont(juce::FontOptions(10.0f));
        cell.label.setJustificationType(juce::Justification::centred);
        cell.label.setColour(juce::Label::textColourId, Palette::textMuted);
        cell.label.setEditable(false, true, false);
        cell.label.onTextChange = [this, i]() {
            if (onMacroRenamed) {
                onMacroRenamed(i, cells_[static_cast<size_t>(i)].label.getText().toStdString());
            }
        };
        addAndMakeVisible(cell.label);
    }
}

void MacroRackStrip::syncFromMacros(const std::vector<FxRackMacro>& macros) {
    updating_ = true;
    for (int i = 0; i < 8; ++i) {
        auto& cell = cells_[static_cast<size_t>(i)];
        if (i < static_cast<int>(macros.size())) {
            const auto& m = macros[static_cast<size_t>(i)];
            cell.slider.setValue(m.value, juce::dontSendNotification);
            cell.label.setText(m.name.empty() ? ("M" + juce::String(i + 1)) : juce::String(m.name), juce::dontSendNotification);
            cell.label.setColour(juce::Label::textColourId, m.mappings.empty() ? Palette::textMuted : Palette::accentAmber);
        } else {
            cell.slider.setValue(0.5, juce::dontSendNotification);
            cell.label.setText("M" + juce::String(i + 1), juce::dontSendNotification);
            cell.label.setColour(juce::Label::textColourId, Palette::textMuted);
        }
    }
    updating_ = false;
}

void MacroRackStrip::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(Palette::cardBg);
    g.fillRoundedRectangle(b, 4.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(b, 4.0f, 1.0f);

    auto hdr = b.removeFromTop(20.0f);
    g.setColour(Palette::panelBg);
    g.fillRoundedRectangle(hdr, 3.0f);
    g.setColour(Palette::textPrimary);
    g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    g.drawText("Macros (1-8)", hdr.reduced(6, 0), juce::Justification::centredLeft);
}

void MacroRackStrip::resized() {
    auto area = getLocalBounds().reduced(4);
    area.removeFromTop(22);
    const int cols = 4;
    const int rows = 2;
    const int cw = std::max(1, area.getWidth() / cols);
    const int ch = std::max(1, area.getHeight() / rows);
    for (int i = 0; i < 8; ++i) {
        const int r = i / cols;
        const int c = i % cols;
        juce::Rectangle<int> cell(area.getX() + c * cw, area.getY() + r * ch, cw, ch);
        cells_[static_cast<size_t>(i)].label.setBounds(cell.removeFromBottom(14));
        cells_[static_cast<size_t>(i)].slider.setBounds(cell);
    }
}

// ============================================================================
// FxChainPanel
// ============================================================================
FxChainPanel::FxChainPanel(ProjectModel& project, AudioEngine& audioEngine)
    : project_(project), audioEngine_(audioEngine) {
    setWantsKeyboardFocus(true);
    viewport_.setViewedComponent(&chainContainer_, false);
    viewport_.setScrollBarsShown(false, true);
    addAndMakeVisible(viewport_);

    addChildComponent(macroStrip_);
    macroStrip_.onMacroValueChanged = [this](int idx, float val) { applyMacroValue(idx, val); };
    macroStrip_.onMacroRenamed = [this](int idx, const std::string& name) {
        if (auto* t = project_.findTrackById(selectedTrackId_)) {
            if (t->macros.size() <= static_cast<size_t>(idx)) t->macros.resize(8);
            t->macros[static_cast<size_t>(idx)].name = name.empty() ? ("M" + std::to_string(idx + 1)) : name;
        }
    };

    addPluginBtn_.setTooltip("Add Plugin");
    addPluginBtn_.onClick = [this]() {
        const auto b = addPluginBtn_.getScreenBounds();
        showAddPluginMenu({ b.getX(), b.getBottom() });
    };
    chainContainer_.addAndMakeVisible(addPluginBtn_);

    saveRackBtn_.setTooltip("Save FX Rack");
    saveRackBtn_.onClick = [this]() { saveCurrentChainAsRackPrompt(); };
    chainContainer_.addAndMakeVisible(saveRackBtn_);

    macrosBtn_.setClickingTogglesState(true);
    macrosBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::accentAmber);
    macrosBtn_.setTooltip("Toggle Macro Knobs");
    macrosBtn_.onClick = [this]() {
        macrosVisible_ = macrosBtn_.getToggleState();
        resized();
    };
    addAndMakeVisible(macrosBtn_);

    backToRackBtn_.onClick = [this]() {
        setSelectedDrumRackBus(selectedTrackId_);
    };
    addChildComponent(backToRackBtn_);

    breadcrumbLabel_.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    breadcrumbLabel_.setColour(juce::Label::textColourId, Palette::accentAmber);
    addChildComponent(breadcrumbLabel_);

    utilityView_.onParametersChanged = [this](const UtilityParameters& params) {
        if (auto* u = getActiveUtility()) {
            *u = params;
            audioEngine_.syncAtomicParameters(project_);
        }
    };
    utilityView_.onCollapseToggled = [this](bool collapsed) {
        if (auto* u = getActiveUtility()) {
            if (onBeforeEdit) onBeforeEdit(collapsed ? "Fold Utility" : "Unfold Utility");
            u->collapsed = collapsed;
            if (onAfterEdit) onAfterEdit(collapsed ? "Fold Utility" : "Unfold Utility");
        }
        resized();
    };
    utilityView_.onFoldAllRequested = [this]() { foldAllDevices(); };
    utilityView_.onUnfoldAllRequested = [this]() { unfoldAllDevices(); };
    addAndMakeVisible(utilityView_);

    popOutBtn_.setTooltip("Pop Out FX Chain");
    popOutBtn_.onClick = [this]() {
        if (onPopOutRequested) onPopOutRequested();
    };
    addAndMakeVisible(popOutBtn_);

    startTimerHz(20);
}

FxChainPanel::~FxChainPanel() {
    stopTimer();
    closeAllNativePluginWindows();
}

bool FxChainPanel::isNativePluginWindowOpen(const std::string& slotId) const {
    return poppedPluginWindows_.find(slotId) != poppedPluginWindows_.end();
}

void FxChainPanel::setSlotPoppedOutState(const std::string& slotId, bool popped) {
    if (auto* sls = getActiveSlots()) {
        for (auto& s : *sls) {
            if (s.slotId == slotId) {
                s.poppedOut = popped;
                return;
            }
        }
    }
    if (auto* t = project_.findTrackById(selectedTrackId_)) {
        for (auto& g : t->deviceGroups) {
            for (auto& s : g.childDevices) {
                if (s.slotId == slotId) {
                    s.poppedOut = popped;
                    return;
                }
            }
        }
    }
}

void FxChainPanel::openNativePluginWindow(const std::string& slotId) {
    if (isNativePluginWindowOpen(slotId)) return;
    auto inst = audioEngine_.getPluginHost().getSlotInstance(slotId);
    if (!inst || !inst->hasEditor()) return;

    if (auto nativeDev = std::dynamic_pointer_cast<NativeDeviceBase>(inst)) {
        juce::Component::SafePointer<FxChainPanel> safeThis(this);
        auto win = std::make_unique<NativeDevicePopOutWindow>(nativeDev, [safeThis, slotId]() {
            if (safeThis) safeThis->closeNativePluginWindow(slotId);
        });
        poppedPluginWindows_[slotId] = std::move(win);
        setSlotPoppedOutState(slotId, true);
        for (auto& sl : pluginSlots_) {
            if (sl && sl->getSlotId() == slotId) sl->setNativeUiOpen(true);
        }
        for (auto& gs : groupSlots_) {
            if (gs) gs->setNativeUiOpenForSlot(slotId, true);
        }
        return;
    }

    std::string title = inst->getName().toStdString();
    if (auto* ed = inst->createEditorIfNeeded()) {
        class FloatingPluginWindow : public juce::DocumentWindow {
        public:
            FloatingPluginWindow(const juce::String& t, std::function<void()> onClose)
                : DocumentWindow(t, Palette::panelBg, DocumentWindow::closeButton),
                  onClose_(std::move(onClose)) {
                setUsingNativeTitleBar(true);
            }
            void closeButtonPressed() override {
                setVisible(false);
                if (onClose_) onClose_();
            }
        private:
            std::function<void()> onClose_;
        };

        juce::Component::SafePointer<FxChainPanel> safeThis(this);
        auto win = std::make_unique<FloatingPluginWindow>(title, [safeThis, slotId]() {
            juce::MessageManager::callAsync([safeThis, slotId]() {
                if (safeThis) safeThis->closeNativePluginWindow(slotId);
            });
        });
        win->setContentOwned(ed, true);
        win->centreWithSize(ed->getWidth(), ed->getHeight());
        win->setVisible(true);
        applyDarkTitleBar(win.get());
        poppedPluginWindows_[slotId] = std::move(win);
        setSlotPoppedOutState(slotId, true);
        for (auto& sl : pluginSlots_) {
            if (sl && sl->getSlotId() == slotId) sl->setNativeUiOpen(true);
        }
        for (auto& gs : groupSlots_) {
            if (gs) gs->setNativeUiOpenForSlot(slotId, true);
        }
    }
}

void FxChainPanel::closeNativePluginWindow(const std::string& slotId) {
    auto it = poppedPluginWindows_.find(slotId);
    if (it != poppedPluginWindows_.end()) {
        poppedPluginWindows_.erase(it);
    }
    setSlotPoppedOutState(slotId, false);
    for (auto& sl : pluginSlots_) {
        if (sl && sl->getSlotId() == slotId) sl->setNativeUiOpen(false);
    }
    for (auto& gs : groupSlots_) {
        if (gs) gs->setNativeUiOpenForSlot(slotId, false);
    }
}

void FxChainPanel::closeAllNativePluginWindows() {
    poppedPluginWindows_.clear();
    for (auto& sl : pluginSlots_) {
        if (sl) sl->setNativeUiOpen(false);
    }
    for (auto& gs : groupSlots_) {
        if (gs) {
            for (const auto& c : gs->getModel().childDevices) {
                gs->setNativeUiOpenForSlot(c.slotId, false);
            }
        }
    }
}

void FxChainPanel::toggleNativePluginWindow(const std::string& slotId) {
    if (isNativePluginWindowOpen(slotId)) {
        closeNativePluginWindow(slotId);
        return;
    }
    openNativePluginWindow(slotId);
}

void FxChainPanel::syncPoppedWindowsForCurrentChain() {
    auto* sls = getActiveSlots();
    if (sls) {
        for (const auto& s : *sls) {
            if (s.poppedOut && !isNativePluginWindowOpen(s.slotId)) {
                openNativePluginWindow(s.slotId);
            }
        }
    }
    if (targetMode_ == FxChainTarget::Track) {
        if (auto* t = project_.findTrackById(selectedTrackId_)) {
            for (const auto& g : t->deviceGroups) {
                for (const auto& s : g.childDevices) {
                    if (s.poppedOut && !isNativePluginWindowOpen(s.slotId)) {
                        openNativePluginWindow(s.slotId);
                    }
                }
            }
        }
    }
}

void FxChainPanel::setAllDevicesFolded(bool folded) {
    auto* t = project_.findTrackById(selectedTrackId_);
    if (!t) return;
    if (onBeforeEdit) onBeforeEdit(folded ? "Fold All Devices" : "Unfold All Devices");
    if (t->type == TrackType::Midi && targetMode_ != FxChainTarget::DrumRackRow) {
        if (t->drumRack.enabled) t->drumRack.collapsed = folded;
        else t->instrumentCollapsed = folded;
    }
    if (auto* sls = getActiveSlots()) {
        for (auto& s : *sls) s.collapsed = folded;
    }
    if (targetMode_ == FxChainTarget::Track) {
        for (auto& g : t->deviceGroups) {
            g.stripFolded = folded;
        }
    }
    if (auto* u = getActiveUtility()) {
        u->collapsed = folded;
    }
    if (onAfterEdit) onAfterEdit(folded ? "Fold All Devices" : "Unfold All Devices");
    rebuildChain();
}

void FxChainPanel::foldAllDevices() { setAllDevicesFolded(true); }
void FxChainPanel::unfoldAllDevices() { setAllDevicesFolded(false); }

void FxChainPanel::handleSampleDroppedOnPlugin(const std::string& slotId, const juce::File& file) {
    if (!file.existsAsFile()) return;
    if (!isNativePluginWindowOpen(slotId)) {
        openNativePluginWindow(slotId);
    }
    auto winIt = poppedPluginWindows_.find(slotId);
    if (winIt != poppedPluginWindows_.end() && winIt->second) {
        if (auto* content = winIt->second->getContentComponent()) {
            const juce::StringArray paths(file.getFullPathName());
            std::function<bool(juce::Component*)> dispatchDrop = [&](juce::Component* c) -> bool {
                if (!c) return false;
                if (auto* fdt = dynamic_cast<juce::FileDragAndDropTarget*>(c)) {
                    if (fdt->isInterestedInFileDrag(paths)) {
                        fdt->filesDropped(paths, c->getWidth() / 2, c->getHeight() / 2);
                        return true;
                    }
                }
                for (int i = 0; i < c->getNumChildComponents(); ++i) {
                    if (dispatchDrop(c->getChildComponent(i))) return true;
                }
                return false;
            };
            dispatchDrop(content);
        }
    }
}

void FxChainPanel::timerCallback() {
    if (selectedTrackId_.empty()) return;
    if (auto* snap = audioEngine_.getActiveSnapshot()) {
        if (auto* node = snap->findNodeByTrackId(selectedTrackId_)) {
            utilityView_.setPeakLevels(
                node->peakL.load(std::memory_order_relaxed),
                node->peakR.load(std::memory_order_relaxed));
        }
    }
}

std::vector<PluginSlotModel>* FxChainPanel::getActiveSlots() {
    auto* t = project_.findTrackById(selectedTrackId_);
    if (!t) return nullptr;
    if (targetMode_ == FxChainTarget::DrumRackRow && t->drumRack.enabled &&
        drumRowIndex_ >= 0 && drumRowIndex_ < static_cast<int>(t->drumRack.slots.size())) {
        return &t->drumRack.slots[static_cast<size_t>(drumRowIndex_)].fxSlots;
    }
    if (targetMode_ == FxChainTarget::DrumRackBus && t->drumRack.enabled) {
        return &t->drumRack.rackFxSlots;
    }
    return &t->pluginSlots;
}

UtilityParameters* FxChainPanel::getActiveUtility() {
    auto* t = project_.findTrackById(selectedTrackId_);
    if (!t) return nullptr;
    if (targetMode_ == FxChainTarget::DrumRackBus && t->drumRack.enabled) {
        return &t->drumRack.rackUtility;
    }
    if (targetMode_ == FxChainTarget::DrumRackRow) {
        return nullptr;
    }
    return &t->utility;
}

void FxChainPanel::setSelectedTrack(const std::string& trackId) {
    auto* t = project_.findTrackById(trackId);
    const FxChainTarget nextMode = (t && t->drumRack.enabled) ? FxChainTarget::DrumRackBus : FxChainTarget::Track;
    if (selectedTrackId_ != trackId || targetMode_ != nextMode || drumRowIndex_ != -1) {
        closeAllNativePluginWindows();
    }
    selectedTrackId_ = trackId;
    targetMode_ = nextMode;
    drumRowIndex_ = -1;
    rebuildChain();
}

void FxChainPanel::setSelectedDrumRackBus(const std::string& trackId) {
    if (selectedTrackId_ != trackId || targetMode_ != FxChainTarget::DrumRackBus || drumRowIndex_ != -1) {
        closeAllNativePluginWindows();
    }
    selectedTrackId_ = trackId;
    targetMode_ = FxChainTarget::DrumRackBus;
    drumRowIndex_ = -1;
    rebuildChain();
}

void FxChainPanel::setSelectedDrumRow(const std::string& trackId, int rowIndex) {
    if (selectedTrackId_ != trackId || targetMode_ != FxChainTarget::DrumRackRow || drumRowIndex_ != rowIndex) {
        closeAllNativePluginWindows();
    }
    selectedTrackId_ = trackId;
    targetMode_ = FxChainTarget::DrumRackRow;
    drumRowIndex_ = rowIndex;
    rebuildChain();
}

void FxChainPanel::addPluginToTrack(const std::string& trackId, const DiscoveredPluginInfo& info) {
    if (trackId.empty()) return;
    if (info.id == "builtin:drum_rack") {
        replaceTrackInstrumentWithDrumRack(trackId);
        return;
    }
    setSelectedTrack(trackId);
    addPluginToSelectedTrack(info);
}

void FxChainPanel::replaceTrackInstrumentWithDrumRack(const std::string& trackId) {
    auto* t = project_.findTrackById(trackId);
    if (!t || t->type != TrackType::Midi) return;

    if (onBeforeEdit) onBeforeEdit("Load Drum Rack");
    // Remove any existing hosted instrument plugin(s) from the MIDI track
    for (auto it = t->pluginSlots.begin(); it != t->pluginSlots.end(); ) {
        if (it->isInstrument) {
            poppedPluginWindows_.erase(it->slotId);
            audioEngine_.getPluginHost().removeSlotInstance(it->slotId);
            it = t->pluginSlots.erase(it);
        } else {
            ++it;
        }
    }
    if (t->drumRack.slots.empty()) {
        t->drumRack = DrumRackModel::createDefault8SlotKit();
    } else {
        t->drumRack.enabled = true;
    }
    if (onAfterEdit) onAfterEdit("Load Drum Rack");

    selectedTrackId_ = trackId;
    targetMode_ = FxChainTarget::DrumRackBus;
    drumRowIndex_ = -1;
    rebuildChain();
    if (onDrumRackMutated) onDrumRackMutated(trackId);
    if (onChainMutated) onChainMutated();
}

void FxChainPanel::loadSampleIntoQuickSampler(const std::string& trackId, const juce::File& file) {
    auto* t = project_.findTrackById(trackId);
    if (!t || t->type != TrackType::Midi || !file.existsAsFile()) return;

    if (onBeforeEdit) onBeforeEdit("Load Sample in QuickSampler");
    if (t->drumRack.enabled) {
        t->drumRack.enabled = false;
        targetMode_ = FxChainTarget::Track;
    }

    std::string quickSamplerSlotId;
    for (const auto& s : t->pluginSlots) {
        if (s.isInstrument && s.pluginId == "angeldaw.quick_sampler") {
            quickSamplerSlotId = s.slotId;
            break;
        }
    }
    if (quickSamplerSlotId.empty()) {
        for (auto it = t->pluginSlots.begin(); it != t->pluginSlots.end(); ) {
            if (it->isInstrument) {
                poppedPluginWindows_.erase(it->slotId);
                audioEngine_.getPluginHost().removeSlotInstance(it->slotId);
                it = t->pluginSlots.erase(it);
            } else {
                ++it;
            }
        }
        if (const auto* qsInfo = audioEngine_.getPluginHost().findPluginById("angeldaw.quick_sampler")) {
            PluginSlotModel slot;
            slot.slotId = ProjectModel::generateId("plg");
            slot.pluginId = qsInfo->id;
            slot.pluginName = qsInfo->name;
            slot.formatName = qsInfo->format;
            slot.isInstrument = true;
            audioEngine_.getPluginHost().createPluginInstance(
                slot.slotId, *qsInfo, audioEngine_.getSampleRate(), audioEngine_.getBlockSize());
            quickSamplerSlotId = slot.slotId;
            t->pluginSlots.insert(t->pluginSlots.begin(), std::move(slot));
        }
    }
    if (!quickSamplerSlotId.empty()) {
        if (auto inst = audioEngine_.getPluginHost().getSlotInstance(quickSamplerSlotId)) {
            if (auto* qs = dynamic_cast<QuickSamplerDevice*>(inst.get())) {
                qs->loadSampleFile(file);
            }
        }
    }
    if (onAfterEdit) onAfterEdit("Load Sample in QuickSampler");

    selectedTrackId_ = trackId;
    rebuildChain();
    if (onDrumRackMutated) onDrumRackMutated(trackId);
    if (onChainMutated) onChainMutated();
}

void FxChainPanel::sliceQuickSamplerToDrumRack(const std::string& trackId,
                                               const std::string& sampleFilePath,
                                               const std::vector<int>& sliceStartSamples) {
    auto* t = project_.findTrackById(trackId);
    if (!t || t->type != TrackType::Midi) return;

    if (onBeforeEdit) onBeforeEdit("Slice QuickSampler to Drum Rack");
    for (auto it = t->pluginSlots.begin(); it != t->pluginSlots.end(); ) {
        if (it->isInstrument) {
            poppedPluginWindows_.erase(it->slotId);
            audioEngine_.getPluginHost().removeSlotInstance(it->slotId);
            it = t->pluginSlots.erase(it);
        } else {
            ++it;
        }
    }

    t->drumRack.enabled = true;
    t->drumRack.baseMidiNote = 36;
    t->drumRack.slots.clear();

    const size_t count = std::min<size_t>(std::max<size_t>(1, sliceStartSamples.size()), 16);
    for (size_t i = 0; i < count; ++i) {
        DrumSlotModel slot;
        slot.slotId = ProjectModel::generateId("drw");
        slot.name = "Slice " + std::to_string(i + 1);
        slot.midiNote = 36 + static_cast<int>(i);
        slot.sampleFilePath = sampleFilePath;
        t->drumRack.slots.push_back(std::move(slot));
    }
    if (onAfterEdit) onAfterEdit("Slice QuickSampler to Drum Rack");

    selectedTrackId_ = trackId;
    targetMode_ = FxChainTarget::DrumRackBus;
    drumRowIndex_ = -1;
    rebuildChain();
    if (onDrumRackMutated) onDrumRackMutated(trackId);
    if (onChainMutated) onChainMutated();
}

void FxChainPanel::addPluginToSelectedTrack(const DiscoveredPluginInfo& info, int insertIndex) {
    if (info.id == "builtin:drum_rack") {
        replaceTrackInstrumentWithDrumRack(selectedTrackId_);
        return;
    }
    auto* t = project_.findTrackById(selectedTrackId_);
    if (!t) return;

    if (info.isInstrument && t->type == TrackType::Midi && targetMode_ != FxChainTarget::DrumRackRow) {
        if (onBeforeEdit) onBeforeEdit("Replace Instrument " + info.name);
        if (t->drumRack.enabled) {
            t->drumRack.enabled = false;
            targetMode_ = FxChainTarget::Track;
        }
        for (auto it = t->pluginSlots.begin(); it != t->pluginSlots.end(); ) {
            if (it->isInstrument) {
                audioEngine_.getPluginHost().removeSlotInstance(it->slotId);
                it = t->pluginSlots.erase(it);
            } else {
                ++it;
            }
        }
        PluginSlotModel slot;
        slot.slotId = ProjectModel::generateId("plg");
        slot.pluginId = info.id;
        slot.pluginName = info.name;
        slot.formatName = info.format;
        slot.isInstrument = true;

        audioEngine_.getPluginHost().createPluginInstance(slot.slotId, info, audioEngine_.getSampleRate(), audioEngine_.getBlockSize());
        t->pluginSlots.insert(t->pluginSlots.begin(), std::move(slot));
        if (onAfterEdit) onAfterEdit("Replace Instrument " + info.name);
        rebuildChain();
        if (onDrumRackMutated) onDrumRackMutated(selectedTrackId_);
        if (onChainMutated) onChainMutated();
        return;
    }

    auto* slots = getActiveSlots();
    if (!slots) return;

    if (onBeforeEdit) onBeforeEdit("Add Plugin " + info.name);
    PluginSlotModel slot;
    slot.slotId = ProjectModel::generateId("plg");
    slot.pluginId = info.id;
    slot.pluginName = info.name;
    slot.formatName = info.format;
    slot.isInstrument = info.isInstrument;

    audioEngine_.getPluginHost().createPluginInstance(slot.slotId, info, audioEngine_.getSampleRate(), audioEngine_.getBlockSize());
    if (insertIndex >= 0 && insertIndex <= static_cast<int>(slots->size())) {
        slots->insert(slots->begin() + insertIndex, std::move(slot));
    } else {
        slots->push_back(std::move(slot));
    }
    if (onAfterEdit) onAfterEdit("Add Plugin " + info.name);
    rebuildChain();
    if (onChainMutated) onChainMutated();
}

void FxChainPanel::applyMacroValue(int macroIndex, float value) {
    auto* t = project_.findTrackById(selectedTrackId_);
    if (!t || macroIndex < 0 || macroIndex >= 8) return;
    if (t->macros.size() < 8) t->macros.resize(8);
    auto& macro = t->macros[static_cast<size_t>(macroIndex)];
    macro.value = std::clamp(value, 0.0f, 1.0f);

    for (const auto& mp : macro.mappings) {
        if (mp.slotIndex < 0 || mp.slotIndex >= static_cast<int>(t->pluginSlots.size())) continue;
        const auto& slot = t->pluginSlots[static_cast<size_t>(mp.slotIndex)];
        if (auto inst = audioEngine_.getPluginHost().getSlotInstance(slot.slotId)) {
            const auto& params = inst->getParameters();
            if (mp.paramIndex >= 0 && mp.paramIndex < params.size() && params[mp.paramIndex]) {
                const float mapped = std::clamp(mp.minVal + macro.value * (mp.maxVal - mp.minVal), 0.0f, 1.0f);
                params[mp.paramIndex]->setValueNotifyingHost(mapped);
            }
        }
    }
}

void FxChainPanel::showMapToMacroMenu(const std::string& slotId, int paramIndex) {
    auto* t = project_.findTrackById(selectedTrackId_);
    if (!t) return;
    int slotIdx = -1;
    for (size_t i = 0; i < t->pluginSlots.size(); ++i) {
        if (t->pluginSlots[i].slotId == slotId) { slotIdx = static_cast<int>(i); break; }
    }
    if (slotIdx < 0) return;

    if (t->macros.size() < 8) t->macros.resize(8);
    juce::PopupMenu menu;
    for (int i = 0; i < 8; ++i) {
        const auto mName = t->macros[static_cast<size_t>(i)].name.empty()
            ? ("Macro " + std::to_string(i + 1))
            : t->macros[static_cast<size_t>(i)].name;
        menu.addItem(i + 1, "Bind to M" + juce::String(i + 1) + " (" + juce::String(mName) + ")");
    }
    juce::Component::SafePointer<FxChainPanel> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options(), [safeThis, slotIdx, paramIndex](int res) {
        if (!safeThis || res < 1 || res > 8) return;
        auto* trk = safeThis->project_.findTrackById(safeThis->selectedTrackId_);
        if (!trk) return;
        if (trk->macros.size() < 8) trk->macros.resize(8);
        auto& mac = trk->macros[static_cast<size_t>(res - 1)];
        mac.mappings.push_back({ slotIdx, paramIndex, 0.0f, 1.0f });
        safeThis->macrosVisible_ = true;
        safeThis->macrosBtn_.setToggleState(true, juce::dontSendNotification);
        safeThis->macroStrip_.syncFromMacros(trk->macros);
        safeThis->resized();
    });
}

void FxChainPanel::showSidechainMenu(const std::string& slotId, juce::Point<int> screenPos) {
    auto* slots = getActiveSlots();
    if (!slots) return;
    PluginSlotModel* targetSlot = nullptr;
    for (auto& s : *slots) {
        if (s.slotId == slotId) { targetSlot = &s; break; }
    }
    if (!targetSlot) return;

    juce::PopupMenu menu;
    menu.addItem(1, "No Sidechain", true, targetSlot->sidechainSourceTrackId.empty());
    menu.addSeparator();
    std::vector<std::string> trackIds;
    for (const auto& t : project_.tracks) {
        if (t.id == selectedTrackId_) continue;
        if (t.type == TrackType::Audio || t.type == TrackType::Midi || t.type == TrackType::Group) {
            trackIds.push_back(t.id);
            menu.addItem(static_cast<int>(trackIds.size() + 1), t.name, true,
                         targetSlot->sidechainSourceTrackId == t.id);
        }
    }

    juce::Component::SafePointer<FxChainPanel> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ screenPos.x, screenPos.y, 1, 1 }),
        [safeThis, slotId, trackIds](int res) {
            if (!safeThis || res == 0) return;
            auto* sls = safeThis->getActiveSlots();
            if (!sls) return;
            for (auto& s : *sls) {
                if (s.slotId == slotId) {
                    if (res == 1) s.sidechainSourceTrackId.clear();
                    else if (res >= 2 && res - 2 < static_cast<int>(trackIds.size())) {
                        s.sidechainSourceTrackId = trackIds[static_cast<size_t>(res - 2)];
                    }
                    break;
                }
            }
            safeThis->rebuildChain();
            if (safeThis->onChainMutated) safeThis->onChainMutated();
        });
}

void FxChainPanel::saveCurrentChainAsRackPrompt() {
    auto* trk = project_.findTrackById(selectedTrackId_);
    if (!trk) return;

    auto* aw = new juce::AlertWindow("Save FX Rack", "Enter rack preset name:", juce::MessageBoxIconType::NoIcon);
    aw->addTextEditor("name", trk->name + " Rack");
    aw->addTextEditor("category", "User");
    aw->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    aw->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    juce::Component::SafePointer<FxChainPanel> safeThis(this);
    const std::string tid = selectedTrackId_;
    aw->enterModalState(true, juce::ModalCallbackFunction::create([safeThis, tid, aw](int res) {
        if (res == 1 && safeThis) {
            auto* t = safeThis->project_.findTrackById(tid);
            const auto name = aw->getTextEditorContents("name").trim().toStdString();
            const auto cat = aw->getTextEditorContents("category").trim().toStdString();
            if (t && !name.empty()) {
                FxRackPreset preset;
                preset.name = name;
                preset.category = cat.empty() ? "User" : cat;
                preset.utility = t->utility;
                preset.macros = t->macros;
                for (auto s : t->pluginSlots) {
                    if (auto inst = safeThis->audioEngine_.getPluginHost().getSlotInstance(s.slotId)) {
                        s.stateBase64 = PluginHostManager::savePluginStateBase64(*inst);
                    }
                    preset.slots.push_back(std::move(s));
                }
                for (auto grp : t->deviceGroups) {
                    for (auto& c : grp.childDevices) {
                        if (auto inst = safeThis->audioEngine_.getPluginHost().getSlotInstance(c.slotId)) {
                            c.stateBase64 = PluginHostManager::savePluginStateBase64(*inst);
                        }
                    }
                    preset.deviceGroups.push_back(std::move(grp));
                }
                const auto filePath = FxRackLibrary::getRacksDirectory() / (name + ".angeldawrack.json");
                FxRackLibrary::saveRack(preset, filePath);
                if (safeThis->onRackLibraryChanged) safeThis->onRackLibraryChanged();
            }
        }
        delete aw;
    }), true);
}

void FxChainPanel::saveGroupAsRackPrompt(const std::string& groupId) {
    auto* trk = project_.findTrackById(selectedTrackId_);
    if (!trk) return;

    DeviceGroupModel targetGrp;
    bool found = false;
    for (const auto& g : trk->deviceGroups) {
        if (g.id == groupId) {
            targetGrp = g;
            found = true;
            break;
        }
    }
    if (!found) return;

    auto* aw = new juce::AlertWindow("Save Group as FX Rack", "Enter rack preset name:", juce::MessageBoxIconType::NoIcon);
    aw->addTextEditor("name", targetGrp.name.empty() ? "FX Group Rack" : targetGrp.name);
    aw->addTextEditor("category", "User");
    aw->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    aw->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    juce::Component::SafePointer<FxChainPanel> safeThis(this);
    const std::string tid = selectedTrackId_;
    aw->enterModalState(true, juce::ModalCallbackFunction::create([safeThis, tid, groupId, aw](int res) {
        if (res == 1 && safeThis) {
            auto* t = safeThis->project_.findTrackById(tid);
            const auto name = aw->getTextEditorContents("name").trim().toStdString();
            const auto cat = aw->getTextEditorContents("category").trim().toStdString();
            if (t && !name.empty()) {
                for (auto grp : t->deviceGroups) {
                    if (grp.id == groupId) {
                        for (auto& c : grp.childDevices) {
                            if (auto inst = safeThis->audioEngine_.getPluginHost().getSlotInstance(c.slotId)) {
                                c.stateBase64 = PluginHostManager::savePluginStateBase64(*inst);
                            }
                        }
                        FxRackPreset preset;
                        preset.name = name;
                        preset.category = cat.empty() ? "User" : cat;
                        preset.deviceGroups.push_back(std::move(grp));
                        std::string safeFile = name;
                        for (char& ch : safeFile) {
                            if (!(std::isalnum(static_cast<unsigned char>(ch)) || ch == '_' || ch == '-')) ch = '_';
                        }
                        const auto filePath = FxRackLibrary::getRacksDirectory() / (safeFile + ".angeldawrack.json");
                        FxRackLibrary::saveRack(preset, filePath);
                        if (safeThis->onRackLibraryChanged) safeThis->onRackLibraryChanged();
                        break;
                    }
                }
            }
        }
        delete aw;
    }), true);
}

void FxChainPanel::loadFxRackOnTrack(const FxRackPreset& rack, const std::string& targetTrackId, bool append) {
    auto* trk = project_.findTrackById(targetTrackId);
    if (!trk) return;

    if (onBeforeEdit) onBeforeEdit("Load FX Rack");
    if (!append) {
        // Preserve any existing instrument slot(s) at the start of the chain when replacing FX
        std::vector<PluginSlotModel> keptInstruments;
        for (const auto& old : trk->pluginSlots) {
            if (old.isInstrument) {
                keptInstruments.push_back(old);
            } else {
                audioEngine_.getPluginHost().removeSlotInstance(old.slotId);
            }
        }
        for (const auto& oldGrp : trk->deviceGroups) {
            for (const auto& child : oldGrp.childDevices) {
                audioEngine_.getPluginHost().removeSlotInstance(child.slotId);
            }
        }
        trk->pluginSlots = std::move(keptInstruments);
        trk->deviceGroups.clear();
        if (!rack.slots.empty() || rack.deviceGroups.empty()) {
            trk->utility = rack.utility;
            trk->macros = rack.macros;
        }
    }

    // Wrap flat rack.slots into a chainable DeviceGroupModel container so multiple racks can be chained sequentially
    if (!rack.slots.empty()) {
        DeviceGroupModel container;
        container.id = ProjectModel::generateId("grp");
        container.name = rack.name.empty() ? "FX Rack" : rack.name;
        container.isInstrumentRack = rack.hasInstrument();
        container.insertIndex = -1;
        container.macrosVisible = true;
        container.visibleMacroCount = std::clamp(static_cast<int>(rack.macros.size()), 4, 8);
        container.childDevices.reserve(rack.slots.size());
        for (const auto& s : rack.slots) {
            container.childDevices.push_back(instantiateClonedSlot(s));
        }
        for (size_t mi = 0; mi < rack.macros.size(); ++mi) {
            const auto& sm = rack.macros[mi];
            MacroKnobModel mk;
            mk.id = "macro_" + std::to_string(mi + 1);
            mk.name = sm.name;
            mk.normalizedValue = std::clamp(sm.value, 0.0f, 1.0f);
            for (const auto& mp : sm.mappings) {
                if (mp.slotIndex >= 0 && static_cast<size_t>(mp.slotIndex) < container.childDevices.size()) {
                    MacroMapping mm;
                    mm.targetDeviceId = container.childDevices[static_cast<size_t>(mp.slotIndex)].slotId;
                    mm.paramIndex = mp.paramIndex;
                    mm.minNormalized = mp.minVal;
                    mm.maxNormalized = mp.maxVal;
                    mk.mappings.push_back(std::move(mm));
                }
            }
            container.macros.push_back(std::move(mk));
        }
        container.ensureDefaultMacros();
        trk->deviceGroups.push_back(std::move(container));
    }

    for (const auto& srcGrp : rack.deviceGroups) {
        DeviceGroupModel grp = srcGrp;
        grp.id = ProjectModel::generateId("grp");
        if (append) {
            grp.insertIndex = -1;
        }
        std::unordered_map<std::string, std::string> idRemap;
        std::vector<PluginSlotModel> clonedChildren;
        clonedChildren.reserve(srcGrp.childDevices.size());
        for (const auto& child : srcGrp.childDevices) {
            auto cloned = instantiateClonedSlot(child);
            idRemap[child.slotId] = cloned.slotId;
            clonedChildren.push_back(std::move(cloned));
        }
        grp.childDevices = std::move(clonedChildren);
        for (auto& mac : grp.macros) {
            for (auto& mp : mac.mappings) {
                if (auto it = idRemap.find(mp.targetDeviceId); it != idRemap.end()) {
                    mp.targetDeviceId = it->second;
                }
            }
        }
        grp.ensureDefaultMacros();
        trk->deviceGroups.push_back(std::move(grp));
    }

    if (onAfterEdit) onAfterEdit("Load FX Rack");
    if (targetTrackId == selectedTrackId_) rebuildChain();
    if (onChainMutated) onChainMutated();
}

void FxChainPanel::loadFxRackByName(const std::string& rackName, const std::string& targetTrackId, bool append) {
    const auto all = FxRackLibrary::loadAllRacks();
    for (const auto& r : all) {
        if (r.name == rackName) {
            loadFxRackOnTrack(r, targetTrackId, append);
            return;
        }
    }
}

PluginSlotModel FxChainPanel::instantiateClonedSlot(const PluginSlotModel& src) {
    PluginSlotModel clone = src;
    clone.slotId = ProjectModel::generateId("plg");

    if (const auto* info = audioEngine_.getPluginHost().findPluginById(clone.pluginId)) {
        auto newInst = audioEngine_.getPluginHost().createPluginInstance(
            clone.slotId, *info, audioEngine_.getSampleRate(), audioEngine_.getBlockSize());
        if (newInst && !clone.stateBase64.empty()) {
            PluginHostManager::restorePluginStateBase64(*newInst, clone.stateBase64);
        }
    }
    return clone;
}

void FxChainPanel::copyDevice(const std::string& slotId) {
    auto* slots = getActiveSlots();
    if (!slots) return;
    for (auto& s : *slots) {
        if (s.slotId == slotId) {
            if (auto inst = audioEngine_.getPluginHost().getSlotInstance(slotId)) {
                s.stateBase64 = PluginHostManager::savePluginStateBase64(*inst);
            }
            copiedDevice_ = s;
            break;
        }
    }
}

void FxChainPanel::duplicateDevice(const std::string& slotId) {
    copyDevice(slotId);
    pasteDeviceToTrack(selectedTrackId_);
}

void FxChainPanel::pasteDeviceToTrack(const std::string& trackId) {
    if (!copiedDevice_) return;
    if (trackId == selectedTrackId_) {
        if (auto* slots = getActiveSlots()) {
            if (onBeforeEdit) onBeforeEdit("Paste Plugin");
            slots->push_back(instantiateClonedSlot(*copiedDevice_));
            if (onAfterEdit) onAfterEdit("Paste Plugin");
            rebuildChain();
            if (onChainMutated) onChainMutated();
            return;
        }
    }
    auto* trk = project_.findTrackById(trackId);
    if (!trk) return;
    if (onBeforeEdit) onBeforeEdit("Paste Plugin");
    trk->pluginSlots.push_back(instantiateClonedSlot(*copiedDevice_));
    if (onAfterEdit) onAfterEdit("Paste Plugin");
    if (trackId == selectedTrackId_) rebuildChain();
    if (onChainMutated) onChainMutated();
}

void FxChainPanel::copyTrackFxChain(const std::string& trackId) {
    auto* trk = project_.findTrackById(trackId);
    if (!trk) return;
    copiedChain_.slots.clear();
    for (auto& s : trk->pluginSlots) {
        if (auto inst = audioEngine_.getPluginHost().getSlotInstance(s.slotId)) {
            s.stateBase64 = PluginHostManager::savePluginStateBase64(*inst);
        }
        copiedChain_.slots.push_back(s);
    }
    copiedChain_.utility = trk->utility;
    copiedChain_.valid = true;
}

void FxChainPanel::pasteTrackFxChain(const std::string& targetTrackId) {
    if (!copiedChain_.valid) return;
    auto* trk = project_.findTrackById(targetTrackId);
    if (!trk) return;

    if (onBeforeEdit) onBeforeEdit("Paste FX Chain");
    for (const auto& s : copiedChain_.slots) {
        trk->pluginSlots.push_back(instantiateClonedSlot(s));
    }
    trk->utility = copiedChain_.utility;
    if (onAfterEdit) onAfterEdit("Paste FX Chain");
    if (targetTrackId == selectedTrackId_) rebuildChain();
    if (onChainMutated) onChainMutated();
}

void FxChainPanel::transferPluginSlotToTrack(const std::string& sourceSlotId, const std::string& targetTrackId, bool copy) {
    auto* destTrk = project_.findTrackById(targetTrackId);
    if (!destTrk) return;

    TrackModel* srcTrk = nullptr;
    PluginSlotModel foundSlot;
    auto findIn = [&](TrackModel& t) -> bool {
        for (auto& s : t.pluginSlots) {
            if (s.slotId == sourceSlotId) {
                if (auto inst = audioEngine_.getPluginHost().getSlotInstance(sourceSlotId)) {
                    s.stateBase64 = PluginHostManager::savePluginStateBase64(*inst);
                }
                srcTrk = &t;
                foundSlot = s;
                return true;
            }
        }
        return false;
    };

    bool found = false;
    for (auto& t : project_.tracks) if (findIn(t)) { found = true; break; }
    if (!found) for (auto& r : project_.returns) if (findIn(r)) { found = true; break; }
    if (!found) found = findIn(project_.master);
    if (!found || !srcTrk) return;

    if (onBeforeEdit) onBeforeEdit(copy ? "Copy Plugin to Track" : "Move Plugin to Track");
    if (copy) {
        destTrk->pluginSlots.push_back(instantiateClonedSlot(foundSlot));
    } else if (srcTrk->id != destTrk->id) {
        srcTrk->pluginSlots.erase(
            std::remove_if(srcTrk->pluginSlots.begin(), srcTrk->pluginSlots.end(),
                           [&](const PluginSlotModel& s) { return s.slotId == sourceSlotId; }),
            srcTrk->pluginSlots.end());
        destTrk->pluginSlots.push_back(std::move(foundSlot));
    }
    if (onAfterEdit) onAfterEdit(copy ? "Copy Plugin to Track" : "Move Plugin to Track");

    rebuildChain();
    if (onChainMutated) onChainMutated();
}

void FxChainPanel::handleSlotSelectionClick(const std::string& slotId, const juce::ModifierKeys& mods) {
    grabKeyboardFocus();
    auto* slots = getActiveSlots();
    if (!slots) return;

    if (mods.isShiftDown() && !lastSelectedSlotId_.empty()) {
        int a = -1, b = -1;
        for (int i = 0; i < static_cast<int>(slots->size()); ++i) {
            if ((*slots)[static_cast<size_t>(i)].slotId == lastSelectedSlotId_) a = i;
            if ((*slots)[static_cast<size_t>(i)].slotId == slotId) b = i;
        }
        if (a >= 0 && b >= 0) {
            const int lo = std::min(a, b);
            const int hi = std::max(a, b);
            if (!mods.isCommandDown()) selectedSlotIds_.clear();
            for (int i = lo; i <= hi; ++i) {
                const auto& sid = (*slots)[static_cast<size_t>(i)].slotId;
                if (std::find(selectedSlotIds_.begin(), selectedSlotIds_.end(), sid) == selectedSlotIds_.end()) {
                    selectedSlotIds_.push_back(sid);
                }
            }
        }
    } else if (mods.isCommandDown()) {
        auto it = std::find(selectedSlotIds_.begin(), selectedSlotIds_.end(), slotId);
        if (it != selectedSlotIds_.end()) selectedSlotIds_.erase(it);
        else selectedSlotIds_.push_back(slotId);
        lastSelectedSlotId_ = slotId;
    } else {
        selectedSlotIds_ = { slotId };
        lastSelectedSlotId_ = slotId;
    }
    updateSlotSelectionVisuals();
}

void FxChainPanel::updateSlotSelectionVisuals() {
    for (auto& sl : pluginSlots_) {
        if (!sl) continue;
        const bool sel = std::find(selectedSlotIds_.begin(), selectedSlotIds_.end(), sl->getSlotId()) != selectedSlotIds_.end();
        sl->setSelected(sel);
    }
}

void FxChainPanel::groupSelectedDevices() {
    if (targetMode_ != FxChainTarget::Track) return;
    auto* t = project_.findTrackById(selectedTrackId_);
    if (!t || selectedSlotIds_.empty()) return;

    std::vector<PluginSlotModel> groupedSlots;
    std::vector<PluginSlotModel> remainingSlots;
    int firstIdx = -1;

    for (int i = 0; i < static_cast<int>(t->pluginSlots.size()); ++i) {
        const auto& s = t->pluginSlots[static_cast<size_t>(i)];
        const bool isSel = std::find(selectedSlotIds_.begin(), selectedSlotIds_.end(), s.slotId) != selectedSlotIds_.end();
        if (isSel && !s.isInstrument) {
            if (firstIdx < 0) firstIdx = static_cast<int>(remainingSlots.size());
            groupedSlots.push_back(s);
        } else {
            remainingSlots.push_back(s);
        }
    }

    if (groupedSlots.empty()) return;

    if (onBeforeEdit) onBeforeEdit("Group Devices");
    t->pluginSlots = std::move(remainingSlots);

    DeviceGroupModel grp;
    grp.id = ProjectModel::generateId("grp");
    grp.name = t->deviceGroups.empty() ? "FX Group" : ("FX Group " + std::to_string(t->deviceGroups.size() + 1));
    grp.insertIndex = firstIdx;
    grp.visibleMacroCount = 8;
    grp.childDevices = std::move(groupedSlots);
    grp.ensureDefaultMacros();
    t->deviceGroups.push_back(std::move(grp));

    selectedSlotIds_.clear();
    lastSelectedSlotId_.clear();
    if (onAfterEdit) onAfterEdit("Group Devices");
    rebuildChain();
    if (onChainMutated) onChainMutated();
}

void FxChainPanel::ungroupDeviceGroup(const std::string& groupId) {
    auto* t = project_.findTrackById(selectedTrackId_);
    if (!t) return;

    auto it = std::find_if(t->deviceGroups.begin(), t->deviceGroups.end(),
                           [&](const DeviceGroupModel& g) { return g.id == groupId; });
    if (it == t->deviceGroups.end()) return;

    if (onBeforeEdit) onBeforeEdit("Ungroup Devices");
    const int insertPos = (it->insertIndex >= 0)
        ? std::clamp(it->insertIndex, 0, static_cast<int>(t->pluginSlots.size()))
        : static_cast<int>(t->pluginSlots.size());

    t->pluginSlots.insert(
        t->pluginSlots.begin() + insertPos,
        std::make_move_iterator(it->childDevices.begin()),
        std::make_move_iterator(it->childDevices.end()));
    t->deviceGroups.erase(it);

    if (onAfterEdit) onAfterEdit("Ungroup Devices");
    rebuildChain();
    if (onChainMutated) onChainMutated();
}

std::unique_ptr<InlinePluginSlot> FxChainPanel::createUiSlot(const PluginSlotModel& slot) {
    juce::Component::SafePointer<FxChainPanel> safeThis(this);
    auto inst = audioEngine_.getPluginHost().getSlotInstance(slot.slotId);
    auto uiSlot = std::make_unique<InlinePluginSlot>(slot, std::move(inst));
    uiSlot->onSelectionClicked = [safeThis](const std::string& slotId, const juce::ModifierKeys& mods) {
        if (safeThis) safeThis->handleSlotSelectionClick(slotId, mods);
    };
    if (targetMode_ == FxChainTarget::Track && !slot.isInstrument) {
        uiSlot->onGroupSelectedRequested = [safeThis](const std::string& slotId) {
            if (!safeThis) return;
            if (std::find(safeThis->selectedSlotIds_.begin(), safeThis->selectedSlotIds_.end(), slotId)
                == safeThis->selectedSlotIds_.end()) {
                safeThis->selectedSlotIds_ = { slotId };
                safeThis->lastSelectedSlotId_ = slotId;
            }
            safeThis->groupSelectedDevices();
        };
    }
    uiSlot->onBypassChanged = [safeThis](const std::string& slotId, bool bypassed) {
        if (!safeThis) return;
        if (auto* sls = safeThis->getActiveSlots()) {
            if (safeThis->onBeforeEdit) safeThis->onBeforeEdit("Toggle Plugin Bypass");
            for (auto& s : *sls) {
                if (s.slotId == slotId) s.bypassed = bypassed;
            }
            if (safeThis->onAfterEdit) safeThis->onAfterEdit("Toggle Plugin Bypass");
            safeThis->audioEngine_.syncAtomicParameters(safeThis->project_);
        }
    };
    uiSlot->onSlotModelChanged = [safeThis](const PluginSlotModel& updated) {
        if (!safeThis) return;
        if (auto* sls = safeThis->getActiveSlots()) {
            for (auto& s : *sls) {
                if (s.slotId == updated.slotId) {
                    s.collapsed = updated.collapsed;
                    s.pinnedParamIndices = updated.pinnedParamIndices;
                    s.touchedParamIndices = updated.touchedParamIndices;
                    break;
                }
            }
        }
    };
    uiSlot->onCollapseToggled = [safeThis](const std::string& slotId, bool collapsed) {
        if (!safeThis) return;
        if (auto* sls = safeThis->getActiveSlots()) {
            if (safeThis->onBeforeEdit) safeThis->onBeforeEdit(collapsed ? "Fold Device" : "Unfold Device");
            for (auto& s : *sls) {
                if (s.slotId == slotId) { s.collapsed = collapsed; break; }
            }
            if (safeThis->onAfterEdit) safeThis->onAfterEdit(collapsed ? "Fold Device" : "Unfold Device");
        }
    };
    uiSlot->onFoldAllRequested = [safeThis]() { if (safeThis) safeThis->foldAllDevices(); };
    uiSlot->onUnfoldAllRequested = [safeThis]() { if (safeThis) safeThis->unfoldAllDevices(); };
    uiSlot->onLayoutChanged = [safeThis]() {
        if (safeThis) safeThis->resized();
    };
    uiSlot->setNativeUiOpen(isNativePluginWindowOpen(slot.slotId));
    uiSlot->onOpenNativeUiRequested = [safeThis](const std::string& slotId) {
        if (safeThis) safeThis->toggleNativePluginWindow(slotId);
    };
    uiSlot->onSampleDroppedOnPlugin = [safeThis](const std::string& slotId, const juce::File& file) {
        if (safeThis) safeThis->handleSampleDroppedOnPlugin(slotId, file);
    };
    uiSlot->onCopyDeviceClicked = [safeThis](const std::string& slotId) {
        if (safeThis) safeThis->copyDevice(slotId);
    };
    uiSlot->onDuplicateDeviceClicked = [safeThis](const std::string& slotId) {
        juce::MessageManager::callAsync([safeThis, slotId]() {
            if (safeThis) safeThis->duplicateDevice(slotId);
        });
    };
    uiSlot->onSidechainMenuRequested = [safeThis](const std::string& slotId, juce::Point<int> pos) {
        if (safeThis) safeThis->showSidechainMenu(slotId, pos);
    };
    uiSlot->onMapParamToMacroRequested = [safeThis](const std::string& slotId, int pIdx) {
        if (safeThis) safeThis->showMapToMacroMenu(slotId, pIdx);
    };
    uiSlot->onAutomateParamRequested = [safeThis](const std::string& slotId, int pIdx, const std::string& pName) {
        if (safeThis && safeThis->onAutomatePluginParam) {
            safeThis->onAutomatePluginParam(safeThis->selectedTrackId_, slotId, pIdx, pName);
        }
    };
    uiSlot->onRemoveClicked = [safeThis](const std::string& slotId) {
        juce::MessageManager::callAsync([safeThis, slotId]() {
            if (!safeThis) return;
            if (auto* sls = safeThis->getActiveSlots()) {
                if (safeThis->onBeforeEdit) safeThis->onBeforeEdit("Remove Plugin");
                sls->erase(
                    std::remove_if(sls->begin(), sls->end(),
                                   [&](const PluginSlotModel& s) { return s.slotId == slotId; }),
                    sls->end());
                safeThis->poppedPluginWindows_.erase(slotId);
                safeThis->audioEngine_.getPluginHost().removeSlotInstance(slotId);
                if (safeThis->onAfterEdit) safeThis->onAfterEdit("Remove Plugin");
                safeThis->rebuildChain();
                if (safeThis->onChainMutated) safeThis->onChainMutated();
            }
        });
    };
    uiSlot->onReloadRequested = [safeThis](const std::string& slotId) {
        juce::MessageManager::callAsync([safeThis, slotId]() {
            if (!safeThis) return;
            if (auto* sls = safeThis->getActiveSlots()) {
                for (auto& s : *sls) {
                    if (s.slotId == slotId) {
                        s.crashed = false;
                        if (const auto* info = safeThis->audioEngine_.getPluginHost().findPluginById(s.pluginId)) {
                            auto inst = safeThis->audioEngine_.getPluginHost().createPluginInstance(
                                s.slotId, *info,
                                safeThis->audioEngine_.getSampleRate(),
                                safeThis->audioEngine_.getBlockSize());
                            if (inst && !s.stateBase64.empty()) {
                                PluginHostManager::restorePluginStateBase64(*inst, s.stateBase64);
                            }
                        }
                        break;
                    }
                }
                safeThis->rebuildChain();
                safeThis->audioEngine_.syncAtomicParameters(safeThis->project_);
            }
        });
    };
    return uiSlot;
}

void FxChainPanel::rebuildChain() {
    drumRackView_.reset();
    drumPadSourceCard_.reset();
    fallbackSynthView_.reset();
    pluginSlots_.clear();
    groupSlots_.clear();
    chainOrder_.clear();
    auto* t = project_.findTrackById(selectedTrackId_);
    auto* slots = getActiveSlots();
    if (!t || !slots) return;

    if (auto* u = getActiveUtility()) {
        utilityView_.setVisible(true);
        utilityView_.setParameters(*u);
    } else {
        utilityView_.setVisible(false);
    }

    if (targetMode_ == FxChainTarget::DrumRackRow && drumRowIndex_ >= 0 && drumRowIndex_ < static_cast<int>(t->drumRack.slots.size())) {
        breadcrumbLabel_.setText(t->name + " > " + t->drumRack.slots[static_cast<size_t>(drumRowIndex_)].name + " FX", juce::dontSendNotification);
        breadcrumbLabel_.setVisible(true);
        backToRackBtn_.setVisible(true);
    } else {
        breadcrumbLabel_.setVisible(false);
        backToRackBtn_.setVisible(false);
    }

    macroStrip_.syncFromMacros(t->macros);

    juce::Component::SafePointer<FxChainPanel> safeThis(this);

    // First element in MIDI track FX chain: Drum Rack (with pad grid + visible per-pad source card), hosted Instrument, or Stock Synth
    if (t->type == TrackType::Midi) {
        if (t->drumRack.enabled) {
            drumRackView_ = std::make_unique<DrumRackDeviceView>(t->id, t->drumRack);
            drumRackView_->onOpenSequencerRequested = [safeThis]() {
                if (safeThis && safeThis->onOpenDrumSequencerRequested) {
                    safeThis->onOpenDrumSequencerRequested(safeThis->selectedTrackId_);
                }
            };
            drumRackView_->onLoadKitRequested = [safeThis](int kitIndex) {
                if (!safeThis) return;
                if (auto* trk = safeThis->project_.findTrackById(safeThis->selectedTrackId_)) {
                    if (safeThis->onBeforeEdit) safeThis->onBeforeEdit("Load Drum Rack Kit");
                    auto newKit = DrumRackModel::createFromKitPreset(kitIndex);
                    newKit.collapsed = trk->drumRack.collapsed;
                    newKit.autoMapControllerPads = trk->drumRack.autoMapControllerPads;
                    newKit.rackFxSlots = std::move(trk->drumRack.rackFxSlots);
                    newKit.rackUtility = trk->drumRack.rackUtility;
                    trk->drumRack = std::move(newKit);
                    safeThis->drumRowIndex_ = trk->drumRack.slots.empty() ? -1 : 0;
                    if (safeThis->onAfterEdit) safeThis->onAfterEdit("Load Drum Rack Kit");
                    safeThis->audioEngine_.syncAtomicParameters(safeThis->project_);
                    safeThis->rebuildChain();
                    if (safeThis->onDrumRackMutated) safeThis->onDrumRackMutated(safeThis->selectedTrackId_);
                    if (safeThis->onChainMutated) safeThis->onChainMutated();
                }
            };
            drumRackView_->onRemoveDrumRackRequested = [safeThis]() {
                if (!safeThis) return;
                if (auto* trk = safeThis->project_.findTrackById(safeThis->selectedTrackId_)) {
                    if (safeThis->onBeforeEdit) safeThis->onBeforeEdit("Remove Drum Rack");
                    trk->drumRack.enabled = false;
                    safeThis->targetMode_ = FxChainTarget::Track;
                    if (safeThis->onAfterEdit) safeThis->onAfterEdit("Remove Drum Rack");
                    safeThis->rebuildChain();
                    if (safeThis->onDrumRackMutated) safeThis->onDrumRackMutated(safeThis->selectedTrackId_);
                    if (safeThis->onChainMutated) safeThis->onChainMutated();
                }
            };
            drumRackView_->onPadTriggered = [safeThis](int midiNote) {
                if (!safeThis) return;
                safeThis->audioEngine_.triggerPreviewNote(midiNote, 0.9f);
            };
            drumRackView_->onSelectRowFxRequested = [safeThis](int rowIdx) {
                if (!safeThis) return;
                safeThis->setSelectedDrumRow(safeThis->selectedTrackId_, rowIdx);
            };
            drumRackView_->onSampleDroppedOnPad = [safeThis](int midiNote, const juce::File& file) {
                if (!safeThis) return;
                if (auto* trk = safeThis->project_.findTrackById(safeThis->selectedTrackId_)) {
                    if (safeThis->onBeforeEdit) safeThis->onBeforeEdit("Assign Drum Pad Sample");
                    int idx = trk->drumRack.findSlotIndexForNote(midiNote);
                    if (idx < 0) {
                        DrumSlotModel ns;
                        ns.slotId = ProjectModel::generateId("dslot");
                        ns.name = file.getFileNameWithoutExtension().toStdString();
                        ns.midiNote = midiNote;
                        ns.sourceType = PadSourceType::Sample;
                        ns.sampleFilePath = file.getFullPathName().toStdString();
                        trk->drumRack.slots.push_back(std::move(ns));
                    } else {
                        auto& sl = trk->drumRack.slots[static_cast<size_t>(idx)];
                        sl.sourceType = PadSourceType::Sample;
                        sl.sampleFilePath = file.getFullPathName().toStdString();
                        sl.name = file.getFileNameWithoutExtension().toStdString();
                    }
                    if (safeThis->onAfterEdit) safeThis->onAfterEdit("Assign Drum Pad Sample");
                    safeThis->rebuildChain();
                    if (safeThis->onDrumRackMutated) safeThis->onDrumRackMutated(safeThis->selectedTrackId_);
                    if (safeThis->onChainMutated) safeThis->onChainMutated();
                }
            };
            drumRackView_->onAutoMapToggled = [safeThis](bool autoMap) {
                if (!safeThis) return;
                if (auto* trk = safeThis->project_.findTrackById(safeThis->selectedTrackId_)) {
                    trk->drumRack.autoMapControllerPads = autoMap;
                    if (safeThis->onChainMutated) safeThis->onChainMutated();
                }
            };
            drumRackView_->onCollapseToggled = [safeThis](bool collapsed) {
                if (!safeThis) return;
                if (auto* trk = safeThis->project_.findTrackById(safeThis->selectedTrackId_)) {
                    if (safeThis->onBeforeEdit) safeThis->onBeforeEdit(collapsed ? "Fold Drum Rack" : "Unfold Drum Rack");
                    trk->drumRack.collapsed = collapsed;
                    if (safeThis->onAfterEdit) safeThis->onAfterEdit(collapsed ? "Fold Drum Rack" : "Unfold Drum Rack");
                }
            };
            drumRackView_->onFoldAllRequested = [safeThis]() { if (safeThis) safeThis->foldAllDevices(); };
            drumRackView_->onUnfoldAllRequested = [safeThis]() { if (safeThis) safeThis->unfoldAllDevices(); };
            drumRackView_->onLayoutChanged = [safeThis]() {
                if (safeThis) safeThis->resized();
            };
            chainContainer_.addAndMakeVisible(*drumRackView_);

            if (!t->drumRack.slots.empty()) {
                const int activePadIdx = (drumRowIndex_ >= 0 && drumRowIndex_ < static_cast<int>(t->drumRack.slots.size()))
                    ? drumRowIndex_
                    : 0;
                drumPadSourceCard_ = std::make_unique<DrumPadSourceCard>();
                drumPadSourceCard_->syncFromPad(t->id, activePadIdx, t->drumRack.slots[static_cast<size_t>(activePadIdx)]);
                drumPadSourceCard_->onPadEdited = [safeThis, activePadIdx](const DrumSlotModel& updated) {
                    if (!safeThis) return;
                    if (auto* trk = safeThis->project_.findTrackById(safeThis->selectedTrackId_)) {
                        if (activePadIdx >= 0 && activePadIdx < static_cast<int>(trk->drumRack.slots.size())) {
                            trk->drumRack.slots[static_cast<size_t>(activePadIdx)] = updated;
                            safeThis->audioEngine_.syncAtomicParameters(safeThis->project_);
                            if (safeThis->drumRackView_) {
                                safeThis->drumRackView_->syncModel(trk->id, trk->drumRack);
                            }
                            if (safeThis->onChainMutated) safeThis->onChainMutated();
                        }
                    }
                };
                drumPadSourceCard_->onAuditionRequested = [safeThis](int midiNote) {
                    if (safeThis) safeThis->audioEngine_.triggerPreviewNote(midiNote, 0.9f);
                };
                drumPadSourceCard_->onSampleFileDropped = [safeThis, activePadIdx](const juce::File& file) {
                    if (!safeThis) return;
                    if (auto* trk = safeThis->project_.findTrackById(safeThis->selectedTrackId_)) {
                        if (activePadIdx >= 0 && activePadIdx < static_cast<int>(trk->drumRack.slots.size())) {
                            if (safeThis->onBeforeEdit) safeThis->onBeforeEdit("Assign Drum Pad Sample");
                            auto& sl = trk->drumRack.slots[static_cast<size_t>(activePadIdx)];
                            sl.sourceType = PadSourceType::Sample;
                            sl.sampleFilePath = file.getFullPathName().toStdString();
                            sl.name = file.getFileNameWithoutExtension().toStdString();
                            if (safeThis->onAfterEdit) safeThis->onAfterEdit("Assign Drum Pad Sample");
                            safeThis->rebuildChain();
                            if (safeThis->onDrumRackMutated) safeThis->onDrumRackMutated(safeThis->selectedTrackId_);
                            if (safeThis->onChainMutated) safeThis->onChainMutated();
                        }
                    }
                };
                drumPadSourceCard_->onLayoutChanged = [safeThis]() {
                    if (safeThis) safeThis->resized();
                };
                chainContainer_.addAndMakeVisible(*drumPadSourceCard_);
            }
        } else {
            bool hasHostedInst = false;
            for (const auto& s : t->pluginSlots) {
                if (s.isInstrument) { hasHostedInst = true; break; }
            }
            if (!hasHostedInst) {
                fallbackSynthView_ = std::make_unique<FallbackSynthDeviceView>(t->id, t->name, t->instrumentCollapsed);
                fallbackSynthView_->onLoadDrumRackRequested = [safeThis]() {
                    if (safeThis) safeThis->replaceTrackInstrumentWithDrumRack(safeThis->selectedTrackId_);
                };
                fallbackSynthView_->onCollapseToggled = [safeThis](bool collapsed) {
                    if (!safeThis) return;
                    if (auto* trk = safeThis->project_.findTrackById(safeThis->selectedTrackId_)) {
                        if (safeThis->onBeforeEdit) safeThis->onBeforeEdit(collapsed ? "Fold Instrument" : "Unfold Instrument");
                        trk->instrumentCollapsed = collapsed;
                        if (safeThis->onAfterEdit) safeThis->onAfterEdit(collapsed ? "Fold Instrument" : "Unfold Instrument");
                    }
                };
                fallbackSynthView_->onFoldAllRequested = [safeThis]() { if (safeThis) safeThis->foldAllDevices(); };
                fallbackSynthView_->onUnfoldAllRequested = [safeThis]() { if (safeThis) safeThis->unfoldAllDevices(); };
                fallbackSynthView_->onSampleDropped = [safeThis](const juce::File& file) {
                    if (!safeThis) return;
                    const std::string tid = safeThis->selectedTrackId_;
                    safeThis->replaceTrackInstrumentWithDrumRack(tid);
                    if (auto* trk = safeThis->project_.findTrackById(tid); trk && !trk->drumRack.slots.empty()) {
                        trk->drumRack.slots[0].sampleFilePath = file.getFullPathName().toStdString();
                        trk->drumRack.slots[0].name = file.getFileNameWithoutExtension().toStdString();
                        safeThis->rebuildChain();
                        if (safeThis->onDrumRackMutated) safeThis->onDrumRackMutated(tid);
                        if (safeThis->onChainMutated) safeThis->onChainMutated();
                    }
                };
                fallbackSynthView_->onLayoutChanged = [safeThis]() {
                    if (safeThis) safeThis->resized();
                };
                chainContainer_.addAndMakeVisible(*fallbackSynthView_);
            }
        }
    }

    auto addGroupUi = [&](const DeviceGroupModel& grp) {
        auto gUi = std::make_unique<FxGroupSlot>(grp, audioEngine_);
        gUi->onGroupModelChanged = [safeThis](const DeviceGroupModel& updated) {
            if (!safeThis) return;
            if (auto* trk = safeThis->project_.findTrackById(safeThis->selectedTrackId_)) {
                for (auto& g : trk->deviceGroups) {
                    if (g.id == updated.id) {
                        g = updated;
                        break;
                    }
                }
            }
        };
        gUi->onBypassChanged = [safeThis](const std::string& groupId, bool bypassed) {
            if (!safeThis) return;
            if (auto* trk = safeThis->project_.findTrackById(safeThis->selectedTrackId_)) {
                if (safeThis->onBeforeEdit) safeThis->onBeforeEdit("Toggle Group Bypass");
                for (auto& g : trk->deviceGroups) {
                    if (g.id == groupId) { g.bypassed = bypassed; break; }
                }
                if (safeThis->onAfterEdit) safeThis->onAfterEdit("Toggle Group Bypass");
                safeThis->audioEngine_.syncAtomicParameters(safeThis->project_);
                if (safeThis->onChainMutated) safeThis->onChainMutated();
            }
        };
        gUi->onUngroupRequested = [safeThis](const std::string& groupId) {
            juce::MessageManager::callAsync([safeThis, groupId]() {
                if (safeThis) safeThis->ungroupDeviceGroup(groupId);
            });
        };
        gUi->onSaveRackRequested = [safeThis](const std::string& groupId) {
            if (safeThis) safeThis->saveGroupAsRackPrompt(groupId);
        };
        gUi->onLayoutChanged = [safeThis]() {
            if (safeThis) safeThis->resized();
        };
        gUi->onChainMutated = [safeThis]() {
            if (safeThis) {
                safeThis->audioEngine_.syncAtomicParameters(safeThis->project_);
                if (safeThis->onChainMutated) safeThis->onChainMutated();
            }
        };
        gUi->onBeforeEdit = [safeThis](const std::string& action) {
            if (safeThis && safeThis->onBeforeEdit) safeThis->onBeforeEdit(action);
        };
        gUi->onAfterEdit = [safeThis](const std::string& action) {
            if (safeThis && safeThis->onAfterEdit) safeThis->onAfterEdit(action);
        };
        gUi->onOpenNativeUiRequested = [safeThis](const std::string& slotId) {
            if (safeThis) safeThis->toggleNativePluginWindow(slotId);
        };
        gUi->onSampleDroppedOnPlugin = [safeThis](const std::string& slotId, const juce::File& file) {
            if (safeThis) safeThis->handleSampleDroppedOnPlugin(slotId, file);
        };
        gUi->onAutomateParamRequested = [safeThis](const std::string& slotId, int pIdx, const std::string& pName) {
            if (safeThis && safeThis->onAutomatePluginParam) {
                safeThis->onAutomatePluginParam(safeThis->selectedTrackId_, slotId, pIdx, pName);
            }
        };
        gUi->onAutomateMacroRequested = [safeThis](const std::string& groupId, int macroIdx, const std::string& macroName) {
            if (safeThis && safeThis->onAutomateGroupMacro) {
                safeThis->onAutomateGroupMacro(safeThis->selectedTrackId_, groupId, macroIdx, macroName);
            }
        };
        gUi->onRemoveChildSlotRequested = [safeThis](const std::string& slotId) {
            juce::MessageManager::callAsync([safeThis, slotId]() {
                if (!safeThis) return;
                if (auto* trk = safeThis->project_.findTrackById(safeThis->selectedTrackId_)) {
                    if (safeThis->onBeforeEdit) safeThis->onBeforeEdit("Remove Plugin from Group");
                    for (auto& g : trk->deviceGroups) {
                        g.childDevices.erase(
                            std::remove_if(g.childDevices.begin(), g.childDevices.end(),
                                           [&](const PluginSlotModel& s) { return s.slotId == slotId; }),
                            g.childDevices.end());
                    }
                    safeThis->poppedPluginWindows_.erase(slotId);
                    safeThis->audioEngine_.getPluginHost().removeSlotInstance(slotId);
                    if (safeThis->onAfterEdit) safeThis->onAfterEdit("Remove Plugin from Group");
                    safeThis->rebuildChain();
                    if (safeThis->onChainMutated) safeThis->onChainMutated();
                }
            });
        };
        gUi->onReloadChildSlotRequested = [safeThis](const std::string& slotId) {
            juce::MessageManager::callAsync([safeThis, slotId]() {
                if (!safeThis) return;
                if (auto* trk = safeThis->project_.findTrackById(safeThis->selectedTrackId_)) {
                    for (auto& g : trk->deviceGroups) {
                        for (auto& s : g.childDevices) {
                            if (s.slotId == slotId) {
                                s.crashed = false;
                                if (const auto* info = safeThis->audioEngine_.getPluginHost().findPluginById(s.pluginId)) {
                                    auto inst = safeThis->audioEngine_.getPluginHost().createPluginInstance(
                                        s.slotId, *info,
                                        safeThis->audioEngine_.getSampleRate(),
                                        safeThis->audioEngine_.getBlockSize());
                                    if (inst && !s.stateBase64.empty()) {
                                        PluginHostManager::restorePluginStateBase64(*inst, s.stateBase64);
                                    }
                                }
                            }
                        }
                    }
                    safeThis->rebuildChain();
                    safeThis->audioEngine_.syncAtomicParameters(safeThis->project_);
                }
            });
        };
        for (const auto& c : grp.childDevices) {
            gUi->setNativeUiOpenForSlot(c.slotId, isNativePluginWindowOpen(c.slotId));
        }
        chainContainer_.addAndMakeVisible(*gUi);
        chainOrder_.push_back({ true, groupSlots_.size() });
        groupSlots_.push_back(std::move(gUi));
    };

    const int numSlots = static_cast<int>(slots->size());
    for (int i = 0; i <= numSlots; ++i) {
        if (targetMode_ == FxChainTarget::Track) {
            for (const auto& grp : t->deviceGroups) {
                if (grp.insertIndex == i) {
                    addGroupUi(grp);
                }
            }
        }
        if (i < numSlots) {
            auto uiSlot = createUiSlot((*slots)[static_cast<size_t>(i)]);
            chainContainer_.addAndMakeVisible(*uiSlot);
            chainOrder_.push_back({ false, pluginSlots_.size() });
            pluginSlots_.push_back(std::move(uiSlot));
        }
    }
    if (targetMode_ == FxChainTarget::Track) {
        for (const auto& grp : t->deviceGroups) {
            if (grp.insertIndex < 0 || grp.insertIndex > numSlots) {
                addGroupUi(grp);
            }
        }
    }

    updateSlotSelectionVisuals();
    syncPoppedWindowsForCurrentChain();
    resized();
}

void FxChainPanel::showAddPluginMenu(juce::Point<int> screenPos) {
    const auto discovered = audioEngine_.getPluginHost().getDiscoveredPlugins();
    juce::PopupMenu menu;
    if (discovered.empty()) {
        menu.addItem(1, "No plugins scanned yet (Scan in FX Browser or Settings)", false, false);
    } else {
        std::map<std::string, juce::PopupMenu> nativeCats;
        std::map<std::string, juce::PopupMenu> thirdPartyVendors;
        juce::PopupMenu instrumentRacksSub;

        for (size_t i = 0; i < discovered.size(); ++i) {
            const auto& d = discovered[i];
            const int itemId = static_cast<int>(i + 1);
            if (d.format == "Native" || d.id == "builtin:drum_rack") {
                const std::string cat = d.isInstrument
                    ? "Instruments"
                    : (d.juceDesc.category.isNotEmpty() ? d.juceDesc.category.toStdString() : "Utility");
                nativeCats[cat].addItem(itemId, d.name);
            } else {
                const std::string vendor = d.manufacturer.empty() ? "Third-Party" : d.manufacturer;
                const juce::String label = juce::String(d.name) + " (" + juce::String(d.format) + ")";
                if (d.isInstrument) {
                    nativeCats["Instruments"].addItem(itemId, label);
                } else {
                    thirdPartyVendors[vendor].addItem(itemId, label);
                }
            }
        }

        // Preferred top-to-bottom ordering matching producer workflow
        static const char* kCatOrder[] = {
            "Instruments", "MIDI FX", "Dynamics", "EQ & Filter",
            "Distortion", "Space & Delay", "Modulation",
            "Creative & Lo-Fi", "Vocal & Pitch", "Utility"
        };
        bool addedSepAfterTop = false;
        for (const char* cat : kCatOrder) {
            auto it = nativeCats.find(cat);
            if (it != nativeCats.end() && it->second.getNumItems() > 0) {
                menu.addSubMenu(cat, it->second, true);
                nativeCats.erase(it);
                if (!addedSepAfterTop && std::string(cat) == "MIDI FX") {
                    menu.addSeparator();
                    addedSepAfterTop = true;
                }
            }
        }
        for (auto& [cat, sub] : nativeCats) {
            if (sub.getNumItems() > 0) menu.addSubMenu(cat, sub, true);
        }

        if (!thirdPartyVendors.empty()) {
            menu.addSeparator();
            juce::PopupMenu tpRoot;
            for (auto& [vendor, sub] : thirdPartyVendors) {
                tpRoot.addSubMenu(vendor, sub, true);
            }
            menu.addSubMenu("Third-Party (VST3 / CLAP)", tpRoot, true);
        }
    }

    juce::Component::SafePointer<FxChainPanel> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ screenPos.x, screenPos.y, 1, 1 }),
        [safeThis, discovered](int res) {
            if (!safeThis || res <= 0 || res > static_cast<int>(discovered.size())) return;
            safeThis->addPluginToSelectedTrack(discovered[static_cast<size_t>(res - 1)]);
        });
}

void FxChainPanel::mouseDown(const juce::MouseEvent& e) {
    grabKeyboardFocus();
    if (e.mods.isLeftButtonDown() && !e.mods.isPopupMenu()) {
        if (!selectedSlotIds_.empty()) {
            selectedSlotIds_.clear();
            lastSelectedSlotId_.clear();
            updateSlotSelectionVisuals();
        }
    }
    if (e.mods.isPopupMenu()) {
        juce::PopupMenu menu;
        if (targetMode_ == FxChainTarget::Track && !selectedSlotIds_.empty()) {
            menu.addItem(6, "Group Selected Devices (Ctrl+G)");
            menu.addSeparator();
        }
        menu.addItem(1, "Paste Device", copiedDevice_.has_value());
        menu.addItem(2, "Paste FX Chain", copiedChain_.valid);
        menu.addSeparator();
        menu.addItem(3, "Copy This Track's FX Chain");
        menu.addItem(5, "Save FX Chain as Rack...");
        menu.addItem(4, "Add Plugin...");

        juce::Component::SafePointer<FxChainPanel> safeThis(this);
        const juce::Point<int> pos(e.getScreenX(), e.getScreenY());
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ pos.x, pos.y, 1, 1 }),
            [safeThis, pos](int res) {
                if (!safeThis) return;
                switch (res) {
                    case 1: safeThis->pasteDeviceToTrack(safeThis->selectedTrackId_); break;
                    case 2: safeThis->pasteTrackFxChain(safeThis->selectedTrackId_); break;
                    case 3: safeThis->copyTrackFxChain(safeThis->selectedTrackId_); break;
                    case 4: safeThis->showAddPluginMenu(pos); break;
                    case 5: safeThis->saveCurrentChainAsRackPrompt(); break;
                    case 6: safeThis->groupSelectedDevices(); break;
                    default: break;
                }
            });
    }
}

bool FxChainPanel::keyPressed(const juce::KeyPress& key) {
    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey) {
        auto* slots = getActiveSlots();
        if (slots && !selectedSlotIds_.empty()) {
            if (onBeforeEdit) onBeforeEdit("Delete Device");
            for (const auto& sid : selectedSlotIds_) {
                closeNativePluginWindow(sid);
                audioEngine_.getPluginHost().removeSlotInstance(sid);
                slots->erase(std::remove_if(slots->begin(), slots->end(),
                                            [&](const PluginSlotModel& s) { return s.slotId == sid; }),
                             slots->end());
            }
            selectedSlotIds_.clear();
            lastSelectedSlotId_.clear();
            if (onAfterEdit) onAfterEdit("Delete Device");
            rebuildChain();
            if (onChainMutated) onChainMutated();
            return true;
        }
    }
    const bool mod = key.getModifiers().isCommandDown() || key.getModifiers().isCtrlDown();
    if (mod && (key.getKeyCode() == 'c' || key.getKeyCode() == 'C')) {
        const std::string targetId = !lastSelectedSlotId_.empty()
            ? lastSelectedSlotId_
            : (!selectedSlotIds_.empty() ? selectedSlotIds_.back() : std::string{});
        if (!targetId.empty()) {
            copyDevice(targetId);
            return true;
        }
    }
    if (mod && (key.getKeyCode() == 'v' || key.getKeyCode() == 'V')) {
        if (!selectedTrackId_.empty()) {
            pasteDeviceToTrack(selectedTrackId_);
            return true;
        }
    }
    if (mod && (key.getKeyCode() == 'd' || key.getKeyCode() == 'D')) {
        const std::string targetId = !lastSelectedSlotId_.empty()
            ? lastSelectedSlotId_
            : (!selectedSlotIds_.empty() ? selectedSlotIds_.back() : std::string{});
        if (!targetId.empty()) {
            duplicateDevice(targetId);
            return true;
        }
    }
    if (key == juce::KeyPress('g', juce::ModifierKeys::ctrlModifier, 0) ||
        key == juce::KeyPress('g', juce::ModifierKeys::commandModifier, 0)) {
        if (!selectedSlotIds_.empty()) {
            groupSelectedDevices();
            return true;
        }
    }
    return false;
}

bool FxChainPanel::isInterestedInDragSource(const SourceDetails& dragSourceDetails) {
    const auto s = dragSourceDetails.description.toString();
    return s.startsWith("plugin:") || s.startsWith("fxslot:") || s.startsWith("rack:");
}

void FxChainPanel::itemDropped(const SourceDetails& dragSourceDetails) {
    const auto desc = dragSourceDetails.description.toString();
    if (desc.startsWith("rack:")) {
        const auto rackName = desc.fromFirstOccurrenceOf("rack:", false, false).toStdString();
        if (!rackName.empty()) {
            loadFxRackByName(rackName, selectedTrackId_, true);
        }
        return;
    }
    if (desc.startsWith("plugin:")) {
        const int insertIdx = computeDropIndex(dragSourceDetails.localPosition);
        dropIndicatorX_ = -1;
        repaint();
        const auto pluginId = desc.fromFirstOccurrenceOf("plugin:", false, false).toStdString();
        if (const auto* info = audioEngine_.getPluginHost().findPluginById(pluginId)) {
            addPluginToSelectedTrack(*info, insertIdx);
        }
        return;
    }

    if (desc.startsWith("fxslot:")) {
        const auto payload = desc.fromFirstOccurrenceOf("fxslot:", false, false);
        const auto slotId = payload.upToFirstOccurrenceOf("|", false, false).toStdString();
        const bool copy = payload.fromFirstOccurrenceOf("|", false, false) == "1";

        auto* slots = getActiveSlots();
        if (!slots) return;

        int fromIdx = -1;
        for (int i = 0; i < static_cast<int>(slots->size()); ++i) {
            if ((*slots)[static_cast<size_t>(i)].slotId == slotId) {
                fromIdx = i;
                break;
            }
        }
        if (fromIdx >= 0 && !copy) {
            int insertIdx = computeDropIndex(dragSourceDetails.localPosition); // slot to insert before, [0, size]
            if (insertIdx > fromIdx) --insertIdx;
            insertIdx = std::clamp(insertIdx, 0, static_cast<int>(slots->size()) - 1);
            dropIndicatorX_ = -1;
            repaint();
            if (insertIdx != fromIdx) {
                if (onBeforeEdit) onBeforeEdit("Reorder Plugin");
                auto moved = std::move((*slots)[static_cast<size_t>(fromIdx)]);
                slots->erase(slots->begin() + fromIdx);
                slots->insert(slots->begin() + insertIdx, std::move(moved));
                if (onAfterEdit) onAfterEdit("Reorder Plugin");
                rebuildChain();
                if (onChainMutated) onChainMutated();
            }        } else {
            transferPluginSlotToTrack(slotId, selectedTrackId_, copy);
        }
    }
}

int FxChainPanel::computeDropIndex(juce::Point<int> panelPos) const {
    const auto p = chainContainer_.getLocalPoint(this, panelPos);
    for (int i = 0; i < static_cast<int>(pluginSlots_.size()); ++i) {
        if (p.x < pluginSlots_[static_cast<size_t>(i)]->getBounds().getCentreX()) return i;
    }
    return static_cast<int>(pluginSlots_.size());
}

void FxChainPanel::itemDragMove(const SourceDetails& details) {
    int newX = -1;
    const auto desc = details.description.toString();
    if ((desc.startsWith("fxslot:") || desc.startsWith("plugin:")) && !pluginSlots_.empty()) {
        const int idx = computeDropIndex(details.localPosition);
        int cx;
        if (idx < static_cast<int>(pluginSlots_.size())) cx = pluginSlots_[static_cast<size_t>(idx)]->getX() - 3;
        else cx = pluginSlots_.back()->getRight() + 3;
        newX = getLocalPoint(&chainContainer_, juce::Point<int>(cx, 0)).x;
    } else if (desc.startsWith("plugin:") && pluginSlots_.empty()) {
        newX = viewport_.getX() + 12;
    }
    if (newX != dropIndicatorX_) {
        dropIndicatorX_ = newX;
        repaint();
    }
}

void FxChainPanel::itemDragExit(const SourceDetails&) {
    if (dropIndicatorX_ != -1) {
        dropIndicatorX_ = -1;
        repaint();
    }
}

void FxChainPanel::paintOverChildren(juce::Graphics& g) {
    if (dropIndicatorX_ >= 0) {
        g.setColour(Palette::accentTeal);
        g.fillRect(dropIndicatorX_ - 1, viewport_.getY() + 2, 2, viewport_.getHeight() - 4);
        g.setColour(Palette::accentAmber);
        g.fillRect(dropIndicatorX_ - 3, viewport_.getY() + 2, 6, 3);
        g.fillRect(dropIndicatorX_ - 3, viewport_.getBottom() - 5, 6, 3);
    }
}

void FxChainPanel::paint(juce::Graphics& g) {
    g.fillAll(Palette::panelBg);
    g.setColour(Palette::border);
    g.drawLine(0.0f, 0.0f, static_cast<float>(getWidth()), 0.0f);

    if (pluginSlots_.empty() && groupSlots_.empty() && !drumRackView_ && !drumPadSourceCard_ && !fallbackSynthView_) {
        const auto vpBounds = viewport_.getBounds().withTrimmedLeft(72);
        if (vpBounds.getWidth() > 140) {
            g.setColour(Palette::textMuted.withAlpha(0.75f));
            g.setFont(juce::FontOptions(12.0f));
            g.drawText("Drag an effect from Browser or click + to add",
                       vpBounds, juce::Justification::centredLeft, true);
        }
    }
}

void FxChainPanel::resized() {
    auto area = getLocalBounds().reduced(6);

    if (breadcrumbLabel_.isVisible()) {
        auto topBar = area.removeFromTop(20);
        if (backToRackBtn_.isVisible()) {
            backToRackBtn_.setBounds(topBar.removeFromLeft(78).reduced(1, 0));
            topBar.removeFromLeft(6);
        }
        breadcrumbLabel_.setBounds(topBar);
        area.removeFromTop(4);
    }

    auto actionRail = area.removeFromRight(52);
    popOutBtn_.setBounds(actionRail.removeFromTop(22).withWidth(24));
    actionRail.removeFromTop(4);
    macrosBtn_.setBounds(actionRail.removeFromTop(22));
    area.removeFromRight(4);

    const int utilW = utilityView_.isVisible() ? utilityView_.getPreferredWidth() : 0;
    if (utilityView_.isVisible()) {
        utilityView_.setBounds(area.removeFromRight(utilW));
    }

    if (macrosVisible_) {
        area.removeFromRight(6);
        macroStrip_.setVisible(true);
        macroStrip_.setBounds(area.removeFromLeft(220));
    } else {
        macroStrip_.setVisible(false);
    }

    area.removeFromRight(6);
    viewport_.setBounds(area);

    int x = 0;
    const int sbH = viewport_.isHorizontalScrollBarShown() ? viewport_.getScrollBarThickness() : 0;
    const int h = std::max(100, area.getHeight() - sbH - 4);
    if (drumRackView_) {
        const int w = drumRackView_->getPreferredWidth();
        drumRackView_->setBounds(x, 0, w, h);
        x += w + 6;
        if (drumPadSourceCard_) {
            const int sw = drumPadSourceCard_->getPreferredWidth();
            drumPadSourceCard_->setBounds(x, 0, sw, h);
            x += sw + 6;
        }
    } else if (fallbackSynthView_) {
        const int w = fallbackSynthView_->getPreferredWidth();
        fallbackSynthView_->setBounds(x, 0, w, h);
        x += w + 6;
    }
    for (const auto& item : chainOrder_) {
        if (item.isGroup) {
            if (item.index < groupSlots_.size() && groupSlots_[item.index]) {
                const int w = groupSlots_[item.index]->getPreferredWidth();
                groupSlots_[item.index]->setBounds(x, 0, w, h);
                x += w + 6;
            }
        } else {
            if (item.index < pluginSlots_.size() && pluginSlots_[item.index]) {
                const int w = pluginSlots_[item.index]->getPreferredWidth();
                pluginSlots_[item.index]->setBounds(x, 0, w, h);
                x += w + 6;
            }
        }
    }
    const int addH = std::max(32, (h - 32));
    addPluginBtn_.setBounds(x, 0, 44, addH);
    saveRackBtn_.setBounds(x, addH + 4, 44, 24);
    chainContainer_.setSize(x + 52, h);
}

} // namespace angeldaw
