#include "AgentBridge.h"
#include "../audio/native/NativeDeviceRegistry.h"
#include "../audio/native/devices/AngelBassDevice.h"
#include "../audio/native/devices/AngelSynthDevice.h"
#include "../model/FxRackModel.h"
#include "../model/ProjectSerializer.h"

#include <future>
#include <sstream>
#include <juce_events/juce_events.h>
#include <nlohmann/json.hpp>

namespace angeldaw {

using json = nlohmann::json;

AgentBridge::AgentBridge(ProjectModel& project,
                         AudioEngine& audioEngine,
                         std::function<void()> onProjectMutated)
    : project_(project),
      audioEngine_(audioEngine),
      onProjectMutated_(std::move(onProjectMutated)) {}

AgentBridge::~AgentBridge() {
    stop();
}

bool AgentBridge::start(int port) {
    if (running_.load(std::memory_order_acquire)) return true;
    port_ = port;
    serverSocket_ = std::make_unique<juce::StreamingSocket>();
    if (!serverSocket_->createListener(port_, "127.0.0.1")) {
        serverSocket_.reset();
        return false;
    }
    running_.store(true, std::memory_order_release);
    serverThread_ = std::thread([this]() { serverLoop(); });
    return true;
}

void AgentBridge::stop() {
    if (!running_.exchange(false, std::memory_order_acq_rel)) return;
    if (serverSocket_) {
        serverSocket_->close();
    }
    if (serverThread_.joinable()) {
        serverThread_.join();
    }
    serverSocket_.reset();
}

void AgentBridge::serverLoop() {
    while (running_.load(std::memory_order_acquire)) {
        if (!serverSocket_) break;
        if (serverSocket_->waitUntilReady(true, 150) <= 0) continue;

        std::unique_ptr<juce::StreamingSocket> client(serverSocket_->waitForNextConnection());
        if (!client) continue;

        // Read HTTP request (headers + optional body)
        std::string raw;
        char buf[4096];
        int contentLength = -1;
        size_t headerEnd = std::string::npos;

        for (int tries = 0; tries < 20 && client->waitUntilReady(true, 200) > 0; ++tries) {
            const int n = client->read(buf, sizeof(buf), false);
            if (n <= 0) break;
            raw.append(buf, static_cast<size_t>(n));
            if (headerEnd == std::string::npos) {
                headerEnd = raw.find("\r\n\r\n");
                if (headerEnd != std::string::npos) {
                    const std::string hdrs = raw.substr(0, headerEnd);
                    std::istringstream iss(hdrs);
                    std::string line;
                    while (std::getline(iss, line)) {
                        if (line.rfind("Content-Length:", 0) == 0 || line.rfind("content-length:", 0) == 0) {
                            try { contentLength = std::stoi(line.substr(15)); } catch (...) {}
                        }
                    }
                }
            }
            if (headerEnd != std::string::npos) {
                const size_t bodyHave = raw.size() - (headerEnd + 4);
                if (contentLength <= 0 || static_cast<int>(bodyHave) >= contentLength) break;
            }
        }

        if (raw.empty()) continue;

        std::string method, path, body;
        {
            std::istringstream iss(raw);
            iss >> method >> path;
            if (headerEnd != std::string::npos && headerEnd + 4 <= raw.size()) {
                body = raw.substr(headerEnd + 4);
            }
        }

        int statusCode = 200;
        std::string respJson;
        try {
            respJson = handleRequest(method, path, body, statusCode);
        } catch (const std::exception& e) {
            statusCode = 400;
            respJson = json({{"error", e.what()}}).dump();
        }

        const char* statusText = (statusCode == 200) ? "OK" : (statusCode == 404 ? "Not Found" : "Bad Request");
        std::ostringstream oss;
        oss << "HTTP/1.1 " << statusCode << " " << statusText << "\r\n"
            << "Content-Type: application/json\r\n"
            << "Content-Length: " << respJson.size() << "\r\n"
            << "Connection: close\r\n\r\n"
            << respJson;
        const std::string resp = oss.str();
        client->write(resp.data(), static_cast<int>(resp.size()));
        client->close();
    }
}

std::string AgentBridge::handleRequest(const std::string& method,
                                       const std::string& path,
                                       const std::string& body,
                                       int& outStatusCode) {
    if (method == "GET" && path == "/api/racks") {
        const auto racks = FxRackLibrary::loadAllRacks();
        json arr = json::array();
        for (const auto& r : racks) {
            arr.push_back({{"name", r.name}, {"category", r.category}, {"slotCount", r.slots.size()}});
        }
        return json({{"racks", arr}}).dump();
    }

    if (method == "GET" && path == "/api/devices") {
        json arr = json::array();
        for (const auto& d : NativeDeviceRegistry::getAllDescriptors()) {
            arr.push_back({
                {"id", d.id},
                {"name", d.displayName},
                {"category", d.category},
                {"isInstrument", d.isInstrument}
            });
        }
        return json({{"devices", arr}}).dump();
    }

    // Marshal project/engine read & write safely onto the JUCE message thread
    auto prom = std::make_shared<std::promise<std::pair<int, std::string>>>();
    auto fut = prom->get_future();

    juce::MessageManager::callAsync([this, method, path, body, prom]() {
        try {
            if (method == "GET" && path == "/api/state") {
                json tracksJson = json::array();
                for (const auto& t : project_.tracks) {
                    json slotsJson = json::array();
                    for (const auto& s : t.pluginSlots) {
                        slotsJson.push_back({
                            {"slotId", s.slotId},
                            {"pluginId", s.pluginId},
                            {"pluginName", s.pluginName},
                            {"bypassed", s.bypassed}
                        });
                    }
                    tracksJson.push_back({
                        {"id", t.id},
                        {"name", t.name},
                        {"type", t.type == TrackType::Midi ? "midi" : (t.type == TrackType::Audio ? "audio" : "group")},
                        {"volumeDb", t.volumeDb},
                        {"pan", t.pan},
                        {"muted", t.mute},
                        {"solo", t.solo},
                        {"midiClipCount", t.midiClips.size()},
                        {"audioClipCount", t.audioClips.size()},
                        {"fxSlots", slotsJson}
                    });
                }
                json res = {
                    {"projectName", project_.projectName},
                    {"bpm", project_.bpm},
                    {"key", ScaleEngine::keyToString(project_.projectKey)},
                    {"playing", audioEngine_.getTransport().isPlaying()},
                    {"playheadBeat", audioEngine_.getTransport().getPlayheadBeats()},
                    {"tracks", tracksJson}
                };
                prom->set_value({200, res.dump()});
                return;
            }

            if (method == "POST" && path == "/api/transport") {
                const auto j = body.empty() ? json::object() : json::parse(body);
                if (j.contains("bpm")) {
                    project_.bpm = std::clamp(j["bpm"].get<double>(), 20.0, 400.0);
                    audioEngine_.getTransport().setBpm(project_.bpm);
                }
                if (j.contains("playheadBeat")) {
                    audioEngine_.getTransport().setPlayheadBeats(j["playheadBeat"].get<double>());
                }
                if (j.contains("loopEnabled")) {
                    project_.loopEnabled = j["loopEnabled"].get<bool>();
                    if (j.contains("loopStartBeat")) project_.loopStartBeat = j["loopStartBeat"].get<double>();
                    if (j.contains("loopLengthBeats")) project_.loopLengthBeats = j["loopLengthBeats"].get<double>();
                    audioEngine_.getTransport().setLoopRegion(project_.loopStartBeat, project_.loopLengthBeats, project_.loopEnabled);
                }
                if (j.contains("action")) {
                    const auto act = j["action"].get<std::string>();
                    if (act == "play") audioEngine_.getTransport().play();
                    else if (act == "pause") audioEngine_.getTransport().pause();
                    else if (act == "stop") audioEngine_.getTransport().stopAndReturnToLastStart();
                }
                if (onProjectMutated_) onProjectMutated_();
                prom->set_value({200, json({{"ok", true}, {"bpm", project_.bpm}}).dump()});
                return;
            }

            if (method == "POST" && path == "/api/track") {
                const auto j = json::parse(body);
                const std::string typeStr = j.value("type", "midi");
                TrackType tt = TrackType::Midi;
                if (typeStr == "audio") tt = TrackType::Audio;
                else if (typeStr == "group") tt = TrackType::Group;
                const std::string name = j.value("name", "AI Track");
                const std::string color = j.value("colorHex", "#4FB3B8");
                auto& t = project_.addTrack(tt, name, color);
                if (j.contains("volumeDb")) t.volumeDb = j["volumeDb"].get<float>();
                if (j.contains("pan")) t.pan = j["pan"].get<float>();
                if (onProjectMutated_) onProjectMutated_();
                prom->set_value({200, json({{"ok", true}, {"trackId", t.id}, {"name", t.name}}).dump()});
                return;
            }

            if (method == "POST" && path == "/api/device") {
                const auto j = json::parse(body);
                const std::string trackId = j.value("trackId", "");
                const std::string deviceId = j.value("deviceId", "");
                auto* t = project_.findTrackById(trackId);
                const auto* desc = NativeDeviceRegistry::findDescriptor(deviceId);
                if (!t || !desc) {
                    prom->set_value({404, json({{"error", "Track or deviceId not found"}}).dump()});
                    return;
                }
                PluginSlotModel slot;
                slot.slotId = ProjectModel::generateId("slot");
                slot.pluginId = desc->id;
                slot.pluginName = desc->displayName;
                slot.formatName = "Native";
                if (desc->isInstrument) {
                    t->pluginSlots.insert(t->pluginSlots.begin(), slot);
                } else {
                    t->pluginSlots.push_back(slot);
                }
                if (onProjectMutated_) onProjectMutated_();
                prom->set_value({200, json({{"ok", true}, {"slotId", slot.slotId}, {"device", desc->displayName}}).dump()});
                return;
            }

            if (method == "POST" && path == "/api/midi") {
                const auto j = json::parse(body);
                const std::string trackId = j.value("trackId", "");
                auto* t = project_.findTrackById(trackId);
                if (!t || t->type != TrackType::Midi) {
                    prom->set_value({404, json({{"error", "MIDI track not found"}}).dump()});
                    return;
                }
                MidiClip mc;
                mc.id = ProjectModel::generateId("mclip");
                mc.name = j.value("name", "AI Pattern");
                mc.startBeat = j.value("startBeat", 0.0);
                mc.lengthBeats = std::max(0.25, j.value("lengthBeats", 8.0));
                mc.loopLengthBeats = mc.lengthBeats;
                if (j.contains("notes") && j["notes"].is_array()) {
                    for (const auto& nj : j["notes"]) {
                        MidiNote n;
                        n.id = ProjectModel::generateId("note");
                        n.pitch = std::clamp(nj.value("pitch", 60), 0, 127);
                        n.startBeat = std::max(0.0, nj.value("startBeat", 0.0));
                        n.lengthBeats = std::max(0.0625, nj.value("lengthBeats", 0.5));
                        n.velocity = std::clamp(nj.value("velocity", 0.85f), 0.01f, 1.0f);
                        n.slide = nj.value("slide", false);
                        mc.notes.push_back(n);
                    }
                }
                const std::string clipId = mc.id;
                t->midiClips.push_back(mc);
                if (j.value("resolveOverlaps", true)) {
                    project_.resolveTrackClipOverlaps(*t, clipId);
                }
                if (onProjectMutated_) onProjectMutated_();
                prom->set_value({200, json({{"ok", true}, {"clipId", clipId}, {"noteCount", mc.notes.size()}}).dump()});
                return;
            }

            if (method == "POST" && path == "/api/rack") {
                const auto j = json::parse(body);
                const std::string trackId = j.value("trackId", "");
                const std::string rackName = j.value("rackName", "");
                auto* t = project_.findTrackById(trackId);
                if (!t) {
                    prom->set_value({404, json({{"error", "Track not found"}}).dump()});
                    return;
                }
                const auto racks = FxRackLibrary::loadAllRacks();
                const FxRackPreset* match = nullptr;
                for (const auto& r : racks) {
                    if (r.name == rackName) { match = &r; break; }
                }
                if (!match) {
                    prom->set_value({404, json({{"error", "Rack not found"}}).dump()});
                    return;
                }
                for (auto s : match->slots) {
                    s.slotId = ProjectModel::generateId("slot");
                    t->pluginSlots.push_back(std::move(s));
                }
                t->utility = match->utility;
                if (onProjectMutated_) onProjectMutated_();
                prom->set_value({200, json({{"ok", true}, {"rack", match->name}, {"slotsAdded", match->slots.size()}}).dump()});
                return;
            }

            if (method == "POST" && path == "/api/save") {
                const auto j = json::parse(body);
                const std::string folder = j.value("folder", "");
                if (folder.empty()) {
                    prom->set_value({400, json({{"error", "Missing folder path"}}).dump()});
                    return;
                }
                const bool collect = j.value("collectAll", true);
                const bool ok = collect
                    ? ProjectSerializer::collectAllAndSave(project_, folder)
                    : ProjectSerializer::saveProject(project_, folder);
                prom->set_value({ok ? 200 : 500, json({{"ok", ok}, {"folder", folder}}).dump()});
                return;
            }

            prom->set_value({404, json({{"error", "Unknown endpoint"}}).dump()});
        } catch (const std::exception& e) {
            prom->set_value({400, json({{"error", e.what()}}).dump()});
        }
    });

    auto res = fut.get();
    outStatusCode = res.first;
    return res.second;
}

} // namespace angeldaw
