#include "PluginEditor.h"
#include "WaveEditor.h"
#include "BinaryData.h"

namespace
{
// Dark theme: "ink" is the text colour, "card" the dark surface.
const juce::Colour page_(0xff070b16), card(0xff101629), ink(0xffe8f6ff), muted(0xff8ea1c3),
                   soft(0xff10182b), track(0xff253451), blue(0xff36dcff), violet(0xff965cff),
                   pink(0xffef54d8), cyan(0xff36dcff), magenta(0xffef54d8);

enum Unit { percent, hertz, seconds, cents, rate, ratio, semitones, plain };

juce::String toText(int unit, double value)
{
    if (unit == plain) return juce::String(value, 2);
    if (unit == percent) return juce::String(juce::roundToInt(value * 100.0)) + "%";
    if (unit == ratio)   return juce::String(value, 2) + "x";
    if (unit == semitones) return juce::String(juce::roundToInt(value)) + " st";
    if (unit == cents)   return juce::String(value, 1) + " ct";
    return juce::String(value, 1) + " Hz";
}

juce::ColourGradient brand(float left, float right)
{
    return juce::ColourGradient(juce::Colour(0xffa34fff), left, 0.0f, juce::Colour(0xff31dfff), right, 0.0f, false);
}

juce::File presetFolder()
{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("LOL").getChildFile("Presets");
}

struct Category { const char* name; std::initializer_list<int> presets; };
const Category categories[] = {
        { "Digital Plucks", { 73, 74, 75, 76, 77, 78, 79, 80 } },
        { "Rage (F1lthy style)", { 65, 66, 67, 68, 69, 70, 71, 72 } },
        { "Bounce (Pierre style)", { 57, 58, 59, 60, 61, 62, 63, 64 } },
        { "New", { 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56 } },
        { "Bass", { 6, 7, 8, 10, 13, 21, 24, 25, 26, 27, 28, 29, 30 } },
        { "Lead", { 3, 5, 9, 14, 31, 32, 33, 34 } },
        { "Keys & Pluck", { 0, 1, 2, 11, 12, 15, 18, 19, 35, 36, 37, 38 } },
        { "Pad", { 4, 16, 20, 39, 40, 41 } },
        { "FX", { 17, 22, 23, 42, 43, 44 } } };
const char* const presetNames[] = {
    "Init", "Soft Pluck", "Glass Keys", "Warm Lead", "Dream Pad", "Wide Supersaw", "Clean Sub",
    "Acid Bass", "Wobble", "Synth Brass", "808", "FM Bell", "E-Piano", "FM Metal Bass",
    "Chip Lead", "Phone Keys", "Air Pad", "Laser", "Organ", "Marimba", "Strings", "Reese Bass",
    "Wind", "Alien", "Dub Wobble", "Growl", "Screech",
    "Neuro Bass", "Yoi Bass", "Donk", "House Bass", "Hyper Saw", "Retro Lead", "Scream Lead", "Whistle", "Future Pluck", "Music Box", "Kalimba", "Synthwave Keys", "Dark Pad", "Choir", "Shimmer", "Riser", "UFO", "Rain",
    "Neon Supersaw", "OTT Pluck", "Morph Pad", "Crush Lead", "Screamer", "Wide Brass", "Fat Reese", "Acid 24", "OTT Wobble", "Fold Growl", "Morph Keys", "Super Stab",
    "Bounce Lead", "Game Pluck", "Dream Bells", "Detuned Flute", "Space Pad", "Candy Keys", "Whine Lead", "Bounce 808",
    "Rage Lead", "Dark Stab", "Crushed Square", "Vamp Organ", "Siren Lead", "Ice Bells", "Hard Pad", "Blown 808",
    "Glass Drop", "Bubble Keys", "Neon Mallet", "Prism Pluck", "Soft Digital", "Arcade Drop",
    "Crystal Bells", "Candy Pluck" };
static_assert(std::size(presetNames) == 81);
}

namespace
{
// Fine grain with a faint carbon weave, tiled over panels and buttons.
juce::Image grainTile()
{
    constexpr juce::int64 key = 0x10116ea1;
    auto tile = juce::ImageCache::getFromHashCode(key);
    if (tile.isValid()) return tile;
    tile = juce::Image(juce::Image::ARGB, 120, 120, true);
    juce::Random random(7);
    for (int y = 0; y < 120; ++y)
        for (int x = 0; x < 120; ++x)
        {
            float n = random.nextFloat() - 0.5f;
            if ((x + y) % 6 == 0) n += 0.22f;
            if ((x - y + 120) % 6 == 0) n -= 0.22f;
            tile.setPixelAt(x, y, n > 0.0f ? juce::Colours::white.withAlpha(n * 0.13f)
                                           : juce::Colours::black.withAlpha(-n * 0.3f));
        }
    juce::ImageCache::addImageToCache(tile, key);
    return tile;
}

// A raised surface: soft shadow, top-lit gradient and a hairline highlight.
void premiumPanel(juce::Graphics& g, juce::Rectangle<float> r, float corner)
{
    juce::Path shape;
    shape.addRoundedRectangle(r, corner);
    juce::DropShadow(juce::Colours::black.withAlpha(0.6f), 16, { 0, 7 }).drawForPath(g, shape);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff1d1b29), 0.0f, r.getY(),
                                          juce::Colour(0xff121119), 0.0f, r.getBottom(), false));
    g.fillPath(shape);
    g.setColour(juce::Colour(0xff2c2a3f));
    g.strokePath(shape, juce::PathStrokeType(1.0f));
    g.setGradientFill(juce::ColourGradient(juce::Colours::transparentWhite, r.getX(), 0.0f,
                                          juce::Colours::transparentWhite, r.getRight(), 0.0f, false));
    juce::ColourGradient edge(juce::Colours::white.withAlpha(0.03f), r.getX(), 0.0f,
                              juce::Colours::white.withAlpha(0.03f), r.getRight(), 0.0f, false);
    edge.addColour(0.5, juce::Colours::white.withAlpha(0.16f));
    g.setGradientFill(edge);
    g.fillRect(r.getX() + corner, r.getY() + 1.0f, r.getWidth() - corner * 2.0f, 1.0f);
}

void addTexture(juce::Graphics& g, const juce::Path& shape)
{
    g.setTiledImageFill(grainTile(), 0, 0, 1.0f);
    g.fillPath(shape);
}

void addTexture(juce::Graphics& g, juce::Rectangle<float> area, float corner)
{
    juce::Path shape;
    shape.addRoundedRectangle(area, corner);
    addTexture(g, shape);
}

// Plays one note on a private copy of the synth: 2 s, key held for 1.3 s.
std::vector<juce::Range<float>> renderPeaks(LOLAudioProcessor& source)
{
    constexpr double sampleRate = 44100.0;
    constexpr int block = 512, blocks = 172, noteOff = 112;
    LOLAudioProcessor copy;
    copy.parameters.replaceState(source.parameters.copyState());
    // Factory patches use built-in shapes. Only build custom tables when audible.
    const char* shapes[] = { "SHAPE_A", "SHAPE_B", "SHAPE_C" };
    for (int osc = 0; osc < 3; ++osc)
        if (copy.parameters.getRawParameterValue(shapes[osc])->load() == 5.0f)
            copy.setCustomWave(osc, source.getCustomWave(osc));
    copy.setRateAndBufferSizeDetails(sampleRate, block);
    copy.prepareToPlay(sampleRate, block);
    juce::AudioBuffer<float> audio(juce::jmax(2, copy.getTotalNumOutputChannels()), block);
    std::vector<juce::Range<float>> result;
    float loudest = 0.0001f;
    for (int i = 0; i < blocks; ++i)
    {
        juce::MidiBuffer midi;
        if (i == 0)       midi.addEvent(juce::MidiMessage::noteOn(1, 48, 0.9f), 0);
        if (i == noteOff) midi.addEvent(juce::MidiMessage::noteOff(1, 48), 0);
        audio.clear();
        copy.processBlock(audio, midi);
        for (int part = 0; part < 2; ++part)
        {
            const auto range = audio.findMinMax(0, part * block / 2, block / 2);
            loudest = juce::jmax(loudest, -range.getStart(), range.getEnd());
            result.push_back(range);
        }
    }
    for (auto& r : result)
        r = { r.getStart() / loudest, r.getEnd() / loudest };
    return result;
}
}

namespace
{
void drawIcon(juce::Graphics& g, int kind, float x, float y, juce::Colour colour)
{
    const char* shapes[] = {
        "M2 2h6v6h-6z M12 2h6v6h-6z M2 12h6v6h-6z M12 12h6v6h-6z",
        "M10 1C12 6 17 8 16 13C15 17 12 19 10 19C6 19 4 16 4 13C4 10 6 8 7 6C8 9 9 10 10 10C11 7 10 4 10 1z",
        "M1 14C5 2 9 4 10 10C11 16 15 18 19 6",
        "M10 1L13 7L19 8L14 12L16 18L10 15L4 18L6 12L1 8L7 7z",
        "M3 7C3 1 13 1 13 8C13 13 8 17 3 19 M3 7h3 M17 6h1 M17 11h1",
        "M7 16V4L17 2V14 M7 16C7 19 2 19 2 16C2 14 7 13 7 16 M17 14C17 17 12 17 12 14C12 12 17 11 17 14",
        "M2 3h16v14h-16z M7 3v14 M13 3v14",
        "M10 2L19 7L10 12L1 7z M1 11L10 16L19 11",
        "M10 1L12 8L19 10L12 12L10 19L8 12L1 10L8 8z",
        "M10 18C3 13 1 10 1 7C1 2 8 1 10 6C12 1 19 2 19 7C19 10 17 13 10 18z",
        "M1 10h3L7 3L11 17L14 7L16 10h3",
        "M3 8v4 M7 3v14 M11 6v8 M15 4v12",
        "M10 1L18 5V15L10 19L2 15V5z M2 5L10 9L18 5 M10 9v10",
        "M11 1L3 11h6L8 19L17 8h-6z",
        "M10 1L18 5V15L10 19L2 15V5z M2 5L10 9L18 5 M10 9v10 M6 11v2 M14 11v2 M9 5h2",
        "M2 2H15L18 5V18H2z M5 2v5h8V2 M5 18v-6h10v6",
        "M7 3L3 7L7 11 M3 7H13C19 7 19 17 12 17H8",
        "M8 1h4l1 3l3-1l2 4l-2 2v2l2 2l-2 4l-3-1l-1 3H8l-1-3l-3 1l-2-4l2-2V9L2 7l2-4l3 1z M10 7a3 3 0 1 0 0.1 0z",
        "M3 5h14 M7 5V2h6v3 M5 5l1 13h8l1-13 M8 8v7 M12 8v7",
        "M2 4h6l2 3h8v10H2z" };
    auto path = juce::Drawable::parseSVGPath(shapes[kind]);
    path.applyTransform(juce::AffineTransform::translation(x - 10.0f, y - 10.0f));
    g.setColour(colour);
    g.strokePath(path, juce::PathStrokeType(1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// Binary graphics are drawn as real vector text, not baked into a screenshot.
// This keeps the interface crisp at every plugin scale and lets the digits animate.
void drawBinaryRain(juce::Graphics& g, juce::Rectangle<float> area, int frame,
                    float opacity, int stepX = 28, int stepY = 19)
{
    const juce::Graphics::ScopedSaveState saved(g);
    juce::Path clip;
    clip.addRoundedRectangle(area, 5.0f);
    g.reduceClipRegion(clip);
    g.setFont(juce::Font(juce::FontOptions("Consolas", 10.0f, juce::Font::bold)));

    const int columns = juce::jmax(1, (int)area.getWidth() / stepX);
    const int rows = juce::jmax(1, (int)area.getHeight() / stepY);
    for (int column = 0; column <= columns; ++column)
    {
        const float x = area.getX() + (float)column * stepX;
        const int offset = (column * 17 + frame * (1 + column % 3)) % (stepY * 7);
        for (int row = -1; row <= rows; ++row)
        {
            const unsigned int hash = (unsigned int)(column * 73856093u)
                                    ^ (unsigned int)(row * 19349663u)
                                    ^ (unsigned int)((frame / 3) * 83492791u);
            if ((hash % 100u) > 47u)
                continue;

            const float y = area.getY() + (float)(row * stepY + offset % (stepY * 5));
            if (y < area.getY() - 10.0f || y > area.getBottom())
                continue;

            const bool head = ((row + column * 3 + frame / 4) % 13) == 0;
            const bool bit = ((hash >> 5) & 1u) != 0u;
            auto colour = (column % 5 == 0) ? magenta : (column % 2 == 0 ? cyan : violet);
            colour = colour.withAlpha(opacity * (head ? 1.65f : 0.58f));
            g.setColour(colour);
            g.drawText(bit ? "1" : "0", juce::Rectangle<float>(x - 3.0f, y - 2.0f, 13.0f, 16.0f), juce::Justification::centred);
        }
    }
}

void drawBinaryLine(juce::Graphics& g, juce::Point<float> from, juce::Point<float> to,
                    int count, juce::Colour colour, int phase = 0, float fontSize = 9.0f)
{
    if (count < 2) return;
    g.setFont(juce::Font(juce::FontOptions("Consolas", fontSize, juce::Font::bold)));
    for (int i = 0; i < count; ++i)
    {
        const float t = (float)i / (float)(count - 1);
        const auto point = from + (to - from) * t;
        g.setColour(colour.withAlpha(i % 4 == 0 ? 0.96f : 0.70f));
        g.drawText(((i + phase) & 1) ? "1" : "0",
                   juce::Rectangle<float>(point.x - 4.0f, point.y - 7.0f, 9.0f, 14.0f),
                   juce::Justification::centred);
    }
}

void drawBinaryLogo(juce::Graphics& g, float x, float y, float scale = 1.0f)
{
    static const char* const glyphs[] = {
        "10000", "10000", "10000", "10000", "10000", "11111", "11111", // L
        "01110", "10001", "10001", "10001", "10001", "10001", "01110", // O
        "10000", "10000", "10000", "10000", "10000", "11111", "11111"  // L
    };
    const float cellW = 13.0f * scale, cellH = 8.5f * scale;
    const juce::Rectangle<float> plate(x - 15.0f * scale, y - 7.0f * scale,
                                       255.0f * scale, 76.0f * scale);
    juce::ColourGradient plateFill(juce::Colour(0xff0b1020).withAlpha(0.98f), plate.getX(), plate.getY(),
                                  juce::Colour(0xff080d1a).withAlpha(0.94f), plate.getRight(), plate.getBottom(), false);
    g.setGradientFill(plateFill);
    g.fillRoundedRectangle(plate, 10.0f);
    g.setColour(violet.withAlpha(0.78f));
    g.drawRoundedRectangle(plate, 10.0f, 1.1f);

    g.setFont(juce::Font(juce::FontOptions("Consolas", 12.0f * scale, juce::Font::bold)));
    for (int row = 0; row < 7; ++row)
        for (int col = 0; col < 17; ++col)
        {
            const int glyphCol = col < 5 ? 0 : col < 6 ? -1 : col < 11 ? 1 : col < 12 ? -1 : 2;
            if (glyphCol < 0 || glyphs[glyphCol * 7 + row][col - (glyphCol == 0 ? 0 : glyphCol == 1 ? 6 : 12)] != '1')
                continue;
            const float px = x + (float)col * cellW;
            const float py = y + (float)row * cellH;
            const float blend = (float)col / 16.0f;
            const auto colour = magenta.interpolatedWith(cyan, blend).withAlpha(0.98f);
            g.setColour(colour.withAlpha(0.24f));
            g.drawText("1", juce::Rectangle<float>(px - 2.0f * scale, py - 1.0f * scale,
                                                      cellW + 4.0f * scale, cellH + 3.0f * scale).expanded(1.2f * scale),
                       juce::Justification::centred);
            g.setColour(colour);
            g.drawText(((row + col) & 1) ? "0" : "1",
                       juce::Rectangle<float>(px, py, cellW, cellH + 1.0f * scale), juce::Justification::centred);
        }

    juce::Path orbit;
    orbit.startNewSubPath(x - 7.0f * scale, y + 57.0f * scale);
    orbit.cubicTo(x + 54.0f * scale, y - 21.0f * scale, x + 194.0f * scale,
                  y - 18.0f * scale, x + 250.0f * scale, y + 11.0f * scale);
    g.setColour(cyan.withAlpha(0.22f));
    g.strokePath(orbit, juce::PathStrokeType(5.0f * scale));
    g.setColour(cyan.withAlpha(0.75f));
    g.strokePath(orbit, juce::PathStrokeType(1.0f * scale));
}

void drawBinarySoundOverlay(juce::Graphics& g, int frame)
{
    // Sparse animated streams sit in the display glass and the side rails,
    // leaving text labels and hit areas readable.
    drawBinaryRain(g, { 13.0f, 74.0f, 40.0f, 833.0f }, frame, 0.22f, 16, 20);
    drawBinaryRain(g, { 1620.0f, 74.0f, 39.0f, 833.0f }, frame + 17, 0.24f, 16, 20);
    drawBinaryRain(g, { 38.0f, 250.0f, 1588.0f, 155.0f }, frame + 5, 0.15f, 31, 18);
    drawBinaryRain(g, { 650.0f, 548.0f, 460.0f, 128.0f }, frame + 11, 0.17f, 24, 18);
    drawBinaryRain(g, { 1150.0f, 488.0f, 465.0f, 126.0f }, frame + 23, 0.16f, 24, 18);
    drawBinaryRain(g, { 34.0f, 703.0f, 1594.0f, 184.0f }, frame + 31, 0.10f, 36, 22);
    drawBinaryLogo(g, 78.0f, 31.0f);
}
}

juce::Typeface::Ptr LOLLookAndFeel::getTypefaceForFont(const juce::Font& font)
{
    return font.isBold() ? semibold : medium;
}

LOLLookAndFeel::LOLLookAndFeel()
{
    medium = juce::Font(juce::FontOptions(14.0f)).getTypefacePtr();
    semibold = juce::Font(juce::FontOptions(14.0f, juce::Font::bold)).getTypefacePtr();
    setColour(juce::ComboBox::backgroundColourId, soft);
    setColour(juce::ComboBox::textColourId, ink);
    setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff302d47));
    setColour(juce::ComboBox::arrowColourId, muted);
    setColour(juce::PopupMenu::backgroundColourId, card);
    setColour(juce::PopupMenu::textColourId, ink);
    setColour(juce::PopupMenu::headerTextColourId, violet);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, ink);
    setColour(juce::PopupMenu::highlightedTextColourId, card);
    setColour(juce::TextButton::buttonColourId, soft);
    setColour(juce::TextButton::buttonOnColourId, ink);
    setColour(juce::TextButton::textColourOffId, ink);
    setColour(juce::TextButton::textColourOnId, juce::Colours::white);
    setColour(juce::Label::textColourId, muted);
    setColour(juce::Slider::textBoxTextColourId, ink);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::AlertWindow::backgroundColourId, card);
    setColour(juce::AlertWindow::textColourId, ink);
    setColour(juce::AlertWindow::outlineColourId, track);
    setColour(juce::TextEditor::backgroundColourId, soft);
    setColour(juce::TextEditor::textColourId, ink);
}

void LOLLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                                      float position, float startAngle, float endAngle, juce::Slider& slider)
{
    const auto area = juce::Rectangle<int>(x, y, width, height).toFloat();
    const auto centre = area.getCentre();
    const float radius = juce::jmin(area.getWidth(), area.getHeight()) * 0.5f - 4.0f;
    const float faceRadius = juce::jmax(1.0f, radius - 10.0f);
    const auto face = juce::Rectangle<float>(faceRadius * 2.0f, faceRadius * 2.0f).withCentre(centre);
    const float angle = startAngle + position * (endAngle - startAngle);

    juce::Path disc;
    disc.addEllipse(face);
    juce::DropShadow(juce::Colours::black.withAlpha(0.82f), 13, { 0, 7 }).drawForPath(g, disc);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff29334b), face.getX(), face.getY(),
                                          juce::Colour(0xff080d18), face.getRight(), face.getBottom(), false));
    g.fillEllipse(face);
    g.setColour(cyan.withAlpha(0.28f));
    g.drawEllipse(face, 1.0f);

    // Small binary glyphs replace conventional tick marks around the dial.
    const int digitCount = juce::jlimit(24, 54, (int)(radius * 1.45f));
    const float digitSize = juce::jlimit(7.0f, 11.0f, radius * 0.17f);
    g.setFont(juce::Font(juce::FontOptions("Consolas", digitSize, juce::Font::bold)));
    for (int i = 0; i < digitCount; ++i)
    {
        const float t = (float)i / (float)(digitCount - 1);
        const float a = startAngle + t * (endAngle - startAngle);
        const auto p = centre.getPointOnCircumference(radius + 0.5f, a);
        const bool active = t <= position;
        auto colour = active ? magenta.interpolatedWith(cyan, t) : juce::Colour(0xff53627f);
        colour = colour.withAlpha(active ? 0.98f : 0.52f);
        g.setColour(active ? colour.withAlpha(0.22f) : juce::Colours::transparentBlack);
        g.fillEllipse(p.x - 7.0f, p.y - 7.0f, 14.0f, 14.0f);
        g.setColour(colour);
        g.drawText(((i + (int)(position * 8.0f)) & 1) ? "1" : "0",
                   juce::Rectangle<float>(p.x - 6.0f, p.y - 7.0f, 12.0f, 14.0f), juce::Justification::centred);
    }

    juce::Path full, filled;
    full.addCentredArc(centre.x, centre.y, radius - 9.0f, radius - 9.0f, 0.0f, startAngle, endAngle, true);
    g.setColour(track.withAlpha(0.92f));
    g.strokePath(full, juce::PathStrokeType(3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    filled.addCentredArc(centre.x, centre.y, radius - 9.0f, radius - 9.0f, 0.0f, startAngle,
                         juce::jmax(startAngle + 0.08f, angle), true);
    g.setColour(violet.withAlpha(0.30f));
    g.strokePath(filled, juce::PathStrokeType(8.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setGradientFill(brand(centre.x - radius, centre.x + radius));
    g.strokePath(filled, juce::PathStrokeType(2.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const auto cap = face.reduced(faceRadius * 0.17f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2a3146), cap.getX(), cap.getY(),
                                          juce::Colour(0xff0a0f1b), cap.getRight(), cap.getBottom(), false));
    g.fillEllipse(cap);
    g.setColour(juce::Colour(0xff9ab6d0).withAlpha(0.10f));
    for (float ring = 8.0f; ring < cap.getWidth() * 0.48f; ring += 4.0f)
        g.drawEllipse(centre.x - ring, centre.y - ring, ring * 2.0f, ring * 2.0f, 0.7f);

    // The centre readout is the current normalized control value in 8-bit binary.
    const auto binaryValue = (unsigned int)juce::jlimit(0, 255, juce::roundToInt(position * 255.0f));
    juce::String binaryText;
    for (int bit = 7; bit >= 0; --bit)
        binaryText += ((binaryValue >> bit) & 1u) != 0u ? "1" : "0";
    g.setFont(juce::Font(juce::FontOptions("Consolas", juce::jmax(7.0f, faceRadius * 0.18f), juce::Font::bold)));
    g.setColour(cyan.withAlpha(0.78f));
    g.drawText(binaryText, cap.reduced(cap.getWidth() * 0.04f).withHeight(cap.getHeight() * 0.40f)
                              .withY(cap.getY() + cap.getHeight() * 0.31f),
               juce::Justification::centred);
    g.setColour(juce::Colour(0xfff2fbff));
    g.drawLine({ centre.getPointOnCircumference(faceRadius * 0.38f, angle),
                 centre.getPointOnCircumference(faceRadius * 0.79f, angle) }, 2.8f);
    g.setColour(cyan);
    g.fillEllipse(juce::Rectangle<float>(5.0f, 5.0f).withCentre(centre.getPointOnCircumference(faceRadius * 0.82f, angle)));

    if ((bool)slider.getProperties()["locked"])
    {
        g.setColour(pink);
        g.fillEllipse(juce::Rectangle<float>(10.0f, 10.0f).withCentre(centre));
    }
}
void LOLLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& button,
                                          const juce::Colour& colour, bool over, bool down)
{
    if (button.getProperties()["ghost"])   // the picture already shows this button
    {
        if (button.isOver() || button.isDown())
        {
            g.setColour(button.isDown() ? juce::Colours::black.withAlpha(0.25f) : juce::Colours::white.withAlpha(0.08f));
            g.fillRoundedRectangle(button.getLocalBounds().toFloat().reduced(4.0f), 9.0f);
        }
        return;
    }
    const auto area = button.getLocalBounds().toFloat().reduced(3.0f);
    const bool tab = button.getProperties()["tab"];
    const bool on = button.getToggleState() || (bool)button.getProperties()["accent"];
    juce::Path shape;
    shape.addRoundedRectangle(area, 8.0f);
    juce::DropShadow(juce::Colours::black.withAlpha(0.55f), 7, { 0, down ? 1 : 3 }).drawForPath(g, shape);
    auto fill = juce::Colour(on && ! tab ? 0xff2d2456 : on ? 0xff172943 : 0xff10182a);
    if (over) fill = fill.brighter(0.15f);
    if (down) fill = fill.darker(0.3f);
    g.setGradientFill(juce::ColourGradient(fill.brighter(0.25f), 0.0f, area.getY(), fill.darker(0.2f), 0.0f, area.getBottom(), false));
    g.fillPath(shape);
    g.setColour(on ? cyan.withAlpha(0.92f) : juce::Colour(0xff314565));
    g.strokePath(shape, juce::PathStrokeType(1.0f));
    g.setColour(juce::Colours::white.withAlpha(on ? 0.22f : 0.09f));
    g.fillRect(area.getX() + 8.0f, area.getY() + 1.0f, area.getWidth() - 16.0f, 1.0f);
    if (tab && on)
    {
        g.setColour(cyan);
        g.fillRoundedRectangle(area.getX() + 16.0f, area.getBottom() - 3.0f, area.getWidth() - 32.0f, 2.0f, 1.0f);
    }
    if (button.getProperties()["purple"] && button.getProperties().contains("icon"))
        drawIcon(g, (int)button.getProperties()["icon"],
                 button.getButtonText().isEmpty() ? area.getCentreX()
                     : button.getProperties()["tab"] ? 34.0f : 20.0f, area.getCentreY(), juce::Colours::white);
}

void LOLLookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& b, bool over, bool down)
{
    if (b.getProperties()["ghost"]) return;
    if (! ((bool)b.getProperties()["purple"] && b.getProperties().contains("icon")))
    {
        juce::LookAndFeel_V4::drawButtonText(g, b, over, down);
        return;
    }
    g.setColour(juce::Colour(0xffe4f6ff).withAlpha(b.isEnabled() ? 1.0f : 0.4f));
    g.setFont(juce::Font(juce::FontOptions(14.0f)));
    g.drawFittedText(b.getButtonText(), b.getLocalBounds().withTrimmedLeft(28).withTrimmedRight(4),
                     juce::Justification::centred, 1);
}

juce::Font LOLLookAndFeel::getLabelFont(juce::Label& label) { return label.getFont().boldened(); }
juce::Font LOLLookAndFeel::getTextButtonFont(juce::TextButton& button, int height)
{ return juce::LookAndFeel_V4::getTextButtonFont(button, height).boldened(); }
juce::Font LOLLookAndFeel::getComboBoxFont(juce::ComboBox& box)
{ return juce::LookAndFeel_V4::getComboBoxFont(box).boldened(); }
juce::Font LOLLookAndFeel::getPopupMenuFont() { return juce::LookAndFeel_V4::getPopupMenuFont().boldened(); }

LOLGraph::LOLGraph(LOLAudioProcessor& p, Type t) : processor(p), type(t) {}

float LOLGraph::get(const char* id) const
{
    return processor.parameters.getParameter(id)->getValue();
}

void LOLGraph::set(const char* id, float value)
{
    auto* parameter = processor.parameters.getParameter(id);
    if (std::find(gestures.begin(), gestures.end(), parameter) == gestures.end())
    {
        parameter->beginChangeGesture();
        gestures.push_back(parameter);
    }
    parameter->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, value));
}

