#include "ClipComponent.h"

#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

ClipComponent::ClipComponent(std::string clipId,
                             std::string trackId,
                             std::string name,
                             std::string colorHex,
                             bool isMidi,
                             bool isSelected,
                             double startBeat,
                             double lengthBeats,
                             double pixelsPerBeat,
                             bool isMuted,
                             bool isReversed,
                             double fadeInBeats,
                             double fadeOutBeats,
                             bool showFadeHandles,
                             std::vector<MidiNote> midiPreview,
                             std::shared_ptr<const juce::AudioBuffer<float>> audioPreview,
                             double offsetBeats,
                             double contentLengthBeats)
    : clipId_(std::move(clipId)),
      trackId_(std::move(trackId)),
      name_(std::move(name)),
      colorHex_(std::move(colorHex)),
      isMidi_(isMidi),
      isSelected_(isSelected),
      isMuted_(isMuted),
      isReversed_(isReversed),
      showFadeHandles_(showFadeHandles),
      fadeInBeats_(fadeInBeats),
      fadeOutBeats_(fadeOutBeats),
      startBeat_(startBeat),
      lengthBeats_(lengthBeats),
      offsetBeats_(offsetBeats),
      contentLengthBeats_(contentLengthBeats),
      pixelsPerBeat_(std::max(4.0, pixelsPerBeat)),
      midiPreview_(std::move(midiPreview)),
      audioPreview_(std::move(audioPreview)) {}

