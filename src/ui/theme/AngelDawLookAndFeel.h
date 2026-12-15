#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

namespace Palette {
    inline const juce::Colour canvasBg       { 0xff191C20 };
    inline const juce::Colour panelBg        { 0xff20242A };
    inline const juce::Colour cardBg         { 0xff282D35 };
    inline const juce::Colour recessedBg     { 0xff14171B };
    inline const juce::Colour border         { 0xff343A44 };
    inline const juce::Colour textPrimary    { 0xffE6E9EF };
    inline const juce::Colour textMuted      { 0xff8E96A4 };
    inline const juce::Colour accentAmber    { 0xffE09F3E };
    inline const juce::Colour accentTeal     { 0xff4EA8A1 };
    inline const juce::Colour accentRed      { 0xffD9534F };
    inline const juce::Colour accentGreen    { 0xff6FA86E };
}

namespace Typography {
    inline juce::FontOptions fontMicro(bool bold = false) {
        return juce::FontOptions(9.5f, bold ? juce::Font::bold : juce::Font::plain);
    }
    inline juce::FontOptions fontSmall(bool bold = false) {
        return juce::FontOptions(10.5f, bold ? juce::Font::bold : juce::Font::plain);
    }
    inline juce::FontOptions fontBody(bool bold = false) {
        return juce::FontOptions(11.5f, bold ? juce::Font::bold : juce::Font::plain);
    }
    inline juce::FontOptions fontHeader() {
        return juce::FontOptions(12.0f, juce::Font::bold);
    }
    inline juce::FontOptions fontTransport() {
        return juce::FontOptions(12.5f, juce::Font::bold);
    }
}

class AngelDawLookAndFeel : public juce::LookAndFeel_V4 {
public:
    AngelDawLookAndFeel();

    static juce::FontOptions fontMicro(bool bold = false) { return Typography::fontMicro(bold); }
    static juce::FontOptions fontSmall(bool bold = false) { return Typography::fontSmall(bold); }
    static juce::FontOptions fontBody(bool bold = false) { return Typography::fontBody(bold); }
    static juce::FontOptions fontHeader() { return Typography::fontHeader(); }
    static juce::FontOptions fontTransport() { return Typography::fontTransport(); }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPosProportional, float rotaryStartAngle,
                          float rotaryEndAngle, juce::Slider& slider) override;

    void drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float minSliderPos, float maxSliderPos,
                          juce::Slider::SliderStyle style, juce::Slider& slider) override;

    void drawButtonBackground(juce::Graphics& g, juce::Button& button,
                              const juce::Colour& backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override;

    void drawComboBox(juce::Graphics& g, int width, int height, bool isButtonDown,
                      int buttonX, int buttonY, int buttonW, int buttonH,
                      juce::ComboBox& box) override;
};

} // namespace angeldaw
