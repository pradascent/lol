#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <array>
#include <cmath>

namespace
{
constexpr int tableSize = 2048;
constexpr double twoPi = juce::MathConstants<double>::twoPi;

// Band-limited tables: one set per harmonic limit, so that high notes do not alias.
constexpr std::array<int, 11> harmonicLimits { 48, 32, 24, 16, 12, 8, 6, 4, 3, 2, 1 };

struct WaveBank
{
    using Table = std::array<float, tableSize + 1>;
    std::array<std::array<Table, harmonicLimits.size()>, 5> waves{};

    WaveBank()
    {
        constexpr double pi = juce::MathConstants<double>::pi;

        for (size_t level = 0; level < harmonicLimits.size(); ++level)
        {
            for (int i = 0; i <= tableSize; ++i)
            {
                const double phase = twoPi * (double)i / (double)tableSize;
                double saw = 0.0, square = 0.0, triangle = 0.0, bright = 0.0;

                for (int harmonic = 1; harmonic <= harmonicLimits[level]; ++harmonic)
                {
                    const double wave = std::sin(phase * harmonic);
                    saw += wave / harmonic;

                    if ((harmonic & 1) != 0)
                    {
                        square += wave / harmonic;
                        const double sign = (harmonic % 4 == 1) ? 1.0 : -1.0;
                        triangle += sign * wave / (harmonic * harmonic);
                    }

                    if (harmonic == 1) bright += 0.78 * wave;
                    if (harmonic == 2) bright += 0.16 * wave;
                    if (harmonic == 3) bright += 0.06 * wave;
                }

                waves[0][level][(size_t)i] = (float)std::sin(phase);
                waves[1][level][(size_t)i] = (float)(-2.0 * saw / pi);
                waves[2][level][(size_t)i] = (float)(4.0 * square / pi);
                waves[3][level][(size_t)i] = (float)(8.0 * triangle / (pi * pi));
                waves[4][level][(size_t)i] = (float)bright;
            }
        }

        // One gain per waveform (taken from the fullest table), so that the
        // loudness of the fundamental does not jump between levels.
        for (auto& levels : waves)
        {
            float peak = 0.0f;
            for (float value : levels[0])
                peak = juce::jmax(peak, std::abs(value));

            if (peak > 0.0f)
                for (auto& table : levels)
                    for (float& value : table)
                        value /= peak;
        }
    }

    // Picks the fullest table whose harmonics all stay below Nyquist.
    static size_t levelFor(double increment)
    {
        size_t level = 0;
        while (level + 1 < harmonicLimits.size()
               && (double)harmonicLimits[level] * increment >= 0.5)
            ++level;
        return level;
    }

    float read(int wave, size_t level, double phase) const
    {
        const auto& table = waves[(size_t)juce::jlimit(0, 4, wave)][level];
        const double wrapped = phase - std::floor(phase);
        const double position = wrapped * (double)tableSize;
        const int index = juce::jmin((int)position, tableSize - 1);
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

        // The synthesiser passes 0 until prepareToPlay has been called.
        if (sampleRate > 0.0)
        {
            envelope.setSampleRate(sampleRate);
            declickDecay = (float)std::exp(-1.0 / (0.003 * sampleRate));
        }

        lastSample = {};
        declickSample = {};
    }

    void startNote(int midiNote, float velocity, juce::SynthesiserSound*, int wheel) override
    {
        pitchWheelMoved(wheel);
        frequency = juce::MidiMessage::getMidiNoteInHertz(midiNote);
        amplitude = velocity;
        phaseA = phaseB = phaseC = phaseSub = 0.0;
        // Unison copies start at random phases so they do not sum into one peak.
        phaseLeft = juce::Random::getSystemRandom().nextDouble();
        phaseRight = juce::Random::getSystemRandom().nextDouble();
        lfoPhase = 0.0;
        filterEnv = 1.0f;
        pitchEnv = 1.0f;
        phaseFm = 0.0;
        filterIC1 = {}; filterIC2 = {};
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
            // Voice stealing / hard stop: fade the last output value to zero
            // over a few milliseconds instead of cutting it off (click).
            for (size_t ch = 0; ch < 2; ++ch)
                declickSample[ch] += lastSample[ch];
            lastSample = {};
            envelope.reset();
            clearCurrentNote();
        }
    }

