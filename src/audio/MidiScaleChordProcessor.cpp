#include "MidiScaleChordProcessor.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {
namespace {

constexpr std::array<int, 7> kMajor{0, 2, 4, 5, 7, 9, 11};
constexpr std::array<int, 7> kNaturalMinor{0, 2, 3, 5, 7, 8, 10};
constexpr std::array<int, 7> kHarmonicMinor{0, 2, 3, 5, 7, 8, 11};
constexpr std::array<int, 7> kMelodicMinor{0, 2, 3, 5, 7, 9, 11};
constexpr std::array<int, 7> kDorian{0, 2, 3, 5, 7, 9, 10};
constexpr std::array<int, 7> kPhrygian{0, 1, 3, 5, 7, 8, 10};
constexpr std::array<int, 7> kLydian{0, 2, 4, 6, 7, 9, 11};
constexpr std::array<int, 7> kMixolydian{0, 2, 4, 5, 7, 9, 10};
constexpr std::array<int, 7> kPentatonicMajor{0, 2, 4, 7, 9, 0, 0};
constexpr std::array<int, 7> kPentatonicMinor{0, 3, 5, 7, 10, 0, 0};
constexpr std::array<int, 7> kBlues{0, 3, 5, 6, 7, 10, 0};

bool isWhiteKey(int pc) noexcept {
    return pc == 0 || pc == 2 || pc == 4 || pc == 5 || pc == 7 || pc == 9 || pc == 11;
}

bool isBlackKey(int pc) noexcept {
    return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
}

int floorDiv(int value, int divisor) noexcept {
    int q = value / divisor;
    if (value % divisor < 0) --q;
    return q;
}

int midiAtDegree(const MidiScaleChordProcessor::ScaleView& scale,
                 int rootMidi, int degree) noexcept {
    const int count = std::max(1, scale.count);
    const int octave = floorDiv(degree, count);
    int wrapped = degree - octave * count;
    wrapped = std::clamp(wrapped, 0, count - 1);
    return std::clamp(rootMidi + octave * 12 + scale.intervals[static_cast<size_t>(wrapped)], 0, 127);
}

int degreeForNote(int note, const MidiScaleChordProcessor::ScaleView& scale) noexcept {
    const int relativePc = ((note - scale.root) % 12 + 12) % 12;
    for (int i = 0; i < scale.count; ++i) {
        if (scale.intervals[static_cast<size_t>(i)] == relativePc) return i;
    }
    return 0;
}

void appendUnique(MidiScaleChordProcessor::NoteList& result, int note) noexcept {
    note = std::clamp(note, 0, 127);
    for (int i = 0; i < result.count; ++i) {
        if (result.notes[static_cast<size_t>(i)] == note) return;
    }
    if (result.count < MidiScaleChordProcessor::kMaxChordNotes)
        result.notes[static_cast<size_t>(result.count++)] = note;
}

void sortNotes(MidiScaleChordProcessor::NoteList& result) noexcept {
    std::sort(result.notes.begin(), result.notes.begin() + result.count);
}

} // namespace