std::array<juce::Point<float>, 4> LOLGraph::envelopePoints() const
{
    const float w = (float)getWidth() - 24.0f, h = (float)getHeight() - 24.0f;
    const float attack = 12.0f + get("ATTACK") * w * 0.25f;
    const float decay = attack + 12.0f + get("DECAY") * w * 0.25f;
    const float hold = decay + w * 0.18f;
    const float level = 12.0f + (1.0f - get("SUSTAIN")) * h;
    return { { { attack, 12.0f }, { decay, level }, { hold, level },
               { hold + 12.0f + get("RELEASE") * w * 0.22f, 12.0f + h } } };
}

std::vector<const char*> LOLGraph::parameterIDs() const
{
    if (type == Type::timbre) return { "OSC_MIX", "MOVEMENT" };
    if (type == Type::filter) return { "CUTOFF", "RESONANCE", "FILTER_TYPE" };
    return { "ATTACK", "DECAY", "SUSTAIN", "RELEASE" };
}

void LOLGraph::paint(juce::Graphics& g)
{
    bool allLocked = true;
    for (auto* id : parameterIDs())
        allLocked = allLocked && processor.isLocked(id);
    if (allLocked)
    {
        g.setColour(pink);
        g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        g.drawText("LOCKED", getLocalBounds(), juce::Justification::topLeft);
    }

    const auto area = getLocalBounds().toFloat().reduced(12.0f);
    const auto frame = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(juce::Colour(0x1833bfff));
    for (float x = 34.0f; x < frame.getRight(); x += 34.0f) g.drawVerticalLine((int)x, 2.0f, frame.getBottom());
    for (float y = 27.0f; y < frame.getBottom(); y += 27.0f) g.drawHorizontalLine((int)y, 2.0f, frame.getRight());

    auto handle = [&g](juce::Point<float> p, juce::Colour colour)
    {
        const auto dot = juce::Rectangle<float>(17.0f, 17.0f).withCentre(p);
        g.setColour(colour.withAlpha(0.26f));
        g.fillRoundedRectangle(dot.expanded(3.0f), 3.0f);
        g.setColour(juce::Colour(0xff08101d));
        g.fillRoundedRectangle(dot, 2.0f);
        g.setColour(colour);
        g.drawRoundedRectangle(dot, 2.0f, 1.5f);
        g.setFont(juce::Font(juce::FontOptions("Consolas", 8.0f, juce::Font::bold)));
        g.drawText("01", dot, juce::Justification::centred);
    };
    // Gradient area under a curve, then the curve itself.
    auto plot = [&g, &frame](const juce::Path& curve, float left, float right)
    {
        juce::Path fill(curve);
        fill.lineTo(right, frame.getBottom());
        fill.lineTo(left, frame.getBottom());
        fill.closeSubPath();
        auto shade = brand(left, right);
        shade.multiplyOpacity(0.28f);
        g.setGradientFill(shade);
        g.fillPath(fill);
        g.setGradientFill(brand(left, right));
        g.strokePath(curve, juce::PathStrokeType(2.5f));
        g.setColour(cyan.withAlpha(0.24f));
        g.strokePath(curve, juce::PathStrokeType(8.0f));
    };

    if (type == Type::timbre)
    {
        const float x = area.getX() + get("OSC_MIX") * area.getWidth();
        const float y = area.getBottom() - get("MOVEMENT") * area.getHeight();
        if (peaks != nullptr && ! peaks->empty())
        {
            const int count = (int)peaks->size();
            const float base = frame.getBottom(), height = frame.getHeight() - 10.0f;
            const float breathe = 1.0f + 0.03f * std::sin(phase * juce::MathConstants<float>::twoPi * 6.0f);
            auto level = [&](int i)   // little smoothing, so the ripples of the sound stay
            {
                float sum = 0.0f;
                for (int k = i - 1; k <= i + 1; ++k)
                {
                    const auto& r = (*peaks)[(size_t)juce::jlimit(0, count - 1, k)];
                    sum += 0.6f * juce::jmax(0.0f, r.getEnd()) + 0.4f * juce::jmax(r.getEnd(), -r.getStart());
                }
                return std::pow(sum / 3.0f, 0.55f);   // compressed, so quiet tails stay visible
            };
            juce::Path top;
            for (int i = 0; i < count; i += 4)
            {
                const juce::Point<float> p(frame.getX() + frame.getWidth() * (float)i / (float)(count - 1),
                                           base - juce::jmax(0.03f, level(i) * 0.88f * breathe) * height);
                if (i == 0) top.startNewSubPath(p);
                else        top.lineTo(p);
            }
            const auto rounded = top.createPathWithRoundedCorners(5.0f);
            juce::Path fill(rounded);
            fill.lineTo(top.getCurrentPosition().x, base);
            fill.lineTo(frame.getX(), base);
            fill.closeSubPath();
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xe636dcff), 0.0f, base - height * 0.8f,
                                                  juce::Colour(0x33200b55), 0.0f, base, false));
            g.fillPath(fill);
            const std::pair<float, juce::uint32> glow[] = { { 7.0f, 0x308e59ff }, { 3.5f, 0x8094e7ff }, { 1.4f, 0xffe8ffff } };
            for (const auto& layer : glow)
            {
                g.setColour(juce::Colour(layer.second));
                g.strokePath(rounded, juce::PathStrokeType(layer.first));
            }
            const float length = 172.0f * 512.0f / 44100.0f, held = 112.0f * 512.0f / 44100.0f;
            const float attack = processor.parameters.getRawParameterValue("ATTACK")->load();
            const float decay = processor.parameters.getRawParameterValue("DECAY")->load();
            const float starts[] = { 0.0f, attack, juce::jmin(attack + decay, held), held };
            const char* names[] = { "A", "D", "S", "R" };
            float last = -100.0f;
            for (int z = 0; z < 4; ++z)
            {
                const float left = juce::jmax(last + 19.0f, frame.getX() + 3.0f + frame.getWidth() * starts[z] / length);
                last = left;
                g.setColour(magenta);
                if (z == 1 || z == 3) g.fillRect(left, frame.getY() + 4.0f, 1.5f, frame.getHeight() - 8.0f);
                g.fillRoundedRectangle(left, base - 18.0f, 15.0f, 16.0f, 3.0f);
                g.setColour(juce::Colours::white);
                g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
                g.drawText(names[z], juce::Rectangle<float>(left, base - 18.0f, 15.0f, 16.0f), juce::Justification::centred);
            }
            // Binary digits are the visible waveform trace, with a low-contrast
            // continuous contour left underneath to preserve the sound shape.
            g.setFont(juce::Font(juce::FontOptions("Consolas", 9.5f, juce::Font::bold)));
            for (int i = 0; i < count; i += 9)
            {
                const juce::Point<float> p(frame.getX() + frame.getWidth() * (float)i / (float)(count - 1),
                                           base - juce::jmax(0.03f, level(i) * 0.88f * breathe) * height);
                g.setColour((i / 9) % 3 == 0 ? magenta.withAlpha(0.96f) : cyan.withAlpha(0.90f));
                g.drawText(((i / 9) & 1) ? "0" : "1",
                           juce::Rectangle<float>(p.x - 4.0f, p.y - 7.0f, 9.0f, 14.0f), juce::Justification::centred);
            }
            const float head = frame.getX() + frame.getWidth() * phase;
            g.setColour(violet.withAlpha(0.25f));
            g.fillRect(head - 4.0f, frame.getY(), 8.0f, frame.getHeight());
            g.setColour(juce::Colour(0xffe8faff));
            g.fillRect(head - 1.0f, frame.getY(), 2.0f, frame.getHeight());
        }
        handle({ x, y }, violet);
        g.setColour(juce::Colours::white);
        g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
        g.drawText("MIX", juce::Rectangle<float>(x + 10.0f, y - 7.0f, 30.0f, 14.0f), juce::Justification::centredLeft);
    }
    else if (type == Type::filter)
    {
        const int mode = (int)processor.parameters.getRawParameterValue("FILTER_TYPE")->load();
        const float x = area.getX() + get("CUTOFF") * area.getWidth();
        const float base = area.getCentreY();
        const float top = base - get("RESONANCE") * (area.getHeight() * 0.5f);
        juce::Path curve;
        curve.startNewSubPath(area.getX(), (mode == 0 || mode == 3) ? base : area.getBottom());
        curve.quadraticTo(x - 30.0f, (mode == 0 || mode == 3) ? base : area.getBottom(), x, mode == 3 ? area.getBottom() : top);
        curve.quadraticTo(x + 30.0f, mode == 2 ? base : area.getBottom(),
                          area.getRight(), (mode == 2 || mode == 3) ? base : area.getBottom());
        // Live spectrum from the recent output, logarithmic frequency axis.
        // A short Hann-windowed DFT is calculated on the UI thread only.
        constexpr int N = 512, bins = 48;
        const int end = processor.scopePosition.load(std::memory_order_relaxed);
        const double sr = processor.getSampleRate() > 0.0 ? processor.getSampleRate() : 44100.0;
        juce::Path spectrum;
        spectrum.startNewSubPath(area.getX(), area.getBottom());
        for (int k = 0; k < bins; ++k)
        {
            const double hz = 20.0 * std::pow(1000.0, (double)k / (bins - 1));
            const double omega = 2.0 * juce::MathConstants<double>::pi * hz / sr;
            double re = 0.0, im = 0.0;
            for (int n = 0; n < N; ++n)
            {
                const int idx = (end + LOLAudioProcessor::scopeSize - N + n) % LOLAudioProcessor::scopeSize;
                const double sample = processor.scope[(size_t)idx].load(std::memory_order_relaxed)
                    * (0.5 - 0.5 * std::cos(2.0 * juce::MathConstants<double>::pi * n / (N - 1)));
                re += sample * std::cos(omega * n);
                im += sample * std::sin(omega * n);
            }
            const double magnitude = std::sqrt(re * re + im * im) / (N * 0.25);
            const float level = juce::jlimit(0.0f, 1.0f, (float)((20.0 * std::log10(magnitude + 1.0e-6) + 60.0) / 60.0));
            spectrum.lineTo(area.getX() + area.getWidth() * (float)k / (bins - 1),
                            area.getBottom() - level * area.getHeight());
        }
        spectrum.lineTo(area.getRight(), area.getBottom());
        spectrum.closeSubPath();
        g.setColour(blue.withAlpha(0.15f));
        g.fillPath(spectrum);
        plot(curve, area.getX(), area.getRight());
        // Sample the filter response into 0/1 markers so the curve itself feels digital.
        g.setFont(juce::Font(juce::FontOptions("Consolas", 9.0f, juce::Font::bold)));
        for (int i = 0; i < 39; ++i)
        {
            const float t = (float)i / 38.0f;
            const float px = area.getX() + t * area.getWidth();
            const float spread = juce::jmax(0.12f, 0.16f + get("RESONANCE") * 0.28f) * area.getWidth();
            const float lift = (base - top) * std::exp(-0.5f * std::pow((px - x) / spread, 2.0f));
            const float py = ((mode == 1 || mode == 2) ? area.getBottom() : base) - lift;
            g.setColour((i % 5 == 0 ? magenta : cyan).withAlpha(0.92f));
            g.drawText((i & 1) ? "1" : "0", juce::Rectangle<float>(px - 4.0f, py - 7.0f, 9.0f, 14.0f),
                       juce::Justification::centred);
        }
        handle({ x, top }, violet);
    }
    else
    {
        const auto p = envelopePoints();
        juce::Path curve;
        curve.startNewSubPath(12.0f, area.getBottom());
        curve.lineTo(p[0]);
        curve.quadraticTo(p[0].x + (p[1].x - p[0].x) * 0.3f, p[1].y, p[1].x, p[1].y);
        curve.lineTo(p[2]);
        curve.quadraticTo(p[2].x + (p[3].x - p[2].x) * 0.3f, p[3].y, p[3].x, p[3].y);
        plot(curve, 12.0f, p[3].x);
        const juce::Point<float> startPoint { 12.0f, area.getBottom() };
        drawBinaryLine(g, startPoint, p[0], 7, cyan, 0, 8.5f);
        drawBinaryLine(g, p[0], p[1], 9, magenta, 1, 8.5f);
        drawBinaryLine(g, p[1], p[2], 12, cyan, 0, 8.5f);
        drawBinaryLine(g, p[2], p[3], 10, magenta, 1, 8.5f);
        for (const auto& point : p)
            handle(point, pink);
    }
}

void LOLGraph::mouseDown(const juce::MouseEvent& event)
{
    if (event.mods.isPopupMenu())
    {
        dragged = -1;
        bool allLocked = true;
        for (auto* id : parameterIDs())
            allLocked = allLocked && processor.isLocked(id);
        for (auto* id : parameterIDs())
            processor.setLocked(id, !allLocked);
        repaint();
        return;
    }

    dragged = 0;
    if (type == Type::envelope)
    {
        const auto p = envelopePoints();
        for (int i = 1; i < 4; ++i)
            if (event.position.getDistanceFrom(p[(size_t)i])
                < event.position.getDistanceFrom(p[(size_t)dragged]))
                dragged = i;
    }
    mouseDrag(event);
}

void LOLGraph::mouseDrag(const juce::MouseEvent& event)
{
    if (dragged < 0)
        return;

    const auto area = getLocalBounds().toFloat().reduced(12.0f);
    const float x = (event.position.x - area.getX()) / area.getWidth();
    const float y = (area.getBottom() - event.position.y) / area.getHeight();

    if (type == Type::timbre)
    {
        set("OSC_MIX", x);
        set("MOVEMENT", y);
    }
    else if (type == Type::filter)
    {
        set("CUTOFF", x);
        set("RESONANCE", (event.position.y < area.getCentreY() ? (area.getCentreY() - event.position.y) : 0.0f)
                             / (area.getHeight() * 0.5f));
    }
    else
    {
        const auto p = envelopePoints();
        if (dragged == 0)      set("ATTACK", (event.position.x - 12.0f) / (area.getWidth() * 0.25f));
        else if (dragged == 1) { set("DECAY", (event.position.x - p[0].x - 12.0f) / (area.getWidth() * 0.25f));
                                 set("SUSTAIN", y); }
        else if (dragged == 2) set("SUSTAIN", y);
        else                   set("RELEASE", (event.position.x - p[2].x - 12.0f) / (area.getWidth() * 0.22f));
    }

    if (onEdit) onEdit();
    repaint();
}

void LOLGraph::mouseUp(const juce::MouseEvent&)
{
    for (auto* parameter : gestures)
        parameter->endChangeGesture();
    gestures.clear();
    dragged = -1;
}

