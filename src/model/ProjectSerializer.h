#pragma once

#include "ProjectModel.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace angeldaw {

struct RecentProjectEntry {
    std::string name;
    std::string folderPath;
    int64_t lastOpenedEpoch = 0;
};

class ProjectSerializer {
public:
    // Saves project bundle into `projectFolder/project.angeldaw.json`,
    // creating `./samples/` and `./recordings/` directories and normalizing relative paths.
    static bool saveProject(const ProjectModel& project, const std::filesystem::path& projectFolder);

    // Collect All & Save: copies all external audio clips & drum rack pad samples into
    // `projectFolder/samples/`, rewrites paths to portable relative paths, and saves the bundle.
    static bool collectAllAndSave(ProjectModel& project, const std::filesystem::path& projectFolder);

    // Loads `projectFolder/project.angeldaw.json` into `outProject`.
    static bool loadProject(const std::filesystem::path& projectFolder, ProjectModel& outProject);

    // Converts an absolute or mixed-separator path into a portable relative path ("./samples/foo.wav")
    static std::string toPortableRelativePath(const std::filesystem::path& projectFolder,
                                              const std::filesystem::path& targetPath);

    // Resolves a portable relative path against `projectFolder`
    static std::filesystem::path resolveRelativePath(const std::filesystem::path& projectFolder,
                                                     const std::string& relativePath);

    // Keymap JSON persistence
    static bool saveKeymap(const std::unordered_map<std::string, std::string>& bindings,
                           const std::filesystem::path& keymapFile);
    static bool loadKeymap(const std::filesystem::path& keymapFile,
                           std::unordered_map<std::string, std::string>& outBindings);

    // Recent Projects persistence
    static std::vector<RecentProjectEntry> loadRecentProjects(const std::filesystem::path& recentFile);
    static void recordRecentProject(const std::filesystem::path& recentFile,
                                    const std::string& name,
                                    const std::filesystem::path& projectFolder,
                                    int maxEntries = 10);

    // Autosave & Crash Recovery
    static bool saveAutosave(const ProjectModel& project,
                             const std::filesystem::path& autosaveDir,
                             const std::filesystem::path& sourceFolder);
    static bool loadAutosave(const std::filesystem::path& autosaveDir,
                             ProjectModel& outProject,
                             std::filesystem::path& outSourceFolder);
    static bool hasRecoverableAutosave(const std::filesystem::path& appDataDir);
    static void writeSessionLock(const std::filesystem::path& appDataDir);
    static void clearSessionLockAndAutosave(const std::filesystem::path& appDataDir);
};

} // namespace angeldaw
