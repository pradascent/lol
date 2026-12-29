#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "VoiceMix.h"
#include <array>
#include <cmath>

namespace
{
constexpr int tableSize = 4096;
constexpr double twoPi = juce::MathConstants<double>::twoPi;

// Band-limited tables: one set per harmonic limit, so that high notes do not alias.
constexpr std::array<int, 17> harmonicLimits { 1024, 512, 256, 128, 96, 64, 48, 32, 24, 16, 12, 8, 6, 4, 3, 2, 1 };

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
    LOLVoice(LOLAudioProcessor& ownerIn)
        : owner(ownerIn), parameters(ownerIn.parameters), effectiveLfoRate(ownerIn.effectiveLfoRate)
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
            pluck.prepare(sampleRate);
            smoothPluck.reset(sampleRate, 0.004);
            declickDecay = (float)std::exp(-1.0 / (0.003 * sampleRate));
            for (auto* value : { &smoothResonance, &smoothDrive, &smoothFold, &smoothMix, &smoothUnison,
                                 &smoothOscALevel, &smoothOscBLevel, &smoothOscCLevel,
                                 &smoothOscAPhase, &smoothOscBPhase, &smoothOscCPhase })
                value->reset(sampleRate, 0.02);
            smoothCutoff.reset(sampleRate, 0.02);
            smoothLfo2.reset(sampleRate, 0.02);
        }

        lastSample = {};
        declickSample = {};
    }

    void startNote(int midiNote, float velocity, juce::SynthesiserSound*, int wheel) override
    {
        pitchWheelMoved(wheel);
        frequency = juce::MidiMessage::getMidiNoteInHertz(midiNote);
        amplitude = velocity;
        pluck.trigger(velocity);
        smoothPluck.setCurrentAndTargetValue(load("PLUCK"));
        phaseA = phaseB = phaseC = phaseSub = 0.0;
        // Unison copies start at random phases so they do not sum into one peak.
        phaseLeft = juce::Random::getSystemRandom().nextDouble();
        phaseRight = juce::Random::getSystemRandom().nextDouble();
        lfoPhase = 0.0;
        lfo2Phase = 0.0;
        wobblePhase = 0.0;
        smoothLfo2.setCurrentAndTargetValue(load("LFO2_DEPTH"));
        phaseLeft2 = juce::Random::getSystemRandom().nextDouble();
        phaseRight2 = juce::Random::getSystemRandom().nextDouble();
        sample = owner.currentSample();
        noteRatio = std::pow(2.0, (midiNote - 60) / 12.0);   // files play as recorded on C4
        samplePosition = sample == nullptr ? 0.0
            : (double)load("SMP_START") * (double)(sample->audio.getNumSamples() - 1);
        filterEnv = 1.0f;
        pitchEnv = 1.0f;
        phaseFm = 0.0;
        filterIC1 = {}; filterIC2 = {};
        formIC1 = {}; formIC2 = {};
        filter2IC1 = {}; filter2IC2 = {};
        for (auto& phase : superPhase)
            phase = juce::Random::getSystemRandom().nextDouble();
        // A new note starts at the current knob positions, without a glide.
        smoothCutoff.setCurrentAndTargetValue(load("CUTOFF"));
        smoothResonance.setCurrentAndTargetValue(load("RESONANCE"));
        smoothDrive.setCurrentAndTargetValue(load("DRIVE"));
        smoothFold.setCurrentAndTargetValue(load("FOLD"));
        smoothMix.setCurrentAndTargetValue(load("OSC_MIX"));
        smoothOscALevel.setCurrentAndTargetValue(load("OSC_A_LEVEL"));
        smoothOscBLevel.setCurrentAndTargetValue(load("OSC_B_LEVEL"));
        smoothOscCLevel.setCurrentAndTargetValue(juce::jmax(load("OSC_C"), load("OSC_C_LEVEL")));
        smoothOscAPhase.setCurrentAndTargetValue(load("OSC_A_PHASE") / 360.0f);
        smoothOscBPhase.setCurrentAndTargetValue(load("OSC_B_PHASE") / 360.0f);
        smoothOscCPhase.setCurrentAndTargetValue(load("OSC_C_PHASE") / 360.0f);
        smoothUnison.setCurrentAndTargetValue(load("UNISON")
                                             + (1.0f - load("UNISON")) * 0.8f * load("MACRO_WIDTH"));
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
        const int shapeC = (int)parameters.getRawParameterValue("SHAPE_C")->load();

        const float fmAmount = parameters.getRawParameterValue("FM")->load();
        const float subLevel = parameters.getRawParameterValue("SUB")->load();
        const float movement = parameters.getRawParameterValue("MOVEMENT")->load();
        smoothPluck.setTargetValue(load("PLUCK"));
        const float oscCDetune = parameters.getRawParameterValue("DETUNE")->load();

        // Not during release: setParameters() would overwrite the release rate
        // that noteOff() calculated from the current envelope level.
        if (!releasing)
            updateEnvelope();

        // Movement is now a small musical detune in cents, not a 12% pitch jump.
        const auto pitchRatio = [this](const char* osc)
        {
            const juce::String prefix = "OSC_" + juce::String(osc) + "_";
            const float oct = parameters.getRawParameterValue(prefix + "OCT")->load();
            const float semi = parameters.getRawParameterValue(prefix + "SEMI")->load();
            const float fine = parameters.getRawParameterValue(prefix + "FINE")->load();
            return std::pow(2.0, ((double)oct * 12.0 + (double)semi + (double)fine / 100.0) / 12.0);
        };
        // OSC B retains the original MOVEMENT detune as an additive modulation.
        const double detuneB = std::pow(2.0, (movement * 12.0) / 1200.0);
        const double detuneC = std::pow(2.0, oscCDetune / 1200.0);
        const double incrementA = frequency * bend * pitchRatio("A") / sampleRate;
        const double incrementB = frequency * bend * pitchRatio("B") * detuneB / sampleRate;
        const double incrementC = frequency * bend * pitchRatio("C") * detuneC / sampleRate;
        const double incrementSub = (frequency * bend * 0.5) / sampleRate;

        auto levelA = WaveBank::levelFor(incrementA);
        auto levelB = WaveBank::levelFor(incrementB);
        auto levelC = WaveBank::levelFor(incrementC);

        const float unisonBase = load("UNISON");
        const float unison = unisonBase + (1.0f - unisonBase) * 0.8f * load("MACRO_WIDTH");
        const float wobble = load("MACRO_WOBBLE");
        const double wobbleIncrement = owner.wobbleRate.load(std::memory_order_relaxed) / sampleRate;
        const float filterEnvAmount = parameters.getRawParameterValue("FENV")->load();
        const float lfoDepth = parameters.getRawParameterValue("LFO")->load();
        const float lfoRate = effectiveLfoRate.load(std::memory_order_relaxed);

        smoothCutoff.setTargetValue(load("CUTOFF"));
        smoothResonance.setTargetValue(load("RESONANCE"));
        smoothDrive.setTargetValue(load("DRIVE"));
        smoothFold.setTargetValue(load("FOLD"));
        smoothMix.setTargetValue(load("OSC_MIX"));
        smoothOscALevel.setTargetValue(load("OSC_A_LEVEL"));
        smoothOscBLevel.setTargetValue(load("OSC_B_LEVEL"));
        smoothOscCLevel.setTargetValue(juce::jmax(load("OSC_C"), load("OSC_C_LEVEL")));
        smoothOscAPhase.setTargetValue(load("OSC_A_PHASE") / 360.0f);
        smoothOscBPhase.setTargetValue(load("OSC_B_PHASE") / 360.0f);
        smoothOscCPhase.setTargetValue(load("OSC_C_PHASE") / 360.0f);
        smoothUnison.setTargetValue(unison);

        smoothLfo2.setTargetValue(load("LFO2_DEPTH"));
        const int lfo2Target = (int)load("LFO2_TARGET");   // pitch, volume, fold, mix
        const double lfo2Increment = owner.effectiveLfo2Rate.load(std::memory_order_relaxed) / sampleRate;

        const double spread = std::pow(2.0, (unison * 18.0) / 1200.0);
        const double incrementLeft = incrementA / spread;
        const double incrementRight = incrementA * spread;
        auto levelRight = WaveBank::levelFor(incrementRight);
        const double lfoIncrement = lfoRate / sampleRate;
        const double narrow = std::sqrt(spread);

        const float sampleLevel = 0.0f;   // added sounds are switched off
        const float synthLevel = 1.0f;
        const bool reversed = load("SMP_REVERSE") > 0.5f, looped = load("SMP_LOOP") > 0.5f;
        const double sampleStep = sample == nullptr ? 0.0
            : noteRatio * bend * std::pow(2.0, load("SMP_PITCH") / 12.0) * sample->sampleRate / sampleRate;
        const float filterEnvDecay = (float)std::exp(-4.0 /
            (parameters.getRawParameterValue("DECAY")->load() * sampleRate));

        // TPT state-variable low-pass. Coefficients are refreshed every few
        // samples so the envelope and LFO can move the cutoff.
        float k = 2.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
        float f1 = 0.0f, f2 = 0.0f, f3 = 0.0f;

        const float fmDeep = parameters.getRawParameterValue("FM_DEEP")->load();
        const double fmRatio = parameters.getRawParameterValue("FM_RATIO")->load();
        const float noiseLevel = parameters.getRawParameterValue("NOISE")->load();
        const float pitchAmount = parameters.getRawParameterValue("PITCH_ENV")->load();
        const int filterType = (int)parameters.getRawParameterValue("FILTER_TYPE")->load();

        // Pitch envelope: starts up to three octaves high and falls quickly.
        const float pitchEnvDecay = (float)std::exp(-1.0 / (0.035 * sampleRate));
        double pitch = 1.0;

        // Supersaw and distortion add loudness, so the level comes down with them.
        const float outputGain = 0.19f / ((1.0f + 0.6f * load("SUPER")) * (1.0f + 0.4f * load("DIST")));

        // Morph walks from shape A through the other waves: sine, triangle, saw, square, bright.
        const int order[] = { 0, 3, 1, 2, 4 };
        const int start = shapeA == 0 ? 0 : shapeA == 3 ? 1 : shapeA == 1 ? 2 : shapeA == 2 ? 3 : 4;
        const float morphKnob = load("MORPH");
        float morph = morphKnob;
        auto oscillator = [&](auto level, double phase)
        {
            if (shapeA == 5 || morph <= 0.0f)
                return shapeA == 5 ? owner.readCustomWave(0, level, phase) : (float)waveBank.read(shapeA, level, phase);

            const float position = morph * 4.0f;
            const int step = juce::jmin(3, (int)position);
            const float mix = position - (float)step;
            const float from = waveBank.read(order[(start + step) % 5], level, phase);
            const float to = waveBank.read(order[(start + step + 1) % 5], level, phase);
            return from + (to - from) * mix;
        };

        // Supersaw: six more detuned saws, three per side.
        const float super = load("SUPER");
        const double superCents[] = { -18.0, -7.0, 7.0, 18.0 };
        std::array<double, 4> superStep {};
        for (size_t v = 0; v < 4; ++v)
            superStep[v] = incrementA * std::pow(2.0, superCents[v] / 1200.0);
        auto levelSuper = WaveBank::levelFor(superStep[3]);

        const float distBase = load("DIST");
        const float dist = distBase + (1.0f - distBase) * 0.7f * load("MACRO_DIRT");
        const int distType = (int)load("DIST_TYPE");
        const bool steep = load("SLOPE") > 0.5f;
        float b1 = 0.0f, b2 = 0.0f, b3 = 0.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            const float env = envelope.getNextSample();

            if (releasing && (env < 0.000015f || !envelope.isActive()))
            {
                lastSample = {};
                clearCurrentNote();
                break;
            }

            const float cutoff = smoothCutoff.getNextValue();
            const float resonance = smoothResonance.getNextValue();
            const float drive = smoothDrive.getNextValue();
            float fold = smoothFold.getNextValue();
            float oscMix = smoothMix.getNextValue();
            const float lfo2Depth = smoothLfo2.getNextValue();
            const float lfo2 = lfo2Depth > 0.0f ? (float)std::sin(twoPi * lfo2Phase) : 0.0f;
            float tremolo = 1.0f;
            if (lfo2Target == 1)
                tremolo = 1.0f - lfo2Depth * (0.5f - 0.5f * lfo2);
            else if (lfo2Target == 2)
                fold = juce::jlimit(0.0f, 1.0f, fold + lfo2Depth * (0.5f + 0.5f * lfo2));
            else if (lfo2Target == 3)
                oscMix = juce::jlimit(0.0f, 1.0f, oscMix + 0.5f * lfo2Depth * lfo2);
            morph = lfo2Target == 4 ? juce::jlimit(0.0f, 1.0f, morphKnob + lfo2Depth * (0.5f + 0.5f * lfo2))
                                    : morphKnob;
            const float width = smoothUnison.getNextValue();
            const float strike = pluck.next(smoothPluck.getNextValue());
            const float driveGain = 1.0f + drive * 5.0f;

            if (i % 16 == 0)
            {
                const float octaves = 5.0f * filterEnvAmount * filterEnv
                                    + 2.0f * lfoDepth * (float)std::sin(twoPi * lfoPhase)
                                    - 4.0f * wobble * (0.5f - 0.5f * (float)std::cos(twoPi * wobblePhase));
                const float safeCutoff = juce::jlimit(30.0f, (float)(sampleRate * 0.42),
                                                      cutoff * std::pow(2.0f, octaves));
                k = 2.0f - 1.8f * juce::jlimit(0.0f, 0.95f, resonance);
                const float g = std::tan(juce::MathConstants<float>::pi * safeCutoff / (float)sampleRate);
                a1 = 1.0f / (1.0f + g * (g + k));
                a2 = g * a1;
                a3 = g * a2;
                if (filterType == 4)
                {
                    // Second parallel resonance for a vowel-like formant.
                    const float fg = std::tan(juce::MathConstants<float>::pi * juce::jmin(safeCutoff * 2.4f, (float)sampleRate * 0.42f) / (float)sampleRate);
                    f1 = 1.0f / (1.0f + fg * (fg + k));
                    f2 = fg * f1; f3 = fg * f2;
                }
                // Second stage for 24 dB: fixed, gentle resonance.
                b1 = 1.0f / (1.0f + g * (g + 1.41f));
                b2 = g * b1;
                b3 = g * b2;

                pitch = std::pow(2.0, 3.0 * pitchAmount * pitchEnv + strike * 0.10);
                if (lfo2Target == 0)
                    pitch *= std::pow(2.0, 2.0 * lfo2Depth * lfo2 / 12.0);   // up to 2 semitones
                levelSuper = WaveBank::levelFor(superStep[3] * pitch);
                levelA = WaveBank::levelFor(incrementA * pitch);
                levelB = WaveBank::levelFor(incrementB * pitch);
                levelC = WaveBank::levelFor(incrementC * pitch);
                levelRight = WaveBank::levelFor(incrementRight * pitch);
            }

            // FM is deliberately subtle at low settings. It is not always-on.
            const float wob = 0.5f + 0.5f * (float)std::sin(twoPi * lfoPhase);
            const float phaseMod = (float)std::sin(twoPi * phaseB) * fmAmount * 0.045f
                                 + (float)std::sin(twoPi * phaseFm)
                                       * (fmDeep * (0.15f + 0.6f * filterEnv + 1.2f * lfoDepth * wob)
                                          + 0.16f * strike);
            const float phaseOffsetA = smoothOscAPhase.getNextValue();
            const float phaseOffsetB = smoothOscBPhase.getNextValue();
            const float phaseOffsetC = smoothOscCPhase.getNextValue();
            const float oscA = oscillator(levelA, phaseA + phaseOffsetA + phaseMod);
            const float oscB = (shapeB == 5 ? owner.readCustomWave(1, levelB, phaseB + phaseOffsetB) : waveBank.read(shapeB, levelB, phaseB + phaseOffsetB));
            const float oscC = (shapeC == 5 ? owner.readCustomWave(2, levelC, phaseC + phaseOffsetC) : waveBank.read(shapeC, levelC, phaseC + phaseOffsetC));
            const float sub = (float)std::sin(twoPi * phaseSub);

            // Preserve OSC_MIX as the A/B blend control. New per-oscillator
            // levels then set the balance; a smoothed L1 safety gain prevents
            // correlated peaks from growing unchecked without changing ratios.
            const float levelAUser = smoothOscALevel.getNextValue();
            const float levelBUser = smoothOscBLevel.getNextValue();
            const float levelCUser = smoothOscCLevel.getNextValue();
            const float gainA = (1.0f - oscMix) * levelAUser;
            const float gainB = oscMix * levelBUser;
            const float gainC = levelCUser;
            const double offset = phaseOffsetA + phaseMod;
            const bool wide = width > 0.0f && gainA > 0.0f;
            const float pairL = wide ? oscillator(levelRight, phaseLeft + offset)
                                     + oscillator(levelRight, phaseRight2 + offset) : 0.0f;
            const float pairR = wide ? oscillator(levelRight, phaseRight + offset)
                                     + oscillator(levelRight, phaseLeft2 + offset) : 0.0f;
            auto samples = lol::mixOscillators(oscA, oscB, oscC, gainA, gainB, gainC, width, pairL, pairR);
            const float noise = (noiseSource.nextFloat() * 2.0f - 1.0f) * noiseLevel
                              * 0.6f * juce::MathConstants<float>::sqrt2 * (1.0f + 1.5f * strike);
            for (auto& channel : samples)
                channel += sub * subLevel * 0.22f + noise;

            if (super > 0.0f)
                for (size_t v = 0; v < 4; ++v)
                {
                    samples[v % 2] += (float)waveBank.read(1, levelSuper, superPhase[v]) * 0.37f * super * levelAUser;
                    superPhase[v] += superStep[v] * pitch;
                    superPhase[v] -= std::floor(superPhase[v]);
                }

            samples[0] *= synthLevel;
            samples[1] *= synthLevel;

            if (sample != nullptr && sampleLevel > 0.0f)
            {
                const int length = sample->audio.getNumSamples();
                if (looped || samplePosition < (double)length)
                {
                    const double wrapped = std::fmod(samplePosition, (double)length);
                    const double readAt = reversed ? (double)(length - 1) - wrapped : wrapped;
                    const int first = juce::jlimit(0, length - 1, (int)readAt);
                    const float fraction = (float)juce::jlimit(0.0, 1.0, readAt - first);

                    for (int ch = 0; ch < 2; ++ch)
                    {
                        const auto* data = sample->audio.getReadPointer(
                            juce::jmin(ch, sample->audio.getNumChannels() - 1));
                        // Four-point cubic interpolation.
                        const float y0 = data[juce::jmax(0, first - 1)], y1 = data[first],
                                    y2 = data[juce::jmin(length - 1, first + 1)],
                                    y3 = data[juce::jmin(length - 1, first + 2)];
                        const float value = y1 + 0.5f * fraction * (y2 - y0
                            + fraction * (2.0f * y0 - 5.0f * y1 + 4.0f * y2 - y3
                            + fraction * (3.0f * (y1 - y2) + y3 - y0)));
                        samples[(size_t)ch] += value * sampleLevel;
                    }
                    samplePosition += sampleStep * pitch;
                }
            }

            for (size_t ch = 0; ch < 2; ++ch)
            {
                float sample = samples[ch];
                // Faded in over the first 1%, so there is no level jump at zero.
                if (drive > 0.0f)
                    sample += juce::jmin(1.0f, drive * 100.0f)
                            * (std::tanh(sample * driveGain) / std::tanh(driveGain) - sample);

                const float v3 = sample - filterIC2[ch];
                const float v1 = a1 * filterIC1[ch] + a2 * v3;
                const float v2 = filterIC2[ch] + a2 * filterIC1[ch] + a3 * v3;
                filterIC1[ch] = 2.0f * v1 - filterIC1[ch];
                filterIC2[ch] = 2.0f * v2 - filterIC2[ch];
                float filtered = filterType == 1 ? v1
                               : filterType == 2 ? sample - k * v1 - v2
                               : filterType == 3 ? sample - k * v1
                               : filterType == 4 ? k * v1 : v2;
                if (filterType == 4)
                {
                    const float z = sample - formIC2[ch];
                    const float band = f1 * formIC1[ch] + f2 * z;
                    const float low = formIC2[ch] + f2 * formIC1[ch] + f3 * z;
                    formIC1[ch] = 2.0f * band - formIC1[ch];
                    formIC2[ch] = 2.0f * low - formIC2[ch];
                    filtered = 0.65f * filtered + 0.35f * k * band;
                }
                if (steep && filterType < 3)
                {
                    const float in = std::tanh(filtered);   // saturation between the stages
                    const float w3 = in - filter2IC2[ch];
                    const float w1 = b1 * filter2IC1[ch] + b2 * w3;
                    const float w2 = filter2IC2[ch] + b2 * filter2IC1[ch] + b3 * w3;
                    filter2IC1[ch] = 2.0f * w1 - filter2IC1[ch];
                    filter2IC2[ch] = 2.0f * w2 - filter2IC2[ch];
                    filtered = filterType == 1 ? w1 : filterType == 2 ? in - 1.41f * w1 - w2 : w2;
                }

                float shaped = filtered + juce::jmin(1.0f, fold * 100.0f)
                                          * (std::sin(filtered * (1.0f + fold * 6.0f)) - filtered);
                if (dist > 0.0f)
                {
                    const float driven = shaped * (1.0f + dist * 12.0f);
                    float wet;
                    if (distType == 1)
                        wet = juce::jlimit(-1.0f, 1.0f, driven) * 0.8f;
                    else if (distType == 2)
                        wet = std::sin(driven);
                    else if (distType == 3)
                    {
                        const float steps = std::pow(2.0f, 6.0f - 4.5f * dist);
                        wet = std::round(shaped * steps) / steps * (1.0f + dist * 2.0f);
                    }
                    else
                        wet = std::tanh(driven);

                    shaped += juce::jmin(1.0f, dist * 10.0f) * (wet / (1.0f + dist) - shaped);
                }
                lastSample[ch] = shaped * env * amplitude * outputGain * tremolo;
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
            wobblePhase += wobbleIncrement;
            wobblePhase -= std::floor(wobblePhase);
            lfo2Phase += lfo2Increment;
            lfo2Phase -= std::floor(lfo2Phase);
            phaseLeft += incrementLeft * pitch;
            phaseRight += incrementRight * pitch;
            phaseLeft2 += incrementA / narrow * pitch;
            phaseRight2 += incrementA * narrow * pitch;
            phaseLeft2 -= std::floor(phaseLeft2);
            phaseRight2 -= std::floor(phaseRight2);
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
    float load(const char* id) const { return parameters.getRawParameterValue(id)->load(); }

    void updateEnvelope()
    {
        envelope.setParameters({
            parameters.getRawParameterValue("ATTACK")->load(),
            parameters.getRawParameterValue("DECAY")->load(),
            parameters.getRawParameterValue("SUSTAIN")->load(),
            parameters.getRawParameterValue("RELEASE")->load()
        });
    }

    LOLAudioProcessor& owner;
    juce::AudioProcessorValueTreeState& parameters;
    std::atomic<float>& effectiveLfoRate;
    std::shared_ptr<const LOLSample> sample;
    double samplePosition = 0.0, noteRatio = 1.0;
    double phaseLeft2 = 0.0, phaseRight2 = 0.0;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> smoothCutoff { 1800.0f };
    juce::SmoothedValue<float> smoothResonance, smoothDrive, smoothFold, smoothMix, smoothUnison, smoothLfo2;
    juce::SmoothedValue<float> smoothOscALevel, smoothOscBLevel, smoothOscCLevel;
    juce::SmoothedValue<float> smoothOscAPhase, smoothOscBPhase, smoothOscCPhase;
    double lfo2Phase = 0.0, wobblePhase = 0.0;
    std::array<double, 4> superPhase {};
    std::array<float, 2> filter2IC1 {}, filter2IC2 {};
    std::array<float, 2> formIC1 {}, formIC2 {};
    juce::ADSR envelope;
    double frequency = 110.0;
    double bend = 1.0;
    double phaseA = 0.0, phaseB = 0.0, phaseC = 0.0, phaseSub = 0.0;
    float amplitude = 0.0f;
    std::array<float, 2> filterIC1 {}, filterIC2 {};
    double phaseLeft = 0.0, phaseRight = 0.0, lfoPhase = 0.0;
    lol::Pluck pluck;
    juce::SmoothedValue<float> smoothPluck;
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
    for (int voice = 0; voice < 8; ++voice)
        synth.addVoice(new LOLVoice(*this));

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
        juce::StringArray{ "Sine", "Saw", "Square", "Triangle", "Bright", "Custom" }, 1));
    layout.push_back(std::make_unique<Choice>("SHAPE_B", "OSC B Shape",
        juce::StringArray{ "Sine", "Saw", "Square", "Triangle", "Bright", "Custom" }, 0));
    // New independent oscillator controls. Legacy IDs below remain intact so
    // existing sessions and automation continue to load unchanged.
    const juce::StringArray waveChoices { "Sine", "Saw", "Square", "Triangle", "Bright", "Custom" };
    layout.push_back(std::make_unique<Choice>("SHAPE_C", "OSC C Shape", waveChoices, 4));
    for (const auto& osc : { juce::String("A"), juce::String("B"), juce::String("C") })
    {
        layout.push_back(std::make_unique<Float>("OSC_" + osc + "_LEVEL", "OSC " + osc + " Level", 0.0f, 1.0f, osc == "C" ? 0.0f : 1.0f));
        layout.push_back(std::make_unique<Float>("OSC_" + osc + "_OCT", "OSC " + osc + " Octave", -3.0f, 3.0f, 0.0f));
        layout.push_back(std::make_unique<Float>("OSC_" + osc + "_SEMI", "OSC " + osc + " Semitone", -12.0f, 12.0f, 0.0f));
        layout.push_back(std::make_unique<Float>("OSC_" + osc + "_FINE", "OSC " + osc + " Fine Tune", -100.0f, 100.0f, 0.0f));
        layout.push_back(std::make_unique<Float>("OSC_" + osc + "_PHASE", "OSC " + osc + " Phase", 0.0f, 360.0f, 0.0f));
    }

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
        juce::StringArray{ "Low-pass", "Band-pass", "High-pass", "Notch", "Formant" }, 0));
    layout.push_back(std::make_unique<Float>("CHORUS", "Chorus", 0.0f, 1.0f, 0.0f));
    layout.push_back(std::make_unique<Float>("DELAY", "Delay", 0.0f, 1.0f, 0.2f));
    layout.push_back(std::make_unique<Float>("FOLD", "Fold", 0.0f, 1.0f, 0.0f));

    layout.push_back(std::make_unique<juce::AudioParameterBool>("SYNC", "Tempo Sync", false));

    layout.push_back(std::make_unique<Float>("SYNTH_LEVEL", "Synth Level", 0.0f, 1.0f, 1.0f));
    layout.push_back(std::make_unique<Float>("SMP_LEVEL", "Sample Level", 0.0f, 1.0f, 0.0f));
    layout.push_back(std::make_unique<Float>("SMP_START", "Sample Start", 0.0f, 0.95f, 0.0f));
    layout.push_back(std::make_unique<Float>("SMP_PITCH", "Sample Pitch",
        juce::NormalisableRange<float>(-24.0f, 24.0f, 1.0f), 0.0f));
    layout.push_back(std::make_unique<juce::AudioParameterBool>("SMP_REVERSE", "Sample Reverse", false));
    layout.push_back(std::make_unique<juce::AudioParameterBool>("SMP_LOOP", "Sample Loop", false));

    layout.push_back(std::make_unique<Choice>("LFO2_TARGET", "LFO 2 Target",
        juce::StringArray{ "Pitch", "Volume", "Fold", "OSC Mix", "Morph" }, 0));
    layout.push_back(std::make_unique<Float>("MORPH", "Wave Morph", 0.0f, 1.0f, 0.0f));
    layout.push_back(std::make_unique<Float>("SUPER", "Supersaw", 0.0f, 1.0f, 0.0f));
    layout.push_back(std::make_unique<Float>("DIST", "Distortion", 0.0f, 1.0f, 0.0f));
    layout.push_back(std::make_unique<Choice>("DIST_TYPE", "Distortion Type",
        juce::StringArray{ "Soft", "Hard", "Foldback", "Crush" }, 0));
    layout.push_back(std::make_unique<Choice>("SLOPE", "Filter Slope",
        juce::StringArray{ "12 dB", "24 dB" }, 0));
    layout.push_back(std::make_unique<Float>("OTT", "OTT", 0.0f, 1.0f, 0.0f));
    layout.push_back(std::make_unique<Float>("LFO2_DEPTH", "LFO 2 Depth", 0.0f, 1.0f, 0.0f));
    layout.push_back(std::make_unique<Float>("LFO2_RATE", "LFO 2 Rate", 0.1f, 12.0f, 5.0f));

    layout.push_back(std::make_unique<Choice>("ARP_MODE", "Arp Mode",
        juce::StringArray{ "Arp Off", "Up", "Down", "Up-Down", "Random" }, 0));
    layout.push_back(std::make_unique<Choice>("ARP_RATE", "Arp Rate",
        juce::StringArray{ "1/4", "1/8", "1/16", "1/32" }, 2));
    layout.push_back(std::make_unique<Choice>("ARP_OCT", "Arp Octaves",
        juce::StringArray{ "1 Oct", "2 Oct", "3 Oct" }, 0));

    // Bottom knobs: added on top of the sound at playback, never written into it.
    layout.push_back(std::make_unique<Float>("MACRO_WOBBLE", "Wobble", 0.0f, 1.0f, 0.0f));
    layout.push_back(std::make_unique<Float>("MACRO_DIRT", "Dirt", 0.0f, 1.0f, 0.0f));
    layout.push_back(std::make_unique<Float>("MACRO_WIDTH", "Width", 0.0f, 1.0f, 0.0f));
    layout.push_back(std::make_unique<Float>("MACRO_SPACE", "Space", 0.0f, 1.0f, 0.0f));

    layout.push_back(std::make_unique<Float>("PLUCK", "Pluck", 0.0f, 1.0f, 0.0f));

    // Append only. Existing host automation and preset parameter IDs remain stable.
    layout.push_back(std::make_unique<Float>("MATCH_DB", "Level Match", -12.0f, 9.0f, 0.0f));
    return { layout.begin(), layout.end() };
}

void LOLAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    // Light on the CPU: voices run at the host rate (factor 0 = no oversampling).
    // Factor 1 gives cleaner FM, drive and fold at about twice the voice cost.
    maxBlockSize = juce::jmax(1, samplesPerBlock);
    oversampling = std::make_unique<juce::dsp::Oversampling<float>>(
        (size_t)juce::jmax(1, getTotalNumOutputChannels()), 0,
        juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
    oversampling->initProcessing((size_t)maxBlockSize);
    setLatencySamples(juce::roundToInt(oversampling->getLatencyInSamples()));
    oversampledMidi.ensureSize(8192);
    arpMidi.ensureSize(8192);
    limiterGain = 1.0f;
    fadeLength = juce::jmax(1, (int)(sampleRate * .005));
    heldOutput = {};
    fadeLeft = 0;
    renderedVersion = patchVersion.load();
    matchGain.reset(sampleRate, .018);
    matchGain.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(parameters.getRawParameterValue("MATCH_DB")->load()));
    resetArpeggiator();
    synth.setCurrentPlaybackSampleRate(sampleRate);

    using Type = juce::dsp::LinkwitzRileyFilterType;
    const juce::dsp::ProcessSpec ottSpec { sampleRate, (juce::uint32)maxBlockSize,
                                           (juce::uint32)juce::jmax(1, getTotalNumOutputChannels()) };
    for (auto* filter : { &ottLow, &ottRest, &ottMid, &ottHigh, &ottAllpass })
        filter->prepare(ottSpec);
    ottLow.setType(Type::lowpass);     ottLow.setCutoffFrequency(120.0f);
    ottRest.setType(Type::highpass);   ottRest.setCutoffFrequency(120.0f);
    ottMid.setType(Type::lowpass);     ottMid.setCutoffFrequency(2500.0f);
    ottHigh.setType(Type::highpass);   ottHigh.setCutoffFrequency(2500.0f);
    ottAllpass.setType(Type::allpass); ottAllpass.setCutoffFrequency(2500.0f);
    ottWasOn = false;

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
        line.assign((size_t)juce::jmax(4.0, sampleRate * 2.0), 0.0f);
    delayPosition = 0;
    delaySend.reset(sampleRate, 0.02);
    delaySend.setCurrentAndTargetValue(parameters.getRawParameterValue("DELAY")->load());
    delayTime.reset(sampleRate, 0.1);
    delayTime.setCurrentAndTargetValue((float)(sampleRate * 0.375));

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

    // With SYNC on, the LFO snaps to the nearest note length and the delay
    // is a dotted eighth of the host tempo.
    double bpm = 120.0;
    if (auto* playHead = getPlayHead())
        if (auto position = playHead->getPosition())
            if (auto hostBpm = position->getBpm())
                if (*hostBpm > 0.0)
                    bpm = *hostBpm;

    const bool sync = parameters.getRawParameterValue("SYNC")->load() > 0.5f;
    wobbleRate.store((float)(bpm / 30.0), std::memory_order_relaxed);
    const float width = parameters.getRawParameterValue("MACRO_WIDTH")->load();
    const float space = parameters.getRawParameterValue("MACRO_SPACE")->load();
    auto added = [](float base, float extra) { return base + (1.0f - base) * extra; };
    auto synced = [sync, bpm](float rate)
    {
        if (!sync)
            return rate;

        // Cycles per beat: from one per two bars up to 1/32 notes.
        const double divisions[] = { 0.125, 0.25, 0.5, 1.0, 1.5, 2.0, 3.0, 4.0, 6.0, 8.0 };
        const double beatsPerSecond = bpm / 60.0;
        double best = divisions[0] * beatsPerSecond;
        for (double division : divisions)
            if (std::abs(std::log(division * beatsPerSecond / rate)) < std::abs(std::log(best / rate)))
                best = division * beatsPerSecond;
        return (float)best;
    };
    effectiveLfoRate.store(synced(parameters.getRawParameterValue("LFO_RATE")->load()), std::memory_order_relaxed);
    effectiveLfo2Rate.store(synced(parameters.getRawParameterValue("LFO2_RATE")->load()), std::memory_order_relaxed);

    const int arpMode = (int)parameters.getRawParameterValue("ARP_MODE")->load();
    if (arpMode > 0 || arpWasOn)
    {
        runArpeggiator(midi, buffer.getNumSamples(), bpm, arpMode);
        renderSynth(buffer, arpMidi);
    }
    else
    {
        renderSynth(buffer, midi);
    }

    {
        // In pieces: the host may send a block longer than the chorus was prepared for.
        chorus.setMix(0.5f * added(parameters.getRawParameterValue("CHORUS")->load(), 0.7f * width));
        juce::dsp::AudioBlock<float> block(buffer);
        const int largest = juce::jmax(1, maxBlockSize);
        for (int start = 0; start < buffer.getNumSamples(); start += largest)
        {
            auto part = block.getSubBlock((size_t)start,
                (size_t)juce::jmin(largest, buffer.getNumSamples() - start));
            chorus.process(juce::dsp::ProcessContextReplacing<float>(part));
        }
    }

    // Ping-pong delay. The amount scales what goes in, so echoes that are
    // already sounding fade out naturally when the preset changes.
    delaySend.setTargetValue(added(parameters.getRawParameterValue("DELAY")->load(), 0.4f * space));
    const int channels = juce::jmin(2, buffer.getNumChannels());
    const size_t length = delayLines[0].size();

    if (length > 0 && channels > 0)
    {
        const double seconds = sync ? 0.75 * 60.0 / bpm : 0.375;
        delayTime.setTargetValue((float)juce::jlimit(1.0, (double)(length - 2), seconds * getSampleRate()));

        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const double readAt = std::fmod((double)delayPosition + (double)length
                                                - (double)delayTime.getNextValue(), (double)length);
            const size_t first = (size_t)readAt, second = (first + 1) % length;
            const float fraction = (float)(readAt - (double)first);

            std::array<float, 2> echo {};
            for (size_t ch = 0; ch < 2; ++ch)
                echo[ch] = delayLines[ch][first] + (delayLines[ch][second] - delayLines[ch][first]) * fraction;

            // Both sides feed the echo, so right-only chorus and unison detail is kept.
            const float input = 0.5f * (buffer.getSample(0, i) + buffer.getSample(channels - 1, i));

            delayLines[0][delayPosition] = input * delaySend.getNextValue() + echo[1] * 0.4f;
            delayLines[1][delayPosition] = echo[0] * 0.4f;

            for (int channel = 0; channel < channels; ++channel)
                buffer.addSample(channel, i, echo[(size_t)channel] * 0.7f);

            delayPosition = (delayPosition + 1) % length;
        }
    }

    // Always processed: bypassing at zero mix changed the dry level by about
    // 6 dB and left an old tail frozen inside the reverb.
    const float wet = added(parameters.getRawParameterValue("REVERB")->load(), 0.6f * space);
    reverbParams.wetLevel = wet * 0.32f;
    reverbParams.dryLevel = 1.0f - wet * 0.18f;
    reverb.setParameters(reverbParams);

    juce::dsp::AudioBlock<float> audioBlock(buffer);
    juce::dsp::ProcessContextReplacing<float> context(audioBlock);
    reverb.process(context);

    processOtt(buffer, parameters.getRawParameterValue("OTT")->load());

    // Output gain, then a stereo limiter: it turns loud sounds down instead of
    // clipping them. Instant attack, about 120 ms release, ceiling 0.9.
    matchGain.setTargetValue(juce::Decibels::decibelsToGain(parameters.getRawParameterValue("MATCH_DB")->load()));
    const auto version = patchVersion.load(std::memory_order_acquire);
    if (version != renderedVersion)
    {
        renderedVersion = version;
        fadeLeft = fadeLength;
    }
    const float limiterRelease = (float)std::exp(-1.0 / (0.12 * getSampleRate()));
    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        const float trim = .88f * matchGain.getNextValue();
        float peak = 0.0f;
        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
            peak = juce::jmax(peak, std::abs(buffer.getSample(channel, i) * trim));

        const float wanted = peak > 0.9f ? 0.9f / peak : 1.0f;
        limiterGain = wanted < limiterGain ? wanted
                                           : wanted + (limiterGain - wanted) * limiterRelease;

        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        {
            // Bridge discrete patch changes from the previous output sample.
            const float next = buffer.getSample(channel, i) * trim * limiterGain;
            auto& previous = heldOutput[(size_t)channel];
            const float out = fadeLeft > 0 ? next + (previous-next) * ((float)fadeLeft/fadeLength) : next;
            buffer.setSample(channel, i, out);
            if (fadeLeft <= 1) previous = out;
        }
        if (fadeLeft > 0) --fadeLeft;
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

