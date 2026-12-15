#pragma once

#include "../../model/ClipModel.h"

#include <functional>
#include <memory>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

class ClipComponent : public juce::Component {
public:
    ClipComponent(std::string clipId,
                  std::string trackId,
                  std::string name,
                  std::string colorHex,
                  bool isMidi,
                  bool isSelected,
                  double startBeat,
                  double lengthBeats,
                  double pixelsPerBeat,
                  bool isMuted = false,
                  bool isReversed = false,
                  double fadeInBeats = 0.0,
                  double fadeOutBeats = 0.0,
                  bool showFadeHandles = false,
                  std::vector<MidiNote> midiPreview = {},
                  std::shared_ptr<const juce::AudioBuffer<float>> audioPreview = {},
                  double offsetBeats = 0.0,
                  double contentLengthBeats = 0.0);

    const std::string& getClipId() const noexcept { return clipId_; }
    void setSelected(bool selected) {
        if (isSelected_ != selected) {
            isSelected_ = selected;
            repaint();
        }
    }
    void setShowFadeHandles(bool show) {
        if (showFadeHandles_ != show) {
            showFadeHandles_ = show;
            repaint();
        }
    }

    void paint(juce::Graphics& g) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

    std::function<void(const std::string& clipId, const std::string& trackId, bool shiftHeld, bool ctrlHeld)> onSelectClip;
    std::function<void(int parentX, bool altDown)> onBodyClickedForPlayhead;
    std::function<void(int parentX)> onBodyShiftDragStart;
    std::function<void(int parentX)> onBodyShiftDragUpdate;
    std::function<void()> onBodyShiftDragEnd;
    std::function<void(const std::string& clipId, const std::string& trackId, bool isMidi)> onDoubleClickClip;
    std::function<void(const std::string& clipId, double deltaBeats, int parentY, bool commit)> onMoveClip;
    std::function<void(const std::string& clipId, double deltaBeats, bool stretchMode, bool commit)> onResizeOrStretchClip;
    std::function<void(const std::string& clipId, double deltaBeats, bool commit)> onTrimLeftEdge;
    std::function<void(const std::string& clipId, double deltaBeats, bool commit)> onSlipClipContent;
    std::function<void(const std::string& clipId, double factor)> onStretchByFactor;
    std::function<void(const std::string& clipId)> onCopyClip;
    std::function<void(const std::string& clipId)> onCutClip;
    std::function<void(const std::string& clipId)> onDuplicateClip;
    std::function<void(const std::string& clipId)> onSplitClip;
    std::function<void(const std::string& clipId)> onToggleLoopClip;
    std::function<void(const std::string& clipId)> onToggleMuteClip;
    std::function<void(const std::string& clipId)> onReverseClip;
    std::function<void(const std::string& clipId)> onConsolidateClip;
    std::function<void(const std::string& clipId)> onBounceClipToAudio;
    std::function<void(const std::string& clipId)> onCleanAudioClip;
    std::function<void(const std::string& clipId, double fadeIn, double fadeOut)> onSetClipFades;
    std::function<void(const std::string& clipId)> onDeleteClip;

private:
    static constexpr int kTitleBarHeight = 16;

    enum class DragAction { None, Move, ResizeRight, TrimLeft, SlipContent, FadeInHandle, FadeOutHandle, TimeSelect };

    std::string clipId_;
    std::string trackId_;
    std::string name_;
    std::string colorHex_;
    bool isMidi_ = false;
    bool isSelected_ = false;
    bool isMuted_ = false;
    bool isReversed_ = false;
    bool showFadeHandles_ = false;
    double fadeInBeats_ = 0.0;
    double fadeOutBeats_ = 0.0;
    double startBeat_ = 0.0;
    double lengthBeats_ = 4.0;
    double offsetBeats_ = 0.0;
    double contentLengthBeats_ = 0.0;
    double pixelsPerBeat_ = 24.0;
    std::vector<MidiNote> midiPreview_;
    std::shared_ptr<const juce::AudioBuffer<float>> audioPreview_;

    DragAction dragAction_ = DragAction::None;
    bool stretchMode_ = false;
    bool didDrag_ = false;
    int dragStartParentX_ = 0;
    int dragLastParentX_ = 0;
    int dragLastParentY_ = 0;
};

} // namespace angeldaw
