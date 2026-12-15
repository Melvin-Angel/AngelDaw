#pragma once

#include "../../audio/AudioEngine.h"
#include "../../audio/native/cleanup/AudioCleanupDsp.h"
#include "../../model/ProjectModel.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

enum class CleanupScope {
    SelectedClips = 0,
    EntireTrack,
    AllRecordedTakes
};

class AudioCleanupWindow : public juce::DocumentWindow {
public:
    struct Callbacks {
        std::function<std::filesystem::path()> getProjectDir;
        std::function<std::vector<std::string>()> getSelectedClipIds;
        std::function<std::string()> getSelectedTrackId;
        std::function<void(const std::string& actionName)> onBeforeEdit;
        std::function<void(const std::string& actionName)> onAfterEdit;
        std::function<void()> onCleanupApplied;
        std::function<void()> onWindowClosed;
    };

    AudioCleanupWindow(ProjectModel& project,
                       AudioEngine& audioEngine,
                       Callbacks callbacks);
    ~AudioCleanupWindow() override;

    void setInitialTarget(CleanupScope scope, const std::string& trackId = "");
    void closeButtonPressed() override;

private:
    class ContentComponent;
    ContentComponent* content_ = nullptr;
    AudioEngine& audioEngine_;
    std::function<void()> onWindowClosed_;
};

} // namespace angeldaw