LOLAudioProcessorEditor::LOLAudioProcessorEditor(LOLAudioProcessor& p)
    : juce::AudioProcessorEditor(&p), audioProcessor(p),
      timbreGraph(p, LOLGraph::Type::timbre), filterGraph(p, LOLGraph::Type::filter),
      envelopeGraph(p, LOLGraph::Type::envelope)
{
    setLookAndFeel(&lookAndFeel);

    // Sound page
    addKnob("FM", "FM", plain, 0, { 34, 200, 90, 134 });
    addKnob("SUB", "Sub", plain, 0, { 139, 200, 90, 134 });
    addKnob("UNISON", "Unison", plain, 0, { 245, 200, 90, 134 });
    addKnob("NOISE", "Noise", plain, 0, { 350, 200, 90, 134 });
    // Motion page
    addKnob("LFO", "Depth", percent, 1, { 80, 416, 100, 112 });
    addKnob("LFO_RATE", "Speed", rate, 1, { 206, 416, 100, 112 });
    addKnob("LFO2_DEPTH", "Depth", percent, 1, { 420, 416, 100, 112 });
    addKnob("LFO2_RATE", "Speed", rate, 1, { 544, 416, 100, 112 });
    addKnob("FENV", "Filter Env", percent, 1, { 710, 390, 110, 140 });
    addKnob("PITCH_ENV", "Pitch Env", percent, 1, { 825, 390, 110, 140 });
    addKnob("MOVEMENT", "Movement", percent, 1, { 940, 390, 110, 140 });
    // FX page
    addKnob("DRIVE", "Drive", percent, 2, { 56, 372, 140, 150 });
    addKnob("FOLD", "Fold", percent, 2, { 220, 372, 140, 150 });
    addKnob("FM_DEEP", "Deep FM", percent, 2, { 407, 372, 136, 150 });
    addKnob("FM_RATIO", "Ratio", ratio, 2, { 551, 372, 136, 150 });
    addKnob("OSC_MIX", "A / B Mix", percent, 2, { 736, 380, 100, 140 });
    addKnob("OSC_C", "Osc C", percent, 2, { 845, 380, 100, 140 });
    addKnob("DETUNE", "Detune", cents, 2, { 954, 380, 100, 140 });
    addKnob("CHORUS", "Chorus", percent, 2, { 624, 138, 134, 156 });
    addKnob("DELAY", "Delay", percent, 2, { 772, 138, 134, 156 });
    addKnob("REVERB", "Reverb", percent, 2, { 920, 138, 134, 156 });

    // Power page
    addKnob("SUPER", "Supersaw", percent, 3, { 60, 424, 130, 120 });
    addKnob("MORPH", "Morph", percent, 3, { 200, 424, 130, 120 });
    addKnob("DIST", "Distortion", percent, 3, { 390, 424, 130, 120 });
    addKnob("OTT", "OTT", percent, 3, { 750, 424, 130, 120 });

    for (auto* graph : { &timbreGraph, &filterGraph, &envelopeGraph })
    {
        addAndMakeVisible(*graph);
        graph->onEdit = [this] { markCustom(); };
    }

    const char* macroNames[] = { "WOBBLE", "DIRT", "WIDTH", "SPACE" };
    for (size_t i = 0; i < macros.size(); ++i)
    {
        auto& slider = macros[i];
        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f,
                                   juce::MathConstants<float>::pi * 2.75f, true);
        slider.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
        slider.setRange(0.0, 1.0);
        slider.textFromValueFunction = [](double value) { return toText(percent, value); };
        slider.onDragStart = [this, i]
        {
            const std::vector<const char*> ids[] = { { "MACRO_WOBBLE" }, { "MACRO_DIRT" },
                                                     { "MACRO_WIDTH" }, { "MACRO_SPACE" } };
            for (auto* id : ids[i])
                if (auto* parameter = audioProcessor.parameters.getParameter(id))
                {
                    parameter->beginChangeGesture();
                    heldGestures.push_back(parameter);
                }
        };
        slider.onDragEnd = [this] { endGestures(); };
        slider.onValueChange = [this, i]
        {
            const float v = (float)macros[i].getValue();
            const char* targets[] = { "MACRO_WOBBLE", "MACRO_DIRT", "MACRO_WIDTH", "MACRO_SPACE" };
            setParameter(targets[i], v);
            markCustom();
        };
        macroLabels[i].setText(macroNames[i], juce::dontSendNotification);
        macroLabels[i].setJustificationType(juce::Justification::centredLeft);
        macroLabels[i].setColour(juce::Label::textColourId, ink);
        addAndMakeVisible(slider);
        slider.addMouseListener(this, false);
        addAndMakeVisible(macroLabels[i]);
        slider.sendLookAndFeelChange();
        slider.updateText();
    }

    shapeA.addItemList({ "Sine", "Saw", "Square", "Triangle", "Bright", "Custom" }, 1);
    shapeB.addItemList({ "Sine", "Saw", "Square", "Triangle", "Bright", "Custom" }, 1);
    shapeC.addItemList({ "Sine", "Saw", "Square", "Triangle", "Bright", "Custom" }, 1);
    for (auto* combo : { &shapeA, &shapeB, &shapeC, &presetBox })
        addAndMakeVisible(*combo);
    addAndMakeVisible(waveEditorButton);
    waveEditorButton.setButtonText("Edit wave");
    addChildComponent(pluckSlider);
    pluckSlider.setName("Pluck");
    pluckSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    pluckSlider.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    pluckSlider.setColour(juce::Slider::thumbColourId, cyan);
    pluckSlider.setColour(juce::Slider::trackColourId, violet);
    pluckSlider.setColour(juce::Slider::backgroundColourId, track);
    pluckSlider.addMouseListener(this, false);
    pluckAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.parameters, "PLUCK", pluckSlider);
    pluckSlider.onDragStart = [this] { markCustom(); };
    pluckSlider.setDoubleClickReturnValue(true, 0.0);
    waveEditorButton.onClick = [this]
    {
        juce::DialogWindow::LaunchOptions options;
        options.dialogTitle = "LOL Wave Editor";
        options.dialogBackgroundColour = juce::Colour(0xff0a1020);
        options.content.setOwned(new LOLWaveEditor(audioProcessor));
        options.useNativeTitleBar = true;
        options.resizable = true;
        options.launchAsync();
    };
    shapeAAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "SHAPE_A", shapeA);
    shapeBAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "SHAPE_B", shapeB);
    shapeCAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "SHAPE_C", shapeC);

    lfo2Target.addItemList({ "Pitch", "Volume", "Fold", "OSC Mix", "Morph" }, 1);
    addChildComponent(lfo2Target);
    lfo2Attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "LFO2_TARGET", lfo2Target);

    // The arpeggiator controls sit at the top right of the display on the Motion page.
    arpMode.addItemList({ "Arp Off", "Up", "Down", "Up-Down", "Random" }, 1);
    arpRate.addItemList({ "1/4", "1/8", "1/16", "1/32" }, 1);
    arpOctaves.addItemList({ "1 Oct", "2 Oct", "3 Oct" }, 1);
    for (auto* box : { &arpMode, &arpRate, &arpOctaves })
        addChildComponent(*box);
    arpModeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "ARP_MODE", arpMode);
    arpRateAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "ARP_RATE", arpRate);
    arpOctavesAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "ARP_OCT", arpOctaves);

    distType.addItemList({ "Soft", "Hard", "Foldback", "Crush" }, 1);
    slope.addItemList({ "12 dB", "24 dB" }, 1);
    addChildComponent(distType);
    addChildComponent(slope);
    distTypeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "DIST_TYPE", distType);
    slopeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "SLOPE", slope);

    auto setup = [this](juce::TextButton& button, const juce::String& text, std::function<void()> action)
    {
        button.setButtonText(text);
        button.onClick = std::move(action);
        addAndMakeVisible(button);
    };
    const char* tabNames[] = { "Sound", "Motion", "FX", "Power", "Presets" };
    const char* filterNames[] = { "Low", "Band", "High", "Notch", "Formant" };
    for (int i = 0; i < 5; ++i)
        {
        setup(tabs[(size_t)i], tabNames[i], [this, i] { showPage(i); });
        tabs[(size_t)i].getProperties().set("tab", true);
    }
    for (int i = 0; i < 5; ++i)
    {
        setup(filterButtons[(size_t)i], filterNames[i],
              [this, i] { setParameter("FILTER_TYPE", (float)i); markCustom(); });
    }
    // One click makes a new sound of the chosen type; the small button changes the type.
    setup(generateButton, "New Random", [this] { generate(generateType); });
    setup(typeButton, "All", [this]
    {
        juce::PopupMenu menu;
        const char* types[] = { "Random", "Bass", "Dubstep", "Lead", "Pad", "Pluck", "Keys", "FX", "Synth" };
        for (int i = 0; i < 9; ++i)
            menu.addItem(i + 1, types[i], true, i == generateType);
        juce::Component::SafePointer<LOLAudioProcessorEditor> safe(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(typeButton)
                                                     .withParentComponent(this),
                           [safe](int result)
        {
            if (safe == nullptr || result <= 0)
                return;
            const char* names[] = { "Random", "Bass", "Dubstep", "Lead", "Pad", "Pluck", "Keys", "FX", "Synth" };
            safe->generateType = result - 1;
            safe->audioProcessor.parameters.state.setProperty("generateType", result - 1, nullptr);
            safe->typeButton.setButtonText(result == 1 ? "All" : names[result - 1]);
            safe->repaint();
            safe->generate(result - 1);
        });
    });
    // The editor is rebuilt each time the window opens, so the chosen type
    // is kept in the processor's state.
    generateType = juce::jlimit(0, 8, (int)audioProcessor.parameters.state.getProperty("generateType", 0));
    if (generateType > 0)
    {
        const char* names[] = { "Random", "Bass", "Dubstep", "Lead", "Pad", "Pluck", "Keys", "FX", "Synth" };
        typeButton.setButtonText(names[generateType]);
    }
    generateButton.getProperties().set("accent", true);
    setup(saveButton, "Save", [this] { savePreset(); });
    setup(mutateButton, "Mutate", {});
    mutateButton.onLeft = [this]
    {
        audioProcessor.mutate((int)audioProcessor.parameters.state.getProperty("mutateStrength", 2));
        markCustom();
    };
    mutateButton.onRight = [this]
    {
        juce::PopupMenu menu;
        const char* names[] = { "Soft", "Medium", "Strong" };
        const int current = (int)audioProcessor.parameters.state.getProperty("mutateStrength", 2);
        for (int i = 0; i < 3; ++i)
            menu.addItem(i + 1, names[i], true, i == current);

        juce::Component::SafePointer<LOLAudioProcessorEditor> safe(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(mutateButton), [safe](int result)
        {
            if (safe != nullptr && result > 0)
                safe->audioProcessor.parameters.state.setProperty("mutateStrength", result - 1, nullptr);
        });
    };
    setup(randomFilterButton, "Random", [this] { audioProcessor.randomizeFilter(); markCustom(); });
    setup(undoButton, "Undo", [this] { audioProcessor.undoMutate(); markCustom(); });
    setup(loadButton, "Load Sound", [this] { chooseSample(); });
    setup(reverseButton, "Reverse", [this] { markCustom(); });
    setup(loopButton, "Loop", [this] { markCustom(); });
    reverseButton.setClickingTogglesState(true);
    loopButton.setClickingTogglesState(true);
    reverseAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        audioProcessor.parameters, "SMP_REVERSE", reverseButton);
    loopAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        audioProcessor.parameters, "SMP_LOOP", loopButton);
    addChildComponent(sampleName);
    sampleName.setJustificationType(juce::Justification::centred);

    auto step = [this](int direction)
    {
        const int count = presetBox.getNumItems();
        const int index = presetBox.getSelectedItemIndex();
        presetBox.setSelectedItemIndex(index < 0 ? 0 : (index + direction + count) % count);
    };
    setup(previousButton, "<", [step] { step(-1); });
    setup(nextButton, ">", [step] { step(1); });

    refreshPresets();
    presetBox.setTextWhenNothingSelected("Custom");
    presetBox.setJustificationType(juce::Justification::centredLeft);
    presetBox.onChange = [this] { selectPreset(); };

    syncButton.setButtonText("Sync");
    syncButton.setClickingTogglesState(true);
    addChildComponent(syncButton);
    syncAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        audioProcessor.parameters, "SYNC", syncButton);

    // The layout stays in 1100 x 700 coordinates and is drawn scaled.
    // Everything is drawn as vectors, so it stays sharp at any window size.
    const float saved = juce::jlimit(0.7f, 2.0f,
        (float)audioProcessor.parameters.state.getProperty("uiScale", 0.8f));
    setResizable(true, true);
    getConstrainer()->setFixedAspectRatio(1672.0 / 941.0);
    setResizeLimits(770, 433, 2200, 1400);
    setSize(juce::roundToInt(1100 * saved), juce::roundToInt(1100 * saved * 941.0 / 1672.0));
    browser = std::make_unique<Browser>(*this);
    addChildComponent(*browser);
    browser->setBounds(0, 0, 1672, 941);
    timbreGraph.peaks = &wavePeaks;
    addChildComponent(newRandomButton);
    newRandomButton.onClick = [this] { presetBox.setSelectedItemIndex(juce::Random::getSystemRandom().nextInt(presetBox.getNumItems())); };
    for (auto& k : knobs)
        if (k->page == 0)
        {
            k->slider.getProperties().set("sprite", true);
            k->slider.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
        }
    showPage(0);
    juce::LookAndFeel::setDefaultLookAndFeel(&lookAndFeel);   // so painted text uses Inter too
    startTimerHz(30);
    timerCallback();
}

LOLAudioProcessorEditor::~LOLAudioProcessorEditor()
{
    stopTimer();
    juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
    endGestures();
    saveWindow.reset();
    setLookAndFeel(nullptr);
}

void LOLAudioProcessorEditor::addKnob(const char* id, const char* name, int unit, int knobPage,
                                      juce::Rectangle<int> bounds)
{
    auto knob = std::make_unique<Knob>();
    auto& slider = knob->slider;
    knob->page = knobPage;
    slider.getProperties().set("parameterID", id);
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f,
                               juce::MathConstants<float>::pi * 2.75f, true);
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 70, 18);
    knob->label.setText(juce::String::fromUTF8(name), juce::dontSendNotification);
    knob->label.setJustificationType(juce::Justification::centred);
    knob->label.setBounds(bounds.getX(), bounds.getBottom() - 18, bounds.getWidth(), 18);
    slider.setBounds(bounds.withTrimmedBottom(18));
    addChildComponent(slider);
    addChildComponent(knob->label);
    slider.addMouseListener(this, false);
    knob->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.parameters, id, slider);
    slider.sendLookAndFeelChange();
    slider.textFromValueFunction = [unit](double value) { return toText(unit, value); };
    slider.valueFromTextFunction = [unit](const juce::String& text)
    { return (unit == percent && ! text.containsChar('.')) ? text.getDoubleValue() / 100.0 : text.getDoubleValue(); };
    slider.updateText();
    slider.onDragStart = [this] { markCustom(); };
    if (knobPage == 0)   // Sound page: name above, value below
    {
        knob->label.setBounds(bounds.getX(), bounds.getY(), bounds.getWidth(), 18);
        knob->label.setColour(juce::Label::textColourId, ink);
        slider.setBounds(bounds.withTrimmedTop(20));
    }
    knobs.push_back(std::move(knob));
}

// A left click without dragging opens the DAW's menu for that knob (automation etc.).
void LOLAudioProcessorEditor::mouseUp(const juce::MouseEvent& event)
{
    const bool lockClick = event.mods.isPopupMenu();
    if (event.mouseWasDraggedSinceMouseDown() || (!lockClick && !event.mods.isLeftButtonDown()))
        return;

    juce::String id;
    if (event.eventComponent == &pluckSlider) id = "PLUCK";
    for (auto& knob : knobs)
        if (event.eventComponent == &knob->slider)
            id = knob->slider.getProperties()["parameterID"].toString();

    const char* macroIds[] = { "MACRO_WOBBLE", "MACRO_DIRT", "MACRO_WIDTH", "MACRO_SPACE" };
    for (size_t i = 0; i < macros.size(); ++i)
        if (event.eventComponent == &macros[i])
            id = macroIds[i];

    if (id.isEmpty())
        return;

    if (lockClick)
    {
        const std::vector<juce::String> ids { id };

        const bool lock = !audioProcessor.isLocked(id);
        for (const auto& each : ids)
            audioProcessor.setLocked(each, lock);
        updateLockMarks();
        return;
    }

    if (auto* host = getHostContext())
        if (auto* parameter = audioProcessor.parameters.getParameter(id))
            if (auto menu = host->getContextMenuForParameter(parameter))
                menu->showNativeMenu(getLocalPoint(nullptr, event.getScreenPosition()));
}

void LOLAudioProcessorEditor::showPage(int newPage)
{
    const bool enteringBrowser = newPage == 4 && page != 4;
    page = newPage;
    const bool purple = page == 4 || page == 0;
    waveEditorButton.setVisible(page == 0);
    pluckSlider.setVisible(page == 0);
    shapeA.setVisible(page == 0);
    shapeB.setVisible(page == 0);
    shapeC.setVisible(page == 0);
    const int icons[] = { 10, 11, 12, 13, 19 };
    for (int i = 0; i < 5; ++i)
    {
        tabs[(size_t)i].getProperties().set("purple", purple);
        tabs[(size_t)i].getProperties().set("icon", icons[i]);
    }
    generateButton.getProperties().set("purple", purple);
    generateButton.setButtonText(purple ? "Generate" : "New Random");
    auto header = [purple](juce::TextButton& b, int icon, const juce::String& text)
    {
        b.getProperties().set("purple", purple);
        if (purple) b.getProperties().set("icon", icon);
        else        b.getProperties().remove("icon");
        b.setButtonText(text);
    };
    header(generateButton, 14, purple ? "Generate" : "New Random");
    header(mutateButton, 10, "Mutate");
    header(saveButton, 15, purple ? "" : "Save");
    header(undoButton, 16, purple ? "" : "Undo");
    header(typeButton, 17, purple ? "" : "All");
    const int top = purple ? 49 : 18;
    previousButton.setBounds(purple ? 296 : 251, top, purple ? 46 : 40, purple ? 46 : 40);
    presetBox.setBounds(purple ? 346 : 299, purple ? 52 : 18, purple ? 194 : 230, 40);
    nextButton.setBounds(purple ? 543 : 537, top, purple ? 46 : 40, purple ? 46 : 40);
    generateButton.setBounds(purple ? 599 : 833, top, 118, 46);
    mutateButton.setBounds(purple ? 727 : 745, top, purple ? 104 : 80, 46);
    saveButton.setBounds(purple ? 841 : 587, top, purple ? 46 : 70, 46);
    undoButton.setBounds(purple ? 915 : 665, top, purple ? 46 : 72, 46);
    typeButton.setBounds(purple ? 1030 : 1006, top, purple ? 46 : 80, 46);
    const int tabX[] = { 219, 375, 541, 699, 869 }, tabW[] = { 154, 166, 154, 166, 213 };
    for (int i = 0; i < 5; ++i)
        tabs[(size_t)i].setBounds(purple ? tabX[i] : 236 + i * 163, purple ? 120 : 76, purple ? tabW[i] : 162, 48);
    for (auto& knob : knobs)
    {
        knob->slider.setVisible(knob->page == page);
        knob->label.setVisible(knob->page == page);
    }
    for (auto* graph : { &timbreGraph, &filterGraph, &envelopeGraph })
        graph->setVisible(page == 0);
    for (auto& button : filterButtons)
        button.setVisible(page == 0);
    randomFilterButton.setVisible(page == 0);
    syncButton.setVisible(page == 1);
    lfo2Target.setVisible(page == 1);
    for (auto* box : { &arpMode, &arpRate, &arpOctaves })
        box->setVisible(page == 1);
    for (juce::Component* c : { (juce::Component*)&loadButton, (juce::Component*)&reverseButton,
                                (juce::Component*)&loopButton, (juce::Component*)&sampleName })
        c->setVisible(false);   // added sounds are switched off
    distType.setVisible(page == 3);
    slope.setVisible(page == 3);
    newRandomButton.setVisible(page == 0);
    std::vector<juce::Button*> ghosts { &generateButton, &saveButton, &undoButton, &mutateButton, &typeButton,
                                        &previousButton, &nextButton, &newRandomButton, &randomFilterButton };
    for (auto& b : tabs)          ghosts.push_back(&b);
    for (auto& b : filterButtons) ghosts.push_back(&b);
    for (auto* b : ghosts)        b->getProperties().set("ghost", page == 0);
    for (auto* box : { &shapeA, &shapeB, &shapeC, &presetBox })
        for (int id : { (int)juce::ComboBox::backgroundColourId, (int)juce::ComboBox::outlineColourId, (int)juce::ComboBox::arrowColourId })
        {
            if (page == 0) box->setColour(id, id == (int)juce::ComboBox::arrowColourId ? juce::Colour(0xffe6dcff)
                                                                                        : juce::Colours::transparentBlack);
            else           box->removeColour(id);
        }
    for (int i = 0; i < 4; ++i)
    {
        macros[(size_t)i].getProperties().set("sprite", page == 0);
        macros[(size_t)i].setVisible(page != 4);
        macroLabels[(size_t)i].setVisible(page != 0 && page != 4);
        if (page != 0)
            macros[(size_t)i].setBounds(150 + i * 232, 586, 92, 92);
    }
    if (page == 0)
    {
        auto at = [](int x, int y, int w, int h)
        {
            const float k = 1100.0f / 1672.0f;
            return juce::Rectangle<float>((float)x * k, (float)y * k, (float)w * k, (float)h * k).toNearestInt();
        };
        waveEditorButton.setBounds(at(155, 207, 165, 40));
        pluckSlider.setBounds(at(490, 209, 335, 36));
        generateButton.setBounds(at(338, 28, 268, 78));
        saveButton.setBounds(at(632, 30, 134, 72));
        undoButton.setBounds(at(792, 30, 132, 72));
        mutateButton.setBounds(at(952, 30, 132, 72));
        newRandomButton.setBounds(at(1108, 26, 234, 78));
        typeButton.setBounds(at(1366, 28, 268, 72));
        const int tabX[] = { 313, 564, 810, 1057, 1313 }, tabW[] = { 234, 227, 229, 237, 269 };
        const int filterX[] = { 660, 748, 834, 918, 1007 }, filterW[] = { 73, 74, 72, 76, 96 };
        for (int i = 0; i < 5; ++i)
        {
            tabs[(size_t)i].setBounds(at(tabX[i], 134, tabW[i], 58));
            filterButtons[(size_t)i].setBounds(at(filterX[i], 487, filterW[i], 39));
        }
        previousButton.setBounds(at(1330, 212, 40, 32));
        presetBox.setBounds(at(1370, 210, 196, 36));
        nextButton.setBounds(at(1566, 212, 40, 32));
        shapeA.setBounds(at(90, 446, 126, 37));
        shapeB.setBounds(at(284, 446, 128, 37));
        shapeC.setBounds(at(480, 446, 128, 37));
        for (auto& k : knobs)
            if (k->page == 0)
            {
                const auto id = k->slider.getProperties()["parameterID"].toString();
                const int x = id == "FM" ? 119 : id == "SUB" ? 265 : id == "UNISON" ? 409 : 551;
                k->slider.setBounds(at(x - 62, 503, 124, 124));
                k->label.setVisible(false);
            }
        const int macroX[] = { 318, 655, 1008, 1366 };
        for (int i = 0; i < 4; ++i)
            macros[(size_t)i].setBounds(at(macroX[i] - 62, 725, 124, 124));
        randomFilterButton.setBounds(at(984, 443, 119, 35));
        timbreGraph.setBounds(at(56, 247, 1561, 158));
        filterGraph.setBounds(at(655, 545, 452, 134));
        envelopeGraph.setBounds(at(1155, 484, 460, 137));
    }
    if (browser)
    {
        const double ratio = page == 4 || page == 0 ? 1672.0 / 941.0 : 1100.0 / 700.0;
        getConstrainer()->setFixedAspectRatio(ratio);
        const int wanted = juce::roundToInt(getWidth() / ratio);
        browser->setVisible(page == 4);
        if (std::abs(getHeight() - wanted) > 1)
        {
            setSize(getWidth(), wanted);
            // resized() synchronously reapplies the transforms.
        }
        if (page == 4)
        {
            browser->setTransform(juce::AffineTransform::scale((float)getWidth() / 1672.0f));
            browser->toFront(false);
            for (auto* child : getChildren())
                if (dynamic_cast<juce::ResizableCornerComponent*>(child) != nullptr)
                    child->toFront(false);
            if (enteringBrowser)
            {
                browser->invalidatePreview();
                browser->rebuild();
            }
        }
    }
    for (int i = 0; i < 5; ++i)
        tabs[(size_t)i].setToggleState(i == page, juce::dontSendNotification);
    repaint();
}

void LOLAudioProcessorEditor::markCustom()
{
    presetBox.setSelectedId(0, juce::dontSendNotification);
    shownPresetId = 0;
    audioProcessor.parameters.state.setProperty("presetIndex", -1, nullptr);
    audioProcessor.parameters.state.setProperty("userPreset", "", nullptr);
}

void LOLAudioProcessorEditor::refreshPresets()
{
    presetBox.clear(juce::dontSendNotification);
    for (const auto& category : categories)
    {
        presetBox.addSectionHeading(category.name);
        for (int index : category.presets)
            presetBox.addItem(presetNames[index], index + 1);
    }

    userPresets = presetFolder().findChildFiles(juce::File::findFiles, false, "*.lolpreset");
    userPresets.sort();
    if (!userPresets.isEmpty())
        presetBox.addSectionHeading(juce::String::fromUTF8("My Sounds"));
    for (int i = 0; i < userPresets.size(); ++i)
        presetBox.addItem(userPresets[i].getFileNameWithoutExtension(), 1000 + i);
    shownPresetId = -1;
}

void LOLAudioProcessorEditor::selectPreset()
{
    const int id = presetBox.getSelectedId();
    if (id >= 1000)
    {
        const auto file = userPresets[id - 1000];
        auto xml = juce::XmlDocument::parse(file);
        if (xml != nullptr && xml->hasTagName(audioProcessor.parameters.state.getType()))
        {
            audioProcessor.clearMutateHistory();
            // Applied value by value (not replaceState), so that locks and
            // unchanged parameters are not touched.
            batching = true;
            for (auto* base : audioProcessor.getParameters())
                if (auto* parameter = dynamic_cast<juce::RangedAudioParameter*>(base))
                {
                    const auto parameterID = parameter->getParameterID();
                    float value = parameter->convertFrom0to1(parameter->getDefaultValue());
                    if (auto* element = xml->getChildByAttribute("id", parameterID))
                        value = (float)element->getDoubleAttribute("value", value);
                    setParameter(parameterID.toRawUTF8(), value);
                }
            commitBatch();
            audioProcessor.parameters.state.setProperty("samplePath",
                xml->getStringAttribute("samplePath"), nullptr);
            audioProcessor.parameters.state.setProperty("presetIndex", -1, nullptr);
            audioProcessor.parameters.state.setProperty("userPreset", file.getFileNameWithoutExtension(), nullptr);
        }
    }
    else if (id > 0)
    {
        audioProcessor.clearMutateHistory();
        batching = true;
        loadPreset(id - 1);
        shapePreset(id - 1);
        commitBatch();
        audioProcessor.parameters.state.setProperty("presetIndex", id - 1, nullptr);
        audioProcessor.parameters.state.setProperty("userPreset", "", nullptr);
    }
}

void LOLAudioProcessorEditor::savePreset()
{
    saveWindow = std::make_unique<juce::AlertWindow>(juce::String::fromUTF8("Save Sound"),
                                                     juce::String(), juce::MessageBoxIconType::NoIcon);
    saveWindow->addTextEditor("name", "My Sound");
    saveWindow->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    saveWindow->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    addAndMakeVisible(*saveWindow);
    saveWindow->centreAroundComponent(this, saveWindow->getWidth(), saveWindow->getHeight());

    juce::Component::SafePointer<LOLAudioProcessorEditor> safe(this);
    saveWindow->enterModalState(true, juce::ModalCallbackFunction::create([safe](int result)
    {
        if (safe == nullptr || safe->saveWindow == nullptr)
            return;
        const auto name = juce::File::createLegalFileName(
            safe->saveWindow->getTextEditorContents("name").trim());
        safe->saveWindow.reset();
        if (result != 1 || name.isEmpty() || presetFolder().createDirectory().failed())
            return;

        // Never overwrites: an existing name gets a number added.
        const auto file = presetFolder().getNonexistentChildFile(name, ".lolpreset");
        if (auto xml = safe->audioProcessor.parameters.copyState().createXml())
            if (xml->writeTo(file))
            {
                safe->audioProcessor.parameters.state.setProperty("presetIndex", -1, nullptr);
                safe->audioProcessor.parameters.state.setProperty("userPreset",
                    file.getFileNameWithoutExtension(), nullptr);
                safe->refreshPresets();
                if (safe->browser) safe->browser->rebuild();
            }
    }), false);
}

