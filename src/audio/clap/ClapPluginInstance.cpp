#include "ClapPluginInstance.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace angeldaw {

// =============================================================================
// ClapParameter (bridges clap_param_info_t <-> juce::RangedAudioParameter)
// =============================================================================
class ClapPluginInstance::ClapParameter : public juce::RangedAudioParameter {
public:
    ClapParameter(ClapPluginInstance& owner, const clap_param_info_t& info)
        : juce::RangedAudioParameter(
              juce::ParameterID{ juce::String(info.id), 1 },
              juce::String::fromUTF8(info.name)),
          owner_(owner),
          paramId_(info.id),
          range_(static_cast<float>(info.min_value),
                 static_cast<float>(std::max(info.min_value + 1.0e-5, info.max_value)),
                 (info.flags & CLAP_PARAM_IS_STEPPED) ? 1.0f : 0.0f),
          defaultNorm_(range_.convertTo0to1(static_cast<float>(info.default_value))) {
        currentNorm_.store(defaultNorm_, std::memory_order_relaxed);
    }

    const juce::NormalisableRange<float>& getNormalisableRange() const override { return range_; }
    float getValue() const override { return currentNorm_.load(std::memory_order_relaxed); }
    void setValue(float newValue) override {
        const float clamped = std::clamp(newValue, 0.0f, 1.0f);
        currentNorm_.store(clamped, std::memory_order_relaxed);
        owner_.enqueueParamEditFromUi(paramId_, static_cast<double>(range_.convertFrom0to1(clamped)));
    }
    float getDefaultValue() const override { return defaultNorm_; }
    juce::String getText(float norm, int maxLen) const override {
        return juce::String(range_.convertFrom0to1(norm), 2).substring(0, maxLen);
    }
    float getValueForText(const juce::String& text) const override {
        return range_.convertTo0to1(text.getFloatValue());
    }

    clap_id getClapParamId() const noexcept { return paramId_; }

private:
    ClapPluginInstance& owner_;
    clap_id paramId_ = 0;
    juce::NormalisableRange<float> range_;
    float defaultNorm_ = 0.0f;
    std::atomic<float> currentNorm_{ 0.0f };
};

// =============================================================================
// ClapPluginEditor (embeds CLAP_EXT_GUI or provides generic param fallback)
// =============================================================================
class ClapPluginEditor : public juce::AudioProcessorEditor {
public:
    explicit ClapPluginEditor(ClapPluginInstance& owner)
        : juce::AudioProcessorEditor(owner), owner_(owner) {
        const auto* gui = owner_.getClapGui();
        const auto* plug = owner_.getClapPlugin();

#if JUCE_WINDOWS
        const char* api = CLAP_WINDOW_API_WIN32;
#elif JUCE_LINUX
        const char* api = CLAP_WINDOW_API_X11;
#else
        const char* api = nullptr;
#endif
        if (gui && plug && api && gui->is_api_supported && gui->is_api_supported(plug, api, false)) {
            if (gui->create && gui->create(plug, api, false)) {
                guiCreated_ = true;
                uint32_t w = 640, h = 420;
                if (gui->get_size) gui->get_size(plug, &w, &h);
                setSize(static_cast<int>(std::clamp(w, 260u, 1800u)),
                        static_cast<int>(std::clamp(h, 160u, 1200u)));
                addAndMakeVisible(nativeHost_);
                return;
            }
        }
        // Fallback generic editor
        generic_ = std::make_unique<juce::GenericAudioProcessorEditor>(owner);
        addAndMakeVisible(*generic_);
        setSize(480, 320);
    }

    ~ClapPluginEditor() override {
        if (guiCreated_) {
            const auto* gui = owner_.getClapGui();
            const auto* plug = owner_.getClapPlugin();
            if (gui && plug) {
                if (gui->hide) gui->hide(plug);
                if (gui->destroy) gui->destroy(plug);
            }
        }
    }

