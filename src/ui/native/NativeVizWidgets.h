#pragma once

#include "../../audio/native/NativeDeviceBase.h"
#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

/**
 * Reusable dark-slate rotary knob bound to APVTS.
 */
class NativeRotaryKnob : public juce::Component {
public:
    NativeRotaryKnob(juce::AudioProcessorValueTreeState& apvts,
                     const juce::String& paramId,
                     const juce::String& title,
                     juce::Colour accent = Palette::accentTeal)
        : accent_(accent) {
        slider_.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider_.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 60, 15);
        slider_.setMouseDragSensitivity(175);
        slider_.setPopupDisplayEnabled(true, false, nullptr);
        slider_.setColour(juce::Slider::rotarySliderFillColourId, accent_);
        slider_.setColour(juce::Slider::rotarySliderOutlineColourId, Palette::border);
        slider_.setColour(juce::Slider::thumbColourId, accent_.brighter(0.25f));
        slider_.setColour(juce::Slider::textBoxTextColourId, Palette::textPrimary);
        slider_.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        slider_.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        slider_.setTooltip(title + " (Double-click to reset)");
        addAndMakeVisible(slider_);

        label_.setText(title, juce::dontSendNotification);
        label_.setJustificationType(juce::Justification::centred);
        label_.setFont(juce::FontOptions(10.5f, juce::Font::bold));
        label_.setColour(juce::Label::textColourId, Palette::textMuted);
        addAndMakeVisible(label_);

        if (auto* param = apvts.getParameter(paramId)) {
            attachment_ = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
                apvts, paramId, slider_);
            slider_.setDoubleClickReturnValue(true, static_cast<double>(param->convertFrom0to1(param->getDefaultValue())));
        }
    }

    void setAccentColour(juce::Colour c) {
        accent_ = c;
        slider_.setColour(juce::Slider::rotarySliderFillColourId, accent_);
        slider_.setColour(juce::Slider::thumbColourId, accent_.brighter(0.25f));
        repaint();
    }

    void resized() override {
        auto b = getLocalBounds();
        const int labelH = (b.getHeight() < 64) ? 12 : 14;
        const int boxH = (b.getHeight() < 64) ? 12 : 14;
        slider_.setTextBoxStyle(juce::Slider::TextBoxBelow, false, std::min(58, std::max(38, b.getWidth() - 4)), boxH);
        label_.setBounds(b.removeFromTop(labelH));
        slider_.setBounds(b);
    }

    juce::Slider& getSlider() noexcept { return slider_; }

private:
    juce::Colour accent_;
    juce::Slider slider_;
    juce::Label label_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment_;
};

/**
 * Reusable dark-slate toggle pill bound to APVTS.
 */
class NativeParamToggle : public juce::ToggleButton {
public:
    NativeParamToggle(juce::AudioProcessorValueTreeState& apvts,
                      const juce::String& paramId,
                      const juce::String& title,
                      juce::Colour accent = Palette::accentTeal)
        : juce::ToggleButton(title), accent_(accent) {
        setTooltip(title);
        setColour(juce::ToggleButton::textColourId, Palette::textPrimary);
        setColour(juce::ToggleButton::tickColourId, accent_);
        if (apvts.getParameter(paramId) != nullptr) {
            attachment_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
                apvts, paramId, *this);
        }
    }

    void paintButton(juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool) override {
        auto b = getLocalBounds().toFloat().reduced(1.0f);
        const bool on = getToggleState();
        g.setColour(on ? accent_.withAlpha(0.24f) : Palette::recessedBg);
        g.fillRoundedRectangle(b, 4.0f);
        g.setColour(on ? accent_ : (shouldDrawButtonAsHighlighted ? Palette::textMuted : Palette::border));
        g.drawRoundedRectangle(b, 4.0f, 1.0f);

        g.setColour(on ? Palette::textPrimary : Palette::textMuted);
        g.setFont(juce::FontOptions(11.0f, on ? juce::Font::bold : juce::Font::plain));
        g.drawText(getButtonText(), b, juce::Justification::centred, true);
    }

private:
    juce::Colour accent_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment_;
};

/**
 * Reusable dark-slate combo box bound to APVTS.
 */
