#include "WireView.h"

#include <atomic>

#include <algorithm>
#include <cmath>

namespace
{
// A drum head's spokes kept at least this many device pixels apart (Kris, 2026-12-11: where the 48
// spokes met at the centre they made a dark knot): toward the centre every other one stops, as often
// as needed (wire::HeadMesh::minGap)
constexpr double kHeadMinGapPx = 2.0;
// and its rings as far apart where they are closest (across a head seen at an angle), as the KIT page's
// cymbals keep theirs (1.2 and 1.8 tried: moire left at 1.2)
constexpr double kHeadMinRingGapPx = 2.0;
}

namespace tympanis::ui
{

namespace
{
// The DRUM page's drum: its bounds at most 560 x 520, centred on 787, 400 (Tom 3 as the approved
// mockup: 520 high). The tuning view's small drum: 230 x 218 on 174.5, 762, under the left column's
// buttons and centred on its drum box (Kris, 2026-12-06; 199.5, 729 before, 600 until 2026-11-27).
constexpr wire::Pt kDrumCentre { 787.0f, 400.0f }, kSmallCentre { 174.5f, 762.0f };
constexpr double kDrumMaxW = 560, kDrumMaxH = 520, kSmallMaxW = 230, kSmallMaxH = 218;

bool insideConvex (const std::vector<wire::Pt>& poly, juce::Point<float> p)
{
    if (poly.size() < 3)
        return false;
    int sign = 0;
    for (size_t i = 0; i < poly.size(); ++i)
    {
        const auto a = poly[i], b = poly[(i + 1) % poly.size()];
        const double c = (double) (b.x - a.x) * (p.y - a.y) - (double) (b.y - a.y) * (p.x - a.x);
        const int s = c > 0 ? 1 : (c < 0 ? -1 : 0);
        if (s == 0)
            continue;
        if (sign == 0)
            sign = s;
        else if (s != sign)
            return false;
    }
    return true;
}

inline std::uint8_t clip8 (float v) noexcept
{
    return v >= 254.5f ? (std::uint8_t) 255 : (v > 0.0f ? (std::uint8_t) (v + 0.5f) : (std::uint8_t) 0);
}
} // namespace

WireView::WireView (const Assets& a, Mode m) : assets (a), mode (m), designArea (area (m))
{
    // not opaque: where the drawing is only background, the frame is transparent and the editor's
    // own background shows (see setPixel in WireView.cpp)
    setOpaque (false);
    setInterceptsMouseClicks (mode == Mode::kit, false);
}

WireView::WireView (const Assets& a, juce::Rectangle<int> areaIn) : assets (a), mode (Mode::small), designArea (areaIn), placed (true)
{
    setOpaque (false);
    setInterceptsMouseClicks (false, false);
}

WireView::~WireView()
{
    stopTimer();
}

juce::Rectangle<int> WireView::area (Mode m)
{
    switch (m)
    {
        case Mode::drum: return { 400, 40, 780, 710 };  // inside the right column's divider and above the bottom row's
        case Mode::small: return { 14, 637, 320, 250 }; // the tuning view's left column, under its buttons, centred on the drum box (Kris, 2026-12-06)
        case Mode::kit: break;
    }
    // the kit and its cymbals (2026-12-09: up to just below the tabs, which stay over it and take their
    // clicks; 80, 300, 1440, 630 before the cymbals), above the logo (ink from y 935)
    return { 80, 160, 1440, 770 };
}

void WireView::setFinish (wire::Finish f)
{
    if (f == finish)
        return;
    finish = f;
    needsBuild = true;
    repaint();
}

void WireView::setDrum (int d, bool hl)
{
    if (d == shownDrum && (mode != Mode::kit || hl == highlight))
        return;
    const bool sameDrum = d == shownDrum;
    shownDrum = d;
    highlight = hl;
    if (mode == Mode::kit)
    {
        // only the selection's highlight changes
        if (! needsBuild && frame.isValid())
            applySelection();
        return;
    }
    if (sameDrum)
        return;
    numHits = 0; // another drum: the last one's hits go
    needsBuild = true;
    repaint();
}

void WireView::setDepths (const std::array<double, wire::kDrumCount>& offsetsIn)
{
    if (offsetsIn == depthOff)
        return;
    const bool shownChanged = offsetsIn[(size_t) juce::jlimit (0, wire::kDrumCount - 1, shownDrum)] != depthOff[(size_t) juce::jlimit (0, wire::kDrumCount - 1, shownDrum)];
    depthOff = offsetsIn;
    if (mode != Mode::kit && ! shownChanged)
        return;
    numHits = 0;
    needsBuild = true;
    repaint();
}

void WireView::setSnaresOff (const std::array<bool, wire::kDrumCount>& offIn)
{
    if (offIn == snaresOff)
        return;
    const auto sd = (size_t) juce::jlimit (0, wire::kDrumCount - 1, shownDrum);
    const bool shownChanged = offIn[sd] != snaresOff[sd];
    snaresOff = offIn;
    if (mode != Mode::kit && ! shownChanged)
        return;
    needsBuild = true;
    repaint();
}

// The kicks' Beater Height: the KIT page's pedals (a rebuild).
void WireView::setBeaterDrops (const std::array<double, wire::kDrumCount>& dropIn)
{
    if (dropIn == beaterDrops)
        return;
    beaterDrops = dropIn;
    if (mode == Mode::small)
        return;
    needsBuild = true;
    repaint();
}

// The bass drums' Size switch (wire::setKickSmall, set before): a rebuild.
void WireView::kickSizesChanged()
{
    needsBuild = true;
    repaint();
}

// The Snare's HOOPS switch: as the SNARES switches, a rebuild where the drum shown or the kit changes.
void WireView::setWoodHoops (const std::array<bool, wire::kDrumCount>& woodIn)
{
    if (woodIn == woodHoops)
        return;
    const auto sd = (size_t) juce::jlimit (0, wire::kDrumCount - 1, shownDrum);
    const bool shownChanged = woodIn[sd] != woodHoops[sd];
    woodHoops = woodIn;
    if (mode != Mode::kit && ! shownChanged)
        return;
    needsBuild = true;
    repaint();
}

// HEADS and BEATER: as the HOOPS switch, a rebuild where the drum shown or the kit changes.
void WireView::setHeads (const std::array<bool, wire::kDrumCount>& calfIn, const std::array<bool, wire::kDrumCount>& feltIn)
{
    if (calfIn == calfHeads && feltIn == feltBeaters)
        return;
    const auto sd = (size_t) juce::jlimit (0, wire::kDrumCount - 1, shownDrum);
    const bool shownChanged = calfIn[sd] != calfHeads[sd] || feltIn[sd] != feltBeaters[sd];
    calfHeads = calfIn;
    feltBeaters = feltIn;
    if (mode != Mode::kit && ! shownChanged)
        return;
    needsBuild = true;
    repaint();
}

void WireView::strike (int d, float velocity, double rpos, double ageSeconds, bool beater, double angleDev)
{
    if (mode == Mode::small)
        return;
    int item = -1;
    if (mode == Mode::drum)
        item = d == shownDrum ? 0 : -1;
    else if (const int k = wire::kitItemForDrum (d); k >= 0)
    {
        for (size_t i = 0; i < items.size(); ++i)
            if (items[i].kitIndex == k)
                item = (int) i;
        if (items.empty())
            item = -2 - k; // found once the kit is built (paint)
    }
    if (item == -1)
        return;
    // where the stick lands: the side nearest the drummer, give or take 35 degrees
    double near = 0.0;
    if (item >= 0 && (size_t) item < items.size())
        near = items[(size_t) item].drawing.head.nearAngle();
    double angle = near + (std::isnan (angleDev) ? (random.nextDouble() - 0.5) * 1.2 : angleDev);
    if (beater)   // a kick: where its beater is, every hit (Kris, 2026-11-29)
        angle = item >= 0 && (size_t) item < items.size() ? items[(size_t) item].drawing.head.upAngle() : 0.0;
    const double now = clockMs();
    ActiveHit h { item, now - ageSeconds * 1000.0, (double) juce::jlimit (0.0f, 1.0f, velocity), juce::jlimit (0.0, 1.0, rpos), angle, beater };
    if (numHits < (int) hits.size())
        hits[(size_t) numHits++] = h;
    else
        *std::min_element (hits.begin(), hits.end(), [] (const ActiveHit& a, const ActiveHit& b) { return a.startMs < b.startMs; }) = h;
    // the first hit drawn at once; while frames are being drawn, the next one shows it
    if (! needsBuild && frame.isValid())
    {
        if (! isTimerRunning())
        {
            drawFrame (now);
            startTimerHz (30);
        }
    }
    else
        repaint();
}

// ---------------------------------------------------------------------------------------------
// kit: the cymbals

void WireView::setKitCymbals (const std::vector<int>& presets)
{
    if (presets == kitCymbalPresets)
        return;
    kitCymbalPresets = presets;
    const auto& positions = wire::cymbalPositions();
    cymbalSlots.resize (positions.size());
    bool changed = false;
    for (size_t p = 0; p < positions.size(); ++p)
    {
        const int k = positions[p].kitCymbal;
        int preset = k >= 0 && (size_t) k < presets.size() ? presets[(size_t) k] : -1;
        if (preset >= cymbalis::kNumPresets || (preset >= 0 && cymbalis::kPresets[(size_t) preset].shape == nullptr))
            preset = -1;
        auto& slot = cymbalSlots[p];
        if (preset == slot.preset)
            continue;
        slot.preset = preset;
        slot.wire.reset();
        slot.numHits = 0;
        changed = true;
    }
    if (changed && mode == Mode::kit)
    {
        needsBuild = true;
        repaint();
    }
}

void WireView::makeCymbalWires()
{
    const auto& positions = wire::cymbalPositions();
    cymbalSlots.resize (positions.size());
    for (size_t p = 0; p < positions.size(); ++p)
        if (cymbalSlots[p].preset >= 0 && cymbalSlots[p].wire == nullptr)
            cymbalSlots[p].wire = std::make_unique<wire::KitCymbalWire> (positions[p], cymbalSlots[p].preset,
                                                                          kitCam().scaledAbout (positions[p].centre, positions[p].drawScale));
}

void WireView::setCymbalOpening (int kitCymbal, float opening)
{
    const int p = wire::positionOfKitCymbal (kitCymbal);
    if (p < 0 || (size_t) p >= cymbalSlots.size())
        return;
    cymbalSlots[(size_t) p].opening = juce::jlimit (0.0, 1.0, (double) opening);
    if (mode == Mode::kit && ! needsBuild && frame.isValid() && cymbalsAnimating() && ! isTimerRunning())
        startTimerHz (30);
}

void WireView::strikeCymbal (int kitCymbal, float position, float velocity, bool shoulder, bool rim, double ageSeconds, double random01, int row)
{
    if (mode != Mode::kit)
        return;
    const int p = wire::positionOfKitCymbal (kitCymbal);
    makeCymbalWires();
    if (p < 0 || (size_t) p >= cymbalSlots.size() || cymbalSlots[(size_t) p].wire == nullptr)
        return;
    auto& slot = cymbalSlots[(size_t) p];
    const double now = clockMs();
    if (slot.numHits == (int) slot.hits.size()) // the oldest goes (as Cymbalis's page)
    {
        std::move (slot.hits.begin() + 1, slot.hits.end(), slot.hits.begin());
        --slot.numHits;
    }
    slot.hits[(size_t) slot.numHits++] = slot.wire->makeHit (position, velocity, shoulder, rim, now - ageSeconds * 1000.0,
                                                                random01 >= 0.0 ? random01 : random.nextDouble(), row);
    // the first hit drawn at once; while frames are being drawn, its cymbal's next one shows it
    if (! needsBuild && frame.isValid())
    {
        if (! isTimerRunning())
        {
            drawFrame (now, Moving::all);
            startTimerHz (30);
        }
    }
    else
        repaint();
}

void WireView::setCymbal (int kitCymbal, bool hl)
{
    if (kitCymbal == shownCymbal && hl == cymbalHighlight)
        return;
    shownCymbal = kitCymbal;
    cymbalHighlight = hl;
    if (mode != Mode::kit || needsBuild || ! frame.isValid())
        return;
    // the layers whose highlight changed drawn again (none: a cymbal played, not clicked)
    for (const auto& it : items)
        if (it.kind != ItemKind::drum && layerSelected (it) != it.layerSel)
        {
            drawFrame (clockMs());
            return;
        }
}

int WireView::itemOfKitCymbal (int kitCymbal) const
{
    const int p = wire::positionOfKitCymbal (kitCymbal);
    for (size_t i = 0; i < items.size(); ++i)
        if (p >= 0 && items[i].kind == ItemKind::cymbal && items[i].position == p)
            return (int) i;
    return -1;
}

int WireView::hatPedalItem() const
{
    for (size_t i = 0; i < items.size(); ++i)
        if (items[i].kind == ItemKind::hatPedal)
            return (int) i;
    return -1;
}

int WireView::cymbalPresetDrawn (int kitCymbal) const
{
    const int i = itemOfKitCymbal (kitCymbal);
    return i >= 0 ? cymbalSlots[(size_t) items[(size_t) i].position].preset : -1;
}

juce::Point<float> WireView::cymbalPoint (int kitCymbal) const
{
    // the middle of its outline's leftmost and rightmost points: on the cymbal, clear of its hardware
    const int i = itemOfKitCymbal (kitCymbal);
    if (i < 0 || items[(size_t) i].cymbal.silhouette.empty())
        return {};
    const auto& sil = items[(size_t) i].cymbal.silhouette;
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    for (const auto& q : sil)
    {
        x0 = std::min (x0, q.x);
        x1 = std::max (x1, q.x);
        y0 = std::min (y0, q.y);
        y1 = std::max (y1, q.y);
    }
    return { x0 + 0.25f * (x1 - x0), 0.5f * (y0 + y1) };
}

float WireView::cymbalOpeningDrawn (int kitCymbal) const
{
    const int i = itemOfKitCymbal (kitCymbal);
    return i >= 0 ? (float) items[(size_t) i].drawnOpening : -1.0f;
}

float WireView::hiHatPedalOpeningDrawn() const
{
    const int i = hatPedalItem();
    return i >= 0 ? (float) items[(size_t) i].drawnOpening : -1.0f;
}

bool WireView::cymbalHighlighted (int kitCymbal) const
{
    const int i = itemOfKitCymbal (kitCymbal);
    return i >= 0 && items[(size_t) i].layerSel;
}

int WireView::movingCymbals() const
{
    int n = 0;
    for (const auto& s : cymbalSlots)
        n += s.numHits > 0 ? 1 : 0;
    return n;
}

bool WireView::layerSelected (const Item& it) const
{
    return cymbalHighlight && shownCymbal >= 0 && wire::positionOfKitCymbal (shownCymbal) == it.position;
}

// A cymbal's or the hi-hat pedal's layer: its lines at nowMs in its box, bloomed, with its flashes,
// times what the drums and cymbals in front leave of it. A cymbal (not the hats) is drawn only over
// where its lines were and are now (the rest of its box stays empty); the hats and the pedal over
// their box.
void WireView::drawLayer (size_t i, double nowMs, LayerWork& work)
{
    Item& it = items[i];
    const auto box = it.box;
    auto& slot = cymbalSlots[(size_t) it.position];
    const bool sel = layerSelected (it);
    it.layerSel = sel;
    it.drawnOpening = slot.opening;
    it.wasMoving = false;
    work.changed = box;
    if (box.isEmpty() || slot.wire == nullptr)
    {
        it.layer.clear();
        it.content = {};
        return;
    }
    jassert (it.keepReady); // made on the message thread first (drawLayers)
    auto& layerDrawing = work.drawing;
    auto& cv = work.canvas;
    auto b = box;
    if (it.kind == ItemKind::cymbal)
    {
        it.wasMoving = slot.wire->draw (slot.hits.data(), slot.numHits, nowMs, slot.opening, sel ? 1.0 : 0.0, layerDrawing);
        if (it.under.empty())
        {
            // its lines (their width) as far as their bloom reaches, and its flashes, now, on the
            // bloom's grid over the box (so the layer is the same as drawn over the whole box); with
            // where they were, what is drawn again
            auto content = pixelBox (layerDrawing.x0, layerDrawing.y0, layerDrawing.x1, layerDrawing.y1, 3.0f)
                               .expanded (wire::Canvas::bloomReach (builtScale));
            for (const auto& f : layerDrawing.flashes)
                content = content.getUnion (pixelBox (f.centre.x, f.centre.y, f.centre.x, f.centre.y, 2.8f * f.radius + 2.0f));
            content = content.getIntersection (box);
            if (! content.isEmpty())
            {
                const int cell = wire::Canvas::bloomCell (builtScale);
                const auto down = [cell] (int v, int from) { return from + ((v - from) / cell) * cell; };
                const auto up = [cell] (int v, int from) { return from + ((v - from + cell - 1) / cell) * cell; };
                content = juce::Rectangle<int>::leftTopRightBottom (down (content.getX(), box.getX()), down (content.getY(), box.getY()),
                                                                     up (content.getRight(), box.getX()), up (content.getBottom(), box.getY()))
                              .getIntersection (box);
            }
            b = it.layer.empty() ? content : content.getUnion (it.content);
            it.content = content;
            if (it.layer.empty())
                it.layer.assign ((size_t) box.getWidth() * (size_t) box.getHeight() * 3, 0);
            work.changed = b;
            if (b.isEmpty())
                return;
        }
    }
    boxCanvas (cv, b);
    // Antialiasing (Kris, 2026-12-09: the KIT page's cymbals must look crisp and clean at every
    // size; their lathe lines, hammer marks and rings fall closer than a pixel, and drawn at the
    // page's pixels, brightest-wins, they made moire and broken rings): the lines are drawn at n
    // times the pixels and each pixel is the mean of its n x n, so lines closer than a pixel read as
    // the tone they make; the bloom and the flashes at the page's pixels, as before.
    const int ss = kitSupersample (builtScale);
    const auto drawFine = [&] (auto&& drawLines) {
        if (ss <= 1)
        {
            drawLines (cv);
            return;
        }
        auto& fc = work.fine;
        fc.reset (b.getWidth() * ss, b.getHeight() * ss, (float) designArea.getX() + (float) b.getX() / builtScale,
                  (float) designArea.getY() + (float) b.getY() / builtScale, builtScale * (float) ss);
        drawLines (fc);
        const float inv = 1.0f / (float) (ss * ss);
        for (int y = 0; y < b.getHeight(); ++y)
        {
            float* d = cv.pixel (0, y);
            for (int x = 0; x < b.getWidth(); ++x, d += 3)
            {
                float r = 0.0f, g = 0.0f, bl = 0.0f;
                for (int v = 0; v < ss; ++v)
                {
                    const float* f = fc.pixel (x * ss, y * ss + v);
                    for (int u = 0; u < ss; ++u, f += 3)
                    {
                        r += f[0];
                        g += f[1];
                        bl += f[2];
                    }
                }
                d[0] = r * inv;
                d[1] = g * inv;
                d[2] = bl * inv;
            }
        }
    };
    if (it.kind == ItemKind::cymbal)
    {
        if (! it.under.empty())
        {
            // what the top cymbal and its hardware leave of the kit behind, where they are now
            it.topKeep.assign ((size_t) b.getWidth() * (size_t) b.getHeight(), 1.0f);
            cv.occlude (layerDrawing.clears, 0.92f, it.topKeep);
        }
        drawFine ([&] (wire::Canvas& c) {
            c.draw (layerDrawing.segments, false);
            c.darken (layerDrawing.clears, 0.92f);
            c.draw (layerDrawing.segments2, false);
            for (const auto& l : layerDrawing.more) // a stack's further pieces and its hardware
            {
                c.darken (l.clears, 0.92f);
                c.draw (l.segments, false);
            }
        });
        cv.bloom();
        for (const auto& f : layerDrawing.flashes)
            cv.addFlash (f.centre, f.radius, f.strength);
    }
    else
    {
        float x0, y0, x1, y1;
        wire::drawHiHatPedal (wire::hiHatPedalPlace (wire::cymbalPositions()[(size_t) it.position]), kitCam(), slot.opening, sel ? 1.0 : 0.0, work.segs, x0, y0, x1, y1);
        drawFine ([&] (wire::Canvas& c) { c.draw (work.segs, false); });
        cv.bloom();
    }
    it.layer.resize ((size_t) box.getWidth() * (size_t) box.getHeight() * 3);
    for (int y = 0; y < b.getHeight(); ++y)
    {
        const size_t o = (size_t) (y + b.getY() - box.getY()) * (size_t) box.getWidth() + (size_t) (b.getX() - box.getX());
        const float* c = cv.pixel (0, y);
        const float* k = it.keep.data() + o;
        std::uint8_t* d = it.layer.data() + 3 * o;
        for (int x = 0; x < b.getWidth(); ++x, c += 3, d += 3)
        {
            d[0] = clip8 (c[0] * k[x]);
            d[1] = clip8 (c[1] * k[x]);
            d[2] = clip8 (c[2] * k[x]);
        }
    }
}

void WireView::prepareLayers (const std::vector<size_t>& due)
{
    if (layerWork.size() < items.size())
        layerWork.resize (items.size());
    for (const auto i : due)
    {
        if (layerWork[i] == nullptr)
            layerWork[i] = std::make_unique<LayerWork>();
        Item& it = items[i];
        if (! it.keepReady && ! it.box.isEmpty())
        {
            it.keep = keepFor (i, it.box);
            it.keepReady = true;
        }
    }
}

void WireView::drawLayers (const std::vector<size_t>& due, double nowMs)
{
    prepareLayers (due);
    std::vector<std::function<void()>> jobs;
    for (const auto i : due)
        jobs.push_back ([this, i, nowMs] { drawLayer (i, nowMs, *layerWork[i]); });
    runAtOnce (jobs);
}

void WireView::runAtOnce (std::vector<std::function<void()>>& jobs)
{
    if (jobs.size() < 2 || ! drawingThreads)
    {
        for (auto& j : jobs)
            j();
        return;
    }
    if (drawPool == nullptr)
        drawPool = std::make_unique<juce::ThreadPool> (juce::jlimit (1, 3, juce::SystemStats::getNumCpus() - 1));
    jobsLeft = (int) jobs.size() - 1;
    jobsDone.reset();
    for (size_t k = 1; k < jobs.size(); ++k)
        drawPool->addJob ([this, job = &jobs[k]] {
            (*job)();
            if (--jobsLeft == 0)
                jobsDone.signal();
        });
    jobs[0]();
    jobsDone.wait (-1);
}

// The still drawing over a box: the base (the kit without the cymbals' lines), the brighter of it and
// the cymbals' and pedal's layers and the selected drum's.
void WireView::compose (juce::Rectangle<int> b)
{
    b = b.getIntersection ({ 0, 0, pw, ph });
    if (b.isEmpty())
        return;
    for (int y = b.getY(); y < b.getBottom(); ++y)
    {
        const size_t o = 3 * ((size_t) y * (size_t) pw + (size_t) b.getX());
        std::copy (base.begin() + (std::ptrdiff_t) o, base.begin() + (std::ptrdiff_t) (o + 3 * (size_t) b.getWidth()), still.begin() + (std::ptrdiff_t) o);
    }
    const auto over = [&] (const std::vector<std::uint8_t>& layer, juce::Rectangle<int> lb) {
        const auto r = lb.getIntersection (b);
        if (layer.empty() || r.isEmpty())
            return;
        for (int y = r.getY(); y < r.getBottom(); ++y)
        {
            const std::uint8_t* l = layer.data() + 3 * ((size_t) (y - lb.getY()) * (size_t) lb.getWidth() + (size_t) (r.getX() - lb.getX()));
            std::uint8_t* s = still.data() + 3 * ((size_t) y * (size_t) pw + (size_t) r.getX());
            for (int x = 0; x < r.getWidth() * 3; ++x)
                s[x] = std::max (s[x], l[x]);
        }
    };
    // the hats' box: the kit behind them as their top cymbal leaves it now
    for (const auto& it : items)
    {
        const auto r = it.box.getIntersection (b);
        if (it.under.empty() || it.topKeep.empty() || r.isEmpty())
            continue;
        for (int y = r.getY(); y < r.getBottom(); ++y)
        {
            const size_t o = (size_t) (y - it.box.getY()) * (size_t) it.box.getWidth() + (size_t) (r.getX() - it.box.getX());
            const std::uint8_t* u = it.under.data() + 3 * o;
            const std::uint8_t* g = it.bgUnder.data() + 3 * o;
            const float* k = it.topKeep.data() + o;
            std::uint8_t* s = still.data() + 3 * ((size_t) y * (size_t) pw + (size_t) r.getX());
            for (int x = 0; x < r.getWidth(); ++x, u += 3, g += 3, s += 3)
                for (int c = 0; c < 3; ++c)
                    s[c] = std::max (g[c], clip8 ((float) u[c] * k[x]));
        }
    }
    for (const auto& it : items)
        if (it.kind != ItemKind::drum)
            over (it.layer, it.box);
    over (selLayer, selBox);
}

// The cymbals and pedal that move (or moved in the last frame, or whose opening changed) and are due
// this frame (all, or on a timer frame half of them each), and those whose highlight changed.
std::vector<size_t> WireView::cymbalsDue (double nowMs, Moving cymbals)
{
    std::vector<size_t> due;
    if (mode != Mode::kit)
        return due;
    for (auto& s : cymbalSlots)
    {
        int n = 0;
        for (int h = 0; h < s.numHits; ++h)
            if (nowMs - s.hits[(size_t) h].startMs < cymbalis::ui::wire::kHitLifeMs)
                s.hits[(size_t) n++] = s.hits[(size_t) h];
        s.numHits = n;
    }
    for (size_t i = 0; i < items.size(); ++i)
    {
        const auto& it = items[i];
        if (it.kind == ItemKind::drum)
            continue;
        const auto& slot = cymbalSlots[(size_t) it.position];
        const bool moves = (it.kind == ItemKind::cymbal && (slot.numHits > 0 || it.wasMoving))
                           || std::abs (slot.opening - it.drawnOpening) > 1.0e-3;
        const bool now = cymbals == Moving::all || (cymbals == Moving::half && it.phase == (tick & 1));
        const bool redraw = (moves && now) || layerSelected (it) != it.layerSel;
        if (redraw)
            due.push_back (i);
    }
    return due;
}

std::vector<juce::Rectangle<int>> WireView::composeLayers (const std::vector<size_t>& due)
{
    std::vector<juce::Rectangle<int>> boxes;
    for (const auto i : due)
        if (! layerWork[i]->changed.isEmpty())
            boxes.push_back (layerWork[i]->changed);
    for (const auto& b : boxes)
        compose (b);
    return boxes;
}

bool WireView::cymbalsAnimating() const
{
    if (mode != Mode::kit)
        return false;
    for (const auto& s : cymbalSlots)
        if (s.numHits > 0)
            return true;
    for (const auto& it : items)
        if (it.kind != ItemKind::drum
            && (it.wasMoving || std::abs (cymbalSlots[(size_t) it.position].opening - it.drawnOpening) > 1.0e-3 || layerSelected (it) != it.layerSel))
            return true;
    return false;
}

void WireView::renderNow (float scale)
{
    if (needsBuild || std::abs (scale - builtScale) > 1.0e-3f)
    {
        builtLayout = getApproximateScaleFactorForComponent (this);
        build (scale);
    }
    drawFrame (clockMs(), Moving::all);
}

void WireView::paint (juce::Graphics& g)
{
    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    const bool rescaled = std::abs (scale - builtScale) > 1.0e-3f;
    // the editor's size (its scale over the design size), apart from the display's pixels: a new
    // scale with the same size is a new display (or a snapshot), drawn at once
    const float layout = getApproximateScaleFactorForComponent (this);
    const bool resizing = rescaled && std::abs (layout - builtLayout) > 1.0e-3f;
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (needsBuild || ! frame.isValid() || (rescaled && (justShown || ! resizing)))
    {
        pendingScale = 0.0f;
        builtLayout = layout;
        build (scale);
        drawFrame (clockMs());
        if ((numHits > 0 || cymbalsAnimating()) && ! isTimerRunning())
            startTimerHz (30);
    }
    else if (rescaled)
    {
        // a resize: the last image scaled until the size has stayed the same for kResizeSettleMs
        if (std::abs (scale - pendingScale) > 1.0e-3f)
        {
            pendingScale = scale;
            pendingSince = now;
        }
        if (! isTimerRunning())
            startTimerHz (30);
    }
    else
        pendingScale = 0.0f;
    justShown = false;
    const double t0 = juce::Time::getMillisecondCounterHiRes();
    g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
    g.drawImage (frame, juce::Rectangle<float> (0.0f, 0.0f, (float) pw / builtScale, (float) ph / builtScale));
    ++stats.paints;
    stats.paintMs += juce::Time::getMillisecondCounterHiRes() - t0;
}

void WireView::visibilityChanged()
{
    justShown = isVisible();
}

void WireView::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (pendingScale > 0.0f && now - pendingSince >= kResizeSettleMs)
    {
        // the resize has finished: the still drawing at the new size, once
        const float s = pendingScale;
        pendingScale = 0.0f;
        builtLayout = getApproximateScaleFactorForComponent (this);
        build (s);
        drawFrame (clockMs());
        repaint();
    }
    else
    {
        ++tick;
        drawFrame (clockMs(), Moving::half);
    }
    if (numHits == 0 && ! cymbalsAnimating() && pendingScale <= 0.0f)
        stopTimer();
}

