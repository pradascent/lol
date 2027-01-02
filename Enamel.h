#pragma once
#include "CanvasPaint.h"
#include <array>

namespace canvasPaint
{
// LOL-Timbre-Vlad-Preset.json. Visual constants only, independent of APVTS.
struct Gradient
{
    static constexpr int count=32;
    static constexpr float thickness=.44f, length=1.f, spread=.43f, chaos=.55f;
    static constexpr float speed=45.f, relief=.58f, contrast=.52f, gold=1.f;
    static constexpr float amplitude=.64f, idle=.08f;
    static constexpr float tau=6.28318530718f;
    static constexpr int steps=144;
    using Pixel=std::uint32_t;
    struct Point { float centre, band; };
    struct Stroke
    {
        int material;
        float v,left,right,hz,rate,rate2,offset,offset2;
        std::array<float,steps+1> curl,width;
        // Column-major premultiplied pigments, shared between plug-in instances.
        std::vector<Pixel> high,low;
    };
    std::array<Stroke,count> strokes;
    static float seed(int n)
    {
        const double a=std::sin(n*127.1+311.7)*43758.5453123;
        return (float)(a-std::floor(a));
    }
    Gradient()
    {
        for(int j=0;j<count;++j)
        {
            auto& s=strokes[(size_t)j];
            s.v=2.f*j/(count-1)-1;
            const float edge=std::abs(s.v), span=std::min(.99f,.31f+.72f*length);
            s.left=std::max(.025f,.5f-span/2+.028f*(seed(j+3)-.5f));
            s.right=std::min(.975f,.5f+span/2+.028f*(seed(j+7)-.5f));
            const int pigment=edge>.83f ? 0 : edge>.62f ? 1 : edge>.38f ? 5 : 3;
            s.material=seed(j+11)<gold*.65f ? 6 : (pigment==3 && seed(j+34)<=.48f ? 4 : pigment);
            s.hz=10+4*seed(j+61);s.rate=1.9f+seed(j+9);s.rate2=1.4f+seed(j+21);
            s.offset=tau*seed(j+4);s.offset2=tau*seed(j+6);
            for(int i=0;i<=steps;++i)
            {
                const float u=(float)i/steps;
                s.curl[(size_t)i]=.005f*std::sin(18*u+s.v*4.5f+tau*seed(j+5));
                const float wave=std::sin(17*u+tau*seed(j+2));
                s.width[(size_t)i]=(.012f+.047f*thickness)*(1.12f-.24f*edge)*(.82f+.24f*wave*wave);
            }
        }
    }

    static Pixel tint(Pixel p,float strength)
    {
        // Decode JUCE premultiplied pixels to straight colour for the Lab
        // contrast/relief and Gradient lift, then premultiply exactly once.
        const float a=(float)(p>>24);
        if(a==0)return 0;
        auto channel=[&](int bit){return (((p>>bit)&255)*255.f/a-127.5f)*(.8f+contrast*.4f)+127.5f;};
        float r=channel(16),g=channel(8),b=channel(0);
        const float gray=.213f*r+.715f*g+.072f*b;
        auto light=[=](float c){return gray+(c-gray)*(.85f+relief*.30f);};
        r=light(r);g=light(g);b=light(b);
        const float purple=sat((b-g+4)/55);
        const float lift=.08f+strength*purple;
        auto mix=[=](float c,float rim){return (Pixel)(sat((c+(rim-c)*lift)/255)*a+.5f);};
        return (p&0xff000000u)|(mix(r,245)<<16)|(mix(g,218)<<8)|mix(b,255);
    }

