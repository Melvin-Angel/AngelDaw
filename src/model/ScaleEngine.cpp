#include "ScaleEngine.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>
#include <juce_dsp/juce_dsp.h>

namespace angeldaw {

namespace {
constexpr std::array<const char*, 12> kPitchNames = {
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
};

// Krumhansl-Schmuckler & modal pitch-class profiles
constexpr std::array<double, 12> kMajorProfile = {
    6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88
};
constexpr std::array<double, 12> kMinorProfile = {
    6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17
};
// Harmonic minor: raised 7th (11) vs b7 (10)
constexpr std::array<double, 12> kHarmonicMinorProfile = {
    6.33, 2.50, 3.45, 5.30, 2.40, 3.50, 2.45, 4.80, 4.05, 2.45, 2.55, 4.35
};
// Dorian: minor 3rd (3) + natural 6th (9) + b7 (10)
constexpr std::array<double, 12> kDorianProfile = {
    6.33, 2.45, 3.50, 5.20, 2.40, 3.55, 2.45, 4.80, 2.60, 4.15, 3.50, 2.50
};
// Phrygian: b2 (1) + minor 3rd (3) + b6 (8) + b7 (10)
constexpr std::array<double, 12> kPhrygianProfile = {
    6.33, 4.35, 2.55, 5.15, 2.40, 3.55, 2.45, 4.80, 3.95, 2.50, 3.40, 2.45
};
// Pentatonic minor: 0, 3, 5, 7, 10
constexpr std::array<double, 12> kPentatonicMinorProfile = {
    6.33, 2.20, 2.40, 5.20, 2.20, 3.85, 2.20, 4.95, 2.35, 2.20, 3.70, 2.20
};

std::string toLowerAscii(std::string s) {
    for (char& ch : s) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return s;
}

bool parsePitchPrefix(const std::string& token, PitchClass& outPc, size_t& consumedLen) {
    if (token.empty()) return false;
    const char c0 = static_cast<char>(std::toupper(static_cast<unsigned char>(token[0])));
    int base = -1;
    switch (c0) {
        case 'C': base = 0; break;
        case 'D': base = 2; break;
        case 'E': base = 4; break;
        case 'F': base = 5; break;
        case 'G': base = 7; break;
        case 'A': base = 9; break;
        case 'B': base = 11; break;
        default: return false;
    }
    consumedLen = 1;
    if (token.size() >= 2) {
        const char c1 = token[1];
        if (c1 == '#') {
            base = (base + 1) % 12;
            consumedLen = 2;
        } else if (c1 == 'b' || c1 == 'B') {
            // Treat 'b' as flat only if it's lowercase 'b' (or followed by end/scale suffix like "Bbmaj", "bbm")
            // Note: "Bb" has c0='B', c1='b' -> A#. "Cm" has c0='C', c1='m' -> not flat.
            if (c1 == 'b' || (token.size() >= 3 && token[2] != ' ')) {
                base = (base + 11) % 12;
                consumedLen = 2;
            }
        }
    }
    outPc = static_cast<PitchClass>(base);
    return true;
}

bool parseScaleSuffix(const std::string& rawSuffix, ScaleType& outScale) {
    const std::string s = toLowerAscii(rawSuffix);
    if (s == "m" || s == "min" || s == "minor" || s == "m7" || s == "min7" || s == "m9" || s == "min9" || s == "natmin" || s == "naturalminor") {
        outScale = ScaleType::NaturalMinor;
        return true;
    }
    if (s == "maj" || s == "major" || s == "maj7" || s == "maj9") {
        outScale = ScaleType::Major;
        return true;
    }
    if (s == "dor" || s == "dorian") {
        outScale = ScaleType::Dorian;
        return true;
    }
    if (s == "phryg" || s == "phrygian") {
        outScale = ScaleType::Phrygian;
        return true;
    }
    if (s == "lyd" || s == "lydian") {
        outScale = ScaleType::Lydian;
        return true;
    }
    if (s == "mixo" || s == "mixolydian") {
        outScale = ScaleType::Mixolydian;
        return true;
    }
    if (s == "hmin" || s == "harmmin" || s == "harmonicminor") {
        outScale = ScaleType::HarmonicMinor;
        return true;
    }
    if (s == "mmin" || s == "melmin" || s == "melodicminor") {
        outScale = ScaleType::MelodicMinor;
        return true;
    }
    if (s == "pmin" || s == "pentmin" || s == "pentatonicminor") {
        outScale = ScaleType::PentatonicMinor;
        return true;
    }
    if (s == "pmaj" || s == "pentmaj" || s == "pentatonicmajor") {
        outScale = ScaleType::PentatonicMajor;
        return true;
    }
    if (s == "blues") {
        outScale = ScaleType::Blues;
        return true;
    }
    return false;
}

double pearsonCorrelation(const std::array<double, 12>& a, const std::array<double, 12>& b, int shift) {
    double meanA = 0.0, meanB = 0.0;
    for (int i = 0; i < 12; ++i) {
        meanA += a[(i + shift) % 12];
        meanB += b[i];
    }
    meanA /= 12.0;
    meanB /= 12.0;

    double num = 0.0, denA = 0.0, denB = 0.0;
    for (int i = 0; i < 12; ++i) {
        const double da = a[(i + shift) % 12] - meanA;
        const double db = b[i] - meanB;
        num += da * db;
        denA += da * da;
        denB += db * db;
    }
    const double den = std::sqrt(denA * denB);
    return den > 1e-12 ? num / den : 0.0;
}
} // namespace

std::string ScaleEngine::pitchClassToString(PitchClass pc) {
    const int idx = ((static_cast<int>(pc) % 12) + 12) % 12;
    return kPitchNames[static_cast<size_t>(idx)];
}

PitchClass ScaleEngine::stringToPitchClass(const std::string& s) {
    for (int i = 0; i < 12; ++i) {
        if (s == kPitchNames[static_cast<size_t>(i)]) {
            return static_cast<PitchClass>(i);
        }
    }
    if (s == "Db") return PitchClass::CSharp;
    if (s == "Eb") return PitchClass::DSharp;
    if (s == "Gb") return PitchClass::FSharp;
    if (s == "Ab") return PitchClass::GSharp;
    if (s == "Bb") return PitchClass::ASharp;
    return PitchClass::C;
}

std::string ScaleEngine::scaleTypeToString(ScaleType st) {
    switch (st) {
        case ScaleType::Major:           return "Major";
        case ScaleType::NaturalMinor:    return "Minor - Natural";
        case ScaleType::HarmonicMinor:   return "Minor - Harmonic";
        case ScaleType::MelodicMinor:    return "Minor - Melodic";
        case ScaleType::Dorian:          return "Dorian";
        case ScaleType::Phrygian:        return "Phrygian";
        case ScaleType::Lydian:          return "Lydian";
        case ScaleType::Mixolydian:      return "Mixolydian";
        case ScaleType::PentatonicMajor: return "Pentatonic Major";
        case ScaleType::PentatonicMinor: return "Pentatonic Minor";
        case ScaleType::Blues:           return "Blues";
    }
    return "Minor - Natural";
}

ScaleType ScaleEngine::stringToScaleType(const std::string& s) {
    if (s == "Major")            return ScaleType::Major;
    if (s == "Minor - Natural")  return ScaleType::NaturalMinor;
    if (s == "Natural Minor")    return ScaleType::NaturalMinor;
    if (s == "Minor - Harmonic") return ScaleType::HarmonicMinor;
    if (s == "Minor - Melodic")  return ScaleType::MelodicMinor;
    if (s == "Dorian")           return ScaleType::Dorian;
    if (s == "Phrygian")         return ScaleType::Phrygian;
    if (s == "Lydian")           return ScaleType::Lydian;
    if (s == "Mixolydian")       return ScaleType::Mixolydian;
    if (s == "Pentatonic Major") return ScaleType::PentatonicMajor;
    if (s == "Pentatonic Minor") return ScaleType::PentatonicMinor;
    if (s == "Blues")            return ScaleType::Blues;
    return ScaleType::NaturalMinor;
}

std::string ScaleEngine::keyToString(const KeySignature& key) {
    return pitchClassToString(key.root) + " " + scaleTypeToString(key.scale);
}

KeySignature ScaleEngine::stringToKey(const std::string& s) {
    const auto spacePos = s.find(' ');
    if (spacePos == std::string::npos) {
        return { stringToPitchClass(s), ScaleType::NaturalMinor };
    }
    const auto rootStr = s.substr(0, spacePos);
    const auto scaleStr = s.substr(spacePos + 1);
    return { stringToPitchClass(rootStr), stringToScaleType(scaleStr) };
}

std::vector<int> ScaleEngine::getScaleIntervals(ScaleType st) {
    switch (st) {
        case ScaleType::Major:           return {0, 2, 4, 5, 7, 9, 11};
        case ScaleType::NaturalMinor:    return {0, 2, 3, 5, 7, 8, 10};
        case ScaleType::HarmonicMinor:   return {0, 2, 3, 5, 7, 8, 11};
        case ScaleType::MelodicMinor:    return {0, 2, 3, 5, 7, 9, 11};
        case ScaleType::Dorian:          return {0, 2, 3, 5, 7, 9, 10};
        case ScaleType::Phrygian:        return {0, 1, 3, 5, 7, 8, 10};
        case ScaleType::Lydian:          return {0, 2, 4, 6, 7, 9, 11};
        case ScaleType::Mixolydian:      return {0, 2, 4, 5, 7, 9, 10};
        case ScaleType::PentatonicMajor: return {0, 2, 4, 7, 9};
        case ScaleType::PentatonicMinor: return {0, 3, 5, 7, 10};
        case ScaleType::Blues:           return {0, 3, 5, 6, 7, 10};
    }
    return {0, 2, 3, 5, 7, 8, 10};
}

std::vector<KeySignature> ScaleEngine::getAllCommonKeys() {
    std::vector<KeySignature> result;
    const std::array<ScaleType, 5> scales = {
        ScaleType::NaturalMinor,
        ScaleType::Major,
        ScaleType::Dorian,
        ScaleType::HarmonicMinor,
        ScaleType::Phrygian
    };
    for (int r = 0; r < 12; ++r) {
        for (auto st : scales) {
            result.push_back({ static_cast<PitchClass>(r), st });
        }
    }
    return result;
}

int ScaleEngine::shortestSemitoneDelta(PitchClass fromRoot, PitchClass toRoot) noexcept {
    int diff = (static_cast<int>(toRoot) - static_cast<int>(fromRoot)) % 12;
    if (diff > 6)  diff -= 12;
    if (diff < -6) diff += 12;
    return diff;
}

bool ScaleEngine::isPitchClassInScale(int pitchClass, const KeySignature& key) noexcept {
    const int pc = ((pitchClass % 12) + 12) % 12;
    const int rel = ((pc - static_cast<int>(key.root)) % 12 + 12) % 12;
    const auto intervals = getScaleIntervals(key.scale);
    return std::find(intervals.begin(), intervals.end(), rel) != intervals.end();
}

bool ScaleEngine::isMidiNoteInScale(int midiNote, const KeySignature& key) noexcept {
    return isPitchClassInScale(midiNote % 12, key);
}

int ScaleEngine::snapMidiNoteToScale(int midiNote, const KeySignature& key) noexcept {
    const int clamped = std::clamp(midiNote, 0, 127);
    if (isMidiNoteInScale(clamped, key)) {
        return clamped;
    }
    for (int offset = 1; offset <= 6; ++offset) {
        if (clamped + offset <= 127 && isMidiNoteInScale(clamped + offset, key)) {
            return clamped + offset;
        }
        if (clamped - offset >= 0 && isMidiNoteInScale(clamped - offset, key)) {
            return clamped - offset;
        }
    }
    return clamped;
}

int ScaleEngine::stepMidiNoteByScaleDegrees(int midiNote, int degreeSteps, const KeySignature& key) noexcept {
    const int snapped = snapMidiNoteToScale(midiNote, key);
    if (degreeSteps == 0) {
        return snapped;
    }
    const auto intervals = getScaleIntervals(key.scale);
    if (intervals.empty()) {
        return std::clamp(snapped + degreeSteps, 0, 127);
    }
    const int n = static_cast<int>(intervals.size());
    const int rootPc = ((static_cast<int>(key.root) % 12) + 12) % 12;
    const int notePc = ((snapped % 12) + 12) % 12;
    const int relPc = ((notePc - rootPc) % 12 + 12) % 12;

    auto it = std::find(intervals.begin(), intervals.end(), relPc);
    const int rootDeg = (it != intervals.end()) ? static_cast<int>(std::distance(intervals.begin(), it)) : 0;

    const int rawDeg = rootDeg + degreeSteps;
    int octaves = rawDeg / n;
    int wrappedDeg = rawDeg % n;
    if (wrappedDeg < 0) {
        wrappedDeg += n;
        --octaves;
    }

    const int semitoneDelta = octaves * 12 + intervals[static_cast<size_t>(wrappedDeg)] - intervals[static_cast<size_t>(rootDeg)];
    return std::clamp(snapped + semitoneDelta, 0, 127);
}

int ScaleEngine::transposeMidiNote(int midiNote, const KeySignature& fromKey, const KeySignature& toKey, bool snapToTargetScale) noexcept {
    const int delta = shortestSemitoneDelta(fromKey.root, toKey.root);
    const int shifted = std::clamp(midiNote + delta, 0, 127);
    return snapToTargetScale ? snapMidiNoteToScale(shifted, toKey) : shifted;
}

std::optional<KeySignature> ScaleEngine::parseKeyFromFilename(const std::string& filename) {
    if (filename.empty()) return std::nullopt;

    // Strip directory and extension
    std::string stem = filename;
    const auto slashPos = stem.find_last_of("/\\");
    if (slashPos != std::string::npos) {
        stem = stem.substr(slashPos + 1);
    }
    const auto dotPos = stem.find_last_of('.');
    if (dotPos != std::string::npos) {
        const std::string ext = toLowerAscii(stem.substr(dotPos + 1));
        if (ext == "wav" || ext == "aif" || ext == "aiff" || ext == "mp3" || ext == "flac" || ext == "ogg" || ext == "m4a") {
            stem = stem.substr(0, dotPos);
        }
    }

    // Tokenize on common delimiters while preserving # and b
    std::vector<std::string> tokens;
    std::string cur;
    for (char ch : stem) {
        if (ch == '_' || ch == '-' || ch == ' ' || ch == '.' || ch == '(' || ch == ')' || ch == '[' || ch == ']') {
            if (!cur.empty()) {
                tokens.push_back(cur);
                cur.clear();
            }
        } else {
            cur.push_back(ch);
        }
    }
    if (!cur.empty()) tokens.push_back(cur);

    for (size_t i = 0; i < tokens.size(); ++i) {
        const std::string& tok = tokens[i];
        PitchClass pc = PitchClass::C;
        size_t rootLen = 0;
        if (!parsePitchPrefix(tok, pc, rootLen)) continue;

        const std::string rem = tok.substr(rootLen);
        ScaleType scale = ScaleType::NaturalMinor;

        // Case 1: Root + attached scale suffix in the same token (e.g. "Cm", "C#m", "A#m7", "Gmaj", "Cmin")
        if (!rem.empty()) {
            if (parseScaleSuffix(rem, scale)) {
                return KeySignature { pc, scale };
            }
            // Also support uppercase single-letter 'M' only when attached (e.g., "CM")
            if (rem == "M") {
                return KeySignature { pc, ScaleType::Major };
            }
            continue;
        }

        // Case 2: Root token followed by a separate scale token (e.g. "C minor", "F# minor", "D Dorian", "Bb maj")
        if (i + 1 < tokens.size()) {
            const std::string nextLower = toLowerAscii(tokens[i + 1]);
            // Handle two-word scale names like "harmonic minor", "pentatonic minor"
            if (i + 2 < tokens.size()) {
                const std::string twoWord = nextLower + toLowerAscii(tokens[i + 2]);
                if (parseScaleSuffix(twoWord, scale)) {
                    return KeySignature { pc, scale };
                }
            }
            if (parseScaleSuffix(tokens[i + 1], scale)) {
                return KeySignature { pc, scale };
            }
        }
    }

    return std::nullopt;
}

KeyDetectionResult ScaleEngine::detectKeyFromAudioWithConfidence(const juce::AudioBuffer<float>& buffer, double sampleRate) {
    KeyDetectionResult result;
    if (buffer.getNumSamples() < 512 || sampleRate <= 0.0) {
        return result;
    }

    // Build mono downmix up to first ~8 seconds
    const int maxSamples = std::min(buffer.getNumSamples(), static_cast<int>(sampleRate * 8.0));
    constexpr int fftOrder = 12; // 4096-point FFT
    constexpr int fftSize = 1 << fftOrder;
    if (maxSamples < fftSize) {
        return result;
    }

    const int numChannels = buffer.getNumChannels();
    std::vector<float> mono(static_cast<size_t>(maxSamples), 0.0f);
    for (int n = 0; n < maxSamples; ++n) {
        float s = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch) {
            s += buffer.getSample(ch, n);
        }
        mono[static_cast<size_t>(n)] = s / static_cast<float>(numChannels);
    }

