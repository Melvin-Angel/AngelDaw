#include "SynthWavetableBank.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
constexpr double kTwoPi = 6.283185307179586476925286766559;

constexpr int kBandMaxHarmonics[SynthWavetableBank::kNumMipBands] = {
    256, 128, 64, 32, 16, 8, 4, 2
};
} // namespace

const SynthWavetableBank& SynthWavetableBank::instance() {
    static const SynthWavetableBank bank;
    return bank;
}

SynthWavetableBank::SynthWavetableBank() {
    for (int t = 0; t < kNumTables; ++t) {
        generateTable(t);
    }
}

const char* SynthWavetableBank::getName(WavetableId id) noexcept {
    switch (id) {
        case WavetableId::PureSine:       return "Pure Sine";
        case WavetableId::WarmTriangle:   return "Warm Triangle";
        case WavetableId::AnalogSaw:      return "Analog Saw";
        case WavetableId::PulseSquare:    return "Pulse / Square";
        case WavetableId::SuperSaw:       return "Super Saw";
        case WavetableId::ElectricTine:   return "Electric Tine";
        case WavetableId::GlassyBell:     return "Glassy Bell";
        case WavetableId::WoodyMarimba:   return "Woody Marimba";
        case WavetableId::VocalFormantAh: return "Vocal Formant Ah";
        case WavetableId::VocalFormantOo: return "Vocal Formant Oo";
        case WavetableId::LushString:     return "Lush String";
        case WavetableId::DarkOrgan:      return "Dark Organ";
        case WavetableId::HollowFlute:    return "Hollow Flute";
        case WavetableId::MetallicFM:     return "Metallic FM";
        case WavetableId::WarmSub:        return "Warm Sub";
        case WavetableId::GrittyReese:    return "Gritty Reese";
        case WavetableId::AcidSquelch:    return "Acid Squelch";
        case WavetableId::BowedCello:     return "Bowed Cello";
        case WavetableId::HarpPluck:      return "Harp Pluck";
        case WavetableId::ChoirEnsemble:  return "Choir Ensemble";
        case WavetableId::FmRhodes:       return "FM Rhodes";
        case WavetableId::Clavinet:       return "Clavinet";
        case WavetableId::BrassHorn:      return "Brass Horn";
        case WavetableId::KalimbaTine:    return "Kalimba Tine";
        case WavetableId::CrystalGlass:   return "Crystal Glass";
        case WavetableId::SubGrowl:       return "Sub Growl";
        case WavetableId::AcousticPluck:  return "Acoustic Pluck";
        case WavetableId::SitarTwang:     return "Sitar Twang";
        case WavetableId::PipeOrgan:      return "Pipe Organ";
        case WavetableId::TapeSynth:      return "Tape Synth";
        case WavetableId::VocalFormantEe: return "Vocal Formant Ee";
        case WavetableId::MetallicGong:   return "Metallic Gong";
        default:                          return "Pure Sine";
    }
}

