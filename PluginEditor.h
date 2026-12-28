#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <array>
#include <deque>
#include <functional>
#include <memory>
#include <vector>

// Right click (or ctrl-click) locks a control, so it must not move the value.
class LOLSlider final : public juce::Slider
{
public:
    void mouseDown(const juce::MouseEvent& e) override { if (!e.mods.isPopupMenu()) juce::Slider::mouseDown(e); }
    void mouseDrag(const juce::MouseEvent& e) override { if (!e.mods.isPopupMenu()) juce::Slider::mouseDrag(e); }
    void mouseUp(const juce::MouseEvent& e) override   { if (!e.mods.isPopupMenu()) juce::Slider::mouseUp(e); }
};

// Left click and right click (or ctrl-click) do different things.
class LOLMenuButton final : public juce::TextButton
{
public:
    std::function<void()> onLeft, onRight;

private:
    void clicked(const juce::ModifierKeys& mods) override
    {
        if (auto& action = mods.isPopupMenu() ? onRight : onLeft)
            action();
    }
};

class LOLLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    LOLLookAndFeel();
    void drawRotarySlider(juce::Graphics&, int x, int y, int width, int height,
                          float position, float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool, bool) override;
    juce::Typeface::Ptr getTypefaceForFont(const juce::Font&) override;
    juce::Typeface::Ptr medium, semibold;
    // Bold text everywhere.
    juce::Font getLabelFont(juce::Label&) override;
    juce::Font getTextButtonFont(juce::TextButton&, int buttonHeight) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;
};

// A graph with draggable points that edit plugin parameters.
class LOLGraph final : public juce::Component
{
public:
    enum class Type { timbre, filter, envelope };
    LOLGraph(LOLAudioProcessor&, Type);
    const std::vector<juce::Range<float>>* peaks = nullptr;   // the preset's real sound
    float phase = 0.0f;                                        // playhead, 0..1

    std::function<void()> onEdit;
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
        bool hitTest(int, int y) override { return y > 196; }   // header clicks pass through

private:
    float get(const char* id) const;            // normalised 0..1
    void set(const char* id, float value);
    std::array<juce::Point<float>, 4> envelopePoints() const;
    std::vector<const char*> parameterIDs() const;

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

    void paintSound(juce::Graphics&);
    std::vector<juce::Range<float>> wavePeaks;
    float waveKey = -1.0f;
    float paintKey = -1.0f;
    juce::TextButton newRandomButton;
    void paint(juce::Graphics&) override;
    void resized() override;
    void generate(int type);   // 0 = fully random
    void mouseUp(const juce::MouseEvent&) override;
        bool hitTest(int, int y) override { return y > 196; }   // header clicks pass through

private:
    struct Knob
    {
        LOLSlider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
        int page = 0;
    };

    LOLAudioProcessor& audioProcessor;
    LOLLookAndFeel lookAndFeel;   // declared before the components that use it

    // Preset library overlay, shown only on the Presets page.
    class Browser final : public juce::Component, private juce::ListBoxModel
    {
    public:
        explicit Browser(LOLAudioProcessorEditor& owner);
        void rebuild();
        void resized() override;
        void paint(juce::Graphics&) override;
        void mouseUp(const juce::MouseEvent&) override;
        bool hitTest(int, int y) override { return y > 196; }   // header clicks pass through
    private:
        void listBoxItemClicked(int, const juce::MouseEvent&) override;
        bool isInCategory(int id, int cat) const;
        juce::StringArray favourites() const;
        int currentCategory = 0;
        juce::Image background;
        void renderWave();   // plays one note off screen and keeps its peaks
        std::vector<juce::Range<float>> peaks;
        int getNumRows() override { return (int) ids.size(); }
        void paintListBoxItem(int, juce::Graphics&, int, int, bool) override;
        void selectedRowsChanged(int) override;
        void updateDetails();
        void toggleFavorite();
        void deleteSelected();
        LOLAudioProcessorEditor& editor;
        juce::TextEditor search;
        juce::ListBox list;
        juce::TextButton favorite, favoritesOnly, random, save, remove;
        std::vector<int> ids;
        juce::StringArray names;
        bool rebuilding = false, onlyFavorites = false;
        int selected = -1;
        juce::String detail;
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Browser)
    };
    std::unique_ptr<Browser> browser;

    std::vector<std::unique_ptr<Knob>> knobs;
    std::array<LOLSlider, 4> macros;
    std::array<juce::Label, 4> macroLabels;
    LOLGraph timbreGraph, filterGraph, envelopeGraph;

    juce::ComboBox shapeA, shapeB, shapeC, presetBox, lfo2Target, arpMode, arpRate, arpOctaves, distType, slope;
    juce::TextButton syncButton;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> syncAttachment;
    std::vector<juce::RangedAudioParameter*> heldGestures;   // open while a macro is dragged
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> shapeAAttachment, shapeBAttachment, shapeCAttachment, lfo2Attachment,
        arpModeAttachment, arpRateAttachment, arpOctavesAttachment,
        distTypeAttachment, slopeAttachment;
    juce::TextButton generateButton, typeButton, saveButton, previousButton, nextButton;
    std::array<juce::TextButton, 5> tabs;
    std::array<juce::TextButton, 5> filterButtons;
    juce::TextButton randomFilterButton;
    LOLMenuButton mutateButton;
    juce::TextButton undoButton, loadButton, reverseButton, loopButton;
    juce::Label sampleName;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> reverseAttachment, loopAttachment;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<juce::AlertWindow> saveWindow;

    juce::Array<juce::File> userPresets;
    int page = 0, shownPresetId = -1;
    int generateType = 0;   // last choice in the type menu
    // Everything that does not move, drawn once and reused on every frame.
    juce::Image backdrop;
    int backdropPage = -1;
    void drawBackdrop(juce::Graphics&);
    void drawPowerPictures(juce::Graphics&);
    float uiScale = 0.8f;   // window size relative to the 1100 x 700 layout
    float lfoPhase = 0.0f;
    // Waveform animation
    std::array<float, 160> shownLine {};
    float idlePhase = 0.0f, glow = 0.0f;
    int tick = 0;

    void timerCallback() override;
    void drawWaveform(juce::Graphics&);
    void addKnob(const char* id, const char* name, int unit, int page, juce::Rectangle<int>);
    void showPage(int newPage);
    void markCustom();
    void refreshPresets();
    void selectPreset();
    void savePreset();
    void chooseSample();
    void useSample(const juce::File&);
    void loadPreset(int presetIndex);
    void shapePreset(int presetIndex);   // what sets each factory sound apart
    void setParameter(const char* parameterID, float value);
    // While batching, setParameter only collects values. commitBatch() then
    // writes each changed, unlocked parameter once.
    void commitBatch();
    float valueAfterBatch(const char* parameterID) const;
    void updateLockMarks();
    bool batching = false;
    std::vector<std::pair<juce::RangedAudioParameter*, float>> pending;   // normalised values
    void endGestures();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LOLAudioProcessorEditor)
};
