#include "WaveformEditorWidget.h"
#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
bool isAudioExt(const juce::String& path) {
    const auto ext = juce::File(path).getFileExtension().toLowerCase();
    return ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac" || ext == ".ogg" || ext == ".mp3";
}
} // namespace

WaveformEditorWidget::WaveformEditorWidget() = default;

void WaveformEditorWidget::setSampleAsset(std::shared_ptr<const SampleAsset> asset) {
    asset_ = std::move(asset);
    repaint();
}

void WaveformEditorWidget::setStartEndNorm(float startNorm, float endNorm) {
    startNorm_ = std::clamp(startNorm, 0.0f, 0.99f);
    endNorm_ = std::clamp(endNorm, startNorm_ + 0.01f, 1.0f);
    repaint();
}

void WaveformEditorWidget::setLoopRangeNorm(bool enabled, float loopStartNorm, float loopEndNorm) {
    loopEnabled_ = enabled;
    loopStartNorm_ = std::clamp(loopStartNorm, 0.0f, 0.99f);
    loopEndNorm_ = std::clamp(loopEndNorm, loopStartNorm_ + 0.01f, 1.0f);
    repaint();
}

void WaveformEditorWidget::setSliceMode(bool enabled) {
    sliceMode_ = enabled;
    repaint();
}

void WaveformEditorWidget::setSliceMarkersNorm(const std::vector<float>& slices) {
    sliceMarkers_ = slices;
    repaint();
}

void WaveformEditorWidget::setPlayheads(const std::array<float, 8>& playheads) {
    playheads_ = playheads;
    repaint();
}

float WaveformEditorWidget::xToNorm(int x) const noexcept {
    const int w = std::max(1, getWidth() - 8);
    return std::clamp(static_cast<float>(x - 4) / static_cast<float>(w), 0.0f, 1.0f);
}

int WaveformEditorWidget::normToX(float norm) const noexcept {
    const int w = std::max(1, getWidth() - 8);
    return 4 + juce::roundToInt(std::clamp(norm, 0.0f, 1.0f) * static_cast<float>(w));
}

float WaveformEditorWidget::snapNormIfNeeded(float norm) const noexcept {
    if (!snapZero_ || !asset_ || asset_->getNumSamples() <= 1) return norm;
    const int idx = juce::roundToInt(norm * static_cast<float>(asset_->getNumSamples() - 1));
    const int zc = asset_->findNearestZeroCrossing(idx, 256);
    return static_cast<float>(zc) / static_cast<float>(asset_->getNumSamples() - 1);
}

void WaveformEditorWidget::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat();
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(b, 4.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(b.reduced(0.5f), 4.0f, 1.0f);

    auto inner = getLocalBounds().reduced(4);
    if (!asset_ || !asset_->isValid() || asset_->peakMax.empty()) {
        g.setColour(Palette::textMuted);
        g.setFont(Typography::fontSmall());
        g.drawText("Drop audio sample (.wav / .flac / .aiff)", inner, juce::Justification::centred, true);
        return;
    }

    const float midY = static_cast<float>(inner.getCentreY());
    const float halfH = static_cast<float>(inner.getHeight()) * 0.44f;
    const int bins = static_cast<int>(asset_->peakMax.size());

    // Loop shaded bracket
    if (loopEnabled_ && !sliceMode_) {
        const int lx0 = normToX(loopStartNorm_);
        const int lx1 = normToX(loopEndNorm_);
        g.setColour(Palette::accentAmber.withAlpha(0.12f));
        g.fillRect(lx0, inner.getY(), std::max(2, lx1 - lx0), inner.getHeight());
        g.setColour(Palette::accentAmber.withAlpha(0.75f));
        g.drawVerticalLine(lx0, static_cast<float>(inner.getY()), static_cast<float>(inner.getBottom()));
        g.drawVerticalLine(lx1, static_cast<float>(inner.getY()), static_cast<float>(inner.getBottom()));
    }

    // Waveform body
    g.setColour(Palette::accentTeal.withAlpha(0.85f));
    for (int px = 0; px < inner.getWidth(); ++px) {
        const int bin = std::clamp((px * bins) / std::max(1, inner.getWidth()), 0, bins - 1);
        const float mn = asset_->peakMin[static_cast<size_t>(bin)];
        const float mx = asset_->peakMax[static_cast<size_t>(bin)];
        const float yTop = midY - mx * halfH;
        const float yBot = midY - mn * halfH;
        g.drawVerticalLine(inner.getX() + px, yTop, std::max(yTop + 1.0f, yBot));
    }

    // Dimmed trim regions outside Start / End
    const int sx = normToX(startNorm_);
    const int ex = normToX(endNorm_);
    g.setColour(Palette::canvasBg.withAlpha(0.65f));
    if (sx > inner.getX()) {
        g.fillRect(inner.getX(), inner.getY(), sx - inner.getX(), inner.getHeight());
    }
    if (ex < inner.getRight()) {
        g.fillRect(ex, inner.getY(), inner.getRight() - ex, inner.getHeight());
    }

    // Start & End markers
    g.setColour(Palette::accentTeal);
    g.drawVerticalLine(sx, static_cast<float>(inner.getY()), static_cast<float>(inner.getBottom()));
    g.fillRect(sx, inner.getY(), 7, 7);
    g.setColour(Palette::accentAmber);
    g.drawVerticalLine(ex, static_cast<float>(inner.getY()), static_cast<float>(inner.getBottom()));
    g.fillRect(ex - 7, inner.getY(), 7, 7);

    // Slice markers
    if (sliceMode_) {
        for (size_t i = 0; i < sliceMarkers_.size(); ++i) {
            const int mx = normToX(sliceMarkers_[i]);
            g.setColour(Palette::accentAmber.withAlpha(0.85f));
            g.drawVerticalLine(mx, static_cast<float>(inner.getY()), static_cast<float>(inner.getBottom()));
            g.setFont(Typography::fontMicro(true));
            g.drawText(juce::String(static_cast<int>(i + 1)), mx + 2, inner.getY() + 2, 18, 12, juce::Justification::left);
        }
    }

    // Live voice playheads
    for (float ph : playheads_) {
        if (ph >= 0.0f && ph <= 1.0f) {
            const int px = normToX(ph);
            g.setColour(Palette::textPrimary);
            g.drawVerticalLine(px, static_cast<float>(inner.getY()), static_cast<float>(inner.getBottom()));
        }
    }
}

