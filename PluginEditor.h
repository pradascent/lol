#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <array>
#include <memory>

class LOLAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit LOLAudioProcessorEditor(LOLAudioProcessor&);
    ~LOLAudioProcessorEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    static constexpr int sliderCount = 14;
    LOLAudioProcessor& audioProcessor;
    std::array<juce::Slider, sliderCount> sliders;
    std::array<juce::Label, sliderCount> labels;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, sliderCount> attachments;
    juce::ComboBox shapeA, shapeB;
    juce::Label shapeALabel, shapeBLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> shapeAAttachment, shapeBAttachment;
    juce::TextButton generateButton { "RANDOMIZE" };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LOLAudioProcessorEditor)
};
