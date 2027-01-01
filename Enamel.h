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
            const float phase=u*15.708f;
            const float bend=std::sin(phase);
            const float light=std::sin(phase-.73f);
            const float crest=std::sin(phase-.36f);
            const float fall=std::cos(phase-.3f);
            const float centre=-.57f*crest-.185f*fall+.077f*std::sin(34*u+1);
            const float spark=light*light*light*light*(.79f+.21f*std::cos(26*u+1));
            const float arch=.083f*std::sin(48*u)+.038f*std::sin(17*u);
            for(int j=0;j<depth;++j)
            {
                const float t=2.5f*((j+.5f)/depth-.5f);
                const float step=t+arch*.43f+.032f*std::sin(29*u+6*t)
                                  +.024f*std::sin(52*u+9*t)+.014f*std::sin(137*u+4*t);
                const float rough=pigmentNoise(15*u,18*step)-.5f;
                const float grain=step+.026f*rough+.005f*(pigmentNoise(40*u,75*step)-.5f);
                const float rake=pigmentNoise(9*u,31*grain);
                const float split=pigmentNoise(31*u,56*grain);
                const float fine=pigmentNoise(55*u,86*grain);
                const float distance=std::abs(t+.055f*bend+.14f*rough);
                const float body=bell(1.95f*(t+.059f*crest+.077f*rough));
                const float edge=sat((1.1f-distance)*2.1f);
                const float shade=sat((.14f+distance)*1.1f);
                const float thread=(rake-.5f)*76+(split-.5f)*55+(fine-.5f)*24;
                const float ridge=bell((rake+.24f*split-.89f)*8);
                const float gloss=(thread+ridge*37+rough*29)*(.44f+.83f*shade);
                const float sheen=bell((grain-centre)*3.2f)*spark;
                const float gleam=bell((grain-centre+.02f)*10)*spark;
                const float strand=bell((grain-centre-.12f*crest)*43)*spark;
                const float pearl=gloss+91*sheen+139*gleam+175*strand;
                const float red=194-93*body+42*shade+pearl;
                const float green=95-80*body+77*shade+pearl*.94f;
                const float blue=251-51*body+gloss*.43f+sheen*18-gleam*86+strand*60;
                const float opacity=sat(edge*edge*(3-2*edge)*(.84f+.18f*body+.13f*rough));
                const float shadow=.105f*bell((t-.86f)*4.1f)*(1-opacity)*sat((1.17f-t)*6);
                const float alpha=opacity+shadow;
                auto channel=[&](float v,float under){
                    return (std::uint32_t)(std::clamp(v,0.f,255.f)*opacity+under*shadow+.5f);
                };
                ink[(size_t)(i*depth+j)]=((std::uint32_t)(255*alpha+.5f)<<24)
                    | (channel(red,88)<<16) | (channel(green,31)<<8) | channel(blue,118);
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
