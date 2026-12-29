// Vector pearl surfaces. All coordinates are in the editor's 1672 by 941 design space.
namespace
{
using G=juce::Graphics;
using R=juce::Rectangle<float>;
using C=juce::Colour;
using P=juce::Point<float>;
using J=juce::Justification;
const C ink(0xff291343), violet(0xff8500eb), plum(0xff5d2392), white(0xffffffff), pale(0xfff4eeff);
juce::Font font(float size,bool bold=true)
{
    return juce::Font(juce::FontOptions(size,bold ? juce::Font::bold : juce::Font::plain));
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
void panel(G& g,R r,float radius=56,float ripple=6)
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
    juce::DropShadow(C(0x596c1bba),19,{0,10}).drawForPath(g,p);
    line(g,p,7,C(0x45ffffff));
    gradient(g,r,C(0xfffefaff),C(0xffe6d9fc),C(0xffc7abe8));
    g.fillPath(p);
    G::ScopedSaveState save(g);
    g.reduceClipRegion(p);
    const auto face=r.reduced(8);
    gradient(g,face,C(0xffebdefc),C(0xfff6f1ff),C(0xffe5d6f7),.42f);
    g.fillRect(r);
    halo(g,{x-w*.25f,y-h*.38f,w,h*.95f},C(0xbaffffff));
    halo(g,{end-w*.62f,b-h*.53f,w*.82f,h*.75f},C(0x328c28f5));
    for (int i=32;i>=2;i-=2)
    {
        line(g,p,(float)i*1.6f,C(0x07682ba5));
        juce::Path q=p;
        q.applyTransform(juce::AffineTransform::translation(0,(float)i*.18f));
        line(g,q,(float)i,white.withAlpha(.067f));
    }
    line(g,p,5,white.withAlpha(.85f));
    for (auto corner : {P(x+radius,y+11),P(end-radius,y+9),P(x+radius,b-11),P(end-radius,b-10)})
        halo(g,{corner.x-radius*1.2f,corner.y-11,radius*2.4f,22},white.withAlpha(.97f));
    auto q=p;
    q.applyTransform(juce::AffineTransform::scale(1.f-16/w,1.f-15/h,r.getCentreX(),r.getCentreY()));
    line(g,q,1.8f,C(0x92ffffff));
}
void glass(G& g,R r,bool selected=false,bool hover=false,bool down=false,bool special=false)
{
    const float rad=r.getHeight()*.49f;
    if (down) r=r.reduced(1.7f).translated(0,2);
    for (int i=6;i>=1;--i)
    {
        g.setColour((selected||special?violet:plum).withAlpha(down?.024f:.051f));
        g.fillRoundedRectangle(r.expanded((float)i*.85f).translated(0,down?1.f:3.f),rad+i);
    }
    gradient(g,r,white,C(0xffcfb9ec),white);
    g.fillRoundedRectangle(r,rad);
    r=r.reduced(2);
    if (selected) gradient(g,r,C(0xffc366ff),C(0xff8102de),C(0xff5603af),.52f);
    else if (special) gradient(g,r,white,C(0xffdbacff),C(0xffb76df8));
    else gradient(g,r,white,C(0xfff5efff),C(0xffd7c3ef));
    g.fillRoundedRectangle(r,rad-2);
    g.setColour(white.withAlpha(selected?.42f:.83f));
    g.drawRoundedRectangle(r.reduced(1),rad-3,1.6f);
    halo(g,{r.getX()+r.getWidth()*.08f,r.getY()-1,r.getWidth()*.78f,r.getHeight()*.29f},white.withAlpha(.65f));
    halo(g,{r.getX()+r.getWidth()*.12f,r.getBottom()-r.getHeight()*.23f,r.getWidth()*.76f,r.getHeight()*.24f},
         white.withAlpha(selected?.19f:.67f));
    if (hover||down)
    {
        g.setColour(down?C(0x295600ae):C(0x36ffffff)); g.fillRoundedRectangle(r,rad);
        g.setColour(violet.withAlpha(.6f)); g.drawRoundedRectangle(r,rad,1.6f);
    }
}
juce::String bits(float v)
{
    const int value=juce::jlimit(0,255,juce::roundToInt(v*255.f));
    return juce::BigInteger(value).toString(2,8);
}
void title(G& g,const juce::String& s,float x,float y)
{
    halo(g,{x-13,y-8,34,50},violet.withAlpha(.28f));
    g.setColour(violet);g.fillRoundedRectangle(x,y+4,7,26,3.5f);
    text(g,s,{x+18,y,380,34},27,ink,J::centredLeft);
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
    bool on=b.getToggleState() || b.getComponentID()=="generate";
    if (b.getComponentID()=="switch")
    {
        glass(g,r,on,over,down);
        float d=r.getHeight()-10;
        g.setColour(white);g.fillEllipse(on?r.getRight()-5-d:r.getX()+5,r.getY()+5,d,d);
        return;
    }
    glass(g,r,on,over||b.hasKeyboardFocus(false),down,b.getComponentID()=="hero");
}
void PearlLook::drawButtonText(G& g,juce::TextButton& b,bool,bool down)
{
    if (b.getComponentID()=="switch") return;
    bool on=b.getToggleState() || b.getComponentID()=="generate";
    auto size=b.getComponentID()=="hero"?35.f:std::clamp(b.getHeight()*.4f,14.f,23.f);
    g.setFont(font(size));g.setColour((on?white:ink).withMultipliedAlpha(b.isEnabled()?1.f:.46f));
    g.drawFittedText(b.getButtonText(),b.getLocalBounds().reduced(10,4).translated(0,down?2:0),J::centred,1);
}
juce::Font PearlLook::getComboBoxFont(juce::ComboBox& b) {return font(std::min(21.f,b.getHeight()*.41f));}
void PearlLook::positionComboBoxText(juce::ComboBox& b,juce::Label& l)
{
    int left=b.getComponentID()=="wave"?58:18;
    l.setBounds(left,0,b.getWidth()-left-35,b.getHeight()); l.setFont(getComboBoxFont(b));
}
void PearlLook::drawComboBox(G& g,int w,int h,bool down,int,int,int,int,juce::ComboBox& b)
{
    glass(g,b.getLocalBounds().toFloat().reduced(5),false,b.isMouseOver(true),down);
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
    const float top=big?38.f:28.f, bottom=big?46.f:35.f;
    float d=std::min(w-13,h-top-bottom-6), radius=d*.5f, y=top+(h-top-bottom)*.5f;
    R disc(x-radius,y-radius,d,d);
    const bool hover=s.isMouseOverOrDragging(), down=s.isMouseButtonDown();
    const bool locked=(bool)s.getProperties()["locked"];
    text(g,s.getName()+(locked?" *":""),{0,0,w,top},big?27.f:20.f,locked?plum:ink);
    halo(g,disc.expanded(d*.17f).translated(0,d*.11f),C(0x886538a1));
    gradient(g,disc,C(0xffccb3ed),white,C(0xffb898df));
    g.fillEllipse(disc);
    g.setColour(white);g.drawEllipse(disc.reduced(1),1.6f);
    const float a=start+pos*(end-start);
    auto arc=[&](float angle,float thickness,C colour){
        juce::Path p;
        p.addCentredArc(x,y,radius*.91f,radius*.91f,0,start,angle,true);
        line(g,p,thickness,colour);
    };
    float stroke=big?8.f:4.f;
    arc(end,stroke+2,white);
    arc(end,stroke,C(0xffcdbbe3));
    if (pos>.001f)
    {
        for(int i=4;i>0;--i)arc(a,stroke+i*3.f,violet.withAlpha(hover?.12f:.067f));
        arc(a,stroke,violet); arc(a,stroke*.42f,C(0xffcf67ff));
    }
    auto face=disc.reduced(.102f*d+(down?1.5f:0.f));
    gradient(g,face,white,C(0xffe9dcf9),C(0xffc5a6e3),.64f);g.fillEllipse(face);
    auto inner=face.reduced(.043f*d);
    gradient(g,inner,C(0xffe0c8fc),C(0xfff2eaff),C(0xffe9d8fc),.32f);g.fillEllipse(inner);
    g.setColour(white.withAlpha(.8f));g.drawEllipse(face.reduced(1),big?3.f:1.6f);
    halo(g,{x-.32f*d,y-.36f*d,.51f*d,.30f*d},white);
    halo(g,{x-.26f*d,y+.21f*d,.58f*d,.17f*d},white.withAlpha(.97f));
    juce::Path pointer;
    pointer.startNewSubPath(x+std::sin(a)*radius*.32f,y-std::cos(a)*radius*.32f);
    pointer.lineTo(x+std::sin(a)*radius*.69f,y-std::cos(a)*radius*.69f);
    line(g,pointer,big?5.f:2.7f,violet);
    const float bw=std::min(w-8,big?154.f:103.f);
    R read(x-bw*.5f,h-bottom+2,bw,bottom-7);
    glass(g,read,false,hover,false);
    g.setFont(hover?font(big?22.f:16.f):juce::Font(juce::FontOptions("Consolas",big?23.f:17.f,juce::Font::bold)));
    g.setColour(hover?plum:ink);
    g.drawText(hover?s.getTextFromValue(s.getValue()):bits(pos),read,J::centred);
}
