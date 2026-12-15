#include "FxGroupSlot.h"

#include "MacroMappingPopover.h"
#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <unordered_map>

namespace angeldaw {

namespace {

juce::Colour parseHexColourOrDefault(const std::string& hex, juce::Colour fallback) {
    if (hex.empty()) return fallback;
    juce::String s(hex);
    if (s.startsWithChar('#')) s = s.substring(1);
    if (s.length() == 6) s = "FF" + s;
    if (s.length() != 8) return fallback;
    return juce::Colour::fromString(s);
}

struct MacroColorSwatch {
    const char* name;
    const char* hex;
};

constexpr MacroColorSwatch kMacroSwatches[] = {
    { "Teal",   "#4EA8A1" },
    { "Amber",  "#E09F3E" },
    { "Coral",  "#D9534F" },
    { "Sage",   "#6FA86E" },
    { "Sky",    "#5B9BD5" },
    { "Violet", "#9B72CF" },
    { "Rose",   "#D46A92" },
    { "Slate",  "#8E96A4" }
};

bool isDefaultMacroName(const std::string& name, int index) {
    if (name.empty()) return true;
    return name == ("Macro " + std::to_string(index + 1)) || name == ("M" + std::to_string(index + 1));
}

} // namespace

// ============================================================================
// MacroKnobCell
// ============================================================================
class FxGroupSlot::MacroKnobCell : public juce::Component {
public:
    MacroKnobCell(int index,
                  const MacroKnobModel& model,
                  std::function<void(int, float)> onValueChanged,
                  std::function<void(int, const std::string&)> onRenamed,
                  std::function<void(int, const std::string&)> onRecolored,
                  std::function<void(int)> onReset,
                  std::function<void(int, juce::Component*)> onMapBadgeClicked,
                  std::function<void(int)> onClearMappings,
                  std::function<void(int)> onAutomate)
        : index_(index),
          onValueChanged_(std::move(onValueChanged)),
          onRenamed_(std::move(onRenamed)),
          onRecolored_(std::move(onRecolored)),
          onReset_(std::move(onReset)),
          onMapBadgeClicked_(std::move(onMapBadgeClicked)),
          onClearMappings_(std::move(onClearMappings)),
          onAutomate_(std::move(onAutomate)) {

        knob_.setSliderStyle(juce::Slider::RotaryVerticalDrag);
        knob_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        knob_.setRange(0.0, 1.0, 0.002);
        knob_.setDoubleClickReturnValue(true, 0.5);
        knob_.setValue(model.normalizedValue, juce::dontSendNotification);
        knob_.onValueChange = [this]() {
            updateValueLabel();
            if (!updating_ && onValueChanged_) {
                onValueChanged_(index_, static_cast<float>(knob_.getValue()));
            }
        };
        addAndMakeVisible(knob_);

        nameLabel_.setText(model.name.empty() ? ("Macro " + juce::String(index_ + 1)) : juce::String(model.name),
                           juce::dontSendNotification);
        nameLabel_.setFont(juce::FontOptions(10.0f, juce::Font::bold));
        nameLabel_.setColour(juce::Label::textColourId, Palette::textPrimary);
        nameLabel_.setJustificationType(juce::Justification::centred);
        nameLabel_.setEditable(false, true, false);
        nameLabel_.onTextChange = [this]() {
            if (onRenamed_) {
                onRenamed_(index_, nameLabel_.getText().trim().toStdString());
            }
        };
        addAndMakeVisible(nameLabel_);

        valueLabel_.setFont(juce::FontOptions(9.5f));
        valueLabel_.setColour(juce::Label::textColourId, Palette::textMuted);
        valueLabel_.setJustificationType(juce::Justification::centred);
        valueLabel_.setInterceptsMouseClicks(false, false);
        addAndMakeVisible(valueLabel_);

        mapBadgeBtn_.setTooltip("Map / Edit Macro Mappings");
        mapBadgeBtn_.onClick = [this]() {
            if (onMapBadgeClicked_) onMapBadgeClicked_(index_, &mapBadgeBtn_);
        };
        addChildComponent(mapBadgeBtn_);

        syncFromModel(model, false, false);
    }

    void syncFromModel(const MacroKnobModel& model, bool mapMode, bool hasPendingParam) {
        updating_ = true;
        accentColour_ = parseHexColourOrDefault(model.colorHex, Palette::accentTeal);
        mappingCount_ = static_cast<int>(model.mappings.size());
        mapMode_ = mapMode;
        hasPendingParam_ = hasPendingParam;

        knob_.setValue(model.normalizedValue, juce::dontSendNotification);
        nameLabel_.setText(model.name.empty() ? ("Macro " + juce::String(index_ + 1)) : juce::String(model.name),
                           juce::dontSendNotification);
        updateValueLabel();

        const bool showBadge = mapMode_ || mappingCount_ > 0;
        mapBadgeBtn_.setVisible(showBadge);
        if (mapMode_ && hasPendingParam_) {
            mapBadgeBtn_.setButtonText("Map");
            mapBadgeBtn_.setColour(juce::TextButton::buttonColourId, Palette::accentAmber.withAlpha(0.85f));
            mapBadgeBtn_.setColour(juce::TextButton::textColourOffId, Palette::recessedBg);
        } else if (mappingCount_ > 0) {
            mapBadgeBtn_.setButtonText(juce::String(mappingCount_));
            mapBadgeBtn_.setColour(juce::TextButton::buttonColourId, accentColour_.withAlpha(0.28f));
            mapBadgeBtn_.setColour(juce::TextButton::textColourOffId, Palette::textPrimary);
        } else {
            mapBadgeBtn_.setButtonText("Map");
            mapBadgeBtn_.setColour(juce::TextButton::buttonColourId, Palette::cardBg);
            mapBadgeBtn_.setColour(juce::TextButton::textColourOffId, Palette::textMuted);
        }
        updating_ = false;
        repaint();
    }

