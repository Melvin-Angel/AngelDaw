#include "ArrangementView.h"
#include "../../audio/native/devices/QuickSamplerDevice.h"

#include "../../audio/WarpEngine.h"
#include "../../audio/dsp/UtilityProcessor.h"
#include "../../model/CompingUtils.h"
#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace angeldaw {

ArrangementView::ArrangementView(ProjectModel& project, AudioEngine& audioEngine)
    : project_(project), audioEngine_(audioEngine) {
    setWantsKeyboardFocus(true);
    if (!project_.tracks.empty()) {
        selectedTrackId_ = project_.tracks.front().id;
        selectedTrackIds_.push_back(selectedTrackId_);
    }
    headerClipLayer_.setInterceptsMouseClicks(false, true);
    clipClipLayer_.setInterceptsMouseClicks(false, true);
    addAndMakeVisible(clipClipLayer_);
    addAndMakeVisible(headerClipLayer_);

    vScrollBar_.addListener(this);
    hScrollBar_.addListener(this);
    addAndMakeVisible(vScrollBar_);
    addAndMakeVisible(hScrollBar_);

    rebuildFromProject();
    startTimerHz(30);
}

ArrangementView::~ArrangementView() {
    stopTimer();
    vScrollBar_.removeListener(this);
    hScrollBar_.removeListener(this);
}

void ArrangementView::scheduleRebuild() {
    juce::Component::SafePointer<ArrangementView> safeThis(this);
    juce::MessageManager::callAsync([safeThis]() {
        if (safeThis) safeThis->rebuildFromProject();
    });
}

int ArrangementView::getBaseTrackHeightPx(size_t row) const {
    if (row >= visibleTrackOrder_.size()) return kTrackHeight;
    if (const auto* t = project_.findTrackById(visibleTrackOrder_[row])) {
        return std::clamp(t->heightPx, 36, 160);
    }
    return kTrackHeight;
}

int ArrangementView::getTrackHeightPx(size_t row) const {
    const int baseH = getBaseTrackHeightPx(row);
    if (row >= visibleTrackOrder_.size()) return baseH;
    if (const auto* t = project_.findTrackById(visibleTrackOrder_[row])) {
        if (t->takeLanesExpanded && !t->takeLanes.empty()) {
            return baseH + static_cast<int>(t->takeLanes.size()) * kTakeLaneHeight;
        }
    }
    return baseH;
}

int ArrangementView::getTotalTracksHeightPx() const {
    int total = 0;
    for (size_t i = 0; i < visibleTrackOrder_.size(); ++i) {
        total += getTrackHeightPx(i);
    }
    return total;
}

int ArrangementView::getTrackTopY(size_t row) const {
    const int topOffset = kMinimapHeight + kRulerHeight;
    int y = topOffset - static_cast<int>(std::round(scrollYRows_ * kTrackHeight));
    for (size_t i = 0; i < row && i < visibleTrackOrder_.size(); ++i) {
        y += getTrackHeightPx(i);
    }
    return y;
}

int ArrangementView::yToVisibleRow(int y) const {
    const int topOffset = kMinimapHeight + kRulerHeight;
    if (visibleTrackOrder_.empty()) return -1;
    int cursor = topOffset - static_cast<int>(std::round(scrollYRows_ * kTrackHeight));
    for (size_t i = 0; i < visibleTrackOrder_.size(); ++i) {
        const int h = getTrackHeightPx(i);
        if (y >= cursor && y < cursor + h) {
            return static_cast<int>(i);
        }
        cursor += h;
    }
    return (y < topOffset) ? 0 : static_cast<int>(visibleTrackOrder_.size()) - 1;
}

double ArrangementView::snapBeatValue(double beat) const {
    return ClipLoopMath::snapBeatToGrid(beat, snapBeats_, tripletGrid_, snapEnabled_, pixelsPerBeat_);
}

void ArrangementView::jumpPlayheadToArrangementX(int x, bool bypassSnap) {
    if (audioEngine_.getTransport().isRecording()) return;
    const double rawBeat = xToBeat(x);
    const double targetBeat = bypassSnap ? std::max(0.0, rawBeat) : snapBeatValue(rawBeat);
    audioEngine_.getTransport().setPlayheadBeats(targetBeat);
    repaint();
}

void ArrangementView::getActiveTimeRange(double& outStart, double& outLen) const {
    if (hasTimeSelection_ && timeSelEndBeat_ > timeSelStartBeat_ + 0.05) {
        outStart = timeSelStartBeat_;
        outLen = timeSelEndBeat_ - timeSelStartBeat_;
        return;
    }
    if (project_.loopLengthBeats > 0.05) {
        outStart = project_.loopStartBeat;
        outLen = project_.loopLengthBeats;
        return;
    }
    outStart = std::max(0.0, audioEngine_.getTransport().getPlayheadBeats());
    outLen = 4.0;
}

double ArrangementView::xToBeat(int x) const {
    return std::max(0.0, scrollXBeats_ + static_cast<double>(x - kHeaderWidth) / pixelsPerBeat_);
}

int ArrangementView::beatToX(double b) const {
    return kHeaderWidth + static_cast<int>(std::round((b - scrollXBeats_) * pixelsPerBeat_));
}

double ArrangementView::computeContentExtentBeats() const {
    double maxBeat = std::max(64.0, project_.loopStartBeat + project_.loopLengthBeats);
    for (const auto& t : project_.tracks) {
        for (const auto& ac : t.audioClips) maxBeat = std::max(maxBeat, ac.startBeat + ac.lengthBeats);
        for (const auto& mc : t.midiClips) maxBeat = std::max(maxBeat, mc.startBeat + mc.lengthBeats);
        for (const auto& pt : t.volumeAutomation) maxBeat = std::max(maxBeat, pt.beat);
        for (const auto& pt : t.panAutomation) maxBeat = std::max(maxBeat, pt.beat);
    }
    for (const auto& loc : project_.locators) maxBeat = std::max(maxBeat, loc.beat);
    maxBeat = std::max(maxBeat, audioEngine_.getTransport().getPlayheadBeats());
    return maxBeat + 16.0;
}

void ArrangementView::updateScrollBars() {
    const int topOffset = kMinimapHeight + kRulerHeight;
    const int availH = std::max(1, getHeight() - topOffset - kScrollBarSize);
    const double visibleRows = static_cast<double>(availH) / kTrackHeight;
    const double totalRows = std::max(1.0, static_cast<double>(getTotalTracksHeightPx()) / kTrackHeight);
    scrollYRows_ = std::clamp(scrollYRows_, 0.0, std::max(0.0, totalRows - visibleRows));
    vScrollBar_.setRangeLimits(0.0, totalRows);
    vScrollBar_.setCurrentRange(scrollYRows_, visibleRows, juce::dontSendNotification);

    const int availW = std::max(1, getWidth() - kHeaderWidth - kScrollBarSize);
    const double visibleBeats = static_cast<double>(availW) / pixelsPerBeat_;
    scrollXBeats_ = std::max(0.0, scrollXBeats_);
    const double totalBeats = std::max({ 128.0, computeContentExtentBeats(), scrollXBeats_ + visibleBeats * 1.5 });
    hScrollBar_.setRangeLimits(0.0, totalBeats);
    hScrollBar_.setCurrentRange(scrollXBeats_, visibleBeats, juce::dontSendNotification);
}

void ArrangementView::scrollBarMoved(juce::ScrollBar* bar, double newRangeStart) {
    if (bar == &vScrollBar_) {
        scrollYRows_ = newRangeStart;
    } else if (bar == &hScrollBar_) {
        scrollXBeats_ = std::max(0.0, newRangeStart);
        updateScrollBars();
    }
    resized();
    repaint();
}

void ArrangementView::syncClipSelectionVisuals() {
    for (auto& cc : clips_) {
        const bool sel = std::find(selectedClipIds_.begin(), selectedClipIds_.end(), cc->getClipId()) != selectedClipIds_.end();
        cc->setSelected(sel);
    }
}

void ArrangementView::selectTrackInPlace(const std::string& trackId, bool shiftHeld, bool ctrlHeld, bool clearClips, bool armTrackDelete) {
    if (trackId.empty()) return;
    if (ctrlHeld) {
        auto it = std::find(selectedTrackIds_.begin(), selectedTrackIds_.end(), trackId);
        if (it != selectedTrackIds_.end()) selectedTrackIds_.erase(it);
        else selectedTrackIds_.push_back(trackId);
    } else if (!shiftHeld) {
        selectedTrackIds_ = { trackId };
    } else if (std::find(selectedTrackIds_.begin(), selectedTrackIds_.end(), trackId) == selectedTrackIds_.end()) {
        selectedTrackIds_.push_back(trackId);
    }
    selectedTrackId_ = trackId;
    trackDeleteArmed_ = armTrackDelete;
    if (clearClips && !selectedClipIds_.empty()) {
        selectedClipIds_.clear();
        syncClipSelectionVisuals();
    }
    for (auto& hdr : headers_) {
        const bool isSel = std::find(selectedTrackIds_.begin(), selectedTrackIds_.end(), hdr->getTrackId()) != selectedTrackIds_.end();
        hdr->setSelected(isSel);
    }
    if (onTrackSelectionChanged) onTrackSelectionChanged(trackId);
}

void ArrangementView::selectTrackExternal(const std::string& trackId) {
    if (trackId.empty()) return;
    selectedTrackId_ = trackId;
    selectedTrackIds_ = { trackId };
    trackDeleteArmed_ = false;
    trackDeleteArmed_ = false;
    for (auto& hdr : headers_) {
        hdr->setSelected(hdr->getTrackId() == trackId);
    }
    repaint();
}