// ---------------------------------------------------------------------------------------------
juce::Rectangle<int> WireView::pixelBox (float x0, float y0, float x1, float y1, float margin) const
{
    const auto design = juce::Rectangle<float>::leftTopRightBottom (x0 - margin, y0 - margin, x1 + margin, y1 + margin)
                            .translated ((float) -designArea.getX(), (float) -designArea.getY());
    return (design * builtScale).getSmallestIntegerContainer().getIntersection ({ 0, 0, pw, ph });
}

// The canvas over a box of the view (pixels).
namespace
{
std::atomic<int> supersampleForTest { 0 };
}

void WireView::setSupersampleForTest (int n) noexcept
{
    supersampleForTest = std::max (0, n);
}

// The drums' antialiasing (drawDrumLines, drawHead): on every page. The KIT page's from 2026-12-11, where
// their lines fall closer than a pixel; the DRUM and TUNING pages' since 2026-12-19 (Kris: the large drum's
// hoops and head showed jagged steps; a DRUM page frame about 2 x the time). At most 2 x (3 x costs twice
// the time for no difference seen).
int WireView::drumSupersample() const noexcept
{
    return std::min (2, kitSupersample (builtScale));
}

int WireView::kitSupersample (float scale) noexcept
{
    if (const int n = supersampleForTest.load(); n > 0)
        return n;
    // at least about 2.5 pixels a design unit when drawn, at most 4 times (the opening size, 0.72 a
    // unit: 4; 1536 x 1024: 3; on Retina at 1536 x 1024: 2)
    return std::clamp ((int) std::ceil (2.5f / std::max (scale, 0.05f)), 1, 4);
}