class NativeParamCombo : public juce::Component {
public:
    NativeParamCombo(juce::AudioProcessorValueTreeState& apvts,
                     const juce::String& paramId,
                     const juce::String& title) {
        label_.setText(title, juce::dontSendNotification);
        label_.setFont(juce::FontOptions(10.0f, juce::Font::bold));
        label_.setColour(juce::Label::textColourId, Palette::textMuted);
        addAndMakeVisible(label_);

        if (auto* p = dynamic_cast<juce::AudioParameterChoice*>(apvts.getParameter(paramId))) {
            int idx = 1;
            for (const auto& c : p->choices) {
                combo_.addItem(c, idx++);
            }
        }
        combo_.setTooltip(title);
        addAndMakeVisible(combo_);

        if (apvts.getParameter(paramId) != nullptr) {
            attachment_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
                apvts, paramId, combo_);
        }
    }

    void resized() override {
        auto b = getLocalBounds();
        label_.setBounds(b.removeFromTop(13));
        combo_.setBounds(b);
    }

    juce::ComboBox& getComboBox() noexcept { return combo_; }

private:
    juce::Label label_;
    juce::ComboBox combo_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment_;
};

/**
 * Reusable dark-slate Gain Reduction meter bar.
 */
class NativeGrMeter : public juce::Component {
public:
    explicit NativeGrMeter(juce::Colour accent = Palette::accentAmber) : accent_(accent) {}

    void setGainReductionDb(float grDb) noexcept {
        const float target = std::clamp(grDb, 0.0f, 24.0f);
        displayedGr_ = (target > displayedGr_) ? target : (displayedGr_ * 0.85f + target * 0.15f);
        repaint();
    }

    void paint(juce::Graphics& g) override {
        auto b = getLocalBounds().toFloat();
        g.setColour(Palette::recessedBg);
        g.fillRoundedRectangle(b, 3.0f);
        g.setColour(Palette::border);
        g.drawRoundedRectangle(b.reduced(0.5f), 3.0f, 1.0f);

        const float norm = std::clamp(displayedGr_ / 24.0f, 0.0f, 1.0f);
        if (norm > 0.005f) {
            auto inner = b.reduced(2.0f);
            const float fillH = inner.getHeight() * norm;
            g.setColour(accent_);
            g.fillRoundedRectangle(inner.getX(), inner.getY(), inner.getWidth(), fillH, 2.0f);
        }
    }

private:
    juce::Colour accent_;
    float displayedGr_ = 0.0f;
};

/**
 * Reusable dark-slate Oscilloscope / Waveform canvas.
 */
class NativeOscilloscope : public juce::Component {
public:
    explicit NativeOscilloscope(juce::Colour traceColour = Palette::accentTeal)
        : traceColour_(traceColour) {}

    void setSamples(const float* samples, int count) {
        samples_.assign(samples, samples + std::max(0, count));
        repaint();
    }

    void paint(juce::Graphics& g) override {
        auto b = getLocalBounds().toFloat();
        g.setColour(Palette::recessedBg);
        g.fillRoundedRectangle(b, 4.0f);
        g.setColour(Palette::border);
        g.drawRoundedRectangle(b.reduced(0.5f), 4.0f, 1.0f);

        const float midY = b.getCentreY();
        g.setColour(Palette::border.withAlpha(0.45f));
        g.drawHorizontalLine(juce::roundToInt(midY), b.getX() + 2.0f, b.getRight() - 2.0f);

        if (samples_.size() < 2) return;
        juce::Path p;
        const float w = b.getWidth() - 4.0f;
        const float h = (b.getHeight() - 6.0f) * 0.45f;
        for (size_t i = 0; i < samples_.size(); ++i) {
            const float x = b.getX() + 2.0f + (static_cast<float>(i) / static_cast<float>(samples_.size() - 1)) * w;
            const float y = midY - std::clamp(samples_[i], -1.2f, 1.2f) * h;
            if (i == 0) p.startNewSubPath(x, y);
            else p.lineTo(x, y);
        }
        g.setColour(traceColour_);
        g.strokePath(p, juce::PathStrokeType(1.5f));
    }

private:
    juce::Colour traceColour_;
    std::vector<float> samples_;
};

/**
 * Reusable 4096-pt FFT Spectrum analyzer canvas for EQ / Distortion / Filter UIs.
 */