void ArrangementView::rebuildFromProject() {
    headers_.clear();
    clips_.clear();
    takeToggleButtons_.clear();
    visibleTrackOrder_.clear();

    const auto audioInOpts = audioEngine_.getAvailableAudioInputOptions();
    const auto midiInOpts = audioEngine_.getAvailableMidiInputOptions();
    const auto audioDevTooltip = audioEngine_.getActiveAudioInputDeviceName();

    juce::Component::SafePointer<ArrangementView> safeThis(this);

    auto addRow = [&](const TrackModel& t, int depth) {
        visibleTrackOrder_.push_back(t.id);
        const bool isSel = std::find(selectedTrackIds_.begin(), selectedTrackIds_.end(), t.id) != selectedTrackIds_.end();
        std::string outLabel = "Master";
        if (t.type == TrackType::Master) {
            outLabel = "Main 1/2";
        } else if (!t.parentGroupId.empty() && t.type != TrackType::Return) {
            if (const auto* grp = project_.findTrackById(t.parentGroupId)) {
                outLabel = grp->name;
            }
        }
        const auto& inOpts = (t.type == TrackType::Audio) ? audioInOpts
                           : (t.type == TrackType::Midi) ? midiInOpts
                                                         : std::vector<std::string>{};
        auto hdr = std::make_unique<TrackHeaderComponent>(t, depth, isSel, inOpts, outLabel, audioDevTooltip);

        hdr->onSelectTrack = [safeThis](const std::string& tid, bool shiftHeld, bool ctrlHeld) {
            if (!safeThis) return;
            safeThis->grabKeyboardFocus();
            safeThis->selectTrackInPlace(tid, shiftHeld, ctrlHeld, true, true);
        };

        hdr->onToggleFold = [safeThis](const std::string& tid) {
            if (!safeThis) return;
            if (auto* trk = safeThis->project_.findTrackById(tid)) {
                trk->folded = !trk->folded;
                safeThis->scheduleRebuild();
            }
        };

        hdr->onMuteChanged = [safeThis](const std::string& tid, bool m) {
            if (!safeThis) return;
            if (auto* trk = safeThis->project_.findTrackById(tid)) {
                trk->mute = m;
                safeThis->audioEngine_.syncAtomicParameters(safeThis->project_);
            }
        };

        hdr->onSoloChanged = [safeThis](const std::string& tid, bool s) {
            if (!safeThis) return;
            if (auto* trk = safeThis->project_.findTrackById(tid)) {
                trk->solo = s;
                safeThis->audioEngine_.syncAtomicParameters(safeThis->project_);
            }
        };

        hdr->onArmChanged = [safeThis](const std::string& tid, bool a) {
            if (!safeThis) return;
            if (auto* trk = safeThis->project_.findTrackById(tid)) {
                trk->recordArm = a;
                safeThis->audioEngine_.syncAtomicParameters(safeThis->project_);
            }
        };

        hdr->onScaleAwarenessToggled = [safeThis](const std::string& tid, bool enabled) {
            if (!safeThis) return;
            if (safeThis->onBeforeProjectEdit) safeThis->onBeforeProjectEdit("Toggle Scale Awareness");
            safeThis->project_.setTrackScaleAwareness(tid, enabled);
            if (safeThis->onAfterProjectEdit) safeThis->onAfterProjectEdit("Toggle Scale Awareness");
            safeThis->scheduleRebuild();
            if (safeThis->onProjectMutated) safeThis->onProjectMutated();
        };

        hdr->onRequestGroupSelected = [safeThis](const std::string& tid) {
            if (!safeThis) return;
            if (safeThis->selectedTrackIds_.empty()) safeThis->selectedTrackIds_.push_back(tid);
            safeThis->toggleGroupOrUngroupSelection();
        };

        hdr->onRequestUngroup = [safeThis](const std::string& tid) {
            if (!safeThis) return;
            if (safeThis->onBeforeProjectEdit) safeThis->onBeforeProjectEdit("Ungroup");
            std::vector<std::string> removedSlots;
            safeThis->project_.ungroupTrack(tid, &removedSlots);
            for (const auto& sid : removedSlots) {
                safeThis->audioEngine_.getPluginHost().removeSlotInstance(sid);
            }
            if (safeThis->onAfterProjectEdit) safeThis->onAfterProjectEdit("Ungroup");
            safeThis->scheduleRebuild();
            if (safeThis->onProjectMutated) safeThis->onProjectMutated();
        };

        hdr->onRequestAddTrack = [safeThis](TrackType type) {
            if (safeThis) safeThis->addTrackOfType(type, false);
        };

        hdr->onRequestAddDrumRackTrack = [safeThis]() {
            if (safeThis) safeThis->addTrackOfType(TrackType::Midi, true);
        };

        hdr->onRequestToggleDrumRack = [safeThis](const std::string& tid) {
            if (safeThis) safeThis->toggleDrumRackOnTrack(tid);
        };

        hdr->onRequestDeleteTrack = [safeThis](const std::string& tid) {
            if (safeThis) safeThis->deleteTrackById(tid);
        };

        hdr->onRequestDuplicateTrack = [safeThis](const std::string& tid) {
            if (!safeThis) return;
            safeThis->selectedTrackId_ = tid;
            safeThis->duplicateSelectedTrack();
        };

        hdr->onRequestChangeColor = [safeThis](const std::string& tid, const std::string& hex) {
            if (!safeThis) return;
            if (auto* trk = safeThis->project_.findTrackById(tid)) {
                trk->colorHex = hex;
                safeThis->scheduleRebuild();
                if (safeThis->onProjectMutated) safeThis->onProjectMutated();
            }
        };

        hdr->onRequestRenameTrack = [safeThis](const std::string& tid, const std::string& newName) {
            if (!safeThis || newName.empty()) return;
            if (auto* trk = safeThis->project_.findTrackById(tid)) {
                trk->name = newName;
                safeThis->scheduleRebuild();
                if (safeThis->onProjectMutated) safeThis->onProjectMutated();
            }
        };

        hdr->onRequestCopyFxChain = [safeThis](const std::string& tid) {
            if (safeThis && safeThis->onCopyTrackFxChain) safeThis->onCopyTrackFxChain(tid);
        };

        hdr->onRequestPasteFxChain = [safeThis](const std::string& tid) {
            if (safeThis && safeThis->onPasteTrackFxChain) safeThis->onPasteTrackFxChain(tid);
        };

        hdr->onPluginSlotDropped = [safeThis](const std::string& slotId, const std::string& targetTid, bool copy) {
            if (safeThis && safeThis->onPluginDroppedOnTrack) safeThis->onPluginDroppedOnTrack(slotId, targetTid, copy);
        };

        hdr->onFxRackDropped = [safeThis](const std::string& rackName, const std::string& targetTid) {
            if (safeThis && safeThis->onFxRackDroppedOnTrack) safeThis->onFxRackDroppedOnTrack(rackName, targetTid);
        };

        hdr->onBrowserPluginDropped = [safeThis](const std::string& pluginId, const std::string& targetTid) {
            if (safeThis && safeThis->onBrowserPluginDroppedOnTrack) safeThis->onBrowserPluginDroppedOnTrack(pluginId, targetTid);
        };

        hdr->onVolumeChanged = [safeThis](const std::string& tid, float volDb) {
            if (!safeThis) return;
            if (auto* trk = safeThis->project_.findTrackById(tid)) {
                trk->volumeDb = volDb;
                safeThis->audioEngine_.syncAtomicParameters(safeThis->project_);
            }
        };

        hdr->onPanChanged = [safeThis](const std::string& tid, float pan) {
            if (!safeThis) return;
            if (auto* trk = safeThis->project_.findTrackById(tid)) {
                trk->pan = pan;
                safeThis->audioEngine_.syncAtomicParameters(safeThis->project_);
            }
        };

        hdr->onMonitorModeChanged = [safeThis](const std::string& tid, MonitorMode mode) {
            if (!safeThis) return;
            if (auto* trk = safeThis->project_.findTrackById(tid)) {
                trk->monitorMode = mode;
                safeThis->audioEngine_.syncAtomicParameters(safeThis->project_);
            }
        };

        hdr->onSendChanged = [safeThis](const std::string& tid, const std::string& retId, float db) {
            if (!safeThis) return;
            if (auto* trk = safeThis->project_.findTrackById(tid)) {
                bool found = false;
                for (auto& s : trk->sends) {
                    if (s.returnTrackId == retId) {
                        s.levelDb = db;
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    trk->sends.push_back({ retId, db, false });
                }
                safeThis->audioEngine_.syncAtomicParameters(safeThis->project_);
            }
        };

        hdr->onResetClipLatch = [safeThis](const std::string& tid) {
            if (!safeThis) return;
            if (const auto* trk = safeThis->project_.findTrackById(tid)) {
                if (trk->type == TrackType::Master) {
                    safeThis->audioEngine_.resetAllClipLatches();
                    return;
                }
            }
            safeThis->audioEngine_.resetTrackClipLatch(tid);
        };

        hdr->onAudioInputChanged = [safeThis](const std::string& tid, const std::string& chName) {
            if (!safeThis) return;
            if (auto* trk = safeThis->project_.findTrackById(tid)) {
                trk->audioInputChannel = chName;
                safeThis->audioEngine_.syncAtomicParameters(safeThis->project_);
            }
        };

        hdr->onMidiInputChanged = [safeThis](const std::string& tid, const std::string& devName) {
            if (!safeThis) return;
            if (auto* trk = safeThis->project_.findTrackById(tid)) {
                trk->midiInputDevice = devName;
                safeThis->audioEngine_.syncAtomicParameters(safeThis->project_);
            }
        };

        hdr->onTrackHeightChanged = [safeThis](const std::string& tid, int newH, bool allTracks, bool commit) {
            if (!safeThis) return;
            const int h = std::clamp(newH, 36, 140);
            if (allTracks) {
                for (auto& trk : safeThis->project_.tracks) trk.heightPx = h;
                for (auto& trk : safeThis->project_.returns) trk.heightPx = h;
                safeThis->project_.master.heightPx = h;
            } else if (auto* trk = safeThis->project_.findTrackById(tid)) {
                trk->heightPx = h;
            }
            safeThis->resized();
            safeThis->repaint();
            if (commit) safeThis->scheduleRebuild();
        };

        hdr->onRequestFreezeAndFlatten = [safeThis](const std::string& tid) {
            if (safeThis && safeThis->onFreezeAndFlattenTrack) safeThis->onFreezeAndFlattenTrack(tid);
        };
        hdr->onRequestBounceToNewTrack = [safeThis](const std::string& tid) {
            if (!safeThis || !safeThis->onBounceTrackOrGroupToAudio) return;
            double startB = 0.0;
            double lenB = 16.0;
            if (safeThis->hasTimeSelection_ && safeThis->timeSelEndBeat_ > safeThis->timeSelStartBeat_ + 0.01) {
                startB = std::max(0.0, safeThis->timeSelStartBeat_);
                lenB = std::max(0.25, safeThis->timeSelEndBeat_ - safeThis->timeSelStartBeat_);
            } else {
                double minS = 1e9;
                double maxE = 0.0;
                auto isDescendant = [&](const std::string& cid) -> bool {
                    std::string cur = cid;
                    int guard = 0;
                    while (!cur.empty() && guard++ < 16) {
                        const auto* tr = safeThis->project_.findTrackById(cur);
                        if (!tr) break;
                        if (tr->parentGroupId == tid) return true;
                        cur = tr->parentGroupId;
                    }
                    return false;
                };
                for (const auto& tr : safeThis->project_.tracks) {
                    if (tr.id != tid && !isDescendant(tr.id)) continue;
                    for (const auto& c : tr.audioClips) {
                        minS = std::min(minS, c.startBeat);
                        maxE = std::max(maxE, c.startBeat + c.lengthBeats);
                    }
                    for (const auto& c : tr.midiClips) {
                        minS = std::min(minS, c.startBeat);
                        maxE = std::max(maxE, c.startBeat + c.lengthBeats);
                    }
                }
                if (maxE > minS + 0.05) {
                    startB = std::max(0.0, minS);
                    lenB = std::max(0.25, maxE - startB);
                }
            }
            safeThis->onBounceTrackOrGroupToAudio(tid, startB, lenB);
        };
        hdr->onRequestCleanTrackAudio = [safeThis](const std::string& tid) {
            if (safeThis && safeThis->onCleanTrackAudio) safeThis->onCleanTrackAudio(tid);
        };

        hdr->onTrackDragHover = [safeThis](const std::string& /*draggedId*/, const std::string& targetId, bool dropIntoGroup, bool insertAfter) {
            if (!safeThis) return;
            safeThis->trackDropActive_ = true;
            safeThis->trackDropTargetId_ = targetId;
            safeThis->trackDropIntoGroup_ = dropIntoGroup;
            safeThis->trackDropInsertAfter_ = insertAfter;
            safeThis->repaint();
        };

        hdr->onTrackDragExit = [safeThis]() {
            if (!safeThis) return;
            safeThis->trackDropActive_ = false;
            safeThis->trackDropTargetId_.clear();
            safeThis->repaint();
        };

        hdr->onTrackDropped = [safeThis](const std::string& draggedId, const std::string& targetId, bool dropIntoGroup, bool insertAfter) {
            if (!safeThis) return;
            safeThis->trackDropActive_ = false;
            safeThis->trackDropTargetId_.clear();
            if (safeThis->onBeforeProjectEdit) safeThis->onBeforeProjectEdit("Reorder Track");
            if (safeThis->project_.moveTrack(draggedId, targetId, dropIntoGroup, insertAfter)) {
                if (safeThis->onAfterProjectEdit) safeThis->onAfterProjectEdit("Reorder Track");
                safeThis->audioEngine_.rebuildGraph(safeThis->project_);
                safeThis->scheduleRebuild();
                if (safeThis->onProjectMutated) safeThis->onProjectMutated();
            }
            safeThis->repaint();
        };

        headerClipLayer_.addAndMakeVisible(*hdr);
        headers_.push_back(std::move(hdr));

        if (!t.takeLanes.empty()) {
            auto toggleBtn = std::make_unique<juce::TextButton>(
                (t.takeLanesExpanded ? "v " : "> ") + juce::String(t.takeLanes.size()));
            toggleBtn->setComponentID(t.id);
            toggleBtn->setTooltip("Expand/Collapse Take Lanes (" + juce::String(t.takeLanes.size()) + ")");
            const std::string tidCopy = t.id;
            toggleBtn->onClick = [safeThis, tidCopy]() {
                if (!safeThis) return;
                if (auto* trk = safeThis->project_.findTrackById(tidCopy)) {
                    trk->takeLanesExpanded = !trk->takeLanesExpanded;
                    safeThis->scheduleRebuild();
                }
            };
            headerClipLayer_.addAndMakeVisible(*toggleBtn);
            takeToggleButtons_.push_back(std::move(toggleBtn));
        }

        auto wireClipCallbacks = [safeThis](ClipComponent& cc) {
            cc.onSelectClip = [safeThis](const std::string& cid, const std::string& tid, bool sh, bool ct) {
                if (safeThis) safeThis->selectClip(cid, tid, sh, ct);
            };
            cc.onBodyClickedForPlayhead = [safeThis](int parentX, bool altDown) {
                if (safeThis) safeThis->jumpPlayheadToArrangementX(parentX + kHeaderWidth, altDown);
            };
            cc.onBodyShiftDragStart = [safeThis](int parentX) {
                if (!safeThis) return;
                const double b = safeThis->snapBeatValue(safeThis->xToBeat(parentX + kHeaderWidth));
                safeThis->draggingTimeSel_ = true;
                safeThis->hasTimeSelection_ = true;
                safeThis->timeSelAnchorBeat_ = b;
                safeThis->timeSelStartBeat_ = b;
                safeThis->timeSelEndBeat_ = b;
                safeThis->repaint();
            };
            cc.onBodyShiftDragUpdate = [safeThis](int parentX) {
                if (!safeThis || !safeThis->draggingTimeSel_) return;
                const double cur = safeThis->snapBeatValue(safeThis->xToBeat(parentX + kHeaderWidth));
                safeThis->timeSelStartBeat_ = std::min(safeThis->timeSelAnchorBeat_, cur);
                safeThis->timeSelEndBeat_ = std::max(safeThis->timeSelAnchorBeat_, cur);
                safeThis->repaint();
            };
            cc.onBodyShiftDragEnd = [safeThis]() {
                if (!safeThis) return;
                safeThis->draggingTimeSel_ = false;
                if (safeThis->timeSelEndBeat_ <= safeThis->timeSelStartBeat_ + 0.01) {
                    safeThis->hasTimeSelection_ = false;
                }
                safeThis->repaint();
            };
            cc.onDoubleClickClip = [safeThis](const std::string& cid, const std::string& tid, bool midi) {
                if (safeThis && safeThis->onClipDoubleClicked) {
                    safeThis->onClipDoubleClicked(cid, tid, midi);
                }
            };
            cc.onMoveClip = [safeThis](const std::string& cid, double dBeats, int parentY, bool commit) {
                if (safeThis) safeThis->moveClipToTrackAndBeat(cid, dBeats, parentY + kMinimapHeight + kRulerHeight, commit);
            };
            cc.onResizeOrStretchClip = [safeThis](const std::string& cid, double dBeats, bool stretchMode, bool commit) {
                if (safeThis) safeThis->resizeOrStretchClip(cid, dBeats, stretchMode, commit);
            };
            cc.onTrimLeftEdge = [safeThis](const std::string& cid, double dBeats, bool commit) {
                if (safeThis) safeThis->trimClipLeftEdge(cid, dBeats, commit);
            };
            cc.onSlipClipContent = [safeThis](const std::string& cid, double dBeats, bool commit) {
                if (safeThis) safeThis->slipClipContent(cid, dBeats, commit);
            };
            cc.onStretchByFactor = [safeThis](const std::string& cid, double factor) {
                if (safeThis) safeThis->stretchClipByFactor(cid, factor);
            };
            cc.onCopyClip = [safeThis](const std::string& cid) {
                if (!safeThis) return;
                if (std::find(safeThis->selectedClipIds_.begin(), safeThis->selectedClipIds_.end(), cid) == safeThis->selectedClipIds_.end()) {
                    safeThis->selectedClipIds_ = { cid };
                }
                safeThis->copySelectedClips();
            };
            cc.onCutClip = [safeThis](const std::string& cid) {
                if (!safeThis) return;
                if (std::find(safeThis->selectedClipIds_.begin(), safeThis->selectedClipIds_.end(), cid) == safeThis->selectedClipIds_.end()) {
                    safeThis->selectedClipIds_ = { cid };
                }
                safeThis->cutSelectedClips();
            };
            cc.onDuplicateClip = [safeThis](const std::string& cid) {
                if (!safeThis) return;
                safeThis->selectedClipIds_ = { cid };
                safeThis->duplicateSelectedClips();
            };
            cc.onSplitClip = [safeThis](const std::string& cid) {
                if (!safeThis) return;
                safeThis->selectedClipIds_ = { cid };
                safeThis->splitSelectedClipsAtBeat(safeThis->audioEngine_.getTransport().getPlayheadBeats());
            };
            cc.onToggleLoopClip = [safeThis](const std::string& cid) {
                if (!safeThis) return;
                if (auto* ac = safeThis->project_.findAudioClipById(cid)) {
                    ac->looped = !ac->looped;
                    if (safeThis->onProjectMutated) safeThis->onProjectMutated();
                }
            };
            cc.onToggleMuteClip = [safeThis](const std::string& cid) {
                if (!safeThis) return;
                if (std::find(safeThis->selectedClipIds_.begin(), safeThis->selectedClipIds_.end(), cid) == safeThis->selectedClipIds_.end()) {
                    safeThis->selectedClipIds_ = { cid };
                }
                safeThis->toggleMuteSelectedClips();
            };
            cc.onReverseClip = [safeThis](const std::string& cid) {
                if (!safeThis) return;
                if (std::find(safeThis->selectedClipIds_.begin(), safeThis->selectedClipIds_.end(), cid) == safeThis->selectedClipIds_.end()) {
                    safeThis->selectedClipIds_ = { cid };
                }
                safeThis->reverseSelectedAudioClips();
            };
            cc.onConsolidateClip = [safeThis](const std::string& cid) {
                if (!safeThis) return;
                if (std::find(safeThis->selectedClipIds_.begin(), safeThis->selectedClipIds_.end(), cid) == safeThis->selectedClipIds_.end()) {
                    safeThis->selectedClipIds_ = { cid };
                }
                safeThis->consolidateSelectedClips();
            };
            cc.onBounceClipToAudio = [safeThis](const std::string& cid) {
                if (!safeThis || !safeThis->onBounceMidiClipToAudio) return;
                for (const auto& tr : safeThis->project_.tracks) {
                    for (const auto& mc : tr.midiClips) {
                        if (mc.id == cid) {
                            safeThis->onBounceMidiClipToAudio(cid, tr.id);
                            return;
                        }
                    }
                }
            };
            cc.onCleanAudioClip = [safeThis](const std::string& cid) {
                if (!safeThis) return;
                if (std::find(safeThis->selectedClipIds_.begin(), safeThis->selectedClipIds_.end(), cid) == safeThis->selectedClipIds_.end()) {
                    safeThis->selectedClipIds_ = { cid };
                    safeThis->rebuildFromProject();
                }
                if (safeThis->onCleanAudioClip) safeThis->onCleanAudioClip(cid);
            };
            cc.onSetClipFades = [safeThis](const std::string& cid, double fi, double fo) {
                if (!safeThis) return;
                if (auto* ac = safeThis->project_.findAudioClipById(cid)) {
                    if (safeThis->onBeforeProjectEdit) safeThis->onBeforeProjectEdit("Set Clip Fades");
                    ac->fadeInBeats = fi;
                    ac->fadeOutBeats = fo;
                    if (safeThis->onAfterProjectEdit) safeThis->onAfterProjectEdit("Set Clip Fades");
                    safeThis->scheduleRebuild();
                    if (safeThis->onProjectMutated) safeThis->onProjectMutated();
                }
            };
            cc.onDeleteClip = [safeThis](const std::string& cid) {
                if (safeThis) safeThis->deleteClipById(cid);
            };
        };

        for (const auto& ac : t.audioClips) {
            const bool cSel = std::find(selectedClipIds_.begin(), selectedClipIds_.end(), ac.id) != selectedClipIds_.end();
            double sr = 44100.0;
            auto previewBuf = audioEngine_.getAudioCache().getRawBuffer(ac.relativeFilePath, sr);
            double contentLen = ac.loopLengthBeats;
            if (contentLen <= 0.05 && previewBuf && previewBuf->getNumSamples() > 0 && sr > 0.0) {
                const double effBpm = ac.warped ? std::max(20.0, ac.sourceBpm) : std::max(20.0, project_.bpm);
                contentLen = (static_cast<double>(previewBuf->getNumSamples()) / sr) * (effBpm / 60.0);
            }
            if (contentLen <= 0.05) contentLen = ac.lengthBeats;
            auto cc = std::make_unique<ClipComponent>(
                ac.id, t.id, ac.name, ac.colorHex.empty() ? t.colorHex : ac.colorHex,
                false, cSel, ac.startBeat, ac.lengthBeats, pixelsPerBeat_,
                ac.muted, ac.reversed, ac.fadeInBeats, ac.fadeOutBeats, showFadeHandles_,
                std::vector<MidiNote>{}, std::move(previewBuf), ac.offsetBeats, contentLen);
            wireClipCallbacks(*cc);
            cc->setInterceptsMouseClicks(!automationMode_, !automationMode_);
            clipClipLayer_.addAndMakeVisible(*cc);
            clips_.push_back(std::move(cc));
        }

        for (const auto& mc : t.midiClips) {
            const bool cSel = std::find(selectedClipIds_.begin(), selectedClipIds_.end(), mc.id) != selectedClipIds_.end();
            const double contentLen = (mc.loopLengthBeats > 0.05) ? mc.loopLengthBeats : mc.lengthBeats;
            auto cc = std::make_unique<ClipComponent>(
                mc.id, t.id, mc.name, mc.colorHex.empty() ? t.colorHex : mc.colorHex,
                true, cSel, mc.startBeat, mc.lengthBeats, pixelsPerBeat_,
                mc.muted, false, 0.0, 0.0, false, mc.notes, nullptr, mc.offsetBeats, contentLen);
            wireClipCallbacks(*cc);
            cc->setInterceptsMouseClicks(!automationMode_, !automationMode_);
            clipClipLayer_.addAndMakeVisible(*cc);
            clips_.push_back(std::move(cc));
        }
    };

    for (const auto& t : project_.tracks) {
        if (project_.isTrackOrAncestorFolded(t.id)) continue;
        addRow(t, project_.getTrackNestingDepth(t.id));
    }
    for (const auto& r : project_.returns) {
        addRow(r, 0);
    }
    addRow(project_.master, 0);

    for (auto& btn : takeToggleButtons_) {
        btn->toFront(false);
    }
    vScrollBar_.toFront(false);
    hScrollBar_.toFront(false);
    updateScrollBars();
    resized();
    repaint();
}

void ArrangementView::selectClip(const std::string& clipId, const std::string& trackId, bool shiftHeld, bool ctrlHeld) {
    if (ctrlHeld) {
        auto it = std::find(selectedClipIds_.begin(), selectedClipIds_.end(), clipId);
        if (it != selectedClipIds_.end()) selectedClipIds_.erase(it);
        else selectedClipIds_.push_back(clipId);
    } else if (shiftHeld && !selectedClipIds_.empty()) {
        if (std::find(selectedClipIds_.begin(), selectedClipIds_.end(), clipId) == selectedClipIds_.end()) {
            selectedClipIds_.push_back(clipId);
        }
    } else {
        // If already part of multi-selection, preserve multi-selection so user can drag multiple clips together!
        if (std::find(selectedClipIds_.begin(), selectedClipIds_.end(), clipId) == selectedClipIds_.end()) {
            selectedClipIds_ = { clipId };
        }
    }

    selectedTrackId_ = trackId;
    selectedTrackIds_ = { trackId };
    trackDeleteArmed_ = false;
    // Update selection highlights IN PLACE without destroying ClipComponents mid-drag!
    for (auto& hdr : headers_) {
        hdr->setSelected(hdr->getTrackId() == trackId);
    }
    syncClipSelectionVisuals();
    if (onTrackSelectionChanged) onTrackSelectionChanged(trackId);
    if (onClipSelectionChanged) onClipSelectionChanged(selectedClipIds_);
}

void ArrangementView::selectAllClips() {
    selectedClipIds_.clear();
    for (const auto& t : project_.tracks) {
        for (const auto& ac : t.audioClips) selectedClipIds_.push_back(ac.id);
        for (const auto& mc : t.midiClips) selectedClipIds_.push_back(mc.id);
    }
    syncClipSelectionVisuals();
    if (!selectedClipIds_.empty() && onClipSelectionChanged) {
        onClipSelectionChanged(selectedClipIds_);
    }
}

void ArrangementView::copySelectedClips() {
    if (selectedClipIds_.empty()) return;
    clipboard_.audioClips.clear();
    clipboard_.midiClips.clear();
    double minBeat = std::numeric_limits<double>::max();

    for (const auto& cid : selectedClipIds_) {
        if (const auto* ac = project_.findAudioClipById(cid)) {
            clipboard_.audioClips.push_back(*ac);
            minBeat = std::min(minBeat, ac->startBeat);
        } else if (const auto* mc = project_.findMidiClipById(cid)) {
            clipboard_.midiClips.push_back(*mc);
            minBeat = std::min(minBeat, mc->startBeat);
        }
    }
    clipboard_.originBeat = (minBeat < std::numeric_limits<double>::max()) ? minBeat : 0.0;
}

void ArrangementView::cutSelectedClips() {
    copySelectedClips();
    deleteSelectedElements();
}

void ArrangementView::pasteClipsAtBeat(double beat, const std::string& preferredTrackId) {
    if (clipboard_.audioClips.empty() && clipboard_.midiClips.empty()) return;
    if (onBeforeProjectEdit) onBeforeProjectEdit("Paste Clips");

    auto findTargetTrack = [&](TrackType needed) -> TrackModel* {
        if (!preferredTrackId.empty()) {
            if (auto* t = project_.findTrackById(preferredTrackId); t && t->type == needed) return t;
        }
        if (!selectedTrackId_.empty()) {
            if (auto* t = project_.findTrackById(selectedTrackId_); t && t->type == needed) return t;
        }
        for (auto& t : project_.tracks) {
            if (t.type == needed) return &t;
        }
        return &project_.addTrack(needed, needed == TrackType::Midi ? "MIDI Track" : "Audio Track");
    };

    std::vector<std::string> pastedIds;
    for (auto ac : clipboard_.audioClips) {
        ac.id = ProjectModel::generateId("aclip");
        ac.startBeat = std::max(0.0, beat + (ac.startBeat - clipboard_.originBeat));
        pastedIds.push_back(ac.id);
        findTargetTrack(TrackType::Audio)->audioClips.push_back(std::move(ac));
    }
    for (auto mc : clipboard_.midiClips) {
        mc.id = ProjectModel::generateId("mclip");
        mc.startBeat = std::max(0.0, beat + (mc.startBeat - clipboard_.originBeat));
        for (auto& n : mc.notes) n.id = ProjectModel::generateId("n");
        pastedIds.push_back(mc.id);
        findTargetTrack(TrackType::Midi)->midiClips.push_back(std::move(mc));
    }

    selectedClipIds_ = std::move(pastedIds);
    if (onAfterProjectEdit) onAfterProjectEdit("Paste Clips");
    scheduleRebuild();
    if (onProjectMutated) onProjectMutated();
}

void ArrangementView::insertEmptyMidiClipAt(const std::string& trackId, double startBeat) {
    auto* t = project_.findTrackById(trackId);
    if (!t || t->type != TrackType::Midi) return;

    if (onBeforeProjectEdit) onBeforeProjectEdit("Insert MIDI Clip");
    MidiClip mc;
    mc.id = ProjectModel::generateId("mclip");
    mc.sourceId = "src_" + mc.id;
    mc.name = t->name + " Clip";
    if (hasTimeSelection_ && timeSelEndBeat_ > timeSelStartBeat_ + 0.01) {
        mc.startBeat = std::max(0.0, timeSelStartBeat_);
        mc.lengthBeats = std::max(0.25, timeSelEndBeat_ - timeSelStartBeat_);
    } else {
        mc.startBeat = std::max(0.0, std::floor(startBeat / snapBeats_) * snapBeats_);
        mc.lengthBeats = 16.0; // 4 bars
    }
    mc.scaleAdherenceEnabled = t->scaleAwarenessEnabled;
    mc.sourceKey = project_.projectKey;
    mc.colorHex = t->colorHex;
    const std::string newId = mc.id;
    t->midiClips.push_back(std::move(mc));
    selectedClipIds_ = { newId };
    selectedTrackId_ = t->id;

    if (onAfterProjectEdit) onAfterProjectEdit("Insert MIDI Clip");
    rebuildFromProject();
    if (onClipDoubleClicked) onClipDoubleClicked(newId, t->id, true);
    if (onProjectMutated) onProjectMutated();
}

void ArrangementView::toggleLoopForSelection() {
    if (hasTimeSelection_ && timeSelEndBeat_ > timeSelStartBeat_ + 0.01) {
        const double len = timeSelEndBeat_ - timeSelStartBeat_;
        const bool alreadyMatches = project_.loopEnabled
            && std::abs(project_.loopStartBeat - timeSelStartBeat_) < 0.01
            && std::abs(project_.loopLengthBeats - len) < 0.01;
        if (alreadyMatches) {
            project_.loopEnabled = false;
        } else {
            project_.loopStartBeat = timeSelStartBeat_;
            project_.loopLengthBeats = len;
            project_.loopEnabled = true;
        }
        audioEngine_.getTransport().setLoopRegion(project_.loopStartBeat, project_.loopLengthBeats, project_.loopEnabled);
        if (onLoopStateChanged) onLoopStateChanged();
        repaint();
        return;
    }

    if (!selectedClipIds_.empty()) {
        double minStart = std::numeric_limits<double>::max();
        double maxEnd = 0.0;
        for (const auto& cid : selectedClipIds_) {
            if (const auto* ac = project_.findAudioClipById(cid)) {
                minStart = std::min(minStart, ac->startBeat);
                maxEnd = std::max(maxEnd, ac->startBeat + ac->lengthBeats);
            } else if (const auto* mc = project_.findMidiClipById(cid)) {
                minStart = std::min(minStart, mc->startBeat);
                maxEnd = std::max(maxEnd, mc->startBeat + mc->lengthBeats);
            }
        }
        if (minStart < maxEnd) {
            const double len = maxEnd - minStart;
            const bool alreadyMatches = project_.loopEnabled
                && std::abs(project_.loopStartBeat - minStart) < 0.01
                && std::abs(project_.loopLengthBeats - len) < 0.01;
            if (alreadyMatches) {
                project_.loopEnabled = false;
            } else {
                project_.loopStartBeat = minStart;
                project_.loopLengthBeats = len;
                project_.loopEnabled = true;
            }
            audioEngine_.getTransport().setLoopRegion(project_.loopStartBeat, project_.loopLengthBeats, project_.loopEnabled);
            if (onLoopStateChanged) onLoopStateChanged();
            repaint();
            return;
        }
    }

    project_.loopEnabled = !project_.loopEnabled;
    audioEngine_.getTransport().setLoopRegion(project_.loopStartBeat, project_.loopLengthBeats, project_.loopEnabled);
    if (onLoopStateChanged) onLoopStateChanged();
    repaint();
}

void ArrangementView::toggleMuteSelectedClips() {
    if (selectedClipIds_.empty()) return;
    if (onBeforeProjectEdit) onBeforeProjectEdit("Toggle Mute Clips");
    for (const auto& cid : selectedClipIds_) {
        if (auto* ac = project_.findAudioClipById(cid)) ac->muted = !ac->muted;
        else if (auto* mc = project_.findMidiClipById(cid)) mc->muted = !mc->muted;
    }
    if (onAfterProjectEdit) onAfterProjectEdit("Toggle Mute Clips");
    scheduleRebuild();
    if (onProjectMutated) onProjectMutated();
}

void ArrangementView::reverseSelectedAudioClips() {
    if (selectedClipIds_.empty()) return;
    bool changed = false;
    if (onBeforeProjectEdit) onBeforeProjectEdit("Reverse Audio Clips");
    for (const auto& cid : selectedClipIds_) {
        if (auto* ac = project_.findAudioClipById(cid)) {
            ac->reversed = !ac->reversed;
            changed = true;
        }
    }
    if (changed) {
        if (onAfterProjectEdit) onAfterProjectEdit("Reverse Audio Clips");
        scheduleRebuild();
        if (onProjectMutated) onProjectMutated();
    }
}

void ArrangementView::consolidateSelectedClips() {
    if (selectedClipIds_.empty()) return;
    if (onBeforeProjectEdit) onBeforeProjectEdit("Consolidate Clips");

    std::vector<std::string> newSelected;
    for (auto& t : project_.tracks) {
        // Consolidate selected MIDI clips on this track into one merged MidiClip
        std::vector<MidiClip> selMidi;
        for (const auto& mc : t.midiClips) {
            if (std::find(selectedClipIds_.begin(), selectedClipIds_.end(), mc.id) != selectedClipIds_.end()) {
                selMidi.push_back(mc);
            }
        }
        if (!selMidi.empty()) {
            double minStart = std::numeric_limits<double>::max();
            double maxEnd = 0.0;
            for (const auto& mc : selMidi) {
                minStart = std::min(minStart, mc.startBeat);
                maxEnd = std::max(maxEnd, mc.startBeat + mc.lengthBeats);
            }
            MidiClip merged;
            merged.id = ProjectModel::generateId("mclip");
            merged.sourceId = "src_" + merged.id;
            merged.name = t.name + " [Cons]";
            merged.startBeat = minStart;
            merged.lengthBeats = std::max(0.25, maxEnd - minStart);
            merged.scaleAdherenceEnabled = t.scaleAwarenessEnabled;
            merged.sourceKey = project_.projectKey;
            merged.colorHex = t.colorHex;
            for (const auto& mc : selMidi) {
                for (auto n : mc.notes) {
                    n.id = ProjectModel::generateId("n");
                    n.startBeat = (mc.startBeat + n.startBeat) - minStart;
                    merged.notes.push_back(std::move(n));
                }
            }
            t.midiClips.erase(
                std::remove_if(t.midiClips.begin(), t.midiClips.end(),
                               [&](const MidiClip& c) {
                                   return std::find(selectedClipIds_.begin(), selectedClipIds_.end(), c.id) != selectedClipIds_.end();
                               }),
                t.midiClips.end());
            newSelected.push_back(merged.id);
            t.midiClips.push_back(std::move(merged));
        }

        // Consolidate selected Audio clips on this track into a single rendered in-memory buffer + AudioClip
        std::vector<AudioClip> selAudio;
        for (const auto& ac : t.audioClips) {
            if (std::find(selectedClipIds_.begin(), selectedClipIds_.end(), ac.id) != selectedClipIds_.end()) {
                selAudio.push_back(ac);
            }
        }
        if (!selAudio.empty()) {
            double minStart = std::numeric_limits<double>::max();
            double maxEnd = 0.0;
            for (const auto& ac : selAudio) {
                minStart = std::min(minStart, ac.startBeat);
                maxEnd = std::max(maxEnd, ac.startBeat + ac.lengthBeats);
            }
            const double sr = audioEngine_.getSampleRate();
            const double spb = (sr * 60.0) / std::max(20.0, project_.bpm);
            const int totalSamples = std::max(1, static_cast<int>(std::llround((maxEnd - minStart) * spb)));
            auto outBuf = std::make_shared<juce::AudioBuffer<float>>(2, totalSamples);
            outBuf->clear();

            for (const auto& ac : selAudio) {
                if (ac.muted) continue;
                auto buf = audioEngine_.getAudioCache().getWarpedBufferForClip(ac, project_.bpm, sr);
                if (!buf || buf->getNumSamples() <= 0) continue;
                const int dstStart = static_cast<int>(std::llround((ac.startBeat - minStart) * spb));
                const int clipLen = static_cast<int>(std::llround(ac.lengthBeats * spb));
                const float gain = AudioGraphBuilder::dbToLinear(ac.gainDb);
                for (int k = 0; k < clipLen && dstStart + k < totalSamples; ++k) {
                    const int srcIdx = ac.looped ? (k % buf->getNumSamples()) : k;
                    if (srcIdx >= buf->getNumSamples()) break;
                    for (int ch = 0; ch < 2; ++ch) {
                        outBuf->addSample(ch, dstStart + k, buf->getSample(std::min(ch, buf->getNumChannels() - 1), srcIdx) * gain);
                    }
                }
            }

            AudioClip merged;
            merged.id = ProjectModel::generateId("aclip");
            merged.sourceId = "src_" + merged.id;
            merged.name = t.name + " [Cons]";
            merged.relativeFilePath = "./samples/" + merged.id + ".wav";
            merged.startBeat = minStart;
            merged.lengthBeats = std::max(0.25, maxEnd - minStart);
            merged.sourceBpm = project_.bpm;
            merged.warped = true;
            merged.looped = true;
            merged.scaleAdherenceEnabled = t.scaleAwarenessEnabled;
            merged.colorHex = t.colorHex;
            audioEngine_.getAudioCache().registerBuffer(merged.relativeFilePath, outBuf, sr);

            t.audioClips.erase(
                std::remove_if(t.audioClips.begin(), t.audioClips.end(),
                               [&](const AudioClip& c) {
                                   return std::find(selectedClipIds_.begin(), selectedClipIds_.end(), c.id) != selectedClipIds_.end();
                               }),
                t.audioClips.end());
            newSelected.push_back(merged.id);
            t.audioClips.push_back(std::move(merged));
        }
    }

    if (!newSelected.empty()) selectedClipIds_ = std::move(newSelected);
    if (onAfterProjectEdit) onAfterProjectEdit("Consolidate Clips");
    scheduleRebuild();
    if (onProjectMutated) onProjectMutated();
}

void ArrangementView::toggleAutomationMode() {
    automationMode_ = !automationMode_;
    for (auto& cc : clips_) {
        cc->setInterceptsMouseClicks(!automationMode_, !automationMode_);
    }
    repaint();
}

void ArrangementView::toggleAutomationLane() {
    automationLane_ = (automationLane_ == AutomationLane::Volume) ? AutomationLane::Pan : AutomationLane::Volume;
    if (!automationMode_) toggleAutomationMode();
    else repaint();
}

void ArrangementView::toggleFadeHandles() {
    showFadeHandles_ = !showFadeHandles_;
    for (auto& cc : clips_) {
        cc->setShowFadeHandles(showFadeHandles_);
    }
    repaint();
}

void ArrangementView::insertSilenceAtSelection() {
    double start = 0.0, len = 4.0;
    getActiveTimeRange(start, len);
    if (onBeforeProjectEdit) onBeforeProjectEdit("Insert Silence");
    project_.insertSilence(start, len);
    if (onAfterProjectEdit) onAfterProjectEdit("Insert Silence");
    scheduleRebuild();
    if (onProjectMutated) onProjectMutated();
}

void ArrangementView::cutTimeSelection() {
    double start = 0.0, len = 4.0;
    getActiveTimeRange(start, len);
    if (onBeforeProjectEdit) onBeforeProjectEdit("Cut Time");
    project_.deleteTimeRange(start, len);
    if (onAfterProjectEdit) onAfterProjectEdit("Cut Time");
    scheduleRebuild();
    if (onProjectMutated) onProjectMutated();
}

void ArrangementView::deleteTimeSelection() {
    double start = 0.0, len = 4.0;
    getActiveTimeRange(start, len);
    if (onBeforeProjectEdit) onBeforeProjectEdit("Delete Time");
    project_.deleteTimeRange(start, len);
    if (onAfterProjectEdit) onAfterProjectEdit("Delete Time");
    scheduleRebuild();
    if (onProjectMutated) onProjectMutated();
}

void ArrangementView::duplicateTimeSelection() {
    double start = 0.0, len = 4.0;
    getActiveTimeRange(start, len);
    if (onBeforeProjectEdit) onBeforeProjectEdit("Duplicate Time");
    project_.duplicateTimeRange(start, len);
    if (onAfterProjectEdit) onAfterProjectEdit("Duplicate Time");
    scheduleRebuild();
    if (onProjectMutated) onProjectMutated();
}

void ArrangementView::cropSelectedClips() {
    if (!hasTimeSelection_ || timeSelEndBeat_ <= timeSelStartBeat_ + 0.05 || selectedClipIds_.empty()) return;
    if (onBeforeProjectEdit) onBeforeProjectEdit("Crop Clip");
    const double sBeat = timeSelStartBeat_;
    const double eBeat = timeSelEndBeat_;
    for (const auto& cid : selectedClipIds_) {
        if (auto* ac = project_.findAudioClipById(cid)) {
            const double origEnd = ac->startBeat + ac->lengthBeats;
            const double newStart = std::max(ac->startBeat, sBeat);
            const double newEnd = std::min(origEnd, eBeat);
            if (newEnd > newStart + 0.05) {
                ac->offsetBeats += (newStart - ac->startBeat);
                ac->startBeat = newStart;
                ac->lengthBeats = newEnd - newStart;
            }
        } else if (auto* mc = project_.findMidiClipById(cid)) {
            const double origEnd = mc->startBeat + mc->lengthBeats;
            const double newStart = std::max(mc->startBeat, sBeat);
            const double newEnd = std::min(origEnd, eBeat);
            if (newEnd > newStart + 0.05) {
                const double trimLeft = newStart - mc->startBeat;
                mc->notes.erase(
                    std::remove_if(mc->notes.begin(), mc->notes.end(),
                                   [&](const MidiNote& n) { return n.startBeat < trimLeft || n.startBeat >= (newEnd - mc->startBeat); }),
                    mc->notes.end());
                for (auto& n : mc->notes) n.startBeat -= trimLeft;
                mc->startBeat = newStart;
                mc->lengthBeats = newEnd - newStart;
            }
        }
    }
    if (onAfterProjectEdit) onAfterProjectEdit("Crop Clip");
    scheduleRebuild();
    if (onProjectMutated) onProjectMutated();
}

void ArrangementView::narrowGrid() {
    snapBeats_ = std::max(0.0625, snapBeats_ * 0.5);
    repaint();
}

void ArrangementView::widenGrid() {
    snapBeats_ = std::min(4.0, snapBeats_ * 2.0);
    repaint();
}

void ArrangementView::toggleTripletGrid() {
    tripletGrid_ = !tripletGrid_;
    repaint();
}

void ArrangementView::toggleSnapEnabled() {
    snapEnabled_ = !snapEnabled_;
    repaint();
}

void ArrangementView::zoomToSelection() {
    double minStart = 0.0;
    double maxEnd = 16.0;
    if (hasTimeSelection_ && timeSelEndBeat_ > timeSelStartBeat_ + 0.25) {
        minStart = timeSelStartBeat_;
        maxEnd = timeSelEndBeat_;
    } else if (!selectedClipIds_.empty()) {
        minStart = std::numeric_limits<double>::max();
        maxEnd = 0.0;
        for (const auto& cid : selectedClipIds_) {
            if (const auto* ac = project_.findAudioClipById(cid)) {
                minStart = std::min(minStart, ac->startBeat);
                maxEnd = std::max(maxEnd, ac->startBeat + ac->lengthBeats);
            } else if (const auto* mc = project_.findMidiClipById(cid)) {
                minStart = std::min(minStart, mc->startBeat);
                maxEnd = std::max(maxEnd, mc->startBeat + mc->lengthBeats);
            }
        }
        if (minStart >= maxEnd) return;
    } else {
        minStart = project_.loopStartBeat;
        maxEnd = project_.loopStartBeat + std::max(1.0, project_.loopLengthBeats);
    }

    zoomHistory_.emplace_back(pixelsPerBeat_, scrollXBeats_);
    const int availW = std::max(100, getWidth() - kHeaderWidth - kScrollBarSize);
    pixelsPerBeat_ = std::clamp(static_cast<double>(availW) / std::max(1.0, maxEnd - minStart), 8.0, 140.0);
    scrollXBeats_ = std::max(0.0, minStart);
    scheduleRebuild();
}

void ArrangementView::zoomBack() {
    if (zoomHistory_.empty()) return;
    const auto prev = zoomHistory_.back();
    zoomHistory_.pop_back();
    pixelsPerBeat_ = prev.first;
    scrollXBeats_ = prev.second;
    scheduleRebuild();
}

std::vector<AutomationPoint>* ArrangementView::getActiveAutomationPoints(
    TrackModel* t, float& outMin, float& outMax, float& outDefault, std::string& outLabel) {
    if (automationLane_ == AutomationLane::MasterTempo) {
        outMin = 40.0f;
        outMax = 240.0f;
        outDefault = static_cast<float>(project_.bpm);
        outLabel = "TEMPO (BPM)";
        return &project_.tempoAutomation;
    }
    if (!t) return nullptr;
    if (automationLane_ == AutomationLane::Volume) {
        outMin = -60.0f;
        outMax = 6.0f;
        outDefault = t->volumeDb;
        outLabel = "VOLUME";
        return &t->volumeAutomation;
    }
    if (automationLane_ == AutomationLane::Pan) {
        outMin = -1.0f;
        outMax = 1.0f;
        outDefault = t->pan;
        outLabel = "PAN";
        return &t->panAutomation;
    }
    for (auto& lane : t->automationLanes) {
        if (lane.id == activeCustomLaneId_) {
            outMin = lane.minValue;
            outMax = lane.maxValue;
            outDefault = 0.5f * (lane.minValue + lane.maxValue);
            outLabel = lane.displayName;
            return &lane.points;
        }
    }
    // Fallback to Volume if track doesn't have that custom lane
    outMin = -60.0f;
    outMax = 6.0f;
    outDefault = t->volumeDb;
    outLabel = "VOLUME";
    return &t->volumeAutomation;
}

void ArrangementView::selectOrAddAutomationLane(const std::string& trackId,
                                                AutomationTargetType targetType,
                                                const std::string& targetSlotId,
                                                int paramIndex,
                                                const std::string& displayName,
                                                float minVal,
                                                float maxVal) {
    auto* t = project_.findTrackById(trackId);
    if (!t) return;
    for (const auto& lane : t->automationLanes) {
        if (lane.targetType == targetType && lane.targetSlotId == targetSlotId && lane.paramIndex == paramIndex) {
            activeCustomLaneId_ = lane.id;
            automationLane_ = AutomationLane::CustomParam;
            automationMode_ = true;
            for (auto& cc : clips_) cc->setInterceptsMouseClicks(false, false);
            repaint();
            return;
        }
    }
    AutomationLaneModel lane;
    lane.id = ProjectModel::generateId("auto");
    lane.targetType = targetType;
    lane.targetSlotId = targetSlotId;
    lane.paramIndex = paramIndex;
    lane.displayName = displayName;
    lane.minValue = minVal;
    lane.maxValue = maxVal;
    t->automationLanes.push_back(lane);
    activeCustomLaneId_ = lane.id;
    automationLane_ = AutomationLane::CustomParam;
    automationMode_ = true;
    for (auto& cc : clips_) cc->setInterceptsMouseClicks(false, false);
    repaint();
}

void ArrangementView::insertAutomationShape(const std::string& trackId, int shapeType) {
    auto* t = project_.findTrackById(trackId);
    if (!t && automationLane_ != AutomationLane::MasterTempo) return;
    double start = 0.0, len = 8.0;
    getActiveTimeRange(start, len);
    if (onBeforeProjectEdit) onBeforeProjectEdit("Insert Automation Shape");

    float lo = -24.0f, hi = 0.0f, def = -6.0f;
    std::string lbl;
    auto* ptsPtr = getActiveAutomationPoints(t, lo, hi, def, lbl);
    if (!ptsPtr) return;
    auto& pts = *ptsPtr;

    pts.erase(std::remove_if(pts.begin(), pts.end(), [&](const AutomationPoint& p) {
        return p.beat >= start - 1e-4 && p.beat <= start + len + 1e-4;
    }), pts.end());

    const float mid = 0.5f * (lo + hi);
    if (shapeType == 1) {
        pts.push_back({ start, lo });
        pts.push_back({ start + len, hi });
    } else if (shapeType == 2) {
        pts.push_back({ start, hi });
        pts.push_back({ start + len, lo });
    } else if (shapeType == 3) {
        for (int k = 0; k <= 16; ++k) {
            const float norm = static_cast<float>(k) / 16.0f;
            const float s = std::sin(norm * juce::MathConstants<float>::twoPi);
            pts.push_back({ start + norm * len, mid + s * ((hi - lo) * 0.45f) });
        }
    } else if (shapeType == 4) {
        pts.push_back({ start, lo });
        pts.push_back({ start + len * 0.5, hi });
        pts.push_back({ start + len, lo });
    }

    std::sort(pts.begin(), pts.end(), [](const auto& a, const auto& b) { return a.beat < b.beat; });
    if (onAfterProjectEdit) onAfterProjectEdit("Insert Automation Shape");
    repaint();
    if (onProjectMutated) onProjectMutated();
}

void ArrangementView::moveClipToTrackAndBeat(const std::string& clipId, double totalDeltaBeats, int parentY, bool commit) {
    std::vector<std::string> toMove = selectedClipIds_;
    if (std::find(toMove.begin(), toMove.end(), clipId) == toMove.end()) {
        toMove = { clipId };
    }

    if (!dragUndoCaptured_) {
        if (onBeforeProjectEdit) onBeforeProjectEdit("Move Clip");
        dragUndoCaptured_ = true;
        clipDragOrigins_.clear();
        for (const auto& cid : toMove) {
            ClipDragOrigin orig;
            orig.clipId = cid;
            if (const auto* ac = project_.findAudioClipById(cid)) {
                orig.startBeat = ac->startBeat;
                orig.lengthBeats = ac->lengthBeats;
                clipDragOrigins_.push_back(std::move(orig));
            } else if (const auto* mc = project_.findMidiClipById(cid)) {
                orig.startBeat = mc->startBeat;
                orig.lengthBeats = mc->lengthBeats;
                clipDragOrigins_.push_back(std::move(orig));
            }
        }
    }

    const bool bypassSnap = juce::ModifierKeys::getCurrentModifiers().isAltDown();
    double snappedDelta = totalDeltaBeats;
    for (const auto& orig : clipDragOrigins_) {
        if (orig.clipId == clipId) {
            const double rawStart = std::max(0.0, orig.startBeat + totalDeltaBeats);
            const double snappedStart = bypassSnap ? rawStart : snapBeatValue(rawStart);
            snappedDelta = snappedStart - orig.startBeat;
            break;
        }
    }

    for (const auto& orig : clipDragOrigins_) {
        if (auto* ac = project_.findAudioClipById(orig.clipId)) {
            ac->startBeat = std::max(0.0, orig.startBeat + snappedDelta);
        } else if (auto* mc = project_.findMidiClipById(orig.clipId)) {
            mc->startBeat = std::max(0.0, orig.startBeat + snappedDelta);
        }
    }

    // Transfer primary dragged clip across compatible tracks if dragged vertically
    TrackModel* srcTrack = nullptr;
    if (auto* ac = project_.findAudioClipById(clipId, &srcTrack)) {
        const int targetRow = yToVisibleRow(parentY);
        if (targetRow >= 0 && targetRow < static_cast<int>(visibleTrackOrder_.size())) {
            const auto& destId = visibleTrackOrder_[static_cast<size_t>(targetRow)];
            if (srcTrack && destId != srcTrack->id) {
                if (auto* destTrack = project_.findTrackById(destId); destTrack && destTrack->type == TrackType::Audio) {
                    AudioClip moved = *ac;
                    srcTrack->audioClips.erase(
                        std::remove_if(srcTrack->audioClips.begin(), srcTrack->audioClips.end(),
                                       [&](const AudioClip& c) { return c.id == clipId; }),
                        srcTrack->audioClips.end());
                    destTrack->audioClips.push_back(std::move(moved));
                    selectedTrackId_ = destTrack->id;
                    selectedTrackIds_ = { destTrack->id };
                }
            }
        }
    } else if (auto* mc = project_.findMidiClipById(clipId, &srcTrack)) {
        const int targetRow = yToVisibleRow(parentY);
        if (targetRow >= 0 && targetRow < static_cast<int>(visibleTrackOrder_.size())) {
            const auto& destId = visibleTrackOrder_[static_cast<size_t>(targetRow)];
            if (srcTrack && destId != srcTrack->id) {
                if (auto* destTrack = project_.findTrackById(destId); destTrack && destTrack->type == TrackType::Midi) {
                    MidiClip moved = *mc;
                    srcTrack->midiClips.erase(
                        std::remove_if(srcTrack->midiClips.begin(), srcTrack->midiClips.end(),
                                       [&](const MidiClip& c) { return c.id == clipId; }),
                        srcTrack->midiClips.end());
                    destTrack->midiClips.push_back(std::move(moved));
                    selectedTrackId_ = destTrack->id;
                    selectedTrackIds_ = { destTrack->id };
                }
            }
        }
    }

    resized();
    repaint();

    if (commit) {
        TrackModel* owner = nullptr;
        if (project_.findAudioClipById(clipId, &owner) && owner) project_.resolveTrackClipOverlaps(*owner, clipId);
        else if (project_.findMidiClipById(clipId, &owner) && owner) project_.resolveTrackClipOverlaps(*owner, clipId);
        dragUndoCaptured_ = false;
        clipDragOrigins_.clear();
        if (onAfterProjectEdit) onAfterProjectEdit("Move Clip");
        scheduleRebuild();
        if (onProjectMutated) onProjectMutated();
    }
}

void ArrangementView::resizeOrStretchClip(const std::string& clipId, double totalDeltaBeats, bool stretchMode, bool commit) {
    if (!dragUndoCaptured_) {
        if (onBeforeProjectEdit) onBeforeProjectEdit(stretchMode ? "Stretch Clip" : "Resize Clip");
        dragUndoCaptured_ = true;
        clipDragOrigins_.clear();
        ClipDragOrigin orig;
        orig.clipId = clipId;
        if (auto* ac = project_.findAudioClipById(clipId)) {
            orig.startBeat = ac->startBeat;
            orig.lengthBeats = ac->lengthBeats;
            orig.offsetBeats = ac->offsetBeats;
            orig.loopLengthBeats = ac->loopLengthBeats;
            orig.sourceBpm = ac->sourceBpm;
            orig.warpMarkers = ac->warpMarkers;
            clipDragOrigins_.push_back(std::move(orig));
        } else if (auto* mc = project_.findMidiClipById(clipId)) {
            if (mc->loopLengthBeats <= 0.05) mc->loopLengthBeats = mc->lengthBeats;
            orig.startBeat = mc->startBeat;
            orig.lengthBeats = mc->lengthBeats;
            orig.offsetBeats = mc->offsetBeats;
            orig.loopLengthBeats = mc->loopLengthBeats;
            orig.notes = mc->notes;
            clipDragOrigins_.push_back(std::move(orig));
        }
    }

    if (!clipDragOrigins_.empty()) {
        const auto& orig = clipDragOrigins_.front();
        const double minLen = snapEnabled_ ? std::min(snapBeats_, 0.25) : 0.0625;
        const double rawEnd = orig.startBeat + orig.lengthBeats + totalDeltaBeats;
        const double snappedEnd = snapBeatValue(rawEnd);
        const double newLen = std::max(minLen, snappedEnd - orig.startBeat);

        if (auto* ac = project_.findAudioClipById(clipId)) {
            if (stretchMode && orig.lengthBeats > 0.05) {
                const double ratio = newLen / orig.lengthBeats;
                ac->sourceBpm = std::clamp(orig.sourceBpm * ratio, 20.0, 999.0);
                ac->warpMarkers = orig.warpMarkers;
                for (auto& m : ac->warpMarkers) m.beatPosition *= ratio;
            } else {
                ac->sourceBpm = orig.sourceBpm;
                ac->warpMarkers = orig.warpMarkers;
            }
            ac->lengthBeats = newLen;
        } else if (auto* mc = project_.findMidiClipById(clipId)) {
            if (stretchMode && orig.lengthBeats > 0.05) {
                const double ratio = newLen / orig.lengthBeats;
                mc->notes = orig.notes;
                for (auto& n : mc->notes) {
                    n.startBeat *= ratio;
                    n.lengthBeats = std::max(0.0625, n.lengthBeats * ratio);
                }
            } else {
                mc->notes = orig.notes;
            }
            mc->lengthBeats = newLen;
        }
    }

    resized();
    repaint();
    if (commit) {
        TrackModel* owner = nullptr;
        if (project_.findAudioClipById(clipId, &owner) && owner) project_.resolveTrackClipOverlaps(*owner, clipId);
        else if (project_.findMidiClipById(clipId, &owner) && owner) project_.resolveTrackClipOverlaps(*owner, clipId);
        dragUndoCaptured_ = false;
        clipDragOrigins_.clear();
        if (onAfterProjectEdit) onAfterProjectEdit(stretchMode ? "Stretch Clip" : "Resize Clip");
        scheduleRebuild();
        if (onProjectMutated) onProjectMutated();
    }
}

void ArrangementView::trimClipLeftEdge(const std::string& clipId, double totalDeltaBeats, bool commit) {
    if (!dragUndoCaptured_) {
        if (onBeforeProjectEdit) onBeforeProjectEdit("Trim Clip Left");
        dragUndoCaptured_ = true;
        clipDragOrigins_.clear();
        ClipDragOrigin orig;
        orig.clipId = clipId;
        if (auto* ac = project_.findAudioClipById(clipId)) {
            orig.startBeat = ac->startBeat;
            orig.lengthBeats = ac->lengthBeats;
            orig.offsetBeats = ac->offsetBeats;
            orig.loopLengthBeats = ac->loopLengthBeats;
            clipDragOrigins_.push_back(std::move(orig));
        } else if (auto* mc = project_.findMidiClipById(clipId)) {
            if (mc->loopLengthBeats <= 0.05) mc->loopLengthBeats = mc->lengthBeats;
            orig.startBeat = mc->startBeat;
            orig.lengthBeats = mc->lengthBeats;
            orig.offsetBeats = mc->offsetBeats;
            orig.loopLengthBeats = mc->loopLengthBeats;
            clipDragOrigins_.push_back(std::move(orig));
        }
    }

    if (!clipDragOrigins_.empty()) {
        const auto& orig = clipDragOrigins_.front();
        const bool bypassSnap = juce::ModifierKeys::getCurrentModifiers().isAltDown();
        const double minLen = snapEnabled_ ? std::min(snapBeats_, 0.25) : 0.0625;
        const double origEnd = orig.startBeat + orig.lengthBeats;
        const double rawStart = std::clamp(orig.startBeat + totalDeltaBeats, 0.0, origEnd - minLen);
        const double snappedStart = std::clamp(bypassSnap ? rawStart : snapBeatValue(rawStart), 0.0, origEnd - minLen);
        const double d = snappedStart - orig.startBeat;

        if (auto* ac = project_.findAudioClipById(clipId)) {
            ac->startBeat = orig.startBeat + d;
            ac->lengthBeats = orig.lengthBeats - d;
            double newOffset = orig.offsetBeats + d;
            if (newOffset < 0.0 && ac->looped) {
                double sr = 44100.0;
                auto buf = audioEngine_.getAudioCache().getRawBuffer(ac->relativeFilePath, sr);
                double contentLen = ac->loopLengthBeats;
                if (contentLen <= 0.05 && buf && buf->getNumSamples() > 0 && sr > 0.0) {
                    const double effBpm = ac->warped ? std::max(20.0, ac->sourceBpm) : std::max(20.0, project_.bpm);
                    contentLen = (static_cast<double>(buf->getNumSamples()) / sr) * (effBpm / 60.0);
                }
                if (contentLen > 0.05) {
                    newOffset = std::fmod(newOffset, contentLen);
                    if (newOffset < 0.0) newOffset += contentLen;
                } else {
                    newOffset = 0.0;
                }
            }
            ac->offsetBeats = std::max(0.0, newOffset);
        } else if (auto* mc = project_.findMidiClipById(clipId)) {
            mc->startBeat = orig.startBeat + d;
            mc->lengthBeats = orig.lengthBeats - d;
            const double contentLen = (orig.loopLengthBeats > 0.05) ? orig.loopLengthBeats : orig.lengthBeats;
            double newOffset = orig.offsetBeats + d;
            if (contentLen > 0.05) {
                newOffset = std::fmod(newOffset, contentLen);
                if (newOffset < 0.0) newOffset += contentLen;
            } else {
                newOffset = std::max(0.0, newOffset);
            }
            mc->offsetBeats = newOffset;
        }
    }

    resized();
    repaint();
    if (commit) {
        TrackModel* owner = nullptr;
        if (project_.findAudioClipById(clipId, &owner) && owner) project_.resolveTrackClipOverlaps(*owner, clipId);
        else if (project_.findMidiClipById(clipId, &owner) && owner) project_.resolveTrackClipOverlaps(*owner, clipId);
        dragUndoCaptured_ = false;
        clipDragOrigins_.clear();
        if (onAfterProjectEdit) onAfterProjectEdit("Trim Clip Left");
        scheduleRebuild();
        if (onProjectMutated) onProjectMutated();
    }
}

void ArrangementView::slipClipContent(const std::string& clipId, double deltaBeats, bool commit) {
    if (!dragUndoCaptured_ && onBeforeProjectEdit) {
        onBeforeProjectEdit("Slip Clip Content");
        dragUndoCaptured_ = true;
    }
    if (auto* ac = project_.findAudioClipById(clipId)) {
        ac->offsetBeats = std::max(0.0, ac->offsetBeats - deltaBeats);
    }
    repaint();
    if (commit) {
        dragUndoCaptured_ = false;
        if (onAfterProjectEdit) onAfterProjectEdit("Slip Clip Content");
        scheduleRebuild();
        if (onProjectMutated) onProjectMutated();
    }
}

void ArrangementView::stretchClipByFactor(const std::string& clipId, double factor) {
    if (factor <= 0.0) return;
    if (onBeforeProjectEdit) onBeforeProjectEdit("Stretch Clip");

    if (auto* ac = project_.findAudioClipById(clipId)) {
        ac->lengthBeats = std::max(0.25, ac->lengthBeats * factor);
        ac->sourceBpm = std::clamp(ac->sourceBpm * factor, 20.0, 999.0);
        for (auto& m : ac->warpMarkers) m.beatPosition *= factor;
    } else if (auto* mc = project_.findMidiClipById(clipId)) {
        mc->lengthBeats = std::max(0.25, mc->lengthBeats * factor);
        for (auto& n : mc->notes) {
            n.startBeat *= factor;
            n.lengthBeats = std::max(0.0625, n.lengthBeats * factor);
        }
    }

    if (onAfterProjectEdit) onAfterProjectEdit("Stretch Clip");
    scheduleRebuild();
    if (onProjectMutated) onProjectMutated();
}

void ArrangementView::deleteClipById(const std::string& clipId) {
    if (onBeforeProjectEdit) onBeforeProjectEdit("Delete Clip");
    for (auto& t : project_.tracks) {
        t.audioClips.erase(
            std::remove_if(t.audioClips.begin(), t.audioClips.end(), [&](const AudioClip& c) { return c.id == clipId; }),
            t.audioClips.end());
        t.midiClips.erase(
            std::remove_if(t.midiClips.begin(), t.midiClips.end(), [&](const MidiClip& c) { return c.id == clipId; }),
            t.midiClips.end());
    }
    selectedClipIds_.erase(std::remove(selectedClipIds_.begin(), selectedClipIds_.end(), clipId), selectedClipIds_.end());
    if (onAfterProjectEdit) onAfterProjectEdit("Delete Clip");
    scheduleRebuild();
    if (onProjectMutated) onProjectMutated();
}

void ArrangementView::deleteSelectedElementsFromKey() {
    if (!selectedClipIds_.empty()) {
        deleteSelectedElements();
        return;
    }
    if (trackDeleteArmed_ && hasKeyboardFocus(true)) {
        deleteSelectedElements();
    }
}

void ArrangementView::deleteSelectedElements() {
    if (!selectedClipIds_.empty()) {
        if (onBeforeProjectEdit) onBeforeProjectEdit("Delete Clips");
        for (auto& t : project_.tracks) {
            t.audioClips.erase(
                std::remove_if(t.audioClips.begin(), t.audioClips.end(),
                               [&](const AudioClip& c) {
                                   return std::find(selectedClipIds_.begin(), selectedClipIds_.end(), c.id) != selectedClipIds_.end();
                               }),
                t.audioClips.end());
            t.midiClips.erase(
                std::remove_if(t.midiClips.begin(), t.midiClips.end(),
                               [&](const MidiClip& c) {
                                   return std::find(selectedClipIds_.begin(), selectedClipIds_.end(), c.id) != selectedClipIds_.end();
                               }),
                t.midiClips.end());
        }
        selectedClipIds_.clear();
        if (onAfterProjectEdit) onAfterProjectEdit("Delete Clips");
        scheduleRebuild();
        if (onProjectMutated) onProjectMutated();
        return;
    }

    if (!selectedTrackIds_.empty()) {
        std::vector<std::string> toDelete;
        for (const auto& tid : selectedTrackIds_) {
            if (const auto* t = project_.findTrackById(tid); t && t->type != TrackType::Master) {
                toDelete.push_back(tid);
            }
        }
        if (toDelete.empty()) return;
        if (onBeforeProjectEdit) onBeforeProjectEdit("Delete Track");
        for (const auto& tid : toDelete) {
            const auto removedSlots = project_.deleteTrackAndChildren(tid);
            for (const auto& sid : removedSlots) {
                audioEngine_.getPluginHost().removeSlotInstance(sid);
            }
        }
        selectedTrackIds_.clear();
        selectedTrackId_.clear();
        trackDeleteArmed_ = false;
        if (!project_.tracks.empty()) {
            selectedTrackId_ = project_.tracks.front().id;
            selectedTrackIds_.push_back(selectedTrackId_);
        }
        if (onAfterProjectEdit) onAfterProjectEdit("Delete Track");
        scheduleRebuild();
        if (onTrackSelectionChanged) onTrackSelectionChanged(selectedTrackId_);
        if (onProjectMutated) onProjectMutated();
    }
}

void ArrangementView::nudgeSelectedClips(double deltaBeats, int deltaTrackSteps) {
    if (selectedClipIds_.empty()) return;
    if (onBeforeProjectEdit) onBeforeProjectEdit("Nudge Clips");

    for (const auto& cid : selectedClipIds_) {
        TrackModel* srcTrack = nullptr;
        if (auto* ac = project_.findAudioClipById(cid, &srcTrack)) {
            ac->startBeat = std::max(0.0, ac->startBeat + deltaBeats);
            if (deltaTrackSteps != 0 && srcTrack) {
                std::vector<TrackModel*> compat;
                int curIdx = -1;
                for (auto& t : project_.tracks) {
                    if (t.type == TrackType::Audio) {
                        if (t.id == srcTrack->id) curIdx = static_cast<int>(compat.size());
                        compat.push_back(&t);
                    }
                }
                const int nextIdx = curIdx + deltaTrackSteps;
                if (curIdx >= 0 && nextIdx >= 0 && nextIdx < static_cast<int>(compat.size()) && nextIdx != curIdx) {
                    AudioClip moved = *ac;
                    srcTrack->audioClips.erase(
                        std::remove_if(srcTrack->audioClips.begin(), srcTrack->audioClips.end(),
                                       [&](const AudioClip& c) { return c.id == cid; }),
                        srcTrack->audioClips.end());
                    compat[static_cast<size_t>(nextIdx)]->audioClips.push_back(std::move(moved));
                    selectedTrackId_ = compat[static_cast<size_t>(nextIdx)]->id;
                    selectedTrackIds_ = { selectedTrackId_ };
                }
            }
        } else if (auto* mc = project_.findMidiClipById(cid, &srcTrack)) {
            mc->startBeat = std::max(0.0, mc->startBeat + deltaBeats);
            if (deltaTrackSteps != 0 && srcTrack) {
                std::vector<TrackModel*> compat;
                int curIdx = -1;
                for (auto& t : project_.tracks) {
                    if (t.type == TrackType::Midi) {
                        if (t.id == srcTrack->id) curIdx = static_cast<int>(compat.size());
                        compat.push_back(&t);
                    }
                }
                const int nextIdx = curIdx + deltaTrackSteps;
                if (curIdx >= 0 && nextIdx >= 0 && nextIdx < static_cast<int>(compat.size()) && nextIdx != curIdx) {
                    MidiClip moved = *mc;
                    srcTrack->midiClips.erase(
                        std::remove_if(srcTrack->midiClips.begin(), srcTrack->midiClips.end(),
                                       [&](const MidiClip& c) { return c.id == cid; }),
                        srcTrack->midiClips.end());
                    compat[static_cast<size_t>(nextIdx)]->midiClips.push_back(std::move(moved));
                    selectedTrackId_ = compat[static_cast<size_t>(nextIdx)]->id;
                    selectedTrackIds_ = { selectedTrackId_ };
                }
            }
        }
    }

    if (onAfterProjectEdit) onAfterProjectEdit("Nudge Clips");
    scheduleRebuild();
    if (onProjectMutated) onProjectMutated();
}

void ArrangementView::duplicateSelectedClips() {
    if (selectedClipIds_.empty()) return;
    if (onBeforeProjectEdit) onBeforeProjectEdit("Duplicate Clips");
    std::vector<std::string> newIds;
    for (auto& t : project_.tracks) {
        std::vector<AudioClip> newAudio;
        for (const auto& ac : t.audioClips) {
            if (std::find(selectedClipIds_.begin(), selectedClipIds_.end(), ac.id) != selectedClipIds_.end()) {
                AudioClip copy = ac;
                copy.id = ProjectModel::generateId("aclip");
                copy.startBeat += copy.lengthBeats;
                newIds.push_back(copy.id);
                newAudio.push_back(std::move(copy));
            }
        }
        for (auto& c : newAudio) t.audioClips.push_back(std::move(c));

        std::vector<MidiClip> newMidi;
        for (const auto& mc : t.midiClips) {
            if (std::find(selectedClipIds_.begin(), selectedClipIds_.end(), mc.id) != selectedClipIds_.end()) {
                MidiClip copy = mc;
                copy.id = ProjectModel::generateId("mclip");
                copy.startBeat += copy.lengthBeats;
                newIds.push_back(copy.id);
                newMidi.push_back(std::move(copy));
            }
        }
        for (auto& c : newMidi) t.midiClips.push_back(std::move(c));
    }
    if (!newIds.empty()) selectedClipIds_ = std::move(newIds);
    if (onAfterProjectEdit) onAfterProjectEdit("Duplicate Clips");
    scheduleRebuild();
    if (onProjectMutated) onProjectMutated();
}

void ArrangementView::splitSelectedClipsAtBeat(double beat) {
    if (selectedClipIds_.empty()) return;
    if (onBeforeProjectEdit) onBeforeProjectEdit("Split Clips");
    for (auto& t : project_.tracks) {
        std::vector<AudioClip> addedAudio;
        for (auto& ac : t.audioClips) {
            if (std::find(selectedClipIds_.begin(), selectedClipIds_.end(), ac.id) == selectedClipIds_.end()) continue;
            if (beat > ac.startBeat + 0.1 && beat < ac.startBeat + ac.lengthBeats - 0.1) {
                AudioClip right = ac;
                right.id = ProjectModel::generateId("aclip");
                const double cutOffset = beat - ac.startBeat;
                right.startBeat = beat;
                right.lengthBeats = ac.lengthBeats - cutOffset;
                right.offsetBeats += cutOffset;
                ac.lengthBeats = cutOffset;
                addedAudio.push_back(std::move(right));
            }
        }
        for (auto& c : addedAudio) t.audioClips.push_back(std::move(c));

        std::vector<MidiClip> addedMidi;
        for (auto& mc : t.midiClips) {
            if (std::find(selectedClipIds_.begin(), selectedClipIds_.end(), mc.id) == selectedClipIds_.end()) continue;
            if (beat > mc.startBeat + 0.1 && beat < mc.startBeat + mc.lengthBeats - 0.1) {
                MidiClip right = mc;
                right.id = ProjectModel::generateId("mclip");
                const double cutOffset = beat - mc.startBeat;
                right.startBeat = beat;
                right.lengthBeats = mc.lengthBeats - cutOffset;
                right.notes.clear();
                std::vector<MidiNote> leftNotes;
                for (const auto& n : mc.notes) {
                    if (n.startBeat < cutOffset) leftNotes.push_back(n);
                    else {
                        MidiNote rn = n;
                        rn.id = ProjectModel::generateId("n");
                        rn.startBeat -= cutOffset;
                        right.notes.push_back(std::move(rn));
                    }
                }
                mc.notes = std::move(leftNotes);
                mc.lengthBeats = cutOffset;
                addedMidi.push_back(std::move(right));
            }
        }
        for (auto& c : addedMidi) t.midiClips.push_back(std::move(c));
    }
    if (onAfterProjectEdit) onAfterProjectEdit("Split Clips");
    scheduleRebuild();
    if (onProjectMutated) onProjectMutated();
}

void ArrangementView::timerCallback() {
    for (auto& hdr : headers_) {
        if (hdr) {
            hdr->setMeterReading(audioEngine_.getTrackMeterReading(hdr->getTrackId()));
        }
    }

    const RecorderEngine* rec = recorder_ ? recorder_ : &audioEngine_.getRecorder();
    const bool isRec = audioEngine_.getTransport().isRecording() || (rec && rec->isAudioRecording());
    if (audioEngine_.getTransport().isPlaying() || isRec) {
        if (followPlayhead_) {
            const double playBeats = audioEngine_.getTransport().getPlayheadBeats();
            const int availW = std::max(1, getWidth() - kHeaderWidth - kScrollBarSize);
            const double visBeats = static_cast<double>(availW) / pixelsPerBeat_;
            if (playBeats > scrollXBeats_ + visBeats * 0.85 || playBeats < scrollXBeats_) {
                scrollXBeats_ = std::max(0.0, playBeats - visBeats * 0.15);
                updateScrollBars();
                resized();
            }
        }
        repaint();
    }
}

void ArrangementView::paint(juce::Graphics& g) {
    g.fillAll(Palette::canvasBg);

    const int timelineW = std::max(1, getWidth() - kHeaderWidth - kScrollBarSize);
    const int topOffset = kMinimapHeight + kRulerHeight;

    // 1. Overview Minimap Bar
    g.setColour(Palette::recessedBg);
    g.fillRect(kHeaderWidth, 0, timelineW, kMinimapHeight);
    g.setColour(Palette::border);
    g.drawLine(0.0f, static_cast<float>(kMinimapHeight), static_cast<float>(getWidth()), static_cast<float>(kMinimapHeight));

    const double totalSongBeats = std::max(64.0, computeContentExtentBeats());
    const double mmPxPerBeat = static_cast<double>(timelineW) / totalSongBeats;
    for (size_t row = 0; row < visibleTrackOrder_.size(); ++row) {
        const auto* t = project_.findTrackById(visibleTrackOrder_[row]);
        if (!t) continue;
        auto col = juce::Colour::fromString("ff" + juce::String(t->colorHex).trimCharactersAtStart("#"));
        g.setColour(col.withAlpha(0.8f));
        const int ry = 2 + static_cast<int>((static_cast<double>(row) / std::max<size_t>(1, visibleTrackOrder_.size())) * (kMinimapHeight - 4));
        for (const auto& ac : t->audioClips) {
            g.fillRect(kHeaderWidth + static_cast<int>(ac.startBeat * mmPxPerBeat), ry,
                       std::max(2, static_cast<int>(ac.lengthBeats * mmPxPerBeat)), 2);
        }
        for (const auto& mc : t->midiClips) {
            g.fillRect(kHeaderWidth + static_cast<int>(mc.startBeat * mmPxPerBeat), ry,
                       std::max(2, static_cast<int>(mc.lengthBeats * mmPxPerBeat)), 2);
        }
    }
    const double visBeats = static_cast<double>(timelineW) / pixelsPerBeat_;
    const int vpX = kHeaderWidth + static_cast<int>(scrollXBeats_ * mmPxPerBeat);
    const int vpW = std::clamp(static_cast<int>(visBeats * mmPxPerBeat), 12, timelineW);
    g.setColour(Palette::textPrimary.withAlpha(0.65f));
    g.drawRect(vpX, 1, vpW, kMinimapHeight - 2, 1);

    // 2. Ruler background
    g.setColour(Palette::panelBg);
    g.fillRect(0, kMinimapHeight, getWidth(), kRulerHeight);
    g.setColour(Palette::border);
    g.drawLine(0.0f, static_cast<float>(topOffset), static_cast<float>(getWidth()), static_cast<float>(topOffset));

    // Loop brace (dedicated top 11px strip inside ruler)
    {
        const int lx = beatToX(project_.loopStartBeat);
        const int lw = std::max(8, static_cast<int>(std::round(project_.loopLengthBeats * pixelsPerBeat_)));
        const auto loopCol = project_.loopEnabled ? Palette::accentTeal : Palette::textMuted;
        g.setColour(loopCol.withAlpha(project_.loopEnabled ? 0.36f : 0.14f));
        g.fillRect(lx, kMinimapHeight + 1, lw, 10);
        g.setColour(loopCol);
        g.drawRect(lx, kMinimapHeight + 1, lw, 10, 1);
        g.fillRect(lx, kMinimapHeight + 1, 4, 10);
        g.fillRect(lx + lw - 4, kMinimapHeight + 1, 4, 10);
    }

    // Zoom & snap adaptive vertical grid lines + Bar.Beat.Subdivision ruler labels
    const int timeSigNum = std::max(1, project_.timeSigNumerator);
    double gridStep = std::max(0.0625, snapBeats_);
    while (pixelsPerBeat_ * gridStep < 10.0 && gridStep < static_cast<double>(timeSigNum)) {
        gridStep *= 2.0;
    }
    const double startGridBeat = std::max(0.0, std::floor(scrollXBeats_ / gridStep) * gridStep);
    const int rightEdge = getWidth() - kScrollBarSize;
    const double gridEndBeat = startGridBeat + static_cast<double>(timelineW) / pixelsPerBeat_ + gridStep * 2.0;

    for (double b = startGridBeat; b <= gridEndBeat; b += gridStep) {
        const int x = beatToX(b);
        if (x > rightEdge) break;
        if (x < kHeaderWidth) continue;

        const double barPos = b / static_cast<double>(timeSigNum);
        const bool isBar = std::abs(barPos - std::round(barPos)) < 1e-4;
        const bool isBeat = std::abs(b - std::round(b)) < 1e-4;

        if (isBar) {
            const int barIdx = static_cast<int>(std::llround(barPos)) + 1;
            g.setColour(Palette::border.withAlpha(0.68f));
            g.drawVerticalLine(x, static_cast<float>(kMinimapHeight + 11), static_cast<float>(getHeight() - kScrollBarSize));
            g.setColour(Palette::textPrimary);
            g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
            g.drawText(juce::String(barIdx), x + 3, kMinimapHeight + 12, 34, 16, juce::Justification::centredLeft);
        } else if (isBeat) {
            const int totalBeatsInt = static_cast<int>(std::llround(b));
            const int barIdx = (totalBeatsInt / timeSigNum) + 1;
            const int beatInBar = (totalBeatsInt % timeSigNum) + 1;
            g.setColour(Palette::border.withAlpha(0.36f));
            g.drawVerticalLine(x, static_cast<float>(topOffset), static_cast<float>(getHeight() - kScrollBarSize));
            if (pixelsPerBeat_ >= 26.0) {
                g.setColour(Palette::textMuted);
                g.setFont(juce::FontOptions(9.5f));
                g.drawText(juce::String(barIdx) + "." + juce::String(beatInBar),
                           x + 2, kMinimapHeight + 13, 30, 14, juce::Justification::centredLeft);
            }
        } else {
            g.setColour(Palette::border.withAlpha(0.16f));
            g.drawVerticalLine(x, static_cast<float>(topOffset), static_cast<float>(getHeight() - kScrollBarSize));
            if (pixelsPerBeat_ * gridStep >= 34.0) {
                const int barIdx = static_cast<int>(std::floor(b / static_cast<double>(timeSigNum))) + 1;
                const double beatInBarF = std::fmod(b, static_cast<double>(timeSigNum));
                const int beatInBar = static_cast<int>(std::floor(beatInBarF + 1e-6)) + 1;
                const int subIdx = static_cast<int>(std::floor((beatInBarF - std::floor(beatInBarF + 1e-6)) / gridStep + 1e-4)) + 1;
                g.setColour(Palette::textMuted.withAlpha(0.72f));
                g.setFont(juce::FontOptions(8.5f));
                g.drawText(juce::String(barIdx) + "." + juce::String(beatInBar) + "." + juce::String(subIdx),
                           x + 2, kMinimapHeight + 14, 34, 12, juce::Justification::centredLeft);
            }
        }
    }

    for (size_t i = 0; i < visibleTrackOrder_.size(); ++i) {
        const int rowTop = getTrackTopY(i);
        const int rowH = getTrackHeightPx(i);
        const int y = rowTop + rowH;
        if (y >= topOffset && rowTop <= getHeight() - kScrollBarSize) {
            if (const auto* grp = project_.findTrackById(visibleTrackOrder_[i]); grp && grp->type == TrackType::Group && grp->folded) {
                std::vector<const TrackModel*> descendants;
                std::function<void(const std::string&)> collectChildren = [&](const std::string& pid) {
                    for (const auto& candidate : project_.tracks) {
                        if (candidate.parentGroupId == pid) {
                            descendants.push_back(&candidate);
                            if (candidate.type == TrackType::Group) collectChildren(candidate.id);
                        }
                    }
                };
                collectChildren(grp->id);

                if (!descendants.empty()) {
                    const int laneTop = std::max(topOffset, rowTop + 4);
                    const int laneBot = std::min(getHeight() - kScrollBarSize, y - 4);
                    const int laneH = laneBot - laneTop;
                    if (laneH > 4) {
                        auto gCol = juce::Colour::fromString("ff" + juce::String(grp->colorHex).trimCharactersAtStart("#"));
                        if (gCol.isTransparent()) gCol = Palette::accentTeal;
                        g.setColour(gCol.withAlpha(0.10f));
                        g.fillRect(kHeaderWidth, laneTop, rightEdge - kHeaderWidth, laneH);

                        const int nChild = static_cast<int>(descendants.size());
                        const int subH = std::max(3, (laneH - 2) / nChild);
                        for (int ci = 0; ci < nChild; ++ci) {
                            const auto* ch = descendants[static_cast<size_t>(ci)];
                            auto cCol = juce::Colour::fromString("ff" + juce::String(ch->colorHex).trimCharactersAtStart("#"));
                            if (cCol.isTransparent()) cCol = gCol;
                            const int sy = laneTop + 1 + ci * subH;
                            const int sh = std::max(2, std::min(subH - 1, laneBot - sy));
                            if (sh <= 0) break;

                            auto drawOverviewBlock = [&](double sb, double lb, bool muted) {
                                const int cx = std::max(kHeaderWidth, beatToX(sb));
                                const int ex = std::min(rightEdge, beatToX(sb + lb));
                                if (ex <= cx) return;
                                g.setColour(cCol.withAlpha(muted ? 0.25f : 0.65f));
                                g.fillRoundedRectangle(static_cast<float>(cx), static_cast<float>(sy),
                                                       static_cast<float>(std::max(2, ex - cx)), static_cast<float>(sh), 1.5f);
                                g.setColour(cCol.brighter(0.25f).withAlpha(muted ? 0.35f : 0.80f));
                                g.drawRoundedRectangle(static_cast<float>(cx), static_cast<float>(sy),
                                                       static_cast<float>(std::max(2, ex - cx)), static_cast<float>(sh), 1.5f, 0.75f);
                            };
                            for (const auto& ac : ch->audioClips) drawOverviewBlock(ac.startBeat, ac.lengthBeats, ac.muted);
                            for (const auto& mc : ch->midiClips) drawOverviewBlock(mc.startBeat, mc.lengthBeats, mc.muted);
                        }
                    }
                }
            }
        }
        if (y < topOffset || y > getHeight() - kScrollBarSize) continue;
        g.setColour(Palette::border.withAlpha(0.45f));
        g.drawLine(static_cast<float>(kHeaderWidth), static_cast<float>(y), static_cast<float>(getWidth() - kScrollBarSize), static_cast<float>(y));
    }

    // Expanded Take Lanes (Quick-Swipe Comping)
    for (size_t i = 0; i < visibleTrackOrder_.size(); ++i) {
        const auto* t = project_.findTrackById(visibleTrackOrder_[i]);
        if (!t || !t->takeLanesExpanded || t->takeLanes.empty()) continue;

        const int rowTop = getTrackTopY(i);
        const int baseH = getBaseTrackHeightPx(i);
        auto trackCol = juce::Colour::fromString("ff" + juce::String(t->colorHex).trimCharactersAtStart("#"));
        if (trackCol.isTransparent()) trackCol = Palette::accentTeal;

        for (size_t ti = 0; ti < t->takeLanes.size(); ++ti) {
            const auto& take = t->takeLanes[ti];
            const int laneTop = rowTop + baseH + static_cast<int>(ti) * kTakeLaneHeight;
            const int laneBot = laneTop + kTakeLaneHeight;
            if (laneBot <= topOffset || laneTop >= getHeight() - kScrollBarSize) continue;

            const int clipTop = std::max(topOffset, laneTop);
            const int clipBot = std::min(getHeight() - kScrollBarSize, laneBot);
            const int clipH = clipBot - clipTop;
            if (clipH <= 2) continue;

            auto takeCol = take.colorHex.empty()
                               ? trackCol
                               : juce::Colour::fromString("ff" + juce::String(take.colorHex).trimCharactersAtStart("#"));
            if (takeCol.isTransparent()) takeCol = trackCol;

            // Take lane header
            g.setColour(Palette::recessedBg.darker(0.15f));
            g.fillRect(0, clipTop, kHeaderWidth, clipH);
            g.setColour(takeCol.withAlpha(0.85f));
            g.fillRect(0, clipTop, 4, clipH);
            g.setColour(Palette::border.withAlpha(0.4f));
            g.drawLine(0.0f, static_cast<float>(clipBot), static_cast<float>(rightEdge), static_cast<float>(clipBot));

            g.setColour(Palette::textPrimary);
            g.setFont(juce::FontOptions(11.0f));
            g.drawText(take.name, 10, laneTop + 4, kHeaderWidth - 44, kTakeLaneHeight - 8,
                       juce::Justification::centredLeft, true);

            // Solo/Audition badge [S]
            const juce::Rectangle<int> soloRect(kHeaderWidth - 28, laneTop + 12, 22, 20);
            g.setColour(take.auditionSolo ? Palette::accentAmber : Palette::panelBg);
            g.fillRoundedRectangle(soloRect.toFloat(), 3.0f);
            g.setColour(take.auditionSolo ? Palette::canvasBg : Palette::textMuted);
            g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
            g.drawText("S", soloRect, juce::Justification::centred);

            // Take lane timeline background
            g.setColour(Palette::canvasBg.darker(0.12f));
            g.fillRect(kHeaderWidth, clipTop, rightEdge - kHeaderWidth, clipH);

            // Draw take clips dimmed (inactive regions)
            for (const auto& ac : take.audioClips) {
                const int cx1 = std::max(kHeaderWidth, beatToX(ac.startBeat));
                const int cx2 = std::min(rightEdge, beatToX(ac.startBeat + ac.lengthBeats));
                if (cx2 <= cx1) continue;
                g.setColour(takeCol.withAlpha(0.24f));
                g.fillRoundedRectangle(static_cast<float>(cx1), static_cast<float>(laneTop + 4),
                                       static_cast<float>(cx2 - cx1), static_cast<float>(kTakeLaneHeight - 8), 3.0f);
                g.setColour(takeCol.withAlpha(0.45f));
                g.drawRoundedRectangle(static_cast<float>(cx1), static_cast<float>(laneTop + 4),
                                       static_cast<float>(cx2 - cx1), static_cast<float>(kTakeLaneHeight - 8), 3.0f, 1.0f);
                g.setColour(Palette::textMuted.withAlpha(0.75f));
                g.setFont(juce::FontOptions(9.5f));
                g.drawText(ac.name, cx1 + 4, laneTop + 5, std::max(1, cx2 - cx1 - 8), 14,
                           juce::Justification::centredLeft, true);
            }
            for (const auto& mc : take.midiClips) {
                const int cx1 = std::max(kHeaderWidth, beatToX(mc.startBeat));
                const int cx2 = std::min(rightEdge, beatToX(mc.startBeat + mc.lengthBeats));
                if (cx2 <= cx1) continue;
                g.setColour(takeCol.withAlpha(0.24f));
                g.fillRoundedRectangle(static_cast<float>(cx1), static_cast<float>(laneTop + 4),
                                       static_cast<float>(cx2 - cx1), static_cast<float>(kTakeLaneHeight - 8), 3.0f);
                g.setColour(takeCol.withAlpha(0.45f));
                g.drawRoundedRectangle(static_cast<float>(cx1), static_cast<float>(laneTop + 4),
                                       static_cast<float>(cx2 - cx1), static_cast<float>(kTakeLaneHeight - 8), 3.0f, 1.0f);
            }

            // Draw active comped regions bright on source take lane
            for (const auto& cr : t->compRegions) {
                if (cr.takeLaneId != take.id) continue;
                const int rx1 = std::max(kHeaderWidth, beatToX(cr.startBeat));
                const int rx2 = std::min(rightEdge, beatToX(cr.endBeat));
                if (rx2 <= rx1) continue;
                g.setColour(takeCol.withAlpha(0.72f));
                g.fillRoundedRectangle(static_cast<float>(rx1), static_cast<float>(laneTop + 3),
                                       static_cast<float>(rx2 - rx1), static_cast<float>(kTakeLaneHeight - 6), 3.0f);
                g.setColour(takeCol.brighter(0.45f));
                g.drawRoundedRectangle(static_cast<float>(rx1), static_cast<float>(laneTop + 3),
                                       static_cast<float>(rx2 - rx1), static_cast<float>(kTakeLaneHeight - 6), 3.0f, 1.5f);
            }

            // Live swipe highlight while dragging
            if (swipingComp_ && swipeTrackId_ == t->id && swipeTakeLaneId_ == take.id && swipeEndBeat_ > swipeStartBeat_) {
                const int sx1 = std::max(kHeaderWidth, beatToX(swipeStartBeat_));
                const int sx2 = std::min(rightEdge, beatToX(swipeEndBeat_));
                if (sx2 > sx1) {
                    g.setColour(Palette::accentAmber.withAlpha(0.35f));
                    g.fillRect(sx1, laneTop + 2, sx2 - sx1, kTakeLaneHeight - 4);
                    g.setColour(Palette::accentAmber);
                    g.drawRect(sx1, laneTop + 2, sx2 - sx1, kTakeLaneHeight - 4, 1);
                }
            }
        }
    }

    // Live Recording Waveform Preview
    {
        const RecorderEngine* rec = recorder_ ? recorder_ : &audioEngine_.getRecorder();
        if (rec && (audioEngine_.getTransport().isRecording() || rec->isAudioRecording())) {
            const double recStartBeat = getRecordStartBeat_ ? getRecordStartBeat_() : 0.0;
            const double playBeat = audioEngine_.getTransport().getPlayheadBeats();
            if (playBeat > recStartBeat + 0.01) {
                const int rx1 = std::max(kHeaderWidth, beatToX(recStartBeat));
                const int rx2 = std::min(rightEdge, beatToX(playBeat));
                if (rx2 > rx1) {
                    for (size_t i = 0; i < visibleTrackOrder_.size(); ++i) {
                        const auto* t = project_.findTrackById(visibleTrackOrder_[i]);
                        if (!t || !rec->isTrackRecording(t->id)) continue;

                        const int rowTop = getTrackTopY(i);
                        const int baseH = getBaseTrackHeightPx(i);
                        if (rowTop + baseH <= topOffset || rowTop >= getHeight() - kScrollBarSize) continue;

                        const juce::Rectangle<int> recRect(rx1, rowTop + 2, rx2 - rx1, baseH - 4);
                        g.setColour(Palette::accentRed.withAlpha(0.28f));
                        g.fillRoundedRectangle(recRect.toFloat(), 4.0f);
                        g.setColour(Palette::accentRed.withAlpha(0.90f));
                        g.drawRoundedRectangle(recRect.toFloat(), 4.0f, 1.5f);

                        int64_t recordedSamples = 0;
                        if (rec->copyLivePeaks(t->id, livePeaksBuf_, recordedSamples) && !livePeaksBuf_.empty()) {
                            const float midY = static_cast<float>(recRect.getCentreY());
                            const float halfH = static_cast<float>(std::max(4, recRect.getHeight() - 18)) * 0.45f;
                            const int wPx = recRect.getWidth();
                            const size_t nBuckets = livePeaksBuf_.size();
                            g.setColour(Palette::accentRed.brighter(0.35f).withAlpha(0.9f));
                            for (int pxOff = 0; pxOff < wPx; ++pxOff) {
                                const size_t b0 = (static_cast<size_t>(pxOff) * nBuckets) / static_cast<size_t>(std::max(1, wPx));
                                const size_t b1 = std::min(nBuckets, ((static_cast<size_t>(pxOff) + 1) * nBuckets) / static_cast<size_t>(std::max(1, wPx)));
                                float mn = 0.0f, mx = 0.0f;
                                for (size_t b = b0; b < std::max(b0 + 1, b1); ++b) {
                                    mn = std::min(mn, livePeaksBuf_[b].minVal);
                                    mx = std::max(mx, livePeaksBuf_[b].maxVal);
                                }
                                const float yTop = midY - std::clamp(mx, -1.0f, 1.0f) * halfH;
                                const float yBot = midY - std::clamp(mn, -1.0f, 1.0f) * halfH;
                                g.drawVerticalLine(recRect.getX() + pxOff, yTop, std::max(yTop + 1.0f, yBot));
                            }
                        }

                        g.setColour(Palette::textPrimary);
                        g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
                        g.drawText("REC", recRect.getX() + 5, recRect.getY() + 2, 32, 14, juce::Justification::centredLeft);
                    }
                }
            }
        }
    }

    // Locators along top ruler
    for (const auto& loc : project_.locators) {
        const int lx = beatToX(loc.beat);
        if (lx < kHeaderWidth || lx > getWidth() - kScrollBarSize) continue;
        g.setColour(Palette::accentAmber);
        g.drawVerticalLine(lx, static_cast<float>(kMinimapHeight), static_cast<float>(getHeight() - kScrollBarSize));
        juce::Path flag;
        flag.addTriangle(static_cast<float>(lx), static_cast<float>(kMinimapHeight + 2),
                         static_cast<float>(lx + 8), static_cast<float>(kMinimapHeight + 7),
                         static_cast<float>(lx), static_cast<float>(kMinimapHeight + 12));
        g.fillPath(flag);
        g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
        g.drawText(loc.name, lx + 10, kMinimapHeight + 1, 70, 14, juce::Justification::centredLeft, true);
    }

    // Time signature change badges on ruler
    for (const auto& ts : project_.timeSignatureChanges) {
        const int tx = beatToX(ts.beat);
        if (tx < kHeaderWidth || tx > getWidth() - kScrollBarSize) continue;
        g.setColour(Palette::accentTeal);
        g.fillRoundedRectangle(static_cast<float>(tx), static_cast<float>(kMinimapHeight + 2), 28.0f, 14.0f, 2.0f);
        g.setColour(Palette::canvasBg);
        g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
        g.drawText(juce::String(ts.numerator) + "/" + juce::String(ts.denominator),
                   tx, kMinimapHeight + 2, 28, 14, juce::Justification::centred);
    }

    // Time Selection highlight band
    if (hasTimeSelection_ && timeSelEndBeat_ > timeSelStartBeat_ + 0.05) {
        const int sx = std::max(kHeaderWidth, beatToX(timeSelStartBeat_));
        const int ex = std::min(getWidth() - kScrollBarSize, beatToX(timeSelEndBeat_));
        if (ex > sx) {
            g.setColour(Palette::accentTeal.withAlpha(0.14f));
            g.fillRect(sx, topOffset, ex - sx, std::max(1, getHeight() - topOffset - kScrollBarSize));
            g.setColour(Palette::accentTeal.withAlpha(0.55f));
            g.drawVerticalLine(sx, static_cast<float>(topOffset), static_cast<float>(getHeight() - kScrollBarSize));
            g.drawVerticalLine(ex, static_cast<float>(topOffset), static_cast<float>(getHeight() - kScrollBarSize));
        }
    }

    const double beats = audioEngine_.getTransport().getPlayheadBeats();
    const int px = beatToX(beats);
    if (px >= kHeaderWidth && px <= getWidth() - kScrollBarSize) {
        g.setColour(Palette::textPrimary);
        g.drawVerticalLine(px, static_cast<float>(kMinimapHeight), static_cast<float>(getHeight() - kScrollBarSize));
    }

    if (draggingMarquee_ && !marqueeRect_.isEmpty()) {
        g.setColour(Palette::accentAmber.withAlpha(0.18f));
        g.fillRect(marqueeRect_);
        g.setColour(Palette::accentAmber);
        g.drawRect(marqueeRect_, 1);
    }

    // Multi-lane Automation Mode overlay (Volume / Pan / Sends / Utility / Plugins / Tempo)
    if (automationMode_) {
        std::string badgeLabel = "VOLUME";
        for (size_t row = 0; row < visibleTrackOrder_.size(); ++row) {
            auto* t = project_.findTrackById(visibleTrackOrder_[row]);
            if (!t) continue;
            const int rowH = getTrackHeightPx(row);
            const int rowTop = getTrackTopY(row);
            if (rowTop + rowH < topOffset || rowTop > getHeight() - kScrollBarSize) continue;

            float minV = -60.0f, maxV = 6.0f, defV = 0.0f;
            std::string lbl;
            auto* ptsPtr = getActiveAutomationPoints(t, minV, maxV, defV, lbl);
            if (!ptsPtr) continue;
            if (t->id == selectedTrackId_ || automationLane_ == AutomationLane::MasterTempo) {
                badgeLabel = lbl;
            }
            const auto& pts = *ptsPtr;
            const float span = std::max(1e-5f, maxV - minV);

            auto valToY = [&](float val) {
                const float norm = std::clamp((val - minV) / span, 0.0f, 1.0f);
                return static_cast<float>(rowTop + rowH - 4) - norm * static_cast<float>(rowH - 8);
            };

            const juce::Colour laneCol = (automationLane_ == AutomationLane::Volume) ? Palette::accentRed
                                       : (automationLane_ == AutomationLane::MasterTempo) ? Palette::accentAmber
                                       : Palette::accentTeal;
            g.setColour(laneCol.withAlpha(0.88f));
            if (pts.empty()) {
                const float y = valToY(defV);
                g.drawHorizontalLine(static_cast<int>(y), static_cast<float>(kHeaderWidth), static_cast<float>(getWidth() - kScrollBarSize));
            } else {
                juce::Path path;
                for (size_t i = 0; i < pts.size(); ++i) {
                    const float ax = static_cast<float>(beatToX(pts[i].beat));
                    const float ay = valToY(pts[i].value);
                    if (i == 0) {
                        path.startNewSubPath(static_cast<float>(kHeaderWidth), ay);
                        path.lineTo(ax, ay);
                    } else {
                        const auto& prev = pts[i - 1];
                        const float px = static_cast<float>(beatToX(prev.beat));
                        if (prev.curveShape == CurveShape::Step) {
                            path.lineTo(ax, valToY(prev.value));
                            path.lineTo(ax, ay);
                        } else if (prev.curveShape == CurveShape::SCurve || std::abs(prev.curveTension) > 1.0e-4f) {
                            constexpr int kSteps = 16;
                            for (int s = 1; s <= kSteps; ++s) {
                                const float ft = static_cast<float>(s) / static_cast<float>(kSteps);
                                const float sx = px + ft * (ax - px);
                                const float sv = evaluateAutomationCurve(ft, prev.value, pts[i].value, prev.curveTension, prev.curveShape);
                                path.lineTo(sx, valToY(sv));
                            }
                        } else {
                            path.lineTo(ax, ay);
                        }

                        // Midpoint curve handle (visible when segment is curved or hovered/dragged)
                        const bool segActive = (hoveredCurveTrackId_ == t->id && hoveredCurveSegmentIdx_ == static_cast<int>(i - 1)) ||
                                               (draggingAutoTrackId_ == t->id && draggingCurveSegmentIdx_ == static_cast<int>(i - 1));
                        if (segActive || std::abs(prev.curveTension) > 1.0e-3f || prev.curveShape != CurveShape::Standard) {
                            const float mx = 0.5f * (px + ax);
                            const float mv = evaluateAutomationCurve(0.5f, prev.value, pts[i].value, prev.curveTension, prev.curveShape);
                            const float my = valToY(mv);
                            g.setColour(segActive ? Palette::accentAmber : laneCol);
                            g.drawEllipse(mx - 4.0f, my - 4.0f, 8.0f, 8.0f, 1.5f);
                        }
                    }
                    g.setColour(laneCol.withAlpha(0.88f));
                    g.fillEllipse(ax - 3.5f, ay - 3.5f, 7.0f, 7.0f);
                }
                path.lineTo(static_cast<float>(getWidth() - kScrollBarSize), valToY(pts.back().value));
                g.setColour(laneCol.withAlpha(0.88f));
                g.strokePath(path, juce::PathStrokeType(1.6f));
            }
        }

        // Automation lane indicator badge
        g.setColour(Palette::panelBg.withAlpha(0.92f));
        g.fillRoundedRectangle(static_cast<float>(getWidth() - kScrollBarSize - 156), static_cast<float>(topOffset + 4), 150.0f, 20.0f, 4.0f);
        g.setColour(automationLane_ == AutomationLane::Volume ? Palette::accentRed : Palette::accentTeal);
        g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
        g.drawText("AUTO: " + juce::String(badgeLabel),
                   getWidth() - kScrollBarSize - 156, topOffset + 4, 150, 20, juce::Justification::centred, true);
    }
}

void ArrangementView::resized() {
    const int topOffset = kMinimapHeight + kRulerHeight;
    const int contentH = std::max(1, getHeight() - topOffset - kScrollBarSize);
    const int contentW = std::max(1, getWidth() - kHeaderWidth - kScrollBarSize);

    vScrollBar_.setBounds(getWidth() - kScrollBarSize, topOffset, kScrollBarSize, contentH);
    hScrollBar_.setBounds(kHeaderWidth, getHeight() - kScrollBarSize, contentW, kScrollBarSize);
    headerClipLayer_.setBounds(0, topOffset, kHeaderWidth, contentH);
    clipClipLayer_.setBounds(kHeaderWidth, topOffset, contentW, contentH);

    for (size_t i = 0; i < headers_.size(); ++i) {
        const int baseH = getBaseTrackHeightPx(i);
        const int y = getTrackTopY(i);
        const bool vis = (y + baseH > topOffset) && (y < getHeight() - kScrollBarSize);
        headers_[i]->setVisible(vis);
        headers_[i]->setBounds(0, y - topOffset, kHeaderWidth, baseH);
    }

    // Match each ClipComponent by clipId so cross-track drags stay aligned cleanly
    std::unordered_map<std::string, ClipComponent*> clipMap;
    for (auto& cc : clips_) clipMap[cc->getClipId()] = cc.get();

    for (size_t row = 0; row < visibleTrackOrder_.size(); ++row) {
        const auto* t = project_.findTrackById(visibleTrackOrder_[row]);
        if (!t) continue;
        const int baseH = getBaseTrackHeightPx(row);
        const int rowTop = getTrackTopY(row);
        const int y = rowTop + 2;
        const int h = baseH - 4;
        const bool rowVis = (y + h > topOffset) && (y < getHeight() - kScrollBarSize);

        for (auto& btn : takeToggleButtons_) {
            if (btn->getComponentID().toStdString() == t->id) {
                btn->setVisible(rowVis);
                btn->setBounds(kHeaderWidth - 46, (rowTop - topOffset) + baseH - 17, 42, 15);
                break;
            }
        }

        for (const auto& ac : t->audioClips) {
            auto it = clipMap.find(ac.id);
            if (it == clipMap.end()) continue;
            const int x = beatToX(ac.startBeat);
            const int w = std::max(16, static_cast<int>(std::round(ac.lengthBeats * pixelsPerBeat_)));
            it->second->setVisible(rowVis && (x + w > kHeaderWidth) && (x < getWidth() - kScrollBarSize));
            it->second->setBounds(x - kHeaderWidth, y - topOffset, w, h);
        }
        for (const auto& mc : t->midiClips) {
            auto it = clipMap.find(mc.id);
            if (it == clipMap.end()) continue;
            const int x = beatToX(mc.startBeat);
            const int w = std::max(16, static_cast<int>(std::round(mc.lengthBeats * pixelsPerBeat_)));
            it->second->setVisible(rowVis && (x + w > kHeaderWidth) && (x < getWidth() - kScrollBarSize));
            it->second->setBounds(x - kHeaderWidth, y - topOffset, w, h);
        }
    }
    updateScrollBars();
}

void ArrangementView::paintOverChildren(juce::Graphics& g) {
    const int topOffset = kMinimapHeight + kRulerHeight;
    const int rightEdge = getWidth() - kScrollBarSize;
    for (size_t i = 0; i < visibleTrackOrder_.size(); ++i) {
        const auto* t = project_.findTrackById(visibleTrackOrder_[i]);
        if (!t || t->compRegions.size() < 2) continue;
        const int rowTop = getTrackTopY(i);
        const int baseH = getBaseTrackHeightPx(i);
        if (rowTop + baseH <= topOffset || rowTop >= getHeight() - kScrollBarSize) continue;

        for (size_t ci = 1; ci < t->compRegions.size(); ++ci) {
            const double spliceBeat = t->compRegions[ci].startBeat;
            const int sx = beatToX(spliceBeat);
            if (sx <= kHeaderWidth || sx >= rightEdge) continue;

            const float y1 = static_cast<float>(std::max(topOffset, rowTop + 2));
            const float y2 = static_cast<float>(std::min(getHeight() - kScrollBarSize, rowTop + baseH - 2));
            g.setColour(Palette::accentAmber.withAlpha(0.9f));
            g.drawLine(static_cast<float>(sx), y1, static_cast<float>(sx), y2, 1.5f);

            // Equal-power micro-crossfade bowtie marker (5-10 ms)
            const float midY = 0.5f * (y1 + y2);
            g.drawLine(static_cast<float>(sx - 4), midY - 4.0f, static_cast<float>(sx + 4), midY + 4.0f, 1.25f);
            g.drawLine(static_cast<float>(sx - 4), midY + 4.0f, static_cast<float>(sx + 4), midY - 4.0f, 1.25f);
        }
    }

    // Track drag-reorder insertion indicator / group nest highlight
    if (trackDropActive_ && !trackDropTargetId_.empty()) {
        for (size_t i = 0; i < visibleTrackOrder_.size(); ++i) {
            if (visibleTrackOrder_[i] != trackDropTargetId_) continue;
            const int rowTop = getTrackTopY(i);
            const int baseH = getBaseTrackHeightPx(i);
            if (trackDropIntoGroup_) {
                const int y1 = std::max(topOffset, rowTop);
                const int y2 = std::min(getHeight() - kScrollBarSize, rowTop + baseH);
                if (y2 > y1) {
                    g.setColour(Palette::accentTeal.withAlpha(0.18f));
                    g.fillRect(0, y1, kHeaderWidth, y2 - y1);
                    g.setColour(Palette::accentTeal);
                    g.drawRect(1, y1 + 1, kHeaderWidth - 2, y2 - y1 - 2, 2);
                }
            } else {
                const int lineY = std::clamp(trackDropInsertAfter_ ? (rowTop + baseH) : rowTop,
                                             topOffset, getHeight() - kScrollBarSize);
                g.setColour(Palette::accentTeal);
                g.fillRect(0, lineY - 1, rightEdge, 3);
                g.fillEllipse(2.0f, static_cast<float>(lineY) - 4.0f, 8.0f, 8.0f);
            }
            break;
        }
    }
}

bool ArrangementView::hitTestTakeLane(int x,
                                      int y,
                                      std::string& outTrackId,
                                      size_t& outTakeIdx,
                                      bool& outInHeader,
                                      bool& outOnSoloBtn) const {
    const int topOffset = kMinimapHeight + kRulerHeight;
    if (y < topOffset || y >= getHeight() - kScrollBarSize) return false;

    for (size_t row = 0; row < visibleTrackOrder_.size(); ++row) {
        const auto* t = project_.findTrackById(visibleTrackOrder_[row]);
        if (!t || !t->takeLanesExpanded || t->takeLanes.empty()) continue;

        const int rowTop = getTrackTopY(row);
        const int baseH = getBaseTrackHeightPx(row);
        const int lanesTop = rowTop + baseH;
        const int lanesBot = lanesTop + static_cast<int>(t->takeLanes.size()) * kTakeLaneHeight;
        if (y >= lanesTop && y < lanesBot) {
            const size_t ti = static_cast<size_t>((y - lanesTop) / kTakeLaneHeight);
            if (ti < t->takeLanes.size()) {
                outTrackId = t->id;
                outTakeIdx = ti;
                outInHeader = (x < kHeaderWidth);
                const int laneTop = lanesTop + static_cast<int>(ti) * kTakeLaneHeight;
                outOnSoloBtn = outInHeader && (x >= kHeaderWidth - 28 && x <= kHeaderWidth - 6)
                               && (y >= laneTop + 12 && y <= laneTop + 32);
                return true;
            }
        }
    }
    return false;
}

void ArrangementView::flattenCompToNewClip(const std::string& trackId) {
    auto* t = project_.findTrackById(trackId);
    if (!t) return;

    double minStart = std::numeric_limits<double>::max();
    double maxEnd = 0.0;
    if (!t->compRegions.empty()) {
        for (const auto& cr : t->compRegions) {
            minStart = std::min(minStart, cr.startBeat);
            maxEnd = std::max(maxEnd, cr.endBeat);
        }
    } else {
        for (const auto& ac : t->audioClips) {
            minStart = std::min(minStart, ac.startBeat);
            maxEnd = std::max(maxEnd, ac.startBeat + ac.lengthBeats);
        }
    }
    if (maxEnd <= minStart + 1e-4) return;

    const double sampleRate = std::max(44100.0, audioEngine_.getSampleRate());
    const double bpm = std::max(20.0, project_.bpm);
    const double samplesPerBeat = (sampleRate * 60.0) / bpm;
    const int totalSamples = std::max(1, static_cast<int>(std::llround((maxEnd - minStart) * samplesPerBeat)));

    auto outBuf = std::make_shared<juce::AudioBuffer<float>>(2, totalSamples);
    outBuf->clear();

    auto mixClipSlice = [&](const AudioClip& src, double sliceStartBeat, double sliceEndBeat, double crossfadeMs) {
        auto srcBuf = audioEngine_.getAudioCache().getWarpedBufferForClip(src, bpm, sampleRate);
        if (!srcBuf || srcBuf->getNumSamples() <= 0) return;

        const double srcStart = src.startBeat;
        const double srcEnd = src.startBeat + src.lengthBeats;
        const double s0 = std::max(sliceStartBeat, srcStart);
        const double s1 = std::min(sliceEndBeat, srcEnd);
        if (s1 <= s0 + 1e-4) return;

        const int outStartSample = std::max(0, static_cast<int>(std::llround((s0 - minStart) * samplesPerBeat)));
        const int outEndSample = std::min(totalSamples, static_cast<int>(std::llround((s1 - minStart) * samplesPerBeat)));
        const int sliceSamples = outEndSample - outStartSample;
        if (sliceSamples <= 0) return;

        const int srcOffsetSamples = std::max(0, static_cast<int>(std::llround((src.offsetBeats + (s0 - srcStart)) * samplesPerBeat)));
        const int xfadeSamples = std::max(1, static_cast<int>(std::llround((crossfadeMs * 0.001) * sampleRate)));
        const int srcCh = srcBuf->getNumChannels();
        const int srcLen = srcBuf->getNumSamples();

        for (int i = 0; i < sliceSamples; ++i) {
            const int srcIdx = srcOffsetSamples + i;
            if (srcIdx >= srcLen) break;

            double env = 1.0;
            if (i < xfadeSamples) {
                env *= CompingUtils::equalPowerFadeIn(static_cast<double>(i) / static_cast<double>(xfadeSamples));
            }
            const int rem = sliceSamples - 1 - i;
            if (rem < xfadeSamples) {
                env *= CompingUtils::equalPowerFadeOut(1.0 - static_cast<double>(rem) / static_cast<double>(xfadeSamples));
            }

            const float gain = static_cast<float>(env);
            const float l = srcBuf->getSample(0, srcIdx) * gain;
            const float r = srcBuf->getSample(srcCh > 1 ? 1 : 0, srcIdx) * gain;
            outBuf->addSample(0, outStartSample + i, l);
            outBuf->addSample(1, outStartSample + i, r);
        }
    };

    if (!t->compRegions.empty()) {
        for (const auto& cr : t->compRegions) {
            const auto* tl = CompingUtils::findTakeLane(*t, cr.takeLaneId);
            if (!tl) continue;
            for (const auto& src : tl->audioClips) {
                mixClipSlice(src, cr.startBeat, cr.endBeat, cr.crossfadeMs);
            }
        }
    } else {
        for (const auto& ac : t->audioClips) {
            mixClipSlice(ac, ac.startBeat, ac.startBeat + ac.lengthBeats, 7.5);
        }
    }

    const std::string pathKey = "./comp_" + ProjectModel::generateId("flat") + ".wav";
    audioEngine_.getAudioCache().registerBuffer(pathKey, outBuf, sampleRate);

    AudioClip flatClip;
    flatClip.id = ProjectModel::generateId("aclip");
    flatClip.sourceId = "src_" + flatClip.id;
    flatClip.name = t->name + " Comp";
    flatClip.relativeFilePath = pathKey;
    flatClip.startBeat = minStart;
    flatClip.lengthBeats = maxEnd - minStart;
    flatClip.looped = false;
    flatClip.warped = false;
    flatClip.sourceBpm = bpm;
    flatClip.colorHex = t->colorHex;

    if (onBeforeProjectEdit) onBeforeProjectEdit("Flatten Comp to New Clip");
    t->audioClips.clear();
    t->audioClips.push_back(std::move(flatClip));
    t->compRegions.clear();
    t->takeLanesExpanded = false;
    if (onAfterProjectEdit) onAfterProjectEdit("Flatten Comp to New Clip");

    scheduleRebuild();
    if (onProjectMutated) onProjectMutated();
}

void ArrangementView::showTakeLaneContextMenu(const std::string& trackId,
                                              size_t takeIdx,
                                              juce::Point<int> screenPos) {
    auto* t = project_.findTrackById(trackId);
    if (!t || takeIdx >= t->takeLanes.size()) return;
    const auto& take = t->takeLanes[takeIdx];
    const std::string takeId = take.id;

    juce::PopupMenu menu;
    menu.addItem(1, "Rename Take...");

    juce::PopupMenu colorMenu;
    static const std::pair<const char*, const char*> kColors[] = {
        { "Teal",   "#5A7D7C" },
        { "Amber",  "#D49B4B" },
        { "Coral",  "#C96B5B" },
        { "Violet", "#856BB8" },
        { "Mint",   "#5FA87C" },
        { "Sky",    "#5A8EC2" },
        { "Rose",   "#BA6586" },
        { "Gold",   "#B89E4A" }
    };
    for (int ci = 0; ci < 8; ++ci) {
        colorMenu.addItem(100 + ci, kColors[ci].first);
    }
    menu.addSubMenu("Recolor Take", colorMenu);

    menu.addItem(2, take.auditionSolo ? "Unsolo Take" : "Solo/Audition Take", true, take.auditionSolo);
    menu.addSeparator();
    menu.addItem(3, "Promote Full Take");
    menu.addItem(4, "Flatten Comp to New Clip", !t->compRegions.empty() || !t->audioClips.empty());
    menu.addSeparator();
    menu.addItem(5, "Delete Take");

    juce::Component::SafePointer<ArrangementView> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ screenPos.x, screenPos.y, 1, 1 }),
        [safeThis, trackId, takeId, takeIdx](int res) {
            if (!safeThis) return;
            auto* trk = safeThis->project_.findTrackById(trackId);
            if (!trk) return;

            if (res == 1) {
                auto* aw = new juce::AlertWindow("Rename Take", "Enter take name:", juce::MessageBoxIconType::NoIcon);
                juce::String curName;
                for (const auto& tl : trk->takeLanes) {
                    if (tl.id == takeId) { curName = tl.name; break; }
                }
                aw->addTextEditor("name", curName, "Take Name:");
                aw->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
                aw->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
                aw->enterModalState(true, juce::ModalCallbackFunction::create([safeThis, aw, trackId, takeId](int r) {
                    std::unique_ptr<juce::AlertWindow> owned(aw);
                    if (r != 1 || !safeThis) return;
                    auto* tk = safeThis->project_.findTrackById(trackId);
                    if (!tk) return;
                    const auto newName = aw->getTextEditorContents("name").trim().toStdString();
                    if (newName.empty()) return;
                    if (safeThis->onBeforeProjectEdit) safeThis->onBeforeProjectEdit("Rename Take");
                    for (auto& tl : tk->takeLanes) {
                        if (tl.id == takeId) { tl.name = newName; break; }
                    }
                    if (safeThis->onAfterProjectEdit) safeThis->onAfterProjectEdit("Rename Take");
                    safeThis->repaint();
                    if (safeThis->onProjectMutated) safeThis->onProjectMutated();
                }), true);
            } else if (res >= 100 && res < 108) {
                static const char* kHexes[] = {
                    "#5A7D7C", "#D49B4B", "#C96B5B", "#856BB8",
                    "#5FA87C", "#5A8EC2", "#BA6586", "#B89E4A"
                };
                if (safeThis->onBeforeProjectEdit) safeThis->onBeforeProjectEdit("Recolor Take");
                for (auto& tl : trk->takeLanes) {
                    if (tl.id == takeId) { tl.colorHex = kHexes[res - 100]; break; }
                }
                if (safeThis->onAfterProjectEdit) safeThis->onAfterProjectEdit("Recolor Take");
                safeThis->repaint();
                if (safeThis->onProjectMutated) safeThis->onProjectMutated();
            } else if (res == 2) {
                for (auto& tl : trk->takeLanes) {
                    if (tl.id == takeId) { tl.auditionSolo = !tl.auditionSolo; break; }
                }
                safeThis->audioEngine_.rebuildGraph(safeThis->project_);
                safeThis->repaint();
            } else if (res == 3) {
                safeThis->promoteTakeLane(trackId, takeIdx);
            } else if (res == 4) {
                safeThis->flattenCompToNewClip(trackId);
            } else if (res == 5) {
                if (safeThis->onBeforeProjectEdit) safeThis->onBeforeProjectEdit("Delete Take");
                trk->takeLanes.erase(
                    std::remove_if(trk->takeLanes.begin(), trk->takeLanes.end(),
                                   [&](const TakeLane& tl) { return tl.id == takeId; }),
                    trk->takeLanes.end());
                trk->compRegions.erase(
                    std::remove_if(trk->compRegions.begin(), trk->compRegions.end(),
                                   [&](const CompRegion& cr) { return cr.takeLaneId == takeId; }),
                    trk->compRegions.end());
                if (!trk->compRegions.empty()) {
                    CompingUtils::syncAudioClipsFromCompRegions(*trk);
                }
                if (safeThis->onAfterProjectEdit) safeThis->onAfterProjectEdit("Delete Take");
                safeThis->scheduleRebuild();
                if (safeThis->onProjectMutated) safeThis->onProjectMutated();
            }
        });
}

