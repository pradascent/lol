#pragma once
#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <vector>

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
    double getTailLengthSeconds() const override { return 11.0; } // up to 8 s release plus reverb

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    juce::AudioProcessorValueTreeState parameters;
    void randomize();

    // Recent output samples for the waveform display (written by the audio thread).
    static constexpr int scopeSize = 2048;
    std::array<std::atomic<float>, scopeSize> scope {};
    std::atomic<int> scopePosition { 0 };

private:
    juce::Synthesiser synth;
    juce::dsp::Reverb reverb;
    juce::dsp::Reverb::Parameters reverbParams;
    juce::dsp::Chorus<float> chorus;
    std::array<std::vector<float>, 2> delayLines;
    size_t delayPosition = 0;

    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LOLAudioProcessor)
};
