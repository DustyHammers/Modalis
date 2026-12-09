#include "WireView.h"

#include <algorithm>
#include <cmath>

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
    setOpaque (true);
    setInterceptsMouseClicks (mode == Mode::kit, false);
}

WireView::WireView (const Assets& a, juce::Rectangle<int> areaIn) : assets (a), mode (Mode::small), designArea (areaIn), placed (true)
{
    setOpaque (true);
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
    const double now = juce::Time::getMillisecondCounterHiRes();
    ActiveHit h { item, now - ageSeconds * 1000.0, (double) juce::jlimit (0.0f, 1.0f, velocity), juce::jlimit (0.0, 1.0, rpos), angle, beater };
    if (numHits < (int) hits.size())
        hits[(size_t) numHits++] = h;
    else
        *std::min_element (hits.begin(), hits.end(), [] (const ActiveHit& a, const ActiveHit& b) { return a.startMs < b.startMs; }) = h;
    if (! needsBuild && frame.isValid())
    {
        drawFrame (now);
        if (! isTimerRunning())
            startTimerHz (30);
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
            cymbalSlots[p].wire = std::make_unique<wire::KitCymbalWire> (positions[p], cymbalSlots[p].preset, wire::kitCamera());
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

void WireView::strikeCymbal (int kitCymbal, float position, float velocity, bool shoulder, bool rim, double ageSeconds, double random01)
{
    if (mode != Mode::kit)
        return;
    const int p = wire::positionOfKitCymbal (kitCymbal);
    makeCymbalWires();
    if (p < 0 || (size_t) p >= cymbalSlots.size() || cymbalSlots[(size_t) p].wire == nullptr)
        return;
    auto& slot = cymbalSlots[(size_t) p];
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (slot.numHits == (int) slot.hits.size()) // the oldest goes (as Cymbalis's page)
    {
        std::move (slot.hits.begin() + 1, slot.hits.end(), slot.hits.begin());
        --slot.numHits;
    }
    slot.hits[(size_t) slot.numHits++] = slot.wire->makeHit (position, velocity, shoulder, rim, now - ageSeconds * 1000.0,
                                                                random01 >= 0.0 ? random01 : random.nextDouble());
    if (! needsBuild && frame.isValid())
    {
        drawFrame (now);
        if (! isTimerRunning())
            startTimerHz (30);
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
    if (mode == Mode::kit && ! needsBuild && frame.isValid())
        drawFrame (juce::Time::getMillisecondCounterHiRes()); // the layers whose highlight changed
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
// times what the drums and cymbals in front leave of it.
void WireView::drawLayer (size_t i, double nowMs)
{
    Item& it = items[i];
    const auto b = it.box;
    auto& slot = cymbalSlots[(size_t) it.position];
    const bool sel = layerSelected (it);
    it.layerSel = sel;
    it.drawnOpening = slot.opening;
    it.wasMoving = false;
    if (b.isEmpty() || slot.wire == nullptr)
    {
        it.layer.clear();
        return;
    }
    if (! it.keepReady)
    {
        it.keep = keepFor (i, b);
        it.keepReady = true;
    }
    boxCanvas (b);
    if (it.kind == ItemKind::cymbal)
    {
        it.wasMoving = slot.wire->draw (slot.hits.data(), slot.numHits, nowMs, slot.opening, sel ? 1.0 : 0.0, layerDrawing);
        if (! it.under.empty())
        {
            // what the top cymbal and its hardware leave of the kit behind, where they are now
            it.topKeep.assign ((size_t) b.getWidth() * (size_t) b.getHeight(), 1.0f);
            canvas.occlude (layerDrawing.clears, 0.92f, it.topKeep);
        }
        canvas.draw (layerDrawing.segments, false);
        canvas.darken (layerDrawing.clears, 0.92f);
        canvas.draw (layerDrawing.segments2, false);
        canvas.bloom();
        for (const auto& f : layerDrawing.flashes)
            canvas.addFlash (f.centre, f.radius, f.strength);
    }
    else
    {
        float x0, y0, x1, y1;
        wire::drawHiHatPedal (wire::kHiHatPedal, wire::kitCamera(), slot.opening, sel ? 1.0 : 0.0, segs, x0, y0, x1, y1);
        canvas.draw (segs, false);
        canvas.bloom();
    }
    const size_t n = (size_t) b.getWidth() * (size_t) b.getHeight();
    it.layer.resize (3 * n);
    for (int y = 0; y < b.getHeight(); ++y)
    {
        const float* c = canvas.pixel (0, y);
        const float* k = it.keep.data() + (size_t) y * (size_t) b.getWidth();
        std::uint8_t* d = it.layer.data() + 3 * (size_t) y * (size_t) b.getWidth();
        for (int x = 0; x < b.getWidth(); ++x, c += 3, d += 3)
        {
            d[0] = clip8 (c[0] * k[x]);
            d[1] = clip8 (c[1] * k[x]);
            d[2] = clip8 (c[2] * k[x]);
        }
    }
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

// The cymbals and pedal that move (or moved in the last frame, or whose opening or highlight changed)
// drawn again, the still drawing composed again over their boxes; their boxes.
std::vector<juce::Rectangle<int>> WireView::updateCymbals (double nowMs)
{
    std::vector<juce::Rectangle<int>> boxes;
    if (mode != Mode::kit)
        return boxes;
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
        const bool redraw = (it.kind == ItemKind::cymbal && (slot.numHits > 0 || it.wasMoving))
                            || std::abs (slot.opening - it.drawnOpening) > 1.0e-3 || layerSelected (it) != it.layerSel;
        if (! redraw)
            continue;
        drawLayer (i, nowMs);
        boxes.push_back (it.box);
    }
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
        build (scale);
    drawFrame (juce::Time::getMillisecondCounterHiRes());
}

void WireView::paint (juce::Graphics& g)
{
    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (needsBuild || std::abs (scale - builtScale) > 1.0e-3f || ! frame.isValid())
    {
        build (scale);
        drawFrame (juce::Time::getMillisecondCounterHiRes());
        if ((numHits > 0 || cymbalsAnimating()) && ! isTimerRunning())
            startTimerHz (30);
    }
    g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
    g.drawImage (frame, juce::Rectangle<float> (0.0f, 0.0f, (float) pw / builtScale, (float) ph / builtScale));
}

void WireView::timerCallback()
{
    drawFrame (juce::Time::getMillisecondCounterHiRes());
    if (numHits == 0 && ! cymbalsAnimating())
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
void WireView::boxCanvas (juce::Rectangle<int> b)
{
    canvas.reset (b.getWidth(), b.getHeight(), (float) designArea.getX() + (float) b.getX() / builtScale,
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
        }
    }
    return keep;
}

// A drum's lines into the canvas: its own, then the side layer only outside its body; and its
// head at rest.
void WireView::drawDrumLines (const wire::DrumDrawing& dr, bool withHead)
{
    canvas.draw (dr.segments, false);
    mask.resize ((size_t) canvas.width() * (size_t) canvas.height(), 0.0f);
    canvas.fillMask (dr.bodyHull, mask);
    canvas.draw (dr.segments, true, mask.data());
    canvas.clearMask (dr.bodyHull, mask);
    if (withHead && dr.headVisible)
    {
        segs.clear();
        flashes.clear();
        dr.head.draw (nullptr, 0, segs, flashes);
        canvas.draw (segs, false);
    }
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
        const auto cam = wire::kitCamera();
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
            it.drawing = wire::drawDrum (spec, cam, 0.0, finish);
            if (layout[k].spec.kind == wire::Kind::kick)
            {
                // its pedal: the fixed parts with the drum; the moving parts over the frame
                auto ks = wire::kitSpec (layout[k], 0.0);
                ks.beaterDrop = beaterDrops[(size_t) layout[k].drum];
                wire::setHeads (ks, calfHeads[(size_t) layout[k].drum], feltBeaters[(size_t) layout[k].drum]);
                wire::addKickPedal (it.drawing, ks, cam, 0.0, 0.0, wire::PedalParts::fixed);
                it.pedal = true;
                it.pedalKick = ks;
                it.pedalCam = cam;
            }
            it.drawing.depth += layout[k].depthBias;
            it.depth = it.drawing.depth;
            items.push_back (std::move (it));
        }
        // the cymbals at their positions (the kit cymbals with a preset, on), at rest or as the hats
        // stand open; the hi-hat's pedal with a position that plays a hi-hat
        makeCymbalWires();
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
                ped.depth = wire::hiHatPedalDepth (wire::kHiHatPedal, cam);
                ped.drawnOpening = -1.0;
                items.push_back (std::move (ped));
            }
        }
        std::stable_sort (items.begin(), items.end(), [] (const Item& a, const Item& b) { return a.depth > b.depth; });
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

    // far first: each kit drum hides what is behind it, then its lines (the DRUM page's head is
    // drawn with the moving frames); a cymbal only hides here (with its rim, its hardware, the hats'
    // top cymbal), its lines are its layer's, as the hi-hat pedal's
    for (auto& it : items)
    {
        if (it.kind != ItemKind::drum)
        {
            it.keepReady = false;
            it.layer.clear();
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
                    wire::drawHiHatPedal (wire::kHiHatPedal, wire::kitCamera(), o, 0.0, parts, a0, b0, a1, b1);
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
        g.fillAll (palette::background);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        if (assets.background.isValid())
            g.drawImageTransformed (assets.background,
                                    juce::AffineTransform::translation ((float) -designArea.getX(), (float) -designArea.getY()).scaled (builtScale));
    }
    base.assign ((size_t) pw * (size_t) ph * 3, 0);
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
        const double now = juce::Time::getMillisecondCounterHiRes();
        for (size_t i = 0; i < items.size(); ++i)
            if (items[i].kind != ItemKind::drum)
                drawLayer (i, now);
        compose ({ 0, 0, pw, ph });
    }
    restore ({ 0, 0, pw, ph });
    if (mode == Mode::kit)
    {
        applySelection();
        drawPedals ({ juce::Rectangle<int> (0, 0, pw, ph) }, juce::Time::getMillisecondCounterHiRes());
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
        selDrawing = wire::drawDrum (spec, wire::kitCamera(), 1.0, finish);
        if (kit.spec.kind == wire::Kind::kick)
        {
            auto ks = wire::kitSpec (kit, 0.0);
            wire::setHeads (ks, calfHeads[(size_t) kit.drum], feltBeaters[(size_t) kit.drum]);
            wire::addKickPedal (selDrawing, ks, wire::kitCamera(), 1.0, 0.0, wire::PedalParts::fixed);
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
        drawPedals (restored, juce::Time::getMillisecondCounterHiRes());
    }
    drawnBoxes.clear();
    if (numHits > 0 || cymbalsAnimating())
        drawFrame (juce::Time::getMillisecondCounterHiRes());
    repaint ((dirty.toFloat() / builtScale).getSmallestIntegerContainer().expanded (1));
    stillMs = juce::Time::getMillisecondCounterHiRes() - t0;
}

void WireView::restore (juce::Rectangle<int> b)
{
    b = b.getIntersection ({ 0, 0, pw, ph });
    if (b.isEmpty())
        return;
    juce::Image::BitmapData dst (frame, b.getX(), b.getY(), b.getWidth(), b.getHeight(), juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < b.getHeight(); ++y)
    {
        const std::uint8_t* s = still.data() + 3 * ((size_t) (y + b.getY()) * (size_t) pw + (size_t) b.getX());
        auto* p = dst.getLinePointer (y);
        for (int x = 0; x < b.getWidth(); ++x, s += 3, p += dst.pixelStride)
            reinterpret_cast<juce::PixelARGB*> (p)->setARGB (255, s[0], s[1], s[2]);
    }
}

juce::Rectangle<int> WireView::overlay (size_t i, const ActiveHit* active, int count, double nowMs, bool fromStill)
{
    Item& it = items[i];
    if (it.box.isEmpty())
        return {};
    std::array<wire::Hit, 16> hs {};
    for (int k = 0; k < count; ++k)
        hs[(size_t) k] = { (nowMs - active[k].startMs) * 0.001, active[k].vel, active[k].rpos, active[k].angle };
    segs.clear();
    flashes.clear();
    const auto& head = (int) i == selItem ? selDrawing.head : it.drawing.head;
    head.draw (hs.data(), count, segs, flashes);

    // the box for this frame: the head as far as it can flex, the bloom, the flashes
    auto b = pixelBox (head.x0, head.y0, head.x1, head.y1, 2.0f * head.flexReach + 12.0f);
    for (const auto& f : flashes)
        b = b.getUnion (pixelBox (f.centre.x, f.centre.y, f.centre.x, f.centre.y, 2.8f * f.radius + 2.0f));
    b = b.getIntersection (it.box);
    if (b.isEmpty())
        return {};
    if (mode == Mode::kit && ! it.keepReady)
    {
        it.keep = keepFor (i, it.box);
        it.keepReady = true;
    }
    boxCanvas (b);
    canvas.draw (segs, false);
    for (const auto& f : flashes)
        canvas.addFlash (f.centre, f.radius, f.strength);
    canvas.bloom();
    const bool occluded = mode == Mode::kit && ! it.keep.empty();
    juce::Image::BitmapData dst (frame, b.getX(), b.getY(), b.getWidth(), b.getHeight(), juce::Image::BitmapData::readWrite);
    for (int y = 0; y < b.getHeight(); ++y)
    {
        auto* p = dst.getLinePointer (y);
        const float* keepRow = occluded ? it.keep.data() + (size_t) (y + b.getY() - it.box.getY()) * (size_t) it.box.getWidth()
                                              + (size_t) (b.getX() - it.box.getX())
                                        : nullptr;
        const float* c = canvas.pixel (0, y);
        if (fromStill)
        {
            // the still drawing and the head in one pass (one moving head: the DRUM page)
            const std::uint8_t* s = still.data() + 3 * ((size_t) (y + b.getY()) * (size_t) pw + (size_t) b.getX());
            for (int x = 0; x < b.getWidth(); ++x, p += dst.pixelStride, c += 3, s += 3)
                reinterpret_cast<juce::PixelARGB*> (p)->setARGB (255, std::max (s[0], clip8 (c[0])), std::max (s[1], clip8 (c[1])),
                                                                 std::max (s[2], clip8 (c[2])));
            continue;
        }
        for (int x = 0; x < b.getWidth(); ++x, p += dst.pixelStride, c += 3)
        {
            if (c[0] < 0.5f && c[1] < 0.5f && c[2] < 0.5f)
                continue;
            const float k = keepRow != nullptr ? keepRow[x] : 1.0f;
            auto* q = reinterpret_cast<juce::PixelARGB*> (p);
            q->setARGB (255, std::max (q->getRed(), clip8 (c[0] * k)), std::max (q->getGreen(), clip8 (c[1] * k)),
                        std::max (q->getBlue(), clip8 (c[2] * k)));
        }
    }
    return b;
}

void WireView::drawFrame (double nowMs)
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
        const auto b = items.empty() ? juce::Rectangle<int>() : overlay (0, mine.data(), numHits, nowMs, true);
        for (const auto& old : drawnBoxes)
        {
            juce::RectangleList<int> rest (old);
            rest.subtract (b);
            if (ped)
                rest.subtract (items[0].pedalBox);
            for (const auto& r : rest)
                restore (r);
        }
        juce::Rectangle<int> dirty = b;
        for (const auto& old : drawnBoxes)
            dirty = dirty.getUnion (old);
        drawnBoxes.clear();
        if (! b.isEmpty())
            drawnBoxes.push_back (b);
        if (ped)
        {
            drawPedal (0, pedalSwingOf (0, nowMs));
            dirty = dirty.getUnion (items[0].pedalBox);
            drawnBoxes.push_back (items[0].pedalBox);
        }
        if (! dirty.isEmpty())
            repaint ((dirty.toFloat() / builtScale).getSmallestIntegerContainer().expanded (1));
        frameMs = juce::Time::getMillisecondCounterHiRes() - t0;
        return;
    }
    // the cymbals and the hi-hat pedal that move: their layers again, the still drawing composed
    // again over their boxes; then the kick pedals: a swinging one's box (or one that swung last
    // frame) back to the still drawing, then every pedal over what was restored, then the heads
    std::vector<juce::Rectangle<int>> restored (drawnBoxes);
    for (const auto& b : updateCymbals (nowMs))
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
    for (size_t i = 0; i < items.size(); ++i)
    {
        int count = 0;
        for (int k = 0; k < numHits; ++k)
            if (hits[(size_t) k].item == (int) i)
                mine[(size_t) count++] = hits[(size_t) k];
        if (count == 0)
            continue;
        if (const auto b = overlay (i, mine.data(), count, nowMs, false); ! b.isEmpty())
            boxes.push_back (b);
    }
    juce::Rectangle<int> dirty;
    for (const auto& b : restored)
        dirty = dirty.getUnion (b);
    for (const auto& b : boxes)
        dirty = dirty.getUnion (b);
    drawnBoxes = std::move (boxes);
    if (! dirty.isEmpty())
        repaint ((dirty.toFloat() / builtScale).getSmallestIntegerContainer().expanded (1));
    frameMs = juce::Time::getMillisecondCounterHiRes() - t0;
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
        for (int x = 0; x < b.getWidth(); ++x, p += dst.pixelStride, c += 3)
        {
            if (c[0] < 0.5f && c[1] < 0.5f && c[2] < 0.5f)
                continue;
            auto* q = reinterpret_cast<juce::PixelARGB*> (p);
            const float k = keepRow[x];
            q->setARGB (255, std::max (q->getRed(), clip8 (c[0] * k)), std::max (q->getGreen(), clip8 (c[1] * k)),
                        std::max (q->getBlue(), clip8 (c[2] * k)));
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

} // namespace tympanis::ui
