#include "PluginEditor.h"

namespace
{
const juce::Colour background(0xff0e0f12), panel(0xff15171c), outline(0xff30333b),
                   track(0xff2c2f37), textColour(0xfff2f3f5), muted(0xff9ca1ac),
                   accent(0xffc6f24e);

enum class Unit { percent, hertz, seconds, cents, rate, ratio };

struct Knob { const char* id; const char* name; Unit unit; };

// Order: 7 oscillator knobs, 7 filter and effect knobs, 4 envelope knobs, 7 texture knobs.
constexpr std::array<Knob, 25> knobs
{{
    { "OSC_MIX", "Mix", Unit::percent }, { "FM", "FM", Unit::percent },
    { "SUB", "Sub", Unit::percent }, { "OSC_C", "Osc C", Unit::percent },
    { "DETUNE", "Detune", Unit::cents }, { "MOVEMENT", "Movement", Unit::percent },
    { "UNISON", "Unison", Unit::percent },
    { "CUTOFF", "Cutoff", Unit::hertz }, { "RESONANCE", "Reso", Unit::percent },
    { "FENV", "Flt Env", Unit::percent }, { "LFO", "LFO", Unit::percent },
    { "LFO_RATE", "LFO Rate", Unit::rate }, { "DRIVE", "Drive", Unit::percent },
    { "REVERB", "Reverb", Unit::percent },
    { "ATTACK", "Attack", Unit::seconds }, { "DECAY", "Decay", Unit::seconds },
    { "SUSTAIN", "Sustain", Unit::percent }, { "RELEASE", "Release", Unit::seconds },
    { "FM_DEEP", "Deep FM", Unit::percent }, { "FM_RATIO", "FM Ratio", Unit::ratio },
    { "NOISE", "Noise", Unit::percent }, { "PITCH_ENV", "Pitch Env", Unit::percent },
    { "CHORUS", "Chorus", Unit::percent }, { "DELAY", "Delay", Unit::percent },
    { "FOLD", "Fold", Unit::percent }
}};

juce::String toText(Unit unit, double value)
{
    switch (unit)
    {
        case Unit::ratio:   return juce::String(value, 2) + "x";
        case Unit::percent: return juce::String(juce::roundToInt(value * 100.0)) + "%";
        case Unit::hertz:   return value >= 1000.0 ? juce::String(value / 1000.0, 1) + " kHz"
                                                   : juce::String(juce::roundToInt(value)) + " Hz";
        case Unit::seconds: return value >= 1.0 ? juce::String(value, 2) + " s"
                                                : juce::String(juce::roundToInt(value * 1000.0)) + " ms";
        case Unit::cents:   return juce::String(value, 1) + " ct";
        case Unit::rate:    return juce::String(value, 1) + " Hz";
    }
    return {};
}

double fromText(Unit unit, const juce::String& text)
{
    const double number = text.getDoubleValue();
    if (unit == Unit::percent) return number / 100.0;
    if (unit == Unit::hertz && text.containsIgnoreCase("k")) return number * 1000.0;
    if (unit == Unit::seconds && text.containsIgnoreCase("ms")) return number / 1000.0;
    return number;
}
}

LOLLookAndFeel::LOLLookAndFeel()
{
    setColour(juce::ComboBox::backgroundColourId, background);
    setColour(juce::ComboBox::textColourId, textColour);
    setColour(juce::ComboBox::outlineColourId, outline);
    setColour(juce::ComboBox::arrowColourId, muted);
    setColour(juce::PopupMenu::backgroundColourId, panel);
    setColour(juce::PopupMenu::textColourId, textColour);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, accent);
    setColour(juce::PopupMenu::highlightedTextColourId, background);
    setColour(juce::Slider::textBoxTextColourId, textColour);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::TextButton::buttonColourId, accent);
    setColour(juce::TextButton::textColourOffId, background);
}

void LOLLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                                      float position, float startAngle, float endAngle, juce::Slider&)
{
    const auto area = juce::Rectangle<int>(x, y, width, height).toFloat();
    const auto centre = area.getCentre();
    const float radius = juce::jmin(area.getWidth(), area.getHeight()) * 0.5f - 4.0f;
    const float angle = startAngle + position * (endAngle - startAngle);
    const juce::PathStrokeType stroke(5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    juce::Path full, filled;
    full.addCentredArc(centre.x, centre.y, radius, radius, 0.0f, startAngle, endAngle, true);
    g.setColour(track);
    g.strokePath(full, stroke);

    if (position > 0.001f)
    {
        filled.addCentredArc(centre.x, centre.y, radius, radius, 0.0f, startAngle, angle, true);
        g.setColour(accent);
        g.strokePath(filled, stroke);
    }

    g.setColour(textColour);
    g.drawLine({ centre.getPointOnCircumference(radius * 0.35f, angle),
                 centre.getPointOnCircumference(radius * 0.72f, angle) }, 3.0f);
}

LOLAudioProcessorEditor::LOLAudioProcessorEditor(LOLAudioProcessor& p)
    : juce::AudioProcessorEditor(&p), audioProcessor(p)
{
    setLookAndFeel(&lookAndFeel);

    for (size_t i = 0; i < knobs.size(); ++i)
    {
        auto& slider = sliders[i];
        auto& label = labels[i];
        const auto unit = knobs[i].unit;

        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f,
                                   juce::MathConstants<float>::pi * 2.75f, true);
        slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 76, 20);
        addAndMakeVisible(slider);

        // Touching a knob marks the sound as custom, so a preset can be picked again.
        slider.onDragStart = [this]
        {
            presetBox.setSelectedId(0, juce::dontSendNotification);
            audioProcessor.parameters.state.setProperty("presetIndex", -1, nullptr);
        };

        label.setText(knobs[i].name, juce::dontSendNotification);
        label.setJustificationType(juce::Justification::centred);
        label.setColour(juce::Label::textColourId, juce::Colour(0xffc4c8d0));
        label.setFont(juce::Font(juce::FontOptions(13.0f)));
        addAndMakeVisible(label);

        sliderAttachments[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
            audioProcessor.parameters, knobs[i].id, slider);

        // Set after the attachment, which installs its own text functions.
        slider.textFromValueFunction = [unit](double value) { return toText(unit, value); };
        slider.valueFromTextFunction = [unit](const juce::String& text) { return fromText(unit, text); };
        slider.updateText();
    }

    shapeA.addItemList({ "Sine", "Saw", "Square", "Triangle", "Bright" }, 1);
    shapeB.addItemList({ "Sine", "Saw", "Square", "Triangle", "Bright" }, 1);
    presetBox.addItemList({
        "Init", "Soft Pluck", "Glass Keys", "Warm Lead",
        "Dream Pad", "Wide Supersaw", "Clean Sub",
        "Acid Bass", "Wobble", "Synth Brass",
        "808", "FM Bell", "E-Piano", "FM Metal Bass",
        "Chip Lead", "Phone Keys", "Air Pad", "Laser",
        "Organ", "Marimba", "Strings", "Reese Bass", "Wind", "Alien",
        "Dub Wobble", "Growl", "Screech"
    }, 1);
    presetBox.setTextWhenNothingSelected("Custom");

    for (auto* combo : { &shapeA, &shapeB, &presetBox })
        addAndMakeVisible(*combo);

    // Show the stored preset name without applying it, so that opening the
    // window never overwrites the current sound.
    presetBox.setSelectedId((int)audioProcessor.parameters.state.getProperty("presetIndex", -1) + 1,
                            juce::dontSendNotification);
    presetBox.onChange = [this]
    {
        const int index = presetBox.getSelectedId() - 1;
        if (index >= 0)
        {
            loadPreset(index);
            audioProcessor.parameters.state.setProperty("presetIndex", index, nullptr);
        }
    };

    shapeAAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "SHAPE_A", shapeA);
    shapeBAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "SHAPE_B", shapeB);

    filterType.addItemList({ "Low-pass", "Band-pass", "High-pass" }, 1);
    addAndMakeVisible(filterType);
    filterTypeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "FILTER_TYPE", filterType);

    generateButton.onClick = [this]
    {
        audioProcessor.randomize();
        presetBox.setSelectedId(0, juce::dontSendNotification);
        audioProcessor.parameters.state.setProperty("presetIndex", -1, nullptr);
    };
    addAndMakeVisible(generateButton);

    setSize(1060, 814);
    startTimerHz(30);
}

