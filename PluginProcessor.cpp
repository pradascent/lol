#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <array>
#include <cmath>

namespace
{
constexpr int tableSize = 2048;
struct WaveBank
{
    std::array<std::array<float, tableSize + 1>, 5> waves{};
    WaveBank()
    {
        for (int i = 0; i <= tableSize; ++i)
        {
            const double ph = juce::MathConstants<double>::twoPi * (double)i / tableSize;
            waves[0][(size_t)i] = (float)std::sin(ph);
            double saw = 0.0, square = 0.0, bright = 0.0;
            for (int h = 1; h <= 64; ++h)
            {
                const double s = std::sin(ph * h);
                saw += s / h;
                if ((h & 1) != 0) square += s / h;
                bright += s / std::sqrt((double)h);
            }
            waves[1][(size_t)i] = (float)(-2.0 * saw / juce::MathConstants<double>::pi);
            waves[2][(size_t)i] = (float)(4.0 * square / juce::MathConstants<double>::pi);
            waves[3][(size_t)i] = (float)(8.0 / (juce::MathConstants<double>::pi * juce::MathConstants<double>::pi) *
                (std::sin(ph) - std::sin(ph * 3.0) / 9.0 + std::sin(ph * 5.0) / 25.0));
            waves[4][(size_t)i] = (float)(bright / 5.0);
        }
        for (auto& table : waves)
        {
            float peak = 0.0f;
            for (int i = 0; i < tableSize; ++i) peak = juce::jmax(peak, std::abs(table[(size_t)i]));
            if (peak > 0.0f) for (int i = 0; i <= tableSize; ++i) table[(size_t)i] /= peak;
        }
    }
    float read(int wave, double phase) const
    {
        const auto& t = waves[(size_t)juce::jlimit(0, 4, wave)];
        const double pos = (phase - std::floor(phase)) * tableSize;
        const int index = (int)pos;
        const float frac = (float)(pos - index);
        return t[(size_t)index] + (t[(size_t)index + 1] - t[(size_t)index]) * frac;
    }
};

class LOLSound final : public juce::SynthesiserSound
{
public:
    bool appliesToNote(int) override { return true; }
    bool appliesToChannel(int) override { return true; }
};

class LOLVoice final : public juce::SynthesiserVoice
{
public:
    explicit LOLVoice(juce::AudioProcessorValueTreeState& s) : state(s) {}
    bool canPlaySound(juce::SynthesiserSound* sound) override { return sound != nullptr; }
    void setCurrentPlaybackSampleRate(double sr) override
    {
        juce::SynthesiserVoice::setCurrentPlaybackSampleRate(sr);
        envelope.setSampleRate(sr);
    }
    void startNote(int note, float velocity, juce::SynthesiserSound*, int) override
    {
        frequency = juce::MidiMessage::getMidiNoteInHertz(note);
        amplitude = velocity;
        phaseA = phaseB = phaseC = phaseSub = 0.0;
        filterState = 0.0f;
        updateEnvelope();
        envelope.noteOn();
        releasing = false;
    }
    void stopNote(float, bool tail) override
    {
        if (tail) { updateEnvelope(); envelope.noteOff(); releasing = true; }
        else { envelope.reset(); clearCurrentNote(); }
    }
    void pitchWheelMoved(int) override {}
    void controllerMoved(int, int) override {}
    void renderNextBlock(juce::AudioBuffer<float>& out, int start, int count) override
    {
        if (!isVoiceActive()) return;
        auto* left = out.getWritePointer(0);
        auto* right = out.getNumChannels() > 1 ? out.getWritePointer(1) : nullptr;
        const double sr = juce::jmax(1.0, getSampleRate());
        const int a = (int)*state.getRawParameterValue("SHAPE_A");
        const int b = (int)*state.getRawParameterValue("SHAPE_B");
        const float mix = *state.getRawParameterValue("OSC_MIX");
        const float fm = *state.getRawParameterValue("FM");
        const float sub = *state.getRawParameterValue("SUB");
        const float drive = *state.getRawParameterValue("DRIVE");
        const float cutoff = *state.getRawParameterValue("CUTOFF");
        const float resonance = *state.getRawParameterValue("RESONANCE");
        const float movement = *state.getRawParameterValue("MOVEMENT");
        const float levelC = *state.getRawParameterValue("OSC_C");
        const float detune = *state.getRawParameterValue("DETUNE");
        updateEnvelope();
        const double incA = frequency / sr;
        const double incB = frequency * (1.0 + movement * 0.12) / sr;
        const double incC = frequency * std::pow(2.0, detune / 1200.0) / sr;
        const double incSub = (frequency * 0.5) / sr;
        const float alpha = 1.0f - std::exp(-juce::MathConstants<float>::twoPi * juce::jlimit(25.0f, (float)(sr * 0.45), cutoff) / (float)sr);
        const float gain = 1.0f + drive * 28.0f;
        const float norm = 1.0f / std::tanh(gain);
        for (int i = 0; i < count; ++i)
        {
            const float env = envelope.getNextSample();
            if (releasing && env < 0.00002f) { clearCurrentNote(); break; }
            const float mod = std::sin((float)(juce::MathConstants<double>::twoPi * phaseB));
            const float oscA = bank.read(a, phaseA + mod * fm * 0.25);
            const float oscB = bank.read(b, phaseB);
            const float oscC = bank.read(4, phaseC);
            const float subSample = (float)std::sin(juce::MathConstants<double>::twoPi * phaseSub);
            const float main = (oscA * (1.0f - mix) + oscB * mix) * (1.0f - levelC * 0.35f) + oscC * levelC * 0.35f;
            const float driven = std::tanh((main + subSample * sub * 0.8f) * gain) * norm;
            filterState += alpha * (driven - filterState);
            const float filtered = filterState + (driven - filterState) * resonance * 0.45f;
            const float sample = filtered * env * amplitude * 0.18f;
            left[start + i] += sample;
            if (right != nullptr) right[start + i] += sample;
            phaseA += incA; phaseB += incB; phaseC += incC; phaseSub += incSub;
            phaseA -= std::floor(phaseA); phaseB -= std::floor(phaseB);
            phaseC -= std::floor(phaseC); phaseSub -= std::floor(phaseSub);
        }
    }
private:
    void updateEnvelope()
    {
        envelope.setParameters({ *state.getRawParameterValue("ATTACK"), *state.getRawParameterValue("DECAY"),
            *state.getRawParameterValue("SUSTAIN"), *state.getRawParameterValue("RELEASE") });
    }
    static const WaveBank bank;
    juce::AudioProcessorValueTreeState& state;
    juce::ADSR envelope;
    double frequency = 110.0, phaseA = 0.0, phaseB = 0.0, phaseC = 0.0, phaseSub = 0.0;
    float amplitude = 0.0f, filterState = 0.0f;
    bool releasing = false;
};
const WaveBank LOLVoice::bank{};
}

