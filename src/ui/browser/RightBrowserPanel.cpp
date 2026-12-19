#include "RightBrowserPanel.h"

#include "../theme/AngelDawLookAndFeel.h"

#include <nlohmann/json.hpp>
#include <algorithm>
#include <fstream>
#include <map>

namespace angeldaw {

using json = nlohmann::json;

namespace {

bool isSupportedAudioOrMidi(const juce::File& f) {
    const auto ext = f.getFileExtension().toLowerCase();
    return ext == ".wav" || ext == ".aiff" || ext == ".aif" || ext == ".flac" || ext == ".mp3"
        || ext == ".mid" || ext == ".midi";
}

class FileNodeItem : public juce::TreeViewItem {
public:
    FileNodeItem(juce::File file,
                 std::string filterLower,
                 bool isRoot,
                 std::function<void(const juce::File&)> onClickAudition,
                 std::function<void(const juce::File&)> onDoubleClickInsert)
        : file_(std::move(file)),
          filterLower_(std::move(filterLower)),
          isRoot_(isRoot),
          onClickAudition_(std::move(onClickAudition)),
          onDoubleClickInsert_(std::move(onDoubleClickInsert)) {}

    bool mightContainSubItems() override {
        return isRoot_ || file_.isDirectory();
    }

    int getItemWidth() const override { return -1; }

    juce::String getUniqueName() const override {
        return file_.getFullPathName();
    }

    void itemOpennessChanged(bool isNowOpen) override {
        if (!isNowOpen || getNumSubItems() > 0) return;

        juce::Array<juce::File> children;
        file_.findChildFiles(children, juce::File::findDirectories, false);
        children.sort();
        for (const auto& d : children) {
            addSubItem(new FileNodeItem(d, filterLower_, false, onClickAudition_, onDoubleClickInsert_));
        }

        juce::Array<juce::File> files;
        file_.findChildFiles(files, juce::File::findFiles, false);
        files.sort();
        for (const auto& f : files) {
            if (!isSupportedAudioOrMidi(f)) continue;
            if (!filterLower_.empty()) {
                auto lowerName = f.getFileName().toLowerCase().toStdString();
                if (lowerName.find(filterLower_) == std::string::npos) continue;
            }
            addSubItem(new FileNodeItem(f, filterLower_, false, onClickAudition_, onDoubleClickInsert_));
        }
    }

    void paintItem(juce::Graphics& g, int width, int height) override {
        if (isSelected()) {
            g.fillAll(Palette::accentTeal.withAlpha(0.22f));
        }
        int textX = 4;
        if (file_.isDirectory()) {
            const float fy = static_cast<float>(height) * 0.5f - 4.0f;
            g.setColour(Palette::accentAmber);
            g.fillRoundedRectangle(4.0f, fy, 5.0f, 3.0f, 1.0f);
            g.fillRoundedRectangle(4.0f, fy + 2.0f, 11.0f, 7.0f, 1.2f);
            textX = 19;
        }
        g.setColour(file_.isDirectory() ? Palette::accentAmber : Palette::textPrimary);
        g.setFont(Typography::fontSmall(file_.isDirectory()));
        g.drawText(file_.getFileName(), textX, 0, width - textX - 4, height, juce::Justification::centredLeft, true);
    }

    void itemClicked(const juce::MouseEvent&) override {
        if (!file_.isDirectory() && onClickAudition_) {
            onClickAudition_(file_);
        }
    }

    void itemDoubleClicked(const juce::MouseEvent&) override {
        if (!file_.isDirectory() && onDoubleClickInsert_) {
            onDoubleClickInsert_(file_);
        }
    }

    juce::var getDragSourceDescription() override {
        if (file_.isDirectory()) return {};
        return juce::String("file:") + file_.getFullPathName();
    }

    const juce::File& getFile() const noexcept { return file_; }

private:
    juce::File file_;
    std::string filterLower_;
    bool isRoot_ = false;
    std::function<void(const juce::File&)> onClickAudition_;
    std::function<void(const juce::File&)> onDoubleClickInsert_;
};

class FileRootItem : public juce::TreeViewItem {
public:
    FileRootItem(const std::vector<std::string>& folders,
                 std::string filterLower,
                 std::function<void(const juce::File&)> onClickAudition,
                 std::function<void(const juce::File&)> onDoubleClickInsert) {
        for (const auto& folder : folders) {
            juce::File f(folder);
            if (f.exists()) {
                addSubItem(new FileNodeItem(f, filterLower, true, onClickAudition, onDoubleClickInsert));
            }
        }
    }
    bool mightContainSubItems() override { return true; }
};

class FxPluginItem : public juce::TreeViewItem {
public:
    FxPluginItem(DiscoveredPluginInfo info, std::function<void(const DiscoveredPluginInfo&)> onDoubleClick)
        : info_(std::move(info)), onDoubleClick_(std::move(onDoubleClick)) {}