class NativeFftCanvas : public juce::Component {
public:
    static constexpr int kFftOrder = 12; // 4096
    static constexpr int kFftSize = 1 << kFftOrder;

    NativeFftCanvas() : fft_(kFftOrder), window_(kFftSize, juce::dsp::WindowingFunction<float>::hann) {
        fftData_.fill(0.0f);
        smoothedBins_.fill(-90.0f);
    }

    void updateFromDevice(const NativeDeviceBase& device) {
        std::array<float, kFftSize> timeDomain{};
        const int copied = device.copyFftSamples(timeDomain.data(), kFftSize);
        if (copied <= 0) return;

        window_.multiplyWithWindowingTable(timeDomain.data(), kFftSize);
        fftData_.fill(0.0f);
        std::copy(timeDomain.begin(), timeDomain.end(), fftData_.begin());
        fft_.performFrequencyOnlyForwardTransform(fftData_.data());

        const float scale = 1.0f / static_cast<float>(kFftSize);
        for (int i = 0; i < kFftSize / 2; ++i) {
            const float mag = fftData_[static_cast<size_t>(i)] * scale;
            const float db = juce::Decibels::gainToDecibels(mag, -90.0f);
            smoothedBins_[static_cast<size_t>(i)] = 0.72f * smoothedBins_[static_cast<size_t>(i)] + 0.28f * db;
        }
        sampleRate_ = device.getPreparedSampleRate();
    }

    void drawSpectrum(juce::Graphics& g, juce::Rectangle<float> bounds, juce::Colour colour) const {
        if (sampleRate_ <= 0.0) return;
        juce::Path p;
        const float minFreq = 20.0f;
        const float maxFreq = 20000.0f;
        const float logMin = std::log10(minFreq);
        const float logMax = std::log10(maxFreq);

        const int numPts = 128;
        bool started = false;
        for (int i = 0; i < numPts; ++i) {
            const float normX = static_cast<float>(i) / static_cast<float>(numPts - 1);
            const float freq = std::pow(10.0f, logMin + normX * (logMax - logMin));
            const int bin = std::clamp(static_cast<int>(freq * kFftSize / sampleRate_), 1, kFftSize / 2 - 1);
            const float db = smoothedBins_[static_cast<size_t>(bin)];
            const float normY = std::clamp((db + 90.0f) / 90.0f, 0.0f, 1.0f);
            const float x = bounds.getX() + normX * bounds.getWidth();
            const float y = bounds.getBottom() - normY * bounds.getHeight();
            if (!started) {
                p.startNewSubPath(x, y);
                started = true;
            } else {
                p.lineTo(x, y);
            }
        }
        g.setColour(colour.withAlpha(0.7f));
        g.strokePath(p, juce::PathStrokeType(1.25f));
    }

    void paint(juce::Graphics& g) override {
        auto b = getLocalBounds().toFloat();
        g.setColour(Palette::recessedBg);
        g.fillRoundedRectangle(b, 4.0f);
        drawSpectrum(g, b.reduced(2.0f), Palette::accentTeal);
    }

private:
    juce::dsp::FFT fft_;
    juce::dsp::WindowingFunction<float> window_;
    std::array<float, kFftSize * 2> fftData_{};
    std::array<float, kFftSize / 2> smoothedBins_{};
    double sampleRate_ = 44100.0;
};

/**
 * Recessed dark-slate card container used in Native Pop-Out UIs.
 */
inline void drawNativeCard(juce::Graphics& g, juce::Rectangle<float> bounds, const juce::String& title,
                           juce::Colour accent = Palette::accentTeal) {
    g.setColour(Palette::cardBg);
    g.fillRoundedRectangle(bounds, 5.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 5.0f, 1.0f);

    if (title.isNotEmpty()) {
        auto header = bounds.reduced(8.0f, 4.0f).removeFromTop(16.0f);
        g.setColour(accent);
        g.fillRect(header.getX(), header.getY() + 3.0f, 2.5f, 10.0f);
        g.setColour(Palette::textMuted);
        g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
        g.drawText(title, header.withTrimmedLeft(7.0f), juce::Justification::centredLeft, true);
    }
}

} // namespace angeldaw
