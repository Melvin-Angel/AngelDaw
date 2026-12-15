#pragma once

#include "MainWindow.h"

#include <memory>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

class AngelDawApplication : public juce::JUCEApplication {
public:
    AngelDawApplication() = default;

    const juce::String getApplicationName() override { return "AngelDaw"; }
    const juce::String getApplicationVersion() override { return "v1.0.0 Candidate 2"; }
    bool moreThanOneInstanceAllowed() override { return true; }

    void initialise(const juce::String& commandLine) override;
    void shutdown() override;
    void systemRequestedQuit() override;

private:
    std::unique_ptr<MainWindow> mainWindow_;
};

} // namespace angeldaw
