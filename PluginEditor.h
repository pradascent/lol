#pragma once
#include "PluginProcessor.h"
#include "Variation.h"
#include "WaveEditor.h"
#include "Carousel.h"

class PearlLook final : public juce::LookAndFeel_V4
{
public:
    PearlLook();
    void drawLinearSlider(juce::Graphics&,int,int,int,int,float,float,float,juce::Slider::SliderStyle,juce::Slider&) override;
    void drawRotarySlider(juce::Graphics&,int,int,int,int,float,float,float,juce::Slider&) override;
    void drawButtonBackground(juce::Graphics&,juce::Button&,const juce::Colour&,bool,bool) override;
    void drawButtonText(juce::Graphics&,juce::TextButton&,bool,bool) override;
    void drawComboBox(juce::Graphics&,int,int,bool,int,int,int,int,juce::ComboBox&) override;
    void positionComboBoxText(juce::ComboBox&,juce::Label&) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override;
};

class PearlKnob final : public juce::Slider
{
public:
    std::function<void()> lock, menu;
    void mouseDown(const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { if (lock) lock(); return; }
        juce::Slider::mouseDown(e);
    }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (!e.mods.isPopupMenu()) juce::Slider::mouseDrag(e);
    }
    void mouseUp(const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) return;
        juce::Slider::mouseUp(e);
        if (!e.mouseWasDraggedSinceMouseDown() && e.mods.isShiftDown() && menu) menu();
    }
};

class LOLGraph final : public juce::Component
{
public:
    enum class Type {timbre,filter,envelope};
    LOLGraph(LOLAudioProcessor&, Type);
    std::function<void()> onEdit;
    void animate(float rms,float dt);
    size_t envelopeBank=0;
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
private:
    float get(const char*) const;
    void set(const char*,float);
    std::array<juce::Point<float>,4> envelopePoints() const;
    std::vector<const char*> parameterIDs() const;
    LOLAudioProcessor& processor;
    const Type type;
    float energy=0, motion=0, frameCost=0, elapsed=0;
    juce::Image film;
    void drawRibbon(juce::Graphics&);
    int dragged=-1;
    std::vector<juce::RangedAudioParameter*> gestures;
};

class LOLAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                      private juce::Timer, private juce::ListBoxModel,
                                      private juce::ComboBox::Listener, private juce::Button::Listener
{
public:
    explicit LOLAudioProcessorEditor(LOLAudioProcessor&);
    ~LOLAudioProcessorEditor() override;
    void resized() override;
    void paint(juce::Graphics&) override;
    void showPage(int);
    void mouseDown(const juce::MouseEvent&) override;
private:
    friend int runPearlChecks();
    using APVTS = juce::AudioProcessorValueTreeState;
    using Button = juce::TextButton;
    using Box = juce::ComboBox;
    using Rect = juce::Rectangle<int>;
    // Both header items use the same inset and optical centre in canvas units.
    static Rect timbrePanel() { return {388,94,711,530}; }
    static Rect timbreHeader() { return timbrePanel().reduced(66,29).withHeight(46); }
    static Rect timbreEditBounds() { return timbreHeader().withWidth(146).withRightX(timbreHeader().getRight()); }
    struct Knob
    {
        PearlKnob dial;
        juce::String id;
        std::unique_ptr<APVTS::SliderAttachment> attachment;
    };
    struct Panel : juce::Component
    {
        std::function<void(juce::Graphics&)> draw;
        void paint(juce::Graphics& g) override { draw(g); }
    };
    LOLAudioProcessor& audioProcessor;
    PearlLook look;
    Panel canvas, scope, motionView, meter, preview, filterReadout;
    Panel slide;
    canvasPaint::Carousel carousel;
    juce::Image slideFrom,slideTo,slideFrame;
    bool capturingPage=false;
    float viewportScale=1152.f/1672.f;
    juce::Image capturePage(float scale);
    void switchPage(int,bool);
    void stepCarousel(double now);
    void finishCarousel();
    // Five independent centre panels and a shared header and footer.
    // These layers contain only surface relief, never text or live controls.
    std::array<juce::Image,7> paper;
    int layerBuilds=0;
    float surfaceScale=0;
    bool activeScope=false;
    int lastScopePosition=-1;
    float staleTime=0;
    std::array<std::vector<juce::Component*>,5> pages;
    std::vector<std::unique_ptr<Knob>> knobs;
    std::array<Box,3> shapes;
    std::array<Button,3> enables;
    std::array<float,3> previousLevels {1.f,1.f,.26f};
    std::array<Button,5> tabs,filters;
    std::array<Knob*,4> envelopeDials {};
    std::array<Button,4> envelopeTabs;
    Button envelopeLink;
    size_t selectedEnvelope=0;
    void bindDial(Knob&,const char*);
    void updateEnvelopeBank();
    void toggleLocalEnvelope();
    struct PresetItem { int id; juce::String name; };
    std::vector<PresetItem> presetItems;
    Button presetTitle;
    Box family, target, arp, speed, octaves, distortion, slope;
    Button previous,next,save,undo,bright,edit,randomFilter,sync,generate,mutate;
    Button favourite,onlyFavourites,remove,surprise,init,rescan;
    std::vector<std::unique_ptr<APVTS::ComboBoxAttachment>> boxes;
    std::unique_ptr<APVTS::ButtonAttachment> syncLink;
    LOLGraph timbreGraph,filterGraph,envelopeGraph;
    int previousShape=1;
    juce::Slider chaos;
    juce::Label amount,feedback;
    juce::TextEditor search;
    juce::ListBox list;
    std::vector<int> rows;
    juce::StringArray rowNames;
    bool rebuilding=false;
    juce::File library;
    juce::Array<juce::File> userPresets;
    int page=-1,shownPresetId=-1;
    juce::TooltipWindow tips;
    std::unique_ptr<juce::AlertWindow> saveWindow;
    std::unique_ptr<LOLWaveEditor> waveEditor;
    void toggleWaveEditor();
    std::vector<std::pair<juce::RangedAudioParameter*,float>> pending;
    bool batching=false;
    juce::dsp::FFT fft {9};
    std::array<float,1024> spectrum {};
    std::array<float,512> trace {};
    std::array<float,30> bars {};
    double graphKey=-1;
    unsigned tick=0;
    double lastFrame=0;
    std::array<float,2> lfoPhase {};
    std::array<float,512> hann {};
    std::array<int,3> meterState {-1,-1,-1};
    std::array<float,4> oldFilter {},oldEnvelope {},lastRoutes {};
    juce::String lockState;
    struct Task
    {
        variation::Request request;
        variation::Result result;
        std::atomic<bool> stop {false},ready {false};
    };
    std::shared_ptr<Task> active;
    variation::History history;
    juce::ThreadPool worker {1};
    void place(juce::Component&,int,Rect);
    void button(Button&,juce::String,int,Rect,std::function<void()>);
    void choice(Box&,const char*,int,Rect);
    void comboBoxChanged(Box*) override;
    void buttonClicked(juce::Button*) override;
    void knob(const char*,const char*,int,int,int,int,int);
    void timerCallback() override;
    void drawBase(juce::Graphics&,int);
    void updateControls();
    void drawLabels(juce::Graphics&);
    void drawScope(juce::Graphics&);
    void startVariation(bool);
    void finishVariation();
    void rebuild();
    void deleteSelected();
    juce::StringArray favourites() const;
    int getNumRows() override {return (int)rows.size();}
    void selectedRowsChanged(int) override;
    void paintListBoxItem(int,juce::Graphics&,int,int,bool) override;
    void markCustom();
    void initSound();
    void refreshPresets();
    void updateNavigation();
    void selectPreset(int);
    void showPresetName(int);
    void savePreset();
    void resetOscillators();
    void loadPreset(int);
    void shapePreset(int);
    void setParameter(const char*,float);
    void commitBatch();
    float raw(const char* id) const { return audioProcessor.parameters.getRawParameterValue(id)->load(); }
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LOLAudioProcessorEditor)
};
