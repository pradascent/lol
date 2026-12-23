#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <array>
#include <cmath>

namespace
{
constexpr int tableSize = 2048;
constexpr double twoPi = juce::MathConstants<double>::twoPi;

struct WaveBank
{
    std::array<std::array<float, tableSize + 1>, 5> waves{};

    WaveBank()
    {
        for (int i = 0; i <= tableSize; ++i)
        {
            const double phase = twoPi * (double)i / (double)tableSize;
            const double s = std::sin(phase);

            waves[0][(size_t)i] = (float)s;                         // Sine
            waves[1][(size_t)i] = (float)(2.0 / juce::MathConstants<double>::pi
                                           * std::atan2(std::sin(phase), std::cos(phase))); // smooth base for saw below

            double saw = 0.0;
            double square = 0.0;
            for (int harmonic = 1; harmonic <= 48; ++harmonic)
            {
                const double partial = std::sin(phase * harmonic) / (double)harmonic;
                saw += partial;
                if ((harmonic & 1) != 0)
                    square += partial;
            }

            waves[1][(size_t)i] = (float)(-2.0 * saw / juce::MathConstants<double>::pi);
            waves[2][(size_t)i] = (float)(4.0 * square / juce::MathConstants<double>::pi);
            waves[3][(size_t)i] = (float)(2.0 / juce::MathConstants<double>::pi
                                           * std::asin(std::sin(phase)));
            waves[4][(size_t)i] = (float)(0.78 * s
                                           + 0.16 * std::sin(phase * 2.0)
                                           + 0.06 * std::sin(phase * 3.0));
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
        const auto& table = waves[(size_t)juce::jlimit(0, 4, wave)];
        const double wrapped = phase - std::floor(phase);
        const double position = wrapped * (double)tableSize;
        const int index = (int)position;
        const float fraction = (float)(position - (double)index);
        return table[(size_t)index]
             + (table[(size_t)index + 1] - table[(size_t)index]) * fraction;
    }
};

const WaveBank waveBank{};

class LOLSound final : public juce::SynthesiserSound
{
public:
    bool appliesToNote(int) override { return true; }
    bool appliesToChannel(int) override { return true; }
};

class LOLVoice final : public juce::SynthesiserVoice
{
public:
    explicit LOLVoice(juce::AudioProcessorValueTreeState& parametersIn)
        : parameters(parametersIn)
    {
    }

    bool canPlaySound(juce::SynthesiserSound* sound) override
    {
        return sound != nullptr;
    }

    void setCurrentPlaybackSampleRate(double sampleRate) override
    {
        juce::SynthesiserVoice::setCurrentPlaybackSampleRate(sampleRate);
        envelope.setSampleRate(sampleRate);
    }

    void startNote(int midiNote, float velocity, juce::SynthesiserSound*, int) override
    {
        frequency = juce::MidiMessage::getMidiNoteInHertz(midiNote);
        amplitude = velocity;
        phaseA = phaseB = phaseC = phaseSub = 0.0;
        filterIC1 = filterIC2 = 0.0f;
        updateEnvelope();
        envelope.noteOn();
        releasing = false;
    }

    void stopNote(float, bool allowTailOff) override
    {
        if (allowTailOff)
        {
            updateEnvelope();
            envelope.noteOff();
            releasing = true;
        }
        else
        {
            envelope.reset();
            clearCurrentNote();
        }
    }

    void pitchWheelMoved(int) override {}
    void controllerMoved(int, int) override {}

