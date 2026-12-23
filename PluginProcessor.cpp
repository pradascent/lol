#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <array>
#include <cmath>

namespace
{
constexpr int tableSize = 2048;

struct WaveBank
{
    std::array<std::array<float, tableSize + 1>, 5> waves {};

    WaveBank()
    {
        for (int i = 0; i <= tableSize; ++i)
        {
            const double p = (double)i / (double)tableSize;
            const double ph = juce::MathConstants<double>::twoPi * p;
            waves[0][(size_t)i] = (float)std::sin(ph);

            double saw = 0.0, square = 0.0, bright = 0.0;
            for (int h = 1; h <= 64; ++h)
            {
                saw += std::sin(ph * h) / (double)h;
                if ((h & 1) != 0) square += std::sin(ph * h) / (double)h;
                bright += std::sin(ph * h) / std::sqrt((double)h);
            }
            waves[1][(size_t)i] = (float)(-2.0 * saw / juce::MathConstants<double>::pi);
            waves[2][(size_t)i] = (float)(4.0 * square / juce::MathConstants<double>::pi);
            waves[3][(size_t)i] = (float)(8.0 * std::pow(juce::MathConstants<double>::pi, -2.0) *
                (std::sin(ph) - std::sin(ph * 3.0) / 9.0 + std::sin(ph * 5.0) / 25.0));
            waves[4][(size_t)i] = (float)(bright / 5.0);
        }

        for (auto& table : waves)
        {
            float peak = 0.0f;
            for (int i = 0; i < tableSize; ++i)
                peak = juce::jmax(peak, std::abs(table[(size_t)i]));
            if (peak > 0.0f)
                for (int i = 0; i <= tableSize; ++i)
                    table[(size_t)i] /= peak;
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
    explicit LOLVoice(juce::AudioProcessorValueTreeState& state) : apvts(state) {}

    bool canPlaySound(juce::SynthesiserSound* sound) override
    {
        return dynamic_cast<LOLSound*>(sound) != nullptr;
    }

    void startNote(int midiNote, float velocity, juce::SynthesiserSound*, int) override
    {
        frequency = juce::MidiMessage::getMidiNoteInHertz(midiNote);
        amplitude = velocity;
        phaseA = phaseB = phaseSub = 0.0;
        envelope.noteOn();
        filterState = 0.0f;
        noteIsReleasing = false;
    }

    void stopNote(float, bool allowTailOff) override
    {
        if (allowTailOff)
        {
            envelope.noteOff();
            noteIsReleasing = true;
        }
        else
        {
            envelope.reset();
            clearCurrentNote();
        }
    }

    void pitchWheelMoved(int) override {}
    void controllerMoved(int, int) override {}

    void renderNextBlock(juce::AudioBuffer<float>& output, int start, int count) override
    {
        if (!isVoiceActive())
            return;

        auto* left = output.getWritePointer(0);
        auto* right = output.getNumChannels() > 1 ? output.getWritePointer(1) : nullptr;
        const double sr = getSampleRate();
        if (sr <= 0.0)
            return;

        const int shapeA = (int)*apvts.getRawParameterValue("SHAPE_A");
        const int shapeB = (int)*apvts.getRawParameterValue("SHAPE_B");
        const float mix = *apvts.getRawParameterValue("OSC_MIX");
        const float fm = *apvts.getRawParameterValue("FM");
        const float sub = *apvts.getRawParameterValue("SUB");
        const float drive = *apvts.getRawParameterValue("DRIVE");
        const float cutoff = *apvts.getRawParameterValue("CUTOFF");
        const float resonance = *apvts.getRawParameterValue("RESONANCE");
        const float attack = *apvts.getRawParameterValue("ATTACK");
        const float decay = *apvts.getRawParameterValue("DECAY");
        const float sustain = *apvts.getRawParameterValue("SUSTAIN");
        const float release = *apvts.getRawParameterValue("RELEASE");
        const float movement = *apvts.getRawParameterValue("MOVEMENT");

        envelope.setSampleRate(sr);
        envelope.setParameters({ attack, decay, sustain, release });
        const double incA = frequency / sr;
        const double incB = frequency * (1.0 + movement * 0.08) / sr;
        const double incSub = (frequency * 0.5) / sr;
        const float filterHz = juce::jlimit(30.0f, 18000.0f, cutoff);
        const float alpha = 1.0f - std::exp(-juce::MathConstants<float>::twoPi * filterHz / (float)sr);
        const float driveGain = 1.0f + drive * 24.0f;
        const float norm = 1.0f / std::tanh(driveGain);
        const float resonanceAmount = resonance * 0.7f;

        for (int i = 0; i < count; ++i)
        {
            const float env = envelope.getNextSample();
            if (noteIsReleasing && env < 0.00005f)
            {
                clearCurrentNote();
                break;
            }

            const double modulator = std::sin(juce::MathConstants<double>::twoPi * phaseB);
            const double phaseMod = phaseA + modulator * fm * 0.22;
            const float oscA = bank.read(shapeA, phaseMod);
            const float oscB = bank.read(shapeB, phaseB);
            const float subSample = (float)std::sin(juce::MathConstants<double>::twoPi * phaseSub);

            float sample = oscA * (1.0f - mix) + oscB * mix;
            sample += subSample * sub * 0.8f;
            const float driven = std::tanh(sample * driveGain) * norm;
            filterState += alpha * (driven - filterState);
            const float filtered = filterState + (driven - filterState) * resonanceAmount;
            const float out = filtered * env * amplitude * 0.22f;

            left[start + i] += out;
            if (right != nullptr)
                right[start + i] += out;

            phaseA += incA;
            phaseB += incB;
            phaseSub += incSub;
            if (phaseA >= 1.0) phaseA -= 1.0;
            if (phaseB >= 1.0) phaseB -= 1.0;
            if (phaseSub >= 1.0) phaseSub -= 1.0;
        }
    }

private:
    static const WaveBank bank;
    juce::AudioProcessorValueTreeState& apvts;
    juce::ADSR envelope;
    double frequency = 110.0, phaseA = 0.0, phaseB = 0.0, phaseSub = 0.0;
    float amplitude = 0.0f, filterState = 0.0f;
    bool noteIsReleasing = false;
};

const WaveBank LOLVoice::bank {};
}

LOLAudioProcessor::LOLAudioProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "PARAMETERS", createParameterLayout()),
      oversampling(2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true)
{
    for (int i = 0; i < 16; ++i)
        synth.addVoice(new LOLVoice(parameters));
    synth.addSound(new LOLSound());
}

juce::AudioProcessorValueTreeState::ParameterLayout LOLAudioProcessor::createParameterLayout()
{
    using Float = juce::AudioParameterFloat;
    using Choice = juce::AudioParameterChoice;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;

    p.push_back(std::make_unique<Choice>("SHAPE_A", "OSC A Shape", juce::StringArray { "Sine", "Saw", "Square", "Triangle", "Bright" }, 1));
    p.push_back(std::make_unique<Choice>("SHAPE_B", "OSC B Shape", juce::StringArray { "Sine", "Saw", "Square", "Triangle", "Bright" }, 4));
    p.push_back(std::make_unique<Float>("OSC_MIX", "OSC Mix", juce::NormalisableRange<float>(0.0f, 1.0f), 0.35f));
    p.push_back(std::make_unique<Float>("FM", "FM Amount", 0.0f, 1.0f, 0.25f));
    p.push_back(std::make_unique<Float>("SUB", "Sub Level", 0.0f, 1.0f, 0.65f));
    p.push_back(std::make_unique<Float>("DRIVE", "Drive", 0.0f, 1.0f, 0.2f));
    p.push_back(std::make_unique<Float>("CUTOFF", "Filter Cutoff", juce::NormalisableRange<float>(80.0f, 18000.0f, 1.0f, 0.35f), 12000.0f));
    p.push_back(std::make_unique<Float>("RESONANCE", "Resonance", 0.0f, 1.0f, 0.1f));
    p.push_back(std::make_unique<Float>("MOVEMENT", "Osc Movement", 0.0f, 1.0f, 0.2f));
    p.push_back(std::make_unique<Float>("ATTACK", "Attack", 0.001f, 2.0f, 0.01f));
    p.push_back(std::make_unique<Float>("DECAY", "Decay", 0.01f, 3.0f, 0.35f));
    p.push_back(std::make_unique<Float>("SUSTAIN", "Sustain", 0.0f, 1.0f, 0.8f));
    p.push_back(std::make_unique<Float>("RELEASE", "Release", 0.01f, 5.0f, 0.25f));
    return { p.begin(), p.end() };
}

void LOLAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    synth.setCurrentPlaybackSampleRate(sampleRate);
    oversampling.initProcessing((size_t)samplesPerBlock);
    oversampling.reset();
}

