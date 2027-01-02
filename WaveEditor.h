#pragma once
#include "PluginProcessor.h"

// Inline child of the Sound page. All buttons inherit the Canvas look and feel.
class LOLWaveEditor final : public juce::Component
{
    friend int runPearlChecks();
    using Wave=LOLAudioProcessor::CustomWave;
    using Button=juce::TextButton;
    class Plot final : public juce::Component
    {
    public:
        std::function<void()> beginning;
        Wave* data=nullptr;
        void paint(juce::Graphics& g) override
        {
            auto box=getLocalBounds().toFloat();
            g.setColour(juce::Colour(0xbafffaf6));g.fillRoundedRectangle(box,22);
            g.setColour(juce::Colour(0x88c69ca7));g.drawRoundedRectangle(box.reduced(1),21,1.5f);
            const auto r=graph();
            g.setColour(juce::Colour(0x47a680bf));
            for(int i=0;i<=16;++i)g.drawVerticalLine(juce::roundToInt(r.getX()+r.getWidth()*i/16),r.getY(),r.getBottom());
            for(int i=0;i<=8;++i)g.drawHorizontalLine(juce::roundToInt(r.getY()+r.getHeight()*i/8),r.getX(),r.getRight());
            g.setColour(juce::Colour(0x888862a1));
            g.drawHorizontalLine(juce::roundToInt(r.getCentreY()),r.getX(),r.getRight());
            if(!data)return;
            juce::Path path;
            for(size_t i=0;i<data->size();++i)
            {
                const float x=r.getX()+r.getWidth()*i/(data->size()-1);
                const float y=r.getCentreY()-(*data)[i]*r.getHeight()*.5f;
                if(i==0)path.startNewSubPath(x,y);else path.lineTo(x,y);
            }
            g.setColour(juce::Colour(0x22a842fc));g.strokePath(path,juce::PathStrokeType(10));
            g.setColour(juce::Colour(0xff710ec1));
            g.strokePath(path,juce::PathStrokeType(3.2f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
        }
        void mouseDown(const juce::MouseEvent& e) override { beginning();last=-1;draw(e.position); }
        void mouseDrag(const juce::MouseEvent& e) override { draw(e.position); }
        void draw(juce::Point<float> point)
        {
            if(!data)return;
            const auto r=graph();
            const int n=std::clamp(juce::roundToInt((point.x-r.getX())/r.getWidth()*255),0,255);
            const float v=std::clamp((r.getCentreY()-point.y)*2/r.getHeight(),-1.f,1.f);
            if(last<0 || last==n)(*data)[(size_t)n]=v;
            else for(int i=std::min(last,n);i<=std::max(last,n);++i)
                (*data)[(size_t)i]=lastValue+(v-lastValue)*(float)(i-last)/(float)(n-last);
            last=n;lastValue=v;repaint();
        }
    private:
        juce::Rectangle<float> graph() const {return getLocalBounds().toFloat().reduced(15,13);}
        int last=-1;
        float lastValue=0;
    };
public:
    std::function<void()> applied;
    explicit LOLWaveEditor(LOLAudioProcessor& p) : processor(p)
    {
        for(int i=0;i<3;++i)
        {
            auto& button=selectors[(size_t)i];
            button.setButtonText(i==0?"OSC A":i==1?"OSC B":"OSC C");
            button.onClick=[this,i]{select(i);};
            addAndMakeVisible(button);
        }
        addAndMakeVisible(plot);
        plot.beginning=[this]{beginEdit();};
        const char* labels[]={"Smooth","Normalize","Warp","Random Wave","Clear",
                              "Undo","Reset Wave","Import WAV","Export WAV","Apply to OSC"};
        int n=0;
        for(auto* b:tools())
        {
            b->setButtonText(labels[n++]);
            addAndMakeVisible(*b);
        }
        apply.setComponentID("generate");
        smooth.onClick=[this]{
            beginEdit();auto& w=cycle();auto old=w;
            for(size_t i=0;i<w.size();++i)w[i]=(old[(i+255)%256]+2*old[i]+old[(i+1)%256])*.25f;
            plot.repaint();
        };
        normalize.onClick=[this]{beginEdit();lolwave::centre(cycle(),true);plot.repaint();};
        random.onClick=[this]{beginEdit();cycle()=lolwave::randomCycle(rng);plot.repaint();};
        clear.onClick=[this]{beginEdit();cycle().fill(0);plot.repaint();};
        warp.onClick=[this]{
            beginEdit();auto& w=cycle();const auto old=w;
            for(int i=0;i<256;++i)
            {
                const float x=i*i/256.f;const auto j=(size_t)x;
                w[(size_t)i]=old[j]+(x-j)*(old[(j+1)%256]-old[j]);
            }
            plot.repaint();
        };
        undo.onClick=[this]{
            sync();
            auto& s=slot();
            const auto before=s.current;
            if(!s.undo())return;
            if(before.shape!=s.current.shape || before.saved!=s.current.saved)publish();
            refresh("Undone");
        };
        reset.onClick=[this]{
            beginEdit();
            auto* pShape=parameter();
            auto& state=slot().current;
            state.shape=juce::roundToInt(pShape->convertFrom0to1(pShape->getDefaultValue()));
            state.draft=stock(state.shape);
            publish();refresh("Factory wave restored");
        };
        apply.onClick=[this]{
            sync();
            auto& s=slot();
            // Applying an unchanged reset must leave the native oscillator
            // selected, including its stock morph and anti-aliasing behaviour.
            if(s.current.shape!=5 && s.current.draft==stock(s.current.shape))
                {refresh("Factory wave active");return;}
            if(s.current.shape==5 && s.current.draft==s.current.saved)
                {refresh("Applied");return;}
            if(s.history.empty())s.remember();
            lolwave::centre(s.current.draft);
            s.current.saved=s.current.draft;
            s.current.shape=5;
            publish();s.current.draft=s.current.saved;refresh("Applied");
        };
        importWav.onClick=[this]{choose(false);};exportWav.onClick=[this]{choose(true);};
        select(0);
    }
    void resized() override
    {
        const int w=getWidth();
        for(int i=0;i<3;++i)selectors[(size_t)i].setBounds(6+102*i,0,102,48);
        plot.setBounds(11,54,w-22,getHeight()-176);
        int row=0;
        const int weights[]={115,143,104,181,104,92,140,130,130,155};
        int x=0;
        for(auto* b:tools())
        {
            const int end=x+weights[row];
            const int left=7+(w-14)*x/647;
            b->setBounds(left,getHeight()-114+55*(row/5),7+(w-14)*end/647-left,51);
            x=end==647?0:end;
            ++row;
        }
    }
    void paint(juce::Graphics& g) override
    {
        g.setColour(juce::Colour(0xff402155));
        g.setFont(juce::Font(juce::FontOptions("Segoe UI",21.f,juce::Font::bold)));
        g.drawFittedText(status,321,1,getWidth()-345,46,juce::Justification::centredRight,1);
    }
    // A user preset, host automation or a new custom bank can change the
    // selected oscillator while the panel remains open.
    void sync()
    {
        auto& current=slot().current;
        if(current.shape!=liveShape() || banks[(size_t)index]!=processor.customBank(index))
            select(index);
    }
private:
    LOLAudioProcessor& processor;
    Plot plot;
    std::array<Button,3> selectors;
    Button smooth,normalize,random,undo,clear,importWav,exportWav,apply,warp,reset;
    std::array<Button*,10> tools()
    {
        return {&smooth,&normalize,&warp,&random,&clear,&undo,&reset,&importWav,&exportWav,&apply};
    }
    std::array<lolwave::Slot,3> slots;
    std::array<const LOLAudioProcessor::CustomBank*,3> banks{};
    int index=0;
    std::mt19937 rng{(unsigned)juce::Random::getSystemRandom().nextInt()};
    juce::String status;
    std::unique_ptr<juce::FileChooser> chooser;
    lolwave::Slot& slot(){return slots[(size_t)index];}
    Wave& cycle(){return slot().current.draft;}
    juce::RangedAudioParameter* parameter() const
    {
        const char* ids[]={"SHAPE_A","SHAPE_B","SHAPE_C"};
        return processor.parameters.getParameter(ids[index]);
    }
    int liveShape() const {auto* p=parameter();return juce::roundToInt(p->convertFrom0to1(p->getValue()));}
    Wave stock(int shape) const
    {
        Wave w{};
        for(size_t i=0;i<w.size();++i)w[i]=processor.previewWave(index,shape,(double)i/w.size());
        return w;
    }
    void refresh(const juce::String& text)
    {
        status=text;undo.setEnabled(!slot().history.empty());plot.repaint();repaint(312,0,std::max(0,getWidth()-312),49);
    }
    void beginEdit(){sync();slot().remember();refresh("Draft");}
    void select(int n)
    {
        index=n;
        for(int i=0;i<3;++i)selectors[(size_t)i].setToggleState(i==n,juce::dontSendNotification);
        auto& s=slot();
        auto& bank=banks[(size_t)n];
        const int shape=liveShape();
        if(s.current.shape!=shape || bank!=processor.customBank(n))
        {
            bank=processor.customBank(n);
            s.history.clear();s.current.shape=shape;
            s.current.saved=processor.getCustomWave(n);
            s.current.draft=shape==5?s.current.saved:stock(shape);
        }
        plot.data=&cycle();refresh("Draw a single cycle");
    }
    void publish()
    {
        auto& current=slot().current;
        if(current.saved!=processor.getCustomWave(index))processor.setCustomWave(index,current.saved);
        current.saved=processor.getCustomWave(index);
        banks[(size_t)index]=processor.customBank(index);
        auto* p=parameter();
        p->beginChangeGesture();
        p->setValueNotifyingHost(p->convertTo0to1((float)current.shape));
        p->endChangeGesture();
        if(applied)applied();
        // Editing an already-Custom oscillator changes no numeric parameter.
        processor.updateHostDisplay(juce::AudioProcessorListener::ChangeDetails{}.withNonParameterStateChanged(true));
    }
    void choose(bool save)
    {
        chooser=std::make_unique<juce::FileChooser>(save?"Export waveform":"Import waveform",juce::File{},"*.wav");
        auto safe=juce::Component::SafePointer<LOLWaveEditor>(this);
        const int selected=index;
        const auto output=cycle();
        const int flags=(save?juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::warnAboutOverwriting
                              :juce::FileBrowserComponent::openMode)|juce::FileBrowserComponent::canSelectFiles;
        chooser->launchAsync(flags,[safe,save,selected,output](const juce::FileChooser& fc){
            if(!safe)return;
            const auto file=fc.getResult();if(file==juce::File{})return;
            if(!save)
            {
                juce::AudioFormatManager fm;fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> reader(fm.createReaderFor(file));
                if(!reader || reader->lengthInSamples<2 || reader->lengthInSamples>10000000)
                    {safe->refresh("Invalid WAV");return;}
                const int len=(int)reader->lengthInSamples;
                juce::AudioBuffer<float> buf(1,len);
                if(!reader->read(&buf,0,len,0,true,false)){safe->refresh("Read failed");return;}
                safe->select(selected);safe->beginEdit();
                auto& w=safe->cycle();
                for(int i=0;i<256;++i)
                {
                    const double x=(double)i*len/256;
                    const int a=(int)x;const float f=(float)(x-a);
                    w[(size_t)i]=buf.getSample(0,a)*(1-f)+buf.getSample(0,(a+1)%len)*f;
                }
                lolwave::centre(w);safe->refresh("Imported");
            }
            else
            {
                auto stream=file.createOutputStream();
                if(!stream || !stream->setPosition(0) || stream->truncate().failed()){safe->refresh("Write failed");return;}
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::AudioFormatWriter> writer(wav.createWriterFor(stream.get(),44100,1,16,{},0));
                if(!writer){safe->refresh("Write failed");return;}
                stream.release();
                juce::AudioBuffer<float> buf(1,256);
                for(int i=0;i<256;++i)buf.setSample(0,i,output[(size_t)i]);
                safe->refresh(writer->writeFromAudioSampleBuffer(buf,0,256)?"Exported":"Write failed");
            }
        });
    }
};