    void renderNextBlock(juce::AudioBuffer<float>& output, int startSample, int numSamples) override
    {
        if (!isVoiceActive())
            return;

        auto* left = output.getWritePointer(0);
        auto* right = output.getNumChannels() > 1 ? output.getWritePointer(1) : nullptr;
        const double sampleRate = juce::jmax(1.0, getSampleRate());

        const int shapeA = (int)parameters.getRawParameterValue("SHAPE_A")->load();
        const int shapeB = (int)parameters.getRawParameterValue("SHAPE_B")->load();

        const float oscMix = parameters.getRawParameterValue("OSC_MIX")->load();
        const float fmAmount = parameters.getRawParameterValue("FM")->load();
        const float subLevel = parameters.getRawParameterValue("SUB")->load();
        const float drive = parameters.getRawParameterValue("DRIVE")->load();
        const float cutoff = parameters.getRawParameterValue("CUTOFF")->load();
        const float resonance = parameters.getRawParameterValue("RESONANCE")->load();
        const float movement = parameters.getRawParameterValue("MOVEMENT")->load();
        const float oscCLevel = parameters.getRawParameterValue("OSC_C")->load();
        const float oscCDetune = parameters.getRawParameterValue("DETUNE")->load();

        updateEnvelope();

        // Movement is now a small musical detune in cents, not a 12% pitch jump.
        const double detuneB = std::pow(2.0, (movement * 12.0) / 1200.0);
        const double detuneC = std::pow(2.0, oscCDetune / 1200.0);
        const double incrementA = frequency / sampleRate;
        const double incrementB = frequency * detuneB / sampleRate;
        const double incrementC = frequency * detuneC / sampleRate;
        const double incrementSub = (frequency * 0.5) / sampleRate;

        // TPT state-variable low-pass. Stable, smooth and much less crude than
        // the previous one-pole filter.
        const float safeCutoff = juce::jlimit(30.0f, (float)(sampleRate * 0.42), cutoff);
        const float g = std::tan(juce::MathConstants<float>::pi * safeCutoff / (float)sampleRate);
        const float k = 2.0f - 1.8f * juce::jlimit(0.0f, 0.95f, resonance);
        const float a1 = 1.0f / (1.0f + g * (g + k));
        const float a2 = g * a1;
        const float a3 = g * a2;

        const float driveGain = 1.0f + drive * 5.0f;
        const float outputGain = 0.19f;

        for (int i = 0; i < numSamples; ++i)
        {
            const float env = envelope.getNextSample();

            if (releasing && env < 0.000015f)
            {
                clearCurrentNote();
                break;
            }

            // FM is deliberately subtle at low settings. It is not always-on.
            const float phaseMod = (float)std::sin(twoPi * phaseB) * fmAmount * 0.045f;
            const float oscA = waveBank.read(shapeA, phaseA + phaseMod);
            const float oscB = waveBank.read(shapeB, phaseB);
            const float oscC = waveBank.read(4, phaseC);
            const float sub = (float)std::sin(twoPi * phaseSub);

            float main = oscA * (1.0f - oscMix) + oscB * oscMix;
            main = main * (1.0f - oscCLevel * 0.30f) + oscC * oscCLevel * 0.30f;

            // Sub stays tucked under the note instead of swallowing the melody.
            float sample = main * 0.88f + sub * subLevel * 0.22f;

            if (drive > 0.001f)
                sample = std::tanh(sample * driveGain) / std::tanh(driveGain);

            const float v3 = sample - filterIC2;
            const float v1 = a1 * filterIC1 + a2 * v3;
            const float v2 = filterIC2 + a2 * filterIC1 + a3 * v3;
            filterIC1 = 2.0f * v1 - filterIC1;
            filterIC2 = 2.0f * v2 - filterIC2;

            const float voiceSample = v2 * env * amplitude * outputGain;
            left[startSample + i] += voiceSample;
            if (right != nullptr)
                right[startSample + i] += voiceSample;

            phaseA += incrementA;
            phaseB += incrementB;
            phaseC += incrementC;
            phaseSub += incrementSub;

            phaseA -= std::floor(phaseA);
            phaseB -= std::floor(phaseB);
            phaseC -= std::floor(phaseC);
            phaseSub -= std::floor(phaseSub);
        }
    }

private:
    void updateEnvelope()
    {
        envelope.setParameters({
            parameters.getRawParameterValue("ATTACK")->load(),
            parameters.getRawParameterValue("DECAY")->load(),
            parameters.getRawParameterValue("SUSTAIN")->load(),
            parameters.getRawParameterValue("RELEASE")->load()
        });
    }

    juce::AudioProcessorValueTreeState& parameters;
    juce::ADSR envelope;
    double frequency = 110.0;
    double phaseA = 0.0, phaseB = 0.0, phaseC = 0.0, phaseSub = 0.0;
    float amplitude = 0.0f;
    float filterIC1 = 0.0f, filterIC2 = 0.0f;
    bool releasing = false;
};
} // namespace

LOLAudioProcessor::LOLAudioProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "PARAMETERS", createParameterLayout())
{
    for (int voice = 0; voice < 16; ++voice)
        synth.addVoice(new LOLVoice(parameters));

    synth.addSound(new LOLSound());
}