void WireView::boxCanvas (juce::Rectangle<int> b)
{
    boxCanvas (canvas, b);
}

void WireView::boxCanvas (wire::Canvas& c, juce::Rectangle<int> b) const
{
    c.reset (b.getWidth(), b.getHeight(), (float) designArea.getX() + (float) b.getX() / builtScale,
             (float) designArea.getY() + (float) b.getY() / builtScale, builtScale);
}

// What the kit drums and cymbals in front of an item leave of it over a box: the product of (1 - 0.93
// coverage) of what they hide (and 1 - 0.92 of a cymbal's hardware, the hats' top cymbal), as the
// still drawing darkens it.
std::vector<float> WireView::keepFor (size_t i, juce::Rectangle<int> b)
{
    boxCanvas (b);
    std::vector<float> keep ((size_t) b.getWidth() * (size_t) b.getHeight(), 1.0f);
    for (size_t j = i + 1; j < items.size(); ++j)
    {
        canvas.occlude (items[j].drawing.hides, 0.93f, keep);
        if (items[j].kind == ItemKind::cymbal)
        {
            canvas.occlude (items[j].cymbal.hides, 0.93f, keep);
            canvas.occlude (items[j].cymbal.clears, 0.92f, keep);
            for (const auto& l : items[j].cymbal.more)
                canvas.occlude (l.clears, 0.92f, keep);
        }
    }
    return keep;
}