    bool mightContainSubItems() override { return false; }
    int getItemWidth() const override { return -1; }
    int getItemHeight() const override { return 19; }
    juce::String getUniqueName() const override { return info_.id; }

    void paintItem(juce::Graphics& g, int width, int height) override {
        if (isSelected()) {
            g.fillAll(Palette::accentTeal.withAlpha(0.22f));
        }
        g.setColour(Palette::textPrimary);
        g.setFont(Typography::fontSmall());
        g.drawText(info_.name, 4, 0, width - 48, height, juce::Justification::centredLeft, true);

        g.setColour(info_.format == "CLAP" ? Palette::accentAmber : Palette::accentTeal);
        g.setFont(Typography::fontMicro(true));
        g.drawText(info_.format, width - 44, 0, 40, height, juce::Justification::centredRight);
    }

    void itemDoubleClicked(const juce::MouseEvent&) override {
        if (onDoubleClick_) onDoubleClick_(info_);
    }

    juce::var getDragSourceDescription() override {
        return juce::String("plugin:") + juce::String(info_.id);
    }

private:
    DiscoveredPluginInfo info_;
    std::function<void(const DiscoveredPluginInfo&)> onDoubleClick_;
};

class FxVendorItem : public juce::TreeViewItem {
public:
    explicit FxVendorItem(std::string vendor) : vendor_(std::move(vendor)) {}
    bool mightContainSubItems() override { return true; }
    int getItemWidth() const override { return -1; }
    int getItemHeight() const override { return 20; }
    juce::String getUniqueName() const override { return "vendor:" + vendor_; }

    void paintItem(juce::Graphics& g, int width, int height) override {
        g.setColour(Palette::textMuted);
        g.setFont(Typography::fontBody(true));
        g.drawText(vendor_, 4, 0, width - 8, height, juce::Justification::centredLeft, true);
    }

private:
    std::string vendor_;
};

class FxRootItem : public juce::TreeViewItem {
public:
    FxRootItem(const std::vector<DiscoveredPluginInfo>& plugins,
               const std::string& filterLower,
               std::function<void(const DiscoveredPluginInfo&)> onDoubleClick) {
        std::map<std::string, std::vector<DiscoveredPluginInfo>> nativeByCat;
        std::vector<DiscoveredPluginInfo> defaults;
        std::map<std::string, std::vector<DiscoveredPluginInfo>> byVendor;
        for (const auto& p : plugins) {
            if (!filterLower.empty()) {
                auto nameL = juce::String(p.name).toLowerCase().toStdString();
                auto vendL = juce::String(p.manufacturer).toLowerCase().toStdString();
                auto catL = juce::String(p.juceDesc.category).toLowerCase().toStdString();
                if (nameL.find(filterLower) == std::string::npos
                    && vendL.find(filterLower) == std::string::npos
                    && catL.find(filterLower) == std::string::npos) {
                    continue;
                }
            }
            if (p.format == "Native") {
                const std::string cat = p.juceDesc.category.isNotEmpty()
                    ? p.juceDesc.category.toStdString()
                    : "Utility";
                nativeByCat[cat].push_back(p);
            } else if (p.id == "builtin:drum_rack") {
                nativeByCat["Instruments"].push_back(p);
            } else if (!p.isBundledDefault) {
                const std::string vendor = p.manufacturer.empty() ? "Unknown" : p.manufacturer;
                byVendor[vendor].push_back(p);
            }
        }

        if (!nativeByCat.empty()) {
            auto* nativeRoot = new FxVendorItem("AngelDaw Native");
            for (auto& [cat, list] : nativeByCat) {
                auto* catItem = new FxVendorItem(cat);
                for (const auto& p : list) {
                    catItem->addSubItem(new FxPluginItem(p, onDoubleClick));
                }
                catItem->setOpen(true);
                nativeRoot->addSubItem(catItem);
            }
            nativeRoot->setOpen(true);
            addSubItem(nativeRoot);
        }

        if (!defaults.empty()) {
            auto* defItem = new FxVendorItem("Default Plugins");
            for (const auto& p : defaults) {
                defItem->addSubItem(new FxPluginItem(p, onDoubleClick));
            }
            defItem->setOpen(true);
            addSubItem(defItem);
        }

        for (auto& [vendor, list] : byVendor) {
            auto* vItem = new FxVendorItem(vendor);
            for (const auto& p : list) {
                vItem->addSubItem(new FxPluginItem(p, onDoubleClick));
            }
            vItem->setOpen(!filterLower.empty() || byVendor.size() <= 8);
            addSubItem(vItem);
        }
    }
    bool mightContainSubItems() override { return true; }
};

class RackPresetItem : public juce::TreeViewItem {
public:
    RackPresetItem(FxRackPreset rack,
                   std::function<void(const std::string&, bool)> onLoad,
                   std::function<void()> onDeleted)
        : rack_(std::move(rack)), onLoad_(std::move(onLoad)), onDeleted_(std::move(onDeleted)) {}

