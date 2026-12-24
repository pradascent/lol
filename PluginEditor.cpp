#include "PluginEditor.h"

namespace
{
const juce::Colour page_(0xfff3f4f9), card(0xffffffff), ink(0xff15151c), muted(0xff80838f),
                   soft(0xfff0f1f5), track(0xffe6e8ef), blue(0xff4757ff), violet(0xff9a4ff5),
                   pink(0xfff24fa8);

enum Unit { percent, hertz, seconds, cents, rate, ratio, semitones };

juce::String toText(int unit, double value)
{
    if (unit == percent) return juce::String(juce::roundToInt(value * 100.0)) + "%";
    if (unit == ratio)   return juce::String(value, 2) + "x";
    if (unit == semitones) return juce::String(juce::roundToInt(value)) + " st";
    if (unit == cents)   return juce::String(value, 1) + " ct";
    return juce::String(value, 1) + " Hz";
}

juce::ColourGradient brand(float left, float right)
{
    juce::ColourGradient gradient(blue, left, 0.0f, pink, right, 0.0f, false);
    gradient.addColour(0.5, violet);
    return gradient;
}

juce::File presetFolder()
{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("LOL").getChildFile("Presets");
}

struct Category { const char* name; std::initializer_list<int> presets; };
const char* const presetNames[] = {
    "Init", "Soft Pluck", "Glass Keys", "Warm Lead", "Dream Pad", "Wide Supersaw", "Clean Sub",
    "Acid Bass", "Wobble", "Synth Brass", "808", "FM Bell", "E-Piano", "FM Metal Bass",
    "Chip Lead", "Phone Keys", "Air Pad", "Laser", "Organ", "Marimba", "Strings", "Reese Bass",
    "Wind", "Alien", "Dub Wobble", "Growl", "Screech",
    "Neuro Bass", "Yoi Bass", "Donk", "House Bass", "Hyper Saw", "Retro Lead", "Scream Lead", "Whistle", "Future Pluck", "Music Box", "Kalimba", "Synthwave Keys", "Dark Pad", "Choir", "Shimmer", "Riser", "UFO", "Rain" };
}

LOLLookAndFeel::LOLLookAndFeel()
{
    setColour(juce::ComboBox::backgroundColourId, soft);
    setColour(juce::ComboBox::textColourId, ink);
    setColour(juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    setColour(juce::ComboBox::arrowColourId, muted);
    setColour(juce::PopupMenu::backgroundColourId, card);
    setColour(juce::PopupMenu::textColourId, ink);
    setColour(juce::PopupMenu::headerTextColourId, violet);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, ink);
    setColour(juce::PopupMenu::highlightedTextColourId, card);
    setColour(juce::TextButton::buttonColourId, soft);
    setColour(juce::TextButton::buttonOnColourId, ink);
    setColour(juce::TextButton::textColourOffId, ink);
    setColour(juce::TextButton::textColourOnId, card);
    setColour(juce::Label::textColourId, muted);
    setColour(juce::Slider::textBoxTextColourId, ink);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::AlertWindow::backgroundColourId, card);
    setColour(juce::AlertWindow::textColourId, ink);
    setColour(juce::AlertWindow::outlineColourId, track);
    setColour(juce::TextEditor::backgroundColourId, soft);
    setColour(juce::TextEditor::textColourId, ink);
}

void LOLLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                                      float position, float startAngle, float endAngle, juce::Slider& slider)
{
    const auto area = juce::Rectangle<int>(x, y, width, height).toFloat();
    const auto centre = area.getCentre();
    const float radius = juce::jmin(area.getWidth(), area.getHeight()) * 0.5f - 6.0f;
    const juce::PathStrokeType stroke(10.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    juce::Path full, filled;
    full.addCentredArc(centre.x, centre.y, radius, radius, 0.0f, startAngle, endAngle, true);
    g.setColour(track);
    g.strokePath(full, stroke);

    if (position > 0.001f)
    {
        filled.addCentredArc(centre.x, centre.y, radius, radius, 0.0f, startAngle,
                             startAngle + position * (endAngle - startAngle), true);
        g.setColour(violet);
        g.strokePath(filled, stroke);
    }

    if ((bool)slider.getProperties()["locked"])
    {
        g.setColour(pink);
        g.fillEllipse(juce::Rectangle<float>(10.0f, 10.0f).withCentre(centre));
    }
}

void LOLLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& button,
                                          const juce::Colour& colour, bool over, bool)
{
    const auto area = button.getLocalBounds().toFloat();
    g.setColour(over ? colour.contrasting(0.06f) : colour);
    g.fillRoundedRectangle(area, area.getHeight() * 0.5f);
}

juce::Font LOLLookAndFeel::getLabelFont(juce::Label& label) { return label.getFont().boldened(); }
juce::Font LOLLookAndFeel::getTextButtonFont(juce::TextButton& button, int height)
{ return juce::LookAndFeel_V4::getTextButtonFont(button, height).boldened(); }
juce::Font LOLLookAndFeel::getComboBoxFont(juce::ComboBox& box)
{ return juce::LookAndFeel_V4::getComboBoxFont(box).boldened(); }
juce::Font LOLLookAndFeel::getPopupMenuFont() { return juce::LookAndFeel_V4::getPopupMenuFont().boldened(); }

LOLGraph::LOLGraph(LOLAudioProcessor& p, Type t) : processor(p), type(t) {}

float LOLGraph::get(const char* id) const
{
    return processor.parameters.getParameter(id)->getValue();
}

void LOLGraph::set(const char* id, float value)
{
    auto* parameter = processor.parameters.getParameter(id);
    if (std::find(gestures.begin(), gestures.end(), parameter) == gestures.end())
    {
        parameter->beginChangeGesture();
        gestures.push_back(parameter);
    }
    parameter->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, value));
}

std::array<juce::Point<float>, 4> LOLGraph::envelopePoints() const
{
    const float w = (float)getWidth() - 24.0f, h = (float)getHeight() - 24.0f;
    const float attack = 12.0f + get("ATTACK") * w * 0.25f;
    const float decay = attack + 12.0f + get("DECAY") * w * 0.25f;
    const float hold = decay + w * 0.18f;
    const float level = 12.0f + (1.0f - get("SUSTAIN")) * h;
    return { { { attack, 12.0f }, { decay, level }, { hold, level },
               { hold + 12.0f + get("RELEASE") * w * 0.22f, 12.0f + h } } };
}

// Moving waves that fill the space between a graph's curve and its baseline,
// so their height follows the shape of the curve.
static void drawWaves(juce::Graphics& g, const juce::Path& curve, float baseline, juce::Colour colour)
{
    std::vector<juce::Point<float>> points;
    for (juce::PathFlatteningIterator i(curve); i.next();)
    {
        if (points.empty())
            points.push_back({ i.x1, i.y1 });
        points.push_back({ i.x2, i.y2 });
    }
    if (points.size() < 2)
        return;

    const float time = (float)std::fmod(juce::Time::getMillisecondCounterHiRes() * 0.001,
                                        100.0 * juce::MathConstants<double>::twoPi);

    for (int layer = 0; layer < 2; ++layer)
    {
        juce::Path wave;
        size_t next = 1;
        for (float x = points.front().x; x <= points.back().x; x += 3.0f)
        {
            while (next + 1 < points.size() && points[next].x < x)
                ++next;
            const auto a = points[next - 1], b = points[next];
            const float along = b.x > a.x ? juce::jlimit(0.0f, 1.0f, (x - a.x) / (b.x - a.x)) : 1.0f;
            const float top = a.y + (b.y - a.y) * along;
            const float half = (baseline - top) * 0.5f;
            const float y = baseline - half
                          + half * 0.9f * std::sin(x * 0.14f - time * (4.0f + (float)layer) + (float)layer * 2.0f);

            if (wave.isEmpty()) wave.startNewSubPath(x, y);
            else                wave.lineTo(x, y);
        }
        g.setColour(colour.withAlpha(layer == 0 ? 0.45f : 0.22f));
        g.strokePath(wave, juce::PathStrokeType(2.5f));
    }
}

std::vector<const char*> LOLGraph::parameterIDs() const
{
    if (type == Type::timbre) return { "OSC_MIX", "MOVEMENT" };
    if (type == Type::filter) return { "CUTOFF", "RESONANCE", "FILTER_TYPE" };
    return { "ATTACK", "DECAY", "SUSTAIN", "RELEASE" };
}

