#include "PluginEditor.h"

namespace
{
const std::array<const char*, 11> parameterIDs
{
    "OSC_MIX",
    "FM",
    "SUB",
    "DRIVE",
    "CUTOFF",
    "RESONANCE",
    "MOVEMENT",
    "ATTACK",
    "DECAY",
    "SUSTAIN",
    "RELEASE"
};

const std::array<const char*, 11> parameterNames
{
    "OSC MIX",
    "FM AMOUNT",
    "SUB LEVEL",
    "DRIVE",
    "CUTOFF",
    "RESONANCE",
    "MOVEMENT",
    "ATTACK",
    "DECAY",
    "SUSTAIN",
    "RELEASE"
};
}

LOLAudioProcessorEditor::LOLAudioProcessorEditor(
    LOLAudioProcessor& p)
    : AudioProcessorEditor(&p),
      audioProcessor(p)
{
    setSize(900, 600);

    for (int i = 0; i < sliderCount; ++i)
    {
        auto& slider = sliders[(size_t)i];
        auto& label = labels[(size_t)i];

        slider.setSliderStyle(
            juce::Slider::RotaryHorizontalVerticalDrag);

        slider.setTextBoxStyle(
            juce::Slider::TextBoxBelow,
            false, 75, 22);

        slider.setColour(
            juce::Slider::rotarySliderFillColourId,
            juce::Colour(0xffc0c0c0));

        slider.setColour(
            juce::Slider::rotarySliderOutlineColourId,
            juce::Colour(0xff454545));

        slider.setColour(
            juce::Slider::thumbColourId,
            juce::Colour(0xffeeeeee));

        slider.setColour(
            juce::Slider::textBoxTextColourId,
            juce::Colour(0xffeeeeee));

        slider.setColour(
            juce::Slider::textBoxBackgroundColourId,
            juce::Colour(0xff202020));

        slider.setColour(
            juce::Slider::textBoxOutlineColourId,
            juce::Colours::transparentBlack);

        addAndMakeVisible(slider);

        label.setText(
            parameterNames[(size_t)i],
            juce::dontSendNotification);

        label.setJustificationType(
            juce::Justification::centred);

        label.setColour(
            juce::Label::textColourId,
            juce::Colour(0xffc7c7c7));

        label.setFont(juce::Font(12.0f,
            juce::Font::bold));

        addAndMakeVisible(label);

        sliderAttachments[(size_t)i] =
            std::make_unique<
            juce::AudioProcessorValueTreeState::SliderAttachment>(
                audioProcessor.parameters,
                parameterIDs[(size_t)i],
                slider);
    }

    shapeA.addItemList(
        { "Sine", "Saw", "Square", "Triangle", "Bright" }, 1);

    shapeB.addItemList(
        { "Sine", "Saw", "Square", "Triangle", "Bright" }, 1);

    shapeA.setColour(
        juce::ComboBox::backgroundColourId,
        juce::Colour(0xff202020));

    shapeB.setColour(
        juce::ComboBox::backgroundColourId,
        juce::Colour(0xff202020));

    shapeA.setColour(
        juce::ComboBox::textColourId,
        juce::Colour(0xffeeeeee));

    shapeB.setColour(
        juce::ComboBox::textColourId,
        juce::Colour(0xffeeeeee));

    addAndMakeVisible(shapeA);
    addAndMakeVisible(shapeB);

    shapeALabel.setText("OSCILLATOR A",
        juce::dontSendNotification);

    shapeBLabel.setText("OSCILLATOR B",
        juce::dontSendNotification);

    for (auto* label : { &shapeALabel, &shapeBLabel })
    {
        label->setColour(
            juce::Label::textColourId,
            juce::Colour(0xffc7c7c7));

        label->setJustificationType(
            juce::Justification::centred);

        addAndMakeVisible(*label);
    }

    shapeAAttachment =
        std::make_unique<
        juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            audioProcessor.parameters, "SHAPE_A", shapeA);

    shapeBAttachment =
        std::make_unique<
        juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            audioProcessor.parameters, "SHAPE_B", shapeB);

    generateButton.setColour(
        juce::TextButton::buttonColourId,
        juce::Colour(0xffb8b8b8));

    generateButton.setColour(
        juce::TextButton::textColourOffId,
        juce::Colour(0xff111111));

    generateButton.setButtonText("GENERATE");

    generateButton.onClick = [this]
    {
        audioProcessor.randomize();
    };

    addAndMakeVisible(generateButton);
}

LOLAudioProcessorEditor::~LOLAudioProcessorEditor() = default;

void LOLAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff101010));

    g.setColour(juce::Colour(0xff292929));
    g.drawHorizontalLine(72, 25.0f, 875.0f);

    g.setColour(juce::Colour(0xffeeeeee));
    g.setFont(juce::Font(29.0f, juce::Font::bold));
    g.drawText("LOL", 28, 17, 150, 42,
        juce::Justification::centredLeft);

    g.setColour(juce::Colour(0xff888888));
    g.setFont(juce::Font(10.0f));
    g.drawText("SYNTHESIZER",
        145, 29, 130, 20,
        juce::Justification::centredLeft);

    g.setColour(juce::Colour(0xff242424));
    g.fillRoundedRectangle(20.0f, 88.0f, 860.0f,
        125.0f, 8.0f);

    g.fillRoundedRectangle(20.0f, 225.0f, 860.0f,
        165.0f, 8.0f);

    g.fillRoundedRectangle(20.0f, 402.0f, 860.0f,
        175.0f, 8.0f);

    g.setColour(juce::Colour(0xffbdbdbd));
    g.setFont(juce::Font(11.0f, juce::Font::bold));

    g.drawText("OSCILLATORS", 35, 91, 150, 20,
        juce::Justification::centredLeft);

    g.drawText("SOUND DESIGN", 35, 228, 150, 20,
        juce::Justification::centredLeft);

    g.drawText("ENVELOPE", 35, 405, 150, 20,
        juce::Justification::centredLeft);
}

void LOLAudioProcessorEditor::resized()
{
    shapeALabel.setBounds(45, 120, 130, 20);
    shapeA.setBounds(45, 145, 130, 32);

    shapeBLabel.setBounds(195, 120, 130, 20);
    shapeB.setBounds(195, 145, 130, 32);

    generateButton.setBounds(690, 130, 155, 42);

    const int firstX = 45;
    const int spacing = 165;
    const int sliderWidth = 115;
    const int sliderHeight = 110;

    for (int i = 0; i < sliderCount; ++i)
    {
        int row = 0;
        int column = i;

        if (i >= 4 && i < 7)
        {
            row = 1;
            column = i - 4;
        }
        else if (i >= 7)
        {
            row = 2;
            column = i - 7;
        }

        int x = firstX + column * spacing;
        int y = row == 0 ? 0 : (row == 1 ? 245 : 420);

        if (row == 0)
            continue;

        labels[(size_t)i].setBounds(
            x, y, sliderWidth, 22);

        sliders[(size_t)i].setBounds(
            x, y + 23, sliderWidth, sliderHeight);
    }

    for (int i = 0; i < 4; ++i)
    {
        int x = firstX + i * spacing;

        labels[(size_t)i].setBounds(
            x, 245, sliderWidth, 22);

        sliders[(size_t)i].setBounds(
            x, 268, sliderWidth, sliderHeight);
    }
}