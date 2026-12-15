#include "ClipTuningCanvas.h"
#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

ClipTuningCanvas::ClipTuningCanvas(ProjectModel& project)
    : project_(project) {}

void ClipTuningCanvas::setClipData(const AudioClip* clip,
                                   std::shared_ptr<const juce::AudioBuffer<float>> rawBuffer,
                                   double sampleRate) {
    rawBuffer_ = std::move(rawBuffer);
    sampleRate_ = std::max(8000.0, sampleRate);
    totalSamples_ = (rawBuffer_ && rawBuffer_->getNumSamples() > 0) ? rawBuffer_->getNumSamples() : 1;
    clipLengthBeats_ = clip ? std::max(0.25, clip->lengthBeats) : 4.0;
    blobs_ = clip ? clip->tuning.blobs : std::vector<VocalNoteBlob>{};
    repaint();
}

void ClipTuningCanvas::setPlayheadBeat(double beat) {
    if (std::abs(playheadBeat_ - beat) > 0.01) {
        playheadBeat_ = beat;
        repaint();
    }
}

void ClipTuningCanvas::setAnalyzing(bool analyzing, double progress) {
    analyzing_ = analyzing;
    analyzeProgress_ = progress;
    repaint();
}

float ClipTuningCanvas::midiToY(float midi) const noexcept {
    const auto grid = getLocalBounds().withTrimmedLeft(kPianoWidth).withTrimmedBottom(22).toFloat();
    const float norm = (midi - static_cast<float>(kMinMidi)) / static_cast<float>(kMaxMidi - kMinMidi);
    return grid.getBottom() - norm * grid.getHeight();
}

float ClipTuningCanvas::yToMidi(float y) const noexcept {
    const auto grid = getLocalBounds().withTrimmedLeft(kPianoWidth).withTrimmedBottom(22).toFloat();
    const float norm = (grid.getBottom() - y) / std::max(1.0f, grid.getHeight());
    return std::clamp(static_cast<float>(kMinMidi) + norm * static_cast<float>(kMaxMidi - kMinMidi),
                      static_cast<float>(kMinMidi), static_cast<float>(kMaxMidi));
}

double ClipTuningCanvas::sampleToX(int64_t sample) const noexcept {
    const auto grid = getLocalBounds().withTrimmedLeft(kPianoWidth).withTrimmedBottom(22).toFloat();
    const double norm = static_cast<double>(sample) / static_cast<double>(std::max<int64_t>(1, totalSamples_));
    return static_cast<double>(grid.getX()) + norm * static_cast<double>(grid.getWidth());
}

int64_t ClipTuningCanvas::xToSample(float x) const noexcept {
    const auto grid = getLocalBounds().withTrimmedLeft(kPianoWidth).withTrimmedBottom(22).toFloat();
    const double norm = std::clamp(static_cast<double>(x - grid.getX()) / static_cast<double>(std::max(1.0f, grid.getWidth())), 0.0, 1.0);
    return static_cast<int64_t>(norm * static_cast<double>(totalSamples_));
}

juce::Rectangle<float> ClipTuningCanvas::getBlobRect(const VocalNoteBlob& b) const noexcept {
    const float x0 = static_cast<float>(sampleToX(b.startSample));
    const float x1 = static_cast<float>(sampleToX(b.endSample));
    const float cy = midiToY(b.editedMidiPitch);
    const float halfH = std::clamp(6.0f + b.meanRms * 22.0f, 6.0f, 15.0f);
    return { x0, cy - halfH, std::max(8.0f, x1 - x0), halfH * 2.0f };
}

juce::String ClipTuningCanvas::midiNoteLabel(float midi) {
    static constexpr const char* kNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int n = std::clamp(juce::roundToInt(midi), 0, 127);
    const int cents = juce::roundToInt((midi - static_cast<float>(n)) * 100.0f);
    juce::String s = juce::String(kNames[n % 12]) + juce::String((n / 12) - 2);
    if (cents != 0) s += (cents > 0 ? " +" : " ") + juce::String(cents) + "c";
    return s;
}