void ArrangementView::mouseMove(const juce::MouseEvent& e) {
    if (e.x >= kHeaderWidth && e.y > kMinimapHeight && e.y <= kMinimapHeight + 11) {
        const int lx = beatToX(project_.loopStartBeat);
        const int rx = beatToX(project_.loopStartBeat + project_.loopLengthBeats);
        if (std::abs(e.x - lx) <= 7 || std::abs(e.x - rx) <= 7) {
            setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
            return;
        }
        if (e.x > lx && e.x < rx) {
            setMouseCursor(juce::MouseCursor::DraggingHandCursor);
            return;
        }
    }
    std::string hitTid;
    size_t hitTakeIdx = 0;
    bool inHdr = false, onSolo = false;
    if (hitTestTakeLane(e.x, e.y, hitTid, hitTakeIdx, inHdr, onSolo) && !inHdr) {
        setMouseCursor(juce::MouseCursor::CrosshairCursor);
        return;
    }
    setMouseCursor(juce::MouseCursor::NormalCursor);
}

void ArrangementView::mouseDown(const juce::MouseEvent& e) {
    grabKeyboardFocus();
    draggingMinimap_ = false;
    scrubbingPlayhead_ = false;
    draggingMarquee_ = false;
    swipingComp_ = false;
    loopDragMode_ = LoopDragMode::None;

    {
        std::string hitTid;
        size_t hitTakeIdx = 0;
        bool inHdr = false, onSolo = false;
        if (hitTestTakeLane(e.x, e.y, hitTid, hitTakeIdx, inHdr, onSolo)) {
            if (onSolo && !e.mods.isPopupMenu()) {
                if (auto* t = project_.findTrackById(hitTid); t && hitTakeIdx < t->takeLanes.size()) {
                    t->takeLanes[hitTakeIdx].auditionSolo = !t->takeLanes[hitTakeIdx].auditionSolo;
                    audioEngine_.rebuildGraph(project_);
                    repaint();
                }
                return;
            }
            if (e.mods.isPopupMenu()) {
                showTakeLaneContextMenu(hitTid, hitTakeIdx, e.getScreenPosition());
                return;
            }
            if (!inHdr) {
                if (const auto* t = project_.findTrackById(hitTid); t && hitTakeIdx < t->takeLanes.size()) {
                    swipingComp_ = true;
                    swipeTrackId_ = hitTid;
                    swipeTakeLaneId_ = t->takeLanes[hitTakeIdx].id;
                    swipeAnchorBeat_ = snapBeatValue(xToBeat(e.x));
                    swipeStartBeat_ = swipeAnchorBeat_;
                    swipeEndBeat_ = swipeAnchorBeat_;
                    repaint();
                    return;
                }
            }
            return;
        }
    }

    const int topOffset = kMinimapHeight + kRulerHeight;

    // 1. Overview minimap
    if (e.x >= kHeaderWidth && e.y <= kMinimapHeight) {
        draggingMinimap_ = true;
        mouseDrag(e);
        return;
    }

    // 2. Timeline ruler, Locators & Loop brace
    if (e.x >= kHeaderWidth && e.y > kMinimapHeight && e.y <= topOffset) {
        const double clickBeat = xToBeat(e.x);

        // Check if clicking/right-clicking a Locator flag
        std::string hitLocatorId;
        for (const auto& loc : project_.locators) {
            const int lx = beatToX(loc.beat);
            if (std::abs(e.x - lx) <= 8 && e.y <= kMinimapHeight + 16) {
                hitLocatorId = loc.id;
                break;
            }
        }

        if (e.mods.isPopupMenu()) {
            juce::PopupMenu menu;
            if (!hitLocatorId.empty()) {
                menu.addItem(10, "Jump to Locator");
                menu.addItem(11, "Rename Locator...");
                menu.addItem(12, "Loop to Next Locator");
                menu.addItem(13, "Delete Locator");
                menu.addSeparator();
            } else {
                menu.addItem(14, "Add Locator Here");
            }
            menu.addItem(1, "Toggle Loop (Ctrl+L)");
            menu.addItem(2, "Set Loop Start Here");
            menu.addItem(3, "Set Loop End Here");
            menu.addSeparator();
            menu.addItem(4, "Set Playhead Here");
            menu.addItem(5, "Insert Silence (Ctrl+I)");

            juce::Component::SafePointer<ArrangementView> safeThis(this);
            const juce::Rectangle<int> anchor(e.getScreenX(), e.getScreenY(), 1, 1);
            menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(anchor),
                [safeThis, clickBeat, hitLocatorId](int res) {
                    if (!safeThis) return;
                    const double snapped = safeThis->snapBeatValue(clickBeat);
                    switch (res) {
                        case 1: safeThis->toggleLoopForSelection(); break;
                        case 2:
                            safeThis->project_.loopStartBeat = std::max(0.0, snapped);
                            safeThis->project_.loopEnabled = true;
                            safeThis->audioEngine_.getTransport().setLoopRegion(
                                safeThis->project_.loopStartBeat, safeThis->project_.loopLengthBeats, true);
                            if (safeThis->onLoopStateChanged) safeThis->onLoopStateChanged();
                            safeThis->repaint();
                            break;
                        case 3:
                            if (snapped > safeThis->project_.loopStartBeat + 0.25) {
                                safeThis->project_.loopLengthBeats = snapped - safeThis->project_.loopStartBeat;
                                safeThis->project_.loopEnabled = true;
                                safeThis->audioEngine_.getTransport().setLoopRegion(
                                    safeThis->project_.loopStartBeat, safeThis->project_.loopLengthBeats, true);
                                if (safeThis->onLoopStateChanged) safeThis->onLoopStateChanged();
                                safeThis->repaint();
                            }
                            break;
                        case 4:
                            safeThis->audioEngine_.getTransport().setPlayheadBeats(clickBeat);
                            safeThis->repaint();
                            break;
                        case 5:
                            safeThis->insertSilenceAtSelection();
                            break;
                        case 10:
                            for (const auto& loc : safeThis->project_.locators) {
                                if (loc.id == hitLocatorId) {
                                    safeThis->audioEngine_.getTransport().setPlayheadBeats(loc.beat);
                                    safeThis->repaint();
                                    break;
                                }
                            }
                            break;
                        case 11: {
                            auto* aw = new juce::AlertWindow("Rename Locator", "Enter locator name:", juce::MessageBoxIconType::NoIcon);
                            aw->addTextEditor("name", "Locator");
                            aw->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
                            aw->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
                            aw->enterModalState(true, juce::ModalCallbackFunction::create([safeThis, hitLocatorId, aw](int r) {
                                if (r == 1 && safeThis) {
                                    const auto newName = aw->getTextEditorContents("name").trim().toStdString();
                                    if (!newName.empty()) {
                                        for (auto& loc : safeThis->project_.locators) {
                                            if (loc.id == hitLocatorId) { loc.name = newName; break; }
                                        }
                                        safeThis->repaint();
                                    }
                                }
                                delete aw;
                            }), true);
                            break;
                        }
                        case 12: {
                            double startB = 0.0;
                            double nextB = 1e9;
                            for (const auto& loc : safeThis->project_.locators) {
                                if (loc.id == hitLocatorId) startB = loc.beat;
                            }
                            for (const auto& loc : safeThis->project_.locators) {
                                if (loc.beat > startB + 0.05) nextB = std::min(nextB, loc.beat);
                            }
                            if (nextB < 1e8) {
                                safeThis->project_.loopStartBeat = startB;
                                safeThis->project_.loopLengthBeats = nextB - startB;
                                safeThis->project_.loopEnabled = true;
                                safeThis->audioEngine_.getTransport().setLoopRegion(startB, nextB - startB, true);
                                if (safeThis->onLoopStateChanged) safeThis->onLoopStateChanged();
                                safeThis->repaint();
                            }
                            break;
                        }
                        case 13:
                            safeThis->project_.locators.erase(
                                std::remove_if(safeThis->project_.locators.begin(), safeThis->project_.locators.end(),
                                               [&](const ArrangementLocator& l) { return l.id == hitLocatorId; }),
                                safeThis->project_.locators.end());
                            safeThis->repaint();
                            break;
                        case 14:
                            safeThis->project_.locators.push_back({
                                ProjectModel::generateId("loc"),
                                snapped,
                                "Marker " + std::to_string(safeThis->project_.locators.size() + 1)
                            });
                            safeThis->repaint();
                            break;
                        default: break;
                    }
                });
            return;
        }

        if (!hitLocatorId.empty()) {
            draggingLocatorId_ = hitLocatorId;
            if (!audioEngine_.getTransport().isRecording()) {
                for (const auto& loc : project_.locators) {
                    if (loc.id == hitLocatorId) {
                        audioEngine_.getTransport().setPlayheadBeats(loc.beat);
                        break;
                    }
                }
            }
            repaint();
            return;
        }

        const int lx = beatToX(project_.loopStartBeat);
        const int rx = beatToX(project_.loopStartBeat + project_.loopLengthBeats);
        loopDragAnchorBeat_ = clickBeat;
        loopDragOrigStart_ = project_.loopStartBeat;
        loopDragOrigLen_ = project_.loopLengthBeats;

        // Loop brace lives strictly in the top 11px strip; the lower ruler band always scrubs the playhead!
        if (e.y <= kMinimapHeight + 11) {
            if (std::abs(e.x - lx) <= 7) {
                loopDragMode_ = LoopDragMode::ResizeLeft;
                return;
            }
            if (std::abs(e.x - rx) <= 7) {
                loopDragMode_ = LoopDragMode::ResizeRight;
                return;
            }
            if (e.x > lx && e.x < rx) {
                loopDragMode_ = LoopDragMode::MoveBody;
                return;
            }
        }

        if (e.mods.isShiftDown()) {
            draggingTimeSel_ = true;
            hasTimeSelection_ = true;
            timeSelAnchorBeat_ = snapBeatValue(clickBeat);
            timeSelStartBeat_ = timeSelAnchorBeat_;
            timeSelEndBeat_ = timeSelAnchorBeat_;
            audioEngine_.getTransport().setPlayheadBeats(clickBeat);
            repaint();
        } else {
            scrubbingPlayhead_ = true;
            audioEngine_.getTransport().setPlayheadBeats(clickBeat);
            repaint();
        }
        return;
    }

    // 3. Automation Mode click/drag/delete breakpoint when active
    if (automationMode_ && e.x >= kHeaderWidth && e.y > topOffset) {
        const int row = yToVisibleRow(e.y);
        if (row >= 0 && row < static_cast<int>(visibleTrackOrder_.size())) {
            selectTrackInPlace(visibleTrackOrder_[static_cast<size_t>(row)], false, false, false, false);
            auto* t = project_.findTrackById(visibleTrackOrder_[static_cast<size_t>(row)]);
            if (t) {
                float minV = -60.0f, maxV = 6.0f, defV = 0.0f;
                std::string lbl;
                auto* ptsPtr = getActiveAutomationPoints(t, minV, maxV, defV, lbl);
                if (!ptsPtr) return;
                auto& pts = *ptsPtr;
                const int rowTop = getTrackTopY(static_cast<size_t>(row));
                const int rowH = getTrackHeightPx(static_cast<size_t>(row));
                const float norm = std::clamp(1.0f - static_cast<float>(e.y - rowTop - 4) / static_cast<float>(std::max(8, rowH - 8)), 0.0f, 1.0f);
                const float val = minV + norm * (maxV - minV);
                const double beat = std::max(0.0, xToBeat(e.x));

                for (size_t i = 0; i < pts.size(); ++i) {
                    if (std::abs(beatToX(pts[i].beat) - e.x) <= 7) {
                        if (e.mods.isPopupMenu()) {
                            pts.erase(pts.begin() + static_cast<ptrdiff_t>(i));
                            repaint();
                            if (onProjectMutated) onProjectMutated();
                            return;
                        }
                        draggingAutoTrackId_ = t->id;
                        draggingAutoPointIdx_ = static_cast<int>(i);
                        return;
                    }
                }

                // Check midpoint curve handles or Alt+Drag / right-click on segment
                for (size_t i = 0; i + 1 < pts.size(); ++i) {
                    const double x0 = beatToX(pts[i].beat);
                    const double x1 = beatToX(pts[i + 1].beat);
                    if (e.x > x0 + 7 && e.x < x1 - 7) {
                        const float mx = static_cast<float>(0.5 * (x0 + x1));
                        const float span = std::max(1e-5f, maxV - minV);
                        const float mv = evaluateAutomationCurve(0.5f, pts[i].value, pts[i + 1].value, pts[i].curveTension, pts[i].curveShape);
                        const float my = static_cast<float>(rowTop + rowH - 4) - std::clamp((mv - minV) / span, 0.0f, 1.0f) * static_cast<float>(rowH - 8);
                        const bool hitMidHandle = (std::abs(e.x - mx) <= 9.0f && std::abs(e.y - my) <= 9.0f);

                        if (e.mods.isPopupMenu()) {
                            juce::PopupMenu segMenu;
                            segMenu.addItem(1, "Reset to Linear");
                            segMenu.addItem(2, "Fast Rise (Exp)");
                            segMenu.addItem(3, "Slow Fall (Log)");
                            segMenu.addItem(4, "S-Curve");
                            segMenu.addItem(5, "Step / Hold");
                            juce::Component::SafePointer<ArrangementView> safeThis(this);
                            const std::string trId = t->id;
                            const size_t segIdx = i;
                            segMenu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ e.getScreenX(), e.getScreenY(), 1, 1 }),
                                                  [safeThis, trId, segIdx](int res) {
                                if (!safeThis || res <= 0) return;
                                if (auto* tr = safeThis->project_.findTrackById(trId)) {
                                    float mn = 0, mxV = 1, df = 0; std::string lb;
                                    if (auto* p = safeThis->getActiveAutomationPoints(tr, mn, mxV, df, lb)) {
                                        if (segIdx < p->size()) {
                                            auto& pt = (*p)[segIdx];
                                            if (res == 1) { pt.curveShape = CurveShape::Standard; pt.curveTension = 0.0f; }
                                            else if (res == 2) { pt.curveShape = CurveShape::Standard; pt.curveTension = -0.65f; }
                                            else if (res == 3) { pt.curveShape = CurveShape::Standard; pt.curveTension = 0.65f; }
                                            else if (res == 4) { pt.curveShape = CurveShape::SCurve; pt.curveTension = 0.0f; }
                                            else if (res == 5) { pt.curveShape = CurveShape::Step; }
                                            safeThis->repaint();
                                            if (safeThis->onProjectMutated) safeThis->onProjectMutated();
                                        }
                                    }
                                }
                            });
                            return;
                        }

                        if (hitMidHandle || e.mods.isAltDown()) {
                            if (e.getNumberOfClicks() >= 2) {
                                pts[i].curveTension = 0.0f;
                                pts[i].curveShape = CurveShape::Standard;
                                repaint();
                                if (onProjectMutated) onProjectMutated();
                                return;
                            }
                            draggingAutoTrackId_ = t->id;
                            draggingCurveSegmentIdx_ = static_cast<int>(i);
                            dragCurveStartTension_ = pts[i].curveTension;
                            dragCurveStartY_ = e.y;
                            return;
                        }
                    }
                }
                if (e.mods.isPopupMenu()) {
                    juce::PopupMenu menu;
                    menu.addItem(1, "Track Volume", true, automationLane_ == AutomationLane::Volume);
                    menu.addItem(2, "Track Pan", true, automationLane_ == AutomationLane::Pan);
                    menu.addItem(4, "Master Tempo (BPM)", true, automationLane_ == AutomationLane::MasterTempo);

                    if (!t->sends.empty()) {
                        juce::PopupMenu sendsSub;
                        for (size_t si = 0; si < t->sends.size(); ++si) {
                            const auto* ret = project_.findTrackById(t->sends[si].returnTrackId);
                            sendsSub.addItem(100 + static_cast<int>(si), ret ? ret->name : ("Send " + std::to_string(si + 1)));
                        }
                        menu.addSubMenu("Sends", sendsSub);
                    }

                    juce::PopupMenu utilSub;
                    for (int ui = 0; ui < 5; ++ui) {
                        utilSub.addItem(200 + ui, UtilityProcessor::getParameterName(ui));
                    }
                    menu.addSubMenu("Utility", utilSub);

                    if (!t->pluginSlots.empty()) {
                        juce::PopupMenu plgSub;
                        for (size_t pi = 0; pi < t->pluginSlots.size(); ++pi) {
                            const auto& slot = t->pluginSlots[pi];
                            if (auto inst = audioEngine_.getPluginHost().getSlotInstance(slot.slotId)) {
                                juce::PopupMenu pMenu;
                                const auto& params = inst->getParameters();
                                const int limit = std::min<int>(16, params.size());
                                for (int k = 0; k < limit; ++k) {
                                    if (params[k]) {
                                        pMenu.addItem(1000 + static_cast<int>(pi) * 64 + k, params[k]->getName(28));
                                    }
                                }
                                plgSub.addSubMenu(slot.pluginName, pMenu);
                            }
                        }
                        menu.addSubMenu("Plugins", plgSub);
                    }

                    menu.addSeparator();
                    juce::PopupMenu tsSub;
                    tsSub.addItem(301, "3/4 at Beat");
                    tsSub.addItem(302, "4/4 at Beat");
                    tsSub.addItem(303, "6/8 at Beat");
                    menu.addSubMenu("Insert Time Signature", tsSub);

                    juce::PopupMenu shapeMenu;
                    shapeMenu.addItem(11, "Ramp Up");
                    shapeMenu.addItem(12, "Ramp Down");
                    shapeMenu.addItem(13, "Sine Wave");
                    shapeMenu.addItem(14, "Triangle");
                    menu.addSubMenu("Insert Shape", shapeMenu);
                    menu.addItem(3, "Clear Automation Lane");

                    juce::Component::SafePointer<ArrangementView> safeThis(this);
                    const std::string tid = t->id;
                    const double snappedB = snapBeatValue(beat);
                    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ e.getScreenX(), e.getScreenY(), 1, 1 }),
                                       [safeThis, tid, snappedB](int res) {
                        if (!safeThis || res == 0) return;
                        auto* tr = safeThis->project_.findTrackById(tid);
                        if (res == 1) { safeThis->automationLane_ = AutomationLane::Volume; safeThis->repaint(); }
                        else if (res == 2) { safeThis->automationLane_ = AutomationLane::Pan; safeThis->repaint(); }
                        else if (res == 4) { safeThis->automationLane_ = AutomationLane::MasterTempo; safeThis->repaint(); }
                        else if (res >= 11 && res <= 14) { safeThis->insertAutomationShape(tid, res - 10); }
                        else if (res == 301 || res == 302 || res == 303) {
                            const int num = (res == 301) ? 3 : ((res == 303) ? 6 : 4);
                            const int den = (res == 303) ? 8 : 4;
                            safeThis->project_.timeSignatureChanges.push_back({ snappedB, num, den });
                            safeThis->repaint();
                        } else if (res == 3) {
                            float mn, mx, df; std::string lb;
                            if (auto* p = safeThis->getActiveAutomationPoints(tr, mn, mx, df, lb)) {
                                p->clear();
                                safeThis->repaint();
                                if (safeThis->onProjectMutated) safeThis->onProjectMutated();
                            }
                        } else if (tr && res >= 100 && res < 200) {
                            const size_t si = static_cast<size_t>(res - 100);
                            if (si < tr->sends.size()) {
                                const auto* ret = safeThis->project_.findTrackById(tr->sends[si].returnTrackId);
                                safeThis->selectOrAddAutomationLane(tid, AutomationTargetType::SendLevel,
                                    tr->sends[si].returnTrackId, 0,
                                    "Send: " + (ret ? ret->name : std::string("Ret")), -60.0f, 6.0f);
                            }
                        } else if (res >= 200 && res < 300) {
                            const int ui = res - 200;
                            const auto rng = UtilityProcessor::getParameterRange(ui);
                            safeThis->selectOrAddAutomationLane(tid, AutomationTargetType::UtilityParam,
                                "", ui, UtilityProcessor::getParameterName(ui), rng.first, rng.second);
                        } else if (tr && res >= 1000) {
                            const int code = res - 1000;
                            const size_t pi = static_cast<size_t>(code / 64);
                            const int pIdx = code % 64;
                            if (pi < tr->pluginSlots.size()) {
                                const auto& sl = tr->pluginSlots[pi];
                                std::string pName = "Param " + std::to_string(pIdx);
                                if (auto inst = safeThis->audioEngine_.getPluginHost().getSlotInstance(sl.slotId)) {
                                    if (pIdx < inst->getParameters().size() && inst->getParameters()[pIdx]) {
                                        pName = inst->getParameters()[pIdx]->getName(24).toStdString();
                                    }
                                }
                                safeThis->selectOrAddAutomationLane(tid, AutomationTargetType::PluginParam,
                                    sl.slotId, pIdx, sl.pluginName + ": " + pName, 0.0f, 1.0f);
                            }
                        }
                    });
                    return;
                }
                pts.push_back({ beat, val });
                std::sort(pts.begin(), pts.end(),
                          [](const auto& a, const auto& b) { return a.beat < b.beat; });
                for (size_t i = 0; i < pts.size(); ++i) {
                    if (std::abs(pts[i].beat - beat) < 1e-4) {
                        draggingAutoTrackId_ = t->id;
                        draggingAutoPointIdx_ = static_cast<int>(i);
                        break;
                    }
                }
                repaint();
                if (onProjectMutated) onProjectMutated();
                return;
            }
        }
    }

    // 4. Empty arrangement canvas -> Focus track + Right-click context menu OR marquee drag
    if (e.x >= kHeaderWidth && e.y > topOffset) {
        const double clickBeat = xToBeat(e.x);
        const int row = yToVisibleRow(e.y);
        const std::string rowTrackId = (row >= 0 && row < static_cast<int>(visibleTrackOrder_.size()))
                                           ? visibleTrackOrder_[static_cast<size_t>(row)]
                                           : "";
        if (!rowTrackId.empty()) {
            selectTrackInPlace(rowTrackId, false, false, false, false);
        } else {
            trackDeleteArmed_ = false;
        }

        if (e.mods.isPopupMenu()) {
            juce::PopupMenu menu;
            const auto* rowTrack = project_.findTrackById(rowTrackId);
            if (rowTrack && rowTrack->type == TrackType::Midi) {
                menu.addItem(1, "Insert MIDI Clip Here");
            }
            menu.addItem(2, "Paste Here (Ctrl+V)", !clipboard_.audioClips.empty() || !clipboard_.midiClips.empty());
            menu.addSeparator();
            menu.addItem(3, "Set Loop Start Here");
            menu.addItem(4, "Set Loop End Here");
            menu.addSeparator();
            menu.addItem(5, "Add Audio Track (Ctrl+T)");
            menu.addItem(6, "Add MIDI Track (Ctrl+Shift+T)");
            menu.addItem(8, "Add Drum Rack Track (Ctrl+Alt+T)");
            menu.addItem(7, "Add Return Track");
            if (rowTrack && rowTrack->type == TrackType::Midi) {
                menu.addItem(9, rowTrack->drumRack.enabled ? "Disable Drum Rack Sequencer" : "Enable Drum Rack Sequencer");
            }
            if (rowTrack && rowTrack->type != TrackType::Master) {
                menu.addSeparator();
                if (rowTrack->type == TrackType::Audio || rowTrack->type == TrackType::Midi || rowTrack->type == TrackType::Group) {
                    menu.addItem(13, rowTrack->type == TrackType::Group
                                         ? "Bounce Group to New Audio Track (with FX)"
                                         : "Bounce Track to New Audio Track (with FX)");
                }
                menu.addItem(10, "Duplicate Track (Ctrl+D)");
                menu.addItem(11, rowTrack->type == TrackType::Group ? "Ungroup (Ctrl+G)" : "Group Selected (Ctrl+G)");
                menu.addItem(12, rowTrack->type == TrackType::Group ? "Delete Group & Child Tracks" : "Delete Track");
            }
            if (rowTrack && !rowTrack->takeLanes.empty()) {
                juce::PopupMenu takeMenu;
                for (size_t ti = 0; ti < rowTrack->takeLanes.size(); ++ti) {
                    takeMenu.addItem(500 + static_cast<int>(ti), "Promote " + juce::String(rowTrack->takeLanes[ti].name) + " to Main");
                }
                menu.addSubMenu("Comping Takes (" + juce::String(rowTrack->takeLanes.size()) + ")", takeMenu);
            }

            juce::Component::SafePointer<ArrangementView> safeThis(this);
            const juce::Rectangle<int> anchor(e.getScreenX(), e.getScreenY(), 1, 1);
            menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(anchor),
                [safeThis, clickBeat, rowTrackId](int res) {
                    if (!safeThis) return;
                    const double snapped = std::max(0.0, std::floor(clickBeat / safeThis->snapBeats_) * safeThis->snapBeats_);
                    switch (res) {
                        case 1: safeThis->insertEmptyMidiClipAt(rowTrackId, snapped); break;
                        case 2: safeThis->pasteClipsAtBeat(snapped, rowTrackId); break;
                        case 3:
                            safeThis->project_.loopStartBeat = snapped;
                            safeThis->project_.loopEnabled = true;
                            safeThis->audioEngine_.getTransport().setLoopRegion(
                                safeThis->project_.loopStartBeat, safeThis->project_.loopLengthBeats, true);
                            if (safeThis->onLoopStateChanged) safeThis->onLoopStateChanged();
                            safeThis->repaint();
                            break;
                        case 4:
                            if (snapped > safeThis->project_.loopStartBeat + 0.25) {
                                safeThis->project_.loopLengthBeats = snapped - safeThis->project_.loopStartBeat;
                                safeThis->project_.loopEnabled = true;
                                safeThis->audioEngine_.getTransport().setLoopRegion(
                                    safeThis->project_.loopStartBeat, safeThis->project_.loopLengthBeats, true);
                                if (safeThis->onLoopStateChanged) safeThis->onLoopStateChanged();
                                safeThis->repaint();
                            }
                            break;
                        case 5: safeThis->addTrackOfType(TrackType::Audio, false); break;
                        case 6: safeThis->addTrackOfType(TrackType::Midi, false); break;
                        case 7: safeThis->addTrackOfType(TrackType::Return, false); break;
                        case 8: safeThis->addTrackOfType(TrackType::Midi, true); break;
                        case 9: safeThis->toggleDrumRackOnTrack(rowTrackId); break;
                        case 10:
                            safeThis->selectedTrackId_ = rowTrackId;
                            safeThis->duplicateSelectedTrack();
                            break;
                        case 11: safeThis->toggleGroupOrUngroupSelection(); break;
                        case 12: safeThis->deleteTrackById(rowTrackId); break;
                        case 13:
                            if (safeThis->onBounceTrackOrGroupToAudio) {
                                double startB = 0.0;
                                double lenB = 16.0;
                                if (safeThis->hasTimeSelection_ && safeThis->timeSelEndBeat_ > safeThis->timeSelStartBeat_ + 0.01) {
                                    startB = std::max(0.0, safeThis->timeSelStartBeat_);
                                    lenB = std::max(0.25, safeThis->timeSelEndBeat_ - safeThis->timeSelStartBeat_);
                                } else {
                                    double minS = 1e9, maxE = 0.0;
                                    auto isDesc = [&](const std::string& cid) -> bool {
                                        std::string cur = cid;
                                        int guard = 0;
                                        while (!cur.empty() && guard++ < 16) {
                                            const auto* tr = safeThis->project_.findTrackById(cur);
                                            if (!tr) break;
                                            if (tr->parentGroupId == rowTrackId) return true;
                                            cur = tr->parentGroupId;
                                        }
                                        return false;
                                    };
                                    for (const auto& tr : safeThis->project_.tracks) {
                                        if (tr.id != rowTrackId && !isDesc(tr.id)) continue;
                                        for (const auto& c : tr.audioClips) { minS = std::min(minS, c.startBeat); maxE = std::max(maxE, c.startBeat + c.lengthBeats); }
                                        for (const auto& c : tr.midiClips) { minS = std::min(minS, c.startBeat); maxE = std::max(maxE, c.startBeat + c.lengthBeats); }
                                    }
                                    if (maxE > minS + 0.05) {
                                        startB = std::max(0.0, minS);
                                        lenB = std::max(0.25, maxE - startB);
                                    }
                                }
                                safeThis->onBounceTrackOrGroupToAudio(rowTrackId, startB, lenB);
                            }
                            break;
                        default:
                            if (res >= 500) {
                                safeThis->promoteTakeLane(rowTrackId, static_cast<size_t>(res - 500));
                            }
                            break;
                    }
                });
            return;
        }

        if (e.mods.isShiftDown()) {
            draggingTimeSel_ = true;
            hasTimeSelection_ = true;
            timeSelAnchorBeat_ = snapBeatValue(clickBeat);
            timeSelStartBeat_ = timeSelAnchorBeat_;
            timeSelEndBeat_ = timeSelAnchorBeat_;
            repaint();
            return;
        }

        // Ableton-style playhead / playback-skip on empty arrangement click (guarded during recording)
        jumpPlayheadToArrangementX(e.x, e.mods.isAltDown());

        // Start marquee box selection
        if (!e.mods.isCtrlDown()) {
            hasTimeSelection_ = false;
            selectedClipIds_.clear();
            marqueeBaseClipIds_.clear();
            syncClipSelectionVisuals();
        } else {
            marqueeBaseClipIds_ = selectedClipIds_;
        }
        draggingMarquee_ = true;
        marqueeStart_ = e.getPosition();
        marqueeRect_ = { marqueeStart_.x, marqueeStart_.y, 0, 0 };
        repaint();
    }
}

