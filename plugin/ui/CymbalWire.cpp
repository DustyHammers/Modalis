#include "CymbalWire.h"

#include "CymbalHardware.h" // Cymbalis's (shared/cymbal_ui)
#include "JingleDrawing.h"   // Cymbalis's (shared/cymbal_ui): the jingle ring

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

namespace tympanis::ui::wire
{

namespace cw = cymbalis::ui::wire;

namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kDeg = kPi / 180.0;

V3 level (V3 v) { return { v.x, v.y, 0.0 }; }

// The horizontal direction from a point toward the camera.
V3 towardCamera (const Camera& cam, V3 c) { return normalised (level (cam.pos - c)); }

// The convex hull of points, in order around (Andrew's monotone chain).
std::vector<Pt> hull (std::vector<Pt> poly)
{
    std::sort (poly.begin(), poly.end(), [] (Pt a, Pt b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    const auto cross2 = [] (Pt o, Pt a, Pt b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); };
    std::vector<Pt> h (2 * poly.size() + 2);
    size_t m = 0;
    for (size_t i = 0; i < poly.size(); ++i)
    {
        while (m >= 2 && cross2 (h[m - 2], h[m - 1], poly[i]) <= 0)
            --m;
        h[m++] = poly[i];
    }
    for (size_t i = poly.size() - 1, lo = m + 1; i-- > 0;)
    {
        while (m >= lo && cross2 (h[m - 2], h[m - 1], poly[i]) <= 0)
            --m;
        h[m++] = poly[i];
    }
    h.resize (m > 0 ? m - 1 : 0);
    return h;
}

Rgb rgb255 (cw::Rgb c) { return { c.r * 255.0f, c.g * 255.0f, c.b * 255.0f }; }

void grow (float& x0, float& y0, float& x1, float& y1, Pt p)
{
    x0 = std::min (x0, p.x);
    y0 = std::min (y0, p.y);
    x1 = std::max (x1, p.x);
    y1 = std::max (y1, p.y);
}
} // namespace

// ---------------------------------------------------------------------------------------------
// The positions: the approved layout (Kris, 2026-12-09; the layout notes' table). The 20" THIN FLAT
// RIDE's place over Tom 4 is kit cymbal 2's (in place of the RAVEN, kit cymbal 5, which has none
// for now).
namespace
{
const std::vector<CymbalPosition>& defaultPositions()
{
    static const std::vector<CymbalPosition> table {
        // Kris's default kit (2026-12-15, `New_Default.modaliskit`): centre, forward, sideways, turn and drawn size as he
        // placed them (the depth biases as before). 2026-12-14: the hats at y -18.5; the left ride -7.5; the crashes
        // y 10 (forward 2) and 12.5 (-1); the ride over Tom 4 y 3 at 105 %; the right ride y -17. Was (2026-12-09): the hats at -18.1, -14, 28.5 (6, 5); the left
        // ride -31, -4, 44.2 (36.75); the crashes -11.8, -6, 47.8 (26.5) and 9, -6, 47.4 (23.25); the ride over Tom 4
        // 27.5, -16, 53.1 (47.5, turned -8); the right ride 42.3, -6, 35.4 (26.75, -12); all at 100 %.
        { "hi-hat", 8, { -24.5, -20.5, 30.0 }, -3.0, 1.0, 0.0, true, 0.0, true, false, 0, 0, 0, 1.25 },
        { "ride, left", 0, { -39.5, -9.5, 47.5 }, 27.0, 11.0, -6.0, false, -40.0, false, false, 0, 0, 0, 1.05 },
        { "crash, 16\"", 6, { -20.0, 8.0, 47.5 }, 5.0, 0.0, 0.0, false, -40.0, false, false, 0, 0, 0, 1.05 },
        { "crash, 18\"", 7, { 4.0, 10.5, 47.0 }, 4.0, 0.0, 0.0, false, -40.0, false, false, 0, 0, 0, 1.05 },
        { "ride, over Tom 4", 1, { 28.5, 1.0, 50.0 }, 37.0, 0.0, -8.0, false, -45.0, false, false, 0, 0, 0, 1.10 },
        { "ride, right", 5, { 40.5, -19.0, 38.5 }, 10.0, -11.0, 26.0, false, 10.0, false },
    };
    return table;
}

std::vector<CymbalPosition>& positionsNow()
{
    static std::vector<CymbalPosition> now = defaultPositions();
    return now;
}
} // namespace

const std::vector<CymbalPosition>& cymbalPositions()
{
    return positionsNow();
}

void setKitCymbalPlaces (const std::vector<KitCymbalPlace>& places)
{
    auto& now = positionsNow();
    now = defaultPositions();
    for (size_t k = 0; k < places.size(); ++k)
    {
        if (places[k].pedalPlaced)
            for (auto& q : now)
                if (q.kitCymbal == (int) k)
                {
                    q.pedalSet = true;
                    q.pedalX = places[k].pedal.x;
                    q.pedalY = places[k].pedal.y;
                    q.pedalHeading = places[k].pedal.turn;
                }
        if (places[k].cablePlaced)
            for (auto& q : now)
                if (q.kitCymbal == (int) k)
                {
                    q.cableSet = true;
                    q.cable = places[k].cable;
                }
        if (! places[k].placed)
            continue;
        const auto& p = places[k].pose;
        CymbalPosition* at = nullptr;
        for (auto& q : now)
            if (q.kitCymbal == (int) k)
                at = &q;
        if (at == nullptr)
        {
            now.push_back ({ "placed", (int) k, {}, 0, 0, 0, false, 0.0, true });   // a pedal if it plays hats
            at = &now.back();
        }
        if (places[k].pedalPlaced)
        {
            at->pedalSet = true;
            at->pedalX = places[k].pedal.x;
            at->pedalY = places[k].pedal.y;
            at->pedalHeading = places[k].pedal.turn;
        }
        if (places[k].cablePlaced)
        {
            at->cableSet = true;
            at->cable = places[k].cable;
        }
        at->centre = { p.x, p.y, p.z };
        at->towardDeg = p.forward;
        at->sideDeg = p.sideways;
        at->yawDeg = p.turn;
        at->drawScale = p.size;
    }
}

HiHatPedalPlace hiHatPedalPlace (const CymbalPosition& p)
{
    if (p.pedalSet)
        return { p.pedalX, p.pedalY, p.pedalHeading };
    const auto& home = defaultPositions()[0];   // the hats, where the default kit has them
    if (p.centre.x == home.centre.x && p.centre.y == home.centre.y && p.yawDeg == home.yawDeg)
        return kHiHatPedal;
    const double t = (p.yawDeg - home.yawDeg) * kDeg;
    const double dx = kHiHatPedal.x - home.centre.x, dy = kHiHatPedal.y - home.centre.y;
    if (t == 0)
        return { p.centre.x + dx, p.centre.y + dy, kHiHatPedal.headingDeg };   // as before where not turned
    return { p.centre.x + dx * std::cos (t) - dy * std::sin (t), p.centre.y + dx * std::sin (t) + dy * std::cos (t),
             kHiHatPedal.headingDeg + (p.yawDeg - home.yawDeg) };
}

bool kitCymbalPedal (int kitCymbal, HiHatPedalPlace& out)
{
    const int i = positionOfKitCymbal (kitCymbal);
    if (i < 0 || ! cymbalPositions()[(size_t) i].pedal)
        return false;
    out = hiHatPedalPlace (cymbalPositions()[(size_t) i]);
    return true;
}

bool drawnCymbalPose (int kitCymbal, KitPose& out)
{
    const int i = positionOfKitCymbal (kitCymbal);
    if (i < 0)
        return false;
    const auto& q = cymbalPositions()[(size_t) i];
    out = { q.centre.x, q.centre.y, q.centre.z, q.towardDeg, q.sideDeg, q.yawDeg };
    return true;
}

int positionOfKitCymbal (int kitCymbal)
{
    const auto& t = cymbalPositions();
    for (size_t i = 0; i < t.size(); ++i)
        if (t[i].kitCymbal == kitCymbal)
            return (int) i;
    return -1;
}

V3 positionAxis (const CymbalPosition& p)
{
    V3 base { 0, 0, 1 };
    if (p.fromSnare)
        base = defaultSnareAxis();   // the default kit's Snare's, fixed: moving or tilting the Snare leaves the hats (Kris, 2026-12-10)
    V3 tw = towardCamera (kitAimCamera(), p.centre);
    const double yw = p.yawDeg * kDeg;
    tw = { tw.x * std::cos (yw) - tw.y * std::sin (yw), tw.x * std::sin (yw) + tw.y * std::cos (yw), 0.0 };
    const V3 right = cross ({ 0, 0, 1 }, tw);
    return normalised (normalised (base) + std::tan (p.towardDeg * kDeg) * tw + std::tan (p.sideDeg * kDeg) * right);
}

// ---------------------------------------------------------------------------------------------
std::shared_ptr<const cw::Geometry> cymbalGeometry (const cymbalis::ui::CymbalShape& shape)
{
    static std::vector<std::shared_ptr<const cw::Geometry>> built;
    for (const auto& g : built)
        if (&g->shape == &shape)
            return g;
    built.push_back (std::make_shared<const cw::Geometry> (shape));
    return built.back();
}

double cymbalRadius (const cymbalis::ui::CymbalShape& shape)
{
    double r = shape.R;
    if (shape.hasStackRows)   // a stack: its largest piece (a CHIME STACK's is under its top)
        for (int k = 0; k < shape.numLower; ++k)
            if (shape.lower[(size_t) k] != nullptr)
                r = std::max (r, shape.lower[(size_t) k]->R);
    return r;
}

namespace
{
// A mesh vertex's ring (its radius's index) and spoke (its angle's index).
int rowOf (const cw::Geometry& g, std::uint32_t v)
{
    return ! g.vertexRadial.empty() ? (int) g.vertexRadial[v] : (int) v / cw::kSamples;
}
int colOf (const cw::Geometry& g, std::uint32_t v)
{
    return ! g.vertexAngle.empty() ? (int) g.vertexAngle[v] : (int) v % cw::kSamples;
}
// The rings and spokes of the mesh's 1-unit lines, in order: the rings of the segments along a
// ring, the spokes of those along a spoke.
void ringsAndSpokes (const cw::Geometry& g, std::vector<int>& rows, std::vector<int>& cols)
{
    rows.clear();
    cols.clear();
    for (int k = 0; 2 * k < g.numThinIndices; ++k)
    {
        const auto a = g.lineIndices[(size_t) (2 * k)], b = g.lineIndices[(size_t) (2 * k + 1)];
        if (rowOf (g, a) == rowOf (g, b))
            rows.push_back (rowOf (g, a));
        else if (colOf (g, a) == colOf (g, b))
            cols.push_back (colOf (g, a));
    }
    for (auto* v : { &rows, &cols })
    {
        std::sort (v->begin(), v->end());
        v->erase (std::unique (v->begin(), v->end()), v->end());
    }
}
double median (std::vector<double> v)
{
    if (v.empty())
        return 0.0;
    std::nth_element (v.begin(), v.begin() + (std::ptrdiff_t) (v.size() / 2), v.end());
    return v[v.size() / 2];
}
} // namespace

// The mesh lines kept: every detail.rings-th ring and detail.spokes-th spoke of the 1-unit lines, by
// their order (1: all); the 2-unit lines (the rim and the bell ring) all.
KitCymbalWire::Mesh KitCymbalWire::meshFor (const cw::Geometry& g, Detail detail)
{
    Mesh m;
    const int ns = (int) g.lineIndices.size() / 2, nv = g.numVertices();
    std::vector<int> rows, cols;
    ringsAndSpokes (g, rows, cols);
    const auto rank = [] (const std::vector<int>& v, int x) { return (int) (std::lower_bound (v.begin(), v.end(), x) - v.begin()); };
    std::vector<bool> used ((size_t) nv, false);
    for (int k = 0; k < ns; ++k)
    {
        const auto a = g.lineIndices[(size_t) (2 * k)], b = g.lineIndices[(size_t) (2 * k + 1)];
        bool keep = true;
        if (2 * k < g.numThinIndices)
        {
            if (rowOf (g, a) == rowOf (g, b))
                keep = rank (rows, rowOf (g, a)) % detail.rings == 0;
            else if (colOf (g, a) == colOf (g, b))
                keep = rank (cols, colOf (g, a)) % detail.spokes == 0;
        }
        if (! keep)
            continue;
        m.segments.push_back (k);
        used[a] = used[b] = true;
    }
    for (int v = 0; v < nv; ++v)
        if (used[(size_t) v])
            m.vertices.push_back ((std::uint32_t) v);
    return m;
}

// The gaps on screen (design units) between neighbouring rings and spokes of the mesh's 1-unit
// lines at rest: the median of each two neighbouring rings' mean distance apart (16 angles round);
// the median of each two neighbouring spokes' distance apart at the radius that halves the
// cymbal's area (1 / sqrt 2: the spokes close in toward the bell).
KitCymbalWire::Gaps KitCymbalWire::gapsOf (const cw::Geometry& g) const
{
    std::vector<int> rows, cols;
    ringsAndSpokes (g, rows, cols);
    const bool dented = ! g.vertexRadial.empty();
    const auto pl = placeOf (g);
    const auto radius = [&] (int row) { return dented ? g.fineR[(size_t) row] : g.rings[(size_t) row]; };
    const auto at = [&] (double r, double theta) {
        return cam.project (pl.world (r * std::cos (theta), r * std::sin (theta), g.restHeight (r) + g.shape.z));
    };
    const auto dist = [] (Pt a, Pt b) { return std::hypot ((double) (a.x - b.x), (double) (a.y - b.y)); };
    Gaps gaps;
    std::vector<double> d;
    for (size_t i = 1; i < rows.size(); ++i)
    {
        double sum = 0.0;
        for (int j = 0; j < 16; ++j)
        {
            const double theta = 2.0 * kPi * j / 16.0;
            sum += dist (at (radius (rows[i - 1]), theta), at (radius (rows[i]), theta));
        }
        d.push_back (sum / 16.0);
    }
    gaps.ring = median (d);
    d.clear();
    const double rs = 1.0 / std::sqrt (2.0);
    for (size_t i = 0; i < cols.size(); ++i)
    {
        const int a = cols[i], b = i + 1 < cols.size() ? cols[i + 1] : cols[0] + g.around;
        d.push_back (dist (at (rs, 2.0 * kPi * a / g.around), at (rs, 2.0 * kPi * b / g.around)));
    }
    gaps.spoke = median (d);
    return gaps;
}

bool KitCymbalWire::setDetail (double pxPerUnit)
{
    const auto detailFor = [pxPerUnit] (const Gaps& gp) {
        const auto stride = [pxPerUnit] (double gap) {
            const double px = gap * pxPerUnit;
            return px >= kMeshMinGapPx || px <= 0.0 ? 1 : (int) std::ceil (kMeshMinGapPx / px - 1.0e-9);
        };
        return Detail { stride (gp.ring), stride (gp.spoke) };
    };
    const Detail t = detailFor (topGaps), l = detailFor (lowerGaps);
    bool piecesChanged = false;
    for (auto& p : pieces)
        if (const Detail d = detailFor (p.gaps); ! (d == p.detail))
        {
            p.detail = d;
            p.mesh = meshFor (*p.geo, d);
            piecesChanged = true;
        }
    if (t == topDetail && (lower == nullptr || l == lowerDetail))
        return piecesChanged;
    topDetail = t;
    topMesh = meshFor (*top, t);
    if (lower != nullptr)
    {
        lowerDetail = l;
        lowerMesh = meshFor (*lower, l);
        lowerLines.clear();
        addLines (*lower, lowerMesh, lowerFrame, lowerLines);
    }
    return true;
}

KitCymbalWire::KitCymbalWire (const CymbalPosition& position, int preset, const Camera& camIn) : presetIndex (preset), cam (camIn)
{
    const auto& shape = *cymbalis::kPresets[(size_t) preset].shape;
    top = cymbalGeometry (shape);
    topMesh = meshFor (*top, topDetail);
    // the hats' bottom cymbal (Cymbalis's lower[0]; a stack's rows say it is a stack, not hats: a CHIME STACK has
    // one piece under its top, Cymbalis #116)
    if (shape.numLower == 1 && shape.lower[0] != nullptr && ! shape.hasStackRows)
    {
        lower = cymbalGeometry (*shape.lower[0]);
        lowerMesh = meshFor (*lower, lowerDetail);
    }
    // a stack (PRIMAL STACK, the CHIME STACKS): its pieces under its top one, each at its own size and height
    if (shape.hasStackRows)
        for (int k = 0; k < shape.numLower; ++k)
        {
            Piece p;
            p.geo = cymbalGeometry (*shape.lower[(size_t) k]);
            p.mesh = meshFor (*p.geo, p.detail);
            pieces.push_back (std::move (p));
        }

    // its frame: the axis given, X across the view (as near the screen's right as it can be), Y
    // toward the viewer
    const V3 n = positionAxis (position);
    const V3 right = cross ({ 0, 0, 1 }, towardCamera (cam, position.centre));
    place.C = position.centre;
    place.R = shape.R;
    place.ez = n;
    place.ex = normalised (right - dot (right, n) * n);
    place.ey = cross (place.ex, place.ez);
    depthInOrder = cam.depth (position.centre) + position.depthBias;
    pxPerR = std::abs (cam.project (place.world (1, 0, 0)).x - cam.project (place.world (-1, 0, 0)).x) * 0.5;
    topGaps = gapsOf (*top);
    if (lower != nullptr)
        lowerGaps = gapsOf (*lower);
    for (auto& p : pieces)
    {
        p.gaps = gapsOf (*p.geo);
        p.frame.resize (*p.geo);
        p.disp.assign ((size_t) p.geo->numVertices(), 0.0f);
    }

    frame.resize (*top);
    disp.assign ((size_t) top->numVertices(), 0.0f);
    if (lower != nullptr)
    {
        lowerFrame.resize (*lower);
        lowerDisp.assign ((size_t) lower->numVertices(), 0.0f);
        cw::evaluate (*lower, nullptr, 0, 0.0, lowerFrame, lowerDisp); // the bottom cymbal never moves
        addLines (*lower, lowerMesh, lowerFrame, lowerLines);
    }

    // the box it can reach: at rest and fully open, the wobble (a rim tilted by up to 0.15 R), the
    // largest flash (full velocity, a shoulder: 3 radii of its blur) and the bloom
    CymbalDrawing d;
    rx0 = ry0 = 1.0e9f;
    rx1 = ry1 = -1.0e9f;
    for (double o : { 0.0, 1.0 })
    {
        draw (nullptr, 0, 0.0, o, 0.0, d);
        rx0 = std::min (rx0, d.x0);
        ry0 = std::min (ry0, d.y0);
        rx1 = std::max (rx1, d.x1);
        ry1 = std::max (ry1, d.y1);
        if (lower == nullptr)
            break;
    }
    const double pxPerRMost = pxPerR * cymbalRadius (shape) / shape.R; // a stack's largest piece
    const auto flashReach = (float) (3.0 * 32.0 * 1.3 * pxPerR / top->camera.scale);
    const auto margin = (float) (0.15 * pxPerRMost) + flashReach + 12.0f;
    rx0 -= margin;
    ry0 -= margin;
    rx1 += margin;
    ry1 += margin;
}

void KitCymbalWire::reach (float& x0, float& y0, float& x1, float& y1) const noexcept
{
    x0 = rx0;
    y0 = ry0;
    x1 = rx1;
    y1 = ry1;
}

cw::Hit KitCymbalWire::makeHit (double position, double velocity, bool shoulder, bool rim, double startMs, double random01, int row) const
{
    const double angle = (45.0 + 24.0 * (random01 - 0.5)) * kDeg;
    const auto& shape = top->shape;
    if (shape.hasStackRows && row >= 0 && row < (int) shape.stackRows.size())
    {
        // as Cymbalis's HitDisplay: the row's own piece, at its radius, and the row's wobble of the stack
        const auto& sr = shape.stackRows[(size_t) row];
        const auto* g = sr.piece == 0 ? top.get() : (sr.piece - 1 < (int) pieces.size() ? pieces[(size_t) (sr.piece - 1)].geo.get() : nullptr);
        if (g != nullptr)
        {
            auto h = cw::makeHitAt (*g, startMs, sr.radius, sr.edge, std::clamp (velocity, 0.0, 1.0), shoulder, angle);
            h.piece = (std::uint8_t) sr.piece;
            h.ownMotion = true;
            h.motion = { sr.amplitude, sr.tau, sr.frequency, sr.spin };
            return h;
        }
    }
    return cw::makeHit (*top, startMs, position, std::clamp (velocity, 0.0, 1.0), shoulder, angle, rim);
}

// A geometry's mesh and surface lines with its frame (tilt, spin, lift), in the kit's world.
void KitCymbalWire::addLines (const cw::Geometry& g, const Mesh& mesh, const cw::Frame& f, std::vector<Segment>& out)
{
    // Cymbalis's widths (1 and 2 units on the mesh, the surface lines' own) at the cymbal's size here:
    // its radius is camera.scale units there, pxPerR here
    const auto pl = placeOf (g);
    const float u = (float) (pxPerR * g.shape.R / place.R / g.camera.scale);
    const int nv = g.numVertices();
    at.resize ((size_t) nv);
    shade.resize ((size_t) nv);
    const double phiSpin = f.spinDeg * kDeg;
    double yTop = 1e9, yBot = -1e9;
    for (const auto xv : mesh.vertices)
    {
        const int x = (int) xv;
        const double r = g.vertexR[(size_t) x];
        const double phi = g.vertexTheta[(size_t) x] + phiSpin;
        const double X = r * std::cos (phi), Y = r * std::sin (phi);
        const double Z = f.height[(size_t) x] + f.lift - 2.2 * (X * f.tiltX + Y * f.tiltY);
        at[(size_t) x] = cam.project (pl.world (X, Y, Z));
        shade[(size_t) x] = cw::shadeAt (g, f, x);
        yTop = std::min (yTop, (double) at[(size_t) x].y);
        yBot = std::max (yBot, (double) at[(size_t) x].y);
    }
    const auto ytl = [&] (double y) { return 1.0 - (y - yTop) / std::max (yBot - yTop, 1.0); };
    // Cymbalis's 1 and 2 unit lines are 1 and 1.5 here, at the kit's size
    out.reserve (out.size() + mesh.segments.size() + g.surface.size() / 2);
    for (const int k : mesh.segments)
    {
        const auto a = g.lineIndices[(size_t) (2 * k)], b = g.lineIndices[(size_t) (2 * k + 1)];
        const auto c = cw::segmentColour (g, f, k, shade[a], ytl (at[a].y), shade[b], ytl (at[b].y));
        out.push_back ({ at[a], at[b], rgb255 (c), (2 * k < g.numThinIndices ? 1.0f : 2.0f) * u, false });
    }
    for (size_t k = 0; k + 1 < g.surface.size(); k += 2)
    {
        Pt p[2];
        cw::Rgb c[2];
        for (size_t e = 0; e < 2; ++e)
        {
            const auto& v = g.surface[k + e];
            const double phi = v.theta + phiSpin;
            const double X = v.r * std::cos (phi), Y = v.r * std::sin (phi);
            const double Z = v.z + f.lift - 2.2 * (X * f.tiltX + Y * f.tiltY);
            p[e] = cam.project (pl.world (X, Y, Z));
            c[e] = cw::surfaceColour (v, ytl (p[e].y), g.shape.roseK);
        }
        const double dent = 0.5 * (g.surface[k].dent + g.surface[k + 1].dent);
        const auto cc = cw::lineDent ({ 0.5f * (c[0].r + c[1].r), 0.5f * (c[0].g + c[1].g), 0.5f * (c[0].b + c[1].b) }, dent);
        out.push_back ({ p[0], p[1], rgb255 (cc), g.surface[k].width * u, false });
    }
}

// The rim's outline on screen (convex: the rim is nearly an ellipse).
std::vector<Pt> KitCymbalWire::rimOutline (const cw::Geometry& g, const cw::Frame& f) const
{
    std::vector<Pt> poly;
    poly.reserve (g.rimVertices.size());
    const auto pl = placeOf (g);
    const double phiSpin = f.spinDeg * kDeg;
    for (auto vi : g.rimVertices)
    {
        const double r = g.vertexR[vi];
        const double phi = g.vertexTheta[vi] + phiSpin;
        const double X = r * std::cos (phi), Y = r * std::sin (phi);
        const double Z = f.height[vi] + f.lift - 2.2 * (X * f.tiltX + Y * f.tiltY);
        poly.push_back (cam.project (pl.world (X, Y, Z)));
    }
    return hull (std::move (poly));
}

bool KitCymbalWire::draw (const cw::Hit* hits, int numHits, double nowMs, double opening, double sel, CymbalDrawing& out)
{
    out.hides.clear();
    out.segments.clear();
    out.clears.clear();
    out.segments2.clear();
    out.flashes.clear();
    out.more.clear();
    if (stack())
        return drawStack (hits, numHits, nowMs, sel, out);
    const auto& g = *top;
    const bool hat = lower != nullptr;
    opening = std::clamp (opening, 0.0, 1.0);
    frame.lift = hat ? opening * cw::kHiHatMaxGap : 0.0;
    frame.wobble = hat ? 0.15 + 0.85 * opening : 1.0;
    cw::evaluate (g, hits, numHits, nowMs, frame, disp);

    // the hardware's points: with the top cymbal's spin and tilt, standing on its lift
    const double a = frame.spinDeg * kDeg, ca = std::cos (a), sa = std::sin (a);
    const auto P = [&] (double x, double y, double z, double zb) {
        const double X = x * ca - y * sa, Y = x * sa + y * ca;
        return cam.project (place.world (X, Y, zb + z - 2.2 * (X * frame.tiltX + Y * frame.tiltY)));
    };
    if (hat)
    {
        // the bottom cymbal hides what is behind it; the top one hides the bottom one where it is in
        // front of it (Cymbalis: opacity 1); the clutch and rod over both, a layer of their own: their
        // solids hide the top cymbal's lines behind them too, as Cymbalis's view hides both cymbals'
        // (2026-12-30; until then they hid the bottom cymbal's only, and the top's showed through)
        out.hides.push_back (rimOutline (*lower, lowerFrame));
        out.segments = lowerLines;
        out.silhouette = rimOutline (g, frame);
        out.clears.push_back (out.silhouette);
        addLines (g, topMesh, frame, out.segments2);
        const double zb = g.restHeight (0.0) + frame.lift;
        CymbalDrawing::Layer clutch;
        for (const auto& s : cw::hiHatHardware().solids)
        {
            std::vector<Pt> pts;
            for (int k = 0; k < 24; ++k)
            {
                const double t = 2 * kPi * k / 24;
                pts.push_back (P (s.r * std::cos (t), s.r * std::sin (t), s.z0, zb));
                pts.push_back (P (s.r * std::cos (t), s.r * std::sin (t), s.z1, zb));
            }
            clutch.clears.push_back (hull (std::move (pts)));
        }
        for (const auto& l : cw::hiHatHardware().lines)
            clutch.segments.push_back ({ P (l.x0, l.y0, l.z0, zb), P (l.x1, l.y1, l.z1, zb), rgb255 (l.colour), l.width * (float) (pxPerR / g.camera.scale), false });
        out.more.push_back (std::move (clutch));
        // the outline for clicks: both cymbals
        auto both = out.silhouette;
        both.insert (both.end(), out.hides[0].begin(), out.hides[0].end());
        out.silhouette = hull (std::move (both));
    }
    else
    {
        out.silhouette = rimOutline (g, frame);
        out.hides.push_back (out.silhouette);
        addLines (g, topMesh, frame, out.segments);
        const auto hw = cw::hardwareFor (g.shape, g.restHeight (0.0));
        for (const auto& s : hw.solids)
        {
            std::vector<Pt> pts;
            for (const auto& p : s)
                pts.push_back (P (p[0], p[1], p[2], frame.lift));
            out.clears.push_back (hull (std::move (pts)));
        }
        for (const auto& l : hw.lines)
            out.segments2.push_back ({ P (l.x0, l.y0, l.z0, frame.lift), P (l.x1, l.y1, l.z1, frame.lift), rgb255 (l.colour), l.width * (float) (pxPerR / g.camera.scale), false });
    }

    // the flashes where it struck, at its rest position (a rim strike: none here; Cymbalis draws its
    // arc on the rim with OpenGL)
    for (int h = 0; h < numHits; ++h)
    {
        const auto& hit = hits[h];
        const double age = (nowMs - hit.startMs) * 0.001, v = hit.velocity;
        const double T = cw::flashSeconds (v);
        if (age < 0.0 || age >= T || hit.zone == cw::Zone::rim)
            continue;
        const Pt c = cam.project (place.world (hit.radius * std::cos (hit.angle), hit.radius * std::sin (hit.angle), g.restHeight (hit.radius) + frame.lift));
        const double k = (1.0 - age / T) * (1.0 - age / T);
        const double rad = (10.0 + 22.0 * v) * (1.0 - 0.3 * age / T) * (hit.shoulder ? 1.3 : 1.0) * pxPerR / g.camera.scale;
        out.flashes.push_back ({ c, (float) rad, (float) ((0.4 + 0.6 * v) * k) });
    }

    if (sel > 0.0)
        for (auto* v : { &out.segments, &out.segments2 })
            for (auto& s : *v)
                s.c = s.c * (1.0 + 0.35 * sel);
    out.x0 = out.y0 = 1.0e9f;
    out.x1 = out.y1 = -1.0e9f;
    for (const auto* v : { &out.segments, &out.segments2 })
        for (const auto& s : *v)
        {
            grow (out.x0, out.y0, out.x1, out.y1, s.a);
            grow (out.x0, out.y0, out.x1, out.y1, s.b);
        }
    return frame.moving;
}

// The jingle rings (Cymbalis #134): built when first switched on, as Cymbalis's CymbalView::setJingles builds them:
// PRIMAL STACK's ring 0 on its 20" china ("st_china"), ring 1 on its top hat (lower[0]), each around its own bell,
// turned a fifth from the back so that no jingle stands behind the hardware.
void KitCymbalWire::setJingles (const std::array<bool, kJingleRings>& on, const std::array<float, kJingleRings * kJinglePairs>& shakes)
{
    jingleOn = on;
    jingleShakes = shakes;
    if (ringsBuilt || ! stack() || ! (on[0] || on[1]))
        return;
    const auto& shape = *cymbalis::kPresets[(size_t) presetIndex].shape;
    constexpr double kBack = 1.5707963267948966, kFifth = 0.6283185307179586;
    int china = -1;
    for (int k = 0; k < shape.numLower && k < (int) pieces.size(); ++k)
        if (std::strcmp (shape.lower[(size_t) k]->key, "st_china") == 0)
            china = k;
    if (china >= 0)
    {
        rings[0] = std::make_shared<const cw::JingleDrawing> (cw::jingleDrawing (*pieces[(size_t) china].geo, shape.lower[(size_t) china]->R, kBack + kFifth));
        ringPiece[0] = china + 1;
    }
    if (china > 0)
    {
        rings[1] = std::make_shared<const cw::JingleDrawing> (cw::jingleDrawing (*pieces[0].geo, shape.lower[0]->R, kBack + kFifth));
        ringPiece[1] = 1;
    }
    ringsBuilt = true;
}

namespace
{
// The jingles' motion, as Cymbalis's JingleDrawing.cpp has it (its value noise, private there): pair p's smooth random
// value 0 .. 1 at `seconds`, `which` one of its streams (the lift, the tip's size, the tip's direction).
std::uint64_t jingleMix (std::uint64_t x) noexcept
{
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}
double jingleUnit (std::uint64_t x) noexcept { return (double) (x >> 11) * (1.0 / 9007199254740992.0); }
double jingleNoise (const cw::JingleDrawing& d, int p, int which, double seconds) noexcept
{
    const double t = seconds * d.rateHz[(std::size_t) p] * (1.0 + 0.37 * which) + d.phase[(std::size_t) p] + 11.0 * which;
    const double k = std::floor (t), f = t - k;
    const auto at = [&] (double step) {
        const std::uint64_t a = 0x632be59bd9b4e019u, b = 0x9e3779b97f4a7c15u;
        return jingleUnit (jingleMix (d.seed + a * (std::uint64_t) (p + 1 + 7 * which) + (std::uint64_t) (std::int64_t) step * b));
    };
    const double w = f * f * (3.0 - 2.0 * f);
    return at (k) + (at (k + 1.0) - at (k)) * w;
}
} // namespace

// The rings on piece `piece` (1 + its index in pieces), each as a layer of its own after its piece: what it hides (its
// band in quads, each jingle; darkened as the pieces' outlines) and its lines. Cymbalis's jingleScreen with the KIT
// page's projection: the same ring, jingles, cups and rivets, colours and widths (scaled as the hardware's lines), each
// pair's upper jingle lifted and tipped by its shake.
void KitCymbalWire::addJingles (int piece, double seconds, CymbalDrawing& out) const
{
    for (int r = 0; r < kJingleRings; ++r)
    {
        if (! jingleOn[(size_t) r] || rings[(size_t) r] == nullptr || ringPiece[(size_t) r] != piece)
            continue;
        const auto& d = *static_cast<const cw::JingleDrawing*> (rings[(size_t) r].get());
        const auto& p = pieces[(size_t) piece - 1];
        const auto pl = placeOf (*p.geo);
        const auto& f = p.frame;
        const float u = (float) (pxPerR * p.geo->shape.R / place.R / p.geo->camera.scale); // as the piece's own lines
        const double spin = f.spinDeg * kDeg, cs = std::cos (spin), sn = std::sin (spin);
        const auto at = [&] (double x, double y, double z) {
            const double X = x * cs - y * sn, Y = x * sn + y * cs;
            return cam.project (pl.world (X, Y, z + f.lift - 2.2 * (X * f.tiltX + Y * f.tiltY)));
        };
        CymbalDrawing::Layer l;
        const auto ring = [&] (int n, auto point, cw::Rgb colour, float width, std::vector<Pt>* outline) {
            auto prev = point (0);
            if (outline != nullptr)
                outline->push_back (prev);
            for (int k = 1; k <= n; ++k)
            {
                const auto q = point (k % n);
                l.segments.push_back ({ prev, q, rgb255 (colour), width * u, false });
                if (outline != nullptr && k < n)
                    outline->push_back (q);
                prev = q;
            }
        };
        {
            const int n = cw::kJingleRingSegments;
            const double ro = d.ringR + d.halfWidth, ri = d.ringR - d.halfWidth;
            for (int k = 0; k < n; ++k)
            {
                const double a0 = 2.0 * kPi * k / n, a1 = 2.0 * kPi * (k + 1) / n;
                l.clears.push_back ({ at (ro * std::cos (a0), ro * std::sin (a0), d.z), at (ro * std::cos (a1), ro * std::sin (a1), d.z),
                                      at (ri * std::cos (a1), ri * std::sin (a1), d.z), at (ri * std::cos (a0), ri * std::sin (a0), d.z) });
            }
            for (const double rr : { ro, ri })
                ring (n, [&] (int k) { const double a = 2.0 * kPi * k / n; return at (rr * std::cos (a), rr * std::sin (a), d.z); },
                      cw::jingleColour::ring, 1.0f, nullptr);
        }
        for (int q = 0; q < cw::kJinglePairs; ++q)
        {
            const double cx = d.ringR * std::cos (d.theta[(std::size_t) q]), cy = d.ringR * std::sin (d.theta[(std::size_t) q]);
            const double s = std::clamp ((double) jingleShakes[(size_t) (r * kJinglePairs + q)], 0.0, 1.5);
            const double lift = s > 0.0 ? d.maxLift * s * jingleNoise (d, q, 0, seconds) : 0.0;
            const double tip = s > 0.0 ? d.maxTip * s * jingleNoise (d, q, 1, seconds) : 0.0;
            const double dir = s > 0.0 ? 2.0 * kPi * jingleNoise (d, q, 2, seconds) : 0.0;
            const int n = cw::kJingleSegments;
            const double zl = d.z + d.gap, zu = d.z + 2.0 * d.gap + lift;
            const auto disc = [&] (double rad, double z, double tipBy) {
                return [&, rad, z, tipBy] (int k) {
                    const double a = 2.0 * kPi * k / n;
                    return at (cx + rad * std::cos (a), cy + rad * std::sin (a), z + tipBy * std::cos (a - dir));
                };
            };
            l.clears.emplace_back();
            ring (n, disc (d.jingleR, zl, 0.0), cw::jingleColour::lower, 1.0f, &l.clears.back());
            l.clears.emplace_back();
            ring (n, disc (d.jingleR, zu, tip), cw::jingleColour::upper, 1.2f, &l.clears.back());
            ring (n / 2, disc (0.45 * d.jingleR, zu + 0.6 * d.gap, 0.45 * tip), cw::jingleColour::upper, 1.0f, nullptr);
            ring (8, disc (0.13 * d.jingleR, zu + 0.9 * d.gap, 0.0), cw::jingleColour::rivet, 1.5f, nullptr);
        }
        for (auto& c : l.clears)
            c = hull (std::move (c));
        out.more.push_back (std::move (l));
    }
}

// A stack (PRIMAL STACK, Cymbalis's stack_draw): every piece at its height on the stand, each with
// every hit (its own hits flex and flash it, all of them wobble it: the whole stack as one); drawn
// bottom up, each piece hiding the pieces under it by its rim's outline; the felt, washer and wing
// nut on the top piece.
bool KitCymbalWire::drawStack (const cw::Hit* hits, int numHits, double nowMs, double sel, CymbalDrawing& out)
{
    const auto& g = *top;
    frame.lift = g.shape.z;
    frame.wobble = 1.0;
    cw::evaluate (g, hits, numHits, nowMs, frame, disp, 0);
    bool moving = frame.moving;
    for (size_t k = 0; k < pieces.size(); ++k)
    {
        auto& p = pieces[k];
        p.frame.lift = p.geo->shape.z;
        p.frame.wobble = 1.0;
        cw::evaluate (*p.geo, hits, numHits, nowMs, p.frame, p.disp, (int) k + 1);
        moving = moving || p.frame.moving;
    }

    // the pieces bottom up (lower[n - 1], the china, first), then the top piece: the first in
    // segments, the second after its outline in segments2, the others as layers of their own; a jingle ring after its
    // piece, as a layer of its own (the pieces above it hide it)
    const int n = (int) pieces.size();
    const bool withRings = ringsBuilt && (jingleOn[0] || jingleOn[1]);
    std::vector<Pt> all;
    const auto layer = [&] (const cw::Geometry& pg, const Mesh& mesh, const cw::Frame& f, int i) {
        auto rim = rimOutline (pg, f);
        all.insert (all.end(), rim.begin(), rim.end());
        out.hides.push_back (rim);
        if (i == 0)
            addLines (pg, mesh, f, out.segments);
        else if (i == 1 && ! withRings)   // with a ring on, every piece above the first is a layer, the rings between
        {
            out.clears.push_back (std::move (rim));
            addLines (pg, mesh, f, out.segments2);
        }
        else
        {
            CymbalDrawing::Layer l;
            l.clears.push_back (std::move (rim));
            addLines (pg, mesh, f, l.segments);
            out.more.push_back (std::move (l));
        }
    };
    for (int k = n - 1; k >= 0; --k)
    {
        layer (*pieces[(size_t) k].geo, pieces[(size_t) k].mesh, pieces[(size_t) k].frame, n - 1 - k);
        if (withRings)
            addJingles (k + 1, nowMs * 0.001, out);
    }
    if (withRings) // a ring still shaking moves (drawn again until it rests)
        for (size_t k = 0; k < jingleShakes.size(); ++k)
            moving = moving || (jingleOn[k / (size_t) kJinglePairs] && jingleShakes[k] > 0.0f);
    layer (g, topMesh, frame, n);

    // the hardware on the top piece (its spin and tilt, standing on its height)
    const double a = frame.spinDeg * kDeg, ca = std::cos (a), sa = std::sin (a);
    const auto P = [&] (double x, double y, double z) {
        const double X = x * ca - y * sa, Y = x * sa + y * ca;
        return cam.project (place.world (X, Y, frame.lift + z - 2.2 * (X * frame.tiltX + Y * frame.tiltY)));
    };
    CymbalDrawing::Layer hwLayer;
    const auto hw = cw::hardwareFor (g.shape, g.restHeight (0.0));
    for (const auto& sd : hw.solids)
    {
        std::vector<Pt> pts;
        for (const auto& q : sd)
            pts.push_back (P (q[0], q[1], q[2]));
        hwLayer.clears.push_back (hull (std::move (pts)));
    }
    for (const auto& l : hw.lines)
        hwLayer.segments.push_back ({ P (l.x0, l.y0, l.z0), P (l.x1, l.y1, l.z1), rgb255 (l.colour), l.width * (float) (pxPerR / g.camera.scale), false });
    out.more.push_back (std::move (hwLayer));
    out.silhouette = hull (std::move (all));

    // the flashes where each hit struck its piece, at its rest position
    for (int h = 0; h < numHits; ++h)
    {
        const auto& hit = hits[h];
        const double age = (nowMs - hit.startMs) * 0.001, v = hit.velocity;
        const double T = cw::flashSeconds (v);
        if (age < 0.0 || age >= T || hit.zone == cw::Zone::rim)
            continue;
        const int pc = (int) hit.piece;
        const auto& pg = pc == 0 || pc > n ? g : *pieces[(size_t) (pc - 1)].geo;
        const auto pl = placeOf (pg);
        const Pt c = cam.project (pl.world (hit.radius * std::cos (hit.angle), hit.radius * std::sin (hit.angle), pg.restHeight (hit.radius) + pg.shape.z));
        const double k = (1.0 - age / T) * (1.0 - age / T);
        const double rad = (10.0 + 22.0 * v) * (1.0 - 0.3 * age / T) * (hit.shoulder ? 1.3 : 1.0) * (pxPerR * pg.shape.R / place.R) / pg.camera.scale;
        out.flashes.push_back ({ c, (float) rad, (float) ((0.4 + 0.6 * v) * k) });
    }

    std::vector<std::vector<Segment>*> lines { &out.segments, &out.segments2 };
    for (auto& l : out.more)
        lines.push_back (&l.segments);
    if (sel > 0.0)
        for (auto* v : lines)
            for (auto& sg : *v)
                sg.c = sg.c * (1.0 + 0.35 * sel);
    out.x0 = out.y0 = 1.0e9f;
    out.x1 = out.y1 = -1.0e9f;
    for (const auto* v : lines)
        for (const auto& sg : *v)
        {
            grow (out.x0, out.y0, out.x1, out.y1, sg.a);
            grow (out.x0, out.y0, out.x1, out.y1, sg.b);
        }
    return moving;
}

bool KitCymbalWire::hiHatUnder (V3& top, V3& down) const noexcept
{
    if (lower == nullptr)
        return false;
    const double Rl = lower->shape.R, feltR = 1.0;   // the felt against the bell's underside, 1" out
    top = place.C + (Rl * lower->restHeight (feltR / Rl) - 0.05) * place.ez;
    down = -1.0 * place.ez;
    return true;
}

// ---------------------------------------------------------------------------------------------
// The hi-hat's pedal: a remote cable pedal (CymbalWire.h).
V3 hiHatPedalCableEnd (const HiHatPedalPlace& hp)
{
    // as drawHiHatPedal draws it: the ferrule's thread on its block, over the guide wheel's front
    const double hd = hp.headingDeg * kDeg;
    const V3 F { -std::sin (hd), std::cos (hd), 0 }, Z { 0, 0, 1 }, X = cross (F, Z);
    const double cx = 0.1, gF = 1.3, gR = 0.65, gZ = 1.4 - 0.8 + gR, bZ1 = gZ + 1.35;
    return V3 { hp.x, hp.y, kitFloorZ() } + cx * X + (gF + gR) * F + (bZ1 + 0.3 + 0.45) * Z;
}

V3 hiHatPedalForward (const HiHatPedalPlace& hp)
{
    const double hd = hp.headingDeg * kDeg;
    return V3 { -std::sin (hd), std::cos (hd), 0 };
}

std::vector<V3> remoteHatCable (V3 U, V3 d, V3 cableEnd, V3 pedalForward, double floorZ, const std::array<V3, 3>* handles,
                                std::array<V3, 3>* where)
{
    // as the photos: out of the sleeve it hangs in a slack bow to the floor, lies along it through the three points
    // to the pedal's front, rises over its ferrule and down into it. By themselves the points fall to the side away
    // from the pedal's footboard. A smooth curve (Catmull-Rom) through them, kept above the floor
    const double cr = 0.175, fz = floorZ + cr;
    d = normalised (d);
    const V3 Zu { 0, 0, 1 };
    const V3 G { U.x, U.y, fz }, E { cableEnd.x, cableEnd.y, fz };
    V3 h = E - G;
    h = length (h) > 1.0 ? normalised (h) : V3 { 1, 0, 0 };
    V3 pf { pedalForward.x, pedalForward.y, 0 };
    pf = length (pf) > 1e-6 ? normalised (pf) : h;
    const V3 heel = E - 16.0 * pf;                  // the footboard runs back from the ferrule to the heel
    V3 sd = cross (Zu, h);
    if (dot (sd, heel - G) > 0)
        sd = -1.0 * sd;
    const double gap = length (E - G), drop = std::max (2.0, U.z - fz);
    std::array<V3, 3> H { G + 0.25 * gap * h + 2.5 * sd, V3 {}, E + 2.5 * pf + 2.0 * sd };
    H[1] = 0.5 * (H[0] + H[2]) + 1.5 * sd;
    if (handles != nullptr)
        for (size_t k = 0; k < 3; ++k)
            H[k] = V3 { (*handles)[k].x, (*handles)[k].y, fz };
    if (where != nullptr)
        *where = H;
    const std::vector<V3> knots {
        U - 2.0 * d,                                             // (its tangent: straight down out of the sleeve)
        U,
        U + 0.55 * drop * d + 0.5 * (H[0] - G),                  // the slack bow toward where it touches down
        H[0], H[1], H[2],
        cableEnd + 2.8 * Zu + 1.5 * pf,
        cableEnd,
        cableEnd - 2.0 * Zu                                      // (down into the ferrule)
    };
    std::vector<V3> pts;
    for (size_t k = 1; k + 2 < knots.size(); ++k)
        for (int i = (k == 1 ? 0 : 1); i <= 16; ++i)
        {
            const double t = i / 16.0, t2 = t * t, t3 = t2 * t;
            const V3 a = knots[k - 1], b = knots[k], c = knots[k + 1], e = knots[k + 2];
            V3 q = 0.5 * ((2.0 * b) + t * (c - a) + t2 * (2.0 * a - 5.0 * b + 4.0 * c - e) + t3 * (3.0 * b - a - 3.0 * c + e));
            q.z = std::max (q.z, fz);                            // not through the floor
            pts.push_back (q);
        }
    return pts;
}

const std::array<V3, 3>* placedCableHandles (const CymbalPosition& q, std::array<V3, 3>& store)
{
    if (! q.cableSet)
        return nullptr;
    for (size_t k = 0; k < 3; ++k)
        store[k] = V3 { q.cable[2 * k], q.cable[2 * k + 1], kitFloorZ() };
    return &store;
}

std::array<V3, 3> hatCableHandles (const CymbalPosition& q, std::vector<V3>* route)
{
    const V3 ax = positionAxis (q);
    const auto hp = hiHatPedalPlace (q);
    std::array<V3, 3> store, where;
    const auto pts = remoteHatCable (q.centre - kRemoteHatUnitLength * ax, -1.0 * ax, hiHatPedalCableEnd (hp), hiHatPedalForward (hp), kitFloorZ(),
                                     placedCableHandles (q, store), &where);
    if (route != nullptr)
        *route = pts;
    for (auto& w : where)
        w.z = 0;
    return where;
}

void addRemoteHatUnit (std::vector<Segment>& out, const Camera& cam, V3 top, V3 down, V3 cableEnd, V3 pedalForward, double floorZ,
                       const std::array<V3, 3>* handles, std::vector<std::pair<V3, V3>>* world)
{
    const Rgb alu { 220, 216, 214 }, dim { 156, 152, 150 }, felt { 196, 176, 142 }, sleeve { 86, 84, 82 }, blue { 62, 128, 212 };
    const auto seg = [&] (V3 p, V3 q, Rgb c) {
        out.push_back ({ cam.project (p), cam.project (q), c, 1.0f, false });
        if (world != nullptr)
            world->push_back ({ p, q });
    };
    const auto path = [&] (const std::vector<V3>& pts, Rgb c, bool closed = false) {
        for (size_t i = 0; i + 1 < pts.size(); ++i)
            seg (pts[i], pts[i + 1], c);
        if (closed && pts.size() > 2)
            seg (pts.back(), pts.front(), c);
    };
    const V3 d = normalised (down);
    const V3 e1 = normalised (cross (d, std::abs (d.z) > 0.9 ? V3 { 1, 0, 0 } : V3 { 0, 0, 1 })), e2 = cross (d, e1);
    const auto ring = [&] (double s, double r, Rgb c, int n = 20) {
        std::vector<V3> pts;
        for (int i = 0; i < n; ++i)
        {
            const double t = 2 * kPi * i / n;
            pts.push_back (top + s * d + r * (std::cos (t) * e1 + std::sin (t) * e2));
        }
        path (pts, c, true);
    };
    // a section of the unit from s0 to s1 down its axis, radius r: its two ends and its outline's two sides as the
    // camera sees them (Kris: it has to read in the kit view; lines only, no fill)
    const V3 sil = [&] { const V3 c = cross (d, cam.f); return length (c) > 1e-6 ? normalised (c) : e1; }();
    const auto section = [&] (double s0, double s1, double r, Rgb c, int n = 20) {
        ring (s0, r, c, n);
        ring (s1, r, c * 0.85, n);
        for (const double sg : { -1.0, 1.0 })
            seg (top + s0 * d + sg * r * sil, top + s1 * d + sg * r * sil, c);
    };
    // knurling: short lines along a section, all round
    const auto knurl = [&] (double s0, double s1, double r, int n) {
        for (int k = 0; k < n; ++k)
        {
            const double t = 2 * kPi * k / n;
            const V3 e = r * (std::cos (t) * e1 + std::sin (t) * e2);
            if (dot (e, cam.f) < 0)   // the side toward the camera
                seg (top + (s0 + 0.06) * d + e, top + (s1 - 0.06) * d + e, dim * 0.8);
        }
    };
    // the photos, measured (the pull rod 5/16"): the felt 2" across, 0.55" thick; the flange; the tube 1.5" across,
    // 4" long; the spring housing 1.8" across, 2" long, three helical slots; the knurled ring; a plain band; the
    // cable's knurled nut 1" across and its ferrule; the black sleeve 1.4" long; the cable 0.35" thick
    section (0.0, 0.55, 1.0, felt);
    section (0.55, 0.75, 1.07, alu);
    section (0.75, 4.75, 0.74, alu);
    section (4.75, 6.75, 0.9, alu);
    for (int k = 0; k < 3; ++k)   // the slots: three parallel helices a third of the way round each, a half turn over 1.2"
        for (int i = 0; i < 12; ++i)   // (on the side toward the camera only: seen through, they tangle)
        {
            const double u0 = i / 12.0, u1 = (i + 1) / 12.0, t0 = 2 * kPi * k / 3 + kPi * u0, t1 = 2 * kPi * k / 3 + kPi * u1;
            const V3 r0 = std::cos (t0) * e1 + std::sin (t0) * e2, r1 = std::cos (t1) * e1 + std::sin (t1) * e2;
            if (dot (r0 + r1, cam.f) < 0)
                seg (top + (5.15 + 1.2 * u0) * d + 0.9 * r0, top + (5.15 + 1.2 * u1) * d + 0.9 * r1, dim);
        }
    section (6.75, 7.17, 0.9, alu);
    knurl (6.75, 7.17, 0.9, 16);
    section (7.17, 7.54, 0.83, alu);
    section (7.54, 7.76, 0.25, dim, 10);
    section (7.76, 8.31, 0.52, alu, 14);
    knurl (7.76, 8.31, 0.52, 10);
    section (8.31, 8.51, 0.25, dim, 10);
    section (8.51, 8.98, 0.21, alu, 10);
    section (8.98, kRemoteHatUnitLength, 0.23, sleeve, 10);

    // the cable, as the photos (Kris, 2027-01-01: "work from photos"), along its route (remoteHatCable), drawn as a
    // tube 0.35" thick with its spiral ribs
    const double cr = 0.175;
    const std::vector<V3> pts = remoteHatCable (top + kRemoteHatUnitLength * d, d, cableEnd, pedalForward, floorZ, handles);
    const V3 view = cam.f;
    double run = 0;
    for (size_t i = 0; i + 1 < pts.size(); ++i)
    {
        const V3 dir = normalised (pts[i + 1] - pts[i]);
        V3 side = cross (dir, view);
        side = length (side) > 1e-6 ? normalised (side) : e1;
        seg (pts[i] + cr * side, pts[i + 1] + cr * side, blue);
        seg (pts[i] - cr * side, pts[i + 1] - cr * side, blue * 0.7);
        run += length (pts[i + 1] - pts[i]);
        if (run > 0.6)   // its spiral ribs, faint: slanted across it
        {
            run = 0;
            seg (pts[i + 1] + cr * side, pts[i + 1] - cr * side - 0.2 * dir, blue * 0.5);
        }
    }
}

double hiHatPedalDepth (const HiHatPedalPlace& hp, const Camera& cam)
{
    const double hd = hp.headingDeg * kDeg;
    const V3 F { -std::sin (hd), std::cos (hd), 0 };
    return cam.depth (V3 { hp.x, hp.y, kitFloorZ() } + (-6.0) * F + V3 { 0, 0, 2 });
}

void drawHiHatPedal (const HiHatPedalPlace& hp, const Camera& cam, double opening, double sel, std::vector<Segment>& out,
                     float& x0, float& y0, float& x1, float& y1)
{
    out.clear();
    opening = std::clamp (opening, 0.0, 1.0);
    const double bright = 1.0 + 0.35 * sel;
    const Rgb kChrome { 220, 216, 214 }, kChromeD { 156, 152, 150 };
    const Rgb alu = kChrome * bright, dim = kChromeD * (0.8 * bright), dark = kChromeD * (0.45 * bright);
    const double hd = hp.headingDeg * kDeg;
    const V3 F { -std::sin (hd), std::cos (hd), 0 }; // away from the drummer (as the kick pedal's F)
    const V3 Z { 0, 0, 1 };
    const V3 X = cross (F, Z);
    const V3 O { hp.x, hp.y, kitFloorZ() };   // on the kit's floor (z 0 until 2027-01-01, 0.2" under the bass drums' hoops)
    const auto P = [&] (double x, double f, double z) { return O + x * X + f * F + z * Z; };
    const auto seg = [&] (V3 p, V3 q, Rgb c, float wd = 1) { out.push_back ({ cam.project (p), cam.project (q), c, wd, false }); };
    const auto path = [&] (const std::vector<V3>& pts, Rgb c, float wd = 1, bool closed = false) {
        for (size_t i = 0; i + 1 < pts.size(); ++i)
            seg (pts[i], pts[i + 1], c, wd);
        if (closed && pts.size() > 2)
            seg (pts.back(), pts.front(), c, wd);
    };
    const auto arc = [&] (V3 c, V3 e1, V3 e2, double rr, Rgb col, double t0, double t1, int n = 24) {
        std::vector<V3> pts;
        for (int i = 0; i <= n; ++i)
        {
            const double t = t0 + (t1 - t0) * i / n;
            pts.push_back (c + rr * std::cos (t) * e1 + rr * std::sin (t) * e2);
        }
        path (pts, col);
    };
    const auto circle = [&] (V3 c, V3 e1, V3 e2, double rr, Rgb col, int n = 24) { arc (c, e1, e2, rr, col, 0, 2 * kPi, n); };
    const auto cylinder = [&] (V3 c0, V3 ax, V3 e1, V3 e2, double len, double rr, Rgb col, int n = 20) {
        circle (c0, e1, e2, rr, col, n);
        circle (c0 + len * ax, e1, e2, rr, col, n);
        for (int k = 0; k < 4; ++k)
        {
            const double t = 2 * kPi * (k + 0.5) / 4;
            const V3 e = rr * (std::cos (t) * e1 + std::sin (t) * e2);
            seg (c0 + e, c0 + len * ax + e, col * 0.8);
        }
    };
    const auto slab = [&] (const std::vector<std::pair<double, double>>& pts, double z, double th, Rgb topc, Rgb side) {
        std::vector<V3> t, b;
        for (const auto& [x, f] : pts)
        {
            t.push_back (P (x, f, z));
            b.push_back (P (x, f, z - th));
        }
        path (t, topc, 1, true);
        path (b, side, 1, true);
        for (size_t i = 0; i < t.size(); ++i)
            seg (t[i], b[i], side);
    };
    // A remote (cable) pedal (Kris, 2026-12-15, his photos of Trick's Predator): the footboard hinged at the base
    // plate's back edge; at the front, low on the plate, the pulley's housing: a crank on its axle, a short straight
    // link up to the board's tongue; the cable wound on the pulley, out forward under a guide wheel in its swivel
    // bracket, turned up into its block and ferrule (the sheathed cable to the hats waits for the hardware, Kris,
    // 2026-12-15).
    const double heelF = -16.2, toeF = -2.6, heelZ = 0.85, bwHeel = 1.85, bwToe = 1.75;
    const double ang = (8.0 + 9.0 * opening) * kDeg; // its toe up 8 degrees closed (above the pulley), 17 open (2.2" of travel)
    const double toeZ = heelZ + (toeF - heelF) * std::tan (ang);
    // the base plate, out to just past the heel hinge, a tab at the front for the guide wheel's bracket
    slab ({ { -2.3, 0.2 }, { 2.3, 0.2 }, { 2.5, -0.1 }, { 2.5, -4.0 }, { 2.1, heelF - 0.1 }, { 1.85, heelF - 0.4 }, { -1.85, heelF - 0.4 },
            { -2.1, heelF - 0.1 }, { -2.5, -4.0 }, { -2.5, -0.1 } },
          0.35, 0.35, alu * 0.75, dim * 0.7);
    slab ({ { -0.15, 0.2 }, { 0.95, 0.2 }, { 0.95, 2.35 }, { -0.15, 2.35 } }, 0.3, 0.25, dim, dark);
    // the heel: the hinge block, rod, end caps
    slab ({ { -bwHeel + 0.1, heelF + 0.45 }, { bwHeel - 0.1, heelF + 0.45 }, { bwHeel - 0.1, heelF - 0.3 }, { -bwHeel + 0.1, heelF - 0.3 } }, 0.62, 0.27, dim, dark);
    seg (P (-bwHeel - 0.05, heelF, heelZ - 0.15), P (bwHeel + 0.05, heelF, heelZ - 0.15), dim);
    for (double sd : { -1.0, 1.0 })
    {
        const double cx0 = sd < 0 ? -bwHeel - 0.38 : bwHeel + 0.05;
        cylinder (P (cx0, heelF, heelZ - 0.15), X, F, Z, 0.33, 0.3, alu, 14);
        circle (P (sd < 0 ? cx0 : cx0 + 0.33, heelF, heelZ - 0.15), F, Z, 0.11, dim, 8);
    }
    // the footboard: wide at the heel, a curved step on its left to a tongue on the right, 0.3" thick
    const auto board = [&] (double x, double f) {
        const double t = (f - heelF) / (toeF - heelF);
        return P (x, f, heelZ + t * (toeZ - heelZ));
    };
    const double notchF = toeF - 2.4;
    const std::vector<std::pair<double, double>> outline {
        { -bwHeel + 0.15, heelF - 0.25 }, { -bwHeel, heelF - 0.1 }, { -1.6, notchF }, { -0.9, notchF + 0.08 }, { -0.1, notchF + 0.3 },
        { 0.55, notchF + 0.6 }, { 0.95, notchF + 1.1 }, { 0.95, toeF - 0.1 }, { 1.05, toeF }, { bwToe - 0.1, toeF }, { bwToe, toeF - 0.1 },
        { bwHeel, heelF - 0.1 }, { bwHeel - 0.15, heelF - 0.25 } };
    std::vector<V3> topv, bot;
    for (const auto& [x, f] : outline)
    {
        topv.push_back (board (x, f));
        bot.push_back (board (x, f) + V3 { 0, 0, -0.3 });
    }
    path (topv, alu, 1, true);
    path (bot, dim * 0.75, 1, true);
    for (size_t i = 0; i < topv.size(); ++i)
        seg (topv[i], bot[i], dim * 0.75);
    const V3 along = normalised (board (0, toeF) - board (0, heelF));
    for (double x : { -0.75, 0.75 })
        circle (board (x, heelF + 0.35), X, along, 0.14, dim, 10);
    seg (board (0.0, heelF + 1.4), board (0.0, notchF - 0.6), dim * 0.45);

    // the pulley's housing: its axle across, 1.4" up, 1.3" behind the plate's front; two cheeks on the plate
    const double aF = -1.3, aZ = 1.4, crankR = 1.0, linkL = 2.6, pulR = 0.95;
    const double cheekX[2] = { -0.75, 0.9 };
    for (double cx : cheekX)
        for (double x : { cx, cx + 0.2 })
        {
            std::vector<V3> pts { P (x, aF + 0.95, 0.35), P (x, aF + 0.95, aZ) };
            for (int i = 0; i <= 12; ++i)
            {
                const double t = kPi * i / 12;
                pts.push_back (P (x, aF, aZ) + 0.95 * (std::cos (t) * F + std::sin (t) * Z));
            }
            pts.push_back (P (x, aF - 0.95, 0.35));
            path (pts, x == cx ? dim : dim * 0.8, 1, true);
        }
    cylinder (P (-0.95, aF, aZ), X, F, Z, 2.3, 0.22, alu, 12);             // the axle, its ends past the cheeks
    circle (P (-0.95, aF, aZ), F, Z, 0.1, dim, 6);
    // the linkage: the toe pivot under the tongue's end (on a clevis), the crank's pin where a link of linkL from it
    // meets a circle of crankR round the axle (the crank's turn sets the pulley's)
    const double linkX = 1.38, crankX = 1.15;
    const V3 Tp = board (linkX, toeF - 0.25) - 0.45 * Z;
    const double tf = dot (Tp - O, F), tz = dot (Tp - O, Z);
    const double dF = tf - aF, dZ = tz - aZ, d = std::max (1e-6, std::hypot (dF, dZ));
    const double aa = (crankR * crankR - linkL * linkL + d * d) / (2 * d), hh = std::sqrt (std::max (0.0, crankR * crankR - aa * aa));
    const double mF = aF + aa * dF / d, mZ = aZ + aa * dZ / d;
    const double cF = mF - hh * dZ / d, cZ = mZ + hh * dF / d;   // the pin on the side away from the plate
    const double crankAng = std::atan2 (cZ - aZ, cF - aF);
    const V3 Cp = P (crankX, cF, cZ);
    // the clevis under the tongue
    for (double x : { linkX - 0.16, linkX + 0.16 })
        path ({ board (x, toeF - 0.7), board (x, toeF - 0.7) - 0.6 * Z, Tp + (x - linkX) * X - 0.2 * along, board (x, toeF - 0.05) }, alu * 0.9);
    // the link: a straight bar 0.35" wide with its two eyes
    {
        const V3 T = Tp, C = P (linkX, cF, cZ);
        const V3 ln = normalised (cross (X, C - T));
        for (double o : { -0.17, 0.17 })
            seg (T + o * ln, C + o * ln, alu);
        circle (T, F, Z, 0.2, alu, 12);
        circle (C, F, Z, 0.2, alu, 12);
        circle (T + 0.08 * X, F, Z, 0.09, dim, 6);
        circle (C + 0.08 * X, F, Z, 0.09, dim, 6);
    }
    // the crank: a bar from its boss on the axle to the pin
    {
        const V3 A = P (crankX, aF, aZ);
        const V3 cd = normalised (Cp - A), cn = cross (X, cd);
        for (double x : { crankX - 0.09, crankX + 0.09 })
        {
            seg (A + (x - crankX) * X + 0.4 * cn, Cp + (x - crankX) * X + 0.22 * cn, alu);
            seg (A + (x - crankX) * X - 0.4 * cn, Cp + (x - crankX) * X - 0.22 * cn, alu);
            arc (A + (x - crankX) * X, cd, cn, 0.4, alu, kPi / 2, 3 * kPi / 2, 10);
            arc (Cp + (x - crankX) * X, cd, cn, 0.22, alu, -kPi / 2, kPi / 2, 8);
        }
    }
    // the pulley between the cheeks: a drum with a flange each side and a cut sector (where the cable's end is held),
    // turning with the crank
    const double pulTurn = crankAng;
    const double cutA0 = pulTurn + 0.6, cutA1 = pulTurn + 1.7;
    for (double x : { -0.35, 0.55 })
    {
        arc (P (x, aF, aZ), F, Z, pulR, alu, cutA1, cutA0 + 2 * kPi, 40);
        for (double t : { cutA0, cutA1 })
            seg (P (x, aF, aZ) + pulR * (std::cos (t) * F + std::sin (t) * Z), P (x, aF, aZ) + 0.45 * (std::cos (t) * F + std::sin (t) * Z), dim);
        arc (P (x, aF, aZ), F, Z, 0.45, dim, cutA0, cutA1, 8);
    }
    circle (P (0.1, aF, aZ), F, Z, 0.8, dim * 0.8, 32);   // the groove
    // the cable (steel, thin): wound round the pulley's underside from its anchor to the bottom, then forward to
    // the guide wheel's underside, round its front, and up into the block
    const Rgb steel = kChromeD * (0.95 * bright);
    const double cx = 0.1, gF = 1.3, gR = 0.65, gZ = aZ - 0.8 + gR;   // the guide wheel in line with the groove's bottom
    {
        std::vector<V3> c;
        const double a0 = cutA1 - 2 * kPi < -kPi / 2 - 0.2 ? cutA1 - 2 * kPi : -kPi / 2 - 1.2;
        for (int i = 0; i <= 16; ++i)
        {
            const double t = a0 + (-kPi / 2 - a0) * i / 16;
            c.push_back (P (cx, aF, aZ) + 0.8 * (std::cos (t) * F + std::sin (t) * Z));
        }
        for (int i = 0; i <= 12; ++i)
        {
            const double t = -kPi / 2 + (kPi / 2) * i / 12;
            c.push_back (P (cx, gF, gZ) + gR * (std::cos (t) * F + std::sin (t) * Z));
        }
        c.push_back (P (cx, gF + gR, gZ + 1.4));
        path (c, steel);
    }
    // the guide wheel (its groove and hub) and its bracket: two cheeks on a swivel block on the front tab
    for (double x : { cx - 0.15, cx + 0.15 })
        circle (P (x, gF, gZ), F, Z, gR + 0.08, alu, 28);
    circle (P (cx, gF, gZ), F, Z, 0.18, dim, 10);
    for (double x : { cx - 0.32, cx + 0.32 })
        path ({ P (x, gF - 0.9, 0.55), P (x, gF - 0.9, gZ + 0.25), P (x, gF - 0.2, gZ + 0.25), P (x, gF + 0.1, gZ - 0.1), P (x, gF + 0.1, 0.55) }, dim, 1, true);
    cylinder (P (cx, gF - 0.4, 0.3), Z, F, X, 0.25, 0.45, dim, 16);   // the swivel
    // the cable's block: up from the wheel's front, the cable through it, the threaded ferrule on top
    const double bF0 = gF + 0.2, bF1 = gF + 1.05, bZ0 = gZ - 0.1, bZ1 = gZ + 1.35;
    {
        std::vector<std::pair<double, double>> blk { { cx - 0.35, bF0 }, { cx + 0.35, bF0 }, { cx + 0.35, bF1 }, { cx - 0.35, bF1 } };
        std::vector<V3> t, b;
        for (const auto& [x, f] : blk)
        {
            t.push_back (P (x, f, bZ1));
            b.push_back (P (x, f, bZ0));
        }
        path (t, alu, 1, true);
        path (b, dim, 1, true);
        for (size_t i = 0; i < t.size(); ++i)
            seg (t[i], b[i], dim);
    }
    const V3 exit0 = P (cx, gF + gR, bZ1);
    for (int k = 0; k < 6; ++k)   // the ferrule's hex nut
    {
        const double t0 = 2 * kPi * k / 6, t1 = 2 * kPi * (k + 1) / 6;
        const V3 e0 = 0.24 * (std::cos (t0) * F + std::sin (t0) * X), e1 = 0.24 * (std::cos (t1) * F + std::sin (t1) * X);
        seg (exit0 + e0, exit0 + e1, dim);
        seg (exit0 + 0.3 * Z + e0, exit0 + 0.3 * Z + e1, dim);
        seg (exit0 + e0, exit0 + 0.3 * Z + e0, dim * 0.8);
    }
    cylinder (exit0 + 0.3 * Z, Z, F, X, 0.45, 0.16, alu, 12);   // the ferrule's thread
    x0 = y0 = 1.0e9f;
    x1 = y1 = -1.0e9f;
    for (const auto& s : out)
    {
        grow (x0, y0, x1, y1, s.a);
        grow (x0, y0, x1, y1, s.b);
    }
}

// ---------------------------------------------------------------------------------------------
// The clearance check (the mockup session's kitc.py, line for line).
namespace
{
constexpr double kHoop = 1.3;  // hoops, lugs and the head's collar past the shell's radius
constexpr double kAbove = 0.8; // the batter hoop above the head

V3 rotate (V3 v, V3 axis, double ang)
{
    axis = normalised (axis);
    return v * std::cos (ang) + cross (axis, v) * std::sin (ang) + axis * (dot (axis, v) * (1.0 - std::cos (ang)));
}

// The disc's rim and bow (radius fractions 0.55, 0.8 and 1), half an inch either side of its plane;
// at rest, or swung swingDeg about every horizontal direction (12) through its centre.
std::vector<V3> cymbalPoints (const CymbalPosition& p, double R, double swingDeg)
{
    const V3 n = positionAxis (p), C = p.centre;
    const V3 tw = towardCamera (kitCamera(), C);
    const V3 right = cross ({ 0, 0, 1 }, tw);
    const V3 ex = normalised (right - dot (right, n) * n), ey = cross (ex, n);
    std::vector<V3> pts;
    const int swings = swingDeg == 0.0 ? 1 : 12;
    pts.reserve ((size_t) swings * 3 * 48 * 2);
    for (int s = 0; s < swings; ++s)
    {
        const double sw = 2 * kPi * s / 12;
        const V3 ax { std::cos (sw), std::sin (sw), 0 };
        const double a = swingDeg * kDeg;
        const V3 e1 = swingDeg != 0.0 ? rotate (ex, ax, a) : ex, e2 = swingDeg != 0.0 ? rotate (ey, ax, a) : ey,
                 nn = swingDeg != 0.0 ? rotate (n, ax, a) : n;
        for (double rr : { 0.55, 0.8, 1.0 })
            for (int t = 0; t < 48; ++t)
            {
                const double th = 2 * kPi * t / 48;
                const V3 q = C + (R * rr) * (std::cos (th) * e1 + std::sin (th) * e2);
                pts.push_back (q - 0.5 * nn);
                pts.push_back (q + 0.5 * nn);
            }
    }
    return pts;
}

// A point's clearance from a drum: its shell's radius plus the hoops beside it, and its hoop above the
// head and the shell's end below.
double clearance (V3 p, const DrumSpec& d)
{
    const V3 a = normalised (d.axis);
    const V3 v = p - d.C;
    const double t = dot (v, a);
    const double radial = length (v - t * a);
    const double dr = radial - (d.r + kHoop);
    if (t >= -d.d - 0.5 && t <= kAbove)
        return dr;
    const double dt = t > kAbove ? t - kAbove : (-d.d - 0.5) - t;
    return dr > 0 ? std::hypot (dr, dt) : dt;
}

double presetRadius (int preset) { return cymbalRadius (*cymbalis::kPresets[(size_t) preset].shape); }
} // namespace

ClearanceResult clearanceFromDrums (const CymbalPosition& p, int preset)
{
    ClearanceResult out;
    for (double swing : { 0.0, 10.0 })
    {
        const auto pts = cymbalPoints (p, presetRadius (preset), swing);
        double best = 1e9;
        int nearest = -1;
        for (const auto& k : kitLayout())
        {
            const auto spec = kitSpec (k, 0.0);
            double c = 1e9;
            for (const auto& q : pts)
                c = std::min (c, clearance (q, spec));
            if (c < best)
            {
                best = c;
                nearest = k.drum;
            }
        }
        (swing == 0.0 ? out.rest : out.swung) = best;
        (swing == 0.0 ? out.nearestRest : out.nearestSwung) = nearest;
    }
    return out;
}

double clearanceBetween (const CymbalPosition& a, int presetA, const CymbalPosition& b, int presetB)
{
    const auto pa = cymbalPoints (a, presetRadius (presetA), 10.0), pb = cymbalPoints (b, presetRadius (presetB), 10.0);
    double best = 1e18;
    for (const auto& p : pa)
        for (const auto& q : pb)
        {
            const V3 d = p - q;
            best = std::min (best, dot (d, d));
        }
    return std::sqrt (best);
}

} // namespace tympanis::ui::wire
