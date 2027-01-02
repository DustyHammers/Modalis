#include "WireView.h"

#include <atomic>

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
    if (const char* b = std::getenv ("MODALIS_MOCK_KITAREA_BOTTOM"))   // MOCKUP: the kit view taller, the floor in front shown
        return { 80, 160, 1440, std::atoi (b) - 160 };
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

// The lugs' tint: as the HEADS switch, a rebuild where the drum shown or the kit changes.
void WireView::setLugTurns (const std::array<wire::LugTurns, wire::kDrumCount>& turnsIn)
{
    bool same = true, shownChanged = false;
    const auto sd = (size_t) juce::jlimit (0, wire::kDrumCount - 1, shownDrum);
    for (size_t d = 0; d < turnsIn.size(); ++d)
        if (! wire::sameTurns (turnsIn[d], lugTurns[d]))
        {
            same = false;
            shownChanged = shownChanged || d == sd;
        }
    if (same)
        return;
    lugTurns = turnsIn;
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
        {
            cymbalSlots[p].wire = std::make_unique<wire::KitCymbalWire> (positions[p], cymbalSlots[p].preset,
                                                                          kitCam().scaledAbout (positions[p].centre, positions[p].drawScale));
            cymbalSlots[p].wire->setJingles (cymbalSlots[p].jingleOn, cymbalSlots[p].jingleShakes);
        }
}

void WireView::setCymbalJingles (int kitCymbal, const bool* ringOn, const float* shakes)
{
    const int p = wire::positionOfKitCymbal (kitCymbal);
    if (p < 0 || (size_t) p >= cymbalSlots.size())
        return;
    auto& slot = cymbalSlots[(size_t) p];
    auto on = slot.jingleOn;
    auto next = slot.jingleShakes;
    for (size_t r = 0; r < on.size(); ++r)
        on[r] = ringOn != nullptr && ringOn[r];
    for (size_t k = 0; k < next.size(); ++k)
        next[k] = on[k / (size_t) wire::KitCymbalWire::kJinglePairs] && shakes != nullptr ? juce::jlimit (0.0f, 1.5f, shakes[k]) : 0.0f;
    if (on == slot.jingleOn && next == slot.jingleShakes)
        return;
    slot.jingleSwitched = slot.jingleSwitched || on != slot.jingleOn;
    slot.jingleOn = on;
    slot.jingleShakes = next;
    if (slot.wire != nullptr)
        slot.wire->setJingles (on, next);
    if (mode == Mode::kit && ! needsBuild && frame.isValid() && cymbalsAnimating() && ! isTimerRunning())
        startTimerHz (30);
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
    if (it.kind == ItemKind::cymbal)
        slot.jingleSwitched = false;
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
            for (const auto& l : layerDrawing.more) // the clutch and rod
                cv.occlude (l.clears, 0.92f, it.topKeep);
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
        const bool moves = (it.kind == ItemKind::cymbal && (slot.numHits > 0 || it.wasMoving || slot.jingleSwitched))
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
            && (it.wasMoving || std::abs (cymbalSlots[(size_t) it.position].opening - it.drawnOpening) > 1.0e-3 || layerSelected (it) != it.layerSel
                || (it.kind == ItemKind::cymbal && cymbalSlots[(size_t) it.position].jingleSwitched)))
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