    void paint(juce::Graphics& g) override {
        auto b = getLocalBounds().toFloat().reduced(1.5f);
        g.setColour(Palette::recessedBg.withAlpha(0.75f));
        g.fillRoundedRectangle(b, 4.0f);
        g.setColour(mapMode_ ? Palette::accentAmber.withAlpha(0.45f) : Palette::border.withAlpha(0.75f));
        g.drawRoundedRectangle(b, 4.0f, 1.0f);

        // Subtle accent ring around the knob
        const auto kb = knob_.getBounds().toFloat();
        if (!kb.isEmpty()) {
            const float radius = std::min(kb.getWidth(), kb.getHeight()) * 0.5f - 2.0f;
            if (radius > 4.0f) {
                const auto c = kb.getCentre();
                const float startAngle = juce::MathConstants<float>::pi * 0.75f;
                const float endAngle = juce::MathConstants<float>::pi * 2.25f;
                const float valAngle = startAngle + static_cast<float>(knob_.getValue()) * (endAngle - startAngle);

                juce::Path bgArc;
                bgArc.addCentredArc(c.x, c.y, radius, radius, 0.0f, startAngle, endAngle, true);
                g.setColour(accentColour_.withAlpha(0.18f));
                g.strokePath(bgArc, juce::PathStrokeType(2.0f));

                juce::Path valArc;
                valArc.addCentredArc(c.x, c.y, radius, radius, 0.0f, startAngle, valAngle, true);
                g.setColour(accentColour_.withAlpha(mappingCount_ > 0 ? 0.90f : 0.55f));
                g.strokePath(valArc, juce::PathStrokeType(2.0f));
            }
        }
    }

    void resized() override {
        auto area = getLocalBounds().reduced(3);
        nameLabel_.setBounds(area.removeFromBottom(13));
        valueLabel_.setBounds(area.removeFromBottom(11));
        knob_.setBounds(area);
        if (mapBadgeBtn_.isVisible()) {
            mapBadgeBtn_.setBounds(getWidth() - 28, 3, 25, 14);
        }
    }

    void mouseDown(const juce::MouseEvent& e) override {
        if (e.mods.isPopupMenu()) {
            juce::PopupMenu menu;
            menu.addItem(1, "Rename Macro...");
            juce::PopupMenu colorSub;
            for (int i = 0; i < static_cast<int>(std::size(kMacroSwatches)); ++i) {
                colorSub.addItem(100 + i, kMacroSwatches[i].name);
            }
            menu.addSubMenu("Recolor", colorSub);
            menu.addItem(2, "Reset Value (50%)");
            menu.addSeparator();
            menu.addItem(3, "Edit Mappings...");
            menu.addItem(4, "Clear Mappings", mappingCount_ > 0);
            menu.addSeparator();
            menu.addItem(5, "Automate Macro");

            juce::Component::SafePointer<MacroKnobCell> safeThis(this);
            const juce::Rectangle<int> anchor(e.getScreenX(), e.getScreenY(), 1, 1);
            menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(anchor), [safeThis](int res) {
                if (!safeThis) return;
                if (res >= 100 && res < 100 + static_cast<int>(std::size(kMacroSwatches))) {
                    if (safeThis->onRecolored_) {
                        safeThis->onRecolored_(safeThis->index_, kMacroSwatches[res - 100].hex);
                    }
                    return;
                }
                switch (res) {
                    case 1:
                        safeThis->nameLabel_.showEditor();
                        break;
                    case 2:
                        if (safeThis->onReset_) safeThis->onReset_(safeThis->index_);
                        break;
                    case 3:
                        if (safeThis->onMapBadgeClicked_) safeThis->onMapBadgeClicked_(safeThis->index_, safeThis.getComponent());
                        break;
                    case 4:
                        if (safeThis->onClearMappings_) safeThis->onClearMappings_(safeThis->index_);
                        break;
                    case 5:
                        if (safeThis->onAutomate_) safeThis->onAutomate_(safeThis->index_);
                        break;
                    default: break;
                }
            });
        }
    }

private:
    void updateValueLabel() {
        const int pct = juce::roundToInt(knob_.getValue() * 100.0);
        valueLabel_.setText(juce::String(pct) + "%", juce::dontSendNotification);
    }

    int index_ = 0;
    juce::Colour accentColour_ = Palette::accentTeal;
    int mappingCount_ = 0;
    bool mapMode_ = false;
    bool hasPendingParam_ = false;
    bool updating_ = false;

    std::function<void(int, float)> onValueChanged_;
    std::function<void(int, const std::string&)> onRenamed_;
    std::function<void(int, const std::string&)> onRecolored_;
    std::function<void(int)> onReset_;
    std::function<void(int, juce::Component*)> onMapBadgeClicked_;
    std::function<void(int)> onClearMappings_;
    std::function<void(int)> onAutomate_;

    juce::Slider knob_;
    juce::Label nameLabel_;
    juce::Label valueLabel_;
    juce::TextButton mapBadgeBtn_;
};

