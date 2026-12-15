#pragma once

#include <array>
#include <atomic>
#include <memory>
#include <string>
#include <vector>
#include <juce_audio_processors/juce_audio_processors.h>

namespace angeldaw {

struct DiscoveredPluginInfo;

class StockFloatParam : public juce::AudioPluginInstance::HostedParameter {
public:
    StockFloatParam(juce::String paramId,
                    juce::String paramName,
                    juce::String unitLabel,
                    float minVal,
                    float maxVal,
                    float defaultActualVal,
                    bool isLogarithmic = false);

    juce::String getParameterID() const override { return id_; }
    float getValue() const override { return normVal_.load(std::memory_order_relaxed); }
    void setValue(float newValue) override;
    float getDefaultValue() const override { return defaultNorm_; }
    juce::String getName(int maximumStringLength) const override { return name_.substring(0, maximumStringLength); }
    juce::String getLabel() const override { return unit_; }
    juce::String getText(float value, int maximumStringLength) const override;
    float getValueForText(const juce::String& text) const override;

    float getActualValue() const noexcept { return normToActual(normVal_.load(std::memory_order_relaxed)); }
    float normToActual(float norm) const noexcept;
    float actualToNorm(float actual) const noexcept;

private:
    juce::String id_;
    juce::String name_;
    juce::String unit_;
    float minVal_ = 0.0f;
    float maxVal_ = 1.0f;
    float defaultNorm_ = 0.5f;
    bool isLog_ = false;
    std::atomic<float> normVal_{0.5f};
};

class StockPluginBase : public juce::AudioPluginInstance {
public:
    StockPluginBase(std::string pluginId, std::string pluginName, bool hasSidechainBus = false);
    ~StockPluginBase() override = default;

    void fillInPluginDescription(juce::PluginDescription& desc) const override;
    const juce::String getName() const override { return pluginName_; }

    void prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    bool hasEditor() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

protected:
    StockFloatParam* addFloatParam(const juce::String& id,
                                   const juce::String& name,
                                   const juce::String& unit,
                                   float minVal,
                                   float maxVal,
                                   float defaultVal,
                                   bool isLog = false);

    std::string pluginId_;
    juce::String pluginName_;
    double sampleRate_ = 44100.0;
    std::vector<StockFloatParam*> floatParams_;
};

class StockEqProcessor final : public StockPluginBase {
public:
    StockEqProcessor();
    void prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;

private:
    struct Biquad {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
        float z1 = 0.0f, z2 = 0.0f;
        void reset() noexcept { z1 = z2 = 0.0f; }
        float process(float x) noexcept {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    void updateFiltersIfNeeded() noexcept;

    std::array<std::array<Biquad, 4>, 2> bands_{};
    std::array<float, 8> lastParamVals_{};
    StockFloatParam* lowFreq_ = nullptr;
    StockFloatParam* lowGain_ = nullptr;
    StockFloatParam* lowMidFreq_ = nullptr;
    StockFloatParam* lowMidGain_ = nullptr;
    StockFloatParam* highMidFreq_ = nullptr;
    StockFloatParam* highMidGain_ = nullptr;
    StockFloatParam* highFreq_ = nullptr;
    StockFloatParam* highGain_ = nullptr;
};

class StockCompressorProcessor final : public StockPluginBase {
public:
    StockCompressorProcessor();
    void prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;
    float getGainReductionDb() const noexcept { return lastGrDb_.load(std::memory_order_relaxed); }

private:
    float env_ = 0.0f;
    std::atomic<float> lastGrDb_{0.0f};
    StockFloatParam* thresh_ = nullptr;
    StockFloatParam* ratio_ = nullptr;
    StockFloatParam* attackMs_ = nullptr;
    StockFloatParam* releaseMs_ = nullptr;
    StockFloatParam* makeupDb_ = nullptr;
    StockFloatParam* mixPct_ = nullptr;
};

class StockSaturatorProcessor final : public StockPluginBase {
public:
    StockSaturatorProcessor();
    void prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;

private:
    std::array<float, 2> lpfState_{ 0.0f, 0.0f };
    StockFloatParam* driveDb_ = nullptr;
    StockFloatParam* toneHz_ = nullptr;
    StockFloatParam* mixPct_ = nullptr;
    StockFloatParam* outputDb_ = nullptr;
};

class ChorusFlangerProcessor final : public StockPluginBase {
public:
    ChorusFlangerProcessor();
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    void prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;

    float getLfoLeft() const noexcept { return lastLfoL_.load(std::memory_order_relaxed); }
    float getLfoRight() const noexcept { return lastLfoR_.load(std::memory_order_relaxed); }

private:
    std::vector<float> delayBufL_;
    std::vector<float> delayBufR_;
    int writeHead_ = 0;
    float lfoPhase_ = 0.0f;
    float fbLeft_ = 0.0f;
    float fbRight_ = 0.0f;
    std::atomic<float> lastLfoL_{0.0f};
    std::atomic<float> lastLfoR_{0.0f};

    StockFloatParam* mode_ = nullptr;      // 0 = Chorus, 1 = Flanger
    StockFloatParam* rateHz_ = nullptr;    // 0.1..20 Hz
    StockFloatParam* depth_ = nullptr;     // 0..1
    StockFloatParam* phaseDeg_ = nullptr;  // 0..180 deg
    StockFloatParam* feedback_ = nullptr;  // 0..0.95
    StockFloatParam* dryWet_ = nullptr;    // 0..100 %
};

std::vector<DiscoveredPluginInfo> getBuiltInStockPlugins();
std::shared_ptr<juce::AudioPluginInstance> createStockPluginInstance(const std::string& pluginId);

} // namespace angeldaw
