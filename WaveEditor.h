#pragma once
#include "PluginProcessor.h"
#include <cmath>
#include <functional>
#include <memory>
#include <vector>

class LOLWaveEditor final : public juce::Component
{
    using Wave = LOLAudioProcessor::CustomWave;
    class Plot final : public juce::Component
    {
    public:
        Wave wave {};
        std::function<void()> gestureStarted;
        std::function<void()> changed;
        Plot()
        {
            setInterceptsMouseClicks(true, false);
            setMouseCursor(juce::MouseCursor::CrosshairCursor);
            setTooltip("Click and drag to draw the waveform");
        }
        void paint(juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced(8);
            g.fillAll(juce::Colour(0xff100c20));
            g.setColour(juce::Colour(0xff302342));
            for (int i=0;i<=8;++i) { float x=r.getX()+r.getWidth()*i/8; g.drawVerticalLine((int)x,r.getY(),r.getBottom()); }
            for (int i=0;i<=4;++i) { float y=r.getY()+r.getHeight()*i/4; g.drawHorizontalLine((int)y,r.getX(),r.getRight()); }
            juce::Path path;
            for(int i=0;i<256;++i) { float x=r.getX()+r.getWidth()*i/255.0f; float y=r.getCentreY()-wave[(size_t)i]*r.getHeight()*0.48f; if(i==0) path.startNewSubPath(x,y); else path.lineTo(x,y); }
            g.setColour(juce::Colour(0x663f1b68));
            g.strokePath(path, juce::PathStrokeType(7.0f));
            g.setColour(juce::Colour(0xffbd70ff));
            g.strokePath(path, juce::PathStrokeType(2.5f));
        }
        void mouseDown(const juce::MouseEvent& e) override
        {
            last = -1;
            if (gestureStarted) gestureStarted();
            draw(e);
        }
        void mouseDrag(const juce::MouseEvent& e) override { draw(e); }
        void mouseUp(const juce::MouseEvent&) override { last = -1; }
    private:
        int last=-1; float lastValue=0;
        void draw(const juce::MouseEvent& e)
        {
            auto r=getLocalBounds().toFloat().reduced(8);
            const int n = juce::jlimit(0, 255,
                (int) std::round((e.position.x - r.getX()) / juce::jmax(1.0f, r.getWidth()) * 255.0f));
            const float v = juce::jlimit(-1.0f, 1.0f,
                (r.getCentreY() - e.position.y) / juce::jmax(1.0f, r.getHeight() * 0.48f));

            if (last < 0 || last == n)
                wave[(size_t)n] = v;
            else
                for (int i = juce::jmin(last, n); i <= juce::jmax(last, n); ++i)
                    wave[(size_t)i] = lastValue + (v - lastValue) * (float)(i - last) / (float)(n - last);

            last = n;
            lastValue = v;
            if (changed) changed();
            repaint();
        }
    };
public:
    explicit LOLWaveEditor(LOLAudioProcessor& p) : processor(p)
    {
        osc.addItemList({"OSC A", "OSC B", "OSC C"},1); osc.setSelectedId(1); addAndMakeVisible(osc);
        osc.onChange=[this]{ load(); };
        addAndMakeVisible(plot);
        plot.gestureStarted = [this] { remember(); };
        plot.changed = [this] { plot.repaint(); };
        for(auto* b : {&smooth,&normalize,&random,&undo,&clear,&importWav,&exportWav,&apply,&warp}) addAndMakeVisible(*b);
        smooth.setButtonText("Smooth"); normalize.setButtonText("Normalize"); random.setButtonText("Random"); undo.setButtonText("Undo"); clear.setButtonText("Clear"); importWav.setButtonText("Import WAV"); exportWav.setButtonText("Export WAV"); apply.setButtonText("Apply to OSC"); warp.setButtonText("Warp");
        smooth.onClick=[this]{ remember(); auto old=plot.wave; for(int i=0;i<256;++i) plot.wave[(size_t)i]=(old[(size_t)((i+255)%256)]+2*old[(size_t)i]+old[(size_t)((i+1)%256)])*0.25f; plot.repaint(); };
        normalize.onClick=[this]{ remember(); float peak=0; for(float v:plot.wave) peak=juce::jmax(peak,std::abs(v)); if(peak>0.0001f) for(auto& v:plot.wave) v/=peak; plot.repaint(); };
        random.onClick=[this]{ remember(); auto& rng=juce::Random::getSystemRandom(); for(auto& v:plot.wave) v=rng.nextFloat()*2-1; plot.repaint(); };
        clear.onClick=[this]{ remember(); plot.wave.fill(0); plot.repaint(); };
        undo.onClick=[this]{ if(!history.empty()){plot.wave=history.back(); history.pop_back(); plot.repaint();} };
        warp.onClick=[this]{ remember(); auto old=plot.wave; for(int i=0;i<256;++i){float x=(float)i/256; float q=x*x*256; int j=(int)q%256; float f=q-std::floor(q); plot.wave[(size_t)i]=old[(size_t)j]*(1-f)+old[(size_t)((j+1)%256)]*f;} plot.repaint(); };
        apply.onClick = [this]
        {
            const int n = juce::jlimit(0, 2, osc.getSelectedId() - 1);
            processor.setCustomWave(n, plot.wave);
            const char* ids[] = { "SHAPE_A", "SHAPE_B", "SHAPE_C" };
            if (auto* param = processor.parameters.getParameter(ids[n]))
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost(param->convertTo0to1(5.0f));
                param->endChangeGesture();
            }
        };
        importWav.onClick=[this]{ choose(false); }; exportWav.onClick=[this]{ choose(true); };
        load();
        setSize(760, 440);
        setWantsKeyboardFocus(true);
    }
    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colour(0xff0e0d18));
        auto r = getLocalBounds().toFloat().reduced(5.0f);
        juce::Path frame;
        frame.addRoundedRectangle(r, 14.0f);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff29203f), 0.0f, r.getY(),
                                              juce::Colour(0xff14111f), 0.0f, r.getBottom(), false));
        g.fillPath(frame);
        g.setColour(juce::Colour(0xff7454bc));
        g.strokePath(frame, juce::PathStrokeType(1.0f));
        g.setColour(juce::Colour(0xffc7b9ff));
        g.setFont(juce::Font(juce::FontOptions(15.0f, juce::Font::bold)));
        g.drawText("WAVE EDITOR", 136, 10, 200, 30, juce::Justification::centredLeft);
    }
    void resized() override
    {
        osc.setBounds(12,10,110,30); plot.setBounds(12,48,getWidth()-24,getHeight()-148);
        juce::TextButton* buttons[]={&smooth,&normalize,&random,&undo,&clear,&warp,&importWav,&exportWav,&apply};
        for(int i=0;i<9;++i) buttons[i]->setBounds(12+(i%5)*136,getHeight()-90+(i/5)*42,128,34);
    }
