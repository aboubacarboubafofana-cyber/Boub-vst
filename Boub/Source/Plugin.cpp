#include <juce_audio_utils/juce_audio_utils.h>
#include "Tuner.h"

class BoubProcessor : public juce::AudioProcessor {
public:
    BoubProcessor()
        : AudioProcessor(BusesProperties().withInput("In", juce::AudioChannelSet::stereo(), true)
                                          .withOutput("Out", juce::AudioChannelSet::stereo(), true)),
          params(*this, nullptr, "BOUB", layout()) {}

    static juce::AudioProcessorValueTreeState::ParameterLayout layout() {
        using F = juce::AudioParameterFloat; using C = juce::AudioParameterChoice;
        juce::AudioProcessorValueTreeState::ParameterLayout p;
        auto add = [&p](const char* id, const char* name, float lo, float hi, float def) {
            p.add(std::make_unique<F>(juce::ParameterID{id, 1}, name, juce::NormalisableRange<float>(lo, hi), def));
        };
        p.add(std::make_unique<C>(juce::ParameterID{"key", 1}, "Tonalite",
              juce::StringArray{"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"}, 0));
        p.add(std::make_unique<C>(juce::ParameterID{"scale", 1}, "Gamme",
              juce::StringArray{"Chromatique","Majeur","Mineur"}, 2));
       #if BOUB_TPAIN
        add("drive", "Robot (saturation)", 0.f, 1.f, 0.25f);
        add("double", "Doubleur", 0.f, 1.f, 0.3f);
       #else
        add("speed", "Vitesse (ms)", 0.f, 200.f, 20.f);
        add("amount", "Correction", 0.f, 1.f, 1.f);
       #endif
        add("gain", "Volume (dB)", -24.f, 12.f, 0.f);
        return p;
    }

    void prepareToPlay(double sampleRate, int) override {
        sr = sampleRate; tuner.prepare(sr);
        dbl.assign(size_t(sr * 0.05) + 1, 0.f); pos = 0; phase = 0;
        setLatencySamples(tuner.latency());
    }
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& l) const override {
        const auto out = l.getMainOutputChannelSet();
        return out == l.getMainInputChannelSet()
            && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
    }
    void processBlock(juce::AudioBuffer<float>& b, juce::MidiBuffer&) override {
        juce::ScopedNoDenormals noDenormals;
        auto v = [this](const char* id) { return params.getRawParameterValue(id)->load(); };
        tuner.key = int(v("key")); tuner.scale = int(v("scale"));
       #if BOUB_TPAIN
        const float drive = v("drive"), width = v("double");
       #else
        tuner.speedMs = v("speed"); tuner.amount = v("amount");
       #endif
        const float gain = juce::Decibels::decibelsToGain(v("gain"));
        const int ch = b.getNumChannels();
        for (int i = 0; i < b.getNumSamples(); ++i) {
            float in = 0.f;
            for (int c = 0; c < ch; ++c) in += b.getSample(c, i) / float(ch);
            float y = tuner.process(in), side = 0.f;
           #if BOUB_TPAIN
            y = (1.f - drive) * y + drive * 0.6f * std::tanh(3.f * y);
            const int size = int(dbl.size());
            dbl[size_t(pos)] = y;
            phase += 0.6 / sr; if (phase >= 1.0) phase -= 1.0;
            const double delay = sr * (0.018 + 0.003 * std::sin(phase * juce::MathConstants<double>::twoPi));
            side = 0.5f * width * dbl[size_t((pos - int(delay) + size) % size)];
            pos = (pos + 1) % size;
           #endif
            for (int c = 0; c < ch; ++c)
                b.setSample(c, i, gain * (y + (c == 0 ? side : (ch > 1 ? -side : side))));
        }
    }
    juce::AudioProcessorEditor* createEditor() override { return new juce::GenericAudioProcessorEditor(*this); }
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.05; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& data) override {
        if (auto xml = params.copyState().createXml()) copyXmlToBinary(*xml, data);
    }
    void setStateInformation(const void* data, int size) override {
        if (auto xml = getXmlFromBinary(data, size)) params.replaceState(juce::ValueTree::fromXml(*xml));
    }
private:
    juce::AudioProcessorValueTreeState params;
    Tuner tuner;
    std::vector<float> dbl;
    int pos = 0; double phase = 0, sr = 44100;
};
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BoubProcessor(); }
