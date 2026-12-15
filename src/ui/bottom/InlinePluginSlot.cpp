#include "InlinePluginSlot.h"

#include "../../audio/native/NativeDeviceBase.h"
#include "../native/NativeDevicePopOutWindow.h"
#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>

namespace angeldaw {

class ParameterMicroWidget : public juce::Component,
                             public juce::SettableTooltipClient {
public:
    ParameterMicroWidget(juce::AudioProcessorParameter* param,
                         int paramIndex,
                         bool isPinned,
                         std::function<void(int)> onTouched,
                         std::function<void(int)> onTogglePin,
                         std::function<void()> onOpenPicker,
                         std::function<void()> onOpenUi,
                         std::function<void(int)> onMapMacro,
                         std::function<void(int, const std::string&)> onSelectForMap,
                         std::function<void(int, const std::string&, int)> onQuickMapToMacro,
                         std::function<void(int, const std::string&)> onAutomate)
        : param_(param),
          paramIndex_(paramIndex),
          isPinned_(isPinned),
          onTouched_(std::move(onTouched)),
          onTogglePin_(std::move(onTogglePin)),
          onOpenPicker_(std::move(onOpenPicker)),
          onOpenUi_(std::move(onOpenUi)),
          onMapMacro_(std::move(onMapMacro)),
          onSelectForMap_(std::move(onSelectForMap)),
          onQuickMapToMacro_(std::move(onQuickMapToMacro)),
          onAutomate_(std::move(onAutomate)) {

        nameLabel_.setText(param_ ? param_->getName(24) : "Param", juce::dontSendNotification);
        nameLabel_.setFont(juce::FontOptions(10.5f, isPinned_ ? juce::Font::bold : juce::Font::plain));
        nameLabel_.setColour(juce::Label::textColourId, isPinned_ ? Palette::accentAmber : Palette::textMuted);
        nameLabel_.setJustificationType(juce::Justification::centred);
        nameLabel_.setInterceptsMouseClicks(false, false);
        addAndMakeVisible(nameLabel_);

        if (!param_) return;

        const int steps = param_->getNumSteps();
        isToggle_ = param_->isBoolean() || (param_->isDiscrete() && steps == 2);
        isCombo_ = !isToggle_ && param_->isDiscrete() && steps >= 3 && steps <= 16;

        if (isToggle_) {
            toggleBtn_.setClickingTogglesState(true);
            toggleBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::accentTeal);
            toggleBtn_.onClick = [this]() {
                if (!param_) return;
                param_->setValueNotifyingHost(toggleBtn_.getToggleState() ? 1.0f : 0.0f);
                if (onTouched_) onTouched_(paramIndex_);
                syncFromParameter();
            };
            addAndMakeVisible(toggleBtn_);
        } else if (isCombo_) {
            const auto allStrings = param_->getAllValueStrings();
            if (!allStrings.isEmpty()) {
                for (int i = 0; i < allStrings.size(); ++i) {
                    comboBox_.addItem(allStrings[i], i + 1);
                }
            } else {
                for (int i = 0; i < steps; ++i) {
                    const float norm = (steps > 1) ? static_cast<float>(i) / static_cast<float>(steps - 1) : 0.0f;
                    comboBox_.addItem(param_->getText(norm, 20), i + 1);
                }
            }
            comboBox_.onChange = [this]() {
                if (!param_ || updating_) return;
                const int idx = comboBox_.getSelectedItemIndex();
                const int count = comboBox_.getNumItems();
                if (idx >= 0 && count > 1) {
                    param_->setValueNotifyingHost(static_cast<float>(idx) / static_cast<float>(count - 1));
                    if (onTouched_) onTouched_(paramIndex_);
                }
            };
            addAndMakeVisible(comboBox_);
        } else {
            knob_.setSliderStyle(juce::Slider::RotaryVerticalDrag);
            knob_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
            knob_.setRange(0.0, 1.0, 0.001);
            knob_.setDoubleClickReturnValue(true, param_->getDefaultValue());
            knob_.onValueChange = [this]() {
                if (!param_ || updating_) return;
                param_->setValueNotifyingHost(static_cast<float>(knob_.getValue()));
                if (onTouched_) onTouched_(paramIndex_);
                updateReadoutText();
            };
            addAndMakeVisible(knob_);

            readoutLabel_.setJustificationType(juce::Justification::centred);
            readoutLabel_.setFont(juce::FontOptions(10.0f));
            readoutLabel_.setColour(juce::Label::backgroundColourId, Palette::recessedBg);
            readoutLabel_.setColour(juce::Label::textColourId, Palette::textPrimary);
            readoutLabel_.setEditable(false, true, false);
            readoutLabel_.onTextChange = [this]() {
                if (!param_) return;
                const float parsed = param_->getValueForText(readoutLabel_.getText());
                param_->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, parsed));
                if (onTouched_) onTouched_(paramIndex_);
                syncFromParameter();
            };
            addAndMakeVisible(readoutLabel_);
        }

        syncFromParameter();
    }

    void syncFromParameter() {
        if (!param_) return;
        updating_ = true;
        const float val = param_->getValue();
        if (isToggle_) {
            toggleBtn_.setToggleState(val >= 0.5f, juce::dontSendNotification);
            toggleBtn_.setButtonText(param_->getCurrentValueAsText());
        } else if (isCombo_) {
            const int count = comboBox_.getNumItems();
            if (count > 1) {
                const int idx = juce::jlimit(0, count - 1, juce::roundToInt(val * static_cast<float>(count - 1)));
                comboBox_.setSelectedItemIndex(idx, juce::dontSendNotification);
            }
        } else {
            knob_.setValue(val, juce::dontSendNotification);
            updateReadoutText();
        }
        updating_ = false;
    }

    void setMacroMapState(bool active, bool isSelected) {
        macroMapMode_ = active;
        isSelectedForMap_ = isSelected;
        const bool interactive = !macroMapMode_;
        knob_.setInterceptsMouseClicks(interactive, interactive);
        readoutLabel_.setInterceptsMouseClicks(interactive, interactive);
        toggleBtn_.setInterceptsMouseClicks(interactive, interactive);
        comboBox_.setInterceptsMouseClicks(interactive, interactive);
        setTooltip(macroMapMode_ ? "Click to select parameter for Macro mapping" : "");
        repaint();
    }

    void setGroupMacroNames(const std::vector<std::string>& names) {
        groupMacroNames_ = names;
    }

    void paint(juce::Graphics& g) override {
        auto b = getLocalBounds().toFloat().reduced(1.0f);
        g.setColour(Palette::recessedBg.withAlpha(0.65f));
        g.fillRoundedRectangle(b, 3.0f);
        if (macroMapMode_) {
            g.setColour(isSelectedForMap_ ? Palette::accentAmber : Palette::accentTeal.withAlpha(0.75f));
            g.drawRoundedRectangle(b, 3.0f, isSelectedForMap_ ? 2.0f : 1.25f);
        }
    }

    void resized() override {
        auto area = getLocalBounds().reduced(3);
        nameLabel_.setBounds(area.removeFromTop(14));
        if (isToggle_) {
            toggleBtn_.setBounds(area.reduced(2, 6));
        } else if (isCombo_) {
            comboBox_.setBounds(area.reduced(2, 6));
        } else {
            readoutLabel_.setBounds(area.removeFromBottom(15));
            knob_.setBounds(area);
        }
    }

    void mouseDown(const juce::MouseEvent& e) override {
        if (macroMapMode_ && e.mods.isLeftButtonDown() && param_) {
            if (onSelectForMap_) {
                onSelectForMap_(paramIndex_, param_->getName(32).toStdString());
            }
            return;
        }
        if (e.mods.isPopupMenu() && param_) {
            juce::PopupMenu menu;
            menu.addItem(1, "Reset to Default");
            menu.addItem(2, isPinned_ ? "Unpin Parameter" : "Pin Parameter");
            if (!groupMacroNames_.empty()) {
                juce::PopupMenu macroSub;
                for (int i = 0; i < static_cast<int>(groupMacroNames_.size()); ++i) {
                    const juce::String mName = groupMacroNames_[static_cast<size_t>(i)].empty()
                        ? ("Macro " + juce::String(i + 1))
                        : juce::String(groupMacroNames_[static_cast<size_t>(i)]);
                    macroSub.addItem(100 + i, "Macro " + juce::String(i + 1) + " (" + mName + ")");
                }
                menu.addSubMenu("Map to Macro", macroSub);
            } else {
                menu.addItem(5, "Map to Macro...");
            }
            menu.addItem(6, "Automate Parameter");
            menu.addSeparator();
            menu.addItem(3, "Show / Pin Parameter...");
            menu.addItem(4, "Open Native Plugin Window");

            juce::Component::SafePointer<ParameterMicroWidget> safeThis(this);
            const juce::Rectangle<int> anchor(e.getScreenX(), e.getScreenY(), 1, 1);
            menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(anchor), [safeThis](int res) {
                if (!safeThis || !safeThis->param_) return;
                if (res >= 100 && res < 100 + static_cast<int>(safeThis->groupMacroNames_.size())) {
                    if (safeThis->onQuickMapToMacro_) {
                        safeThis->onQuickMapToMacro_(safeThis->paramIndex_,
                                                     safeThis->param_->getName(32).toStdString(),
                                                     res - 100);
                    }
                    return;
                }
                switch (res) {
                    case 1:
                        safeThis->param_->setValueNotifyingHost(safeThis->param_->getDefaultValue());
                        safeThis->syncFromParameter();
                        break;
                    case 2:
                        if (safeThis->onTogglePin_) safeThis->onTogglePin_(safeThis->paramIndex_);
                        break;
                    case 3:
                        if (safeThis->onOpenPicker_) safeThis->onOpenPicker_();
                        break;
                    case 4:
                        if (safeThis->onOpenUi_) safeThis->onOpenUi_();
                        break;
                    case 5:
                        if (safeThis->onMapMacro_) safeThis->onMapMacro_(safeThis->paramIndex_);
                        break;
                    case 6:
                        if (safeThis->onAutomate_) safeThis->onAutomate_(safeThis->paramIndex_, safeThis->param_->getName(32).toStdString());
                        break;
                    default: break;
                }
            });
        }
    }

