#include "OttMultibandUi.h"

#include <algorithm>

namespace angeldaw {

void OttMultibandPopOutView::BandMeterBar::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat();
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(b, 4.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(b.reduced(0.5f), 4.0f, 1.0f);

    const float targetUp = std::clamp(device_.getBandUpBoostDb(bandIdx_), 0.0f, 24.0f);
    const float targetDown = std::clamp(device_.getBandDownCutDb(bandIdx_), 0.0f, 24.0f);
    smoothUp_ = (targetUp > smoothUp_) ? targetUp : (smoothUp_ * 0.85f + targetUp * 0.15f);
    smoothDown_ = (targetDown > smoothDown_) ? targetDown : (smoothDown_ * 0.85f + targetDown * 0.15f);

    auto inner = b.reduced(3.0f);
    const float midY = inner.getCentreY();

    // Center zero line
    g.setColour(Palette::border);
    g.drawHorizontalLine(juce::roundToInt(midY), inner.getX(), inner.getRight());

    const float halfH = inner.getHeight() * 0.5f - 2.0f;

    // Teal upward-boost bar (grows UP from center)
    const float upNorm = std::clamp(smoothUp_ / 24.0f, 0.0f, 1.0f);
    if (upNorm > 0.01f) {
        const float h = halfH * upNorm;
        g.setColour(Palette::accentTeal);
        g.fillRoundedRectangle(inner.getX() + 2.0f, midY - h - 1.0f, inner.getWidth() - 4.0f, h, 2.0f);
    }

    // Amber downward-cut bar (grows DOWN from center)
    const float downNorm = std::clamp(smoothDown_ / 24.0f, 0.0f, 1.0f);
    if (downNorm > 0.01f) {
        const float h = halfH * downNorm;
        g.setColour(Palette::accentAmber);
        g.fillRoundedRectangle(inner.getX() + 2.0f, midY + 1.0f, inner.getWidth() - 4.0f, h, 2.0f);
    }

    // Readouts
    g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    g.setColour(Palette::accentTeal);
    g.drawText("+" + juce::String(smoothUp_, 1), inner.removeFromTop(12.0f), juce::Justification::centred, false);
    g.setColour(Palette::accentAmber);
    g.drawText("-" + juce::String(smoothDown_, 1), b.reduced(3.0f).removeFromBottom(12.0f), juce::Justification::centred, false);
}

OttMultibandPopOutView::OttMultibandPopOutView(std::shared_ptr<OttMultibandDevice> device)
    : device_(std::move(device)) {
    auto& apvts = device_->getApvts();

    struct ColSpec {
        int bandIdx;
        const char* label;
        const char* prefix;
    };
    // Ordered HIGH | MID | LOW
    const std::array<ColSpec, 3> specs = {{
        {OttMultibandDevice::High, "HIGH", "high"},
        {OttMultibandDevice::Mid, "MID", "mid"},
        {OttMultibandDevice::Low, "LOW", "low"}
    }};

    for (size_t i = 0; i < 3; ++i) {
        auto& col = columns_[i];
        const auto& s = specs[i];
        col.title.setText(s.label, juce::dontSendNotification);
        col.title.setJustificationType(juce::Justification::centred);
        col.title.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        col.title.setColour(juce::Label::textColourId, Palette::accentTeal);
        addAndMakeVisible(col.title);

        col.meter = std::make_unique<BandMeterBar>(*device_, s.bandIdx);
        addAndMakeVisible(*col.meter);

        const juce::String pfx(s.prefix);
        col.upThresh = std::make_unique<NativeRotaryKnob>(apvts, pfx + "_up_thresh", "UP THR", Palette::accentTeal);
        col.downThresh = std::make_unique<NativeRotaryKnob>(apvts, pfx + "_down_thresh", "DN THR", Palette::accentAmber);
        col.gain = std::make_unique<NativeRotaryKnob>(apvts, pfx + "_gain", "GAIN", Palette::textPrimary);
        col.solo = std::make_unique<NativeParamToggle>(apvts, pfx + "_solo", "S", Palette::accentAmber);
        col.mute = std::make_unique<NativeParamToggle>(apvts, pfx + "_mute", "M", Palette::accentRed);

        addAndMakeVisible(*col.upThresh);
        addAndMakeVisible(*col.downThresh);
        addAndMakeVisible(*col.gain);
        addAndMakeVisible(*col.solo);
        addAndMakeVisible(*col.mute);
    }

    depthKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "depth", "DEPTH", Palette::accentTeal);
    timeKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "time", "TIME", Palette::accentTeal);
    upAmtKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "up_amount", "UP AMT", Palette::accentTeal);
    downAmtKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "down_amount", "DN AMT", Palette::accentAmber);
    xoverLowMidKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "xover_low_mid", "LOW/MID", Palette::textMuted);
    xoverMidHighKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "xover_mid_high", "MID/HI", Palette::textMuted);
    inGainKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "in_gain", "IN GAIN", Palette::textPrimary);
    outGainKnob_ = std::make_unique<NativeRotaryKnob>(apvts, "out_gain", "OUT GAIN", Palette::accentTeal);

    for (auto* k : {depthKnob_.get(), timeKnob_.get(), upAmtKnob_.get(), downAmtKnob_.get(),
                    xoverLowMidKnob_.get(), xoverMidHighKnob_.get(), inGainKnob_.get(), outGainKnob_.get()}) {
        addAndMakeVisible(*k);
    }

    setSize(660, 360);
    startTimerHz(30);
}

