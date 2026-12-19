#include "ExtendedFxUis.h"
#include "../theme/AngelDawLookAndFeel.h"

#include <array>
#include <cmath>

namespace angeldaw {

namespace {
constexpr float kTwoPi = 6.28318530717958647692f;

void drawVizFrame(juce::Graphics& g, juce::Rectangle<float> area) {
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(area, 5.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(area, 5.0f, 1.0f);
}

inline float readParam(NativeDeviceBase& dev, const char* id, float fallback) noexcept {
    if (auto* p = dev.getApvts().getRawParameterValue(id)) return p->load();
    return fallback;
}

void drawWaveformTrace(juce::Graphics& g, juce::Rectangle<float> area, NativeDeviceBase& dev, juce::Colour col) {
    std::array<float, 128> samples{};
    dev.copyScopeSamples(samples.data(), static_cast<int>(samples.size()));
    juce::Path p;
    const float midY = area.getCentreY();
    const float amp = area.getHeight() * 0.40f;
    for (size_t i = 0; i < samples.size(); ++i) {
        const float x = area.getX() + 4.0f + (area.getWidth() - 8.0f) * (static_cast<float>(i) / 127.0f);
        const float y = midY - std::clamp(samples[i], -1.0f, 1.0f) * amp;
        if (i == 0) p.startNewSubPath(x, y);
        else p.lineTo(x, y);
    }
    g.setColour(col);
    g.strokePath(p, juce::PathStrokeType(1.6f));
}
} // namespace

ExtendedFxPopOutView::ExtendedFxPopOutView(std::shared_ptr<NativeDeviceBase> device, ExtendedFxVizKind kind)
    : device_(std::move(device)), kind_(kind) {
    if (device_) {
        auto& apvts = device_->getApvts();
        const auto accent = device_->getAccentColour();
        for (auto* p : device_->getParameters()) {
            if (auto* bp = dynamic_cast<juce::AudioParameterBool*>(p)) {
                auto t = std::make_unique<NativeParamToggle>(apvts, bp->getParameterID(), bp->getName(24), accent);
                addAndMakeVisible(*t);
                toggles_.push_back(std::move(t));
            } else if (auto* cp = dynamic_cast<juce::AudioParameterChoice*>(p)) {
                auto c = std::make_unique<NativeParamCombo>(apvts, cp->getParameterID(), cp->getName(24));
                addAndMakeVisible(*c);
                combos_.push_back(std::move(c));
            } else if (auto* rp = dynamic_cast<juce::RangedAudioParameter*>(p)) {
                auto k = std::make_unique<NativeRotaryKnob>(apvts, rp->getParameterID(), rp->getName(24), accent);
                addAndMakeVisible(*k);
                knobs_.push_back(std::move(k));
            }
        }
    }
    const int cols = std::clamp(static_cast<int>(knobs_.size()), 3, 6);
    const int rows = std::max(1, (static_cast<int>(knobs_.size()) + cols - 1) / cols);
    const int extraRow = (!toggles_.empty() || !combos_.empty()) ? 44 : 0;
    setSize(std::max(540, cols * 100 + 24), 156 + rows * 96 + extraRow);
    startTimerHz(30);
}

ExtendedFxPopOutView::~ExtendedFxPopOutView() { stopTimer(); }

void ExtendedFxPopOutView::timerCallback() {
    animPhase_ += 0.03f;
    if (animPhase_ >= 1.0f) animPhase_ -= 1.0f;
    repaint(vizRect_);
}

void ExtendedFxPopOutView::paintCustomViz(juce::Graphics& g, juce::Rectangle<float> area) {
    drawVizFrame(g, area);
    if (!device_) return;
    const auto accent = device_->getAccentColour();
    const auto inner = area.reduced(8.0f);

    switch (kind_) {
        case ExtendedFxVizKind::DuckShaper: {
            // Drawable-style pump curve + live moving playhead dot
            g.setColour(Palette::border.withAlpha(0.45f));
            for (int i = 1; i < 4; ++i) {
                const float gx = inner.getX() + inner.getWidth() * (static_cast<float>(i) / 4.0f);
                g.drawVerticalLine(static_cast<int>(gx), inner.getY(), inner.getBottom());
            }
            const float depth = readParam(*device_, "depth", 75.0f) * 0.01f;
            const float tension = readParam(*device_, "tension", 50.0f) * 0.01f;
            const float expPow = 0.4f + tension * 2.6f;
            juce::Path p;
            for (int i = 0; i <= 64; ++i) {
                const float t = static_cast<float>(i) / 64.0f;
                const float y01 = 1.0f - depth * (1.0f - std::pow(t, expPow));
                const float x = inner.getX() + t * inner.getWidth();
                const float y = inner.getBottom() - y01 * inner.getHeight();
                if (i == 0) p.startNewSubPath(x, y);
                else p.lineTo(x, y);
            }
            g.setColour(accent);
            g.strokePath(p, juce::PathStrokeType(2.2f));
            const float px = inner.getX() + animPhase_ * inner.getWidth();
            const float py01 = 1.0f - depth * (1.0f - std::pow(animPhase_, expPow));
            const float py = inner.getBottom() - py01 * inner.getHeight();
            g.setColour(Palette::textPrimary);
            g.fillEllipse(px - 4.0f, py - 4.0f, 8.0f, 8.0f);
            break;
        }
        case ExtendedFxVizKind::DeEsser: {
            // Highlighted sibilance detection band + live trace
            const float freq = readParam(*device_, "freq_hz", 6500.0f);
            const float normX = std::clamp((std::log10(std::max(1000.0f, freq)) - 3.0f) / 1.3f, 0.05f, 0.92f);
            const float bandW = inner.getWidth() * 0.16f;
            const float bx = inner.getX() + normX * inner.getWidth() - bandW * 0.5f;
            g.setColour(accent.withAlpha(0.22f));
            g.fillRect(bx, inner.getY(), bandW, inner.getHeight());
            drawWaveformTrace(g, inner, *device_, accent);
            g.setColour(Palette::accentAmber);
            g.drawHorizontalLine(static_cast<int>(inner.getCentreY() - inner.getHeight() * 0.18f), inner.getX(), inner.getRight());
            break;
        }
        case ExtendedFxVizKind::StereoImager: {
            // Lissajous phase-field goniometer
            const float cx = inner.getCentreX();
            const float cy = inner.getCentreY();
            const float r = std::min(inner.getWidth(), inner.getHeight()) * 0.44f;
            g.setColour(Palette::border.withAlpha(0.6f));
            g.drawEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f, 1.0f);
            g.drawLine(cx - r, cy, cx + r, cy, 0.8f);
            g.drawLine(cx, cy - r, cx, cy + r, 0.8f);
            const float width = std::clamp(readParam(*device_, "width", 100.0f) * 0.01f, 0.0f, 2.0f);
            std::array<float, 64> s{};
            device_->copyScopeSamples(s.data(), 64);
            g.setColour(accent.withAlpha(0.85f));
            for (size_t i = 0; i < s.size() - 1; ++i) {
                const float x = cx + (s[i] - s[i + 1]) * width * r * 0.65f;
                const float y = cy - (s[i] + s[i + 1]) * 0.5f * r * 0.9f;
                g.fillEllipse(x - 1.5f, y - 1.5f, 3.0f, 3.0f);
            }
            break;
        }
        case ExtendedFxVizKind::FormantMorph: {
            // 2D A-E-I-O-U vowel XY pad
            const float morph = readParam(*device_, "vowel_morph", 0.0f) * 0.01f;
            const float shift = std::clamp((readParam(*device_, "formant_shift", 0.0f) + 12.0f) / 24.0f, 0.0f, 1.0f);
            const char* vowels[5] = { "A", "E", "I", "O", "U" };
            g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
            for (int i = 0; i < 5; ++i) {
                const float vx = inner.getX() + inner.getWidth() * (0.1f + 0.2f * static_cast<float>(i));
                const float vy = inner.getCentreY() + ((i % 2 == 0) ? -14.0f : 14.0f);
                g.setColour(Palette::textMuted);
                g.drawText(vowels[i], static_cast<int>(vx) - 10, static_cast<int>(vy) - 8, 20, 16, juce::Justification::centred);
            }
            const float dx = inner.getX() + std::clamp(morph, 0.05f, 0.95f) * inner.getWidth();
            const float dy = inner.getBottom() - std::clamp(shift, 0.08f, 0.92f) * inner.getHeight();
            g.setColour(accent);
            g.drawEllipse(dx - 7.0f, dy - 7.0f, 14.0f, 14.0f, 2.0f);
            g.fillEllipse(dx - 3.0f, dy - 3.0f, 6.0f, 6.0f);
            break;
        }
        case ExtendedFxVizKind::GranularCloud: {
            // Animated grain scatter cloud
            const float density = readParam(*device_, "density", 50.0f);
            const int count = std::clamp(static_cast<int>(density * 0.4f) + 8, 8, 40);
            for (int i = 0; i < count; ++i) {
                const float fi = static_cast<float>(i);
                const float t = std::fmod(fi * 0.37f + animPhase_, 1.0f);
                const float gx = inner.getX() + t * inner.getWidth();
                const float gy = inner.getCentreY() + std::sin(fi * 2.13f + animPhase_ * kTwoPi) * inner.getHeight() * 0.35f;
                const float gr = 2.0f + (i % 4) * 1.4f;
                g.setColour(accent.withAlpha(0.35f + 0.45f * (1.0f - t)));
                g.fillEllipse(gx - gr, gy - gr, gr * 2.0f, gr * 2.0f);
            }
            break;
        }
        case ExtendedFxVizKind::PhaseDisperser: {
            juce::Path p;
            const float stages = std::max(1.0f, readParam(*device_, "disp_stages", 8.0f));
            for (int i = 0; i <= 80; ++i) {
                const float t = static_cast<float>(i) / 80.0f;
                const float x = inner.getX() + t * inner.getWidth();
                const float y = inner.getCentreY() + std::sin(t * stages * 2.2f + animPhase_ * kTwoPi) * inner.getHeight() * 0.34f;
                if (i == 0) p.startNewSubPath(x, y);
                else p.lineTo(x, y);
            }
            g.setColour(accent);
            g.strokePath(p, juce::PathStrokeType(1.8f));
            break;
        }
        case ExtendedFxVizKind::TapeColor: {
            // Dual reel animation
            const float r = std::min(inner.getWidth() * 0.14f, inner.getHeight() * 0.38f);
            for (int side = 0; side < 2; ++side) {
                const float cx = inner.getCentreX() + (side == 0 ? -r * 2.2f : r * 2.2f);
                const float cy = inner.getCentreY();
                g.setColour(Palette::border);
                g.drawEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f, 1.8f);
                for (int k = 0; k < 3; ++k) {
                    const float a = animPhase_ * kTwoPi + static_cast<float>(k) * (kTwoPi / 3.0f);
                    g.setColour(accent.withAlpha(0.8f));
                    g.drawLine(cx, cy, cx + std::cos(a) * r * 0.8f, cy + std::sin(a) * r * 0.8f, 1.8f);
                }
            }
            drawWaveformTrace(g, inner, *device_, Palette::accentAmber.withAlpha(0.55f));
            break;
        }
        case ExtendedFxVizKind::VocalDoubler: {
            // L / C / R stereo voice field indicators
            const float width = std::clamp(readParam(*device_, "width", 70.0f) * 0.01f, 0.0f, 1.0f);
            const float cy = inner.getCentreY();
            const float cx = inner.getCentreX();
            const float spreadX = inner.getWidth() * 0.38f * width;
            g.setColour(Palette::textMuted.withAlpha(0.5f));
            g.drawHorizontalLine(static_cast<int>(cy), inner.getX() + 16.0f, inner.getRight() - 16.0f);
            g.setColour(Palette::textPrimary);
            g.fillEllipse(cx - 5.0f, cy - 5.0f, 10.0f, 10.0f);
            g.setColour(accent);
            g.fillEllipse(cx - spreadX - 6.0f, cy - 6.0f, 12.0f, 12.0f);
            g.fillEllipse(cx + spreadX - 6.0f, cy - 6.0f, 12.0f, 12.0f);
            break;
        }
        case ExtendedFxVizKind::SoftClipper: {
            // Transfer curve (x -> soft-clipped y)
            g.setColour(Palette::border.withAlpha(0.5f));
            g.drawLine(inner.getX(), inner.getBottom(), inner.getRight(), inner.getY(), 1.0f);
            const float drive = std::pow(10.0f, readParam(*device_, "drive_db", 3.0f) / 20.0f);
            juce::Path p;
            for (int i = 0; i <= 64; ++i) {
                const float u = (static_cast<float>(i) / 32.0f) - 1.0f;
                const float y = std::tanh(u * drive);
                const float px = inner.getX() + (static_cast<float>(i) / 64.0f) * inner.getWidth();
                const float py = inner.getCentreY() - y * inner.getHeight() * 0.44f;
                if (i == 0) p.startNewSubPath(px, py);
                else p.lineTo(px, py);
            }
            g.setColour(accent);
            g.strokePath(p, juce::PathStrokeType(2.2f));
            break;
        }
        default: {
            drawWaveformTrace(g, inner, *device_, accent);
            break;
        }
    }
}