void ClipTuningCanvas::resetSelectedBlobs() {
    if (selectedIds_.empty()) return;
    if (onBeforeEdit) onBeforeEdit("Reset Vocal Blobs");
    for (auto& b : blobs_) {
        if (selectedIds_.count(b.id)) {
            b.editedMidiPitch = b.detectedMidiPitch;
            b.pitchDriftAmount = 1.0f;
            b.vibratoDepth = 1.0f;
            b.formantShiftSt = 0.0f;
            b.gainDb = 0.0f;
        }
    }
    if (onBlobsCommitted) onBlobsCommitted(blobs_, "Reset Vocal Blobs");
    repaint();
}

void ClipTuningCanvas::paint(juce::Graphics& g) {
    g.fillAll(Palette::recessedBg);

    auto full = getLocalBounds();
    auto inspectorBar = full.removeFromBottom(22);
    auto pianoArea = full.removeFromLeft(kPianoWidth).toFloat();
    auto gridArea = full.toFloat();

    // 1. Piano keyboard & scale row highlighting
    const float rowH = gridArea.getHeight() / static_cast<float>(kMaxMidi - kMinMidi);
    for (int m = kMinMidi; m <= kMaxMidi; ++m) {
        const float y = midiToY(static_cast<float>(m));
        const int pc = m % 12;
        const bool isBlack = (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10);
        const bool inScale = ScaleEngine::isMidiNoteInScale(m, project_.projectKey);

        g.setColour(inScale ? Palette::panelBg.brighter(0.06f) : Palette::recessedBg.darker(0.15f));
        g.fillRect(gridArea.getX(), y - rowH * 0.5f, gridArea.getWidth(), rowH);
        g.setColour(Palette::border.withAlpha(pc == 0 ? 0.55f : 0.18f));
        g.drawHorizontalLine(static_cast<int>(y), gridArea.getX(), gridArea.getRight());

        g.setColour(isBlack ? juce::Colour(0xff14171B) : (inScale ? juce::Colour(0xff2C323B) : juce::Colour(0xff20242A)));
        g.fillRect(pianoArea.getX(), y - rowH * 0.5f, pianoArea.getWidth() - 1.0f, rowH);
        if (pc == 0) {
            g.setColour(Palette::textMuted);
            g.setFont(Typography::fontMicro());
            g.drawText("C" + juce::String((m / 12) - 2), 2, static_cast<int>(y - 6), kPianoWidth - 4, 12, juce::Justification::centredRight, false);
        }
    }

    // 2. Beat gridlines
    const int numBeats = std::max(1, static_cast<int>(std::ceil(clipLengthBeats_)));
    for (int bt = 0; bt <= numBeats; ++bt) {
        const float x = gridArea.getX() + (static_cast<float>(bt) / static_cast<float>(numBeats)) * gridArea.getWidth();
        g.setColour((bt % 4 == 0) ? Palette::border.withAlpha(0.55f) : Palette::border.withAlpha(0.22f));
        g.drawVerticalLine(static_cast<int>(x), gridArea.getY(), gridArea.getBottom());
    }

    // 3. Faint background waveform silhouette
    if (rawBuffer_ && rawBuffer_->getNumSamples() > 0) {
        const int nS = rawBuffer_->getNumSamples();
        const float midY = gridArea.getCentreY();
        const float amp = gridArea.getHeight() * 0.25f;
        const int step = std::max(1, nS / std::max(64, static_cast<int>(gridArea.getWidth())));
        g.setColour(Palette::textMuted.withAlpha(0.14f));
        for (int x = 0; x < static_cast<int>(gridArea.getWidth()); ++x) {
            const int sIdx = std::min(nS - 1, static_cast<int>(static_cast<double>(x) / gridArea.getWidth() * nS));
            float pk = 0.0f;
            for (int k = 0; k < step && (sIdx + k) < nS; k += std::max(1, step / 4)) {
                pk = std::max(pk, std::abs(rawBuffer_->getSample(0, sIdx + k)));
            }
            const float h = pk * amp;
            g.drawVerticalLine(static_cast<int>(gridArea.getX()) + x, midY - h, midY + h);
        }
    }

    // 4. Inter-blob transition lines & VocalNoteBlobs
    g.saveState();
    g.reduceClipRegion(gridArea.toNearestInt());

    for (size_t i = 0; i + 1 < blobs_.size(); ++i) {
        const auto r0 = getBlobRect(blobs_[i]);
        const auto r1 = getBlobRect(blobs_[i + 1]);
        g.setColour(Palette::accentTeal.withAlpha(0.45f));
        g.drawLine(r0.getRight(), r0.getCentreY(), r1.getX(), r1.getCentreY(), 1.2f);
    }

    for (const auto& b : blobs_) {
        const auto r = getBlobRect(b);
        const bool sel = selectedIds_.count(b.id) > 0;
        const auto col = sel ? Palette::accentAmber : Palette::accentTeal;
        g.setColour(col.withAlpha(sel ? 0.36f : 0.24f));
        g.fillRoundedRectangle(r, 4.0f);
        g.setColour(col.withAlpha(sel ? 0.95f : 0.78f));
        g.drawRoundedRectangle(r, 4.0f, sel ? 1.8f : 1.1f);

        // Continuous pitch-center curve inside blob
        if (b.pitchCurveCents.size() >= 2) {
            juce::Path cp;
            const float driftScale = b.pitchDriftAmount * b.vibratoDepth;
            for (size_t k = 0; k < b.pitchCurveCents.size(); ++k) {
                const float x = r.getX() + (static_cast<float>(k) / static_cast<float>(b.pitchCurveCents.size() - 1)) * r.getWidth();
                const float m = b.editedMidiPitch + (b.pitchCurveCents[k] * 0.01f * driftScale);
                const float y = midiToY(m);
                if (k == 0) cp.startNewSubPath(x, y);
                else cp.lineTo(x, y);
            }
            g.setColour(Palette::textPrimary.withAlpha(0.85f));
            g.strokePath(cp, juce::PathStrokeType(1.3f));
        }
    }

    // Marquee selection box
    if (dragMode_ == DragMode::Marquee) {
        auto mr = juce::Rectangle<int>(dragStart_, dragCurrent_).toFloat();
        g.setColour(Palette::accentTeal.withAlpha(0.18f));
        g.fillRect(mr);
        g.setColour(Palette::accentTeal);
        g.drawRect(mr, 1.0f);
    }

    // Playhead
    if (playheadBeat_ >= 0.0 && playheadBeat_ <= clipLengthBeats_) {
        const float px = gridArea.getX() + static_cast<float>(playheadBeat_ / clipLengthBeats_) * gridArea.getWidth();
        g.setColour(Palette::accentAmber);
        g.drawVerticalLine(static_cast<int>(px), gridArea.getY(), gridArea.getBottom());
    }

    if (analyzing_) {
        g.setColour(Palette::canvasBg.withAlpha(0.75f));
        g.fillRect(gridArea);
        g.setColour(Palette::accentTeal);
        g.setFont(Typography::fontHeader());
        g.drawText("Analyzing vocal pitch... " + juce::String(static_cast<int>(analyzeProgress_ * 100.0)) + "%",
                   gridArea.toNearestInt(), juce::Justification::centred, false);
    } else if (blobs_.empty()) {
        g.setColour(Palette::textMuted);
        g.setFont(Typography::fontBody());
        g.drawText("Enable Tuning or click Re-Analyze to detect vocal note blobs",
                   gridArea.toNearestInt(), juce::Justification::centred, false);
    }
    g.restoreState();

    // 5. Bottom selected-blob inspector bar
    g.setColour(Palette::panelBg);
    g.fillRect(inspectorBar);
    g.setColour(Palette::border);
    g.drawHorizontalLine(inspectorBar.getY(), 0.0f, static_cast<float>(getWidth()));

    juce::String info = "Select a note blob to inspect | Drag vertically to tune (Alt = fine cents, DblClick = snap)";
    if (!selectedIds_.empty()) {
        for (const auto& b : blobs_) {
            if (selectedIds_.count(b.id)) {
                info = "Note: " + midiNoteLabel(b.editedMidiPitch)
                     + "  |  Drift: " + juce::String(static_cast<int>(b.pitchDriftAmount * 100.0f)) + "%"
                     + "  |  Vib: " + juce::String(static_cast<int>(b.vibratoDepth * 100.0f)) + "%"
                     + "  |  Formant: " + juce::String(b.formantShiftSt, 1) + " st"
                     + "  |  Gain: " + juce::String(b.gainDb, 1) + " dB";
                break;
            }
        }
    }
    g.setColour(Palette::textPrimary);
    g.setFont(Typography::fontSmall());
    g.drawText(info, inspectorBar.reduced(8, 0), juce::Justification::centredLeft, true);
}