// ============================================================================
// FxGroupSlot
// ============================================================================
FxGroupSlot::FxGroupSlot(DeviceGroupModel model, AudioEngine& audioEngine)
    : model_(std::move(model)), audioEngine_(audioEngine) {
    model_.visibleMacroCount = std::clamp(model_.visibleMacroCount, 4, 16);
    if (model_.visibleMacroCount != 4 && model_.visibleMacroCount != 8 && model_.visibleMacroCount != 16) {
        model_.visibleMacroCount = 8;
    }
    model_.ensureDefaultMacros();

    bypassBtn_.setClickingTogglesState(true);
    bypassBtn_.setToggleState(!model_.bypassed, juce::dontSendNotification);
    bypassBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::accentTeal);
    bypassBtn_.setTooltip("Bypass / Enable FX Group");
    bypassBtn_.onClick = [this]() {
        model_.bypassed = !bypassBtn_.getToggleState();
        if (onBypassChanged) onBypassChanged(model_.id, model_.bypassed);
        else if (onGroupModelChanged) onGroupModelChanged(model_);
        repaint();
    };
    addAndMakeVisible(bypassBtn_);

    foldStripBtn_.setIconId(model_.stripFolded ? AngelIcons::IconId::Unfold : AngelIcons::IconId::Fold);
    foldStripBtn_.setTooltip(model_.stripFolded ? "Unfold FX Group" : "Fold FX Group Strip");
    foldStripBtn_.onClick = [this]() {
        model_.stripFolded = !model_.stripFolded;
        foldStripBtn_.setIconId(model_.stripFolded ? AngelIcons::IconId::Unfold : AngelIcons::IconId::Fold);
        foldStripBtn_.setTooltip(model_.stripFolded ? "Unfold FX Group" : "Fold FX Group Strip");
        setTooltip(model_.stripFolded ? model_.name : "");
        if (onGroupModelChanged) onGroupModelChanged(model_);
        resized();
        if (onLayoutChanged) onLayoutChanged();
    };
    addAndMakeVisible(foldStripBtn_);

    if (model_.stripFolded) {
        setTooltip(model_.name);
    }

    nameLabel_.setText(model_.name.empty() ? "FX Group" : model_.name, juce::dontSendNotification);
    nameLabel_.setFont(juce::FontOptions(12.0f, juce::Font::bold));
    nameLabel_.setColour(juce::Label::textColourId, Palette::textPrimary);
    nameLabel_.setEditable(false, true, false);
    nameLabel_.setInterceptsMouseClicks(false, false);
    nameLabel_.onTextChange = [this]() {
        const auto txt = nameLabel_.getText().trim().toStdString();
        model_.name = txt.empty() ? "FX Group" : txt;
        nameLabel_.setText(model_.name, juce::dontSendNotification);
        if (onGroupModelChanged) onGroupModelChanged(model_);
    };
    addAndMakeVisible(nameLabel_);

    devicesToggleBtn_.setClickingTogglesState(true);
    devicesToggleBtn_.setToggleState(!model_.devicesCollapsed, juce::dontSendNotification);
    devicesToggleBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::accentTeal);
    devicesToggleBtn_.setTooltip("Show / Hide Group Devices");
    devicesToggleBtn_.onClick = [this]() {
        model_.devicesCollapsed = !devicesToggleBtn_.getToggleState();
        if (onGroupModelChanged) onGroupModelChanged(model_);
        resized();
        if (onLayoutChanged) onLayoutChanged();
    };
    addAndMakeVisible(devicesToggleBtn_);

    macrosToggleBtn_.setClickingTogglesState(true);
    macrosToggleBtn_.setToggleState(model_.macrosVisible, juce::dontSendNotification);
    macrosToggleBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::accentTeal);
    macrosToggleBtn_.setTooltip("Show / Hide Macro Knobs");
    macrosToggleBtn_.onClick = [this]() {
        model_.macrosVisible = macrosToggleBtn_.getToggleState();
        if (onGroupModelChanged) onGroupModelChanged(model_);
        resized();
        if (onLayoutChanged) onLayoutChanged();
    };
    addAndMakeVisible(macrosToggleBtn_);

    mapModeBtn_.setClickingTogglesState(true);
    mapModeBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::accentAmber);
    mapModeBtn_.setTooltip("Toggle Macro Map Mode");
    mapModeBtn_.onClick = [this]() {
        toggleMapMode(mapModeBtn_.getToggleState());
    };
    addAndMakeVisible(mapModeBtn_);

    saveRackBtn_.setTooltip("Save Group as FX Rack");
    saveRackBtn_.onClick = [this]() {
        if (onSaveRackRequested) onSaveRackRequested(model_.id);
    };
    addAndMakeVisible(saveRackBtn_);

    macroMinusBtn_.setTooltip("Fewer Macro Knobs (4 / 8 / 16)");
    macroMinusBtn_.onClick = [this]() {
        if (model_.visibleMacroCount > 8) model_.visibleMacroCount = 8;
        else model_.visibleMacroCount = 4;
        model_.ensureDefaultMacros();
        rebuildMacroGrid();
        updateMacroSlotNamesOnChildren();
        if (onGroupModelChanged) onGroupModelChanged(model_);
        resized();
        if (onLayoutChanged) onLayoutChanged();
    };
    addAndMakeVisible(macroMinusBtn_);

    macroPlusBtn_.setTooltip("More Macro Knobs (4 / 8 / 16)");
    macroPlusBtn_.onClick = [this]() {
        if (model_.visibleMacroCount < 8) model_.visibleMacroCount = 8;
        else model_.visibleMacroCount = 16;
        model_.ensureDefaultMacros();
        rebuildMacroGrid();
        updateMacroSlotNamesOnChildren();
        if (onGroupModelChanged) onGroupModelChanged(model_);
        resized();
        if (onLayoutChanged) onLayoutChanged();
    };
    addAndMakeVisible(macroPlusBtn_);

    macroRandBtn_.setTooltip("Randomize Macro Values");
    macroRandBtn_.onClick = [this]() { randomizeMacros(); };
    addAndMakeVisible(macroRandBtn_);

    rebuildMacroGrid();
    rebuildChildSlots();
}

FxGroupSlot::~FxGroupSlot() = default;

void FxGroupSlot::setNativeUiOpenForSlot(const std::string& slotId, bool open) {
    for (auto& c : childSlots_) {
        if (c && c->getSlotId() == slotId) {
            c->setNativeUiOpen(open);
        }
    }
}

