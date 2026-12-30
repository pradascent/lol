#pragma once
#include "PluginProcessor.h"
#include <map>
#include <set>
#include <string>
#include <random>
#include <deque>
#include <numeric>
#include <algorithm>
#include <cmath>

namespace variation
{
using Patch = std::map<std::string, float>;
inline constexpr const char* names[] = { "Bass", "Lead", "Pluck", "Bell", "Pad", "Keys", "Experimental" };
struct Request
{
    Patch source, defaults;
    std::set<std::string> locks;
    std::array<LOLAudioProcessor::CustomWave, 3> waves {};
    int family = 0;
    float chaos = 0.5f;
    bool mutate = false;
};

// Capture on the message thread. No live parameter or component references cross threads.
inline Request snapshot(LOLAudioProcessor& synth, int family, float chaos, bool mutate)
{
    Request r;
    r.family = std::clamp(family, 0, 6);
    r.chaos = std::clamp(chaos, 0.f, 1.f);
    r.mutate = mutate;
    for (auto* base : synth.getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*>(base))
        {
            auto id = p->getParameterID();
            r.source[id.toStdString()] = p->convertFrom0to1(p->getValue());
            r.defaults[id.toStdString()] = p->convertFrom0to1(p->getDefaultValue());
            if (synth.isLocked(id)) r.locks.insert(id.toStdString());
        }
    for (int i=0; i<3; ++i) r.waves[(size_t)i] = synth.getCustomWave(i);
    return r;
}

// Probabilities for active layers and modulation. Each family has three source topologies.
// The first two layers are interchanged on solo-B patches, preserving a pitched source.
struct Profile
{
    float a, b, c, fm, spread, lfo, chorus, delay, reverb, alternateFilter;
    float attack, decay, sustain, release, cutoff;
    int bShapes[5], cShapes[4];
};
constexpr Profile profiles[] = {
    {.96f,.52f,.18f,.31f,.15f,.27f,.10f,.06f,.12f,.10f, .003f,.48f,.64f,.14f,1100, {0,0,1,2,3},{0,0,3,4}},
    {.94f,.74f,.35f,.48f,.73f,.45f,.40f,.69f,.70f,.19f, .012f,.51f,.72f,.28f,5600, {1,1,2,3,4},{0,1,2,4}},
    {.92f,.48f,.28f,.60f,.32f,.11f,.26f,.57f,.65f,.14f, .002f,.36f,.04f,.26f,2100, {0,0,2,3,4},{0,3,3,4}},
    {.99f,.34f,.49f,.95f,.21f,.14f,.22f,.43f,.93f,.04f, .003f,1.9f,.01f,1.6f,9800, {0,0,0,3,4},{0,0,0,3}},
    {.89f,.92f,.74f,.20f,.93f,.92f,.87f,.30f,.98f,.25f, .31f,1.4f,.80f,2.2f,2800, {1,1,3,3,4},{0,1,3,4}},
    {.91f,.66f,.38f,.58f,.24f,.41f,.59f,.18f,.55f,.08f, .009f,1.08f,.30f,.59f,4200, {0,0,1,3,4},{0,0,3,4}},
    {.83f,.83f,.77f,.82f,.62f,.96f,.45f,.72f,.78f,.69f, .053f,.81f,.46f,.92f,3650, {0,1,2,3,4},{1,2,3,4}}
};
struct Designer
{
    std::mt19937 rng;
    explicit Designer(unsigned seed) : rng(seed) {}
    float unit() { return std::generate_canonical<float,24>(rng); }
    bool chance(float p) { return unit() < p; }
    int pick(int n) { return std::uniform_int_distribution<int>(0,n-1)(rng); }

