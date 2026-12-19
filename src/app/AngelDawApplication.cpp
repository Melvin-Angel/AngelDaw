#include "AngelDawApplication.h"
#include "../audio/sandbox/PluginSandboxWorker.h"

#include <iostream>
#include <memory>

namespace angeldaw {

namespace {
std::unique_ptr<PluginSandboxWorker> gSandboxWorker;

void angelDawCrashHandler(void*) {
    const auto crashFile = PluginHostManager::getAppDataDir().getChildFile("crash.log");
    const auto stamp = juce::Time::getCurrentTime().toISO8601(true);
    const auto trace = juce::SystemStats::getStackBacktrace();
    crashFile.appendText("\n=== AngelDaw Crash @ " + stamp + " ===\n" + trace + "\n");
}
} // namespace

void AngelDawApplication::initialise(const juce::String& commandLine) {
    juce::SystemStats::setApplicationCrashHandler(angelDawCrashHandler);
    if (commandLine.contains("--host-plugin")) {
        auto args = juce::StringArray::fromTokens(commandLine, true);
        const int idx = args.indexOf("--host-plugin");
        if (idx >= 0 && idx + 3 < args.size()) {
            const auto shmName = args[idx + 1].unquoted().toStdString();
            const auto fmt = args[idx + 2].unquoted().toStdString();
            const auto path = args[idx + 3].unquoted().toStdString();
            gSandboxWorker = std::make_unique<PluginSandboxWorker>();
            if (!gSandboxWorker->start(shmName, fmt, path)) {
                gSandboxWorker.reset();
                quit();
            }
            return;
        }
        quit();
        return;
    }

    if (commandLine.contains("--scan-plugin")) {
        auto args = juce::StringArray::fromTokens(commandLine, true);
        int idx = args.indexOf("--scan-plugin");
        if (idx >= 0 && idx + 2 < args.size()) {
            const auto fmt = args[idx + 1].unquoted().toStdString();
            const auto path = args[idx + 2].unquoted().toStdString();
            std::cout << PluginHostManager::scanSinglePluginFileToJson(fmt, path) << std::endl;
        } else {
            std::cout << "[]" << std::endl;
        }
        quit();
        return;
    }

    if (commandLine.contains("--dump-screenshots")) {
        auto dirStr = commandLine.fromFirstOccurrenceOf("--dump-screenshots", false, false).trim().unquoted();
        if (dirStr.isEmpty()) dirStr = ".";
        MainWorkspaceComponent workspace;
        workspace.dumpViewScreenshots(juce::File(dirStr));
        quit();
        return;
    }
    mainWindow_ = std::make_unique<MainWindow>(getApplicationName());
}

void AngelDawApplication::shutdown() {
    gSandboxWorker.reset();
    mainWindow_.reset();
}

void AngelDawApplication::systemRequestedQuit() {
    quit();
}

} // namespace angeldaw
