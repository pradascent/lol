#pragma once
#include "CanvasPaint.h"

namespace canvasPaint
{
// Fixed-seed, resolution independent paint relief. Corners are clipped by the
// vector dial or button, never by a stored screenshot or control mask.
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

template<class Write>
void enamel(bool gem,int width,int height,Write write)
{
    struct Relief { float z,stain; };
    std::vector<Relief> cells((size_t)((width+2)*(height+2)));
    for(int j=0;j<height+2;++j)
        for(int i=0;i<width+2;++i)
        {
            const float x=2.f*i/width-1,y=2.f*j/height-1;
            const float u=gem?x*2.7f:x*.8f-y*.6f;
            float v=gem ? y*(1.0f+.33f*x*x)+x*.19f : y*.8f+x*.6f-.15f*std::sin(u*3.1f);
            v+=.18f*pigmentNoise(u*2.4f,3.8f*v)+.065f*pigmentNoise(u*5,12*v)+.009f*std::sin(24*u+v*9)+.012f*pigmentNoise(30*u,47*v);
            const float a=pigmentNoise(2.4f*u,9*v);
            const float b=pigmentNoise(4.5f*u,19*v);
            const float c=pigmentNoise(9*u,52*v);
            const float lip=bell((a+.13f*b-.6f)*8.f);
            const float etched=bell((b+.05f*c-.6f)*12.f);
            cells[(size_t)(j*(width+2)+i)]={.63f*a+.25f*b+.08f*c+.25f*lip+.09f*etched+.024f*scatter(i,j),a};
        }
    for(int j=0;j<height;++j)
        for(int i=0;i<width;++i)
        {
            const float x=2.f*i/width-1,y=2.f*j/height-1;
            const auto* p=&cells[(size_t)((j+1)*(width+2)+i+1)];
            const float slope=(p[width+2].z-p[-width-2].z)+.44f*(p[1].z-p[-1].z);
            const float light=std::clamp(slope*(height*.91f),-66.f,88.f);
            const float spec=sat(slope*4.2f)*sat(slope*4.2f);
            float r,g,b;
            if(gem)
            {
                const float end=std::max(0.f,3.14f*std::abs(x)-2.14f);
                const float d=std::sqrt(end*end+y*y);
                const float edge=bell((d-.84f)*10), rim=bell((d-.94f)*40);
                const float sheen=bell((y+.73f+.12f*x*x)*5.5f);
                const float pool=bell((y-.82f)*10)*bell(2.6f*x);
                const float glint=bell((y+.72f+.09f*x)*36)*bell(3*x+1.6f)
                                 +bell((y-.87f)*32)*bell(4*x-.5f);
                float bevel=48*edge+93*rim+77*sheen-82*bell((d-.72f)*13)-73*bell((d-1)*21);
                const float grain=(light+53*(p->stain-.5f)+74*spec)*(.34f+.76f*sat(d+.18f));
                const float value=grain+bevel+160*glint;
                r=97+value+21*d+168*pool;
                g=10+value*.64f+24*spec+150*pool;
                b=172+value*.82f+54*d-40*pool;
            }
            else
            {
                float d=std::sqrt(x*x+y*y);
                const float shimmer=bell((x+.45f)*2)*bell((y+.6f)*3);
                const float plum=sat(.56f*x+.48f*y+.28f*p->stain);
                const float glint=bell((d-.94f)*57);
                const float value=light*.66f+spec*36+glint*37+shimmer*18-9*x-13*y
                             -22*bell((d-.88f)*17)-52*bell((d-1.f)*36);
                r=245+value-11*plum;
                g=229+value-14*plum+9*p->stain;
                b=217+value+23*plum+13*p->stain-27*bell((p->stain-.52f)*10)*shimmer;
            }
            auto byte=[](float v){return std::clamp((int)v,0,255);};
            write(i,j,Pixel{byte(r),byte(g),byte(b),255});
        }
}
}