MidiScaleChordProcessor::ScaleView MidiScaleChordProcessor::resolveScale(
    const TrackMidiPerformanceConfig& config, const KeySignature& projectKey) noexcept {
    ScaleView result;
    const int root = config.followProjectScale
        ? static_cast<int>(projectKey.root)
        : config.customRootNote;
    const int scaleId = config.followProjectScale
        ? static_cast<int>(projectKey.scale)
        : config.customScaleId;
    result.root = std::clamp(root, 0, 11);

    const std::array<int, 7>* src = &kNaturalMinor;
    result.count = 7;
    switch (scaleId) {
        case static_cast<int>(ScaleType::Major): src = &kMajor; break;
        case static_cast<int>(ScaleType::NaturalMinor): src = &kNaturalMinor; break;
        case static_cast<int>(ScaleType::HarmonicMinor): src = &kHarmonicMinor; break;
        case static_cast<int>(ScaleType::MelodicMinor): src = &kMelodicMinor; break;
        case static_cast<int>(ScaleType::Dorian): src = &kDorian; break;
        case static_cast<int>(ScaleType::Phrygian): src = &kPhrygian; break;
        case static_cast<int>(ScaleType::Lydian): src = &kLydian; break;
        case static_cast<int>(ScaleType::Mixolydian): src = &kMixolydian; break;
        case static_cast<int>(ScaleType::PentatonicMajor): src = &kPentatonicMajor; result.count = 5; break;
        case static_cast<int>(ScaleType::PentatonicMinor): src = &kPentatonicMinor; result.count = 5; break;
        case static_cast<int>(ScaleType::Blues): src = &kBlues; result.count = 6; break;
        default: break;
    }
    result.intervals = *src;
    result.pitchClassMask.fill(false);
    for (int i = 0; i < result.count; ++i) {
        result.pitchClassMask[static_cast<size_t>((result.root + result.intervals[static_cast<size_t>(i)]) % 12)] = true;
    }
    return result;
}

int MidiScaleChordProcessor::mapNote(int inputNote,
                                     const TrackMidiPerformanceConfig& config,
                                     const ScaleView& scale, bool& muted) noexcept {
    muted = false;
    const int note = std::clamp(inputNote, 0, 127);
    if (!config.scaleMapEnabled) return note;
    const int pc = note % 12;
    if (config.whiteKeysMapToScale && isWhiteKey(pc)) {
        int whiteSteps = 0;
        if (note >= 48) {
            for (int p = 48; p < note; ++p) if (isWhiteKey(p % 12)) ++whiteSteps;
        } else {
            for (int p = note; p < 48; ++p) if (isWhiteKey(p % 12)) --whiteSteps;
        }
        return midiAtDegree(scale, 48 + scale.root, whiteSteps);
    }
    if (isBlackKey(pc)) {
        if (config.blackKeyMode == BlackKeyMode::Mute) {
            muted = true;
            return note;
        }
        if (config.blackKeyMode == BlackKeyMode::PassThrough) return note;
    }
    if (scale.pitchClassMask[static_cast<size_t>(pc)]) return note;
    for (int distance = 1; distance <= 6; ++distance) {
        const int up = note + distance;
        if (up <= 127 && scale.pitchClassMask[static_cast<size_t>(up % 12)]) return up;
        const int down = note - distance;
        if (down >= 0 && scale.pitchClassMask[static_cast<size_t>(down % 12)]) return down;
    }
    return note;
}

MidiScaleChordProcessor::NoteList MidiScaleChordProcessor::expandChord(
    int rootMidi, ChordShape shape, ChordVoicing voicing, const ScaleView& scale) noexcept {
    static constexpr int kTriad[]{0, 2, 4};
    static constexpr int kSeventh[]{0, 2, 4, 6};
    static constexpr int kSus2[]{0, 1, 4};
    static constexpr int kSus4[]{0, 3, 4};
    static constexpr int kAdd9[]{0, 2, 4, 8};
    static constexpr int kOctave[]{0, 7};
    const int* offsets = kTriad;
    int voices = 3;
    switch (shape) {
        case ChordShape::Triad: break;
        case ChordShape::Seventh: offsets = kSeventh; voices = 4; break;
        case ChordShape::Sus2: offsets = kSus2; voices = 3; break;
        case ChordShape::Sus4: offsets = kSus4; voices = 3; break;
        case ChordShape::Add9: offsets = kAdd9; voices = 4; break;
        case ChordShape::Octave: offsets = kOctave; voices = 2; break;
    }

    NoteList result;
    const int safeRoot = std::clamp(rootMidi, 0, 127);
    const int rootDegree = degreeForNote(safeRoot, scale);
    const int degreeBase = midiAtDegree(scale, 0, rootDegree);
    for (int i = 0; i < voices; ++i) {
        const int interval = midiAtDegree(scale, 0, rootDegree + offsets[i]) - degreeBase;
        const int target = std::clamp(safeRoot + interval, 0, 127);
        appendUnique(result, target);
    }
    sortNotes(result);

    if (voicing == ChordVoicing::FirstInv && result.count >= 1) {
        result.notes[0] = std::min(127, result.notes[0] + 12);
    } else if (voicing == ChordVoicing::SecondInv && result.count >= 2) {
        result.notes[0] = std::min(127, result.notes[0] + 12);
        result.notes[1] = std::min(127, result.notes[1] + 12);
    } else if (voicing == ChordVoicing::Drop2 && result.count >= 2) {
        result.notes[result.count - 2] = std::max(0, result.notes[result.count - 2] - 12);
    } else if (voicing == ChordVoicing::BassOctave) {
        appendUnique(result, safeRoot - 12);
    }
    sortNotes(result);
    NoteList unique;
    for (int i = 0; i < result.count; ++i) appendUnique(unique, result.notes[static_cast<size_t>(i)]);
    sortNotes(unique);
    return unique;
}