    // Precompute Hann window
    std::vector<float> hann(fftSize, 0.0f);
    for (int n = 0; n < fftSize; ++n) {
        hann[static_cast<size_t>(n)] = 0.5f * (1.0f - std::cos(2.0f * juce::MathConstants<float>::pi * static_cast<float>(n) / static_cast<float>(fftSize - 1)));
    }

    juce::dsp::FFT fft(fftOrder);
    std::vector<float> fftData(static_cast<size_t>(fftSize * 2), 0.0f);
    std::array<double, 12> chroma{};

    auto accumulateFftChroma = [&](const float* sig, int sigLen, double effectiveSr, int minMidi, int maxMidi, double weight) {
        const int hop = fftSize / 2;
        int frames = 0;
        for (int start = 0; start + fftSize <= sigLen && frames < 16; start += hop) {
            std::fill(fftData.begin(), fftData.end(), 0.0f);
            for (int n = 0; n < fftSize; ++n) {
                fftData[static_cast<size_t>(n)] = sig[start + n] * hann[static_cast<size_t>(n)];
            }
            fft.performFrequencyOnlyForwardTransform(fftData.data());

            const double binHz = effectiveSr / static_cast<double>(fftSize);
            for (int midi = minMidi; midi <= maxMidi; ++midi) {
                const double freq = 440.0 * std::pow(2.0, (midi - 69) / 12.0);
                const double exactBin = freq / binHz;
                const int bin0 = static_cast<int>(std::floor(exactBin));
                const int bin1 = bin0 + 1;
                if (bin0 >= 1 && bin1 < fftSize / 2) {
                    const double frac = exactBin - static_cast<double>(bin0);
                    const double m0 = static_cast<double>(fftData[static_cast<size_t>(bin0)]);
                    const double m1 = static_cast<double>(fftData[static_cast<size_t>(bin1)]);
                    const double mag = m0 * (1.0 - frac) + m1 * frac;
                    chroma[static_cast<size_t>(midi % 12)] += (mag * mag) * weight;
                }
            }
            ++frames;
        }
    };

