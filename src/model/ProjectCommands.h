#pragma once

#include "ProjectModel.h"

namespace angeldaw {

struct ProjectStateSnapshot {
    std::string projectName;
    double bpm = 140.0;
    int timeSigNumerator = 4;
    int timeSigDenominator = 4;
    KeySignature projectKey { PitchClass::C, ScaleType::NaturalMinor };
    double loopStartBeat = 0.0;
    double loopLengthBeats = 16.0;
    bool loopEnabled = true;

    std::vector<TrackModel> tracks;
    std::vector<TrackModel> returns;
    TrackModel master;

    static ProjectStateSnapshot capture(const ProjectModel& p) {
        ProjectStateSnapshot s;
        s.projectName = p.projectName;
        s.bpm = p.bpm;
        s.timeSigNumerator = p.timeSigNumerator;
        s.timeSigDenominator = p.timeSigDenominator;
        s.projectKey = p.projectKey;
        s.loopStartBeat = p.loopStartBeat;
        s.loopLengthBeats = p.loopLengthBeats;
        s.loopEnabled = p.loopEnabled;
        s.tracks = p.tracks;
        s.returns = p.returns;
        s.master = p.master;
        return s;
    }

    void applyTo(ProjectModel& p) const {
        p.projectName = projectName;
        p.bpm = bpm;
        p.timeSigNumerator = timeSigNumerator;
        p.timeSigDenominator = timeSigDenominator;
        p.projectKey = projectKey;
        p.loopStartBeat = loopStartBeat;
        p.loopLengthBeats = loopLengthBeats;
        p.loopEnabled = loopEnabled;
        p.tracks = tracks;
        p.returns = returns;
        p.master = master;
    }
};

class ProjectSnapshotCommand : public ProjectCommand {
public:
    ProjectSnapshotCommand(std::string actionName,
                           ProjectStateSnapshot beforeState,
                           ProjectStateSnapshot afterState)
        : name_(std::move(actionName)),
          before_(std::move(beforeState)),
          after_(std::move(afterState)) {}

    std::string name() const override { return name_; }

    void execute(ProjectModel& project) override {
        after_.applyTo(project);
    }

    void undo(ProjectModel& project) override {
        before_.applyTo(project);
    }

private:
    std::string name_;
    ProjectStateSnapshot before_;
    ProjectStateSnapshot after_;
};

} // namespace angeldaw
