#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace lol
{
// Keep the original JUCE comb/allpass tank. Its roomSize is actually a
// feedback coefficient, so use it for decay. Separate, asymmetric early
// reflections describe the geometry without moving the dry signal.
class SpaceTail
{
public:
    struct Settings
    {
        float amount, size, seconds, preMs, lowCut, highCut;
    };
    void prepare(double rate, Settings s)
    {
        sampleRate = (float)rate;
        line.assign((size_t)std::ceil(.3*rate)+4,0.f);
        tank.setSampleRate(rate);
        dry.reset(rate,.01);
        earlyGain.reset(rate,.01);
        for (auto* v : {&size,&delay,&hp,&lp,&cutMix}) v->reset(rate,.035);
        update(s,true);
        reset();
    }
    void reset()
    {
        tank.reset();
        std::fill(line.begin(),line.end(),0.f);
        pos = 0;
        bass = {}; treble = {};
    }

    void process(juce::AudioBuffer<float>& buffer, Settings s)
    {
        if (line.empty() || buffer.getNumChannels()==0) return;
        update(s,false);
        auto* l = buffer.getWritePointer(0);
        auto* r = buffer.getNumChannels()>1 ? buffer.getWritePointer(1) : nullptr;
        constexpr int chunk = 256;
        float sendL[chunk], sendR[chunk], earlyL[chunk], earlyR[chunk], inputMono[chunk];
        // With the original settings, skip taps, filters and their ramps.
        // Keep a short input history for enabling Pre-Delay during a note.
        const bool direct = s.size==0 && s.preMs==0 && s.lowCut==0 && s.highCut>=19999.5f
                         && !size.isSmoothing() && !delay.isSmoothing()
                         && !cutMix.isSmoothing() && !lp.isSmoothing();
        if (direct)
        {
            const int count=buffer.getNumSamples();
            earlyGain.skip(count);
            hp.skip(count);
            // Match JUCE's 10 ms linear ramp exactly, including partial blocks.
            for (int i=0; i<count && dry.isSmoothing(); ++i)
                dry.getNextValue();
            for (int i=0; i<count; ++i)
            {
                line[pos] = r ? .5f*(l[i]+r[i]) : l[i];
                if (++pos==line.size()) pos=0;
            }
            if (r) tank.processStereo(l,r,count);
            else   tank.processMono(l,count);
            bass = {}; treble = {};
            return;
        }
        for (int first=0; first<buffer.getNumSamples(); first+=chunk)
        {
            const int count = std::min(chunk,buffer.getNumSamples()-first);
            for (int i=0; i<count; ++i)
            {
                const int n = first+i;
                const float left = l[n], right = r ? r[n] : left;
                line[pos] = .5f*(left+right);
                const float pre = delay.getNextValue(), room = size.getNextValue();
                const float reflections = earlyGain.getNextValue()*room;
                const float input = pre>0.f ? tap(pre) : line[pos];
                float a=0, b=0;
                if (room>0.f)
                {
                    const float scale = (.12f+.88f*room)*sampleRate;
                    a = .44f*tap(pre+.0093f*scale) - .29f*tap(pre+.0281f*scale) + .21f*tap(pre+.0547f*scale);
                    b = .42f*tap(pre+.0149f*scale) - .28f*tap(pre+.0353f*scale) + .23f*tap(pre+.0719f*scale);
                }
                earlyL[i] = reflections*(r ? a : .5f*(a+b));
                earlyR[i] = reflections*b;
                sendL[i] = input + room*.32f*(a+b);
                sendR[i] = inputMono[i] = sendL[i];
                if (++pos==line.size()) pos=0;
            }
            if (r) tank.processStereo(sendL,sendR,count);
            else   tank.processMono(sendL,count);
            for (int i=0; i<count; ++i)
            {
                const int n = first+i;
                const float gain = dry.getNextValue(), low = hp.getNextValue();
                const float high = lp.getNextValue(), mix = cutMix.getNextValue();
                // The tank also returns its mono input. Remove that copy
                // before filtering, then mix back the original stereo dry.
                const float directSend = inputMono[i]*gain;
                auto filter = [&](size_t ch, float wet)
                {
                    bass[ch] += low*(wet-bass[ch]);
                    wet -= mix*bass[ch];
                    treble[ch] = high==1.f ? wet : treble[ch]+high*(wet-treble[ch]);
                    return treble[ch];
                };
                l[n] = filter(0,sendL[i]-directSend+earlyL[i]) + l[n]*gain;
                if (r) r[n] = filter(1,sendR[i]-directSend+earlyR[i]) + r[n]*gain;
            }
        }
    }

private:
    float tap(float offset) const noexcept
    {
        const auto whole = (size_t)offset;
        const auto i = (pos>=whole ? pos : pos+line.size())-whole;
        const auto j = i>0 ? i-1 : line.size()-1;
        return line[i]+(offset-(float)whole)*(line[j]-line[i]);
    }
    void update(Settings s,bool init)
    {
        auto set = [init](auto& value, float v)
        {
            if (init) value.setCurrentAndTargetValue(v);
            else value.setTargetValue(v);
        };
        auto coefficient = [&](float hz) { return 1.f-std::exp(-6.283185307f*hz/sampleRate); };
        set(delay,s.preMs*.001f*sampleRate);
        set(size,s.size);
        set(hp,coefficient(std::max(20.f,s.lowCut)));
        set(cutMix,std::min(1.f,s.lowCut/20.f));
        set(lp,s.highCut>=19999.5f ? 1.f : coefficient(s.highCut));
        // Nominal low-frequency RT60, calibrated to the original feedback
        // 0.7 + 0.28 * 0.48 at 1.20 seconds. Never use JUCE freeze mode.
        juce::Reverb::Parameters p;
        p.roomSize = .48f;
        if (std::abs(s.seconds-1.2f)>=.001f)
            p.roomSize = std::clamp((std::pow(.8344f,1.2f/s.seconds)-.7f)/.28f,0.f,1.f);
        p.damping=.62f;
        p.width=.85f;
        p.wetLevel=init ? .18f : s.amount*.32f;
        p.dryLevel=init ? .82f : 1.f-s.amount*.18f;
        tank.setParameters(p);
        dry.setTargetValue(2.f*p.dryLevel);
        set(earlyGain,init ? 0.f : s.amount*.48f);
    }

    juce::Reverb tank;
    juce::SmoothedValue<float> dry {.8f}, earlyGain, size, delay, hp, lp, cutMix;
    float sampleRate = 44100.f;
    std::vector<float> line;
    size_t pos = 0;
    std::array<float,2> bass {}, treble {};
};
}