float SynthWavetableBank::harmonicAmplitude(WavetableId id, int h) noexcept {
    const float hf = static_cast<float>(h);
    switch (id) {
        case WavetableId::PureSine:
            return (h == 1) ? 1.0f : 0.0f;

        case WavetableId::WarmTriangle: {
            if (h % 2 == 0) return 0.0f;
            const float sign = ((h - 1) / 2 % 2 == 0) ? 1.0f : -1.0f;
            return sign / (hf * hf);
        }

        case WavetableId::AnalogSaw:
            return (1.0f / hf) * std::exp(-0.008f * hf);

        case WavetableId::PulseSquare:
            return (h % 2 == 1) ? (1.0f / std::pow(hf, 0.90f)) * std::exp(-0.003f * hf) : 0.0f;

        case WavetableId::SuperSaw: {
            const float base = 1.0f / std::pow(hf, 0.85f);
            const float shimmer = 1.0f + 0.25f * std::sin(hf * 1.7f);
            return base * shimmer * std::exp(-0.004f * hf);
        }

        case WavetableId::ElectricTine: {
            // Rhodes-like fundamental + warm 2nd/3rd + glassy bell overtones around 7th-12th
            if (h == 1) return 1.0f;
            if (h == 2) return 0.42f;
            if (h == 3) return 0.18f;
            if (h == 4) return 0.08f;
            if (h >= 7 && h <= 14) return 0.12f * std::exp(-0.22f * static_cast<float>(h - 7));
            return 0.0f;
        }

        case WavetableId::GlassyBell: {
            // Chime-like sparse upper partials with crisp shimmer
            if (h == 1) return 0.78f;
            if (h == 2) return 0.22f;
            if (h == 3) return 0.48f;
            if (h == 5) return 0.36f;
            if (h == 7) return 0.30f;
            if (h == 11) return 0.24f;
            if (h == 13) return 0.18f;
            if (h == 17) return 0.13f;
            return 0.0f;
        }

        case WavetableId::WoodyMarimba: {
            // Strong 1st & 4th harmonic (bar resonance knock), soft 2nd/3rd
            if (h == 1) return 1.0f;
            if (h == 2) return 0.10f;
            if (h == 3) return 0.08f;
            if (h == 4) return 0.62f;
            if (h == 6) return 0.10f;
            if (h == 9) return 0.05f;
            return 0.0f;
        }

        case WavetableId::VocalFormantAh: {
            // Sharp formant peaks near ~730 Hz (h~5.5) and ~1090 Hz (h~8.5)
            const float f1 = std::exp(-0.28f * (hf - 5.5f) * (hf - 5.5f));
            const float f2 = 0.78f * std::exp(-0.22f * (hf - 8.5f) * (hf - 8.5f));
            const float f3 = 0.28f * std::exp(-0.16f * (hf - 15.0f) * (hf - 15.0f));
            return (0.18f / hf) + 0.85f * (f1 + f2 + f3);
        }

        case WavetableId::VocalFormantOo: {
            // Darker formant peaks near ~300 Hz (h~2.2) and ~870 Hz (h~6.6)
            const float f1 = std::exp(-0.45f * (hf - 2.2f) * (hf - 2.2f));
            const float f2 = 0.45f * std::exp(-0.28f * (hf - 6.6f) * (hf - 6.6f));
            return (0.15f / hf) + 0.85f * (f1 + f2);
        }

        case WavetableId::LushString: {
            const float saw = 1.0f / hf;
            const float body = (h <= 12) ? (1.0f + 0.18f * std::cos(hf * 0.9f)) : 1.0f;
            return saw * body * std::exp(-0.006f * hf);
        }

        case WavetableId::DarkOrgan: {
            // Drawbar-style octaves & fifths
            if (h == 1) return 1.0f;
            if (h == 2) return 0.65f;
            if (h == 3) return 0.45f;
            if (h == 4) return 0.35f;
            if (h == 6) return 0.18f;
            if (h == 8) return 0.14f;
            return 0.0f;
        }

        case WavetableId::HollowFlute: {
            // Dominated by fundamental + odd 3rd/5th
            if (h == 1) return 1.0f;
            if (h == 2) return 0.16f;
            if (h == 3) return 0.28f;
            if (h == 5) return 0.09f;
            if (h == 7) return 0.03f;
            return 0.0f;
        }

        case WavetableId::MetallicFM: {
            // Bessel-like bright sidebands
            if (h == 1) return 0.7f;
            if (h <= 24) {
                return (0.45f / std::sqrt(hf)) * (0.6f + 0.4f * std::cos(hf * 2.3f));
            }
            return 0.05f / hf;
        }

        case WavetableId::WarmSub: {
            if (h == 1) return 1.0f;
            if (h == 2) return 0.28f;
            if (h == 3) return 0.12f;
            if (h == 4) return 0.04f;
            return 0.0f;
        }

        case WavetableId::GrittyReese: {
            // Rich odd+even with aggressive mid/upper-range bite
            const float base = 1.0f / std::pow(hf, 0.74f);
            const float bite = (h >= 3 && h <= 24) ? 1.45f : 1.0f;
            return base * bite * std::exp(-0.0035f * hf);
        }

        case WavetableId::AcidSquelch: {
            const float resPeak = std::exp(-0.14f * (hf - 9.0f) * (hf - 9.0f));
            return (0.55f / hf) + 0.95f * resPeak;
        }

        case WavetableId::BowedCello: {
            const float body1 = std::exp(-0.35f * (hf - 2.0f) * (hf - 2.0f));
            const float body2 = 0.65f * std::exp(-0.22f * (hf - 5.5f) * (hf - 5.5f));
            const float bow = 0.35f * std::exp(-0.12f * (hf - 11.0f) * (hf - 11.0f));
            return ((0.6f / hf) + 0.7f * (body1 + body2 + bow)) * std::exp(-0.012f * hf);
        }

        case WavetableId::HarpPluck: {
            const float pluck = std::abs(std::sin(hf * 0.6283185f));
            return (pluck / std::pow(hf, 0.88f)) * std::exp(-0.006f * hf);
        }

        case WavetableId::ChoirEnsemble: {
            const float f1 = std::exp(-0.30f * (hf - 3.5f) * (hf - 3.5f));
            const float f2 = 0.72f * std::exp(-0.20f * (hf - 10.5f) * (hf - 10.5f));
            const float f3 = 0.40f * std::exp(-0.15f * (hf - 17.0f) * (hf - 17.0f));
            return (0.22f / hf) + 0.80f * (f1 + f2 + f3);
        }

        case WavetableId::FmRhodes: {
            if (h == 1) return 1.0f;
            if (h == 2) return 0.30f;
            if (h == 3) return 0.14f;
            if (h == 13 || h == 14 || h == 15) return 0.24f;
            if (h == 27 || h == 28) return 0.09f;
            return 0.0f;
        }

        case WavetableId::Clavinet: {
            const float pulse = std::abs(std::sin(hf * 0.392699f));
            const float nasal = 1.0f + 0.6f * std::exp(-0.18f * (hf - 7.0f) * (hf - 7.0f));
            return (pulse / std::pow(hf, 0.72f)) * nasal * std::exp(-0.005f * hf);
        }

        case WavetableId::BrassHorn: {
            const float flare = std::exp(-0.16f * (hf - 6.0f) * (hf - 6.0f));
            return ((0.45f / hf) + 0.90f * flare) * std::exp(-0.010f * hf);
        }

        case WavetableId::KalimbaTine: {
            if (h == 1) return 1.0f;
            if (h == 2) return 0.12f;
            if (h == 6) return 0.44f;
            if (h == 11) return 0.22f;
            if (h == 17) return 0.09f;
            return 0.0f;
        }

        case WavetableId::CrystalGlass: {
            if (h == 1) return 0.65f;
            if (h == 5) return 0.45f;
            if (h == 7) return 0.38f;
            if (h == 13) return 0.32f;
            if (h == 19) return 0.24f;
            if (h == 23) return 0.18f;
            if (h == 29) return 0.12f;
            return 0.0f;
        }

        case WavetableId::SubGrowl: {
            if (h == 1) return 1.0f;
            const float growl = std::exp(-0.10f * (hf - 12.0f) * (hf - 12.0f));
            const float sub2 = (h == 2) ? 0.35f : 0.0f;
            return sub2 + (0.35f / std::pow(hf, 0.9f)) + 0.85f * growl;
        }

        case WavetableId::AcousticPluck: {
            const float body = (h <= 4) ? 1.15f : 0.90f;
            const float comb = 0.75f + 0.25f * std::cos(hf * 1.1f);
            return (body * comb / std::pow(hf, 1.08f)) * std::exp(-0.008f * hf);
        }

        case WavetableId::SitarTwang: {
            const float buzz = std::exp(-0.06f * (hf - 16.0f) * (hf - 16.0f));
            return (0.55f / std::pow(hf, 0.82f)) + 0.75f * buzz * (0.6f + 0.4f * std::sin(hf * 2.1f));
        }

        case WavetableId::PipeOrgan: {
            if (h == 1) return 1.0f;
            if (h == 2) return 0.75f;
            if (h == 3) return 0.55f;
            if (h == 4) return 0.60f;
            if (h == 6) return 0.38f;
            if (h == 8) return 0.42f;
            if (h == 12) return 0.24f;
            if (h == 16) return 0.20f;
            return 0.0f;
        }

        case WavetableId::TapeSynth: {
            const float evenBoost = (h % 2 == 0) ? 0.85f : 1.0f;
            return (evenBoost / std::pow(hf, 0.96f)) * std::exp(-0.018f * hf);
        }

        case WavetableId::VocalFormantEe: {
            const float f1 = std::exp(-0.45f * (hf - 2.3f) * (hf - 2.3f));
            const float f2 = 0.88f * std::exp(-0.18f * (hf - 14.5f) * (hf - 14.5f));
            const float f3 = 0.45f * std::exp(-0.16f * (hf - 20.0f) * (hf - 20.0f));
            return (0.14f / hf) + 0.85f * (f1 + f2 + f3);
        }

        case WavetableId::MetallicGong: {
            if (h == 1) return 0.55f;
            if (h <= 36) {
                const float cluster = 0.5f + 0.5f * std::sin(hf * 3.7f);
                return (0.48f / std::pow(hf, 0.55f)) * cluster * std::exp(-0.012f * hf);
            }
            return 0.0f;
        }

        default:
            return (h == 1) ? 1.0f : 0.0f;
    }
}