void LOLAudioProcessor::processOtt(juce::AudioBuffer<float>& buffer, float amount)
{
    if (amount <= 0.0f)
    {
        ottWasOn = false;
        for (auto& meter : ottMeter)
            meter.store(0.0f, std::memory_order_relaxed);
        return;
    }
    if (!ottWasOn)
    {
        for (auto* filter : { &ottLow, &ottRest, &ottMid, &ottHigh, &ottAllpass })
            filter->reset();
        ottLevel.fill(0.0f);
        ottGain.fill(1.0f);
        ottWasOn = true;
    }

    const int channels = juce::jmin(2, buffer.getNumChannels());
    const float attack = (float)std::exp(-1.0 / (0.005 * getSampleRate()));
    const float release = (float)std::exp(-1.0 / (0.12 * getSampleRate()));

    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        std::array<std::array<float, 3>, 2> bands {};
        std::array<float, 3> peak {};
        for (int ch = 0; ch < channels; ++ch)
        {
            const float in = buffer.getSample(ch, i);
            const float rest = ottRest.processSample(ch, in);
            auto& band = bands[(size_t)ch];
            band[0] = ottAllpass.processSample(ch, ottLow.processSample(ch, in));
            band[1] = ottMid.processSample(ch, rest);
            band[2] = ottHigh.processSample(ch, rest);
            for (size_t b = 0; b < 3; ++b)
                peak[b] = juce::jmax(peak[b], std::abs(band[b]));
        }

        const bool update = (++ottCounter & 15) == 0;
        for (size_t b = 0; b < 3; ++b)
        {
            const float keep = peak[b] > ottLevel[b] ? attack : release;
            ottLevel[b] = peak[b] + (ottLevel[b] - peak[b]) * keep;

            if (update)
            {
                const float level = juce::Decibels::gainToDecibels(ottLevel[b], -100.0f);
                float change = juce::jlimit(-18.0f, 12.0f, (-22.0f - level) * 0.6f);
                // Quiet tails and silence are not boosted.
                if (change > 0.0f)
                    change *= juce::jlimit(0.0f, 1.0f, (level + 55.0f) / 15.0f);
                ottGain[b] = juce::Decibels::decibelsToGain(change);
            }
        }

        for (int ch = 0; ch < channels; ++ch)
        {
            float out = 0.0f;
            for (size_t b = 0; b < 3; ++b)
                out += bands[(size_t)ch][b] * (1.0f + amount * (ottGain[b] - 1.0f));
            buffer.setSample(ch, i, out);
        }
    }

    for (size_t b = 0; b < 3; ++b)   // -60 dB..0 dB after OTT
    {
        const float db = juce::Decibels::gainToDecibels(ottLevel[b] * (1.0f + amount * (ottGain[b] - 1.0f)), -60.0f);
        ottMeter[b].store(juce::jlimit(0.0f, 1.0f, (db + 60.0f) / 60.0f), std::memory_order_relaxed);
    }
}