// A drum's lines into the canvas: its own, then the side layer only outside its body; and its
// head at rest. Antialiased as the KIT page's cymbals are (Kris, 2026-12-11: the heads' rings and
// spokes and the shells' grain fall closer than a pixel, and drawn at the page's pixels, brightest-wins,
// they made moire): drawn over the drum's box at kitSupersample() times the pixels, each pixel the
// mean of its n x n, then into the canvas brightest-wins.
void WireView::drawDrumLines (const wire::DrumDrawing& dr, bool withHead)
{
    const int ss = drumSupersample();
    auto& c = ss > 1 ? fineCanvas : canvas;
    int x0 = 0, y0 = 0, bw = 0, bh = 0;
    if (ss > 1)
    {
        // the drawing's bounds on the canvas, with room for the widest line's edge
        const float s = canvas.scale(), pad = 3.0f * s + 2.0f;
        x0 = std::max (0, (int) std::floor ((dr.x0 - canvas.originX()) * s - pad));
        y0 = std::max (0, (int) std::floor ((dr.y0 - canvas.originY()) * s - pad));
        const int x1 = std::min (canvas.width(), (int) std::ceil ((dr.x1 - canvas.originX()) * s + pad));
        const int y1 = std::min (canvas.height(), (int) std::ceil ((dr.y1 - canvas.originY()) * s + pad));
        bw = x1 - x0;
        bh = y1 - y0;
        if (bw <= 0 || bh <= 0)
            return;
        fineCanvas.reset (bw * ss, bh * ss, canvas.originX() + (float) x0 / s, canvas.originY() + (float) y0 / s, s * (float) ss);
    }
    auto& m = ss > 1 ? fineMask : mask;
    m.assign ((size_t) c.width() * (size_t) c.height(), 0.0f);
    c.draw (dr.segments, false);
    c.fillMask (dr.bodyHull, m);
    c.draw (dr.segments, true, m.data());
    c.clearMask (dr.bodyHull, m);
    if (! dr.inside.empty() && dr.opening.size() >= 3)
    {
        // what shows inside an open end, only within the opening
        auto& in = insideKeep;
        in.assign ((size_t) c.width() * (size_t) c.height(), 1.0f);
        c.occlude (dr.opening, 1.0f, in);
        c.draw (dr.inside, true, in.data());
    }
    if (withHead && dr.headVisible)
    {
        segs.clear();
        flashes.clear();
        dr.head.draw (nullptr, 0, segs, flashes);
        c.draw (segs, false);
    }
    if (ss > 1)
        canvas.maxDownsampled (fineCanvas, x0, y0, bw, bh, ss);
}