    void parentHierarchyChanged() override {
        if (!guiCreated_ || attached_) return;
        if (auto* peer = getPeer()) {
            const auto* gui = owner_.getClapGui();
            const auto* plug = owner_.getClapPlugin();
            if (gui && plug && gui->set_parent) {
                clap_window_t win{};
#if JUCE_WINDOWS
                win.api = CLAP_WINDOW_API_WIN32;
                win.win32 = peer->getNativeHandle();
#elif JUCE_LINUX
                win.api = CLAP_WINDOW_API_X11;
                win.x11 = reinterpret_cast<clap_xwnd>(peer->getNativeHandle());
#endif
                if (gui->set_parent(plug, &win)) {
                    attached_ = true;
                    if (gui->show) gui->show(plug);
                }
            }
        }
    }

    void resized() override {
        if (generic_) generic_->setBounds(getLocalBounds());
        if (guiCreated_) {
            nativeHost_.setBounds(getLocalBounds());
            const auto* gui = owner_.getClapGui();
            const auto* plug = owner_.getClapPlugin();
            if (gui && plug && gui->set_size) {
                gui->set_size(plug, static_cast<uint32_t>(getWidth()), static_cast<uint32_t>(getHeight()));
            }
        }
    }

private:
    ClapPluginInstance& owner_;
    juce::Component nativeHost_;
    std::unique_ptr<juce::GenericAudioProcessorEditor> generic_;
    bool guiCreated_ = false;
    bool attached_ = false;
};

// =============================================================================
// ClapPluginInstance
// =============================================================================
ClapPluginInstance::ClapPluginInstance()
    : juce::AudioPluginInstance(
          BusesProperties()
              .withInput("Input", juce::AudioChannelSet::stereo(), true)
              .withOutput("Output", juce::AudioChannelSet::stereo(), true)) {
    noteEventPool_.reserve(kMaxEvents);
    midiEventPool_.reserve(kMaxEvents);
    paramEventPool_.reserve(kMaxEvents);
    inEventPtrs_.reserve(kMaxEvents * 2);
    audioInPtrs_.resize(8, nullptr);
    audioOutPtrs_.resize(8, nullptr);

    host_.clap_version = CLAP_VERSION;
    host_.host_data = this;
    host_.name = "AngelDaw";
    host_.vendor = "AngelDaw Audio";
    host_.url = "https://angeldaw.audio";
    host_.version = "1.0.0-rc1";
    host_.get_extension = &ClapPluginInstance::hostGetExtension;
    host_.request_restart = &ClapPluginInstance::hostRequestRestart;
    host_.request_process = &ClapPluginInstance::hostRequestProcess;
    host_.request_callback = &ClapPluginInstance::hostRequestCallback;
}

ClapPluginInstance::~ClapPluginInstance() {
    aliveFlag_.store(false, std::memory_order_release);
    if (plugin_) {
        if (isProcessing_ && plugin_->stop_processing) plugin_->stop_processing(plugin_);
        if (isActivated_ && plugin_->deactivate) plugin_->deactivate(plugin_);
        if (plugin_->destroy) plugin_->destroy(plugin_);
        plugin_ = nullptr;
    }
    if (entry_ && entry_->deinit) {
        entry_->deinit();
        entry_ = nullptr;
    }
}

const void* CLAP_ABI ClapPluginInstance::hostGetExtension(const clap_host_t*, const char*) {
    return nullptr;
}

void CLAP_ABI ClapPluginInstance::hostRequestRestart(const clap_host_t*) {}
void CLAP_ABI ClapPluginInstance::hostRequestProcess(const clap_host_t*) {}

void CLAP_ABI ClapPluginInstance::hostRequestCallback(const clap_host_t* host) {
    if (!host || !host->host_data) return;
    auto* self = static_cast<ClapPluginInstance*>(host->host_data);
    if (!self->aliveFlag_.load(std::memory_order_acquire)) return;
    juce::MessageManager::callAsync([self]() {
        if (self->aliveFlag_.load(std::memory_order_acquire) && self->plugin_ && self->plugin_->on_main_thread) {
            self->plugin_->on_main_thread(self->plugin_);
        }
    });
}

