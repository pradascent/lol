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
    static constexpr int sliderCount = 11;

    LOLAudioProcessor& audioProcessor;
    std::array<juce::Slider, sliderCount> sliders;
    std::array<juce::Label, sliderCount> labels;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, sliderCount> sliderAttachments;

    juce::ComboBox shapeA, shapeB, presetBox;
    juce::Label shapeALabel, shapeBLabel, presetLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> shapeAAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> shapeBAttachment;

    juce::TextButton generateButton { "GENERATE" };

    void loadPreset(int presetIndex);
    void setParameter(const char* parameterID, float value);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LOLAudioProcessorEditor)
};