void LOLAudioProcessor::resetArpeggiator()
{
    arpHeld.fill(0.0f);
    arpNote = -1;
    arpStep = 0;
    arpToNext = arpToOff = 0.0;
    arpWasOn = false;
}

void LOLAudioProcessor::runArpeggiator(const juce::MidiBuffer& input, int numSamples, double bpm, int mode)
{
    arpMidi.clear();

    // Just switched on or off: stop whatever is sounding.
    if ((mode > 0) != arpWasOn)
    {
        resetArpeggiator();
        arpMidi.addEvent(juce::MidiMessage::allNotesOff(arpChannel), 0);
        arpWasOn = mode > 0;
    }
    if (mode <= 0)
    {
        arpMidi.addEvents(input, 0, numSamples, 0);
        return;
    }

    const double beats[] = { 1.0, 0.5, 0.25, 0.125 };
    const double step = getSampleRate() * 60.0 / bpm
        * beats[juce::jlimit(0, 3, (int)parameters.getRawParameterValue("ARP_RATE")->load())];
    const int octaves = 1 + (int)parameters.getRawParameterValue("ARP_OCT")->load();

    auto anyHeld = [this]
    {
        for (float velocity : arpHeld)
            if (velocity > 0.0f)
                return true;
        return false;
    };

    auto event = input.begin();
    for (int i = 0; i < numSamples; ++i)
    {
        for (; event != input.end() && (*event).samplePosition <= i; ++event)
        {
            const auto message = (*event).getMessage();
            if (message.isNoteOn())
            {
                if (!anyHeld())
                {
                    arpStep = 0;
                    arpToNext = 0.0;
                }
                arpChannel = message.getChannel();
                arpHeld[(size_t)message.getNoteNumber()] = message.getFloatVelocity();
            }
            else if (message.isNoteOff())
            {
                arpHeld[(size_t)message.getNoteNumber()] = 0.0f;
            }
            else if (!message.isSustainPedalOn())   // the pedal would hold every step
            {
                if (message.isAllNotesOff() || message.isAllSoundOff())
                    arpHeld.fill(0.0f);
                arpMidi.addEvent(message, i);
            }
        }

        const bool playing = anyHeld();
        arpToOff -= 1.0;
        arpToNext -= 1.0;

        if (arpNote >= 0 && (!playing || arpToOff <= 0.0 || arpToNext <= 0.0))
        {
            arpMidi.addEvent(juce::MidiMessage::noteOff(arpChannel, arpNote), i);
            arpNote = -1;
        }

        if (!playing || arpToNext > 0.0)
            continue;

        // All held keys, low to high, repeated over the octave range.
        std::array<int, 384> notes {};
        std::array<float, 384> velocities {};
        int count = 0;
        for (int octave = 0; octave < octaves; ++octave)
            for (int key = 0; key < 128; ++key)
                if (arpHeld[(size_t)key] > 0.0f && key + 12 * octave < 128)
                {
                    notes[(size_t)count] = key + 12 * octave;
                    velocities[(size_t)count] = arpHeld[(size_t)key];
                    ++count;
                }

        int index = arpStep % count;
        if (mode == 2)
            index = count - 1 - index;
        else if (mode == 3)
        {
            const int period = juce::jmax(1, 2 * count - 2);
            const int place = arpStep % period;
            index = place < count ? place : period - place;
        }
        else if (mode == 4)
            index = juce::Random::getSystemRandom().nextInt(count);

        arpNote = notes[(size_t)index];
        arpMidi.addEvent(juce::MidiMessage::noteOn(arpChannel, arpNote, velocities[(size_t)index]), i);
        ++arpStep;
        arpToNext += step;
        if (arpToNext <= 0.0)
            arpToNext = step;
        arpToOff = step * 0.6;
    }
}

