#pragma once
#include <cstring>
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

// Two differently oriented layers of irregular crystal facets. Varying the
// normal across each cut keeps distant reflections legible at 100% DPI.
inline float facet(float u,float v)
{
    const int col=(int)std::floor(u), row=(int)std::floor(v);
    const float a=u-col,b=v-row;
    const bool rising=scatter(col+28,row)>.5f;
    const float distance=rising ? a-b : a+b-1.f;
    float plane=scatter(2*col+(distance>0),row+83);
    return (plane-.5f)*(.66f+.48f*std::abs(distance))+.13f*(a-b);
}

inline Pixel mineral(float x,float y,float light,float stain,float spec)
{
    const float dx=std::max(0.f,3.18f*std::abs(x)-2.18f);
    const float radius=std::sqrt(dx*dx+y*y);
    const float bend=1.f+.25f*radius*radius;
    const float u=3.1f*x*bend, v=y*bend;
    const float upperCut=facet(3.2f*u+1.4f*v,3.6f*v-.87f*u);
    const float lowerCut=facet(5.5f*u-1.6f*v+1.81f,6.1f*v+.82f*u+4);
    const float clarity=sat(1.7f*radius+.93f*std::abs(x)-.27f);
    const float crystal=(upperCut*92+lowerCut*48+light*.37f+(stain-.5f)*34)*(.21f+.79f*clarity);
    const float shell=bell((radius-.83f)*11.f);
    const float rim=bell((radius-.945f)*49.f);
    const float caustic=bell((radius-.69f+.02f*stain)*27.f);
    const float ceiling=bell((y+.73f+.12f*x*x)*5.5f);
    const float window=bell((y+.74f-.28f*dx*dx)*26)*bell((x+.48f)*2.8f);
    const float glint=bell((y+.81f+.074f*x)*69)*bell(4*x-1.35f)
                     +bell((y+.63f-.48f*dx*dx)*40)*bell(11*x+8.15f);
    const float blaze=bell((y-.80f+.035f*std::sin(12*x))*11)*bell(3*x);
    const float gold=bell((y-.856f+.023f*std::sin(15*x))*28)*bell(4.5f*x);
    const float ray=bell((y-.89f+.04f*x)*64)*bell(7*x+.25f);
    const float reflection=132*window+177*glint+164*rim+48*spec*clarity;
    const float base=crystal+72*shell+42*ceiling-39*bell((radius-.57f)*10)-74*bell((radius-1)*29);
    const float r=76+34*clarity+base+reflection+28*caustic+155*blaze+144*gold;
    const float g=5+.45f*base+.81f*reflection+18*ceiling+32*caustic+62*blaze+128*gold+94*ray;
    const float b=147+48*clarity+.92f*base+reflection+46*caustic-72*blaze-62*gold+145*ray;
    auto byte=[](float c){return std::clamp((int)c,0,255);};
    return {byte(r),byte(g),byte(b),255};
}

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
            if(gem)
            {
                write(i,j,mineral(x,y,light,p->stain,spec));
                continue;
            }

            // A rounded porcelain shoulder, warm reflected light underneath,
            // and translucent nacre bands following the relief of the paint.
            const float d=std::sqrt(x*x+y*y);
            const float key=-.56f*x-.83f*y;
            const float shoulder=bell((d-.84f)*8);
            const float rim=bell((d-.936f)*40);
            const float horizon=bell((d-.985f)*34);
            const float softbox=bell((x+.48f)*2.2f)*bell((y+.52f)*3.6f);
            const float pearl=std::sin(25*p->z+3*x-5*y);
            const float iris=sat(.47f*x+.72f*y+.33f*p->stain);
            const float cavity=std::max(0.f,p[-std::min(j+1,4)*(width+2)].z-p->z);
            const float glint=bell((d-.81f)*20)*sat(key*2.f);
            const float glaze=light*.80f+spec*36-25*cavity+18*softbox+31*glint;
            float value=glaze+15*key-13*d*d+shoulder*(key*28-8)+rim*47-horizon*44;
            float r=246+value-12*iris+pearl*7+18*shoulder;
            float g=228+value-7*iris+10*p->stain+rim*7;
            float b=216+value+35*iris+11*p->stain-pearl*9-19*rim;
            auto byte=[](float v){return std::clamp((int)v,0,255);};
            write(i,j,Pixel{byte(r),byte(g),byte(b),255});
        }
}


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
