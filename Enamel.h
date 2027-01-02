#pragma once
#include <cstring>
#include "CanvasPaint.h"

namespace canvasPaint
{
// Fixed-seed grain for the live Timbre ribbon.
inline float scatter(int x,int y)
{
    auto n=(std::uint32_t)x*0x3c6ef35fu+(std::uint32_t)y*0x9e3779b9u;
    n=(n^(n>>15))*0x85ebca6bu;
    return (float)((n^(n>>13))>>8)*(1.f/16777216.f);
}
inline float pigmentNoise(float x,float y)
{
    const int a=(int)std::floor(x),b=(int)std::floor(y);
    auto ease=[](float f){return f*f*(3-2*f);};
    const float u=ease(x-a),v=ease(y-b);
    return (1-v)*((1-u)*scatter(a,b)+u*scatter(a+1,b))
             +v*((1-u)*scatter(a,b+1)+u*scatter(a+1,b+1));
}
inline float bell(float v) { return std::exp(-v*v); }

// A straight strip of impasto in brush coordinates, shared by every editor.
// Columns run along the grain. Each holds a continuous colour/opacity profile
// from one feathered edge to the other, in premultiplied JUCE ARGB order.
struct RibbonPaint
{
    static constexpr int length=1344, depth=288;
    std::vector<std::uint32_t> ink;
    RibbonPaint() : ink(length*depth)
    {
        for(int i=0;i<length;++i)
        {
            const float u=(i+.5f)/length;
            // Tune a comb of fine illuminated filaments in local ribbon
            // coordinates. The pigment map is shared, never a stored wave.
            const float phase=u*15.94f-.34f;
            const float bend=std::sin(phase);
            const float gleam=std::sin(phase-.52f);
            const float arch=.26f*std::sin(39*u)+.13f*std::sin(23*u);
            const float highlight=-.32f*bend-.03f*std::cos(phase)+.075f*std::sin(34*u);
            const float spark=std::pow(std::abs(gleam),5.f)*(.88f+.12f*std::cos(31*u));
            const float tail=sat(26.f*std::min(u,1-u));
            for(int j=0;j<depth;++j)
            {
                const float t=2.5f*((j+.5f)/depth-.5f);
                const float displacement=arch+.23f*std::sin(21*u+5*t)+.095f*std::sin(42*u+10*t);
                const float lane=8.72f*t+displacement+.068f*std::sin(37*t+17*u);
                const float hair=bell(5.f*std::sin(3.14159f*(lane*.81f+.45f*std::sin(19*u+4*t))));
                const float d=lane-std::round(lane);
                const float sheen=bell(5.9f*d);
                const float ridge=bell(12.f*d);
                const float thread=pigmentNoise(13*u,std::round(lane)+17);
                const float edge=std::abs(t);
                const float body=bell(2.78f*(t-.092f*bend));
                const float lustre=(sheen*94+ridge*104)*(.31f+1.04f*thread)*(.63f+.42f*edge)+hair*38;
                const float core=bell((t-highlight)*3.6f)*spark;
                const float gold=bell((t-highlight)*7.f)*spark;
                const float red=150-82*body+34*edge+lustre+156*core+89*gold;
                const float green=3-21*body+82*edge+lustre+147*core+109*gold;
                const float blue=253-84*body+lustre*.81f+13*core-55*gold;
                const float feather=sat((1.12f-edge)*2.1f);
                const float fibre=sat(.72f*feather+.21f*body+.53f*sheen+.2f*thread+core);
                const float opacity=fibre*sat((1.06f-edge)*11.f)*(tail+(1-tail)*(.05f+.91f*sheen));
                const float shadow=.33f*bell((t-.9f)*3.6f)*(1-opacity)*sat((1.22f-t)*6)*tail;
                const float alpha=opacity+shadow;
                auto channel=[&](float v,float under){
                    return (std::uint32_t)(std::clamp(v,0.f,255.f)*opacity+under*shadow+.5f);
                };
                ink[(size_t)(i*depth+j)]=((std::uint32_t)(255*alpha+.5f)<<24)
                    | (channel(red,111)<<16) | (channel(green,31)<<8) | channel(blue,174);
            }
        }
        // Prefilter sub-pixel highlights once so they travel smoothly
        // through a screen pixel at 100% as well as HiDPI.
        for(int i=0;i<length;++i)
        {
            auto* p=ink.data()+i*depth;
            auto prev=p[0];
            for(int j=1;j<depth-1;++j)
            {
                const auto centre=p[j];
                p[j]=blend(centre,blend(prev,p[j+1],128),128);
                prev=centre;
            }
        }
    }

    // Sub-pixel interpolation prevents the bright strands from shimmering
    // when the audio follower moves the curve by less than one pixel.
    static std::uint32_t blend(std::uint32_t a,std::uint32_t b,std::uint32_t f)
    {
        constexpr std::uint32_t mask=0x00ff00ffu;
        auto pair=[=](std::uint32_t p,std::uint32_t q){
            return (((p&mask)*(256-f)+(q&mask)*f)>>8)&mask;
        };
        return pair(a,b)|(pair(a>>8,b>>8)<<8);
    }

    template<class Profile>
    void warp(const Profile& profile,int w,int h,float yScale,float top,
              std::uint8_t* pixels,int stride) const
    {
        for(int x=0;x<w;++x)
        {
            const float u=(x+.5f)/w;
            const float index=u*(profile.size()-1);
            const int k=(int)index;
            const auto& a=profile[(size_t)k];
            const auto& b=profile[(size_t)k+1];
            auto mix=[=](float left,float right){return left+(right-left)*(index-k);};
            const float mid=(mix(a.y,b.y)-top)*yScale;
            const float width=std::max(.01f,mix(a.width,b.width)*yScale);
            const float shear=mix(a.shear,b.shear)*.72f;
            const auto* fibre=ink.data()+(int)(u*length)*depth;
            const int first=std::max(0,(int)(mid-1.6f*width));
            const int last=std::min(h,(int)(mid+1.6f*width)+1);
            const float inverse=1.f/width;
            // The mapping is quadratic. Advance it by finite differences
            // rather than computing the warp and converting twice per pixel.
            const float v=(first+.5f-mid)*inverse;
            const float step=inverse*(depth*.4f);
            float position=(v*(1-shear*v)*.4f+.5f)*depth-.5f;
            float delta=step*(1-shear*(2*v+inverse));
            const float curvature=2*step*shear*inverse;
            for(int y=first;y<last;++y)
            {
                const float sample=position;
                position+=delta;
                delta-=curvature;
                if(!(sample>=0 && sample<depth-1))continue;
                const auto fixed=(std::uint32_t)(sample*256);
                const auto j=fixed>>8;
                const auto colour=blend(fibre[j],fibre[j+1],fixed&255u);
                std::memcpy(pixels+stride*y+x*4,&colour,4);
            }
        }
    }
};
}