// ---- MOCKUP (scratch): hardware on the KIT page, MODALIS_MOCK_HW = 1 posts and tripods, 2 fading posts and floor
// rings, 3 floor shadows and a pool of light, 4 fading posts with shadows and the pool
namespace
{
double mockFloorZ()
{
    for (const auto& k : wire::kitLayout())
        if (k.spec.kind == wire::Kind::kick)
            return k.spec.C.z - k.spec.r - k.spec.riser;
    return 0.0;
}
// the top of a bass drum under (x, y) in the kit, or below the floor if none
std::vector<wire::DrumSpec> mockKicks;
double kickTopAt (double x, double y)
{
    double best = -1e9;
    for (const auto& k : mockKicks)
    {
        const auto a = wire::normalised (k.axis);
        const wire::V3 p { x, y, k.C.z };
        const double t = wire::dot (p - k.C, a * -1.0);
        if (t < 0.0 || t > k.d)
            continue;
        const auto onAxis = k.C - a * t;
        const double dx = std::hypot (p.x - onAxis.x, p.y - onAxis.y);
        if (dx < k.r * 0.92)
            best = std::max (best, k.C.z + std::sqrt (k.r * k.r - dx * dx));
    }
    return best;
}
bool gMockFitting = false;   // MOCKUP: building again at the fitted kit camera
int mockHw()
{
    return wire::hardwareStyle();   // the drawn hardware on (71) unless MODALIS_MOCK_HW says otherwise
}
// a line from a to b in world inches, drawn by cam, its brightness from ca (at a) to cb (at b) in n pieces
std::vector<wire::V3>* gStandPts = nullptr;   // MOCKUP: set while a stand is built: its points, for the drums it passes
float gFadeBottom = 1e9f;                      // MOCKUP: the view's bottom (design units): stands fade out over the 70 above it
float gFadeTop = -1e9f;                        // MOCKUP: the view's top: lines fade out over the 90 below it
std::vector<std::pair<wire::V3, wire::V3>>* gStandLines = nullptr;   // MOCKUP: set while a stand is built: its lines in 3D
void hwLine (std::vector<wire::Segment>& out, const wire::Camera& cam, wire::V3 a, wire::V3 b, float ca, float cb, int n = 1,
             wire::Rgb tint = { 1.0f, 1.0f, 1.0f }, float width = 1.0f)
{
    if (gStandPts != nullptr)
        for (int i = 0; i <= 8; ++i)
            gStandPts->push_back (a + (b - a) * (i / 8.0));
    if (gStandLines != nullptr)
        gStandLines->push_back ({ a, b });
    for (int i = 0; i < n; ++i)
    {
        const double t0 = (double) i / n, t1 = (double) (i + 1) / n;
        float c = (float) (ca + (cb - ca) * (t0 + t1) * 0.5);
        const auto pa = cam.project (a + (b - a) * t0), pb = cam.project (a + (b - a) * t1);
        c *= juce::jlimit (0.0f, 1.0f, (gFadeBottom - 0.5f * (pa.y + pb.y)) / 70.0f);
        c *= juce::jlimit (0.0f, 1.0f, (0.5f * (pa.y + pb.y) - gFadeTop) / 90.0f);
        if (c < 1.0f)
            continue;
        out.push_back ({ pa, pb, { c * tint.r, c * tint.g, c * tint.b }, width, false });
    }
}
void hwRing (std::vector<wire::Segment>& out, const wire::Camera& cam, wire::V3 c, double r, float bright, int n = 40)
{
    bright *= juce::jlimit (0.0f, 1.0f, (gFadeBottom - cam.project (c).y) / 70.0f);
    if (bright < 1.0f)
        return;
    for (int i = 0; i < n; ++i)
    {
        const double a0 = juce::MathConstants<double>::twoPi * i / n, a1 = juce::MathConstants<double>::twoPi * (i + 1) / n;
        out.push_back ({ cam.project (c + wire::V3 { r * std::cos (a0), r * std::sin (a0), 0 }),
                         cam.project (c + wire::V3 { r * std::cos (a1), r * std::sin (a1), 0 }), { bright, bright, bright }, 1.0f, false });
    }
}
// a stand from `top` straight down to the floor (z = fz), in the chosen style
// stands of light, round 3 (MODALIS_MOCK_HW 41 .. 46): 41 a thick glowing beam, 42 a thick glass tube, 43 straight and
// segmented (telescoping, lit joints), 44 angled and segmented, 45 the same thick and glowing, 46 the same as glass tubes
enum class StandKind { cymbal, tomOnKick, standing, floorTom, gong };
struct LightPen
{
    const wire::Camera& cam;
    std::vector<wire::Segment>& out;
    int style;
    const wire::Rgb warm { 1.0f, 0.9f, 0.74f };
    bool thick() const { return style == 41 || style == 45; }
    bool tube() const { return style == 42 || style == 46; }
    // one length of light from a to b, brightness ca .. cb, in the style's thickness
    void beam (wire::V3 a, wire::V3 b, float ca, float cb, int n = 10) const
    {
        auto d = b - a;
        // a sideways vector, level and across the line (across x for an upright one)
        wire::V3 side { -d.y, d.x, 0 };
        if (wire::length (side) < 1e-6) side = { 1, 0, 0 };
        side = wire::normalised (side);
        if (tube())
        {
            hwLine (out, cam, a - side * 1.3, b - side * 1.3, ca * 0.7f, cb * 0.7f, n, warm, 1.6f);
            hwLine (out, cam, a + side * 1.3, b + side * 1.3, ca * 0.7f, cb * 0.7f, n, warm, 1.6f);
            hwLine (out, cam, a, b, ca * 0.28f, cb * 0.28f, n, warm, 1.0f);
        }
        else if (thick())
        {
            hwLine (out, cam, a, b, ca * 1.15f, cb * 1.15f, n, warm, 2.4f);
            hwLine (out, cam, a - side * 0.9, b - side * 0.9, ca * 0.35f, cb * 0.35f, n, warm, 1.4f);
            hwLine (out, cam, a + side * 0.9, b + side * 0.9, ca * 0.35f, cb * 0.35f, n, warm, 1.4f);
        }
        else
            hwLine (out, cam, a, b, ca, cb, n, warm, 1.3f);
    }
    // a joint: a bright collar round the stand
    void joint (wire::V3 c, double r = 1.5) const { hwRing (out, cam, c, tube() ? 2.0 : r, thick() ? 260.0f : 220.0f, 16); }
    // a post from a to b in telescoping sections: the lower one to `split`, a joint, then the upper; gaps at the joint
    void sections (wire::V3 a, wire::V3 b, double split, float ca, float cb) const
    {
        const auto m = a + (b - a) * split, dir = wire::normalised (b - a);
        const float cm = ca + (cb - ca) * (float) split;
        beam (a, m - dir * 0.5, ca, cm, 8);
        joint (m);
        beam (m + dir * 0.5, b, cm, cb, 8);
    }
    // three legs from a hub down to the floor, turned by deg
    void tripod (wire::V3 hub, double fz, double r, double deg, float c, std::vector<wire::V3>* feet) const
    {
        for (int k = 0; k < 3; ++k)
        {
            const double a = juce::degreesToRadians (deg + 120.0 * k);
            const wire::V3 foot { hub.x + r * std::cos (a), hub.y + r * std::sin (a), fz };
            beam (hub, foot, c, c * 0.8f, 4);
            if (feet != nullptr) feet->push_back (foot);
        }
        joint (hub, 1.2);
    }
};

void lightStand (std::vector<wire::Segment>& out, const wire::Camera& cam, int style, StandKind kind, wire::V3 top, double fz, wire::V3 kitMid,
                 double seed, double kickTop, const wire::DrumSpec* spec, std::vector<wire::V3>& feet)
{
    const LightPen pen { cam, out, style };
    const float hi = pen.thick() ? 240.0f : (pen.tube() ? 200.0f : 190.0f);
    const bool angled = style >= 44;
    if (kind == StandKind::tomOnKick)
    {
        // a holder from the bass drum's top: up, then angled to the tom
        const wire::V3 p0 { top.x, top.y + 4.0, kickTop }, p1 = p0 + wire::V3 { 0, 0, (top.z - kickTop) * 0.5 };
        pen.joint (p0, 1.6);
        if (angled) { pen.beam (p0, p1, hi, hi * 0.8f, 4); pen.joint (p1); pen.beam (p1, top, hi * 0.8f, hi * 0.6f, 4); }
        else pen.beam (wire::V3 { top.x, top.y, kickTop }, top, hi, hi * 0.5f, 6);
        return;
    }
    if (kind == StandKind::floorTom && spec != nullptr && angled)
    {
        // three legs from brackets on the shell, angled out to the floor
        const auto ax = wire::normalised (spec->axis), up = wire::V3 { 0, 0, 1 };
        const auto side = wire::normalised (wire::cross (ax, up)), fwd = wire::normalised (wire::cross (up, side));
        for (int leg = 0; leg < 3; ++leg)
        {
            const double a = juce::degreesToRadians (120.0 * leg + 120.0);
            const auto dir = side * std::cos (a) + fwd * std::sin (a);
            const auto at = spec->C - ax * (spec->d * 0.3) + dir * (spec->r + 0.9);
            const wire::V3 foot { at.x + dir.x * 8.0, at.y + dir.y * 8.0, fz };
            pen.joint (at, 1.2);
            pen.sections (at, foot, 0.45, hi * 0.9f, hi);
            feet.push_back (foot);
        }
        return;
    }
    if (! angled)
    {
        // straight up from the floor under it
        const wire::V3 base { top.x, top.y, fz };
        feet.push_back (base);
        const auto upTo = base + (top - base) * 0.9;
        if (style == 43) pen.sections (base, upTo, 0.5, hi, hi * 0.3f);
        else pen.beam (base, upTo, hi, 0.0f, 24);
        return;
    }
    // angled: the stand's foot out from under it, away from the kit's middle and back, a mast in sections, then an arm to it
    wire::V3 out2 { top.x - kitMid.x, top.y - kitMid.y, 0 };
    out2 = wire::length (out2) > 1e-6 ? wire::normalised (out2) : wire::V3 { 0, 1, 0 };
    const double reach = kind == StandKind::cymbal ? 8.0 : (kind == StandKind::gong ? 6.0 : 2.0);
    const double back = kind == StandKind::cymbal ? 12.0 : (kind == StandKind::gong ? 10.0 : 7.0);
    const wire::V3 base { top.x + out2.x * reach, top.y + out2.y * reach + back, fz };
    const double mastH = kind == StandKind::cymbal ? std::max (18.0, top.z - fz - 16.0) : (top.z - fz) * 0.72;
    const wire::V3 hub = base + wire::V3 { 0, 0, 7.0 }, mastTop = base + wire::V3 { 0, 0, mastH };
    pen.tripod (hub, fz, kind == StandKind::standing ? 9.5 : 11.5, seed, hi * 0.9f, &feet);
    pen.sections (hub, mastTop, 0.5, hi, hi * 0.8f);
    pen.joint (mastTop, 1.7);
    pen.beam (mastTop, top, hi * 0.8f, hi * 0.55f, 8);   // the boom (a cymbal) or the basket's arm (a drum)
}

// posts of light, round 2 (MODALIS_MOCK_HW 31 .. 37): from `base` up to `top`
void lightPost (std::vector<wire::Segment>& out, const wire::Camera& cam, wire::V3 base, wire::V3 top, int style, wire::Rgb tint, bool onKick)
{
    const wire::Rgb warm { 1.0f, 0.9f, 0.74f };
    const auto along = [&] (double t) { return base + (top - base) * t; };
    const double len = top.z - base.z;
    switch (style)
    {
        case 31:   // a fine beam, soft: no glow, gone three quarters of the way up
            hwLine (out, cam, base, along (onKick ? 1.0 : 0.75), 150.0f, 0.0f, 20, warm);
            break;
        case 32:   // a bright beam that glows (the bloom), nearly all the way up
            hwLine (out, cam, base, along (0.92), 290.0f, 20.0f, 28, warm);
            break;
        case 33:   // a glass tube: its two edges and a faint core
        {
            const auto right = wire::V3 { 0.6, 0, 0 };
            hwLine (out, cam, base - right, along (0.85) - right, 130.0f, 10.0f, 20, warm);
            hwLine (out, cam, base + right, along (0.85) + right, 130.0f, 10.0f, 20, warm);
            hwLine (out, cam, base, along (0.85), 60.0f, 0.0f, 20, warm);
            break;
        }
        case 34:   // lit at both ends, gone in the middle, a glowing collar under the piece
            hwLine (out, cam, base, along (0.45), 230.0f, 0.0f, 14, warm);
            hwLine (out, cam, along (0.55), top, 0.0f, 230.0f, 14, warm);
            hwRing (out, cam, top + wire::V3 { 0, 0, -0.5 }, 1.6, 220.0f, 18);
            break;
        case 35:   // a cone of light (drawn on the floor layer) and a thin core
            hwLine (out, cam, base, along (0.9), 170.0f, 30.0f, 20, warm);
            break;
        case 36:   // a string of lights: beads every 2.5", bright at the floor
            for (double z = 0.6; z < len * (onKick ? 1.0 : 0.85); z += 2.5)
            {
                const float b = (float) (255.0 * (1.0 - 0.85 * z / std::max (1.0, len)));
                hwLine (out, cam, base + wire::V3 { 0, 0, z }, base + wire::V3 { 0, 0, z + 0.45 }, b, b, 1, warm);
            }
            break;
        case 37:   // the piece's own colour: green under the drums, bronze under the cymbals
            hwLine (out, cam, base, along (0.85), 230.0f, 0.0f, 24, tint);
            break;
        default: break;
    }
    if (onKick)
        hwRing (out, cam, base, 1.3, 170.0f, 14);
}

void hwStand (std::vector<wire::Segment>& out, const wire::Camera& cam, wire::V3 top, double fz, double footR, double turnDeg, bool onKick = false,
              wire::Rgb tint = { 1.0f, 0.9f, 0.74f })
{
    const int style = mockHw();
    const wire::V3 base { top.x, top.y, fz };
    if (style >= 31 && style <= 37)
    {
        lightPost (out, cam, base, top, style, tint, onKick);
        return;
    }
    if (onKick && (style == 21 || style == 22))
    {
        // a rack tom's holder: a short post from the bass drum's top, and its clamp there
        hwLine (out, cam, base, top, style == 21 ? 200.0f : 120.0f, style == 21 ? 60.0f : 100.0f, 8, { 1.0f, 0.9f, 0.74f });
        hwRing (out, cam, base, 1.3, style == 21 ? 170.0f : 120.0f, 14);
        return;
    }
    const float grey = 78.0f;
    const wire::Rgb warm { 1.0f, 0.93f, 0.82f };
    if (style == 1 || style == 5)
    {
        hwLine (out, cam, top, base + wire::V3 { 0, 0, footR * 0.55 }, grey, grey, 1, warm);
        for (int k = 0; k < 3; ++k)   // a tripod: three legs from the post's foot out to the floor
        {
            const double a = juce::degreesToRadians (turnDeg + 120.0 * k + 90.0);
            hwLine (out, cam, base + wire::V3 { 0, 0, footR * 0.55 }, base + wire::V3 { footR * std::cos (a), footR * std::sin (a), 0 }, grey, grey, 1, warm);
        }
    }
    else if (style == 21)
    {
        // a post of light: bright where it stands (the bloom makes it glow), gone four fifths of the way up
        hwLine (out, cam, base, base + (top - base) * 0.8, 235.0f, 0.0f, 24, { 1.0f, 0.9f, 0.74f });
    }
    else if (style == 22)
    {
        // its footprint on the floor, a three-pointed mark in bronze, and a dotted post
        const wire::Rgb bronze { 1.0f, 0.78f, 0.5f };
        for (int k = 0; k < 3; ++k)
        {
            const double a = juce::degreesToRadians (turnDeg + 120.0 * k + 90.0);
            hwLine (out, cam, base + wire::V3 { 1.2 * std::cos (a), 1.2 * std::sin (a), 0 }, base + wire::V3 { footR * std::cos (a), footR * std::sin (a), 0 },
                    150.0f, 40.0f, 6, bronze);
        }
        hwRing (out, cam, base, 1.2, 120.0f, 16);
        const double len = top.z - base.z;
        for (double z = 0.0; z < len - 1.0; z += 3.0)
            hwLine (out, cam, base + wire::V3 { 0, 0, z }, base + wire::V3 { 0, 0, std::min (len, z + 1.0) },
                    (float) (110.0 * (1.0 - 0.6 * z / len)), (float) (110.0 * (1.0 - 0.6 * z / len)), 1, { 1.0f, 0.93f, 0.82f });
    }
    else if (style == 2 || style == 4)
    {
        // the post bright at the floor, gone two thirds of the way up
        const wire::V3 fade = base + (top - base) * 0.66;
        hwLine (out, cam, base, fade, 95.0f, 0.0f, 12, warm);

    }
}
} // namespace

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
        gFadeBottom = (float) designArea.getBottom();
        gFadeTop = (float) designArea.getY();
        mockKicks.clear();
        for (size_t k = 0; k < layout.size(); ++k)
            if (layout[k].spec.kind == wire::Kind::kick)
                mockKicks.push_back (wire::kitSpec (layout[k], 0.0));
        wire::V3 kitMid {};
        for (const auto& l : layout)
            kitMid = kitMid + wire::V3 { l.spec.C.x, l.spec.C.y, 0 } * (1.0 / std::max<size_t> (1, layout.size()));
        const int hwStyle = mockHw();
        const bool lightStands = hwStyle >= 41 && hwStyle <= 46;
        for (size_t k = 0; k < layout.size(); ++k)
        {
            Item it;
            it.drum = layout[k].drum;
            it.kitIndex = (int) k;
            auto spec = wire::kitSpec (layout[k], depthOff[(size_t) layout[k].drum]);
            spec.snaresOff = snaresOff[(size_t) layout[k].drum];
            wire::setWoodHoops (spec, woodHoops[(size_t) layout[k].drum]);
            wire::setHeads (spec, calfHeads[(size_t) layout[k].drum], feltBeaters[(size_t) layout[k].drum]);
            wire::setLugTurns (spec, lugTurns[(size_t) layout[k].drum]);
            // its drawn size (the kit builder; Kris, 2026-12-14): about its place, a piece on the floor about the floor
            const auto icam = itemCamera (layout[k]);
            it.drawing = wire::drawDrum (spec, icam, 0.0, finish);
            if (layout[k].spec.kind == wire::Kind::kick)
            {
                // its pedal: the fixed parts with the drum; the moving parts over the frame
                auto ks = wire::kitSpec (layout[k], 0.0);
                ks.beaterDrop = beaterDrops[(size_t) layout[k].drum];
                wire::setHeads (ks, calfHeads[(size_t) layout[k].drum], feltBeaters[(size_t) layout[k].drum]);
                if (mockHw() == 71) wire::mockPedalWorld (&it.shadowLines);   // MOCKUP: its shadow on the floor (the beater at rest)
                wire::addKickPedal (it.drawing, ks, icam, 0.0, 0.0, wire::PedalParts::fixed);
                if (mockHw() == 71)
                {
                    wire::DrumDrawing rest;
                    wire::addKickPedal (rest, ks, icam, 0.0, 0.0, wire::PedalParts::moving);
                    wire::mockPedalWorld (nullptr);
                }
                it.pedal = true;
                it.pedalKick = ks;
                it.pedalCam = icam;
            }
            if ((mockHw() == 70 || mockHw() == 71) && spec.kind == wire::Kind::snare)
                wire::addSnareStand (it.drawing, spec, icam, mockFloorZ(), &it.shadowLines);   // MOCKUP: drawn hardware, the snare stand
            if ((mockHw() == 70 || mockHw() == 71) && spec.kind == wire::Kind::octo)
            {
                // MOCKUP: one stand for the four octobans, drawn with the farthest of them (the nearer ones drawn over it)
                std::vector<wire::DrumSpec> tubes;
                int farthest = -1;
                double farDepth = -1e18;
                for (size_t j = 0; j < layout.size(); ++j)
                    if (layout[j].spec.kind == wire::Kind::octo)
                    {
                        tubes.push_back (wire::kitSpec (layout[j], depthOff[(size_t) layout[j].drum]));
                        const double dj = cam.depth (tubes.back().C);
                        if (dj > farDepth) { farDepth = dj; farthest = (int) j; }
                    }
                if (farthest == (int) k)
                    wire::addOctobanStand (it.drawing, tubes, icam, mockFloorZ(), &it.shadowLines);
            }
            if ((mockHw() == 70 || mockHw() == 71) && spec.kind == wire::Kind::gong)
                wire::addGongStand (it.drawing, spec, icam, mockFloorZ(), &it.shadowLines);   // MOCKUP: the gong drum's stand
            if ((mockHw() == 70 || mockHw() == 71) && spec.kind == wire::Kind::floor && std::getenv ("MODALIS_MOCK_NOLEGS") == nullptr)
            {
                // MOCKUP: the floor toms' legs, one toward the snare
                wire::V3 toSnare { 0, -1, 0 };
                for (const auto& l : layout)
                    if (l.spec.kind == wire::Kind::snare) { toSnare = l.spec.C - spec.C; break; }
                wire::addFloorTomLegs (it.drawing, spec, icam, mockFloorZ(), toSnare, &it.shadowLines);
            }
            it.drawing.depth += layout[k].depthBias;
            it.depth = it.drawing.depth;
            if (mockHw() > 0)
            {
                const auto ax = wire::normalised (spec.axis);
                const auto bottom = spec.C - ax * spec.d;
                const double fz = mockFloorZ();
                it.hasFloor = true;
                it.floorR = spec.kind == wire::Kind::kick ? spec.r * 0.9 : spec.r * 0.85;
                const auto mid = spec.kind == wire::Kind::kick ? spec.C - ax * (spec.d * 0.5) : bottom;
                it.floorAt = { mid.x, mid.y, fz };
                it.hwTop = bottom;
                {
                    // its whole outline: the hull of both hoops (the floor and the stands hide behind it)
                    const auto up0 = std::abs (ax.z) < 0.9 ? wire::V3 { 0, 0, 1 } : wire::V3 { 1, 0, 0 };
                    const auto e1 = wire::normalised (wire::cross (ax, up0)), e2 = wire::normalised (wire::cross (ax, e1));
                    std::vector<wire::Pt> pts;
                    const double rr = spec.r + 0.9;
                    for (int i = 0; i < 48; ++i)
                    {
                        const double a = juce::MathConstants<double>::twoPi * i / 48;
                        const auto rim = e1 * (rr * std::cos (a)) + e2 * (rr * std::sin (a));
                        pts.push_back (icam.project (spec.C + rim));
                        pts.push_back (icam.project (spec.C - ax * spec.d + rim));
                    }
                    std::sort (pts.begin(), pts.end(), [] (wire::Pt a, wire::Pt b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
                    std::vector<wire::Pt> hull (2 * pts.size());
                    size_t kk = 0;
                    const auto crossZ = [] (wire::Pt o, wire::Pt a, wire::Pt b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); };
                    for (size_t i = 0; i < pts.size(); ++i) { while (kk >= 2 && crossZ (hull[kk - 2], hull[kk - 1], pts[i]) <= 0) --kk; hull[kk++] = pts[i]; }
                    for (size_t i = pts.size() - 1, t = kk + 1; i > 0; --i) { while (kk >= t && crossZ (hull[kk - 2], hull[kk - 1], pts[i - 1]) <= 0) --kk; hull[kk++] = pts[i - 1]; }
                    hull.resize (kk > 0 ? kk - 1 : 0);
                    it.cover = std::move (hull);
                }
                it.dBottom = bottom; it.dAx = ax; it.dR = spec.r; it.dD = spec.d;
                it.hasSpec = true; it.mspec = spec; it.mcam = icam;
                gStandPts = &it.standPts;
                if (hwStyle == 67 && spec.kind != wire::Kind::kick && it.drum == shownDrum)
                {
                    // only the selected drum shows its stand
                    const double kt = spec.kind == wire::Kind::tom ? kickTopAt (bottom.x, bottom.y) : -1e9;
                    const bool onKick = kt > fz && kt < bottom.z;
                    const auto kind = onKick ? StandKind::tomOnKick : spec.kind == wire::Kind::floor ? StandKind::floorTom
                                    : spec.kind == wire::Kind::gong ? StandKind::gong : StandKind::standing;
                    lightStand (it.hw, icam, 44, kind, bottom, fz, kitMid, 37.0 * (double) k, kt, &spec, it.feet);
                }
                else if ((hwStyle == 52 || hwStyle == 63) && spec.kind != wire::Kind::kick)
                {
                    // the stand as 44's, not drawn: only its shadow
                    std::vector<wire::Segment> unused;
                    gStandLines = &it.shadowLines;
                    const double kt = spec.kind == wire::Kind::tom ? kickTopAt (bottom.x, bottom.y) : -1e9;
                    const bool onKick = kt > fz && kt < bottom.z;
                    const auto kind = onKick ? StandKind::tomOnKick : spec.kind == wire::Kind::floor ? StandKind::floorTom
                                    : spec.kind == wire::Kind::gong ? StandKind::gong : StandKind::standing;
                    std::vector<wire::V3> feet;
                    lightStand (unused, icam, 44, kind, bottom, fz, kitMid, 37.0 * (double) k, kt, &spec, feet);
                    gStandLines = nullptr;
                }
                else if (hwStyle == 53 && spec.kind != wire::Kind::kick)
                {
                    // hung from the light: two threads from its top hoop, up toward the light above the kit
                    const wire::V3 light { kitMid.x, kitMid.y + 30.0, fz + 260.0 };
                    const auto up0 = std::abs (ax.z) < 0.9 ? wire::V3 { 0, 0, 1 } : wire::V3 { 1, 0, 0 };
                    const auto e1 = wire::normalised (wire::cross (ax, up0));
                    for (const double sgn : { -1.0, 1.0 })
                    {
                        const auto at = spec.C + e1 * (sgn * (spec.r + 0.6));
                        hwLine (it.hw, icam, at, at + (light - at) * 0.6, 170.0f, 0.0f, 24, { 1.0f, 0.92f, 0.78f });
                    }
                }
                else if (lightStands && spec.kind != wire::Kind::kick)
                {
                    const double kt = spec.kind == wire::Kind::tom ? kickTopAt (bottom.x, bottom.y) : -1e9;
                    it.footOnKick = kt > fz && kt < bottom.z;
                    if (spec.kind == wire::Kind::octo && hwStyle >= 44)
                        it.octoShared = true;
                    else
                    {
                        const auto kind = it.footOnKick ? StandKind::tomOnKick : spec.kind == wire::Kind::floor ? StandKind::floorTom
                                        : spec.kind == wire::Kind::gong ? StandKind::gong : StandKind::standing;
                        lightStand (it.hw, icam, hwStyle, kind, bottom, fz, kitMid, 37.0 * (double) k, kt, &spec, it.feet);
                    }
                }
                else if (mockHw() == 23)
                {
                    if (spec.kind == wire::Kind::floor)
                    {
                        // three legs from the shell's side out to the floor, as a floor tom stands
                        const auto up = wire::V3 { 0, 0, 1 };
                        auto side = wire::normalised (wire::cross (ax, up));
                        const auto fwd = wire::normalised (wire::cross (up, side));
                        for (int leg = 0; leg < 3; ++leg)
                        {
                            const double a = juce::degreesToRadians (90.0 + 120.0 * leg + 30.0);
                            const auto dir = side * std::cos (a) + fwd * std::sin (a);
                            const auto at = spec.C - ax * (spec.d * 0.35) + dir * (spec.r + 0.8);
                            const auto foot = wire::V3 { at.x + dir.x * 7.0, at.y + dir.y * 7.0, fz };
                            hwLine (it.hw, icam, at, foot, 120.0f, 95.0f, 1, { 1.0f, 0.95f, 0.88f });
                        }
                    }
                    else if (spec.kind == wire::Kind::snare)
                    {
                        const wire::V3 base { bottom.x, bottom.y, fz };
                        hwLine (it.hw, icam, bottom, base + wire::V3 { 0, 0, 6 }, 105.0f, 105.0f, 1, { 1.0f, 0.95f, 0.88f });
                        for (int leg = 0; leg < 3; ++leg)
                        {
                            const double a = juce::degreesToRadians (120.0 * leg + 90.0);
                            hwLine (it.hw, icam, base + wire::V3 { 0, 0, 6 }, base + wire::V3 { 10.0 * std::cos (a), 10.0 * std::sin (a), 0 }, 105.0f, 95.0f, 1,
                                    { 1.0f, 0.95f, 0.88f });
                        }
                    }
                    else if (spec.kind == wire::Kind::octo)
                        it.onRail = false;   // their shared stand, after the loop
                    else if (spec.kind == wire::Kind::gong)
                    {
                        // their own stand, in the rack's chrome: a post and three legs
                        const wire::V3 base { bottom.x, bottom.y, fz };
                        hwLine (it.hw, icam, bottom, base + wire::V3 { 0, 0, 7 }, 110.0f, 110.0f, 1, { 1.0f, 0.95f, 0.88f });
                        for (int leg = 0; leg < 3; ++leg)
                        {
                            const double a = juce::degreesToRadians (120.0 * leg + 90.0 + 20.0 * k);
                            hwLine (it.hw, icam, base + wire::V3 { 0, 0, 7 }, base + wire::V3 { 11.0 * std::cos (a), 11.0 * std::sin (a), 0 }, 110.0f, 95.0f, 1,
                                    { 1.0f, 0.95f, 0.88f });
                        }
                    }
                    else if (spec.kind != wire::Kind::kick)
                        it.onRail = true;
                }
                else if (spec.kind != wire::Kind::kick)
                {
                    const double kt = spec.kind == wire::Kind::tom ? kickTopAt (bottom.x, bottom.y) : -1e9;   // (all styles, rounds 1-2)
                    it.footOnKick = kt > fz && kt < bottom.z;
                    hwStand (it.hw, icam, bottom, it.footOnKick ? kt : fz, spec.kind == wire::Kind::floor ? spec.r * 0.95 : 10.0, (double) k * 37.0, it.footOnKick,
                             { 0.42f, 1.0f, 0.55f });
                }
                gStandPts = nullptr;
            }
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
            if (mockHw() > 0)
            {
                const auto c = positions[p].centre;
                const double fz = mockFloorZ();
                it.hasFloor = true;
                it.floorR = 8.0;
                it.floorAt = { c.x, c.y, fz };
                it.hwTop = c;
                gStandPts = &it.standPts;
                if ((hwStyle == 70 || hwStyle == 71) && slot.wire->hiHat() && positions[p].pedal)
                {
                    // MOCKUP (Kris, 2027-01-01): the remote unit under the bottom cymbal, its blue cable to the pedal
                    wire::V3 top, down;
                    std::array<wire::V3, 3> store;
                    if (slot.wire->hiHatUnder (top, down))
                        wire::addRemoteHatUnit (it.hatUnit, cam, top, down, wire::hiHatPedalCableEnd (wire::hiHatPedalPlace (positions[p])),
                                                wire::hiHatPedalForward (wire::hiHatPedalPlace (positions[p])), 0.0,
                                                wire::placedCableHandles (positions[p], store), hwStyle == 71 ? &it.shadowLines : nullptr);
                }
                if (! slot.wire->hiHat())   // the hats have their pedal and rod
                {
                    if (hwStyle == 52 || hwStyle == 63)
                    {
                        std::vector<wire::Segment> unused;
                        std::vector<wire::V3> feet;
                        gStandLines = &it.shadowLines;
                        lightStand (unused, cam, 44, StandKind::cymbal, c, fz, kitMid, 53.0 * (double) p, -1e9, nullptr, feet);
                        gStandLines = nullptr;
                    }
                    else if (hwStyle == 53)
                    {
                        const wire::V3 light { kitMid.x, kitMid.y + 30.0, fz + 260.0 };
                        const auto at = c + wire::V3 { 0, 0, 1.2 };
                        hwLine (it.hw, cam, at, at + (light - at) * 0.6, 170.0f, 0.0f, 24, { 1.0f, 0.92f, 0.78f });
                    }
                    else if (lightStands)
                    {
                        const double kt = hwStyle >= 44 ? -1e9 : kickTopAt (c.x, c.y);   // angled: their own stands, off the kit
                        it.footOnKick = kt > fz && kt < c.z;
                        lightStand (it.hw, cam, hwStyle, it.footOnKick ? StandKind::tomOnKick : StandKind::cymbal, c, fz, kitMid, 53.0 * (double) p, kt, nullptr, it.feet);
                    }
                    else if (mockHw() == 23)
                        it.onRail = true;
                    else if (hwStyle == 70 || hwStyle == 71)
                    {
                        // MOCKUP (Kris, 2027-01-01, his photos): a boom stand, its column out from the kit's middle, the boom
                        // reaching in to the cymbal
                        wire::V3 out { c.x - kitMid.x, c.y - kitMid.y, 0 };
                        if (wire::length (out) < 1e-6)
                            out = { 0, 1, 0 };
                        wire::addBoomStand (it.hw, cam, c, wire::positionAxis (positions[p]), -1.0 * out, fz, hwStyle == 71 ? &it.shadowLines : nullptr);
                    }
                    else
                    {
                        // over a bass drum: a cymbal arm on the bass drum, as a rack tom's holder
                        const double kt = kickTopAt (c.x, c.y);
                        it.footOnKick = kt > fz && kt < c.z;
                        hwStand (it.hw, cam, c, it.footOnKick ? kt : fz, 11.0, (double) p * 53.0, it.footOnKick, { 1.0f, 0.74f, 0.42f });
                    }
                }
                gStandPts = nullptr;
            }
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
        railSegs.clear();
        if (lightStands && hwStyle >= 44)
        {
            wire::V3 om {};
            int on = 0;
            double ozMin = 1e9;
            for (const auto& it : items)
                if (it.octoShared) { om = om + it.hwTop; ++on; ozMin = std::min (ozMin, it.hwTop.z); }
            if (on > 0)
            {
                om = om * (1.0 / on);
                const double fz = mockFloorZ();
                std::vector<wire::V3> feet;
                const wire::V3 top { om.x, om.y, ozMin - 5.0 };
                std::vector<wire::Segment> segs;
                std::vector<wire::V3> pts;
                gStandPts = &pts;
                lightStand (segs, kitCam(), hwStyle, StandKind::standing, top, fz, kitMid, 20.0, -1e9, nullptr, feet);
                gStandPts = nullptr;
                bool first = true;
                for (auto& it : items)
                    if (it.octoShared)
                    {
                        const LightPen pen { kitCam(), it.hw, hwStyle };
                        pen.beam (top, it.hwTop, 170.0f, 150.0f, 4);
                        if (first) { it.hw.insert (it.hw.end(), segs.begin(), segs.end()); it.feet = feet; it.standPts = pts; first = false; }
                    }
            }
        }
        if (mockHw() == 23)
        {
            // the octobans on one stand: a post under their middle, three legs, an arm to each
            wire::V3 om {};
            int on = 0;
            double ozMin = 1e9;
            for (const auto& it : items)
                if (it.kind == ItemKind::drum && it.kitIndex >= 0 && wire::kitLayout()[(size_t) it.kitIndex].spec.kind == wire::Kind::octo)
                {
                    om = om + it.hwTop; ++on; ozMin = std::min (ozMin, it.hwTop.z);
                }
            if (on > 0)
            {
                om = om * (1.0 / on);
                const double fz = mockFloorZ();
                const auto cam2 = kitCam();
                const wire::Rgb chrome { 1.0f, 0.95f, 0.88f };
                const wire::V3 top { om.x, om.y, ozMin - 4.0 }, base { om.x, om.y, fz };
                for (auto& it : items)
                    if (it.kind == ItemKind::drum && it.kitIndex >= 0 && wire::kitLayout()[(size_t) it.kitIndex].spec.kind == wire::Kind::octo)
                    {
                        hwLine (it.hw, cam2, top, it.hwTop, 110.0f, 110.0f, 1, chrome);
                        if (railSegs.empty())
                        {
                            hwLine (railSegs, cam2, top, base + wire::V3 { 0, 0, 7 }, 110.0f, 110.0f, 1, chrome);
                            for (int leg = 0; leg < 3; ++leg)
                            {
                                const double a = juce::degreesToRadians (120.0 * leg + 90.0);
                                hwLine (railSegs, cam2, base + wire::V3 { 0, 0, 7 }, base + wire::V3 { 12.0 * std::cos (a), 12.0 * std::sin (a), 0 }, 110.0f, 95.0f, 1, chrome);
                            }
                        }
                    }
            }
            // the player's seat: behind the snare and the floor toms (the camera's side), between the bass drums
            double sx = 0, n = 0, minY = 1e9;
            for (const auto& it : items)
                if (it.kind == ItemKind::drum && it.hasFloor)
                {
                    sx += it.floorAt.x; n += 1; minY = std::min (minY, it.floorAt.y);
                }
            const wire::V3 seat { n > 0 ? sx / n : 0.0, minY - 22.0, 0 };
            double rSum = 0, rn = 0, a0 = 1e9, a1 = -1e9;
            for (const auto& it : items)
                if (it.onRail)
                {
                    const double dx = it.hwTop.x - seat.x, dy = it.hwTop.y - seat.y;
                    rSum += std::sqrt (dx * dx + dy * dy); rn += 1;
                    const double a = std::atan2 (dy, dx);
                    a0 = std::min (a0, a); a1 = std::max (a1, a);
                }
            if (rn > 0)
            {
                const double R = rSum / rn + 6.0, zr = 22.0, fz = mockFloorZ();
                const auto cam = kitCam();
                const auto railAt = [&] (double a) { return wire::V3 { seat.x + R * std::cos (a), seat.y + R * std::sin (a), zr }; };
                const wire::Rgb chrome { 1.0f, 0.95f, 0.88f };
                a0 -= 0.12; a1 += 0.12;
                const int N = 60;
                for (int i = 0; i < N; ++i)   // the rail, a double line (a tube)
                {
                    const double t0 = a0 + (a1 - a0) * i / N, t1 = a0 + (a1 - a0) * (i + 1) / N;
                    hwLine (railSegs, cam, railAt (t0), railAt (t1), 150.0f, 150.0f, 1, chrome);
                    hwLine (railSegs, cam, railAt (t0) + wire::V3 { 0, 0, -1.2 }, railAt (t1) + wire::V3 { 0, 0, -1.2 }, 90.0f, 90.0f, 1, chrome);
                }
                for (const double t : { 0.0, 0.33, 0.67, 1.0 })   // its legs, each with a T foot
                {
                    const auto top = railAt (a0 + (a1 - a0) * t);
                    const wire::V3 foot { top.x, top.y, fz };
                    hwLine (railSegs, cam, top, foot, 120.0f, 120.0f, 1, chrome);
                    const double a = a0 + (a1 - a0) * t;
                    const wire::V3 across { -std::sin (a) * 7.0, std::cos (a) * 7.0, 0 };
                    hwLine (railSegs, cam, foot - across, foot + across, 120.0f, 120.0f, 1, chrome);
                }
                for (auto& it : items)   // each piece's arm: from the rail straight to where it is held
                    if (it.onRail)
                    {
                        const double a = std::atan2 (it.hwTop.y - seat.y, it.hwTop.x - seat.x);
                        const auto from = railAt (a);
                        const wire::V3 elbow { from.x, from.y, std::max (zr, it.hwTop.z - 6.0) };
                        hwLine (it.hw, cam, from, elbow, 120.0f, 120.0f, 1, chrome);
                        hwLine (it.hw, cam, elbow, it.hwTop, 120.0f, 110.0f, 1, chrome);
                        hwRing (it.hw, cam, wire::V3 { from.x, from.y, zr }, 1.0, 140.0f, 10);   // its clamp
                    }
            }
        }
        for (auto& it : items)
        {
            it.standDepth = it.depth + 0.01;
            if (it.hw.empty())
                continue;
            // a stand further back than its piece (a cymbal's post down behind a drum) is drawn by its own depth
            if (! it.standPts.empty())
            {
                double sum = 0;
                for (const auto& q : it.standPts)
                    sum += cam.depth (q);
                it.standDepth = std::max (it.standDepth, sum / (double) it.standPts.size());
            }
            for (const auto& d : items)
            {
                if (&d == &it || d.kind != ItemKind::drum || d.dR <= 0 || d.depth + 0.01 <= it.standDepth)
                    continue;
                for (const auto& q : it.standPts)
                {
                    const double t = wire::dot (q - d.dBottom, d.dAx);
                    if (t <= 0.3 || t >= d.dD - 0.3)
                        continue;
                    const auto radial = (q - d.dBottom) - d.dAx * t;
                    if (wire::length (radial) < d.dR - 0.5)
                    {
                        it.standDepth = d.depth + 0.01;
                        break;
                    }
                }
            }
        }
        // MOCKUP (Kris, 2027-01-01: "We cant have drawings cutoff"): with the drawn hardware, the kit scaled about its top
        // (the cymbals' line) until every drum's drawing, its hardware with it, ends 14 units above the view's bottom
        if ((hwStyle == 70 || hwStyle == 71) && ! gMockFitting)
        {
            float maxY = -1e9f, minX = 1e9f, maxX = -1e9f;
            for (const auto& it : items)
                if (it.kind != ItemKind::cymbal)
                {
                    maxY = std::max (maxY, it.drawing.y1);
                    minX = std::min (minX, it.drawing.x0);
                    maxX = std::max (maxX, it.drawing.x1);
                }
            // (and its sides: the kit scales about x 870, the camera's centre)
            const float limit = (float) designArea.getBottom() - 14.0f, top = 232.0f;
            const float left = (float) designArea.getX() + 14.0f, right = (float) designArea.getRight() - 14.0f, cx = 870.0f;
            double need = 1.0;
            if (maxY > limit) need = std::min (need, (double) (limit - top) / (maxY - top));
            if (minX < left) need = std::min (need, (double) (cx - left) / (cx - minX));
            if (maxX > right) need = std::min (need, (double) (right - cx) / (maxX - cx));
            if (need < 0.999)
            {
                const double s = wire::mockKitFitScale() * need;
                wire::mockKitFit (s, top);
                for (auto& slot : cymbalSlots)   // the cymbals made again at the new camera (they keep theirs)
                    slot.wire.reset();
                gMockFitting = true;
                build (scale);
                gMockFitting = false;
                return;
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
        wire::setLugTurns (spec, lugTurns[sdi]);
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
    if (! railSegs.empty())
        canvas.draw (railSegs, false);
    // the stands behind everything (Kris, 2026-12-31: "stands are still showing through all drums"): every drum hides
    // them wholly, and they show only between and under the drums
    for (const auto& it : items)
        if (! it.hw.empty())
            canvas.draw (it.hw, false);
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
                if (! it.hatUnit.empty())   // MOCKUP: the hats' remote unit, in their turn: the drums in front hide it, their cymbal too
                    canvas.draw (it.hatUnit, false);   // lines only, no fill behind it (Kris: a fill breaks the wireframe look)
                canvas.darken (it.cymbal.hides, 0.93f);
                if (! wr.hiHat()) // the hats' top cymbal, clutch and rod hide with their layer (they rise)
                {
                    canvas.darken (it.cymbal.clears, 0.92f);
                    for (const auto& l : it.cymbal.more)
                        canvas.darken (l.clears, 0.92f);
                }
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
        {
            // MOCKUP: the posts of light hid behind each drum's cover, a black fill 0.9" past its hoops: it showed as black
            // bands on the drums behind (Kris, 2027-01-01, the floor toms). The drawn hardware (70, 71) hides itself
            // behind the drums (its line of sight), as the plugin hides what is behind a drum (its hides, 0.93).
            if (! it.cover.empty() && mockHw() != 70 && mockHw() != 71)
                canvas.darken (it.cover, 1.0f);
            canvas.darken (it.drawing.hides, 0.93f);
        }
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
    juce::Image bgF = bg.createCopy();   // MOCKUP: the background with the floor's light and shadows (what the lines go over)
    {
        juce::Graphics g (bgF);
        const int style = mockHw();
        // MOCKUP round 2: floors. 10 the coloured floor, 11 with ripples, 12 a rug, 13 maple boards, 14 the plan's
        // 6" grid, 15 a riser; each with the pieces' shadows
        if (mode == Mode::kit && style >= 10 && style != 70)
        {
            const auto cam = kitCam();
            const double fz = mockFloorZ();
            const auto toPx = [this] (wire::Pt q) { return juce::Point<float> ((q.x - (float) designArea.getX()) * builtScale, (q.y - (float) designArea.getY()) * builtScale); };
            const auto P = [&] (double x, double y, double z) { return toPx (cam.project (wire::V3 { x, y, z })); };
            const auto glow = [&] (wire::V3 c, double rx, double ry, juce::ColourGradient grad) {
                const auto o = toPx (cam.project (c)), pu = toPx (cam.project (c + wire::V3 { rx, 0, 0 })), pv = toPx (cam.project (c + wire::V3 { 0, ry, 0 }));
                juce::Graphics::ScopedSaveState st (g);
                g.addTransform (juce::AffineTransform (pu.x - o.x, pv.x - o.x, o.x, pu.y - o.y, pv.y - o.y, o.y));
                g.setGradientFill (grad);
                g.fillEllipse (-1.0f, -1.0f, 2.0f, 2.0f);
            };
            const auto radial = [] (juce::Colour c, std::initializer_list<std::pair<double, float>> stops) {
                juce::ColourGradient grad (c.withAlpha (stops.begin()->second), 0.0f, 0.0f, c.withAlpha (0.0f), 1.0f, 0.0f, true);
                for (const auto& st : stops)
                    grad.addColour (st.first, c.withAlpha (st.second));
                return grad;
            };
            const auto ellipsePath = [&] (wire::V3 c, double rx, double ry) {
                juce::Path path;
                for (int i = 0; i <= 96; ++i)
                {
                    const double a = juce::MathConstants<double>::twoPi * i / 96;
                    const auto q = P (c.x + rx * std::cos (a), c.y + ry * std::sin (a), c.z);
                    if (i == 0) path.startNewSubPath (q); else path.lineTo (q);
                }
                path.closeSubPath();
                return path;
            };
            double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
            for (const auto& it : items)
                if (it.hasFloor)
                {
                    x0 = std::min (x0, it.floorAt.x); x1 = std::max (x1, it.floorAt.x);
                    y0 = std::min (y0, it.floorAt.y); y1 = std::max (y1, it.floorAt.y);
                }
            const wire::V3 mid { 0.5 * (x0 + x1), 0.5 * (y0 + y1), fz };
            const double hx = 0.5 * (x1 - x0), hy = 0.5 * (y1 - y0);
            // how strongly a floor point shows: 1 under the kit, fading past it
            const auto near = [&] (double x, double y) {
                const double u = (x - mid.x) / (hx + 30.0), v = (y - mid.y) / (hy + 26.0);
                return (float) std::exp (-1.6 * (u * u + v * v));
            };
            const auto floorLine = [&] (double ax, double ay, double bx, double by, juce::Colour c, float alpha, float width, int n = 24) {
                for (int i = 0; i < n; ++i)
                {
                    const double t0 = (double) i / n, t1 = (double) (i + 1) / n;
                    const double xa = ax + (bx - ax) * t0, ya = ay + (by - ay) * t0, xb = ax + (bx - ax) * t1, yb = ay + (by - ay) * t1;
                    const float a = alpha * near (0.5 * (xa + xb), 0.5 * (ya + yb));
                    if (a < 0.004f)
                        continue;
                    g.setColour (c.withAlpha (a));
                    g.drawLine (juce::Line<float> (P (xa, ya, fz), P (xb, yb, fz)), width * builtScale);
                }
            };
            const juce::Colour floorC (0xffb8a58a);
            const int fstyle = style >= 20 ? 11 : style;
            juce::Path daisTop;
            double daisR = 0;
            if (style == 65)
            {
                daisR = std::max (hx + 12.0, hy + 30.0);
                for (int tries = 0; tries < 20; ++tries)   // inside the view
                {
                    float ex0 = 1e9f, ex1 = -1e9f, ey1 = -1e9f;
                    for (int i = 0; i < 48; ++i)
                    {
                        const double a = juce::MathConstants<double>::twoPi * i / 48;
                        const auto q = P (mid.x + daisR * std::cos (a), mid.y + daisR * std::sin (a), fz - 5.0);
                        ex0 = std::min (ex0, q.x); ex1 = std::max (ex1, q.x); ey1 = std::max (ey1, q.y);
                    }
                    juce::ignoreUnused (ey1);   // its front may run past the view's bottom, where the floor fades
                    if (ex0 >= 30.0f * builtScale && ex1 <= (float) pw - 30.0f * builtScale)
                        break;
                    daisR *= 0.96;
                }
                // its side: between its top and bottom edges, dark, a faint light along its foot
                const auto bottomE = ellipsePath (wire::V3 { mid.x, mid.y, fz - 5.0 }, daisR, daisR);
                daisTop = ellipsePath (mid, daisR, daisR);
                g.setColour (juce::Colour (0xff0c0b0a));
                g.fillPath (bottomE);
                for (int i = 0; i < 5; ++i)
                    g.fillPath (ellipsePath (wire::V3 { mid.x, mid.y, fz - 5.0 * i / 5.0 }, daisR, daisR));
                g.setColour (juce::Colour (0xffb8a58a).withAlpha (0.18f));
                g.strokePath (bottomE, juce::PathStrokeType (1.0f * builtScale));
                g.setColour (juce::Colour (0xff17140f));
                g.fillPath (daisTop);
                g.saveState();
                g.reduceClipRegion (daisTop);
            }
            if (style == 71)
            {
                // Kris (2027-01-01: "all floor colloring needs to fade naturally to background"): the floor's colour one smooth
                // radial fade (its old 14 layers' strength at the centre), sized to die out inside the view with room to
                // spare, its ripples fading out before its edge
                double rx = hx + 26.0, ry = hy + 22.0;
                for (int tries = 0; tries < 40; ++tries)
                {
                    float ex0 = 1e9f, ex1 = -1e9f, ey1 = -1e9f;
                    for (int i = 0; i < 64; ++i)
                    {
                        const double t = juce::MathConstants<double>::twoPi * i / 64;
                        const auto qq = P (mid.x + rx * std::cos (t), mid.y + ry * std::sin (t), fz);
                        ex0 = std::min (ex0, qq.x); ex1 = std::max (ex1, qq.x); ey1 = std::max (ey1, qq.y);
                    }
                    if (ex0 >= 60.0f * builtScale && ex1 <= (float) pw - 60.0f * builtScale && ey1 <= (float) ph + 40.0f * builtScale)
                        break;
                    rx *= 0.96;
                    ry *= 0.97;
                }
                glow (mid, rx, ry, radial (floorC, { { 0.0, 0.36f }, { 0.25, 0.32f }, { 0.5, 0.22f }, { 0.7, 0.11f }, { 0.85, 0.04f }, { 1.0, 0.0f } }));
                for (double r = 10.0; r < 0.9 * rx; r += 7.0)
                {
                    const double k = r / rx;
                    const float a = 0.42f * (float) std::exp (-std::pow (r / (hx + 14.0), 2.0) * 1.6) * (float) std::pow (std::max (0.0, 1.0 - k * k), 2.0);
                    g.setColour (juce::Colour (0xffe0cfb0).withAlpha (a));
                    g.strokePath (ellipsePath (mid, r, r * ry / rx), juce::PathStrokeType (1.0f * builtScale));
                }
            }
            else if (fstyle == 10 || fstyle == 11)
            {
                // the floor Kris picked (2026-12-31): 14 layers, each a little smaller, #B8A58A at 1.8 %
                for (int i = 14; i >= 1; --i)
                {
                    g.setColour (floorC.withAlpha (style == 52 || style >= 60 ? 0.034f : 0.018f));
                    g.fillPath (ellipsePath (mid, (hx + 26.0) * i / 14.0, (hy + 22.0) * i / 14.0));
                }
                if (fstyle == 11)   // ripples: rings every 7" out from under the kit, as if the floor rang with it
                    for (double r = 10.0; r < hx + 30.0; r += 7.0)
                    {
                        const float a = 0.42f * (float) std::exp (-std::pow (r / (hx + 14.0), 2.0) * 1.6);
                        g.setColour (juce::Colour (0xffe0cfb0).withAlpha (a));
                        g.strokePath (ellipsePath (mid, r, r * (hy + 22.0) / (hx + 26.0)), juce::PathStrokeType (1.0f * builtScale));
                    }
            }
            else if (style == 12)
            {
                // a rug: oxblood, a border band, its edge darker
                const double rx = hx + 6.0, ry = hy + 12.0;
                g.setColour (juce::Colour (0xff1f0f0d).withAlpha (0.96f));
                g.fillPath (ellipsePath (mid, rx, ry));
                glow (mid, rx * 0.92, ry * 0.92, radial (juce::Colour (0xff5e3024), { { 0.0, 0.40f }, { 0.7, 0.20f }, { 1.0, 0.0f } }));
                g.setColour (juce::Colour (0xff8a5a3c).withAlpha (0.5f));
                g.strokePath (ellipsePath (mid, rx - 5.0, ry - 5.0), juce::PathStrokeType (1.4f * builtScale));
                g.strokePath (ellipsePath (mid, rx - 7.5, ry - 7.5), juce::PathStrokeType (0.8f * builtScale));
                g.setColour (juce::Colour (0xff120808).withAlpha (0.9f));
                g.strokePath (ellipsePath (mid, rx, ry), juce::PathStrokeType (1.2f * builtScale));
            }
            else if (style == 13)
            {
                // maple boards: 4" wide running away from the player, their ends staggered, a warm wash under them
                glow (mid, hx + 30.0, hy + 26.0, radial (juce::Colour (0xff7a5634), { { 0.0, 0.42f }, { 0.6, 0.24f }, { 1.0, 0.0f } }));
                const juce::Colour board (0xffc79a62);
                for (double x = std::floor ((mid.x - hx - 60.0) / 4.0) * 4.0; x <= mid.x + hx + 60.0; x += 4.0)
                {
                    floorLine (x, mid.y - hy - 50.0, x, mid.y + hy + 50.0, board, 0.55f, 0.8f, 30);
                    const int col = (int) std::round (x / 4.0);
                    for (double y = mid.y - hy - 50.0 + std::fmod (std::abs (col * 17.0), 43.0); y < mid.y + hy + 50.0; y += 43.0)
                        floorLine (x, y, x + 4.0, y, board, 0.50f, 0.8f, 1);
                }
            }
            else if (style == 14)
            {
                // the plan's 6" grid on the floor
                const juce::Colour grid (0xff9a8a72);
                for (double x = std::floor ((mid.x - hx - 70.0) / 6.0) * 6.0; x <= mid.x + hx + 70.0; x += 6.0)
                    floorLine (x, mid.y - hy - 60.0, x, mid.y + hy + 60.0, grid, 0.45f, 0.7f, 40);
                for (double y = std::floor ((mid.y - hy - 60.0) / 6.0) * 6.0; y <= mid.y + hy + 60.0; y += 6.0)
                    floorLine (mid.x - hx - 70.0, y, mid.x + hx + 70.0, y, grid, 0.45f, 0.7f, 40);
            }
            else if (style == 15)
            {
                // a riser: a low stage under the kit, its top lit from above, its front edge caught by the light
                const double ax = mid.x - hx - 24.0, bx = mid.x + hx + 24.0, ay = mid.y - hy - 26.0, by = mid.y + hy + 20.0, h = 8.0;
                juce::Path top, front;
                top.startNewSubPath (P (ax, ay, fz)); top.lineTo (P (bx, ay, fz)); top.lineTo (P (bx, by, fz)); top.lineTo (P (ax, by, fz)); top.closeSubPath();
                front.startNewSubPath (P (ax, ay, fz)); front.lineTo (P (bx, ay, fz)); front.lineTo (P (bx, ay, fz - h)); front.lineTo (P (ax, ay, fz - h)); front.closeSubPath();
                {
                    const auto pf = P (mid.x, ay, fz), pb = P (mid.x, by, fz);
                    juce::ColourGradient tg (juce::Colour (0xff221e1b), pf.x, pf.y, juce::Colour (0xff221e1b).withAlpha (0.0f), pb.x, pb.y, false);
                    tg.addColour (0.6, juce::Colour (0xff221e1b).withAlpha (0.55f));
                    g.setGradientFill (tg);
                    g.fillPath (top);
                }
                {
                    juce::Graphics::ScopedSaveState st (g);
                    g.reduceClipRegion (top);
                    glow (mid, hx + 22.0, hy + 20.0, radial (floorC, { { 0.0, 0.20f }, { 0.6, 0.10f }, { 1.0, 0.0f } }));
                }
                g.setColour (juce::Colour (0xff0b0a0a));
                g.fillPath (front);
                g.setColour (juce::Colour (0xffb8a58a).withAlpha (0.55f));
                g.drawLine (juce::Line<float> (P (ax, ay, fz), P (bx, ay, fz)), 1.2f * builtScale);
                for (const double sx : { ax, bx })   // its sides' edges, fading toward the back
                    for (int i = 0; i < 12; ++i)
                    {
                        g.setColour (juce::Colour (0xffb8a58a).withAlpha (0.30f * (1.0f - (float) i / 12.0f)));
                        g.drawLine (juce::Line<float> (P (sx, ay + (by - ay) * i / 12.0, fz), P (sx, ay + (by - ay) * (i + 1) / 12.0, fz)), 1.0f * builtScale);
                    }
            }
            wire::V3 kitMid {};
            {
                const auto& layout = wire::kitLayout();
                for (const auto& l : layout)
                    kitMid = kitMid + wire::V3 { l.spec.C.x, l.spec.C.y, 0 } * (1.0 / std::max<size_t> (1, layout.size()));
            }
            if (style == 52 || style >= 60)
            {
                // the light above and behind the kit (the page's spotlight): every drum's and stand's shadow cast on the floor
                const wire::V3 L { kitMid.x, kitMid.y + 70.0, fz + 170.0 };
                const float shK = style == 71 ? 0.8f : 1.0f;   // Kris (2027-01-01): "Make floor shadows about 20% dimmer"
                const auto onFloor = [&] (wire::V3 q) { const double k = (L.z - fz) / std::max (1.0, L.z - q.z); return L + (q - L) * k; };
                std::vector<juce::Line<float>> thinShadows;   // 71: the hardware's shadow lines, drawn together below
                for (const auto& it : items)
                {
                    if (it.hasSpec)
                    {
                        const auto ax = wire::normalised (it.mspec.axis);
                        const auto up0 = std::abs (ax.z) < 0.9 ? wire::V3 { 0, 0, 1 } : wire::V3 { 1, 0, 0 };
                        const auto e1 = wire::normalised (wire::cross (ax, up0)), e2 = wire::normalised (wire::cross (ax, e1));
                        std::vector<juce::Point<float>> pts;
                        for (int i = 0; i < 40; ++i)
                        {
                            const double a = juce::MathConstants<double>::twoPi * i / 40;
                            const auto rim = e1 * ((it.mspec.r + 0.9) * std::cos (a)) + e2 * ((it.mspec.r + 0.9) * std::sin (a));
                            for (const auto& cc : { it.mspec.C, it.mspec.C - ax * it.mspec.d })
                            {
                                const auto sp = onFloor (cc + rim);
                                pts.push_back (P (sp.x, sp.y, fz));
                            }
                        }
                        std::sort (pts.begin(), pts.end(), [] (auto a, auto b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
                        std::vector<juce::Point<float>> hull (2 * pts.size());
                        size_t kk = 0;
                        const auto cz = [] (auto o, auto a, auto b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); };
                        for (size_t i = 0; i < pts.size(); ++i) { while (kk >= 2 && cz (hull[kk - 2], hull[kk - 1], pts[i]) <= 0) --kk; hull[kk++] = pts[i]; }
                        for (size_t i = pts.size() - 1, t = kk + 1; i > 0; --i) { while (kk >= t && cz (hull[kk - 2], hull[kk - 1], pts[i - 1]) <= 0) --kk; hull[kk++] = pts[i - 1]; }
                        hull.resize (kk > 0 ? kk - 1 : 0);
                        if (hull.size() >= 3)
                        {
                            juce::Path sh;
                            sh.startNewSubPath (hull[0]);
                            for (size_t i = 1; i < hull.size(); ++i) sh.lineTo (hull[i]);
                            sh.closeSubPath();
                            for (const float w : { 9.0f, 5.0f, 2.0f })   // a soft edge
                            {
                                g.setColour (juce::Colours::black.withAlpha (0.10f * shK));
                                g.strokePath (sh, juce::PathStrokeType (w * builtScale, juce::PathStrokeType::curved));
                            }
                            g.setColour (juce::Colours::black.withAlpha (0.42f * shK));
                            g.fillPath (sh);
                        }
                    }
                    else if (it.kind == ItemKind::cymbal && it.hasFloor)
                    {
                        // a cymbal: its disc's shadow
                        juce::Path sh;
                        for (int i = 0; i <= 48; ++i)
                        {
                            const double a = juce::MathConstants<double>::twoPi * i / 48;
                            const auto sp = onFloor (it.hwTop + wire::V3 { 9.0 * std::cos (a), 9.0 * std::sin (a), 0 });
                            const auto q = P (sp.x, sp.y, fz);
                            if (i == 0) sh.startNewSubPath (q); else sh.lineTo (q);
                        }
                        sh.closeSubPath();
                        g.setColour (juce::Colours::black.withAlpha (0.28f * shK));
                        g.fillPath (sh);
                    }
                    // (no dark contact spots where the hardware stands on the floor: they read as blots, Kris 2027-01-01)
                    for (const auto& l : it.shadowLines)   // its stand's shadow, soft (52; 71: the drawn hardware's)
                    {
                        if (style != 52 && style != 71)
                            break;
                        const auto a = onFloor (l.first), b = onFloor (l.second);
                        const juce::Line<float> ln (P (a.x, a.y, fz), P (b.x, b.y, fz));
                        if (style == 71)
                        {
                            // thin parts: collected, drawn below as one soft shadow (none for the parts lying on the floor)
                            if (std::max (l.first.z, l.second.z) - fz >= 1.0)
                                thinShadows.push_back (ln);
                            continue;
                        }
                        for (const auto& wa : { std::pair<float, float> { 4.5f, 0.16f }, { 2.6f, 0.26f }, { 1.2f, 0.40f } })
                        {
                            g.setColour (juce::Colours::black.withAlpha (wa.second));
                            g.drawLine (ln, wa.first * builtScale);
                        }
                    }
                }
                if (! thinShadows.empty())
                {
                    // the thin parts' shadows (71), each width drawn whole into a mask and laid down once, so lines that
                    // cross or crowd (a bracket, a beater, the wing bolts) never pile up darker than one line: they had
                    // read as black blots (Kris, 2027-01-01)
                    for (const auto& wa : { std::pair<float, float> { 3.4f, 0.07f }, { 1.8f, 0.12f }, { 0.9f, 0.20f } })
                    {
                        juce::Image mask (juce::Image::SingleChannel, pw, ph, true);
                        {
                            juce::Graphics mg (mask);
                            mg.setColour (juce::Colours::white);
                            for (const auto& ln : thinShadows)
                                mg.drawLine (ln, wa.first * builtScale);
                        }
                        g.setColour (juce::Colours::black.withAlpha (wa.second * 0.9f * shK));
                        g.drawImageAt (mask, 0, 0, true);
                    }
                }
            }
            else
            {
            // the pieces' shadows
            for (const auto& it : items)
                if (it.hasFloor)
                    glow (it.floorAt, it.floorR * 1.15, it.floorR * 1.15, radial (juce::Colours::black, { { 0.0, 0.62f }, { 0.55, 0.34f }, { 1.0, 0.0f } }));
            }
            if (style == 66)
                for (const auto& it : items)
                {
                    if (! it.hasFloor)
                        continue;
                    const bool cym = it.kind == ItemKind::cymbal;
                    const juce::Colour tint = cym ? juce::Colour (0xffd4a060) : juce::Colour (0xff58c878);
                    const double r = cym ? 11.0 : it.floorR * 1.35;
                    glow (it.floorAt, r, r, radial (tint, { { 0.0, 0.36f }, { 0.6, 0.15f }, { 1.0, 0.0f } }));
                }
            if (style == 63)
                for (const auto& it : items)
                    for (const auto& l : it.shadowLines)
                    {
                        // the stand in silhouette: matte black, a thin edge of light on the side toward the spotlight
                        const auto a = P (l.first.x, l.first.y, l.first.z), b = P (l.second.x, l.second.y, l.second.z);
                        const float lift = std::max (0.0f, juce::jlimit (0.0f, 1.0f, (gFadeBottom - (float) designArea.getY() - 0.5f * (a.y + b.y) / builtScale) / 70.0f));
                        if (lift <= 0.0f)
                            continue;
                        g.setColour (juce::Colour (0xff050505).withAlpha (lift));
                        g.drawLine (juce::Line<float> (a, b), 3.4f * builtScale);
                        const float toLight = (0.5f * (a.x + b.x) < (float) pw * 0.5f) ? 1.0f : -1.0f;
                        const juce::Point<float> off (toLight * 1.3f * builtScale, -0.4f * builtScale);
                        g.setColour (juce::Colour (0xffc8b490).withAlpha (0.55f * lift));
                        g.drawLine (juce::Line<float> (a + off, b + off), 0.9f * builtScale);
                    }
            if (style == 65)
            {
                g.restoreState();
                // the rim of light round its top
                g.setColour (juce::Colour (0xffe0c9a0).withAlpha (0.14f));
                g.strokePath (daisTop, juce::PathStrokeType (7.0f * builtScale));
                g.setColour (juce::Colour (0xffe0c9a0).withAlpha (0.55f));
                g.strokePath (daisTop, juce::PathStrokeType (1.3f * builtScale));
            }
            if (style == 51)
            {
                // a polished floor: every drum's reflection, dim, blurred, fading with depth below the floor
                wire::Canvas refl;
                refl.reset (pw, ph, (float) designArea.getX(), (float) designArea.getY(), builtScale);
                refl.clear();
                const auto mirror = [fz] (wire::V3 q) { return wire::V3 { q.x, q.y, 2.0 * fz - q.z }; };
                const auto mirrorDir = [] (wire::V3 v) { return wire::V3 { v.x, v.y, -v.z }; };
                for (const auto& it : items)
                {
                    if (! it.hasSpec)
                        continue;
                    auto k = it.mcam;
                    k.pos = mirror (k.pos); k.f = mirrorDir (k.f); k.r = mirrorDir (k.r); k.u = mirrorDir (k.u);
                    k.about = mirror (k.about);
                    auto dr = wire::drawDrum (it.mspec, k, 0.0, finish);
                    const float contactY = it.mcam.project (it.floorAt).y;
                    for (auto& sg : dr.segments)
                    {
                        const float ym = 0.5f * (sg.a.y + sg.b.y);
                        const float f = 0.62f * std::exp (-std::max (0.0f, ym - contactY) / 90.0f);
                        sg.c = sg.c * f;
                    }
                    refl.darken (dr.hides, 1.0f);
                    refl.draw (dr.segments, false);
                }
                // a soft blur (three box passes each way) and onto the floor
                const int R = std::max (1, juce::roundToInt (1.0f * builtScale));
                std::vector<float> tmp ((size_t) pw * (size_t) ph * 3);
                for (int pass = 0; pass < 3; ++pass)
                {
                    for (int y = 0; y < ph; ++y)
                        for (int x = 0; x < pw; ++x)
                            for (int ch = 0; ch < 3; ++ch)
                            {
                                float sum = 0; int n = 0;
                                for (int dx = -R; dx <= R; ++dx) { const int xx = x + dx; if (xx >= 0 && xx < pw) { sum += refl.pixel (xx, y)[ch]; ++n; } }
                                tmp[3 * ((size_t) y * pw + x) + ch] = sum / (float) n;
                            }
                    for (int y = 0; y < ph; ++y)
                        for (int x = 0; x < pw; ++x)
                            for (int ch = 0; ch < 3; ++ch)
                            {
                                float sum = 0; int n = 0;
                                for (int dy = -R; dy <= R; ++dy) { const int yy = y + dy; if (yy >= 0 && yy < ph) { sum += tmp[3 * ((size_t) yy * pw + x) + ch]; ++n; } }
                                refl.pixel (x, y)[ch] = sum / (float) n;
                            }
                }
                juce::Image::BitmapData bd (bgF, juce::Image::BitmapData::readWrite);
                for (int y = 0; y < ph; ++y)
                    for (int x = 0; x < pw; ++x)
                    {
                        auto* px = reinterpret_cast<juce::PixelARGB*> (bd.getPixelPointer (x, y));
                        const float* r = refl.pixel (x, y);
                        px->setARGB (255, (juce::uint8) std::min (255.0f, px->getRed() + r[0]), (juce::uint8) std::min (255.0f, px->getGreen() + r[1]),
                                     (juce::uint8) std::min (255.0f, px->getBlue() + r[2]));
                    }
            }
            if (style == 35)   // the cones: from a wide soft foot up to where the piece is held
                for (const auto& it : items)
                {
                    if (! it.hasFloor || it.hw.empty() || it.footOnKick)
                        continue;
                    const auto foot = wire::V3 { it.hwTop.x, it.hwTop.y, fz };
                    // an up-light: a short soft cone from the foot, a third of the way up
                    const auto tip = foot + wire::V3 { 0, 0, (it.hwTop.z - fz) * 0.35 };
                    const auto pt = P (tip.x, tip.y, tip.z), pf = P (foot.x, foot.y, fz);
                    const auto pl = P (foot.x - 3.5, foot.y, fz), pr = P (foot.x + 3.5, foot.y, fz);
                    juce::Path cone;
                    cone.startNewSubPath (pl); cone.lineTo (pt); cone.lineTo (pr); cone.closeSubPath();
                    juce::ColourGradient cg (juce::Colour (0xffe6d2ae).withAlpha (0.22f), pf.x, pf.y, juce::Colour (0xffe6d2ae).withAlpha (0.0f), pt.x, pt.y, false);
                    g.setGradientFill (cg);
                    g.fillPath (cone);
                    glow (foot, 4.0, 4.0, radial (juce::Colour (0xffe6d2ae), { { 0.0, 0.40f }, { 1.0, 0.0f } }));
                }
            if (style >= 41 && style <= 46)
                for (const auto& it : items)
                    for (const auto& f : it.feet)
                        for (double r = 2.5; r <= 7.5; r += 2.5)
                        {
                            g.setColour (juce::Colour (0xffe8d6b6).withAlpha (0.5f * (float) (1.0 - r / 10.0)));
                            g.strokePath (ellipsePath (wire::V3 { f.x, f.y, fz }, r, r), juce::PathStrokeType (0.9f * builtScale));
                        }
            if (style == 21 || style == 24 || (style >= 31 && style <= 37))
                for (const auto& it : items)
                {
                    if (! it.hasFloor)
                        continue;
                    // 21: small rings where each post of light meets the floor; 24: rings under each piece, as drops
                    const bool kick = it.kind == ItemKind::drum && it.hwTop.z <= 0.0;
                    const bool posts = style != 24;
                    const wire::V3 c = posts ? wire::V3 { it.hwTop.x, it.hwTop.y, fz } : it.floorAt;
                    const double rMax = posts ? 9.0 : it.floorR * 1.5, step = posts ? 3.0 : it.floorR * 0.5;
                    if (posts && (kick || it.hw.empty() || it.footOnKick))
                        continue;
                    for (double r = step; r <= rMax; r += step)
                    {
                        const float a = (posts ? (style == 31 ? 0.3f : 0.5f) : 0.32f) * (float) (1.0 - r / (rMax + step));
                        g.setColour (juce::Colour (0xffe8d6b6).withAlpha (a));
                        g.strokePath (ellipsePath (c, r, r), juce::PathStrokeType ((posts ? 0.9f : 0.8f) * builtScale));
                    }
                }
            // the floor behind the drums and cymbals: the background as it was inside their outlines (the wireframes
            // are open, so without this the floor shows through them)
            juce::Path cover;
            const auto addPolys = [&] (const std::vector<std::vector<wire::Pt>>& polys) {
                for (const auto& poly : polys)
                {
                    if (poly.size() < 3)
                        continue;
                    juce::Path q;
                    q.startNewSubPath (toPx (poly[0]));
                    for (size_t i = 1; i < poly.size(); ++i)
                        q.lineTo (toPx (poly[i]));
                    q.closeSubPath();
                    cover.addPath (q);
                }
            };
            for (const auto& it : items)
            {
                if (it.kind == ItemKind::drum)
                {
                    addPolys (it.drawing.hides);
                    addPolys ({ it.drawing.bodyHull });
                    addPolys ({ it.cover });
                }
                else if (it.kind == ItemKind::cymbal)
                    addPolys (it.cymbal.hides);
            }
            juce::ignoreUnused (cover);
            const auto restore = [&] (const std::vector<wire::Pt>& poly) {
                if (poly.size() < 3)
                    return;
                juce::Path q;
                q.startNewSubPath (toPx (poly[0]));
                for (size_t i = 1; i < poly.size(); ++i)
                    q.lineTo (toPx (poly[i]));
                q.closeSubPath();
                juce::Graphics::ScopedSaveState st (g);
                g.reduceClipRegion (q);
                g.drawImageAt (bg, 0, 0);
            };
            for (const auto& it : items)
            {
                if (it.kind == ItemKind::drum)
                {
                    for (const auto& poly : it.drawing.hides)
                        restore (poly);
                    restore (it.drawing.bodyHull);
                    restore (it.cover);
                }
                else if (it.kind == ItemKind::cymbal)
                    for (const auto& poly : it.cymbal.hides)
                        restore (poly);
            }
        }
        if (mode == Mode::kit && (style == 3 || style == 4 || style == 5))
        {
            const auto cam = kitCam();
            const auto toPx = [this] (wire::Pt q) { return juce::Point<float> ((q.x - (float) designArea.getX()) * builtScale, (q.y - (float) designArea.getY()) * builtScale); };
            const auto floorPath = [&] (wire::V3 c, double rx, double ry) {
                juce::Path path;
                for (int i = 0; i <= 64; ++i)
                {
                    const double a = juce::MathConstants<double>::twoPi * i / 64;
                    const auto q = toPx (cam.project (c + wire::V3 { rx * std::cos (a), ry * std::sin (a), 0 }));
                    if (i == 0) path.startNewSubPath (q); else path.lineTo (q);
                }
                path.closeSubPath();
                return path;
            };
            // a floor ellipse (rx, ry inches about c) filled with a radial gradient from `mid` at its centre to nothing at its edge
            const auto floorGlow = [&] (wire::V3 c, double rx, double ry, juce::Colour mid) {
                const auto o = toPx (cam.project (c)), pu = toPx (cam.project (c + wire::V3 { rx, 0, 0 })), pv = toPx (cam.project (c + wire::V3 { 0, ry, 0 }));
                juce::Graphics::ScopedSaveState st (g);
                g.addTransform (juce::AffineTransform (pu.x - o.x, pv.x - o.x, o.x, pu.y - o.y, pv.y - o.y, o.y));
                juce::ColourGradient grad (mid, 0.0f, 0.0f, mid.withAlpha (0.0f), 1.0f, 0.0f, true);
                grad.addColour (0.55, mid.withMultipliedAlpha (0.55f));
                g.setGradientFill (grad);
                g.fillEllipse (-1.0f, -1.0f, 2.0f, 2.0f);
            };
            // the pool of light on the floor under the kit: the floor points' middle, inside the view
            double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
            for (const auto& it : items)
                if (it.hasFloor)
                {
                    x0 = std::min (x0, it.floorAt.x); x1 = std::max (x1, it.floorAt.x);
                    y0 = std::min (y0, it.floorAt.y); y1 = std::max (y1, it.floorAt.y);
                }
            if (x0 < x1)
            {
                const wire::V3 mid { 0.5 * (x0 + x1), 0.5 * (y0 + y1) - 4.0, mockFloorZ() };
                double rx = 0.5 * (x1 - x0) + 14.0, ry = 0.5 * (y1 - y0) + 16.0;
                // smaller until it fits the view with a margin (its edge fades to nothing there anyway)
                for (int tries = 0; tries < 20; ++tries)
                {
                    float ex0 = 1e9f, ex1 = -1e9f, ey1 = -1e9f;
                    for (int i = 0; i < 48; ++i)
                    {
                        const double a = juce::MathConstants<double>::twoPi * i / 48;
                        const auto q = toPx (cam.project (mid + wire::V3 { rx * std::cos (a), ry * std::sin (a), 0 }));
                        ex0 = std::min (ex0, q.x); ex1 = std::max (ex1, q.x); ey1 = std::max (ey1, q.y);
                    }
                    if (ex0 >= 20.0f * builtScale && ex1 <= (float) pw - 20.0f * builtScale && ey1 <= (float) ph - 8.0f * builtScale)
                        break;
                    rx *= 0.95;
                    ry *= 0.95;
                }
                floorGlow (mid, rx, ry, juce::Colour (0xff8f8578).withAlpha (0.20f));
            }
            // each piece's shadow where it meets the floor
            for (const auto& it : items)
                if (it.hasFloor)
                    floorGlow (it.floorAt, it.floorR * 1.15, it.floorR * 1.15, juce::Colours::black.withAlpha (0.62f));
        }
    }
    base.assign ((size_t) pw * (size_t) ph * 3, 0);
    bgRGB.assign ((size_t) pw * (size_t) ph * 3, 0);
    {
        {
            // MOCKUP: the floor fades out over the view's last 70 units (the floor in front runs past its edge)
            const juce::Image::BitmapData b0 (bg, juce::Image::BitmapData::readOnly);
            juce::Image::BitmapData bf (bgF, juce::Image::BitmapData::readWrite);
            const int band = juce::roundToInt (70.0f * builtScale), side = juce::roundToInt (90.0f * builtScale);
            for (int y = 0; y < ph; ++y)
            {
                const float ty = y >= ph - band ? (float) (y - (ph - band)) / (float) band : 0.0f;
                for (int x = 0; x < pw; ++x)
                {
                    const float tx = x < side ? 1.0f - (float) x / (float) side : (x >= pw - side ? (float) (x - (pw - side)) / (float) side : 0.0f);
                    const float t = std::max (ty, tx);
                    if (t <= 0.0f)
                        continue;
                    const auto* p0 = reinterpret_cast<const juce::PixelARGB*> (b0.getPixelPointer (x, y));
                    auto* pf = reinterpret_cast<juce::PixelARGB*> (bf.getPixelPointer (x, y));
                    const auto mix = [t] (int a, int b) { return (juce::uint8) juce::roundToInt ((float) b + (float) (a - b) * t); };
                    pf->setARGB (255, mix (p0->getRed(), pf->getRed()), mix (p0->getGreen(), pf->getGreen()), mix (p0->getBlue(), pf->getBlue()));
                }
            }
        }
        const juce::Image::BitmapData src (bg, juce::Image::BitmapData::readOnly);
        const juce::Image::BitmapData srcF (bgF, juce::Image::BitmapData::readOnly);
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
                const auto* bf = reinterpret_cast<const juce::PixelARGB*> (srcF.getPixelPointer (x, y));
                const float* c = canvas.pixel (x, y);
                std::uint8_t* s = base.data() + 3 * ((size_t) y * (size_t) pw + (size_t) x);
                std::uint8_t* bgp = bgRGB.data() + 3 * ((size_t) y * (size_t) pw + (size_t) x);
                bgp[0] = b->getRed();
                bgp[1] = b->getGreen();
                bgp[2] = b->getBlue();
                s[0] = std::max (bf->getRed(), clip8 (c[0]));
                s[1] = std::max (bf->getGreen(), clip8 (c[1]));
                s[2] = std::max (bf->getBlue(), clip8 (c[2]));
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
        wire::setLugTurns (spec, lugTurns[(size_t) kit.drum]);
        selDrawing = wire::drawDrum (spec, itemCamera (kit), 1.0, finish);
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