    void load(int id,const Surface& source)
    {
        // Filter the transparent paint along its short axis before warping.
        // Each mip level holds pigment only, no wave coordinates or UI.
        for(auto& s:strokes)
        {
            if(s.material!=id)continue;
            const float lift=.10f+.46f*std::pow(std::abs(s.v),.66f);
            s.high.resize(1024*32);s.low.resize(512*16);
            for(int x=0;x<1024;++x)
            {
                auto u=Surface::split((x+.5f)*source.width/1024,source.width);
                auto sample=[&](float y){
                    auto v=Surface::split(y*source.height/32,source.height);
                    auto* row=source.data+v.index*source.stride;
                    return Surface::mix(Surface::interpolate(row,u),Surface::interpolate(row+source.stride,u),v.fraction);
                };
                for(int y=0;y<32;++y)
                {
                    const auto outer=Surface::mix(sample(y+.14f),sample(y+.86f),128);
                    s.high[(size_t)(x*32+y)]=tint(Surface::mix(sample(y+.5f),outer,155),lift);
                }
            }
            for(int x=0;x<512;++x)
                for(int y=0;y<16;++y)
                {
                    const auto* p=s.high.data()+64*x+2*y;
                    s.low[(size_t)(16*x+y)]=Surface::mix(Surface::mix(p[0],p[1],128),Surface::mix(p[32],p[33],128),128);
                }
        }
    }

    static Pixel over(Pixel src,Pixel dst)
    {
        constexpr Pixel mask=0x00ff00ffu;
        const Pixel a=src>>24, k=256-a-(a>>7);
        auto scale=[=](Pixel v){return ((((v&mask)*k)+0x00800080u)>>8)&mask;};
        return src+scale(dst)+(scale(dst>>8)<<8);
    }

    // Render only the visible rows of the Timbre panel, with the original
    // normalised panel coordinates. No allocations or texture decoding here.
    void draw(std::uint8_t* pixels,int stride,int w,int h,float panelHeight,float top,
              float seconds,float energy) const
    {
        const float t=seconds*speed/45.f;
        const float motion=(idle+(1-idle)*energy)*chaos;
        const float phaseOffset=.035f*std::sin(t*.8f);
        std::array<Point,steps+1> curve;
        for(int i=0;i<=steps;++i)
        {
            const float u=(float)i/steps;
            const float phase=tau*2.50f*u-.35f+.17f*std::sin(u*7)+phaseOffset;
            const float edge=std::sin(phase+.58f);
            curve[(size_t)i]={.505f-(.055f+.101f*amplitude)*(1+.12f*std::sin(u*5+.50f))*std::sin(phase)
                                -.009f*std::sin(phase*2+.45f),
                              (.059f+.023f*edge*edge)*(.89f+.11f*std::pow(std::max(0.f,std::sin(.5f*tau*u)),.4f))};
        }
        const int depth=w>790 ? 32 : 16, columns=depth*32;
        for(const auto& s:strokes)
        {
            const auto& paint=depth==32?s.high:s.low;
            if(paint.empty())continue;
            std::array<float,steps+1> path;
            for(int i=0;i<=steps;++i)
            {
                const float u=(float)i/steps;
                const float drift=motion*((.015f+.05f*std::abs(s.v))*std::sin(u*s.hz+t*s.rate+s.offset)
                                           +.015f*std::sin(u*29-t*s.rate2+s.offset2));
                const auto p=curve[(size_t)i];
                path[(size_t)i]=(p.centre+p.band*s.v*(1+1.15f*spread*energy)+drift+s.curl[(size_t)i])*panelHeight-top;
            }
            const int start=(int)(s.left*w),end=(int)(s.right*w);
            const float scale=panelHeight*(1-.39f*spread*energy);
            for(int x=start;x<end;++x)
            {
                const float u=(x+.5f)*steps/w;
                const int i=(int)u;
                auto interp=[&](const auto& a){return a[(size_t)i]+(u-i)*(a[(size_t)i+1]-a[(size_t)i]);};
                const float width=interp(s.width)*scale, y0=interp(path)-.5f*width;
                const int first=std::max(0,(int)std::ceil(y0-.5f));
                const int last=std::min(h,(int)std::ceil(y0+width-.5f));
                const auto* col=paint.data()+(int)((x-start+.5f)*columns/(end-start))*depth;
                const float step=(depth-1)/width;
                float q=(first+.5f-y0)*step;
                for(int y=first;y<last;++y,q+=step)
                {
                    const unsigned pos=(unsigned)std::clamp(q*256,0.f,(depth-1)*256.f-1);
                    const auto k=pos>>8;
                    const auto src=Surface::mix(col[k],col[k+1],pos&255);
                    if(src==0)continue;
                    auto* pixel=pixels+y*stride+x*4;
                    const auto value=over(src,Surface::read(pixel));
                    std::memcpy(pixel,&value,4);
                }
            }
        }
    }
};
}