std::shared_ptr<ClapPluginInstance> ClapPluginInstance::createFromFile(const std::string& filePath,
                                                                       const std::string& clapPluginId) {
    auto inst = std::shared_ptr<ClapPluginInstance>(new ClapPluginInstance());
    inst->filePath_ = filePath;

    if (!inst->library_.open(filePath)) return nullptr;
    inst->entry_ = static_cast<const clap_plugin_entry_t*>(inst->library_.getFunction("clap_entry"));
    if (!inst->entry_ || !inst->entry_->init || !inst->entry_->init(filePath.c_str())) {
        inst->entry_ = nullptr;
        return nullptr;
    }

    auto* factory = static_cast<const clap_plugin_factory_t*>(
        inst->entry_->get_factory ? inst->entry_->get_factory(CLAP_PLUGIN_FACTORY_ID) : nullptr);
    if (!factory || !factory->get_plugin_count || !factory->create_plugin) return nullptr;

    const uint32_t count = factory->get_plugin_count(factory);
    if (count == 0) return nullptr;

    std::string targetId = clapPluginId;
    if (targetId.rfind("clap:", 0) == 0) targetId = targetId.substr(5);

    const clap_plugin_descriptor_t* chosenDesc = nullptr;
    for (uint32_t i = 0; i < count; ++i) {
        const auto* d = factory->get_plugin_descriptor(factory, i);
        if (!d) continue;
        if (targetId.empty() || (d->id && targetId == d->id)) {
            chosenDesc = d;
            break;
        }
    }
    if (!chosenDesc) chosenDesc = factory->get_plugin_descriptor(factory, 0);
    if (!chosenDesc || !chosenDesc->id) return nullptr;

    inst->clapId_ = chosenDesc->id;
    inst->pluginName_ = chosenDesc->name ? juce::String::fromUTF8(chosenDesc->name) : "CLAP Plugin";
    inst->vendorName_ = chosenDesc->vendor ? juce::String::fromUTF8(chosenDesc->vendor) : "CLAP";
    inst->versionStr_ = chosenDesc->version ? juce::String::fromUTF8(chosenDesc->version) : "1.0.0";
    if (chosenDesc->features) {
        for (const char* const* f = chosenDesc->features; *f != nullptr; ++f) {
            if (std::string(*f) == CLAP_PLUGIN_FEATURE_INSTRUMENT) {
                inst->isInstrument_ = true;
                inst->acceptsMidi_ = true;
            }
        }
    }

    inst->plugin_ = factory->create_plugin(factory, &inst->host_, chosenDesc->id);
    if (!inst->plugin_ || !inst->plugin_->init || !inst->plugin_->init(inst->plugin_)) {
        inst->plugin_ = nullptr;
        return nullptr;
    }

    inst->queryExtensionsAndParams();
    return inst;
}

void ClapPluginInstance::queryExtensionsAndParams() {
    if (!plugin_ || !plugin_->get_extension) return;

    extAudioPorts_ = static_cast<const clap_plugin_audio_ports_t*>(plugin_->get_extension(plugin_, CLAP_EXT_AUDIO_PORTS));
    extNotePorts_ = static_cast<const clap_plugin_note_ports_t*>(plugin_->get_extension(plugin_, CLAP_EXT_NOTE_PORTS));
    extParams_ = static_cast<const clap_plugin_params_t*>(plugin_->get_extension(plugin_, CLAP_EXT_PARAMS));
    extState_ = static_cast<const clap_plugin_state_t*>(plugin_->get_extension(plugin_, CLAP_EXT_STATE));
    extLatency_ = static_cast<const clap_plugin_latency_t*>(plugin_->get_extension(plugin_, CLAP_EXT_LATENCY));
    extTail_ = static_cast<const clap_plugin_tail_t*>(plugin_->get_extension(plugin_, CLAP_EXT_TAIL));
    extGui_ = static_cast<const clap_plugin_gui_t*>(plugin_->get_extension(plugin_, CLAP_EXT_GUI));

    if (extNotePorts_ && extNotePorts_->count) {
        acceptsMidi_ = acceptsMidi_ || (extNotePorts_->count(plugin_, true) > 0);
    }

    if (extGui_) hasGui_ = true;

    if (extParams_ && extParams_->count && extParams_->get_info) {
        const uint32_t n = std::min<uint32_t>(256u, extParams_->count(plugin_));
        for (uint32_t i = 0; i < n; ++i) {
            clap_param_info_t info{};
            if (extParams_->get_info(plugin_, i, &info)) {
                addHostedParameter(std::make_unique<ClapParameter>(*this, info));
            }
        }
    }
}

