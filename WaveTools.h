#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

namespace lolwave
{
using Cycle = std::array<float,256>;
inline void centre(Cycle& wave,bool normalise=false)
{
    double sum=0;
    for(auto& v:wave)
    {
        if(!std::isfinite(v))v=0;
        sum+=v;
    }
    // A floating-point WAV may exceed unity. Scale the entire centred
    // cycle together instead of clipping the tops of individual samples.
    const double mean=sum/wave.size();
    double peak=0;
    for(float v:wave)peak=std::max(peak,std::abs(v-mean));
    if(peak<1.e-6){wave.fill(0);return;}
    const double gain=normalise || peak>1. ? 1./peak : 1.;
    for(auto& v:wave)v=(float)((v-mean)*gain);
}

inline Cycle randomCycle(std::mt19937& rng)
{
    constexpr double turn=6.283185307179586;
    auto random=[&](){return std::generate_canonical<double,24>(rng);};
    const int style=(int)(rng()%5),partials=4+(int)(rng()%13);
    const double bias=random()*.48+.18,depth=.4+random()*1.7;
    const int ratio=2+(int)(rng()%4);
    Cycle wave{};
    for(int k=1;k<=partials;++k)
    {
        const double phase=k==1 ? 0 : turn*random();
        double gain=k==1 ? 1 : (.15+.85*random())/std::pow((double)k,.68);
        if(style==0 && k%2==0)gain*=.08;                    // hollow
        if(style==1 && k>1)gain*=1.6*std::sin(k*bias*turn); // variable pulse
        if(style==2 && k>1)gain*=k%ratio==0 ? 1.8 : .09;   // harmonic clusters
        if(style==3 && k>1)gain*=.27;
        if(style==4 && k>1)gain*=.16;
        for(size_t n=0;n<wave.size();++n)
        {
            double t=(double)n/wave.size();
            if(style==3)t=t<bias ? .5*t/bias : .5+.5*(t-bias)/(1-bias);
            const double mod=style==4 && k==1 ? depth*std::sin(turn*ratio*t) : 0.;
            wave[n]+=(float)(gain*std::sin(turn*k*t+phase+mod));
        }
    }
    centre(wave,true);
    return wave;
}

// Each oscillator has its own draft and live state. One drag (including
// all interpolated points) is a single undoable operation.
struct State
{
    Cycle draft{},saved{};
    int shape=-1;
};
struct Slot
{
    State current;
    std::vector<State> history;
    void remember()
    {
        if(history.size()>=64)history.erase(history.begin());
        history.push_back(current);
    }
    bool undo()
    {
        if(history.empty())return false;
        current=history.back();
        history.pop_back();
        return true;
    }
};

// Immutable banks are retained by the processor. A held voice crossfades at
// identical phase, including unison copies. New notes start directly on target.
template<class Bank>
struct Transition
{
    struct Source { int shape=-1; const Bank* bank=nullptr; };
    Source from,to;
    float blend=1,increment=1;
    void prepare(double rate)
    {
        increment=1.f/(float)std::max(1.,rate*.008);
        to={}; blend=1;
    }
    void request(int shape,const Bank* bank)
    {
        if(blend<1 || (shape==to.shape && (shape!=5 || bank==to.bank)))return;
        from=to;to={shape,bank};
        blend=from.shape>=0 && (shape==5 || from.shape==5) ? 0.f : 1.f;
    }
    template<class Read>
    float sample(Read read) const noexcept
    {
        const float v=read(to);
        if(blend>=1)return v;
        const float old=read(from);
        return old+(v-old)*blend;
    }
    void advance() noexcept {blend=std::min(1.f,blend+increment);}
};
}
