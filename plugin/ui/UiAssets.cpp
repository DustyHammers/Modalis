#include "UiAssets.h"

#include <BinaryData.h>

#include <cmath>
#include <cstring>

namespace tympanis::ui
{

namespace
{
const char* resource (const char* originalFilename, int& size)
{
    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
        if (juce::String (BinaryData::originalFilenames[i]) == originalFilename)
            return BinaryData::getNamedResource (BinaryData::namedResourceList[i], size);
    size = 0;
    return nullptr;
}

juce::Image image (const char* name)
{
    int size = 0;
    const char* data = resource (name, size);
    return data != nullptr ? juce::ImageCache::getFromMemory (data, size) : juce::Image();
}

// Cap height of a TrueType/OpenType font in em units (OS/2 sCapHeight / head unitsPerEm),
// or 0 if the tables are missing.
float capHeightInEm (const char* data, int size)
{
    const auto* d = reinterpret_cast<const unsigned char*> (data);
    auto u16 = [d] (int o) { return (int) ((d[o] << 8) | d[o + 1]); };
    auto u32 = [d] (int o) { return ((juce::uint32) d[o] << 24) | ((juce::uint32) d[o + 1] << 16) | ((juce::uint32) d[o + 2] << 8) | d[o + 3]; };
    if (size < 12)
        return 0.0f;
    const int numTables = u16 (4);
    int head = -1, os2 = -1;
    for (int i = 0; i < numTables && 12 + 16 * i + 16 <= size; ++i)
    {
        const int rec = 12 + 16 * i;
        const auto off = (int) u32 (rec + 8);
        if (std::memcmp (d + rec, "head", 4) == 0) head = off;
        if (std::memcmp (d + rec, "OS/2", 4) == 0) os2 = off;
    }
    if (head < 0 || os2 < 0 || head + 20 > size || os2 + 90 > size || u16 (os2) < 2)
        return 0.0f;
    const int upem = u16 (head + 18);
    const int cap = (int) (juce::int16) u16 (os2 + 88);
    return upem > 0 && cap > 0 ? (float) cap / (float) upem : 0.0f;
}

// unitsPerEm / (hhea ascender - descender) of a TrueType/OpenType font, or 0 if the tables
// are missing.
float emPerHeightFromHhea (const char* data, int size)
{
    const auto* d = reinterpret_cast<const unsigned char*> (data);
    auto u16 = [d] (int o) { return (int) ((d[o] << 8) | d[o + 1]); };
    auto u32 = [d] (int o) { return ((juce::uint32) d[o] << 24) | ((juce::uint32) d[o + 1] << 16) | ((juce::uint32) d[o + 2] << 8) | d[o + 3]; };
    if (size < 12)
        return 0.0f;
    const int numTables = u16 (4);
    int head = -1, hhea = -1;
    for (int i = 0; i < numTables && 12 + 16 * i + 16 <= size; ++i)
    {
        const int rec = 12 + 16 * i;
        const auto off = (int) u32 (rec + 8);
        if (std::memcmp (d + rec, "head", 4) == 0) head = off;
        if (std::memcmp (d + rec, "hhea", 4) == 0) hhea = off;
    }
    if (head < 0 || hhea < 0 || head + 20 > size || hhea + 8 > size)
        return 0.0f;
    const int upem = u16 (head + 18);
    const int ascender = (int) (juce::int16) u16 (hhea + 4), descender = (int) (juce::int16) u16 (hhea + 6);
    return upem > 0 && ascender - descender > 0 ? (float) upem / (float) (ascender - descender) : 0.0f;
}

juce::GlyphArrangement arrange (const juce::Font& font, const juce::String& text)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText (font, text, 0.0f, 0.0f);
    return ga;
}
} // namespace

Assets::Assets()
{
    background = image ("MODALIS_Background.png");

    // Jost (OFL; Kris, 2026-12-31): Regular for every label, Light for the header's titles. Both files are
    // scaled so their capitals are Carlito's height at the same em size (tools/ui/make_fonts.py): every size
    // in the editor was measured with Carlito, and the layout is kept.
    int size = 0;
    // the typeface in `file`, and its em size per unit of height: the ink height of "H" against its cap height
    const auto load = [] (const char* data, int bytes, juce::Typeface::Ptr& face, float& emPer) {
        if (data == nullptr)
            return;
        face = juce::Typeface::createSystemTypefaceFor (data, (size_t) bytes);
        if (face == nullptr)
            return;
        const float cap = capHeightInEm (data, bytes);
        juce::Font probe (face);
        probe.setHeight (100.0f);
        const float ink = inkBounds (probe, "H").getHeight();
        if (cap > 0.0f && ink > 0.0f)
            emPer = ink / (100.0f * cap);
    };
    const char* fontData = resource ("Jost-Regular.ttf", size);
    load (fontData, size, typeface, emPerHeight);
    typefaceData = fontData;
    typefaceDataSize = fontData != nullptr ? size : 0;
    const char* titleData = resource ("Jost-Light.ttf", size);
    load (titleData, size, titleTypeface, titleEmPerHeight);

    if (const char* logoData = resource ("PinyonScript-Regular.ttf", size))
    {
        logoTypeface = juce::Typeface::createSystemTypefaceFor (logoData, (size_t) size);
        if (const float e = emPerHeightFromHhea (logoData, size); e > 0.0f)
            logoEmPerHeight = e;
    }
}

// Sizes are em sizes in design units (Kris's measurements with Carlito, for Cymbalis; the Jost files keep its
// capitals' height).
juce::Font Assets::font (float sizePx, float spacingPx) const
{
    juce::Font f = typeface != nullptr ? juce::Font (typeface) : juce::Font (sizePx);
    f.setHeight (sizePx / emPerHeight);
    if (std::abs (spacingPx) > 1.0e-6f)
        f.setExtraKerningFactor (spacingPx / f.getHeight());
    return f;
}

juce::Font Assets::titleFont (float sizePx) const
{
    juce::Font f = titleTypeface != nullptr ? juce::Font (titleTypeface) : font (sizePx);
    if (titleTypeface != nullptr)
        f.setHeight (sizePx / titleEmPerHeight);
    return f;
}

juce::Font Assets::logoFont (float sizePx) const
{
    juce::Font f = logoTypeface != nullptr ? juce::Font (logoTypeface) : juce::Font (sizePx);
    f.setHeight (sizePx / logoEmPerHeight);
    return f;
}

juce::Rectangle<float> inkBounds (const juce::Font& font, const juce::String& text)
{
    juce::Path p;
    arrange (font, text).createPath (p);
    return p.getBounds();
}

void drawInkText (juce::Graphics& g, const juce::Font& font, const juce::String& text, juce::Point<float> inkTopLeft,
                  juce::Colour colour)
{
    juce::Path p;
    arrange (font, text).createPath (p);
    const auto b = p.getBounds();
    g.setColour (colour);
    g.fillPath (p, juce::AffineTransform::translation (inkTopLeft.x - b.getX(), inkTopLeft.y - b.getY()));
}

void drawInkTextCentred (juce::Graphics& g, const juce::Font& font, const juce::String& text,
                         juce::Point<float> centre, juce::Colour colour)
{
    juce::Path p;
    arrange (font, text).createPath (p);
    const auto b = p.getBounds();
    g.setColour (colour);
    g.fillPath (p, juce::AffineTransform::translation (centre.x - b.getCentreX(), centre.y - b.getCentreY()));
}

juce::String noteName (int note)
{
    if (note < 0 || note > 127)
        return {};
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (names[note % 12]) + juce::String (note / 12 - 2);
}

} // namespace tympanis::ui
