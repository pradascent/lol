juce::File presetFolder()
{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("LOL").getChildFile("Presets");
}

struct Category { const char* name; std::initializer_list<int> presets; };
const Category categories[] = {
        { "Digital Plucks", { 73, 74, 75, 76, 77, 78, 79, 80 } },
        { "Rage (F1lthy style)", { 65, 66, 67, 68, 69, 70, 71, 72 } },
        { "Bounce (Pierre style)", { 57, 58, 59, 60, 61, 62, 63, 64 } },
        { "New", { 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56 } },
        { "Bass", { 6, 7, 8, 10, 13, 21, 24, 25, 26, 27, 28, 29, 30 } },
        { "Lead", { 3, 5, 9, 14, 31, 32, 33, 34 } },
        { "Keys & Pluck", { 0, 1, 2, 11, 12, 15, 18, 19, 35, 36, 37, 38 } },
        { "Pad", { 4, 16, 20, 39, 40, 41 } },
        { "FX", { 17, 22, 23, 42, 43, 44 } } };
const char* const presetNames[] = {
    "Init", "Soft Pluck", "Glass Keys", "Warm Lead", "Dream Pad", "Wide Supersaw", "Clean Sub",
    "Acid Bass", "Wobble", "Synth Brass", "808", "FM Bell", "E-Piano", "FM Metal Bass",
    "Chip Lead", "Phone Keys", "Air Pad", "Laser", "Organ", "Marimba", "Strings", "Reese Bass",
    "Wind", "Alien", "Dub Wobble", "Growl", "Screech",
    "Neuro Bass", "Yoi Bass", "Donk", "House Bass", "Hyper Saw", "Retro Lead", "Scream Lead", "Whistle", "Future Pluck", "Music Box", "Kalimba", "Synthwave Keys", "Dark Pad", "Choir", "Shimmer", "Riser", "UFO", "Rain",
    "Neon Supersaw", "OTT Pluck", "Morph Pad", "Crush Lead", "Screamer", "Wide Brass", "Fat Reese", "Acid 24", "OTT Wobble", "Fold Growl", "Morph Keys", "Super Stab",
    "Bounce Lead", "Game Pluck", "Dream Bells", "Detuned Flute", "Space Pad", "Candy Keys", "Whine Lead", "Bounce 808",
    "Rage Lead", "Dark Stab", "Crushed Square", "Vamp Organ", "Siren Lead", "Ice Bells", "Hard Pad", "Blown 808",
    "Glass Drop", "Bubble Keys", "Neon Mallet", "Prism Pluck", "Soft Digital", "Arcade Drop",
    "Crystal Bells", "Candy Pluck" };
static_assert(std::size(presetNames) == 81);
void LOLAudioProcessorEditor::showPresetName(int id)
{
    shownPresetId=id;
    for(const auto& item:presetItems)
        if(item.id==id){presetTitle.setButtonText(item.name);return;}
    presetTitle.setButtonText("Custom");
}

void LOLAudioProcessorEditor::markCustom()
{
    showPresetName(0);
    audioProcessor.parameters.state.setProperty("presetIndex", -1, nullptr);
    audioProcessor.parameters.state.setProperty("userPreset", "", nullptr);
}

void LOLAudioProcessorEditor::initSound()
{
    // One dry sine, open filter, full sustain. Use the same parameter
    // gestures and lock handling as the existing preset loader.
    batching=true;
    for(auto* base:audioProcessor.getParameters())
        if(auto* p=dynamic_cast<juce::RangedAudioParameter*>(base))
            setParameter(p->getParameterID().toRawUTF8(),p->convertFrom0to1(p->getDefaultValue()));
    for(auto* id:{"SHAPE_A","OSC_MIX","OSC_B_LEVEL","FM","SUB","RESONANCE",
                  "FENV","MOVEMENT","DELAY","REVERB"})
        setParameter(id,0);
    setParameter("CUTOFF",18000);
    setParameter("ATTACK",.005f);
    setParameter("SUSTAIN",1);
    setParameter("RELEASE",.12f);
    commitBatch();
    markCustom();
    presetTitle.setButtonText("Init");
    updateControls();
    rebuild();
}