void ArrangementView::mouseDoubleClick(const juce::MouseEvent& e) {
    const int topOffset = kMinimapHeight + kRulerHeight;
    if (e.x >= kHeaderWidth && e.y > topOffset) {
        const int row = yToVisibleRow(e.y);
        if (row >= 0 && row < static_cast<int>(visibleTrackOrder_.size())) {
            const auto& tid = visibleTrackOrder_[static_cast<size_t>(row)];
            if (const auto* t = project_.findTrackById(tid); t && t->type == TrackType::Midi) {
                insertEmptyMidiClipAt(tid, xToBeat(e.x));
            }
        }
    }
}

void ArrangementView::mouseDrag(const juce::MouseEvent& e) {
    if (swipingComp_) {
        const double cur = snapBeatValue(xToBeat(e.x));
        swipeStartBeat_ = std::min(swipeAnchorBeat_, cur);
        swipeEndBeat_ = std::max(swipeAnchorBeat_, cur);
        repaint();
        return;
    }

    if (scrubbingPlayhead_) {
        audioEngine_.getTransport().setPlayheadBeats(std::max(0.0, xToBeat(e.x)));
        repaint();
        return;
    }

    if (!draggingLocatorId_.empty()) {
        const double b = snapBeatValue(xToBeat(e.x));
        for (auto& loc : project_.locators) {
            if (loc.id == draggingLocatorId_) {
                loc.beat = std::max(0.0, b);
                break;
            }
        }
        repaint();
        return;
    }

    if (draggingTimeSel_) {
        const double cur = snapBeatValue(xToBeat(e.x));
        timeSelStartBeat_ = std::min(timeSelAnchorBeat_, cur);
        timeSelEndBeat_ = std::max(timeSelAnchorBeat_, cur);
        repaint();
        return;
    }

    if (automationMode_ && draggingCurveSegmentIdx_ >= 0 && !draggingAutoTrackId_.empty()) {
        if (auto* t = project_.findTrackById(draggingAutoTrackId_)) {
            float minV = -60.0f, maxV = 6.0f, defV = 0.0f;
            std::string lbl;
            if (auto* ptsPtr = getActiveAutomationPoints(t, minV, maxV, defV, lbl)) {
                auto& pts = *ptsPtr;
                if (draggingCurveSegmentIdx_ + 1 < static_cast<int>(pts.size())) {
                    const float sens = e.mods.isShiftDown() ? 0.004f : 0.015f;
                    const float delta = static_cast<float>(dragCurveStartY_ - e.y) * sens;
                    auto& pt = pts[static_cast<size_t>(draggingCurveSegmentIdx_)];
                    if (pt.curveShape == CurveShape::Step) pt.curveShape = CurveShape::Standard;
                    pt.curveTension = std::clamp(dragCurveStartTension_ + delta, -1.0f, 1.0f);
                    repaint();
                }
            }
        }
        return;
    }

    if (automationMode_ && draggingAutoPointIdx_ >= 0 && !draggingAutoTrackId_.empty()) {
        if (auto* t = project_.findTrackById(draggingAutoTrackId_)) {
            float minV = -60.0f, maxV = 6.0f, defV = 0.0f;
            std::string lbl;
            if (auto* ptsPtr = getActiveAutomationPoints(t, minV, maxV, defV, lbl)) {
                auto& pts = *ptsPtr;
                if (draggingAutoPointIdx_ < static_cast<int>(pts.size())) {
                    const int row = yToVisibleRow(e.y);
                    const int rowTop = getTrackTopY(static_cast<size_t>(std::max(0, row)));
                    const int rowH = getTrackHeightPx(static_cast<size_t>(std::max(0, row)));
                    const float norm = std::clamp(1.0f - static_cast<float>(e.y - rowTop - 4) / static_cast<float>(std::max(8, rowH - 8)), 0.0f, 1.0f);
                    pts[static_cast<size_t>(draggingAutoPointIdx_)].beat = std::max(0.0, xToBeat(e.x));
                    pts[static_cast<size_t>(draggingAutoPointIdx_)].value = minV + norm * (maxV - minV);
                    repaint();
                }
            }
        }
        return;
    }

    if (draggingMinimap_) {
        const int timelineW = std::max(1, getWidth() - kHeaderWidth - kScrollBarSize);
        const double norm = std::clamp(static_cast<double>(e.x - kHeaderWidth) / static_cast<double>(timelineW), 0.0, 1.0);
        const double totalSongBeats = std::max(64.0, computeContentExtentBeats());
        scrollXBeats_ = norm * totalSongBeats;
        updateScrollBars();
        resized();
        repaint();
        return;
    }

    if (loopDragMode_ != LoopDragMode::None) {
        const double curBeat = xToBeat(e.x);
        const double delta = curBeat - loopDragAnchorBeat_;
        auto snap = [this](double v) { return std::round(v / snapBeats_) * snapBeats_; };

        if (loopDragMode_ == LoopDragMode::MoveBody) {
            project_.loopStartBeat = std::max(0.0, snap(loopDragOrigStart_ + delta));
        } else if (loopDragMode_ == LoopDragMode::ResizeLeft) {
            const double origEnd = loopDragOrigStart_ + loopDragOrigLen_;
            const double newStart = std::clamp(snap(loopDragOrigStart_ + delta), 0.0, origEnd - 0.25);
            project_.loopStartBeat = newStart;
            project_.loopLengthBeats = std::max(0.25, origEnd - newStart);
        } else if (loopDragMode_ == LoopDragMode::ResizeRight) {
            project_.loopLengthBeats = std::max(0.25, snap(loopDragOrigLen_ + delta));
        }
        project_.loopEnabled = true;
        audioEngine_.getTransport().setLoopRegion(project_.loopStartBeat, project_.loopLengthBeats, project_.loopEnabled);
        if (onLoopStateChanged) onLoopStateChanged();
        repaint();
        return;
    }

    if (draggingMarquee_) {
        marqueeRect_ = juce::Rectangle<int>(marqueeStart_, e.getPosition());
        selectedClipIds_ = marqueeBaseClipIds_;
        for (auto& cc : clips_) {
            if (cc->isVisible() && cc->getBounds().intersects(marqueeRect_)) {
                if (std::find(selectedClipIds_.begin(), selectedClipIds_.end(), cc->getClipId()) == selectedClipIds_.end()) {
                    selectedClipIds_.push_back(cc->getClipId());
                }
            }
        }
        syncClipSelectionVisuals();
        repaint();
    }
}