    bool mightContainSubItems() override { return false; }
    int getItemWidth() const override { return -1; }
    juce::String getUniqueName() const override { return "rack:" + rack_.name; }

    void paintItem(juce::Graphics& g, int width, int height) override {
        if (isSelected()) {
            g.fillAll(Palette::accentTeal.withAlpha(0.22f));
        }
        g.setColour(Palette::textPrimary);
        g.setFont(juce::FontOptions(12.0f));
        g.drawText(rack_.name, 4, 0, width - 46, height, juce::Justification::centredLeft, true);

        g.setColour(Palette::accentAmber);
        g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
        size_t totalFx = rack_.slots.size();
        for (const auto& grp : rack_.deviceGroups) {
            totalFx += grp.childDevices.size();
        }
        const juce::String badge = rack_.deviceGroups.empty()
            ? (juce::String(totalFx) + " FX")
            : (juce::String(totalFx) + " FX*");
        g.drawText(badge, width - 48, 0, 44, height, juce::Justification::centredRight);
    }

    void itemDoubleClicked(const juce::MouseEvent&) override {
        // Default to append so dragging/double-clicking a rack chains it as a container without wiping the track instrument
        if (onLoad_) onLoad_(rack_.name, true);
    }

    void itemClicked(const juce::MouseEvent& e) override {
        if (e.mods.isPopupMenu()) {
            juce::PopupMenu menu;
            menu.addItem(1, "Replace FX (Keep Instrument)");
            menu.addItem(2, "Append Rack Container to Chain");
            menu.addSeparator();
            menu.addItem(4, "Rename Rack...");
            menu.addItem(3, "Delete Rack");
            const auto rackCopy = rack_;
            auto loadFn = onLoad_;
            auto delFn = onDeleted_;
            menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ e.getScreenX(), e.getScreenY(), 1, 1 }),
                               [rackCopy, loadFn, delFn](int res) {
                if (res == 1 && loadFn) loadFn(rackCopy.name, false);
                else if (res == 2 && loadFn) loadFn(rackCopy.name, true);
                else if (res == 3) {
                    FxRackLibrary::deleteRack(rackCopy.name);
                    if (delFn) delFn();
                } else if (res == 4) {
                    auto* aw = new juce::AlertWindow("Rename FX Rack", "Enter a new name for this FX Rack:", juce::MessageBoxIconType::NoIcon);
                    aw->addTextEditor("name", rackCopy.name, "Rack Name:");
                    aw->addButton("Rename", 1, juce::KeyPress(juce::KeyPress::returnKey));
                    aw->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
                    aw->enterModalState(true, juce::ModalCallbackFunction::create([aw, rackCopy, delFn](int result) {
                        std::unique_ptr<juce::AlertWindow> cleanup(aw);
                        if (result == 1) {
                            const auto newName = aw->getTextEditorContents("name").trim().toStdString();
                            if (!newName.empty() && newName != rackCopy.name) {
                                FxRackLibrary::deleteRack(rackCopy.name);
                                auto updated = rackCopy;
                                updated.name = newName;
                                std::string safeFile = newName;
                                for (char& c : safeFile) {
                                    if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-')) c = '_';
                                }
                                FxRackLibrary::saveRack(updated, FxRackLibrary::getRacksDirectory() / (safeFile + ".angeldawrack.json"));
                                if (delFn) delFn();
                            }
                        }
                    }), false);
                }
            });
        }
    }

    juce::var getDragSourceDescription() override {
        return juce::String("rack:") + juce::String(rack_.name);
    }

private:
    FxRackPreset rack_;
    std::function<void(const std::string&, bool)> onLoad_;
    std::function<void()> onDeleted_;
};

class RackCategoryItem : public juce::TreeViewItem {
public:
    explicit RackCategoryItem(std::string cat) : cat_(std::move(cat)) {}
    bool mightContainSubItems() override { return true; }
    int getItemWidth() const override { return -1; }
    juce::String getUniqueName() const override { return "rackcat:" + cat_; }
    void paintItem(juce::Graphics& g, int width, int height) override {
        g.setColour(Palette::textMuted);
        g.setFont(juce::FontOptions(11.5f, juce::Font::bold));
        g.drawText(cat_, 4, 0, width - 8, height, juce::Justification::centredLeft, true);
    }
private:
    std::string cat_;
};