void LOLAudioProcessorEditor::refreshPresets()
{
    auto files=library.findChildFiles(juce::File::findFiles,false,"*.lolpreset");
    files.sort();
    // Existing user IDs are sorted file indices. If Save or Rescan moves a
    // row, keep its star with the same file. Leave legacy IDs untouched.
    if(!userPresets.isEmpty() && files!=userPresets)
    {
        auto fav=favourites();
        for(int i=fav.size();--i>=0;)
        {
            const int old=fav[i].getIntValue()-1000;
            if(old<0 || old>=userPresets.size())continue;
            const int moved=files.indexOf(userPresets[old]);
            if(moved<0)fav.remove(i);
            else fav.set(i,juce::String(1000+moved));
        }
        audioProcessor.parameters.state.setProperty("favoritePresets",fav.joinIntoString(";"),nullptr);
    }
    userPresets=std::move(files);
    presetItems.clear();
    for(int i=0;i<userPresets.size();++i)
        presetItems.push_back({1000+i,userPresets[i].getFileNameWithoutExtension()});
    // A project may refer to a factory sound or a missing user file. Neither
    // puts a placeholder in the catalogue nor changes the restored patch.
    const auto name=audioProcessor.parameters.state.getProperty("userPreset","").toString();
    int current=0;
    for(const auto& item:presetItems)if(item.name==name){current=item.id;break;}
    if(current!=shownPresetId || current!=0)showPresetName(current);
    updateNavigation();
}