void ClipTuningCanvas::resized() {}

void ClipTuningCanvas::mouseDown(const juce::MouseEvent& e) {
    dragStart_ = e.getPosition();
    dragCurrent_ = e.getPosition();
    dragMode_ = DragMode::None;
    undoCaptured_ = false;
    activeBlobId_.clear();

    if (e.x < kPianoWidth || e.y > getHeight() - 22) return;

    // Hit test blobs
    for (int i = static_cast<int>(blobs_.size()) - 1; i >= 0; --i) {
        const auto& b = blobs_[static_cast<size_t>(i)];
        const auto r = getBlobRect(b);
        if (r.expanded(3.0f, 3.0f).contains(e.position)) {
            if (tool_ == Tool::Split) {
                const int64_t splitSample = xToSample(e.position.x);
                if (splitSample > b.startSample + 256 && splitSample < b.endSample - 256) {
                    if (onBeforeEdit) onBeforeEdit("Split Vocal Blob");
                    VocalNoteBlob right = b;
                    right.id = b.id + "_b";
                    right.startSample = splitSample;
                    blobs_[static_cast<size_t>(i)].endSample = splitSample;
                    blobs_.insert(blobs_.begin() + i + 1, std::move(right));
                    if (onBlobsCommitted) onBlobsCommitted(blobs_, "Split Vocal Blob");
                    repaint();
                }
                return;
            }

            if (e.mods.isPopupMenu() && selectedIds_.size() >= 2) {
                juce::PopupMenu menu;
                menu.addItem(1, "Merge Selected Blobs");
                menu.addItem(2, "Reset Selected Blobs");
                menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ e.getScreenX(), e.getScreenY(), 1, 1 }),
                                   [this](int res) {
                    if (res == 1) {
                        if (onBeforeEdit) onBeforeEdit("Merge Vocal Blobs");
                        std::vector<VocalNoteBlob> merged;
                        VocalNoteBlob accum;
                        bool hasAccum = false;
                        for (const auto& bl : blobs_) {
                            if (selectedIds_.count(bl.id)) {
                                if (!hasAccum) { accum = bl; hasAccum = true; }
                                else {
                                    accum.startSample = std::min(accum.startSample, bl.startSample);
                                    accum.endSample = std::max(accum.endSample, bl.endSample);
                                    accum.pitchCurveCents.insert(accum.pitchCurveCents.end(),
                                                                 bl.pitchCurveCents.begin(), bl.pitchCurveCents.end());
                                }
                            } else {
                                if (hasAccum) { merged.push_back(accum); hasAccum = false; }
                                merged.push_back(bl);
                            }
                        }
                        if (hasAccum) merged.push_back(accum);
                        blobs_ = std::move(merged);
                        if (onBlobsCommitted) onBlobsCommitted(blobs_, "Merge Vocal Blobs");
                        repaint();
                    } else if (res == 2) {
                        resetSelectedBlobs();
                    }
                });
                return;
            }

            if (e.mods.isShiftDown()) {
                if (selectedIds_.count(b.id)) selectedIds_.erase(b.id);
                else selectedIds_.insert(b.id);
            } else if (!selectedIds_.count(b.id)) {
                selectedIds_.clear();
                selectedIds_.insert(b.id);
            }

            activeBlobId_ = b.id;
            dragStartBlobs_ = blobs_;
            if (std::abs(e.position.x - r.getX()) <= 5.0f) dragMode_ = DragMode::LeftEdge;
            else if (std::abs(e.position.x - r.getRight()) <= 5.0f) dragMode_ = DragMode::RightEdge;
            else dragMode_ = DragMode::PitchOrTool;

            repaint();
            return;
        }
    }

    if (!e.mods.isShiftDown()) selectedIds_.clear();
    dragMode_ = DragMode::Marquee;
    repaint();
}