void LOLAudioProcessorEditor::chooseSample()
{
    chooser = std::make_unique<juce::FileChooser>("Load Sound", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg");
    juce::Component::SafePointer<LOLAudioProcessorEditor> safe(this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                         [safe](const juce::FileChooser& fc)
    {
        const auto file = fc.getResult();
        if (safe != nullptr && file != juce::File())
            safe->useSample(file);
    });
}

void LOLAudioProcessorEditor::useSample(const juce::File& file)
{
    if (!audioProcessor.loadSample(file))
        return;
    setParameter("SMP_LEVEL", 0.8f);
    markCustom();
}

void LOLAudioProcessorEditor::timerCallback()
{
    ++tick;
    // The animation is editor-only: it never runs on or communicates with the audio thread.
    if (page == 0 || (page != 4 && (tick % 2) == 0))
        repaint();
    if (page == 4 && browser != nullptr && (tick % 2) == 0)
        browser->repaint();

    if (page == 0)
    {
        float key = 0.0f, weight = 1.0f;
        for (auto* parameter : audioProcessor.getParameters())
            key += parameter->getValue() * (weight += 0.618f);
        if (std::abs(key - waveKey) > 0.0001f && std::abs(key - paintKey) <= 0.0001f
            && ! juce::ModifierKeys::getCurrentModifiers().isAnyMouseButtonDown())
        {
            waveKey = key;
            wavePeaks = renderPeaks(audioProcessor);
        }
        if (std::abs(key - paintKey) > 0.0001f)
        {
            paintKey = key;
            repaint();
        }
        timbreGraph.phase = std::fmod(timbreGraph.phase + 1.0f / 90.0f, 1.0f);
        timbreGraph.repaint();
    }
    const auto samplePath = audioProcessor.parameters.state.getProperty("samplePath", "").toString();
    sampleName.setText(audioProcessor.hasSample() ? juce::File(samplePath).getFileName()
                                                  : juce::String(samplePath.isEmpty() ? "No sound loaded" : "File not found"),
                       juce::dontSendNotification);

    updateLockMarks();

    const auto& state = audioProcessor.parameters.state;
    int id = (int)state.getProperty("presetIndex", -1) + 1;
    const auto user = state.getProperty("userPreset", "").toString();
    for (int i = 0; i < userPresets.size() && user.isNotEmpty(); ++i)
        if (userPresets[i].getFileNameWithoutExtension() == user)
            id = 1000 + i;
    if (id != shownPresetId)
    {
        shownPresetId = id;
        presetBox.setSelectedId(id, juce::dontSendNotification);
        if (page == 4 && browser)
            browser->rebuild();
    }

    const char* macroIds[] = { "MACRO_WOBBLE", "MACRO_DIRT", "MACRO_WIDTH", "MACRO_SPACE" };
    for (size_t i = 0; i < macros.size(); ++i)
        if (!macros[i].isMouseButtonDown())
            macros[i].setValue(audioProcessor.parameters.getRawParameterValue(macroIds[i])->load(),
                               juce::dontSendNotification);

    const int filter = (int)audioProcessor.parameters.getRawParameterValue("FILTER_TYPE")->load();
    for (int i = 0; i < 5; ++i)
        filterButtons[(size_t)i].setToggleState(i == filter, juce::dontSendNotification);

    // Take the latest output for the silk lines.
    static constexpr int size = LOLAudioProcessor::scopeSize;
    const int newest = audioProcessor.scopePosition.load(std::memory_order_relaxed);
    auto sample = [this, newest](int i)
    { return audioProcessor.scope[(size_t)((newest + i) % size)].load(std::memory_order_relaxed); };
    int start = size - 960;
    for (int i = size - 960; i > 0; --i)
        if (sample(i - 1) <= 0.0f && sample(i) > 0.0f) { start = i; break; }
    std::array<float, 160> line {};
    float level = 0.0f;
    for (int i = 0; i < 160; ++i)
    {
        line[(size_t)i] = sample(start + i * 6);
        level = juce::jmax(level, std::abs(line[(size_t)i]));
    }

    const bool silent = level < 0.003f;
    idlePhase += 0.09f;
    for (int i = 0; i < 160; ++i)
    {
        const float t = (float)i / 159.0f;
        // In silence a slow wave keeps breathing; with sound the output is shown.
        const float target = silent
            ? std::sin(juce::MathConstants<float>::pi * t)
                  * (0.22f * std::sin(t * 11.0f - idlePhase) + 0.12f * std::sin(t * 23.0f + idlePhase * 1.7f))
            : line[(size_t)i] / juce::jmax(0.1f, level);
        shownLine[(size_t)i] += 0.75f * (target - shownLine[(size_t)i]);
    }
    // The glow rises quickly with the sound and fades slowly.
    glow = juce::jmax(juce::jmin(1.0f, level * 3.0f), glow * 0.865f);

    lfoPhase += audioProcessor.effectiveLfoRate.load() / 30.0f;
    lfoPhase -= std::floor(lfoPhase);

    for (auto* graph : { &timbreGraph, &filterGraph, &envelopeGraph })
        graph->repaint();
    auto scaled = [this](juce::Rectangle<int> r)
    { repaint((r.toFloat() * uiScale).getSmallestIntegerContainer()); };
    if (page == 0)
    {
        scaled({ 746, 354, 333, 132 });
        scaled({ 21, 493, 1058, 80 });
    }
    else
        scaled({ 28, 126, 1044, 180 });
    if (page == 3)
        scaled({ 28, 322, 1044, 226 });
    if (page == 1)
        scaled({ 28, 322, 660, 226 });
}

void LOLAudioProcessorEditor::setParameter(const char* parameterID, float value)
{
    if (auto* parameter = audioProcessor.parameters.getParameter(parameterID))
    {
        if (batching)
        {
            const float normalised = parameter->convertTo0to1(value);
            for (auto& entry : pending)
                if (entry.first == parameter)
                {
                    entry.second = normalised;
                    return;
                }
            pending.push_back({ parameter, normalised });
            return;
        }

        const bool held = std::find(heldGestures.begin(), heldGestures.end(), parameter) != heldGestures.end();
        if (!held) parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
        if (!held) parameter->endChangeGesture();
    }
}

void LOLAudioProcessorEditor::commitBatch()
{
    batching = false;
    for (const auto& [parameter, value] : pending)
    {
        if (audioProcessor.isLocked(parameter->getParameterID())
            || std::abs(parameter->getValue() - value) < 1.0e-5f)
            continue;

        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(value);
        parameter->endChangeGesture();
    }
    pending.clear();
}

float LOLAudioProcessorEditor::valueAfterBatch(const char* parameterID) const
{
    auto* parameter = audioProcessor.parameters.getParameter(parameterID);
    float normalised = parameter->getValue();
    if (!audioProcessor.isLocked(parameterID))
        for (const auto& entry : pending)
            if (entry.first == parameter)
                normalised = entry.second;
    return parameter->convertFrom0to1(normalised);
}

void LOLAudioProcessorEditor::updateLockMarks()
{
    auto mark = [this](juce::Slider& slider, const juce::String& id)
    {
        const bool locked = audioProcessor.isLocked(id);
        if ((bool)slider.getProperties()["locked"] != locked)
        {
            slider.getProperties().set("locked", locked);
            slider.repaint();
        }
    };

    for (auto& knob : knobs)
        mark(knob->slider, knob->slider.getProperties()["parameterID"].toString());

    const char* macroIds[] = { "MACRO_WOBBLE", "MACRO_DIRT", "MACRO_WIDTH", "MACRO_SPACE" };
    for (size_t i = 0; i < macros.size(); ++i)
        mark(macros[i], macroIds[i]);
}

void LOLAudioProcessorEditor::endGestures()
{
    for (auto* parameter : heldGestures)
        parameter->endChangeGesture();
    heldGestures.clear();
}

void LOLAudioProcessorEditor::resetOscillators()
{
    setParameter("PLUCK", 0.0f);
    setParameter("SHAPE_C", 4.0f);
    for (auto* osc : { "A", "B", "C" })
    {
        const auto prefix = juce::String("OSC_") + osc + "_";
        setParameter((prefix + "LEVEL").toRawUTF8(), *osc == 'C' ? 0.0f : 1.0f);
        for (auto* suffix : { "OCT", "SEMI", "FINE", "PHASE" })
            setParameter((prefix + suffix).toRawUTF8(), 0.0f);
    }
}

void LOLAudioProcessorEditor::loadPreset(int presetIndex)
{
    resetOscillators();
    setParameter("LFO2_DEPTH", 0.0f);
    setParameter("LFO2_TARGET", 0.0f);
    setParameter("LFO2_RATE", 5.0f);
    for (auto* id : { "MORPH", "SUPER", "DIST", "DIST_TYPE", "SLOPE", "OTT",
                      "MACRO_WOBBLE", "MACRO_DIRT", "MACRO_WIDTH", "MACRO_SPACE" })
        setParameter(id, 0.0f);
    setParameter("FOLD", 0.0f);
    setParameter("SMP_LEVEL", 0.0f);   // factory sounds are synth only
    setParameter("SYNTH_LEVEL", 1.0f);

    if (presetIndex >= 10)
    {
        using Values = std::initializer_list<std::pair<const char*, float>>;
        auto apply = [this](Values values)
        {
            for (const auto& value : values)
                setParameter(value.first, value.second);
        };

        // A clean starting point, so each sound lists only what makes it different.
        apply({ { "SHAPE_A", 0 }, { "SHAPE_B", 0 }, { "OSC_MIX", 0 }, { "FM", 0 }, { "SUB", 0 },
                { "DRIVE", 0 }, { "CUTOFF", 16000 }, { "RESONANCE", 0.05f }, { "MOVEMENT", 0 },
                { "ATTACK", 0.002f }, { "DECAY", 0.5f }, { "SUSTAIN", 0.7f }, { "RELEASE", 0.2f },
                { "OSC_C", 0 }, { "DETUNE", 0 }, { "REVERB", 0.08f }, { "UNISON", 0 }, { "FENV", 0 },
                { "LFO", 0 }, { "LFO_RATE", 3 }, { "FM_DEEP", 0 }, { "FM_RATIO", 1 }, { "NOISE", 0 },
                { "PITCH_ENV", 0 }, { "FILTER_TYPE", 0 }, { "CHORUS", 0 }, { "DELAY", 0 } });

        switch (presetIndex)
        {
            case 10: apply({ { "PITCH_ENV", 0.45f }, { "DRIVE", 0.35f }, { "CUTOFF", 4000 },
                             { "DECAY", 2.2f }, { "SUSTAIN", 0 }, { "RELEASE", 0.4f }, { "REVERB", 0 } }); break;
            case 11: apply({ { "FM_DEEP", 0.55f }, { "FM_RATIO", 3.5f }, { "DECAY", 2.5f }, { "SUSTAIN", 0 },
                             { "RELEASE", 2.0f }, { "REVERB", 0.4f }, { "DELAY", 0.25f } }); break;
            case 12: apply({ { "FM_DEEP", 0.3f }, { "FM_RATIO", 1 }, { "DECAY", 1.4f }, { "SUSTAIN", 0.25f },
                             { "RELEASE", 0.35f }, { "CHORUS", 0.8f }, { "REVERB", 0.15f } }); break;
            case 13: apply({ { "FM_DEEP", 0.9f }, { "FM_RATIO", 0.5f }, { "SUB", 0.5f }, { "DRIVE", 0.3f },
                             { "CUTOFF", 3500 }, { "DECAY", 0.4f }, { "SUSTAIN", 0.5f }, { "RELEASE", 0.1f } }); break;
            case 14: apply({ { "SHAPE_A", 2 }, { "SHAPE_B", 2 }, { "OSC_MIX", 0.3f }, { "MOVEMENT", 0.6f },
                             { "PITCH_ENV", 0.08f }, { "SUSTAIN", 0.9f }, { "RELEASE", 0.06f },
                             { "DELAY", 0.4f } }); break;
            case 15: apply({ { "SHAPE_A", 1 }, { "SHAPE_B", 2 }, { "OSC_MIX", 0.4f }, { "FILTER_TYPE", 1 },
                             { "CUTOFF", 1400 }, { "RESONANCE", 0.6f }, { "DECAY", 0.7f },
                             { "SUSTAIN", 0.3f }, { "CHORUS", 0.4f }, { "DELAY", 0.2f } }); break;
            case 16: apply({ { "SHAPE_A", 1 }, { "NOISE", 0.3f }, { "FILTER_TYPE", 2 }, { "CUTOFF", 900 },
                             { "UNISON", 0.8f }, { "LFO", 0.25f }, { "LFO_RATE", 0.2f }, { "ATTACK", 0.9f },
                             { "SUSTAIN", 0.85f }, { "RELEASE", 3.0f }, { "CHORUS", 0.7f },
                             { "REVERB", 0.5f } }); break;
            case 17: apply({ { "SHAPE_A", 2 }, { "PITCH_ENV", 1.0f }, { "NOISE", 0.05f }, { "DECAY", 0.25f },
                             { "SUSTAIN", 0 }, { "DELAY", 0.6f }, { "REVERB", 0.2f } }); break;
            case 18: apply({ { "SHAPE_B", 4 }, { "OSC_MIX", 0.5f }, { "SUB", 0.5f }, { "SUSTAIN", 0.9f },
                             { "RELEASE", 0.1f }, { "CHORUS", 0.8f } }); break;
            case 19: apply({ { "FM_DEEP", 0.25f }, { "FM_RATIO", 4 }, { "DECAY", 0.35f }, { "SUSTAIN", 0 },
                             { "RELEASE", 0.3f }, { "REVERB", 0.2f } }); break;
            case 20: apply({ { "SHAPE_A", 1 }, { "SHAPE_B", 1 }, { "OSC_MIX", 0.5f }, { "MOVEMENT", 0.8f },
                             { "UNISON", 0.6f }, { "ATTACK", 0.5f }, { "RELEASE", 1.2f }, { "CUTOFF", 4500 },
                             { "CHORUS", 0.6f }, { "REVERB", 0.35f } }); break;
            case 21: apply({ { "SHAPE_A", 1 }, { "SHAPE_B", 1 }, { "OSC_MIX", 0.5f }, { "MOVEMENT", 1 },
                             { "UNISON", 0.35f }, { "SUB", 0.4f }, { "CUTOFF", 900 }, { "RESONANCE", 0.25f },
                             { "DRIVE", 0.25f }, { "SUSTAIN", 0.9f } }); break;
            case 22: apply({ { "NOISE", 0.9f }, { "FILTER_TYPE", 1 }, { "CUTOFF", 1200 }, { "RESONANCE", 0.9f },
                             { "LFO", 0.5f }, { "LFO_RATE", 0.15f }, { "ATTACK", 1.5f }, { "RELEASE", 2 },
                             { "REVERB", 0.5f } }); break;
            case 23: apply({ { "SHAPE_A", 3 }, { "FM_DEEP", 0.7f }, { "FM_RATIO", 7.5f }, { "LFO", 0.7f },
                             { "LFO_RATE", 9 }, { "CUTOFF", 2500 }, { "RESONANCE", 0.6f },
                             { "DELAY", 0.5f } }); break;
            case 24: apply({ { "SHAPE_A", 1 }, { "SHAPE_B", 2 }, { "OSC_MIX", 0.5f }, { "SUB", 0.7f },
                             { "CUTOFF", 500 }, { "RESONANCE", 0.6f }, { "LFO", 0.9f }, { "LFO_RATE", 4.67f },
                             { "DRIVE", 0.3f }, { "FOLD", 0.25f }, { "SUSTAIN", 1 }, { "RELEASE", 0.1f } }); break;
            case 25: apply({ { "SHAPE_A", 1 }, { "FM_DEEP", 0.5f }, { "SUB", 0.5f }, { "CUTOFF", 900 },
                             { "RESONANCE", 0.5f }, { "LFO", 0.7f }, { "LFO_RATE", 7 }, { "FOLD", 0.5f },
                             { "SUSTAIN", 1 }, { "RELEASE", 0.1f } }); break;
            case 26: apply({ { "SHAPE_A", 2 }, { "FM_DEEP", 0.7f }, { "FM_RATIO", 3 }, { "FILTER_TYPE", 1 },
                             { "CUTOFF", 2200 }, { "RESONANCE", 0.85f }, { "LFO", 0.6f }, { "LFO_RATE", 2.33f },
                             { "FOLD", 0.7f }, { "SUSTAIN", 0.9f }, { "RELEASE", 0.15f } }); break;
            case 27: apply({ { "SHAPE_A", 1.0f }, { "SHAPE_B", 2.0f }, { "OSC_MIX", 0.4f }, { "MOVEMENT", 0.7f }, { "SUB", 0.5f }, { "FM_DEEP", 0.6f }, { "FM_RATIO", 2.0f }, { "CUTOFF", 900.0f }, { "RESONANCE", 0.55f }, { "LFO", 0.7f }, { "LFO_RATE", 9.33f }, { "FOLD", 0.4f }, { "DRIVE", 0.3f }, { "SUSTAIN", 1.0f }, { "RELEASE", 0.1f } }); break;
            case 28: apply({ { "SHAPE_A", 2.0f }, { "SUB", 0.5f }, { "FM_DEEP", 0.35f }, { "CUTOFF", 600.0f }, { "RESONANCE", 0.85f }, { "FILTER_TYPE", 1.0f }, { "LFO", 0.9f }, { "LFO_RATE", 2.33f }, { "DRIVE", 0.5f }, { "SUSTAIN", 1.0f }, { "RELEASE", 0.1f } }); break;
            case 29: apply({ { "SHAPE_A", 2.0f }, { "SUB", 0.4f }, { "PITCH_ENV", 0.3f }, { "FM_DEEP", 0.5f }, { "CUTOFF", 2500.0f }, { "FENV", 0.5f }, { "DECAY", 0.25f }, { "SUSTAIN", 0.0f }, { "RELEASE", 0.1f } }); break;
            case 30: apply({ { "SHAPE_A", 1.0f }, { "SUB", 0.6f }, { "CUTOFF", 350.0f }, { "RESONANCE", 0.3f }, { "FENV", 0.6f }, { "DECAY", 0.3f }, { "SUSTAIN", 0.3f }, { "RELEASE", 0.12f }, { "DRIVE", 0.15f } }); break;
            case 31: apply({ { "SHAPE_A", 1.0f }, { "SHAPE_B", 1.0f }, { "OSC_MIX", 0.5f }, { "UNISON", 1.0f }, { "MOVEMENT", 0.6f }, { "OSC_C", 0.3f }, { "DETUNE", 12.0f }, { "CHORUS", 0.7f }, { "REVERB", 0.25f }, { "ATTACK", 0.01f } }); break;
            case 32: apply({ { "SHAPE_A", 2.0f }, { "SHAPE_B", 1.0f }, { "OSC_MIX", 0.35f }, { "MOVEMENT", 0.3f }, { "CUTOFF", 5000.0f }, { "DELAY", 0.35f }, { "REVERB", 0.2f } }); break;
            case 33: apply({ { "SHAPE_A", 1.0f }, { "FM_DEEP", 0.2f }, { "FM_RATIO", 2.0f }, { "CUTOFF", 3500.0f }, { "RESONANCE", 0.75f }, { "DRIVE", 0.6f }, { "FOLD", 0.2f }, { "UNISON", 0.3f }, { "DELAY", 0.25f } }); break;
            case 34: apply({ { "SHAPE_A", 0.0f }, { "NOISE", 0.04f }, { "ATTACK", 0.08f }, { "SUSTAIN", 0.9f }, { "MOVEMENT", 0.1f }, { "REVERB", 0.35f }, { "DELAY", 0.2f } }); break;
            case 35: apply({ { "SHAPE_A", 1.0f }, { "UNISON", 0.8f }, { "CUTOFF", 500.0f }, { "FENV", 0.8f }, { "DECAY", 0.3f }, { "SUSTAIN", 0.0f }, { "RELEASE", 0.3f }, { "CHORUS", 0.5f }, { "DELAY", 0.3f }, { "REVERB", 0.25f } }); break;
            case 36: apply({ { "FM_DEEP", 0.2f }, { "FM_RATIO", 7.0f }, { "DECAY", 1.2f }, { "SUSTAIN", 0.0f }, { "RELEASE", 1.0f }, { "REVERB", 0.4f } }); break;
            case 37: apply({ { "SHAPE_A", 3.0f }, { "FM_DEEP", 0.35f }, { "FM_RATIO", 5.5f }, { "DECAY", 0.45f }, { "SUSTAIN", 0.0f }, { "RELEASE", 0.4f }, { "REVERB", 0.2f } }); break;
            case 38: apply({ { "SHAPE_A", 1.0f }, { "SHAPE_B", 2.0f }, { "OSC_MIX", 0.4f }, { "CUTOFF", 2200.0f }, { "FENV", 0.35f }, { "DECAY", 0.8f }, { "SUSTAIN", 0.3f }, { "CHORUS", 0.9f }, { "REVERB", 0.3f } }); break;
            case 39: apply({ { "SHAPE_A", 1.0f }, { "SHAPE_B", 3.0f }, { "OSC_MIX", 0.4f }, { "CUTOFF", 700.0f }, { "UNISON", 0.6f }, { "LFO", 0.2f }, { "LFO_RATE", 0.15f }, { "ATTACK", 1.2f }, { "RELEASE", 3.0f }, { "REVERB", 0.5f } }); break;
            case 40: apply({ { "SHAPE_A", 1.0f }, { "UNISON", 0.5f }, { "FILTER_TYPE", 1.0f }, { "CUTOFF", 900.0f }, { "RESONANCE", 0.7f }, { "MOVEMENT", 0.3f }, { "ATTACK", 0.5f }, { "RELEASE", 1.5f }, { "CHORUS", 1.0f }, { "REVERB", 0.45f } }); break;
            case 41: apply({ { "SHAPE_A", 4.0f }, { "SHAPE_B", 4.0f }, { "OSC_MIX", 0.5f }, { "MOVEMENT", 0.5f }, { "OSC_C", 0.5f }, { "DETUNE", 19.0f }, { "ATTACK", 0.8f }, { "RELEASE", 4.0f }, { "CHORUS", 0.8f }, { "DELAY", 0.4f }, { "REVERB", 0.7f } }); break;
            case 42: apply({ { "SHAPE_A", 1.0f }, { "NOISE", 0.5f }, { "UNISON", 1.0f }, { "FILTER_TYPE", 2.0f }, { "CUTOFF", 300.0f }, { "FENV", 0.7f }, { "ATTACK", 2.0f }, { "DECAY", 3.0f }, { "RELEASE", 1.0f }, { "REVERB", 0.4f } }); break;
            case 43: apply({ { "FM_DEEP", 0.5f }, { "FM_RATIO", 0.5f }, { "LFO", 1.0f }, { "LFO_RATE", 6.0f }, { "CUTOFF", 1500.0f }, { "RESONANCE", 0.8f }, { "DELAY", 0.5f }, { "REVERB", 0.3f } }); break;
            case 44: apply({ { "NOISE", 1.0f }, { "FILTER_TYPE", 2.0f }, { "CUTOFF", 5000.0f }, { "LFO", 0.15f }, { "LFO_RATE", 0.3f }, { "ATTACK", 1.0f }, { "RELEASE", 2.0f }, { "REVERB", 0.5f } }); break;
            case 45: apply({ { "SHAPE_A", 1.00f }, { "SHAPE_B", 1.00f }, { "OSC_MIX", 0.50f }, { "MOVEMENT", 0.60f }, { "UNISON", 0.90f }, { "SUPER", 0.75f }, { "CUTOFF", 9000.00f }, { "ATTACK", 0.01f }, { "RELEASE", 0.40f }, { "CHORUS", 0.30f }, { "DELAY", 0.20f }, { "REVERB", 0.25f }, { "OTT", 0.30f } }); break;   // Neon Supersaw
            case 46: apply({ { "SHAPE_A", 1.00f }, { "SUPER", 0.40f }, { "CUTOFF", 700.00f }, { "FENV", 0.75f }, { "DECAY", 0.30f }, { "SUSTAIN", 0.00f }, { "RELEASE", 0.30f }, { "OTT", 0.60f }, { "DELAY", 0.30f }, { "REVERB", 0.20f }, { "SLOPE", 1.00f } }); break;   // OTT Pluck
            case 47: apply({ { "SHAPE_A", 0.00f }, { "MORPH", 0.35f }, { "LFO2_TARGET", 4.00f }, { "LFO2_DEPTH", 0.55f }, { "LFO2_RATE", 0.20f }, { "UNISON", 0.60f }, { "CUTOFF", 5000.00f }, { "ATTACK", 0.90f }, { "RELEASE", 2.50f }, { "CHORUS", 0.60f }, { "REVERB", 0.45f } }); break;   // Morph Pad
            case 48: apply({ { "SHAPE_A", 2.00f }, { "DIST", 0.45f }, { "DIST_TYPE", 3.00f }, { "CUTOFF", 6000.00f }, { "SUSTAIN", 0.80f }, { "RELEASE", 0.15f }, { "DELAY", 0.30f }, { "REVERB", 0.12f } }); break;   // Crush Lead
            case 49: apply({ { "SHAPE_A", 1.00f }, { "SUPER", 0.30f }, { "CUTOFF", 2800.00f }, { "RESONANCE", 0.60f }, { "SLOPE", 1.00f }, { "DIST", 0.50f }, { "FOLD", 0.20f }, { "LFO2_TARGET", 0.00f }, { "LFO2_DEPTH", 0.12f }, { "LFO2_RATE", 5.50f }, { "DELAY", 0.25f } }); break;   // Screamer
            case 50: apply({ { "SHAPE_A", 1.00f }, { "SHAPE_B", 1.00f }, { "OSC_MIX", 0.50f }, { "MOVEMENT", 0.40f }, { "SUPER", 0.45f }, { "CUTOFF", 900.00f }, { "FENV", 0.65f }, { "ATTACK", 0.06f }, { "DECAY", 0.70f }, { "SUSTAIN", 0.70f }, { "RELEASE", 0.30f }, { "OTT", 0.25f }, { "REVERB", 0.20f } }); break;   // Wide Brass
            case 51: apply({ { "SHAPE_A", 1.00f }, { "SHAPE_B", 1.00f }, { "OSC_MIX", 0.50f }, { "MOVEMENT", 0.90f }, { "SUB", 0.50f }, { "UNISON", 0.35f }, { "CUTOFF", 800.00f }, { "SLOPE", 1.00f }, { "DIST", 0.20f }, { "OTT", 0.30f }, { "SUSTAIN", 0.90f }, { "RELEASE", 0.12f }, { "REVERB", 0.00f } }); break;   // Fat Reese
            case 52: apply({ { "SHAPE_A", 1.00f }, { "CUTOFF", 300.00f }, { "RESONANCE", 0.75f }, { "FENV", 0.85f }, { "SLOPE", 1.00f }, { "DECAY", 0.28f }, { "SUSTAIN", 0.20f }, { "RELEASE", 0.10f }, { "DIST", 0.35f }, { "REVERB", 0.03f } }); break;   // Acid 24
            case 53: apply({ { "SHAPE_A", 1.00f }, { "SHAPE_B", 2.00f }, { "OSC_MIX", 0.45f }, { "SUB", 0.60f }, { "CUTOFF", 500.00f }, { "RESONANCE", 0.55f }, { "LFO", 0.95f }, { "LFO_RATE", 4.67f }, { "SLOPE", 1.00f }, { "DIST", 0.25f }, { "OTT", 0.60f }, { "SUSTAIN", 1.00f }, { "RELEASE", 0.10f }, { "REVERB", 0.00f } }); break;   // OTT Wobble
            case 54: apply({ { "SHAPE_A", 1.00f }, { "SUB", 0.55f }, { "FM_DEEP", 0.35f }, { "CUTOFF", 800.00f }, { "RESONANCE", 0.55f }, { "LFO", 0.85f }, { "LFO_RATE", 4.67f }, { "LFO2_TARGET", 2.00f }, { "LFO2_DEPTH", 0.40f }, { "LFO2_RATE", 2.33f }, { "SLOPE", 1.00f }, { "OTT", 0.55f }, { "SUSTAIN", 1.00f }, { "RELEASE", 0.10f }, { "REVERB", 0.00f } }); break;   // Fold Growl
            case 55: apply({ { "SHAPE_A", 0.00f }, { "MORPH", 0.25f }, { "FM_DEEP", 0.20f }, { "FM_RATIO", 2.00f }, { "DECAY", 1.30f }, { "SUSTAIN", 0.20f }, { "RELEASE", 0.45f }, { "LFO2_TARGET", 1.00f }, { "LFO2_DEPTH", 0.30f }, { "LFO2_RATE", 4.50f }, { "CHORUS", 0.50f }, { "REVERB", 0.20f } }); break;   // Morph Keys
            case 56: apply({ { "SHAPE_A", 1.00f }, { "SUPER", 0.85f }, { "UNISON", 0.70f }, { "CUTOFF", 1500.00f }, { "FENV", 0.70f }, { "DECAY", 0.22f }, { "SUSTAIN", 0.10f }, { "RELEASE", 0.18f }, { "OTT", 0.45f }, { "DIST", 0.15f }, { "DELAY", 0.35f }, { "REVERB", 0.20f } }); break;   // Super Stab
            case 57: apply({ { "SHAPE_A", 2.00f }, { "SHAPE_B", 3.00f }, { "OSC_MIX", 0.45f }, { "MOVEMENT", 0.35f }, { "CUTOFF", 4200.00f }, { "ATTACK", 0.01f }, { "DECAY", 0.35f }, { "SUSTAIN", 0.55f }, { "RELEASE", 0.22f }, { "LFO2_TARGET", 0.00f }, { "LFO2_DEPTH", 0.08f }, { "LFO2_RATE", 4.80f }, { "CHORUS", 0.45f }, { "DELAY", 0.35f }, { "REVERB", 0.25f } }); break;   // Bounce Lead
            case 58: apply({ { "SHAPE_A", 2.00f }, { "CUTOFF", 2600.00f }, { "FENV", 0.40f }, { "DECAY", 0.22f }, { "SUSTAIN", 0.00f }, { "RELEASE", 0.25f }, { "PITCH_ENV", 0.04f }, { "DELAY", 0.45f }, { "REVERB", 0.25f } }); break;   // Game Pluck
            case 59: apply({ { "SHAPE_A", 0.00f }, { "FM_DEEP", 0.22f }, { "FM_RATIO", 4.00f }, { "OSC_C", 0.25f }, { "DETUNE", 12.00f }, { "CUTOFF", 9000.00f }, { "DECAY", 1.40f }, { "SUSTAIN", 0.00f }, { "RELEASE", 1.20f }, { "CHORUS", 0.60f }, { "DELAY", 0.40f }, { "REVERB", 0.45f } }); break;   // Dream Bells
            case 60: apply({ { "SHAPE_A", 3.00f }, { "SHAPE_B", 0.00f }, { "OSC_MIX", 0.40f }, { "MOVEMENT", 0.55f }, { "CUTOFF", 3200.00f }, { "ATTACK", 0.05f }, { "SUSTAIN", 0.85f }, { "RELEASE", 0.35f }, { "LFO2_TARGET", 0.00f }, { "LFO2_DEPTH", 0.10f }, { "LFO2_RATE", 5.20f }, { "DELAY", 0.30f }, { "REVERB", 0.35f } }); break;   // Detuned Flute
            case 61: apply({ { "SHAPE_A", 1.00f }, { "SHAPE_B", 3.00f }, { "OSC_MIX", 0.50f }, { "MOVEMENT", 0.80f }, { "SUPER", 0.30f }, { "CUTOFF", 1800.00f }, { "ATTACK", 0.50f }, { "RELEASE", 1.80f }, { "CHORUS", 0.85f }, { "DELAY", 0.25f }, { "REVERB", 0.55f } }); break;   // Space Pad
            case 62: apply({ { "SHAPE_A", 3.00f }, { "SHAPE_B", 2.00f }, { "OSC_MIX", 0.25f }, { "FM_DEEP", 0.12f }, { "FM_RATIO", 2.00f }, { "CUTOFF", 3800.00f }, { "DECAY", 0.90f }, { "SUSTAIN", 0.30f }, { "RELEASE", 0.40f }, { "LFO2_TARGET", 1.00f }, { "LFO2_DEPTH", 0.20f }, { "LFO2_RATE", 5.00f }, { "CHORUS", 0.70f }, { "DELAY", 0.20f }, { "REVERB", 0.30f } }); break;   // Candy Keys
            case 63: apply({ { "SHAPE_A", 1.00f }, { "SHAPE_B", 2.00f }, { "OSC_MIX", 0.30f }, { "CUTOFF", 5500.00f }, { "RESONANCE", 0.30f }, { "ATTACK", 0.03f }, { "SUSTAIN", 0.80f }, { "RELEASE", 0.30f }, { "LFO2_TARGET", 0.00f }, { "LFO2_DEPTH", 0.22f }, { "LFO2_RATE", 5.50f }, { "DIST", 0.15f }, { "DELAY", 0.40f }, { "REVERB", 0.30f } }); break;   // Whine Lead
            case 64: apply({ { "SHAPE_A", 0.00f }, { "SUB", 0.60f }, { "PITCH_ENV", 0.18f }, { "DRIVE", 0.40f }, { "DIST", 0.20f }, { "CUTOFF", 1800.00f }, { "DECAY", 1.60f }, { "SUSTAIN", 0.40f }, { "RELEASE", 0.25f }, { "REVERB", 0.00f } }); break;   // Bounce 808
            case 65: apply({ { "SHAPE_A", 1.00f }, { "SHAPE_B", 1.00f }, { "OSC_MIX", 0.50f }, { "MOVEMENT", 0.70f }, { "SUPER", 0.70f }, { "UNISON", 0.50f }, { "CUTOFF", 6500.00f }, { "SUSTAIN", 0.90f }, { "RELEASE", 0.12f }, { "DIST", 0.45f }, { "OTT", 0.40f }, { "REVERB", 0.12f } }); break;   // Rage Lead
            case 66: apply({ { "SHAPE_A", 1.00f }, { "SHAPE_B", 2.00f }, { "OSC_MIX", 0.40f }, { "SUPER", 0.40f }, { "CUTOFF", 1200.00f }, { "FENV", 0.65f }, { "DECAY", 0.20f }, { "SUSTAIN", 0.15f }, { "RELEASE", 0.12f }, { "DIST", 0.50f }, { "SLOPE", 1.00f }, { "OTT", 0.30f }, { "REVERB", 0.10f } }); break;   // Dark Stab
            case 67: apply({ { "SHAPE_A", 2.00f }, { "CUTOFF", 5000.00f }, { "SUSTAIN", 0.85f }, { "RELEASE", 0.08f }, { "DIST", 0.55f }, { "DIST_TYPE", 3.00f }, { "DELAY", 0.20f }, { "REVERB", 0.08f } }); break;   // Crushed Square
            case 68: apply({ { "SHAPE_A", 2.00f }, { "SHAPE_B", 1.00f }, { "OSC_MIX", 0.35f }, { "OSC_C", 0.45f }, { "DETUNE", 12.00f }, { "CUTOFF", 3200.00f }, { "SUSTAIN", 1.00f }, { "RELEASE", 0.10f }, { "DIST", 0.35f }, { "OTT", 0.35f }, { "REVERB", 0.30f } }); break;   // Vamp Organ
            case 69: apply({ { "SHAPE_A", 1.00f }, { "SUPER", 0.35f }, { "CUTOFF", 4000.00f }, { "RESONANCE", 0.55f }, { "SUSTAIN", 0.90f }, { "RELEASE", 0.25f }, { "LFO2_TARGET", 0.00f }, { "LFO2_DEPTH", 0.35f }, { "LFO2_RATE", 6.00f }, { "DIST", 0.35f }, { "DELAY", 0.30f } }); break;   // Siren Lead
            case 70: apply({ { "SHAPE_A", 0.00f }, { "FM_DEEP", 0.30f }, { "FM_RATIO", 5.00f }, { "CUTOFF", 11000.00f }, { "DECAY", 0.80f }, { "SUSTAIN", 0.00f }, { "RELEASE", 0.60f }, { "DIST", 0.20f }, { "OTT", 0.45f }, { "DELAY", 0.35f }, { "REVERB", 0.35f } }); break;   // Ice Bells
            case 71: apply({ { "SHAPE_A", 1.00f }, { "SHAPE_B", 1.00f }, { "OSC_MIX", 0.50f }, { "MOVEMENT", 0.90f }, { "SUPER", 0.60f }, { "CUTOFF", 2200.00f }, { "ATTACK", 0.20f }, { "RELEASE", 1.00f }, { "DIST", 0.30f }, { "OTT", 0.35f }, { "CHORUS", 0.50f }, { "REVERB", 0.40f } }); break;   // Hard Pad
            case 72: apply({ { "SHAPE_A", 0.00f }, { "SUB", 0.70f }, { "PITCH_ENV", 0.15f }, { "DRIVE", 0.80f }, { "DIST", 0.55f }, { "DIST_TYPE", 1.00f }, { "CUTOFF", 2500.00f }, { "DECAY", 2.00f }, { "SUSTAIN", 0.50f }, { "RELEASE", 0.20f }, { "REVERB", 0.00f } }); break;   // Blown 808
            case 73: // Glass Drop
                apply({ { "PLUCK", 0.78f }, { "FM_RATIO", 3.5f }, { "FM_DEEP", 0.18f },
                        { "SUSTAIN", 0 }, { "DECAY", 0.42f }, { "RELEASE", 0.34f },
                        { "CUTOFF", 4200 }, { "FENV", 0.32f }, { "DELAY", 0.21f }, { "REVERB", 0.29f } });
                break;
            case 74: // Bubble Keys
                apply({ { "PLUCK", 0.48f }, { "SHAPE_B", 3 }, { "OSC_MIX", 0.36f }, { "OSC_B_OCT", 1 },
                        { "FM_RATIO", 2 }, { "CUTOFF", 1450 }, { "RESONANCE", 0.32f }, { "FENV", 0.42f },
                        { "SUSTAIN", 0.16f }, { "RELEASE", 0.46f }, { "CHORUS", 0.48f } });
                break;
            case 75: // Neon Mallet
                apply({ { "PLUCK", 0.96f }, { "SHAPE_A", 3 }, { "FM_RATIO", 4.2f }, { "NOISE", 0.032f },
                        { "ATTACK", 0.001f }, { "DECAY", 0.21f }, { "SUSTAIN", 0 }, { "RELEASE", 0.12f },
                        { "CUTOFF", 1650 }, { "FENV", 0.55f }, { "DRIVE", 0.13f } });
                break;
            case 76: // Prism Pluck
                apply({ { "PLUCK", 0.56f }, { "SHAPE_A", 1 }, { "OSC_MIX", 0.22f },
                        { "OSC_C", 0.15f }, { "SHAPE_C", 0 }, { "OSC_C_SEMI", 7 }, { "UNISON", 0.48f },
                        { "CUTOFF", 720 }, { "FENV", 0.73f }, { "SLOPE", 1 }, { "SUSTAIN", 0.03f },
                        { "DECAY", 0.36f }, { "RELEASE", 0.45f }, { "DELAY", 0.28f }, { "REVERB", 0.25f } });
                break;
            case 77: // Soft Digital
                apply({ { "PLUCK", 0.19f }, { "SHAPE_B", 3 }, { "OSC_MIX", 0.28f }, { "MOVEMENT", 0.33f },
                        { "ATTACK", 0.009f }, { "DECAY", 1.24f }, { "SUSTAIN", 0.22f }, { "RELEASE", 0.78f },
                        { "FM_RATIO", 2 }, { "FM_DEEP", 0.07f }, { "CUTOFF", 2700 }, { "CHORUS", 0.31f },
                        { "REVERB", 0.34f } });
                break;
            case 78: // Arcade Drop
                apply({ { "PLUCK", 0.64f }, { "SHAPE_A", 2 }, { "OSC_MIX", 0.46f }, { "PITCH_ENV", 0.12f },
                        { "CUTOFF", 2850 }, { "FENV", 0.27f }, { "DECAY", 0.16f }, { "SUSTAIN", 0 },
                        { "RELEASE", 0.09f }, { "DIST_TYPE", 3 }, { "DIST", 0.14f }, { "DELAY", 0.17f } });
                break;
            case 79: // Crystal Bells
                apply({ { "PLUCK", 0.43f }, { "FM_RATIO", 6.98f }, { "FM_DEEP", 0.27f },
                        { "DECAY", 2.45f }, { "SUSTAIN", 0 }, { "RELEASE", 1.72f }, { "REVERB", 0.46f },
                        { "CHORUS", 0.13f }, { "DELAY", 0.18f } });
                break;
            case 80: // Candy Pluck
                apply({ { "PLUCK", 0.8f }, { "SHAPE_A", 3 }, { "SHAPE_B", 4 }, { "OSC_MIX", 0.12f },
                        { "FM_RATIO", 2 }, { "SUB", 0.19f }, { "UNISON", 0.33f }, { "CUTOFF", 1200 },
                        { "FENV", 0.64f }, { "RESONANCE", 0.24f }, { "DECAY", 0.29f }, { "SUSTAIN", 0.06f },
                        { "RELEASE", 0.26f }, { "DELAY", 0.32f }, { "REVERB", 0.19f } });
                break;
            default: break;
        }
        return;
    }

    // Older presets do not use the newer sources and effects.
    setParameter("FM_DEEP", 0.0f); setParameter("FM_RATIO", 1.0f); setParameter("NOISE", 0.0f);
    setParameter("PITCH_ENV", 0.0f); setParameter("FILTER_TYPE", 0.0f);
    setParameter("CHORUS", presetIndex == 4 || presetIndex == 5 ? 0.6f : 0.0f);
    setParameter("DELAY", presetIndex == 1 || presetIndex == 3 ? 0.2f : 0.0f);

    // Values are intentionally restrained: melody-first defaults, minimal drive/FM.
    switch (presetIndex)
    {
        case 0: // Init
            setParameter("SHAPE_A", 0.0f); setParameter("SHAPE_B", 0.0f);
            setParameter("OSC_MIX", 0.12f); setParameter("FM", 0.0f);
            setParameter("SUB", 0.0f); setParameter("DRIVE", 0.0f);
            setParameter("CUTOFF", 17000.0f); setParameter("RESONANCE", 0.05f);
            setParameter("MOVEMENT", 0.0f); setParameter("ATTACK", 0.01f);
            setParameter("DECAY", 0.4f); setParameter("SUSTAIN", 0.75f);
            setParameter("RELEASE", 0.3f); setParameter("OSC_C", 0.0f);
            setParameter("DETUNE", 0.0f); setParameter("REVERB", 0.05f);
            break;

        case 1: // Soft Pluck
            setParameter("SHAPE_A", 0.0f); setParameter("SHAPE_B", 0.0f);
            setParameter("OSC_MIX", 0.18f); setParameter("FM", 0.02f);
            setParameter("SUB", 0.03f); setParameter("DRIVE", 0.0f);
            setParameter("CUTOFF", 14500.0f); setParameter("RESONANCE", 0.08f);
            setParameter("MOVEMENT", 0.08f); setParameter("ATTACK", 0.003f);
            setParameter("DECAY", 0.55f); setParameter("SUSTAIN", 0.08f);
            setParameter("RELEASE", 0.38f); setParameter("OSC_C", 0.0f);
            setParameter("DETUNE", 0.0f); setParameter("REVERB", 0.13f);
            break;

        case 2: // Glass Keys
            setParameter("SHAPE_A", 0.0f); setParameter("SHAPE_B", 4.0f);
            setParameter("OSC_MIX", 0.24f); setParameter("FM", 0.10f);
            setParameter("SUB", 0.0f); setParameter("DRIVE", 0.0f);
            setParameter("CUTOFF", 16000.0f); setParameter("RESONANCE", 0.04f);
            setParameter("MOVEMENT", 0.12f); setParameter("ATTACK", 0.002f);
            setParameter("DECAY", 0.9f); setParameter("SUSTAIN", 0.18f);
            setParameter("RELEASE", 0.75f); setParameter("OSC_C", 0.12f);
            setParameter("DETUNE", 5.0f); setParameter("REVERB", 0.22f);
            break;

        case 3: // Warm Lead
            setParameter("SHAPE_A", 1.0f); setParameter("SHAPE_B", 0.0f);
            setParameter("OSC_MIX", 0.22f); setParameter("FM", 0.0f);
            setParameter("SUB", 0.04f); setParameter("DRIVE", 0.025f);
            setParameter("CUTOFF", 10500.0f); setParameter("RESONANCE", 0.10f);
            setParameter("MOVEMENT", 0.18f); setParameter("ATTACK", 0.025f);
            setParameter("DECAY", 0.45f); setParameter("SUSTAIN", 0.72f);
            setParameter("RELEASE", 0.28f); setParameter("OSC_C", 0.18f);
            setParameter("DETUNE", 4.0f); setParameter("REVERB", 0.12f);
            break;

        case 4: // Dream Pad
            setParameter("SHAPE_A", 0.0f); setParameter("SHAPE_B", 3.0f);
            setParameter("OSC_MIX", 0.32f); setParameter("FM", 0.025f);
            setParameter("SUB", 0.02f); setParameter("DRIVE", 0.0f);
            setParameter("CUTOFF", 8500.0f); setParameter("RESONANCE", 0.06f);
            setParameter("MOVEMENT", 0.28f); setParameter("ATTACK", 0.65f);
            setParameter("DECAY", 1.8f); setParameter("SUSTAIN", 0.78f);
            setParameter("RELEASE", 2.2f); setParameter("OSC_C", 0.25f);
            setParameter("DETUNE", 7.0f); setParameter("REVERB", 0.34f);
            break;

        case 5: // Wide Supersaw
            setParameter("SHAPE_A", 1.0f); setParameter("SHAPE_B", 1.0f);
            setParameter("OSC_MIX", 0.48f); setParameter("FM", 0.0f);
            setParameter("SUB", 0.05f); setParameter("DRIVE", 0.015f);
            setParameter("CUTOFF", 12500.0f); setParameter("RESONANCE", 0.07f);
            setParameter("MOVEMENT", 0.45f); setParameter("ATTACK", 0.025f);
            setParameter("DECAY", 0.6f); setParameter("SUSTAIN", 0.8f);
            setParameter("RELEASE", 0.45f); setParameter("OSC_C", 0.32f);
            setParameter("DETUNE", -6.0f); setParameter("REVERB", 0.18f);
            break;

        case 6: // Clean Sub
            setParameter("SHAPE_A", 0.0f); setParameter("SHAPE_B", 0.0f);
            setParameter("OSC_MIX", 0.0f); setParameter("FM", 0.0f);
            setParameter("SUB", 0.72f); setParameter("DRIVE", 0.0f);
            setParameter("CUTOFF", 900.0f); setParameter("RESONANCE", 0.02f);
            setParameter("MOVEMENT", 0.0f); setParameter("ATTACK", 0.005f);
            setParameter("DECAY", 0.35f); setParameter("SUSTAIN", 0.85f);
            setParameter("RELEASE", 0.18f); setParameter("OSC_C", 0.0f);
            setParameter("DETUNE", 0.0f); setParameter("REVERB", 0.0f);
            break;

        case 7: // Acid Bass
        case 8: // Wobble
        case 9: // Synth Brass
        {
            const bool acid = presetIndex == 7, wobble = presetIndex == 8;
            setParameter("SHAPE_A", acid ? 1.0f : wobble ? 2.0f : 1.0f);
            setParameter("SHAPE_B", wobble ? 1.0f : 2.0f);
            setParameter("OSC_MIX", acid ? 0.1f : 0.4f); setParameter("FM", 0.0f);
            setParameter("SUB", wobble ? 0.6f : acid ? 0.3f : 0.0f);
            setParameter("DRIVE", acid ? 0.35f : wobble ? 0.25f : 0.05f);
            setParameter("CUTOFF", acid ? 280.0f : wobble ? 700.0f : 900.0f);
            setParameter("RESONANCE", acid ? 0.82f : wobble ? 0.55f : 0.15f);
            setParameter("MOVEMENT", acid ? 0.0f : 0.3f);
            setParameter("ATTACK", wobble || acid ? 0.005f : 0.07f);
            setParameter("DECAY", acid ? 0.3f : 0.6f);
            setParameter("SUSTAIN", acid ? 0.4f : 0.85f);
            setParameter("RELEASE", acid ? 0.1f : 0.25f);
            setParameter("OSC_C", 0.0f); setParameter("DETUNE", 0.0f);
            setParameter("REVERB", acid ? 0.05f : 0.1f);
            break;
        }

        default:
            break;
    }

    // Movement and width: what makes the presets differ most from each other.
    float unison = 0.0f, filterEnv = 0.0f, lfo = 0.0f, lfoRate = 3.0f;
    switch (presetIndex)
    {
        case 1: filterEnv = 0.45f; setParameter("CUTOFF", 1800.0f);
                setParameter("SHAPE_A", 1.0f); break;                 // Soft Pluck
        case 3: unison = 0.25f; filterEnv = 0.15f; break;             // Warm Lead
        case 4: unison = 0.7f; lfo = 0.2f; lfoRate = 0.3f;
                setParameter("SHAPE_A", 1.0f); setParameter("CUTOFF", 3000.0f); break; // Dream Pad
        case 5: unison = 1.0f; break;                                 // Wide Supersaw
        case 7: filterEnv = 0.75f; break;                             // Acid Bass
        case 8: lfo = 0.8f; lfoRate = 4.0f; break;                    // Wobble
        case 9: unison = 0.55f; filterEnv = 0.5f; break;              // Synth Brass
        default: break;
    }
    setParameter("UNISON", unison); setParameter("FENV", filterEnv);
    setParameter("LFO", lfo); setParameter("LFO_RATE", lfoRate);
}

void LOLAudioProcessorEditor::shapePreset(int presetIndex)
{
    switch (presetIndex)
    {
        case 2:
            setParameter("FM_DEEP", 0.22f);
            setParameter("FM_RATIO", 5.0f);
            setParameter("DECAY", 1.8f);
            setParameter("SUSTAIN", 0.0f);
            setParameter("RELEASE", 1.6f);
            setParameter("CHORUS", 0.5f);
            setParameter("REVERB", 0.45f);
            break;
        case 3:
            setParameter("SHAPE_A", 2.0f);
            setParameter("SHAPE_B", 1.0f);
            setParameter("OSC_MIX", 0.5f);
            setParameter("CUTOFF", 2600.0f);
            setParameter("RESONANCE", 0.35f);
            setParameter("ATTACK", 0.04f);
            setParameter("DELAY", 0.3f);
            break;
        case 4:
            setParameter("ATTACK", 1.2f);
            setParameter("RELEASE", 3.5f);
            setParameter("CHORUS", 0.9f);
            setParameter("REVERB", 0.6f);
            setParameter("CUTOFF", 1800.0f);
            break;
        case 5:
            setParameter("CUTOFF", 15000.0f);
            setParameter("OSC_C", 0.5f);
            setParameter("DETUNE", 12.0f);
            setParameter("CHORUS", 0.5f);
            setParameter("REVERB", 0.3f);
            break;
        case 9:
            setParameter("ATTACK", 0.09f);
            setParameter("CUTOFF", 700.0f);
            setParameter("FENV", 0.75f);
            setParameter("DECAY", 0.5f);
            setParameter("DRIVE", 0.25f);
            setParameter("DETUNE", 7.0f);
            setParameter("OSC_C", 0.25f);
            break;
        case 12:
            setParameter("SHAPE_B", 3.0f);
            setParameter("OSC_MIX", 0.3f);
            setParameter("CUTOFF", 3200.0f);
            setParameter("DRIVE", 0.12f);
            setParameter("FENV", 0.3f);
            break;
        case 14:
            setParameter("UNISON", 0.0f);
            setParameter("REVERB", 0.0f);
            setParameter("DECAY", 0.12f);
            setParameter("SUSTAIN", 0.6f);
            setParameter("DELAY", 0.15f);
            setParameter("CUTOFF", 9000.0f);
            break;
        case 16:
            setParameter("SHAPE_A", 3.0f);
            setParameter("OSC_C", 0.4f);
            setParameter("DETUNE", 19.0f);
            setParameter("LFO", 0.45f);
            setParameter("LFO_RATE", 0.12f);
            break;
        case 18:
            setParameter("SHAPE_A", 2.0f);
            setParameter("OSC_C", 0.6f);
            setParameter("DETUNE", 12.0f);
            setParameter("ATTACK", 0.004f);
            setParameter("SUSTAIN", 1.0f);
            setParameter("CUTOFF", 6000.0f);
            setParameter("REVERB", 0.2f);
            break;
        case 19:
            setParameter("SHAPE_A", 0.0f);
            setParameter("FM_DEEP", 0.4f);
            setParameter("FM_RATIO", 4.0f);
            setParameter("DECAY", 0.18f);
            setParameter("RELEASE", 0.15f);
            setParameter("CUTOFF", 5000.0f);
            setParameter("REVERB", 0.1f);
            break;
        case 20:
            setParameter("SHAPE_A", 1.0f);
            setParameter("SHAPE_B", 1.0f);
            setParameter("ATTACK", 0.35f);
            setParameter("CUTOFF", 7000.0f);
            setParameter("FENV", 0.2f);
            setParameter("OSC_C", 0.4f);
            setParameter("DETUNE", -12.0f);
            break;
        case 31:
            setParameter("DELAY", 0.3f);
            setParameter("FENV", 0.35f);
            setParameter("DECAY", 0.25f);
            setParameter("SUSTAIN", 0.5f);
            setParameter("CUTOFF", 2500.0f);
            break;
        case 32:
            setParameter("SHAPE_A", 3.0f);
            setParameter("SHAPE_B", 2.0f);
            setParameter("OSC_MIX", 0.5f);
            setParameter("CHORUS", 0.8f);
            setParameter("MOVEMENT", 0.5f);
            setParameter("CUTOFF", 3000.0f);
            setParameter("ATTACK", 0.03f);
            break;
        case 34:
            setParameter("SHAPE_A", 0.0f);
            setParameter("CUTOFF", 9000.0f);
            setParameter("ATTACK", 0.12f);
            setParameter("NOISE", 0.08f);
            setParameter("LFO", 0.08f);
            setParameter("LFO_RATE", 5.5f);
            break;
        case 36:
            setParameter("SHAPE_A", 0.0f);
            setParameter("FM_RATIO", 9.0f);
            setParameter("FM_DEEP", 0.18f);
            setParameter("DECAY", 0.8f);
            setParameter("DELAY", 0.45f);
            setParameter("REVERB", 0.5f);
            break;
        case 37:
            setParameter("SHAPE_A", 0.0f);
            setParameter("FM_DEEP", 0.5f);
            setParameter("FM_RATIO", 2.5f);
            setParameter("DECAY", 0.25f);
            setParameter("RELEASE", 0.2f);
            setParameter("REVERB", 0.08f);
            setParameter("CUTOFF", 3000.0f);
            break;
        case 39:
            setParameter("CUTOFF", 450.0f);
            setParameter("RESONANCE", 0.35f);
            setParameter("DRIVE", 0.2f);
            setParameter("SUB", 0.4f);
            break;
        case 40:
            setParameter("SHAPE_A", 2.0f);
            setParameter("SHAPE_B", 1.0f);
            setParameter("OSC_MIX", 0.5f);
            setParameter("CUTOFF", 1300.0f);
            setParameter("LFO", 0.12f);
            setParameter("LFO_RATE", 4.5f);
            setParameter("NOISE", 0.06f);
            break;
        default:
            break;
    }
}

void LOLAudioProcessorEditor::generate(int type)
{
    audioProcessor.clearMutateHistory();
    batching = true;
    resetOscillators();
    audioProcessor.randomize([this](const char* id, float value) { setParameter(id, value); });
    for (auto* id : { "MORPH", "SUPER", "DIST", "DIST_TYPE", "SLOPE", "OTT",
                      "MACRO_WOBBLE", "MACRO_DIRT", "MACRO_WIDTH", "MACRO_SPACE" })
        setParameter(id, 0.0f);
    markCustom();
    auto& random = juce::Random::getSystemRandom();
    if (audioProcessor.hasSample())
    {
        setParameter("SMP_LEVEL", 0.4f + random.nextFloat() * 0.5f);
        setParameter("SMP_START", random.nextInt(3) == 0 ? random.nextFloat() * 0.5f : 0.0f);
        setParameter("SMP_REVERSE", random.nextInt(4) == 0 ? 1.0f : 0.0f);
    }
    // Every page gets new values, in moderate amounts so the result stays clean.
    // Some types and recipes below then override these with their own.
    {
        auto any = [this, &random](const char* id, float low, float high)
        { setParameter(id, low + random.nextFloat() * (high - low)); };
        any("SUPER", 0.0f, 0.5f);
        any("MORPH", 0.0f, 0.35f);
        any("DIST", 0.0f, 0.2f);
        any("OTT", 0.0f, 0.35f);
        setParameter("SLOPE", (float)random.nextInt(2));
        setParameter("DIST_TYPE", (float)random.nextInt(2));   // soft or hard
        setParameter("LFO2_TARGET", (float)(random.nextBool() ? 3 : 4));   // mix or morph
        any("LFO2_DEPTH", 0.0f, 0.3f);
        any("LFO2_RATE", 0.2f, 6.0f);
        any("MACRO_DIRT", 0.0f, 0.2f);
        any("MACRO_WIDTH", 0.0f, 0.4f);
        any("MACRO_SPACE", 0.0f, 0.3f);
        setParameter("MACRO_WOBBLE", random.nextInt(5) == 0 ? 0.2f + random.nextFloat() * 0.3f : 0.0f);
    }

    // Most "Random" sounds start from one of the styles; the rest are completely free.
    if (type == 0 && random.nextInt(3) != 0)
        type = 1 + random.nextInt(8);

    if (type == 0)
    {
        // A high-pass or band-pass with a very high cutoff can be almost silent.
        if (valueAfterBatch("FILTER_TYPE") > 0.5f)
            setParameter("CUTOFF", 300.0f + random.nextFloat() * 1700.0f);
        commitBatch();
        return;
    }

    setParameter("PLUCK", 0.0f);
    auto set = [this, &random](const char* id, float low, float high)
    { setParameter(id, low + random.nextFloat() * (high - low)); };
    auto pick = [this, &random](const char* id, int first, int count)
    { setParameter(id, (float)(first + random.nextInt(count))); };

    // Bass and Dubstep come from hand-made recipes with a little variation:
    // fully random values gave noise or very plain sounds. No noise here.
    if (type == 1 || type == 2)
    {
        struct Recipe
        {
            float shapeA, shapeB, mix, movement, sub, cutoff, resonance, fenv, drive, fold,
                  fm, ratio, lfo, lfo2Target, lfo2Depth, unison, octave, decay, sustain, pitch, filter;
        };
        // shapes: 0 sine, 1 saw, 2 square, 3 triangle, 4 bright. LFO 2: 2 fold, 3 mix.
        static const Recipe basses[] = {
            // A  B   mix   move  sub   cut     res   fenv  drv   fold  fm    rat   lfo   t  l2    uni   oct   dec   sus   pit   flt
            { 3, 0, 0.20f, 0.10f, 0.75f,  700, 0.10f, 0.20f, 0.30f, 0.15f, 0.00f, 1.0f, 0.00f, 3, 0.00f, 0.00f, 0.00f, 0.60f, 0.90f, 0.10f, 0 }, // deep 808
            { 1, 1, 0.50f, 0.90f, 0.45f,  900, 0.20f, 0.10f, 0.25f, 0.00f, 0.00f, 1.0f, 0.00f, 3, 0.00f, 0.45f, 0.00f, 0.80f, 0.85f, 0.00f, 0 }, // reese
            { 1, 2, 0.15f, 0.10f, 0.30f,  320, 0.78f, 0.85f, 0.40f, 0.00f, 0.00f, 1.0f, 0.00f, 3, 0.00f, 0.00f, 0.00f, 0.28f, 0.25f, 0.00f, 0 }, // acid
            { 0, 0, 0.10f, 0.00f, 0.50f, 2600, 0.10f, 0.45f, 0.20f, 0.00f, 0.50f, 1.0f, 0.00f, 3, 0.00f, 0.00f, 0.00f, 0.35f, 0.45f, 0.05f, 0 }, // FM slap
            { 2, 2, 0.40f, 0.35f, 0.55f,  600, 0.35f, 0.65f, 0.30f, 0.10f, 0.00f, 1.0f, 0.00f, 3, 0.00f, 0.00f, 0.00f, 0.22f, 0.10f, 0.20f, 0 }, // donk
            { 1, 2, 0.45f, 0.25f, 0.60f,  450, 0.30f, 0.50f, 0.20f, 0.00f, 0.00f, 1.0f, 0.00f, 3, 0.00f, 0.15f, 0.00f, 0.55f, 0.50f, 0.00f, 0 }, // analog
            { 1, 4, 0.45f, 0.70f, 0.45f, 1100, 0.45f, 0.20f, 0.35f, 0.30f, 0.30f, 0.5f, 0.30f, 3, 0.55f, 0.20f, 0.00f, 0.70f, 0.80f, 0.00f, 0 }, // neuro
            { 4, 1, 0.35f, 0.40f, 0.40f, 1800, 0.20f, 0.60f, 0.25f, 0.00f, 0.15f, 2.0f, 0.00f, 3, 0.00f, 0.35f, 0.30f, 0.40f, 0.35f, 0.00f, 0 }, // wide pluck bass
        };
        static const Recipe dubsteps[] = {
            { 1, 2, 0.40f, 0.30f, 0.55f,  500, 0.62f, 0.00f, 0.35f, 0.20f, 0.00f, 1.0f, 0.95f, 3, 0.00f, 0.15f, 0.00f, 0.50f, 1.00f, 0.00f, 0 }, // wobble
            { 1, 0, 0.20f, 0.20f, 0.55f,  700, 0.55f, 0.00f, 0.40f, 0.25f, 0.45f, 1.0f, 0.85f, 2, 0.35f, 0.00f, 0.00f, 0.50f, 1.00f, 0.00f, 0 }, // growl
            { 1, 2, 0.45f, 0.40f, 0.50f,  900, 0.68f, 0.00f, 0.35f, 0.20f, 0.20f, 2.0f, 0.90f, 3, 0.60f, 0.00f, 0.00f, 0.50f, 1.00f, 0.00f, 1 }, // talking
            { 0, 1, 0.30f, 0.20f, 0.50f, 1400, 0.45f, 0.00f, 0.30f, 0.15f, 0.55f, 1.0f, 0.90f, 2, 0.30f, 0.00f, 0.00f, 0.50f, 1.00f, 0.15f, 0 }, // yoi
            { 1, 4, 0.40f, 0.30f, 0.40f, 2200, 0.55f, 0.00f, 0.35f, 0.25f, 0.30f, 3.0f, 0.70f, 3, 0.50f, 0.00f, 0.50f, 0.50f, 1.00f, 0.00f, 0 }, // screech
            { 1, 1, 0.50f, 0.95f, 0.50f,  800, 0.50f, 0.00f, 0.45f, 0.35f, 0.15f, 0.5f, 0.75f, 2, 0.30f, 0.40f, 0.00f, 0.50f, 1.00f, 0.00f, 0 }, // metal reese
            { 2, 2, 0.45f, 0.20f, 0.65f,  650, 0.60f, 0.00f, 0.30f, 0.40f, 0.20f, 1.0f, 0.90f, 2, 0.40f, 0.00f, 0.00f, 0.50f, 1.00f, 0.00f, 0 }, // riddim
        };

        const int count = type == 1 ? juce::numElementsInArray(basses) : juce::numElementsInArray(dubsteps);
        // Never the same recipe twice in a row.
        static int last = -1;
        int chosen = random.nextInt(count - 1);
        if (chosen >= last && last >= 0)
            ++chosen;
        chosen = juce::jmin(chosen, count - 1);
        last = chosen;
        const Recipe& r = type == 1 ? basses[chosen] : dubsteps[chosen];

        auto vary = [&random](float value)   // zero stays zero
        { return value <= 0.0f ? 0.0f : juce::jlimit(0.0f, 1.0f, value + random.nextFloat() * 0.12f - 0.06f); };

        const float speeds[] = { 2.33f, 4.67f, 7.0f, 9.33f };   // in time with 140 BPM
        const float speed = speeds[random.nextInt(4)];

        const std::pair<const char*, float> values[] = {
            { "SHAPE_A", r.shapeA }, { "SHAPE_B", r.shapeB }, { "OSC_MIX", vary(r.mix) },
            { "MOVEMENT", vary(r.movement) }, { "SUB", vary(r.sub) },
            { "CUTOFF", r.cutoff * (0.8f + random.nextFloat() * 0.45f) },
            { "RESONANCE", vary(r.resonance) }, { "FENV", vary(r.fenv) }, { "DRIVE", vary(r.drive) },
            { "FOLD", vary(r.fold) }, { "FM", 0.0f }, { "FM_DEEP", vary(r.fm) }, { "FM_RATIO", r.ratio },
            { "LFO", vary(r.lfo) }, { "LFO_RATE", speed },
            { "LFO2_TARGET", r.lfo2Target }, { "LFO2_DEPTH", vary(r.lfo2Depth) },
            { "LFO2_RATE", speed * (random.nextBool() ? 0.5f : 1.0f) },
            { "UNISON", vary(r.unison) }, { "OSC_C", vary(r.octave) }, { "DETUNE", 12.0f },
            { "ATTACK", 0.003f }, { "DECAY", r.decay }, { "SUSTAIN", r.sustain }, { "RELEASE", 0.12f },
            { "PITCH_ENV", r.pitch }, { "FILTER_TYPE", r.filter }, { "NOISE", 0.0f },
            { "CHORUS", 0.0f }, { "DELAY", 0.0f }, { "REVERB", 0.03f } };

        for (const auto& [id, value] : values)
            setParameter(id, value);
        setParameter("SLOPE", 1.0f);
        setParameter("OTT", type == 2 ? 0.55f : 0.25f);
        setParameter("DIST", type == 2 ? 0.25f : 0.1f);
        setParameter("DIST_TYPE", type == 2 && random.nextInt(3) == 0 ? 2.0f : 0.0f);
        commitBatch();
        return;
    }

    // Start from a clean, safe base, then give each type its own character.
    for (auto* id : { "NOISE", "PITCH_ENV", "FILTER_TYPE", "FM_DEEP", "FOLD", "LFO", "OSC_C",
                      "UNISON", "CHORUS", "DELAY", "FENV", "DRIVE" })
        setParameter(id, 0.0f);

    switch (type)
    {
        case 3: // Lead
            pick("SHAPE_A", 1, 2); set("CUTOFF", 3000.0f, 12000.0f); set("UNISON", 0.0f, 0.7f);
            set("DRIVE", 0.0f, 0.3f); set("ATTACK", 0.003f, 0.05f); set("SUSTAIN", 0.6f, 0.95f);
            set("RELEASE", 0.1f, 0.4f); set("DELAY", 0.1f, 0.4f);
            break;
        case 4: // Pad
            set("CUTOFF", 900.0f, 7000.0f); set("UNISON", 0.4f, 1.0f); set("ATTACK", 0.4f, 1.5f);
            set("SUSTAIN", 0.7f, 0.95f); set("RELEASE", 1.5f, 4.0f); set("CHORUS", 0.3f, 1.0f);
            set("REVERB", 0.3f, 0.6f);
            break;
        case 5: // Pluck
            set("PLUCK", 0.28f, 0.95f); set("ATTACK", 0.001f, 0.006f);
            set("FM_RATIO", 1.0f, 5.0f); set("NOISE", 0.0f, 0.045f);
            set("CUTOFF", 400.0f, 1800.0f); set("FENV", 0.45f, 0.8f); set("DECAY", 0.2f, 0.7f);
            set("SUSTAIN", 0.0f, 0.1f); set("RELEASE", 0.15f, 0.5f); set("DELAY", 0.0f, 0.35f);
            break;
        case 6: // Keys
            set("CUTOFF", 4000.0f, 14000.0f); set("FM_DEEP", 0.1f, 0.35f); pick("FM_RATIO", 1, 4);
            set("DECAY", 0.6f, 1.8f); set("SUSTAIN", 0.1f, 0.4f); set("RELEASE", 0.25f, 0.9f);
            set("CHORUS", 0.0f, 0.7f);
            break;
        case 8: // Synth: bright, wide, polyphonic
            setParameter("SHAPE_A", 1.0f); set("CUTOFF", 3500.0f, 10000.0f); set("UNISON", 0.55f, 0.95f);
            set("ATTACK", 0.004f, 0.03f); set("DECAY", 0.4f, 1.2f); set("SUSTAIN", 0.6f, 0.85f);
            set("RELEASE", 0.25f, 0.7f); set("CHORUS", 0.2f, 0.6f); set("DELAY", 0.1f, 0.35f);
            set("REVERB", 0.12f, 0.35f);
            break;
        case 7: // FX
            set("NOISE", 0.0f, 0.6f); set("FM_DEEP", 0.3f, 0.9f); set("FM_RATIO", 0.5f, 14.0f);
            pick("FILTER_TYPE", 0, 3); set("CUTOFF", 600.0f, 6000.0f); set("LFO", 0.4f, 1.0f);
            set("LFO_RATE", 0.1f, 12.0f); set("PITCH_ENV", 0.0f, 0.8f); set("DELAY", 0.2f, 0.6f);
            set("REVERB", 0.2f, 0.6f);
            break;
    }

    // Each type has several styles, so two results of one type can differ a lot.
    const int style = random.nextInt(6);
    switch (type)
    {
        case 3: // Lead: classic, chip, supersaw, FM
            if (style == 1) { setParameter("SHAPE_A", 2.0f); setParameter("UNISON", 0.0f); set("MOVEMENT", 0.4f, 0.8f); }
            if (style == 2) { setParameter("SHAPE_A", 1.0f); set("UNISON", 0.75f, 1.0f); set("CHORUS", 0.3f, 0.8f); }
            if (style == 3) { set("FM_DEEP", 0.2f, 0.6f); pick("FM_RATIO", 2, 5); set("PITCH_ENV", 0.0f, 0.15f); }
            break;
        case 4: // Pad: warm, airy, moving, shimmer
            pick("SHAPE_A", 0, 5);
            if (style == 1) { set("NOISE", 0.08f, 0.22f); set("CUTOFF", 5000.0f, 11000.0f); }
            if (style == 2) { set("LFO", 0.2f, 0.5f); set("LFO_RATE", 0.1f, 0.8f); set("RESONANCE", 0.2f, 0.55f); }
            if (style == 3) { set("OSC_C", 0.35f, 0.7f); setParameter("DETUNE", random.nextBool() ? 12.0f : 19.0f); set("DELAY", 0.2f, 0.45f); }
            break;
        case 5: // Pluck: filter, mallet, zap, echo
            pick("SHAPE_A", 1, 4);
            if (style == 1) { set("FM_DEEP", 0.2f, 0.55f); pick("FM_RATIO", 2, 6); set("CUTOFF", 3000.0f, 9000.0f); }
            if (style == 2) { set("PITCH_ENV", 0.15f, 0.5f); set("DECAY", 0.1f, 0.35f); }
            if (style == 3) { set("DELAY", 0.3f, 0.6f); set("REVERB", 0.25f, 0.5f); set("UNISON", 0.3f, 0.8f); }
            break;
        case 6: // Keys: electric piano, organ, bell, lo-fi
            if (style == 1) { setParameter("FM_DEEP", 0.0f); setParameter("SHAPE_A", 0.0f); set("SUB", 0.3f, 0.6f); set("SUSTAIN", 0.8f, 1.0f); }
            if (style == 2) { setParameter("FM_RATIO", random.nextBool() ? 3.5f : 7.0f); set("DECAY", 1.8f, 3.0f); set("RELEASE", 1.0f, 2.5f); set("REVERB", 0.25f, 0.5f); }
            if (style == 3) { set("CUTOFF", 1200.0f, 3000.0f); set("NOISE", 0.02f, 0.08f); set("DRIVE", 0.1f, 0.3f); }
            break;
        case 8: // Synth: brass, 80s poly, trance stab, screamer (others: supersaw)
            if (style == 1) { set("CUTOFF", 500.0f, 1200.0f); set("FENV", 0.5f, 0.75f); set("ATTACK", 0.04f, 0.12f); setParameter("DELAY", 0.0f); }
            if (style == 2) { setParameter("SHAPE_A", 2.0f); setParameter("SHAPE_B", 1.0f); set("OSC_MIX", 0.35f, 0.55f); set("MOVEMENT", 0.5f, 0.85f); set("CHORUS", 0.6f, 0.95f); }
            if (style == 3) { set("CUTOFF", 800.0f, 2000.0f); set("FENV", 0.55f, 0.8f); set("DECAY", 0.2f, 0.4f); set("SUSTAIN", 0.1f, 0.3f); set("DELAY", 0.3f, 0.5f); }
            if (style == 4) { set("RESONANCE", 0.45f, 0.7f); set("DRIVE", 0.2f, 0.45f); set("FOLD", 0.15f, 0.4f); set("CUTOFF", 1800.0f, 4500.0f); set("UNISON", 0.2f, 0.45f); }
            if (style == 5) { set("OSC_C", 0.35f, 0.6f); setParameter("DETUNE", 12.0f); set("REVERB", 0.3f, 0.5f); }
            break;
        default:
            break;
    }

    // Styles 4 and 5: two more characters for every type.
    auto lfo2 = [this, &set](int target, float depthLow, float depthHigh, float rateLow, float rateHigh)
    {
        setParameter("LFO2_TARGET", (float)target);   // 0 pitch, 1 volume, 2 fold, 3 mix
        set("LFO2_DEPTH", depthLow, depthHigh);
        set("LFO2_RATE", rateLow, rateHigh);
    };
    const bool four = style == 4, five = style == 5;
    switch (type)
    {
        case 3: // Lead: vocal vibrato, fifths
            if (four) { pick("SHAPE_A", 2, 3); lfo2(0, 0.1f, 0.25f, 4.5f, 6.5f); set("CUTOFF", 2000.0f, 5000.0f); }
            if (five) { set("OSC_C", 0.4f, 0.65f); setParameter("DETUNE", 7.0f); }
            break;
        case 4: // Pad: evolving, glass
            if (four) { lfo2(3, 0.5f, 1.0f, 0.1f, 0.6f); set("MOVEMENT", 0.4f, 0.8f); }
            if (five) { setParameter("SHAPE_A", 0.0f); set("FM_DEEP", 0.15f, 0.4f); setParameter("FM_RATIO", 3.5f); set("CUTOFF", 6000.0f, 12000.0f); }
            break;
        case 5: // Pluck: hollow, wooden
            if (four) { setParameter("FILTER_TYPE", 1.0f); set("CUTOFF", 700.0f, 2500.0f); set("RESONANCE", 0.3f, 0.6f); }
            if (five) { setParameter("SHAPE_A", 3.0f); set("FOLD", 0.2f, 0.5f); set("DECAY", 0.08f, 0.25f); set("CUTOFF", 1500.0f, 4000.0f); }
            break;
        case 6: // Keys: tremolo, clav
            if (four) { lfo2(1, 0.3f, 0.65f, 3.5f, 6.5f); }
            if (five) { setParameter("SHAPE_A", 2.0f); setParameter("FM_DEEP", 0.0f); set("FENV", 0.4f, 0.7f); set("DECAY", 0.25f, 0.6f); }
            break;
        case 7: // FX: siren, stutter
            if (four) { lfo2(0, 0.8f, 1.0f, 0.2f, 3.0f); set("SUSTAIN", 0.7f, 1.0f); }
            if (five) { lfo2(1, 0.8f, 1.0f, 6.0f, 12.0f); set("SUSTAIN", 0.7f, 1.0f); }
            break;
        default:
            break;
    }

    // The bigger engine features, where they suit the type.
    if (type == 3 || type == 8)          // Lead, Synth
    {
        set("SUPER", 0.35f, 0.8f);
        set("OTT", 0.2f, 0.4f);
    }
    else if (type == 4)                  // Pad
    {
        set("SUPER", 0.2f, 0.5f);
        set("MORPH", 0.0f, 0.5f);
    }
    else if (type == 7)                  // FX
        set("MORPH", 0.2f, 1.0f);

    commitBatch();
}


void LOLAudioProcessorEditor::drawWaveform(juce::Graphics& g)
{
    const juce::Graphics::ScopedSaveState saved(g);
    if (page == 2)
        g.addTransform(juce::AffineTransform::scale(0.54f, 1.0f).translated(13.0f, 0.0f));
    const juce::Rectangle<float> screen(28.0f, 126.0f, 1044.0f, 180.0f);
    juce::Path frame;
    frame.addRoundedRectangle(screen, 22.0f);
    g.reduceClipRegion(frame);

    g.setColour(juce::Colour(0xff07101d));
    g.fillRect(screen);

    // Silk lines: one bright line and many faint ones, all following the real output.
    const juce::Colour mint(0xff31dfff), sky(0xffa04fff);
    juce::ColourGradient silk(mint.withAlpha(0.0f), 50.0f, 0.0f, sky.withAlpha(0.0f), 1050.0f, 0.0f, false);
    silk.addColour(0.25, mint);
    silk.addColour(0.75, sky);

    constexpr int count = 9, points = 160;
    const float height = 40.0f + 26.0f * glow;   // louder sound, taller lines

    for (int line = 0; line < count; ++line)
    {
        const float k = (float)line / (float)(count - 1);
        const bool front = line == count - 1;
        juce::Path path;
        std::array<juce::Point<float>, points> frontPoints {};

        for (int i = 0; i < points; ++i)
        {
            const float t = (float)i / (float)(points - 1);
            // Zero at both ends, so the lines meet and fade there.
            const float envelope = std::pow(juce::jmax(0.0f, std::sin(juce::MathConstants<float>::pi * t)), 1.5f);
            // Smoothed output; each line looks at it slightly further along.
            const int at = i + (count - 1 - line) * 4;
            const float audio = 0.25f * shownLine[(size_t)juce::jmin(points - 1, juce::jmax(0, at - 1))]
                              + 0.50f * shownLine[(size_t)juce::jmin(points - 1, at)]
                              + 0.25f * shownLine[(size_t)juce::jmin(points - 1, at + 1)];
            const float drift = std::sin(t * 9.0f - idlePhase + k * 2.4f) * 0.30f
                              + std::sin(t * 22.0f + idlePhase * 0.7f - k * 4.0f) * 0.12f;
            const float y = 216.0f - height * envelope * (0.35f + 0.65f * k) * (0.75f * audio + drift);
            const float x = 50.0f + 1000.0f * t;

            if (i == 0) path.startNewSubPath(x, y);
            else        path.lineTo(x, y);
            if (front) frontPoints[(size_t)i] = { x, y };
        }

        auto gradient = silk;
        gradient.multiplyOpacity(front ? 1.0f : 0.12f + 0.55f * k);
        g.setGradientFill(gradient);
        g.strokePath(path, juce::PathStrokeType(front ? 2.2f : 0.9f, juce::PathStrokeType::curved,
                                                juce::PathStrokeType::rounded));
        if (front)
        {
            g.setFont(juce::Font(juce::FontOptions("Consolas", 9.0f, juce::Font::bold)));
            for (int i = 4; i < points - 2; i += 7)
            {
                const auto p = frontPoints[(size_t)i];
                g.setColour((i % 3 == 0 ? magenta : cyan).withAlpha(0.94f));
                g.drawText(((i / 7 + tick) & 1) ? "1" : "0",
                           juce::Rectangle<float>(p.x - 4.0f, p.y - 7.0f, 9.0f, 14.0f),
                           juce::Justification::centred);
            }
        }
    }
}


void LOLAudioProcessorEditor::drawBackdrop(juce::Graphics& g)
{
    g.fillAll(page_);

    // Sound has its own 16:9 panel artwork. The controls are still live JUCE
    // components drawn above this image; the artwork is only their backdrop.
    if (page == 0)
    {
        const float scale = (float)getWidth() / 1672.0f;
        g.addTransform(juce::AffineTransform::scale(scale));
        const auto picture = juce::ImageCache::getFromMemory(BinaryData::sound_bg_png, BinaryData::sound_bg_pngSize);
        if (picture.isValid())
            g.drawImage(picture, juce::Rectangle<float>(0.0f, 0.0f, 1672.0f, 941.0f));
        else
        {
            g.fillAll(page_);
            g.setColour(violet.withAlpha(0.7f));
            g.drawRoundedRectangle(8.0f, 8.0f, 1656.0f, 925.0f, 20.0f, 2.0f);
        }
        return;
    }

    g.addTransform(juce::AffineTransform::scale(uiScale));
    if (page == 4)
    {
        const juce::Colour glowColour(0xff965cff);
        for (auto c : { juce::Point<float>(60.0f, 120.0f), { 1060.0f, 90.0f }, { 850.0f, 690.0f } })
        {
            g.setGradientFill(juce::ColourGradient(glowColour.withAlpha(0.45f), c.x, c.y,
                                                  glowColour.withAlpha(0.0f), c.x + 280.0f, c.y, true));
            g.fillEllipse(c.x - 280.0f, c.y - 280.0f, 560.0f, 560.0f);
        }
        g.setColour(glowColour.withAlpha(0.09f));
        g.setFont(juce::Font(juce::FontOptions(64.0f, juce::Font::bold | juce::Font::italic)));
        for (int dx = -3; dx <= 3; dx += 3)
            for (int dy = -3; dy <= 3; dy += 3)
                g.drawText("LOL", 10 + dx, 6 + dy, 190, 66, juce::Justification::centred);
    }

    // Compact binary wordmark on the secondary pages as well.
    drawBinaryLogo(g, 28.0f, 12.0f, 0.78f);
    if (page != 4)
    {
        g.setColour(cyan);
        g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
        g.drawText("TYPE", 958, 26, 48, 22, juce::Justification::centredLeft);
    }

    auto panel = [&g](int x, int y, int w, int h, const char* title)
    {
        const juce::Rectangle<float> area((float)x, (float)y, (float)w, (float)h);
        premiumPanel(g, area, 12.0f);
        g.setColour(ink);
        g.setFont(juce::Font(juce::FontOptions(17.0f, juce::Font::bold)));
        g.drawText(juce::String::fromUTF8(title), x + 16, y + 10, w - 32, 22,
                   juce::Justification::centredLeft);
    };

    panel(28, 564, 1044, 120, "");
    if (page != 4 && page != 0)
    {
        g.setColour(cyan);
        g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
        g.drawText("MACROS  /  01  10  01", 44, 567, 180, 16, juce::Justification::centredLeft);
    }

    if (page == 1)
    {
        panel(28, 322, 330, 226, "01  /  FILTER LFO");
        panel(376, 322, 312, 226, "02  /  LFO 2");
        panel(706, 322, 366, 226, "03  /  MODULATION");
    }
    else if (page == 3)
    {
        panel(28, 322, 330, 226, "01  /  OSC SHAPE");
        panel(376, 322, 330, 226, "02  /  DRIVE");
        panel(724, 322, 348, 226, "03  /  DYNAMICS");
    }
    else
    {
        panel(606, 126, 466, 180, "");
        panel(28, 322, 348, 226, "01  /  SATURATION");
        panel(390, 322, 316, 226, "02  /  HARMONICS");
        panel(724, 322, 348, 226, "03  /  OSC MIX");
    }
}
void LOLAudioProcessorEditor::drawPowerPictures(juce::Graphics& g)
{
    auto value = [this](const char* id)
    { return audioProcessor.parameters.getRawParameterValue(id)->load(); };
    const juce::PathStrokeType line(4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    // Morph: the oscillator's wave, walking sine, triangle, saw, square, bright.
    const int shape = (int)value("SHAPE_A");
    const int start = shape == 0 ? 0 : shape == 3 ? 1 : shape == 1 ? 2 : shape == 2 ? 3 : 4;
    const float position = value("MORPH") * 4.0f;
    const int step = juce::jmin(3, (int)position);
    const float mix = position - (float)step;
    auto sample = [](int wave, float phase)
    {
        const float sine = std::sin(juce::MathConstants<float>::twoPi * phase);
        if (wave == 0) return sine;
        if (wave == 1) return 2.0f / juce::MathConstants<float>::pi * std::asin(sine);
        if (wave == 2) return 2.0f * phase - 1.0f;
        if (wave == 3) return sine >= 0.0f ? 0.8f : -0.8f;
        return 0.6f * (2.0f * phase - 1.0f) + 0.4f * std::sin(juce::MathConstants<float>::twoPi * 3.0f * phase);
    };

    juce::Path wave;
    for (int x = 0; x <= 290; x += 2)
    {
        const float phase = std::fmod((float)x / 97.0f, 1.0f);
        const float from = sample((start + step) % 5, phase), to = sample((start + step + 1) % 5, phase);
        const float y = 392.0f - 22.0f * (from + (to - from) * mix);
        if (x == 0) wave.startNewSubPath(48.0f, y);
        else        wave.lineTo(48.0f + (float)x, y);
    }
    g.setColour(blue);
    g.strokePath(wave, line);
    g.setFont(juce::Font(juce::FontOptions("Consolas", 9.0f, juce::Font::bold)));
    for (int x = 8; x <= 282; x += 14)
    {
        const float phase = std::fmod((float)x / 97.0f, 1.0f);
        const float from = sample((start + step) % 5, phase), to = sample((start + step + 1) % 5, phase);
        const float y = 392.0f - 22.0f * (from + (to - from) * mix);
        g.setColour((x % 3 == 0 ? magenta : cyan).withAlpha(0.95f));
        g.drawText(((x / 14) & 1) ? "1" : "0", juce::Rectangle<float>(44.0f + (float)x, y - 7.0f, 10.0f, 14.0f),
                   juce::Justification::centred);
    }

    // Distortion: how input (left to right) turns into output (bottom to top).
    const float dist = value("DIST");
    const int type = (int)value("DIST_TYPE");
    juce::Path curve;
    for (int i = 0; i <= 80; ++i)
    {
        const float in = (float)i / 40.0f - 1.0f;
        const float driven = in * (1.0f + dist * 12.0f);
        float wet = std::tanh(driven);
        if (type == 1)      wet = juce::jlimit(-1.0f, 1.0f, driven) * 0.8f;
        else if (type == 2) wet = std::sin(driven);
        else if (type == 3)
        {
            const float steps = std::pow(2.0f, 6.0f - 4.5f * dist);
            wet = std::round(in * steps) / steps * (1.0f + dist * 2.0f);
        }
        const float out = in + juce::jmin(1.0f, dist * 10.0f) * (wet / (1.0f + dist) - in);
        const float x = 411.0f + (float)i * 3.25f, y = 394.0f - 28.0f * juce::jlimit(-1.0f, 1.0f, out);
        if (i == 0) curve.startNewSubPath(x, y);
        else        curve.lineTo(x, y);
    }
    g.setColour(pink);
    g.strokePath(curve, line);
    g.setFont(juce::Font(juce::FontOptions("Consolas", 8.5f, juce::Font::bold)));
    for (int i = 3; i < 80; i += 5)
    {
        const float in = (float)i / 40.0f - 1.0f;
        const float driven = in * (1.0f + dist * 12.0f);
        float wet = std::tanh(driven);
        if (type == 1)      wet = juce::jlimit(-1.0f, 1.0f, driven) * 0.8f;
        else if (type == 2) wet = std::sin(driven);
        else if (type == 3)
        {
            const float steps = std::pow(2.0f, 6.0f - 4.5f * dist);
            wet = std::round(in * steps) / steps * (1.0f + dist * 2.0f);
        }
        const float out = in + juce::jmin(1.0f, dist * 10.0f) * (wet / (1.0f + dist) - in);
        const float x = 411.0f + (float)i * 3.25f, y = 394.0f - 28.0f * juce::jlimit(-1.0f, 1.0f, out);
        g.setColour((i % 3 == 0 ? magenta : cyan).withAlpha(0.96f));
        g.drawText((i & 1) ? "1" : "0", juce::Rectangle<float>(x - 4.0f, y - 7.0f, 9.0f, 14.0f),
                   juce::Justification::centred);
    }

    // OTT: level of the low, mid and high bands.
    const char* names[] = { "Low", "Mid", "High" };
    const juce::Colour colours[] = { blue, violet, pink };
    g.setFont(juce::Font(juce::FontOptions(13.0f, juce::Font::bold)));
    for (int b = 0; b < 3; ++b)
    {
        const float y = 374.0f + (float)b * 18.0f;
        g.setColour(muted);
        g.drawText(names[b], 748, (int)y - 4, 44, 18, juce::Justification::centredLeft);
        const float level = audioProcessor.ottMeter[(size_t)b].load(std::memory_order_relaxed);
        const int activeDigits = juce::roundToInt(juce::jlimit(0.0f, 1.0f, level) * 12.0f);
        g.setFont(juce::Font(juce::FontOptions("Consolas", 9.5f, juce::Font::bold)));
        for (int digit = 0; digit < 12; ++digit)
        {
            const auto cell = juce::Rectangle<float>(800.0f + (float)digit * 20.0f, y - 2.0f, 17.0f, 14.0f);
            const bool active = digit < activeDigits;
            g.setColour(active ? colours[b].withAlpha(0.98f) : track.withAlpha(0.9f));
            g.drawText(active ? ((digit + b) & 1 ? "1" : "0") : "0", cell, juce::Justification::centred);
        }
    }
}

void LOLAudioProcessorEditor::paintSound(juce::Graphics& g)
{
    g.addTransform(juce::AffineTransform::scale((float)getWidth() / 1672.0f));
    auto text = [&g](const juce::String& words, float cx, float cy, float size)
    {
        g.setColour(juce::Colour(0xffe8f6ff));
        g.setFont(juce::Font(juce::FontOptions(size)));
        g.drawText(words, juce::Rectangle<float>(cx - 90.0f, cy - 16.0f, 180.0f, 32.0f), juce::Justification::centred);
    };
    text(audioProcessor.isLocked("PLUCK") ? "PLUCK  [L]" : "PLUCK", 409.0f, 228.0f, 21.0f);
    text(juce::String(juce::roundToInt(pluckSlider.getValue() * 100.0)) + "%", 879.0f, 228.0f, 21.0f);
    text("<", 1350.0f, 228.0f, 22.0f);
    text(">", 1586.0f, 228.0f, 22.0f);
    const char* types[] = { "All", "Bass", "Dubstep", "Lead", "Pad", "Pluck", "Keys", "FX", "Synth" };
    text(types[juce::jlimit(0, 8, generateType)], 1581.0f, 64.0f, 24.0f);

    const float fx[] = { 660, 748, 834, 918, 1007 }, fw[] = { 73, 74, 72, 76, 96 };
    const char* filters[] = { "Low", "Band", "High", "Notch", "Formant" };
    const int active = juce::roundToInt(audioProcessor.parameters.getRawParameterValue("FILTER_TYPE")->load());
    for (int i = 0; i < 5; ++i)
    {
        const juce::Rectangle<float> r(fx[i], 489.0f, fw[i], 36.0f);
        if (i == active)
        {
            g.setColour(cyan.withAlpha(0.24f));
            g.fillRoundedRectangle(r.expanded(4.0f), 13.0f);
            g.setGradientFill(juce::ColourGradient(magenta.withAlpha(0.90f), 0.0f, r.getY(), cyan.withAlpha(0.75f), 0.0f, r.getBottom(), false));
            g.fillRoundedRectangle(r, 10.0f);
            g.setColour(juce::Colour(0xff55dcff));
            g.drawRoundedRectangle(r, 10.0f, 2.0f);
        }
        text(filters[i], r.getCentreX() - 3.0f, r.getCentreY(), 20.0f);
        g.setColour(cyan.withAlpha(0.82f));
        g.setFont(juce::Font(juce::FontOptions("Consolas", 7.5f, juce::Font::bold)));
        const char* const binaryCodes[] = { "00", "01", "10", "11", "00" };
        g.drawText(binaryCodes[i],  juce::Rectangle<float>(r.getRight() - 18.0f, r.getY() + 2.0f, 16.0f, 12.0f), juce::Justification::centred);
    }
    for (auto& k : knobs)
        if (k->page == 0)
        {
            const float cx = (float)k->slider.getBounds().getCentreX() * 1672.0f / 1100.0f;
            text(juce::String(k->slider.getValue() * 100.0, 1) + "%", cx, 661.0f, 22.0f);
        }
    const float mx[] = { 317, 655, 1008, 1366 };
    for (int i = 0; i < 4; ++i)
        text(juce::String(macros[(size_t)i].getValue() * 100.0, 1) + "%", mx[i], 877.0f, 22.0f);
    const char* ids[] = { "ATTACK", "DECAY", "SUSTAIN", "RELEASE" };
    const float ax[] = { 1210, 1329, 1456, 1569 };
    for (int i = 0; i < 4; ++i)
    {
        const float v = audioProcessor.parameters.getRawParameterValue(ids[i])->load();
        text(i == 2 ? juce::String(juce::roundToInt(v * 100.0f)) + " %" : juce::String(juce::roundToInt(v * 1000.0f)) + " ms",
             ax[i], 665.0f, 21.0f);
    }
}

void LOLAudioProcessorEditor::paint(juce::Graphics& g)
{
    const float pixels = g.getInternalContext().getPhysicalPixelScaleFactor();
    const int width = juce::roundToInt((float)getWidth() * pixels);
    const int height = juce::roundToInt((float)getHeight() * pixels);

    if (backdrop.getWidth() != width || backdrop.getHeight() != height || backdropPage != page)
    {
        backdrop = juce::Image(juce::Image::RGB, juce::jmax(1, width), juce::jmax(1, height), true);
        juce::Graphics cached(backdrop);
        cached.addTransform(juce::AffineTransform::scale(pixels));
        drawBackdrop(cached);
        backdropPage = page;
    }
    g.drawImage(backdrop, getLocalBounds().toFloat());
    if (page == 0)
    {
        {
            const juce::Graphics::ScopedSaveState binaryState(g);
            g.addTransform(juce::AffineTransform::scale((float)getWidth() / 1672.0f));
            drawBinarySoundOverlay(g, tick);
        }
        paintSound(g);
        return;
    }

    if (page != 4)
    {
        const juce::Graphics::ScopedSaveState binaryState(g);
        g.addTransform(juce::AffineTransform::scale(uiScale));
        drawBinaryRain(g, { 8.0f, 98.0f, 1084.0f, 76.0f }, tick, 0.12f, 32, 18);
        drawBinaryRain(g, { 28.0f, 322.0f, 1044.0f, 226.0f }, tick + 9, 0.10f, 30, 20);
        drawBinaryRain(g, { 24.0f, 560.0f, 1052.0f, 128.0f }, tick + 19, 0.09f, 38, 22);
    }

    g.addTransform(juce::AffineTransform::scale(uiScale));
    if (page != 0 && page != 4)
    {
        drawWaveform(g);
        const char* titles[] = { "", "MOTION  /  MODULATION", "FX  /  EFFECTS", "POWER  /  TONE" };
        g.setColour(juce::Colour(0xff5bdfff));
        g.setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::bold)));
        g.drawText(titles[page], 48, 132, 320, 22, juce::Justification::centredLeft);
        g.setColour(juce::Colour(0xff965cff).withAlpha(0.7f));
        g.fillRoundedRectangle(48.0f, 157.0f, 54.0f, 2.0f, 1.0f);
    }
    else if (page == 0)
    {
        auto box = [&g](juce::Rectangle<float> r, const juce::String& text)
        {
            g.setColour(juce::Colour(0xff0f0e16));
            g.fillRoundedRectangle(r, 7.0f);
            g.setColour(ink);
            g.setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::bold)));
            g.drawText(text, r, juce::Justification::centred);
        };
        const char* ids[] = { "ATTACK", "DECAY", "SUSTAIN", "RELEASE" };
        const char* letters[] = { "A", "D", "S", "R" };
        for (int i = 0; i < 4; ++i)
        {
            const float v = audioProcessor.parameters.getRawParameterValue(ids[i])->load();
            const float x = 620.0f + (float)i * 112.0f;
            box({ x + 28.0f, 514.0f, 70.0f, 28.0f }, i == 2 ? juce::String(juce::roundToInt(v * 100.0f)) + " %"
                                                          : juce::String(juce::roundToInt(v * 1000.0f)) + " ms");
            g.setColour(muted);
            g.drawText(letters[i], juce::Rectangle<float>(x, 514.0f, 24.0f, 28.0f), juce::Justification::centred);
        }
        g.setColour(ink);
        g.drawText("MACROS", 44, 578, 80, 20, juce::Justification::centredLeft);
    }
    for (int i = 0; i < 4 && page != 4; ++i)
    {
        const juce::Rectangle<float> r(248.0f + (float)i * 232.0f, 626.0f, 68.0f, 28.0f);
        g.setColour(juce::Colour(0xff0f0e16));
        g.fillRoundedRectangle(r, 7.0f);
        g.setColour(ink);
        g.setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::bold)));
        g.drawText(juce::String(macros[(size_t)i].getValue(), 2), r, juce::Justification::centred);
    }
    if (page == 3)
        drawPowerPictures(g);

    if (page == 1)
    {
        juce::Path sine;
        const float cycles = 1.0f + audioProcessor.effectiveLfoRate.load() * 0.5f;
        for (int x = 0; x <= 286; ++x)
        {
            const float y = 388.0f - 22.0f * std::sin(juce::MathConstants<float>::twoPi
                                                      * (cycles * (float)x / 286.0f + lfoPhase));
            if (x == 0) sine.startNewSubPath(50.0f, y);
            else        sine.lineTo(50.0f + (float)x, y);
        }
        g.setGradientFill(brand(50.0f, 336.0f));
        g.strokePath(sine, juce::PathStrokeType(5.5f));
        g.setFont(juce::Font(juce::FontOptions("Consolas", 9.0f, juce::Font::bold)));
        for (int i = 4; i < 156; i += 8)
        {
            const float x = 72.0f + (float)i * 1528.0f / 159.0f;
            const float y = 326.0f - shownLine[(size_t)i] * 95.0f;
            g.setColour((i % 3 == 0 ? magenta : cyan).withAlpha(0.95f));
            g.drawText(((i / 8 + tick) & 1) ? "1" : "0",
                       juce::Rectangle<float>(x - 4.0f, y - 7.0f, 9.0f, 14.0f), juce::Justification::centred);
        }
    }
}

