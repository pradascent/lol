#include "PluginEditor.h"
#include "WaveEditor.h"
#include "PearlLook.inc"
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
    const float attack = 12.0f + get("ATTACK") * w * 0.25f;
    const float decay = attack + 12.0f + get("DECAY") * w * 0.25f;
    const float hold = decay + w * 0.18f;
    const float level = 12.0f + (1.0f - get("SUSTAIN")) * h;
    return { { { attack, 12.0f }, { decay, level }, { hold, level },
               { hold + 12.0f + get("RELEASE") * w * 0.22f, 12.0f + h } } };
}

std::vector<const char*> LOLGraph::parameterIDs() const
{
    if (type == Type::timbre) return { "OSC_MIX", "MOVEMENT" };
    if (type == Type::filter) return { "CUTOFF", "RESONANCE", "FILTER_TYPE" };
    return { "ATTACK", "DECAY", "SUSTAIN", "RELEASE" };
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
        const float levels[]={(1-mix)*raw("OSC_A_LEVEL"),mix*raw("OSC_B_LEVEL"),
                              std::max(raw("OSC_C"),raw("OSC_C_LEVEL"))};
        float phase[3],ratio[3]; int shape[3];
        int n=0;
        for (auto osc:{"A","B","C"})
        {
            auto id=juce::String("OSC_")+osc+"_";
            auto val=[&](juce::String key){return processor.parameters.getRawParameterValue(key)->load();};
            shape[n]=(int)val(juce::String("SHAPE_")+osc);
            phase[n]=val(id+"PHASE")/360;
            ratio[n]=std::exp2(val(id+"OCT")+val(id+"SEMI")/12+val(id+"FINE")/1200);
            ++n;
        }
        // Open oscillator cycle before the filter. Same waveform tables as playback.
        const float fm=raw("FM"), deep=raw("FM_DEEP"), fmRatio=raw("FM_RATIO");
        auto sample=[&](float t){
            float v=0;
            for (int j=0;j<3;++j)
            {
                double ph=t*ratio[j]+phase[j];
                if(j==1)ph+=movement*t*.01;
                if(j==0)ph+=fm*.045*std::sin(6.283185*t*ratio[1])
                             +deep*.65*std::sin(6.283185*t*fmRatio);
                v+=levels[j]*processor.previewWave(j,shape[j],ph);
            }
            return std::clamp(v/std::max(1.f,levels[0]+levels[1]+levels[2]),-1.f,1.f);
        };
        // Sample the oscillator tables once per path. The short symmetric
        // display filter softens vertical edges without altering playback.
        constexpr int count=360, pad=19;
        std::array<float,count+1+2*pad> values {};
        for(int i=-pad;i<=count+pad;++i)
            values[(size_t)(i+pad)]=sample(2.5f*i/count+(shape[0]==1?.5f:0.f));
        struct Point { float px,py,spread,tilt; };
        std::array<Point,count+1> curve {};
        const float amount=std::min(1.f,levels[0]+levels[1]+levels[2]);
        float displayPeak=.54f;
        for(int i=0;i<=count;++i)
        {
            float smooth=0;
            for(int j=-pad;j<=pad;++j) smooth+=values[(size_t)(i+j+pad)]*(pad+1-std::abs(j));
            smooth/=float((pad+1)*(pad+1));
            displayPeak=std::max(displayPeak,std::abs(smooth));
            const float u=i/(float)count;
            curve[(size_t)i]={x+w*u,smooth,
                amount*(32+9*std::abs(smooth)+3*energy)*std::min(1.f,24*std::min(u,1-u)),
                std::sin(15.7f*u+.28f)*amount};
        }
        for(auto& q:curve)
            q.py=y+h*(.5f-q.py/displayPeak*(.244f+.023f*energy));
        // A layered brush ribbon follows the actual mix, including Custom.
        auto band=[&](float t,int i){
            const auto& q=curve[(size_t)i];
            const float grain=std::sin(i*.15f+t*24)+.58f*std::sin(i*.36f+t*51);
            return P(q.px,q.py+q.spread*(t+.026f*grain+.15f*t*t*q.tilt));
        };
        auto wash=[&](float outer,float inner,C colour){
            juce::Path p;
            p.startNewSubPath(band(outer,0));
            for(int i=1;i<=count;++i)p.lineTo(band(outer,i));
            for(int i=count;i>=0;--i)p.lineTo(band(inner,i));
            p.closeSubPath();g.setColour(colour);g.fillPath(p);
        };
        if(amount>.0001f)
        {
            wash(-1.32f,1.52f,C(0x0f532486));
            wash(-1.12f,1.31f,C(0x1d7c32b5));
            wash(-1.f,1.f,C(0x42c07af6));
            wash(-.72f,.81f,C(0x73ad51f4));
            wash(-.39f,.49f,C(0x8c9920ed));
            wash(-.14f,.22f,C(0xbd6b05b8));
            for(int j=-13;j<=13;++j)
            {
                juce::Path filaments;
                const float t=j/13.f;
                filaments.startNewSubPath(band(t,0));
                for(int i=1;i<=count;++i)filaments.lineTo(band(t,i));
                C colour=(j==-9 || j==10)?C(0xfffee4b3):j%3 ? C(0xfffff2fe):C(0xff6001c7);
                line(g,filaments,j==-9||j==10?2.3f:1.18f,colour.withAlpha(.13f+.45f*std::abs(t)));
            }
        }
        juce::Path core;
        core.startNewSubPath(curve[0].px,curve[0].py);
        for(int i=1;i<=count;++i)core.lineTo(curve[(size_t)i].px,curve[(size_t)i].py);
        line(g,core,3.2f,C(0xc87c04cc));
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
    boxes.push_back(std::make_unique<APVTS::ComboBoxAttachment>(audioProcessor.parameters,id,box));
    box.onChange=[this]{markCustom();};
}
void LOLAudioProcessorEditor::knob(const char* id,const char* name,int section,int cx,int y,int w,int h)
{
    auto k=std::make_unique<Knob>();
    k->id=id;
    auto& s=k->dial;
    s.setName(name);
    s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    s.setRotaryParameters(juce::MathConstants<float>::pi*1.22f,juce::MathConstants<float>::pi*2.78f,true);
    s.setTextBoxStyle(juce::Slider::NoTextBox,true,0,0);
    place(s,section,{cx-w/2,y,w,h});
    k->attachment=std::make_unique<APVTS::SliderAttachment>(audioProcessor.parameters,id,s);
    s.textFromValueFunction=[key=juce::String(id)](double v)
    {
        if(key=="ATTACK"||key=="DECAY"||key=="RELEASE")return v<1?juce::String(juce::roundToInt(v*1000))+" ms":juce::String(v,2)+" s";
        if(key.endsWith("_RATE")) return juce::String(v,2)+" Hz";
        if(key=="MATCH_DB") return juce::String(v,1)+" dB";
        if(key=="DETUNE") return juce::String(v,1)+" cents";
        if(key=="FM_RATIO") return juce::String(v,2)+"x";
        return juce::String(juce::roundToInt(v*100))+"%";
    };
    s.onDragStart=[this]{markCustom();};
    s.lock=[this,id]{ audioProcessor.setLocked(id,!audioProcessor.isLocked(id)); };
    s.menu=[this,id,&s]{
        if (auto* ctx=getHostContext())
            if(auto menu=ctx->getContextMenuForParameter(audioProcessor.parameters.getParameter(id)))
                menu->showNativeMenu(getLocalPoint(&s,s.getLocalBounds().getCentre()));
    };
    knobs.push_back(std::move(k));
}

