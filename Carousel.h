#pragma once
#include "CanvasPaint.h"

namespace canvasPaint
{
// Only the centre strip is sampled. The two sources are transient snapshots
// of the real controls, never a stored page or a video frame.
struct Carousel
{
    static constexpr double duration=.47;
    double start=0;
    float position=0;
    int direction=1,origin=-1;
    std::vector<std::uint32_t> row;

    void begin(double now,int from,int to,int width,bool interrupted,bool reverse)
    {
        direction=to>from ? 1 : -1;
        origin=interrupted && !reverse ? -1 : from;
        // A reversal starts at the same cut between the same two panels.
        position=reverse ? 1.f-position : 0.f;
        start=now-duration*(1-std::pow(1.-position,1./3.4));
        row.resize((size_t)width+1);
    }
    bool advance(double now)
    {
        const double q=std::clamp((now-start)/duration,0.,1.);
        position=(float)(1.-std::pow(1.-q,3.4));
        return q<1.;
    }
    void render(const Surface& outgoing,const Surface& incoming,
                std::uint8_t* output,int pitch,double now)
    {
        const auto& left=direction>0?outgoing:incoming;
        const auto& right=direction>0?incoming:outgoing;
        const int w=left.width;
        const float cut=(direction>0?position:1-position)*w;
        const int offset=(int)cut;
        const int first=w-offset;
        const unsigned f=(unsigned)((cut-offset)*256);
        const double remain=std::clamp(1.-(now-start)/duration,0.,1.);
        const double speed=w*3.4*std::pow(remain,2.4)/duration;
        const double blur=std::min(18.*w/1254.,speed*.0055);
        const int taps=blur<.35?1:std::max(2,(int)std::round(blur));
        const int half=taps/2;
        const auto inv=(unsigned)std::round(65536./taps);
        for(int y=0;y<left.height;++y)
        {
            auto* dst=output+y*pitch;
            std::memcpy(row.data(),left.data+y*left.stride+offset*4,(size_t)first*4);
            std::memcpy(row.data()+first,right.data+y*right.stride,(size_t)offset*4);
            row[(size_t)w]=row[(size_t)w-1];
            if(taps==1)
            {
                if(f==0){std::memcpy(dst,row.data(),(size_t)w*4);continue;}
                for(int x=0;x<w;++x)
                {
                    const auto value=Surface::mix(row[(size_t)x],row[(size_t)x+1],f);
                    std::memcpy(dst+4*x,&value,4);
                }
                continue;
            }
            // Rolling horizontal box filter, constant work per pixel even
            // during the fastest part of the slide. Panel captures are opaque.
            unsigned r=0,g=0,b=0;
            auto add=[&](unsigned p){r+=(p>>16)&255;g+=(p>>8)&255;b+=p&255;};
            auto avg=[=](unsigned sum){return (sum*inv+32768u)>>16;};
            for(int j=0;j<taps;++j)add(row[(size_t)std::clamp(j-half,0,w-1)]);
            for(int x=0;x<w;++x)
            {
                const std::uint32_t value=0xff000000u|(avg(r)<<16)|(avg(g)<<8)|avg(b);
                std::memcpy(dst+4*x,&value,4);
                const auto old=row[(size_t)std::max(0,x-half)];
                r-=(old>>16)&255;g-=(old>>8)&255;b-=old&255;
                add(row[(size_t)std::min(w-1,x+taps-half)]);
            }
        }
    }
};
}
