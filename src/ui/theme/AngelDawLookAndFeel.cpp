#include "AngelDawLookAndFeel.h"

namespace angeldaw {

AngelDawLookAndFeel::AngelDawLookAndFeel() {
    setColour(juce::ResizableWindow::backgroundColourId, Palette::canvasBg);
    setColour(juce::TextButton::buttonColourId, Palette::cardBg);
    setColour(juce::TextButton::buttonOnColourId, Palette::accentAmber);
    setColour(juce::TextButton::textColourOffId, Palette::textPrimary);
    setColour(juce::TextButton::textColourOnId, Palette::recessedBg);
    setColour(juce::ComboBox::backgroundColourId, Palette::recessedBg);
    setColour(juce::ComboBox::outlineColourId, Palette::border);
    setColour(juce::ComboBox::textColourId, Palette::textPrimary);
    setColour(juce::Label::textColourId, Palette::textPrimary);
    setColour(juce::PopupMenu::backgroundColourId, Palette::panelBg);
    setColour(juce::PopupMenu::textColourId, Palette::textPrimary);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, Palette::cardBg);
    setColour(juce::ScrollBar::thumbColourId, Palette::border);
    setColour(juce::Slider::textBoxTextColourId, Palette::textPrimary);
    setColour(juce::Slider::textBoxBackgroundColourId, Palette::recessedBg);
    setColour(juce::Slider::textBoxOutlineColourId, Palette::border);
    setColour(juce::Slider::textBoxHighlightColourId, Palette::accentTeal.withAlpha(0.35f));
    setColour(juce::TextEditor::backgroundColourId, Palette::recessedBg);
    setColour(juce::TextEditor::textColourId, Palette::textPrimary);
    setColour(juce::TextEditor::outlineColourId, Palette::border);
    setColour(juce::TextEditor::focusedOutlineColourId, Palette::accentTeal);
    setColour(juce::TooltipWindow::backgroundColourId, Palette::panelBg);
    setColour(juce::TooltipWindow::textColourId, Palette::textPrimary);
    setColour(juce::TooltipWindow::outlineColourId, Palette::border);
    setColour(juce::ToggleButton::textColourId, Palette::textPrimary);
    setColour(juce::ToggleButton::tickColourId, Palette::accentTeal);
    setColour(juce::ToggleButton::tickDisabledColourId, Palette::textMuted);
}

void AngelDawLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                                           float sliderPos, float rotaryStartAngle,
                                           float rotaryEndAngle, juce::Slider& slider) {
    const float radius = std::max(8.0f, static_cast<float>(juce::jmin(width, height)) * 0.5f - 3.0f);
    const float cx = static_cast<float>(x) + static_cast<float>(width) * 0.5f;
    const float cy = static_cast<float>(y) + static_cast<float>(height) * 0.5f;
    const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);
    const bool isHoverOrDrag = slider.isMouseOverOrDragging();
    const bool isEnabled = slider.isEnabled();

    const auto fillCol = slider.isColourSpecified(juce::Slider::rotarySliderFillColourId)
                             ? slider.findColour(juce::Slider::rotarySliderFillColourId)
                             : Palette::accentTeal;
    const auto activeCol = isEnabled ? (isHoverOrDrag ? fillCol.brighter(0.22f) : fillCol) : Palette::textMuted.withAlpha(0.35f);

    // Subtle hover/drag halo for unmistakable tactile feedback
    if (isHoverOrDrag && isEnabled) {
        g.setColour(fillCol.withAlpha(0.18f));
        g.fillEllipse(cx - radius - 2.0f, cy - radius - 2.0f, (radius + 2.0f) * 2.0f, (radius + 2.0f) * 2.0f);
    }

    // Knob body
    g.setColour(isHoverOrDrag ? Palette::recessedBg.brighter(0.08f) : Palette::recessedBg);
    g.fillEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
    g.setColour(isHoverOrDrag ? activeCol.withAlpha(0.75f) : Palette::border);
    g.drawEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f, isHoverOrDrag ? 1.5f : 1.1f);

    // Background 270-deg range track
    const float arcR = std::max(4.0f, radius - 2.2f);
    const float strokeW = std::clamp(radius * 0.13f, 2.0f, 3.2f);
    juce::Path bgArc;
    bgArc.addCentredArc(cx, cy, arcR, arcR, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
    g.setColour(Palette::border.withAlpha(0.55f));
    g.strokePath(bgArc, juce::PathStrokeType(strokeW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Active value arc
    juce::Path arc;
    arc.addCentredArc(cx, cy, arcR, arcR, 0.0f, rotaryStartAngle, angle, true);
    g.setColour(activeCol);
    g.strokePath(arc, juce::PathStrokeType(strokeW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Pointer indicator
    const float ptrW = std::clamp(radius * 0.11f, 2.0f, 3.0f);
    juce::Path pointer;
    pointer.addRoundedRectangle(-ptrW * 0.5f, -radius + 2.5f, ptrW, radius * 0.48f, 1.0f);
    pointer.applyTransform(juce::AffineTransform::rotation(angle).translated(cx, cy));
    g.setColour(isHoverOrDrag ? juce::Colours::white : Palette::textPrimary);
    g.fillPath(pointer);
}

void AngelDawLookAndFeel::drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                                           float sliderPos, float, float,
                                           juce::Slider::SliderStyle style, juce::Slider& slider) {
    const auto trackCol = slider.isColourSpecified(juce::Slider::trackColourId)
                              ? slider.findColour(juce::Slider::trackColourId)
                              : Palette::accentTeal;
    const auto thumbIndicatorCol = slider.isColourSpecified(juce::Slider::thumbColourId)
                                       ? slider.findColour(juce::Slider::thumbColourId)
                                       : Palette::accentTeal;

    if (style == juce::Slider::LinearVertical) {
        const float trackX = static_cast<float>(x) + static_cast<float>(width) * 0.5f - 2.0f;
        g.setColour(Palette::recessedBg);
        g.fillRoundedRectangle(trackX, static_cast<float>(y), 4.0f, static_cast<float>(height), 2.0f);

        g.setColour(trackCol);
        g.fillRoundedRectangle(trackX, sliderPos, 4.0f, static_cast<float>(y + height) - sliderPos, 2.0f);

        const float capW = juce::jlimit(12.0f, 26.0f, static_cast<float>(width) - 2.0f);
        const float capX = static_cast<float>(x) + (static_cast<float>(width) - capW) * 0.5f;
        const float capY = juce::jlimit(static_cast<float>(y), static_cast<float>(y + height) - 12.0f, sliderPos - 6.0f);
        const juce::Rectangle<float> cap(capX, capY, capW, 12.0f);

        juce::ColourGradient grad(Palette::cardBg.brighter(0.16f), cap.getX(), cap.getY(),
                                  Palette::recessedBg.brighter(0.06f), cap.getX(), cap.getBottom(), false);
        g.setGradientFill(grad);
        g.fillRoundedRectangle(cap, 2.5f);
        g.setColour(Palette::border.brighter(0.22f));
        g.drawRoundedRectangle(cap, 2.5f, 1.0f);

        g.setColour(thumbIndicatorCol);
        g.fillRect(cap.getX() + 2.5f, cap.getCentreY() - 0.75f, cap.getWidth() - 5.0f, 1.5f);
    } else {
        const float trackY = static_cast<float>(y) + static_cast<float>(height) * 0.5f - 2.0f;
        g.setColour(Palette::recessedBg);
        g.fillRoundedRectangle(static_cast<float>(x), trackY, static_cast<float>(width), 4.0f, 2.0f);

        g.setColour(trackCol);
        g.fillRoundedRectangle(static_cast<float>(x), trackY,
                               juce::jmax(0.0f, sliderPos - static_cast<float>(x)), 4.0f, 2.0f);

        const float capH = juce::jlimit(10.0f, 16.0f, static_cast<float>(height) - 2.0f);
        const float capX = juce::jlimit(static_cast<float>(x), static_cast<float>(x + width) - 10.0f, sliderPos - 5.0f);
        const float capY = static_cast<float>(y) + (static_cast<float>(height) - capH) * 0.5f;
        const juce::Rectangle<float> cap(capX, capY, 10.0f, capH);

        juce::ColourGradient grad(Palette::cardBg.brighter(0.16f), cap.getX(), cap.getY(),
                                  Palette::recessedBg.brighter(0.06f), cap.getX(), cap.getBottom(), false);
        g.setGradientFill(grad);
        g.fillRoundedRectangle(cap, 2.5f);
        g.setColour(Palette::border.brighter(0.22f));
        g.drawRoundedRectangle(cap, 2.5f, 1.0f);

        g.setColour(thumbIndicatorCol);
        g.fillRect(cap.getCentreX() - 0.75f, cap.getY() + 2.5f, 1.5f, cap.getHeight() - 5.0f);
    }
}

void AngelDawLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& button,
                                               const juce::Colour& backgroundColour,
                                               bool isHighlighted, bool isDown) {
    auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
    auto col = backgroundColour;
    if (button.getToggleState()) {
        const auto onCol = button.findColour(juce::TextButton::buttonOnColourId);
        col = onCol.isOpaque() ? onCol : Palette::accentAmber;
    }
    if (isDown) col = col.brighter(0.15f);
    else if (isHighlighted) col = col.brighter(0.08f);

    if (!button.isEnabled()) col = col.withAlpha(0.45f);

    g.setColour(col);
    g.fillRoundedRectangle(bounds, 3.0f);
    g.setColour(button.getToggleState() ? col.brighter(0.22f) : Palette::border);
    g.drawRoundedRectangle(bounds, 3.0f, 1.0f);
}

void AngelDawLookAndFeel::drawComboBox(juce::Graphics& g, int width, int height, bool,
                                       int buttonX, int buttonY, int buttonW, int buttonH,
                                       juce::ComboBox& box) {
    const auto bounds = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)).reduced(0.5f);
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(bounds, 3.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(bounds, 3.0f, 1.0f);

    const float cx = static_cast<float>(buttonX) + static_cast<float>(buttonW) * 0.5f;
    const float cy = static_cast<float>(buttonY) + static_cast<float>(buttonH) * 0.5f;
    juce::Path chevron;
    chevron.startNewSubPath(cx - 3.5f, cy - 1.5f);
    chevron.lineTo(cx, cy + 2.5f);
    chevron.lineTo(cx + 3.5f, cy - 1.5f);
    g.setColour(box.isEnabled() ? Palette::textMuted : Palette::textMuted.withAlpha(0.4f));
    g.strokePath(chevron, juce::PathStrokeType(1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

} // namespace angeldaw