void LOLAudioProcessor::renderSynth(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    const int channels = juce::jmin(2, buffer.getNumChannels());
    if (oversampling == nullptr || channels == 0)
        return;

    for (int start = 0; start < buffer.getNumSamples(); start += maxBlockSize)
    {
        const int size = juce::jmin(maxBlockSize, buffer.getNumSamples() - start);
        auto block = juce::dsp::AudioBlock<float>(buffer).getSubBlock((size_t)start, (size_t)size);

        // The input is silent: this only provides the double-rate buffer to render into.
        auto high = oversampling->processSamplesUp(block);
        high.clear();

        float* pointers[2] {};
        for (int ch = 0; ch < channels; ++ch)
            pointers[ch] = high.getChannelPointer((size_t)ch);
        juce::AudioBuffer<float> view(pointers, channels, (int)high.getNumSamples());

        oversampledMidi.clear();
        for (const auto metadata : midi)
            if (metadata.samplePosition >= start && metadata.samplePosition < start + size)
                oversampledMidi.addEvent(metadata.data, metadata.numBytes,
                                         metadata.samplePosition - start);

        synth.renderNextBlock(view, oversampledMidi, 0, view.getNumSamples());
        oversampling->processSamplesDown(block);
    }
}

bool LOLAudioProcessor::isLocked(const juce::String& id) const
{
    return parameters.state.getProperty("locked", "").toString().contains(";" + id + ";");
}

