#include "PluginEditor.h"

namespace
{
constexpr std::array<const char*, 11> parameterIDs
{
    "OSC_MIX", "FM", "SUB", "DRIVE", "CUTOFF", "RESONANCE",
    "MOVEMENT", "ATTACK", "DECAY", "SUSTAIN", "RELEASE"
};

constexpr std::array<const char*, 11> parameterNames
{
    "OSC MIX", "FM AMOUNT", "SUB LEVEL", "DRIVE", "CUTOFF",
    "RESONANCE", "MOVEMENT", "ATTACK", "DECAY", "SUSTAIN", "RELEASE"
};
}

LOLAudioProcessorEditor::LOLAudioProcessorEditor(LOLAudioProcessor& p)
    : juce::AudioProcessorEditor(&p), audioProcessor(p)
{
    setSize(900, 600);

    for (int i = 0; i < sliderCount; ++i)
    {
        auto& slider = sliders[(size_t)i];
        auto& label = labels[(size_t)i];

        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 76, 20);
        slider.setColour(juce::Slider::rotarySliderFillColourId, juce::Colour(0xffc0c0c0));
        slider.setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colour(0xff454545));
        slider.setColour(juce::Slider::thumbColourId, juce::Colour(0xffeeeeee));
        slider.setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xffeeeeee));
        slider.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(0xff202020));
        slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        addAndMakeVisible(slider);

        label.setText(parameterNames[(size_t)i], juce::dontSendNotification);
        label.setJustificationType(juce::Justification::centred);
        label.setColour(juce::Label::textColourId, juce::Colour(0xffc7c7c7));
        label.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
        addAndMakeVisible(label);

        sliderAttachments[(size_t)i] =
            std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
                audioProcessor.parameters, parameterIDs[(size_t)i], slider);
    }

    shapeA.addItemList({ "Sine", "Saw", "Square", "Triangle", "Bright" }, 1);
    shapeB.addItemList({ "Sine", "Saw", "Square", "Triangle", "Bright" }, 1);

    for (auto* combo : { &shapeA, &shapeB, &presetBox })
    {
        combo->setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff202020));
        combo->setColour(juce::ComboBox::textColourId, juce::Colour(0xffeeeeee));
        combo->setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff555555));
        addAndMakeVisible(*combo);
    }

    presetBox.addItemList({
        "Init", "Soft Pluck", "Glass Keys", "Warm Lead",
        "Dream Pad", "Wide Supersaw", "Clean Sub"
    }, 1);
    presetBox.setSelectedId(2, juce::dontSendNotification);
    presetBox.onChange = [this]
    {
        if (presetBox.getSelectedId() > 0)
            loadPreset(presetBox.getSelectedId() - 1);
    };

    shapeALabel.setText("OSCILLATOR A", juce::dontSendNotification);
    shapeBLabel.setText("OSCILLATOR B", juce::dontSendNotification);
    presetLabel.setText("PRESET", juce::dontSendNotification);

    for (auto* label : { &shapeALabel, &shapeBLabel, &presetLabel })
    {
        label->setColour(juce::Label::textColourId, juce::Colour(0xffc7c7c7));
        label->setJustificationType(juce::Justification::centred);
        label->setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        addAndMakeVisible(*label);
    }

    shapeAAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "SHAPE_A", shapeA);
    shapeBAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "SHAPE_B", shapeB);

    generateButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xffb8b8b8));
    generateButton.setColour(juce::TextButton::textColourOffId, juce::Colour(0xff111111));
    generateButton.onClick = [this] { audioProcessor.randomize(); };
    addAndMakeVisible(generateButton);

    loadPreset(1);
}

LOLAudioProcessorEditor::~LOLAudioProcessorEditor() = default;

void LOLAudioProcessorEditor::setParameter(const char* parameterID, float value)
{
    if (auto* parameter = audioProcessor.parameters.getParameter(parameterID))
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}