    void pitchWheelMoved(int value) override
    {
        // +/- 2 semitones
        bend = std::pow(2.0, (value - 8192) / 8192.0 * 2.0 / 12.0);
    }
    void controllerMoved(int, int) override {}

    void renderNextBlock(juce::AudioBuffer<float>& output, int startSample, int numSamples) override
    {
        auto* left = output.getWritePointer(0);
        auto* right = output.getNumChannels() > 1 ? output.getWritePointer(1) : nullptr;
        const double sampleRate = juce::jmax(1.0, getSampleRate());

        // Runs even when the voice is idle, so a hard stop always fades out.
        if (std::abs(declickSample[0]) + std::abs(declickSample[1]) > 1.0e-6f)
        {
            for (int i = 0; i < numSamples; ++i)
            {
                if (right != nullptr)
                {
                    left[startSample + i] += declickSample[0];
                    right[startSample + i] += declickSample[1];
                }
                else
                    left[startSample + i] += 0.5f * (declickSample[0] + declickSample[1]);

                declickSample[0] *= declickDecay;
                declickSample[1] *= declickDecay;
            }
        }

        if (!isVoiceActive())
            return;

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

        // Not during release: setParameters() would overwrite the release rate
        // that noteOff() calculated from the current envelope level.
        if (!releasing)
            updateEnvelope();

        // Movement is now a small musical detune in cents, not a 12% pitch jump.
        const double detuneB = std::pow(2.0, (movement * 12.0) / 1200.0);
        const double detuneC = std::pow(2.0, oscCDetune / 1200.0);
        const double incrementA = frequency * bend / sampleRate;
        const double incrementB = frequency * bend * detuneB / sampleRate;
        const double incrementC = frequency * bend * detuneC / sampleRate;
        const double incrementSub = (frequency * bend * 0.5) / sampleRate;

        auto levelA = WaveBank::levelFor(incrementA);
        auto levelB = WaveBank::levelFor(incrementB);
        auto levelC = WaveBank::levelFor(incrementC);

        const float unison = parameters.getRawParameterValue("UNISON")->load();
        const float filterEnvAmount = parameters.getRawParameterValue("FENV")->load();
        const float lfoDepth = parameters.getRawParameterValue("LFO")->load();
        const float lfoRate = parameters.getRawParameterValue("LFO_RATE")->load();

        const double spread = std::pow(2.0, (unison * 18.0) / 1200.0);
        const double incrementLeft = incrementA / spread;
        const double incrementRight = incrementA * spread;
        auto levelRight = WaveBank::levelFor(incrementRight);
        const double lfoIncrement = lfoRate / sampleRate;
        const float filterEnvDecay = (float)std::exp(-4.0 /
            (parameters.getRawParameterValue("DECAY")->load() * sampleRate));

        // TPT state-variable low-pass. Coefficients are refreshed every few
        // samples so the envelope and LFO can move the cutoff.
        const float k = 2.0f - 1.8f * juce::jlimit(0.0f, 0.95f, resonance);
        float a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;

        const float fmDeep = parameters.getRawParameterValue("FM_DEEP")->load();
        const double fmRatio = parameters.getRawParameterValue("FM_RATIO")->load();
        const float noiseLevel = parameters.getRawParameterValue("NOISE")->load();
        const float pitchAmount = parameters.getRawParameterValue("PITCH_ENV")->load();
        const int filterType = (int)parameters.getRawParameterValue("FILTER_TYPE")->load();

        // Pitch envelope: starts up to three octaves high and falls quickly.
        const float pitchEnvDecay = (float)std::exp(-1.0 / (0.035 * sampleRate));
        double pitch = 1.0;

        const float fold = parameters.getRawParameterValue("FOLD")->load();
        const float driveGain = 1.0f + drive * 5.0f;
        const float outputGain = 0.19f;

        for (int i = 0; i < numSamples; ++i)
        {
            const float env = envelope.getNextSample();

            if (releasing && (env < 0.000015f || !envelope.isActive()))
            {
                lastSample = {};
                clearCurrentNote();
                break;
            }

            if (i % 16 == 0)
            {
                const float octaves = 5.0f * filterEnvAmount * filterEnv
                                    + 2.0f * lfoDepth * (float)std::sin(twoPi * lfoPhase);
                const float safeCutoff = juce::jlimit(30.0f, (float)(sampleRate * 0.42),
                                                      cutoff * std::pow(2.0f, octaves));
                const float g = std::tan(juce::MathConstants<float>::pi * safeCutoff / (float)sampleRate);
                a1 = 1.0f / (1.0f + g * (g + k));
                a2 = g * a1;
                a3 = g * a2;

                pitch = std::pow(2.0, 3.0 * pitchAmount * pitchEnv);
                levelA = WaveBank::levelFor(incrementA * pitch);
                levelB = WaveBank::levelFor(incrementB * pitch);
                levelC = WaveBank::levelFor(incrementC * pitch);
                levelRight = WaveBank::levelFor(incrementRight * pitch);
            }

            // FM is deliberately subtle at low settings. It is not always-on.
            const float wob = 0.5f + 0.5f * (float)std::sin(twoPi * lfoPhase);
            const float phaseMod = (float)std::sin(twoPi * phaseB) * fmAmount * 0.045f
                                 + (float)std::sin(twoPi * phaseFm) * fmDeep
                                       * (0.15f + 0.6f * filterEnv + 1.2f * lfoDepth * wob);
            const float oscA = waveBank.read(shapeA, levelA, phaseA + phaseMod);
            const float oscB = waveBank.read(shapeB, levelB, phaseB);
            const float oscC = waveBank.read(4, levelC, phaseC);
            const float sub = (float)std::sin(twoPi * phaseSub);

            float main = oscA * (1.0f - oscMix) + oscB * oscMix;
            main = main * (1.0f - oscCLevel * 0.30f) + oscC * oscCLevel * 0.30f;

            // Sub stays tucked under the note instead of swallowing the melody.
            const float noise = (noiseSource.nextFloat() * 2.0f - 1.0f) * noiseLevel * 0.6f;
            const float centre = main * 0.88f * (1.0f - 0.35f * unison) + sub * subLevel * 0.22f + noise;
            std::array<float, 2> samples {
                centre + waveBank.read(shapeA, levelRight, phaseLeft + phaseMod) * 0.55f * unison,
                centre + waveBank.read(shapeA, levelRight, phaseRight + phaseMod) * 0.55f * unison };

            for (size_t ch = 0; ch < 2; ++ch)
            {
                float sample = samples[ch];
                if (drive > 0.001f)
                    sample = std::tanh(sample * driveGain) / std::tanh(driveGain);

                const float v3 = sample - filterIC2[ch];
                const float v1 = a1 * filterIC1[ch] + a2 * v3;
                const float v2 = filterIC2[ch] + a2 * filterIC1[ch] + a3 * v3;
                filterIC1[ch] = 2.0f * v1 - filterIC1[ch];
                filterIC2[ch] = 2.0f * v2 - filterIC2[ch];
                const float filtered = filterType == 1 ? v1
                                     : filterType == 2 ? sample - k * v1 - v2
                                     : v2;
                const float shaped = fold > 0.001f ? std::sin(filtered * (1.0f + fold * 6.0f)) : filtered;
                lastSample[ch] = shaped * env * amplitude * outputGain;
            }

            if (right != nullptr)
            {
                left[startSample + i] += lastSample[0];
                right[startSample + i] += lastSample[1];
            }
            else
                left[startSample + i] += 0.5f * (lastSample[0] + lastSample[1]);

            filterEnv *= filterEnvDecay;
            pitchEnv *= pitchEnvDecay;
            lfoPhase += lfoIncrement;
            lfoPhase -= std::floor(lfoPhase);
            phaseLeft += incrementLeft * pitch;
            phaseRight += incrementRight * pitch;
            phaseLeft -= std::floor(phaseLeft);
            phaseRight -= std::floor(phaseRight);

            phaseFm += incrementA * fmRatio * pitch;
            phaseFm -= std::floor(phaseFm);
            phaseA += incrementA * pitch;
            phaseB += incrementB * pitch;
            phaseC += incrementC * pitch;
            phaseSub += incrementSub * pitch;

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
    double bend = 1.0;
    double phaseA = 0.0, phaseB = 0.0, phaseC = 0.0, phaseSub = 0.0;
    float amplitude = 0.0f;
    std::array<float, 2> filterIC1 {}, filterIC2 {};
    double phaseLeft = 0.0, phaseRight = 0.0, lfoPhase = 0.0;
    float filterEnv = 0.0f, pitchEnv = 0.0f;
    double phaseFm = 0.0;
    juce::Random noiseSource;
    bool releasing = false;
    std::array<float, 2> lastSample {}, declickSample {};
    float declickDecay = 0.99f;
};
} // namespace

LOLAudioProcessor::LOLAudioProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "PARAMETERS", createParameterLayout())
{
    for (int voice = 0; voice < 16; ++voice)
        synth.addVoice(new LOLVoice(parameters));

    synth.addSound(new LOLSound());

    // Parameter defaults match preset 1 (Soft Pluck).
    parameters.state.setProperty("presetIndex", 1, nullptr);
}