void FxGroupSlot::rebuildMacroGrid() {
    macroCells_.clear();
    model_.ensureDefaultMacros();
    const int count = std::clamp(model_.visibleMacroCount, 4, 16);
    juce::Component::SafePointer<FxGroupSlot> safeThis(this);

    for (int i = 0; i < count; ++i) {
        const auto& mk = model_.macros[static_cast<size_t>(i)];
        auto cell = std::make_unique<MacroKnobCell>(
            i,
            mk,
            [safeThis](int idx, float val) {
                if (safeThis) safeThis->dispatchMacroValue(idx, val, true);
            },
            [safeThis](int idx, const std::string& newName) {
                if (!safeThis || idx < 0 || idx >= static_cast<int>(safeThis->model_.macros.size())) return;
                auto& m = safeThis->model_.macros[static_cast<size_t>(idx)];
                m.name = newName.empty() ? ("Macro " + std::to_string(idx + 1)) : newName;
                safeThis->updateMacroSlotNamesOnChildren();
                if (safeThis->onGroupModelChanged) safeThis->onGroupModelChanged(safeThis->model_);
            },
            [safeThis](int idx, const std::string& hex) {
                if (!safeThis || idx < 0 || idx >= static_cast<int>(safeThis->model_.macros.size())) return;
                if (safeThis->onBeforeEdit) safeThis->onBeforeEdit("Recolor Macro");
                safeThis->model_.macros[static_cast<size_t>(idx)].colorHex = hex;
                if (safeThis->onAfterEdit) safeThis->onAfterEdit("Recolor Macro");
                if (idx < static_cast<int>(safeThis->macroCells_.size())) {
                    safeThis->macroCells_[static_cast<size_t>(idx)]->syncFromModel(
                        safeThis->model_.macros[static_cast<size_t>(idx)],
                        safeThis->mapMode_,
                        safeThis->pendingMapParamIndex_ >= 0);
                }
                if (safeThis->onGroupModelChanged) safeThis->onGroupModelChanged(safeThis->model_);
            },
            [safeThis](int idx) {
                if (!safeThis) return;
                if (safeThis->onBeforeEdit) safeThis->onBeforeEdit("Reset Macro");
                safeThis->dispatchMacroValue(idx, 0.5f, true);
                if (safeThis->onAfterEdit) safeThis->onAfterEdit("Reset Macro");
                if (idx < static_cast<int>(safeThis->macroCells_.size())) {
                    safeThis->macroCells_[static_cast<size_t>(idx)]->syncFromModel(
                        safeThis->model_.macros[static_cast<size_t>(idx)],
                        safeThis->mapMode_,
                        safeThis->pendingMapParamIndex_ >= 0);
                }
            },
            [safeThis](int idx, juce::Component* anchor) {
                if (!safeThis) return;
                if (safeThis->mapMode_ && !safeThis->pendingMapSlotId_.empty() && safeThis->pendingMapParamIndex_ >= 0) {
                    safeThis->bindParameterToMacro(
                        idx,
                        safeThis->pendingMapSlotId_,
                        safeThis->pendingMapParamIndex_,
                        safeThis->pendingMapParamName_);
                    safeThis->pendingMapSlotId_.clear();
                    safeThis->pendingMapParamIndex_ = -1;
                    safeThis->pendingMapParamName_.clear();
                    safeThis->updateChildMapModeHighlight();
                    for (int m = 0; m < static_cast<int>(safeThis->macroCells_.size()); ++m) {
                        if (safeThis->macroCells_[static_cast<size_t>(m)]) {
                            safeThis->macroCells_[static_cast<size_t>(m)]->syncFromModel(
                                safeThis->model_.macros[static_cast<size_t>(m)],
                                safeThis->mapMode_,
                                false);
                        }
                    }
                    return;
                }
                safeThis->openMappingPopover(idx, anchor);
            },
            [safeThis](int idx) {
                if (!safeThis || idx < 0 || idx >= static_cast<int>(safeThis->model_.macros.size())) return;
                if (safeThis->onBeforeEdit) safeThis->onBeforeEdit("Clear Macro Mappings");
                safeThis->model_.macros[static_cast<size_t>(idx)].mappings.clear();
                if (safeThis->onAfterEdit) safeThis->onAfterEdit("Clear Macro Mappings");
                if (idx < static_cast<int>(safeThis->macroCells_.size())) {
                    safeThis->macroCells_[static_cast<size_t>(idx)]->syncFromModel(
                        safeThis->model_.macros[static_cast<size_t>(idx)],
                        safeThis->mapMode_,
                        safeThis->pendingMapParamIndex_ >= 0);
                }
                if (safeThis->onGroupModelChanged) safeThis->onGroupModelChanged(safeThis->model_);
            },
            [safeThis](int idx) {
                if (!safeThis || idx < 0 || idx >= static_cast<int>(safeThis->model_.macros.size())) return;
                if (safeThis->onAutomateMacroRequested) {
                    safeThis->onAutomateMacroRequested(
                        safeThis->model_.id,
                        idx,
                        safeThis->model_.macros[static_cast<size_t>(idx)].name);
                }
            });
        cell->syncFromModel(mk, mapMode_, pendingMapParamIndex_ >= 0);
        addAndMakeVisible(*cell);
        macroCells_.push_back(std::move(cell));
    }
    macroMinusBtn_.setEnabled(count > 4);
    macroPlusBtn_.setEnabled(count < 16);
}

