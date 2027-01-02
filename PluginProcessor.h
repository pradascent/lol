#pragma once
#include <JuceHeader.h>
#include <array>
#include "WaveTools.h"
#include "VoiceDetail.h"
#include "SpaceTail.h"
#include <atomic>
#include <vector>
#include <functional>
#include <memory>

struct LOLSample
{
    juce::AudioBuffer<float> audio;
    double sampleRate = 44100.0;
};

class LOLAudioProcessor final : public juce::AudioProcessor
{
public:
    LOLAudioProcessor();
    ~LOLAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "LOL"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 17.0; } // release, pre-delay and longest room tail

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    juce::AudioProcessorValueTreeState parameters;
    // Message thread only. Values are normalised for the host.
    void applyVariation(const std::vector<std::pair<juce::RangedAudioParameter*,float>>&);
    void undoMutate();
    void randomizeFilter();
    bool canUndo() const { return !mutateHistory.empty(); }
    void clearMutateHistory() { mutateHistory.clear(); }

    // Locked parameters are left alone by presets, Generate and Mutate.
    // Message thread only. Saved with the project.
    bool isLocked(const juce::String& id) const;
    void setLocked(const juce::String& id, bool shouldBeLocked);

    // Message thread only. An empty path or unreadable file returns false.
    bool loadSample(const juce::File&);
    void restoreSample();   // reloads the file named in the state
    bool hasSample() const { return currentSample() != nullptr; }
    std::shared_ptr<const LOLSample> currentSample() const;

    static constexpr int customSize = 256;
    using CustomWave = std::array<float, customSize>;
    struct CustomBank { std::array<std::array<float, customSize + 1>, 17> levels {}; CustomWave source {}; };
    CustomWave getCustomWave(int osc) const;
    juce::ValueTree stateWithWaves();
    void restoreCustomWaves(const juce::ValueTree&,bool respectLocks);
    const CustomBank* customBank(int osc) const noexcept
    {
        return customBanks[(size_t)osc].load(std::memory_order_acquire);
    }
    static float readBank(const CustomBank*,size_t level,double phase) noexcept;
    void setCustomWave(int osc, const CustomWave& wave); // message thread
    float readCustomWave(int osc, size_t level, double phase) const noexcept;
    float previewWave(int osc, int shape, double phase) const noexcept;

    // Recent output samples for the waveform display (written by the audio thread).
    static constexpr int scopeSize = 2048;
    std::array<std::atomic<float>, scopeSize> scope {};
    std::atomic<int> scopePosition { 0 };
    // LFO speed in use (follows the host tempo when SYNC is on).
    std::atomic<float> effectiveLfoRate { 3.0f };
    std::atomic<float> effectiveLfo2Rate { 5.0f };
    std::atomic<float> wobbleRate { 4.0f };   // WOBBLE macro: eighth notes of the host tempo
    std::array<std::atomic<float>, 3> ottMeter {};   // low, mid, high level, 0..1, for the editor

private:
    friend int runPearlChecks();
    std::array<std::atomic<const CustomBank*>, 3> customBanks {};
    // Published banks remain alive until processor destruction; audio thread never locks or frees.
    std::vector<std::unique_ptr<CustomBank>> customStorage;

    using Snapshot = std::vector<std::pair<juce::RangedAudioParameter*, float>>;
    std::vector<Snapshot> mutateHistory;   // values from before each mutation
    mutable juce::SpinLock sampleLock;
    std::shared_ptr<const LOLSample> sample;
    // Keeps replaced samples alive, so the audio thread never frees memory.
    std::vector<std::shared_ptr<const LOLSample>> retiredSamples;

    juce::Synthesiser synth;
    lol::SpaceTail reverb;
    lol::SpaceTail::Settings roomSettings(float wet) const;
    juce::dsp::Chorus<float> chorus;
    std::array<std::vector<float>, 2> delayLines;
    size_t delayPosition = 0;
    juce::SmoothedValue<float> delaySend, delayTime;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    juce::MidiBuffer oversampledMidi;
    int maxBlockSize = 0;

    void renderSynth(juce::AudioBuffer<float>&, juce::MidiBuffer&);

    // Arpeggiator (audio thread only): turns held keys into a note pattern.
    void runArpeggiator(const juce::MidiBuffer& input, int numSamples, double bpm, int mode);
    void resetArpeggiator();
    std::array<float, 128> arpHeld {};     // velocity of each held key, 0 = up
    juce::MidiBuffer arpMidi;
    int arpNote = -1, arpStep = 0, arpChannel = 1;
    double arpToNext = 0.0, arpToOff = 0.0;
    bool arpWasOn = false;

    // OTT: three-band up and down compression, after the effects.
    void processOtt(juce::AudioBuffer<float>&, float amount);
    juce::dsp::LinkwitzRileyFilter<float> ottLow, ottRest, ottMid, ottHigh, ottAllpass;
    std::array<float, 3> ottLevel {}, ottGain { 1.0f, 1.0f, 1.0f };
    int ottCounter = 0;
    bool ottWasOn = false;
    juce::SmoothedValue<float> matchGain;
    std::atomic<unsigned> patchVersion {0};
    unsigned renderedVersion = 0;
    std::array<float,2> heldOutput {};
    int fadeLeft=0, fadeLength=1;
    float limiterGain = 1.0f;

    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LOLAudioProcessor)
};