void ClipComponent::paint(juce::Graphics& g) {
    auto col = juce::Colour::fromString("ff" + juce::String(colorHex_).trimCharactersAtStart("#"));
    if (col.isTransparent()) col = Palette::accentTeal;
    if (isMuted_) col = Palette::cardBg;

    auto bounds = getLocalBounds().toFloat().reduced(0.5f);
    // Clip body is semi-translucent so the top title bar stands out as the clear drag/select handle
    g.setColour(col.withAlpha(isMuted_ ? 0.30f : 0.54f));
    g.fillRoundedRectangle(bounds, 3.0f);

    auto header = bounds.removeFromTop(static_cast<float>(kTitleBarHeight));
    g.setColour(col.darker(0.18f).withAlpha(isMuted_ ? 0.78f : 0.96f));
    g.fillRoundedRectangle(header, 2.0f);
    g.setColour(col.brighter(0.20f).withAlpha(0.65f));
    g.drawLine(header.getX(), header.getBottom(), header.getRight(), header.getBottom(), 1.0f);

    g.setColour(isMuted_ ? Palette::textMuted : Palette::textPrimary);
    g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
    juce::String displayTitle = name_;
    if (isReversed_) displayTitle << " [REV]";
    if (isMuted_) displayTitle << " [OFF]";
    g.drawText(displayTitle, header.reduced(4.0f, 0.0f), juce::Justification::centredLeft, true);

    const double contentLen = (contentLengthBeats_ > 0.05) ? contentLengthBeats_ : std::max(0.25, lengthBeats_);

    if (isMidi_) {
        g.setColour(Palette::textPrimary.withAlpha(0.84f));
        double basePhase = std::fmod(offsetBeats_, contentLen);
        if (basePhase < 0.0) basePhase += contentLen;
        const int numReps = std::max(1, static_cast<int>(std::ceil((lengthBeats_ + basePhase) / contentLen)));
        for (int rep = 0; rep < numReps; ++rep) {
            const double repShift = static_cast<double>(rep) * contentLen - basePhase;
            for (const auto& n : midiPreview_) {
                if (n.muted) continue;
                const double localStart = n.startBeat + repShift;
                const double localEnd = localStart + n.lengthBeats;
                if (localEnd <= 0.0 || localStart >= lengthBeats_) continue;
                const double visStart = std::max(0.0, localStart);
                const double visEnd = std::min(lengthBeats_, localEnd);
                const float nx = static_cast<float>(visStart * pixelsPerBeat_);
                const float nw = std::max(2.0f, static_cast<float>((visEnd - visStart) * pixelsPerBeat_));
                const float ny = bounds.getBottom() - (static_cast<float>(n.pitch - 24) / 72.0f) * bounds.getHeight();
                g.fillRect(bounds.getX() + nx, juce::jlimit(bounds.getY(), bounds.getBottom() - 3.0f, ny), nw, 2.5f);
            }
        }
    } else if (audioPreview_ && audioPreview_->getNumSamples() > 0) {
        g.setColour(Palette::recessedBg.withAlpha(0.80f));
        const float midY = bounds.getCentreY();
        const int numSamples = audioPreview_->getNumSamples();
        const float* ch0 = audioPreview_->getReadPointer(0);
        const int w = std::max(1, static_cast<int>(bounds.getWidth()) - 4);
        for (int px = 0; px < w; ++px) {
            const double b0 = offsetBeats_ + static_cast<double>(px) / pixelsPerBeat_;
            const double b1 = offsetBeats_ + static_cast<double>(px + 1) / pixelsPerBeat_;
            double wb0 = std::fmod(b0, contentLen);
            if (wb0 < 0.0) wb0 += contentLen;
            double wb1 = wb0 + (b1 - b0);
            const int s0 = std::clamp(static_cast<int>((wb0 / contentLen) * numSamples), 0, numSamples - 1);
            const int s1 = std::clamp(std::max(s0 + 1, static_cast<int>((wb1 / contentLen) * numSamples)), s0 + 1, numSamples);
            float peak = 0.0f;
            const int step = std::max(1, (s1 - s0) / 16);
            for (int s = s0; s < s1; s += step) {
                peak = std::max(peak, std::abs(ch0[s]));
            }
            const float h = std::min(1.0f, peak) * bounds.getHeight() * 0.45f;
            g.drawVerticalLine(static_cast<int>(bounds.getX()) + 2 + px, midY - h, midY + h);
        }
    } else {
        g.setColour(Palette::recessedBg.withAlpha(0.65f));
        const float midY = bounds.getCentreY();
        const int w = static_cast<int>(bounds.getWidth());
        for (int x = 2; x < w - 2; x += 3) {
            const float amp = 0.25f + 0.65f * std::abs(std::sin(static_cast<float>(x) * 0.19f) * std::cos(static_cast<float>(x) * 0.07f));
            const float h = amp * bounds.getHeight() * 0.42f;
            g.drawVerticalLine(static_cast<int>(bounds.getX()) + x, midY - h, midY + h);
        }
    }

    // Loop-restart notches at every underlying content boundary
    const auto loopBoundaries = ClipLoopMath::computeLoopBoundaryOffsets(offsetBeats_, lengthBeats_, contentLen);
    if (!loopBoundaries.empty()) {
        g.setColour(Palette::textPrimary.withAlpha(0.60f));
        for (double lb : loopBoundaries) {
            const float lx = bounds.getX() + static_cast<float>(lb * pixelsPerBeat_);
            if (lx <= bounds.getX() + 2.0f || lx >= bounds.getRight() - 2.0f) continue;
            // Subtle vertical seam line
            g.setColour(Palette::textPrimary.withAlpha(0.28f));
            g.drawVerticalLine(static_cast<int>(std::round(lx)), bounds.getY(), bounds.getBottom());
            // Top & bottom loop-restart notches
            g.setColour(Palette::accentAmber.withAlpha(0.90f));
            juce::Path topNotch;
            topNotch.addTriangle(lx - 3.5f, bounds.getY(), lx + 3.5f, bounds.getY(), lx, bounds.getY() + 5.0f);
            g.fillPath(topNotch);
            juce::Path botNotch;
            botNotch.addTriangle(lx - 3.5f, bounds.getBottom(), lx + 3.5f, bounds.getBottom(), lx, bounds.getBottom() - 5.0f);
            g.fillPath(botNotch);
        }
    }

    // Fade-in / Fade-out visual envelopes + draggable handles
    if (!isMidi_ && (fadeInBeats_ > 0.0 || fadeOutBeats_ > 0.0 || showFadeHandles_)) {
        const auto full = getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(Palette::recessedBg.withAlpha(0.45f));
        if (fadeInBeats_ > 0.0) {
            const float fw = std::min(full.getWidth(), static_cast<float>(fadeInBeats_ * pixelsPerBeat_));
            juce::Path p;
            p.addTriangle(full.getX(), full.getY(), full.getX() + fw, full.getY(), full.getX(), full.getBottom());
            g.fillPath(p);
        }
        if (fadeOutBeats_ > 0.0) {
            const float fw = std::min(full.getWidth(), static_cast<float>(fadeOutBeats_ * pixelsPerBeat_));
            juce::Path p;
            p.addTriangle(full.getRight(), full.getY(), full.getRight() - fw, full.getY(), full.getRight(), full.getBottom());
            g.fillPath(p);
        }
        if (showFadeHandles_) {
            const float finX = std::clamp(static_cast<float>(fadeInBeats_ * pixelsPerBeat_), 5.0f, full.getWidth() * 0.45f);
            const float foutX = std::clamp(full.getRight() - static_cast<float>(fadeOutBeats_ * pixelsPerBeat_), full.getWidth() * 0.55f, full.getRight() - 5.0f);
            g.setColour(Palette::accentAmber);
            g.fillRect(finX - 4.0f, 16.0f, 8.0f, 8.0f);
            g.fillRect(foutX - 4.0f, 16.0f, 8.0f, 8.0f);
        }
    }

    g.setColour(isSelected_ ? Palette::accentAmber : col.brighter(0.25f));
    g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(0.5f), 3.0f, isSelected_ ? 2.0f : 1.0f);
}