void FxGroupSlot::rebuildChildSlots() {
    childSlots_.clear();
    juce::Component::SafePointer<FxGroupSlot> safeThis(this);

    for (const auto& child : model_.childDevices) {
        auto inst = audioEngine_.getPluginHost().getSlotInstance(child.slotId);
        auto uiSlot = std::make_unique<InlinePluginSlot>(child, std::move(inst));
        uiSlot->onBypassChanged = [safeThis](const std::string& slotId, bool bypassed) {
            if (!safeThis) return;
            if (safeThis->onBeforeEdit) safeThis->onBeforeEdit("Toggle Plugin Bypass");
            for (auto& c : safeThis->model_.childDevices) {
                if (c.slotId == slotId) { c.bypassed = bypassed; break; }
            }
            if (safeThis->onAfterEdit) safeThis->onAfterEdit("Toggle Plugin Bypass");
            if (safeThis->onGroupModelChanged) safeThis->onGroupModelChanged(safeThis->model_);
            if (safeThis->onChainMutated) safeThis->onChainMutated();
        };
        uiSlot->onSlotModelChanged = [safeThis](const PluginSlotModel& updated) {
            if (!safeThis) return;
            for (auto& c : safeThis->model_.childDevices) {
                if (c.slotId == updated.slotId) {
                    c.collapsed = updated.collapsed;
                    c.pinnedParamIndices = updated.pinnedParamIndices;
                    c.touchedParamIndices = updated.touchedParamIndices;
                    break;
                }
            }
            if (safeThis->onGroupModelChanged) safeThis->onGroupModelChanged(safeThis->model_);
        };
        uiSlot->onCollapseToggled = [safeThis](const std::string& slotId, bool collapsed) {
            if (!safeThis) return;
            if (safeThis->onBeforeEdit) safeThis->onBeforeEdit(collapsed ? "Fold Device" : "Unfold Device");
            for (auto& c : safeThis->model_.childDevices) {
                if (c.slotId == slotId) { c.collapsed = collapsed; break; }
            }
            if (safeThis->onAfterEdit) safeThis->onAfterEdit(collapsed ? "Fold Device" : "Unfold Device");
            if (safeThis->onGroupModelChanged) safeThis->onGroupModelChanged(safeThis->model_);
        };
        uiSlot->onLayoutChanged = [safeThis]() {
            if (safeThis) {
                safeThis->resized();
                if (safeThis->onLayoutChanged) safeThis->onLayoutChanged();
            }
        };
        uiSlot->onOpenNativeUiRequested = [safeThis](const std::string& slotId) {
            if (safeThis && safeThis->onOpenNativeUiRequested) safeThis->onOpenNativeUiRequested(slotId);
        };
        uiSlot->onSampleDroppedOnPlugin = [safeThis](const std::string& slotId, const juce::File& file) {
            if (safeThis && safeThis->onSampleDroppedOnPlugin) safeThis->onSampleDroppedOnPlugin(slotId, file);
        };
        uiSlot->onCopyDeviceClicked = [safeThis](const std::string& slotId) {
            if (safeThis && safeThis->onCopyDeviceClicked) safeThis->onCopyDeviceClicked(slotId);
        };
        uiSlot->onDuplicateDeviceClicked = [safeThis](const std::string& slotId) {
            if (safeThis && safeThis->onDuplicateDeviceClicked) safeThis->onDuplicateDeviceClicked(slotId);
        };
        uiSlot->onSidechainMenuRequested = [safeThis](const std::string& slotId, juce::Point<int> pos) {
            if (safeThis && safeThis->onSidechainMenuRequested) safeThis->onSidechainMenuRequested(slotId, pos);
        };
        uiSlot->onAutomateParamRequested = [safeThis](const std::string& slotId, int pIdx, const std::string& pName) {
            if (safeThis && safeThis->onAutomateParamRequested) safeThis->onAutomateParamRequested(slotId, pIdx, pName);
        };
        uiSlot->onRemoveClicked = [safeThis](const std::string& slotId) {
            if (safeThis && safeThis->onRemoveChildSlotRequested) safeThis->onRemoveChildSlotRequested(slotId);
        };
        uiSlot->onReloadRequested = [safeThis](const std::string& slotId) {
            if (safeThis && safeThis->onReloadChildSlotRequested) safeThis->onReloadChildSlotRequested(slotId);
        };
        uiSlot->onParamSelectedForMapping = [safeThis](const std::string& slotId, int pIdx, const std::string& pName) {
            if (!safeThis) return;
            safeThis->pendingMapSlotId_ = slotId;
            safeThis->pendingMapParamIndex_ = pIdx;
            safeThis->pendingMapParamName_ = pName;
            safeThis->updateChildMapModeHighlight();
            for (int m = 0; m < static_cast<int>(safeThis->macroCells_.size()); ++m) {
                if (safeThis->macroCells_[static_cast<size_t>(m)]) {
                    safeThis->macroCells_[static_cast<size_t>(m)]->syncFromModel(
                        safeThis->model_.macros[static_cast<size_t>(m)],
                        safeThis->mapMode_,
                        true);
                }
            }
        };
        uiSlot->onQuickMapParamToMacro = [safeThis](const std::string& slotId, int pIdx, const std::string& pName, int macroIdx) {
            if (!safeThis) return;
            safeThis->bindParameterToMacro(macroIdx, slotId, pIdx, pName);
        };

        addAndMakeVisible(*uiSlot);
        childSlots_.push_back(std::move(uiSlot));
    }

    updateMacroSlotNamesOnChildren();
    updateChildMapModeHighlight();
}

void FxGroupSlot::updateMacroSlotNamesOnChildren() {
    std::vector<std::string> names;
    const int count = std::min(static_cast<int>(model_.macros.size()), std::clamp(model_.visibleMacroCount, 4, 16));
    names.reserve(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        names.push_back(model_.macros[static_cast<size_t>(i)].name);
    }
    for (auto& c : childSlots_) {
        if (c) c->setGroupMacroNames(names);
    }
}

void FxGroupSlot::updateChildMapModeHighlight() {
    for (auto& c : childSlots_) {
        if (c) c->setMacroMapMode(mapMode_, pendingMapSlotId_, pendingMapParamIndex_);
    }
}