private:
    void updateReadoutText() {
        if (!param_) return;
        juce::String txt = param_->getCurrentValueAsText().trim();
        const juce::String lbl = param_->getLabel().trim();
        if (txt.containsOnly("0123456789.-+")) {
            const double val = txt.getDoubleValue();
            if (lbl.equalsIgnoreCase("Hz")) {
                if (std::abs(val) >= 1000.0) {
                    txt = juce::String(val / 1000.0, 2) + " kHz";
                } else {
                    txt = juce::String(val, (std::abs(val - std::round(val)) < 0.05) ? 0 : 1) + " Hz";
                }
                readoutLabel_.setText(txt, juce::dontSendNotification);
                return;
            }
            if (lbl == "%") {
                txt = juce::String(val, (std::abs(val - std::round(val)) < 0.05) ? 0 : 1) + "%";
                readoutLabel_.setText(txt, juce::dontSendNotification);
                return;
            }
            if (lbl.equalsIgnoreCase("dB") || lbl.equalsIgnoreCase("ms") || lbl.equalsIgnoreCase("st")) {
                txt = juce::String(val, 1) + " " + lbl;
                readoutLabel_.setText(txt, juce::dontSendNotification);
                return;
            }
            txt = juce::String(val, (std::abs(val - std::round(val)) < 0.01) ? 0 : 2);
        }
        if (lbl.isNotEmpty() && !txt.endsWithIgnoreCase(lbl)) {
            txt << " " << lbl;
        }
        readoutLabel_.setText(txt, juce::dontSendNotification);
    }

    juce::AudioProcessorParameter* param_ = nullptr;
    int paramIndex_ = -1;
    bool isPinned_ = false;
    bool isToggle_ = false;
    bool isCombo_ = false;
    bool updating_ = false;
    bool macroMapMode_ = false;
    bool isSelectedForMap_ = false;
    std::vector<std::string> groupMacroNames_;

    std::function<void(int)> onTouched_;
    std::function<void(int)> onTogglePin_;
    std::function<void()> onOpenPicker_;
    std::function<void()> onOpenUi_;
    std::function<void(int)> onMapMacro_;
    std::function<void(int, const std::string&)> onSelectForMap_;
    std::function<void(int, const std::string&, int)> onQuickMapToMacro_;
    std::function<void(int, const std::string&)> onAutomate_;

    juce::Label nameLabel_;
    juce::Slider knob_;
    juce::Label readoutLabel_;
    juce::TextButton toggleBtn_;
    juce::ComboBox comboBox_;
};