void WireView::build (float scale)
{
    const double t0 = juce::Time::getMillisecondCounterHiRes();
    builtScale = std::max (0.05f, scale);
    needsBuild = false;
    pw = std::max (1, juce::roundToInt ((float) designArea.getWidth() * builtScale));
    ph = std::max (1, juce::roundToInt ((float) designArea.getHeight() * builtScale));
    canvas.reset (pw, ph, (float) designArea.getX(), (float) designArea.getY(), builtScale);
    mask.assign ((size_t) pw * (size_t) ph, 0.0f);

    items.clear();
    if (mode == Mode::kit)
    {
        const auto cam = kitCam();
        const auto& layout = wire::kitLayout();
        for (size_t k = 0; k < layout.size(); ++k)
        {
            Item it;
            it.drum = layout[k].drum;
            it.kitIndex = (int) k;
            auto spec = wire::kitSpec (layout[k], depthOff[(size_t) layout[k].drum]);
            spec.snaresOff = snaresOff[(size_t) layout[k].drum];
            wire::setWoodHoops (spec, woodHoops[(size_t) layout[k].drum]);
            wire::setHeads (spec, calfHeads[(size_t) layout[k].drum], feltBeaters[(size_t) layout[k].drum]);
            // its drawn size (the kit builder; Kris, 2026-12-14): about its place, a piece on the floor about the floor
            const auto icam = itemCamera (layout[k]);
            it.drawing = wire::drawDrum (spec, icam, 0.0, finish);
            if (layout[k].spec.kind == wire::Kind::kick)
            {
                // its pedal: the fixed parts with the drum; the moving parts over the frame
                auto ks = wire::kitSpec (layout[k], 0.0);
                ks.beaterDrop = beaterDrops[(size_t) layout[k].drum];
                wire::setHeads (ks, calfHeads[(size_t) layout[k].drum], feltBeaters[(size_t) layout[k].drum]);
                wire::addKickPedal (it.drawing, ks, icam, 0.0, 0.0, wire::PedalParts::fixed);
                it.pedal = true;
                it.pedalKick = ks;
                it.pedalCam = icam;
            }
            it.drawing.depth += layout[k].depthBias;
            it.depth = it.drawing.depth;
            items.push_back (std::move (it));
        }
        // the cymbals at their positions (the kit cymbals with a preset, on), at rest or as the hats
        // stand open; the hi-hat's pedal with a position that plays a hi-hat
        makeCymbalWires();
        for (auto& slot : cymbalSlots) // their meshes for this size (CymbalWire.h, kMeshMinGapPx), at the pixels they are drawn at
            if (slot.wire != nullptr)
                slot.wire->setDetail (builtScale * (float) kitSupersample (builtScale));
        const auto& positions = wire::cymbalPositions();
        for (size_t p = 0; p < cymbalSlots.size(); ++p)
        {
            auto& slot = cymbalSlots[p];
            if (slot.wire == nullptr)
                continue;
            Item it;
            it.kind = ItemKind::cymbal;
            it.position = (int) p;
            it.depth = slot.wire->depth();
            slot.wire->draw (nullptr, 0, 0.0, slot.opening, 0.0, it.cymbal);
            it.drawnOpening = -1.0; // drawn into its layer below
            items.push_back (std::move (it));
            if (positions[p].pedal && slot.wire->hiHat())
            {
                Item ped;
                ped.kind = ItemKind::hatPedal;
                ped.position = (int) p;
                ped.depth = wire::hiHatPedalDepth (wire::hiHatPedalPlace (positions[p]), cam);
                ped.drawnOpening = -1.0;
                items.push_back (std::move (ped));
            }
        }
        std::stable_sort (items.begin(), items.end(), [] (const Item& a, const Item& b) { return a.depth > b.depth; });
        // the moving cymbals drawn half each frame (15 Hz each): every other one, far to near; the
        // pedal with the hats
        int c = 0, hatsPhase = 0;
        for (auto& it : items)
            if (it.kind == ItemKind::cymbal)
            {
                it.phase = c++ % 2;
                if (cymbalSlots[(size_t) it.position].wire->hiHat())
                    hatsPhase = it.phase;
            }
        for (auto& it : items)
            if (it.kind == ItemKind::hatPedal)
                it.phase = hatsPhase;
    }
    else
    {
        const bool big = mode == Mode::drum;
        // the DRUM page: every drum at one scale (proportional to each other); the small one: its own
        // a view placed elsewhere (the SETTINGS page's) frames its drum in its own area
        const wire::Pt smallC = placed ? wire::Pt { (float) designArea.getCentreX(), (float) designArea.getCentreY() } : kSmallCentre;
        const double smallW = placed ? designArea.getWidth() * 0.78 : kSmallMaxW, smallH = placed ? designArea.getHeight() * 0.9 : kSmallMaxH;
        const auto fr = wire::frameDrum (shownDrum, big ? kDrumCentre : smallC, big ? kDrumMaxW : smallW, big ? kDrumMaxH : smallH,
                                         depthOff[(size_t) juce::jlimit (0, wire::kDrumCount - 1, shownDrum)], big ? wire::Scale::kit : wire::Scale::own,
                                         woodHoops[(size_t) juce::jlimit (0, wire::kDrumCount - 1, shownDrum)]);
        Item it;
        it.drum = shownDrum;
        auto spec = fr.spec;
        spec.snaresOff = snaresOff[(size_t) juce::jlimit (0, wire::kDrumCount - 1, shownDrum)];
        wire::setWoodHoops (spec, woodHoops[(size_t) juce::jlimit (0, wire::kDrumCount - 1, shownDrum)]);
        const auto sdi = (size_t) juce::jlimit (0, wire::kDrumCount - 1, shownDrum);
        wire::setHeads (spec, calfHeads[sdi], feltBeaters[sdi]);
        it.drawing = wire::drawDrum (spec, fr.cam, 0.0, finish);
        if (big && spec.kind == wire::Kind::kick)
        {
            // a bass drum's pedal on the DRUM page too (Kris, 2026-11-29, mockups 106-107): the drum
            // and its pedal framed together (the bass drum smaller than at the DRUM page's scale);
            // the fixed parts with the drum, the moving parts with the frames, as on the KIT page
            auto ks = spec;
            ks.beaterDrop = beaterDrops[(size_t) juce::jlimit (0, wire::kDrumCount - 1, shownDrum)];
            wire::DrumDrawing withPedal = it.drawing;
            wire::addKickPedal (withPedal, ks, fr.cam, 0.0, 0.0);
            const auto& D = it.drawing;
            const double tw = withPedal.x1 - withPedal.x0, th = withPedal.y1 - withPedal.y0;
            const double sc = std::min ({ 1.0, (kDrumMaxW + 120) / tw, 640.0 / th });
            const double dcx = 0.5 * (D.x0 + D.x1), dcy = 0.5 * (D.y0 + D.y1);
            const double tcx = 0.5 * (withPedal.x0 + withPedal.x1), tcy = 0.5 * (withPedal.y0 + withPedal.y1);
            const wire::Pt c { (float) (kDrumCentre.x - (tcx - dcx) * sc), (float) (395.0 - (tcy - dcy) * sc) };
            const auto f2 = wire::frameDrum (shownDrum, c, (D.x1 - D.x0) * sc, (D.y1 - D.y0) * sc,
                                             depthOff[(size_t) juce::jlimit (0, wire::kDrumCount - 1, shownDrum)], wire::Scale::own);
            auto s2 = f2.spec;
            wire::setHeads (s2, calfHeads[sdi], feltBeaters[sdi]);
            it.drawing = wire::drawDrum (s2, f2.cam, 0.0, finish);
            ks = s2;
            ks.beaterDrop = beaterDrops[(size_t) juce::jlimit (0, wire::kDrumCount - 1, shownDrum)];
            wire::addKickPedal (it.drawing, ks, f2.cam, 0.0, 0.0, wire::PedalParts::fixed);
            it.pedal = true;
            it.pedalKick = ks;
            it.pedalCam = f2.cam;
        }
        items.push_back (std::move (it));
    }

    // the heads' spokes thinned toward the centre where they would fall closer than kHeadMinGapPx
    for (auto& it : items)
        if (it.kind == ItemKind::drum)
        {
            it.drawing.head.minGap = (float) (kHeadMinGapPx / builtScale);
            it.drawing.head.minRingGap = (float) (kHeadMinRingGapPx / builtScale);
        }
    // the DRUM and TUNING pages' head meshed as the KIT page's (Kris, 2026-12-19, mockups MOCK_MESH approved: the
    // heads alike page to page; at the DRUM page's size the rings bunched to 2 pixels where the head is seen at a
    // slant and read as bricks): the rings and spokes the kit's drawing of this drum keeps at the same pixels a
    // design unit, its lines widened by how much larger the head is drawn here (1 .. 4 units)
    if (mode != Mode::kit && ! items.empty())
        if (const int k = wire::kitItemForDrum (shownDrum); k >= 0 && (size_t) k < wire::kitLayout().size())
        {
            const auto& item = wire::kitLayout()[(size_t) k];
            const auto sdi = (size_t) juce::jlimit (0, wire::kDrumCount - 1, shownDrum);
            auto ks = wire::kitSpec (item, depthOff[sdi]);
            wire::setWoodHoops (ks, woodHoops[sdi]);
            wire::setHeads (ks, calfHeads[sdi], feltBeaters[sdi]);
            auto kitHead = wire::drawDrum (ks, wire::kitCamera().scaledAbout (
                                                   (item.spec.kind == wire::Kind::kick || item.spec.kind == wire::Kind::floor)
                                                       ? wire::V3 { item.spec.C.x, item.spec.C.y, 0 } : item.spec.C, item.drawScale), 0.0, finish).head;
            kitHead.minGap = (float) (kHeadMinGapPx / builtScale);
            kitHead.minRingGap = (float) (kHeadMinRingGapPx / builtScale);
            auto& head = items.front().drawing.head;
            kitHead.meshPlan (head.rings, head.spokeSteps);
            // its lines as wide, for its size, as on the KIT page (1 unit there)
            const float kitW = kitHead.x1 - kitHead.x0, w = head.x1 - head.x0;
            head.lineWidth = kitW > 1.0f ? std::clamp (w / kitW, 1.0f, 4.0f) : 1.0f;
        }

    // far first: each kit drum hides what is behind it, then its lines (the DRUM page's head is
    // drawn with the moving frames); a cymbal only hides here (with its rim, its hardware, the hats'
    // top cymbal), its lines are its layer's, as the hi-hat pedal's
    for (auto& it : items)
    {
        if (it.kind != ItemKind::drum)
        {
            it.keepReady = false;
            it.layer.clear();
            it.content = {};
            it.layerSel = false;
            it.wasMoving = false;
            it.under.clear();
            it.bgUnder.clear();
            it.topKeep.clear();
            if (it.kind == ItemKind::cymbal)
            {
                const auto& wr = *cymbalSlots[(size_t) it.position].wire;
                canvas.darken (it.cymbal.hides, 0.93f);
                if (! wr.hiHat()) // the hats' top cymbal hides with its layer (it rises)
                    canvas.darken (it.cymbal.clears, 0.92f);
                for (const auto& l : it.cymbal.more)
                    canvas.darken (l.clears, 0.92f);
                float x0, y0, x1, y1;
                wr.reach (x0, y0, x1, y1);
                it.box = pixelBox (x0, y0, x1, y1, 0.0f);
            }
            else
            {
                // the box its parts reach, closed and open
                std::vector<wire::Segment> parts;
                float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
                for (double o : { 0.0, 1.0 })
                {
                    float a0, b0, a1, b1;
                    wire::drawHiHatPedal (wire::hiHatPedalPlace (wire::cymbalPositions()[(size_t) it.position]), kitCam(), o, 0.0, parts, a0, b0, a1, b1);
                    x0 = std::min (x0, a0);
                    y0 = std::min (y0, b0);
                    x1 = std::max (x1, a1);
                    y1 = std::max (y1, b1);
                }
                it.box = pixelBox (x0, y0, x1, y1, 12.0f);
            }
            continue;
        }
        if (mode == Mode::kit)
            canvas.darken (it.drawing.hides, 0.93f);
        drawDrumLines (it.drawing, mode != Mode::drum);
        const auto& h = it.drawing.head;
        it.box = it.drawing.headVisible ? pixelBox (h.x0, h.y0, h.x1, h.y1, 2.0f * h.flexReach + 60.0f) : juce::Rectangle<int>();
        it.keepReady = false;
        if (it.pedal)
        {
            // the box the moving parts can reach, from rest to against the head
            wire::DrumDrawing reach;
            reach.x0 = reach.y0 = 1e9f;
            reach.x1 = reach.y1 = -1e9f;
            for (double s : { 0.0, 0.5, 1.0 })
                wire::addKickPedal (reach, it.pedalKick, it.pedalCam, 1.0, s, wire::PedalParts::moving);
            it.pedalBox = pixelBox (reach.x0, reach.y0, reach.x1, reach.y1, 10.0f);
            it.pedalKeepReady = false;
            it.pedalDrawn = 0.0;
        }
    }
    canvas.bloom();

    // over the background: the brighter of the two
    juce::Image bg (juce::Image::ARGB, pw, ph, true);
    {
        juce::Graphics g (bg);
        g.fillAll (backdrop.value_or (palette::background));
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        if (! backdrop && assets.background.isValid())
            g.drawImageTransformed (assets.background,
                                    juce::AffineTransform::translation ((float) -designArea.getX(), (float) -designArea.getY()).scaled (builtScale));
    }
    base.assign ((size_t) pw * (size_t) ph * 3, 0);
    bgRGB.assign ((size_t) pw * (size_t) ph * 3, 0);
    {
        const juce::Image::BitmapData src (bg, juce::Image::BitmapData::readOnly);
        // the hats: the kit's lines and the background over their box, apart
        for (auto& it : items)
        {
            if (it.kind != ItemKind::cymbal || ! cymbalSlots[(size_t) it.position].wire->hiHat() || it.box.isEmpty())
                continue;
            const auto b = it.box;
            it.under.resize ((size_t) b.getWidth() * (size_t) b.getHeight() * 3);
            it.bgUnder.resize (it.under.size());
            for (int y = 0; y < b.getHeight(); ++y)
                for (int x = 0; x < b.getWidth(); ++x)
                {
                    const auto* bp = reinterpret_cast<const juce::PixelARGB*> (src.getPixelPointer (x + b.getX(), y + b.getY()));
                    const float* c = canvas.pixel (x + b.getX(), y + b.getY());
                    const size_t o = 3 * ((size_t) y * (size_t) b.getWidth() + (size_t) x);
                    it.under[o] = clip8 (c[0]);
                    it.under[o + 1] = clip8 (c[1]);
                    it.under[o + 2] = clip8 (c[2]);
                    it.bgUnder[o] = bp->getRed();
                    it.bgUnder[o + 1] = bp->getGreen();
                    it.bgUnder[o + 2] = bp->getBlue();
                }
        }
        for (int y = 0; y < ph; ++y)
            for (int x = 0; x < pw; ++x)
            {
                const auto* b = reinterpret_cast<const juce::PixelARGB*> (src.getPixelPointer (x, y));
                const float* c = canvas.pixel (x, y);
                std::uint8_t* s = base.data() + 3 * ((size_t) y * (size_t) pw + (size_t) x);
                std::uint8_t* bgp = bgRGB.data() + 3 * ((size_t) y * (size_t) pw + (size_t) x);
                bgp[0] = b->getRed();
                bgp[1] = b->getGreen();
                bgp[2] = b->getBlue();
                s[0] = std::max (b->getRed(), clip8 (c[0]));
                s[1] = std::max (b->getGreen(), clip8 (c[1]));
                s[2] = std::max (b->getBlue(), clip8 (c[2]));
            }
    }
    still = base;
    frame = juce::Image (juce::Image::ARGB, pw, ph, false);
    drawnBoxes.clear();
    selItem = -1;
    selBox = {};
    selLayer.clear();
    if (mode == Mode::kit)
    {
        // the cymbals' and pedal's layers over the still drawing without them
        const double now = clockMs();
        std::vector<size_t> all;
        for (size_t i = 0; i < items.size(); ++i)
            if (items[i].kind != ItemKind::drum)
                all.push_back (i);
        drawLayers (all, now);
        compose ({ 0, 0, pw, ph });
    }
    restore ({ 0, 0, pw, ph });
    if (mode == Mode::kit)
    {
        applySelection();
        drawPedals ({ juce::Rectangle<int> (0, 0, pw, ph) }, clockMs());
    }

    // hits that came before the kit was built: find their drums now
    for (int i = 0; i < numHits; ++i)
        if (hits[(size_t) i].item <= -2)
        {
            const int k = -2 - hits[(size_t) i].item;
            hits[(size_t) i].item = -1;
            for (size_t j = 0; j < items.size(); ++j)
                if (items[j].kitIndex == k)
                {
                    hits[(size_t) i].item = (int) j;
                    if (hits[(size_t) i].beater)
                        hits[(size_t) i].angle = items[j].drawing.head.upAngle();
                    else
                        hits[(size_t) i].angle += items[j].drawing.head.nearAngle();
                }
        }
    stillMs = juce::Time::getMillisecondCounterHiRes() - t0;
    ++stats.builds;
    stats.buildMs += stillMs;
    stats.scale = builtScale;
}