void ArrangementView::mouseUp(const juce::MouseEvent&) {
    if (swipingComp_) {
        swipingComp_ = false;
        if (swipeEndBeat_ - swipeStartBeat_ >= 0.05) {
            if (auto* t = project_.findTrackById(swipeTrackId_)) {
                if (onBeforeProjectEdit) onBeforeProjectEdit("Quick-Swipe Comp");
                CompingUtils::applySwipeToCompRegions(*t, swipeTakeLaneId_, swipeStartBeat_, swipeEndBeat_, 7.5);
                if (onAfterProjectEdit) onAfterProjectEdit("Quick-Swipe Comp");
                scheduleRebuild();
                if (onProjectMutated) onProjectMutated();
            }
        }
        swipeTrackId_.clear();
        swipeTakeLaneId_.clear();
        repaint();
        return;
    }

    scrubbingPlayhead_ = false;
    draggingLocatorId_.clear();
    draggingTimeSel_ = false;
    if (draggingCurveSegmentIdx_ >= 0) {
        draggingCurveSegmentIdx_ = -1;
        draggingAutoTrackId_.clear();
        if (onProjectMutated) onProjectMutated();
    }
    if (draggingAutoPointIdx_ >= 0) {
        if (auto* t = project_.findTrackById(draggingAutoTrackId_)) {
            float mn, mx, df; std::string lb;
            if (auto* ptsPtr = getActiveAutomationPoints(t, mn, mx, df, lb)) {
                std::sort(ptsPtr->begin(), ptsPtr->end(),
                          [](const auto& a, const auto& b) { return a.beat < b.beat; });
            }
        }
        draggingAutoPointIdx_ = -1;
        draggingAutoTrackId_.clear();
        if (onProjectMutated) onProjectMutated();
    }
    if (draggingMarquee_) {
        draggingMarquee_ = false;
        marqueeRect_ = {};
        if (!selectedClipIds_.empty() && onClipSelectionChanged) {
            onClipSelectionChanged(selectedClipIds_);
        }
        repaint();
    }
    draggingMinimap_ = false;
    loopDragMode_ = LoopDragMode::None;
}