void ClipComponent::mouseMove(const juce::MouseEvent& e) {
    if (!isMidi_ && showFadeHandles_ && e.y >= 14 && e.y <= 26) {
        const float finX = std::clamp(static_cast<float>(fadeInBeats_ * pixelsPerBeat_), 4.0f, static_cast<float>(getWidth()) * 0.45f);
        const float foutX = std::clamp(static_cast<float>(getWidth()) - static_cast<float>(fadeOutBeats_ * pixelsPerBeat_),
                                       static_cast<float>(getWidth()) * 0.55f, static_cast<float>(getWidth()) - 4.0f);
        if (std::abs(e.x - finX) <= 7.0f || std::abs(e.x - foutX) <= 7.0f) {
            setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
            return;
        }
    }
    const bool inEdgeZone = (e.y <= kTitleBarHeight + 8);
    if (inEdgeZone && (e.x <= 8 || e.x >= getWidth() - 10)) {
        setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
    } else if (e.y <= kTitleBarHeight) {
        setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    } else {
        setMouseCursor(juce::MouseCursor::IBeamCursor);
    }
}

void ClipComponent::mouseDown(const juce::MouseEvent& e) {
    const auto pe = getParentComponent() ? e.getEventRelativeTo(getParentComponent()) : e;
    dragStartParentX_ = pe.x;
    dragLastParentX_ = pe.x;
    dragLastParentY_ = pe.y;
    didDrag_ = false;
    dragAction_ = DragAction::None;

    if (!e.mods.isPopupMenu()) {
        if (!isMidi_ && showFadeHandles_ && e.y >= 14 && e.y <= 26) {
            const float finX = std::clamp(static_cast<float>(fadeInBeats_ * pixelsPerBeat_), 4.0f, static_cast<float>(getWidth()) * 0.45f);
            const float foutX = std::clamp(static_cast<float>(getWidth()) - static_cast<float>(fadeOutBeats_ * pixelsPerBeat_),
                                           static_cast<float>(getWidth()) * 0.55f, static_cast<float>(getWidth()) - 4.0f);
            if (std::abs(e.x - finX) <= 7.0f) {
                dragAction_ = DragAction::FadeInHandle;
            } else if (std::abs(e.x - foutX) <= 7.0f) {
                dragAction_ = DragAction::FadeOutHandle;
            }
        }
        if (dragAction_ == DragAction::None) {
            const bool inEdgeZone = (e.y <= kTitleBarHeight + 8);
            if (!isMidi_ && (e.mods.isCtrlDown() || e.mods.isCommandDown()) && e.mods.isAltDown()) {
                dragAction_ = DragAction::SlipContent;
            } else if (e.y > kTitleBarHeight && e.mods.isShiftDown()) {
                // Shift-drag starting anywhere in the lower clip body highlights a time selection
                dragAction_ = DragAction::TimeSelect;
                if (onBodyShiftDragStart) {
                    onBodyShiftDragStart(pe.x);
                }
                return;
            } else if (inEdgeZone && e.x >= getWidth() - 10) {
                dragAction_ = DragAction::ResizeRight;
                stretchMode_ = (e.mods.isShiftDown() || e.mods.isAltDown());
            } else if (inEdgeZone && e.x <= 8) {
                dragAction_ = DragAction::TrimLeft;
            } else if (e.y <= kTitleBarHeight) {
                dragAction_ = DragAction::Move;
            } else {
                // Lower clip body (including Beat 1 left edge): Ableton-style playhead placement
                if (onBodyClickedForPlayhead) {
                    onBodyClickedForPlayhead(pe.x, e.mods.isAltDown());
                }
                return;
            }
        }
    }

    if (onSelectClip) {
        onSelectClip(clipId_, trackId_, e.mods.isShiftDown(), e.mods.isCommandDown() || e.mods.isCtrlDown());
    }

    if (e.mods.isPopupMenu()) {
        juce::PopupMenu menu;
        menu.addItem(1, isMidi_ ? "Open in Piano Roll" : "Open in Clip Editor");
        menu.addSeparator();
        menu.addItem(7, "Cut (Ctrl+X)");
        menu.addItem(8, "Copy (Ctrl+C)");
        menu.addItem(2, "Duplicate (Ctrl+D)");
        menu.addItem(3, "Split at Playhead (Ctrl+E)");
        menu.addItem(10, "Consolidate (Ctrl+J)");
        if (isMidi_) {
            menu.addItem(15, "Bounce Clip to Audio (Ctrl+B)");
        }
        menu.addSeparator();
        menu.addItem(11, isMuted_ ? "Activate Clip (0)" : "Deactivate / Mute Clip (0)");
        if (!isMidi_) {
            menu.addItem(16, "Clean Audio (Hum + Denoise)...");
            menu.addItem(9, "Toggle Loop Clip");
            menu.addItem(12, isReversed_ ? "Un-Reverse Audio (R)" : "Reverse Audio (R)");
            menu.addItem(13, "Add 1/4 Beat Fade In/Out");
            menu.addItem(14, "Clear Fades");
        }
        menu.addItem(4, "Stretch 2x (Half Speed)");
        menu.addItem(5, "Squash 0.5x (Double Speed)");
        menu.addSeparator();
        menu.addItem(6, "Delete (Del)");

        juce::Component::SafePointer<ClipComponent> safeThis(this);
        const std::string cid = clipId_;
        const std::string tid = trackId_;
        const bool midi = isMidi_;
        const juce::Rectangle<int> anchor(e.getScreenX(), e.getScreenY(), 1, 1);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(anchor),
            [safeThis, cid, tid, midi](int res) {
                if (!safeThis) return;
                switch (res) {
                    case 1: if (safeThis->onDoubleClickClip) safeThis->onDoubleClickClip(cid, tid, midi); break;
                    case 2: if (safeThis->onDuplicateClip) safeThis->onDuplicateClip(cid); break;
                    case 3: if (safeThis->onSplitClip) safeThis->onSplitClip(cid); break;
                    case 4: if (safeThis->onStretchByFactor) safeThis->onStretchByFactor(cid, 2.0); break;
                    case 5: if (safeThis->onStretchByFactor) safeThis->onStretchByFactor(cid, 0.5); break;
                    case 6: if (safeThis->onDeleteClip) safeThis->onDeleteClip(cid); break;
                    case 7: if (safeThis->onCutClip) safeThis->onCutClip(cid); break;
                    case 8: if (safeThis->onCopyClip) safeThis->onCopyClip(cid); break;
                    case 9: if (safeThis->onToggleLoopClip) safeThis->onToggleLoopClip(cid); break;
                    case 10: if (safeThis->onConsolidateClip) safeThis->onConsolidateClip(cid); break;
                    case 11: if (safeThis->onToggleMuteClip) safeThis->onToggleMuteClip(cid); break;
                    case 12: if (safeThis->onReverseClip) safeThis->onReverseClip(cid); break;
                    case 13: if (safeThis->onSetClipFades) safeThis->onSetClipFades(cid, 0.25, 0.25); break;
                    case 14: if (safeThis->onSetClipFades) safeThis->onSetClipFades(cid, 0.0, 0.0); break;
                    case 15: if (safeThis->onBounceClipToAudio) safeThis->onBounceClipToAudio(cid); break;
                    case 16: if (safeThis->onCleanAudioClip) safeThis->onCleanAudioClip(cid); break;
                    default: break;
                }
            });
    }
}

