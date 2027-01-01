#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace canvasPaint
{
inline float sat(float x) { return std::clamp(x,0.f,1.f); }

// Preserve each corner at the scale of its destination radius. Along
// unusually wide rails and buttons overlap the inner paint in the original
// brush direction, with a soft transition instead of a mirrored seam.
struct SliceAxis
{
    int source,target;
    float cap,edge;
    int passes=1;

    SliceAxis(int src,int dst,float srcCap,float dstCap,bool repeat=false)
        : source(src),target(dst),cap(std::min(src*.49f,srcCap)),
          edge(std::min(dst*.49f,dstCap))
    {
        const float span=(dst-2*edge)*cap;
        const float unit=(src-2*cap)*edge;
        if(repeat && unit>0 && span>2.45f*unit)
            passes=span>3.9f*unit?3:2;
    }
    struct Coordinate { float a,b; unsigned amount; };
    Coordinate position(int i) const
    {
        const float p=i+.5f;
        if(edge>0 && p<edge)return {cap*p/edge,0,0};
        if(edge>0 && p>target-edge)return {source-cap*(target-p)/edge,0,0};
        constexpr float step=.72f;
        const float length=source-2*cap;
        const float t=(p-edge)/(target-2*edge)*(1+step*(passes-1));
        const int run=std::min(passes-1,(int)(t/step));
        const float u=t-step*run;
        const float pos=cap+u*length;
        if(run==0 || u>=1-step)return {pos,0,0};
        const float f=u/(1-step);
        return {pos+step*length,pos,(unsigned)(f*f*(3-2*f)*256)};
    }
};

// A single sampling pass avoids the seams between separate clipped image
// draws at fractional DPI. All inputs are premultiplied 32-bit pixels.
struct Surface
{
    const std::uint8_t* data;
    int width,height,stride;
    struct Sample { int index; unsigned fraction; };
    static Sample split(float position,int length)
    {
        const float p=std::clamp(position-.5f,0.f,(float)length-1.f);
        const int i=std::min((int)p,length-2);
        return {i,(unsigned)((p-i)*256)};
    }
    static std::uint32_t mix(std::uint32_t a,std::uint32_t b,unsigned f)
    {
        constexpr std::uint32_t mask=0x00ff00ffu;
        auto pair=[=](std::uint32_t p,std::uint32_t q){
            return (((p&mask)*(256-f)+(q&mask)*f)>>8)&mask;
        };
        return pair(a,b)|(pair(a>>8,b>>8)<<8);
    }
    static std::uint32_t read(const std::uint8_t* p)
    {
        std::uint32_t v;
        std::memcpy(&v,p,sizeof v);
        return v;
    }
    static std::uint32_t interpolate(const std::uint8_t* row,Sample x)
    {
        const auto* p=row+x.index*4;
        return mix(read(p),read(p+4),x.fraction);
    }
    void render(std::uint8_t* out,int pitch,SliceAxis xs,SliceAxis ys) const
    {
        struct Column { Sample a,b; unsigned amount; };
        std::vector<Column> columns((size_t)xs.target);
        for(int x=0;x<xs.target;++x)
        {
            const auto u=xs.position(x);
            columns[(size_t)x]={split(u.a,width),split(u.b,width),u.amount};
        }
        for(int y=0;y<ys.target;++y)
        {
            const auto v=split(ys.position(y).a,height);
            const auto* row=data+v.index*stride;
            auto sample=[&](Sample x){
                return mix(interpolate(row,x),interpolate(row+stride,x),v.fraction);
            };
            for(int x=0;x<xs.target;++x)
            {
                const auto& u=columns[(size_t)x];
                auto value=sample(u.a);
                if(u.amount)value=mix(value,sample(u.b),u.amount);
                std::memcpy(out+y*pitch+x*4,&value,4);
            }
        }
    }
};

// Native v3 alpha bounds, excluding the transparent export margins.
struct Crop { int x,y,w,h; };
constexpr Crop nacre{8,6,382,387}, crystal{11,9,770,274}, ivory{10,18,446,152};
inline Crop panelCrop(int variant)
{
    const int dx=variant%3*3,dy=variant/3*2;
    return {9+dx,8+dy,926-dx-3+dy/2,453-dy-dx/2};
}
}