void LOLAudioProcessor::setLocked(const juce::String& id, bool shouldBeLocked)
{
    if (isLocked(id) == shouldBeLocked)
        return;

    auto list = parameters.state.getProperty("locked", "").toString();
    if (shouldBeLocked)
        list << ";" << id << ";";
    else
        list = list.replace(";" + id + ";", "");

    parameters.state.setProperty("locked", list, nullptr);
}

void LOLAudioProcessor::randomize(const std::function<void(const char*, float)>& setFloat)
{
    auto& random = juce::Random::getSystemRandom();
    auto range = [&random](float low, float high)
    {
        return low + random.nextFloat() * (high - low);
    };

    // Choose a coherent sound family before varying individual controls.
    // Values are in parameter units, not normalized. The editor may then
    // apply a more specific recipe for the selected category.
    const int family = random.nextInt(6);
    const int shapesA[] = { 1, 2, 0, 3, 1, 0 };
    const int shapesB[] = { 2, 1, 3, 0, 4, 4 };
    setFloat("SHAPE_A", (float)shapesA[family]);
    setFloat("SHAPE_B", (float)shapesB[family]);
    setFloat("OSC_MIX", range(0.08f, 0.65f));
    setFloat("FM", range(0.0f, 0.12f));
    setFloat("SUB", range(0.04f, 0.35f));
    setFloat("DRIVE", range(0.0f, 0.18f));
    setFloat("CUTOFF", range(3500.0f, 15000.0f));
    setFloat("RESONANCE", range(0.02f, 0.22f));
    setFloat("MOVEMENT", range(0.0f, 0.3f));
    setFloat("ATTACK", range(0.003f, 0.08f));
    setFloat("DECAY", range(0.18f, 1.1f));
    setFloat("SUSTAIN", range(0.35f, 0.9f));
    setFloat("RELEASE", range(0.12f, 0.9f));
    setFloat("OSC_C", 0.0f);
    setFloat("DETUNE", 0.0f);
    setFloat("REVERB", range(0.05f, 0.22f));
    setFloat("UNISON", 0.0f);
    setFloat("FENV", 0.0f);
    setFloat("LFO", 0.0f);
    setFloat("LFO_RATE", range(0.3f, 7.0f));
    setFloat("LFO2_DEPTH", 0.0f);
    setFloat("FM_DEEP", 0.0f);
    setFloat("FM_RATIO", 1.0f);
    setFloat("NOISE", 0.0f);
    setFloat("PITCH_ENV", 0.0f);
    setFloat("PLUCK", 0.0f);
    setFloat("FILTER_TYPE", 0.0f);
    setFloat("CHORUS", 0.0f);
    setFloat("DELAY", 0.0f);
    setFloat("FOLD", 0.0f);

    switch (family)
    {
        case 0: // Wide analog
            setFloat("UNISON", range(0.45f, 0.95f));
            setFloat("CHORUS", range(0.2f, 0.65f));
            setFloat("OSC_C", range(0.1f, 0.35f));
            setFloat("DETUNE", 12.0f);
            break;
        case 1: // Hollow resonant
            setFloat("FILTER_TYPE", 1.0f);
            setFloat("CUTOFF", range(700.0f, 3200.0f));
            setFloat("RESONANCE", range(0.35f, 0.7f));
            setFloat("LFO", range(0.15f, 0.55f));
            break;
        case 2: // Metallic FM
            setFloat("FM_DEEP", range(0.25f, 0.75f));
            setFloat("FM_RATIO", random.nextBool() ? 3.5f : 7.0f);
            setFloat("SUSTAIN", range(0.0f, 0.25f));
            setFloat("DECAY", range(0.5f, 2.2f));
            setFloat("RELEASE", range(0.3f, 1.4f));
            setFloat("DELAY", range(0.1f, 0.4f));
            break;
        case 3: // Soft pluck
            setFloat("PLUCK", range(0.18f, 0.7f));
            setFloat("CUTOFF", range(400.0f, 2200.0f));
            setFloat("FENV", range(0.45f, 0.85f));
            setFloat("SUSTAIN", range(0.0f, 0.12f));
            setFloat("DECAY", range(0.15f, 0.55f));
            setFloat("PITCH_ENV", range(0.0f, 0.2f));
            break;
        case 4: // Driven movement
            setFloat("FOLD", range(0.2f, 0.6f));
            setFloat("DRIVE", range(0.15f, 0.4f));
            setFloat("LFO", range(0.3f, 0.8f));
            setFloat("RESONANCE", range(0.2f, 0.5f));
            break;
        case 5: // Airy sustained
            setFloat("NOISE", range(0.03f, 0.15f));
            setFloat("ATTACK", range(0.3f, 1.2f));
            setFloat("RELEASE", range(1.0f, 3.0f));
            setFloat("SUSTAIN", range(0.65f, 0.95f));
            setFloat("CHORUS", range(0.3f, 0.8f));
            setFloat("REVERB", range(0.25f, 0.55f));
            break;
    }
}

