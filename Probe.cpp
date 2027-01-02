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
        source.parameters.state.setProperty("uiScale",1.94,nullptr);
        LOLAudioProcessorEditor editor(source);
        auto check=[&](bool ok,juce::String what)
        {
            if(!ok) {++failures;std::cout<<"UI failure "<<what<<std::endl;}
        };
        check(editor.getWidth()==1152 && editor.getHeight()==648 && !editor.isResizable(),"fixed size");
        check(!source.parameters.state.hasProperty("uiScale"),"old scale removed");
        // A private test directory, never the musician's preset folder.
        const auto folder=juce::File::createTempFile("LOL-checks");
        if(folder.exists() || folder.createDirectory().failed())return 1;
        editor.library=folder;
        editor.rescan.onClick();
        check(editor.getNumRows()==0 && !editor.next.isEnabled() && !editor.surprise.isEnabled(),"empty My Sounds");
        check((int)source.parameters.state.getProperty("presetIndex")==1 &&
              editor.presetTitle.getButtonText()=="Custom","factory state hidden and intact");
        editor.next.onClick();editor.previous.onClick();editor.surprise.onClick();
        check((int)source.parameters.state.getProperty("presetIndex")==1,"empty navigation");
        int hits=0;
        auto hit=[&](juce::Component& item)
        {
            const auto r=item.getBounds();
            auto* owner=editor.canvas.getComponentAt(r.getCentre());
            check(item.isVisible() && editor.canvas.getLocalBounds().contains(r)
                  && (owner==&item || (owner!=nullptr && item.isParentOf(owner))),"hit target "+item.getName());
            ++hits;
        };
        for(int percent : {100,125,150,200})
        {
            for(int page=0;page<5;++page)
            {
                editor.tabs[(size_t)page].onClick();
                check(editor.page==page && editor.tabs[(size_t)page].getToggleState(),"active tab");
                for(int section=0;section<5;++section)
                    for(auto* c:editor.pages[(size_t)section])
                    {
                        check(c->isVisible()==(section==page),"tab visibility");
                        if(section==page)hit(*c);
                    }
                for(int n=0;n<editor.canvas.getNumChildComponents();++n)
                {
                    auto* child=editor.canvas.getChildComponent(n);
                    if(child->isVisible() && (child->getY()>=640 || child->getY()<80)
                        && (dynamic_cast<juce::Button*>(child) || dynamic_cast<juce::ComboBox*>(child)
                            || dynamic_cast<juce::Slider*>(child))) hit(*child);
                }
                const float density=percent*.01f;
                auto image=editor.createComponentSnapshot(editor.getLocalBounds(),true,density);
                check(image.getWidth()==1152*percent/100 && image.getHeight()==648*percent/100,"DPI");
                if(page==0)
                {
                    const auto panel=editor.timbrePanel(), header=editor.timbreHeader(), edit=editor.edit.getBounds();
                    const auto scale=juce::AffineTransform::scale(image.getWidth()/1672.f,image.getHeight()/941.f);
                    const auto row=header.toFloat().transformedBy(scale).toNearestInt();
                    const auto key=edit.toFloat().transformedBy(scale).toNearestInt();
                    check(panel.contains(header) && header.contains(edit) &&
                          row.getCentreY()==key.getCentreY() && row.getY()==key.getY() &&
                          header.getX()-panel.getX()==panel.getRight()-edit.getRight(),"Timbre alignment");
                }
                if(percent==100)
                {
                    // Compare the five live tab faces at the same 1152x648 scale.
                    // Reference RGB means are sampled on the two blank strips
                    // above and below the labels in the original v3 PNGs.
                    for(int i=0;i<5;++i)
                    {
                        const auto face=editor.tabs[(size_t)i].getBounds().reduced(5);
                        const std::array<int,3> reference=i==page ? std::array<int,3>{155,58,184}
                                                                  : std::array<int,3>{239,209,201};
                        std::array<int,3> sum{};
                        int count=0;
                        for(float v:{.21f,.24f,.27f,.73f,.76f,.79f})
                            for(int j=0;j<12;++j)
                            {
                                const float u=.28f+.04f*j;
                                const int x=juce::roundToInt((face.getX()+face.getWidth()*u)*1152.f/1672.f);
                                const int y=juce::roundToInt((face.getY()+face.getHeight()*v)*648.f/941.f);
                                const auto colour=image.getPixelAt(x,y);
                                sum[0]+=colour.getRed();sum[1]+=colour.getGreen();sum[2]+=colour.getBlue();
                                ++count;
                            }
                        // Permit font rasterisation and resampling differences.
                        for(size_t channel=0;channel<sum.size();++channel)
                            check(std::abs(sum[channel]/count-reference[channel])<45,
                                  "Canvas tab material "+editor.tabs[(size_t)i].getButtonText());
                    }
                    juce::FileOutputStream stream(juce::File::getCurrentWorkingDirectory().getChildFile("tab-"+juce::String(page)+".jpg"));
                    juce::JPEGImageFormat jpeg;
                    jpeg.setQuality(.89f);
                    check(stream.openedOk() && jpeg.writeImageToStream(image,stream),"UI preview");
                }
            }
            int builds=editor.layerBuilds;
            for(int page=4;page>=0;--page)
            {
                editor.tabs[(size_t)page].onClick();
                auto image=editor.createComponentSnapshot(editor.getLocalBounds(),true,percent*.01f);
                check(image.isValid() && builds==editor.layerBuilds,"cache reuse");
            }
        }
        // A non-text click must not take typing-keyboard note-off events
        // away from the host. Exercise the inline tools during a held note.
        auto passive=[&](juce::Component& c)
        {
            check(!c.getWantsKeyboardFocus() && !c.getMouseClickGrabsKeyboardFocus(),
                  "keyboard focus "+c.getName());
        };
        passive(editor);passive(editor.list);passive(editor.presetTitle);
        for(auto& tab:editor.tabs)passive(tab);
        for(auto& knob:editor.knobs)passive(knob->dial);
        for(auto& page:editor.pages)for(auto* child:page)
            if(child!=&editor.search)passive(*child);
        check(editor.search.getWantsKeyboardFocus(),"preset text input");
        juce::MemoryBlock initialState;
        source.getStateInformation(initialState);
        source.setRateAndBufferSizeDetails(48000,128);
        source.prepareToPlay(48000,128);
        juce::AudioBuffer<float> block(2,128);
        juce::MidiBuffer notes;
        auto advance=[&](int count)
        {
            for(int i=0;i<count;++i)
            {
                block.clear();source.processBlock(block,notes);notes.clear();
                check(block.getMagnitude(0,128)<1.f,"wave transition peak");
            }
        };
        auto held=[&]{
            for(int i=0;i<source.synth.getNumVoices();++i)
                if(source.synth.getVoice(i)->isVoiceActive())return true;
            return false;
        };
        notes.addEvent(juce::MidiMessage::noteOn(1,60,.75f),0);
        advance(12);check(held(),"note starts");
        editor.edit.onClick();
        check(editor.waveEditor && editor.waveEditor->getParentComponent()==&editor.canvas
              && !editor.timbreGraph.isVisible(),"inline wave editor");
        if(auto* wave=editor.waveEditor.get())
        {
            for(auto* tool:wave->tools())
            {
                passive(*tool);
                check(wave->getLocalBounds().contains(tool->getBounds()),"wave tool bounds");
            }
            const auto initial=wave->cycle();
            wave->plot.beginning();wave->plot.draw({15.f,50.f});wave->plot.draw({302.f,170.f});
            check(initial!=wave->cycle(),"draw wave");
            wave->undo.onClick();
            check(initial==wave->cycle() && !wave->undo.isEnabled(),"one undo per drag");
            int stock[]={1,0,4};
            for(int i=0;i<3;++i)
            {
                wave->selectors[(size_t)i].onClick();
                wave->random.onClick();wave->apply.onClick();advance(5);
                const auto applied=source.getCustomWave(i);
                check(wave->liveShape()==5 && applied==wave->cycle(),"apply to chosen OSC");
                wave->reset.onClick();wave->apply.onClick();advance(5);
                check(wave->liveShape()==stock[i] && (i==0 || editor.raw("SHAPE_A")==5),"local reset");
                wave->undo.onClick();advance(5);
                check(wave->liveShape()==5 && applied==wave->cycle(),"undo reset");
            }
            juce::MemoryBlock saved;
            source.getStateInformation(saved);
            auto copy=std::make_unique<LOLAudioProcessor>();
            copy->setStateInformation(saved.getData(),(int)saved.getSize());
            for(int osc=0;osc<3;++osc)
            {
                auto a=source.getCustomWave(osc),b=copy->getCustomWave(osc);
                for(size_t n=0;n<a.size();++n)check(std::abs(a[n]-b[n])<1.e-5f,"wave round trip");
            }
        }
        check(editor.presetTitle.getButtonText()=="Custom","custom title");
        editor.presetTitle.onClick();
        check(editor.page==4 && !editor.waveEditor && held(),"open presets during note");
        // Capture adjacent pages, reverse without jumping, then interrupt
        // repeatedly. Unattached headless editors normally skip animation.
        editor.switchPage(3,true);
        editor.stepCarousel(editor.carousel.start+.094);
        const float pos=editor.carousel.position;
        check(editor.slide.isVisible() && editor.slideFrame.isValid() && editor.carousel.direction==-1
              && pos>.52f && pos<.55f,"carousel ease and direction");
        editor.switchPage(4,true);
        check(std::abs(editor.carousel.position+pos-1)<.001f,"carousel reverse");
        for(int dest:{0,1,2,3,4,0,3,1,4})
        {
            editor.switchPage(dest,true);
            editor.stepCarousel(editor.carousel.start+.05);
            check(editor.slide.getBounds()==juce::Rectangle<int>(0,88,1672,548)
                  && editor.slideFrame.isValid() && editor.page==dest,"carousel retarget");
        }
        advance(4);check(held(),"note survives tab changes");
        notes.addEvent(juce::MidiMessage::noteOff(1,60),0);
        advance(260);check(!held(),"note releases");
        source.releaseResources();
        editor.stepCarousel(editor.carousel.start+.471);
        check(!editor.slide.isVisible() && !editor.slideFrame.isValid(),"live controls after carousel");
        source.setStateInformation(initialState.getData(),(int)initialState.getSize());
        editor.showPage(0);
        check((int)source.parameters.state.getProperty("presetIndex")==1 &&
              editor.shownPresetId==0,"legacy patch restored without a factory row");
        // Simulate #107 project data, with no new keys, loaded over a live patch.
        check(source.getParameters().size()==96,"69 original parameters plus 27 appended");
        auto oldProject=source.stateWithWaves();
        for(int i=oldProject.getNumChildren(); --i>=0;)
        {
            const auto key=oldProject.getChild(i).getProperty("id").toString();
            if(key.startsWith("ENV_") || key.startsWith("DRIFT_") || key.startsWith("UNI_") || key.startsWith("REV_"))
                oldProject.removeChild(i,nullptr);
        }
        juce::MemoryBlock legacy;
        if(auto xml=oldProject.createXml())juce::AudioProcessor::copyXmlToBinary(*xml,legacy);
        editor.init.onClick();
        editor.setParameter("DRIFT_A",5);
        editor.setParameter("REV_PREDELAY",120);
        editor.setParameter("UNI_DETUNE",14);
        editor.setParameter("RELEASE",.02f);
        for(size_t bank=1;bank<=3;++bank)
        {
            editor.envelopeTabs[bank].onClick();
            editor.envelopeLink.onClick();
            const auto& ids=lol::envelopeIds[bank];
            check(editor.envelopeGraph.envelopeBank==bank && editor.envelopeDials[3]->id==ids[3],"local ADSR");
            editor.envelopeDials[3]->dial.setValue(.45,juce::sendNotificationSync);
            check(std::abs(editor.raw(ids[3])-.45f)<.002f && editor.raw("RELEASE")<.03f,"independent release");
        }
        editor.envelopeTabs[0].onClick();
        source.prepareToPlay(48000,128);
        notes.addEvent(juce::MidiMessage::noteOn(1,60,.75f),0);
        advance(35);
        check(block.getMagnitude(0,128)>.001f,"local attack starts");
        notes.addEvent(juce::MidiMessage::noteOff(1,60),0);
        advance(50);
        check(held() && block.getMagnitude(0,128)>.001f,"local release survives Main");
        advance(150);
        check(!held(),"local note released");
        source.releaseResources();
        juce::MemoryBlock detailed;
        source.getStateInformation(detailed);
        source.setStateInformation(legacy.getData(),(int)legacy.getSize());
        check(editor.raw("DRIFT_A")==0 && editor.raw("UNI_DETUNE")<0 && editor.raw("REV_PREDELAY")==0 &&
              editor.raw("ENV_A_ON")==0 && editor.raw("ENV_B_ON")==0 && editor.raw("ENV_C_ON")==0,"legacy defaults");
        source.setStateInformation(detailed.getData(),(int)detailed.getSize());
        check(editor.raw("ENV_C_ON")==1 && std::abs(editor.raw("ENV_B_RELEASE")-.45f)<.002f &&
              std::abs(editor.raw("DRIFT_A")-5.f)<.02f && editor.raw("REV_PREDELAY")>119.f,"detail state restored");
        source.setStateInformation(initialState.getData(),(int)initialState.getSize());
        editor.updateControls();
        // Exercise the visible controls without writing to the user's folder.
        for(auto& knob:editor.knobs)
        {
            auto* p=source.parameters.getParameter(knob->id);
            float old=p->getValue(),goal=old>.5f?.17f:.83f;
            knob->dial.setValue(p->convertFrom0to1(goal),juce::sendNotificationSync);
            check(std::abs(p->getValue()-old)>.05f,knob->id);
            knob->dial.setValue(p->convertFrom0to1(old),juce::sendNotificationSync);
        }
        auto choice=[&](juce::ComboBox& box,const char* id)
        {
            int before=box.getSelectedId();
            int select=before==1?2:1;
            box.setSelectedId(select,juce::sendNotificationSync);
            check((int)editor.raw(id)==select-1,juce::String(id));
            box.setSelectedId(before,juce::sendNotificationSync);
        };
        choice(editor.shapes[0],"SHAPE_A");choice(editor.shapes[1],"SHAPE_B");choice(editor.shapes[2],"SHAPE_C");
        choice(editor.arp,"ARP_MODE");choice(editor.speed,"ARP_RATE");choice(editor.octaves,"ARP_OCT");
        choice(editor.target,"LFO2_TARGET");choice(editor.distortion,"DIST_TYPE");choice(editor.slope,"SLOPE");
        for(int i=0;i<3;++i)
        {
            auto level=i==0?"OSC_A_LEVEL":i==1?"OSC_B_LEVEL":"OSC_C";
            const float before=editor.raw(level);
            editor.enables[(size_t)i].onClick();
            check((before>0)!=(editor.raw(level)>0),"OSC switch");
            editor.enables[(size_t)i].onClick();
        }
        editor.bright.onClick(); check(editor.raw("SHAPE_A")==4,"Bright");editor.bright.onClick();
        editor.randomFilter.onClick();
        for(int i=0;i<5;++i)
        {
            editor.filters[(size_t)i].onClick();
            check(editor.raw("FILTER_TYPE")==i,"Filter mode");
        }
        editor.sync.setToggleState(true,juce::sendNotificationSync);
        check(editor.raw("SYNC")>0,"Tempo Sync");
        editor.sync.setToggleState(false,juce::sendNotificationSync);
        editor.showPage(4);
        const auto alpha=folder.getChildFile("Alpha.lolpreset");
        const auto beta=folder.getChildFile("Beta.lolpreset");
        auto fixture=[&](const juce::File& file,float amount){
            editor.setParameter("FM",amount);
            auto xml=source.stateWithWaves().createXml();
            check(xml && xml->writeTo(file),"temporary state fixture");
        };
        fixture(beta,.3f);
        editor.rescan.onClick();
        editor.next.onClick();
        check(editor.shownPresetId==1000 && editor.presetTitle.getButtonText()=="Beta","user file");
        source.parameters.state.setProperty("favoritePresets","2",nullptr);
        editor.favourite.onClick();
        fixture(alpha,.1f);
        const auto beforeA=alpha.loadFileAsString(),beforeB=beta.loadFileAsString();
        editor.rescan.onClick();
        check(editor.getNumRows()==2 && editor.shownPresetId==1001,"rescan sorted names");
        editor.onlyFavourites.setToggleState(true,juce::dontSendNotification);editor.rebuild();
        check(editor.rows==std::vector<int>{1001} && editor.favourites().contains("2"),"favourite follows file");
        editor.surprise.onClick();
        check(std::abs(editor.raw("FM")-.3f)<.001f,"random filtered user patch");
        editor.onlyFavourites.setToggleState(false,juce::dontSendNotification);editor.rebuild();
        editor.next.onClick();check(editor.shownPresetId==1000,"next wraps");
        editor.previous.onClick();check(editor.shownPresetId==1001,"previous wraps");
        editor.search.setText("Soft Pluck",false);editor.rebuild();
        check(editor.getNumRows()==0 && !editor.next.isEnabled(),"no factory search results");
        editor.search.setText("Alp",false);editor.rebuild();
        editor.next.onClick();
        check(editor.rows==std::vector<int>{1000} && std::abs(editor.raw("FM")-.1f)<.001f,"search and arrows");
        editor.search.setText({},false);editor.rebuild();
        editor.init.onClick();
        check(editor.raw("OSC_MIX")==0 && editor.raw("SHAPE_A")==0 && editor.raw("REVERB")==0
              && editor.raw("SUSTAIN")==1 && editor.shownPresetId==0 && editor.getNumRows()==2,"dry Init");
        check(alpha.loadFileAsString()==beforeA && beta.loadFileAsString()==beforeB,"user files unchanged");
        alpha.deleteFile();beta.deleteFile();folder.deleteFile();
        editor.rescan.onClick();
        check(editor.getNumRows()==0 && !editor.remove.isEnabled(),"rescan empty");
        editor.family.setSelectedId(1,juce::sendNotificationSync);
        editor.chaos.setValue(74,juce::sendNotificationSync);
        check((int)source.parameters.state.getProperty("pearlFamily")==1 && (int)source.parameters.state.getProperty("pearlChaos")==74,"generator controls");
        editor.family.setSelectedId(3,juce::sendNotificationSync);
        editor.chaos.setValue(50,juce::sendNotificationSync);
        check(editor.save.onClick && editor.edit.onClick && editor.remove.onClick,"dialog actions");
        editor.showPage(0);
        auto& ribbon=editor.timbreGraph;
        juce::Image scratch(juce::Image::RGB,476,271,true,juce::SoftwareImageType{});
        auto start=juce::Time::getMillisecondCounterHiRes();
        for(int frame=0;frame<120;++frame)
        {
            ribbon.animate(.07f+.05f*std::sin(.15f*frame),1.f/60.f);
            juce::Graphics g(scratch);
            g.addTransform(juce::AffineTransform::scale(1152.f/1672.f));
            ribbon.paint(g);
        }
        const auto cost=(juce::Time::getMillisecondCounterHiRes()-start)/120;
        std::cout<<"UI fixed=1152x648 hits="<<hits<<" knobs="<<editor.knobs.size()<<" cached="<<editor.layerBuilds
                 <<" ribbon_ms="<<cost<<" errors="<<failures<<std::endl;
        auto select=[&](int id){
            editor.selectPreset(id);
            if ((int)source.parameters.state.getProperty("presetIndex")!=id-1) ++failures;
        };
        for (int id=1; id<=81; ++id) select(id);
        select(2);
        auto base=snapshot(source,2,.5f,false);
        auto trigger=[&](bool mutate){
            if(mutate) editor.mutate.onClick(); else editor.generate.onClick();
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
        editor.undo.onClick();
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
