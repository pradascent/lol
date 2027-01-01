// Canvas Edition. JUCE draws all text, dials and controls in logical coordinates.
#include "Enamel.h"
namespace
{
using G=juce::Graphics;
using R=juce::Rectangle<float>;
using C=juce::Colour;
using P=juce::Point<float>;
using J=juce::Justification;
using namespace canvasPaint;
const C ink(0xff21154a), violet(0xff8406d6), plum(0xff583270), white(0xffffffff), pale(0xfffbf3ef);
juce::Font font(float size,bool bold=true)
{
    auto face=juce::Font(juce::FontOptions("Segoe UI",size*1.12f,bold ? juce::Font::bold : juce::Font::plain));
    face.setHorizontalScale(.87f);
    return face;
}
void text(G& g,const juce::String& s,R r,float h,C colour=ink,int align=J::centred)
{
    g.setColour(colour); g.setFont(font(h)); g.drawText(s,r,align);
}
void gradient(G& g,R r,C a,C b,C c,float mid=.53f)
{
    juce::ColourGradient f(a,0,r.getY(),c,0,r.getBottom(),false);
    f.addColour(mid,b); g.setGradientFill(f);
}
void halo(G& g,R r,C c)
{
    G::ScopedSaveState save(g);
    g.addTransform(juce::AffineTransform::scale(r.getWidth(),r.getHeight()).translated(r.getX(),r.getY()));
    g.setGradientFill(juce::ColourGradient(c,.5f,.5f,c.withAlpha(0.f),.5f,0,true));
    g.fillEllipse(0,0,1,1);
}
void line(G& g,const juce::Path& p,float w,C c)
{
    g.setColour(c);
    g.strokePath(p,juce::PathStrokeType(w,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
}

// Pigment swatches, relief materials and a seamless weave shared between
// instances. No rasterised lettering, control faces or whole-screen images.
struct Materials
{
    juce::Image weave,cap,jewel;
    std::array<juce::Image,4> paint;
    Materials()
    {
        auto make=[](int w,int h,auto generate)
        {
            juce::Image result(juce::Image::ARGB,w,h,true,juce::SoftwareImageType{});
            juce::Image::BitmapData pixels(result,juce::Image::BitmapData::writeOnly);
            generate([&](int x,int y,canvasPaint::Pixel p){
                pixels.setPixelColour(x,y,C::fromRGBA((juce::uint8)p.r,(juce::uint8)p.g,(juce::uint8)p.b,(juce::uint8)p.a));
            });
            return result;
        };
        cap=make(600,600,[](auto write){enamel(false,600,600,write);});
        jewel=make(1080,360,[](auto write){enamel(true,1080,360,write);});
        weave=make(tile,tile,[](auto write){linen(write);});
        for(int i=0;i<4;++i)
            paint[(size_t)i]=make(sw,sh,[i](auto write){impasto((Pigment)i,write);});
    }
};
const Materials& materials() { static const Materials m; return m; }
void canvasGrain(G& g,float opacity)
{
    G::ScopedSaveState state(g);
    g.addTransform(juce::AffineTransform::scale(1.f/3));
    g.setTiledImageFill(materials().weave,0,0,opacity);
    g.fillAll();
}
void dab(G& g,Pigment id,float cx,float cy,float width,float height,float angle,float opacity)
{
    G::ScopedSaveState save(g);
    g.setOpacity(opacity);
    g.setImageResamplingQuality(G::highResamplingQuality);
    g.drawImageTransformed(materials().paint[(size_t)id],
        juce::AffineTransform::translation(-sw*.5f,-sh*.5f).scaled(width/sw,height/sh).rotated(angle).translated(cx,cy));
}
void inlay(G& g,const juce::Image& image,R face,float opacity)
{
    G::ScopedSaveState save(g);
    g.setImageResamplingQuality(G::highResamplingQuality);
    g.setOpacity(opacity);
    g.drawImageTransformed(image,juce::AffineTransform::scale(face.getWidth()/image.getWidth(),
                          face.getHeight()/image.getHeight()).translated(face.getX(),face.getY()));
}
void panel(G& g,R r,float radius=49,float ripple=4)
{
    const float x=r.getX(), y=r.getY(), w=r.getWidth(), h=r.getHeight(), b=y+h, end=x+w;
    juce::Path p;
    p.startNewSubPath(x+radius,y);
    p.cubicTo(x+w*.38f,y-ripple*1.8f,x+w*.55f,y+ripple*2,end-radius,y);
    p.quadraticTo(end,y,end,y+radius);
    p.cubicTo(end+ripple,y+h*.34f,end-ripple,y+h*.66f,end,b-radius);
    p.quadraticTo(end,b,end-radius,b);
    p.cubicTo(x+w*.6f,b-ripple*2,x+w*.32f,b+ripple*2,x+radius,b);
    p.quadraticTo(x,b,x,b-radius);
    p.cubicTo(x+ripple,y+h*.6f,x-ripple,y+h*.38f,x,y+radius);
    p.quadraticTo(x,y,x+radius,y);
    p.closeSubPath();
    for(int i=14;i>=1;--i)
    {
        auto shadow=p;
        shadow.applyTransform(juce::AffineTransform::translation(1.f,4.6f));
        line(g,shadow,1.8f*i,C(0x0c5d3c65));
    }
    gradient(g,r,C(0xfff8eeeb),C(0xfffbf4ef),C(0xfff6ebee),.49f);
    g.fillPath(p);
    G::ScopedSaveState save(g);
    g.reduceClipRegion(p);
    halo(g,{x-w*.1f,y-h*.28f,w*.7f,h*.8f},C(0x49dac6f5));
    halo(g,{end-w*.83f,b-h*.53f,w,h*.75f},C(0x4efff6da));
    const bool header=h<100, big=h>430;
    if(header)
    {
        dab(g,lilac,x+52,y+13,164,68,-.58f,.8f);
        dab(g,honey,x+27,y+37,111,25,-.68f,.78f);
        dab(g,lilac,x+352,y+32,312,111,-.34f,.93f);
        dab(g,honey,x+466,y+26,152,34,-.53f,1);
        dab(g,lilac,end-175,b-5,370,111,.15f,.69f);
    }
    else
    {
        const float k=big?1.f:.78f;
        dab(g,lilac,x+31,y+60,157*k,74*k,-.88f,.78f);
        dab(g,honey,x+66,y+12,110,24,-.26f,.69f);
        dab(g,lilac,end-72,y+14,179,56,.21f,.82f);
        dab(g,honey,end-30,y+39,125,32,.68f,.88f);
        dab(g,lilac,x+62,b-32,172*k,80*k,.53f,.94f);
        dab(g,honey,x+36,b-52,109,24,.82f,.86f);
        dab(g,lilac,end-54,b-28,163*k,58*k,-.56f,.92f);
        dab(g,cream,end-110,b-13,151,35,-.3f,.85f);
        dab(g,honey,end-25,b-67,104,26,-.96f,.9f);
        if(w>665)
        {
            dab(g,lilac,x+236,y+20,212,59,-.34f,.85f);
            dab(g,honey,x+w*.6f,y+14,122,23,-.33f,.92f);
            dab(g,lilac,end-178,b-19,203,53,-.42f,.83f);
            dab(g,honey,end-246,b-21,143,23,-.41f,.84f);
        }
        if(w>1000)
        {
            dab(g,lilac,x+w*.59f,y+16,195,70,-.47f,.83f);
            dab(g,lilac,x+w*.28f,b-22,176,77,-.51f,.82f);
            dab(g,honey,x+w*.22f,b-26,137,29,-.51f,.82f);
            dab(g,lilac,x+w*.75f,b-16,172,46,-.34f,.73f);
        }
        if(big && w>665)
        {
            dab(g,lilac,x+54,b-92,92,28,-.48f,.65f);
            dab(g,lilac,x+164,y+46,180,79,-.67f,.90f);
            dab(g,honey,end-47,b-123,115,23,-.39f,.84f);
            dab(g,lilac,end-94,b-56,186,67,-.51f,.97f);
        }
    }
    // Short, broken strokes wrap the raised edges and collect in the corners.
    for(float a=0;a<w-80;a+=196.f)
    {
        float phase=std::sin(a*.051f+x);
        float px=x+61+a,wide=158+35*phase;
        dab(g,cream,px,y+13,wide,42+phase*12,.08f*phase,.89f);
        dab(g,phase>0?lilac:honey,px+30,b-13,wide*.91f,31+phase*8,-.13f,.61f);
        dab(g,cream,px+46,b-16,wide,38+.4f*phase,-.15f,.76f);
    }
    for(float a=0;a<h-72;a+=130.f)
    {
        dab(g,cream,x+15,y+a+70,170,48,-1.23f,.86f);
        dab(g,lilac,end-9,b-a-81,135,40,-1.32f,.54f);
        dab(g,cream,end-18,b-a-60,148,42,-1.24f,.72f);
    }
    if(!header)
    {
        dab(g,lilac,x+52,y+40,186,67,-.63f,.71f);
        dab(g,honey,x+39,y+63,134,28,-.85f,.80f);
        dab(g,lilac,end-40,b-64,139,92,-.98f,.77f);
        dab(g,honey,end-30,b-29,112,26,-.81f,.86f);
        dab(g,cream,x+101,b-17,199,66,.21f,.54f);
        if(w>1000)
        {
            for(float pos:{.23f,.46f,.70f,.94f})
            {
                float px=x+pos*w;
                dab(g,lilac,px,y+32,135,45,-.58f,.78f);
                dab(g,honey,px+41,y+43,114,27,-.67f,.82f);
                dab(g,cream,px+24,y+80,110,67,-.95f,.89f);
                dab(g,lilac,px+13,b-36,141,50,-.94f,.74f);
            }
        }
    }
    line(g,p,28,C(0x10573f73)); line(g,p,16,C(0x29534475));
    line(g,p,11,C(0xffe4c4bf)); line(g,p,7,C(0xfffff8dd));
    line(g,p,4,C(0xffbfa7d2));
    juce::Path q=p;
    q.applyTransform(juce::AffineTransform::translation(0,4.f));
    line(g,q,3,white.withAlpha(.86f));
    q=p;
    q.applyTransform(juce::AffineTransform::scale(1.f-20/w,1.f-20/h,r.getCentreX(),r.getCentreY()));
    line(g,q,1.9f,C(0xc9fffef7));
    q.applyTransform(juce::AffineTransform::translation(0,2.f));
    line(g,q,1.4f,C(0x5099749d));
}

void capsule(G& g,R r,bool selected=false,bool hover=false,bool down=false,bool special=false)
{
    if (down) r=r.reduced(1.3f).translated(0,1.7f);
    const float rad=r.getHeight()*.49f;
    const bool on=selected||special;
    for(int i=8;i>=1;--i)
    {
        const float q=i*.125f;
        g.setColour((on?C(0xff500083):ink).withAlpha((down?.034f:.101f)*(1.12f-q*.85f)));
        g.fillRoundedRectangle(r.expanded(q*(special?7:4)).translated(0,down?1.f:2.1f+q*(special?7:4)),rad+q*4);
    }
    gradient(g,r,C(0xfffff5e1),C(0xffdabae0),C(0xff926575));
    g.fillRoundedRectangle(r,rad);
    r=r.reduced(special?4.f:2.f);
    if(on) gradient(g,r,C(0xffcd6aff),C(0xff470081),C(0xff9f0cf0));
    else gradient(g,r,C(0xfffffdf7),C(0xfffbefe9),C(0xffd5adb6));
    g.fillRoundedRectangle(r,r.getHeight()*.49f);
    const float cx=r.getCentreX(),cy=r.getCentreY(),w=r.getWidth(),h=r.getHeight();
    {
        G::ScopedSaveState save(g);
        juce::Path face; face.addRoundedRectangle(r,h*.49f); g.reduceClipRegion(face);
        if(on)
        {
            inlay(g,materials().jewel,r,special?1.f:.74f);
            halo(g,{cx-w*.48f,cy-h*.44f,w*.40f,h*.24f},C(0xcaffddfb));
            halo(g,{cx+w*.16f,cy-h*.42f,w*.27f,h*.15f},C(0xddffedfe));
            if(special)
            {
                dab(g,lilac,cx-w*.35f,cy-h*.27f,w*.28f,h*.29f,-.57f,.62f);
                dab(g,iris,cx+w*.31f,cy+h*.21f,w*.49f,h*.41f,-.32f,.42f);
                halo(g,{cx-w*.23f,cy+h*.33f,w*.46f,h*.20f},C(0xfff9c399));
                halo(g,{cx-w*.09f,cy+h*.40f,w*.18f,h*.05f},white);
            }
        }
        else if(h>26)
        {
            dab(g,lilac,cx-w*.19f,cy,w*.67f,h*1.16f,-.49f,.31f);
            dab(g,honey,cx+w*.27f,cy-h*.19f,w*.59f,h*.71f,-.57f,.32f);
            dab(g,cream,cx,cy,w*.99f,h*1.35f,-.28f,.61f);
            canvasGrain(g,.33f);
        }
    }
    g.setColour((on?C(0xffffc7fc):C(0xffffe7bc)).withAlpha(.91f));
    g.drawRoundedRectangle(r.reduced(1),h*.49f-1,1.9f);
    g.setColour((on?C(0xff450067):C(0xff8b658a)).withAlpha(.36f));
    g.drawRoundedRectangle(r.reduced(3.2f),h*.49f-3,2.2f);
    g.setColour(white.withAlpha(on?.31f:.82f));
    g.drawRoundedRectangle(r.reduced(5),h*.49f-5,1.4f);
    halo(g,{cx-w*.45f,r.getY()+1,w*.86f,h*.23f},white.withAlpha(on?.36f:.83f));
    halo(g,{cx-w*.30f,r.getBottom()-h*.19f,w*.63f,h*.21f},
         white.withAlpha(on?.16f:.83f));
    if (hover||down)
    {
        g.setColour(down?C(0x245600ae):C(0x2dffffff)); g.fillRoundedRectangle(r,rad);
        g.setColour(violet.withAlpha(.6f)); g.drawRoundedRectangle(r,rad,1.6f);
    }
}
void title(G& g,const juce::String& s,float x,float y)
{
    halo(g,{x-13,y-8,34,50},violet.withAlpha(.28f));
    g.setColour(violet);g.fillRoundedRectangle(x,y+4,7,26,3.5f);
    text(g,s,{x+18,y,380,34},29,ink,J::centredLeft);
}
void logo(G& g)
{
    juce::Path logo;
    for (float x : {53.f,157.f})
    {
        logo.startNewSubPath(x,27);logo.lineTo(x,52);
        logo.quadraticTo(x,59,x+8,59);logo.lineTo(x+31,59);
    }
    logo.addRoundedRectangle(99,27,42,32,12);
    line(g,logo,14,C(0x30a337ff));
    gradient(g,{0,20,1,45},C(0xffbf4bff),violet,C(0xff6001b2));
    g.strokePath(logo,juce::PathStrokeType(10,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
}
}
PearlLook::PearlLook()
{
    setColour(juce::ComboBox::textColourId,ink);
    setColour(juce::PopupMenu::backgroundColourId,pale);
    setColour(juce::PopupMenu::textColourId,ink);
    setColour(juce::PopupMenu::highlightedBackgroundColourId,violet);
    setColour(juce::PopupMenu::highlightedTextColourId,white);
    setColour(juce::Slider::trackColourId,violet);
    setColour(juce::Slider::thumbColourId,C(0xff9f23fa));
    setColour(juce::Slider::backgroundColourId,C(0xffc8b3e8));
    setColour(juce::Label::textColourId,ink);
    setColour(juce::TextEditor::backgroundColourId,pale);
    setColour(juce::TextEditor::textColourId,ink);
    setColour(juce::TextEditor::outlineColourId,juce::Colours::transparentBlack);
    setColour(juce::TextEditor::focusedOutlineColourId,violet);
    setColour(juce::AlertWindow::backgroundColourId,pale);
    setColour(juce::AlertWindow::textColourId,ink);
    setColour(juce::ScrollBar::thumbColourId,violet.withAlpha(.46f));
}
void PearlLook::drawButtonBackground(G& g,juce::Button& b,const C&,bool over,bool down)
{
    const auto r=b.getLocalBounds().toFloat().reduced(5);
    const auto id=b.getComponentID();
    bool on=b.getToggleState() || id=="generate";
    if(id=="osc")
    {
        if(over||down||b.hasKeyboardFocus(false))
        {
            g.setColour(violet.withAlpha(down?.19f:.09f));
            g.fillRoundedRectangle(r,16);
        }
        const float y=r.getCentreY();
        if(on)halo(g,{5,y-23,38,46},C(0x88af2bff));
        gradient(g,{19,y-14,8,28},on?C(0xffc33fff):C(0xffcebbce),on?violet:C(0xffc7b6c8),on?C(0xff550496):C(0xffa093aa));
        g.fillRoundedRectangle(19,y-14,8,28,4);
        return;
    }
    if(id=="switch")
    {
        capsule(g,r,on,over,down);
        const float d=r.getHeight()-9;
        R thumb(on?r.getRight()-4.5f-d:r.getX()+4.5f,r.getY()+4.5f,d,d);
        gradient(g,thumb,white,C(0xfffff4de),C(0xffc599ce));
        g.fillEllipse(thumb);
        g.setColour(C(0x80421961));g.drawEllipse(thumb,1.3f);
        return;
    }
    capsule(g,r,on,over||b.hasKeyboardFocus(false),down,id=="hero");
}
void PearlLook::drawButtonText(G& g,juce::TextButton& b,bool,bool down)
{
    const auto id=b.getComponentID();
    if (id=="switch") return;
    const bool osc=id=="osc", hero=id=="hero";
    const bool on=(!osc && b.getToggleState()) || id=="generate" || hero;
    auto size=hero?47.f:osc?24.f:std::clamp(b.getHeight()*.45f,16.f,26.f);
    auto bounds=b.getLocalBounds().reduced(9,3).translated(0,down?2:0);
    if(osc) bounds.removeFromLeft(22);
    const auto label=(on?white:ink).withMultipliedAlpha(!b.isEnabled()?.45f:osc&&!b.getToggleState()?.58f:1.f);
    if(id=="undo" || id=="save")
    {
        float x=26,y=b.getHeight()*.5f+(down?2.f:0.f);
        juce::Path icon;
        if(id=="undo")
        {
            icon.startNewSubPath(x+2,y+8);icon.cubicTo(x+19,y+8,x+13,y-14,x-1,y-7);
            icon.lineTo(x-9,y);icon.lineTo(x-2,y);
            icon.startNewSubPath(x-9,y);icon.lineTo(x-9,y-8);
        }
        else
        {
            icon.startNewSubPath(x-9,y-10);icon.lineTo(x+5,y-10);icon.lineTo(x+10,y-5);
            icon.lineTo(x+10,y+10);icon.lineTo(x-9,y+10);icon.closeSubPath();
            icon.addRectangle(x-5,y+1,11,9);icon.addRectangle(x-4,y-10,7,6);
        }
        line(g,icon,2.1f,label);bounds.removeFromLeft(25);
    }
    g.setFont(font(size));
    if(hero)
    {
        g.setColour(C(0xbb370045));
        g.drawFittedText(b.getButtonText(),bounds.translated(0,3),J::centred,1);
    }
    g.setColour(label);
    g.drawFittedText(b.getButtonText(),bounds,J::centred,1);
}

void PearlLook::drawLinearSlider(G& g,int x,int y,int width,int height,float pos,float lo,float hi,
                                  juce::Slider::SliderStyle style,juce::Slider& s)
{
    if(s.getName()!="Chaos")
    {
        juce::LookAndFeel_V4::drawLinearSlider(g,x,y,width,height,pos,lo,hi,style,s);
        return;
    }
    const float centre=y+.5f*height;
    R bed((float)x,centre-5,(float)width,10);
    gradient(g,bed,C(0xff916b9f),C(0xffddbcde),white); g.fillRoundedRectangle(bed,5);
    gradient(g,bed,C(0xff510082),violet,C(0xffc872ff)); g.fillRoundedRectangle(bed.withWidth(std::max(0.f,pos-x)),5);
    float d=s.isMouseButtonDown()?10.f:12.f;
    R thumb(pos-d,centre-d,2*d,2*d);
    g.setColour(C(0x62562671)); g.fillEllipse(thumb.expanded(1).translated(0,2));
    gradient(g,thumb,white,C(0xffffefd8),C(0xffbd8dc9)); g.fillEllipse(thumb);
    g.setColour(s.isMouseOverOrDragging()?violet:C(0xffab7db3)); g.drawEllipse(thumb,1.6f);
}
juce::Font PearlLook::getComboBoxFont(juce::ComboBox& b) {return font(std::min(23.f,b.getHeight()*.45f));}
void PearlLook::positionComboBoxText(juce::ComboBox& b,juce::Label& l)
{
    int left=b.getComponentID()=="wave"?58:18;
    l.setBounds(left,0,b.getWidth()-left-35,b.getHeight()); l.setFont(getComboBoxFont(b));
}
void PearlLook::drawComboBox(G& g,int w,int h,bool down,int,int,int,int,juce::ComboBox& b)
{
    capsule(g,b.getLocalBounds().toFloat().reduced(5),false,b.isMouseOver(true),down);
    float y=h*.5f;
    juce::Path arrow;
    arrow.startNewSubPath(w-31.f,y-3);arrow.lineTo(w-25.f,y+3);arrow.lineTo(w-19.f,y-3);
    line(g,arrow,2.7f,ink);
    if (b.getComponentID()=="wave")
    {
        juce::Path wave;
        for(int i=0;i<32;++i)
        {
            float t=i/31.f,v=std::sin(6.283185f*t);
            switch(b.getSelectedId())
            {
                case 2:v=t*2-1;break;
                case 3:v=i<16?1.f:-1.f;break;
                case 4:v=1-std::abs(4*t-2);break;
                case 5:v=.75f*v+.25f*std::sin(12.566f*t);break;
                case 6:v*=std::cos(16*t);break;
                default:break;
            }
            if(i==0)wave.startNewSubPath(20,y-8*v);else wave.lineTo(20.f+i,y-8*v);
        }
        line(g,wave,2.3f,plum);
    }
}
void PearlLook::drawRotarySlider(G& g,int,int,int,int,float pos,float start,float end,juce::Slider& s)
{
    auto rect=s.getLocalBounds().toFloat();
    const float w=rect.getWidth(),h=rect.getHeight(),x=w*.5f;
    const bool big=h>=225;
    const float top=big?38.f:28.f, bottom=big?47.f:35.f;
    float d=std::min(w-13,h-top-bottom-6), radius=d*.5f, y=top+(h-top-bottom)*.5f;
    R disc(x-radius,y-radius,d,d);
    const bool hover=s.isMouseOverOrDragging(), down=s.isMouseButtonDown();
    const bool locked=(bool)s.getProperties()["locked"];
    text(g,s.getName()+(locked?" *":""),{0,0,w,top},big?30.f:23.f,locked?plum:ink);
    for(int i=10;i>=1;--i)
    {
        g.setColour(ink.withAlpha(.109f-.0095f*i));
        g.fillEllipse(disc.expanded(i*d*.011f).translated(d*.012f,d*(.04f+i*.0017f)));
    }
    gradient(g,disc,C(0xfffffbf4),C(0xffddbccf),C(0xff947892));
    g.fillEllipse(disc);
    g.setColour(C(0xffac8aa8));g.drawEllipse(disc,1.5f);
    g.setColour(C(0xfffff7df));g.drawEllipse(disc.reduced(d*.023f),d*.021f);
    const float a=start+pos*(end-start);
    auto arc=[&](float angle,float thickness,C colour){
        juce::Path p;
        p.addCentredArc(x,y,radius*.91f,radius*.91f,0,start,angle,true);
        line(g,p,thickness,colour);
    };
    float stroke=big?9.f:4.f;
    arc(end,stroke*1.82f,C(0x4794689f));
    arc(end,stroke+2,C(0xfffff9e3));
    arc(end,stroke,C(0xffc8acca));
    arc(end,stroke*.56f,C(0xffeaddeb));
    if(pos>.001f)
    {
        arc(a,stroke*2.6f,violet.withAlpha(hover?.22f:.11f));
        arc(a,stroke*1.35f,C(0xff58008b)); arc(a,stroke,C(0xffb000f4));
        arc(a,stroke*.39f,C(0xffffcbff));
    }
    auto face=disc.reduced(.084f*d+(down?1.5f:0.f));
    g.setColour(C(0x88623863));g.fillEllipse(face.translated(0,.036f*d));
    gradient(g,face,white,C(0xfffff3d9),C(0xffb18a99),.58f);g.fillEllipse(face);
    auto inner=face.reduced(.016f*d);
    {
        G::ScopedSaveState save(g);
        juce::Path circle;circle.addEllipse(inner);g.reduceClipRegion(circle);
        inlay(g,materials().cap,inner,1.f);
        halo(g,{x-.38f*d,y-.36f*d,.51f*d,.27f*d},white.withAlpha(.47f));
    }
    g.setColour(C(0xd0fffeef));g.drawEllipse(face.reduced(1),big?2.7f:1.55f);
    g.setColour(C(0x85a78393));g.drawEllipse(inner,1.2f);
    g.setColour(C(0x98fffce7));g.drawEllipse(inner.reduced(.033f*d),1.3f);
    juce::Path pointer;
    pointer.startNewSubPath(x+std::sin(a)*radius*.22f,y-std::cos(a)*radius*.22f);
    pointer.lineTo(x+std::sin(a)*radius*.70f,y-std::cos(a)*radius*.70f);
    auto shadow=pointer;
    shadow.applyTransform(juce::AffineTransform::translation(1,2.4f));
    line(g,shadow,big?10.f:4.7f,C(0x49500078));
    line(g,pointer,big?6.6f:3.3f,C(0xff7006c3));
    line(g,pointer,big?2.f:1.f,C(0xa6c142ff));
    const float bw=std::min(w-7,big?146.f:111.f);
    R read(x-bw*.5f,h-bottom+2,bw,bottom-7);
    capsule(g,read,false,hover,false);
    g.setFont(font(big?27.f:21.f));
    g.setColour(hover?plum:ink);
    g.drawFittedText(s.getTextFromValue(s.getValue()),read.reduced(5,1).toNearestInt(),J::centred,1);
}
