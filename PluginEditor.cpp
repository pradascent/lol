#include "PluginEditor.h"

namespace
{
constexpr std::array<const char*, 14> ids { "OSC_MIX", "FM", "SUB", "DRIVE", "CUTOFF", "RESONANCE", "MOVEMENT", "ATTACK", "DECAY", "SUSTAIN", "RELEASE", "OSC_C", "DETUNE", "REVERB" };
constexpr std::array<const char*, 14> names { "OSC MIX", "FM AMOUNT", "SUB LEVEL", "DRIVE", "FILTER", "RESONANCE", "MOVEMENT", "ATTACK", "DECAY", "SUSTAIN", "RELEASE", "OSC C LEVEL", "C DETUNE", "REVERB" };
const juce::Colour bg(0xff101113), panel(0xff1b1d20), silver(0xffc7cbd0), muted(0xff858b92);
}

LOLAudioProcessorEditor::LOLAudioProcessorEditor(LOLAudioProcessor& p) : juce::AudioProcessorEditor(&p), audioProcessor(p)
{
    setSize(980, 690);
    for (int i = 0; i < sliderCount; ++i)
    {
        auto& s = sliders[(size_t)i]; auto& l = labels[(size_t)i];
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 82, 20);
        s.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        s.setColour(juce::Slider::rotarySliderFillColourId, silver);
        s.setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colour(0xff42464b));
        s.setColour(juce::Slider::thumbColourId, juce::Colours::white);
        s.setColour(juce::Slider::textBoxTextColourId, silver);
        s.setColour(juce::Slider::textBoxBackgroundColourId, panel);
        s.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        if (i == 10) s.setMouseDragSensitivity(360);
        addAndMakeVisible(s);
        l.setText(names[(size_t)i], juce::dontSendNotification);
        l.setJustificationType(juce::Justification::centred);
        l.setColour(juce::Label::textColourId, silver);
        l.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        addAndMakeVisible(l);
        attachments[(size_t)i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(audioProcessor.parameters, ids[(size_t)i], s);
    }
    shapeA.addItemList({ "Sine", "Saw", "Square", "Triangle", "Bright" }, 1);
    shapeB.addItemList({ "Sine", "Saw", "Square", "Triangle", "Bright" }, 1);
    for (auto* c : { &shapeA, &shapeB })
    {
        c->setColour(juce::ComboBox::backgroundColourId, panel);
        c->setColour(juce::ComboBox::textColourId, silver);
        c->setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff45494e));
        addAndMakeVisible(*c);
    }
    for (auto pair : { std::pair<juce::Label*, const char*>{ &shapeALabel, "OSCILLATOR A" }, { &shapeBLabel, "OSCILLATOR B" } })
    {
        pair.first->setText(pair.second, juce::dontSendNotification);
        pair.first->setJustificationType(juce::Justification::centredLeft);
        pair.first->setColour(juce::Label::textColourId, silver);
        pair.first->setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        addAndMakeVisible(*pair.first);
    }
    shapeAAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(audioProcessor.parameters, "SHAPE_A", shapeA);
    shapeBAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(audioProcessor.parameters, "SHAPE_B", shapeB);
    generateButton.setColour(juce::TextButton::buttonColourId, silver);
    generateButton.setColour(juce::TextButton::textColourOffId, bg);
    generateButton.setColour(juce::TextButton::buttonOnColourId, juce::Colours::white);
    generateButton.onClick = [this] { audioProcessor.randomize(); };
    addAndMakeVisible(generateButton);
}
LOLAudioProcessorEditor::~LOLAudioProcessorEditor() = default;

void LOLAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(bg);
    g.setColour(juce::Colour(0xff292d32)); g.drawHorizontalLine(76, 24.0f, 956.0f);
    g.setColour(silver); g.setFont(juce::Font(juce::FontOptions(30.0f, juce::Font::bold)));
    g.drawText("LOL", 28, 17, 100, 42, juce::Justification::centredLeft);
    g.setColour(muted); g.setFont(juce::Font(juce::FontOptions(10.0f)));
    g.drawText("SYNTH ENGINE  /  DUBSTEP + SOUND DESIGN", 125, 29, 360, 20, juce::Justification::centredLeft);
    g.setColour(panel);
    g.fillRoundedRectangle(20.0f, 94.0f, 940.0f, 116.0f, 9.0f);
    g.fillRoundedRectangle(20.0f, 222.0f, 940.0f, 225.0f, 9.0f);
    g.fillRoundedRectangle(20.0f, 459.0f, 940.0f, 211.0f, 9.0f);
    g.setColour(silver); g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
    g.drawText("OSCILLATOR BANK", 38, 101, 180, 18, juce::Justification::centredLeft);
    g.drawText("TONE / FILTER", 38, 229, 180, 18, juce::Justification::centredLeft);
    g.drawText("AMPLITUDE + SPACE", 38, 466, 220, 18, juce::Justification::centredLeft);
}

void LOLAudioProcessorEditor::resized()
{
    shapeALabel.setBounds(42, 127, 125, 18); shapeA.setBounds(42, 150, 145, 34);
    shapeBLabel.setBounds(220, 127, 125, 18); shapeB.setBounds(220, 150, 145, 34);
    generateButton.setBounds(765, 145, 155, 38);
    const int x0 = 38, step = 130, w = 112;
    for (int i = 0; i < sliderCount; ++i)
    {
        int row = 0, col = i;
        if (i < 7) { row = 0; col = i; }
        else { row = 1; col = i - 7; }
        const int x = x0 + col * step;
        const int y = row == 0 ? 255 : 492;
        labels[(size_t)i].setBounds(x, y, w, 18);
        sliders[(size_t)i].setBounds(x, y + 18, w, 145);
    }
}
