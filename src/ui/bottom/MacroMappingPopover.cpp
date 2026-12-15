#include "MacroMappingPopover.h"

#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>

namespace angeldaw {

class MacroMappingPopover::MappingRowComponent : public juce::Component {
public:
    MappingRowComponent(const MacroMapping& mapping,
                        const std::string& deviceName,
                        std::function<void(float, float)> onRangeChanged,
                        std::function<void()> onDelete)
        : onRangeChanged_(std::move(onRangeChanged)),
          onDelete_(std::move(onDelete)) {
        const juce::String dev = deviceName.empty() ? "Device" : juce::String(deviceName);
        const juce::String prm = mapping.paramName.empty()
            ? ("Param " + juce::String(mapping.paramIndex + 1))
            : juce::String(mapping.paramName);
        targetLabel_.setText(dev + "  •  " + prm, juce::dontSendNotification);
        targetLabel_.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        targetLabel_.setColour(juce::Label::textColourId, Palette::textPrimary);
        targetLabel_.setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(targetLabel_);

        auto setupSlider = [this](juce::Slider& s, float val) {
            s.setSliderStyle(juce::Slider::LinearHorizontal);
            s.setTextBoxStyle(juce::Slider::TextBoxRight, false, 40, 18);
            s.setRange(0.0, 100.0, 0.5);
            s.setTextValueSuffix("%");
            s.setValue(static_cast<double>(val * 100.0f), juce::dontSendNotification);
            s.setColour(juce::Slider::textBoxTextColourId, Palette::textPrimary);
            s.setColour(juce::Slider::textBoxBackgroundColourId, Palette::recessedBg);
            s.setColour(juce::Slider::textBoxOutlineColourId, Palette::border);
            addAndMakeVisible(s);
        };

        minTitle_.setText("Min", juce::dontSendNotification);
        minTitle_.setFont(juce::FontOptions(10.0f));
        minTitle_.setColour(juce::Label::textColourId, Palette::textMuted);
        addAndMakeVisible(minTitle_);
        setupSlider(minSlider_, mapping.minNormalized);

        maxTitle_.setText("Max", juce::dontSendNotification);
        maxTitle_.setFont(juce::FontOptions(10.0f));
        maxTitle_.setColour(juce::Label::textColourId, Palette::textMuted);
        addAndMakeVisible(maxTitle_);
        setupSlider(maxSlider_, mapping.maxNormalized);

        auto fireRange = [this]() {
            if (updating_ || !onRangeChanged_) return;
            const float mn = static_cast<float>(minSlider_.getValue() / 100.0);
            const float mx = static_cast<float>(maxSlider_.getValue() / 100.0);
            onRangeChanged_(mn, mx);
        };
        minSlider_.onValueChange = fireRange;
        maxSlider_.onValueChange = fireRange;

        invertBtn_.setTooltip("Invert Min / Max Range");
        invertBtn_.onClick = [this]() {
            updating_ = true;
            const double mn = minSlider_.getValue();
            const double mx = maxSlider_.getValue();
            minSlider_.setValue(mx, juce::dontSendNotification);
            maxSlider_.setValue(mn, juce::dontSendNotification);
            updating_ = false;
            if (onRangeChanged_) {
                onRangeChanged_(static_cast<float>(mx / 100.0), static_cast<float>(mn / 100.0));
            }
        };
        addAndMakeVisible(invertBtn_);

        deleteBtn_.setTooltip("Remove Mapping");
        deleteBtn_.setColour(juce::TextButton::textColourOffId, Palette::accentRed);
        deleteBtn_.onClick = [this]() {
            if (onDelete_) onDelete_();
        };
        addAndMakeVisible(deleteBtn_);
    }

    void paint(juce::Graphics& g) override {
        auto b = getLocalBounds().toFloat().reduced(1.0f);
        g.setColour(Palette::cardBg);
        g.fillRoundedRectangle(b, 4.0f);
        g.setColour(Palette::border);
        g.drawRoundedRectangle(b, 4.0f, 1.0f);
    }

    void resized() override {
        auto area = getLocalBounds().reduced(6, 4);
        auto topRow = area.removeFromTop(20);
        deleteBtn_.setBounds(topRow.removeFromRight(22).reduced(1));
        topRow.removeFromRight(4);
        invertBtn_.setBounds(topRow.removeFromRight(36).reduced(1));
        topRow.removeFromRight(4);
        targetLabel_.setBounds(topRow);

        area.removeFromTop(3);
        auto minRow = area.removeFromTop(18);
        minTitle_.setBounds(minRow.removeFromLeft(28));
        minSlider_.setBounds(minRow);

        area.removeFromTop(2);
        auto maxRow = area.removeFromTop(18);
        maxTitle_.setBounds(maxRow.removeFromLeft(28));
        maxSlider_.setBounds(maxRow);
    }

private:
    std::function<void(float, float)> onRangeChanged_;
    std::function<void()> onDelete_;
    bool updating_ = false;