void LOLAudioProcessor::mutate(int strength)
{
    strength = juce::jlimit(0, 2, strength);
    auto& random = juce::Random::getSystemRandom();
    auto real = [this](const char* id) { return parameters.getRawParameterValue(id)->load(); };

    // Strong mutations reshape the filter; softer settings retain more of the sound.
    struct Target { const char* id; float step, low, high; };
    const Target targets[] = {
        { "CUTOFF",   1.4f,  80.0f, 18000.0f },   // step is in octaves
        { "OSC_MIX",  0.10f, 0.0f, 0.6f },
        { "MOVEMENT", 0.12f, 0.0f, 0.7f },
        { "DECAY",    0.20f, 0.05f, 4.0f },        // step is a fraction of the value
        { "RELEASE",  0.20f, 0.05f, 4.0f },        // same
        { "PLUCK",    0.22f, 0.0f, 1.0f },
        { "UNISON",   0.12f, 0.0f, 0.8f },
        { "SUB",      0.08f, 0.0f, 0.6f },
        { "FENV",     0.10f, 0.0f, 0.7f },
        { "CHORUS",   0.15f, 0.0f, 0.7f },
        { "DELAY",    0.08f, 0.0f, 0.4f },
        { "REVERB",   0.08f, 0.0f, 0.4f } };

    std::vector<Target> candidates;
    for (const auto& target : targets)
    {
        const juce::String id(target.id);
        // Anything that is switched off stays off.
        const bool off = real(target.id) <= 0.0f && id != "OSC_MIX" && id != "MOVEMENT";
        if (!off && !isLocked(id))
            candidates.push_back(target);
    }

    Snapshot before;
    const int howMany[] = { 2, 4, 9 };
    const float amount[] = { 0.5f, 1.2f, 2.8f };

    for (int n = 0; n < howMany[strength] && !candidates.empty(); ++n)
    {
        const int index = random.nextInt((int)candidates.size());
        const auto target = candidates[(size_t)index];
        candidates.erase(candidates.begin() + index);

        const juce::String id(target.id);
        auto* parameter = parameters.getParameter(id);
        const float old = real(target.id);
        const float shift = (random.nextFloat() * 2.0f - 1.0f) * target.step * amount[strength];

        float value = old + shift;
        if (id == "CUTOFF")
            value = old * std::pow(2.0f, shift);
        else if (id == "DECAY" || id == "RELEASE")
            value = old * (1.0f + shift);

        // A value already outside the safe range must not jump into it.
        value = juce::jlimit(juce::jmin(target.low, old), juce::jmax(target.high, old), value);
        if (id == "CUTOFF" && real("FILTER_TYPE") > 0.5f)
            value = juce::jmin(value, juce::jmax(old, 6000.0f));

        before.push_back({ parameter, parameter->getValue() });
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
        parameter->endChangeGesture();
    }

    if (!before.empty())
    {
        mutateHistory.push_back(std::move(before));
        if (mutateHistory.size() > 20)
            mutateHistory.erase(mutateHistory.begin());
    }
}