void LOLGraph::paint(juce::Graphics& g)
{
    bool allLocked = true;
    for (auto* id : parameterIDs())
        allLocked = allLocked && processor.isLocked(id);
    if (allLocked)
    {
        g.setColour(pink);
        g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        g.drawText("LOCKED", getLocalBounds(), juce::Justification::topLeft);
    }

    const auto area = getLocalBounds().toFloat().reduced(12.0f);
    auto handle = [&g](juce::Point<float> p, juce::Colour colour)
    {
        g.setColour(colour.withAlpha(0.25f));
        g.fillEllipse(juce::Rectangle<float>(24.0f, 24.0f).withCentre(p));
        g.setColour(card);
        g.fillEllipse(juce::Rectangle<float>(14.0f, 14.0f).withCentre(p));
        g.setColour(colour);
        g.drawEllipse(juce::Rectangle<float>(14.0f, 14.0f).withCentre(p), 5.0f);
    };

    if (type == Type::timbre)
    {
        g.setColour(muted.withAlpha(0.35f));
        for (int x = 0; x < 10; ++x)
            for (int y = 0; y < 5; ++y)
                g.fillEllipse(area.getX() + area.getWidth() * (float)x / 9.0f - 1.5f,
                              area.getY() + area.getHeight() * (float)y / 4.0f - 1.5f, 3.0f, 3.0f);
        handle({ area.getX() + get("OSC_MIX") * area.getWidth(),
                 area.getBottom() - get("MOVEMENT") * area.getHeight() }, blue);
    }
    else if (type == Type::filter)
    {
        const int mode = (int)processor.parameters.getRawParameterValue("FILTER_TYPE")->load();
        const float x = area.getX() + get("CUTOFF") * area.getWidth();
        const float base = area.getCentreY();
        const float top = base - get("RESONANCE") * (area.getHeight() * 0.5f);
        juce::Path curve;
        curve.startNewSubPath(area.getX(), mode == 0 ? base : area.getBottom());
        curve.quadraticTo(x - 30.0f, mode == 0 ? base : area.getBottom(), x, top);
        curve.quadraticTo(x + 30.0f, mode == 2 ? base : area.getBottom(),
                          area.getRight(), mode == 2 ? base : area.getBottom());
        drawWaves(g, curve, area.getBottom(), violet);
        g.setGradientFill(brand(area.getX(), area.getRight()));
        g.strokePath(curve, juce::PathStrokeType(5.5f));
        handle({ x, top }, violet);
    }
    else
    {
        const auto p = envelopePoints();
        juce::Path curve;
        curve.startNewSubPath(12.0f, area.getBottom());
        curve.lineTo(p[0]);
        curve.quadraticTo(p[0].x + (p[1].x - p[0].x) * 0.3f, p[1].y, p[1].x, p[1].y);
        curve.lineTo(p[2]);
        curve.quadraticTo(p[2].x + (p[3].x - p[2].x) * 0.3f, p[3].y, p[3].x, p[3].y);
        drawWaves(g, curve, area.getBottom(), pink);
        g.setGradientFill(brand(0.0f, (float)getWidth()));
        g.strokePath(curve, juce::PathStrokeType(5.5f));
        for (const auto& point : p)
            handle(point, pink);
    }
}

void LOLGraph::mouseDown(const juce::MouseEvent& event)
{
    if (event.mods.isPopupMenu())
    {
        dragged = -1;
        bool allLocked = true;
        for (auto* id : parameterIDs())
            allLocked = allLocked && processor.isLocked(id);
        for (auto* id : parameterIDs())
            processor.setLocked(id, !allLocked);
        repaint();
        return;
    }

    dragged = 0;
    if (type == Type::envelope)
    {
        const auto p = envelopePoints();
        for (int i = 1; i < 4; ++i)
            if (event.position.getDistanceFrom(p[(size_t)i])
                < event.position.getDistanceFrom(p[(size_t)dragged]))
                dragged = i;
    }
    mouseDrag(event);
}

void LOLGraph::mouseDrag(const juce::MouseEvent& event)
{
    if (dragged < 0)
        return;

    const auto area = getLocalBounds().toFloat().reduced(12.0f);
    const float x = (event.position.x - area.getX()) / area.getWidth();
    const float y = (area.getBottom() - event.position.y) / area.getHeight();

    if (type == Type::timbre)
    {
        set("OSC_MIX", x);
        set("MOVEMENT", y);
    }
    else if (type == Type::filter)
    {
        set("CUTOFF", x);
        set("RESONANCE", (event.position.y < area.getCentreY() ? (area.getCentreY() - event.position.y) : 0.0f)
                             / (area.getHeight() * 0.5f));
    }
    else
    {
        const auto p = envelopePoints();
        if (dragged == 0)      set("ATTACK", (event.position.x - 12.0f) / (area.getWidth() * 0.25f));
        else if (dragged == 1) { set("DECAY", (event.position.x - p[0].x - 12.0f) / (area.getWidth() * 0.25f));
                                 set("SUSTAIN", y); }
        else if (dragged == 2) set("SUSTAIN", y);
        else                   set("RELEASE", (event.position.x - p[2].x - 12.0f) / (area.getWidth() * 0.22f));
    }

    if (onEdit) onEdit();
    repaint();
}

void LOLGraph::mouseUp(const juce::MouseEvent&)
{
    for (auto* parameter : gestures)
        parameter->endChangeGesture();
    gestures.clear();
    dragged = -1;
}

LOLAudioProcessorEditor::LOLAudioProcessorEditor(LOLAudioProcessor& p)
    : juce::AudioProcessorEditor(&p), audioProcessor(p),
      timbreGraph(p, LOLGraph::Type::timbre), filterGraph(p, LOLGraph::Type::filter),
      envelopeGraph(p, LOLGraph::Type::envelope)
{
    setLookAndFeel(&lookAndFeel);

    // Sound page
    addKnob("FM", "FM", percent, 0, { 36, 468, 76, 64 });
    addKnob("SUB", "Sub", percent, 0, { 116, 468, 76, 64 });
    addKnob("UNISON", "Unison", percent, 0, { 196, 468, 76, 64 });
    addKnob("NOISE", "Noise", percent, 0, { 276, 468, 76, 64 });
    // Motion page
    addKnob("LFO", "Depth", percent, 1, { 80, 416, 100, 112 });
    addKnob("LFO_RATE", "Speed", rate, 1, { 206, 416, 100, 112 });
    addKnob("LFO2_DEPTH", "Depth", percent, 1, { 420, 416, 100, 112 });
    addKnob("LFO2_RATE", "Speed", rate, 1, { 544, 416, 100, 112 });
    addKnob("FENV", "Filter Env", percent, 1, { 710, 390, 110, 140 });
    addKnob("PITCH_ENV", "Pitch Env", percent, 1, { 825, 390, 110, 140 });
    addKnob("MOVEMENT", "Movement", percent, 1, { 940, 390, 110, 140 });
    // FX page
    addKnob("DRIVE", "Drive", percent, 2, { 56, 372, 140, 150 });
    addKnob("FOLD", "Fold", percent, 2, { 220, 372, 140, 150 });
    addKnob("FM_DEEP", "Deep FM", percent, 2, { 412, 390, 74, 120 });
    addKnob("FM_RATIO", "Ratio", ratio, 2, { 485, 390, 74, 120 });
    addKnob("OSC_C", "Osc C", percent, 2, { 558, 390, 74, 120 });
    addKnob("DETUNE", "Detune", cents, 2, { 631, 390, 74, 120 });
    addKnob("CHORUS", "Chorus", percent, 2, { 736, 390, 100, 130 });
    addKnob("DELAY", "Delay", percent, 2, { 845, 390, 100, 130 });
    addKnob("REVERB", "Reverb", percent, 2, { 954, 390, 100, 130 });

    // Sample page
    addKnob("SYNTH_LEVEL", "Synth", percent, 3, { 360, 390, 110, 140 });
    addKnob("SMP_LEVEL", "Level", percent, 3, { 480, 390, 110, 140 });
    addKnob("SMP_START", "Start", percent, 3, { 600, 390, 110, 140 });
    addKnob("SMP_PITCH", "Pitch", semitones, 3, { 720, 390, 110, 140 });

    for (auto* graph : { &timbreGraph, &filterGraph, &envelopeGraph })
    {
        addAndMakeVisible(*graph);
        graph->onEdit = [this] { markCustom(); };
    }

    const char* macroNames[] = { "WOBBLE", "DIRT", "WIDTH", "SPACE" };
    for (size_t i = 0; i < macros.size(); ++i)
    {
        auto& slider = macros[i];
        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f,
                                   juce::MathConstants<float>::pi * 2.75f, true);
        slider.setTextBoxStyle(juce::Slider::TextBoxBelow, true, 70, 18);
        slider.setRange(0.0, 1.0);
        slider.textFromValueFunction = [](double value) { return toText(percent, value); };
        slider.onDragStart = [this, i]
        {
            const std::vector<const char*> ids[] = { { "LFO" }, { "DRIVE", "FOLD" },
                                                     { "UNISON", "CHORUS" }, { "REVERB", "DELAY" } };
            for (auto* id : ids[i])
                if (auto* parameter = audioProcessor.parameters.getParameter(id))
                {
                    parameter->beginChangeGesture();
                    heldGestures.push_back(parameter);
                }
        };
        slider.onDragEnd = [this] { endGestures(); };
        slider.onValueChange = [this, i]
        {
            const float v = (float)macros[i].getValue();
            if (i == 0)      setParameter("LFO", v);
            else if (i == 1) { setParameter("DRIVE", v); setParameter("FOLD", v * 0.6f); }
            else if (i == 2) { setParameter("UNISON", v); setParameter("CHORUS", v * 0.7f); }
            else             { setParameter("REVERB", v); setParameter("DELAY", v * 0.5f); }
            markCustom();
        };
        macroLabels[i].setText(macroNames[i], juce::dontSendNotification);
        macroLabels[i].setJustificationType(juce::Justification::centred);
        addAndMakeVisible(slider);
        slider.addMouseListener(this, false);
        addAndMakeVisible(macroLabels[i]);
        slider.sendLookAndFeelChange();
        slider.updateText();
    }

    shapeA.addItemList({ "Sine", "Saw", "Square", "Triangle", "Bright" }, 1);
    shapeB.addItemList({ "Sine", "Saw", "Square", "Triangle", "Bright" }, 1);
    for (auto* combo : { &shapeA, &shapeB, &presetBox })
        addAndMakeVisible(*combo);
    shapeAAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "SHAPE_A", shapeA);
    shapeBAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "SHAPE_B", shapeB);

    lfo2Target.addItemList({ "Pitch", "Volume", "Fold", "OSC Mix" }, 1);
    addChildComponent(lfo2Target);
    lfo2Attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "LFO2_TARGET", lfo2Target);

    auto setup = [this](juce::TextButton& button, const juce::String& text, std::function<void()> action)
    {
        button.setButtonText(text);
        button.onClick = std::move(action);
        addAndMakeVisible(button);
    };
    const char* tabNames[] = { "Sound", "Motion", "FX", "Sample" };
    const char* filterNames[] = { "Low", "Band", "High" };
    for (int i = 0; i < 4; ++i)
        setup(tabs[(size_t)i], tabNames[i], [this, i] { showPage(i); });
    for (int i = 0; i < 3; ++i)
    {
        setup(filterButtons[(size_t)i], filterNames[i],
              [this, i] { setParameter("FILTER_TYPE", (float)i); markCustom(); });
    }
    // One click makes a new sound of the chosen type; the small button changes the type.
    setup(generateButton, "New Random", [this] { generate(generateType); });
    setup(typeButton, "...", [this]
    {
        juce::PopupMenu menu;
        const char* types[] = { "Random", "Bass", "Dubstep", "Lead", "Pad", "Pluck", "Keys", "FX", "Synth" };
        for (int i = 0; i < 9; ++i)
            menu.addItem(i + 1, types[i], true, i == generateType);
        juce::Component::SafePointer<LOLAudioProcessorEditor> safe(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(typeButton)
                                                     .withParentComponent(this),
                           [safe](int result)
        {
            if (safe == nullptr || result <= 0)
                return;
            const char* names[] = { "Random", "Bass", "Dubstep", "Lead", "Pad", "Pluck", "Keys", "FX", "Synth" };
            safe->generateType = result - 1;
            safe->audioProcessor.parameters.state.setProperty("generateType", result - 1, nullptr);
            safe->generateButton.setButtonText(juce::String("New ") + names[result - 1]);
            safe->generate(result - 1);
        });
    });
    // The editor is rebuilt each time the window opens, so the chosen type
    // is kept in the processor's state.
    generateType = juce::jlimit(0, 8, (int)audioProcessor.parameters.state.getProperty("generateType", 0));
    if (generateType > 0)
    {
        const char* names[] = { "Random", "Bass", "Dubstep", "Lead", "Pad", "Pluck", "Keys", "FX", "Synth" };
        generateButton.setButtonText(juce::String("New ") + names[generateType]);
    }
    generateButton.setColour(juce::TextButton::buttonColourId, pink);
    generateButton.setColour(juce::TextButton::textColourOffId, card);
    setup(saveButton, "Save", [this] { savePreset(); });
    setup(mutateButton, "Mutate", {});
    mutateButton.onLeft = [this]
    {
        audioProcessor.mutate((int)audioProcessor.parameters.state.getProperty("mutateStrength", 1));
        markCustom();
    };
    mutateButton.onRight = [this]
    {
        juce::PopupMenu menu;
        const char* names[] = { "Soft", "Medium", "Strong" };
        const int current = (int)audioProcessor.parameters.state.getProperty("mutateStrength", 1);
        for (int i = 0; i < 3; ++i)
            menu.addItem(i + 1, names[i], true, i == current);

        juce::Component::SafePointer<LOLAudioProcessorEditor> safe(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(mutateButton), [safe](int result)
        {
            if (safe != nullptr && result > 0)
                safe->audioProcessor.parameters.state.setProperty("mutateStrength", result - 1, nullptr);
        });
    };
    setup(undoButton, "Undo", [this] { audioProcessor.undoMutate(); markCustom(); });
    setup(loadButton, "Load Sound", [this] { chooseSample(); });
    setup(reverseButton, "Reverse", [this] { markCustom(); });
    setup(loopButton, "Loop", [this] { markCustom(); });
    reverseButton.setClickingTogglesState(true);
    loopButton.setClickingTogglesState(true);
    reverseAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        audioProcessor.parameters, "SMP_REVERSE", reverseButton);
    loopAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        audioProcessor.parameters, "SMP_LOOP", loopButton);
    addChildComponent(sampleName);
    sampleName.setJustificationType(juce::Justification::centred);

    auto step = [this](int direction)
    {
        const int count = presetBox.getNumItems();
        const int index = presetBox.getSelectedItemIndex();
        presetBox.setSelectedItemIndex(index < 0 ? 0 : (index + direction + count) % count);
    };
    setup(previousButton, "<", [step] { step(-1); });
    setup(nextButton, ">", [step] { step(1); });

    refreshPresets();
    presetBox.setTextWhenNothingSelected("Custom");
    presetBox.setJustificationType(juce::Justification::centred);
    presetBox.onChange = [this] { selectPreset(); };

    syncButton.setButtonText("Sync");
    syncButton.setClickingTogglesState(true);
    addChildComponent(syncButton);
    syncAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        audioProcessor.parameters, "SYNC", syncButton);

    // The layout stays in 1100 x 700 coordinates and is drawn scaled.
    // Everything is drawn as vectors, so it stays sharp at any window size.
    const float saved = juce::jlimit(0.7f, 2.0f,
        (float)audioProcessor.parameters.state.getProperty("uiScale", 0.8f));
    setResizable(true, true);
    getConstrainer()->setFixedAspectRatio(1100.0 / 700.0);
    setResizeLimits(770, 490, 2200, 1400);
    setSize(juce::roundToInt(1100 * saved), juce::roundToInt(700 * saved));
    showPage(0);
    startTimerHz(30);
    timerCallback();
}