class RackRootItem : public juce::TreeViewItem {
public:
    RackRootItem(const std::vector<FxRackPreset>& racks,
                 const std::string& filterLower,
                 const std::function<void(const std::string&, bool)>& onLoad,
                 const std::function<void()>& onDeleted) {
        std::map<std::string, std::vector<FxRackPreset>> byCat;
        for (const auto& r : racks) {
            if (!filterLower.empty()) {
                auto nameL = juce::String(r.name).toLowerCase().toStdString();
                auto catL = juce::String(r.category).toLowerCase().toStdString();
                if (nameL.find(filterLower) == std::string::npos && catL.find(filterLower) == std::string::npos) {
                    continue;
                }
            }
            const std::string cat = r.hasInstrument()
                ? "Instruments"
                : (r.category.empty() ? "User" : r.category);
            byCat[cat].push_back(r);
        }
        for (const auto& [cat, list] : byCat) {
            auto* cItem = new RackCategoryItem(cat);
            for (const auto& r : list) {
                cItem->addSubItem(new RackPresetItem(r, onLoad, onDeleted));
            }
            cItem->setOpen(true);
            addSubItem(cItem);
        }
    }
    bool mightContainSubItems() override { return true; }
};

} // namespace

class RightBrowserPanel::AuditionPreviewBar::TransportIconBtn : public juce::Button {
public:
    TransportIconBtn(bool isPlayPause, const juce::String& name)
        : juce::Button(name), isPlayPause_(isPlayPause) {}

    void setPlayingState(bool playing) {
        if (playing_ != playing) {
            playing_ = playing;
            repaint();
        }
    }

    void paintButton(juce::Graphics& g, bool highlighted, bool down) override {
        const auto b = getLocalBounds().toFloat().reduced(1.0f);
        const bool active = isPlayPause_ && playing_;
        juce::Colour bg = active ? Palette::accentTeal : Palette::cardBg;
        if (!active && down) bg = bg.brighter(0.18f);
        else if (!active && highlighted) bg = bg.brighter(0.10f);

        g.setColour(bg);
        g.fillRoundedRectangle(b, 3.0f);
        g.setColour(active ? Palette::accentTeal.brighter(0.2f) : Palette::border);
        g.drawRoundedRectangle(b, 3.0f, 1.0f);

        g.setColour(active ? Palette::recessedBg : Palette::textPrimary);
        const float cx = b.getCentreX();
        const float cy = b.getCentreY();
        if (isPlayPause_) {
            if (playing_) {
                g.fillRect(cx - 4.0f, cy - 4.5f, 2.8f, 9.0f);
                g.fillRect(cx + 1.2f, cy - 4.5f, 2.8f, 9.0f);
            } else {
                juce::Path tri;
                tri.addTriangle(cx - 3.5f, cy - 5.0f, cx + 5.5f, cy, cx - 3.5f, cy + 5.0f);
                g.fillPath(tri);
            }
        } else {
            g.fillRoundedRectangle(cx - 4.0f, cy - 4.0f, 8.0f, 8.0f, 1.0f);
        }
    }

private:
    bool isPlayPause_ = true;
    bool playing_ = false;
};

RightBrowserPanel::AuditionPreviewBar::AuditionPreviewBar(AudioEngine& audioEngine)
    : audioEngine_(audioEngine) {
    playPauseBtn_ = std::make_unique<TransportIconBtn>(true, "AuditionPlayPause");
    playPauseBtn_->setTooltip("Play / Pause Sample Audition");
    playPauseBtn_->onClick = [this]() {
        audioEngine_.toggleAuditionPlayPause();
        playPauseBtn_->setPlayingState(audioEngine_.isAuditionPlaying());
        repaint();
    };
    addAndMakeVisible(*playPauseBtn_);

    stopBtn_ = std::make_unique<TransportIconBtn>(false, "AuditionStop");
    stopBtn_->setTooltip("Stop Sample Audition");
    stopBtn_->onClick = [this]() {
        audioEngine_.stopAudition();
        playPauseBtn_->setPlayingState(false);
        repaint();
    };
    addAndMakeVisible(*stopBtn_);

    startTimerHz(20);
}

RightBrowserPanel::AuditionPreviewBar::~AuditionPreviewBar() {
    stopTimer();
}

juce::Rectangle<int> RightBrowserPanel::AuditionPreviewBar::getWaveformBounds() const {
    return getLocalBounds().reduced(6, 4).withTrimmedTop(20).withTrimmedLeft(58);
}