void ClipComponent::mouseDoubleClick(const juce::MouseEvent& e) {
    // Double-clicking near the left edge of a clip places the playhead at that edge (e.g. Beat 1)
    if (e.x <= 10 && onBodyClickedForPlayhead) {
        const auto pe = getParentComponent() ? e.getEventRelativeTo(getParentComponent()) : e;
        onBodyClickedForPlayhead(pe.x, e.mods.isAltDown());
        return;
    }
    if (onDoubleClickClip) {
        onDoubleClickClip(clipId_, trackId_, isMidi_);
    }
}

void ClipComponent::mouseDrag(const juce::MouseEvent& e) {
    if (e.mods.isPopupMenu() || dragAction_ == DragAction::None) return;
    const auto pe = getParentComponent() ? e.getEventRelativeTo(getParentComponent()) : e;
    if (dragAction_ == DragAction::TimeSelect) {
        didDrag_ = true;
        if (onBodyShiftDragUpdate) onBodyShiftDragUpdate(pe.x);
        return;
    }
    const int dx = pe.x - dragLastParentX_;
    const int dy = pe.y - dragLastParentY_;

    if (dragAction_ == DragAction::FadeInHandle) {
        fadeInBeats_ = std::clamp(static_cast<double>(e.x) / pixelsPerBeat_, 0.0, lengthBeats_ * 0.5);
        didDrag_ = true;
        repaint();
        return;
    }
    if (dragAction_ == DragAction::FadeOutHandle) {
        fadeOutBeats_ = std::clamp(static_cast<double>(getWidth() - e.x) / pixelsPerBeat_, 0.0, lengthBeats_ * 0.5);
        didDrag_ = true;
        repaint();
        return;
    }

    if (std::abs(dx) >= 1 || (dragAction_ == DragAction::Move && std::abs(dy) >= 4)) {
        const double totalDeltaBeats = static_cast<double>(pe.x - dragStartParentX_) / pixelsPerBeat_;
        const double stepDeltaBeats = static_cast<double>(dx) / pixelsPerBeat_;
        dragLastParentX_ = pe.x;
        dragLastParentY_ = pe.y;
        didDrag_ = true;

        if (dragAction_ == DragAction::ResizeRight) {
            stretchMode_ = (e.mods.isShiftDown() || e.mods.isAltDown());
            if (onResizeOrStretchClip) {
                onResizeOrStretchClip(clipId_, totalDeltaBeats, stretchMode_, false);
            }
        } else if (dragAction_ == DragAction::TrimLeft) {
            if (onTrimLeftEdge) {
                onTrimLeftEdge(clipId_, totalDeltaBeats, false);
            }
        } else if (dragAction_ == DragAction::SlipContent) {
            if (onSlipClipContent) {
                onSlipClipContent(clipId_, stepDeltaBeats, false);
            }
        } else if (dragAction_ == DragAction::Move && onMoveClip) {
            onMoveClip(clipId_, totalDeltaBeats, pe.y, false);
        }
    }
}