void LOLAudioProcessor::applyVariation(const Snapshot& changes)
{
    Snapshot before;
    for (const auto& [param,value] : changes)
    {
        if (isLocked(param->getParameterID()) || std::abs(param->getValue()-value)<.00001f) continue;
        before.emplace_back(param,param->getValue());
        param->beginChangeGesture();
        param->setValueNotifyingHost(value);
        param->endChangeGesture();
    }
    if (before.empty()) return;
    patchVersion.fetch_add(1,std::memory_order_release);
    mutateHistory.push_back(std::move(before));
    if (mutateHistory.size()>20) mutateHistory.erase(mutateHistory.begin());
}

void LOLAudioProcessor::undoMutate()
{
    if (mutateHistory.empty())
        return;

    for (const auto& [parameter, value] : mutateHistory.back())
        if (!isLocked(parameter->getParameterID()))
        {
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost(value);
            parameter->endChangeGesture();
        }

    mutateHistory.pop_back();
    patchVersion.fetch_add(1,std::memory_order_release);
}

std::shared_ptr<const LOLSample> LOLAudioProcessor::currentSample() const
{
    const juce::SpinLock::ScopedLockType lock(sampleLock);
    return sample;
}

bool LOLAudioProcessor::loadSample(const juce::File& file)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (reader == nullptr || reader->lengthInSamples < 4 || reader->sampleRate <= 0.0)
        return false;

    // Up to 30 seconds is enough for an instrument and keeps memory small.
    const int length = (int)juce::jmin(reader->lengthInSamples, (juce::int64)(reader->sampleRate * 30.0));
    auto loaded = std::make_shared<LOLSample>();
    loaded->sampleRate = reader->sampleRate;
    loaded->audio.setSize(juce::jmin(2, (int)reader->numChannels), length);
    if (!reader->read(&loaded->audio, 0, length, 0, true, true))
        return false;

    {
        const juce::SpinLock::ScopedLockType lock(sampleLock);
        if (sample != nullptr)
            retiredSamples.push_back(sample);
        sample = loaded;
    }
    for (size_t i = retiredSamples.size(); i-- > 0;)
        if (retiredSamples[i].use_count() == 1)
            retiredSamples.erase(retiredSamples.begin() + (std::ptrdiff_t)i);

    parameters.state.setProperty("samplePath", file.getFullPathName(), nullptr);
    return true;
}

void LOLAudioProcessor::restoreSample()
{
    const auto path = parameters.state.getProperty("samplePath", "").toString();
    if (path.isNotEmpty() && loadSample(juce::File(path)))
        return;

    const juce::SpinLock::ScopedLockType lock(sampleLock);
    if (sample != nullptr)
        retiredSamples.push_back(sample);
    sample.reset();
}

juce::AudioProcessorEditor* LOLAudioProcessor::createEditor()
{
    return new LOLAudioProcessorEditor(*this);
}

void LOLAudioProcessor::getStateInformation(juce::MemoryBlock& destination)
{
    auto state = parameters.copyState();
    for (int osc = 0; osc < 3; ++osc)
    {
        auto wave = getCustomWave(osc);
        juce::StringArray values;
        for (float v : wave) values.add(juce::String(v, 7));
        state.setProperty("customWave" + juce::String(osc), values.joinIntoString(","), nullptr);
    }
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destination);
}

void LOLAudioProcessor::setStateInformation(const void* data, int size)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, size));
    if (xml && xml->hasTagName(parameters.state.getType()))
    {
        parameters.replaceState(juce::ValueTree::fromXml(*xml));
        restoreCustomWaves();
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new LOLAudioProcessor();
}


void LOLAudioProcessor::randomizeFilter()
{
    auto& rng = juce::Random::getSystemRandom();
    Snapshot before;
    auto change = [&](const char* id, float value)
    {
        if (isLocked(id)) return;
        auto* p = parameters.getParameter(id);
        if (!p) return;
        before.push_back({p, p->getValue()});
        p->beginChangeGesture();
        p->setValueNotifyingHost(p->convertTo0to1(value));
        p->endChangeGesture();
    };
    change("CUTOFF", 100.0f * std::pow(180.0f, rng.nextFloat()));
    change("RESONANCE", 0.15f + 0.75f * rng.nextFloat());
    change("FILTER_TYPE", (float)rng.nextInt(5));
    change("DRIVE", 0.15f + 0.65f * rng.nextFloat());
    change("SLOPE", (float)rng.nextInt(2));
    if (!before.empty())
    {
        mutateHistory.push_back(std::move(before));
        if (mutateHistory.size() > 20) mutateHistory.erase(mutateHistory.begin());
    }
}

LOLAudioProcessor::CustomWave LOLAudioProcessor::getCustomWave(int osc) const
{
    CustomWave result {};
    if (osc < 0 || osc >= 3) return result;
    if (auto* bank = customBanks[(size_t)osc].load(std::memory_order_acquire))
        return bank->source;
    for (int i = 0; i < customSize; ++i)
        result[(size_t)i] = std::sin(twoPi * i / customSize);
    return result;
}

void LOLAudioProcessor::setCustomWave(int osc, const CustomWave& wave)
{
    if (osc < 0 || osc >= 3) return;
    auto bank = std::make_unique<CustomBank>();
    bank->source = wave;
    // Fourier reconstruction with a separate harmonic limit for each pitch range.
    std::array<double, 129> re {}, im {};
    for (int k = 1; k < 128; ++k)
        for (int n = 0; n < customSize; ++n)
        {
            double a = twoPi * k * n / customSize;
            re[(size_t)k] += wave[(size_t)n] * std::cos(a) * 2.0 / customSize;
            im[(size_t)k] += wave[(size_t)n] * std::sin(a) * 2.0 / customSize;
        }
    for (size_t level = 0; level < harmonicLimits.size(); ++level)
    {
        auto& table = bank->levels[level];
        for (int n = 0; n < customSize; ++n)
        {
            double value = 0;
            for (int k = 1; k <= juce::jmin(127, harmonicLimits[level]); ++k)
            {
                double a = twoPi * k * n / customSize;
                value += re[(size_t)k] * std::cos(a) + im[(size_t)k] * std::sin(a);
            }
            table[(size_t)n] = (float)value;
        }
        table[customSize] = table[0];
    }
    auto* ptr = bank.get();
    customStorage.push_back(std::move(bank));
    customBanks[(size_t)osc].store(ptr, std::memory_order_release);
}

float LOLAudioProcessor::readCustomWave(int osc, size_t level, double phase) const noexcept
{
    auto* bank = customBanks[(size_t)osc].load(std::memory_order_acquire);
    if (!bank) return (float)std::sin(twoPi * phase);
    const auto& t = bank->levels[level];
    double x = (phase - std::floor(phase)) * customSize;
    int i = juce::jmin((int)x, customSize - 1);
    return t[(size_t)i] + (t[(size_t)i + 1] - t[(size_t)i]) * (float)(x - i);
}

void LOLAudioProcessor::restoreCustomWaves()
{
    for (int osc = 0; osc < 3; ++osc)
    {
        auto str = parameters.state.getProperty("customWave" + juce::String(osc)).toString();
        auto values = juce::StringArray::fromTokens(str, ",", "");
        if (values.size() != customSize) continue;
        CustomWave wave {};
        for (int i = 0; i < customSize; ++i)
            wave[(size_t)i] = juce::jlimit(-1.0f, 1.0f, values[i].getFloatValue());
        setCustomWave(osc, wave);
    }
}

float LOLAudioProcessor::previewWave(int osc, int shape, double phase) const noexcept
{
    const auto level=WaveBank::levelFor(220.0/44100.0);
    return shape==5 ? readCustomWave(osc,level,phase) : waveBank.read(shape,level,phase);
}