// kit: the selected drum drawn 35 % brighter over the base, behind the drums in front of it.
void WireView::applySelection()
{
    const double t0 = juce::Time::getMillisecondCounterHiRes();
    juce::Rectangle<int> dirty = selBox;
    selItem = -1;
    selBox = {};
    selLayer.clear();
    const int k = highlight ? wire::kitItemForDrum (shownDrum) : -1;
    for (size_t i = 0; i < items.size(); ++i)
        if (k >= 0 && items[i].kitIndex == k)
            selItem = (int) i;
    if (selItem >= 0)
    {
        const auto& kit = wire::kitLayout()[(size_t) k];
        auto spec = wire::kitSpec (kit, depthOff[(size_t) kit.drum]);
        spec.snaresOff = snaresOff[(size_t) kit.drum];
        wire::setWoodHoops (spec, woodHoops[(size_t) kit.drum]);
        wire::setHeads (spec, calfHeads[(size_t) kit.drum], feltBeaters[(size_t) kit.drum]);
        selDrawing = wire::drawDrum (spec, itemCamera (kit), 1.0, finish);
        selDrawing.head.minGap = (float) (kHeadMinGapPx / builtScale);
        selDrawing.head.minRingGap = (float) (kHeadMinRingGapPx / builtScale);
        if (kit.spec.kind == wire::Kind::kick)
        {
            auto ks = wire::kitSpec (kit, 0.0);
            wire::setHeads (ks, calfHeads[(size_t) kit.drum], feltBeaters[(size_t) kit.drum]);
            wire::addKickPedal (selDrawing, ks, itemCamera (kit), 1.0, 0.0, wire::PedalParts::fixed);
        }
        selBox = pixelBox (selDrawing.x0, selDrawing.y0, selDrawing.x1, selDrawing.y1, 14.0f);
        if (! selBox.isEmpty())
        {
            const auto keep = keepFor ((size_t) selItem, selBox);
            boxCanvas (selBox);
            drawDrumLines (selDrawing, true);
            canvas.bloom();
            selLayer.resize ((size_t) selBox.getWidth() * (size_t) selBox.getHeight() * 3);
            for (int y = 0; y < selBox.getHeight(); ++y)
                for (int x = 0; x < selBox.getWidth(); ++x)
                {
                    const float* c = canvas.pixel (x, y);
                    const size_t o = (size_t) y * (size_t) selBox.getWidth() + (size_t) x;
                    const float kk = keep[o];
                    selLayer[3 * o] = clip8 (c[0] * kk);
                    selLayer[3 * o + 1] = clip8 (c[1] * kk);
                    selLayer[3 * o + 2] = clip8 (c[2] * kk);
                }
        }
    }
    dirty = dirty.getUnion (selBox);
    compose (dirty);
    restore (dirty);
    for (const auto& b : drawnBoxes) // the moving heads there are drawn again with the next frame
        restore (b);
    {
        std::vector<juce::Rectangle<int>> restored (drawnBoxes);
        restored.push_back (dirty);
        drawPedals (restored, clockMs());
    }
    drawnBoxes.clear();
    if (numHits > 0 || cymbalsAnimating())
        drawFrame (clockMs());
    repaint ((dirty.toFloat() / builtScale).getSmallestIntegerContainer().expanded (1));
    stillMs = juce::Time::getMillisecondCounterHiRes() - t0;
}

