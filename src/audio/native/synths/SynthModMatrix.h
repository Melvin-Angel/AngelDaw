#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace angeldaw {

// =============================================================================
// Zero-Allocation Multi-Segment Envelope Generator (MSEG)
// Pre-allocated up to 16 breakpoints, tension curves, loop/one-shot, tempo sync.
// =============================================================================
class SynthMseg {
public:
    static constexpr int kMaxPoints = 16;

    enum class Mode : int {
        OneShot = 0,
        Loop = 1,
        Sustain = 2
    };

    struct Point {
        float time01 = 0.0f;   // 0..1 normalized
        float value = 0.0f;    // 0..1 output level
        float tension = 0.0f;  // -1 (concave) .. +1 (convex)
    };

    SynthMseg() {
        loadDefaultWobble();
    }

    void loadDefaultWobble() noexcept {
        numPoints_ = 5;
        points_[0] = { 0.00f, 0.00f, 0.35f };
        points_[1] = { 0.25f, 1.00f, -0.25f };
        points_[2] = { 0.50f, 0.25f, 0.25f };
        points_[3] = { 0.75f, 0.85f, -0.35f };
        points_[4] = { 1.00f, 0.00f, 0.00f };
    }

    void loadDefaultPluck() noexcept {
        numPoints_ = 3;
        points_[0] = { 0.00f, 1.00f, -0.65f };
        points_[1] = { 0.30f, 0.20f, -0.45f };
        points_[2] = { 1.00f, 0.00f, 0.00f };
    }

    void setPoint(int idx, float time01, float value, float tension = 0.0f) noexcept {
        if (idx < 0 || idx >= numPoints_) return;
        points_[static_cast<size_t>(idx)] = {
            std::clamp(time01, 0.0f, 1.0f),
            std::clamp(value, 0.0f, 1.0f),
            std::clamp(tension, -1.0f, 1.0f)
        };
    }

    void setNumPoints(int count) noexcept {
        numPoints_ = std::clamp(count, 2, kMaxPoints);
    }

    int getNumPoints() const noexcept { return numPoints_; }
    Point getPoint(int idx) const noexcept {
        return points_[static_cast<size_t>(std::clamp(idx, 0, numPoints_ - 1))];
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(8000.0, sampleRate);
        reset();
    }

    void reset() noexcept {
        phase_ = 0.0;
        active_ = true;
    }

    void trigger() noexcept {
        phase_ = 0.0;
        active_ = true;
    }

    float evaluateAt(float phase01) const noexcept {
        const float p = std::clamp(phase01, 0.0f, 1.0f);
        for (int i = 0; i < numPoints_ - 1; ++i) {
            const auto& a = points_[static_cast<size_t>(i)];
            const auto& b = points_[static_cast<size_t>(i + 1)];
            if (p <= b.time01 || i == numPoints_ - 2) {
                const float span = std::max(1e-5f, b.time01 - a.time01);
                float t = std::clamp((p - a.time01) / span, 0.0f, 1.0f);
                // Smooth exponential-like tension shaping
                const float curvePow = std::pow(2.0f, -a.tension * 2.0f);
                t = std::pow(t, curvePow);
                return a.value + t * (b.value - a.value);
            }
        }
        return points_[static_cast<size_t>(numPoints_ - 1)].value;
    }

    float process(Mode mode, float rateHz, bool tempoSync, double bpm, float syncBeats) noexcept {
        if (!active_) return points_[static_cast<size_t>(numPoints_ - 1)].value;
        const double hz = tempoSync
            ? (std::clamp(bpm, 20.0, 300.0) / 60.0) / std::max(0.0625, static_cast<double>(syncBeats))
            : std::clamp(static_cast<double>(rateHz), 0.05, 32.0);
        const float out = evaluateAt(static_cast<float>(phase_));
        phase_ += hz / sampleRate_;
        if (phase_ >= 1.0) {
            if (mode == Mode::Loop) {
                phase_ -= std::floor(phase_);
            } else {
                phase_ = 1.0;
                active_ = false;
            }
        }
        return out;
    }

private:
    double sampleRate_ = 44100.0;
    double phase_ = 0.0;
    bool active_ = true;
    int numPoints_ = 5;
    std::array<Point, kMaxPoints> points_{};
};

// =============================================================================
// Zero-Allocation Freeform Modulation Matrix (16 routings per synth instance)
// =============================================================================
enum class SynthModSource : int {
    None = 0,
    Env1 = 1,
    Env2,
    Env3,
    Lfo1,
    Lfo2,
    Mseg1,
    Velocity,
    ModWheel,
    PitchBend,
    Aftertouch,
    KeyTrack,
    Macro1,
    Macro2,
    Macro3,
    Macro4,
    Macro5,
    Macro6,
    Count
};

enum class SynthModDest : int {
    None = 0,
    Cutoff = 1,
    Resonance,
    Morph,
    FmDepth,
    Warp,
    Pitch,
    Pan,
    Volume,
    Drive,
    SubLevel,
    TextureLevel,
    Lfo1Rate,
    Lfo2Rate,
    Count
};

struct SynthModRoute {
    SynthModSource source = SynthModSource::None;
    SynthModDest dest = SynthModDest::None;
    float depth = 0.0f; // -1..+1 bipolar attenuverter
};

class SynthModMatrix {
public:
    static constexpr int kMaxRoutes = 16;

    void clear() noexcept {
        for (auto& r : routes_) r = SynthModRoute{};
    }

    void setRoute(int slot, SynthModSource src, SynthModDest dst, float depth) noexcept {
        if (slot < 0 || slot >= kMaxRoutes) return;
        routes_[static_cast<size_t>(slot)] = { src, dst, std::clamp(depth, -1.0f, 1.0f) };
    }

    SynthModRoute getRoute(int slot) const noexcept {
        return routes_[static_cast<size_t>(std::clamp(slot, 0, kMaxRoutes - 1))];
    }

    void computeOffsets(const std::array<float, static_cast<size_t>(SynthModSource::Count)>& sources,
                        std::array<float, static_cast<size_t>(SynthModDest::Count)>& outOffsets) const noexcept {
        outOffsets.fill(0.0f);
        for (const auto& r : routes_) {
            if (r.source == SynthModSource::None || r.dest == SynthModDest::None) continue;
            if (std::abs(r.depth) < 1e-5f) continue;
            const auto si = static_cast<size_t>(r.source);
            const auto di = static_cast<size_t>(r.dest);
            if (si < sources.size() && di < outOffsets.size()) {
                outOffsets[di] += sources[si] * r.depth;
            }
        }
    }

private:
    std::array<SynthModRoute, kMaxRoutes> routes_{};
};

} // namespace angeldaw
