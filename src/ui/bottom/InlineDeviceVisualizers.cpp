#include "InlineDeviceVisualizers.h"

#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

DeviceVisualizerType InlineDeviceVisualizer::detectType(const std::string& pluginId, const std::string& pluginName) {
    const auto idL = juce::String(pluginId).toLowerCase();
    const auto nmL = juce::String(pluginName).toLowerCase();

    if (idL == "stock:chorus_flanger" || nmL.contains("chorus") || nmL.contains("flanger")) {
        return DeviceVisualizerType::ChorusFlanger;
    }
    if (nmL.contains("just a sample") || nmL.contains("sampler")) {
        return DeviceVisualizerType::Sampler;
    }
    if (idL == "stock:eq" || nmL.contains("equalizer") || nmL.contains("eq-6") || nmL.contains("eq")) {
        return DeviceVisualizerType::EQ;
    }
    if (nmL.contains("limiter")) {
        return DeviceVisualizerType::Limiter;
    }
    if (idL == "stock:compressor" || nmL.contains("compressor") || nmL.contains("multi-comp") || nmL.contains("comp")) {
        return DeviceVisualizerType::Compressor;
    }
    if (nmL.contains("duskverb") || nmL.contains("reverb")) {
        return DeviceVisualizerType::Reverb;
    }
    if (nmL.contains("tape echo") || nmL.contains("delay") || nmL.contains("echo")) {
        return DeviceVisualizerType::Delay;
    }
    if (idL == "stock:saturator" || nmL.contains("angry pig") || nmL.contains("saturat") || nmL.contains("clipper")) {
        return DeviceVisualizerType::Saturator;
    }
    return DeviceVisualizerType::Generic;
}

InlineDeviceVisualizer::InlineDeviceVisualizer(DeviceVisualizerType type,
                                               std::shared_ptr<juce::AudioPluginInstance> instance)
    : type_(type), instance_(std::move(instance)) {
}

juce::AudioProcessorParameter* InlineDeviceVisualizer::findParamLike(std::initializer_list<const char*> needles) const {
    if (!instance_) return nullptr;
    const auto& params = instance_->getParameters();
    for (const char* needle : needles) {
        for (auto* p : params) {
            if (p && p->getName(48).containsIgnoreCase(needle)) {
                return p;
            }
        }
    }
    return nullptr;
}

float InlineDeviceVisualizer::getParamNorm(std::initializer_list<const char*> needles, float fallback) const {
    if (auto* p = findParamLike(needles)) {
        return std::clamp(p->getValue(), 0.0f, 1.0f);
    }
    return fallback;
}

void InlineDeviceVisualizer::setParamNorm(std::initializer_list<const char*> needles, float norm) {
    if (auto* p = findParamLike(needles)) {
        p->setValueNotifyingHost(std::clamp(norm, 0.0f, 1.0f));
        repaint();
    }
}