void LOLAudioProcessorEditor::resized()
{
    uiScale = (float)getWidth() / 1100.0f;
    audioProcessor.parameters.state.setProperty("uiScale", uiScale, nullptr);
    for (auto* child : getChildren())
        if (child != saveWindow.get() && dynamic_cast<juce::ResizableCornerComponent*>(child) == nullptr)
            child->setTransform(juce::AffineTransform::scale(uiScale));
    repaint();

    previousButton.setBounds(251, 18, 40, 38);
    presetBox.setBounds(299, 18, 230, 38);
    nextButton.setBounds(537, 18, 40, 38);
    saveButton.setBounds(587, 18, 70, 38);
    for (int i = 0; i < 5; ++i)
        filterButtons[(size_t)i].setBounds(132 + i * 68, 365, 62, 30);
    for (int i = 0; i < 5; ++i)
        tabs[(size_t)i].setBounds(236 + i * 163, 76, 162, 42);
    undoButton.setBounds(665, 18, 72, 38);
    mutateButton.setBounds(745, 18, 80, 38);
    loadButton.setBounds(100, 390, 180, 42);
    sampleName.setBounds(50, 440, 280, 24);
    reverseButton.setBounds(880, 410, 120, 36);
    loopButton.setBounds(880, 460, 120, 36);
    syncButton.setBounds(258, 332, 90, 28);
    lfo2Target.setBounds(447, 370, 170, 30);
    arpMode.setBounds(730, 138, 130, 30);
    arpRate.setBounds(866, 138, 86, 30);
    arpOctaves.setBounds(958, 138, 96, 30);
    distType.setBounds(545, 468, 130, 30);
    slope.setBounds(910, 468, 130, 30);
    generateButton.setBounds(833, 18, 118, 38);
    typeButton.setBounds(1006, 18, 80, 38);
    timbreGraph.setBounds(474, 168, 584, 164);
    filterGraph.setBounds(40, 404, 548, 140);
    randomFilterButton.setBounds(496, 365, 90, 30);
    envelopeGraph.setBounds(624, 392, 436, 114);
    for (int i = 0; i < 4; ++i)
    {
        macroLabels[(size_t)i].setBounds(244 + i * 232, 598, 90, 22);
    }
    showPage(page);
}