namespace {
class ParamSearchPopup : public juce::Component,
                         private juce::ListBoxModel {
public:
    ParamSearchPopup(std::vector<ParamInfo> allParams,
                     std::vector<int> pinned,
                     std::function<void(int paramIndex)> onTogglePin,
                     bool macroMapMode = false,
                     int selectedMapParamIndex = -1,
                     std::function<void(int, const std::string&)> onSelectForMap = {})
        : allParams_(std::move(allParams)),
          pinned_(std::move(pinned)),
          onTogglePin_(std::move(onTogglePin)),
          macroMapMode_(macroMapMode),
          selectedMapParamIndex_(selectedMapParamIndex),
          onSelectForMap_(std::move(onSelectForMap)) {
        searchBox_.setTextToShowWhenEmpty("Filter parameters...", Palette::textMuted);
        searchBox_.onTextChange = [this]() { applyFilter(); };
        addAndMakeVisible(searchBox_);

        listBox_.setModel(this);
        listBox_.setRowHeight(22);
        listBox_.setColour(juce::ListBox::backgroundColourId, Palette::recessedBg);
        addAndMakeVisible(listBox_);

        applyFilter();
        setSize(260, 260);
    }

    int getNumRows() override { return static_cast<int>(filtered_.size()); }

    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool rowSelected) override {
        if (row < 0 || row >= static_cast<int>(filtered_.size())) return;
        const auto& p = filtered_[static_cast<size_t>(row)];
        const bool isPin = std::find(pinned_.begin(), pinned_.end(), p.index) != pinned_.end();
        const bool isMapSel = macroMapMode_ && p.index == selectedMapParamIndex_;
        if (rowSelected) g.fillAll(Palette::cardBg);
        g.setColour(isMapSel ? Palette::accentTeal : (isPin ? Palette::accentAmber : Palette::textPrimary));
        g.setFont(juce::FontOptions(11.5f, (isPin || isMapSel) ? juce::Font::bold : juce::Font::plain));
        const juce::String prefix = isMapSel ? "[MAP] " : (isPin ? "[PIN] " : "      ");
        g.drawText(prefix + juce::String(p.name), 6, 0, width - 12, height, juce::Justification::centredLeft, true);
    }

