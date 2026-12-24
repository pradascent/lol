#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <array>
#include <memory>

class LOLLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    LOLLookAndFeel();
    void drawRotarySlider(juce::Graphics&, int x, int y, int width, int height,
                          float position, float startAngle, float endAngle, juce::Slider&) override;
};

class LOLAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                      private juce::Timer
{
public:
    explicit LOLAudioProcessorEditor(LOLAudioProcessor&);
    ~LOLAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    static constexpr int sliderCount = 25;

    LOLAudioProcessor& audioProcessor;
    LOLLookAndFeel lookAndFeel;   // declared before the components that use it

    std::array<juce::Slider, sliderCount> sliders;
    std::array<juce::Label, sliderCount> labels;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, sliderCount> sliderAttachments;

    juce::ComboBox shapeA, shapeB, presetBox, filterType;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> shapeAAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> shapeBAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> filterTypeAttachment;

    juce::TextButton generateButton { "GENERATE" };
    int shownPresetId = -1;

    void timerCallback() override;
    void drawWaveform(juce::Graphics&);
    void loadPreset(int presetIndex);
    void setParameter(const char* parameterID, float value);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LOLAudioProcessorEditor)
};