private:
    LOLAudioProcessor& processor; Plot plot; juce::ComboBox osc;
    juce::TextButton smooth,normalize,random,undo,clear,importWav,exportWav,apply,warp;
    std::vector<Wave> history; std::unique_ptr<juce::FileChooser> chooser;
    void remember(){ if(history.size()>=64) history.erase(history.begin()); history.push_back(plot.wave); }
    void load(){ plot.wave=processor.getCustomWave(osc.getSelectedId()-1); history.clear(); plot.repaint(); }
    void choose(bool save)
    {
        chooser=std::make_unique<juce::FileChooser>(save?"Export waveform":"Import waveform",juce::File{},"*.wav");
        auto safe=juce::Component::SafePointer<LOLWaveEditor>(this);
        chooser->launchAsync((save?juce::FileBrowserComponent::saveMode:juce::FileBrowserComponent::openMode)|juce::FileBrowserComponent::canSelectFiles,[safe,save](const juce::FileChooser& fc){
            if(!safe) return; auto file=fc.getResult(); if(file==juce::File{}) return;
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            if(!save){ std::unique_ptr<juce::AudioFormatReader> reader(fm.createReaderFor(file)); if(!reader || reader->lengthInSamples<2 || reader->lengthInSamples>10000000) return;
                int len=(int)reader->lengthInSamples; juce::AudioBuffer<float> buf(1,len); if(!reader->read(&buf,0,len,0,true,false)) return;
                safe->remember(); for(int i=0;i<256;++i){ double x=(double)i*len/256; int a=(int)x; float f=(float)(x-a); safe->plot.wave[(size_t)i]=juce::jlimit(-1.0f,1.0f,buf.getSample(0,a)*(1-f)+buf.getSample(0,(a+1)%len)*f); } safe->plot.repaint();
            } else { auto stream=file.createOutputStream(); if(!stream) return; stream->setPosition(0); stream->truncate(); juce::WavAudioFormat wav; std::unique_ptr<juce::AudioFormatWriter> writer(wav.createWriterFor(stream.release(),44100,1,16,{},0)); if(!writer) return; juce::AudioBuffer<float> buf(1,256); for(int i=0;i<256;++i) buf.setSample(0,i,safe->plot.wave[(size_t)i]); writer->writeFromAudioSampleBuffer(buf,0,256); }
        });
    }
};