// Preset browser. IDs are the same as those in the existing preset selector.
LOLAudioProcessorEditor::Browser::Browser(LOLAudioProcessorEditor& e)
    : editor(e), list("Preset library", this)
{
    search.setTextToShowWhenEmpty("Search presets...", muted);
    search.onTextChange = [this] { rebuild(); };
    search.setIndents(12, 0);
    search.setJustification(juce::Justification::centredLeft);
    search.setColour(juce::TextEditor::outlineColourId, track);
    search.setColour(juce::TextEditor::focusedOutlineColourId, violet);
    list.setRowHeight(46);
    list.getVerticalScrollBar().setColour(juce::ScrollBar::thumbColourId, juce::Colour(0xff8953ff));
    list.setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    list.setMultipleSelectionEnabled(false);
    favorite.setButtonText("Favorite");
    favoritesOnly.setButtonText(juce::String::fromUTF8("\xe2\x98\x85"));
    favoritesOnly.setClickingTogglesState(true);
    random.setButtonText("Random");
    save.setButtonText("Save");
    remove.setButtonText("Delete");
    favorite.onClick = [this] { toggleFavorite(); };
    favoritesOnly.onClick = [this] { onlyFavorites = favoritesOnly.getToggleState(); rebuild(); };
    random.onClick = [this]
    {
        if (!ids.empty()) list.selectRow(juce::Random::getSystemRandom().nextInt((int)ids.size()));
    };
    save.onClick = [this] { editor.savePreset(); };
    remove.onClick = [this] { deleteSelected(); };
    int icon = 9;
    for (auto* b : { &favorite, &random, &save, &remove })
    {
        b->getProperties().set("purple", true);
        b->getProperties().set("icon", icon);
        icon = icon == 9 ? 14 : icon == 14 ? 15 : 18;
    }
    background = juce::ImageCache::getFromMemory(BinaryData::presets_bg_png, BinaryData::presets_bg_pngSize);
    addAndMakeVisible(search);
    addAndMakeVisible(list);
    list.setRowHeight(63);
    search.setFont(juce::Font(juce::FontOptions(23.0f)));
    search.setColour(juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
    search.setColour(juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    search.setColour(juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
    rebuild();
}

void LOLAudioProcessorEditor::Browser::rebuild()
{
    rebuilding = true;
    const int old = editor.presetBox.getSelectedId();
    ids.clear(); names.clear();
    const auto query = search.getText().trim();
    const auto favs = juce::StringArray::fromTokens(
        editor.audioProcessor.parameters.state.getProperty("favoritePresets", "").toString(), ";", "");
    for (int i = 0; i < editor.presetBox.getNumItems(); ++i)
    {
        const int id = editor.presetBox.getItemId(i);
        const auto name = editor.presetBox.getItemText(i);
        if (id <= 0 || !name.containsIgnoreCase(query) || !isInCategory(id, currentCategory)) continue;
        if (onlyFavorites && !favs.contains(juce::String(id))) continue;
        ids.push_back(id); names.add(name);
    }
    selected = -1;
    list.updateContent();
    list.deselectAllRows();
    for (int i = 0; i < (int)ids.size(); ++i)
        if (ids[(size_t)i] == old || (old < 0 && ids[(size_t)i] == editor.presetBox.getSelectedId()))
        { list.selectRow(i); selected = ids[(size_t)i]; break; }
    rebuilding = false;
    updateDetails();
}

namespace
{
const char* const categoryNames[] = { "All categories", "Digital Plucks", "Rage", "Bounce", "New",
                                      "Bass", "Lead", "Keys & Pluck", "Pad", "FX", "My Sounds" };
constexpr int categoryCount = (int)std::size(categoryNames);
static_assert(std::size(categories) + 2 == std::size(categoryNames));
juce::Rectangle<float> categoryRow(int i)
{
    return { 40.0f, 362.0f + 46.5f * (float)i, 350.0f, 46.0f };
}

void drawStar(juce::Graphics& g, float x, float y, bool filled)
{
    juce::Path star;
    star.addStar({ x, y }, 5, 6.5f, 14.0f);
    g.setColour(filled ? juce::Colours::white : muted);
    if (filled) g.fillPath(star);
    else        g.strokePath(star, juce::PathStrokeType(1.3f));
}
}

bool LOLAudioProcessorEditor::Browser::isInCategory(int id, int cat) const
{
    if (cat == 0) return true;
    if (cat == categoryCount - 1) return id >= 1000;
    if (cat < 1 || cat >= categoryCount || id >= 1000) return false;
    const auto& group = categories[cat - 1].presets;
    return std::find(group.begin(), group.end(), id - 1) != group.end();
}

juce::StringArray LOLAudioProcessorEditor::Browser::favourites() const
{
    return juce::StringArray::fromTokens(
        editor.audioProcessor.parameters.state.getProperty("favoritePresets", "").toString(), ";", "");
}

void LOLAudioProcessorEditor::Browser::mouseUp(const juce::MouseEvent& e)
{
    auto hit = [&e](int x0, int y0, int x1, int y1)
    { return juce::Rectangle<int>::leftTopRightBottom(x0, y0, x1, y1).contains(e.getPosition()); };

    for (int i = 0; i < categoryCount; ++i)
        if (categoryRow(i).contains(e.position)) { currentCategory = i; rebuild(); return; }

    const int tabX[] = { 335, 571, 825, 1062 };
    for (int i = 0; i < 4; ++i)
        if (hit(tabX[i], 185, tabX[i] + 235, 256)) { editor.showPage(i); return; }

    if      (hit(447, 77, 526, 141))    editor.previousButton.onClick();
    else if (hit(527, 77, 822, 141))    editor.presetBox.showPopup();
    else if (hit(823, 77, 892, 141))    editor.nextButton.onClick();
    else if (hit(911, 77, 1090, 141))   editor.generate(editor.generateType);
    else if (hit(1108, 77, 1262, 141))  editor.mutateButton.onLeft();
    else if (hit(1281, 77, 1356, 141))  editor.savePreset();
    else if (hit(1393, 77, 1466, 141))  editor.undoButton.onClick();
    else if (hit(1575, 75, 1640, 141))  editor.typeButton.onClick();
    else if (hit(940, 799, 1101, 863))  toggleFavorite();
    else if (hit(1120, 799, 1286, 863)) random.onClick();
    else if (hit(1306, 799, 1455, 863)) editor.savePreset();
    else if (hit(1474, 799, 1625, 863)) deleteSelected();
}

void LOLAudioProcessorEditor::Browser::listBoxItemClicked(int row, const juce::MouseEvent& e)
{
    if (e.x > list.getVisibleRowWidth() - 66 && row >= 0 && row < (int)ids.size())
    {
        selected = ids[(size_t)row];
        toggleFavorite();
    }
}

void LOLAudioProcessorEditor::Browser::paintListBoxItem(int row, juce::Graphics& g, int w, int height, bool selectedRow)
{
    if (row < 0 || row >= (int)ids.size()) return;
    const juce::Rectangle<float> r(2.0f, 2.0f, (float)w - 4.0f, (float)height - 4.0f);
    if (selectedRow)
    {
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff15375b), 0.0f, 0.0f,
                                              violet.withAlpha(0.75f), (float)w, 0.0f, false));
        g.fillRoundedRectangle(r, 9.0f);
        g.setColour(juce::Colour(0xff4adfff));
        g.drawRoundedRectangle(r.reduced(0.5f), 9.0f, 1.6f);
    }
    else
    {
        g.setColour(soft);
        g.drawHorizontalLine(height - 1, 10.0f, (float)w - 10.0f);
    }
    g.setFont(juce::Font(juce::FontOptions("Consolas", 13.0f, juce::Font::bold)));
    g.setColour(selectedRow ? cyan : violet.withAlpha(0.88f));
    g.drawText((row & 1) ? "0101" : "1010", 18, 0, 60, height, juce::Justification::centred);
    g.setColour(magenta.withAlpha(0.75f));
    g.drawText((row & 1) ? "01" : "10", 65, 0, 20, height, juce::Justification::centred);
    g.setColour(ink);
    g.setFont(juce::Font(juce::FontOptions(23.0f)));
    g.drawText(names[row], 90, 0, w - 160, height, juce::Justification::centredLeft);
    drawStar(g, (float)w - 34.0f, (float)height * 0.5f, favourites().contains(juce::String(ids[(size_t)row])));
}