void WaveformEditorWidget::mouseDown(const juce::MouseEvent& e) {
    const int x = e.x;
    constexpr int kHitPx = 7;

    if (sliceMode_) {
        for (int i = 0; i < static_cast<int>(sliceMarkers_.size()); ++i) {
            if (std::abs(x - normToX(sliceMarkers_[static_cast<size_t>(i)])) <= kHitPx) {
                dragTarget_ = DragTarget::Slice;
                dragSliceIndex_ = i;
                return;
            }
        }
    }
    if (std::abs(x - normToX(startNorm_)) <= kHitPx) {
        dragTarget_ = DragTarget::Start;
        return;
    }
    if (std::abs(x - normToX(endNorm_)) <= kHitPx) {
        dragTarget_ = DragTarget::End;
        return;
    }
    if (loopEnabled_ && !sliceMode_) {
        if (std::abs(x - normToX(loopStartNorm_)) <= kHitPx) {
            dragTarget_ = DragTarget::LoopStart;
            return;
        }
        if (std::abs(x - normToX(loopEndNorm_)) <= kHitPx) {
            dragTarget_ = DragTarget::LoopEnd;
            return;
        }
    }
    dragTarget_ = DragTarget::None;
}

void WaveformEditorWidget::mouseDrag(const juce::MouseEvent& e) {
    if (dragTarget_ == DragTarget::None) return;
    const float n = snapNormIfNeeded(xToNorm(e.x));

    switch (dragTarget_) {
        case DragTarget::Start:
            startNorm_ = std::clamp(n, 0.0f, endNorm_ - 0.01f);
            if (onStartEndChanged) onStartEndChanged(startNorm_, endNorm_);
            break;
        case DragTarget::End:
            endNorm_ = std::clamp(n, startNorm_ + 0.01f, 1.0f);
            if (onStartEndChanged) onStartEndChanged(startNorm_, endNorm_);
            break;
        case DragTarget::LoopStart:
            loopStartNorm_ = std::clamp(n, 0.0f, loopEndNorm_ - 0.01f);
            if (onLoopRangeChanged) onLoopRangeChanged(loopStartNorm_, loopEndNorm_);
            break;
        case DragTarget::LoopEnd:
            loopEndNorm_ = std::clamp(n, loopStartNorm_ + 0.01f, 1.0f);
            if (onLoopRangeChanged) onLoopRangeChanged(loopStartNorm_, loopEndNorm_);
            break;
        case DragTarget::Slice:
            if (dragSliceIndex_ >= 0 && dragSliceIndex_ < static_cast<int>(sliceMarkers_.size())) {
                sliceMarkers_[static_cast<size_t>(dragSliceIndex_)] = n;
                if (onSliceMoved) onSliceMoved(dragSliceIndex_, n);
            }
            break;
        default: break;
    }
    repaint();
}

void WaveformEditorWidget::mouseUp(const juce::MouseEvent&) {
    dragTarget_ = DragTarget::None;
    dragSliceIndex_ = -1;
}

void WaveformEditorWidget::mouseDoubleClick(const juce::MouseEvent& e) {
    if (sliceMode_ && onSliceToggledAt) {
        onSliceToggledAt(snapNormIfNeeded(xToNorm(e.x)));
    }
}

bool WaveformEditorWidget::isInterestedInFileDrag(const juce::StringArray& files) {
    for (const auto& f : files) {
        if (isAudioExt(f)) return true;
    }
    return false;
}

void WaveformEditorWidget::filesDropped(const juce::StringArray& files, int, int) {
    if (!onFileDropped) return;
    for (const auto& f : files) {
        if (isAudioExt(f)) {
            onFileDropped(juce::File(f));
            break;
        }
    }
}

bool WaveformEditorWidget::isInterestedInDragSource(const SourceDetails& details) {
    const auto desc = details.description.toString();
    return desc.startsWith("file:") && isAudioExt(desc.fromFirstOccurrenceOf("file:", false, false));
}

void WaveformEditorWidget::itemDropped(const SourceDetails& details) {
    if (!onFileDropped) return;
    const auto path = details.description.toString().fromFirstOccurrenceOf("file:", false, false);
    juce::File f(path);
    if (f.existsAsFile()) {
        onFileDropped(f);
    }
}

} // namespace angeldaw
