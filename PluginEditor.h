#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <array>
#include <deque>
#include <functional>
#include <memory>
#include <vector>

class LOLLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    LOLLookAndFeel();
    void drawRotarySlider(juce::Graphics&, int x, int y, int width, int height,
                          float position, float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
};

// A graph with draggable points that edit plugin parameters.
class LOLGraph final : public juce::Component
{
public:
    enum class Type { timbre, filter, envelope };
    LOLGraph(LOLAudioProcessor&, Type);

    std::function<void()> onEdit;
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;

private:
    float get(const char* id) const;            // normalised 0..1
    void set(const char* id, float value);
    std::array<juce::Point<float>, 4> envelopePoints() const;

    LOLAudioProcessor& processor;
    const Type type;
    int dragged = -1;
    std::vector<juce::RangedAudioParameter*> gestures;
};

class LOLAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                      private juce::Timer
{
public:
    explicit LOLAudioProcessorEditor(LOLAudioProcessor&);
    ~LOLAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    void generate(int type);   // 0 = fully random
    void mouseUp(const juce::MouseEvent&) override;

private:
    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
        int page = 0;
    };

    LOLAudioProcessor& audioProcessor;
    LOLLookAndFeel lookAndFeel;   // declared before the components that use it

    std::vector<std::unique_ptr<Knob>> knobs;
    std::array<juce::Slider, 4> macros;
    std::array<juce::Label, 4> macroLabels;
    LOLGraph timbreGraph, filterGraph, envelopeGraph;

    juce::ComboBox shapeA, shapeB, presetBox;
    juce::TextButton syncButton;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> syncAttachment;
    std::vector<juce::RangedAudioParameter*> heldGestures;   // open while a macro is dragged
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> shapeAAttachment, shapeBAttachment;
    juce::TextButton generateButton, typeButton, saveButton, previousButton, nextButton;
    std::array<juce::TextButton, 4> tabs;
    std::array<juce::TextButton, 3> filterButtons;
    juce::TextButton mutateButton, loadButton, reverseButton, loopButton;
    juce::Label sampleName;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> reverseAttachment, loopAttachment;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<juce::AlertWindow> saveWindow;

    juce::Array<juce::File> userPresets;
    std::deque<std::array<float, 160>> history;
    int page = 0, shownPresetId = -1;
    int generateType = 0;   // last choice in the type menu
    float uiScale = 0.8f;   // window size relative to the 1100 x 700 layout
    float lfoPhase = 0.0f;

    void timerCallback() override;
    void drawWaveform(juce::Graphics&);
    void addKnob(const char* id, const char* name, int unit, int page, juce::Rectangle<int>);
    void showPage(int newPage);
    void markCustom();
    void refreshPresets();
    void selectPreset();
    void savePreset();
    void chooseSample();
    void loadPreset(int presetIndex);
    void setParameter(const char* parameterID, float value);
    void endGestures();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LOLAudioProcessorEditor)
};