MidiScaleChordProcessor::NoteList MidiScaleChordProcessor::resolvePadChord(
    int padIndex, const TrackMidiPerformanceConfig& config,
    const KeySignature& projectKey) noexcept {
    const int pad = std::clamp(padIndex, 0, 15);
    const auto scale = resolveScale(config, projectKey);
    static constexpr std::array<std::array<int, 16>, 4> progressions{{
        {{0, 5, 2, 6, 3, 6, 5, 0, 0, 5, 2, 6, 3, 6, 5, 0}}, // Minor Mood
        {{0, 5, 3, 4, 1, 4, 5, 3, 0, 5, 3, 4, 1, 4, 5, 3}}, // R&B Soul
        {{0, 3, 5, 4, 0, 3, 5, 4, 6, 4, 5, 3, 0, 3, 5, 4}}, // Afro Bounce
        {{0, 5, 6, 2, 0, 5, 3, 6, 0, 5, 6, 2, 3, 6, 5, 0}}  // Trap Dark
    }};

    const auto& slot = config.pads[static_cast<size_t>(pad)];
    int degree = pad;
    if (config.padBankMode == PadBankMode::Progression) {
        const int preset = std::clamp(config.progressionPresetIndex, 0, 3);
        degree = progressions[static_cast<size_t>(preset)][static_cast<size_t>(pad)];
    }
    if (slot.degreeOffset) degree = *slot.degreeOffset;

    const int rootAtOctave3 = 48 + scale.root;
    int base = midiAtDegree(scale, rootAtOctave3, degree);
    if (slot.rootOffsetSemitones) base = std::clamp(base + *slot.rootOffsetSemitones, 0, 127);
    const ChordShape shape = slot.chordShape.value_or(config.chordShape);
    const ChordVoicing voicing = slot.chordVoicing.value_or(config.chordVoicing);
    return expandChord(base, shape, voicing, scale);
}