juce::AudioProcessorValueTreeState::ParameterLayout LOLAudioProcessor::createParameterLayout()
{
    using Float = juce::AudioParameterFloat;
    using Choice = juce::AudioParameterChoice;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> layout;

    layout.push_back(std::make_unique<Choice>("SHAPE_A", "OSC A Shape",
        juce::StringArray{ "Sine", "Saw", "Square", "Triangle", "Bright" }, 0));
    layout.push_back(std::make_unique<Choice>("SHAPE_B", "OSC B Shape",
        juce::StringArray{ "Sine", "Saw", "Square", "Triangle", "Bright" }, 1));

    layout.push_back(std::make_unique<Float>("OSC_MIX", "OSC Mix", 0.0f, 1.0f, 0.18f));
    layout.push_back(std::make_unique<Float>("FM", "FM Amount", 0.0f, 1.0f, 0.0f));
    layout.push_back(std::make_unique<Float>("SUB", "Sub Level", 0.0f, 1.0f, 0.12f));
    layout.push_back(std::make_unique<Float>("DRIVE", "Drive", 0.0f, 1.0f, 0.0f));

    layout.push_back(std::make_unique<Float>("CUTOFF", "Filter Cutoff",
        juce::NormalisableRange<float>(80.0f, 18000.0f, 1.0f, 0.35f), 16000.0f));
    layout.push_back(std::make_unique<Float>("RESONANCE", "Resonance", 0.0f, 0.95f, 0.08f));
    layout.push_back(std::make_unique<Float>("MOVEMENT", "Osc Movement", 0.0f, 1.0f, 0.12f));

    layout.push_back(std::make_unique<Float>("ATTACK", "Attack",
        juce::NormalisableRange<float>(0.001f, 2.0f, 0.001f, 0.35f), 0.008f));
    layout.push_back(std::make_unique<Float>("DECAY", "Decay",
        juce::NormalisableRange<float>(0.01f, 3.0f, 0.001f, 0.35f), 0.45f));
    layout.push_back(std::make_unique<Float>("SUSTAIN", "Sustain", 0.0f, 1.0f, 0.72f));
    layout.push_back(std::make_unique<Float>("RELEASE", "Release",
        juce::NormalisableRange<float>(0.01f, 8.0f, 0.001f, 0.35f), 0.32f));

    layout.push_back(std::make_unique<Float>("OSC_C", "Oscillator C", 0.0f, 1.0f, 0.0f));
    layout.push_back(std::make_unique<Float>("DETUNE", "Osc C Detune", -24.0f, 24.0f, 7.0f));
    layout.push_back(std::make_unique<Float>("REVERB", "Reverb Mix", 0.0f, 1.0f, 0.10f));

    return { layout.begin(), layout.end() };
}

void LOLAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused(samplesPerBlock);
    synth.setCurrentPlaybackSampleRate(sampleRate);

    reverb.reset();
    reverbParams.roomSize = 0.48f;
    reverbParams.damping = 0.62f;
    reverbParams.wetLevel = 0.18f;
    reverbParams.dryLevel = 0.82f;
    reverbParams.width = 0.85f;
    reverbParams.freezeMode = 0.0f;
    reverb.setParameters(reverbParams);
}

void LOLAudioProcessor::releaseResources()
{
    reverb.reset();
}

void LOLAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    for (int channel = getTotalNumInputChannels(); channel < getTotalNumOutputChannels(); ++channel)
        buffer.clear(channel, 0, buffer.getNumSamples());

    synth.renderNextBlock(buffer, midi, 0, buffer.getNumSamples());

    const float wet = parameters.getRawParameterValue("REVERB")->load();
    if (wet > 0.0001f && buffer.getNumChannels() >= 2)
    {
        reverbParams.wetLevel = wet * 0.32f;
        reverbParams.dryLevel = 1.0f - wet * 0.18f;
        reverb.setParameters(reverbParams);

        juce::dsp::AudioBlock<float> audioBlock(buffer);
        juce::dsp::ProcessContextReplacing<float> context(audioBlock);
        reverb.process(context);
    }

    for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        buffer.applyGain(channel, 0, buffer.getNumSamples(), 0.88f);
}

void LOLAudioProcessor::randomize()
{
    auto& random = juce::Random::getSystemRandom();
    auto setFloat = [this](const char* id, float value)
    {
        if (auto* parameter = parameters.getParameter(id))
            parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
    };
    auto range = [&random](float low, float high)
    {
        return low + random.nextFloat() * (high - low);
    };

    // Musical randomization: avoid extreme FM, detune and distortion by default.
    for (auto id : { "SHAPE_A", "SHAPE_B" })
        if (auto* parameter = parameters.getParameter(id))
            parameter->setValueNotifyingHost((float)random.nextInt(5) / 4.0f);

    setFloat("OSC_MIX", range(0.05f, 0.65f));
    setFloat("FM", range(0.0f, 0.18f));
    setFloat("SUB", range(0.0f, 0.28f));
    setFloat("DRIVE", range(0.0f, 0.12f));
    setFloat("CUTOFF", range(5000.0f, 17000.0f));
    setFloat("RESONANCE", range(0.02f, 0.22f));
    setFloat("MOVEMENT", range(0.0f, 0.35f));
    setFloat("ATTACK", range(0.003f, 0.12f));
    setFloat("DECAY", range(0.18f, 1.1f));
    setFloat("SUSTAIN", range(0.35f, 0.9f));
    setFloat("RELEASE", range(0.12f, 0.9f));
    setFloat("OSC_C", range(0.0f, 0.25f));
    setFloat("DETUNE", range(-8.0f, 8.0f));
    setFloat("REVERB", range(0.05f, 0.22f));
}

juce::AudioProcessorEditor* LOLAudioProcessor::createEditor()
{
    return new LOLAudioProcessorEditor(*this);
}

void LOLAudioProcessor::getStateInformation(juce::MemoryBlock& destination)
{
    auto state = parameters.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destination);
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