void LOLAudioProcessor::releaseResources()
{
    oversampling.reset();
}

void LOLAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    synth.renderNextBlock(buffer, midi, 0, buffer.getNumSamples());
}

void LOLAudioProcessor::randomize()
{
    auto& random = juce::Random::getSystemRandom();

    auto setFloat = [this](const char* id, float value)
    {
        if (auto* parameter = parameters.getParameter(id))
            parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
    };

    auto range = [&random](float minimum, float maximum)
    {
        return minimum + random.nextFloat() * (maximum - minimum);
    };

    auto setChoice = [this, &random](const char* id)
    {
        if (auto* parameter = parameters.getParameter(id))
            parameter->setValueNotifyingHost((float)random.nextInt(5) / 4.0f);
    };

    setChoice("SHAPE_A");
    setChoice("SHAPE_B");
    setFloat("OSC_MIX", range(0.0f, 1.0f));
    setFloat("FM", range(0.02f, 0.95f));
    setFloat("SUB", range(0.1f, 0.95f));
    setFloat("DRIVE", range(0.05f, 0.95f));
    setFloat("CUTOFF", range(250.0f, 16000.0f));
    setFloat("RESONANCE", range(0.02f, 0.85f));
    setFloat("MOVEMENT", range(0.02f, 1.0f));
    setFloat("ATTACK", range(0.001f, 0.15f));
    setFloat("DECAY", range(0.05f, 1.5f));
    setFloat("SUSTAIN", range(0.0f, 1.0f));
    setFloat("RELEASE", range(0.05f, 1.5f));
}

juce::AudioProcessorEditor* LOLAudioProcessor::createEditor()
{
    return new LOLAudioProcessorEditor(*this);
}

void LOLAudioProcessor::getStateInformation(juce::MemoryBlock& dest)
{
    auto state = parameters.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, dest);
}

void LOLAudioProcessor::setStateInformation(const void* data, int size)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, size));
    if (xml && xml->hasTagName(parameters.state.getType()))
        parameters.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new LOLAudioProcessor();
}