    void listBoxItemClicked(int row, const juce::MouseEvent&) override {
        if (row < 0 || row >= static_cast<int>(filtered_.size())) return;
        const auto& item = filtered_[static_cast<size_t>(row)];
        if (macroMapMode_ && onSelectForMap_) {
            selectedMapParamIndex_ = item.index;
            onSelectForMap_(item.index, item.name);
            listBox_.repaint();
            return;
        }
        const int idx = item.index;
        auto it = std::find(pinned_.begin(), pinned_.end(), idx);
        if (it != pinned_.end()) pinned_.erase(it);
        else pinned_.push_back(idx);
        if (onTogglePin_) onTogglePin_(idx);
        listBox_.repaint();
    }

    void resized() override {
        auto area = getLocalBounds().reduced(6);
        searchBox_.setBounds(area.removeFromTop(24));
        area.removeFromTop(6);
        listBox_.setBounds(area);
    }

private:
    void applyFilter() {
        filtered_.clear();
        const auto q = searchBox_.getText().toLowerCase().toStdString();
        for (const auto& p : allParams_) {
            auto lower = juce::String(p.name).toLowerCase().toStdString();
            if (q.empty() || lower.find(q) != std::string::npos) {
                filtered_.push_back(p);
            }
        }
        listBox_.updateContent();
    }

    std::vector<ParamInfo> allParams_;
    std::vector<int> pinned_;
    std::vector<ParamInfo> filtered_;
    std::function<void(int)> onTogglePin_;
    bool macroMapMode_ = false;
    int selectedMapParamIndex_ = -1;
    std::function<void(int, const std::string&)> onSelectForMap_;
    juce::TextEditor searchBox_;
    juce::ListBox listBox_;
};
} // namespace

InlinePluginSlot::InlinePluginSlot(PluginSlotModel model, std::shared_ptr<juce::AudioPluginInstance> instance)
    : model_(std::move(model)), instance_(std::move(instance)) {
    bypassBtn_.setClickingTogglesState(true);
    bypassBtn_.setToggleState(!model_.bypassed, juce::dontSendNotification);
    bypassBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::accentTeal);
    bypassBtn_.setTooltip("Bypass / Active");
    bypassBtn_.onClick = [this]() {
        model_.bypassed = !bypassBtn_.getToggleState();
        if (onBypassChanged) onBypassChanged(model_.slotId, model_.bypassed);
    };
    addAndMakeVisible(bypassBtn_);

    collapseBtn_.setIconId(model_.collapsed ? AngelIcons::IconId::Unfold : AngelIcons::IconId::Fold);
    collapseBtn_.setTooltip(model_.collapsed ? "Unfold Device Strip" : "Fold Device Strip");
    collapseBtn_.onClick = [this]() {
        model_.collapsed = !model_.collapsed;
        collapseBtn_.setIconId(model_.collapsed ? AngelIcons::IconId::Unfold : AngelIcons::IconId::Fold);
        collapseBtn_.setTooltip(model_.collapsed ? "Unfold Device Strip" : "Fold Device Strip");
        setTooltip(model_.collapsed ? model_.pluginName : "");
        if (onCollapseToggled) onCollapseToggled(model_.slotId, model_.collapsed);
        else if (onSlotModelChanged) onSlotModelChanged(model_);
        resized();
        if (onLayoutChanged) onLayoutChanged();
    };
    addAndMakeVisible(collapseBtn_);

    if (model_.collapsed) {
        setTooltip(model_.pluginName);
    }

    nameLabel_.setText(model_.isInstrument ? ("[INST] " + model_.pluginName) : model_.pluginName, juce::dontSendNotification);
    nameLabel_.setFont(juce::FontOptions(12.0f, juce::Font::bold));
    if (model_.isInstrument) {
        nameLabel_.setColour(juce::Label::textColourId, Palette::accentTeal);
    }
    nameLabel_.setInterceptsMouseClicks(false, false); // let the slot header start drags / show its menu
    addAndMakeVisible(nameLabel_);

    const auto vizType = InlineDeviceVisualizer::detectType(model_.pluginId, model_.pluginName);
    const bool hasSc = (instance_ && instance_->getBusCount(true) >= 2) ||
                       vizType == DeviceVisualizerType::Compressor ||
                       vizType == DeviceVisualizerType::Limiter;
    if (hasSc) {
        scBtn_.setClickingTogglesState(false);
        scBtn_.setToggleState(!model_.sidechainSourceTrackId.empty(), juce::dontSendNotification);
        scBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::accentAmber);
        scBtn_.setTooltip(model_.sidechainSourceTrackId.empty() ? "Select Sidechain Source" : "Sidechain Active");
        scBtn_.onClick = [this]() {
            if (onSidechainMenuRequested) {
                const auto b = scBtn_.getScreenBounds();
                onSidechainMenuRequested(model_.slotId, { b.getX(), b.getBottom() });
            }
        };
        addAndMakeVisible(scBtn_);
    }

    addParamBtn_.setTooltip("Search & Pin Parameters");
    addParamBtn_.onClick = [this]() { showParamPickerCallout(); };
    addAndMakeVisible(addParamBtn_);

    openUiBtn_.setIconId(AngelIcons::IconId::PopOut);
    openUiBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::accentAmber);
    openUiBtn_.setTooltip("Open Native Plugin Window");
    openUiBtn_.onClick = [this]() { toggleNativePluginWindow(); };
    addAndMakeVisible(openUiBtn_);

    removeBtn_.setTooltip("Remove Plugin");
    removeBtn_.onClick = [this]() {
        if (onRemoveClicked) onRemoveClicked(model_.slotId);
    };
    addAndMakeVisible(removeBtn_);

    reloadBtn_.setColour(juce::TextButton::buttonColourId, Palette::accentRed.withAlpha(0.85f));
    reloadBtn_.setColour(juce::TextButton::textColourOffId, Palette::textPrimary);
    reloadBtn_.setTooltip("Reload Crashed Plugin Instance");
    reloadBtn_.onClick = [this]() {
        if (onReloadRequested) onReloadRequested(model_.slotId);
    };
    addChildComponent(reloadBtn_);

    if (auto* nativeDev = dynamic_cast<NativeDeviceBase*>(instance_.get())) {
        nativeVisualizer_ = createNativeDeviceStripVisualizer(*nativeDev);
        if (nativeVisualizer_) {
            addAndMakeVisible(*nativeVisualizer_);
        }
    } else if (vizType != DeviceVisualizerType::Generic && instance_) {
        visualizer_ = std::make_unique<InlineDeviceVisualizer>(vizType, instance_);
        visualizer_->onOpenNativeUiRequested = [this]() { toggleNativePluginWindow(); };
        addAndMakeVisible(*visualizer_);
    }

    rebuildParameterGrid();
    startTimerHz(15);
}