void ArrangementView::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) {
    if (e.mods.isCtrlDown()) {
        pixelsPerBeat_ = std::clamp(pixelsPerBeat_ * (1.0 + wheel.deltaY * 0.2), 8.0, 120.0);
        scheduleRebuild();
    } else if (e.mods.isShiftDown() || std::abs(wheel.deltaX) > std::abs(wheel.deltaY)) {
        const double d = (std::abs(wheel.deltaX) > 0.0f) ? wheel.deltaX : wheel.deltaY;
        scrollXBeats_ = std::max(0.0, scrollXBeats_ - d * 4.0);
        updateScrollBars();
        resized();
        repaint();
    } else {
        scrollYRows_ = std::max(0.0, scrollYRows_ - wheel.deltaY * 2.0);
        updateScrollBars();
        resized();
        repaint();
    }
}

bool ArrangementView::keyPressed(const juce::KeyPress& key) {
    if (commandManager_) {
        if (commandManager_->matchesAction(key, "CopySelection")) { copySelectedClips(); return true; }
        if (commandManager_->matchesAction(key, "CutSelection")) { cutSelectedClips(); return true; }
        if (commandManager_->matchesAction(key, "PasteSelection")) { pasteClipsAtBeat(audioEngine_.getTransport().getPlayheadBeats()); return true; }
        if (commandManager_->matchesAction(key, "SelectAll")) { selectAllClips(); return true; }
        if (commandManager_->matchesAction(key, "ToggleLoop")) { toggleLoopForSelection(); return true; }
        if (commandManager_->matchesAction(key, "InsertSilence")) { insertSilenceAtSelection(); return true; }
        if (commandManager_->matchesAction(key, "DuplicateTime")) { duplicateTimeSelection(); return true; }
        if (commandManager_->matchesAction(key, "DuplicateSelection")) {
            if (!selectedClipIds_.empty()) duplicateSelectedClips();
            else duplicateSelectedTrack();
            return true;
        }
        if (commandManager_->matchesAction(key, "CropClips")) { cropSelectedClips(); return true; }
        if (commandManager_->matchesAction(key, "ConsolidateClips")) { consolidateSelectedClips(); return true; }
        if (commandManager_->matchesAction(key, "NarrowGrid")) { narrowGrid(); return true; }
        if (commandManager_->matchesAction(key, "WidenGrid")) { widenGrid(); return true; }
        if (commandManager_->matchesAction(key, "ToggleTripletGrid")) { toggleTripletGrid(); return true; }
        if (commandManager_->matchesAction(key, "ToggleSnap")) { toggleSnapEnabled(); return true; }
        if (commandManager_->matchesAction(key, "ToggleFadeHandles")) { toggleFadeHandles(); return true; }
        if (commandManager_->matchesAction(key, "ToggleAutomationLane")) { toggleAutomationLane(); return true; }
        if (commandManager_->matchesAction(key, "ToggleAutomationMode")) { toggleAutomationMode(); return true; }
        if (commandManager_->matchesAction(key, "ZoomToSelection")) { zoomToSelection(); return true; }
        if (commandManager_->matchesAction(key, "ZoomBack")) { zoomBack(); return true; }
    }

    if (key.getKeyCode() == juce::KeyPress::deleteKey || key.getKeyCode() == juce::KeyPress::backspaceKey) {
        deleteSelectedElementsFromKey();
        return true;
    }
    if (key.getKeyCode() == juce::KeyPress::leftKey) {
        nudgeSelectedClips(-snapBeats_, 0);
        return true;
    }
    if (key.getKeyCode() == juce::KeyPress::rightKey) {
        nudgeSelectedClips(snapBeats_, 0);
        return true;
    }
    if (key.getKeyCode() == juce::KeyPress::upKey) {
        nudgeSelectedClips(0.0, -1);
        return true;
    }
    if (key.getKeyCode() == juce::KeyPress::downKey) {
        nudgeSelectedClips(0.0, 1);
        return true;
    }
    if (key.getModifiers().isCtrlDown()) {
        const auto ch = keyChar(key);
        if (ch == 'b' || ch == 'B') {
            if (!selectedClipIds_.empty() && onBounceMidiClipToAudio) {
                const auto& cid = selectedClipIds_.front();
                for (const auto& t : project_.tracks) {
                    for (const auto& mc : t.midiClips) {
                        if (mc.id == cid) {
                            onBounceMidiClipToAudio(cid, t.id);
                            return true;
                        }
                    }
                }
            }
        }
        if (ch == 't' || ch == 'T') {
            if (key.getModifiers().isAltDown()) addTrackOfType(TrackType::Midi, true);
            else if (key.getModifiers().isShiftDown()) addTrackOfType(TrackType::Midi, false);
            else addTrackOfType(TrackType::Audio, false);
            return true;
        }
        if (ch == 'g' || ch == 'G') { toggleGroupOrUngroupSelection(); return true; }
        if (ch == 'c' || ch == 'C') { copySelectedClips(); return true; }
        if (ch == 'x' || ch == 'X') {
            if (key.getModifiers().isShiftDown()) { cutTimeSelection(); return true; }
            cutSelectedClips();
            return true;
        }
        if (ch == 'v' || ch == 'V') { pasteClipsAtBeat(audioEngine_.getTransport().getPlayheadBeats()); return true; }
        if (ch == 'a' || ch == 'A') { selectAllClips(); return true; }
        if (ch == 'l' || ch == 'L') { toggleLoopForSelection(); return true; }
        if (ch == 'i' || ch == 'I') { insertSilenceAtSelection(); return true; }
        if (ch == 'd' || ch == 'D') {
            if (key.getModifiers().isShiftDown()) duplicateTimeSelection();
            else if (!selectedClipIds_.empty()) duplicateSelectedClips();
            else duplicateSelectedTrack();
            return true;
        }
        if (ch == 'j' || ch == 'J') {
            if (key.getModifiers().isShiftDown()) { cropSelectedClips(); return true; }
            consolidateSelectedClips();
            return true;
        }
        if (key.getKeyCode() == '1') { narrowGrid(); return true; }
        if (key.getKeyCode() == '2') { widenGrid(); return true; }
        if (key.getKeyCode() == '3') { toggleTripletGrid(); return true; }
        if (key.getKeyCode() == '4') { toggleSnapEnabled(); return true; }
    } else if (!key.getModifiers().isAltDown()) {
        const auto ch = keyChar(key);
        if (ch == 'f' || ch == 'F') { toggleFadeHandles(); return true; }
        if (ch == 'a' || ch == 'A') {
            if (key.getModifiers().isShiftDown()) toggleAutomationLane();
            else toggleAutomationMode();
            return true;
        }
        if (ch == 'z' || ch == 'Z') { zoomToSelection(); return true; }
        if (ch == 'x' || ch == 'X') { zoomBack(); return true; }
    }
    return false;
}

