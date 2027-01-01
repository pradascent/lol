// Separate executable. No LOL sources or shared processor objects linked here.
#include <juce_audio_processors/juce_audio_processors.h>
#include <cmath>
#include <iostream>

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc != 2) return 1;
    auto bundle = juce::File::getCurrentWorkingDirectory().getChildFile(juce::String::fromUTF8(argv[1]));
    juce::AudioPluginFormatManager manager;
    manager.addDefaultFormats();
    juce::OwnedArray<juce::PluginDescription> descriptions;
    for (auto* format : manager.getFormats())
        if (format->getName() == "VST3")
            format->findAllTypesForFile(descriptions, bundle.getFullPathName());

    auto fail = [](const juce::String& reason) {
        std::cerr << "VST3 HOST failure " << reason << std::endl;
        return 1;
    };
    if (descriptions.isEmpty()) return fail("no instrument in " + bundle.getFullPathName());
    const auto& desc = *descriptions[0];
    if (desc.name != "LOL" || !desc.isInstrument) return fail("unexpected instrument " + desc.name);
    juce::String error;
    auto instrument = manager.createPluginInstance(desc, 48000, 256, error);
    if (!instrument) return fail(error);
    if (instrument->getTotalNumOutputChannels() != 2 || !instrument->hasEditor())
        return fail("expected stereo output and editor");
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor(instrument->createEditorIfNeeded());
        if (!editor || editor->getWidth() != 1152 || editor->getHeight() != 648)
            return fail("cannot create editor");
        std::cout << "VST3 HOST " << desc.name << " editor=" << editor->getWidth() << "x"
                  << editor->getHeight() << " parameters=" << instrument->getParameters().size() << std::endl;
    }
    juce::AudioProcessorParameter* pluck = nullptr;
    bool match = false;
    for (auto* p : instrument->getParameters())
    {
        if (p->getName(64) == "Pluck") pluck = p;
        if (p->getName(64) == "Level Match") match = true;
    }
    if (!pluck || !match) return fail("missing exposed parameters");
    juce::MemoryBlock state;
    instrument->getStateInformation(state);
    if (state.getSize() == 0) return fail("empty VST3 state");
    for (int rate : {44100, 48000, 96000})
    {
        const int block = rate == 44100 ? 128 : rate == 48000 ? 256 : 512;
        instrument->setRateAndBufferSizeDetails(rate, block);
        instrument->prepareToPlay(rate, block);
        juce::AudioBuffer<float> audio(2, block);
        juce::MidiBuffer midi;
        double energy = 0;
        float peak = 0;
        const int blocks = rate / block;
        for (int i = 0; i < blocks; ++i)
        {
            audio.clear();
            midi.clear();
            if (i == 0 || i == blocks / 2)
            {
                pluck->beginChangeGesture();
                pluck->setValueNotifyingHost(i == 0 ? .7f : .2f);
                pluck->endChangeGesture();
                for (int key : {48, 55, 60, 63})
                    midi.addEvent(i == 0 ? juce::MidiMessage::noteOn(1, key, 1.f)
                                         : juce::MidiMessage::noteOff(1, key), 3);
            }
            instrument->processBlock(audio, midi);
            for (int ch = 0; ch < 2; ++ch)
                for (int s = 0; s < block; ++s)
                {
                    float sample = audio.getSample(ch, s);
                    if (!std::isfinite(sample)) return fail("non-finite sample");
                    peak = std::max(peak, std::abs(sample));
                    energy += sample * sample;
                }
        }
        instrument->releaseResources();
        if (peak >= 1.f || energy < .001) return fail("clip or silence");
        std::cout << "VST3 HOST chord rate=" << rate << " block=" << block
                  << " peak_dBFS=" << juce::Decibels::gainToDecibels(peak) << std::endl;
    }
    instrument->setStateInformation(state.getData(), (int) state.getSize());
    std::cout << "VST3 HOST state_bytes=" << state.getSize() << " done" << std::endl;
    return 0;
}
