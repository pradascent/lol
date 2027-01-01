#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// Small procedural material swatches only. All controls, lettering and paths
// are painted independently in logical coordinates by the JUCE editor.
namespace canvasPaint
{
struct Noise
{
    std::uint32_t state;
    float next() noexcept
    {
        state = state * 1664525u + 1013904223u;
        return static_cast<float>(state >> 8) * (1.f / 16777216.f);
    }
};
inline float sat(float x) { return std::clamp(x,0.f,1.f); }
struct Colour { int r,g,b; };
struct Pixel { int r,g,b,a; };

constexpr int tile = 576;
template <class Write>
void linen(Write write)
{
    // Alternating over/under warp and weft. Integral repeats at the tile edges.
    Noise noise { 23527 };
    float yarn[2][tile];
    for (auto& axis : yarn)
        for (auto& v : axis) v = noise.next() - .5f;

    for (int y=0;y<tile;++y)
        for (int x=0;x<tile;++x)
        {
            float u = (x + .42f*std::sin(y*.09817477f)+.28f*yarn[0][y]) / 8;
            float v = (y + .48f*std::sin(x*.06544985f)+.38f*yarn[1][x]) / 9;
            float a = std::sin(u*6.283185f), b = std::sin(v*6.283185f);
            float cross = std::cos(u*3.141593f)*std::cos(v*3.141593f);
            float thread = .62f*(a+b)+.58f*cross*(a-b)+.48f*cross
                           +.46f*(yarn[0][x]+yarn[1][y])+1.15f*(noise.next()-.5f);
            auto ink = thread<0 ? Pixel{107,73,99,0} : Pixel{255,255,255,0};
            ink.a = (int)std::min(145.f,std::abs(thread)*(thread<0 ? 14.f : 90.f));
            write(x,y,ink);
        }
}

constexpr int sw = 768, sh = 288;
enum Pigment { lilac, honey, cream, iris };
template <class Write>
void impasto(Pigment pigment,Write write)
{
    // A pressure envelope deposits short overlapping impasto strokes. The
    // height differences across the bristles give each ridge a light and shadow.
    constexpr Colour pigments[]={{180,143,244},{255,210,145},{255,238,216},{113,11,205}};
    auto dye=pigments[pigment];
    Noise noise { 424875u + (unsigned) pigment * 6451u };
    struct Cell { float h=0, value=0, opacity=0; };
    std::vector<Cell> field(sw*sh);
    for(int stroke=0;stroke<48;++stroke)
    {
        const float cx=.10f+.8f*noise.next(), t=noise.next()-.5f;
        const float bend=(noise.next()-.5f)*.18f;
        const float len=.06f+.19f*noise.next(), radius=.040f+.127f*noise.next();
        const float pressure=.48f+.51f*noise.next(), tint=noise.next();
        const float phase=noise.next()*6.28f, slope=noise.next()*.23f-.115f;
        for(int x=std::max(1,(int)((cx-len)*sw));x<std::min(sw-1,(int)((cx+len)*sw));++x)
        {
            const float u=x/(float)sw, f=(u-cx)/len;
            const float arc=std::sin(3.141593f*u);
            const float mid=.5f+.09f*std::sin(u*6.28f)+t*.65f*arc+bend*(1-f*f)
                            +slope*f+.011f*std::sin(f*13+phase)+.004f*std::sin(f*29);
            const float width=radius*(.21f+.79f*arc)*std::sqrt(sat(1.f-f*f))*(1-.18f*f);
            if(width<.001f)continue;
            const float fade=sat(arc*4)*sat((1-std::abs(f))*5);
            for (int y=std::max(1,(int)((mid-width)*sh));y<std::min(sh-1,(int)((mid+width)*sh));++y)
            {
                const float v=y/(float)sh;
                const float d=(v-mid)/width;
                const float edge=sat((1-std::abs(d))*10);
                const float mask=fade*edge*sat((.49f-std::abs(v-.5f))*10);
                if (mask<=0) continue;
                float ridge=.11f*std::sin(14*d+phase+f)+.042f*std::sin(35*d-f*2)
                              +.028f*std::sin(61*d+phase)+.028f*noise.next();
                float amount=pressure*mask*(.72f-.19f*d*d+ridge+.27f*sat(1-std::abs(d+.66f)*4.3f));
                auto& cell=field[(size_t)(y*sw+x)];
                cell.h=cell.h*(1-.58f*mask)+amount;
                cell.value+=mask*(tint-cell.value);
                cell.opacity=std::max(cell.opacity,mask*(.64f+.36f*pressure));
            }
        }
    }
    // Sample both coarse ridges and individual bristles. Light enters from
    // above left, with short occlusion shadows on the canvas behind a ridge.
    auto z=[&](int x,int y) {
        return field[(size_t)(std::clamp(y,0,sh-1)*sw+std::clamp(x,0,sw-1))].h;
    };
    for(int y=1;y<sh-1;++y)
        for(int x=1;x<sw-1;++x)
        {
            const auto& p=field[(size_t)(y*sw+x)];
            const float behind=z(x-4,y-8), lip=z(x-2,y-3);
            const float shadow=sat(std::max(.68f*behind,lip)-p.h);
            const float occlusion=shadow*sat(std::min(y,sh-y)*.12f);
            if(p.opacity==0 && occlusion<.01f) continue;
            const float alpha=sat(.83f*p.opacity+.39f*p.h);
            const float total=alpha+(1-alpha)*.42f*occlusion;
            if(total<.001f)continue;
            const float dy=z(x,y+3)-z(x,y-3);
            const float dx=z(x+4,y)-z(x-4,y);
            const float slope=dy+.42f*dx;
            const float fine=z(x,y+1)-z(x,y-1);
            const float broad=z(x+3,y+10)-behind;
            const float shine=sat(1.68f*slope+.35f*fine);
            const float light=std::clamp(72*slope+37*fine+35*broad-32*occlusion,-84.f,72.f);
            const float tint=sat(.07f+.57f*p.value+.15f*p.h);
            const float white=shine*shine*81;
            auto channel=[&](int c,float specular,float substrate){
                const float painted=std::clamp(c+(255-c)*tint+light+white*specular,0.f,255.f);
                return std::clamp((int)(substrate+(painted-substrate)*(alpha/total)),0,255);
            };
            write(x,y,Pixel{channel(dye.r,1.f,112),channel(dye.g,.94f,63),channel(dye.b,.73f,111),(int)(255*total)});
        }
}
}