void RightBrowserPanel::AuditionPreviewBar::scrubAtX(int x, bool startPlayback) {
    if (!audioEngine_.hasAuditionSample()) return;
    const auto wf = getWaveformBounds();
    if (wf.getWidth() <= 1) return;
    const double norm = std::clamp(static_cast<double>(x - wf.getX()) / static_cast<double>(wf.getWidth()), 0.0, 1.0);
    audioEngine_.setAuditionPositionNormalized(norm);
    if (startPlayback && !audioEngine_.isAuditionPlaying()) {
        audioEngine_.setAuditionPlaying(true);
    }
    repaint();
}

void RightBrowserPanel::AuditionPreviewBar::mouseDown(const juce::MouseEvent& e) {
    const auto wf = getWaveformBounds();
    if (wf.contains(e.getPosition())) {
        scrubAtX(e.x, true);
    }
}

void RightBrowserPanel::AuditionPreviewBar::mouseDrag(const juce::MouseEvent& e) {
    const auto wf = getWaveformBounds();
    if (e.y >= wf.getY() - 8 && e.y <= wf.getBottom() + 8) {
        scrubAtX(e.x, false);
    }
}

void RightBrowserPanel::AuditionPreviewBar::timerCallback() {
    if (!isVisible()) return;
    playPauseBtn_->setPlayingState(audioEngine_.isAuditionPlaying());
    if (audioEngine_.hasAuditionSample()) {
        repaint();
    }
}