    Patch recipe(const Request& r, int style)
    {
        const auto& f = profiles[r.family];
        const float k = r.chaos;
        auto vary = [&](float x, float depth = .65f) {
            return x * std::exp2((unit()*2-1) * depth * (.24f + 1.45f*k));
        };
        auto& defaults = r.defaults;
        Patch p = defaults;
        const bool a = chance(f.a), b = !a || chance(f.b), c = chance(f.c);
        p["OSC_A_LEVEL"] = a ? 1.f : 0.f;
        p["OSC_B_LEVEL"] = b ? 1.f : 0.f;
        p["OSC_MIX"] = !a ? 1.f : b ? std::min(.64f,vary(.33f)) : 0.f;
        p["OSC_C"] = c ? vary(.21f) : 0.f;
        p["SHAPE_B"] = (float)f.bShapes[pick(5)];
        p["SHAPE_C"] = (float)f.cShapes[pick(4)];
        p["DETUNE"] = c ? (unit()-.5f)*(5+22*k) : 0;
        p["MOVEMENT"] = b ? unit()*(.13f+.7f*k) : 0;
        p["ATTACK"] = std::clamp(vary(f.attack,1.35f),.001f,.57f);
        p["DECAY"] = std::min(3.f,vary(f.decay));
        p["SUSTAIN"] = std::min(.95f,vary(f.sustain,.48f));
        p["RELEASE"] = std::min(4.5f,vary(f.release));
        p["CUTOFF"] = std::clamp(vary(f.cutoff,1.1f),410.f,16500.f);
        p["RESONANCE"] = .04f + unit()*(.14f+.26f*k);
        p["FENV"] = vary(.19f);
        p["FILTER_TYPE"] = chance(f.alternateFilter) ? (r.family==6 ? (float)(1+pick(4)) : 3.f) : 0.f;
        p["SUB"] = 0;
        p["FM_DEEP"] = chance(f.fm) ? vary(.17f) : 0;
        p["FM"] = a && b && p["FM_DEEP"] > 0 ? .08f + .5f*p["MOVEMENT"] : 0;
        p["FM_RATIO"] = (float)(1+pick(4));
        p["UNISON"] = chance(f.spread) ? vary(r.family==0 ? .11f : .38f) : 0;
        p["LFO"] = chance(f.lfo) ? vary(.14f) : 0;
        p["LFO_RATE"] = r.family == 4 ? vary(.28f) : vary(2.4f,1.2f);
        p["CHORUS"] = chance(f.chorus) ? vary(.29f) : 0;
        p["DELAY"] = chance(f.delay) ? vary(.21f) : 0;
        p["REVERB"] = chance(f.reverb) ? vary(r.family == 4 || r.family == 3 ? .32f : .16f) : 0;
        if (c && r.family != 0) p["OSC_C_OCT"] = chance(.51f) ? 1.f : 0.f;
        switch (r.family*3 + style)
        {
            case 0: // rounded 808
                p["SHAPE_A"]=0; p["SUB"]=vary(.44f); p["CUTOFF"]=std::max(1150.f,p["CUTOFF"]); p["PITCH_ENV"]=vary(.19f);
                p["DECAY"]=vary(1.13f); p["DRIVE"]=vary(.18f); p["SUSTAIN"]=.12f; break;
            case 1: // detuned reese
                p["SHAPE_A"]=1; p["SHAPE_B"]=1; p["MOVEMENT"]=.56f+.38f*unit();
                p["UNISON"]=vary(.29f); p["SUB"]=.29f; p["DIST"]=vary(.14f); break;
            case 2: // plucked acid
                p["SHAPE_A"]=2; p["CUTOFF"]=vary(870,.58f); p["FENV"]=vary(.49f);
                p["RESONANCE"]=.31f+.22f*unit(); p["DECAY"]=vary(.29f); p["SLOPE"]=1; break;
            case 3: // stacked saw
                p["SHAPE_A"]=1; p["SUPER"]=vary(.33f); p["UNISON"]=vary(.48f); break;
            case 4: // hollow square
                p["SHAPE_A"]=2; p["MORPH"]=vary(.09f); p["LFO2_DEPTH"]=vary(.054f);
                p["LFO2_RATE"]=vary(5,.4f); p["CUTOFF"]=vary(3400); break;
            case 5: // folded reed
                p["SHAPE_A"]=3; p["FOLD"]=vary(.21f); p["FM_DEEP"]=vary(.24f);
                p["ATTACK"]=vary(.038f); p["DELAY"]=vary(.27f); break;
            case 6: // palm mute
                p["SHAPE_A"]=1; p["PLUCK"]=vary(.31f); p["CUTOFF"]=vary(760);
                p["FENV"]=vary(.61f); p["SLOPE"]=1; break;
            case 7: // wooden mallet
                p["SHAPE_A"]=0; p["PLUCK"]=vary(.63f); p["FM_RATIO"]=vary(3.2f,.25f);
                p["NOISE"]=vary(.025f); p["SUSTAIN"]=0; break;
            case 8: // pixel
                p["SHAPE_A"]=2; p["PLUCK"]=vary(.46f); p["DIST_TYPE"]=3;
                p["DIST"]=vary(.115f); p["DECAY"]=vary(.18f); p["PITCH_ENV"]=vary(.048f); break;
            case 9: // glass
                p["SHAPE_A"]=0; p["FM_RATIO"]=6.98f+(unit()-.5f)*k;
                p["FM_DEEP"]=vary(.24f); p["PLUCK"]=vary(.4f); break;
            case 10: // bronze
                p["SHAPE_A"]=3; p["FM_RATIO"]=vary(2.71f,.24f); p["FM_DEEP"]=vary(.38f);
                p["DECAY"]=vary(1.22f); p["OSC_C_SEMI"]=7; break;
            case 11: // chimes
                p["SHAPE_A"]=4; p["OSC_B_OCT"]=1; p["FM_RATIO"]=4;
                p["PLUCK"]=vary(.37f); p["DELAY"]=vary(.32f); p["ATTACK"]=vary(.015f); break;
            case 12: // slow strings
                p["SHAPE_A"]=1; p["SUPER"]=vary(.24f); p["CUTOFF"]=vary(1540); break;
            case 13: // moving choir
                p["SHAPE_A"]=2; p["FILTER_TYPE"]=4; p["CUTOFF"]=vary(780,.62f);
                p["LFO"]=vary(.19f); p["FENV"]=.055f; break;
            case 14: // air
                p["SHAPE_A"]=3; p["NOISE"]=vary(.062f); p["LFO2_TARGET"]=4;
                p["LFO2_DEPTH"]=vary(.39f); p["LFO2_RATE"]=vary(.21f); break;
            case 15: // tine
                p["SHAPE_A"]=0; p["FM_RATIO"]=chance(.5f)?2.f:3.f;
                p["FM_DEEP"]=vary(.24f); p["PLUCK"]=vary(.26f); break;
            case 16: // organ
                p["SHAPE_A"]=4; p["OSC_B_OCT"]=1; p["SUSTAIN"]=.77f;
                p["LFO2_TARGET"]=1; p["LFO2_DEPTH"]=vary(.21f); p["LFO2_RATE"]=vary(4.6f,.35f); break;
            case 17: // clav
                p["SHAPE_A"]=2; p["DECAY"]=vary(.38f); p["CUTOFF"]=vary(1200);
                p["FENV"]=vary(.44f); p["DRIVE"]=vary(.14f); break;
            case 18: // metallic
                p["SHAPE_A"]=0; p["FM_RATIO"]=vary(6.7f,.5f); p["FM_DEEP"]=vary(.51f);
                p["FOLD"]=vary(.25f); p["PITCH_ENV"]=vary(.09f); break;
            case 19: // vowel sweep
                p["SHAPE_A"]=1; p["FILTER_TYPE"]=4; p["CUTOFF"]=vary(950);
                p["LFO"]=vary(.39f); p["LFO_RATE"]=vary(1.6f); break;
            case 20: // chopped noise
                p["SHAPE_A"]=3; p["NOISE"]=vary(.13f); p["DIST_TYPE"]=3;
                p["DIST"]=vary(.23f); p["LFO2_DEPTH"]=vary(.58f); p["LFO2_TARGET"]=1;
                p["LFO2_RATE"]=vary(7.f,.46f); break;
        }
        if (!a) { p["SHAPE_B"]=p["SHAPE_A"]; p["SUPER"]=0; p["OSC_B_OCT"]=0; }
        if (k>.66f && chance((k-.66f)*1.6f))
        {
            if (a) p["SHAPE_A"]=(float)pick(5);
            p["MORPH"]=unit()*.55f;
            if (c) p["OSC_C_SEMI"]=chance(.55f) ? 7.f : -5.f;
            p["OTT"]=unit()*.23f;
        }
        // DNA controls bias recipes, without changing the playback DSP.
        auto dna = [&](const char* id) {
            auto it = r.source.find(id);
            return it == r.source.end() ? .5f : std::clamp(it->second,0.f,1.f);
        };
        for (auto id : {"DNA_UNIQUENESS","DNA_AGGRESSION","DNA_MOTION","DNA_CLARITY","DNA_EXPERIMENT"})
            if (r.source.count(id)) p[id] = dna(id);
        const float aggression = dna("DNA_AGGRESSION");
        const float motion = dna("DNA_MOTION");
        const float clarity = dna("DNA_CLARITY");
        const float experiment = dna("DNA_EXPERIMENT");
        for (auto id : {"FM_DEEP","DRIVE","DIST","FOLD"})
            p[id] *= .35f + 1.3f * aggression;
        for (auto id : {"MOVEMENT","LFO","LFO2_DEPTH"})
            p[id] *= .25f + 1.5f * motion;
        if (clarity > .5f)
        {
            const float clean = 2.f * (clarity - .5f);
            p["OSC_C"] *= 1.f - .45f * clean;
            p["NOISE"] *= 1.f - .55f * clean;
            p["RESONANCE"] *= 1.f - .25f * clean;
            p["REVERB"] *= 1.f - .3f * clean;
        }
        if (experiment > .5f && chance(experiment - .5f))
        {
            p["MORPH"] = std::max(p["MORPH"], unit() * experiment * .5f);
            if (b && a) p["SHAPE_B"] = (float)pick(5);
        }
        for (auto& [id,v] : p)
        {
            if (id=="CUTOFF") v=std::clamp(v,180.f,17500.f);
            else if (id=="FM_RATIO") v=std::clamp(v,.5f,12.f);
            else if (id=="LFO_RATE" || id=="LFO2_RATE") v=std::clamp(v,.1f,12.f);
            else if (id=="DECAY") v=std::clamp(v,.05f,3.f);
            else if (id=="RELEASE") v=std::clamp(v,.04f,5.f);
            else if (id=="REVERB" || id=="DELAY") v=std::min(v,.58f);
            else if (id=="RESONANCE") v=std::min(v,.72f);
            else if (id=="DETUNE" || id=="OSC_C_SEMI" || id=="FILTER_TYPE" || id=="DIST_TYPE"
                     || id=="LFO2_TARGET" || id=="ARP_RATE" || id.find("SHAPE_")==0) continue;
            else v=std::clamp(v,0.f,1.f);
        }
        return p;
    }