LOLAudioProcessorEditor::~LOLAudioProcessorEditor()
{
    stopTimer();
    endGestures();
    saveWindow.reset();
    setLookAndFeel(nullptr);
}

void LOLAudioProcessorEditor::addKnob(const char* id, const char* name, int unit, int knobPage,
                                      juce::Rectangle<int> bounds)
{
    auto knob = std::make_unique<Knob>();
    auto& slider = knob->slider;
    knob->page = knobPage;
    slider.getProperties().set("parameterID", id);
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f,
                               juce::MathConstants<float>::pi * 2.75f, true);
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 70, 18);
    knob->label.setText(juce::String::fromUTF8(name), juce::dontSendNotification);
    knob->label.setJustificationType(juce::Justification::centred);
    knob->label.setBounds(bounds.getX(), bounds.getBottom() - 4, bounds.getWidth(), 18);
    slider.setBounds(bounds.withTrimmedBottom(4));
    addChildComponent(slider);
    addChildComponent(knob->label);
    slider.addMouseListener(this, false);
    knob->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.parameters, id, slider);
    slider.sendLookAndFeelChange();
    slider.textFromValueFunction = [unit](double value) { return toText(unit, value); };
    slider.valueFromTextFunction = [unit](const juce::String& text)
    { return unit == percent ? text.getDoubleValue() / 100.0 : text.getDoubleValue(); };
    slider.updateText();
    slider.onDragStart = [this] { markCustom(); };
    knobs.push_back(std::move(knob));
}

// A left click without dragging opens the DAW's menu for that knob (automation etc.).
void LOLAudioProcessorEditor::mouseUp(const juce::MouseEvent& event)
{
    const bool lockClick = event.mods.isPopupMenu();
    if (event.mouseWasDraggedSinceMouseDown() || (!lockClick && !event.mods.isLeftButtonDown()))
        return;

    juce::String id;
    for (auto& knob : knobs)
        if (event.eventComponent == &knob->slider)
            id = knob->slider.getProperties()["parameterID"].toString();

    const char* macroIds[] = { "LFO", "DRIVE", "UNISON", "REVERB" };
    for (size_t i = 0; i < macros.size(); ++i)
        if (event.eventComponent == &macros[i])
            id = macroIds[i];

    if (id.isEmpty())
        return;

    if (lockClick)
    {
        std::vector<juce::String> ids { id };
        // A macro also drives a second parameter.
        if (event.eventComponent == &macros[1]) ids.push_back("FOLD");
        if (event.eventComponent == &macros[2]) ids.push_back("CHORUS");
        if (event.eventComponent == &macros[3]) ids.push_back("DELAY");

        const bool lock = !audioProcessor.isLocked(id);
        for (const auto& each : ids)
            audioProcessor.setLocked(each, lock);
        updateLockMarks();
        return;
    }

    if (auto* host = getHostContext())
        if (auto* parameter = audioProcessor.parameters.getParameter(id))
            if (auto menu = host->getContextMenuForParameter(parameter))
                menu->showNativeMenu(getLocalPoint(nullptr, event.getScreenPosition()));
}

void LOLAudioProcessorEditor::showPage(int newPage)
{
    page = newPage;
    for (auto& knob : knobs)
    {
        knob->slider.setVisible(knob->page == page);
        knob->label.setVisible(knob->page == page);
    }
    for (auto* graph : { &timbreGraph, &filterGraph, &envelopeGraph })
        graph->setVisible(page == 0);
    for (auto& button : filterButtons)
        button.setVisible(page == 0);
    syncButton.setVisible(page == 1);
    lfo2Target.setVisible(page == 1);
    for (juce::Component* c : { (juce::Component*)&loadButton, (juce::Component*)&reverseButton,
                                (juce::Component*)&loopButton, (juce::Component*)&sampleName })
        c->setVisible(page == 3);
    for (int i = 0; i < 4; ++i)
        tabs[(size_t)i].setToggleState(i == page, juce::dontSendNotification);
    repaint();
}

void LOLAudioProcessorEditor::markCustom()
{
    presetBox.setSelectedId(0, juce::dontSendNotification);
    shownPresetId = 0;
    audioProcessor.parameters.state.setProperty("presetIndex", -1, nullptr);
    audioProcessor.parameters.state.setProperty("userPreset", "", nullptr);
}