float SynthWavetableBank::harmonicPhase(WavetableId id, int h) noexcept {
    if (id == WavetableId::SuperSaw || id == WavetableId::LushString || id == WavetableId::GrittyReese) {
        // Spread phases deterministically to avoid spiky peak crest factor
        return static_cast<float>(std::fmod(static_cast<double>(h) * 1.61803398875, 1.0) * kTwoPi);
    }
    return 0.0f;
}

void SynthWavetableBank::generateTable(int tableIdx) {
    const auto id = static_cast<WavetableId>(tableIdx);

    for (int band = 0; band < kNumMipBands; ++band) {
        const int maxHarm = kBandMaxHarmonics[band];
        auto& dst = tables_[static_cast<size_t>(tableIdx)][static_cast<size_t>(band)];
        dst.fill(0.0f);

        for (int h = 1; h <= maxHarm; ++h) {
            const float amp = harmonicAmplitude(id, h);
            if (std::abs(amp) < 1.0e-6f) continue;

            // Lanczos / raised-cosine Gibbs window near band limit
            float gibbs = 1.0f;
            if (maxHarm > 4) {
                const float r = static_cast<float>(h) / static_cast<float>(maxHarm + 1);
                gibbs = 0.5f * (1.0f + std::cos(3.14159265f * r * r));
            }
            const float ph = harmonicPhase(id, h);
            const float wAmp = amp * gibbs;

            for (int i = 0; i < kTableSize; ++i) {
                const double theta = kTwoPi * static_cast<double>(h) * static_cast<double>(i) / static_cast<double>(kTableSize) + ph;
                dst[static_cast<size_t>(i)] += wAmp * static_cast<float>(std::sin(theta));
            }
        }

        // Normalize peak to 0.95f
        float peak = 0.0f;
        for (int i = 0; i < kTableSize; ++i) {
            peak = std::max(peak, std::abs(dst[static_cast<size_t>(i)]));
        }
        if (peak > 1.0e-6f) {
            const float inv = 0.95f / peak;
            for (int i = 0; i < kTableSize; ++i) {
                dst[static_cast<size_t>(i)] *= inv;
            }
        }
        dst[kTableSize] = dst[0];
    }
}

