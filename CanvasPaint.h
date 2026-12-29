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
    for(int stroke=0;stroke<74;++stroke)
    {
        const float cx=.10f+.8f*noise.next(), t=noise.next()-.5f;
        const float bend=(noise.next()-.5f)*.18f;
        const float len=.06f+.19f*noise.next(), radius=.023f+.097f*noise.next();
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
                float amount=pressure*mask*(.81f-.25f*d*d+ridge);
                auto& cell=field[(size_t)(y*sw+x)];
                cell.h=cell.h*(1-.58f*mask)+amount;
                cell.value+=mask*(tint-cell.value);
                cell.opacity=std::max(cell.opacity,mask*(.64f+.36f*pressure));
            }
        }
    }
    for(int y=1;y<sh-1;++y)
        for(int x=1;x<sw-1;++x)
        {
            auto* p=&field[(size_t)(y*sw+x)];
            float light=std::clamp(115.f*(p[sw].h-p[-sw].h)+62.f*(p[1].h-p[-1].h),-56.f,78.f);
            const float white=sat(.06f+.59f*p->value+.12f*p->h);
            auto channel=[&](int c){return std::clamp((int)(c+(255-c)*white+light),0,255);};
            write(x,y,Pixel{channel(dye.r),channel(dye.g),channel(dye.b),(int)(255*p->opacity)});
        }
}
}