LOLAudioProcessorEditor::~LOLAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void LOLAudioProcessorEditor::timerCallback()
{
    repaint(24, 84, 1012, 184);

    const int id = (int)audioProcessor.parameters.state.getProperty("presetIndex", -1) + 1;
    if (id != shownPresetId)
    {
        shownPresetId = id;
        presetBox.setSelectedId(id, juce::dontSendNotification);
    }
}

void LOLAudioProcessorEditor::setParameter(const char* parameterID, float value)
{
    if (auto* parameter = audioProcessor.parameters.getParameter(parameterID))
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}

void LOLAudioProcessorEditor::loadPreset(int presetIndex)
{
    setParameter("FOLD", 0.0f);

    if (presetIndex >= 10)
    {
        using Values = std::initializer_list<std::pair<const char*, float>>;
        auto apply = [this](Values values)
        {
            for (const auto& value : values)
                setParameter(value.first, value.second);
        };

        // A clean starting point, so each sound lists only what makes it different.
        apply({ { "SHAPE_A", 0 }, { "SHAPE_B", 0 }, { "OSC_MIX", 0 }, { "FM", 0 }, { "SUB", 0 },
                { "DRIVE", 0 }, { "CUTOFF", 16000 }, { "RESONANCE", 0.05f }, { "MOVEMENT", 0 },
                { "ATTACK", 0.002f }, { "DECAY", 0.5f }, { "SUSTAIN", 0.7f }, { "RELEASE", 0.2f },
                { "OSC_C", 0 }, { "DETUNE", 0 }, { "REVERB", 0.08f }, { "UNISON", 0 }, { "FENV", 0 },
                { "LFO", 0 }, { "LFO_RATE", 3 }, { "FM_DEEP", 0 }, { "FM_RATIO", 1 }, { "NOISE", 0 },
                { "PITCH_ENV", 0 }, { "FILTER_TYPE", 0 }, { "CHORUS", 0 }, { "DELAY", 0 } });

        switch (presetIndex)
        {
            case 10: apply({ { "PITCH_ENV", 0.45f }, { "DRIVE", 0.35f }, { "CUTOFF", 4000 },
                             { "DECAY", 2.2f }, { "SUSTAIN", 0 }, { "RELEASE", 0.4f }, { "REVERB", 0 } }); break;
            case 11: apply({ { "FM_DEEP", 0.55f }, { "FM_RATIO", 3.5f }, { "DECAY", 2.5f }, { "SUSTAIN", 0 },
                             { "RELEASE", 2.0f }, { "REVERB", 0.4f }, { "DELAY", 0.25f } }); break;
            case 12: apply({ { "FM_DEEP", 0.3f }, { "FM_RATIO", 1 }, { "DECAY", 1.4f }, { "SUSTAIN", 0.25f },
                             { "RELEASE", 0.35f }, { "CHORUS", 0.8f }, { "REVERB", 0.15f } }); break;
            case 13: apply({ { "FM_DEEP", 0.9f }, { "FM_RATIO", 0.5f }, { "SUB", 0.5f }, { "DRIVE", 0.3f },
                             { "CUTOFF", 3500 }, { "DECAY", 0.4f }, { "SUSTAIN", 0.5f }, { "RELEASE", 0.1f } }); break;
            case 14: apply({ { "SHAPE_A", 2 }, { "SHAPE_B", 2 }, { "OSC_MIX", 0.3f }, { "MOVEMENT", 0.6f },
                             { "PITCH_ENV", 0.08f }, { "SUSTAIN", 0.9f }, { "RELEASE", 0.06f },
                             { "DELAY", 0.4f } }); break;
            case 15: apply({ { "SHAPE_A", 1 }, { "SHAPE_B", 2 }, { "OSC_MIX", 0.4f }, { "FILTER_TYPE", 1 },
                             { "CUTOFF", 1400 }, { "RESONANCE", 0.6f }, { "DECAY", 0.7f },
                             { "SUSTAIN", 0.3f }, { "CHORUS", 0.4f }, { "DELAY", 0.2f } }); break;
            case 16: apply({ { "SHAPE_A", 1 }, { "NOISE", 0.3f }, { "FILTER_TYPE", 2 }, { "CUTOFF", 900 },
                             { "UNISON", 0.8f }, { "LFO", 0.25f }, { "LFO_RATE", 0.2f }, { "ATTACK", 0.9f },
                             { "SUSTAIN", 0.85f }, { "RELEASE", 3.0f }, { "CHORUS", 0.7f },
                             { "REVERB", 0.5f } }); break;
            case 17: apply({ { "SHAPE_A", 2 }, { "PITCH_ENV", 1.0f }, { "NOISE", 0.05f }, { "DECAY", 0.25f },
                             { "SUSTAIN", 0 }, { "DELAY", 0.6f }, { "REVERB", 0.2f } }); break;
            case 18: apply({ { "SHAPE_B", 4 }, { "OSC_MIX", 0.5f }, { "SUB", 0.5f }, { "SUSTAIN", 0.9f },
                             { "RELEASE", 0.1f }, { "CHORUS", 0.8f } }); break;
            case 19: apply({ { "FM_DEEP", 0.25f }, { "FM_RATIO", 4 }, { "DECAY", 0.35f }, { "SUSTAIN", 0 },
                             { "RELEASE", 0.3f }, { "REVERB", 0.2f } }); break;
            case 20: apply({ { "SHAPE_A", 1 }, { "SHAPE_B", 1 }, { "OSC_MIX", 0.5f }, { "MOVEMENT", 0.8f },
                             { "UNISON", 0.6f }, { "ATTACK", 0.5f }, { "RELEASE", 1.2f }, { "CUTOFF", 4500 },
                             { "CHORUS", 0.6f }, { "REVERB", 0.35f } }); break;
            case 21: apply({ { "SHAPE_A", 1 }, { "SHAPE_B", 1 }, { "OSC_MIX", 0.5f }, { "MOVEMENT", 1 },
                             { "UNISON", 0.35f }, { "SUB", 0.4f }, { "CUTOFF", 900 }, { "RESONANCE", 0.25f },
                             { "DRIVE", 0.25f }, { "SUSTAIN", 0.9f } }); break;
            case 22: apply({ { "NOISE", 0.9f }, { "FILTER_TYPE", 1 }, { "CUTOFF", 1200 }, { "RESONANCE", 0.9f },
                             { "LFO", 0.5f }, { "LFO_RATE", 0.15f }, { "ATTACK", 1.5f }, { "RELEASE", 2 },
                             { "REVERB", 0.5f } }); break;
            case 23: apply({ { "SHAPE_A", 3 }, { "FM_DEEP", 0.7f }, { "FM_RATIO", 7.5f }, { "LFO", 0.7f },
                             { "LFO_RATE", 9 }, { "CUTOFF", 2500 }, { "RESONANCE", 0.6f },
                             { "DELAY", 0.5f } }); break;
            case 24: apply({ { "SHAPE_A", 1 }, { "SHAPE_B", 2 }, { "OSC_MIX", 0.5f }, { "SUB", 0.7f },
                             { "CUTOFF", 500 }, { "RESONANCE", 0.6f }, { "LFO", 0.9f }, { "LFO_RATE", 4.67f },
                             { "DRIVE", 0.3f }, { "FOLD", 0.25f }, { "SUSTAIN", 1 }, { "RELEASE", 0.1f } }); break;
            case 25: apply({ { "SHAPE_A", 1 }, { "FM_DEEP", 0.5f }, { "SUB", 0.5f }, { "CUTOFF", 900 },
                             { "RESONANCE", 0.5f }, { "LFO", 0.7f }, { "LFO_RATE", 7 }, { "FOLD", 0.5f },
                             { "SUSTAIN", 1 }, { "RELEASE", 0.1f } }); break;
            case 26: apply({ { "SHAPE_A", 2 }, { "FM_DEEP", 0.7f }, { "FM_RATIO", 3 }, { "FILTER_TYPE", 1 },
                             { "CUTOFF", 2200 }, { "RESONANCE", 0.85f }, { "LFO", 0.6f }, { "LFO_RATE", 2.33f },
                             { "FOLD", 0.7f }, { "SUSTAIN", 0.9f }, { "RELEASE", 0.15f } }); break;
            default: break;
        }
        return;
    }

    // Older presets do not use the newer sources and effects.
    setParameter("FM_DEEP", 0.0f); setParameter("FM_RATIO", 1.0f); setParameter("NOISE", 0.0f);
    setParameter("PITCH_ENV", 0.0f); setParameter("FILTER_TYPE", 0.0f);
    setParameter("CHORUS", presetIndex == 4 || presetIndex == 5 ? 0.6f : 0.0f);
    setParameter("DELAY", presetIndex == 1 || presetIndex == 3 ? 0.2f : 0.0f);

    // Values are intentionally restrained: melody-first defaults, minimal drive/FM.
    switch (presetIndex)
    {
        case 0: // Init
            setParameter("SHAPE_A", 0.0f); setParameter("SHAPE_B", 0.0f);
            setParameter("OSC_MIX", 0.12f); setParameter("FM", 0.0f);
            setParameter("SUB", 0.0f); setParameter("DRIVE", 0.0f);
            setParameter("CUTOFF", 17000.0f); setParameter("RESONANCE", 0.05f);
            setParameter("MOVEMENT", 0.0f); setParameter("ATTACK", 0.01f);
            setParameter("DECAY", 0.4f); setParameter("SUSTAIN", 0.75f);
            setParameter("RELEASE", 0.3f); setParameter("OSC_C", 0.0f);
            setParameter("DETUNE", 0.0f); setParameter("REVERB", 0.05f);
            break;

        case 1: // Soft Pluck
            setParameter("SHAPE_A", 0.0f); setParameter("SHAPE_B", 0.0f);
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

        case 7: // Acid Bass
        case 8: // Wobble
        case 9: // Synth Brass
        {
            const bool acid = presetIndex == 7, wobble = presetIndex == 8;
            setParameter("SHAPE_A", acid ? 1.0f : wobble ? 2.0f : 1.0f);
            setParameter("SHAPE_B", wobble ? 1.0f : 2.0f);
            setParameter("OSC_MIX", acid ? 0.1f : 0.4f); setParameter("FM", 0.0f);
            setParameter("SUB", wobble ? 0.6f : acid ? 0.3f : 0.0f);
            setParameter("DRIVE", acid ? 0.35f : wobble ? 0.25f : 0.05f);
            setParameter("CUTOFF", acid ? 280.0f : wobble ? 700.0f : 900.0f);
            setParameter("RESONANCE", acid ? 0.82f : wobble ? 0.55f : 0.15f);
            setParameter("MOVEMENT", acid ? 0.0f : 0.3f);
            setParameter("ATTACK", wobble || acid ? 0.005f : 0.07f);
            setParameter("DECAY", acid ? 0.3f : 0.6f);
            setParameter("SUSTAIN", acid ? 0.4f : 0.85f);
            setParameter("RELEASE", acid ? 0.1f : 0.25f);
            setParameter("OSC_C", 0.0f); setParameter("DETUNE", 0.0f);
            setParameter("REVERB", acid ? 0.05f : 0.1f);
            break;
        }

        default:
            break;
    }

    // Movement and width: what makes the presets differ most from each other.
    float unison = 0.0f, filterEnv = 0.0f, lfo = 0.0f, lfoRate = 3.0f;
    switch (presetIndex)
    {
        case 1: filterEnv = 0.45f; setParameter("CUTOFF", 1800.0f);
                setParameter("SHAPE_A", 1.0f); break;                 // Soft Pluck
        case 3: unison = 0.25f; filterEnv = 0.15f; break;             // Warm Lead
        case 4: unison = 0.7f; lfo = 0.2f; lfoRate = 0.3f;
                setParameter("SHAPE_A", 1.0f); setParameter("CUTOFF", 3000.0f); break; // Dream Pad
        case 5: unison = 1.0f; break;                                 // Wide Supersaw
        case 7: filterEnv = 0.75f; break;                             // Acid Bass
        case 8: lfo = 0.8f; lfoRate = 4.0f; break;                    // Wobble
        case 9: unison = 0.55f; filterEnv = 0.5f; break;              // Synth Brass
        default: break;
    }
    setParameter("UNISON", unison); setParameter("FENV", filterEnv);
    setParameter("LFO", lfo); setParameter("LFO_RATE", lfoRate);
}