float SynthWavetableBank::sample(WavetableId id, float phase01, float freqHz, float sampleRate) const noexcept {
    const int idx = std::clamp(static_cast<int>(id), 0, kNumTables - 1);

    // Select mip band so maxHarm * freqHz <= 0.45 * sampleRate
    const float nyquistSafe = std::max(1000.0f, sampleRate * 0.45f);
    const float maxHarmAllowed = nyquistSafe / std::max(20.0f, freqHz);
    int band = 0;
    while (band < kNumMipBands - 1 && static_cast<float>(kBandMaxHarmonics[band]) > maxHarmAllowed) {
        ++band;
    }

    float p = phase01 - std::floor(phase01);
    if (p < 0.0f) p += 1.0f;
    const float fPos = p * static_cast<float>(kTableSize);
    const int i0 = static_cast<int>(fPos) & (kTableSize - 1);
    const float frac = fPos - std::floor(fPos);

    const auto& tbl = tables_[static_cast<size_t>(idx)][static_cast<size_t>(band)];
    return tbl[static_cast<size_t>(i0)] + frac * (tbl[static_cast<size_t>(i0 + 1)] - tbl[static_cast<size_t>(i0)]);
}

float SynthWavetableBank::sampleMorphed(WavetableId idA, WavetableId idB, float morph01,
                                        float phase01, float freqHz, float sampleRate) const noexcept {
    const float m = std::clamp(morph01, 0.0f, 1.0f);
    if (m <= 0.001f || idA == idB) {
        return sample(idA, phase01, freqHz, sampleRate);
    }
    if (m >= 0.999f) {
        return sample(idB, phase01, freqHz, sampleRate);
    }

    // Multi-frame wavetable scanning: scan smoothly from idA -> intermediate harmonic frame -> idB
    // so sweeping Morph / WT Pos with LFOs or Macros produces true evolving wavetable timbres.
    const int idxA = static_cast<int>(idA);
    const int idxB = static_cast<int>(idB);
    const int dist = std::abs(idxB - idxA);
    if (dist >= 2) {
        const auto midId = static_cast<WavetableId>((idxA + idxB) / 2);
        if (m < 0.5f) {
            const float t = m * 2.0f;
            const float a = sample(idA, phase01, freqHz, sampleRate);
            const float mid = sample(midId, phase01, freqHz, sampleRate);
            return a + t * (mid - a);
        } else {
            const float t = (m - 0.5f) * 2.0f;
            const float mid = sample(midId, phase01, freqHz, sampleRate);
            const float b = sample(idB, phase01, freqHz, sampleRate);
            return mid + t * (b - mid);
        }
    }

    const float a = sample(idA, phase01, freqHz, sampleRate);
    const float b = sample(idB, phase01, freqHz, sampleRate);
    return a + m * (b - a);
}

} // namespace angeldaw