void LOLAudioProcessorEditor::Browser::selectedRowsChanged(int row)
{
    if (rebuilding || row < 0 || row >= (int)ids.size()) return;
    selected = ids[(size_t)row];
    editor.presetBox.setSelectedId(selected, juce::dontSendNotification);
    editor.selectPreset();
    updateDetails();
}

void LOLAudioProcessorEditor::Browser::updateDetails()
{
    const int row = list.getSelectedRow();
    detail = row >= 0 && row < names.size() ? names[row] : "Select a preset";
    favorite.setEnabled(selected > 0);
    favorite.setToggleState(favourites().contains(juce::String(selected)), juce::dontSendNotification);
    remove.setEnabled(selected >= 1000);
    if (selected <= 0) peaks.clear();
    else if (selected != previewedId || peaks.empty()) renderWave();
    previewedId = selected;
    repaint();
}

void LOLAudioProcessorEditor::Browser::renderWave()
{
    peaks = renderPeaks(editor.audioProcessor);
}

void LOLAudioProcessorEditor::Browser::toggleFavorite()
{
    if (selected <= 0) return;
    auto favs = juce::StringArray::fromTokens(
        editor.audioProcessor.parameters.state.getProperty("favoritePresets", "").toString(), ";", "");
    const auto id = juce::String(selected);
    if (favs.contains(id)) favs.removeString(id); else favs.add(id);
    editor.audioProcessor.parameters.state.setProperty("favoritePresets", favs.joinIntoString(";"), nullptr);
    rebuild();
}