void RightBrowserPanel::AuditionPreviewBar::paint(juce::Graphics& g) {
    const auto b = getLocalBounds().toFloat();
    g.setColour(Palette::cardBg);
    g.fillRoundedRectangle(b, 4.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(b.reduced(0.5f), 4.0f, 1.0f);

    const bool hasSample = audioEngine_.hasAuditionSample();
    auto topRow = getLocalBounds().reduced(6, 4).removeFromTop(16);

    const double posSec = audioEngine_.getAuditionPositionSeconds();
    const double durSec = audioEngine_.getAuditionDurationSeconds();
    const juce::String timeStr = hasSample
        ? juce::String::formatted("%.1fs / %.1fs", posSec, durSec)
        : "0.0s";
    g.setColour(Palette::textMuted);
    g.setFont(juce::FontOptions(10.0f));
    g.drawText(timeStr, topRow.removeFromRight(76), juce::Justification::centredRight, false);

    const auto name = audioEngine_.getAuditionFileName();
    g.setColour(hasSample ? Palette::textPrimary : Palette::textMuted);
    g.setFont(juce::FontOptions(11.0f, hasSample ? juce::Font::bold : juce::Font::plain));
    g.drawText(hasSample && !name.empty() ? juce::String(name) : "Click a sample to audition",
               topRow, juce::Justification::centredLeft, true);

    const auto wf = getWaveformBounds();
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(wf.toFloat(), 3.0f);
    g.setColour(Palette::border.withAlpha(0.8f));
    g.drawRoundedRectangle(wf.toFloat(), 3.0f, 1.0f);

    const auto buf = audioEngine_.getAuditionBuffer();
    if (hasSample && buf && buf->getNumSamples() > 0 && wf.getWidth() > 4) {
        const double norm = audioEngine_.getAuditionPositionNormalized();
        const int playX = wf.getX() + static_cast<int>(std::round(norm * wf.getWidth()));

        g.setColour(Palette::accentTeal.withAlpha(0.14f));
        g.fillRect(wf.getX(), wf.getY(), std::max(0, playX - wf.getX()), wf.getHeight());

        const int numSamples = buf->getNumSamples();
        const float* ch0 = buf->getReadPointer(0);
        const int w = std::max(1, wf.getWidth() - 4);
        const int midY = wf.getCentreY();
        for (int px = 0; px < w; ++px) {
            const int s0 = static_cast<int>((static_cast<int64_t>(px) * numSamples) / w);
            const int s1 = std::max(s0 + 1, static_cast<int>((static_cast<int64_t>(px + 1) * numSamples) / w));
            float peak = 0.0f;
            const int step = std::max(1, (s1 - s0) / 16);
            for (int s = s0; s < s1 && s < numSamples; s += step) {
                peak = std::max(peak, std::abs(ch0[s]));
            }
            const int x = wf.getX() + 2 + px;
            const int h = std::max(1, static_cast<int>(std::min(1.0f, peak) * wf.getHeight() * 0.42f));
            g.setColour(x <= playX ? Palette::accentTeal : Palette::textMuted.withAlpha(0.65f));
            g.drawVerticalLine(x, static_cast<float>(midY - h), static_cast<float>(midY + h));
        }

        g.setColour(Palette::textPrimary);
        g.drawVerticalLine(playX, static_cast<float>(wf.getY() + 1), static_cast<float>(wf.getBottom() - 1));
    }
}

void RightBrowserPanel::AuditionPreviewBar::resized() {
    auto bot = getLocalBounds().reduced(6, 4).withTrimmedTop(20);
    playPauseBtn_->setBounds(bot.removeFromLeft(26));
    bot.removeFromLeft(4);
    stopBtn_->setBounds(bot.removeFromLeft(24));
}

RightBrowserPanel::RightBrowserPanel(AudioEngine& audioEngine)
    : audioEngine_(audioEngine), auditionBar_(audioEngine) {
    loadLinkedFolders();
    FxRackLibrary::ensureStarterRacks();

    filesTabBtn_.setClickingTogglesState(true);
    fxTabBtn_.setClickingTogglesState(true);
    racksTabBtn_.setClickingTogglesState(true);

    filesTabBtn_.onClick = [this]() { setActiveTab(0); };
    fxTabBtn_.onClick = [this]() { setActiveTab(1); };
    racksTabBtn_.onClick = [this]() { setActiveTab(2); };
    addAndMakeVisible(filesTabBtn_);
    addAndMakeVisible(fxTabBtn_);
    addAndMakeVisible(racksTabBtn_);

    // Files tab
    fileSearchBox_.setTextToShowWhenEmpty("Search samples / MIDI...", Palette::textMuted);
    fileSearchBox_.onTextChange = [this]() { refreshFileTree(); };
    filesContainer_.addAndMakeVisible(fileSearchBox_);

    linkFolderBtn_.onClick = [this]() { addLinkedFolder(); };
    filesContainer_.addAndMakeVisible(linkFolderBtn_);

    unlinkFolderBtn_.setTooltip("Unlink Selected Folder");
    unlinkFolderBtn_.onClick = [this]() { removeSelectedFolder(); };
    filesContainer_.addAndMakeVisible(unlinkFolderBtn_);

    auditionBtn_.setClickingTogglesState(true);
    auditionBtn_.setToggleState(true, juce::dontSendNotification);
    auditionBtn_.setTooltip("Auto-Audition Samples on Click");
    auditionBtn_.onClick = [this]() {
        if (!auditionBtn_.getToggleState()) {
            audioEngine_.stopAudition();
        }
    };
    filesContainer_.addAndMakeVisible(auditionBtn_);

    fileTree_.setRootItemVisible(false);
    fileTree_.setColour(juce::TreeView::backgroundColourId, Palette::recessedBg);
    filesContainer_.addAndMakeVisible(fileTree_);
    filesContainer_.addAndMakeVisible(auditionBar_);
    addAndMakeVisible(filesContainer_);

    // FX tab
    fxSearchBox_.setTextToShowWhenEmpty("Search VST3 / CLAP...", Palette::textMuted);
    fxSearchBox_.onTextChange = [this]() { refreshFxTree(); };
    fxContainer_.addAndMakeVisible(fxSearchBox_);

    juce::Component::SafePointer<RightBrowserPanel> safeThis(this);
    scanBtn_.onClick = [safeThis]() {
        if (!safeThis) return;
        safeThis->scanBtn_.setEnabled(false);
        safeThis->scanProgressLabel_.setText("Scanning...", juce::dontSendNotification);
        safeThis->audioEngine_.getPluginHost().startAsyncScan(
            [safeThis](int done, int total, const std::string& name) {
                if (!safeThis) return;
                safeThis->scanProgressLabel_.setText(
                    juce::String(done) + "/" + juce::String(total) + " " + juce::String(name),
                    juce::dontSendNotification);
            },
            [safeThis]() {
                if (!safeThis) return;
                safeThis->scanBtn_.setEnabled(true);
                safeThis->scanProgressLabel_.setText(
                    juce::String(safeThis->audioEngine_.getPluginHost().getDiscoveredPlugins().size()) + " plugins",
                    juce::dontSendNotification);
                safeThis->refreshFxTree();
            });
    };
    fxContainer_.addAndMakeVisible(scanBtn_);

    scanProgressLabel_.setText(
        juce::String(audioEngine_.getPluginHost().getDiscoveredPlugins().size()) + " plugins",
        juce::dontSendNotification);
    scanProgressLabel_.setColour(juce::Label::textColourId, Palette::textMuted);
    fxContainer_.addAndMakeVisible(scanProgressLabel_);

    fxTree_.setRootItemVisible(false);
    fxTree_.setColour(juce::TreeView::backgroundColourId, Palette::recessedBg);
    fxContainer_.addAndMakeVisible(fxTree_);
    addChildComponent(fxContainer_);

    // Racks tab
    racksSearchBox_.setTextToShowWhenEmpty("Search FX Racks...", Palette::textMuted);
    racksSearchBox_.onTextChange = [this]() { refreshRacksTree(); };
    racksContainer_.addAndMakeVisible(racksSearchBox_);

    saveChainBtn_.onClick = [this]() {
        if (onSaveCurrentChainAsRackRequested) onSaveCurrentChainAsRackRequested();
    };
    racksContainer_.addAndMakeVisible(saveChainBtn_);

    racksTree_.setRootItemVisible(false);
    racksTree_.setColour(juce::TreeView::backgroundColourId, Palette::recessedBg);
    racksContainer_.addAndMakeVisible(racksTree_);
    addChildComponent(racksContainer_);

    setActiveTab(0);
    refreshFileTree();
    refreshFxTree();
    refreshRacksTree();
}

RightBrowserPanel::~RightBrowserPanel() {
    fileTree_.setRootItem(nullptr);
    fxTree_.setRootItem(nullptr);
    racksTree_.setRootItem(nullptr);
}

void RightBrowserPanel::setActiveTab(int tabIndex) {
    activeTab_ = std::clamp(tabIndex, 0, 2);
    filesTabBtn_.setToggleState(activeTab_ == 0, juce::dontSendNotification);
    fxTabBtn_.setToggleState(activeTab_ == 1, juce::dontSendNotification);
    racksTabBtn_.setToggleState(activeTab_ == 2, juce::dontSendNotification);
    filesContainer_.setVisible(activeTab_ == 0);
    fxContainer_.setVisible(activeTab_ == 1);
    racksContainer_.setVisible(activeTab_ == 2);
    if (activeTab_ == 1) refreshFxTree();
    else if (activeTab_ == 2) refreshRacksTree();
    resized();
}

void RightBrowserPanel::loadLinkedFolders() {
    const auto f = PluginHostManager::getAppDataDir().getChildFile("linked_folders.json");
    if (f.existsAsFile()) {
        try {
            std::ifstream in(f.getFullPathName().toStdString());
            json j;
            in >> j;
            if (j.is_array()) {
                linkedFolders_ = j.get<std::vector<std::string>>();
            }
        } catch (...) {}
    }
    if (linkedFolders_.empty()) {
        const auto music = juce::File::getSpecialLocation(juce::File::userMusicDirectory);
        if (music.exists()) linkedFolders_.push_back(music.getFullPathName().toStdString());
    }
}

void RightBrowserPanel::saveLinkedFolders() const {
    const auto f = PluginHostManager::getAppDataDir().getChildFile("linked_folders.json");
    try {
        std::ofstream out(f.getFullPathName().toStdString(), std::ios::trunc);
        out << json(linkedFolders_).dump(2);
    } catch (...) {}
}

void RightBrowserPanel::addLinkedFolder() {
    folderChooser_ = std::make_unique<juce::FileChooser>(
        "Link Sample / MIDI Folder",
        juce::File::getSpecialLocation(juce::File::userHomeDirectory));
    juce::Component::SafePointer<RightBrowserPanel> safeThis(this);
    folderChooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
        [safeThis](const juce::FileChooser& fc) {
            if (!safeThis) return;
            const auto res = fc.getResult();
            if (res.exists()) {
                const auto p = res.getFullPathName().toStdString();
                if (std::find(safeThis->linkedFolders_.begin(), safeThis->linkedFolders_.end(), p) == safeThis->linkedFolders_.end()) {
                    safeThis->linkedFolders_.push_back(p);
                    safeThis->saveLinkedFolders();
                    safeThis->refreshFileTree();
                }
            }
        });
}