    Patch propose(const Request& r, int style)
    {
        auto target = recipe(r,style);
        for (const auto& id : r.locks) target[id]=r.source.at(id);
        if (!r.mutate) return target;
        auto p = r.source;
        if (r.chaos<=0) return p;
        // Hold pitch, A's waveform, layer switches and the arpeggiator. At high
        // Chaos allow discrete changes to secondary sources and routing.
        std::vector<std::string> pool;
        for (auto id : { "OSC_MIX","OSC_C","DETUNE","FM","FM_DEEP","FM_RATIO","SUB","FOLD","MOVEMENT",
                         "CUTOFF","RESONANCE","FENV","UNISON","LFO","LFO_RATE","LFO2_DEPTH","LFO2_RATE",
                         "ATTACK","DECAY","SUSTAIN","RELEASE","PLUCK","NOISE","PITCH_ENV","DRIVE","DIST",
                         "SUPER","MORPH","OTT","CHORUS","REVERB","DELAY" })
            if (std::abs(p.at(id)-target.at(id))>.0001f) pool.emplace_back(id);
        std::shuffle(pool.begin(),pool.end(),rng);
        int count=std::min((int)pool.size(),2+(int)(r.chaos*20));
        for (int i=0; i<count; ++i)
        {
            const auto& id=pool[(size_t)i];
            float& v=p[id];
            const float blend=(.032f+.78f*r.chaos)*(.64f+.36f*unit());
            if (id=="CUTOFF" || id=="ATTACK" || id=="RELEASE" || id=="DECAY")
                v *= std::pow(target[id]/v,blend);
            else v += (target[id]-v)*blend;
        }
        if (r.chaos>.62f)
            for (auto id : {"SHAPE_B","SHAPE_C","FILTER_TYPE","DIST_TYPE","LFO2_TARGET","SLOPE"})
                if (chance((r.chaos-.62f)*2)) p[id]=target[id];
        return p;
    }
};
}