void FxGroupSlot::dispatchMacroValue(int macroIndex, float normalizedValue, bool notifyMutation) {
    if (macroIndex < 0 || macroIndex >= static_cast<int>(model_.macros.size())) return;
    auto& macro = model_.macros[static_cast<size_t>(macroIndex)];
    macro.normalizedValue = std::clamp(normalizedValue, 0.0f, 1.0f);

    for (const auto& mp : macro.mappings) {
        const float targetVal = evaluateMacroMapping(macro.normalizedValue, mp);
        if (auto inst = audioEngine_.getPluginHost().getSlotInstance(mp.targetDeviceId)) {
            const auto& params = inst->getParameters();
            if (mp.paramIndex >= 0 && mp.paramIndex < params.size() && params[mp.paramIndex]) {
                params[mp.paramIndex]->setValueNotifyingHost(targetVal);
            }
        }
    }

    if (onGroupModelChanged) onGroupModelChanged(model_);
    if (notifyMutation && onChainMutated) onChainMutated();
}

void FxGroupSlot::bindParameterToMacro(int macroIndex,
                                       const std::string& slotId,
                                       int paramIndex,
                                       const std::string& paramName) {
    model_.ensureDefaultMacros();
    if (macroIndex < 0 || macroIndex >= static_cast<int>(model_.macros.size())) return;

    if (onBeforeEdit) onBeforeEdit("Map Parameter to Macro");
    auto& macro = model_.macros[static_cast<size_t>(macroIndex)];

    const bool wasEmpty = macro.mappings.empty();
    bool exists = false;
    for (auto& m : macro.mappings) {
        if (m.targetDeviceId == slotId && m.paramIndex == paramIndex) {
            m.paramName = paramName;
            exists = true;
            break;
        }
    }
    if (!exists) {
        MacroMapping mp;
        mp.targetDeviceId = slotId;
        mp.paramIndex = paramIndex;
        mp.paramName = paramName;
        mp.minNormalized = 0.0f;
        mp.maxNormalized = 1.0f;
        macro.mappings.push_back(std::move(mp));
    }

    if (wasEmpty && isDefaultMacroName(macro.name, macroIndex) && !paramName.empty()) {
        macro.name = paramName;
    }

    if (!model_.macrosVisible) {
        model_.macrosVisible = true;
        macrosToggleBtn_.setToggleState(true, juce::dontSendNotification);
    }

    if (onAfterEdit) onAfterEdit("Map Parameter to Macro");

    dispatchMacroValue(macroIndex, macro.normalizedValue, true);
    updateMacroSlotNamesOnChildren();
    if (macroIndex < static_cast<int>(macroCells_.size()) && macroCells_[static_cast<size_t>(macroIndex)]) {
        macroCells_[static_cast<size_t>(macroIndex)]->syncFromModel(macro, mapMode_, pendingMapParamIndex_ >= 0);
    }
    resized();
    if (onLayoutChanged) onLayoutChanged();
}

void FxGroupSlot::openMappingPopover(int macroIndex, juce::Component* anchor) {
    if (macroIndex < 0 || macroIndex >= static_cast<int>(model_.macros.size())) return;

    std::unordered_map<std::string, std::string> devNames;
    for (const auto& c : model_.childDevices) {
        devNames[c.slotId] = c.pluginName;
    }

    auto popover = std::make_unique<MacroMappingPopover>(
        model_.macros[static_cast<size_t>(macroIndex)],
        macroIndex,
        std::move(devNames));

    juce::Component::SafePointer<FxGroupSlot> safeThis(this);
    popover->onMappingRangeChanged = [safeThis](int mIdx, int mpIdx, float mn, float mx) {
        if (!safeThis || mIdx < 0 || mIdx >= static_cast<int>(safeThis->model_.macros.size())) return;
        auto& mac = safeThis->model_.macros[static_cast<size_t>(mIdx)];
        if (mpIdx < 0 || mpIdx >= static_cast<int>(mac.mappings.size())) return;
        mac.mappings[static_cast<size_t>(mpIdx)].minNormalized = mn;
        mac.mappings[static_cast<size_t>(mpIdx)].maxNormalized = mx;
        safeThis->dispatchMacroValue(mIdx, mac.normalizedValue, true);
    };
    popover->onMappingDeleted = [safeThis](int mIdx, int mpIdx) {
        if (!safeThis || mIdx < 0 || mIdx >= static_cast<int>(safeThis->model_.macros.size())) return;
        auto& mac = safeThis->model_.macros[static_cast<size_t>(mIdx)];
        if (mpIdx < 0 || mpIdx >= static_cast<int>(mac.mappings.size())) return;
        if (safeThis->onBeforeEdit) safeThis->onBeforeEdit("Remove Macro Mapping");
        mac.mappings.erase(mac.mappings.begin() + mpIdx);
        if (safeThis->onAfterEdit) safeThis->onAfterEdit("Remove Macro Mapping");
        if (mIdx < static_cast<int>(safeThis->macroCells_.size()) && safeThis->macroCells_[static_cast<size_t>(mIdx)]) {
            safeThis->macroCells_[static_cast<size_t>(mIdx)]->syncFromModel(
                mac, safeThis->mapMode_, safeThis->pendingMapParamIndex_ >= 0);
        }
        if (safeThis->onGroupModelChanged) safeThis->onGroupModelChanged(safeThis->model_);
    };
    popover->onClearAllRequested = [safeThis](int mIdx) {
        if (!safeThis || mIdx < 0 || mIdx >= static_cast<int>(safeThis->model_.macros.size())) return;
        auto& mac = safeThis->model_.macros[static_cast<size_t>(mIdx)];
        if (safeThis->onBeforeEdit) safeThis->onBeforeEdit("Clear Macro Mappings");
        mac.mappings.clear();
        if (safeThis->onAfterEdit) safeThis->onAfterEdit("Clear Macro Mappings");
        if (mIdx < static_cast<int>(safeThis->macroCells_.size()) && safeThis->macroCells_[static_cast<size_t>(mIdx)]) {
            safeThis->macroCells_[static_cast<size_t>(mIdx)]->syncFromModel(
                mac, safeThis->mapMode_, safeThis->pendingMapParamIndex_ >= 0);
        }
        if (safeThis->onGroupModelChanged) safeThis->onGroupModelChanged(safeThis->model_);
    };

    const auto screenBounds = anchor ? anchor->getScreenBounds() : getScreenBounds();
    juce::CallOutBox::launchAsynchronously(std::move(popover), screenBounds, nullptr);
}