void LOLAudioProcessorEditor::refreshPresets()
{
    presetBox.clear(juce::dontSendNotification);
    const Category categories[] = {
        { "Bass", { 6, 7, 8, 10, 13, 21, 24, 25, 26, 27, 28, 29, 30 } },
        { "Lead", { 3, 5, 9, 14, 31, 32, 33, 34 } },
        { "Keys & Pluck", { 0, 1, 2, 11, 12, 15, 18, 19, 35, 36, 37, 38 } },
        { "Pad", { 4, 16, 20, 39, 40, 41 } },
        { "FX", { 17, 22, 23, 42, 43, 44 } } };
    for (const auto& category : categories)
    {
        presetBox.addSectionHeading(category.name);
        for (int index : category.presets)
            presetBox.addItem(presetNames[index], index + 1);
    }

    userPresets = presetFolder().findChildFiles(juce::File::findFiles, false, "*.lolpreset");
    userPresets.sort();
    if (!userPresets.isEmpty())
        presetBox.addSectionHeading(juce::String::fromUTF8("My Sounds"));
    for (int i = 0; i < userPresets.size(); ++i)
        presetBox.addItem(userPresets[i].getFileNameWithoutExtension(), 1000 + i);
    shownPresetId = -1;
}

void LOLAudioProcessorEditor::selectPreset()
{
    const int id = presetBox.getSelectedId();
    if (id >= 1000)
    {
        const auto file = userPresets[id - 1000];
        auto xml = juce::XmlDocument::parse(file);
        if (xml != nullptr && xml->hasTagName(audioProcessor.parameters.state.getType()))
        {
            audioProcessor.clearMutateHistory();
            // Applied value by value (not replaceState), so that locks and
            // unchanged parameters are not touched.
            batching = true;
            for (auto* base : audioProcessor.getParameters())
                if (auto* parameter = dynamic_cast<juce::RangedAudioParameter*>(base))
                {
                    const auto parameterID = parameter->getParameterID();
                    float value = parameter->convertFrom0to1(parameter->getDefaultValue());
                    if (auto* element = xml->getChildByAttribute("id", parameterID))
                        value = (float)element->getDoubleAttribute("value", value);
                    setParameter(parameterID.toRawUTF8(), value);
                }
            commitBatch();
            audioProcessor.parameters.state.setProperty("samplePath",
                xml->getStringAttribute("samplePath"), nullptr);
            audioProcessor.parameters.state.setProperty("presetIndex", -1, nullptr);
            audioProcessor.parameters.state.setProperty("userPreset", file.getFileNameWithoutExtension(), nullptr);
        }
    }
    else if (id > 0)
    {
        audioProcessor.clearMutateHistory();
        batching = true;
        loadPreset(id - 1);
        shapePreset(id - 1);
        commitBatch();
        audioProcessor.parameters.state.setProperty("presetIndex", id - 1, nullptr);
        audioProcessor.parameters.state.setProperty("userPreset", "", nullptr);
    }
}

void LOLAudioProcessorEditor::savePreset()
{
    saveWindow = std::make_unique<juce::AlertWindow>(juce::String::fromUTF8("Save Sound"),
                                                     juce::String(), juce::MessageBoxIconType::NoIcon);
    saveWindow->addTextEditor("name", "My Sound");
    saveWindow->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    saveWindow->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    addAndMakeVisible(*saveWindow);
    saveWindow->centreAroundComponent(this, saveWindow->getWidth(), saveWindow->getHeight());

    juce::Component::SafePointer<LOLAudioProcessorEditor> safe(this);
    saveWindow->enterModalState(true, juce::ModalCallbackFunction::create([safe](int result)
    {
        if (safe == nullptr || safe->saveWindow == nullptr)
            return;
        const auto name = juce::File::createLegalFileName(
            safe->saveWindow->getTextEditorContents("name").trim());
        safe->saveWindow.reset();
        if (result != 1 || name.isEmpty() || presetFolder().createDirectory().failed())
            return;

        // Never overwrites: an existing name gets a number added.
        const auto file = presetFolder().getNonexistentChildFile(name, ".lolpreset");
        if (auto xml = safe->audioProcessor.parameters.copyState().createXml())
            if (xml->writeTo(file))
            {
                safe->audioProcessor.parameters.state.setProperty("presetIndex", -1, nullptr);
                safe->audioProcessor.parameters.state.setProperty("userPreset",
                    file.getFileNameWithoutExtension(), nullptr);
                safe->refreshPresets();
            }
    }), false);
}