InlinePluginSlot::~InlinePluginSlot() {
    stopTimer();
}

void InlinePluginSlot::timerCallback() {
    for (auto& w : microWidgets_) {
        if (w) w->syncFromParameter();
    }
    if (visualizer_ && visualizer_->isVisible()) visualizer_->repaint();
    if (nativeVisualizer_ && nativeVisualizer_->isVisible()) nativeVisualizer_->repaint();
}

bool InlinePluginSlot::isParameterPinned(int paramIndex) const {
    return std::find(model_.pinnedParamIndices.begin(), model_.pinnedParamIndices.end(), paramIndex)
        != model_.pinnedParamIndices.end();
}

void InlinePluginSlot::togglePinParameter(int paramIndex) {
    auto it = std::find(model_.pinnedParamIndices.begin(), model_.pinnedParamIndices.end(), paramIndex);
    if (it != model_.pinnedParamIndices.end()) {
        model_.pinnedParamIndices.erase(it);
    } else {
        model_.pinnedParamIndices.push_back(paramIndex);
    }
    if (onSlotModelChanged) onSlotModelChanged(model_);
    rebuildParameterGrid();
}

void InlinePluginSlot::markParameterTouched(int paramIndex) {
    if (std::find(model_.touchedParamIndices.begin(), model_.touchedParamIndices.end(), paramIndex)
        == model_.touchedParamIndices.end()) {
        model_.touchedParamIndices.push_back(paramIndex);
        if (onSlotModelChanged) onSlotModelChanged(model_);
    }
}

void InlinePluginSlot::rebuildParameterGrid() {
    microWidgets_.clear();
    if (!instance_) {
        resized();
        return;
    }

    const auto allParams = SmartParameterRanker::extractFromProcessor(*instance_);
    const auto selectedIndices = SmartParameterRanker::selectTopParameters(
        allParams, model_.pinnedParamIndices, model_.touchedParamIndices, 8);

    const auto& rawParams = instance_->getParameters();
    juce::Component::SafePointer<InlinePluginSlot> safeThis(this);

    for (int idx : selectedIndices) {
        if (idx < 0 || idx >= rawParams.size()) continue;
        auto* p = rawParams[idx];
        if (!p) continue;
        auto w = std::make_unique<ParameterMicroWidget>(
            p,
            idx,
            isParameterPinned(idx),
            [safeThis](int pIdx) { if (safeThis) safeThis->markParameterTouched(pIdx); },
            [safeThis](int pIdx) { if (safeThis) safeThis->togglePinParameter(pIdx); },
            [safeThis]() { if (safeThis) safeThis->showParamPickerCallout(); },
            [safeThis]() { if (safeThis) safeThis->toggleNativePluginWindow(); },
            [safeThis](int pIdx) {
                if (safeThis && safeThis->onMapParamToMacroRequested)
                    safeThis->onMapParamToMacroRequested(safeThis->model_.slotId, pIdx);
            },
            [safeThis](int pIdx, const std::string& pName) {
                if (safeThis && safeThis->onParamSelectedForMapping)
                    safeThis->onParamSelectedForMapping(safeThis->model_.slotId, pIdx, pName);
            },
            [safeThis](int pIdx, const std::string& pName, int macroIdx) {
                if (safeThis && safeThis->onQuickMapParamToMacro)
                    safeThis->onQuickMapParamToMacro(safeThis->model_.slotId, pIdx, pName, macroIdx);
            },
            [safeThis](int pIdx, const std::string& pName) {
                if (safeThis && safeThis->onAutomateParamRequested)
                    safeThis->onAutomateParamRequested(safeThis->model_.slotId, pIdx, pName);
            });
        w->setGroupMacroNames(groupMacroNames_);
        w->setMacroMapState(macroMapMode_, macroMapMode_ && idx == selectedMapParamIndex_);
        addAndMakeVisible(*w);
        microWidgets_.push_back(std::move(w));
    }
    resized();
}