void ClapPluginInstance::enqueueParamEditFromUi(clap_id paramId, double plainValue) noexcept {
    const int w = paramWriteIdx_.load(std::memory_order_relaxed);
    const int next = (w + 1) % kParamRingSize;
    if (next != paramReadIdx_.load(std::memory_order_acquire)) {
        paramRing_[static_cast<size_t>(w)] = { paramId, plainValue };
        paramWriteIdx_.store(next, std::memory_order_release);
    }
}

void ClapPluginInstance::fillInPluginDescription(juce::PluginDescription& desc) const {
    desc.name = pluginName_;
    desc.descriptiveName = pluginName_;
    desc.pluginFormatName = "CLAP";
    desc.manufacturerName = vendorName_;
    desc.version = versionStr_;
    desc.fileOrIdentifier = juce::String(filePath_);
    desc.uniqueId = static_cast<int>(std::hash<std::string>{}(clapId_) & 0x7fffffff);
    desc.isInstrument = isInstrument_;
    desc.numInputChannels = isInstrument_ ? 0 : 2;
    desc.numOutputChannels = 2;
}

bool ClapPluginInstance::isBusesLayoutSupported(const BusesLayout& layouts) const {
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void ClapPluginInstance::prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock) {
    if (!plugin_) return;
    if (isProcessing_ && plugin_->stop_processing) {
        plugin_->stop_processing(plugin_);
        isProcessing_ = false;
    }
    if (isActivated_ && plugin_->deactivate) {
        plugin_->deactivate(plugin_);
        isActivated_ = false;
    }

    const uint32_t maxFrames = static_cast<uint32_t>(std::max(16, maximumExpectedSamplesPerBlock));
    if (plugin_->activate && plugin_->activate(plugin_, sampleRate, 1, maxFrames)) {
        isActivated_ = true;
        if (plugin_->start_processing) {
            isProcessing_ = plugin_->start_processing(plugin_);
        }
    }

    if (extLatency_ && extLatency_->get) {
        setLatencySamples(static_cast<int>(extLatency_->get(plugin_)));
    }
    if (extTail_ && extTail_->get && sampleRate > 0.0) {
        tailSeconds_ = static_cast<double>(extTail_->get(plugin_)) / sampleRate;
    }
}

void ClapPluginInstance::releaseResources() {
    if (!plugin_) return;
    if (isProcessing_ && plugin_->stop_processing) {
        plugin_->stop_processing(plugin_);
        isProcessing_ = false;
    }
    if (isActivated_ && plugin_->deactivate) {
        plugin_->deactivate(plugin_);
        isActivated_ = false;
    }
}

void ClapPluginInstance::translateMidiToClapEvents(const juce::MidiBuffer& midi,
                                                   std::vector<clap_event_note_t>& outNotes,
                                                   std::vector<clap_event_midi_t>& outMidi,
                                                   std::vector<const clap_event_header_t*>& outSortedPtrs) noexcept {
    outNotes.clear();
    outMidi.clear();
    outSortedPtrs.clear();

    for (const auto meta : midi) {
        const auto msg = meta.getMessage();
        const uint32_t sampleOff = static_cast<uint32_t>(std::max(0, meta.samplePosition));
        const int ch = std::clamp(msg.getChannel() - 1, 0, 15);

        if ((msg.isNoteOn() || msg.isNoteOff()) && static_cast<int>(outNotes.size()) < kMaxEvents) {
            clap_event_note_t ev{};
            ev.header.size = sizeof(clap_event_note_t);
            ev.header.time = sampleOff;
            ev.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
            ev.header.type = msg.isNoteOn() ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF;
            ev.header.flags = 0;
            ev.note_id = -1;
            ev.port_index = 0;
            ev.channel = static_cast<int16_t>(ch);
            ev.key = static_cast<int16_t>(msg.getNoteNumber());
            ev.velocity = msg.isNoteOn() ? static_cast<double>(msg.getFloatVelocity()) : 0.0;
            outNotes.push_back(ev);
        } else if (msg.getRawDataSize() >= 1 && msg.getRawDataSize() <= 3 && static_cast<int>(outMidi.size()) < kMaxEvents) {
            clap_event_midi_t ev{};
            ev.header.size = sizeof(clap_event_midi_t);
            ev.header.time = sampleOff;
            ev.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
            ev.header.type = CLAP_EVENT_MIDI;
            ev.header.flags = 0;
            ev.port_index = 0;
            const auto* raw = msg.getRawData();
            ev.data[0] = raw[0];
            ev.data[1] = (msg.getRawDataSize() > 1) ? raw[1] : 0;
            ev.data[2] = (msg.getRawDataSize() > 2) ? raw[2] : 0;
            outMidi.push_back(ev);
        }
    }

    for (const auto& n : outNotes) outSortedPtrs.push_back(&n.header);
    for (const auto& m : outMidi) outSortedPtrs.push_back(&m.header);
    std::sort(outSortedPtrs.begin(), outSortedPtrs.end(),
              [](const clap_event_header_t* a, const clap_event_header_t* b) { return a->time < b->time; });
}