OttMultibandPopOutView::~OttMultibandPopOutView() {
    stopTimer();
}

void OttMultibandPopOutView::timerCallback() {
    for (auto& col : columns_) {
        if (col.meter) col.meter->repaint();
    }
}

void OttMultibandPopOutView::paint(juce::Graphics& g) {
    drawNativeCard(g, getLocalBounds().toFloat().reduced(2.0f), "OTT MULTIBAND (LR4)", Palette::accentTeal);
}

void OttMultibandPopOutView::resized() {
    auto b = getLocalBounds().reduced(10);
    b.removeFromTop(18);

    // Bottom row: 8 global/crossover knobs
    auto macroRow = b.removeFromBottom(84);
    const int mkW = macroRow.getWidth() / 8;
    depthKnob_->setBounds(macroRow.removeFromLeft(mkW));
    timeKnob_->setBounds(macroRow.removeFromLeft(mkW));
    upAmtKnob_->setBounds(macroRow.removeFromLeft(mkW));
    downAmtKnob_->setBounds(macroRow.removeFromLeft(mkW));
    xoverLowMidKnob_->setBounds(macroRow.removeFromLeft(mkW));
    xoverMidHighKnob_->setBounds(macroRow.removeFromLeft(mkW));
    inGainKnob_->setBounds(macroRow.removeFromLeft(mkW));
    outGainKnob_->setBounds(macroRow);

    b.removeFromBottom(8);

    // 3 vertical band columns: HIGH | MID | LOW
    const int colW = (b.getWidth() - 16) / 3;
    for (size_t i = 0; i < 3; ++i) {
        auto colArea = b.removeFromLeft(colW);
        if (i < 2) b.removeFromLeft(8);

        auto& col = columns_[i];
        auto hdr = colArea.removeFromTop(20);
        col.mute->setBounds(hdr.removeFromRight(24));
        hdr.removeFromRight(3);
        col.solo->setBounds(hdr.removeFromRight(24));
        col.title.setBounds(hdr);

        colArea.removeFromTop(4);
        auto meterArea = colArea.removeFromLeft(44);
        col.meter->setBounds(meterArea);
        colArea.removeFromLeft(6);

        // Stack 3 knobs or 2+1 in remaining space
        auto topKnobs = colArea.removeFromTop(colArea.getHeight() / 2);
        col.upThresh->setBounds(topKnobs.removeFromLeft(topKnobs.getWidth() / 2));
        col.downThresh->setBounds(topKnobs);
        col.gain->setBounds(colArea.withSizeKeepingCentre(74, colArea.getHeight()));
    }
}

void OttMultibandStripViz::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat();
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(b, 3.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(b.reduced(0.5f), 3.0f, 1.0f);

    auto inner = b.reduced(4.0f);
    const float midY = inner.getCentreY();
    g.setColour(Palette::border.withAlpha(0.5f));
    g.drawHorizontalLine(juce::roundToInt(midY), inner.getX(), inner.getRight());

    const float colW = inner.getWidth() / 3.0f;
    const float halfH = inner.getHeight() * 0.5f - 1.0f;

    // Draw LOW, MID, HIGH or HIGH, MID, LOW compact bars
    const int bands[3] = {OttMultibandDevice::Low, OttMultibandDevice::Mid, OttMultibandDevice::High};
    for (int i = 0; i < 3; ++i) {
        const float x = inner.getX() + static_cast<float>(i) * colW + 3.0f;
        const float w = colW - 6.0f;
        const float upNorm = std::clamp(device_.getBandUpBoostDb(bands[i]) / 24.0f, 0.0f, 1.0f);
        const float dnNorm = std::clamp(device_.getBandDownCutDb(bands[i]) / 24.0f, 0.0f, 1.0f);

        if (upNorm > 0.01f) {
            const float h = halfH * upNorm;
            g.setColour(Palette::accentTeal);
            g.fillRoundedRectangle(x, midY - h, w, h, 1.5f);
        }
        if (dnNorm > 0.01f) {
            const float h = halfH * dnNorm;
            g.setColour(Palette::accentAmber);
            g.fillRoundedRectangle(x, midY, w, h, 1.5f);
        }
    }
}

} // namespace angeldaw