namespace variation
{
struct Metrics
{
    float rms=0, peak=0, brightness=0, width=0, attackShare=0, crest=0, tail=0;
    bool valid=false;
    float distance(const Metrics& b) const
    {
        return std::abs(brightness-b.brightness)*2 + std::abs(width-b.width)
             + std::abs(attackShare-b.attackShare) + std::abs(crest-b.crest)*.05f
             + std::abs(tail-b.tail);
    }
};

inline void install(LOLAudioProcessor& synth, const Patch& p)
{
    for (const auto& [id,v] : p)
    {
        auto* param = synth.parameters.getParameter(id.c_str());
        jassert(param != nullptr);
        if (param) param->setValueNotifyingHost(param->convertTo0to1(v));
    }
}

// One independent processor per probe keeps voice, chorus and reverb tails isolated.
// The high-pass energy ratio estimates spectral brightness without an audio-thread FFT.
inline Metrics measure(const Patch& p, const Request& r, int note, int rate=44100, bool full=false)
{
    LOLAudioProcessor copy;
    install(copy,p);
    int index=0;
    for (auto id : {"SHAPE_A","SHAPE_B","SHAPE_C"})
    {
        if (p.at(id)==5.f) copy.setCustomWave(index,r.waves[(size_t)index]);
        ++index;
    }
    constexpr int block=256;
    copy.setRateAndBufferSizeDetails(rate,block);
    copy.prepareToPlay(rate,block);
    juce::AudioBuffer<float> audio(2,block);
    juce::MidiBuffer midi;
    const int blocks=(int)((full ? 1.18 : .61)*rate/block);
    const int off=(int)((full ? .82 : .48)*rate/block);
    double sum=0, high=0, side=0, onset=0, tail=0;
    float low=0;
    const float alpha=1-std::exp(-2.f*3.14159265f*1600/rate);
    Metrics m;
    for (int i=0;i<blocks;++i)
    {
        midi.clear(); audio.clear();
        if (i==0) midi.addEvent(juce::MidiMessage::noteOn(1,note,full ? 1.f : .91f),0);
        if (i==off) midi.addEvent(juce::MidiMessage::noteOff(1,note),0);
        copy.processBlock(audio,midi);
        for (int s=0;s<block;++s)
        {
            float l=audio.getSample(0,s), right=audio.getSample(1,s);
            if (!std::isfinite(l) || !std::isfinite(right)) return {};
            m.peak=std::max({m.peak,std::abs(l),std::abs(right)});
            const float e=.5f*(l*l+right*right), mid=.5f*(l+right);
            sum+=e;
            low+=alpha*(mid-low);
            high+=(mid-low)*(mid-low);
            side+=.25f*(l-right)*(l-right);
            if (i*block+s<rate/10) onset+=e;
            if (i>=off) tail+=e;
        }
    }
    if (sum<1.e-10) return {};
    m.rms=(float)std::sqrt(sum/(blocks*block));
    m.width=(float)std::sqrt(side/sum);
    m.brightness=(float)std::sqrt(high/sum);
    m.crest=m.peak/m.rms;
    m.attackShare=(float)(onset/sum); m.tail=(float)(tail/sum);
    m.valid=m.peak<.8999f && m.rms>.002f && m.peak>.012f;
    return m;
}

inline float distance(const Patch& a,const Patch& b)
{
    float sum=0;
    for (auto id : {"SHAPE_A","SHAPE_B","SHAPE_C","FILTER_TYPE","DIST_TYPE","SLOPE","LFO2_TARGET"})
        if (a.at(id)!=b.at(id)) sum+=.20f;
    for (auto id : {"OSC_A_LEVEL","OSC_B_LEVEL","OSC_MIX","OSC_C","FM","FM_DEEP","SUB","DRIVE",
                    "MORPH","PLUCK","NOISE","MOVEMENT","FOLD","FENV","RESONANCE","PITCH_ENV","SUSTAIN",
                    "LFO","LFO2_DEPTH","UNISON","CHORUS","REVERB","DELAY","SUPER","DIST","OTT"})
        sum+=std::abs(a.at(id)-b.at(id));
    for (auto id : {"CUTOFF","ATTACK","DECAY","RELEASE","FM_RATIO","LFO_RATE","LFO2_RATE"})
        sum+=.15f*std::abs(std::log2(a.at(id)/b.at(id)));
    return sum+std::abs(a.at("DETUNE")-b.at("DETUNE"))/40.f;
}
struct Result
{
    Patch patch;
    Metrics metrics;
    int style=-1, attempts=0, family=-1;
};
using History=std::deque<Result>;
inline void remember(History& history,const Result& result)
{
    history.push_back(result);
    if (history.size()>18) history.pop_front();
}

inline Result search(const Request& r, const History& past, unsigned seed,
                     const std::atomic<bool>* cancel=nullptr)
{
    if (r.mutate && r.chaos<=0) return {};
    Designer designer(seed);
    const int start=designer.pick(3);
    const auto stopped=[&]{return cancel && cancel->load();};
    for (int i=0;i<36 && !stopped();++i)
    {
        int style=(start+i)%3;
        if (i<9 && !r.mutate && !past.empty() && past.back().family==r.family && past.back().style==style) continue;
        auto p=designer.propose(r,style);
        const auto dnaIt = r.source.find("DNA_UNIQUENESS");
        const float uniqueness = dnaIt == r.source.end() ? .5f : std::clamp(dnaIt->second,0.f,1.f);
        const float minimum=(r.mutate ? .002f+.061f*r.chaos : .46f) * (.65f+.7f*uniqueness);
        if (distance(p,r.source)<minimum) continue;
        bool repeat=false;
        for (auto& old:past)
            if (distance(p,old.patch)<minimum) { repeat=true; break; }
        if (repeat) continue;
        auto m=measure(p,r,60);
        if (!m.valid || stopped()) continue;
        for (auto& old:past)
            if (m.distance(old.metrics)<(r.mutate?.001f+.022f*r.chaos:.078f))
            { repeat=true; break; }
        if (repeat) continue;
        auto bass=measure(p,r,36);
        if (!bass.valid || stopped()) continue;
        auto high=measure(p,r,84);
        if (!high.valid || stopped()) continue;
        const float quiet=std::min({bass.rms,m.rms,high.rms});
        const float loud=std::max({bass.rms,m.rms,high.rms});
        const float maximumPeak=std::max({bass.peak,m.peak,high.peak});
        // Don't try to fix a badly unbalanced patch with a master gain change.
        if (!r.mutate && loud>3.75f*quiet) continue;
        float gain=1;
        if (!r.locks.count("MATCH_DB"))
        {
            const float limit=r.mutate ? 2.5f*r.chaos : 9.f;
            const float reference=std::sqrt(m.rms*std::sqrt(bass.rms*high.rms));
            const float desired=std::min({.063f/reference,.62f/maximumPeak,.104f/loud});
            const float delta=std::clamp(20.f*std::log10(desired),-limit,limit);
            const float old=p["MATCH_DB"];
            p["MATCH_DB"]=std::clamp(old+delta,-12.f,9.f);
            gain=std::pow(10.f,(p["MATCH_DB"]-old)/20.f);
            m.rms*=gain; m.peak*=gain;
        }
        if (quiet*gain<(r.mutate?.003f:.021f) || loud*gain>(r.mutate?.18f:.12f)
            || maximumPeak*gain>=.82f) continue;
        return {std::move(p),m,style,i+1,r.family};
    }
    return {};
}
}
