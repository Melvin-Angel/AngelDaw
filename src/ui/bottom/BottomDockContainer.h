#pragma once

#include "../../app/CommandManager.h"
#include "AudioClipEditorPanel.h"
#include "DrumSequencerPanel.h"
#include "FxChainPanel.h"
#include "MixerPanel.h"
#include "PianoRollPanel.h"
#include "SplitterBar.h"

#include <functional>
#include <memory>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

class BottomDockContainer : public juce::Component {
public:
    BottomDockContainer(ProjectModel& project, AudioEngine& audioEngine);
    ~BottomDockContainer() override;

    void applyPanelState(const BottomPanelState& state);
    int getPreferredHeight(int totalWindowHeight) const;
    void adjustTotalHeight(int deltaPx, int totalWindowHeight);

    AudioClipEditorPanel& getAudioClipEditor() noexcept { return audioClipEditor_; }
    PianoRollPanel& getPianoRoll() noexcept { return pianoRoll_; }
    DrumSequencerPanel& getDrumSequencer() noexcept { return drumSequencer_; }
    MixerPanel& getMixer() noexcept { return mixer_; }
    FxChainPanel& getFxChain() noexcept { return fxChain_; }

    void paint(juce::Graphics& g) override;
    void resized() override;

    std::function<void()> onLayoutChanged;

private:
    void popOutPanel(juce::Component* panel, const juce::String& title);
    void reDockPoppedWindow(juce::DocumentWindow* win, juce::Component* panel);
    int getMinHeightFor(const juce::Component* comp) const noexcept;
    int getMaxHeightFor(const juce::Component* comp) const noexcept;
    int getHeightFor(const juce::Component* comp) const noexcept;
    int& heightRefFor(juce::Component* comp) noexcept;
    static int getMaxDockHeight(int totalWindowHeight) noexcept;

    BottomPanelState state_;
    AudioClipEditorPanel audioClipEditor_;
    PianoRollPanel pianoRoll_;
    DrumSequencerPanel drumSequencer_;
    MixerPanel mixer_;
    FxChainPanel fxChain_;

    int audioEditorHeight_ = 235;
    int pianoRollHeight_ = 370;
    int drumSequencerHeight_ = 280;
    int mixerHeight_ = 240;
    int fxChainHeight_ = 175;

    SplitterBar splitter1_{true};
    SplitterBar splitter2_{true};
    std::vector<juce::Component*> activeRows_;

    std::vector<std::unique_ptr<juce::DocumentWindow>> poppedWindows_;
};

} // namespace angeldaw