void RightBrowserPanel::removeSelectedFolder() {
    if (auto* sel = dynamic_cast<FileNodeItem*>(fileTree_.getSelectedItem(0))) {
        const auto p = sel->getFile().getFullPathName().toStdString();
        auto it = std::find(linkedFolders_.begin(), linkedFolders_.end(), p);
        if (it != linkedFolders_.end()) {
            linkedFolders_.erase(it);
            saveLinkedFolders();
            refreshFileTree();
        }
    }
}

void RightBrowserPanel::refreshFileTree() {
    fileTree_.setRootItem(nullptr);
    const auto filterLower = fileSearchBox_.getText().toLowerCase().toStdString();
    juce::Component::SafePointer<RightBrowserPanel> safeThis(this);
    fileRootItem_ = std::make_unique<FileRootItem>(
        linkedFolders_,
        filterLower,
        [safeThis](const juce::File& f) {
            if (!safeThis) return;
            const auto ext = f.getFileExtension().toLowerCase();
            if (ext != ".mid" && ext != ".midi") {
                safeThis->audioEngine_.auditionSampleFile(
                    std::filesystem::path(f.getFullPathName().toStdString()),
                    safeThis->auditionBtn_.getToggleState());
            }
        },
        [safeThis](const juce::File& f) {
            if (safeThis && safeThis->onInsertFileRequested) {
                safeThis->onInsertFileRequested(f);
            }
        });
    fileTree_.setRootItem(fileRootItem_.get());
}

