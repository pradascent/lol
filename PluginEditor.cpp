#include "PluginEditor.h"

LOLAudioProcessorEditor::LOLAudioProcessorEditor(LOLAudioProcessor& p)
    : AudioProcessorEditor(&p), processor(p)
{
    setSize(820, 560);
    logo.setText("LOL", juce::dontSendNotification);
    logo.setFont(juce::Font(juce::FontOptions(36.0f, juce::Font::bold)));
    logo.setColour(juce::Label::textColourId, juce::Colour(0xffeeeeee));
    tagline.setText("BASS SYNTHESIZER  /  SOUND ENGINE 1.1", juce::dontSendNotification);
    tagline.setFont(juce::Font(juce::FontOptions(10.0f)));
    tagline.setColour(juce::Label::textColourId, juce::Colour(0xff8e9299));
    addAndMakeVisible(logo); addAndMakeVisible(tagline);

    setupSlider(oscMix, "OSC MIX"); setupSlider(fm, "FM"); setupSlider(sub, "SUB");
    setupSlider(drive, "DRIVE"); setupSlider(cutoff, "CUTOFF"); setupSlider(resonance, "RESONANCE");
    setupSlider(movement, "MOVEMENT"); setupSlider(attack, "ATTACK"); setupSlider(decay, "DECAY");
    setupSlider(sustain, "SUSTAIN"); setupSlider(release, "RELEASE");

    auto styleCombo = [](juce::ComboBox& c)
    {
        c.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff17191d));
        c.setColour(juce::ComboBox::textColourId, juce::Colour(0xffeeeeee));
        c.setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff454950));
    };
    shapeA.addItemList({ "SINE", "SAW", "SQUARE", "TRIANGLE", "BRIGHT" }, 1);
    shapeB.addItemList({ "SINE", "SAW", "SQUARE", "TRIANGLE", "BRIGHT" }, 1);
    styleCombo(shapeA); styleCombo(shapeB);
    addAndMakeVisible(shapeA); addAndMakeVisible(shapeB);

    randomButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xffc7c7c7));
    randomButton.setColour(juce::TextButton::textColourOffId, juce::Colour(0xff111214));
    randomButton.onClick = [this] { processor.randomize(); };
    addAndMakeVisible(randomButton);

    auto& v = processor.parameters;
    const auto attach = [&v, this](const char* id, juce::Slider& s)
    {
        sliderAttachments.push_back(std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(v, id, s));
    };
    attach("OSC_MIX", oscMix); attach("FM", fm); attach("SUB", sub); attach("DRIVE", drive);
    attach("CUTOFF", cutoff); attach("RESONANCE", resonance); attach("MOVEMENT", movement);
    attach("ATTACK", attack); attach("DECAY", decay); attach("SUSTAIN", sustain); attach("RELEASE", release);
    comboAttachments.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(v, "SHAPE_A", shapeA));
    comboAttachments.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(v, "SHAPE_B", shapeB));
}

void LOLAudioProcessorEditor::setupSlider(juce::Slider& s, const juce::String& name)
{
    s.setName(name);
    s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 72, 18);
    s.setColour(juce::Slider::rotarySliderFillColourId, juce::Colour(0xffc7c7c7));
    s.setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colour(0xff34383e));
    s.setColour(juce::Slider::thumbColourId, juce::Colour(0xfff4f4f4));
    s.setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xffeeeeee));
    s.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(0xff17191d));
    s.setColour(juce::Slider::textBoxOutlineColourId, juce::Colour(0xff34383e));
    addAndMakeVisible(s);
}

void LOLAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff0c0e11));
    g.setColour(juce::Colour(0xff171a1f));
    g.fillRoundedRectangle(20.0f, 112.0f, 780.0f, 426.0f, 12.0f);
    g.setColour(juce::Colour(0xffc7c7c7));
    g.fillRect(20.0f, 112.0f, 3.0f, 426.0f);
    g.setColour(juce::Colour(0xff858a92));
    g.setFont(11.0f);
    g.drawText("OSCILLATORS", 40, 128, 180, 18, juce::Justification::left);
    g.drawText("TONE & MOVEMENT", 40, 285, 200, 18, juce::Justification::left);
    g.drawText("AMP ENVELOPE", 430, 285, 180, 18, juce::Justification::left);
}

void LOLAudioProcessorEditor::resized()
{
    logo.setBounds(28, 18, 160, 48);
    tagline.setBounds(31, 65, 260, 18);
    shapeA.setBounds(40, 164, 130, 30); shapeB.setBounds(190, 164, 130, 30);
    oscMix.setBounds(40, 198, 100, 84); fm.setBounds(150, 198, 100, 84); sub.setBounds(260, 198, 100, 84);
    drive.setBounds(40, 330, 100, 84); cutoff.setBounds(150, 330, 100, 84);
    resonance.setBounds(260, 330, 100, 84); movement.setBounds(370, 330, 100, 84);
    attack.setBounds(430, 164, 82, 84); decay.setBounds(520, 164, 82, 84);
    sustain.setBounds(610, 164, 82, 84); release.setBounds(700, 164, 82, 84);
    randomButton.setBounds(610, 420, 150, 42);
}
