#include "PluginEditor.h"
#include "PearlLook.inc"

namespace
{
void keepHostKeys(juce::Component& c)
{
    if(dynamic_cast<juce::TextEditor*>(&c))return;
    c.setWantsKeyboardFocus(false);
    c.setMouseClickGrabsKeyboardFocus(false);
    for(int i=0;i<c.getNumChildComponents();++i)keepHostKeys(*c.getChildComponent(i));
}
}

#include "FactoryPresets.inc"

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
    // Reserve room for the four drag handles even at the shortest times.
    const float attack = 12.f + w*(.05f+.18f*get(lol::envelopeIds[envelopeBank][0]));
    const float decay = attack + w*(.08f+.245f*get(lol::envelopeIds[envelopeBank][1]));
    const float hold = 12.f + w*.60f;
    const float level = 12.0f + (1.0f - get(lol::envelopeIds[envelopeBank][2])) * h;
    return { { { attack, 12.0f }, { decay, level }, { hold, level },
               { hold + w*(.16f+.24f*get(lol::envelopeIds[envelopeBank][3])), 12.0f + h } } };
}

std::vector<const char*> LOLGraph::parameterIDs() const
{
    if (type == Type::timbre) return { "OSC_MIX", "MOVEMENT" };
    if (type == Type::filter) return { "CUTOFF", "RESONANCE", "FILTER_TYPE" };
    const auto& ids = lol::envelopeIds[envelopeBank];
    return { ids[0], ids[1], ids[2], ids[3] };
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
        set("CUTOFF",processor.parameters.getParameter("CUTOFF")->convertTo0to1(juce::jlimit(80.f,18000.f,20.f*std::pow(1000.f,x))));
        set("RESONANCE", (event.position.y < area.getCentreY() ? (area.getCentreY() - event.position.y) : 0.0f)
                             / (area.getHeight() * 0.5f));
    }
    else
    {
        const auto p = envelopePoints();
        if (dragged == 0)      set(lol::envelopeIds[envelopeBank][0], (x-.05f)/.18f);
        else if (dragged == 1) { set(lol::envelopeIds[envelopeBank][1], ((event.position.x-p[0].x)/area.getWidth()-.08f)/.245f);
                                 set(lol::envelopeIds[envelopeBank][2], y); }
        else if (dragged == 2) set(lol::envelopeIds[envelopeBank][2], y);
        else                   set(lol::envelopeIds[envelopeBank][3], (x-.76f)/.24f);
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
void LOLGraph::animate(float rms,float dt)
{
    // Only the spread follows output RMS. Neither oscillator cancellation
    // nor Mix can flatten the resting curve. The clock runs on the UI timer.
    const float target=std::min(1.f,rms*9.f);
    energy+=(target-energy)*(1-std::exp(-dt*(target>energy?14.f:3.9f)));
    if(energy<.0005f && target==0)energy=0;
    motion+=dt;
    if(!isVisible())return;
    elapsed+=dt;
    if((frameCost>7.f || energy==0) && elapsed<.030f)return;
    elapsed=0;
    repaint();
}

void LOLGraph::drawRibbon(G& g)
{
    // Panel is (388,94,711,530), the existing interactive area starts
    // at (397,158). Keep the hit targets intact and clip the clear margins.
    const auto& paint=materials().ribbon;
    const auto start=juce::Time::getMillisecondCounterHiRes();
    const float scale=std::clamp((float)g.getInternalContext().getPhysicalPixelScaleFactor(),1.f,1.5f);
    const int w=(int)std::ceil(711*scale), h=(int)std::ceil(getHeight()*scale);
    if(w!=film.getWidth() || h!=film.getHeight())
        film=juce::Image(juce::Image::ARGB,w,h,false,juce::SoftwareImageType{});
    {
        juce::Image::BitmapData dst(film,juce::Image::BitmapData::writeOnly);
        std::memset(dst.data,0,(size_t)dst.lineStride*h);
        const float sy=(float)h/getHeight();
        paint.draw(dst.data,dst.lineStride,w,h,530*sy,64*sy,motion,energy);
    }
    inlay(g,film,{-9,0,711,(float)getHeight()},1.f);
    frameCost+=.15f*((float)(juce::Time::getMillisecondCounterHiRes()-start)-frameCost);
}

void LOLGraph::paint(G& g)
{
    R area=getLocalBounds().toFloat().reduced(12);
    auto raw=[this](const char* id){return processor.parameters.getRawParameterValue(id)->load();};
    auto dot=[&](P pt){
        halo(g,{pt.x-13,pt.y-13,26,26},C(0x66af29ff));
        g.setColour(violet);g.fillEllipse(pt.x-6,pt.y-6,12,12);
        g.setColour(white);g.fillEllipse(pt.x-3,pt.y-4,3,2);
    };
    float x=area.getX(), y=area.getY(), w=area.getWidth(),h=area.getHeight(),b=area.getBottom();
    if (type==Type::timbre)
    {
        const float mix=raw("OSC_MIX"), movement=raw("MOVEMENT");
        drawRibbon(g);
        if (isMouseOverOrDragging()) dot({x+w*mix,b-movement*h});
    }
    else
    {
        g.setColour(C(0x393a116f));
        for (int i=0;i<=24;++i) g.drawVerticalLine((int)(x+w*i/24),y,b);
        for (int i=0;i<=6;++i) g.drawHorizontalLine((int)(y+i*h/6),x,x+w);
        juce::Path path;
        std::vector<P> nodes;
        if (type==Type::filter)
        {
            const float cutoff=raw("CUTOFF"),k=2.f-1.8f*raw("RESONANCE");
            const int mode=(int)raw("FILTER_TYPE");
            for (int i=0;i<=220;++i)
            {
                const float f=20*std::pow(1000.f,i/220.f),u=f/cutoff;
                auto denom=[](float v,float damping){return std::hypot(1-v*v,damping*v);};
                float gain=(mode==0?1.f:mode==1?u:mode==2?u*u:mode==3?std::abs(1-u*u):k*u)/denom(u,k);
                if(mode==4) gain=.65f*gain+.35f*k*(u/2.4f)/denom(u/2.4f,k);
                if(mode<3 && raw("SLOPE")>.5f)gain*=(mode==0?1.f:mode==1?u:u*u)/denom(u,1.41f);
                const float db=juce::Decibels::gainToDecibels(gain,-24.f);
                const float yy=y+h*std::clamp((12.f-db)/36.f,0.f,1.f);
                if (i==0)path.startNewSubPath(x,yy); else path.lineTo(x+w*i/220.f,yy);
            }
            nodes.emplace_back(x+w*std::log(cutoff/20.f)/std::log(1000.f),y+h*.5f*(1-get("RESONANCE")));
        }
        else
        {
            auto pts=envelopePoints();
            nodes.assign(pts.begin(),pts.end());
            path.startNewSubPath(x,b);
            path.lineTo(pts[0]);
            path.quadraticTo(pts[0].x+(pts[1].x-pts[0].x)*.32f,pts[1].y,pts[1].x,pts[1].y);
            path.lineTo(pts[2]); path.quadraticTo(pts[2].x+(pts[3].x-pts[2].x)*.41f,b,pts[3].x,b);
        }
        auto fill=path;fill.lineTo(path.getCurrentPosition().x,b);fill.lineTo(x,b);fill.closeSubPath();
        g.setGradientFill(juce::ColourGradient(C(0x888d0df5),0,y,C(0x05b44bff),0,b,false));g.fillPath(fill);
        line(g,path,11,C(0x138c00eb));line(g,path,3.65f,C(0xff7500ca));
        for(auto pt:nodes)dot(pt);
    }
    for (auto id:parameterIDs()) if(processor.isLocked(id))
    { text(g,"LOCK",{area.getRight()-52,y,54,20},14,plum);break; }
}

void LOLAudioProcessorEditor::mouseDown(const juce::MouseEvent& e)
{
    // Do not eat host keyboard events. A click outside the search field
    // should also end text entry without transferring focus to another widget.
    if(search.hasKeyboardFocus(true) && e.originalComponent!=&search
       && !search.isParentOf(e.originalComponent)) search.giveAwayKeyboardFocus();
}

void LOLAudioProcessorEditor::toggleWaveEditor()
{
    if(waveEditor)
    {
        waveEditor.reset();
        edit.setButtonText("Edit Wave");
        timbreGraph.setVisible(page==0);
        graphKey=-1;
        updateControls();
    }
    else
    {
        waveEditor=std::make_unique<LOLWaveEditor>(audioProcessor);
        waveEditor->applied=[this]{graphKey=-1;markCustom();};
        timbreGraph.setVisible(false);
        canvas.addAndMakeVisible(*waveEditor);
        waveEditor->setBounds(timbrePanel().reduced(14,18).withTop(timbreHeader().getBottom()+2));
        keepHostKeys(*waveEditor);
        edit.setButtonText("Done");
    }
    canvas.repaint(timbrePanel());
}

void LOLAudioProcessorEditor::place(juce::Component& item,int section,Rect rect)
{
    canvas.addChildComponent(item);
    item.setBounds(rect);
    if(section>=0) pages[(size_t)section].push_back(&item);
    else item.setVisible(true);
}
void LOLAudioProcessorEditor::button(Button& b,juce::String name,int section,Rect rect,std::function<void()> action)
{
    b.setButtonText(name); b.setName(name);
    b.onClick=std::move(action);place(b,section,rect);
}
void LOLAudioProcessorEditor::choice(Box& box,const char* id,int section,Rect rect)
{
    auto* p=audioProcessor.parameters.getParameter(id);
    box.setName(p->getName(64));box.addItemList(p->getAllValueStrings(),1);
    place(box,section,rect);
    // Observe the control before its attachment writes the parameter.
    // On host restore the parameter already matches the incoming selection.
    box.getProperties().set("soundChoice",id);
    box.addListener(this);
    boxes.push_back(std::make_unique<APVTS::ComboBoxAttachment>(audioProcessor.parameters,id,box));
}
void LOLAudioProcessorEditor::comboBoxChanged(Box* box)
{
    auto* p=audioProcessor.parameters.getParameter(box->getProperties()["soundChoice"].toString());
    if(p && box->getSelectedItemIndex()!=juce::roundToInt(p->convertFrom0to1(p->getValue())))
        markCustom();
}
void LOLAudioProcessorEditor::buttonClicked(juce::Button* b)
{
    if(b==&sync && sync.getToggleState()!=(raw("SYNC")>.5f))markCustom();
}
void LOLAudioProcessorEditor::knob(const char* id,const char* name,int section,int cx,int y,int w,int h)
{
    auto k=std::make_unique<Knob>();

    auto& s=k->dial;
    s.setName(name);
    s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    s.setRotaryParameters(juce::MathConstants<float>::pi*1.22f,juce::MathConstants<float>::pi*2.78f,true);
    s.setTextBoxStyle(juce::Slider::NoTextBox,true,0,0);
    place(s,section,{cx-w/2,y,w,h});
    bindDial(*k,id);
    auto* dial=k.get();
    s.onDragStart=[this]{markCustom();};
    s.lock=[this,dial]{ audioProcessor.setLocked(dial->id,!audioProcessor.isLocked(dial->id)); };
    s.menu=[this,dial,&s]{
        if (auto* ctx=getHostContext())
            if(auto menu=ctx->getContextMenuForParameter(audioProcessor.parameters.getParameter(dial->id)))
                menu->showNativeMenu(getLocalPoint(&s,s.getLocalBounds().getCentre()));
    };
    knobs.push_back(std::move(k));
}

void LOLAudioProcessorEditor::bindDial(Knob& k,const char* id)
{
    k.attachment.reset();
    k.id=id;
    auto& s=k.dial;
    s.getProperties().set("locked",audioProcessor.isLocked(id));
    k.attachment=std::make_unique<APVTS::SliderAttachment>(audioProcessor.parameters,id,s);
    s.textFromValueFunction=[key=juce::String(id)](double v)
    {
        if(key.endsWith("ATTACK")||key.endsWith("DECAY")||key.endsWith("RELEASE"))return v<1?juce::String(juce::roundToInt(v*1000))+" ms":juce::String(v,2)+" s";
        if(key.endsWith("_RATE")) return juce::String(v,2)+" Hz";
        if(key=="MATCH_DB") return juce::String(v,1)+" dB";
        if(key=="UNI_DETUNE" && v<0) return juce::String("Auto");
        if(key=="DETUNE"||key=="UNI_DETUNE"||key.startsWith("DRIFT_")) return juce::String(v,1)+" ct";
        if(key=="REV_PREDELAY") return juce::String(v,1)+" ms";
        if(key=="REV_LOW_CUT"||key=="REV_HIGH_CUT")
        {
            if(v<.5 || v>19999.5)return juce::String("Off");
            return v>=1000 ? juce::String(v/1000.,2)+" kHz" : juce::String(juce::roundToInt(v))+" Hz";
        }
        if(key=="FM_RATIO") return juce::String(v,2)+"x";
        return juce::String(juce::roundToInt(v*100))+"%";
    };
    s.repaint();
}

void LOLAudioProcessorEditor::toggleLocalEnvelope()
{
    if (selectedEnvelope==0) return;
    const auto* key=lol::localIds[selectedEnvelope-1];
    if (audioProcessor.isLocked(key))return;
    if (raw(key)<.5f)
    {
        // A newly detached oscillator starts from the current shared sound.
        // Leave an edited bank intact when linking and detaching again.
        const auto& ids=lol::envelopeIds[selectedEnvelope];
        bool untouched=true;
        for(auto* id:ids)
        {
            const auto* p=audioProcessor.parameters.getParameter(id);
            if(std::abs(p->getValue()-p->getDefaultValue())>.00001f)untouched=false;
        }
        if(untouched)
            for(size_t j=0;j<4;++j)
                if(!audioProcessor.isLocked(ids[j]))setParameter(ids[j],raw(lol::envelopeIds[0][j]));
    }
    setParameter(key,raw(key)>.5f?0.f:1.f);
    markCustom();
    updateEnvelopeBank();
}

void LOLAudioProcessorEditor::updateEnvelopeBank()
{
    const bool main=selectedEnvelope==0;
    const bool local=!main && raw(lol::localIds[selectedEnvelope-1])>.5f;
    const size_t bank=local ? selectedEnvelope : 0;
    for(size_t i=0;i<4;++i)
    {
        envelopeTabs[i].setToggleState(selectedEnvelope==i,juce::dontSendNotification);
        auto& control=*envelopeDials[i];
        if(envelopeGraph.envelopeBank!=bank)
            bindDial(control,lol::envelopeIds[bank][i]);
        control.dial.setEnabled(main||local);
        control.dial.setAlpha(main||local ? 1.f : .62f);
    }
    envelopeLink.setEnabled(!main);
    envelopeLink.setToggleState(local,juce::dontSendNotification);
    envelopeLink.setButtonText(main?"Shared":local?"Local":"Linked");
    envelopeGraph.setEnabled(main||local);
    if(envelopeGraph.envelopeBank!=bank)
    {
        envelopeGraph.envelopeBank=bank;
        envelopeGraph.repaint();
    }
}

LOLAudioProcessorEditor::LOLAudioProcessorEditor(LOLAudioProcessor& p)
    : juce::AudioProcessorEditor(&p),audioProcessor(p),
      timbreGraph(p,LOLGraph::Type::timbre),filterGraph(p,LOLGraph::Type::filter),envelopeGraph(p,LOLGraph::Type::envelope),
      list("Presets",this),tips(this,720)
{
    setOpaque(true);
    setLookAndFeel(&look);
    canvas.draw=[this](G& g){
        if(page<0) return;
        // Offscreen rounding must not invalidate all five DPI caches.
        const float physical=(float)g.getInternalContext().getPhysicalPixelScaleFactor();
        if(!capturingPage)viewportScale=std::clamp(physical,1152.f/1672.f,1.5f);
        const float scale=capturingPage && surfaceScale>0 ? surfaceScale
                          : std::clamp(std::ceil(physical*4.f-.001f)*.25f,1.f,3.f);
        if(scale!=surfaceScale)
        {
            paper={};
            surfaceScale=scale;
        }
        // Cache lazily at the device density. The common strips survive page
        // changes, and a repaint of the scope never touches the centre/footer.
        auto layer=[&](int section,int top,int height)
        {
            if(!g.clipRegionIntersects(juce::Rectangle<int>(0,top,1672,height))) return;
            auto& image=paper[(size_t)section];
            if(!image.isValid())
            {
                image=juce::Image(juce::Image::RGB,(int)std::ceil(1672*scale),(int)std::ceil(height*scale),true);
                G bg(image);
                bg.addTransform(juce::AffineTransform::translation(0,-(float)top).scaled(scale));
                drawBase(bg,section);
                ++layerBuilds;
            }
            g.drawImageTransformed(image,juce::AffineTransform::scale(1.f/scale).translated(0,(float)top));
        };
        layer(5,0,88);layer(page,88,548);layer(6,636,305);
        drawLabels(g);
    };
    addAndMakeVisible(canvas);canvas.setBounds(0,0,1672,941);
    scope.draw=[this](G& g){drawScope(g);};
    place(scope,-1,{552,14,380,58});
    const char* labels[]={"SOUND","MOTION","FX","POWER","PRESETS"};
    const int edges[]={950,1097,1246,1366,1502,1663};
    for(int i=0;i<5;++i)
        button(tabs[(size_t)i],labels[i],-1,{edges[i],8,edges[i+1]-edges[i],70},[this,i]{showPage(i);});
    button(presetTitle,"Custom",-1,{241,15,236,55},[this]{showPage(4);});
    presetTitle.setComponentID("presetTitle");
    presetTitle.setTooltip("Open Presets");
    auto step=[this](int d){
        const int count=page==4?getNumRows():(int)presetItems.size();
        if(count==0)return;
        auto idAt=[this](int i){return page==4?rows[(size_t)i]:presetItems[(size_t)i].id;};
        int targetIndex=d<0?count-1:0;
        for(int i=0;i<count;++i)
            if(idAt(i)==shownPresetId){targetIndex=(i+d+count)%count;break;}
        selectPreset(idAt(targetIndex));
    };
    button(previous,"<",-1,{198,17,45,51},[step]{step(-1);});
    button(next,">",-1,{475,17,45,51},[step]{step(1);});
    library=presetFolder();
    refreshPresets();
    const char* ids[]={"SHAPE_A","SHAPE_B","SHAPE_C"};
    for (int i=0;i<3;++i)
    {
        auto& box=shapes[(size_t)i];
        box.setComponentID("wave");
        choice(box,ids[i],0,{135,111+i*65,224,59});
        button(enables[(size_t)i],juce::String("OSC ")+juce::String::charToString((juce::juce_wchar)('A'+i)),
               0,{21,115+i*65,110,51},[this,i]{
            const char* level=i==0?"OSC_A_LEVEL":i==1?"OSC_B_LEVEL":"OSC_C";
            float old=i==2?std::max(raw(level),raw("OSC_C_LEVEL")):raw(level);
            if(old>0) previousLevels[(size_t)i]=old;
            if(i==2) setParameter("OSC_C_LEVEL",0);
            setParameter(level,old>0?0.f:previousLevels[(size_t)i]);
            if(old<=0 && i<2 && (i==0?raw("OSC_MIX")>.999f:raw("OSC_MIX")<.001f))setParameter("OSC_MIX",.5f);
            markCustom();
        });
        enables[(size_t)i].setComponentID("osc");
        enables[(size_t)i].setTooltip("Toggle oscillator");
    }
    knob("FM","FM",0,77,319,111,148);
    knob("SUB","SUB",0,191,319,111,148);
    knob("UNISON","UNISON",0,305,319,111,148);
    knob("NOISE","NOISE",0,105,474,128,139);
    button(bright,"",0,{233,525,100,51},[this]{
        int current=(int)raw("SHAPE_A");
        if(current!=4) previousShape=current;
        setParameter("SHAPE_A",current==4?(float)previousShape:4.f);markCustom();
    });
    bright.setComponentID("switch");bright.setName("Bright");bright.setTooltip("Bright waveform on OSC A");
    place(timbreGraph,0,{397,158,690,392});
    place(filterReadout,0,{1273,102,244,31});
    filterReadout.draw=[this](G& g){
        text(g,juce::String(juce::roundToInt(raw("CUTOFF")))+" Hz    Res "+juce::String(juce::roundToInt(raw("RESONANCE")*100))+"%",
             {0,0,244,31},17,plum);
    };
    place(filterGraph,0,{1160,171,484,143});
    place(envelopeGraph,0,{1130,404,523,94});
    const char* bankNames[]={"Main","A","B","C"};
    for (size_t i=0;i<4;++i)
    {
        const int x=i==0?1250:1280+58*(int)i;
        button(envelopeTabs[i],bankNames[i],0,{x,358,i==0?86:56,45},[this,i]{
            selectedEnvelope=i;
            updateEnvelopeBank();
        });
        envelopeTabs[i].setTooltip(i==0?"Shared amplitude envelope":"Select oscillator, then click Linked to detach its ADSR");
    }
    button(envelopeLink,"Shared",0,{1515,358,125,45},[this]{toggleLocalEnvelope();});
    envelopeLink.setTooltip("Linked follows Main. Click to switch between the shared and local envelopes.");
    for(auto* graph:{&timbreGraph,&filterGraph,&envelopeGraph})
        graph->onEdit=[this]{markCustom();};
    button(edit,"Edit Wave",0,timbreEditBounds(),[this]{toggleWaveEditor();});
    button(randomFilter,"Random",0,{1523,98,112,39},[this]{audioProcessor.randomizeFilter();markCustom();});
    const char* modes[]={"LOW","BAND","HIGH","NOTCH","FORMANT"};
    for(int i=0;i<5;++i)
        button(filters[(size_t)i],modes[i],0,{1131+i*102,133,i==4?114:102,43},[this,i]{
            setParameter("FILTER_TYPE",(float)i);markCustom();
        });
    const char* env[]={"ATTACK","DECAY","SUSTAIN","RELEASE"};
    for(int i=0;i<4;++i)
    {
        knob(env[i],i==0?"A":i==1?"D":i==2?"S":"R",0,1198+i*126,498,120,122);
        envelopeDials[(size_t)i]=knobs.back().get();
    }

    // Modulation and arpeggiator. The display is a view of both LFOs.
    place(motionView,1,{53,160,965,162});
    motionView.draw=[this](G& g){
        for(int i=0;i<2;++i)
        {
            float rate=raw("SYNC")>.5f?(i?audioProcessor.effectiveLfo2Rate.load():audioProcessor.effectiveLfoRate.load())
                                        :raw(i?"LFO2_RATE":"LFO_RATE");
            float depth=i?raw("LFO2_DEPTH"):raw("LFO");
            text(g,juce::String(rate,2)+" Hz",{837.f,29.f+i*76,118,28},18,plum,J::centredRight);
            juce::Path curve;
            for(int j=0;j<=240;++j)
            {
                float t=j/240.f,yy=44.f+i*76-30*depth*std::sin(6.283185f*(rate*t-lfoPhase[(size_t)i]));
                if(j==0)curve.startNewSubPath(0,yy);else curve.lineTo(t*823,yy);
            }
            line(g,curve,8,C(0x24af18fa));line(g,curve,3,i?plum:violet);
        }
    };
    choice(target,"LFO2_TARGET",1,{778,99,235,59});
    button(sync,"Tempo Sync",1,{551,99,205,59},[]{});
    sync.setClickingTogglesState(true);
    sync.addListener(this);
    syncLink=std::make_unique<APVTS::ButtonAttachment>(p.parameters,"SYNC",sync);
    choice(arp,"ARP_MODE",1,{1096,173,523,67});
    choice(speed,"ARP_RATE",1,{1096,251,254,64});
    choice(octaves,"ARP_OCT",1,{1362,251,257,64});
    const char* modIds[]={"LFO","LFO_RATE","LFO2_DEPTH","LFO2_RATE","FENV","PITCH_ENV","MOVEMENT"};
    const char* modText[]={"FILTER LFO","SPEED","LFO 2","SPEED 2","FILTER ENV","PITCH ENV","MOVEMENT"};
    for(int i=0;i<7;++i)knob(modIds[i],modText[i],1,101+147*i,394,144,195);
    const char* driftIds[]={"DRIFT_A","DRIFT_B","DRIFT_C"};
    const char* driftNames[]={"DRIFT A","DRIFT B","DRIFT C"};
    for(int i=0;i<3;++i)
    {
        knob(driftIds[i],driftNames[i],1,1130+147*i,394,144,195);
        knobs.back()->dial.setTooltip("Independent analog drift in cents. Zero is stable.");
    }
    knob("DRIFT_RATE","DRIFT RATE",1,1571,394,144,195);
    knobs.back()->dial.setTooltip("Average frequency of the independent smooth pitch changes");

    const char* spaceIds[]={"CHORUS","DELAY","REVERB","REV_SIZE","REV_DECAY","REV_PREDELAY","REV_LOW_CUT","REV_HIGH_CUT"};
    const char* spaceLabels[]={"CHORUS","DELAY","REVERB","SIZE","DECAY","PRE-DELAY","LOW CUT","HIGH CUT"};
    const char* hints[]={"Chorus mix","Ping-pong delay","Reverb mix","Depth and spacing of early reflections",
        "Approximate decay time of the reverb tail","Wait before the first reflections","Remove lows from the reverb only","Soften highs in the reverb only"};
    for(int i=0;i<8;++i)
    {
        knob(spaceIds[i],spaceLabels[i],2,123+i*203,140,179,187);
        knobs.back()->dial.setTooltip(hints[i]);
    }
    const char* fxIds[]={"DRIVE","FOLD","FM_DEEP","FM_RATIO","PLUCK","OSC_MIX","OSC_C","DETUNE"};
    const char* fxLabels[]={"DRIVE","FOLD","DEEP FM","RATIO","PLUCK","A / B MIX","OSC C","DETUNE"};
    for(int i=0;i<8;++i)knob(fxIds[i],fxLabels[i],2,123+i*203,395,179,204);

    choice(distortion,"DIST_TYPE",3,{40,156,217,58});
    choice(slope,"SLOPE",3,{40,257,217,58});
    const char* uniIds[]={"UNISON","UNI_DETUNE","UNI_STEREO","UNI_SPREAD"};
    const char* uniNames[]={"AMOUNT","DETUNE","STEREO","SPREAD"};
    const char* uniHints[]={"Unison mix for OSC A, also on Sound","Outer voices in cents. Auto follows Amount.",
                           "Zero centres all unison copies","Separation of the inner and outer pitch pairs"};
    for(int i=0;i<4;++i)
    {
        knob(uniIds[i],uniNames[i],3,332+128*i,158,124,165);
        knobs.back()->dial.setTooltip(uniHints[i]);
    }
    place(meter,3,{885,159,710,147});
    meter.draw=[this](G& g){
        for(int i=0;i<3;++i)
        {
            text(g,i==0?"LOW":i==1?"MID":"HIGH",{0,9.f+46*i,94,34},20);
            const float val=audioProcessor.ottMeter[(size_t)i].load();
            for(int j=0;j<36;++j)
            {
                g.setColour(j<val*36?violet:C(0xffd6c3e9));
                g.fillRoundedRectangle(102.f+j*16,13.f+46*i,11,26,5);
            }
        }
    };
    const char* powerIds[]={"SUPER","MORPH","DIST","OTT","MATCH_DB"};
    const char* powerText[]={"SUPERSAW","MORPH","DISTORTION","OTT","LEVEL MATCH"};
    for(int i=0;i<5;++i) knob(powerIds[i],powerText[i],3,190+323*i,365,254,245);

    // The browser and header navigation only enumerate local user files.
    place(search,4,{50,170,363,57});
    search.setColour(juce::TextEditor::backgroundColourId,juce::Colours::transparentBlack);
    search.setTextToShowWhenEmpty("Search sounds...",plum);search.setFont(font(22,false));
    search.setJustification(J::centredLeft);search.setIndents(18,6);
    search.onTextChange=[this]{rebuild();};
    button(init,"Init",4,{40,246,186,64},[this]{initSound();});
    init.setTooltip("Start from one dry sine oscillator (respects locks)");
    button(rescan,"Rescan",4,{230,246,190,64},[this]{refreshPresets();rebuild();});
    button(onlyFavourites,"Favourites only",4,{40,332,380,61},[this]{rebuild();});
    onlyFavourites.setClickingTogglesState(true);
    button(surprise,"Random preset",4,{40,523,380,63},[this]{
        if(rows.empty())return;
        int n=juce::Random::getSystemRandom().nextInt(getNumRows());
        if(rows.size()>1 && rows[(size_t)n]==shownPresetId)n=(n+1)%getNumRows();
        selectPreset(rows[(size_t)n]);
    });
    place(list,4,{486,164,543,432});
    list.setRowHeight(54);
    list.setColour(juce::ListBox::backgroundColourId,juce::Colours::transparentBlack);
    list.setMultipleSelectionEnabled(false);
    place(preview,4,{1101,160,520,320});
    preview.draw=[this](G& g){
        text(g,presetTitle.getButtonText(),{0,0,520,64},33);
        const char* ids2[]={"FM","UNISON","PLUCK","REVERB"};
        for(int i=0;i<4;++i)
        {
            const float y=81.f+56*i;
            text(g,ids2[i],{7,y,110,38},19,ink,J::centredLeft);
            float v=raw(ids2[i]);
            g.setColour(C(0xffd8c6ec));g.fillRoundedRectangle(124,y+13,256,12,6);
            g.setColour(violet);g.fillRoundedRectangle(124,y+13,256*v,12,6);
            text(g,juce::String(juce::roundToInt(v*100))+"%",{382,y,136,38},19,plum);
        }
    };
    button(favourite,"Favourite",4,{1103,516,249,67},[this]{
        int id=shownPresetId;if(id<1000)return;
        auto fav=favourites();juce::String item(id);
        if(fav.contains(item)) fav.removeString(item);else fav.add(item);
        audioProcessor.parameters.state.setProperty("favoritePresets",fav.joinIntoString(";"),nullptr);rebuild();
    });
    button(remove,"Delete",4,{1363,516,253,67},[this]{deleteSelected();});

    const char* macroIds[]={"MACRO_WOBBLE","MACRO_DIRT","MACRO_WIDTH","MACRO_SPACE"};
    const char* macroNames[]={"WOBBLE","DIRT","WIDTH","SPACE"};
    for(int i=0;i<4;++i)knob(macroIds[i],macroNames[i],-1,171+256*i,651,244,264);
    for(int i=0;i<7;++i) family.addItem(variation::names[i],i+1);
    family.setSelectedId(juce::jlimit(1,7,(int)p.parameters.state.getProperty("pearlFamily",3)),juce::dontSendNotification);
    family.onChange=[this]{audioProcessor.parameters.state.setProperty("pearlFamily",family.getSelectedId(),nullptr);};
    place(family,-1,{1140,694,212,49});
    button(generate,"GENERATE",-1,{1358,694,168,49},[this]{startVariation(false);});
    generate.setComponentID("generate");
    button(mutate,"MUTATE",-1,{1138,787,347,121},[this]{startVariation(true);});
    mutate.setComponentID("hero");
    place(chaos,-1,{1223,744,219,40});chaos.setRange(0,100,1);
    chaos.setSliderStyle(juce::Slider::LinearHorizontal);
    chaos.setTextBoxStyle(juce::Slider::NoTextBox,true,0,0);
    chaos.setName("Chaos");chaos.setDoubleClickReturnValue(true,50);
    place(amount,-1,{1449,744,80,40});amount.setFont(font(22));amount.setJustificationType(J::centred);
    chaos.onValueChange=[this]{
        amount.setText(juce::String((int)chaos.getValue())+"%",juce::dontSendNotification);
        audioProcessor.parameters.state.setProperty("pearlChaos",chaos.getValue(),nullptr);
    };
    chaos.setValue((double)p.parameters.state.getProperty("pearlChaos",50),juce::dontSendNotification);chaos.onValueChange();
    button(undo,"Undo",-1,{1500,791,135,53},[this]{audioProcessor.undoMutate();markCustom();});
    button(save,"Save",-1,{1500,851,135,53},[this]{savePreset();});
    undo.setComponentID("undo");save.setComponentID("save");
    place(feedback,-1,{1342,650,269,41});feedback.setFont(font(17));feedback.setJustificationType(J::centred);
    feedback.setColour(juce::Label::textColourId,plum);

    // Discard the old editor-only preference on migration. Never store a size.
    p.parameters.state.removeProperty("uiScale",nullptr);
    setResizeLimits(1152,648,1152,648);
    setResizable(false,false);
    setSize(1152,648);
    for(size_t i=0;i<hann.size();++i)
        hann[i]=.5f-.5f*std::cos(.01229586f*(float)i);
    canvas.addChildComponent(slide);
    slide.setBounds(0,88,1672,548);
    slide.setOpaque(true);
    slide.draw=[this](G& g){
        const auto& image=slideFrame.isValid()?slideFrame:slideFrom;
        if(image.isValid())inlay(g,image,slide.getLocalBounds().toFloat(),1.f);
    };
    keepHostKeys(*this);
    canvas.addMouseListener(this,true);
    search.onReturnKey=search.onEscapeKey=[this]{search.giveAwayKeyboardFocus();};
    showPage(0);
    timerCallback();
    startTimerHz(60);
}
LOLAudioProcessorEditor::~LOLAudioProcessorEditor()
{
    stopTimer();
    if(active)active->stop.store(true);
    worker.removeAllJobs(true,-1);
    canvas.removeMouseListener(this);
    sync.removeListener(this);
    for(const auto& section:pages)
        for(auto* c:section)
            if(auto* box=dynamic_cast<Box*>(c))box->removeListener(this);
    waveEditor.reset();
    list.setModel(nullptr);
    setLookAndFeel(nullptr);
}
void LOLAudioProcessorEditor::resized()
{
    // Logical bounds stay fixed. JUCE owns the host's per-monitor DPI transform.
    canvas.setTransform(juce::AffineTransform::scale(1152.f/1672.f,648.f/941.f));
}
void LOLAudioProcessorEditor::paint(G& g){g.fillAll(pale);}
juce::Image LOLAudioProcessorEditor::capturePage(float scale)
{
    const int w=juce::roundToInt(1672*scale), h=juce::roundToInt(w*548.f/1672.f);
    juce::Image out(juce::Image::ARGB,w,h,false,juce::SoftwareImageType{});
    G g(out);
    g.fillAll(pale);
    g.addTransform(juce::AffineTransform::translation(0,-88).scaled(w/1672.f,h/548.f));
    juce::ScopedValueSetter<bool> guard(capturingPage,true);
    canvas.paintEntireComponent(g,true);
    return out;
}

void LOLAudioProcessorEditor::showPage(int n)
{
    switchPage(n,isShowing());
}

void LOLAudioProcessorEditor::switchPage(int n,bool animate)
{
    if(n<0||n>4||n==page)return;
    const int from=page;
    const bool moving=slide.isVisible();
    const bool reverse=moving && n==carousel.origin;
    const float scale=moving ? slideFrom.getWidth()/1672.f : viewportScale;
    const bool transition=animate && from>=0;
    if(transition)
    {
        if(!moving)slideFrom=capturePage(scale);
        else if(reverse)slideFrom=slideTo;
        else if(slideFrame.isValid())slideFrom=slideFrame;
    }
    // Never capture an overlay recursively or stack callbacks on fast clicks.
    slide.setVisible(false);
    if(waveEditor)toggleWaveEditor();
    if(search.hasKeyboardFocus(true))search.giveAwayKeyboardFocus();
    page=n;graphKey=-1;
    for(int i=0;i<5;++i)
    {
        for(auto* c:pages[(size_t)i]) c->setVisible(page==i);
        tabs[(size_t)i].setToggleState(page==i,juce::dontSendNotification);
    }
    if(page==4){refreshPresets();rebuild();}
    else updateNavigation();
    updateControls();
    if(transition)
    {
        slideTo=capturePage(scale);
        const double now=juce::Time::getMillisecondCounterHiRes()*.001;
        carousel.begin(now,from,n,slideFrom.getWidth(),moving,reverse);
        slideFrame={};
        slide.toFront(false);
        slide.setVisible(true);
        if(reverse)stepCarousel(now);
    }
    else finishCarousel();
    canvas.repaint(0,88,1672,548);
}

void LOLAudioProcessorEditor::stepCarousel(double now)
{
    if(!slide.isVisible())return;
    if(!carousel.advance(now)){finishCarousel();return;}
    const int w=slideFrom.getWidth(),h=slideFrom.getHeight();
    if(!slideFrame.isValid())
        slideFrame=juce::Image(juce::Image::ARGB,w,h,false,juce::SoftwareImageType{});
    juce::Image::BitmapData a(slideFrom,juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData b(slideTo,juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData dst(slideFrame,juce::Image::BitmapData::writeOnly);
    carousel.render({a.data,w,h,a.lineStride},{b.data,w,h,b.lineStride},dst.data,dst.lineStride,now);
    slide.repaint();
}

void LOLAudioProcessorEditor::finishCarousel()
{
    slide.setVisible(false);
    slideFrom={};slideTo={};slideFrame={};
}

void LOLAudioProcessorEditor::drawBase(G& g,int section)
{
    gradient(g,{0,0,1672,941},C(0xfff8eeeb),C(0xfff5e8ec),C(0xfff1e0e0));
    g.fillRect(0,0,1672,941);
    canvasGrain(g,.48f);
    if(section==5)
    {
        panel(g,{5,3,1662,79},38,3);
        capsule(g,{541,9,400,65});
    }
    else if(section==6)
    {
        panel(g,{9,642,1090,287},66,5);
        panel(g,{1116,642,546,287},55,4);
        capsule(g,{1449,748,80,32});
    }
    else if(section==0)
    {
        panel(g,{9,97,364,526});
        // The Gradient reference uses the separate unlabelled linen panel.
        inlay(g,materials().relief,timbrePanel().toFloat(),1.f);
        panel(g,{1116,97,546,244},46);
        panel(g,{1116,354,546,270},46);
        g.setColour(plum.withAlpha(.15f));g.drawHorizontalLine(308,38,343);
        juce::Path divider;
        divider.startNewSubPath(200,476);
        divider.cubicTo(174,537,216,541,190,607);
        line(g,divider,2,C(0x53a969cb));
    }
    else if(section==1)
    {
        panel(g,{10,96,1033,247});panel(g,{1059,96,603,247});
        panel(g,{10,355,1652,267},60);
    }
    else if(section==2)
    {
        panel(g,{10,96,1652,247});panel(g,{10,359,1652,265});
    }
    else if(section==3)
    {
        panel(g,{10,96,790,245});panel(g,{818,96,844,245});
        panel(g,{10,355,1652,268});
    }
    else
    {
        panel(g,{10,96,444,528});panel(g,{467,96,580,528});panel(g,{1060,96,602,528});
        capsule(g,{44,166,376,65});
    }
    canvasGrain(g,.19f);
}
void LOLAudioProcessorEditor::drawLabels(G& g)
{
    const auto clip=g.getClipBounds();
    if(clip.getY()<81 && clip.getX()<203)logo(g);
    if(clip.getBottom()<91)return;
    if(page==0)
    {
        const auto row=timbreHeader();
        if(clip.intersects(row.expanded(14,3)))
            title(g,"TIMBRE",(float)row.getX(),(float)row.getCentreY()-17.f);
        if(timbrePanel().contains(clip))return;
        title(g,"FILTER",1140,101);title(g,"ADSR",1140,363);
        text(g,"BRIGHT",{209,485,146,36},24);
        const char* axis[]={"20 Hz","100 Hz","1 kHz","10 kHz","20 kHz"};
        const float ax[]={1186,1279,1432,1560,1625};
        for(int i=0;i<5;++i)text(g,axis[i],{ax[i]-31,305,62,23},16,ink);
        for(int i=0;i<7;++i)text(g,juce::String(12-6*i),{1129,173.f+i*19.8f,37,20},17,ink);
    }
    else if(page==1)
    {
        title(g,"MODULATION",50,113);title(g,"ARPEGGIATOR",1100,113);
    }
    else if(page==2)
    {
        title(g,"SPACE",55,102);title(g,"TONE",55,366);
    }
    else if(page==3)
    {
        title(g,"UNISON  /  OSC A",292,109);
        text(g,"DISTORTION",{40,118,217,36},20);
        text(g,"FILTER SLOPE",{40,219,217,36},20);
        title(g,"OTT  /  BAND LEVELS",859,113);
    }
    else
    {
        title(g,"MY SOUNDS",51,118);title(g,"PRESETS",510,118);title(g,"CURRENT SOUND",1100,118);
        if(rows.empty())
        {
            const bool empty=presetItems.empty();
            text(g,empty?"No saved sounds yet":"No matching sounds",{486,310,543,44},26,ink);
            text(g,empty?"Use Save to add your first sound.":"Check the search and favourites filter.",
                 {486,362,543,36},20,plum);
        }
    }
    if(clip.getBottom()<640)return;
    title(g,"MUTATE 2.0",1146,654);
    text(g,"CHAOS",{1138,744,83,40},22);
}
void LOLAudioProcessorEditor::drawScope(G& g)
{
    juce::Path wave;
    for(int i=0;i<180;++i)
    {
        float y=activeScope?29-std::clamp(trace[(size_t)i*2]*80.f,-24.f,24.f):29.f;
        if(!i)wave.startNewSubPath(6,y);else wave.lineTo(6.f+i,y);
    }
    line(g,wave,5,C(0x23940eea));line(g,wave,2.f,violet);
    g.setColour(plum.withAlpha(.35f));g.drawVerticalLine(192,6,52);
    for(int i=0;i<30;++i)
    {
        float h=std::max(2.f,46*bars[(size_t)i]);
        R r(201+i*5.7f,51-h,4,h);gradient(g,r,C(0xffd828ff),violet,plum);
        g.fillRoundedRectangle(r,1.8f);
    }
}
void LOLAudioProcessorEditor::updateControls()
{
    undo.setEnabled(audioProcessor.canUndo() && !active);
    const auto& state=audioProcessor.parameters.state;
    const auto user=state.getProperty("userPreset","").toString();
    int id=0; // Old factory IDs stay in the project only.
    if(user.isNotEmpty())
        for(const auto& item:presetItems)
            if(item.name==user){id=item.id;break;}
    if(id!=shownPresetId)
    {
        showPresetName(id);
        if(page==4)
        {
            // A ListBox selection callback is already inside JUCE's row
            // update. Do not deselect or recreate the row under the mouse.
            const int row=list.getSelectedRow();
            if(row>=0 && row<getNumRows() && rows[(size_t)row]==id)
            {
                favourite.setToggleState(favourites().contains(juce::String(id)),juce::dontSendNotification);
                favourite.setEnabled(id>=1000);remove.setEnabled(id>=1000);
                preview.repaint();
            }
            else rebuild();
        }
    }
    const auto locks=state.getProperty("locked","").toString();
    if(locks!=lockState)
    {
        lockState=locks;
        for(auto& k:knobs)
        {
            bool locked=audioProcessor.isLocked(k->id);
            if((bool)k->dial.getProperties()["locked"]!=locked)
            {
                k->dial.getProperties().set("locked",locked);k->dial.repaint();
            }
        }
        if(page==0) {timbreGraph.repaint();filterGraph.repaint();envelopeGraph.repaint();}
    }
    if(page==0)
    {
        for(int i=0;i<5;++i)filters[(size_t)i].setToggleState((int)raw("FILTER_TYPE")==i,juce::dontSendNotification);
        float levels[]={raw("OSC_A_LEVEL"),raw("OSC_B_LEVEL"),std::max(raw("OSC_C"),raw("OSC_C_LEVEL"))};
        for(int i=0;i<3;++i) enables[(size_t)i].setToggleState(levels[i]>.0001f,juce::dontSendNotification);
        bright.setToggleState(raw("SHAPE_A")==4,juce::dontSendNotification);
        const std::array<float,4> filter {raw("FILTER_TYPE"),raw("SLOPE"),raw("CUTOFF"),raw("RESONANCE")};
        updateEnvelopeBank();
        const auto& keys=lol::envelopeIds[envelopeGraph.envelopeBank];
        const std::array<float,4> env {raw(keys[0]),raw(keys[1]),raw(keys[2]),raw(keys[3])};
        if(filter!=oldFilter) {oldFilter=filter;filterGraph.repaint();filterReadout.repaint();}
        if(env!=oldEnvelope) {oldEnvelope=env;envelopeGraph.repaint();}
    }
    if(waveEditor)waveEditor->sync();
    if(page==4)
    {
        const double key=raw("FM")+1.7*raw("UNISON")+2.3*raw("PLUCK")+3.1*raw("REVERB");
        if(key!=graphKey){graphKey=key;preview.repaint();}
    }
}

void LOLAudioProcessorEditor::timerCallback()
{
    if(active && active->ready.load(std::memory_order_acquire))finishVariation();
    const double now=juce::Time::getMillisecondCounterHiRes();
    const float dt=lastFrame==0 ? 1.f/60 : std::clamp((float)((now-lastFrame)*.001),.001f,.08f);
    lastFrame=now;
    stepCarousel(now*.001);
    ++tick;
    if(tick%3==0) updateControls();
    if(page==1)
    {
        std::array<float,2> rate=raw("SYNC")>.5f
            ? std::array<float,2>{audioProcessor.effectiveLfoRate.load(),audioProcessor.effectiveLfo2Rate.load()}
            : std::array<float,2>{raw("LFO_RATE"),raw("LFO2_RATE")};
        for(size_t i=0;i<2;++i) lfoPhase[i]=std::fmod(lfoPhase[i]+dt*rate[i],1.f);
        const std::array<float,4> routes {rate[0],rate[1],raw("LFO"),raw("LFO2_DEPTH")};
        if(routes!=lastRoutes || routes[2]>0 || routes[3]>0) motionView.repaint();
        lastRoutes=routes;
    }
    auto& p=audioProcessor;
    if(page==3)
    {
        auto levels=meterState;
        for(size_t i=0;i<3;++i) levels[i]=(int)std::ceil(36*p.ottMeter[i].load());
        if(levels!=meterState) {meterState=levels;meter.repaint();}
    }
    const int pos=p.scopePosition.load(std::memory_order_relaxed);
    float power=0;
    bool fresh=pos!=lastScopePosition;
    lastScopePosition=pos;
    for(int i=0;i<512;++i)
    {
        const auto idx=(pos+LOLAudioProcessor::scopeSize-512+i)%LOLAudioProcessor::scopeSize;
        float v=p.scope[(size_t)idx].load(std::memory_order_relaxed);
        fresh=fresh || v!=trace[(size_t)i];
        trace[(size_t)i]=v;
        power+=v*v;
    }
    staleTime=fresh?0.f:std::min(staleTime+dt,1.f);
    const float rms=staleTime>.25f?0.f:std::sqrt(power/512.f);
    const bool playing=rms>.000015f;
    timbreGraph.animate(playing?rms:0.f,dt);
    if(!playing && !activeScope) return;
    if(!playing) { activeScope=false;bars.fill(0);scope.repaint();return; }
    if(activeScope && (tick%2)!=0) return;
    activeScope=true;
    for(size_t i=0;i<512;++i) spectrum[i]=trace[i]*hann[i];
    fft.performFrequencyOnlyForwardTransform(spectrum.data(),true);
    for(int i=0;i<30;++i)
    {
        int begin=(int)std::pow(256.,i/30.);
        int end=std::max(begin+1,(int)std::pow(256.,(i+1)/30.));
        float peak=*std::max_element(spectrum.begin()+begin,spectrum.begin()+end);
        auto& current=bars[(size_t)i];
        current=std::max(current*.83f,std::clamp((juce::Decibels::gainToDecibels(peak/128.f)+72)/70,0.f,1.f));
    }
    scope.repaint();
}
void LOLAudioProcessorEditor::startVariation(bool isMutation)
{
    if(active)return;
    const float k=(float)chaos.getValue()*.01f;
    if(isMutation&&k==0){feedback.setText("Chaos is 0%",juce::dontSendNotification);return;}
    active=std::make_shared<Task>();
    family.setEnabled(false); chaos.setEnabled(false);
    active->request=variation::snapshot(audioProcessor,family.getSelectedId()-1,k,isMutation);
    generate.setEnabled(false); mutate.setEnabled(false);
    feedback.setText("Checking...",juce::dontSendNotification);
    unsigned seed=(unsigned)juce::Random::getSystemRandom().nextInt();
    worker.addJob([job=active,past=history,seed]{
        job->result=variation::search(job->request,past,seed,&job->stop);
        job->ready.store(true,std::memory_order_release);
    });
}
void LOLAudioProcessorEditor::finishVariation()
{
    auto job=std::move(active);
    generate.setEnabled(true);mutate.setEnabled(true);family.setEnabled(true);chaos.setEnabled(true);
    auto& result=job->result;
    if(result.patch.empty()){feedback.setText("No safe match",juce::dontSendNotification);return;}
    auto current=variation::snapshot(audioProcessor,job->request.family,job->request.chaos,false);
    if(current.source!=job->request.source || current.locks!=job->request.locks || current.waves!=job->request.waves)
    {
        feedback.setText("Edit kept",juce::dontSendNotification);return;
    }
    std::vector<std::pair<juce::RangedAudioParameter*,float>> changes;
    for(auto& [id,v]:result.patch)
    {
        auto* p=audioProcessor.parameters.getParameter(id.c_str());
        if (p && !current.locks.count(id) && current.source.at(id)!=v)
            changes.emplace_back(p,p->convertTo0to1(v));
    }
    audioProcessor.applyVariation(changes);
    variation::remember(history,result);
    markCustom();
    if(page==4)rebuild();
    feedback.setText(juce::String(variation::names[result.family])+(job->request.mutate?" edited":" ready"),juce::dontSendNotification);
}
void LOLAudioProcessorEditor::setParameter(const char* id,float v)
{
    if(auto* p=audioProcessor.parameters.getParameter(id))
    {
        float value=p->convertTo0to1(v);
        if(batching)
        {
            for(auto& entry:pending) if(entry.first==p){entry.second=value;return;}
            pending.emplace_back(p,value);return;
        }
        p->beginChangeGesture();p->setValueNotifyingHost(value);p->endChangeGesture();
    }
}
void LOLAudioProcessorEditor::commitBatch()
{
    batching=false;
    audioProcessor.applyVariation(pending);
    audioProcessor.clearMutateHistory();
    pending.clear();
}
juce::StringArray LOLAudioProcessorEditor::favourites() const
{
    return juce::StringArray::fromTokens(audioProcessor.parameters.state.getProperty("favoritePresets","").toString(),";","");
}
void LOLAudioProcessorEditor::updateNavigation()
{
    const bool any=page==4 ? !rows.empty() : !presetItems.empty();
    previous.setEnabled(any);next.setEnabled(any);
    surprise.setEnabled(!rows.empty());
}

void LOLAudioProcessorEditor::rebuild()
{
    rebuilding=true;
    rows.clear();rowNames.clear();
    auto fav=favourites();auto query=search.getText().trim();int selected=-1;
    const int current=shownPresetId;
    for(const auto& item:presetItems)
    {
        const int id=item.id;
        const auto& name=item.name;
        if(id<1000||!name.containsIgnoreCase(query))continue;
        if(onlyFavourites.getToggleState()&&!fav.contains(juce::String(id)))continue;
        if(id==current) selected=(int)rows.size();
        rows.push_back(id);rowNames.add(name);
    }
    list.updateContent();
    keepHostKeys(list);
    list.deselectAllRows();
    if(selected>=0)list.selectRow(selected);
    list.repaint();
    favourite.setToggleState(current>=1000 && fav.contains(juce::String(current)),juce::dontSendNotification);
    favourite.setEnabled(current>=1000);remove.setEnabled(current>=1000);
    updateNavigation();
    if(page==4)canvas.repaint(list.getBounds());
    preview.repaint();rebuilding=false;
}
void LOLAudioProcessorEditor::selectedRowsChanged(int row)
{
    if(rebuilding||row<0||row>=getNumRows())return;
    selectPreset(rows[(size_t)row]);
    preview.repaint();
}
void LOLAudioProcessorEditor::paintListBoxItem(int i,G& g,int w,int h,bool selected)
{
    if(i<0||i>=getNumRows())return;
    R r(4,3,w-8.f,h-6.f);
    if(selected) capsule(g,r,true);
    g.setColour(selected?white:violet.withAlpha(.65f));
    g.fillEllipse(21,h*.5f-4,8,8);
    text(g,rowNames[i],r.withTrimmedLeft(43).withTrimmedRight(44),22,selected?white:ink,J::centredLeft);
    if(favourites().contains(juce::String(rows[(size_t)i])))
        text(g,juce::String::charToString(0x2665),r.withTrimmedLeft(w-58.f),21,selected?white:violet);
}
void LOLAudioProcessorEditor::deleteSelected()
{
    int index=shownPresetId-1000;
    if(index<0||index>=userPresets.size())return;
    auto file=userPresets[index];
    juce::Component::SafePointer<LOLAudioProcessorEditor> safe(this);
    juce::AlertWindow::showOkCancelBox(juce::MessageBoxIconType::WarningIcon,"Delete preset?",
        file.getFileNameWithoutExtension(),"Delete","Cancel",this,
        juce::ModalCallbackFunction::create([safe,file](int ok){
            if(ok==1 && safe!=nullptr && file.deleteFile())
            {safe->markCustom();safe->refreshPresets();safe->rebuild();}
        }));
}