void ClipComponent::mouseUp(const juce::MouseEvent& e) {
    if (dragAction_ == DragAction::TimeSelect) {
        if (onBodyShiftDragEnd) onBodyShiftDragEnd();
        didDrag_ = false;
        dragAction_ = DragAction::None;
        stretchMode_ = false;
        return;
    }
    if (didDrag_) {
        const auto pe = getParentComponent() ? e.getEventRelativeTo(getParentComponent()) : e;
        const double totalDeltaBeats = static_cast<double>(pe.x - dragStartParentX_) / pixelsPerBeat_;
        if (dragAction_ == DragAction::FadeInHandle || dragAction_ == DragAction::FadeOutHandle) {
            if (onSetClipFades) onSetClipFades(clipId_, fadeInBeats_, fadeOutBeats_);
        } else if (dragAction_ == DragAction::ResizeRight && onResizeOrStretchClip) {
            onResizeOrStretchClip(clipId_, totalDeltaBeats, stretchMode_, true);
        } else if (dragAction_ == DragAction::TrimLeft && onTrimLeftEdge) {
            onTrimLeftEdge(clipId_, totalDeltaBeats, true);
        } else if (dragAction_ == DragAction::SlipContent && onSlipClipContent) {
            onSlipClipContent(clipId_, 0.0, true);
        } else if (dragAction_ == DragAction::Move && onMoveClip) {
            onMoveClip(clipId_, totalDeltaBeats, pe.y, true);
        }
    }
    didDrag_ = false;
    dragAction_ = DragAction::None;
    stretchMode_ = false;
}

} // namespace angeldaw