void InlineDeviceVisualizer::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(b, 3.0f);
    g.setColour(Palette::border.withAlpha(0.75f));
    g.drawRoundedRectangle(b, 3.0f, 1.0f);

    if (b.getWidth() < 24.0f || b.getHeight() < 18.0f) return;

    const float x0 = b.getX() + 4.0f;
    const float y0 = b.getY() + 4.0f;
    const float w = b.getWidth() - 8.0f;
    const float h = b.getHeight() - 8.0f;
    const float midY = y0 + h * 0.5f;

    // Subtle grid lines
    g.setColour(Palette::border.withAlpha(0.35f));
    g.drawLine(x0, midY, x0 + w, midY, 1.0f);

    if (type_ == DeviceVisualizerType::EQ) {
        const float lg = getParamNorm({"low gain", "g0", "gain 1"}, 0.5f) - 0.5f;
        const float lmg = getParamNorm({"lowmid gain", "g1", "gain 2"}, 0.5f) - 0.5f;
        const float hmg = getParamNorm({"highmid gain", "g2", "gain 3"}, 0.5f) - 0.5f;
        const float hg = getParamNorm({"high gain", "g3", "gain 4"}, 0.5f) - 0.5f;

        juce::Path curve;
        const int steps = 40;
        for (int i = 0; i <= steps; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(steps);
            const float lowShelf = lg * (1.0f - std::tanh((t - 0.2f) * 6.0f)) * 0.5f;
            const float lmBell = lmg * std::exp(-std::pow((t - 0.35f) / 0.14f, 2.0f));
            const float hmBell = hmg * std::exp(-std::pow((t - 0.65f) / 0.14f, 2.0f));
            const float highShelf = hg * (1.0f + std::tanh((t - 0.8f) * 6.0f)) * 0.5f;
            const float total = std::clamp(lowShelf + lmBell + hmBell + highShelf, -0.95f, 0.95f);
            const float px = x0 + t * w;
            const float py = midY - total * (h * 0.44f);
            if (i == 0) curve.startNewSubPath(px, py);
            else curve.lineTo(px, py);
        }
        g.setColour(Palette::accentTeal);
        g.strokePath(curve, juce::PathStrokeType(1.75f));

        // Band handles
        const float bx[4] = { 0.15f, 0.35f, 0.65f, 0.85f };
        const float bg[4] = { lg, lmg, hmg, hg };
        for (int i = 0; i < 4; ++i) {
            const float px = x0 + bx[i] * w;
            const float py = midY - bg[i] * (h * 0.44f);
            g.setColour(i == activeEqBand_ ? Palette::accentAmber : Palette::textPrimary);
            g.fillEllipse(px - 3.0f, py - 3.0f, 6.0f, 6.0f);
        }
    } else if (type_ == DeviceVisualizerType::Compressor || type_ == DeviceVisualizerType::Limiter) {
        const float threshNorm = getParamNorm({"threshold", "thresh"}, 0.6f);
        const float ratioNorm = (type_ == DeviceVisualizerType::Limiter) ? 0.98f : getParamNorm({"ratio"}, 0.25f);
        const float ratio = 1.0f + ratioNorm * 19.0f;

        juce::Path curve;
        const int steps = 28;
        for (int i = 0; i <= steps; ++i) {
            const float inNorm = static_cast<float>(i) / static_cast<float>(steps);
            float outNorm = inNorm;
            if (inNorm > threshNorm) {
                outNorm = threshNorm + (inNorm - threshNorm) / ratio;
            }
            const float px = x0 + inNorm * (w - 10.0f);
            const float py = (y0 + h) - outNorm * h;
            if (i == 0) curve.startNewSubPath(px, py);
            else curve.lineTo(px, py);
        }
        g.setColour(Palette::accentAmber);
        g.strokePath(curve, juce::PathStrokeType(1.75f));

        // Live GR meter if StockCompressorProcessor
        float grNorm = 0.0f;
        if (auto* comp = dynamic_cast<StockCompressorProcessor*>(instance_.get())) {
            grNorm = std::clamp(comp->getGainReductionDb() / 24.0f, 0.0f, 1.0f);
        }
        g.setColour(Palette::panelBg);
        g.fillRect(x0 + w - 6.0f, y0, 5.0f, h);
        g.setColour(Palette::accentRed);
        g.fillRect(x0 + w - 6.0f, y0, 5.0f, h * grNorm);
    } else if (type_ == DeviceVisualizerType::Saturator) {
        const float driveNorm = getParamNorm({"drive", "gain"}, 0.35f);
        const float drive = 1.0f + driveNorm * 8.0f;
        juce::Path curve;
        const int steps = 32;
        for (int i = 0; i <= steps; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(steps);
            const float x = (t * 2.0f - 1.0f);
            const float y = std::tanh(x * drive) / std::max(0.1f, std::tanh(drive));
            const float px = x0 + t * w;
            const float py = midY - y * (h * 0.44f);
            if (i == 0) curve.startNewSubPath(px, py);
            else curve.lineTo(px, py);
        }
        g.setColour(Palette::accentRed.brighter(0.2f));
        g.strokePath(curve, juce::PathStrokeType(1.75f));
    } else if (type_ == DeviceVisualizerType::Reverb) {
        const float decay = getParamNorm({"decay", "time", "size"}, 0.5f);
        const float preDelay = getParamNorm({"pre", "predelay"}, 0.1f);
        juce::Path env;
        const float startX = x0 + preDelay * (w * 0.25f);
        env.startNewSubPath(startX, y0 + h);
        env.lineTo(startX + 4.0f, y0 + 4.0f);
        const int steps = 24;
        for (int i = 1; i <= steps; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(steps);
            const float amp = std::exp(-t * (4.5f - decay * 3.2f));
            const float px = startX + 4.0f + t * (w - (startX - x0) - 4.0f);
            const float py = (y0 + h) - amp * (h - 4.0f);
            env.lineTo(px, py);
        }
        env.lineTo(x0 + w, y0 + h);
        g.setColour(Palette::accentTeal.withAlpha(0.35f));
        g.fillPath(env);
        g.setColour(Palette::accentTeal);
        g.strokePath(env, juce::PathStrokeType(1.5f));
    } else if (type_ == DeviceVisualizerType::Delay) {
        const float fb = getParamNorm({"feedback", "fb"}, 0.45f);
        const float time = getParamNorm({"time", "delay"}, 0.4f);
        const int taps = 6;
        const float spacing = std::max(6.0f, (w - 8.0f) * (0.10f + 0.12f * time));
        float amp = 0.9f;
        for (int i = 0; i < taps; ++i) {
            const float tx = x0 + 4.0f + i * spacing;
            if (tx > x0 + w - 4.0f) break;
            const float barH = h * amp;
            g.setColour(Palette::accentAmber.withAlpha(0.45f + 0.5f * amp));
            g.fillRoundedRectangle(tx, y0 + h - barH, 4.0f, barH, 1.5f);
            amp *= (0.35f + 0.55f * fb);
        }
    } else if (type_ == DeviceVisualizerType::ChorusFlanger) {
        const float depth = getParamNorm({"depth"}, 0.5f);
        const float phaseNorm = getParamNorm({"phase"}, 0.5f);
        const float phaseRad = phaseNorm * 3.14159f;
        juce::Path pL, pR;
        const int steps = 36;
        for (int i = 0; i <= steps; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(steps);
            const float a = t * 6.28318f * 1.5f;
            const float yL = midY - std::sin(a) * depth * (h * 0.42f);
            const float yR = midY - std::sin(a + phaseRad) * depth * (h * 0.42f);
            const float px = x0 + t * w;
            if (i == 0) { pL.startNewSubPath(px, yL); pR.startNewSubPath(px, yR); }
            else { pL.lineTo(px, yL); pR.lineTo(px, yR); }
        }
        g.setColour(Palette::accentTeal);
        g.strokePath(pL, juce::PathStrokeType(1.5f));
        g.setColour(Palette::accentAmber);
        g.strokePath(pR, juce::PathStrokeType(1.5f));
    } else if (type_ == DeviceVisualizerType::Sampler) {
        g.setColour(Palette::accentTeal.withAlpha(0.75f));
        const int bars = 24;
        const float bw = w / static_cast<float>(bars);
        for (int i = 0; i < bars; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(bars);
            const float env = std::exp(-t * 2.2f) * (0.4f + 0.6f * std::abs(std::sin(i * 1.7f)));
            const float bh = env * (h * 0.85f);
            g.fillRect(x0 + i * bw + 0.5f, midY - bh * 0.5f, std::max(1.5f, bw - 1.5f), bh);
        }
    }
}