    // 1) Full-rate pass for mid/high frequencies (MIDI 48..84, C3..C6)
    accumulateFftChroma(mono.data(), maxSamples, sampleRate, 48, 84, 1.0);

    // 2) 4x decimated low-frequency pass for sub-bass / 808s down to C1 (MIDI 24..47, 32.7 Hz..123.5 Hz)
    constexpr int decimation = 4;
    const int decLen = maxSamples / decimation;
    if (decLen >= fftSize) {
        std::vector<float> decMono(static_cast<size_t>(decLen), 0.0f);
        for (int i = 0; i < decLen; ++i) {
            float sum = 0.0f;
            const int base = i * decimation;
            for (int k = 0; k < decimation; ++k) {
                sum += mono[static_cast<size_t>(base + k)];
            }
            decMono[static_cast<size_t>(i)] = sum * (1.0f / static_cast<float>(decimation));
        }
        accumulateFftChroma(decMono.data(), decLen, sampleRate / static_cast<double>(decimation), 24, 47, 1.25);
    }

    double totalEnergy = 0.0;
    for (double v : chroma) totalEnergy += v;
    if (totalEnergy <= 1e-12) {
        return result;
    }
    for (double& v : chroma) v /= totalEnergy;

    // Normalized Shannon entropy of chroma distribution [0..1]
    double entropy = 0.0;
    for (double p : chroma) {
        if (p > 1e-12) {
            entropy -= p * std::log(p);
        }
    }
    const double chromaEntropyNorm = std::clamp(entropy / std::log(12.0), 0.0, 1.0);