void FxGroupSlot::randomizeMacros() {
    if (onBeforeEdit) onBeforeEdit("Randomize Group Macros");
    auto& rng = juce::Random::getSystemRandom();
    const int count = std::min(static_cast<int>(model_.macros.size()), std::clamp(model_.visibleMacroCount, 4, 16));
    for (int i = 0; i < count; ++i) {
        const float val = rng.nextFloat();
        dispatchMacroValue(i, val, false);
        if (i < static_cast<int>(macroCells_.size()) && macroCells_[static_cast<size_t>(i)]) {
            macroCells_[static_cast<size_t>(i)]->syncFromModel(
                model_.macros[static_cast<size_t>(i)], mapMode_, pendingMapParamIndex_ >= 0);
        }
    }
    if (onAfterEdit) onAfterEdit("Randomize Group Macros");
    if (onChainMutated) onChainMutated();
}

void FxGroupSlot::toggleMapMode(bool enabled) {
    mapMode_ = enabled;
    pendingMapSlotId_.clear();
    pendingMapParamIndex_ = -1;
    pendingMapParamName_.clear();

    if (mapMode_) {
        bool layoutNeedsUpdate = false;
        if (model_.devicesCollapsed) {
            model_.devicesCollapsed = false;
            devicesToggleBtn_.setToggleState(true, juce::dontSendNotification);
            layoutNeedsUpdate = true;
        }
        if (!model_.macrosVisible) {
            model_.macrosVisible = true;
            macrosToggleBtn_.setToggleState(true, juce::dontSendNotification);
            layoutNeedsUpdate = true;
        }
        if (layoutNeedsUpdate) {
            if (onGroupModelChanged) onGroupModelChanged(model_);
            resized();
            if (onLayoutChanged) onLayoutChanged();
        }
    }

    updateChildMapModeHighlight();
    for (int i = 0; i < static_cast<int>(macroCells_.size()); ++i) {
        if (macroCells_[static_cast<size_t>(i)]) {
            macroCells_[static_cast<size_t>(i)]->syncFromModel(
                model_.macros[static_cast<size_t>(i)], mapMode_, false);
        }
    }
}

int FxGroupSlot::getMacroPanelWidth() const {
    const int count = std::clamp(model_.visibleMacroCount, 4, 16);
    const int cols = std::max(2, (count + 1) / 2);
    return cols * 62 + 8;
}

int FxGroupSlot::getPreferredWidth() const {
    if (model_.stripFolded) return 34;
    int w = 10;
    if (model_.macrosVisible) {
        w += getMacroPanelWidth() + 6;
    }
    if (!model_.devicesCollapsed) {
        for (const auto& c : childSlots_) {
            if (c) w += c->getPreferredWidth() + 6;
        }
    }
    return std::max(210, w);
}

void FxGroupSlot::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(Palette::panelBg.darker(0.15f));
    g.fillRoundedRectangle(b, 5.0f);
    g.setColour(mapMode_ ? Palette::accentAmber : (model_.bypassed ? Palette::border.withAlpha(0.55f) : Palette::border));
    g.drawRoundedRectangle(b, 5.0f, mapMode_ ? 1.5f : 1.0f);

    if (model_.stripFolded) {
        auto topHdr = b.removeFromTop(46.0f);
        g.setColour(Palette::cardBg);
        g.fillRoundedRectangle(topHdr, 4.0f);

        const int textTop = 50;
        const int textBottom = getHeight() - 12;
        const int availLen = textBottom - textTop;
        if (availLen > 12) {
            g.saveState();
            const float cx = static_cast<float>(getWidth()) * 0.5f;
            const float cy = static_cast<float>(textTop + textBottom) * 0.5f;
            g.addTransform(juce::AffineTransform::rotation(-juce::MathConstants<float>::halfPi, cx, cy));
            g.setColour(model_.bypassed ? Palette::textMuted : Palette::accentTeal);
            g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
            const juce::Rectangle<float> rotRect(cx - static_cast<float>(availLen) * 0.5f, cy - 10.0f,
                                                 static_cast<float>(availLen), 20.0f);
            g.drawText(model_.name, rotRect, juce::Justification::centred, true);
            g.restoreState();
        }
        return;
    }

    auto hdr = b.removeFromTop(25.0f);
    g.setColour(Palette::cardBg);
    g.fillRoundedRectangle(hdr, 4.0f);

    if (model_.macrosVisible) {
        const int mpW = getMacroPanelWidth();
        const juce::Rectangle<float> macroBg(6.0f, 30.0f, static_cast<float>(mpW), static_cast<float>(getHeight() - 36));
        g.setColour(Palette::recessedBg.withAlpha(0.45f));
        g.fillRoundedRectangle(macroBg, 4.0f);
        g.setColour(Palette::border.withAlpha(0.6f));
        g.drawRoundedRectangle(macroBg, 4.0f, 1.0f);
    }
}