void InlineDeviceVisualizer::mouseDown(const juce::MouseEvent& e) {
    if (type_ == DeviceVisualizerType::EQ) {
        const float bx[4] = { 0.15f, 0.35f, 0.65f, 0.85f };
        const float nx = std::clamp(static_cast<float>(e.x) / std::max(1.0f, static_cast<float>(getWidth())), 0.0f, 1.0f);
        int best = 0;
        float bestDist = 99.0f;
        for (int i = 0; i < 4; ++i) {
            const float d = std::abs(nx - bx[i]);
            if (d < bestDist) { bestDist = d; best = i; }
        }
        activeEqBand_ = best;
        mouseDrag(e);
    } else if (type_ == DeviceVisualizerType::Sampler && e.getNumberOfClicks() >= 2) {
        if (onOpenNativeUiRequested) onOpenNativeUiRequested();
    }
}

void InlineDeviceVisualizer::mouseDrag(const juce::MouseEvent& e) {
    if (type_ == DeviceVisualizerType::EQ) {
        const float ny = 1.0f - std::clamp(static_cast<float>(e.y) / std::max(1.0f, static_cast<float>(getHeight())), 0.0f, 1.0f);
        switch (activeEqBand_) {
            case 0: setParamNorm({"low gain", "g0", "gain 1"}, ny); break;
            case 1: setParamNorm({"lowmid gain", "g1", "gain 2"}, ny); break;
            case 2: setParamNorm({"highmid gain", "g2", "gain 3"}, ny); break;
            case 3: setParamNorm({"high gain", "g3", "gain 4"}, ny); break;
            default: break;
        }
    } else if (type_ == DeviceVisualizerType::Compressor || type_ == DeviceVisualizerType::Limiter) {
        const float nx = std::clamp(static_cast<float>(e.x) / std::max(1.0f, static_cast<float>(getWidth())), 0.0f, 1.0f);
        setParamNorm({"threshold", "thresh"}, nx);
    } else if (type_ == DeviceVisualizerType::Saturator) {
        const float ny = 1.0f - std::clamp(static_cast<float>(e.y) / std::max(1.0f, static_cast<float>(getHeight())), 0.0f, 1.0f);
        setParamNorm({"drive", "gain"}, ny);
    }
}

} // namespace angeldaw
