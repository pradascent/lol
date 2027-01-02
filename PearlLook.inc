// Canvas Edition. JUCE draws all text, dials and controls in logical coordinates.
#include "Enamel.h"
#include "LOLCanvasData.h"
namespace
{
using G=juce::Graphics;
using R=juce::Rectangle<float>;
using C=juce::Colour;
using P=juce::Point<float>;
using J=juce::Justification;
using namespace canvasPaint;
const C ink(0xff170c3d), violet(0xff8406d6), plum(0xff492260), white(0xffffffff), pale(0xfffbf3ef);
juce::Font font(float size,bool bold=true)
{
    auto face=juce::Font(juce::FontOptions("Segoe UI",size*1.16f,bold ? juce::Font::bold : juce::Font::plain));
    face.setHorizontalScale(.91f);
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

// The blank materials are part of the plug-in, independent of the host's
// working directory. Decode once, in software so source pixels stay CPU-local.
using Image=juce::Image;
Image readMaterial(const char* filename)
{
    for(int i=0;i<CanvasData::namedResourceListSize;++i)
    {
        if(std::strcmp(CanvasData::originalFilenames[i],filename)!=0)continue;
        int bytes=0;
        const auto* data=CanvasData::getNamedResource(CanvasData::namedResourceList[i],bytes);
        const auto image=juce::ImageFileFormat::loadFrom(data,(size_t)bytes);
        jassert(image.isValid());
        return juce::SoftwareImageType{}.convert(image).convertedToFormat(Image::ARGB);
    }
    jassertfalse;
    return {};
}
Image crop(const Image& image,Crop c)
{
    return image.getClippedImage({c.x,c.y,c.w,c.h});
}
Image mirroredLinen()
{
    const auto linen=readMaterial("linen.png");
    const int w=linen.getWidth(),h=linen.getHeight();
    if(w==0 || h==0)return {};
    Image result(Image::RGB,w*2,h*2,true,juce::SoftwareImageType{});
    G g(result);
    for(int y=0;y<2;++y)
        for(int x=0;x<2;++x)
            g.drawImageTransformed(linen,juce::AffineTransform::scale(x?-1.f:1.f,y?-1.f:1.f)
                  .translated((float)(2*x*w),(float)(2*y*h)));
    return result;
}
struct Materials
{
    const Image weave=mirroredLinen(), relief=readMaterial("panel.png");
    const Image cap=crop(readMaterial("pearl-knob.png"),nacre);
    const Image jewel=crop(readMaterial("amethyst-button.png"),crystal);
    const Image porcelain=crop(readMaterial("ivory-button.png"),ivory);
    Gradient ribbon;
    Materials()
    {
        for(int i=0;i<8;++i)
        {
            const auto name=juce::String("paint-stroke-0")+juce::String(i)+".png";
            const auto paint=readMaterial(name.toRawUTF8());
            if(!paint.isValid())continue;
            Image::BitmapData pixels(paint,Image::BitmapData::readOnly);
            ribbon.load(i,{pixels.data,pixels.width,pixels.height,pixels.lineStride});
        }
    }
};
const Materials& materials() { static const Materials m; return m; }

void canvasGrain(G& g,float opacity)
{
    G::ScopedSaveState state(g);
    // Keep threads at a constant logical pitch, anchored across all page strips.
    g.addTransform(juce::AffineTransform::scale(.68f));
    g.setTiledImageFill(materials().weave,0,0,opacity);
    g.fillAll();
}

Image sliced(const Image& source,SliceAxis xs,SliceAxis ys)
{
    if(source.getWidth()<2 || source.getHeight()<2)return {};
    Image image(Image::ARGB,xs.target,ys.target,false,juce::SoftwareImageType{});
    Image::BitmapData src(source,Image::BitmapData::readOnly);
    Image::BitmapData dst(image,Image::BitmapData::writeOnly);
    const Surface material{src.data,source.getWidth(),source.getHeight(),src.lineStride};
    material.render(dst.data,dst.lineStride,xs,ys);
    return image;
}

float density(G& g)
{
    return std::clamp((float)g.getInternalContext().getPhysicalPixelScaleFactor(),1.f,3.f);
}

// Only the unlabelled face is cached. Bounded by entry count and by the
// number of pixels per face, even when the editor moves between monitors.
Image buttonFace(int w,int h,bool active)
{
    struct Entry { Image image; bool on=false; };
    static std::array<Entry,48> faces;
    static size_t cursor=0;
    static juce::CriticalSection lock;
    const juce::ScopedLock guard(lock);
    for(const auto& item:faces)
        if(item.on==active && item.image.getWidth()==w && item.image.getHeight()==h)
            return item.image;
    const auto& original=active?materials().jewel:materials().porcelain;
    if(!original.isValid())return {};
    // Downsample before stretching the middle. Keep a little extra resolution
    // for the sharp diagonal strokes on the two rounded ends.
    const int dh=std::min(original.getHeight(),2*h);
    const int dw=juce::roundToInt((float)original.getWidth()*dh/original.getHeight());
    const auto source=original.rescaled(dw,dh,G::highResamplingQuality);
    const auto face=sliced(source,{dw,w,dh*.52f,h*.52f,true},{dh,h,0,0,false});
    faces[cursor]={face,active};
    cursor=(cursor+1)%faces.size();
    return face;
}

void inlay(G& g,const juce::Image& image,R face,float opacity)
{
    if(!image.isValid())return;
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
    // Soft reflected rose light in the gaps. Keep the contact shadow local
    // so adjacent panels do not build a dark outline where their tails meet.
    auto shadow=p;
    shadow.applyTransform(juce::AffineTransform::translation(.8f,3.8f));
    for(int i=9;i>=1;--i)
    {
        line(g,shadow,1.74f*i,C(0x09935268));
    }
    gradient(g,r,C(0xfffaf0ed),C(0xfffcf6f1),C(0xfff7ecec),.49f);
    g.fillPath(p);
    G::ScopedSaveState save(g);
    g.reduceClipRegion(p);
    const int variant=((int)x+(int)y+(int)w)%6;
    const auto patch=crop(materials().relief,panelCrop(variant));
    const auto scale=density(g);
    const auto width=(int)std::ceil(w*scale),height=(int)std::ceil(h*scale);
    const float corner=radius*scale;
    const auto relief=sliced(patch,{patch.getWidth(),width,139,1.43f*corner,true},
                                   {patch.getHeight(),height,113,1.16f*corner});
    // A little bleed lets the paint follow the slightly irregular outline.
    inlay(g,relief,r.expanded(ripple*.44f),.97f);
    halo(g,{x+.06f*w,y+.1f*h,.88f*w,.8f*h},C(0x56fff9f5));
    line(g,p,5.f,C(0x50ffdca2));
    line(g,p,2.f,C(0x8cfff8ec));
}

void capsule(G& g,R r,bool selected=false,bool hover=false,bool down=false,bool special=false)
{
    if (down) r=r.reduced(1.3f).translated(0,1.7f);
    const float rad=r.getHeight()*.49f;
    const bool on=selected||special;
    for(int i=8;i>=1;--i)
    {
        const float q=i*.125f;
        g.setColour((on?C(0xff500083):C(0xff804860)).withAlpha((down?.033f:.088f)*(1.12f-q*.85f)));
        g.fillRoundedRectangle(r.expanded(q*(special?7:4)).translated(0,down?1.f:2.1f+q*(special?7:4)),rad+q*4);
    }
    const auto scale=density(g);
    const auto face=buttonFace((int)std::ceil(r.getWidth()*scale),
                               (int)std::ceil(r.getHeight()*scale),on);
    if (special)
    {
        g.setColour(C(0xffedbe97));
        g.drawRoundedRectangle(r.expanded(.6f),rad+.6f,2.4f);
    }
    {
        G::ScopedSaveState clipped(g);
        juce::Path outline;
        outline.addRoundedRectangle(r,std::min(rad,r.getWidth()*.49f));
        g.reduceClipRegion(outline);
        g.setColour(on?C(0xff630595):C(0xfff7e2d2));
        g.fillRect(r);
        inlay(g,face,r,1.f);
        // Keep lettering clear over the bright centre of a short ivory pill.
        if(!on)
            halo(g,r.withSizeKeepingCentre(r.getWidth()*.94f,r.getHeight()*.85f),C(0x93fff9f3));
        else if(!special)
            halo(g,r,C(0x483e006f));
    }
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
    text(g,s,{x+18,y,380,34},31,ink,J::centredLeft);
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
    if(id=="presetTitle")
    {
        g.setColour(ink);g.setFont(font(23.f));
        g.drawFittedText(b.getButtonText(),b.getLocalBounds().reduced(22,2).translated(0,down?2:0),J::centredLeft,1);
        return;
    }
    const bool osc=id=="osc", hero=id=="hero";
    const bool on=(!osc && b.getToggleState()) || id=="generate" || hero;
    auto size=hero?49.f:osc?25.f:std::clamp(b.getHeight()*.45f,16.f,26.f);
    auto bounds=b.getLocalBounds().reduced(9,3).translated(0,down?2:0);
    if(osc) bounds.removeFromLeft(22);
    const auto label=(on?white:ink).withMultipliedAlpha(!b.isEnabled()?.54f:osc&&!b.getToggleState()?.67f:1.f);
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
        g.setColour(C(0xe231004c));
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
    const auto caption=s.getName()+(locked?" *":"");
    if (w<=144.f && h>150.f)
    {
        g.setColour(locked?plum:ink);
        g.setFont(font(23.f));
        g.drawFittedText(caption,1,0,(int)w-2,(int)top,J::centred,1);
    }
    else text(g,caption,{0,0,w,top},big?30.f:23.f,locked?plum:ink);
    for(int i=9;i>=1;--i)
    {
        g.setColour(C(0xff673659).withAlpha(.076f-.007f*i));
        g.fillEllipse(disc.expanded(i*d*.009f).translated(d*.018f,d*(.045f+i*.0016f)));
    }
    gradient(g,disc,C(0xfffffdf7),C(0xffedcfd3),C(0xffac7179));
    g.fillEllipse(disc);
    g.setColour(C(0x8affdeb7));g.drawEllipse(disc,1.6f);
    g.setColour(C(0xfffff7e2));g.drawEllipse(disc.reduced(d*.023f),d*.021f);
    // The pearl stays still. Only the recessed gold bezel and its stone
    // rotate, in the same angular range as the slider's normalised value.
    const auto face=disc.reduced(.014f*d+(down?1.f:0.f));
    {
        G::ScopedSaveState save(g);
        juce::Path circle;circle.addEllipse(face);g.reduceClipRegion(circle);
        inlay(g,materials().cap,face,1.f);
        if(hover)halo(g,{x-.39f*d,y-.46f*d,.66f*d,.38f*d},white.withAlpha(.22f));
    }
    {
        G::ScopedSaveState save(g);
        const float angle=start+pos*(end-start);
        g.addTransform(juce::AffineTransform::rotation(angle,x,y));
        const float width=std::max(4.4f,.038f*d),length=std::max(9.f,.105f*d);
        R socket(x-width*.5f,y-radius*.86f-length*.5f,width,length);
        g.setColour(C(0x75662544));g.fillRoundedRectangle(socket.expanded(.65f),width*.5f+.65f);
        gradient(g,socket,C(0xfffff8db),C(0xffcd9052),C(0xffffe8b3));
        g.fillRoundedRectangle(socket,width*.5f);
        const auto recess=socket.reduced(width*.17f,width*.21f);
        g.setColour(C(0xff3f1735));g.fillRoundedRectangle(recess,recess.getWidth()*.5f);
        const auto gem=recess.reduced(width*.074f,width*.114f);
        gradient(g,gem,C(0xff391547),C(0xff782e80),C(0xff3f164d));
        g.fillRoundedRectangle(gem,gem.getWidth()*.5f);
        g.setColour(C(0x88f8bef2));g.fillEllipse(gem.getX()+width*.09f,gem.getY()+width*.1f,width*.18f,width*.31f);
    }
    const float bw=std::min(w-7,big?146.f:111.f);
    R read(x-bw*.5f,h-bottom+2,bw,bottom-7);
    capsule(g,read,false,hover,false);
    g.setFont(font(big?27.f:21.f));
    g.setColour(hover?plum:ink);
    g.drawFittedText(s.getTextFromValue(s.getValue()),read.reduced(5,1).toNearestInt(),J::centred,1);
}