LOLAudioProcessorEditor::LOLAudioProcessorEditor(LOLAudioProcessor& p)
    : juce::AudioProcessorEditor(&p),audioProcessor(p),
      timbreGraph(p,LOLGraph::Type::timbre),filterGraph(p,LOLGraph::Type::filter),envelopeGraph(p,LOLGraph::Type::envelope),
      list("Presets",this),tips(this,720)
{
    setOpaque(true);
    setLookAndFeel(&look);
    canvas.draw=[this](G& g){
        // Cache only the linen and relief. Choose a density at least as
        // high as the device scale, with a quarter-step resize hysteresis.
        const float scale=std::clamp(std::ceil((float)g.getInternalContext().getPhysicalPixelScaleFactor()*4.f-.001f)*.25f,1.f,3.f);
        if(!surface.isValid() || scale!=surfaceScale)
        {
            surfaceScale=scale;
            surface=juce::Image(juce::Image::RGB,(int)std::ceil(1672*scale),(int)std::ceil(941*scale),false);
            G bg(surface);
            bg.addTransform(juce::AffineTransform::scale(scale));
            drawBase(bg);
        }
        g.drawImageTransformed(surface,juce::AffineTransform::scale(1.f/scale));
        drawLabels(g);
    };
    addAndMakeVisible(canvas);canvas.setBounds(0,0,1672,941);
    scope.draw=[this](G& g){drawScope(g);};
    place(scope,-1,{552,14,380,58});
    const char* labels[]={"SOUND","MOTION","FX","POWER","PRESETS"};
    const int edges[]={950,1097,1246,1366,1502,1663};
    for(int i=0;i<5;++i)
        button(tabs[(size_t)i],labels[i],-1,{edges[i],8,edges[i+1]-edges[i],70},[this,i]{showPage(i);});
    place(presetBox,-1,{241,15,236,55});presetBox.setTextWhenNothingSelected("Custom");
    refreshPresets();presetBox.onChange=[this]{selectPreset();rebuild();};
    auto step=[this](int d){
        int count=presetBox.getNumItems(),i=presetBox.getSelectedItemIndex();
        if(count>0)presetBox.setSelectedItemIndex(i<0?0:(i+d+count)%count);
    };
    button(previous,"<",-1,{198,17,45,51},[step]{step(-1);});
    button(next,">",-1,{475,17,45,51},[step]{step(1);});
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
    place(envelopeGraph,0,{1130,383,523,117});
    for(auto* graph:{&timbreGraph,&filterGraph,&envelopeGraph})
        graph->onEdit=[this]{markCustom();};
    button(edit,"Edit Wave",0,{931,107,145,47},[this]{
        if(waveWindow!=nullptr){waveWindow->toFront(true);return;}
        juce::DialogWindow::LaunchOptions o;
        o.dialogTitle="LOL";o.dialogBackgroundColour=pale;
        auto* wave=new LOLWaveEditor(audioProcessor);
        wave->setLookAndFeel(&look);
        wave->drawPaper=[](G& g,R r){
            g.fillAll(pale); panel(g,r,25,2);canvasGrain(g,.77f);
        };
        juce::Component::SafePointer<LOLAudioProcessorEditor> safe(this);
        wave->applied=[safe]{
            if(safe){safe->graphKey=-1;safe->markCustom();}
        };
        o.content.setOwned(wave);o.useNativeTitleBar=true;
        waveWindow=o.launchAsync();
    });
    button(randomFilter,"Random",0,{1523,98,112,39},[this]{audioProcessor.randomizeFilter();markCustom();});
    const char* modes[]={"LOW","BAND","HIGH","NOTCH","FORMANT"};
    for(int i=0;i<5;++i)
        button(filters[(size_t)i],modes[i],0,{1131+i*102,133,i==4?114:102,43},[this,i]{
            setParameter("FILTER_TYPE",(float)i);markCustom();
        });
    const char* env[]={"ATTACK","DECAY","SUSTAIN","RELEASE"};
    for(int i=0;i<4;++i)knob(env[i],i==0?"A":i==1?"D":i==2?"S":"R",0,1198+i*126,494,120,125);

    // Modulation and arpeggiator. The display is a view of both LFOs.
    place(motionView,1,{53,160,965,162});
    motionView.draw=[this](G& g){
        for(int i=0;i<2;++i)
        {
            float rate=i?audioProcessor.effectiveLfo2Rate.load():audioProcessor.effectiveLfoRate.load();
            float depth=i?raw("LFO2_DEPTH"):raw("LFO");
            text(g,juce::String(rate,2)+" Hz",{837.f,29.f+i*76,118,28},18,plum,J::centredRight);
            juce::Path curve;
            for(int j=0;j<=240;++j)
            {
                float t=j/240.f,yy=44.f+i*76-30*depth*std::sin(6.283185f*(rate*t-tick*rate/25.f));
                if(j==0)curve.startNewSubPath(0,yy);else curve.lineTo(t*823,yy);
            }
            line(g,curve,8,C(0x24af18fa));line(g,curve,3,i?plum:violet);
        }
    };
    choice(target,"LFO2_TARGET",1,{778,99,235,59});
    button(sync,"Tempo Sync",1,{551,99,205,59},[]{});
    sync.setClickingTogglesState(true);
    syncLink=std::make_unique<APVTS::ButtonAttachment>(p.parameters,"SYNC",sync);
    sync.onClick=[this]{markCustom();};
    choice(arp,"ARP_MODE",1,{1096,173,523,67});
    choice(speed,"ARP_RATE",1,{1096,251,254,64});
    choice(octaves,"ARP_OCT",1,{1362,251,257,64});
    const char* modIds[]={"LFO","LFO_RATE","LFO2_DEPTH","LFO2_RATE","FENV","PITCH_ENV","MOVEMENT"};
    const char* modText[]={"FILTER LFO","SPEED","LFO 2","SPEED 2","FILTER ENV","PITCH ENV","MOVEMENT"};
    for(int i=0;i<7;++i)knob(modIds[i],modText[i],1,141+232*i,386,195,217);

    knob("CHORUS","CHORUS",2,352,107,211,219);
    knob("DELAY","DELAY",2,837,107,211,219);
    knob("REVERB","REVERB",2,1320,107,211,219);
    const char* fxIds[]={"DRIVE","FOLD","FM_DEEP","FM_RATIO","PLUCK","OSC_MIX","OSC_C","DETUNE"};
    const char* fxLabels[]={"DRIVE","FOLD","DEEP FM","RATIO","PLUCK","A / B MIX","OSC C","DETUNE"};
    for(int i=0;i<8;++i)knob(fxIds[i],fxLabels[i],2,123+i*203,395,179,204);

    choice(distortion,"DIST_TYPE",3,{111,221,286,62});
    choice(slope,"SLOPE",3,{433,221,286,62});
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

    // Native preset browser with searchable rows and stable factory IDs.
    place(search,4,{50,170,363,57});
    search.setColour(juce::TextEditor::backgroundColourId,juce::Colours::transparentBlack);
    search.setTextToShowWhenEmpty("Search sounds...",plum);search.setFont(font(22,false));
    search.setJustification(J::centredLeft);search.setIndents(18,6);
    search.onTextChange=[this]{rebuild();};
    category.addItem("All categories",1);
    int cat=2;for(auto& c:categories)category.addItem(c.name,cat++);
    category.addItem("My Sounds",cat);category.setSelectedId(1,juce::dontSendNotification);
    category.onChange=[this]{rebuild();};place(category,4,{40,246,380,64});
    button(onlyFavourites,"Favourites only",4,{40,332,380,61},[this]{rebuild();});
    onlyFavourites.setClickingTogglesState(true);
    button(surprise,"Random preset",4,{40,523,380,63},[this]{
        if(!rows.empty()) list.selectRow(juce::Random::getSystemRandom().nextInt((int)rows.size()));
    });
    place(list,4,{486,164,543,432});
    list.setRowHeight(54);
    list.setColour(juce::ListBox::backgroundColourId,juce::Colours::transparentBlack);
    list.setMultipleSelectionEnabled(false);
    place(preview,4,{1101,160,520,320});
    preview.draw=[this](G& g){
        text(g,presetBox.getSelectedId()?presetBox.getText():"Custom",{0,0,520,64},33);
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
        int id=presetBox.getSelectedId();if(!id)return;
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
    place(amount,-1,{1449,744,80,40});amount.setFont(font(20));amount.setJustificationType(J::centred);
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

    float scale=juce::jlimit(.84f,2.28f,(float)p.parameters.state.getProperty("uiScale",1.14f));
    setResizable(true,true);setResizeLimits(920,518,2508,1412);
    getConstrainer()->setFixedAspectRatio(1672.0/941.0);
    setSize(juce::roundToInt(1100*scale),juce::roundToInt(1100*scale*941/1672));
    showPage(0);timerCallback();startTimerHz(25);
}
LOLAudioProcessorEditor::~LOLAudioProcessorEditor()
{
    stopTimer();
    if(active)active->stop.store(true);
    worker.removeAllJobs(true,-1);
    if(waveWindow!=nullptr)delete waveWindow.getComponent();
    list.setModel(nullptr);
    setLookAndFeel(nullptr);
}
void LOLAudioProcessorEditor::resized()
{
    float scale=std::min(getWidth()/1672.f,getHeight()/941.f);
    canvas.setTransform(juce::AffineTransform::scale(scale));
    audioProcessor.parameters.state.setProperty("uiScale",getWidth()/1100.f,nullptr);
}
void LOLAudioProcessorEditor::paint(G& g){g.fillAll(pale);}
void LOLAudioProcessorEditor::showPage(int n)
{
    if(n<0||n>4)return;
    page=n;graphKey=-1;
    for(int i=0;i<5;++i)
    {
        for(auto* c:pages[(size_t)i]) c->setVisible(page==i);
        tabs[(size_t)i].setToggleState(page==i,juce::dontSendNotification);
    }
    surface={};
    if(page==4)rebuild();
    canvas.repaint();
}
void LOLAudioProcessorEditor::drawBase(G& g)
{
    gradient(g,{0,0,1672,941},C(0xfff1e4e6),C(0xffeadbea),C(0xffe6d3db));
    g.fillRect(0,0,1672,941);
    panel(g,{5,3,1662,79},38,3);
    capsule(g,{541,9,400,65});
    if(page==0)
    {
        panel(g,{9,97,364,526});
        panel(g,{388,94,711,530},56,6);
        panel(g,{1116,97,546,244},46);
        panel(g,{1116,354,546,270},46);
        g.setColour(plum.withAlpha(.15f));g.drawHorizontalLine(308,38,343);
        juce::Path divider;
        divider.startNewSubPath(200,476);
        divider.cubicTo(174,537,216,541,190,607);
        line(g,divider,2,C(0x53a969cb));
        for(int i=0;i<2;++i)
        {
            const float y=i?559.f:160.f,x=i?496.f:687.f;
            juce::Path ribbon;
            ribbon.startNewSubPath(x,y);ribbon.cubicTo(x+100,y+39,x+143,y-42,x+223,y);
            line(g,ribbon,12,C(0x15a25fce));line(g,ribbon,6,C(0x91bc8ccf));line(g,ribbon,2.7f,C(0xfffff8fa));
            for(float dx:{0.f,223.f})
            {
                R bead(x+dx-6,y-6,12,12);
                gradient(g,bead,white,C(0xffe3c4ff),C(0xff8a4cbb));g.fillEllipse(bead);
                g.setColour(C(0x906b3698));g.drawEllipse(bead,1);
            }
        }
    }
    else if(page==1)
    {
        panel(g,{10,96,1033,247});panel(g,{1059,96,603,247});
        panel(g,{10,355,1652,267},60);
    }
    else if(page==2)
    {
        panel(g,{10,96,1652,247});panel(g,{10,359,1652,265});
    }
    else if(page==3)
    {
        panel(g,{10,96,790,245});panel(g,{818,96,844,245});
        panel(g,{10,355,1652,268});
    }
    else
    {
        panel(g,{10,96,444,528});panel(g,{467,96,580,528});panel(g,{1060,96,602,528});
        capsule(g,{44,166,376,65});
    }
    panel(g,{9,642,1090,287},66,5);
    panel(g,{1116,642,546,287},55,4);
    capsule(g,{1449,748,80,32});
    canvasGrain(g,.86f);
}
void LOLAudioProcessorEditor::drawLabels(G& g)
{
    const auto clip=g.getClipBounds();
    if(clip.getY()<81)logo(g);
    if(clip.getBottom()<91)return;
    if(page==0)
    {
        title(g,"TIMBRE",421,108);title(g,"FILTER",1140,101);title(g,"ADSR",1140,355);
        text(g,"BRIGHT",{209,485,146,36},21);
        const char* axis[]={"20 Hz","100 Hz","1 kHz","10 kHz","20 kHz"};
        const float ax[]={1186,1279,1432,1560,1625};
        for(int i=0;i<5;++i)text(g,axis[i],{ax[i]-31,305,62,23},15,ink);
        for(int i=0;i<7;++i)text(g,juce::String(12-6*i),{1129,173.f+i*19.8f,37,20},15,ink);
    }
    else if(page==1)
    {
        title(g,"MODULATION",50,113);title(g,"ARPEGGIATOR",1100,113);
    }
    else if(page==2)
    {
        title(g,"SPACE",55,125);title(g,"TONE",55,366);
    }
    else if(page==3)
    {
        title(g,"CHARACTER",52,110);
        text(g,"DISTORTION",{111,177,286,40},20);
        text(g,"FILTER SLOPE",{433,177,286,40},20);
        title(g,"OTT  /  BAND LEVELS",859,113);
    }
    else
    {
        title(g,"LIBRARY",51,118);title(g,"PRESETS",510,118);title(g,"CURRENT SOUND",1100,118);
    }
    if(clip.getBottom()<640)return;
    title(g,"MUTATE 2.0",1146,654);
    text(g,"CHAOS",{1138,744,83,40},21);
}
void LOLAudioProcessorEditor::drawScope(G& g)
{
    juce::Path wave;
    for(int i=0;i<180;++i)
    {
        float y=29-std::clamp(trace[(size_t)i*2]*80.f,-24.f,24.f);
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
void LOLAudioProcessorEditor::timerCallback()
{
    if(active && active->ready.load(std::memory_order_acquire))finishVariation();
    ++tick;
    undo.setEnabled(audioProcessor.canUndo() && !active);
    const auto& state=audioProcessor.parameters.state;
    const auto user=state.getProperty("userPreset","").toString();
    int id=(int)state.getProperty("presetIndex",-1)+1;
    for(int i=0;i<userPresets.size() && user.isNotEmpty();++i)
        if(userPresets[i].getFileNameWithoutExtension()==user)id=i+1000;
    if(id!=shownPresetId)
    {
        presetBox.setSelectedId(id,juce::dontSendNotification);shownPresetId=id;
        if(page==4)rebuild();
    }
    for(auto& k:knobs)
    {
        bool locked=audioProcessor.isLocked(k->id);
        if((bool)k->dial.getProperties()["locked"]!=locked)
        {
            k->dial.getProperties().set("locked",locked);k->dial.repaint();
        }
    }
    if(page==0)
    {
        for(int i=0;i<5;++i)filters[(size_t)i].setToggleState((int)raw("FILTER_TYPE")==i,juce::dontSendNotification);
        float levels[]={raw("OSC_A_LEVEL"),raw("OSC_B_LEVEL"),std::max(raw("OSC_C"),raw("OSC_C_LEVEL"))};
        for(int i=0;i<3;++i) enables[(size_t)i].setToggleState(levels[i]>.0001f,juce::dontSendNotification);
        bright.setToggleState(raw("SHAPE_A")==4,juce::dontSendNotification);
    }
    double key=0,weight=1;
    for(auto* param:audioProcessor.getParameters()) key+=(weight+=.617)*param->getValue();
    if(key!=graphKey)
    {
        graphKey=key;
        if(page==0) { timbreGraph.repaint();filterGraph.repaint();envelopeGraph.repaint();filterReadout.repaint(); }
        if(page==1) motionView.repaint();
        if(page==4) preview.repaint();
    }
    if(page==1 && (raw("LFO")>0 || raw("LFO2_DEPTH")>0))motionView.repaint();
    if(page==3 && (activeScope || raw("OTT")>0))meter.repaint();
    auto& p=audioProcessor;
    float amplitude=0;
    int pos=p.scopePosition.load(std::memory_order_relaxed);
    for(int i=0;i<512;++i)
    {
        float sample=p.scope[(size_t)((pos+LOLAudioProcessor::scopeSize-512+i)%LOLAudioProcessor::scopeSize)].load(std::memory_order_relaxed);
        amplitude=std::max(amplitude,std::abs(sample));
        trace[(size_t)i]=sample;
        spectrum[(size_t)i]=sample*(.5f-.5f*std::cos(.01229586f*i));
    }
    const bool playing=amplitude>.000015f;
    if(page==0 && (!(tick%2) || !playing))
        timbreGraph.setEnergy(std::min(1.f,amplitude*4.f));
    if(!playing && !activeScope) return;
    activeScope=playing;
    if(!playing) { bars.fill(0);scope.repaint();return; }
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
void LOLAudioProcessorEditor::rebuild()
{
    rebuilding=true;
    rows.clear();rowNames.clear();
    auto fav=favourites();auto query=search.getText().trim();int selected=-1;
    const int cat=category.getSelectedId()-2;
    const int current=presetBox.getSelectedId();
    for(int i=0;i<presetBox.getNumItems();++i)
    {
        int id=presetBox.getItemId(i);
        auto name=presetBox.getItemText(i);
        if(id<=0||!name.containsIgnoreCase(query))continue;
        if(onlyFavourites.getToggleState()&&!fav.contains(juce::String(id)))continue;
        if(cat==(int)std::size(categories) && id<1000)continue;
        if(cat>=0 && cat<(int)std::size(categories))
        {
            auto& group=categories[cat].presets;
            if(std::find(group.begin(),group.end(),id-1)==group.end())continue;
        }
        if(id==current) selected=(int)rows.size();
        rows.push_back(id);rowNames.add(name);
    }
    list.updateContent();list.deselectAllRows();
    if(selected>=0)list.selectRow(selected);
    list.repaint();
    favourite.setToggleState(fav.contains(juce::String(current)),juce::dontSendNotification);
    favourite.setEnabled(current>0);remove.setEnabled(current>=1000);
    preview.repaint();rebuilding=false;
}
void LOLAudioProcessorEditor::selectedRowsChanged(int row)
{
    if(rebuilding||row<0||row>=getNumRows())return;
    presetBox.setSelectedId(rows[(size_t)row],juce::dontSendNotification);
    selectPreset();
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
    int index=presetBox.getSelectedId()-1000;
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
