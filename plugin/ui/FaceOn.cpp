#include "FaceOn.h"

#include "DrumModel.h"
#include "WireRaster.h"

#include <algorithm>
#include <cmath>

namespace tympanis::ui
{

FaceOnImage drawFaceOn (int drum, float headRadius, float pixelsPerUnit, bool woodHoops, bool calf, const wire::LugTurns& lugTurns)
{
    FaceOnImage out;
    out.drum = drum;
    out.headRadius = headRadius;
    out.pixelsPerUnit = pixelsPerUnit;
    out.woodHoops = woodHoops;
    out.calf = calf;
    out.lugTurns = lugTurns;
    auto fr = wire::faceOnDrum (drum, { 0.0f, 0.0f }, headRadius, woodHoops, calf);
    wire::setLugTurns (fr.spec, lugTurns);
    const auto dr = wire::drawDrum (fr.spec, fr.cam);
    // its bounds with room for the widest line's edge, whole pixels
    const float pad = 3.0f;
    const float x0 = std::floor ((dr.x0 - pad) * pixelsPerUnit) / pixelsPerUnit, y0 = std::floor ((dr.y0 - pad) * pixelsPerUnit) / pixelsPerUnit;
    const int w = std::max (1, (int) std::ceil ((dr.x1 + pad - x0) * pixelsPerUnit));
    const int h = std::max (1, (int) std::ceil ((dr.y1 + pad - y0) * pixelsPerUnit));
    // antialiased as the DRUM page's drum: at least about 2.5 pixels a design unit, at most 4 times
    const int ss = std::clamp ((int) std::ceil (2.5f / std::max (pixelsPerUnit, 0.05f)), 1, 4);
    wire::Canvas fine, canvas;
    fine.reset (w * ss, h * ss, x0, y0, pixelsPerUnit * (float) ss);
    canvas.reset (w, h, x0, y0, pixelsPerUnit);
    std::vector<float> mask ((size_t) fine.width() * (size_t) fine.height(), 0.0f);
    fine.draw (dr.segments, false);
    fine.fillMask (dr.bodyHull, mask);
    fine.draw (dr.segments, true, mask.data());
    if (dr.headVisible)
    {
        std::vector<wire::Segment> segs;
        std::vector<wire::HeadMesh::Flash> flashes;
        dr.head.draw (nullptr, 0, segs, flashes);
        fine.draw (segs, false);
    }
    canvas.maxDownsampled (fine, 0, 0, w, h, ss);
    // its light as alpha, premultiplied: over the dark page it shows as the wireframe's lines do
    out.image = juce::Image (juce::Image::ARGB, w, h, true);
    {
        juce::Image::BitmapData bd (out.image, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const float* p = canvas.pixel (x, y);
                const auto r = (juce::uint8) std::clamp (p[0], 0.0f, 255.0f), g = (juce::uint8) std::clamp (p[1], 0.0f, 255.0f),
                           b = (juce::uint8) std::clamp (p[2], 0.0f, 255.0f);
                auto* px = reinterpret_cast<juce::PixelARGB*> (bd.getPixelPointer (x, y));
                px->setARGB (std::max ({ r, g, b }), r, g, b);
            }
    }
    out.area = { x0, y0, (float) w / pixelsPerUnit, (float) h / pixelsPerUnit };
    return out;
}

} // namespace tympanis::ui