void LOLAudioProcessorEditor::drawWaveform(juce::Graphics& g)
{
    constexpr int size = LOLAudioProcessor::scopeSize;
    constexpr int visible = 900;
    const int newest = audioProcessor.scopePosition.load(std::memory_order_relaxed);

    std::array<float, size> samples {};
    float peak = 0.1f;
    for (int i = 0; i < size; ++i)
    {
        samples[(size_t)i] = audioProcessor.scope[(size_t)((newest + i) % size)].load(std::memory_order_relaxed);
        peak = juce::jmax(peak, std::abs(samples[(size_t)i]));
    }

    // Start at a rising zero crossing so the picture holds still.
    int start = size - visible;
    for (int i = size - visible; i > 0; --i)
        if (samples[(size_t)i - 1] <= 0.0f && samples[(size_t)i] > 0.0f)
        {
            start = i;
            break;
        }

    juce::Path wave;
    for (int i = 0; i < visible; i += 2)
    {
        const float x = 24.0f + 1012.0f * (float)i / (float)(visible - 2);
        const float y = 200.0f - 56.0f * samples[(size_t)(start + i)] / peak;
        if (i == 0)
            wave.startNewSubPath(x, y);
        else
            wave.lineTo(x, y);
    }

    g.setColour(track);
    g.drawHorizontalLine(200, 24.0f, 1036.0f);
    g.setColour(accent.withAlpha(0.15f));
    g.strokePath(wave, juce::PathStrokeType(9.0f));
    g.setColour(accent);
    g.strokePath(wave, juce::PathStrokeType(2.5f));
}

void LOLAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(background);

    g.setColour(textColour);
    g.setFont(juce::Font(juce::FontOptions(34.0f, juce::Font::bold)));
    g.drawText("LOL", 24, 24, 90, 44, juce::Justification::centredLeft);
    g.setColour(accent);
    g.fillEllipse(100.0f, 53.0f, 7.0f, 7.0f);

    g.setColour(panel);
    g.fillRoundedRectangle(24.0f, 84.0f, 1012.0f, 184.0f, 14.0f);
    g.fillRoundedRectangle(24.0f, 284.0f, 1012.0f, 158.0f, 14.0f);
    g.fillRoundedRectangle(24.0f, 458.0f, 616.0f, 158.0f, 14.0f);
    g.fillRoundedRectangle(656.0f, 458.0f, 380.0f, 158.0f, 14.0f);

    g.fillRoundedRectangle(24.0f, 632.0f, 1012.0f, 158.0f, 14.0f);

    drawWaveform(g);

    g.setColour(muted);
    g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    g.drawText("OSCILLATORS", 38, 294, 200, 18, juce::Justification::centredLeft);
    g.drawText("FILTER & FX", 38, 468, 200, 18, juce::Justification::centredLeft);
    g.drawText("ENVELOPE", 670, 468, 200, 18, juce::Justification::centredLeft);
    g.drawText("TEXTURE & FX", 38, 642, 200, 18, juce::Justification::centredLeft);
}

void LOLAudioProcessorEditor::resized()
{
    presetBox.setBounds(652, 24, 220, 44);
    generateButton.setBounds(896, 24, 140, 44);
    shapeA.setBounds(36, 96, 120, 36);
    shapeB.setBounds(164, 96, 120, 36);

    auto place = [this](int index, int x, int y, int width)
    {
        labels[(size_t)index].setBounds(x, y + 32, width, 18);
        sliders[(size_t)index].setBounds(x, y + 52, width, 100);
    };

    for (int i = 0; i < 7; ++i)
    {
        place(i, 36 + i * 141, 284, 141);
        place(i + 7, 31 + i * 86, 458, 86);
    }

    for (int i = 0; i < 4; ++i)
        place(i + 14, 664 + i * 91, 458, 91);

    for (int i = 0; i < 7; ++i)
        place(18 + i, 36 + i * 141, 632, 141);

    filterType.setBounds(890, 636, 134, 28);
}