// A pixel of `frame`: the view's copy of the editor's background is never shown. Where the drawing
// there is just that background, the pixel is left transparent and the editor's own background (drawn
// by the editor, scaled its own way) shows through; elsewhere it is the drawing, opaque. The two
// backgrounds can differ by a level or two (two resamplings), and an opaque copy showed that as a
// seam along the view's edges at some editor sizes (Kris, 2026-12-09). With this the copy only ever
// sits under drawn lines, never along a straight edge.
static inline void setPixel (std::uint8_t* p, std::uint8_t r, std::uint8_t gr, std::uint8_t b, const std::uint8_t* bg)
{
    auto* q = reinterpret_cast<juce::PixelARGB*> (p);
    if (r == bg[0] && gr == bg[1] && b == bg[2])
        q->setARGB (0, 0, 0, 0);
    else
        q->setARGB (255, r, gr, b);
}

// The brighter of a frame pixel and a drawn colour; a transparent pixel stands for the background.
static inline void maxPixel (std::uint8_t* p, std::uint8_t r, std::uint8_t gr, std::uint8_t b, const std::uint8_t* bg)
{
    auto* q = reinterpret_cast<juce::PixelARGB*> (p);
    const bool clear = q->getAlpha() == 0;
    const std::uint8_t r0 = clear ? bg[0] : q->getRed(), g0 = clear ? bg[1] : q->getGreen(), b0 = clear ? bg[2] : q->getBlue();
    setPixel (p, std::max (r0, r), std::max (g0, gr), std::max (b0, b), bg);
}

void WireView::restore (juce::Rectangle<int> b)
{
    b = b.getIntersection ({ 0, 0, pw, ph });
    if (b.isEmpty())
        return;
    juce::Image::BitmapData dst (frame, b.getX(), b.getY(), b.getWidth(), b.getHeight(), juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < b.getHeight(); ++y)
    {
        const size_t o0 = 3 * ((size_t) (y + b.getY()) * (size_t) pw + (size_t) b.getX());
        const std::uint8_t* s = still.data() + o0;
        const std::uint8_t* g = bgRGB.data() + o0;
        auto* p = dst.getLinePointer (y);
        for (int x = 0; x < b.getWidth(); ++x, s += 3, g += 3, p += dst.pixelStride)
            setPixel (p, s[0], s[1], s[2], g);
    }
}

WireView::HeadWork& WireView::headWorkFor (size_t i)
{
    if (headWork.size() < items.size())
        headWork.resize (items.size());
    if (headWork[i] == nullptr)
        headWork[i] = std::make_unique<HeadWork>();
    return *headWork[i];
}

void WireView::drawHead (size_t i, double nowMs, HeadWork& w) const
{
    const Item& it = items[i];
    w.box = {};
    if (it.box.isEmpty())
        return;
    std::array<wire::Hit, 16> hs {};
    for (int k = 0; k < w.count; ++k)
        hs[(size_t) k] = { (nowMs - w.hits[(size_t) k].startMs) * 0.001, w.hits[(size_t) k].vel, w.hits[(size_t) k].rpos, w.hits[(size_t) k].angle };
    w.segs.clear();
    w.flashes.clear();
    const auto& head = (int) i == selItem ? selDrawing.head : it.drawing.head;
    head.draw (hs.data(), w.count, w.segs, w.flashes);

    // the box for this frame: the head as far as it can flex, the bloom, the flashes
    auto b = pixelBox (head.x0, head.y0, head.x1, head.y1, 2.0f * head.flexReach + 12.0f);
    for (const auto& f : w.flashes)
        b = b.getUnion (pixelBox (f.centre.x, f.centre.y, f.centre.x, f.centre.y, 2.8f * f.radius + 2.0f));
    b = b.getIntersection (it.box);
    if (b.isEmpty())
        return;
    boxCanvas (w.canvas, b);
    // antialiased as the drum's still lines (drawDrumLines)
    if (const int ss = drumSupersample(); ss > 1)
    {
        w.fine.reset (b.getWidth() * ss, b.getHeight() * ss, (float) designArea.getX() + (float) b.getX() / builtScale,
                      (float) designArea.getY() + (float) b.getY() / builtScale, builtScale * (float) ss);
        w.fine.draw (w.segs, false);
        w.canvas.maxDownsampled (w.fine, 0, 0, b.getWidth(), b.getHeight(), ss);
    }
    else
        w.canvas.draw (w.segs, false);
    for (const auto& f : w.flashes)
        w.canvas.addFlash (f.centre, f.radius, f.strength);
    w.canvas.bloom();
    w.box = b;
}

juce::Rectangle<int> WireView::blendHead (size_t i, const HeadWork& w, bool fromStill)
{
    const Item& it = items[i];
    const auto b = w.box;
    if (b.isEmpty())
        return {};
    jassert (mode != Mode::kit || it.keepReady); // made before the heads are drawn (drawFrame)
    const bool occluded = mode == Mode::kit && ! it.keep.empty();
    juce::Image::BitmapData dst (frame, b.getX(), b.getY(), b.getWidth(), b.getHeight(), juce::Image::BitmapData::readWrite);
    for (int y = 0; y < b.getHeight(); ++y)
    {
        auto* p = dst.getLinePointer (y);
        const float* keepRow = occluded ? it.keep.data() + (size_t) (y + b.getY() - it.box.getY()) * (size_t) it.box.getWidth()
                                              + (size_t) (b.getX() - it.box.getX())
                                        : nullptr;
        const float* c = w.canvas.pixel (0, y);
        if (fromStill)
        {
            // the still drawing and the head in one pass (one moving head: the DRUM page)
            const size_t o0 = 3 * ((size_t) (y + b.getY()) * (size_t) pw + (size_t) b.getX());
            const std::uint8_t* s = still.data() + o0;
            const std::uint8_t* g = bgRGB.data() + o0;
            for (int x = 0; x < b.getWidth(); ++x, p += dst.pixelStride, c += 3, s += 3, g += 3)
                setPixel (p, std::max (s[0], clip8 (c[0])), std::max (s[1], clip8 (c[1])), std::max (s[2], clip8 (c[2])), g);
            continue;
        }
        const std::uint8_t* g = bgRGB.data() + 3 * ((size_t) (y + b.getY()) * (size_t) pw + (size_t) b.getX());
        for (int x = 0; x < b.getWidth(); ++x, p += dst.pixelStride, c += 3, g += 3)
        {
            if (c[0] < 0.5f && c[1] < 0.5f && c[2] < 0.5f)
                continue;
            const float k = keepRow != nullptr ? keepRow[x] : 1.0f;
            maxPixel (p, clip8 (c[0] * k), clip8 (c[1] * k), clip8 (c[2] * k), g);
        }
    }
    return b;
}

void WireView::setBackdrop (juce::Colour c)
{
    backdrop = c;
    needsBuild = true;
    repaint();
}

void WireView::drawFrame (double nowMs, Moving cymbals)
{
    if (! frame.isValid())
        return;
    const double t0 = juce::Time::getMillisecondCounterHiRes();
    // hits that have stopped moving go
    int n = 0;
    for (int i = 0; i < numHits; ++i)
        if (nowMs - hits[(size_t) i].startMs < kMoveMs && hits[(size_t) i].item >= 0 && hits[(size_t) i].item < (int) items.size())
            hits[(size_t) n++] = hits[(size_t) i];
    numHits = n;

    std::vector<juce::Rectangle<int>> boxes;
    std::array<ActiveHit, 16> mine {};
    if (mode == Mode::drum)
    {
        // one head, always drawn: over the still drawing in its box, and the rest of the last
        // frame's box back to the still drawing; a bass drum's pedal over it (Kris, 2026-11-29)
        for (int k = 0; k < numHits; ++k)
            mine[(size_t) k] = hits[(size_t) k];
        const bool ped = ! items.empty() && items[0].pedal && ! items[0].pedalBox.isEmpty();
        if (ped)
            restore (items[0].pedalBox);
        juce::Rectangle<int> b;
        if (! items.empty())
        {
            auto& w = headWorkFor (0);
            w.hits = mine;
            w.count = numHits;
            drawHead (0, nowMs, w);
            b = blendHead (0, w, true);
        }
        for (const auto& old : drawnBoxes)
        {
            juce::RectangleList<int> rest (old);
            rest.subtract (b);
            if (ped)
                rest.subtract (items[0].pedalBox);
            for (const auto& r : rest)
                restore (r);
        }
        std::vector<juce::Rectangle<int>> dirty (drawnBoxes);
        dirty.push_back (b);
        drawnBoxes.clear();
        if (! b.isEmpty())
            drawnBoxes.push_back (b);
        if (ped)
        {
            drawPedal (0, pedalSwingOf (0, nowMs));
            dirty.push_back (items[0].pedalBox);
            drawnBoxes.push_back (items[0].pedalBox);
        }
        repaintBoxes (dirty);
        frameMs = juce::Time::getMillisecondCounterHiRes() - t0;
        countFrame();
        return;
    }
    // the cymbals and the hi-hat pedal that move: their layers again, the still drawing composed
    // again over their boxes; then the kick pedals: a swinging one's box (or one that swung last
    // frame) back to the still drawing, then every pedal over what was restored, then the heads
    // the cymbals' layers due and the moving heads drawn at once; then, in order, into the frame
    const auto due = cymbalsDue (nowMs, cymbals);
    prepareLayers (due);
    std::vector<size_t> heads;
    for (size_t i = 0; i < items.size(); ++i)
    {
        int count = 0;
        for (int k = 0; k < numHits; ++k)
            if (hits[(size_t) k].item == (int) i && count < (int) mine.size())
                mine[(size_t) count++] = hits[(size_t) k];
        if (count == 0 || items[i].box.isEmpty())
            continue;
        auto& w = headWorkFor (i);
        w.hits = mine;
        w.count = count;
        if (! items[i].keepReady)
        {
            items[i].keep = keepFor (i, items[i].box);
            items[i].keepReady = true;
        }
        heads.push_back (i);
    }
    std::vector<std::function<void()>> jobs;
    for (const auto i : due)
        jobs.push_back ([this, i, nowMs] { drawLayer (i, nowMs, *layerWork[i]); });
    for (const auto i : heads)
        jobs.push_back ([this, i, nowMs] { drawHead (i, nowMs, *headWork[i]); });
    runAtOnce (jobs);

    std::vector<juce::Rectangle<int>> restored (drawnBoxes);
    for (const auto& b : composeLayers (due))
        restored.push_back (b);
    for (size_t i = 0; i < items.size(); ++i)
        if (items[i].pedal && (pedalSwingOf (i, nowMs) > 0.0 || items[i].pedalDrawn > 0.0))
            restored.push_back (items[i].pedalBox);
    for (const auto& b : restored)
        restore (b);
    drawPedals (restored, nowMs);
    for (size_t i = 0; i < items.size(); ++i)
        if (items[i].pedal && items[i].pedalDrawn > 0.0)
            boxes.push_back (items[i].pedalBox);
    for (const auto i : heads)
        if (const auto b = blendHead (i, *headWork[i], false); ! b.isEmpty())
            boxes.push_back (b);
    std::vector<juce::Rectangle<int>> dirty (restored);
    dirty.insert (dirty.end(), boxes.begin(), boxes.end());
    drawnBoxes = std::move (boxes);
    repaintBoxes (dirty);
    frameMs = juce::Time::getMillisecondCounterHiRes() - t0;
    countFrame();
}