void ClapPluginInstance::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) {
    juce::ScopedNoDenormals noDenormals;
    if (!plugin_ || !isActivated_ || !plugin_->process) return;

    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0) return;

    translateMidiToClapEvents(midiMessages, noteEventPool_, midiEventPool_, inEventPtrs_);

    // Drain UI parameter edits lock-free
    paramEventPool_.clear();
    int r = paramReadIdx_.load(std::memory_order_relaxed);
    const int w = paramWriteIdx_.load(std::memory_order_acquire);
    while (r != w && static_cast<int>(paramEventPool_.size()) < kMaxEvents) {
        const auto& pe = paramRing_[static_cast<size_t>(r)];
        clap_event_param_value_t ev{};
        ev.header.size = sizeof(clap_event_param_value_t);
        ev.header.time = 0;
        ev.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
        ev.header.type = CLAP_EVENT_PARAM_VALUE;
        ev.param_id = pe.paramId;
        ev.value = pe.value;
        paramEventPool_.push_back(ev);
        r = (r + 1) % kParamRingSize;
    }
    paramReadIdx_.store(r, std::memory_order_release);
    for (const auto& pe : paramEventPool_) {
        inEventPtrs_.push_back(&pe.header);
    }

    const int chCount = std::min(buffer.getNumChannels(), 2);
    for (int ch = 0; ch < chCount; ++ch) {
        audioInPtrs_[static_cast<size_t>(ch)] = buffer.getWritePointer(ch);
        audioOutPtrs_[static_cast<size_t>(ch)] = buffer.getWritePointer(ch);
    }

    clap_audio_buffer_t inBuf{};
    inBuf.data32 = audioInPtrs_.data();
    inBuf.channel_count = static_cast<uint32_t>(chCount);

    clap_audio_buffer_t outBuf{};
    outBuf.data32 = audioOutPtrs_.data();
    outBuf.channel_count = static_cast<uint32_t>(chCount);

    struct EventCtx {
        const std::vector<const clap_event_header_t*>* ptrs;
    } inCtx{ &inEventPtrs_ };

    clap_input_events_t inEvents{};
    inEvents.ctx = &inCtx;
    inEvents.size = [](const clap_input_events_t* list) -> uint32_t {
        return static_cast<uint32_t>(static_cast<const EventCtx*>(list->ctx)->ptrs->size());
    };
    inEvents.get = [](const clap_input_events_t* list, uint32_t idx) -> const clap_event_header_t* {
        const auto& v = *static_cast<const EventCtx*>(list->ctx)->ptrs;
        return (idx < v.size()) ? v[idx] : nullptr;
    };

    clap_output_events_t outEvents{};
    outEvents.ctx = nullptr;
    outEvents.try_push = [](const clap_output_events_t*, const clap_event_header_t*) -> bool { return true; };

    clap_process_t proc{};
    proc.steady_time = -1;
    proc.frames_count = static_cast<uint32_t>(numSamples);
    proc.audio_inputs = isInstrument_ ? nullptr : &inBuf;
    proc.audio_inputs_count = isInstrument_ ? 0u : 1u;
    proc.audio_outputs = &outBuf;
    proc.audio_outputs_count = 1u;
    proc.in_events = &inEvents;
    proc.out_events = &outEvents;

    plugin_->process(plugin_, &proc);
}

juce::AudioProcessorEditor* ClapPluginInstance::createEditor() {
    return new ClapPluginEditor(*this);
}