    struct ScaleCandidate {
        ScaleType type;
        const std::array<double, 12>* profile;
        double priorBias; // Slight parsimony bias so 5-note/modal scales don't override clear Maj/Min
    };
    const std::array<ScaleCandidate, 6> candidates = {{
        { ScaleType::Major,           &kMajorProfile,           0.00 },
        { ScaleType::NaturalMinor,    &kMinorProfile,           0.00 },
        { ScaleType::HarmonicMinor,   &kHarmonicMinorProfile,  -0.02 },
        { ScaleType::Dorian,          &kDorianProfile,         -0.02 },
        { ScaleType::Phrygian,        &kPhrygianProfile,       -0.02 },
        { ScaleType::PentatonicMinor, &kPentatonicMinorProfile,-0.04 }
    }};

    double bestScore = -std::numeric_limits<double>::infinity();
    double bestRawCorr = -1.0;
    KeySignature bestKey { PitchClass::C, ScaleType::NaturalMinor };

    for (int root = 0; root < 12; ++root) {
        for (const auto& cand : candidates) {
            const double corr = pearsonCorrelation(chroma, *cand.profile, root);
            const double weighted = corr + cand.priorBias;
            if (weighted > bestScore) {
                bestScore = weighted;
                bestRawCorr = corr;
                bestKey = { static_cast<PitchClass>(root), cand.type };
            }
        }
    }

    const double corrNorm = std::clamp((bestRawCorr - 0.15) / 0.70, 0.0, 1.0);
    const double tonalNorm = std::clamp((1.0 - chromaEntropyNorm) * 2.2, 0.0, 1.0);
    const double confidence = std::clamp(0.65 * corrNorm + 0.35 * tonalNorm, 0.0, 1.0);

    result.key = bestKey;
    result.confidence = confidence;
    result.isTonal = (confidence >= 0.38);
    return result;
}

KeySignature ScaleEngine::detectKeyFromAudio(const juce::AudioBuffer<float>& buffer, double sampleRate) {
    return detectKeyFromAudioWithConfidence(buffer, sampleRate).key;
}

} // namespace angeldaw