// Each box drawn repainted on its own (design units, a unit more round it), not their union.
void WireView::repaintBoxes (const std::vector<juce::Rectangle<int>>& boxes)
{
    juce::RectangleList<int> area;
    for (const auto& b : boxes)
        if (! b.isEmpty())
            area.addWithoutMerging ((b.toFloat() / builtScale).getSmallestIntegerContainer().expanded (1));
    area.consolidate();
    for (const auto& r : area)
        repaint (r);
}

double WireView::clockMs() const noexcept
{
    return testClockMs >= 0.0 ? testClockMs : juce::Time::getMillisecondCounterHiRes();
}

void WireView::countFrame() noexcept
{
    ++stats.frames;
    stats.frameMs += frameMs;
    stats.frameMsMax = std::max (stats.frameMsMax, frameMs);
}

// ---------------------------------------------------------------------------------------------
double WireView::pedalSwingOf (size_t i, double nowMs) const
{
    double s = 0.0;
    for (int k = 0; k < numHits; ++k)
        if (hits[(size_t) k].item == (int) i)
            s = std::max (s, wire::pedalSwing ((nowMs - hits[(size_t) k].startMs) * 0.001));
    return s;
}

void WireView::drawPedal (size_t i, double swing)
{
    Item& it = items[i];
    const auto b = it.pedalBox;
    if (b.isEmpty())
        return;
    if (! it.pedalKeepReady)
    {
        it.pedalKeep = keepFor (i, b);
        it.pedalKeepReady = true;
    }
    wire::DrumDrawing parts;
    wire::addKickPedal (parts, it.pedalKick, it.pedalCam, (int) i == selItem ? 1.0 : 0.0, swing, wire::PedalParts::moving);
    boxCanvas (b);
    canvas.draw (parts.segments, false);
    canvas.bloom();
    juce::Image::BitmapData dst (frame, b.getX(), b.getY(), b.getWidth(), b.getHeight(), juce::Image::BitmapData::readWrite);
    for (int y = 0; y < b.getHeight(); ++y)
    {
        auto* p = dst.getLinePointer (y);
        const float* keepRow = it.pedalKeep.data() + (size_t) y * (size_t) b.getWidth();
        const float* c = canvas.pixel (0, y);
        const std::uint8_t* g = bgRGB.data() + 3 * ((size_t) (y + b.getY()) * (size_t) pw + (size_t) b.getX());
        for (int x = 0; x < b.getWidth(); ++x, p += dst.pixelStride, c += 3, g += 3)
        {
            if (c[0] < 0.5f && c[1] < 0.5f && c[2] < 0.5f)
                continue;
            const float k = keepRow[x];
            maxPixel (p, clip8 (c[0] * k), clip8 (c[1] * k), clip8 (c[2] * k), g);
        }
    }
    it.pedalDrawn = swing;
}

void WireView::drawPedals (const std::vector<juce::Rectangle<int>>& restored, double nowMs)
{
    if (mode != Mode::kit || ! frame.isValid())
        return;
    for (size_t i = 0; i < items.size(); ++i)
    {
        if (! items[i].pedal)
            continue;
        const double s = pedalSwingOf (i, nowMs);
        bool touched = s > 0.0 || items[i].pedalDrawn > 0.0;
        for (const auto& b : restored)
            touched = touched || b.intersects (items[i].pedalBox);
        if (touched)
            drawPedal (i, s);
    }
}

// ---------------------------------------------------------------------------------------------
int WireView::itemAt (juce::Point<float> p) const
{
    for (size_t i = items.size(); i-- > 0;) // near first; a cymbal by its outline (the hats: both)
    {
        const auto& it = items[i];
        if (it.kind == ItemKind::hatPedal)
            continue;
        if (insideConvex (it.kind == ItemKind::cymbal ? it.cymbal.silhouette : it.drawing.silhouette, p))
            return (int) i;
    }
    return -1;
}

void WireView::mouseMove (const juce::MouseEvent& e)
{
    if (mode != Mode::kit)
        return;
    const bool over = itemAt (e.position + designArea.getPosition().toFloat()) >= 0;
    setMouseCursor (over ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void WireView::mouseUp (const juce::MouseEvent& e)
{
    if (mode != Mode::kit || ! e.mouseWasClicked())
        return;
    if (editCamera && onHatPedalClicked)
    {
        // a hi-hat's pedal: within reach of its footboard's middle, on the floor
        const auto m = e.position + designArea.getPosition().toFloat();
        for (const auto& q : wire::cymbalPositions())
        {
            wire::HiHatPedalPlace hp;
            if (! q.pedal || cymbalSlots.empty() || ! wire::kitCymbalPedal (q.kitCymbal, hp))
                continue;
            bool hats = false;
            for (size_t s = 0; s < cymbalSlots.size() && s < wire::cymbalPositions().size(); ++s)
                hats = hats || (wire::cymbalPositions()[s].kitCymbal == q.kitCymbal && cymbalSlots[s].wire != nullptr && cymbalSlots[s].wire->hiHat());
            if (! hats)
                continue;
            const double h = hp.headingDeg * 3.14159265358979 / 180;
            const auto c = projectKit (hp.x + 6 * std::sin (h), hp.y - 6 * std::cos (h), 1.0);   // the heel toward the drummer, turned right by +
            if (m.getDistanceFrom (c) < 34.0f)
            {
                onHatPedalClicked (q.kitCymbal);
                return;
            }
        }
    }
    const int i = itemAt (e.position + designArea.getPosition().toFloat());
    if (i < 0)
        return;
    const auto& it = items[(size_t) i];
    if (it.kind == ItemKind::cymbal)
    {
        if (onCymbalClicked)
            onCymbalClicked (wire::cymbalPositions()[(size_t) it.position].kitCymbal);
        return;
    }
    if (onDrumClicked)
        onDrumClicked (it.drum);
}

wire::Camera WireView::kitCam() const
{
    if (editCamera && side != 0)
        return wire::kitSideCamera (side);
    return editCamera ? wire::kitEditCamera() : wire::kitCamera();
}

// A drum drawn at its drawn size (KitItem::drawScale): about its head's centre, a bass drum or floor tom about
// the floor under it (it stays on the floor).
wire::Camera WireView::itemCamera (const wire::KitItem& item) const
{
    const auto& C = item.spec.C;
    const bool floor = item.spec.kind == wire::Kind::kick || item.spec.kind == wire::Kind::floor;
    return kitCam().scaledAbout (floor ? wire::V3 { C.x, C.y, 0 } : C, item.drawScale);
}

void WireView::setEditCamera (bool on)
{
    if (on == editCamera)
        return;
    editCamera = on;
    for (auto& c : cymbalSlots)
    {
        c.wire.reset();
        c.numHits = 0;
    }
    needsBuild = true;
    repaint();
}

void WireView::setSideView (int s)
{
    if (s == side)
        return;
    side = s;
    for (auto& c : cymbalSlots)
    {
        c.wire.reset();
        c.numHits = 0;
    }
    needsBuild = true;
    repaint();
}

juce::Point<float> WireView::projectKit (double x, double y, double z) const
{
    const auto p = kitCam().project ({ x, y, z });
    return { (float) p.x, (float) p.y };   // the editor's design units
}

} // namespace tympanis::ui