void LOLAudioProcessorEditor::Browser::deleteSelected()
{
    const int index = selected - 1000;
    if (index < 0 || index >= editor.userPresets.size()) return;
    const auto file = editor.userPresets[index];
    juce::Component::SafePointer<Browser> safe(this);
    juce::AlertWindow::showOkCancelBox(juce::MessageBoxIconType::WarningIcon, "Delete preset?",
        file.getFileNameWithoutExtension(), "Delete", "Cancel", this,
        juce::ModalCallbackFunction::create([safe, file](int result)
        {
            if (safe == nullptr || result != 1) return;
            if (file.deleteFile())
            {
                safe->editor.markCustom();
                safe->editor.refreshPresets();
                safe->selected = -1;
                safe->rebuild();
            }
        }));
}

void LOLAudioProcessorEditor::Browser::resized()
{
    search.setBounds(96, 296, 288, 46);
    list.setBounds(430, 300, 438, 567);
}

void LOLAudioProcessorEditor::Browser::paint(juce::Graphics& g)
{
    g.drawImageAt(background, 0, 0);
    drawBinaryRain(g, { 428.0f, 286.0f, 450.0f, 585.0f }, editor.tick + 13, 0.07f, 32, 22);
    drawBinaryRain(g, { 922.0f, 286.0f, 710.0f, 585.0f }, editor.tick + 27, 0.07f, 34, 22);
    drawBinaryLogo(g, 78.0f, 31.0f);
    // Cover the fixed category list on the artwork before drawing live rows.
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff180f25), 36.0f, 358.0f,
                                          juce::Colour(0xff0f0b1c), 393.0f, 875.0f, false));
    g.fillRect(34, 358, 363, 517);

    // Glass: a soft light from above, a slanted reflection and a bright top edge.
    auto glass = [&g](int x, int y, int w, int h, float corner)
    {
        const juce::Rectangle<float> r((float)x, (float)y, (float)w, (float)h);
        const juce::Graphics::ScopedSaveState saved(g);
        juce::Path shape;
        shape.addRoundedRectangle(r, corner);
        g.reduceClipRegion(shape);

        g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.09f), 0.0f, r.getY(),
                                              juce::Colours::white.withAlpha(0.0f), 0.0f,
                                              r.getY() + juce::jmin(130.0f, r.getHeight() * 0.6f), false));
        g.fillRect(r);

        juce::Path shine;
        shine.addQuadrilateral(r.getX() + r.getWidth() * 0.50f, r.getY(), r.getX() + r.getWidth() * 0.78f, r.getY(),
                               r.getX() + r.getWidth() * 0.38f, r.getBottom(), r.getX() + r.getWidth() * 0.10f, r.getBottom());
        g.setColour(juce::Colours::white.withAlpha(0.025f));
        g.fillPath(shine);

        juce::ColourGradient edge(juce::Colours::white.withAlpha(0.0f), r.getX(), 0.0f,
                                  juce::Colours::white.withAlpha(0.0f), r.getRight(), 0.0f, false);
        edge.addColour(0.5, juce::Colour(0xff6edfff).withAlpha(0.55f));
        g.setGradientFill(edge);
        g.fillRect(r.getX(), r.getY() + 1.0f, r.getWidth(), 1.5f);
    };
    glass(32, 283, 366, 597, 18.0f);
    glass(426, 284, 454, 596, 18.0f);
    glass(919, 284, 719, 596, 18.0f);
    for (auto t : { juce::Point<int>(335, 231), { 571, 248 }, { 825, 230 }, { 1062, 250 } }) glass(t.x, 186, t.y, 69, 16.0f);
    glass(1325, 185, 315, 69, 16.0f);
    for (auto r : { juce::Rectangle<int>(447, 77, 445, 64), { 911, 77, 179, 64 }, { 1108, 77, 154, 64 },
                    { 1281, 77, 75, 64 }, { 1393, 77, 73, 64 }, { 940, 799, 161, 64 }, { 1120, 799, 166, 64 },
                    { 1306, 799, 149, 64 }, { 1474, 799, 151, 64 } })
        glass(r.getX(), r.getY(), r.getWidth(), r.getHeight(), 14.0f);

    // Raised look: a shadow under each control, a lit top and a dark lower side.
    auto raise = [&g](juce::Rectangle<int> area, float corner)
    {
        const auto r = area.toFloat();
        juce::Path shape;
        shape.addRoundedRectangle(r, corner);
        {
            const juce::Graphics::ScopedSaveState saved(g);
            juce::Path outside;
            outside.addRectangle(r.expanded(40.0f));
            outside.addPath(shape);
            outside.setUsingNonZeroWinding(false);
            g.reduceClipRegion(outside);
            juce::DropShadow(juce::Colours::black.withAlpha(0.9f), 16, { 0, 10 }).drawForPath(g, shape);
        }
        const juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(shape);
        juce::ColourGradient shade(juce::Colours::white.withAlpha(0.16f), 0.0f, r.getY(),
                                   juce::Colours::black.withAlpha(0.35f), 0.0f, r.getBottom(), false);
        shade.addColour(0.35, juce::Colours::white.withAlpha(0.0f));
        shade.addColour(0.7, juce::Colours::black.withAlpha(0.0f));
        g.setGradientFill(shade);
        g.fillRect(r);
        // Side wall below the face.
        juce::Path wall(shape);
        wall.addRoundedRectangle(r.translated(0.0f, -6.0f), corner);
        wall.setUsingNonZeroWinding(false);
        g.reduceClipRegion(0, (int)r.getCentreY(), 1672, (int)r.getHeight());
        g.setColour(juce::Colour(0xff254f93).withAlpha(0.85f));
        g.fillPath(wall);
    };

    g.setFont(juce::Font(juce::FontOptions(22.0f)));
    for (int i = 0; i < categoryCount; ++i)
    {
        const auto r = categoryRow(i);
        if (i == currentCategory)
        {
            g.setColour(juce::Colour(0xff9258ff).withAlpha(0.38f));
            g.fillRoundedRectangle(r, 10.0f);
        }
        g.setColour(i == currentCategory ? cyan : violet);
        g.drawText(juce::String(i).paddedLeft('0', 2), r.withTrimmedLeft(16.0f), juce::Justification::centredLeft);
        g.setColour(ink);
        g.drawText(categoryNames[i], r.withTrimmedLeft(68.0f).withTrimmedRight(65.0f), juce::Justification::centredLeft);
        int count = 0;
        for (int n = 0; n < editor.presetBox.getNumItems(); ++n)
        {
            const int id = editor.presetBox.getItemId(n);
            count += id > 0 && isInCategory(id, i) ? 1 : 0;
        }
        g.setColour(juce::Colour(0xffb9a6f5));
        g.drawText(juce::String(count), r.withTrimmedRight(20.0f), juce::Justification::centredRight);
    }

    g.setColour(juce::Colour(0xffe8f6ff));
    g.drawText(editor.presetBox.getText(), 532, 82, 250, 54, juce::Justification::centred);
    g.setFont(juce::Font(juce::FontOptions(36.0f, juce::Font::bold)));
    g.drawFittedText(detail, 953, 308, 660, 52, juce::Justification::centredLeft, 1);
    int cat = 0;
    for (int i = 1; i < categoryCount && cat == 0 && selected > 0; ++i)
        if (isInCategory(selected, i)) cat = i;
    if (cat > 0)
    {
        const char* about[] = { "Velocity-sensitive plucks, mallets and bells.",
            "Hard, aggressive sound for rage beats.", "Springy sound that drives a bouncy groove.",
            "A fresh sound from the newest set.", "Low end with weight and movement.", "A sound that carries the melody.",
            "Short, playable tone for chords and riffs.", "Soft, long sound to fill the space.",
            "Effects and textures for transitions.", "Your own saved sound." };
        g.setColour(juce::Colour(0xff9abfe6));
        g.setFont(juce::Font(juce::FontOptions(23.0f)));
        g.drawText(about[cat - 1], 953, 374, 660, 30, juce::Justification::centredLeft);
        auto value = [this](const char* id) { return editor.audioProcessor.parameters.getRawParameterValue(id)->load(); };
        juce::StringArray tags { categoryNames[cat] };
        if (value("UNISON") > 0.3f) tags.add("Wide");
        if (value("SUB") > 0.3f)    tags.add("Sub");
        if (value("FM") > 0.2f || value("FM_DEEP") > 0.1f)     tags.add("FM");
        if (value("CUTOFF") > 6500.0f) tags.add("Bright");
        if (value("ATTACK") > 0.2f) tags.add("Slow");
        tags.add("Electronic");
        float x = 953.0f;
        g.setFont(juce::Font(juce::FontOptions(19.0f)));
        for (const auto& t : tags)
        {
            const float w = 34.0f + (float)t.length() * 10.5f;
            if (x + w > 1625.0f) break;
            g.setColour(juce::Colour(0xff3d2a7a));
            g.drawRoundedRectangle(x, 456.0f, w, 40.0f, 20.0f, 1.3f);
            g.setColour(ink);
            g.drawText(t, juce::Rectangle<float>(x, 456.0f, w, 40.0f), juce::Justification::centred);
            x += w + 14.0f;
        }
    }

    // The whole sound of one note: attack on the left, tail on the right.
    const juce::Rectangle<float> screen(940.0f, 530.0f, 685.0f, 229.0f);
    juce::Path wave;
    constexpr int points = 100;
    for (int i = 0; i < points && ! peaks.empty(); ++i)
    {
        const size_t from = (size_t)i * peaks.size() / points, to = (size_t)(i + 1) * peaks.size() / points;
        float low = 0.0f, high = 0.0f;
        for (size_t n = from; n < to; ++n)
        {
            low = juce::jmin(low, peaks[n].getStart());
            high = juce::jmax(high, peaks[n].getEnd());
        }
        const float x = screen.getX() + 8.0f + (float)i * (screen.getWidth() - 16.0f) / (float)(points - 1);
        const float y = screen.getCentreY() - (i % 2 == 0 ? high : low) * 104.0f;
        if (i == 0) wave.startNewSubPath(x, y);
        else        wave.lineTo(x, y);
    }
    const std::pair<float, float> layers[] = { { 12.0f, 0.10f }, { 6.0f, 0.25f }, { 2.4f, 1.0f } };
    for (const auto& layer : layers)
    {
        g.setColour(juce::Colour(0xff9b45ff).withAlpha(layer.second));
        g.strokePath(wave, juce::PathStrokeType(layer.first, juce::PathStrokeType::curved,
                                                juce::PathStrokeType::rounded));
    }
}
