#pragma once

#include "../../audio/AudioEngine.h"
#include "../../model/FxRackModel.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

class RightBrowserPanel : public juce::Component {
public:
    explicit RightBrowserPanel(AudioEngine& audioEngine);
    ~RightBrowserPanel() override;

    void refreshFxTree();
    void refreshFileTree();
    void refreshRacksTree();
    void setActiveTab(int tabIndex);

    void paint(juce::Graphics& g) override;
    void resized() override;

    std::function<void(const DiscoveredPluginInfo& info)> onAddPluginRequested;
    std::function<void(const juce::File& file)> onInsertFileRequested;
    std::function<void(const std::string& rackName, bool append)> onLoadRackRequested;
    std::function<void()> onSaveCurrentChainAsRackRequested;

private:
    void loadLinkedFolders();
    void saveLinkedFolders() const;
    void addLinkedFolder();
    void removeSelectedFolder();

    AudioEngine& audioEngine_;

    juce::TextButton filesTabBtn_{"Files"};
    juce::TextButton fxTabBtn_{"FX"};
    juce::TextButton racksTabBtn_{"Racks"};
    int activeTab_ = 0; // 0 = Files, 1 = FX, 2 = Racks

    // Files tab controls
    class AuditionPreviewBar : public juce::Component,
                               private juce::Timer {
    public:
        explicit AuditionPreviewBar(AudioEngine& audioEngine);
        ~AuditionPreviewBar() override;

        void paint(juce::Graphics& g) override;
        void resized() override;
        void mouseDown(const juce::MouseEvent& e) override;
        void mouseDrag(const juce::MouseEvent& e) override;

    private:
        void timerCallback() override;
        juce::Rectangle<int> getWaveformBounds() const;
        void scrubAtX(int x, bool startPlayback);

        AudioEngine& audioEngine_;
        class TransportIconBtn;
        std::unique_ptr<TransportIconBtn> playPauseBtn_;
        std::unique_ptr<TransportIconBtn> stopBtn_;
    };

    juce::Component filesContainer_;
    juce::TextEditor fileSearchBox_;
    juce::TextButton linkFolderBtn_{"+ Link Folder"};
    juce::TextButton unlinkFolderBtn_{"-"};
    juce::TextButton auditionBtn_{"Audition"};
    juce::TreeView fileTree_;
    AuditionPreviewBar auditionBar_;
    std::unique_ptr<juce::TreeViewItem> fileRootItem_;
    std::vector<std::string> linkedFolders_;
    std::unique_ptr<juce::FileChooser> folderChooser_;

    // FX tab controls
    juce::Component fxContainer_;
    juce::TextEditor fxSearchBox_;
    juce::TextButton scanBtn_{"Scan"};
    juce::Label scanProgressLabel_;
    juce::TreeView fxTree_;
    std::unique_ptr<juce::TreeViewItem> fxRootItem_;

    // Racks tab controls
    juce::Component racksContainer_;
    juce::TextEditor racksSearchBox_;
    juce::TextButton saveChainBtn_{"+ Save Chain"};
    juce::TreeView racksTree_;
    std::unique_ptr<juce::TreeViewItem> racksRootItem_;
};

} // namespace angeldaw