void ClapPluginInstance::getStateInformation(juce::MemoryBlock& destData) {
    if (!plugin_ || !extState_ || !extState_->save) return;
    clap_ostream_t stream{};
    stream.ctx = &destData;
    stream.write = [](const clap_ostream_t* s, const void* buffer, uint64_t size) -> int64_t {
        auto* mb = static_cast<juce::MemoryBlock*>(s->ctx);
        mb->append(buffer, static_cast<size_t>(size));
        return static_cast<int64_t>(size);
    };
    extState_->save(plugin_, &stream);
}

void ClapPluginInstance::setStateInformation(const void* data, int sizeInBytes) {
    if (!plugin_ || !extState_ || !extState_->load || !data || sizeInBytes <= 0) return;
    struct ReadCtx {
        const uint8_t* ptr;
        int64_t total;
        int64_t pos;
    } ctx{ static_cast<const uint8_t*>(data), static_cast<int64_t>(sizeInBytes), 0 };

    clap_istream_t stream{};
    stream.ctx = &ctx;
    stream.read = [](const clap_istream_t* s, void* buffer, uint64_t size) -> int64_t {
        auto* c = static_cast<ReadCtx*>(s->ctx);
        const int64_t avail = c->total - c->pos;
        if (avail <= 0) return 0;
        const int64_t toRead = std::min<int64_t>(avail, static_cast<int64_t>(size));
        std::memcpy(buffer, c->ptr + c->pos, static_cast<size_t>(toRead));
        c->pos += toRead;
        return toRead;
    };
    extState_->load(plugin_, &stream);
}

// =============================================================================
// ClapPluginFormat
// =============================================================================
bool ClapPluginFormat::fileMightContainThisPluginType(const juce::String& fileOrIdentifier) {
    return juce::File(fileOrIdentifier).hasFileExtension("clap");
}

juce::String ClapPluginFormat::getNameOfPluginFromIdentifier(const juce::String& fileOrIdentifier) {
    return juce::File(fileOrIdentifier).getFileNameWithoutExtension();
}

bool ClapPluginFormat::doesPluginStillExist(const juce::PluginDescription& desc) {
    return juce::File(desc.fileOrIdentifier).existsAsFile();
}

void ClapPluginFormat::findAllTypesForFile(juce::OwnedArray<juce::PluginDescription>& results,
                                           const juce::String& fileOrIdentifier) {
    if (auto inst = ClapPluginInstance::createFromFile(fileOrIdentifier.toStdString(), {})) {
        auto desc = std::make_unique<juce::PluginDescription>();
        inst->fillInPluginDescription(*desc);
        results.add(desc.release());
    }
}

juce::FileSearchPath ClapPluginFormat::getDefaultLocationsToSearch() {
    juce::FileSearchPath p;
#if JUCE_WINDOWS
    p.add(juce::File("C:/Program Files/Common Files/CLAP"));
    auto localClap = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                         .getParentDirectory().getChildFile("Local/Programs/Common/CLAP");
    if (localClap.isDirectory()) p.add(localClap);
#else
    p.add(juce::File("/usr/lib/clap"));
    p.add(juce::File("/usr/local/lib/clap"));
    p.add(juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile(".clap"));
#endif
    return p;
}

juce::StringArray ClapPluginFormat::searchPathsForPlugins(const juce::FileSearchPath& directoriesToSearch,
                                                          bool recursive,
                                                          bool) {
    juce::StringArray out;
    for (int i = 0; i < directoriesToSearch.getNumPaths(); ++i) {
        juce::Array<juce::File> files;
        directoriesToSearch[i].findChildFiles(files, juce::File::findFiles, recursive, "*.clap");
        for (const auto& f : files) out.add(f.getFullPathName());
    }
    return out;
}

void ClapPluginFormat::createPluginInstance(const juce::PluginDescription& description,
                                            double initialSampleRate,
                                            int initialBufferSize,
                                            PluginCreationCallback callback) {
    auto inst = ClapPluginInstance::createFromFile(description.fileOrIdentifier.toStdString(), {});
    if (inst) {
        inst->prepareToPlay(initialSampleRate, initialBufferSize);
    }
    callback(std::unique_ptr<juce::AudioPluginInstance>(inst ? nullptr : nullptr),
             inst ? juce::String() : juce::String("Failed to load CLAP plugin"));
}

} // namespace angeldaw