void RightBrowserPanel::refreshFxTree() {
    fxTree_.setRootItem(nullptr);
    const auto filterLower = fxSearchBox_.getText().toLowerCase().toStdString();
    const auto plugins = audioEngine_.getPluginHost().getDiscoveredPlugins();
    juce::Component::SafePointer<RightBrowserPanel> safeThis(this);
    fxRootItem_ = std::make_unique<FxRootItem>(
        plugins,
        filterLower,
        [safeThis](const DiscoveredPluginInfo& info) {
            if (safeThis && safeThis->onAddPluginRequested) {
                safeThis->onAddPluginRequested(info);
            }
        });
    fxTree_.setRootItem(fxRootItem_.get());
    if (fxRootItem_) fxRootItem_->setOpen(true);
    fxTree_.repaint();
    fxContainer_.resized();
    scanProgressLabel_.setText(juce::String(plugins.size()) + " plugins", juce::dontSendNotification);
}

void RightBrowserPanel::refreshRacksTree() {
    racksTree_.setRootItem(nullptr);
    const auto filterLower = racksSearchBox_.getText().toLowerCase().toStdString();
    const auto racks = FxRackLibrary::loadAllRacks();
    juce::Component::SafePointer<RightBrowserPanel> safeThis(this);
    racksRootItem_ = std::make_unique<RackRootItem>(
        racks,
        filterLower,
        [safeThis](const std::string& rackName, bool append) {
            if (safeThis && safeThis->onLoadRackRequested) {
                safeThis->onLoadRackRequested(rackName, append);
            }
        },
        [safeThis]() {
            if (safeThis) safeThis->refreshRacksTree();
        });
    racksTree_.setRootItem(racksRootItem_.get());
}

void RightBrowserPanel::paint(juce::Graphics& g) {
    g.fillAll(Palette::panelBg);
    g.setColour(Palette::border);
    g.drawLine(0.0f, 0.0f, 0.0f, static_cast<float>(getHeight()));
}

void RightBrowserPanel::resized() {
    auto area = getLocalBounds().reduced(6);
    auto tabRow = area.removeFromTop(26);
    const int tw = tabRow.getWidth() / 3;
    filesTabBtn_.setBounds(tabRow.removeFromLeft(tw).reduced(1, 0));
    fxTabBtn_.setBounds(tabRow.removeFromLeft(tw).reduced(1, 0));
    racksTabBtn_.setBounds(tabRow.reduced(1, 0));
    area.removeFromTop(6);

    filesContainer_.setBounds(area);
    fxContainer_.setBounds(area);
    racksContainer_.setBounds(area);

    // Files layout
    auto fArea = filesContainer_.getLocalBounds();
    auto fBtnRow = fArea.removeFromTop(24);
    linkFolderBtn_.setBounds(fBtnRow.removeFromLeft(96));
    fBtnRow.removeFromLeft(4);
    unlinkFolderBtn_.setBounds(fBtnRow.removeFromLeft(26));
    auditionBtn_.setBounds(fBtnRow.removeFromRight(68));
    fArea.removeFromTop(6);
    fileSearchBox_.setBounds(fArea.removeFromTop(24));
    fArea.removeFromTop(6);
    auditionBar_.setBounds(fArea.removeFromBottom(62));
    fArea.removeFromBottom(6);
    fileTree_.setBounds(fArea);

    // FX layout
    auto xArea = fxContainer_.getLocalBounds();
    auto xTop = xArea.removeFromTop(24);
    scanBtn_.setBounds(xTop.removeFromLeft(58));
    xTop.removeFromLeft(6);
    scanProgressLabel_.setBounds(xTop);
    xArea.removeFromTop(6);
    fxSearchBox_.setBounds(xArea.removeFromTop(24));
    xArea.removeFromTop(6);
    fxTree_.setBounds(xArea);

    // Racks layout
    auto rArea = racksContainer_.getLocalBounds();
    auto rTop = rArea.removeFromTop(24);
    saveChainBtn_.setBounds(rTop.removeFromLeft(110));
    rArea.removeFromTop(6);
    racksSearchBox_.setBounds(rArea.removeFromTop(24));
    rArea.removeFromTop(6);
    racksTree_.setBounds(rArea);
}

} // namespace angeldaw
