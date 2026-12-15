// Diagnostic probe: loads bundled VST3s and measures output for a sine input under different bus configs.
#include <juce_audio_processors/juce_audio_processors.h>
#include <iostream>

using namespace juce;

static float processAndPeak(AudioPluginInstance& p, int chans, int blocks = 40, int bs = 512) {
    AudioBuffer<float> buf(chans, bs);
    MidiBuffer midi;
    float peak = 0.0f;
    double phase = 0.0;
    for (int b = 0; b < blocks; ++b) {
        for (int c = 0; c < chans; ++c)
            for (int i = 0; i < bs; ++i)
                buf.setSample(c, i, c < 2 ? 0.5f * (float) std::sin(phase + i * 2.0 * MathConstants<double>::pi * 440.0 / 44100.0) : 0.0f);
        phase += bs * 2.0 * MathConstants<double>::pi * 440.0 / 44100.0;
        p.processBlock(buf, midi);
        if (b > blocks / 2) peak = std::max(peak, buf.getMagnitude(0, 0, bs));
    }
    return peak;
}

int main(int argc, char** argv) {
    ScopedJuceInitialiser_GUI init;
    VST3PluginFormat fmt;
    for (int a = 1; a < argc; ++a) {
        OwnedArray<PluginDescription> descs;
        fmt.findAllTypesForFile(descs, argv[a]);
        for (auto* d : descs) {
            String err;
            auto inst = fmt.createInstanceFromDescription(*d, 44100.0, 512, err);
            std::cout << "=== " << d->name << " err='" << err << "'\n";
            if (!inst) continue;
            std::cout << " in buses " << inst->getBusCount(true) << " out buses " << inst->getBusCount(false)
                      << " totalIn " << inst->getTotalNumInputChannels() << " totalOut " << inst->getTotalNumOutputChannels() << "\n";
            for (int i = 0; i < inst->getBusCount(true); ++i) {
                auto* b = inst->getBus(true, i);
                std::cout << "  IN bus " << i << " '" << b->getName() << "' enabled=" << b->isEnabled() << " ch=" << b->getNumberOfChannels()
                          << " defaultLayout=" << b->getDefaultLayout().getDescription() << "\n";
            }
            for (int i = 0; i < inst->getBusCount(false); ++i) {
                auto* b = inst->getBus(false, i);
                std::cout << "  OUT bus " << i << " '" << b->getName() << "' enabled=" << b->isEnabled() << " ch=" << b->getNumberOfChannels() << "\n";
            }
            inst->prepareToPlay(44100.0, 512);
            const int need = std::max(inst->getTotalNumInputChannels(), inst->getTotalNumOutputChannels());
            std::cout << " latency " << inst->getLatencySamples() << " need " << need << "\n";
            std::cout << " peak(2ch buf) " << processAndPeak(*inst, 2) << "\n";
            std::cout << " peak(need buf) " << processAndPeak(*inst, std::max(2, need)) << "\n";
            // Try disabling aux input buses
            inst->releaseResources();
            for (int i = 1; i < inst->getBusCount(true); ++i) inst->getBus(true, i)->enable(false);
            for (int i = 1; i < inst->getBusCount(false); ++i) inst->getBus(false, i)->enable(false);
            inst->prepareToPlay(44100.0, 512);
            std::cout << " after disabling aux: totalIn " << inst->getTotalNumInputChannels() << " totalOut " << inst->getTotalNumOutputChannels() << "\n";
            std::cout << " peak(2ch buf) " << processAndPeak(*inst, 2) << "\n";
        }
    }
    return 0;
}
