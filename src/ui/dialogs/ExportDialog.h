#pragma once

#include "../../audio/AudioEngine.h"
#include "../../model/ProjectModel.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

class ExportDialog : public juce::Component {
public:
    ExportDialog(ProjectModel& project, AudioEngine& audioEngine, const std::string& selectedTrackId);

    static void show(juce::Component* parent,
                     ProjectModel& project,
                     AudioEngine& audioEngine,
                     const std::string& selectedTrackId);

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void performExport();
    void updateControlsForScope();

    ProjectModel& project_;
    AudioEngine& audioEngine_;
    std::string selectedTrackId_;

    juce::Label scopeLabel_{{}, "Scope:"};
    juce::ComboBox scopeCombo_;

    juce::Label rangeLabel_{{}, "Range:"};
    juce::ComboBox rangeCombo_;
    juce::TextEditor startBarEdit_;
    juce::TextEditor endBarEdit_;

    juce::Label tailLabel_{{}, "Tail:"};
    juce::ComboBox tailCombo_;

    juce::Label formatLabel_{{}, "Format:"};
    juce::ComboBox formatCombo_;

    juce::Label srLabel_{{}, "Sample Rate:"};
    juce::ComboBox srCombo_;

    juce::Label depthLabel_{{}, "Bit Depth:"};
    juce::ComboBox depthCombo_;

    juce::Label ditherLabel_{{}, "Dither:"};
    juce::ComboBox ditherCombo_;

    juce::ToggleButton normalizeBtn_{"Normalize (-0.3 dB)"};
    juce::Label pathPreviewLabel_;
    double exportProgress_ = 0.0;
    juce::ProgressBar progressBar_{exportProgress_};
    juce::TextButton exportBtn_{"Export..."};
    juce::TextButton cancelBtn_{"Close"};
    juce::Label statusLabel_;

    std::unique_ptr<juce::FileChooser> fileChooser_;
};

} // namespace angeldaw