void LOLAudioProcessorEditor::chooseSample()
{
    chooser = std::make_unique<juce::FileChooser>("Load Sound", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg");
    juce::Component::SafePointer<LOLAudioProcessorEditor> safe(this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                         [safe](const juce::FileChooser& fc)
    {
        const auto file = fc.getResult();
        if (safe != nullptr && file != juce::File())
            safe->useSample(file);
    });
}

void LOLAudioProcessorEditor::useSample(const juce::File& file)
{
    if (!audioProcessor.loadSample(file))
        return;
    setParameter("SMP_LEVEL", 0.8f);
    markCustom();
}

void LOLAudioProcessorEditor::timerCallback()
{
    const auto samplePath = audioProcessor.parameters.state.getProperty("samplePath", "").toString();
    sampleName.setText(audioProcessor.hasSample() ? juce::File(samplePath).getFileName()
                                                  : juce::String(samplePath.isEmpty() ? "No sound loaded" : "File not found"),
                       juce::dontSendNotification);

    updateLockMarks();

    const auto& state = audioProcessor.parameters.state;
    int id = (int)state.getProperty("presetIndex", -1) + 1;
    const auto user = state.getProperty("userPreset", "").toString();
    for (int i = 0; i < userPresets.size() && user.isNotEmpty(); ++i)
        if (userPresets[i].getFileNameWithoutExtension() == user)
            id = 1000 + i;
    if (id != shownPresetId)
    {
        shownPresetId = id;
        presetBox.setSelectedId(id, juce::dontSendNotification);
    }

    const char* macroIds[] = { "LFO", "DRIVE", "UNISON", "REVERB" };
    for (size_t i = 0; i < macros.size(); ++i)
        if (!macros[i].isMouseButtonDown())
            macros[i].setValue(audioProcessor.parameters.getRawParameterValue(macroIds[i])->load(),
                               juce::dontSendNotification);

    const int filter = (int)audioProcessor.parameters.getRawParameterValue("FILTER_TYPE")->load();
    for (int i = 0; i < 3; ++i)
        filterButtons[(size_t)i].setToggleState(i == filter, juce::dontSendNotification);

    // Keep the last 18 snapshots of the output for the layered waveform.
    static constexpr int size = LOLAudioProcessor::scopeSize;
    const int newest = audioProcessor.scopePosition.load(std::memory_order_relaxed);
    auto sample = [this, newest](int i)
    { return audioProcessor.scope[(size_t)((newest + i) % size)].load(std::memory_order_relaxed); };
    int start = size - 960;
    for (int i = size - 960; i > 0; --i)
        if (sample(i - 1) <= 0.0f && sample(i) > 0.0f) { start = i; break; }
    std::array<float, 160> line {};
    float level = 0.0f;
    for (int i = 0; i < 160; ++i)
    {
        line[(size_t)i] = sample(start + i * 6);
        level = juce::jmax(level, std::abs(line[(size_t)i]));
    }

    const bool silent = level < 0.003f;
    idlePhase += 0.09f;
    for (int i = 0; i < 160; ++i)
    {
        const float t = (float)i / 159.0f;
        // In silence a slow wave keeps breathing; with sound the output is shown.
        const float target = silent
            ? std::sin(juce::MathConstants<float>::pi * t)
                  * (0.22f * std::sin(t * 11.0f - idlePhase) + 0.12f * std::sin(t * 23.0f + idlePhase * 1.7f))
            : line[(size_t)i] / juce::jmax(0.1f, level);
        shownLine[(size_t)i] += 0.75f * (target - shownLine[(size_t)i]);
    }
    // The glow rises quickly with the sound and fades slowly.
    glow = juce::jmax(juce::jmin(1.0f, level * 3.0f), glow * 0.865f);

    if (++tick % 2 == 0)
    {
        history.push_front(shownLine);
        if (history.size() > 18)
            history.pop_back();
    }

    lfoPhase += audioProcessor.effectiveLfoRate.load() / 30.0f;
    lfoPhase -= std::floor(lfoPhase);

    for (auto* graph : { &timbreGraph, &filterGraph, &envelopeGraph })
        graph->repaint();
    auto scaled = [this](juce::Rectangle<int> r)
    { repaint((r.toFloat() * uiScale).getSmallestIntegerContainer()); };
    scaled({ 28, 74, 1044, 232 });
    if (page == 1)
        scaled({ 28, 322, 660, 226 });
}

void LOLAudioProcessorEditor::setParameter(const char* parameterID, float value)
{
    if (auto* parameter = audioProcessor.parameters.getParameter(parameterID))
    {
        if (batching)
        {
            const float normalised = parameter->convertTo0to1(value);
            for (auto& entry : pending)
                if (entry.first == parameter)
                {
                    entry.second = normalised;
                    return;
                }
            pending.push_back({ parameter, normalised });
            return;
        }

        const bool held = std::find(heldGestures.begin(), heldGestures.end(), parameter) != heldGestures.end();
        if (!held) parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
        if (!held) parameter->endChangeGesture();
    }
}

void LOLAudioProcessorEditor::commitBatch()
{
    batching = false;
    for (const auto& [parameter, value] : pending)
    {
        if (audioProcessor.isLocked(parameter->getParameterID())
            || std::abs(parameter->getValue() - value) < 1.0e-5f)
            continue;

        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(value);
        parameter->endChangeGesture();
    }
    pending.clear();
}

float LOLAudioProcessorEditor::valueAfterBatch(const char* parameterID) const
{
    auto* parameter = audioProcessor.parameters.getParameter(parameterID);
    float normalised = parameter->getValue();
    if (!audioProcessor.isLocked(parameterID))
        for (const auto& entry : pending)
            if (entry.first == parameter)
                normalised = entry.second;
    return parameter->convertFrom0to1(normalised);
}

void LOLAudioProcessorEditor::updateLockMarks()
{
    auto mark = [this](juce::Slider& slider, const juce::String& id)
    {
        const bool locked = audioProcessor.isLocked(id);
        if ((bool)slider.getProperties()["locked"] != locked)
        {
            slider.getProperties().set("locked", locked);
            slider.repaint();
        }
    };

    for (auto& knob : knobs)
        mark(knob->slider, knob->slider.getProperties()["parameterID"].toString());

    const char* macroIds[] = { "LFO", "DRIVE", "UNISON", "REVERB" };
    for (size_t i = 0; i < macros.size(); ++i)
        mark(macros[i], macroIds[i]);
}

void LOLAudioProcessorEditor::endGestures()
{
    for (auto* parameter : heldGestures)
        parameter->endChangeGesture();
    heldGestures.clear();
}

void LOLAudioProcessorEditor::loadPreset(int presetIndex)
{
    setParameter("LFO2_DEPTH", 0.0f);
    setParameter("FOLD", 0.0f);
    setParameter("SMP_LEVEL", 0.0f);   // factory sounds are synth only
    setParameter("SYNTH_LEVEL", 1.0f);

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
            case 27: apply({ { "SHAPE_A", 1.0f }, { "SHAPE_B", 2.0f }, { "OSC_MIX", 0.4f }, { "MOVEMENT", 0.7f }, { "SUB", 0.5f }, { "FM_DEEP", 0.6f }, { "FM_RATIO", 2.0f }, { "CUTOFF", 900.0f }, { "RESONANCE", 0.55f }, { "LFO", 0.7f }, { "LFO_RATE", 9.33f }, { "FOLD", 0.4f }, { "DRIVE", 0.3f }, { "SUSTAIN", 1.0f }, { "RELEASE", 0.1f } }); break;
            case 28: apply({ { "SHAPE_A", 2.0f }, { "SUB", 0.5f }, { "FM_DEEP", 0.35f }, { "CUTOFF", 600.0f }, { "RESONANCE", 0.85f }, { "FILTER_TYPE", 1.0f }, { "LFO", 0.9f }, { "LFO_RATE", 2.33f }, { "DRIVE", 0.5f }, { "SUSTAIN", 1.0f }, { "RELEASE", 0.1f } }); break;
            case 29: apply({ { "SHAPE_A", 2.0f }, { "SUB", 0.4f }, { "PITCH_ENV", 0.3f }, { "FM_DEEP", 0.5f }, { "CUTOFF", 2500.0f }, { "FENV", 0.5f }, { "DECAY", 0.25f }, { "SUSTAIN", 0.0f }, { "RELEASE", 0.1f } }); break;
            case 30: apply({ { "SHAPE_A", 1.0f }, { "SUB", 0.6f }, { "CUTOFF", 350.0f }, { "RESONANCE", 0.3f }, { "FENV", 0.6f }, { "DECAY", 0.3f }, { "SUSTAIN", 0.3f }, { "RELEASE", 0.12f }, { "DRIVE", 0.15f } }); break;
            case 31: apply({ { "SHAPE_A", 1.0f }, { "SHAPE_B", 1.0f }, { "OSC_MIX", 0.5f }, { "UNISON", 1.0f }, { "MOVEMENT", 0.6f }, { "OSC_C", 0.3f }, { "DETUNE", 12.0f }, { "CHORUS", 0.7f }, { "REVERB", 0.25f }, { "ATTACK", 0.01f } }); break;
            case 32: apply({ { "SHAPE_A", 2.0f }, { "SHAPE_B", 1.0f }, { "OSC_MIX", 0.35f }, { "MOVEMENT", 0.3f }, { "CUTOFF", 5000.0f }, { "DELAY", 0.35f }, { "REVERB", 0.2f } }); break;
            case 33: apply({ { "SHAPE_A", 1.0f }, { "FM_DEEP", 0.2f }, { "FM_RATIO", 2.0f }, { "CUTOFF", 3500.0f }, { "RESONANCE", 0.75f }, { "DRIVE", 0.6f }, { "FOLD", 0.2f }, { "UNISON", 0.3f }, { "DELAY", 0.25f } }); break;
            case 34: apply({ { "SHAPE_A", 0.0f }, { "NOISE", 0.04f }, { "ATTACK", 0.08f }, { "SUSTAIN", 0.9f }, { "MOVEMENT", 0.1f }, { "REVERB", 0.35f }, { "DELAY", 0.2f } }); break;
            case 35: apply({ { "SHAPE_A", 1.0f }, { "UNISON", 0.8f }, { "CUTOFF", 500.0f }, { "FENV", 0.8f }, { "DECAY", 0.3f }, { "SUSTAIN", 0.0f }, { "RELEASE", 0.3f }, { "CHORUS", 0.5f }, { "DELAY", 0.3f }, { "REVERB", 0.25f } }); break;
            case 36: apply({ { "FM_DEEP", 0.2f }, { "FM_RATIO", 7.0f }, { "DECAY", 1.2f }, { "SUSTAIN", 0.0f }, { "RELEASE", 1.0f }, { "REVERB", 0.4f } }); break;
            case 37: apply({ { "SHAPE_A", 3.0f }, { "FM_DEEP", 0.35f }, { "FM_RATIO", 5.5f }, { "DECAY", 0.45f }, { "SUSTAIN", 0.0f }, { "RELEASE", 0.4f }, { "REVERB", 0.2f } }); break;
            case 38: apply({ { "SHAPE_A", 1.0f }, { "SHAPE_B", 2.0f }, { "OSC_MIX", 0.4f }, { "CUTOFF", 2200.0f }, { "FENV", 0.35f }, { "DECAY", 0.8f }, { "SUSTAIN", 0.3f }, { "CHORUS", 0.9f }, { "REVERB", 0.3f } }); break;
            case 39: apply({ { "SHAPE_A", 1.0f }, { "SHAPE_B", 3.0f }, { "OSC_MIX", 0.4f }, { "CUTOFF", 700.0f }, { "UNISON", 0.6f }, { "LFO", 0.2f }, { "LFO_RATE", 0.15f }, { "ATTACK", 1.2f }, { "RELEASE", 3.0f }, { "REVERB", 0.5f } }); break;
            case 40: apply({ { "SHAPE_A", 1.0f }, { "UNISON", 0.5f }, { "FILTER_TYPE", 1.0f }, { "CUTOFF", 900.0f }, { "RESONANCE", 0.7f }, { "MOVEMENT", 0.3f }, { "ATTACK", 0.5f }, { "RELEASE", 1.5f }, { "CHORUS", 1.0f }, { "REVERB", 0.45f } }); break;
            case 41: apply({ { "SHAPE_A", 4.0f }, { "SHAPE_B", 4.0f }, { "OSC_MIX", 0.5f }, { "MOVEMENT", 0.5f }, { "OSC_C", 0.5f }, { "DETUNE", 19.0f }, { "ATTACK", 0.8f }, { "RELEASE", 4.0f }, { "CHORUS", 0.8f }, { "DELAY", 0.4f }, { "REVERB", 0.7f } }); break;
            case 42: apply({ { "SHAPE_A", 1.0f }, { "NOISE", 0.5f }, { "UNISON", 1.0f }, { "FILTER_TYPE", 2.0f }, { "CUTOFF", 300.0f }, { "FENV", 0.7f }, { "ATTACK", 2.0f }, { "DECAY", 3.0f }, { "RELEASE", 1.0f }, { "REVERB", 0.4f } }); break;
            case 43: apply({ { "FM_DEEP", 0.5f }, { "FM_RATIO", 0.5f }, { "LFO", 1.0f }, { "LFO_RATE", 6.0f }, { "CUTOFF", 1500.0f }, { "RESONANCE", 0.8f }, { "DELAY", 0.5f }, { "REVERB", 0.3f } }); break;
            case 44: apply({ { "NOISE", 1.0f }, { "FILTER_TYPE", 2.0f }, { "CUTOFF", 5000.0f }, { "LFO", 0.15f }, { "LFO_RATE", 0.3f }, { "ATTACK", 1.0f }, { "RELEASE", 2.0f }, { "REVERB", 0.5f } }); break;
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

void LOLAudioProcessorEditor::shapePreset(int presetIndex)
{
    switch (presetIndex)
    {
        case 2:
            setParameter("FM_DEEP", 0.22f);
            setParameter("FM_RATIO", 5.0f);
            setParameter("DECAY", 1.8f);
            setParameter("SUSTAIN", 0.0f);
            setParameter("RELEASE", 1.6f);
            setParameter("CHORUS", 0.5f);
            setParameter("REVERB", 0.45f);
            break;
        case 3:
            setParameter("SHAPE_A", 2.0f);
            setParameter("SHAPE_B", 1.0f);
            setParameter("OSC_MIX", 0.5f);
            setParameter("CUTOFF", 2600.0f);
            setParameter("RESONANCE", 0.35f);
            setParameter("ATTACK", 0.04f);
            setParameter("DELAY", 0.3f);
            break;
        case 4:
            setParameter("ATTACK", 1.2f);
            setParameter("RELEASE", 3.5f);
            setParameter("CHORUS", 0.9f);
            setParameter("REVERB", 0.6f);
            setParameter("CUTOFF", 1800.0f);
            break;
        case 5:
            setParameter("CUTOFF", 15000.0f);
            setParameter("OSC_C", 0.5f);
            setParameter("DETUNE", 12.0f);
            setParameter("CHORUS", 0.5f);
            setParameter("REVERB", 0.3f);
            break;
        case 9:
            setParameter("ATTACK", 0.09f);
            setParameter("CUTOFF", 700.0f);
            setParameter("FENV", 0.75f);
            setParameter("DECAY", 0.5f);
            setParameter("DRIVE", 0.25f);
            setParameter("DETUNE", 7.0f);
            setParameter("OSC_C", 0.25f);
            break;
        case 12:
            setParameter("SHAPE_B", 3.0f);
            setParameter("OSC_MIX", 0.3f);
            setParameter("CUTOFF", 3200.0f);
            setParameter("DRIVE", 0.12f);
            setParameter("FENV", 0.3f);
            break;
        case 14:
            setParameter("UNISON", 0.0f);
            setParameter("REVERB", 0.0f);
            setParameter("DECAY", 0.12f);
            setParameter("SUSTAIN", 0.6f);
            setParameter("DELAY", 0.15f);
            setParameter("CUTOFF", 9000.0f);
            break;
        case 16:
            setParameter("SHAPE_A", 3.0f);
            setParameter("OSC_C", 0.4f);
            setParameter("DETUNE", 19.0f);
            setParameter("LFO", 0.45f);
            setParameter("LFO_RATE", 0.12f);
            break;
        case 18:
            setParameter("SHAPE_A", 2.0f);
            setParameter("OSC_C", 0.6f);
            setParameter("DETUNE", 12.0f);
            setParameter("ATTACK", 0.004f);
            setParameter("SUSTAIN", 1.0f);
            setParameter("CUTOFF", 6000.0f);
            setParameter("REVERB", 0.2f);
            break;
        case 19:
            setParameter("SHAPE_A", 0.0f);
            setParameter("FM_DEEP", 0.4f);
            setParameter("FM_RATIO", 4.0f);
            setParameter("DECAY", 0.18f);
            setParameter("RELEASE", 0.15f);
            setParameter("CUTOFF", 5000.0f);
            setParameter("REVERB", 0.1f);
            break;
        case 20:
            setParameter("SHAPE_A", 1.0f);
            setParameter("SHAPE_B", 1.0f);
            setParameter("ATTACK", 0.35f);
            setParameter("CUTOFF", 7000.0f);
            setParameter("FENV", 0.2f);
            setParameter("OSC_C", 0.4f);
            setParameter("DETUNE", -12.0f);
            break;
        case 31:
            setParameter("DELAY", 0.3f);
            setParameter("FENV", 0.35f);
            setParameter("DECAY", 0.25f);
            setParameter("SUSTAIN", 0.5f);
            setParameter("CUTOFF", 2500.0f);
            break;
        case 32:
            setParameter("SHAPE_A", 3.0f);
            setParameter("SHAPE_B", 2.0f);
            setParameter("OSC_MIX", 0.5f);
            setParameter("CHORUS", 0.8f);
            setParameter("MOVEMENT", 0.5f);
            setParameter("CUTOFF", 3000.0f);
            setParameter("ATTACK", 0.03f);
            break;
        case 34:
            setParameter("SHAPE_A", 0.0f);
            setParameter("CUTOFF", 9000.0f);
            setParameter("ATTACK", 0.12f);
            setParameter("NOISE", 0.08f);
            setParameter("LFO", 0.08f);
            setParameter("LFO_RATE", 5.5f);
            break;
        case 36:
            setParameter("SHAPE_A", 0.0f);
            setParameter("FM_RATIO", 9.0f);
            setParameter("FM_DEEP", 0.18f);
            setParameter("DECAY", 0.8f);
            setParameter("DELAY", 0.45f);
            setParameter("REVERB", 0.5f);
            break;
        case 37:
            setParameter("SHAPE_A", 0.0f);
            setParameter("FM_DEEP", 0.5f);
            setParameter("FM_RATIO", 2.5f);
            setParameter("DECAY", 0.25f);
            setParameter("RELEASE", 0.2f);
            setParameter("REVERB", 0.08f);
            setParameter("CUTOFF", 3000.0f);
            break;
        case 39:
            setParameter("CUTOFF", 450.0f);
            setParameter("RESONANCE", 0.35f);
            setParameter("DRIVE", 0.2f);
            setParameter("SUB", 0.4f);
            break;
        case 40:
            setParameter("SHAPE_A", 2.0f);
            setParameter("SHAPE_B", 1.0f);
            setParameter("OSC_MIX", 0.5f);
            setParameter("CUTOFF", 1300.0f);
            setParameter("LFO", 0.12f);
            setParameter("LFO_RATE", 4.5f);
            setParameter("NOISE", 0.06f);
            break;
        default:
            break;
    }
}

void LOLAudioProcessorEditor::generate(int type)
{
    audioProcessor.clearMutateHistory();
    batching = true;
    audioProcessor.randomize([this](const char* id, float value) { setParameter(id, value); });
    markCustom();
    auto& random = juce::Random::getSystemRandom();
    if (audioProcessor.hasSample())
    {
        setParameter("SMP_LEVEL", 0.4f + random.nextFloat() * 0.5f);
        setParameter("SMP_START", random.nextInt(3) == 0 ? random.nextFloat() * 0.5f : 0.0f);
        setParameter("SMP_REVERSE", random.nextInt(4) == 0 ? 1.0f : 0.0f);
    }
    // Most "Random" sounds start from one of the styles; the rest are completely free.
    if (type == 0 && random.nextInt(3) != 0)
        type = 1 + random.nextInt(8);

    if (type == 0)
    {
        // A high-pass or band-pass with a very high cutoff can be almost silent.
        if (valueAfterBatch("FILTER_TYPE") > 0.5f)
            setParameter("CUTOFF", 300.0f + random.nextFloat() * 1700.0f);
        commitBatch();
        return;
    }

    auto set = [this, &random](const char* id, float low, float high)
    { setParameter(id, low + random.nextFloat() * (high - low)); };
    auto pick = [this, &random](const char* id, int first, int count)
    { setParameter(id, (float)(first + random.nextInt(count))); };

    // Start from a clean, safe base, then give each type its own character.
    for (auto* id : { "NOISE", "PITCH_ENV", "FILTER_TYPE", "FM_DEEP", "FOLD", "LFO", "OSC_C",
                      "UNISON", "CHORUS", "DELAY", "FENV", "DRIVE" })
        setParameter(id, 0.0f);

    switch (type)
    {
        case 1: // Bass
            pick("SHAPE_A", 1, 3); set("SUB", 0.4f, 0.75f); set("CUTOFF", 300.0f, 1500.0f);
            set("FENV", 0.1f, 0.6f); set("DRIVE", 0.0f, 0.35f); set("ATTACK", 0.002f, 0.02f);
            set("SUSTAIN", 0.3f, 0.9f); set("RELEASE", 0.08f, 0.25f); set("REVERB", 0.0f, 0.06f);
            break;
        case 2: // Dubstep
            pick("SHAPE_A", 1, 2); set("SUB", 0.4f, 0.7f); set("CUTOFF", 400.0f, 1600.0f);
            set("RESONANCE", 0.4f, 0.85f); set("LFO", 0.6f, 1.0f); set("FM_DEEP", 0.2f, 0.8f);
            pick("FM_RATIO", 1, 3); set("FOLD", 0.2f, 0.7f); set("DRIVE", 0.2f, 0.5f);
            set("ATTACK", 0.002f, 0.01f); set("SUSTAIN", 0.9f, 1.0f); set("RELEASE", 0.08f, 0.2f);
            set("REVERB", 0.0f, 0.08f);
            // Speeds in time with 140 BPM
            { const float speeds[] = { 2.33f, 4.67f, 7.0f, 9.33f };
              setParameter("LFO_RATE", speeds[random.nextInt(4)]); }
            break;
        case 3: // Lead
            pick("SHAPE_A", 1, 2); set("CUTOFF", 3000.0f, 12000.0f); set("UNISON", 0.0f, 0.7f);
            set("DRIVE", 0.0f, 0.3f); set("ATTACK", 0.003f, 0.05f); set("SUSTAIN", 0.6f, 0.95f);
            set("RELEASE", 0.1f, 0.4f); set("DELAY", 0.1f, 0.4f);
            break;
        case 4: // Pad
            set("CUTOFF", 900.0f, 7000.0f); set("UNISON", 0.4f, 1.0f); set("ATTACK", 0.4f, 1.5f);
            set("SUSTAIN", 0.7f, 0.95f); set("RELEASE", 1.5f, 4.0f); set("CHORUS", 0.3f, 1.0f);
            set("REVERB", 0.3f, 0.6f);
            break;
        case 5: // Pluck
            set("CUTOFF", 400.0f, 1800.0f); set("FENV", 0.45f, 0.8f); set("DECAY", 0.2f, 0.7f);
            set("SUSTAIN", 0.0f, 0.1f); set("RELEASE", 0.15f, 0.5f); set("DELAY", 0.0f, 0.35f);
            break;
        case 6: // Keys
            set("CUTOFF", 4000.0f, 14000.0f); set("FM_DEEP", 0.1f, 0.35f); pick("FM_RATIO", 1, 4);
            set("DECAY", 0.6f, 1.8f); set("SUSTAIN", 0.1f, 0.4f); set("RELEASE", 0.25f, 0.9f);
            set("CHORUS", 0.0f, 0.7f);
            break;
        case 8: // Synth: bright, wide, polyphonic
            setParameter("SHAPE_A", 1.0f); set("CUTOFF", 3500.0f, 10000.0f); set("UNISON", 0.55f, 0.95f);
            set("ATTACK", 0.004f, 0.03f); set("DECAY", 0.4f, 1.2f); set("SUSTAIN", 0.6f, 0.85f);
            set("RELEASE", 0.25f, 0.7f); set("CHORUS", 0.2f, 0.6f); set("DELAY", 0.1f, 0.35f);
            set("REVERB", 0.12f, 0.35f);
            break;
        case 7: // FX
            set("NOISE", 0.0f, 0.6f); set("FM_DEEP", 0.3f, 0.9f); set("FM_RATIO", 0.5f, 14.0f);
            pick("FILTER_TYPE", 0, 3); set("CUTOFF", 600.0f, 6000.0f); set("LFO", 0.4f, 1.0f);
            set("LFO_RATE", 0.1f, 12.0f); set("PITCH_ENV", 0.0f, 0.8f); set("DELAY", 0.2f, 0.6f);
            set("REVERB", 0.2f, 0.6f);
            break;
    }

    // Each type has several styles, so two results of one type can differ a lot.
    const int style = random.nextInt(6);
    switch (type)
    {
        case 1: // Bass: clean, reese, FM, acid
            if (style == 1) { set("MOVEMENT", 0.6f, 1.0f); set("UNISON", 0.2f, 0.5f); pick("SHAPE_B", 1, 2); set("OSC_MIX", 0.35f, 0.6f); }
            if (style == 2) { set("FM_DEEP", 0.35f, 0.85f); setParameter("FM_RATIO", random.nextBool() ? 0.5f : (float)(1 + random.nextInt(3))); }
            if (style == 3) { set("RESONANCE", 0.6f, 0.85f); set("FENV", 0.6f, 0.9f); set("CUTOFF", 200.0f, 600.0f); set("SUSTAIN", 0.2f, 0.5f); }
            break;
        case 2: // Dubstep: low-pass wobble, vowel, folded, noisy
            if (style == 1) { setParameter("FILTER_TYPE", 1.0f); set("CUTOFF", 500.0f, 2200.0f); }
            if (style == 2) { set("FOLD", 0.6f, 0.95f); pick("FM_RATIO", 3, 5); }
            if (style == 3) { set("NOISE", 0.08f, 0.25f); set("UNISON", 0.3f, 0.8f); }
            break;
        case 3: // Lead: classic, chip, supersaw, FM
            if (style == 1) { setParameter("SHAPE_A", 2.0f); setParameter("UNISON", 0.0f); set("MOVEMENT", 0.4f, 0.8f); }
            if (style == 2) { setParameter("SHAPE_A", 1.0f); set("UNISON", 0.75f, 1.0f); set("CHORUS", 0.3f, 0.8f); }
            if (style == 3) { set("FM_DEEP", 0.2f, 0.6f); pick("FM_RATIO", 2, 5); set("PITCH_ENV", 0.0f, 0.15f); }
            break;
        case 4: // Pad: warm, airy, moving, shimmer
            pick("SHAPE_A", 0, 5);
            if (style == 1) { set("NOISE", 0.08f, 0.22f); set("CUTOFF", 5000.0f, 11000.0f); }
            if (style == 2) { set("LFO", 0.2f, 0.5f); set("LFO_RATE", 0.1f, 0.8f); set("RESONANCE", 0.2f, 0.55f); }
            if (style == 3) { set("OSC_C", 0.35f, 0.7f); setParameter("DETUNE", random.nextBool() ? 12.0f : 19.0f); set("DELAY", 0.2f, 0.45f); }
            break;
        case 5: // Pluck: filter, mallet, zap, echo
            pick("SHAPE_A", 1, 4);
            if (style == 1) { set("FM_DEEP", 0.2f, 0.55f); pick("FM_RATIO", 2, 6); set("CUTOFF", 3000.0f, 9000.0f); }
            if (style == 2) { set("PITCH_ENV", 0.15f, 0.5f); set("DECAY", 0.1f, 0.35f); }
            if (style == 3) { set("DELAY", 0.3f, 0.6f); set("REVERB", 0.25f, 0.5f); set("UNISON", 0.3f, 0.8f); }
            break;
        case 6: // Keys: electric piano, organ, bell, lo-fi
            if (style == 1) { setParameter("FM_DEEP", 0.0f); setParameter("SHAPE_A", 0.0f); set("SUB", 0.3f, 0.6f); set("SUSTAIN", 0.8f, 1.0f); }
            if (style == 2) { setParameter("FM_RATIO", random.nextBool() ? 3.5f : 7.0f); set("DECAY", 1.8f, 3.0f); set("RELEASE", 1.0f, 2.5f); set("REVERB", 0.25f, 0.5f); }
            if (style == 3) { set("CUTOFF", 1200.0f, 3000.0f); set("NOISE", 0.02f, 0.08f); set("DRIVE", 0.1f, 0.3f); }
            break;
        case 8: // Synth: brass, 80s poly, trance stab, screamer (others: supersaw)
            if (style == 1) { set("CUTOFF", 500.0f, 1200.0f); set("FENV", 0.5f, 0.75f); set("ATTACK", 0.04f, 0.12f); setParameter("DELAY", 0.0f); }
            if (style == 2) { setParameter("SHAPE_A", 2.0f); setParameter("SHAPE_B", 1.0f); set("OSC_MIX", 0.35f, 0.55f); set("MOVEMENT", 0.5f, 0.85f); set("CHORUS", 0.6f, 0.95f); }
            if (style == 3) { set("CUTOFF", 800.0f, 2000.0f); set("FENV", 0.55f, 0.8f); set("DECAY", 0.2f, 0.4f); set("SUSTAIN", 0.1f, 0.3f); set("DELAY", 0.3f, 0.5f); }
            if (style == 4) { set("RESONANCE", 0.45f, 0.7f); set("DRIVE", 0.2f, 0.45f); set("FOLD", 0.15f, 0.4f); set("CUTOFF", 1800.0f, 4500.0f); set("UNISON", 0.2f, 0.45f); }
            if (style == 5) { set("OSC_C", 0.35f, 0.6f); setParameter("DETUNE", 12.0f); set("REVERB", 0.3f, 0.5f); }
            break;
        default:
            break;
    }

    // Styles 4 and 5: two more characters for every type.
    auto lfo2 = [this, &set](int target, float depthLow, float depthHigh, float rateLow, float rateHigh)
    {
        setParameter("LFO2_TARGET", (float)target);   // 0 pitch, 1 volume, 2 fold, 3 mix
        set("LFO2_DEPTH", depthLow, depthHigh);
        set("LFO2_RATE", rateLow, rateHigh);
    };
    const bool four = style == 4, five = style == 5;
    switch (type)
    {
        case 1: // Bass: hollow, growl
            if (four) { setParameter("SHAPE_A", 2.0f); setParameter("SHAPE_B", 0.0f); set("OSC_MIX", 0.3f, 0.55f); set("CUTOFF", 500.0f, 1100.0f); }
            if (five) { set("FOLD", 0.25f, 0.55f); lfo2(3, 0.4f, 0.8f, 2.0f, 6.0f); }
            break;
        case 2: // Dubstep: talking, screech
            if (four) { setParameter("FILTER_TYPE", 1.0f); set("CUTOFF", 700.0f, 1800.0f); lfo2(2, 0.3f, 0.7f, 2.0f, 9.0f); }
            if (five) { set("OSC_C", 0.3f, 0.6f); setParameter("DETUNE", 12.0f); set("CUTOFF", 1500.0f, 4000.0f); pick("FM_RATIO", 2, 5); }
            break;
        case 3: // Lead: vocal vibrato, fifths
            if (four) { pick("SHAPE_A", 2, 3); lfo2(0, 0.1f, 0.25f, 4.5f, 6.5f); set("CUTOFF", 2000.0f, 5000.0f); }
            if (five) { set("OSC_C", 0.4f, 0.65f); setParameter("DETUNE", 7.0f); }
            break;
        case 4: // Pad: evolving, glass
            if (four) { lfo2(3, 0.5f, 1.0f, 0.1f, 0.6f); set("MOVEMENT", 0.4f, 0.8f); }
            if (five) { setParameter("SHAPE_A", 0.0f); set("FM_DEEP", 0.15f, 0.4f); setParameter("FM_RATIO", 3.5f); set("CUTOFF", 6000.0f, 12000.0f); }
            break;
        case 5: // Pluck: hollow, wooden
            if (four) { setParameter("FILTER_TYPE", 1.0f); set("CUTOFF", 700.0f, 2500.0f); set("RESONANCE", 0.3f, 0.6f); }
            if (five) { setParameter("SHAPE_A", 3.0f); set("FOLD", 0.2f, 0.5f); set("DECAY", 0.08f, 0.25f); set("CUTOFF", 1500.0f, 4000.0f); }
            break;
        case 6: // Keys: tremolo, clav
            if (four) { lfo2(1, 0.3f, 0.65f, 3.5f, 6.5f); }
            if (five) { setParameter("SHAPE_A", 2.0f); setParameter("FM_DEEP", 0.0f); set("FENV", 0.4f, 0.7f); set("DECAY", 0.25f, 0.6f); }
            break;
        case 7: // FX: siren, stutter
            if (four) { lfo2(0, 0.8f, 1.0f, 0.2f, 3.0f); set("SUSTAIN", 0.7f, 1.0f); }
            if (five) { lfo2(1, 0.8f, 1.0f, 6.0f, 12.0f); set("SUSTAIN", 0.7f, 1.0f); }
            break;
        default:
            break;
    }

    commitBatch();
}


void LOLAudioProcessorEditor::drawWaveform(juce::Graphics& g)
{
    const juce::Graphics::ScopedSaveState saved(g);
    const juce::Rectangle<float> screen(28.0f, 74.0f, 1044.0f, 232.0f);
    juce::Path frame;
    frame.addRoundedRectangle(screen, 22.0f);
    g.reduceClipRegion(frame);

    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff0b0b14), 0.0f, screen.getY(),
                                           juce::Colour(0xff1d1638), 0.0f, screen.getBottom(), false));
    g.fillRect(screen);

    // Soft light behind the wave that follows the volume.
    g.setGradientFill(juce::ColourGradient(violet.withAlpha(0.10f + 0.25f * glow), 550.0f, 250.0f,
                                           violet.withAlpha(0.0f), 550.0f, 60.0f, true));
    g.fillRect(screen);

    auto build = [](const std::array<float, 160>& values, float left, float width, float base, float height)
    {
        juce::Path path;
        path.startNewSubPath(left, base - values[0] * height);
        for (int i = 1; i < 159; ++i)   // curves through the midpoints: no sharp corners
        {
            const float x = left + width * (float)i / 159.0f, next = left + width * (float)(i + 1) / 159.0f;
            const float y = base - values[(size_t)i] * height, nextY = base - values[(size_t)i + 1] * height;
            path.quadraticTo(x, y, 0.5f * (x + next), 0.5f * (y + nextY));
        }
        path.lineTo(left + width, base - values[159] * height);
        return path;
    };

    // Older snapshots recede into the distance.
    for (int layer = (int)history.size() - 1; layer > 0; layer -= 2)
    {
        const float depth = (float)layer / 18.0f;
        const float left = 50.0f + depth * 165.0f, width = 1000.0f - depth * 330.0f;
        auto gradient = brand(left, left + width);
        gradient.multiplyOpacity((1.0f - depth) * 0.6f);
        g.setGradientFill(gradient);
        g.strokePath(build(history[(size_t)layer], left, width, 252.0f - depth * 130.0f,
                           44.0f * (1.0f - depth * 0.5f)),
                     juce::PathStrokeType(2.0f));
    }

    const auto front = build(shownLine, 50.0f, 1000.0f, 252.0f, 46.0f);

    auto fill = front;
    fill.lineTo(1050.0f, screen.getBottom());
    fill.lineTo(50.0f, screen.getBottom());
    fill.closeSubPath();
    g.setGradientFill(juce::ColourGradient(violet.withAlpha(0.35f), 0.0f, 215.0f,
                                           violet.withAlpha(0.0f), 0.0f, screen.getBottom(), false));
    g.fillPath(fill);

    // Neon glow: wide faint strokes under a thin bright one.
    for (const auto& pass : { std::pair<float, float> { 9.0f, 0.14f },
                              { 5.0f, 0.35f }, { 2.6f, 1.0f } })
    {
        auto gradient = brand(50.0f, 1050.0f);
        gradient.multiplyOpacity(pass.second * (pass.first < 3.0f ? 1.0f : 0.7f + 0.3f * glow));
        g.setGradientFill(gradient);
        g.strokePath(front, juce::PathStrokeType(pass.first * 1.4f, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
    }
    g.setColour(juce::Colours::white.withAlpha(0.55f));
    g.strokePath(front, juce::PathStrokeType(1.6f));
}

void LOLAudioProcessorEditor::drawBackdrop(juce::Graphics& g)
{
    g.fillAll(page_);
    g.addTransform(juce::AffineTransform::scale(uiScale));

    // Soft colour spots behind the panels, so the glass has something to show.
    auto spot = [&g](float x, float y, float radius, juce::Colour colour)
    {
        g.setGradientFill(juce::ColourGradient(colour.withAlpha(0.38f), x, y,
                                               colour.withAlpha(0.0f), x + radius, y, true));
        g.fillEllipse(x - radius, y - radius, radius * 2.0f, radius * 2.0f);
    };
    spot(120.0f, 380.0f, 320.0f, blue);
    spot(560.0f, 560.0f, 360.0f, violet);
    spot(1000.0f, 360.0f, 330.0f, pink);
    spot(760.0f, 20.0f, 260.0f, violet);
    spot(180.0f, 670.0f, 240.0f, pink);

    g.setColour(ink);
    g.setFont(juce::Font(juce::FontOptions(38.0f, juce::Font::bold)));
    g.drawText("lol.", 28, 14, 80, 46, juce::Justification::centredLeft);

    auto panel = [&g](int x, int y, int w, int h, const char* title)
    {
        const juce::Rectangle<float> area((float)x, (float)y, (float)w, (float)h);
        const float corner = 22.0f;

        juce::Path shape;
        shape.addRoundedRectangle(area, corner);
        juce::DropShadow(ink.withAlpha(0.08f), 14, { 0, 4 }).drawForPath(g, shape);

        // Frosted body: more opaque at the top left, clearer at the bottom right.
        g.setGradientFill(juce::ColourGradient(card.withAlpha(0.72f), area.getTopLeft(),
                                               card.withAlpha(0.38f), area.getBottomRight(), false));
        g.fillPath(shape);

        // Bright rim that catches the light.
        g.setGradientFill(juce::ColourGradient(card, area.getTopLeft(),
                                               card.withAlpha(0.35f), area.getBottomRight(), false));
        g.drawRoundedRectangle(area.reduced(1.0f), corner - 1.0f, 2.0f);

        g.setColour(ink);
        g.setFont(juce::Font(juce::FontOptions(18.0f, juce::Font::bold)));
        g.drawText(juce::String::fromUTF8(title), x + 18, y + 10, w - 36, 22,
                   juce::Justification::centredLeft);
    };

    panel(574, 16, 212, 44, "");
    panel(28, 564, 1044, 120, "");

    if (page == 0)
    {
        panel(28, 322, 336, 226, "Timbre");
        panel(382, 322, 336, 226, "Filter");
        panel(736, 322, 336, 226, "Shape");
        g.setColour(muted);
        g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
        g.drawText("Mix / Movement", 228, 332, 118, 22, juce::Justification::centredRight);
        g.drawText("Cutoff / Reso", 582, 332, 118, 22, juce::Justification::centredRight);
        g.drawText("ADSR", 936, 332, 118, 22, juce::Justification::centredRight);
    }
    else if (page == 1)
    {
        panel(28, 322, 330, 226, "Filter LFO");
        panel(376, 322, 312, 226, "LFO 2");
        panel(706, 322, 366, 226, "Motion");
    }
    else if (page == 3)
    {
        panel(28, 322, 1044, 226, "Your Sound");
    }
    else
    {
        panel(28, 322, 360, 226, "Distortion");
        panel(406, 322, 306, 226, "Harmonics");
        panel(730, 322, 342, 226, "Space");
    }
}

void LOLAudioProcessorEditor::paint(juce::Graphics& g)
{
    const float pixels = g.getInternalContext().getPhysicalPixelScaleFactor();
    const int width = juce::roundToInt((float)getWidth() * pixels);
    const int height = juce::roundToInt((float)getHeight() * pixels);

    if (backdrop.getWidth() != width || backdrop.getHeight() != height || backdropPage != page)
    {
        backdrop = juce::Image(juce::Image::RGB, juce::jmax(1, width), juce::jmax(1, height), true);
        juce::Graphics cached(backdrop);
        cached.addTransform(juce::AffineTransform::scale(pixels));
        drawBackdrop(cached);
        backdropPage = page;
    }
    g.drawImage(backdrop, getLocalBounds().toFloat());

    g.addTransform(juce::AffineTransform::scale(uiScale));
    drawWaveform(g);

    if (page == 1)
    {
        juce::Path sine;
        const float cycles = 1.0f + audioProcessor.effectiveLfoRate.load() * 0.5f;
        for (int x = 0; x <= 286; ++x)
        {
            const float y = 388.0f - 22.0f * std::sin(juce::MathConstants<float>::twoPi
                                                      * (cycles * (float)x / 286.0f + lfoPhase));
            if (x == 0) sine.startNewSubPath(50.0f, y);
            else        sine.lineTo(50.0f + (float)x, y);
        }
        g.setGradientFill(brand(50.0f, 336.0f));
        g.strokePath(sine, juce::PathStrokeType(5.5f));
    }
}

void LOLAudioProcessorEditor::resized()
{
    uiScale = (float)getWidth() / 1100.0f;
    audioProcessor.parameters.state.setProperty("uiScale", uiScale, nullptr);
    for (auto* child : getChildren())
        if (child != saveWindow.get() && dynamic_cast<juce::ResizableCornerComponent*>(child) == nullptr)
            child->setTransform(juce::AffineTransform::scale(uiScale));
    repaint();

    previousButton.setBounds(120, 20, 40, 40);
    presetBox.setBounds(168, 20, 240, 40);
    nextButton.setBounds(416, 20, 40, 40);
    saveButton.setBounds(464, 22, 68, 36);
    for (int i = 0; i < 3; ++i)
    {
        filterButtons[(size_t)i].setBounds(400 + i * 102, 504, 96, 30);
    }
    for (int i = 0; i < 4; ++i)
        tabs[(size_t)i].setBounds(579 + i * 68, 22, 66, 32);
    tabs[3].setVisible(false);   // the Sample page is switched off
    undoButton.setBounds(790, 22, 48, 36);
    mutateButton.setBounds(842, 18, 72, 40);
    loadButton.setBounds(100, 390, 180, 42);
    sampleName.setBounds(50, 440, 280, 24);
    reverseButton.setBounds(880, 410, 120, 36);
    loopButton.setBounds(880, 460, 120, 36);
    syncButton.setBounds(258, 332, 90, 28);
    lfo2Target.setBounds(447, 370, 170, 30);
    generateButton.setBounds(920, 18, 112, 40);
    typeButton.setBounds(1036, 18, 38, 40);
    shapeA.setBounds(46, 90, 116, 30);
    shapeB.setBounds(170, 90, 116, 30);
    timbreGraph.setBounds(40, 354, 312, 112);
    filterGraph.setBounds(394, 354, 312, 142);
    envelopeGraph.setBounds(748, 354, 312, 182);
    for (int i = 0; i < 4; ++i)
    {
        macros[(size_t)i].setBounds(110 + i * 253, 570, 120, 90);
        macroLabels[(size_t)i].setBounds(110 + i * 253, 660, 120, 18);
    }
}