void InlinePluginSlot::setSelected(bool selected) {
    if (selected_ == selected) return;
    selected_ = selected;
    repaint();
}

void InlinePluginSlot::setMacroMapMode(bool active, const std::string& selectedSlotId, int selectedParamIndex) {
    macroMapMode_ = active;
    selectedMapParamIndex_ = (selectedSlotId == model_.slotId) ? selectedParamIndex : -1;
    const auto allParams = instance_ ? SmartParameterRanker::extractFromProcessor(*instance_) : std::vector<ParamInfo>{};
    const auto selectedIndices = instance_
        ? SmartParameterRanker::selectTopParameters(allParams, model_.pinnedParamIndices, model_.touchedParamIndices, 8)
        : std::vector<int>{};
    for (size_t i = 0; i < microWidgets_.size() && i < selectedIndices.size(); ++i) {
        if (microWidgets_[i]) {
            const int pIdx = selectedIndices[i];
            microWidgets_[i]->setMacroMapState(active, active && selectedSlotId == model_.slotId && pIdx == selectedParamIndex);
        }
    }
}

void InlinePluginSlot::setGroupMacroNames(std::vector<std::string> macroNames) {
    groupMacroNames_ = std::move(macroNames);
    for (auto& w : microWidgets_) {
        if (w) w->setGroupMacroNames(groupMacroNames_);
    }
}

void InlinePluginSlot::showParamPickerCallout() {
    if (!instance_) return;
    auto allParams = SmartParameterRanker::extractFromProcessor(*instance_);
    juce::Component::SafePointer<InlinePluginSlot> safeThis(this);
    auto popup = std::make_unique<ParamSearchPopup>(
        std::move(allParams),
        model_.pinnedParamIndices,
        [safeThis](int paramIndex) {
            if (safeThis) safeThis->togglePinParameter(paramIndex);
        },
        macroMapMode_,
        selectedMapParamIndex_,
        [safeThis](int paramIndex, const std::string& paramName) {
            if (safeThis && safeThis->onParamSelectedForMapping) {
                safeThis->onParamSelectedForMapping(safeThis->model_.slotId, paramIndex, paramName);
            }
        });
    juce::CallOutBox::launchAsynchronously(std::move(popup), addParamBtn_.getScreenBounds(), nullptr);
}

void InlinePluginSlot::toggleNativePluginWindow() {
    if (onOpenNativeUiRequested) {
        onOpenNativeUiRequested(model_.slotId);
    }
}

int InlinePluginSlot::getPreferredWidth() const {
    if (model_.collapsed) return 34;
    const int cols = std::max(4, (static_cast<int>(microWidgets_.size()) + 1) / 2);
    const int vizW = (visualizer_ || nativeVisualizer_) ? 106 : 0;
    return std::max(300, cols * 72 + 12 + vizW);
}

void InlinePluginSlot::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(model_.crashed ? Palette::accentRed.withAlpha(0.10f) : Palette::cardBg);
    g.fillRoundedRectangle(b, 4.0f);
    if (selected_) {
        g.setColour(Palette::accentTeal.withAlpha(0.08f));
        g.fillRoundedRectangle(b, 4.0f);
    }
    g.setColour(model_.crashed ? Palette::accentRed.withAlpha(0.85f)
                               : (selected_ ? Palette::accentTeal : Palette::border));
    g.drawRoundedRectangle(b, 4.0f, selected_ ? 2.0f : 1.0f);

    if (model_.collapsed) {
        auto topHdr = b.removeFromTop(46.0f);
        g.setColour(Palette::panelBg);
        g.fillRoundedRectangle(topHdr, 3.0f);

        const int textTop = 50;
        const int textBottom = getHeight() - 28;
        const int availLen = textBottom - textTop;
        if (availLen > 12) {
            g.saveState();
            const float cx = static_cast<float>(getWidth()) * 0.5f;
            const float cy = static_cast<float>(textTop + textBottom) * 0.5f;
            g.addTransform(juce::AffineTransform::rotation(-juce::MathConstants<float>::halfPi, cx, cy));
            g.setColour(model_.crashed ? Palette::accentRed
                                       : (model_.bypassed ? Palette::textMuted : (model_.isInstrument ? Palette::accentTeal : Palette::textPrimary)));
            g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
            const juce::Rectangle<float> rotRect(cx - static_cast<float>(availLen) * 0.5f, cy - 10.0f,
                                                 static_cast<float>(availLen), 20.0f);
            g.drawText(model_.pluginName, rotRect, juce::Justification::centred, true);
            g.restoreState();
        }
        return;
    }

    auto hdr = b.removeFromTop(24.0f);
    g.setColour(Palette::panelBg);
    g.fillRoundedRectangle(hdr, 3.0f);

    if (!instance_ && !model_.crashed) {
        g.setColour(Palette::textMuted);
        g.setFont(juce::FontOptions(11.0f));
        g.drawText(model_.formatName == "CLAP" ? "CLAP DSP Bridge Pending" : "Plugin Unavailable",
                   getLocalBounds().withTrimmedTop(26), juce::Justification::centred);
    }
}