void ArrangementView::promoteTakeLane(const std::string& trackId, size_t takeIndex) {
    auto* t = project_.findTrackById(trackId);
    if (!t || takeIndex >= t->takeLanes.size()) return;
    if (onBeforeProjectEdit) onBeforeProjectEdit("Promote Take Lane");
    CompingUtils::promoteFullTake(*t, t->takeLanes[takeIndex].id);
    if (onAfterProjectEdit) onAfterProjectEdit("Promote Take Lane");
    scheduleRebuild();
    if (onProjectMutated) onProjectMutated();
}

bool ArrangementView::isInterestedInFileDrag(const juce::StringArray& files) {
    for (const auto& f : files) {
        const auto ext = juce::File(f).getFileExtension().toLowerCase();
        if (ext == ".wav" || ext == ".aiff" || ext == ".aif" || ext == ".flac" || ext == ".mp3"
            || ext == ".mid" || ext == ".midi") {
            return true;
        }
    }
    return false;
}

void ArrangementView::filesDropped(const juce::StringArray& files, int x, int y) {
    const int row = yToVisibleRow(y);
    const double dropBeat = std::max(0.0, std::round(xToBeat(x)));
    const std::string targetId = (row >= 0 && row < static_cast<int>(visibleTrackOrder_.size())) ? visibleTrackOrder_[static_cast<size_t>(row)] : "";

    for (const auto& fPath : files) {
        insertFileAtBeat(juce::File(fPath), targetId, dropBeat);
    }
}