void ClipTuningCanvas::mouseDrag(const juce::MouseEvent& e) {
    dragCurrent_ = e.getPosition();

    if (dragMode_ == DragMode::Marquee) {
        const auto mr = juce::Rectangle<int>(dragStart_, dragCurrent_).toFloat();
        selectedIds_.clear();
        for (const auto& b : blobs_) {
            if (getBlobRect(b).intersects(mr)) selectedIds_.insert(b.id);
        }
        repaint();
        return;
    }

    if (dragMode_ == DragMode::None || dragStartBlobs_.size() != blobs_.size()) return;

    if (!undoCaptured_) {
        if (onBeforeEdit) onBeforeEdit("Edit Vocal Tuning");
        undoCaptured_ = true;
    }

    const float dy = static_cast<float>(dragStart_.y - e.y);
    const int64_t dxSamples = xToSample(e.position.x) - xToSample(static_cast<float>(dragStart_.x));

    for (size_t i = 0; i < blobs_.size(); ++i) {
        if (!selectedIds_.count(blobs_[i].id)) continue;
        const auto& orig = dragStartBlobs_[i];
        auto& dst = blobs_[i];

        if (dragMode_ == DragMode::LeftEdge) {
            dst.startSample = std::clamp(orig.startSample + dxSamples, int64_t{0}, dst.endSample - 256);
        } else if (dragMode_ == DragMode::RightEdge) {
            dst.endSample = std::clamp(orig.endSample + dxSamples, dst.startSample + 256, totalSamples_);
        } else if (tool_ == Tool::Pitch) {
            const float deltaSemis = dy * 0.08f;
            float nextMidi = std::clamp(orig.editedMidiPitch + deltaSemis, static_cast<float>(kMinMidi), static_cast<float>(kMaxMidi));
            if (!e.mods.isAltDown()) {
                if (scaleSnap_) nextMidi = static_cast<float>(ScaleEngine::snapMidiNoteToScale(juce::roundToInt(nextMidi), project_.projectKey));
                else nextMidi = std::round(nextMidi);
            }
            dst.editedMidiPitch = nextMidi;
        } else if (tool_ == Tool::Vibrato) {
            dst.vibratoDepth = std::clamp(orig.vibratoDepth + dy * 0.01f, 0.0f, 2.0f);
        } else if (tool_ == Tool::Drift) {
            dst.pitchDriftAmount = std::clamp(orig.pitchDriftAmount + dy * 0.01f, 0.0f, 1.0f);
        } else if (tool_ == Tool::Formant) {
            dst.formantShiftSt = std::clamp(orig.formantShiftSt + dy * 0.1f, -12.0f, 12.0f);
        } else if (tool_ == Tool::Gain) {
            dst.gainDb = std::clamp(orig.gainDb + dy * 0.15f, -24.0f, 12.0f);
        }
    }
    repaint();
}

void ClipTuningCanvas::mouseUp(const juce::MouseEvent&) {
    if (undoCaptured_ && onBlobsCommitted) {
        onBlobsCommitted(blobs_, "Edit Vocal Tuning");
    }
    dragMode_ = DragMode::None;
    undoCaptured_ = false;
    repaint();
}

void ClipTuningCanvas::mouseDoubleClick(const juce::MouseEvent& e) {
    for (auto& b : blobs_) {
        if (getBlobRect(b).expanded(3.0f, 3.0f).contains(e.position)) {
            if (onBeforeEdit) onBeforeEdit("Snap Vocal Blob to Scale");
            b.editedMidiPitch = static_cast<float>(
                ScaleEngine::snapMidiNoteToScale(juce::roundToInt(b.editedMidiPitch), project_.projectKey));
            if (onBlobsCommitted) onBlobsCommitted(blobs_, "Snap Vocal Blob to Scale");
            repaint();
            return;
        }
    }
}

} // namespace angeldaw
