#include "BottomDockContainer.h"

#include "../theme/AngelDawLookAndFeel.h"

namespace angeldaw {

BottomDockContainer::BottomDockContainer(ProjectModel& project, AudioEngine& audioEngine)
    : audioClipEditor_(project, &audioEngine.getAudioCache()),
      pianoRoll_(project, &audioEngine),
      drumSequencer_(project, audioEngine),
      mixer_(project, audioEngine),
      fxChain_(project, audioEngine) {
    addChildComponent(audioClipEditor_);
    addChildComponent(pianoRoll_);
    addChildComponent(drumSequencer_);
    addChildComponent(mixer_);
    addChildComponent(fxChain_);

    addChildComponent(splitter1_);
    addChildComponent(splitter2_);

    auto adjustSlotHeight = [this](juce::Component* comp, int delta) {
        if (!comp) return;
        int& h = heightRefFor(comp);
        h = juce::jlimit(getMinHeightFor(comp), getMaxHeightFor(comp), h + delta);
    };

    splitter1_.onDragged = [this, adjustSlotHeight](int delta) {
        if (activeRows_.size() >= 2) {
            adjustSlotHeight(activeRows_[0], delta);
            adjustSlotHeight(activeRows_[1], -delta);
            resized();
        }
    };
    splitter2_.onDragged = [this, adjustSlotHeight](int delta) {
        if (activeRows_.size() >= 3) {
            adjustSlotHeight(activeRows_[1], delta);
            adjustSlotHeight(activeRows_[2], -delta);
            resized();
        }
    };

    audioClipEditor_.onPopOutRequested = [this]() { popOutPanel(&audioClipEditor_, "Audio Clip Editor"); };
    pianoRoll_.onPopOutRequested = [this]() { popOutPanel(&pianoRoll_, "Piano Roll"); };
    drumSequencer_.onPopOutRequested = [this]() { popOutPanel(&drumSequencer_, "Drum Sequencer"); };
    mixer_.onPopOutRequested = [this]() { popOutPanel(&mixer_, "Mixer"); };
    fxChain_.onPopOutRequested = [this]() { popOutPanel(&fxChain_, "FX Chain"); };
}

BottomDockContainer::~BottomDockContainer() {
    poppedWindows_.clear();
}

void BottomDockContainer::applyPanelState(const BottomPanelState& state) {
    state_ = state;
    mixer_.setFullScreenMode(state_.fullScreenMixerMode);
    resized();
    repaint();
}

int BottomDockContainer::getMinHeightFor(const juce::Component* comp) const noexcept {
    if (comp == &fxChain_)       return 140;
    if (comp == &audioClipEditor_) return 180;
    if (comp == &drumSequencer_) return 210;
    if (comp == &pianoRoll_)     return 260;
    if (comp == &mixer_)         return 180;
    return 140;
}

int BottomDockContainer::getMaxHeightFor(const juce::Component* comp) const noexcept {
    if (comp == &fxChain_)       return 420;
    if (comp == &audioClipEditor_) return 520;
    if (comp == &drumSequencer_) return 560;
    if (comp == &pianoRoll_)     return 640;
    if (comp == &mixer_)         return 500;
    return 520;
}

int BottomDockContainer::getHeightFor(const juce::Component* comp) const noexcept {
    if (comp == &fxChain_)         return fxChainHeight_;
    if (comp == &audioClipEditor_) return audioEditorHeight_;
    if (comp == &drumSequencer_)   return drumSequencerHeight_;
    if (comp == &pianoRoll_)       return pianoRollHeight_;
    if (comp == &mixer_)           return mixerHeight_;
    return fxChainHeight_;
}

int& BottomDockContainer::heightRefFor(juce::Component* comp) noexcept {
    if (comp == &fxChain_)         return fxChainHeight_;
    if (comp == &audioClipEditor_) return audioEditorHeight_;
    if (comp == &drumSequencer_)   return drumSequencerHeight_;
    if (comp == &pianoRoll_)       return pianoRollHeight_;
    return mixerHeight_;
}

int BottomDockContainer::getMaxDockHeight(int totalWindowHeight) noexcept {
    constexpr int kTopBarHeight = 44;
    constexpr int kDockSplitterHeight = 4;
    const int minArrangementH = std::max(260, static_cast<int>(std::round(static_cast<double>(totalWindowHeight) * 0.35)));
    const int maxDock = totalWindowHeight - kTopBarHeight - kDockSplitterHeight - minArrangementH;
    return std::max(140, maxDock);
}

int BottomDockContainer::getPreferredHeight(int totalWindowHeight) const {
    if (!state_.isAnyDockedVisible()) return 0;
    if (state_.fullScreenMixerMode) return totalWindowHeight - 44;

    int h = 0;
    int visibleCount = 0;
    if (state_.audioClipEditorVisible && audioClipEditor_.getParentComponent() == this) {
        h += audioEditorHeight_;
        ++visibleCount;
    } else if (state_.drumSequencerVisible && drumSequencer_.getParentComponent() == this) {
        h += drumSequencerHeight_;
        ++visibleCount;
    } else if (state_.pianoRollVisible && pianoRoll_.getParentComponent() == this) {
        h += pianoRollHeight_;
        ++visibleCount;
    }
    if (state_.mixerVisible && mixer_.getParentComponent() == this) {
        h += mixerHeight_;
        ++visibleCount;
    }
    if (state_.fxChainVisible && fxChain_.getParentComponent() == this) {
        h += fxChainHeight_;
        ++visibleCount;
    }
    if (visibleCount > 1) {
        h += (visibleCount - 1) * 4;
    }
    return juce::jlimit(0, getMaxDockHeight(totalWindowHeight), h);
}

void BottomDockContainer::adjustTotalHeight(int deltaPx, int totalWindowHeight) {
    if (activeRows_.empty()) return;
    // Dragging top splitter upward (negative deltaPx) increases dock height
    const int delta = -deltaPx;
    juce::Component* top = activeRows_.front();
    int& h = heightRefFor(top);
    const int maxAllowed = std::min(getMaxHeightFor(top), getMaxDockHeight(totalWindowHeight));
    h = juce::jlimit(getMinHeightFor(top), std::max(getMinHeightFor(top), maxAllowed), h + delta);
    if (onLayoutChanged) onLayoutChanged();
}

void BottomDockContainer::popOutPanel(juce::Component* panel, const juce::String& title) {
    if (!panel) return;
    removeChildComponent(panel);

    class PanelPopWindow : public juce::DocumentWindow {
    public:
        PanelPopWindow(const juce::String& t, juce::Component* content, BottomDockContainer* owner)
            : DocumentWindow(t, Palette::panelBg, DocumentWindow::closeButton),
              content_(content), owner_(owner) {
            setUsingNativeTitleBar(true);
            setContentNonOwned(content_, false);
            centreWithSize(860, 320);
            setVisible(true);
        }
        void closeButtonPressed() override {
            setVisible(false);
            setContentNonOwned(nullptr, false);
            juce::Component::SafePointer<BottomDockContainer> safeOwner(owner_);
            juce::Component::SafePointer<juce::Component> safeContent(content_);
            auto* winPtr = this;
            juce::MessageManager::callAsync([safeOwner, safeContent, winPtr]() {
                if (safeOwner) {
                    safeOwner->reDockPoppedWindow(winPtr, safeContent.getComponent());
                }
            });
        }
    private:
        juce::Component* content_;
        BottomDockContainer* owner_;
    };

    poppedWindows_.push_back(std::make_unique<PanelPopWindow>(title, panel, this));
    resized();
    if (onLayoutChanged) onLayoutChanged();
}

void BottomDockContainer::reDockPoppedWindow(juce::DocumentWindow* win, juce::Component* panel) {
    if (panel) {
        addChildComponent(panel);
    }
    poppedWindows_.erase(
        std::remove_if(poppedWindows_.begin(), poppedWindows_.end(),
                       [win](const auto& ptr) { return ptr.get() == win; }),
        poppedWindows_.end());
    resized();
    if (onLayoutChanged) onLayoutChanged();
}

void BottomDockContainer::paint(juce::Graphics& g) {
    g.fillAll(Palette::panelBg);
}

void BottomDockContainer::resized() {
    auto area = getLocalBounds();
    activeRows_.clear();

    const bool showAudioEd = state_.audioClipEditorVisible && audioClipEditor_.getParentComponent() == this;
    const bool showDrumSeq = state_.drumSequencerVisible && !showAudioEd && drumSequencer_.getParentComponent() == this;
    const bool showPiano = state_.pianoRollVisible && !showAudioEd && !showDrumSeq && pianoRoll_.getParentComponent() == this;
    const bool showMixer = state_.mixerVisible && mixer_.getParentComponent() == this;
    const bool showFx = state_.fxChainVisible && fxChain_.getParentComponent() == this;

    audioClipEditor_.setVisible(showAudioEd);
    drumSequencer_.setVisible(showDrumSeq);
    pianoRoll_.setVisible(showPiano);
    mixer_.setVisible(showMixer);
    fxChain_.setVisible(showFx);

    if (showAudioEd) activeRows_.push_back(&audioClipEditor_);
    if (showDrumSeq) activeRows_.push_back(&drumSequencer_);
    if (showPiano)   activeRows_.push_back(&pianoRoll_);
    if (showMixer)   activeRows_.push_back(&mixer_);
    if (showFx)      activeRows_.push_back(&fxChain_);

    splitter1_.setVisible(activeRows_.size() >= 2 && !state_.fullScreenMixerMode);
    splitter2_.setVisible(activeRows_.size() >= 3 && !state_.fullScreenMixerMode);

    if (activeRows_.empty()) return;

    if (state_.fullScreenMixerMode && showMixer && showFx) {
        const int fxH = std::min(fxChainHeight_, area.getHeight() / 3);
        fxChain_.setBounds(area.removeFromBottom(fxH));
        splitter1_.setVisible(true);
        splitter1_.setBounds(area.removeFromBottom(4));
        mixer_.setBounds(area);
        return;
    }

    const int splitterH = 4;
    const int numSplitters = static_cast<int>(activeRows_.size()) - 1;
    const int availH = std::max(60, area.getHeight() - numSplitters * splitterH);

    int sumPref = 0;
    int sumMin = 0;
    for (auto* c : activeRows_) {
        sumPref += getHeightFor(c);
        sumMin += getMinHeightFor(c);
    }

    for (size_t i = 0; i < activeRows_.size(); ++i) {
        if (i == activeRows_.size() - 1) {
            activeRows_[i]->setBounds(area);
        } else {
            auto* comp = activeRows_[i];
            const int prefH = getHeightFor(comp);
            const int minH = getMinHeightFor(comp);
            int rh = prefH;
            if (availH >= sumPref && sumPref > 0) {
                rh = static_cast<int>(std::round(static_cast<double>(prefH) * (static_cast<double>(availH) / static_cast<double>(sumPref))));
            } else if (availH >= sumMin && sumPref > sumMin) {
                const double t = static_cast<double>(availH - sumMin) / static_cast<double>(sumPref - sumMin);
                rh = minH + static_cast<int>(std::round(static_cast<double>(prefH - minH) * t));
            } else if (sumMin > 0) {
                rh = std::max(60, static_cast<int>(std::round(static_cast<double>(minH) * (static_cast<double>(availH) / static_cast<double>(sumMin)))));
            }
            activeRows_[i]->setBounds(area.removeFromTop(rh));
            auto* sp = (i == 0) ? &splitter1_ : &splitter2_;
            sp->setBounds(area.removeFromTop(splitterH));
        }
    }
}

} // namespace angeldaw