void InlinePluginSlot::resized() {
    if (model_.collapsed) {
        nameLabel_.setVisible(false);
        addParamBtn_.setVisible(false);
        scBtn_.setVisible(false);
        removeBtn_.setVisible(false);
        reloadBtn_.setVisible(false);
        openUiBtn_.setVisible(!model_.crashed);
        if (visualizer_) visualizer_->setVisible(false);
        if (nativeVisualizer_) nativeVisualizer_->setVisible(false);
        for (auto& w : microWidgets_) {
            if (w) w->setVisible(false);
        }
        bypassBtn_.setBounds((getWidth() - 18) / 2, 4, 18, 18);
        collapseBtn_.setBounds((getWidth() - 20) / 2, 24, 20, 18);
        openUiBtn_.setBounds((getWidth() - 22) / 2, getHeight() - 24, 22, 20);
        return;
    }

    nameLabel_.setVisible(true);
    removeBtn_.setVisible(true);
    auto area = getLocalBounds().reduced(4);
    auto hdr = area.removeFromTop(22);
    bypassBtn_.setBounds(hdr.removeFromLeft(20).reduced(1));
    hdr.removeFromLeft(2);
    collapseBtn_.setBounds(hdr.removeFromLeft(20).reduced(1));
    removeBtn_.setBounds(hdr.removeFromRight(20).reduced(1));
    hdr.removeFromRight(2);
    openUiBtn_.setBounds(hdr.removeFromRight(22).reduced(1));

    if (model_.crashed) {
        addParamBtn_.setVisible(false);
        scBtn_.setVisible(false);
        openUiBtn_.setVisible(false);
        if (visualizer_) visualizer_->setVisible(false);
        if (nativeVisualizer_) nativeVisualizer_->setVisible(false);
        for (auto& w : microWidgets_) {
            if (w) w->setVisible(false);
        }
        hdr.removeFromRight(4);
        nameLabel_.setBounds(hdr);
        reloadBtn_.setVisible(true);
        const int btnW = std::min(196, std::max(120, area.getWidth() - 24));
        reloadBtn_.setBounds(area.withSizeKeepingCentre(btnW, 28));
        return;
    }

    reloadBtn_.setVisible(false);
    openUiBtn_.setVisible(true);
    addParamBtn_.setVisible(true);
    const auto vizType = InlineDeviceVisualizer::detectType(model_.pluginId, model_.pluginName);
    const bool hasSc = (instance_ && instance_->getBusCount(true) >= 2) ||
                       vizType == DeviceVisualizerType::Compressor ||
                       vizType == DeviceVisualizerType::Limiter;
    scBtn_.setVisible(hasSc);
    if (visualizer_) visualizer_->setVisible(true);
    if (nativeVisualizer_) nativeVisualizer_->setVisible(true);
    for (auto& w : microWidgets_) {
        if (w) w->setVisible(true);
    }

    hdr.removeFromRight(2);
    addParamBtn_.setBounds(hdr.removeFromRight(54));
    if (scBtn_.isVisible()) {
        hdr.removeFromRight(2);
        scBtn_.setBounds(hdr.removeFromRight(22).reduced(1));
    }
    hdr.removeFromRight(4);
    nameLabel_.setBounds(hdr);

    if (microWidgets_.empty() && !visualizer_ && !nativeVisualizer_) return;

    area.removeFromTop(4);
    if (nativeVisualizer_) {
        nativeVisualizer_->setBounds(area.removeFromLeft(100));
        area.removeFromLeft(6);
    } else if (visualizer_) {
        visualizer_->setBounds(area.removeFromLeft(100));
        area.removeFromLeft(6);
    }
    if (microWidgets_.empty()) return;
    const int count = static_cast<int>(microWidgets_.size());
    const int cols = std::max(4, (count + 1) / 2);
    const int rows = (count > 4) ? 2 : 1;
    const int cellW = std::max(1, area.getWidth() / cols);
    const int cellH = std::max(1, area.getHeight() / rows);

    for (int i = 0; i < count; ++i) {
        const int r = i / cols;
        const int c = i % cols;
        microWidgets_[static_cast<size_t>(i)]->setBounds(
            area.getX() + c * cellW,
            area.getY() + r * cellH,
            cellW,
            cellH);
    }
}