uint32_t MidiScaleChordProcessor::nextRandom(uint32_t& state) noexcept {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

void MidiScaleChordProcessor::emitOrQueue(const juce::MidiMessage& message,
                                          int sampleOffset, int blockSamples,
                                          juce::MidiBuffer& out) noexcept {
    if (sampleOffset < blockSamples) {
        out.addEvent(message, std::max(0, sampleOffset));
        return;
    }
    if (pendingCount_ < static_cast<int>(pending_.size())) {
        pending_[static_cast<size_t>(pendingCount_++)] = {message, sampleOffset - blockSamples};
    }
}

void MidiScaleChordProcessor::processBlock(const juce::MidiBuffer& input,
                                           juce::MidiBuffer& out,
                                           const TrackMidiPerformanceConfig& config,
                                           const KeySignature& projectKey,
                                           double sampleRate, int blockSamples,
                                           bool expandChords) noexcept {
    juce::ScopedNoDenormals noDenormals;
    out.clear();
    const int n = std::max(1, blockSamples);

    int writePending = 0;
    for (int i = 0; i < pendingCount_; ++i) {
        auto& pending = pending_[static_cast<size_t>(i)];
        if (pending.samplesRemaining < n) {
            out.addEvent(pending.message, std::max(0, pending.samplesRemaining));
        } else {
            pending.samplesRemaining -= n;
            if (writePending != i) pending_[static_cast<size_t>(writePending)] = pending;
            ++writePending;
        }
    }
    pendingCount_ = writePending;

    const auto scale = resolveScale(config, projectKey);
    const double sr = std::clamp(std::isfinite(sampleRate) ? sampleRate : 44100.0, 8000.0, 768000.0);
    const float humanize = std::clamp(std::isfinite(config.humanizePct) ? config.humanizePct : 0.0f, 0.0f, 20.0f);
    const int maxStrum = static_cast<int>(std::lround(
        std::clamp(std::isfinite(config.strumMs) ? config.strumMs : 0.0f, 0.0f, 40.0f) * 0.001 * sr));

    for (const auto metadata : input) {
        const auto msg = metadata.getMessage();
        const int pos = std::clamp(metadata.samplePosition, 0, n - 1);
        if (!msg.isNoteOn() && !msg.isNoteOff()) {
            emitOrQueue(msg, pos, n, out);
            continue;
        }

        const int channel = std::clamp(msg.getChannel(), 1, 16) - 1;
        const int sourceNote = std::clamp(msg.getNoteNumber(), 0, 127);
        auto& active = activeNotes_[static_cast<size_t>(channel)][static_cast<size_t>(sourceNote)];
        if (msg.isNoteOn()) {
            bool muted = false;
            const int mapped = mapNote(sourceNote, config, scale, muted);
            active.count = 0;
            if (!muted) {
                NoteList chord;
                if (config.chordModeEnabled && expandChords) {
                    chord = expandChord(mapped, config.chordShape, config.chordVoicing, scale);
                } else {
                    chord.notes[0] = mapped;
                    chord.count = 1;
                }
                const int count = std::min(chord.count, kMaxChordNotes);
                active.count = static_cast<uint8_t>(count);
                for (int i = 0; i < count; ++i) {
                    const int note = std::clamp(chord.notes[static_cast<size_t>(i)], 0, 127);
                    const int strum = count <= 1 ? 0 : (maxStrum * i) / (count - 1);
                    active.notes[static_cast<size_t>(i)] = note;
                    active.strumOffsets[static_cast<size_t>(i)] = strum;

                    const float rawVelocity = std::clamp(msg.getFloatVelocity(), 0.0f, 1.0f);
                    int velocity = static_cast<int>(std::lround(rawVelocity * 127.0f));
                    if (humanize > 0.0f) {
                        const float unit = static_cast<float>(nextRandom(randomState_)) / 4294967295.0f;
                        const float jitter = (unit * 2.0f - 1.0f) * humanize * 1.27f;
                        velocity = static_cast<int>(std::lround(static_cast<float>(velocity) + jitter));
                    }
                    velocity = std::clamp(velocity, 1, 127);
                    emitOrQueue(juce::MidiMessage::noteOn(channel + 1, note, static_cast<juce::uint8>(velocity)), pos + strum, n, out);
                }
            }
        } else {
            for (int i = 0; i < active.count; ++i) {
                const int note = active.notes[static_cast<size_t>(i)];
                const int strum = active.strumOffsets[static_cast<size_t>(i)];
                emitOrQueue(juce::MidiMessage::noteOff(channel + 1, note, msg.getFloatVelocity()), pos + strum, n, out);
            }
            active.count = 0;
        }
    }
}

void MidiScaleChordProcessor::reset() noexcept {
    for (auto& channel : activeNotes_) for (auto& note : channel) note.count = 0;
    pendingCount_ = 0;
    randomState_ = 0x9e3779b9u;
}

} // namespace angeldaw