void LOLAudioProcessorEditor::selectPreset(int id)
{
    if(waveEditor)toggleWaveEditor();
    if (id >= 1000 + userPresets.size()) return;
    if (id >= 1000)
    {
        const auto file = userPresets[id - 1000];
        auto xml = juce::XmlDocument::parse(file);
        if (xml != nullptr && xml->hasTagName(audioProcessor.parameters.state.getType()))
        {
            audioProcessor.clearMutateHistory();
            audioProcessor.restoreCustomWaves(juce::ValueTree::fromXml(*xml),true);
            graphKey=-1;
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
    else if (id > 0 && id <= (int)std::size(presetNames))
    {
        audioProcessor.clearMutateHistory();
        batching = true;
        loadPreset(id - 1);
        shapePreset(id - 1);
        commitBatch();
        audioProcessor.parameters.state.setProperty("presetIndex", id - 1, nullptr);
        audioProcessor.parameters.state.setProperty("userPreset", "", nullptr);
    }
    updateControls();
}

void LOLAudioProcessorEditor::savePreset()
{
    saveWindow = std::make_unique<juce::AlertWindow>(juce::String::fromUTF8("Save Sound"),
                                                     juce::String(), juce::MessageBoxIconType::NoIcon);
    saveWindow->addTextEditor("name", "My Sound");
    saveWindow->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    saveWindow->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    addAndMakeVisible(*saveWindow);
    keepHostKeys(*saveWindow);
    saveWindow->centreAroundComponent(this, saveWindow->getWidth(), saveWindow->getHeight());

    juce::Component::SafePointer<LOLAudioProcessorEditor> safe(this);
    saveWindow->enterModalState(true, juce::ModalCallbackFunction::create([safe](int result)
    {
        if (safe == nullptr || safe->saveWindow == nullptr)
            return;
        const auto name = juce::File::createLegalFileName(
            safe->saveWindow->getTextEditorContents("name").trim());
        safe->saveWindow.reset();
        if (result != 1 || name.isEmpty() || safe->library.createDirectory().failed())
            return;

        // Never overwrites: an existing name gets a number added.
        const auto file = safe->library.getNonexistentChildFile(name, ".lolpreset");
        if (auto xml = safe->audioProcessor.stateWithWaves().createXml())
            if (xml->writeTo(file))
            {
                safe->audioProcessor.parameters.state.setProperty("presetIndex", -1, nullptr);
                safe->audioProcessor.parameters.state.setProperty("userPreset",
                    file.getFileNameWithoutExtension(), nullptr);
                safe->refreshPresets();
                safe->updateControls();
                safe->rebuild();
            }
    }), false);
}
void LOLAudioProcessorEditor::resetOscillators()
{
    setParameter("PLUCK", 0.0f);
    setParameter("SHAPE_C", 4.0f);
    for (auto* osc : { "A", "B", "C" })
    {
        const auto prefix = juce::String("OSC_") + osc + "_";
        setParameter((prefix + "LEVEL").toRawUTF8(), *osc == 'C' ? 0.0f : 1.0f);
        for (auto* suffix : { "OCT", "SEMI", "FINE", "PHASE" })
            setParameter((prefix + suffix).toRawUTF8(), 0.0f);
    }
}

void LOLAudioProcessorEditor::loadPreset(int presetIndex)
{
    resetOscillators();
    // Legacy internal IDs can still be restored without adding browser rows.
    for(const auto& item:lol::details)setParameter(item.id,item.initial);
    for(size_t i=0;i<3;++i)
    {
        setParameter(lol::localIds[i],0.f);
        for(auto* id:lol::envelopeIds[i+1])
            if(auto* p=audioProcessor.parameters.getParameter(id))
                setParameter(id,p->convertFrom0to1(p->getDefaultValue()));
    }
    setParameter("MATCH_DB",0);
    setParameter("LFO2_DEPTH", 0.0f);
    setParameter("LFO2_TARGET", 0.0f);
    setParameter("LFO2_RATE", 5.0f);
    for (auto* id : { "MORPH", "SUPER", "DIST", "DIST_TYPE", "SLOPE", "OTT",
                      "MACRO_WOBBLE", "MACRO_DIRT", "MACRO_WIDTH", "MACRO_SPACE" })
        setParameter(id, 0.0f);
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
            case 45: apply({ { "SHAPE_A", 1.00f }, { "SHAPE_B", 1.00f }, { "OSC_MIX", 0.50f }, { "MOVEMENT", 0.60f }, { "UNISON", 0.90f }, { "SUPER", 0.75f }, { "CUTOFF", 9000.00f }, { "ATTACK", 0.01f }, { "RELEASE", 0.40f }, { "CHORUS", 0.30f }, { "DELAY", 0.20f }, { "REVERB", 0.25f }, { "OTT", 0.30f } }); break;   // Neon Supersaw
            case 46: apply({ { "SHAPE_A", 1.00f }, { "SUPER", 0.40f }, { "CUTOFF", 700.00f }, { "FENV", 0.75f }, { "DECAY", 0.30f }, { "SUSTAIN", 0.00f }, { "RELEASE", 0.30f }, { "OTT", 0.60f }, { "DELAY", 0.30f }, { "REVERB", 0.20f }, { "SLOPE", 1.00f } }); break;   // OTT Pluck
            case 47: apply({ { "SHAPE_A", 0.00f }, { "MORPH", 0.35f }, { "LFO2_TARGET", 4.00f }, { "LFO2_DEPTH", 0.55f }, { "LFO2_RATE", 0.20f }, { "UNISON", 0.60f }, { "CUTOFF", 5000.00f }, { "ATTACK", 0.90f }, { "RELEASE", 2.50f }, { "CHORUS", 0.60f }, { "REVERB", 0.45f } }); break;   // Morph Pad
            case 48: apply({ { "SHAPE_A", 2.00f }, { "DIST", 0.45f }, { "DIST_TYPE", 3.00f }, { "CUTOFF", 6000.00f }, { "SUSTAIN", 0.80f }, { "RELEASE", 0.15f }, { "DELAY", 0.30f }, { "REVERB", 0.12f } }); break;   // Crush Lead
            case 49: apply({ { "SHAPE_A", 1.00f }, { "SUPER", 0.30f }, { "CUTOFF", 2800.00f }, { "RESONANCE", 0.60f }, { "SLOPE", 1.00f }, { "DIST", 0.50f }, { "FOLD", 0.20f }, { "LFO2_TARGET", 0.00f }, { "LFO2_DEPTH", 0.12f }, { "LFO2_RATE", 5.50f }, { "DELAY", 0.25f } }); break;   // Screamer
            case 50: apply({ { "SHAPE_A", 1.00f }, { "SHAPE_B", 1.00f }, { "OSC_MIX", 0.50f }, { "MOVEMENT", 0.40f }, { "SUPER", 0.45f }, { "CUTOFF", 900.00f }, { "FENV", 0.65f }, { "ATTACK", 0.06f }, { "DECAY", 0.70f }, { "SUSTAIN", 0.70f }, { "RELEASE", 0.30f }, { "OTT", 0.25f }, { "REVERB", 0.20f } }); break;   // Wide Brass
            case 51: apply({ { "SHAPE_A", 1.00f }, { "SHAPE_B", 1.00f }, { "OSC_MIX", 0.50f }, { "MOVEMENT", 0.90f }, { "SUB", 0.50f }, { "UNISON", 0.35f }, { "CUTOFF", 800.00f }, { "SLOPE", 1.00f }, { "DIST", 0.20f }, { "OTT", 0.30f }, { "SUSTAIN", 0.90f }, { "RELEASE", 0.12f }, { "REVERB", 0.00f } }); break;   // Fat Reese
            case 52: apply({ { "SHAPE_A", 1.00f }, { "CUTOFF", 300.00f }, { "RESONANCE", 0.75f }, { "FENV", 0.85f }, { "SLOPE", 1.00f }, { "DECAY", 0.28f }, { "SUSTAIN", 0.20f }, { "RELEASE", 0.10f }, { "DIST", 0.35f }, { "REVERB", 0.03f } }); break;   // Acid 24
            case 53: apply({ { "SHAPE_A", 1.00f }, { "SHAPE_B", 2.00f }, { "OSC_MIX", 0.45f }, { "SUB", 0.60f }, { "CUTOFF", 500.00f }, { "RESONANCE", 0.55f }, { "LFO", 0.95f }, { "LFO_RATE", 4.67f }, { "SLOPE", 1.00f }, { "DIST", 0.25f }, { "OTT", 0.60f }, { "SUSTAIN", 1.00f }, { "RELEASE", 0.10f }, { "REVERB", 0.00f } }); break;   // OTT Wobble
            case 54: apply({ { "SHAPE_A", 1.00f }, { "SUB", 0.55f }, { "FM_DEEP", 0.35f }, { "CUTOFF", 800.00f }, { "RESONANCE", 0.55f }, { "LFO", 0.85f }, { "LFO_RATE", 4.67f }, { "LFO2_TARGET", 2.00f }, { "LFO2_DEPTH", 0.40f }, { "LFO2_RATE", 2.33f }, { "SLOPE", 1.00f }, { "OTT", 0.55f }, { "SUSTAIN", 1.00f }, { "RELEASE", 0.10f }, { "REVERB", 0.00f } }); break;   // Fold Growl
            case 55: apply({ { "SHAPE_A", 0.00f }, { "MORPH", 0.25f }, { "FM_DEEP", 0.20f }, { "FM_RATIO", 2.00f }, { "DECAY", 1.30f }, { "SUSTAIN", 0.20f }, { "RELEASE", 0.45f }, { "LFO2_TARGET", 1.00f }, { "LFO2_DEPTH", 0.30f }, { "LFO2_RATE", 4.50f }, { "CHORUS", 0.50f }, { "REVERB", 0.20f } }); break;   // Morph Keys
            case 56: apply({ { "SHAPE_A", 1.00f }, { "SUPER", 0.85f }, { "UNISON", 0.70f }, { "CUTOFF", 1500.00f }, { "FENV", 0.70f }, { "DECAY", 0.22f }, { "SUSTAIN", 0.10f }, { "RELEASE", 0.18f }, { "OTT", 0.45f }, { "DIST", 0.15f }, { "DELAY", 0.35f }, { "REVERB", 0.20f } }); break;   // Super Stab
            case 57: apply({ { "SHAPE_A", 2.00f }, { "SHAPE_B", 3.00f }, { "OSC_MIX", 0.45f }, { "MOVEMENT", 0.35f }, { "CUTOFF", 4200.00f }, { "ATTACK", 0.01f }, { "DECAY", 0.35f }, { "SUSTAIN", 0.55f }, { "RELEASE", 0.22f }, { "LFO2_TARGET", 0.00f }, { "LFO2_DEPTH", 0.08f }, { "LFO2_RATE", 4.80f }, { "CHORUS", 0.45f }, { "DELAY", 0.35f }, { "REVERB", 0.25f } }); break;   // Bounce Lead
            case 58: apply({ { "SHAPE_A", 2.00f }, { "CUTOFF", 2600.00f }, { "FENV", 0.40f }, { "DECAY", 0.22f }, { "SUSTAIN", 0.00f }, { "RELEASE", 0.25f }, { "PITCH_ENV", 0.04f }, { "DELAY", 0.45f }, { "REVERB", 0.25f } }); break;   // Game Pluck
            case 59: apply({ { "SHAPE_A", 0.00f }, { "FM_DEEP", 0.22f }, { "FM_RATIO", 4.00f }, { "OSC_C", 0.25f }, { "DETUNE", 12.00f }, { "CUTOFF", 9000.00f }, { "DECAY", 1.40f }, { "SUSTAIN", 0.00f }, { "RELEASE", 1.20f }, { "CHORUS", 0.60f }, { "DELAY", 0.40f }, { "REVERB", 0.45f } }); break;   // Dream Bells
            case 60: apply({ { "SHAPE_A", 3.00f }, { "SHAPE_B", 0.00f }, { "OSC_MIX", 0.40f }, { "MOVEMENT", 0.55f }, { "CUTOFF", 3200.00f }, { "ATTACK", 0.05f }, { "SUSTAIN", 0.85f }, { "RELEASE", 0.35f }, { "LFO2_TARGET", 0.00f }, { "LFO2_DEPTH", 0.10f }, { "LFO2_RATE", 5.20f }, { "DELAY", 0.30f }, { "REVERB", 0.35f } }); break;   // Detuned Flute
            case 61: apply({ { "SHAPE_A", 1.00f }, { "SHAPE_B", 3.00f }, { "OSC_MIX", 0.50f }, { "MOVEMENT", 0.80f }, { "SUPER", 0.30f }, { "CUTOFF", 1800.00f }, { "ATTACK", 0.50f }, { "RELEASE", 1.80f }, { "CHORUS", 0.85f }, { "DELAY", 0.25f }, { "REVERB", 0.55f } }); break;   // Space Pad
            case 62: apply({ { "SHAPE_A", 3.00f }, { "SHAPE_B", 2.00f }, { "OSC_MIX", 0.25f }, { "FM_DEEP", 0.12f }, { "FM_RATIO", 2.00f }, { "CUTOFF", 3800.00f }, { "DECAY", 0.90f }, { "SUSTAIN", 0.30f }, { "RELEASE", 0.40f }, { "LFO2_TARGET", 1.00f }, { "LFO2_DEPTH", 0.20f }, { "LFO2_RATE", 5.00f }, { "CHORUS", 0.70f }, { "DELAY", 0.20f }, { "REVERB", 0.30f } }); break;   // Candy Keys
            case 63: apply({ { "SHAPE_A", 1.00f }, { "SHAPE_B", 2.00f }, { "OSC_MIX", 0.30f }, { "CUTOFF", 5500.00f }, { "RESONANCE", 0.30f }, { "ATTACK", 0.03f }, { "SUSTAIN", 0.80f }, { "RELEASE", 0.30f }, { "LFO2_TARGET", 0.00f }, { "LFO2_DEPTH", 0.22f }, { "LFO2_RATE", 5.50f }, { "DIST", 0.15f }, { "DELAY", 0.40f }, { "REVERB", 0.30f } }); break;   // Whine Lead
            case 64: apply({ { "SHAPE_A", 0.00f }, { "SUB", 0.60f }, { "PITCH_ENV", 0.18f }, { "DRIVE", 0.40f }, { "DIST", 0.20f }, { "CUTOFF", 1800.00f }, { "DECAY", 1.60f }, { "SUSTAIN", 0.40f }, { "RELEASE", 0.25f }, { "REVERB", 0.00f } }); break;   // Bounce 808
            case 65: apply({ { "SHAPE_A", 1.00f }, { "SHAPE_B", 1.00f }, { "OSC_MIX", 0.50f }, { "MOVEMENT", 0.70f }, { "SUPER", 0.70f }, { "UNISON", 0.50f }, { "CUTOFF", 6500.00f }, { "SUSTAIN", 0.90f }, { "RELEASE", 0.12f }, { "DIST", 0.45f }, { "OTT", 0.40f }, { "REVERB", 0.12f } }); break;   // Rage Lead
            case 66: apply({ { "SHAPE_A", 1.00f }, { "SHAPE_B", 2.00f }, { "OSC_MIX", 0.40f }, { "SUPER", 0.40f }, { "CUTOFF", 1200.00f }, { "FENV", 0.65f }, { "DECAY", 0.20f }, { "SUSTAIN", 0.15f }, { "RELEASE", 0.12f }, { "DIST", 0.50f }, { "SLOPE", 1.00f }, { "OTT", 0.30f }, { "REVERB", 0.10f } }); break;   // Dark Stab
            case 67: apply({ { "SHAPE_A", 2.00f }, { "CUTOFF", 5000.00f }, { "SUSTAIN", 0.85f }, { "RELEASE", 0.08f }, { "DIST", 0.55f }, { "DIST_TYPE", 3.00f }, { "DELAY", 0.20f }, { "REVERB", 0.08f } }); break;   // Crushed Square
            case 68: apply({ { "SHAPE_A", 2.00f }, { "SHAPE_B", 1.00f }, { "OSC_MIX", 0.35f }, { "OSC_C", 0.45f }, { "DETUNE", 12.00f }, { "CUTOFF", 3200.00f }, { "SUSTAIN", 1.00f }, { "RELEASE", 0.10f }, { "DIST", 0.35f }, { "OTT", 0.35f }, { "REVERB", 0.30f } }); break;   // Vamp Organ
            case 69: apply({ { "SHAPE_A", 1.00f }, { "SUPER", 0.35f }, { "CUTOFF", 4000.00f }, { "RESONANCE", 0.55f }, { "SUSTAIN", 0.90f }, { "RELEASE", 0.25f }, { "LFO2_TARGET", 0.00f }, { "LFO2_DEPTH", 0.35f }, { "LFO2_RATE", 6.00f }, { "DIST", 0.35f }, { "DELAY", 0.30f } }); break;   // Siren Lead
            case 70: apply({ { "SHAPE_A", 0.00f }, { "FM_DEEP", 0.30f }, { "FM_RATIO", 5.00f }, { "CUTOFF", 11000.00f }, { "DECAY", 0.80f }, { "SUSTAIN", 0.00f }, { "RELEASE", 0.60f }, { "DIST", 0.20f }, { "OTT", 0.45f }, { "DELAY", 0.35f }, { "REVERB", 0.35f } }); break;   // Ice Bells
            case 71: apply({ { "SHAPE_A", 1.00f }, { "SHAPE_B", 1.00f }, { "OSC_MIX", 0.50f }, { "MOVEMENT", 0.90f }, { "SUPER", 0.60f }, { "CUTOFF", 2200.00f }, { "ATTACK", 0.20f }, { "RELEASE", 1.00f }, { "DIST", 0.30f }, { "OTT", 0.35f }, { "CHORUS", 0.50f }, { "REVERB", 0.40f } }); break;   // Hard Pad
            case 72: apply({ { "SHAPE_A", 0.00f }, { "SUB", 0.70f }, { "PITCH_ENV", 0.15f }, { "DRIVE", 0.80f }, { "DIST", 0.55f }, { "DIST_TYPE", 1.00f }, { "CUTOFF", 2500.00f }, { "DECAY", 2.00f }, { "SUSTAIN", 0.50f }, { "RELEASE", 0.20f }, { "REVERB", 0.00f } }); break;   // Blown 808
            case 73: // Glass Drop
                apply({ { "PLUCK", 0.78f }, { "FM_RATIO", 3.5f }, { "FM_DEEP", 0.18f },
                        { "SUSTAIN", 0 }, { "DECAY", 0.42f }, { "RELEASE", 0.34f },
                        { "CUTOFF", 4200 }, { "FENV", 0.32f }, { "DELAY", 0.21f }, { "REVERB", 0.29f } });
                break;
            case 74: // Bubble Keys
                apply({ { "PLUCK", 0.48f }, { "SHAPE_B", 3 }, { "OSC_MIX", 0.36f }, { "OSC_B_OCT", 1 },
                        { "FM_RATIO", 2 }, { "CUTOFF", 1450 }, { "RESONANCE", 0.32f }, { "FENV", 0.42f },
                        { "SUSTAIN", 0.16f }, { "RELEASE", 0.46f }, { "CHORUS", 0.48f } });
                break;
            case 75: // Neon Mallet
                apply({ { "PLUCK", 0.96f }, { "SHAPE_A", 3 }, { "FM_RATIO", 4.2f }, { "NOISE", 0.032f },
                        { "ATTACK", 0.001f }, { "DECAY", 0.21f }, { "SUSTAIN", 0 }, { "RELEASE", 0.12f },
                        { "CUTOFF", 1650 }, { "FENV", 0.55f }, { "DRIVE", 0.13f } });
                break;
            case 76: // Prism Pluck
                apply({ { "PLUCK", 0.56f }, { "SHAPE_A", 1 }, { "OSC_MIX", 0.22f },
                        { "OSC_C", 0.15f }, { "SHAPE_C", 0 }, { "OSC_C_SEMI", 7 }, { "UNISON", 0.48f },
                        { "CUTOFF", 720 }, { "FENV", 0.73f }, { "SLOPE", 1 }, { "SUSTAIN", 0.03f },
                        { "DECAY", 0.36f }, { "RELEASE", 0.45f }, { "DELAY", 0.28f }, { "REVERB", 0.25f } });
                break;
            case 77: // Soft Digital
                apply({ { "PLUCK", 0.19f }, { "SHAPE_B", 3 }, { "OSC_MIX", 0.28f }, { "MOVEMENT", 0.33f },
                        { "ATTACK", 0.009f }, { "DECAY", 1.24f }, { "SUSTAIN", 0.22f }, { "RELEASE", 0.78f },
                        { "FM_RATIO", 2 }, { "FM_DEEP", 0.07f }, { "CUTOFF", 2700 }, { "CHORUS", 0.31f },
                        { "REVERB", 0.34f } });
                break;
            case 78: // Arcade Drop
                apply({ { "PLUCK", 0.64f }, { "SHAPE_A", 2 }, { "OSC_MIX", 0.46f }, { "PITCH_ENV", 0.12f },
                        { "CUTOFF", 2850 }, { "FENV", 0.27f }, { "DECAY", 0.16f }, { "SUSTAIN", 0 },
                        { "RELEASE", 0.09f }, { "DIST_TYPE", 3 }, { "DIST", 0.14f }, { "DELAY", 0.17f } });
                break;
            case 79: // Crystal Bells
                apply({ { "PLUCK", 0.43f }, { "FM_RATIO", 6.98f }, { "FM_DEEP", 0.27f },
                        { "DECAY", 2.45f }, { "SUSTAIN", 0 }, { "RELEASE", 1.72f }, { "REVERB", 0.46f },
                        { "CHORUS", 0.13f }, { "DELAY", 0.18f } });
                break;
            case 80: // Candy Pluck
                apply({ { "PLUCK", 0.8f }, { "SHAPE_A", 3 }, { "SHAPE_B", 4 }, { "OSC_MIX", 0.12f },
                        { "FM_RATIO", 2 }, { "SUB", 0.19f }, { "UNISON", 0.33f }, { "CUTOFF", 1200 },
                        { "FENV", 0.64f }, { "RESONANCE", 0.24f }, { "DECAY", 0.29f }, { "SUSTAIN", 0.06f },
                        { "RELEASE", 0.26f }, { "DELAY", 0.32f }, { "REVERB", 0.19f } });
                break;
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