LOLAudioProcessor::LOLAudioProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "PARAMETERS", createParameterLayout())
{
    for (int i = 0; i < 16; ++i) synth.addVoice(new LOLVoice(parameters));
    synth.addSound(new LOLSound());
}

juce::AudioProcessorValueTreeState::ParameterLayout LOLAudioProcessor::createParameterLayout()
{
    using F = juce::AudioParameterFloat;
    using C = juce::AudioParameterChoice;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    p.push_back(std::make_unique<C>("SHAPE_A", "OSC A Shape", juce::StringArray{ "Sine", "Saw", "Square", "Triangle", "Bright" }, 1));
    p.push_back(std::make_unique<C>("SHAPE_B", "OSC B Shape", juce::StringArray{ "Sine", "Saw", "Square", "Triangle", "Bright" }, 4));
    p.push_back(std::make_unique<F>("OSC_MIX", "OSC Mix", 0.0f, 1.0f, 0.35f));
    p.push_back(std::make_unique<F>("FM", "FM Amount", 0.0f, 1.0f, 0.25f));
    p.push_back(std::make_unique<F>("SUB", "Sub Level", 0.0f, 1.0f, 0.45f));
    p.push_back(std::make_unique<F>("DRIVE", "Drive", 0.0f, 1.0f, 0.2f));
    p.push_back(std::make_unique<F>("CUTOFF", "Filter Cutoff", juce::NormalisableRange<float>(80.0f, 18000.0f, 1.0f, 0.35f), 12000.0f));
    p.push_back(std::make_unique<F>("RESONANCE", "Resonance", 0.0f, 1.0f, 0.1f));
    p.push_back(std::make_unique<F>("MOVEMENT", "Osc Movement", 0.0f, 1.0f, 0.2f));
    p.push_back(std::make_unique<F>("ATTACK", "Attack", juce::NormalisableRange<float>(0.001f, 2.0f, 0.001f, 0.35f), 0.01f));
    p.push_back(std::make_unique<F>("DECAY", "Decay", juce::NormalisableRange<float>(0.01f, 3.0f, 0.001f, 0.35f), 0.35f));
    p.push_back(std::make_unique<F>("SUSTAIN", "Sustain", 0.0f, 1.0f, 0.8f));
    p.push_back(std::make_unique<F>("RELEASE", "Release", juce::NormalisableRange<float>(0.01f, 8.0f, 0.001f, 0.35f), 0.6f));
    p.push_back(std::make_unique<F>("OSC_C", "Oscillator C", 0.0f, 1.0f, 0.0f));
    p.push_back(std::make_unique<F>("DETUNE", "Osc C Detune", -24.0f, 24.0f, 7.0f));
    p.push_back(std::make_unique<F>("REVERB", "Reverb Mix", 0.0f, 1.0f, 0.12f));
    return { p.begin(), p.end() };
}

void LOLAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused(samplesPerBlock);
    synth.setCurrentPlaybackSampleRate(sampleRate);
    reverb.reset();
    reverbParams.roomSize = 0.55f; reverbParams.damping = 0.45f;
    reverbParams.wetLevel = 0.25f; reverbParams.dryLevel = 0.75f;
    reverbParams.width = 1.0f; reverbParams.freezeMode = 0.0f;
    reverb.setParameters(reverbParams);
}
void LOLAudioProcessor::releaseResources() { reverb.reset(); }
void LOLAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear(ch, 0, buffer.getNumSamples());

    synth.renderNextBlock(buffer, midi, 0, buffer.getNumSamples());

    const float wet = *parameters.getRawParameterValue("REVERB");

    if (wet > 0.0001f)
    {
        reverbParams.wetLevel = wet * 0.45f;
        reverbParams.dryLevel = 1.0f - wet * 0.25f;
        reverb.setParameters(reverbParams);

        juce::dsp::AudioBlock<float> audioBlock(buffer);
        juce::dsp::ProcessContextReplacing<float> context(audioBlock);
        reverb.process(context);
    }

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        buffer.applyGain(ch, 0, buffer.getNumSamples(), 0.9f);
}

void LOLAudioProcessor::randomize()
{
    auto& r = juce::Random::getSystemRandom();
    auto set = [this](const char* id, float v) { if (auto* p = parameters.getParameter(id)) p->setValueNotifyingHost(p->convertTo0to1(v)); };
    auto range = [&r](float a, float b) { return a + r.nextFloat() * (b - a); };
    for (auto id : { "SHAPE_A", "SHAPE_B" }) if (auto* p = parameters.getParameter(id)) p->setValueNotifyingHost((float)r.nextInt(5) / 4.0f);
    set("OSC_MIX", range(0.0f, 1.0f)); set("FM", range(0.0f, 0.9f)); set("SUB", range(0.0f, 0.8f));
    set("DRIVE", range(0.05f, 0.9f)); set("CUTOFF", range(300.0f, 16000.0f)); set("RESONANCE", range(0.0f, 0.8f));
    set("MOVEMENT", range(0.0f, 1.0f)); set("ATTACK", range(0.001f, 0.25f)); set("DECAY", range(0.05f, 1.8f));
    set("SUSTAIN", range(0.0f, 1.0f)); set("RELEASE", range(0.15f, 4.0f)); set("OSC_C", range(0.0f, 1.0f));
    set("DETUNE", range(-18.0f, 18.0f)); set("REVERB", range(0.0f, 0.45f));
}

juce::AudioProcessorEditor* LOLAudioProcessor::createEditor() { return new LOLAudioProcessorEditor(*this); }
void LOLAudioProcessor::getStateInformation(juce::MemoryBlock& dest)
{
    auto state = parameters.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, dest);
}
void LOLAudioProcessor::setStateInformation(const void* data, int size)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, size));
    if (xml && xml->hasTagName(parameters.state.getType())) parameters.replaceState(juce::ValueTree::fromXml(*xml));
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LOLAudioProcessor(); }
