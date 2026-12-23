#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

class LOLAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit LOLAudioProcessorEditor(LOLAudioProcessor&);
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    LOLAudioProcessor& processor;
    juce::Label logo, tagline;
    juce::Slider oscMix, fm, sub, drive, cutoff, resonance, movement;
    juce::Slider attack, decay, sustain, release;
    juce::ComboBox shapeA, shapeB;
    juce::TextButton randomButton { "GENERATE" };
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sliderAttachments;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> comboAttachments;
    void setupSlider(juce::Slider&, const juce::String&);
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LOLAudioProcessorEditor)
};