void ExtendedFxPopOutView::paint(juce::Graphics& g) {
    g.fillAll(Palette::canvasBg);
    if (!vizRect_.isEmpty()) {
        paintCustomViz(g, vizRect_.toFloat());
    }
}

void ExtendedFxPopOutView::resized() {
    auto b = getLocalBounds().reduced(12);
    vizRect_ = b.removeFromTop(120);
    b.removeFromTop(10);

    if (!toggles_.empty() || !combos_.empty()) {
        auto optRow = b.removeFromBottom(36);
        b.removeFromBottom(8);
        const int totalOpt = static_cast<int>(toggles_.size() + combos_.size());
        const int optW = std::max(90, optRow.getWidth() / std::max(1, totalOpt));
        for (auto& c : combos_) c->setBounds(optRow.removeFromLeft(optW).reduced(4, 2));
        for (auto& t : toggles_) t->setBounds(optRow.removeFromLeft(optW).reduced(4, 4));
    }

    if (!knobs_.empty()) {
        const int cols = std::clamp(static_cast<int>(knobs_.size()), 3, 6);
        const int rows = std::max(1, (static_cast<int>(knobs_.size()) + cols - 1) / cols);
        const int cellW = b.getWidth() / cols;
        const int cellH = b.getHeight() / rows;
        for (size_t i = 0; i < knobs_.size(); ++i) {
            const int r = static_cast<int>(i) / cols;
            const int c = static_cast<int>(i) % cols;
            knobs_[i]->setBounds(b.getX() + c * cellW + 4, b.getY() + r * cellH + 4, cellW - 8, cellH - 8);
        }
    }
}

ExtendedFxStripViz::ExtendedFxStripViz(NativeDeviceBase& device, ExtendedFxVizKind kind)
    : device_(device), kind_(kind) {
    startTimerHz(20);
}

ExtendedFxStripViz::~ExtendedFxStripViz() { stopTimer(); }

void ExtendedFxStripViz::timerCallback() {
    animPhase_ += 0.04f;
    if (animPhase_ >= 1.0f) animPhase_ -= 1.0f;
    repaint();
}

void ExtendedFxStripViz::paint(juce::Graphics& g) {
    const auto b = getLocalBounds().toFloat().reduced(1.0f);
    drawVizFrame(g, b);
    drawWaveformTrace(g, b.reduced(2.0f), device_, device_.getAccentColour().withAlpha(0.9f));
}

} // namespace angeldaw