bool LOLAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto output = layouts.getMainOutputChannelSet();
    return output == juce::AudioChannelSet::mono() || output == juce::AudioChannelSet::stereo();
}

juce::AudioProcessorValueTreeState::ParameterLayout LOLAudioProcessor::createParameterLayout()
{
    using Float = juce::AudioParameterFloat;
    using Choice = juce::AudioParameterChoice;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> layout;

    layout.push_back(std::make_unique<Choice>("SHAPE_A", "OSC A Shape",
        juce::StringArray{ "Sine", "Saw", "Square", "Triangle", "Bright" }, 1));
    layout.push_back(std::make_unique<Choice>("SHAPE_B", "OSC B Shape",
        juce::StringArray{ "Sine", "Saw", "Square", "Triangle", "Bright" }, 0));

    layout.push_back(std::make_unique<Float>("OSC_MIX", "OSC Mix", 0.0f, 1.0f, 0.18f));
    layout.push_back(std::make_unique<Float>("FM", "FM Amount", 0.0f, 1.0f, 0.02f));
    layout.push_back(std::make_unique<Float>("SUB", "Sub Level", 0.0f, 1.0f, 0.03f));
    layout.push_back(std::make_unique<Float>("DRIVE", "Drive", 0.0f, 1.0f, 0.0f));

    layout.push_back(std::make_unique<Float>("CUTOFF", "Filter Cutoff",
        juce::NormalisableRange<float>(80.0f, 18000.0f, 1.0f, 0.35f), 1800.0f));
    layout.push_back(std::make_unique<Float>("RESONANCE", "Resonance", 0.0f, 0.95f, 0.08f));
    layout.push_back(std::make_unique<Float>("MOVEMENT", "Osc Movement", 0.0f, 1.0f, 0.08f));

    layout.push_back(std::make_unique<Float>("ATTACK", "Attack",
        juce::NormalisableRange<float>(0.001f, 2.0f, 0.001f, 0.35f), 0.003f));
    layout.push_back(std::make_unique<Float>("DECAY", "Decay",
        juce::NormalisableRange<float>(0.01f, 3.0f, 0.001f, 0.35f), 0.55f));
    layout.push_back(std::make_unique<Float>("SUSTAIN", "Sustain", 0.0f, 1.0f, 0.08f));
    layout.push_back(std::make_unique<Float>("RELEASE", "Release",
        juce::NormalisableRange<float>(0.01f, 8.0f, 0.001f, 0.35f), 0.38f));

    layout.push_back(std::make_unique<Float>("OSC_C", "Oscillator C", 0.0f, 1.0f, 0.0f));
    layout.push_back(std::make_unique<Float>("DETUNE", "Osc C Detune", -24.0f, 24.0f, 0.0f));
    layout.push_back(std::make_unique<Float>("REVERB", "Reverb Mix", 0.0f, 1.0f, 0.13f));

    layout.push_back(std::make_unique<Float>("UNISON", "Unison Width", 0.0f, 1.0f, 0.0f));
    layout.push_back(std::make_unique<Float>("FENV", "Filter Envelope", 0.0f, 1.0f, 0.45f));
    layout.push_back(std::make_unique<Float>("LFO", "Filter LFO Depth", 0.0f, 1.0f, 0.0f));
    layout.push_back(std::make_unique<Float>("LFO_RATE", "Filter LFO Rate", 0.1f, 12.0f, 3.0f));

    layout.push_back(std::make_unique<Float>("FM_DEEP", "Deep FM", 0.0f, 1.0f, 0.0f));
    layout.push_back(std::make_unique<Float>("FM_RATIO", "FM Ratio", 0.5f, 14.0f, 1.0f));
    layout.push_back(std::make_unique<Float>("NOISE", "Noise", 0.0f, 1.0f, 0.0f));
    layout.push_back(std::make_unique<Float>("PITCH_ENV", "Pitch Envelope", 0.0f, 1.0f, 0.0f));
    layout.push_back(std::make_unique<Choice>("FILTER_TYPE", "Filter Type",
        juce::StringArray{ "Low-pass", "Band-pass", "High-pass" }, 0));
    layout.push_back(std::make_unique<Float>("CHORUS", "Chorus", 0.0f, 1.0f, 0.0f));
    layout.push_back(std::make_unique<Float>("DELAY", "Delay", 0.0f, 1.0f, 0.2f));
    layout.push_back(std::make_unique<Float>("FOLD", "Fold", 0.0f, 1.0f, 0.0f));

    return { layout.begin(), layout.end() };
}

void LOLAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    synth.setCurrentPlaybackSampleRate(sampleRate);

    reverb.prepare({ sampleRate,
                     (juce::uint32)juce::jmax(1, samplesPerBlock),
                     (juce::uint32)juce::jmax(1, getTotalNumOutputChannels()) });
    chorus.prepare({ sampleRate,
                     (juce::uint32)juce::jmax(1, samplesPerBlock),
                     (juce::uint32)juce::jmax(1, getTotalNumOutputChannels()) });
    chorus.setRate(0.8f);
    chorus.setDepth(0.25f);
    chorus.setCentreDelay(8.0f);
    chorus.setFeedback(0.0f);
    chorus.setMix(0.0f);

    for (auto& line : delayLines)
        line.assign((size_t)juce::jmax(1.0, sampleRate * 0.375), 0.0f);
    delayPosition = 0;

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

    {
        chorus.setMix(0.5f * parameters.getRawParameterValue("CHORUS")->load());
        juce::dsp::AudioBlock<float> block(buffer);
        chorus.process(juce::dsp::ProcessContextReplacing<float>(block));
    }

    // Ping-pong delay. The amount scales what goes in, so echoes that are
    // already sounding fade out naturally when the preset changes.
    const float delayAmount = parameters.getRawParameterValue("DELAY")->load();
    const int channels = juce::jmin(2, buffer.getNumChannels());

    for (int i = 0; i < buffer.getNumSamples() && !delayLines[0].empty(); ++i)
    {
        const std::array<float, 2> echo { delayLines[0][delayPosition], delayLines[1][delayPosition] };
        const float input = channels > 0 ? buffer.getSample(0, i) : 0.0f;

        delayLines[0][delayPosition] = input * delayAmount + echo[1] * 0.4f;
        delayLines[1][delayPosition] = echo[0] * 0.4f;

        for (int channel = 0; channel < channels; ++channel)
            buffer.addSample(channel, i, echo[(size_t)channel] * 0.7f);

        delayPosition = (delayPosition + 1) % delayLines[0].size();
    }

    // Always processed: bypassing at zero mix changed the dry level by about
    // 6 dB and left an old tail frozen inside the reverb.
    const float wet = parameters.getRawParameterValue("REVERB")->load();
    reverbParams.wetLevel = wet * 0.32f;
    reverbParams.dryLevel = 1.0f - wet * 0.18f;
    reverb.setParameters(reverbParams);

    juce::dsp::AudioBlock<float> audioBlock(buffer);
    juce::dsp::ProcessContextReplacing<float> context(audioBlock);
    reverb.process(context);

    for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
    {
        // Output gain with a soft ceiling: unchanged below 0.8, never above 1.0.
        auto* data = buffer.getWritePointer(channel);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            float x = data[i] * 0.88f;
            const float a = std::abs(x);
            if (a > 0.8f)
                x = std::copysign(0.8f + 0.2f * std::tanh((a - 0.8f) / 0.2f), x);
            data[i] = x;
        }
    }

    if (buffer.getNumChannels() > 0)
    {
        const auto* first = buffer.getReadPointer(0);
        const auto* second = buffer.getReadPointer(buffer.getNumChannels() > 1 ? 1 : 0);
        int position = scopePosition.load(std::memory_order_relaxed);

        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            scope[(size_t)position].store(0.5f * (first[i] + second[i]), std::memory_order_relaxed);
            position = (position + 1) % scopeSize;
        }

        scopePosition.store(position, std::memory_order_relaxed);
    }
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

    // Each of these is used only some of the time, so results differ in character.
    const bool wide = random.nextBool(), pluck = random.nextBool(), wobble = random.nextInt(4) == 0;
    setFloat("UNISON", wide ? range(0.4f, 1.0f) : 0.0f);
    setFloat("FENV", pluck ? range(0.3f, 0.8f) : 0.0f);
    setFloat("LFO", wobble ? range(0.25f, 0.7f) : 0.0f);
    setFloat("LFO_RATE", range(0.3f, 7.0f));

    const bool bell = random.nextInt(4) == 0;
    setFloat("FM_DEEP", bell ? range(0.25f, 0.8f) : 0.0f);
    setFloat("FM_RATIO", (float)(1 + random.nextInt(7)) * (random.nextInt(3) == 0 ? 0.5f : 1.0f));
    setFloat("NOISE", random.nextInt(6) == 0 ? range(0.05f, 0.35f) : 0.0f);
    setFloat("PITCH_ENV", random.nextInt(6) == 0 ? range(0.1f, 0.6f) : 0.0f);
    setFloat("FILTER_TYPE", random.nextInt(5) == 0 ? (float)(1 + random.nextInt(2)) : 0.0f);
    setFloat("CHORUS", random.nextInt(3) == 0 ? range(0.3f, 1.0f) : 0.0f);
    setFloat("DELAY", random.nextInt(3) == 0 ? range(0.15f, 0.6f) : 0.0f);
    setFloat("FOLD", random.nextInt(3) == 0 ? range(0.2f, 0.7f) : 0.0f);
    if (pluck)
        setFloat("CUTOFF", range(300.0f, 3000.0f));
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