void LOLAudioProcessorEditor::loadPreset(int presetIndex)
{
    // Values are intentionally restrained: melody-first defaults, minimal drive/FM.
    switch (presetIndex)
    {
        case 0: // Init
            setParameter("SHAPE_A", 0.0f); setParameter("SHAPE_B", 0.25f);
            setParameter("OSC_MIX", 0.12f); setParameter("FM", 0.0f);
            setParameter("SUB", 0.0f); setParameter("DRIVE", 0.0f);
            setParameter("CUTOFF", 17000.0f); setParameter("RESONANCE", 0.05f);
            setParameter("MOVEMENT", 0.0f); setParameter("ATTACK", 0.01f);
            setParameter("DECAY", 0.4f); setParameter("SUSTAIN", 0.75f);
            setParameter("RELEASE", 0.3f); setParameter("OSC_C", 0.0f);
            setParameter("DETUNE", 0.0f); setParameter("REVERB", 0.05f);
            break;

        case 1: // Soft Pluck
            setParameter("SHAPE_A", 0.0f); setParameter("SHAPE_B", 0.25f);
            setParameter("OSC_MIX", 0.18f); setParameter("FM", 0.02f);
            setParameter("SUB", 0.03f); setParameter("DRIVE", 0.0f);
            setParameter("CUTOFF", 14500.0f); setParameter("RESONANCE", 0.08f);
            setParameter("MOVEMENT", 0.08f); setParameter("ATTACK", 0.003f);
            setParameter("DECAY", 0.55f); setParameter("SUSTAIN", 0.08f);
            setParameter("RELEASE", 0.38f); setParameter("OSC_C", 0.0f);
            setParameter("DETUNE", 0.0f); setParameter("REVERB", 0.13f);
            break;

        case 2: // Glass Keys
            setParameter("SHAPE_A", 0.0f); setParameter("SHAPE_B", 4.0f);
            setParameter("OSC_MIX", 0.24f); setParameter("FM", 0.10f);
            setParameter("SUB", 0.0f); setParameter("DRIVE", 0.0f);
            setParameter("CUTOFF", 16000.0f); setParameter("RESONANCE", 0.04f);
            setParameter("MOVEMENT", 0.12f); setParameter("ATTACK", 0.002f);
            setParameter("DECAY", 0.9f); setParameter("SUSTAIN", 0.18f);
            setParameter("RELEASE", 0.75f); setParameter("OSC_C", 0.12f);
            setParameter("DETUNE", 5.0f); setParameter("REVERB", 0.22f);
            break;

        case 3: // Warm Lead
            setParameter("SHAPE_A", 1.0f); setParameter("SHAPE_B", 0.0f);
            setParameter("OSC_MIX", 0.22f); setParameter("FM", 0.0f);
            setParameter("SUB", 0.04f); setParameter("DRIVE", 0.025f);
            setParameter("CUTOFF", 10500.0f); setParameter("RESONANCE", 0.10f);
            setParameter("MOVEMENT", 0.18f); setParameter("ATTACK", 0.025f);
            setParameter("DECAY", 0.45f); setParameter("SUSTAIN", 0.72f);
            setParameter("RELEASE", 0.28f); setParameter("OSC_C", 0.18f);
            setParameter("DETUNE", 4.0f); setParameter("REVERB", 0.12f);
            break;

        case 4: // Dream Pad
            setParameter("SHAPE_A", 0.0f); setParameter("SHAPE_B", 3.0f);
            setParameter("OSC_MIX", 0.32f); setParameter("FM", 0.025f);
            setParameter("SUB", 0.02f); setParameter("DRIVE", 0.0f);
            setParameter("CUTOFF", 8500.0f); setParameter("RESONANCE", 0.06f);
            setParameter("MOVEMENT", 0.28f); setParameter("ATTACK", 0.65f);
            setParameter("DECAY", 1.8f); setParameter("SUSTAIN", 0.78f);
            setParameter("RELEASE", 2.2f); setParameter("OSC_C", 0.25f);
            setParameter("DETUNE", 7.0f); setParameter("REVERB", 0.34f);
            break;

        case 5: // Wide Supersaw
            setParameter("SHAPE_A", 1.0f); setParameter("SHAPE_B", 1.0f);
            setParameter("OSC_MIX", 0.48f); setParameter("FM", 0.0f);
            setParameter("SUB", 0.05f); setParameter("DRIVE", 0.015f);
            setParameter("CUTOFF", 12500.0f); setParameter("RESONANCE", 0.07f);
            setParameter("MOVEMENT", 0.45f); setParameter("ATTACK", 0.025f);
            setParameter("DECAY", 0.6f); setParameter("SUSTAIN", 0.8f);
            setParameter("RELEASE", 0.45f); setParameter("OSC_C", 0.32f);
            setParameter("DETUNE", -6.0f); setParameter("REVERB", 0.18f);
            break;

        case 6: // Clean Sub
            setParameter("SHAPE_A", 0.0f); setParameter("SHAPE_B", 0.0f);
            setParameter("OSC_MIX", 0.0f); setParameter("FM", 0.0f);
            setParameter("SUB", 0.72f); setParameter("DRIVE", 0.0f);
            setParameter("CUTOFF", 900.0f); setParameter("RESONANCE", 0.02f);
            setParameter("MOVEMENT", 0.0f); setParameter("ATTACK", 0.005f);
            setParameter("DECAY", 0.35f); setParameter("SUSTAIN", 0.85f);
            setParameter("RELEASE", 0.18f); setParameter("OSC_C", 0.0f);
            setParameter("DETUNE", 0.0f); setParameter("REVERB", 0.0f);
            break;

        default:
            break;
    }
}

void LOLAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff101010));
    g.setColour(juce::Colour(0xff292929));
    g.drawHorizontalLine(72, 25.0f, 875.0f);

    g.setColour(juce::Colour(0xffeeeeee));
    g.setFont(juce::Font(juce::FontOptions(29.0f, juce::Font::bold)));
    g.drawText("LOL", 28, 17, 100, 42, juce::Justification::centredLeft);

    g.setColour(juce::Colour(0xff888888));
    g.setFont(juce::Font(juce::FontOptions(10.0f)));
    g.drawText("SYNTHESIZER", 120, 29, 130, 20, juce::Justification::centredLeft);

    g.setColour(juce::Colour(0xff242424));
    g.fillRoundedRectangle(20.0f, 88.0f, 860.0f, 125.0f, 8.0f);
    g.fillRoundedRectangle(20.0f, 225.0f, 860.0f, 165.0f, 8.0f);
    g.fillRoundedRectangle(20.0f, 402.0f, 860.0f, 175.0f, 8.0f);

    g.setColour(juce::Colour(0xffbdbdbd));
    g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    g.drawText("OSCILLATORS", 35, 91, 150, 20, juce::Justification::centredLeft);
    g.drawText("SOUND DESIGN", 35, 228, 150, 20, juce::Justification::centredLeft);
    g.drawText("ENVELOPE", 35, 405, 150, 20, juce::Justification::centredLeft);
}

void LOLAudioProcessorEditor::resized()
{
    shapeALabel.setBounds(45, 120, 130, 20);
    shapeA.setBounds(45, 145, 130, 32);
    shapeBLabel.setBounds(195, 120, 130, 20);
    shapeB.setBounds(195, 145, 130, 32);

    presetLabel.setBounds(390, 120, 160, 20);
    presetBox.setBounds(390, 145, 190, 32);

    generateButton.setBounds(690, 130, 155, 42);

    constexpr int firstX = 45;
    constexpr int spacing = 165;
    constexpr int sliderWidth = 115;
    constexpr int sliderHeight = 110;

    for (int i = 0; i < sliderCount; ++i)
    {
        int row = 0;
        int column = i;
        if (i >= 4 && i < 7) { row = 1; column = i - 4; }
        else if (i >= 7) { row = 2; column = i - 7; }
        if (row == 0) continue;

        const int x = firstX + column * spacing;
        const int y = row == 1 ? 245 : 420;
        labels[(size_t)i].setBounds(x, y, sliderWidth, 22);
        sliders[(size_t)i].setBounds(x, y + 23, sliderWidth, sliderHeight);
    }

    for (int i = 0; i < 4; ++i)
    {
        const int x = firstX + i * spacing;
        labels[(size_t)i].setBounds(x, 245, sliderWidth, 22);
        sliders[(size_t)i].setBounds(x, 268, sliderWidth, sliderHeight);
    }
}