void InlinePluginSlot::mouseDown(const juce::MouseEvent& e) {
    if (e.mods.isLeftButtonDown() && !e.mods.isPopupMenu()) {
        if (onSelectionClicked) onSelectionClicked(model_.slotId, e.mods);
    }
    if (e.mods.isPopupMenu()) {
        juce::PopupMenu menu;
        menu.addItem(1, "Show / Pin Parameter...");
        menu.addItem(2, "Open Native Plugin Window");
        menu.addSeparator();
        menu.addItem(7, model_.collapsed ? "Unfold Device" : "Fold Device");
        menu.addItem(8, "Fold All Devices");
        menu.addItem(9, "Unfold All Devices");
        menu.addSeparator();
        if (onGroupSelectedRequested) {
            menu.addItem(10, "Group Devices (Ctrl+G)");
            menu.addSeparator();
        }
        menu.addItem(5, "Copy Device");
        menu.addItem(6, "Duplicate Device");
        menu.addSeparator();
        menu.addItem(3, model_.bypassed ? "Enable Plugin" : "Bypass Plugin");
        menu.addItem(4, "Remove Plugin");

        juce::Component::SafePointer<InlinePluginSlot> safeThis(this);
        const juce::Rectangle<int> anchor(e.getScreenX(), e.getScreenY(), 1, 1);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(anchor), [safeThis](int res) {
            if (!safeThis) return;
            switch (res) {
                case 1: safeThis->showParamPickerCallout(); break;
                case 2: safeThis->toggleNativePluginWindow(); break;
                case 3:
                    safeThis->model_.bypassed = !safeThis->model_.bypassed;
                    safeThis->bypassBtn_.setToggleState(!safeThis->model_.bypassed, juce::dontSendNotification);
                    if (safeThis->onBypassChanged) safeThis->onBypassChanged(safeThis->model_.slotId, safeThis->model_.bypassed);
                    break;
                case 4:
                    if (safeThis->onRemoveClicked) safeThis->onRemoveClicked(safeThis->model_.slotId);
                    break;
                case 5:
                    if (safeThis->onCopyDeviceClicked) safeThis->onCopyDeviceClicked(safeThis->model_.slotId);
                    break;
                case 6:
                    if (safeThis->onDuplicateDeviceClicked) safeThis->onDuplicateDeviceClicked(safeThis->model_.slotId);
                    break;
                case 7:
                    safeThis->collapseBtn_.triggerClick();
                    break;
                case 8:
                    if (safeThis->onFoldAllRequested) safeThis->onFoldAllRequested();
                    break;
                case 9:
                    if (safeThis->onUnfoldAllRequested) safeThis->onUnfoldAllRequested();
                    break;
                case 10:
                    if (safeThis->onGroupSelectedRequested) safeThis->onGroupSelectedRequested(safeThis->model_.slotId);
                    break;
                default: break;
            }
        });
    }
}

void InlinePluginSlot::mouseDoubleClick(const juce::MouseEvent& e) {
    if ((model_.collapsed || e.y <= 26) && e.mods.isLeftButtonDown()) {
        collapseBtn_.triggerClick();
    }
}

bool InlinePluginSlot::isInterestedInFileDrag(const juce::StringArray& files) {
    if (!model_.isInstrument && juce::String(model_.pluginName).toLowerCase().indexOf("sample") < 0) {
        return false;
    }
    for (const auto& f : files) {
        const auto ext = juce::File(f).getFileExtension().toLowerCase();
        if (ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac" || ext == ".ogg" || ext == ".mp3") {
            return true;
        }
    }
    return false;
}

void InlinePluginSlot::filesDropped(const juce::StringArray& files, int, int) {
    if (files.isEmpty()) return;
    if (onSampleDroppedOnPlugin) {
        onSampleDroppedOnPlugin(model_.slotId, juce::File(files[0]));
    }
}

bool InlinePluginSlot::isInterestedInDragSource(const SourceDetails& details) {
    const auto desc = details.description.toString();
    if (!desc.startsWith("file:")) return false;
    return isInterestedInFileDrag(juce::StringArray(desc.fromFirstOccurrenceOf("file:", false, false)));
}

void InlinePluginSlot::itemDropped(const SourceDetails& details) {
    const auto desc = details.description.toString();
    if (!desc.startsWith("file:")) return;
    const juce::File f(desc.fromFirstOccurrenceOf("file:", false, false));
    if (f.existsAsFile() && onSampleDroppedOnPlugin) {
        onSampleDroppedOnPlugin(model_.slotId, f);
    }
}

void InlinePluginSlot::mouseDrag(const juce::MouseEvent& e) {
    if (e.y <= 26 && e.getDistanceFromDragStart() > 8) {
        if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor(this)) {
            if (!container->isDragAndDropActive()) {
                const juce::String desc = "fxslot:" + juce::String(model_.slotId) + "|" + (e.mods.isAltDown() ? "1" : "0");
                container->startDragging(desc, this);
            }
        }
    }
}

void InlinePluginSlot::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) {
    if (auto* vp = findParentComponentOfClass<juce::Viewport>()) {
        vp->mouseWheelMove(e.getEventRelativeTo(vp), wheel);
        return;
    }
    juce::Component::mouseWheelMove(e, wheel);
}

} // namespace angeldaw
