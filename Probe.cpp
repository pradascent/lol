#include "PluginEditor.h"
#include "Variation.h"
#include <iostream>
#include <fstream>
#include <set>

int runPearlChecks()
{
    juce::ScopedJuceInitialiser_GUI gui;
    using namespace variation;
    LOLAudioProcessor source;
    int failures=0, total=0;
    {
        LOLAudioProcessorEditor editor(source);
        // Logical UI size stays constant. Render at each physical pixel density.
        editor.setSize(1254,706);
        for (int page=0; page<5; ++page)
        {
            editor.showPage(page);
            editor.timerCallback();
            for (int percent : {100,125,150,200})
            {
                const float density=percent*.01f;
                auto image=editor.createComponentSnapshot(editor.getLocalBounds(),true,density);
                if (std::abs(image.getWidth()-editor.getWidth()*density)>1.f
                    || std::abs(image.getHeight()-editor.getHeight()*density)>1.f) ++failures;
                const auto name="page-"+juce::String(page)+"-"+juce::String(percent)+".png";
                auto file=juce::File::getCurrentWorkingDirectory().getChildFile(name);
                juce::FileOutputStream stream(file);
                if (!stream.openedOk() || !juce::PNGImageFormat().writeImageToStream(image,stream)) ++failures;
                std::cout<<"CANVAS "<<name<<" pixels="<<image.getWidth()<<"x"<<image.getHeight()
                         <<" texture="<<editor.surfaceScale<<std::endl;
            }
        }
        editor.showPage(0);
        auto select=[&](int id){
            editor.presetBox.setSelectedId(id,juce::dontSendNotification);
            editor.selectPreset();
            if ((int)source.parameters.state.getProperty("presetIndex")!=id-1) ++failures;
        };
        for (int id=1; id<=81; ++id) select(id);
        select(2);
        auto base=snapshot(source,2,.5f,false);
        auto trigger=[&](bool mutate){
            editor.startVariation(mutate);
            if(!editor.active){ ++failures;return; }
            for (int i=0;i<5000 && !editor.active->ready.load();++i) juce::Thread::sleep(2);
            if(editor.active->ready.load()) editor.finishVariation();
            else ++failures;
        };
        trigger(false);
        auto generated=snapshot(source,2,.5f,false);
        if (distance(generated.source,base.source)<.05f) ++failures;
        trigger(true);
        if (distance(snapshot(source,2,.5f,false).source,generated.source)<.001f) ++failures;
        source.undoMutate();
        if (distance(snapshot(source,2,.5f,false).source,generated.source)>.0001f) ++failures;
        juce::MemoryBlock state;
        source.getStateInformation(state);
        LOLAudioProcessor recovered;
        recovered.setStateInformation(state.getData(),(int)state.getSize());
        auto roundtrip=snapshot(recovered,2,.5f,false);
        for(auto& [key,v]:generated.source)
            if(std::abs(v-roundtrip.source.at(key))>1.e-4f*std::max(1.f,std::abs(v))) ++failures;
        select(2);
        std::cout<<"EDITOR snapshots=20 factory=81 generate/mutate/undo/state failures="<<failures<<std::endl;
    }
    History h;
    std::ofstream out("renders.csv");
    out<<"family,index,seed,style,note,rms_db,peak_db,brightness,width,attack,crest,tail,attempts\n";
    auto db=[](float v){return 20.f*std::log10(std::max(.0000001f,v));};
    unsigned root=0x501A2026u;
    std::mt19937 sequence(root);
    for (int family=0; family<7; ++family)
    {
        float minRms=1, maxRms=0, minMid=1, maxMid=0, maxPeak=0, nearest=100;
        int n=0,retries=0,bad=0;
        std::set<int> styles;
        std::set<Patch> unique;
        std::vector<variation::Result> local;
        for (int i=0;i<20;++i)
        {
            auto r=snapshot(source,family,(float)(i%5)*.25f,false);
            unsigned seed=sequence();
            auto result=search(r,h,seed);
            if (result.patch.empty()) { ++failures; std::cout<<"EMPTY "<<family<<" "<<i<<std::endl; continue; }
            for (auto& previous:local) nearest=std::min(nearest,distance(result.patch,previous.patch));
            local.push_back(result);
            remember(h,result);
            styles.insert(result.style);
            unique.insert(result.patch);
            retries+=result.attempts-1;
            for (int note:{36,60,84})
            {
                auto m=measure(result.patch,r,note,48000,true);
                ++total;
                if (!m.valid || m.rms<.003f || m.peak>=.90f)
                {
                    ++bad; ++failures;
                    std::cout<<"BAD "<<family<<" "<<i<<" "<<note<<" "<<db(m.rms)<<" "<<db(m.peak)<<std::endl;
                }
                out<<names[family]<<","<<i<<","<<seed<<","<<result.style<<","<<note<<","<<db(m.rms)<<","<<db(m.peak)
                   <<","<<m.brightness<<","<<m.width<<","<<m.attackShare<<","<<m.crest<<","<<m.tail<<","<<result.attempts<<"\n";
                minRms=std::min(minRms,m.rms); maxRms=std::max(maxRms,m.rms);
                if (note==60) { minMid=std::min(minMid,m.rms); maxMid=std::max(maxMid,m.rms); }
                maxPeak=std::max(maxPeak,m.peak);
            }
            ++n;
        }
        if (unique.size()!=20 || styles.size()!=3 || nearest<.05f) ++failures;
        std::cout<<"PEARL "<<names[family]<<" n="<<n<<" unique="<<unique.size()<<" recipes="<<styles.size()
                 <<" RMS="<<db(minRms)<<","<<db(maxRms)<<" mid="<<db(minMid)<<","<<db(maxMid)
                 <<" peak="<<db(maxPeak)<<" bad="<<bad<<" nearest="<<nearest<<" retries="<<retries<<std::endl;
    }
    for (int family=0;family<7;++family)
    {
        auto r=snapshot(source,family,0,true);
        r.locks={"CUTOFF","RELEASE","SHAPE_B"};
        if (!search(r,{},sequence()).patch.empty()) ++failures;
        int previous=0;
        for (float chaos:{.1f,.5f,1.f})
        {
            r.chaos=chaos;
            auto x=search(r,{},sequence());
            if (x.patch.empty()) { ++failures; continue; }
            for (auto& id:r.locks) if (x.patch.at(id)!=r.source.at(id)) ++failures;
            int changed=0;
            for (auto& [id,v]:x.patch) if (std::abs(v-r.source.at(id))>.00001f) ++changed;
            if (changed<=previous || x.patch.at("SHAPE_A")!=r.source.at("SHAPE_A")) ++failures;
            previous=changed;
            std::cout<<"MUTATE "<<names[family]<<" chaos="<<chaos<<" changed="<<changed<<std::endl;
        }
    }
    std::cout<<"SUMMARY renders="<<total<<" failures="<<failures<<std::endl;
    return failures || total!=420 ? 1:0;
}