void FxGroupSlot::resized() {
    if (model_.stripFolded) {
        nameLabel_.setVisible(false);
        devicesToggleBtn_.setVisible(false);
        macrosToggleBtn_.setVisible(false);
        mapModeBtn_.setVisible(false);
        saveRackBtn_.setVisible(false);
        macroMinusBtn_.setVisible(false);
        macroPlusBtn_.setVisible(false);
        macroRandBtn_.setVisible(false);
        for (auto& mc : macroCells_) {
            if (mc) mc->setVisible(false);
        }
        for (auto& cs : childSlots_) {
            if (cs) cs->setVisible(false);
        }
        bypassBtn_.setBounds((getWidth() - 18) / 2, 4, 18, 18);
        foldStripBtn_.setBounds((getWidth() - 20) / 2, 24, 20, 18);
        return;
    }

    nameLabel_.setVisible(true);
    devicesToggleBtn_.setVisible(true);
    macrosToggleBtn_.setVisible(true);
    mapModeBtn_.setVisible(true);
    saveRackBtn_.setVisible(true);

    auto area = getLocalBounds().reduced(5);
    auto hdr = area.removeFromTop(22);
    bypassBtn_.setBounds(hdr.removeFromLeft(20).reduced(1));
    hdr.removeFromLeft(2);
    foldStripBtn_.setBounds(hdr.removeFromLeft(20).reduced(1));
    hdr.removeFromLeft(4);

    saveRackBtn_.setBounds(hdr.removeFromRight(22).reduced(1));
    hdr.removeFromRight(3);
    mapModeBtn_.setBounds(hdr.removeFromRight(34).reduced(1));
    hdr.removeFromRight(3);
    macrosToggleBtn_.setBounds(hdr.removeFromRight(24).reduced(1));
    hdr.removeFromRight(3);
    devicesToggleBtn_.setBounds(hdr.removeFromRight(26).reduced(1));
    hdr.removeFromRight(6);
    nameLabel_.setBounds(hdr);

    area.removeFromTop(5);

    if (model_.macrosVisible) {
        auto macroArea = area.removeFromLeft(getMacroPanelWidth()).reduced(3);
        auto subHdr = macroArea.removeFromTop(18);
        macroRandBtn_.setVisible(true);
        macroMinusBtn_.setVisible(true);
        macroPlusBtn_.setVisible(true);
        macroPlusBtn_.setBounds(subHdr.removeFromRight(20).reduced(1));
        macroMinusBtn_.setBounds(subHdr.removeFromRight(20).reduced(1));
        subHdr.removeFromRight(4);
        macroRandBtn_.setBounds(subHdr.removeFromLeft(42).reduced(1));

        macroArea.removeFromTop(2);
        const int count = static_cast<int>(macroCells_.size());
        const int cols = std::max(2, (count + 1) / 2);
        const int rows = 2;
        const int cw = std::max(1, macroArea.getWidth() / cols);
        const int ch = std::max(1, macroArea.getHeight() / rows);

        for (int i = 0; i < count; ++i) {
            auto& mc = macroCells_[static_cast<size_t>(i)];
            if (!mc) continue;
            mc->setVisible(true);
            const int r = i / cols;
            const int c = i % cols;
            mc->setBounds(macroArea.getX() + c * cw, macroArea.getY() + r * ch, cw, ch);
        }
        area.removeFromLeft(6);
    } else {
        macroMinusBtn_.setVisible(false);
        macroPlusBtn_.setVisible(false);
        macroRandBtn_.setVisible(false);
        for (auto& mc : macroCells_) {
            if (mc) mc->setVisible(false);
        }
    }

    if (!model_.devicesCollapsed) {
        int x = area.getX();
        const int y = area.getY();
        const int h = area.getHeight();
        for (auto& cs : childSlots_) {
            if (!cs) continue;
            cs->setVisible(true);
            const int w = cs->getPreferredWidth();
            cs->setBounds(x, y, w, h);
            x += w + 6;
        }
    } else {
        for (auto& cs : childSlots_) {
            if (cs) cs->setVisible(false);
        }
    }
}

void FxGroupSlot::showGroupContextMenu(juce::Point<int> screenPos) {
    juce::PopupMenu menu;
    menu.addItem(1, "Rename Group...");
    menu.addItem(2, model_.stripFolded ? "Unfold Group Strip" : "Fold Group Strip");
    menu.addItem(3, model_.devicesCollapsed ? "Show Group Devices" : "Hide Group Devices");
    menu.addItem(4, model_.macrosVisible ? "Hide Macro Knobs" : "Show Macro Knobs");
    menu.addSeparator();
    menu.addItem(5, "Save Group as FX Rack...");
    menu.addItem(6, "Ungroup");
    menu.addSeparator();
    menu.addItem(7, model_.bypassed ? "Enable Group" : "Bypass Group");

    juce::Component::SafePointer<FxGroupSlot> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ screenPos.x, screenPos.y, 1, 1 }),
        [safeThis](int res) {
            if (!safeThis) return;
            switch (res) {
                case 1:
                    if (safeThis->model_.stripFolded) {
                        safeThis->foldStripBtn_.triggerClick();
                    }
                    safeThis->nameLabel_.showEditor();
                    break;
                case 2:
                    safeThis->foldStripBtn_.triggerClick();
                    break;
                case 3:
                    safeThis->devicesToggleBtn_.triggerClick();
                    break;
                case 4:
                    safeThis->macrosToggleBtn_.triggerClick();
                    break;
                case 5:
                    if (safeThis->onSaveRackRequested) safeThis->onSaveRackRequested(safeThis->model_.id);
                    break;
                case 6:
                    if (safeThis->onUngroupRequested) safeThis->onUngroupRequested(safeThis->model_.id);
                    break;
                case 7:
                    safeThis->bypassBtn_.triggerClick();
                    break;
                default: break;
            }
        });
}

void FxGroupSlot::mouseDown(const juce::MouseEvent& e) {
    if (e.mods.isPopupMenu()) {
        showGroupContextMenu({ e.getScreenX(), e.getScreenY() });
    }
}

void FxGroupSlot::mouseDoubleClick(const juce::MouseEvent& e) {
    if ((model_.stripFolded || e.y <= 27) && e.mods.isLeftButtonDown()) {
        foldStripBtn_.triggerClick();
    }
}

void FxGroupSlot::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) {
    if (auto* vp = findParentComponentOfClass<juce::Viewport>()) {
        vp->mouseWheelMove(e.getEventRelativeTo(vp), wheel);
        return;
    }
    juce::Component::mouseWheelMove(e, wheel);
}

} // namespace angeldaw