    juce::Label targetLabel_;
    juce::Label minTitle_;
    juce::Slider minSlider_;
    juce::Label maxTitle_;
    juce::Slider maxSlider_;
    juce::TextButton invertBtn_{"Inv"};
    juce::TextButton deleteBtn_{"x"};
};

MacroMappingPopover::MacroMappingPopover(const MacroKnobModel& macro,
                                         int macroIndex,
                                         std::unordered_map<std::string, std::string> deviceNamesById)
    : macro_(macro),
      macroIndex_(macroIndex),
      deviceNamesById_(std::move(deviceNamesById)) {
    const juce::String mName = macro_.name.empty()
        ? ("Macro " + juce::String(macroIndex_ + 1))
        : juce::String(macro_.name);
    titleLabel_.setText("Mappings: " + mName, juce::dontSendNotification);
    titleLabel_.setFont(juce::FontOptions(12.5f, juce::Font::bold));
    titleLabel_.setColour(juce::Label::textColourId, Palette::textPrimary);
    addAndMakeVisible(titleLabel_);

    clearAllBtn_.setTooltip("Clear all mappings for this macro");
    clearAllBtn_.onClick = [this]() {
        macro_.mappings.clear();
        rebuildRows();
        if (onClearAllRequested) onClearAllRequested(macroIndex_);
    };
    addAndMakeVisible(clearAllBtn_);

    listViewport_.setViewedComponent(&listContainer_, false);
    listViewport_.setScrollBarsShown(true, false);
    addAndMakeVisible(listViewport_);

    rebuildRows();
    const int desiredH = std::clamp(52 + static_cast<int>(macro_.mappings.size()) * 68, 120, 340);
    setSize(340, desiredH);
}

MacroMappingPopover::~MacroMappingPopover() = default;

void MacroMappingPopover::rebuildRows() {
    rows_.clear();
    clearAllBtn_.setEnabled(!macro_.mappings.empty());

    juce::Component::SafePointer<MacroMappingPopover> safeThis(this);
    for (int i = 0; i < static_cast<int>(macro_.mappings.size()); ++i) {
        const auto& mp = macro_.mappings[static_cast<size_t>(i)];
        std::string devName;
        if (auto it = deviceNamesById_.find(mp.targetDeviceId); it != deviceNamesById_.end()) {
            devName = it->second;
        }
        auto row = std::make_unique<MappingRowComponent>(
            mp,
            devName,
            [safeThis, i](float mn, float mx) {
                if (!safeThis || i < 0 || i >= static_cast<int>(safeThis->macro_.mappings.size())) return;
                auto& m = safeThis->macro_.mappings[static_cast<size_t>(i)];
                m.minNormalized = mn;
                m.maxNormalized = mx;
                if (safeThis->onMappingRangeChanged) {
                    safeThis->onMappingRangeChanged(safeThis->macroIndex_, i, mn, mx);
                }
            },
            [safeThis, i]() {
                if (!safeThis || i < 0 || i >= static_cast<int>(safeThis->macro_.mappings.size())) return;
                safeThis->macro_.mappings.erase(safeThis->macro_.mappings.begin() + i);
                if (safeThis->onMappingDeleted) {
                    safeThis->onMappingDeleted(safeThis->macroIndex_, i);
                }
                safeThis->rebuildRows();
            });
        listContainer_.addAndMakeVisible(*row);
        rows_.push_back(std::move(row));
    }
    resized();
}

void MacroMappingPopover::paint(juce::Graphics& g) {
    g.fillAll(Palette::panelBg);
    if (rows_.empty()) {
        g.setColour(Palette::textMuted);
        g.setFont(juce::FontOptions(11.5f));
        g.drawFittedText("No mappings yet.\nEnable Map mode and click a parameter,\nor right-click a parameter -> Map to Macro.",
                           listViewport_.getBounds().reduced(12),
                           juce::Justification::centred, 3);
    }
}

void MacroMappingPopover::resized() {
    auto area = getLocalBounds().reduced(8);
    auto hdr = area.removeFromTop(24);
    clearAllBtn_.setBounds(hdr.removeFromRight(66).reduced(1));
    hdr.removeFromRight(6);
    titleLabel_.setBounds(hdr);
    area.removeFromTop(6);
    listViewport_.setBounds(area);

    const int rowH = 64;
    const int rowGap = 4;
    const int w = std::max(100, listViewport_.getMaximumVisibleWidth());
    int y = 0;
    for (auto& r : rows_) {
        r->setBounds(0, y, w, rowH);
        y += rowH + rowGap;
    }
    listContainer_.setSize(w, std::max(y, area.getHeight()));
}

} // namespace angeldaw