bool ArrangementView::isInterestedInDragSource(const SourceDetails& dragSourceDetails) {
    const auto desc = dragSourceDetails.description.toString();
    return desc.startsWith("file:") || desc.startsWith("plugin:") || desc.startsWith("rack:");
}

void ArrangementView::itemDropped(const SourceDetails& dragSourceDetails) {
    const auto desc = dragSourceDetails.description.toString();
    const int row = yToVisibleRow(dragSourceDetails.localPosition.y);
    const std::string targetId = (row >= 0 && row < static_cast<int>(visibleTrackOrder_.size())) ? visibleTrackOrder_[static_cast<size_t>(row)] : "";

    if (desc.startsWith("plugin:")) {
        const auto pluginId = desc.fromFirstOccurrenceOf("plugin:", false, false).toStdString();
        if (onBrowserPluginDroppedOnTrack && !pluginId.empty() && !targetId.empty()) {
            onBrowserPluginDroppedOnTrack(pluginId, targetId);
        }
        return;
    }
    if (desc.startsWith("rack:")) {
        const auto rackName = desc.fromFirstOccurrenceOf("rack:", false, false).toStdString();
        if (onFxRackDroppedOnTrack && !rackName.empty() && !targetId.empty()) {
            onFxRackDroppedOnTrack(rackName, targetId);
        }
        return;
    }
    if (!desc.startsWith("file:")) return;
    const juce::File file(desc.fromFirstOccurrenceOf("file:", false, false));
    const double dropBeat = std::max(0.0, std::round(xToBeat(dragSourceDetails.localPosition.x)));
    insertFileAtBeat(file, targetId, dropBeat);
}

void ArrangementView::addTrackOfType(TrackType type, bool withDrumRack) {
    trackDeleteArmed_ = false;
    if (onBeforeProjectEdit) onBeforeProjectEdit("Add Track");
    std::string newId;
    if (type == TrackType::Return) {
        newId = project_.addReturnTrack("Return").id;
    } else if (withDrumRack) {
        newId = project_.addDrumRackTrack("Drum Rack", "#D49A45").id;
    } else if (type == TrackType::Midi) {
        newId = project_.addTrack(TrackType::Midi, "MIDI Track", "#4E827F").id;
    } else {
        newId = project_.addTrack(TrackType::Audio, "Audio Track", "#B57845").id;
    }
    selectedTrackId_ = newId;
    selectedTrackIds_ = { newId };
    if (onAfterProjectEdit) onAfterProjectEdit("Add Track");
    rebuildFromProject();
    if (onTrackSelectionChanged) onTrackSelectionChanged(newId);
    if (withDrumRack && onOpenDrumSequencerForTrack) onOpenDrumSequencerForTrack(newId);
    if (onProjectMutated) onProjectMutated();
}

void ArrangementView::duplicateSelectedTrack() {
    trackDeleteArmed_ = false;
    const auto* src = project_.findTrackById(selectedTrackId_);
    if (!src || src->type == TrackType::Master) return;
    if (onBeforeProjectEdit) onBeforeProjectEdit("Duplicate Track");

    TrackModel copy = *src;
    const std::string oldTrackId = src->id;
    copy.id = ProjectModel::generateId("trk");
    copy.name += " (Copy)";
    for (auto& ac : copy.audioClips) ac.id = ProjectModel::generateId("aclip");
    for (auto& mc : copy.midiClips) mc.id = ProjectModel::generateId("mclip");

    std::unordered_map<std::string, std::string> idRemap;
    idRemap[oldTrackId] = copy.id;

    auto& host = audioEngine_.getPluginHost();
    const double sr = audioEngine_.getSampleRate();
    const int bs = audioEngine_.getBlockSize();

    auto clonePluginSlot = [&](PluginSlotModel& sl) {
        const std::string oldSlotId = sl.slotId;
        if (auto oldInst = host.getSlotInstance(oldSlotId)) {
            sl.stateBase64 = PluginHostManager::savePluginStateBase64(*oldInst);
        }
        sl.slotId = ProjectModel::generateId("plg");
        idRemap[oldSlotId] = sl.slotId;
        if (const auto* info = host.findPluginById(sl.pluginId)) {
            if (auto newInst = host.createPluginInstance(sl.slotId, *info, sr, bs)) {
                if (!sl.stateBase64.empty()) {
                    PluginHostManager::restorePluginStateBase64(*newInst, sl.stateBase64);
                }
            }
        }
    };

    for (auto& sl : copy.pluginSlots) {
        clonePluginSlot(sl);
    }
    for (auto& grp : copy.deviceGroups) {
        grp.id = ProjectModel::generateId("grp");
        for (auto& child : grp.childDevices) {
            clonePluginSlot(child);
        }
    }
    if (copy.drumRack.enabled) {
        for (auto& rfx : copy.drumRack.rackFxSlots) {
            clonePluginSlot(rfx);
        }
        for (auto& dr : copy.drumRack.slots) {
            dr.slotId = ProjectModel::generateId("drslot");
            for (auto& fx : dr.fxSlots) {
                clonePluginSlot(fx);
            }
            if (!dr.instrumentSlotId.empty() && !dr.instrumentPluginId.empty()) {
                const std::string oldDrInst = dr.instrumentSlotId;
                std::string drState;
                if (auto oldInst = host.getSlotInstance(oldDrInst)) {
                    drState = PluginHostManager::savePluginStateBase64(*oldInst);
                }
                dr.instrumentSlotId = ProjectModel::generateId("drinst");
                idRemap[oldDrInst] = dr.instrumentSlotId;
                if (const auto* info = host.findPluginById(dr.instrumentPluginId)) {
                    if (auto newInst = host.createPluginInstance(dr.instrumentSlotId, *info, sr, bs)) {
                        if (!drState.empty()) {
                            PluginHostManager::restorePluginStateBase64(*newInst, drState);
                        }
                    }
                }
            }
        }
    }
    for (auto& lane : copy.automationLanes) {
        lane.id = ProjectModel::generateId("auto");
        if (auto it = idRemap.find(lane.targetSlotId); it != idRemap.end()) {
            lane.targetSlotId = it->second;
        }
    }

    const std::string newId = copy.id;
    if (copy.type == TrackType::Return) project_.returns.push_back(std::move(copy));
    else project_.tracks.push_back(std::move(copy));
    selectedTrackId_ = newId;
    selectedTrackIds_ = { newId };
    if (onAfterProjectEdit) onAfterProjectEdit("Duplicate Track");
    rebuildFromProject();
    if (onTrackSelectionChanged) onTrackSelectionChanged(newId);
    if (onProjectMutated) onProjectMutated();
}

void ArrangementView::toggleGroupOrUngroupSelection() {
    trackDeleteArmed_ = false;
    if (selectedTrackIds_.empty() && !selectedTrackId_.empty()) {
        selectedTrackIds_.push_back(selectedTrackId_);
    }
    if (selectedTrackIds_.empty()) return;

    if (selectedTrackIds_.size() == 1) {
        if (const auto* t = project_.findTrackById(selectedTrackIds_.front()); t && t->type == TrackType::Group) {
            if (onBeforeProjectEdit) onBeforeProjectEdit("Ungroup Tracks");
            std::vector<std::string> removedSlots;
            project_.ungroupTrack(t->id, &removedSlots);
            for (const auto& sid : removedSlots) {
                audioEngine_.getPluginHost().removeSlotInstance(sid);
            }
            selectedTrackIds_.clear();
            selectedTrackId_.clear();
            if (!project_.tracks.empty()) {
                selectedTrackId_ = project_.tracks.front().id;
                selectedTrackIds_.push_back(selectedTrackId_);
            }
            if (onAfterProjectEdit) onAfterProjectEdit("Ungroup Tracks");
            rebuildFromProject();
            if (!selectedTrackId_.empty() && onTrackSelectionChanged) onTrackSelectionChanged(selectedTrackId_);
            if (onProjectMutated) onProjectMutated();
            return;
        }
    }

    if (onBeforeProjectEdit) onBeforeProjectEdit("Group Tracks");
    const std::string grpId = project_.groupTracks(selectedTrackIds_, "Group");
    if (!grpId.empty()) {
        selectedTrackId_ = grpId;
        selectedTrackIds_ = { grpId };
    }
    if (onAfterProjectEdit) onAfterProjectEdit("Group Tracks");
    rebuildFromProject();
    if (!grpId.empty() && onTrackSelectionChanged) onTrackSelectionChanged(grpId);
    if (onProjectMutated) onProjectMutated();
}

void ArrangementView::deleteTrackById(const std::string& trackId) {
    const auto* t = project_.findTrackById(trackId);
    if (!t || t->type == TrackType::Master) return;
    if (onBeforeProjectEdit) onBeforeProjectEdit("Delete Track");
    const auto removedSlots = project_.deleteTrackAndChildren(trackId);
    for (const auto& sid : removedSlots) {
        audioEngine_.getPluginHost().removeSlotInstance(sid);
    }
    selectedTrackIds_.clear();
    selectedTrackId_.clear();
    if (!project_.tracks.empty()) {
        selectedTrackId_ = project_.tracks.front().id;
        selectedTrackIds_.push_back(selectedTrackId_);
    }
    if (onAfterProjectEdit) onAfterProjectEdit("Delete Track");
    rebuildFromProject();
    if (onTrackSelectionChanged) onTrackSelectionChanged(selectedTrackId_);
    if (onProjectMutated) onProjectMutated();
}

void ArrangementView::toggleDrumRackOnTrack(const std::string& trackId) {
    auto* t = project_.findTrackById(trackId);
    if (!t || t->type != TrackType::Midi) return;
    const bool next = !t->drumRack.enabled;
    if (onBeforeProjectEdit) onBeforeProjectEdit(next ? "Enable Drum Rack" : "Disable Drum Rack");
    project_.enableDrumRackOnTrack(trackId, next);
    if (onAfterProjectEdit) onAfterProjectEdit(next ? "Enable Drum Rack" : "Disable Drum Rack");
    rebuildFromProject();
    if (next && onOpenDrumSequencerForTrack) onOpenDrumSequencerForTrack(trackId);
    if (onProjectMutated) onProjectMutated();
}

void ArrangementView::insertFileAtBeat(const juce::File& file, const std::string& targetTrackId, double dropBeat) {
    if (!file.existsAsFile()) return;
    if (onBeforeProjectEdit) onBeforeProjectEdit("Insert File");

    const auto ext = file.getFileExtension().toLowerCase();
    TrackModel* targetTrack = !targetTrackId.empty() ? project_.findTrackById(targetTrackId) : nullptr;

    if (ext == ".mid" || ext == ".midi") {
        if (!targetTrack || targetTrack->type != TrackType::Midi) {
            targetTrack = &project_.addTrack(TrackType::Midi, file.getFileNameWithoutExtension().toStdString(), "#4E827F");
        }
        juce::MidiFile midiFile;
        if (auto stream = file.createInputStream()) {
            if (midiFile.readFrom(*stream)) {
                midiFile.convertTimestampTicksToSeconds();
                MidiClip mc;
                mc.id = ProjectModel::generateId("mclip");
                mc.sourceId = "src_" + file.getFileNameWithoutExtension().toStdString();
                mc.name = file.getFileNameWithoutExtension().toStdString();
                mc.startBeat = dropBeat;
                mc.scaleAdherenceEnabled = targetTrack->scaleAwarenessEnabled;
                mc.sourceKey = project_.projectKey;
                mc.colorHex = targetTrack->colorHex;

                double maxBeat = 4.0;
                const double beatsPerSec = project_.bpm / 60.0;
                for (int tr = 0; tr < midiFile.getNumTracks(); ++tr) {
                    const auto* seq = midiFile.getTrack(tr);
                    if (!seq) continue;
                    for (int ev = 0; ev < seq->getNumEvents(); ++ev) {
                        const auto* holder = seq->getEventPointer(ev);
                        if (holder && holder->message.isNoteOn()) {
                            const double sb = holder->message.getTimeStamp() * beatsPerSec;
                            double len = 0.5;
                            if (holder->noteOffObject) {
                                len = std::max(0.125, (holder->noteOffObject->message.getTimeStamp() - holder->message.getTimeStamp()) * beatsPerSec);
                            }
                            mc.notes.push_back({ ProjectModel::generateId("n"), holder->message.getNoteNumber(), sb, len, holder->message.getFloatVelocity() });
                            maxBeat = std::max(maxBeat, sb + len);
                        }
                    }
                }
                mc.lengthBeats = std::ceil(maxBeat / 4.0) * 4.0;
                targetTrack->midiClips.push_back(std::move(mc));
            }
        }
    } else {
        if (targetTrack && targetTrack->type == TrackType::Midi) {
            // Audio file dropped onto a MIDI track -> auto-load angeldaw.quick_sampler
            targetTrack->drumRack.enabled = false;
            std::string quickSamplerSlotId;
            for (const auto& s : targetTrack->pluginSlots) {
                if (s.isInstrument && s.pluginId == "angeldaw.quick_sampler") {
                    quickSamplerSlotId = s.slotId;
                    break;
                }
            }
            if (quickSamplerSlotId.empty()) {
                for (auto it = targetTrack->pluginSlots.begin(); it != targetTrack->pluginSlots.end(); ) {
                    if (it->isInstrument) {
                        audioEngine_.getPluginHost().removeSlotInstance(it->slotId);
                        it = targetTrack->pluginSlots.erase(it);
                    } else {
                        ++it;
                    }
                }
                if (const auto* qsInfo = audioEngine_.getPluginHost().findPluginById("angeldaw.quick_sampler")) {
                    PluginSlotModel slot;
                    slot.slotId = ProjectModel::generateId("plg");
                    slot.pluginId = qsInfo->id;
                    slot.pluginName = qsInfo->name;
                    slot.formatName = qsInfo->format;
                    slot.isInstrument = true;
                    audioEngine_.getPluginHost().createPluginInstance(
                        slot.slotId, *qsInfo, audioEngine_.getSampleRate(), audioEngine_.getBlockSize());
                    quickSamplerSlotId = slot.slotId;
                    targetTrack->pluginSlots.insert(targetTrack->pluginSlots.begin(), std::move(slot));
                }
            }
            if (!quickSamplerSlotId.empty()) {
                if (auto inst = audioEngine_.getPluginHost().getSlotInstance(quickSamplerSlotId)) {
                    if (auto* qs = dynamic_cast<QuickSamplerDevice*>(inst.get())) {
                        qs->loadSampleFile(file);
                    }
                }
            }
            if (onAfterProjectEdit) onAfterProjectEdit("Insert File");
            scheduleRebuild();
            if (onProjectMutated) onProjectMutated();
            return;
        }
        if (!targetTrack || targetTrack->type != TrackType::Audio) {
            targetTrack = &project_.addTrack(TrackType::Audio, file.getFileNameWithoutExtension().toStdString(), "#B57845");
        }
        juce::AudioFormatManager afm;
        afm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader(afm.createReaderFor(file));

        AudioClip clip;
        clip.id = ProjectModel::generateId("aclip");
        clip.sourceId = "src_" + file.getFileNameWithoutExtension().toStdString();
        clip.name = file.getFileNameWithoutExtension().toStdString();
        clip.relativeFilePath = file.getFullPathName().toStdString();
        clip.startBeat = dropBeat;
        clip.warped = true;
        clip.looped = true;
        clip.warpMode = WarpMode::Complex;
        clip.scaleAdherenceEnabled = targetTrack->scaleAwarenessEnabled;
        clip.colorHex = targetTrack->colorHex;

        if (reader && reader->lengthInSamples > 0) {
            const int maxAnalyze = static_cast<int>(std::min<int64_t>(reader->lengthInSamples, static_cast<int64_t>(reader->sampleRate * 10.0)));
            juce::AudioBuffer<float> buf(static_cast<int>(reader->numChannels), maxAnalyze);
            reader->read(&buf, 0, maxAnalyze, 0, true, true);
            const std::string fname = file.getFileName().toStdString();
            const auto filenameBpm = WarpEngine::parseBpmFromFilename(fname);
            const double sec = static_cast<double>(reader->lengthInSamples) / reader->sampleRate;
            const bool isLikelyOneShot = !filenameBpm.has_value() && sec < 2.0;

            if (isLikelyOneShot) {
                clip.warped = false;
                clip.looped = false;
                clip.sourceBpm = project_.bpm;
                clip.detectedBpm = project_.bpm;
                clip.lengthBeats = std::max(0.25, (sec * project_.bpm) / 60.0);
            } else {
                clip.warped = true;
                clip.looped = true;
                clip.sourceBpm = WarpEngine::estimateBpm(buf, reader->sampleRate, filenameBpm);
                clip.detectedBpm = clip.sourceBpm;
                clip.warpMarkers = WarpEngine::detectTransients(buf, reader->sampleRate, clip.sourceBpm);
                const double rawBeats = (sec * clip.sourceBpm) / 60.0;
                clip.lengthBeats = std::max(0.25, std::round(rawBeats * 4.0) / 4.0);
            }

            if (const auto filenameKey = ScaleEngine::parseKeyFromFilename(fname)) {
                clip.detectedKey = *filenameKey;
            } else {
                const auto keyRes = ScaleEngine::detectKeyFromAudioWithConfidence(buf, reader->sampleRate);
                clip.detectedKey = keyRes.key;
                if (!keyRes.isTonal) {
                    clip.scaleAdherenceEnabled = false;
                }
            }

            if (clip.scaleAdherenceEnabled) {
                clip.pitchSemitones = ScaleEngine::shortestSemitoneDelta(clip.detectedKey.root, project_.projectKey.root);
            }
        }
        const std::string droppedId = clip.id;
        targetTrack->audioClips.push_back(std::move(clip));
        project_.resolveTrackClipOverlaps(*targetTrack, droppedId);
    }

    if (onAfterProjectEdit) onAfterProjectEdit("Insert File");
    scheduleRebuild();
    if (onProjectMutated) onProjectMutated();
}

} // namespace angeldaw
