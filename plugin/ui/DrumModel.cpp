#include <cstdlib>
#include "DrumModel.h"
#include "HeadGrid.h"
#include "../KitMap.h"

#include <memory>
#include <mutex>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace tympanis::ui::wire
{

double dot (V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 cross (V3 a, V3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
double length (V3 a) { return std::sqrt (dot (a, a)); }
V3 normalised (V3 a) { return a * (1.0 / length (a)); }

namespace
{
constexpr double kPi = 3.14159265358979323846;

// Colours: the mockup's BGR values as RGB.
// The shells' finishes (Kris, 2026-11-26): the body, where the light catches it, the edges.
struct Palette
{
    Rgb body, hi, dark;
};
constexpr Palette kGreen { { 64, 158, 80 }, { 128, 232, 150 }, { 30, 60, 28 } };     // British racing green lacquer
// Antique Maple (Kris, 2026-11-28, mockup 71 C): between the pale natural maple of 2026-11-26
// ({ 244, 214, 162 }, { 255, 246, 226 }, { 150, 112, 64 }) and the brochure's as photographed
constexpr Palette kAntiqueMaple { { 236, 178, 122 }, { 254, 222, 178 }, { 150, 92, 54 } };
const Palette& paletteOf (Finish f) { return f == Finish::natural ? kAntiqueMaple : kGreen; }
// Brown Fade (TAMA's BRF, Kris's swatch and photo, 2026-11-28, mockup 72 C): deep red-brown at the
// batter end through orange to amber at the bottom. x: 0 at the batter edge, 1 at the bottom.
Palette fadeAt (double x)
{
    struct Stop
    {
        double x;
        Rgb c;
    };
    // from the amber end: the swatch's colours
    static const Stop st[] = { { 0.0, { 226, 165, 100 } }, { 0.35, { 214, 124, 48 } }, { 0.6, { 172, 58, 22 } }, { 1.0, { 108, 30, 30 } } };
    x = std::clamp (1 - x, 0.0, 1.0);
    Rgb b = st[3].c;
    for (int i = 0; i < 3; ++i)
        if (x <= st[i + 1].x)
        {
            b = st[i].c + (st[i + 1].c - st[i].c) * ((x - st[i].x) / (st[i + 1].x - st[i].x));
            break;
        }
    return { b, b + (Rgb { 255, 250, 240 } - b) * 0.45, b * 0.5 };
}
// Violet Shade (Kris, 2026-11-28): a darker purple at the batter end fading to a lighter purple
// at the bottom, as Brown Fade; the red-violet of mockup 101 A (deep plum to lilac).
Palette violetAt (double x)
{
    struct Stop
    {
        double x;
        Rgb c;
    };
    // from the light (bottom) end
    static const Stop st[] = { { 0.0, { 236, 200, 252 } }, { 0.35, { 200, 142, 238 } }, { 0.65, { 132, 70, 184 } }, { 1.0, { 70, 22, 100 } } };
    x = std::clamp (1 - x, 0.0, 1.0);
    Rgb c = st[3].c;
    for (int i = 0; i < 3; ++i)
        if (x <= st[i + 1].x)
        {
            c = st[i].c + (st[i + 1].c - st[i].c) * ((x - st[i].x) / (st[i + 1].x - st[i].x));
            break;
        }
    return { c, c + (Rgb { 250, 244, 255 } - c) * 0.45, c * 0.5 };
}
constexpr Rgb kChrome { 220, 216, 214 };   // hoops, lugs, claws
constexpr Rgb kBrass { 214, 170, 84 };     // the air vents' grommets
constexpr Rgb kRubber { 96, 92, 90 };      // the throw-off lever's grip
constexpr Rgb kChromeD { 156, 152, 150 };
constexpr Rgb kWingNut { 108, 106, 104 };   // the hardware's wing nuts: dark grey against the chrome (Kris, 2027-01-01)
constexpr Rgb kHead { 222, 204, 178 };     // coated head, pale cream
constexpr Rgb kHeadWhite { 250, 248, 242 }; // a snare's white coated head (Kris, 2026-12-31, mockup SNAREHEAD A)
constexpr Rgb kLugTight { 200, 140, 72 }, kLugSlack { 92, 128, 168 };   // the lugs' tint: tighter, looser (mockup LUGTINT B)
constexpr Rgb kHot { 255, 238, 215 };
// the wood hoops (Kris, 2026-12-05, mockups on scratch/wood-hoops-2): the Snare's segmented maple
// blocks in two tones and the toms' purpleheart (shade B, darker and browner)
constexpr Rgb kMaple { 196, 146, 96 }, kMapleDark { 132, 88, 54 };
constexpr Rgb kPurpleheart { 118, 62, 92 };
// the copper snare (Kris, 2026-12-12, mockups CU_A-CU_C): its shell light rose gold, brushed; stainless hardware
constexpr Rgb kCopperBody { 255, 172, 132 }, kCopperDark { 222, 134, 100 }, kCopperHi { 255, 222, 200 };
constexpr Rgb kSteel { 204, 207, 210 };   // brushed stainless: hoops, lugs, throw-off
constexpr float kCopperHardwareWidth = 1.6f;   // its lines' width x (mockup CU_D A, Kris 2026-12-13)
constexpr Rgb kCalf { 236, 206, 140 };     // calftone head, light yellow-brown (Kris, 2026-12-05, colour A)
constexpr Rgb kRingFill { 92, 90, 88 };    // the calftone bass drum head's black felt and plastic ring
constexpr Rgb kRingEdge { 210, 206, 200 };
constexpr Rgb kWool { 238, 234, 226 };     // the felt beater's fleece
constexpr double kRingIn = 0.84, kRingOut = 0.985;   // the ring's edges, fractions of the head's radius
// the head grid: the spokes' tone of the rings', and the edge's (brighter and wider: the LUGS mockup's rim)
constexpr double kSpokeTone = 0.8, kEdgeTone = 1.6;
constexpr float kEdgeWidth = 1.4f;

const V3 kLight = normalised ({ 0.2, -0.5, 0.85 });

// ---- The maple's grain on a shell (Kris's brochure photos, mockups approved 2026-11-26).
// Growth rings are levels of a field q on the shell (S around, H down from the batter edge,
// inches): level bands with gentle waves and lens-shaped "eyes" where the rings bulge. Each ring
// gets 3 lines, light in the early wood and darker into the late wood; the ring's edge is left
// black. The outer ply's two ends meet on a diagonal seam from the top of a top lug down to the
// bottom of the next bottom lug; the grain is laid out from the seam (u = S - seam) and does not
// line up across it: one cell of black, the cells either side 45 % bright.
struct GrainRng
{
    uint64_t x;
    double next()
    {
        x ^= x << 13;
        x ^= x >> 7;
        x ^= x << 17;
        return (double) (x >> 11) * (1.0 / 9007199254740992.0);
    }
    double uni (double lo, double hi) { return lo + (hi - lo) * next(); }
};
struct Wave
{
    int kx;
    double ky, ph, amp;
};
std::vector<Wave> waves (GrainRng& g, int n, int kmax, double kyMax, double amp, double slope)
{
    std::vector<Wave> w;
    for (int i = 0; i < n; ++i)
    {
        const int kx = 1 + (int) (g.next() * kmax);
        w.push_back ({ kx, g.uni (-kyMax, kyMax), g.uni (0, 2 * kPi), amp * g.uni (0.4, 1.0) / std::pow ((double) kx, slope) });
    }
    return w;
}

// One line piece of the grain: its ends on the shell (cos and sin of the angle around, H inches
// down from the batter edge) and its brightness in the ring (the seam's fade included).
struct GrainSeg
{
    float c0, s0, h0, c1, s1, h1, k;
};

// What the grain depends on: the shell, where its lines start and stop (x0, x1: fractions of d),
// and the seam (the angles of its top and bottom ends, the heights of the lug ends it joins).
struct GrainKey
{
    int kind;
    double r, d, x0, x1, tTop, tBot, hTop, hBot;
    bool operator== (const GrainKey& o) const
    {
        return kind == o.kind && r == o.r && d == o.d && x0 == o.x0 && x1 == o.x1 && tTop == o.tTop && tBot == o.tBot && hTop == o.hTop
               && hBot == o.hBot;
    }
};

std::vector<GrainSeg> makeGrain (const GrainKey& key)
{
    // grain_rings.py preset q (the approved mockups), in inches on the shell
    const double r = key.r, d = key.d, x0 = key.x0, x1 = key.x1;
    const double ring = 0.9, early = 0.3, wave = 0.3;
    const int nLines = 3;
    const double kb = 0.75; // the grain's brightness against the old mesh
    const double Ls = 2 * kPi * r;
    GrainRng g { (uint64_t) 0x9E3779B97F4A7C15u ^ (uint64_t) (r * 1000) * (uint64_t) 2654435761u ^ (uint64_t) (d * 100) * (uint64_t) 40503u ^ (uint64_t) key.kind };
    for (int i = 0; i < 8; ++i)
        g.next();
    auto w12 = waves (g, 8, 4, 0.12, wave, 1.1);
    const auto w2 = waves (g, 14, 12, 0.3, 0.2 * wave, 0.8);
    w12.insert (w12.end(), w2.begin(), w2.end());
    struct Eye
    {
        double s0, h0, len, hw, amp;
    };
    std::vector<Eye> ey;
    // the eyes (Kris, 2026-11-28, mockup 71 A: they all ran through the middle, vary where and how
    // big): as many as the shell's area holds, each at its own height over the whole depth (the
    // heights shuffled bands, so they don't bunch), each its own size (0.45 .. 2.2 x, log-even)
    const int ne = std::clamp ((int) std::lround (Ls * d / 45.0), 5, 14);
    std::vector<double> hb ((size_t) ne);
    for (int e = 0; e < ne; ++e)
        hb[(size_t) e] = (e + g.uni (0.15, 0.85)) / ne;
    for (int e = ne - 1; e > 0; --e)
        std::swap (hb[(size_t) e], hb[(size_t) (g.next() * (e + 1))]);
    for (int e = 0; e < ne; ++e)
    {
        const double sz = std::exp (g.uni (std::log (0.45), std::log (2.2)));
        ey.push_back ({ (e + g.uni (0.1, 0.9)) * Ls / ne, d * (0.03 + 0.94 * hb[(size_t) e]), 3.5 * sz * g.uni (0.75, 1.25),
                        1.4 * sz * g.uni (0.75, 1.25), (g.next() < 0.5 ? -1 : 1) * 2.4 * std::pow (sz, 0.9) * g.uni (0.8, 1.2) });
    }
    const auto wq = waves (g, 6, 3, 0.3, 0.3, 1.0);
    const double drift = g.uni (0.35, 0.65) * ring;

    // the grid: u (from the seam) across the columns, H down the rows, a cell about 0.08" square
    const int NSg = std::max (64, (int) (Ls / 0.08)), NH = std::max (16, (int) ((x1 - x0) * d / 0.08));
    const size_t nc = (size_t) NSg + 1, nr = (size_t) NH + 1;
    std::vector<double> uC (nc), hR (nr), seamR (nr);
    for (size_t i = 0; i < nc; ++i)
        uC[i] = Ls * (double) i / NSg;
    for (size_t k = 0; k < nr; ++k)
    {
        hR[k] = d * (x0 + (x1 - x0) * (double) k / NH);
        seamR[k] = key.r * (key.tTop + (key.tBot - key.tTop) * (hR[k] - key.hTop) / (key.hBot - key.hTop));
    }
    // phi = H + the waves + the drift + the eyes. A wave's phase 2 pi kx S / Ls + ky H + ph with
    // S = seam(H) + u is a column part plus a row part, so each wave is cos A cos B - sin A sin B
    // from tables.
    std::vector<double> phi (nc * nr);
    for (size_t k = 0; k < nr; ++k)
        for (size_t i = 0; i < nc; ++i)
            phi[k * nc + i] = hR[k] + drift * uC[i] / Ls;
    {
        std::vector<double> cA (nc), sA (nc);
        for (const auto& w : w12)
        {
            for (size_t i = 0; i < nc; ++i)
            {
                const double A = 2 * kPi * w.kx * uC[i] / Ls;
                cA[i] = w.amp * std::cos (A);
                sA[i] = w.amp * std::sin (A);
            }
            for (size_t k = 0; k < nr; ++k)
            {
                const double B = 2 * kPi * w.kx * seamR[k] / Ls + w.ky * hR[k] + w.ph;
                const double cB = std::cos (B), sB = std::sin (B);
                double* row = &phi[k * nc];
                for (size_t i = 0; i < nc; ++i)
                    row[i] += cA[i] * cB - sA[i] * sB;
            }
        }
    }
    for (const auto& e : ey)
        for (size_t k = 0; k < nr; ++k)
        {
            const double across0 = 1 - std::abs (hR[k] - e.h0) / e.hw;
            if (across0 <= 0)
                continue;
            const double across = std::pow (across0, 1.2);
            for (size_t i = 0; i < nc; ++i)
            {
                const double ds = std::fmod (seamR[k] + uC[i] - e.s0 + 1.5 * Ls, Ls) - 0.5 * Ls;
                if (std::abs (ds) > 5 * e.len)
                    continue;
                phi[k * nc + i] += e.amp * std::exp (-(ds / e.len) * (ds / e.len)) * across;
            }
        }
    // q = phi / ring + slow waves along the rings themselves
    std::vector<double> q (nc * nr);
    for (size_t k = 0; k < nr; ++k)
        for (size_t i = 0; i < nc; ++i)
        {
            const double S = seamR[k] + uC[i], p = phi[k * nc + i];
            double z = p / ring;
            for (const auto& w : wq)
                z += w.amp * std::cos (2 * kPi * w.kx * S / Ls + w.ky * p + w.ph);
            q[k * nc + i] = z;
        }

    // the lines: places in each ring (0 at its start, 1 at its dark edge) and their brightness
    double mf[nLines], mk[nLines];
    for (int j = 0; j < nLines; ++j)
    {
        mf[j] = (j + 0.5) / nLines * 0.92; // the edge (f near 1) stays black
        const double late = std::clamp ((mf[j] - early) / (1 - early), 0.0, 1.0);
        mk[j] = kb * (1.0 - 0.62 * std::pow (late, 1.4)); // light wood 1, deep in the band 0.38
    }
    // marching squares; a point in grid units (fi, fk) to the shell
    std::vector<GrainSeg> out;
    out.reserve ((size_t) (nc * (d / ring) * nLines * 1.3));
    auto put = [&] (double fi, double fk, float& c, float& sn, float& h) {
        const double H = d * (x0 + (x1 - x0) * fk / NH);
        const double t = (key.r * (key.tTop + (key.tBot - key.tTop) * (H - key.hTop) / (key.hBot - key.hTop)) + Ls * fi / NSg) / r;
        c = (float) std::cos (t);
        sn = (float) std::sin (t);
        h = (float) H;
    };
    for (int i = 1; i < NSg; ++i) // column 0 is the seam: black
    {
        const double fade = i == 1 || i == NSg - 1 ? 0.45 : 1.0;
        for (int k = 0; k < NH; ++k)
        {
            const double c00 = q[(size_t) k * nc + (size_t) i], c10 = q[(size_t) k * nc + (size_t) i + 1];
            const double c01 = q[(size_t) (k + 1) * nc + (size_t) i], c11 = q[(size_t) (k + 1) * nc + (size_t) i + 1];
            const double lo = std::min ({ c00, c10, c01, c11 }), hi = std::max ({ c00, c10, c01, c11 });
            for (double ring0 = std::floor (lo); ring0 <= hi; ring0 += 1)
                for (int j = 0; j < nLines; ++j)
                {
                    const double L = ring0 + mf[j];
                    if (L < lo || L > hi)
                        continue;
                    // the cell's edges the level crosses: (i,k)-(i+1,k), (i+1,k)-(i+1,k+1), (i+1,k+1)-(i,k+1), (i,k+1)-(i,k)
                    const double cs[4][2][3] = { { { (double) i, (double) k, c00 }, { (double) i + 1, (double) k, c10 } },
                                                 { { (double) i + 1, (double) k, c10 }, { (double) i + 1, (double) k + 1, c11 } },
                                                 { { (double) i + 1, (double) k + 1, c11 }, { (double) i, (double) k + 1, c01 } },
                                                 { { (double) i, (double) k + 1, c01 }, { (double) i, (double) k, c00 } } };
                    double pts[4][2];
                    int np = 0;
                    for (const auto& e : cs)
                    {
                        const double a0 = e[0][2], a1 = e[1][2];
                        if ((a0 < L) == (a1 < L) || a0 == a1)
                            continue;
                        const double tt = (L - a0) / (a1 - a0);
                        pts[np][0] = e[0][0] + tt * (e[1][0] - e[0][0]);
                        pts[np][1] = e[0][1] + tt * (e[1][1] - e[0][1]);
                        ++np;
                    }
                    for (int pp = 0; pp + 1 < np; pp += 2)
                    {
                        GrainSeg sg;
                        put (pts[pp][0], pts[pp][1], sg.c0, sg.s0, sg.h0);
                        put (pts[pp + 1][0], pts[pp + 1][1], sg.c1, sg.s1, sg.h1);
                        sg.k = (float) (mk[j] * fade);
                        out.push_back (sg);
                    }
                }
        }
    }
    return out;
}

// The grain of the shells drawn lately (a drum's grain is worked out once per shell and seam,
// then only projected and lit): the newest last, at most kGrainCacheSize.
std::shared_ptr<const std::vector<GrainSeg>> grainFor (const GrainKey& key)
{
    constexpr size_t kGrainCacheSize = 24;
    static std::mutex lock;
    static std::vector<std::pair<GrainKey, std::shared_ptr<const std::vector<GrainSeg>>>> cache;
    {
        std::lock_guard<std::mutex> gl (lock);
        for (size_t i = 0; i < cache.size(); ++i)
            if (cache[i].first == key)
            {
                auto hit = cache[i];
                cache.erase (cache.begin() + (std::ptrdiff_t) i);
                cache.push_back (hit);
                return hit.second;
            }
    }
    auto made = std::make_shared<const std::vector<GrainSeg>> (makeGrain (key));
    std::lock_guard<std::mutex> gl (lock);
    cache.emplace_back (key, made);
    if (cache.size() > kGrainCacheSize)
        cache.erase (cache.begin());
    return made;
}

// J_m(x) = (1/pi) * integral over 0..pi of cos(m t - x sin t): a 64-point midpoint sum.
double besselJ (int m, double x)
{
    constexpr int n = 64;
    double s = 0;
    for (int i = 0; i < n; ++i)
    {
        const double t = kPi * (i + 0.5) / n;
        s += std::cos (m * t - x * std::sin (t));
    }
    return s / n;
}

// Membrane modes m = 0..4, n = 0..2: z is the (n+1)-th zero of J_m.
struct Mode
{
    int m, n;
    double z;
};
const std::array<Mode, 15>& modes()
{
    static const std::array<Mode, 15> table { {
        { 0, 0, 2.404825557695773 }, { 0, 1, 5.520078110286311 }, { 0, 2, 8.653727912911013 },
        { 1, 0, 3.831705970207512 }, { 1, 1, 7.015586669815619 }, { 1, 2, 10.17346813506272 },
        { 2, 0, 5.135622301840683 }, { 2, 1, 8.417244140399857 }, { 2, 2, 11.61984117214906 },
        { 3, 0, 6.380161895923984 }, { 3, 1, 9.761023129981670 }, { 3, 2, 13.01520072169843 },
        { 4, 0, 7.588342434503805 }, { 4, 1, 11.06470948850119 }, { 4, 2, 14.37253667161759 },
    } };
    return table;
}

// The modes' shapes at the mesh's radii: J_m(z r), each divided by its largest magnitude over the head (from
// 0.04 of the radius out, as the old mesh's rings), so a mode moves a head by the same amount whatever its rings.
// Tabulated once on a fine grid of radii and read off it (linear), so building a head costs next to nothing.
std::vector<double> modeShapesAt (const std::vector<double>& radii)
{
    constexpr int kGrid = 1024;
    static const std::vector<double> table = [] {
        std::vector<double> t (modes().size() * (kGrid + 1));
        for (size_t k = 0; k < modes().size(); ++k)
        {
            double mx = 1e-6;
            for (int i = 0; i <= 200; ++i)
                mx = std::max (mx, std::abs (besselJ (modes()[k].m, modes()[k].z * (0.04 + 0.96 * i / 200.0))));
            for (int i = 0; i <= kGrid; ++i)
                t[k * (kGrid + 1) + (size_t) i] = besselJ (modes()[k].m, modes()[k].z * i / (double) kGrid) / mx;
        }
        return t;
    }();
    const size_t nr = radii.size();
    std::vector<double> out (modes().size() * nr);
    for (size_t i = 0; i < nr; ++i)
    {
        const double x = std::clamp (radii[i], 0.0, 1.0) * kGrid;
        const int i0 = std::min ((int) x, kGrid - 1);
        const double f = x - i0;
        for (size_t k = 0; k < modes().size(); ++k)
        {
            const double* row = table.data() + k * (kGrid + 1);
            out[k * nr + i] = row[i0] + f * (row[i0 + 1] - row[i0]);
        }
    }
    return out;
}

// Convex hull (Andrew's monotone chain), counter-clockwise in screen coordinates.
std::vector<Pt> convexHull (std::vector<Pt> p)
{
    std::sort (p.begin(), p.end(), [] (Pt a, Pt b) { return a.x < b.x || (! (b.x < a.x) && a.y < b.y); });
    if (p.size() < 3)
        return p;
    auto crossZ = [] (Pt o, Pt a, Pt b) { return (double) (a.x - o.x) * (b.y - o.y) - (double) (a.y - o.y) * (b.x - o.x); };
    std::vector<Pt> h (2 * p.size());
    size_t k = 0;
    for (size_t i = 0; i < p.size(); ++i)
    {
        while (k >= 2 && crossZ (h[k - 2], h[k - 1], p[i]) <= 0)
            --k;
        h[k++] = p[i];
    }
    for (size_t i = p.size() - 1, t = k + 1; i > 0; --i)
    {
        while (k >= t && crossZ (h[k - 2], h[k - 1], p[i - 1]) <= 0)
            --k;
        h[k++] = p[i - 1];
    }
    h.resize (k - 1);
    return h;
}

// Whether p lies inside a convex polygon from convexHull (on every edge's inner side).
bool insideConvex (const std::vector<Pt>& h, Pt p)
{
    if (h.size() < 3)
        return false;
    for (size_t i = 0; i < h.size(); ++i)
    {
        const Pt a = h[i], b = h[(i + 1) % h.size()];
        if ((double) (b.x - a.x) * (p.y - a.y) - (double) (b.y - a.y) * (p.x - a.x) < 0)
            return false;
    }
    return true;
}

void basis (V3 axis, V3& a, V3& u, V3& v)
{
    a = normalised (axis);
    const V3 t = std::abs (a.z) < 0.9 ? V3 { 0, 0, 1 } : V3 { 1, 0, 0 };
    u = normalised (cross (a, t));
    v = cross (a, u);
}
} // namespace

// =====================================================================================
Camera::Camera (V3 position, V3 look, double focal, double centreX, double centreY)
    : pos (position), F (focal), cx (centreX), cy (centreY)
{
    f = normalised (look - pos);
    r = normalised (cross (f, { 0, 0, 1 }));
    u = cross (r, f);
}

Camera Camera::orbit (V3 target, double elevDeg, double dist, double F, double cx, double cy, double azDeg)
{
    const double e = elevDeg * kPi / 180, z = azDeg * kPi / 180;
    const V3 pos = target + dist * V3 { std::sin (z) * std::cos (e), -std::cos (z) * std::cos (e), std::sin (e) };
    return Camera (pos, target, F, cx, cy);
}

Pt Camera::project (V3 p) const noexcept
{
    const V3 d = drawn (p) - pos;
    // a point nearer than 1" in front of the camera (never in the kit area: KitMap.h) drawn as at 1", so no
    // drawing reaches astronomically far off the page (1e-6 before)
    const double z = ortho > 0 ? ortho : std::max (1.0, dot (d, f));
    return { (float) (cx + F * dot (d, r) / z), (float) (cy - F * dot (d, u) / z) };
}

// =====================================================================================
// The mockup's Drum.draw(), with the same names.
struct DrumBuilder
{
    const DrumSpec& s;
    const Camera& cam;
    double bright;
    const Palette& pal;
    bool withGrain;
    Finish fin;
    // a snare with maple wood hoops (the Snare's HOOPS switch; Kris, 2026-11-28)
    bool woodSnare = false;
    bool woodTom = false;   // a rack or floor tom's purpleheart hoops (its HOOPS switch)
    // the Snare at PICCOLO (14" x 3": the only snare drawn under 4" deep; Kris, 2026-11-28, mockup
    // 91): single lugs, each taking both hoops' rods; die-cast hoops only
    bool piccolo = false;
    bool copper = false;   // the copper snare (spec.copper)
    Palette palAt (double x) const { return fin == Finish::fade ? fadeAt (x) : fin == Finish::violet ? violetAt (x) : pal; }
    V3 C, a, u, v;
    double r, d;
    // the gong drum: its head's radius and the height of its bearing edge above the shell's
    double rh, hh;
    DrumDrawing out;

    DrumBuilder (const DrumSpec& spec, const Camera& camera, double sel, Finish finish, bool grain)
        : s (spec), cam (camera), bright (1.0 + 0.35 * sel), pal (paletteOf (finish)), withGrain (grain), fin (finish),
          woodSnare (spec.kind == Kind::snare && spec.woodHoops && ! (spec.r > 6.0 && spec.d < 4.0)),
          woodTom ((spec.kind == Kind::tom || spec.kind == Kind::floor) && spec.woodHoops),
          piccolo (spec.kind == Kind::snare && spec.r > 6.0 && spec.d < 4.0)
    {
        copper = spec.kind == Kind::snare && spec.copper;
        C = s.C;
        basis (s.axis, a, u, v);
        if (s.kind == Kind::kick && s.lugs > 0)
        {
            // a bass drum's lugs turned so its pedal clamps between two of them, straight below
            // the centre (Kris, 2026-11-29: "evenly spaced between the pedal"): a lug gap (angle
            // 2 pi k / lugs) straight down
            const double td = std::atan2 (-v.z, -u.z);
            const V3 u0 = u, v0 = v;
            u = std::cos (td) * u0 + std::sin (td) * v0;
            v = -std::sin (td) * u0 + std::cos (td) * v0;
        }
        r = s.r;
        d = s.d;
        rh = s.headR > 0 ? s.headR : r;
        hh = s.kind == Kind::gong ? 0.6 : 0.0;
    }

    bool vis (V3 P, V3 n) const { return dot (cam.pos - P, n) > 0; }
    V3 ringPoint (double rr, double off, double t) const { return C + off * a + rr * (std::cos (t) * u + std::sin (t) * v); }
    V3 normalAt (double t) const { return std::cos (t) * u + std::sin (t) * v; }

    void line (V3 p, V3 q, Rgb c, float w = 1, bool side = false)
    {
        out.segments.push_back ({ cam.project (p), cam.project (q), c, w, side });
    }
    void line2 (Pt p, Pt q, Rgb c, float w = 1, bool side = false) { out.segments.push_back ({ p, q, c, w, side }); }
    void poly (const std::vector<V3>& pts, Rgb c, float w = 1, bool side = false, bool closed = false)
    {
        if (pts.size() < 2)
            return;
        Pt prev = cam.project (pts[0]);
        const Pt first = prev;
        for (size_t i = 1; i < pts.size(); ++i)
        {
            const Pt p = cam.project (pts[i]);
            line2 (prev, p, c, w, side);
            prev = p;
        }
        if (closed)
            line2 (prev, first, c, w, side);
    }

    Rgb chromeCol (V3 n) const { return kChrome * (0.75 + 0.35 * std::max (0.0, dot (n, kLight))); }

    // The grain's seam: from the top of a top lug diagonally down to the bottom of the next bottom
    // lug (single-headed drums: to the bottom edge under the next lug), on the camera's side,
    // leaning down to the left on screen as on the brochure's shell (Kris, 2026-11-26).
    void seam (double& tTop, double& tBot, double& hTop, double& hBot) const
    {
        const int nl = std::max (3, s.lugs);
        double y0 = 0.45, Lg = std::min (1.7, 0.9 + 0.1 * d);
        if (s.kind == Kind::kick)
        {
            y0 = 1.7;
            Lg = 1.9;
        }
        if (s.kind == Kind::octo)
            Lg = 1.6;
        if (s.kind == Kind::gong)
        {
            y0 = kGongLugY0;
            Lg = 1.6;
        }
        (void) Lg;
        const bool twoEnds = s.kind != Kind::octo && s.kind != Kind::gong;
        // the top lug's top end (its flat end, by the hoop) and the bottom lug's bottom end
        hTop = 0.45 + y0;
        hBot = twoEnds ? d - (0.45 + y0) : d;
        int best = 0, dir = 1;
        double bestF = -2;
        const int strainerGap = s.kind == Kind::snare ? frontGap() : -1;
        for (int k = 0; k < nl; ++k)
            for (int sg : { -1, 1 })
            {
                const double tk = 2 * kPi * (k + 0.5) / nl, tn = tk + sg * 2 * kPi / nl;
                // not across a snare's throw-off
                const int gapCrossed = ((sg > 0 ? k + 1 : k) % nl + nl) % nl;
                if (gapCrossed == strainerGap)
                    continue;
                const Pt sTop = cam.project (C - hTop * a + r * normalAt (tk)), sBot = cam.project (C - hBot * a + r * normalAt (tn));
                if (sBot.x >= sTop.x)
                    continue; // down to the left
                const V3 mid = normalAt (0.5 * (tk + tn));
                const V3 vd = cam.pos - (C - 0.5 * d * a + r * mid);
                const double f = dot (vd, mid) / length (vd);
                if (f > bestF)
                {
                    bestF = f;
                    best = k;
                    dir = sg;
                }
            }
        tTop = 2 * kPi * (best + 0.5) / nl;
        tBot = tTop + dir * 2 * kPi / nl;
    }

    // Which lug gap (angle 2 pi k / nl) faces the camera most: the snares' throw-off goes there.
    double facing (double t) const
    {
        const V3 n = normalAt (t);
        const V3 vd = cam.pos - (C - 0.5 * d * a + r * n);
        return dot (vd, n) / length (vd);
    }
    int frontGap() const
    {
        const int nl = std::max (3, s.lugs);
        int best = 0;
        for (int k = 1; k < nl; ++k)
            if (facing (2 * kPi * k / nl) > facing (2 * kPi * best / nl))
                best = k;
        return best;
    }
    // the gap next to gap g that is to the right on screen
    int gapRight (int g) const
    {
        const int nl = std::max (3, s.lugs);
        const double tg = 2 * kPi * g / nl;
        const Pt p0 = cam.project (C - 0.5 * d * a + r * normalAt (tg));
        const Pt pp = cam.project (C - 0.5 * d * a + r * normalAt (tg + 2 * kPi / nl));
        return pp.x > p0.x ? (g + 1) % nl : (g + nl - 1) % nl;
    }

    void shell()
    {
        if (copper)
        {
            // seamless copper, brushed round the shell (lines round it, no grain, no seam), shaded by the light
            const double cov = 0.30;
            for (double h = cov + 0.14; h < d - cov - 0.05; h += 0.28)
            {
                for (int i = 0; i < 120; ++i)
                {
                    const double t0 = 2 * kPi * i / 120, t1 = 2 * kPi * (i + 1) / 120, tm = 0.5 * (t0 + t1);
                    const V3 n = normalAt (tm), P = ringPoint (r, -h, t0);
                    if (! vis (P, n)) continue;
                    const double l = std::clamp (dot (n, kLight), 0.0, 1.0), sd = std::abs (dot (n, cam.r));
                    const double streak = 0.85 + 0.15 * std::sin (7.3 * h + 3.1 * std::sin (5 * tm));
                    Rgb c = kCopperDark + (kCopperBody - kCopperDark) * (0.55 + 0.45 * l);
                    c = c + (kCopperHi - c) * std::max (0.0, l - 0.6) * 1.6;
                    line (P, ringPoint (r, -h, t1), c * ((0.9 + 0.3 * l) * (1 - 0.25 * sd * sd * sd * sd) * streak), 1.4f);
                }
            }
            for (int e = 0; e < 2; ++e)
            {
                const double off = e == 0 ? 0.0 : -d;
                for (int i = 0; i < 96; ++i)
                {
                    const double t0 = 2 * kPi * i / 96, t1 = 2 * kPi * (i + 1) / 96;
                    const V3 P = ringPoint (r, off, t0);
                    if (vis (P, normalAt (t0)) || (e == 0 && vis (C, a)))
                        line (P, ringPoint (r, off, t1), kCopperDark * (e == 0 ? 1.3 : 1.0));
                }
            }
            return;
        }
        // the hoops cover the shell's ends (not the gong drum's: its hoop stands off the shell)
        // a wood hoop reaches further down over the shell: the grain stops under its lower edge
        // (Kris, 2026-12-05: green lines showed through the wood hoops)
        const bool woodHoop = woodSnare || woodTom;
        const double cov = woodTom ? 0.50 * 1.35 + 0.03 : woodSnare ? 0.55
                         : s.kind != Kind::kick && s.kind != Kind::gong ? 0.45 : 0.0;
        const bool two = s.kind != Kind::octo && s.kind != Kind::gong;
        const double x0 = cov / d, x1 = 1 - (two ? cov / d : 0.0);
        if (withGrain)
        {
            GrainKey key { (int) s.kind, r, d, x0, x1, 0, 0, 0, 0 };
            seam (key.tTop, key.tBot, key.hTop, key.hBot);
            const auto grain = grainFor (key);
            // the shell's centre seen from the camera, for the facing test: a point at angle t
            // faces the camera if (cam - centre) . n > r
            const V3 toCam = cam.pos - (C - 0.5 * d * a);
            const double cu = dot (toCam, u), cv = dot (toCam, v);
            const double lu = dot (kLight, u), lv = dot (kLight, v), ru = dot (cam.r, u), rv = dot (cam.r, v);
            const bool openSeen = ! two && vis (C - d * a, -1.0 * a);
            for (const auto& g : *grain)
            {
                if (cu * g.c0 + cv * g.s0 <= r || cu * g.c1 + cv * g.s1 <= r)
                {
                    // the far side's inner wall, seen through the open end: its grain, dim (in the shell's shadow)
                    if (openSeen && cu * g.c0 + cv * g.s0 <= r && cu * g.c1 + cv * g.s1 <= r)
                    {
                        const double x = 0.5 * (g.h0 + g.h1) / d;
                        const Palette px = palAt (x);
                        const Rgb c = (px.dark + (px.body - px.dark) * 0.5) * (0.42 * g.k);
                        out.inside.push_back ({ cam.project (C - (double) g.h0 * a + r * ((double) g.c0 * u + (double) g.s0 * v)),
                                                cam.project (C - (double) g.h1 * a + r * ((double) g.c1 * u + (double) g.s1 * v)), c, 1.0f, true });
                    }
                    continue;
                }
                const double mc = 0.5 * (g.c0 + g.c1), ms = 0.5 * (g.s0 + g.s1), x = 0.5 * (g.h0 + g.h1) / d;
                const double l = std::clamp (mc * lu + ms * lv, 0.0, 1.0), sd = std::abs (mc * ru + ms * rv);
                const double burst = std::pow (std::max (0.0, 1 - std::abs (x - 0.45) / 0.75), 0.8);
                const Palette px = palAt (x);
                Rgb c = px.dark + (px.body - px.dark) * burst;
                c = c + (px.hi - c) * (std::max (0.0, l - 0.55) * 1.4 * burst);
                const double sd2 = sd * sd;
                // the shell is never brightened for the selected drum (Kris, 2026-11-28: a played bass
                // drum's whole shell lit up); its hoops, lugs and head are
                c = c * ((0.7 + 0.65 * l) * (1 - 0.35 * sd2 * sd2) * g.k);
                line2 (cam.project (C - (double) g.h0 * a + r * ((double) g.c0 * u + (double) g.s0 * v)),
                       cam.project (C - (double) g.h1 * a + r * ((double) g.c1 * u + (double) g.s1 * v)), c);
            }
        }
        // the shell's two end edges (the batter edge all round when the head faces the camera); under a
        // wood hoop they're inside it, covered by the head's collar, so not drawn (they showed through
        // between the hoop and the head, Kris 2026-12-05)
        // a drum with no bottom head: its open end's edge all round when that end faces the camera, and the
        // opening's outline (what shows inside it is drawn within it: headUnderside, the inner wall above)
        const bool openEnd = ! two && vis (C - d * a, -1.0 * a);
        for (int e = 0; e < 2 && ! woodHoop; ++e)
        {
            const double off = e == 0 ? 0.0 : -d, kcol = e == 0 ? 0.8 : 0.55;
            const Palette pe = palAt (e == 0 ? 0.0 : 1.0);
            const Rgb c = pe.dark * (1.4 * kcol) + pe.body * 0.35;   // not brightened when selected
            for (int i = 0; i < 96; ++i)
            {
                const double t0 = 2 * kPi * i / 96, t1 = 2 * kPi * (i + 1) / 96;
                const V3 P = ringPoint (r, off, t0);
                if (vis (P, normalAt (t0)) || (e == 0 && vis (C, a)) || (e == 1 && openEnd))
                    line (P, ringPoint (r, off, t1), c);
            }
        }
        if (openEnd)
        {
            out.opening.clear();
            for (int i = 0; i < 64; ++i)
                out.opening.push_back (cam.project (ringPoint (r - 0.15, -d, 2 * kPi * i / 64)));
            headUnderside();
        }
    }

    // A lug: flat end toward the hoop, round end away, a quarter round in profile, on a backing
    // plate (the gong drum's; the other drums' is starLug). Returns false if it is well behind the
    // drum; `end`: where the rod goes in.
    bool bulletLug (double t, double off, double sgn, double y0, double Lg, V3& end, double w = 0.36, double D = 1.05)
    {
        // every drum but the gong drum, which keeps this lug (Kris, 2026-11-28): the lug as photographed
        if (s.kind != Kind::gong)
            return starLug (t, off, sgn, y0, Lg, end, w, D);
        const V3 n = normalAt (t), tg = -std::sin (t) * u + std::cos (t) * v, ax = sgn * a;
        const V3 top = C + off * a + r * n - sgn * (0.45 + y0) * a;
        const V3 vd = cam.pos - (top - ax * (0.5 * Lg));
        const double f = dot (vd, n) / length (vd);
        if (f < -0.35)
            return false;
        const bool sideLayer = f <= 0.1;
        auto wy = [&] (double y) { return y > Lg - w ? std::sqrt (std::max (w * w - (y - (Lg - w)) * (y - (Lg - w)), 0.0)) + 1e-6 : w; };
        auto zy = [&] (double y) { return D * std::sqrt (std::max (0.0, 1 - std::pow (y / Lg, 2.2))); };
        auto P = [&] (double x, double y) {
            const double ww = wy (y);
            const double z = zy (y) * std::pow (std::max (0.0, 1 - std::pow (std::abs (x / ww), 3)), 0.35);
            return top - y * ax + x * tg + (z + 0.06) * n;
        };
        const Rgb col = chromeCol (n);
        std::vector<double> ys (21);
        for (int i = 0; i < 21; ++i)
            ys[(size_t) i] = Lg * i / 20;
        std::vector<V3> pts;
        // the flat end face and cross-sections down the lug
        const double cuts[3] = { 0.0, 0.3 * Lg, 0.6 * Lg };
        for (int k = 0; k < 3; ++k)
        {
            pts.clear();
            const double y = cuts[k], ww = wy (y);
            for (int i = 0; i < 15; ++i)
                pts.push_back (P (-ww + 2 * ww * i / 14, y));
            poly (pts, col * ((k == 0 ? 1.0 : 0.7) * bright), k == 0 ? 2.0f : 1.0f, sideLayer);
        }
        // lengthwise lines
        for (int fi = 0; fi < 5; ++fi)
        {
            const double fx = std::array<double, 5> { -0.98, -0.5, 0.0, 0.5, 0.98 }[(size_t) fi];
            pts.clear();
            for (double y : ys)
                if (wy (y) >= std::abs (fx) * w * 0.999)
                    pts.push_back (P (fx * w, y));
            Rgb c = col * (fi == 2 ? 1.2 : 0.8);
            c = { std::min (c.r, 255.0f), std::min (c.g, 255.0f), std::min (c.b, 255.0f) };
            poly (pts, c * bright, 1, sideLayer);
        }
        // the plan outline on the backing plate
        pts.clear();
        for (double y : ys)
            pts.push_back (top - y * ax + (-wy (y)) * tg + 0.06 * n);
        for (auto it = ys.rbegin(); it != ys.rend(); ++it)
            pts.push_back (top - *it * ax + wy (*it) * tg + 0.06 * n);
        poly (pts, col * (0.7 * bright), 1, sideLayer, true);
        // the backing plate, a larger U
        const double m = 0.13;
        pts.clear();
        auto plate = [&] (double x, double y) { return top - y * ax + x * tg + 0.03 * n; };
        pts.push_back (plate (-(w + m), -m));
        for (double y : ys)
            pts.push_back (plate (-(wy (y) + m), y));
        pts.push_back (plate (0.0, Lg + m));
        for (auto it = ys.rbegin(); it != ys.rend(); ++it)
            pts.push_back (plate (wy (*it) + m, *it));
        pts.push_back (plate (w + m, -m));
        poly (pts, col * (0.45 * bright), 1, sideLayer, true);
        // the swivel nut in the flat end
        pts.clear();
        for (auto [q0, q1] : { std::pair<double, double> { -0.14, 0.45 }, { 0.14, 0.45 }, { 0.14, 0.8 }, { -0.14, 0.8 } })
            pts.push_back (top + q0 * tg + q1 * n);
        poly (pts, col * (0.9 * bright), 1, sideLayer, true);
        end = top + 0.62 * n;
        return true;
    }

    // The lug as photographed (Kris's brochure close-up and section, 2026-11-28,
    // mockups 71 B and 73). Its sides are flat, D-shaped like the section: the foot flat on the
    // shell, an upright face at the hoop end (the rod enters it high, through a collar), the top
    // gently arched, then a quarter round down to the shell at the far end; about 0.57 of its
    // length high and 0.5 wide. The top's long edges are rounded; the far end is rounded in plan.
    // A thin gasket follows the foot (no large plate). w0, D0: bulletLug's width and height for
    // the same drum, scaling this one alike.
    // Half its width over its length: 0.30 in mockup 71, 17.5 % narrower (Kris's mark-up, mockup 73).
    static constexpr double kStarLugHalfWidth = 0.30 * 0.825;
    bool starLug (double t, double off, double sgn, double y0, double Lg, V3& end, double w0, double D0)
    {
        const double w = kStarLugHalfWidth * Lg * (w0 / 0.36), D = 0.57 * Lg * (D0 / 1.05), rc = 0.45 * w, rp = 0.8 * w;
        const V3 n = normalAt (t), tg = -std::sin (t) * u + std::cos (t) * v, ax = sgn * a;
        const V3 top = C + off * a + r * n - sgn * (0.45 + y0) * a;
        const V3 vd = cam.pos - (top - ax * (0.5 * Lg));
        const double f = dot (vd, n) / length (vd);
        if (f < -0.35)
            return false;
        const bool sideLayer = f <= 0.1;
        // plan: straight sides from the hoop end, the far corners rounded (radius rp)
        auto wy = [&] (double y) {
            const double yc = Lg - rp;
            return y > yc ? (w - rp) + std::sqrt (std::max (rp * rp - (y - yc) * (y - yc), 0.0)) + 1e-6 : w;
        };
        // profile: the upright hoop end, a gentle arch to 45 %, then a quarter round to the shell
        auto zy = [&] (double y) {
            const double y1 = 0.45 * Lg;
            if (y <= y1) return D * (0.97 + 0.03 * std::sin (kPi * 0.5 * y / y1));
            const double q = (y - y1) / (Lg - y1);
            return D * std::sqrt (std::max (0.0, 1 - q * q));
        };
        // a point on the body: x across (|x| <= wy), y along; flat sides, the top's edges rounded
        auto P = [&] (double x, double y) {
            const double ww = wy (y), zz = zy (y), rr = std::min (rc, 0.5 * zz);
            const double ex = std::abs (x) - (ww - rr);
            const double z = ex > 0 ? zz - rr + std::sqrt (std::max (rr * rr - ex * ex, 0.0)) : zz;
            return top - y * ax + x * tg + (z + 0.03) * n;
        };
        auto F = [&] (double x, double y, double h) { return top - y * ax + x * tg + h * n; };
        const Rgb col = chromeCol (n);
        auto clampC = [] (Rgb c) { return Rgb { std::min (c.r, 255.0f), std::min (c.g, 255.0f), std::min (c.b, 255.0f) }; };
        std::vector<double> ys (25);
        for (int i = 0; i < 25; ++i)
            ys[(size_t) i] = Lg * i / 24;
        std::vector<V3> pts;
        // the flat sides: each a D, its foot on the shell
        for (double sx : { -1.0, 1.0 })
        {
            pts.clear();
            pts.push_back (F (sx * w, 0.0, 0.03));
            for (double y : ys)
            {
                const double ww = wy (y), zz = zy (y), rr = std::min (rc, 0.5 * zz);
                pts.push_back (F (sx * ww, y, 0.03 + zz - rr));
            }
            poly (pts, col * (0.75 * bright), 1, sideLayer);
        }
        // the hoop end's face: the body's section there, down to the shell
        pts.clear();
        pts.push_back (F (-w, 0.0, 0.03));
        for (int i = 0; i < 17; ++i)
            pts.push_back (P (-w + 2 * w * i / 16, 0.0));
        pts.push_back (F (w, 0.0, 0.03));
        poly (pts, col * bright, 2.0f, sideLayer);
        // one section across the body, where the round begins
        pts.clear();
        for (int i = 0; i < 17; ++i)
            pts.push_back (P (-wy (0.45 * Lg) + 2 * wy (0.45 * Lg) * i / 16, 0.45 * Lg));
        poly (pts, col * (0.55 * bright), 1, sideLayer);
        // lengthwise: the crown's highlight, and where the top's edges start to round
        for (double fx : { -1.0, 0.0, 1.0 })
        {
            pts.clear();
            for (double y : ys)
            {
                const double ww = wy (y), rr = std::min (rc, 0.5 * zy (y));
                const double x = fx * std::max (0.0, ww - rr);
                pts.push_back (P (x, y));
            }
            poly (pts, clampC (col * (fx == 0.0 ? 1.35 : 0.9)) * bright, 1, sideLayer);
        }
        // the foot's gasket, a thin dark line just outside it
        pts.clear();
        const double m = 0.04;
        // the plan offset by m: the far corners' circles grow by m
        auto wo = [&] (double y) {
            const double yc = Lg - rp, R = rp + m;
            return y > yc ? (w - rp) + std::sqrt (std::max (R * R - (y - yc) * (y - yc), 0.0)) : w + m;
        };
        std::vector<double> yo;
        for (int i = 0; i <= 28; ++i)
            yo.push_back (-m + (Lg + 2 * m) * i / 28);
        for (double y : yo)
            pts.push_back (F (-wo (y), y, 0.02));
        for (auto it = yo.rbegin(); it != yo.rend(); ++it)
            pts.push_back (F (wo (*it), *it, 0.02));
        poly (pts, col * (0.35 * bright), 1, sideLayer, true);
        // the rod's collar, high on the hoop end's face, and the hole in it
        // (a bass drum's high on the face, its smaller collar's top at the lug's top: the rod runs parallel to the
        // shell from there to the raised boss on the claw, with the lug no taller; Kris, 2027-01-01)
        const bool kickNut = s.kind == Kind::kick;
        const V3 nutC = F (0.0, -0.01, kickNut ? kickRodH() : 0.03 + 0.7 * D);
        for (double rad : { (kickNut ? kKickCollar : 0.12) * Lg, (kickNut ? 0.035 : 0.06) * Lg })
        {
            pts.clear();
            for (int i = 0; i <= 16; ++i)
            {
                const double x = 2 * kPi * i / 16;
                pts.push_back (nutC + rad * (std::cos (x) * tg + std::sin (x) * n));
            }
            poly (pts, clampC (col * (rad > 0.05 * Lg ? 1.1 : 0.5)) * bright, 1, sideLayer);
        }
        end = nutC;
        return true;
    }

    // The piccolo's lug (Kris, 2026-11-28, mockup 91): the standard lug (starLug) at its size, its
    // rounded end used at both ends (no flat end, no collar), on the middle of the shell; the top
    // rod goes into its top end, the bottom rod into its bottom end. draw: draw it (once per lug);
    // top, bot: where the rods go in. Returns whether it faces the camera at all.
    bool singleLug (double t, V3& top, V3& bot, bool draw)
    {
        const double Lg = std::min (1.7, 0.9 + 0.1 * 6.5);   // the standard Snare's lug length
        const double w = kStarLugHalfWidth * Lg, D = 0.57 * Lg, rc = 0.45 * w, rp = 0.8 * w;
        const V3 n = normalAt (t), tg = -std::sin (t) * u + std::cos (t) * v;
        const V3 T0 = C - 0.5 * (d - Lg) * a + r * n;   // its top end on the shell
        const V3 vd = cam.pos - (T0 - 0.5 * Lg * a);
        const double f = dot (vd, n) / length (vd);
        // both ends rounded in plan (radius rp) and in profile (a quarter round over the end 0.55 of each half... as the standard's far end)
        auto wy = [&] (double y) {
            const double e = std::min (y, Lg - y);   // from the nearer end
            return e < rp ? (w - rp) + std::sqrt (std::max (rp * rp - (rp - e) * (rp - e), 0.0)) + 1e-6 : w;
        };
        auto zy = [&] (double y) {
            const double e = std::min (y, Lg - y), r0 = 0.5 * Lg * 0.8;   // a round over 80 % of each half
            if (e >= r0) return D;
            const double q = (r0 - e) / r0;
            return D * std::sqrt (std::max (0.0, 1 - q * q));
        };
        auto P = [&] (double x, double y) {
            const double ww = wy (y), zz = zy (y), rr = std::min (rc, 0.5 * zz);
            const double ex = std::abs (x) - (ww - rr);
            const double z = ex > 0 ? zz - rr + std::sqrt (std::max (rr * rr - ex * ex, 0.0)) : zz;
            return T0 - y * a + x * tg + (z + 0.03) * n;
        };
        top = P (0.0, 0.12 * Lg);
        bot = P (0.0, 0.88 * Lg);
        if (f < -0.35)
            return false;
        if (! draw)
            return true;
        const bool sideLayer = f <= 0.1;
        const Rgb col = chromeCol (n);
        auto clampC = [] (Rgb c) { return Rgb { std::min (c.r, 255.0f), std::min (c.g, 255.0f), std::min (c.b, 255.0f) }; };
        auto F = [&] (double x, double y, double h) { return T0 - y * a + x * tg + h * n; };
        std::vector<double> ys (33);
        for (int i = 0; i < 33; ++i)
            ys[(size_t) i] = Lg * i / 32;
        std::vector<V3> pts;
        // the flat sides, a low arch from end to end
        for (double sx : { -1.0, 1.0 })
        {
            pts.clear();
            for (double y : ys)
            {
                const double ww = wy (y), zz = zy (y), rr = std::min (rc, 0.5 * zz);
                pts.push_back (F (sx * ww, y, 0.03 + std::max (0.0, zz - rr)));
            }
            poly (pts, col * (0.75 * bright), 1, sideLayer);
        }
        // a section across its middle
        pts.clear();
        for (int i = 0; i < 17; ++i)
            pts.push_back (P (-w + 2 * w * i / 16, 0.5 * Lg));
        poly (pts, col * (0.55 * bright), 1, sideLayer);
        // lengthwise: the crown's highlight and where the top's edges start to round
        for (double fx : { -1.0, 0.0, 1.0 })
        {
            pts.clear();
            for (double y : ys)
            {
                const double ww = wy (y), rr = std::min (rc, 0.5 * zy (y));
                pts.push_back (P (fx * std::max (0.0, ww - rr), y));
            }
            poly (pts, clampC (col * (fx == 0.0 ? 1.35 : 0.9)) * bright, 1, sideLayer);
        }
        // the foot's gasket all round
        pts.clear();
        const double m = 0.04;
        for (double y : ys)
            pts.push_back (F (-(wy (y) + m), y, 0.02));
        for (auto it = ys.rbegin(); it != ys.rend(); ++it)
            pts.push_back (F (wy (*it) + m, *it, 0.02));
        poly (pts, col * (0.35 * bright), 1, sideLayer, true);
        return true;
    }

    void hardware()
    {
        const int nlug = s.lugs;
        std::vector<double> lugT;
        for (int k = 0; k < nlug; ++k)
            lugT.push_back (2 * kPi * (k + 0.5) / nlug);
        std::vector<std::pair<double, double>> ends { { 0.0, 1.0 } };
        if (s.kind != Kind::octo && s.kind != Kind::gong && s.kind != Kind::roto)
            ends.push_back ({ -d, -1.0 });

        auto frame = [&] (double t, double sgn, V3& n, V3& tg, V3& ax) {
            n = normalAt (t);
            tg = -std::sin (t) * u + std::cos (t) * v;
            ax = sgn * a;
        };

        if (s.kind == Kind::gong)
        {
            gongHardware (lugT);
            return;
        }

        if (s.kind == Kind::kick)
        {
            // the wood hoops 2" deep past the shell's end (Kris, 2026-11-28, mockup 72 B; 1.45" before), their inside
            // hIn out from the shell, their outside hOut (until 2027-01-01 0 and 0.6: flush with the shell)
            const double hh0 = 0.15, hh1 = 2.15, hIn = kickHoopIn(), hOut = kickHoopOut();
            for (auto [off, sgn] : ends)
            {
                const Palette pw = palAt (off == 0.0 ? 0.0 : 1.0);
                const Rgb wood = pw.dark * 0.9 + pw.body * 0.75;
                const bool face = vis (C + off * a, sgn * a);
                struct R { double dr, h; Rgb col; float th; };
                for (const R& q : { R { hIn, hh0, wood * 0.9, 1 }, R { hOut, hh0, wood, 1 }, R { hOut, hh1, wood, 2 },
                                    R { hIn, hh1, wood * 0.9, 1 }, R { hOut, hh0 + 0.2, kChrome * 0.75, 1 }, R { hOut, hh1 - 0.2, kChrome * 0.75, 1 } })
                    ring (q.dr, q.h, off, sgn, q.col, q.th, face && q.h > 1.0);
                // the head's collar, down over the shell's edge in the gap under the hoop's inside
                if (hIn > 0.1)
                    ring (0.45 * hIn, 0.5 * hh0, off, sgn, kHead * 0.45, 1, false);
                for (double t : lugT)
                {
                    V3 n, tg, ax;
                    frame (t, sgn, n, tg, ax);
                    const V3 cpos = C + off * a + (r + hOut) * n;
                    const V3 vd = cam.pos - cpos;
                    const double f = dot (vd, n) / length (vd);
                    if (f < -0.35 && ! face)
                        continue;
                    const bool sideLayer = ! (f > 0.1 || face);
                    // the claw, from Kris's photos (2027-01-01, measured; 2026-11-28 mockups 72 B and 73 before): a
                    // rounded solid block on the hoop's outside, 1.4" long and 1.16" wide (a little wider than the lug).
                    // Its back half a flat-topped arch across, rounded at the back end in plan, rising from 0.42" at the
                    // back to 0.52" at its front face, which holds the rod's hole in a raised collar at the lug's rod
                    // height; in front of it a wide slot down into the top (the rod's domed head sits in it, against the
                    // collar); the top either side of the slot falls to 0.38" and the nose rolls over the hoop's front
                    // edge on a 0.3" round into a 0.16" plate down the hoop's face, 80 % of the way, corners rounded.
                    // Rubber under its foot, inside the hook and on the hook's sides. The rod runs from its back to the lug.
                    const Rgb cc = chromeCol (n);
                    auto Q = [&] (double nn, double h, double x) { return cpos + nn * n + h * ax + x * tg; };
                    const double L = 1.4, h0 = hh1 - L, pt = 0.16, hf = hh1 + pt, Rn = 0.3, hn = hf - Rn;
                    const double Hb = 0.42, Hm = 0.52, Hn = 0.38, w = 0.58, rb = 0.26;
                    const double hook = 0.8 * (hOut - hIn), rr = 0.08, nr = kKickRodOverHoop;
                    const double hb1 = h0 + 0.7, sw = 0.22, floorS = 0.12, hs1 = hn + 0.02;
                    // the section across: a flat-topped arch, its height at fx in [-1, 1] of the half-width g(fx) x H
                    const auto g = [] (double fx) { return std::pow (std::max (0.0, 1.0 - std::pow (std::abs (fx), 3.0)), 1.0 / 3.0); };
                    const auto H = [&] (double h) {
                        if (h <= hb1)
                            return Hb + (Hm - Hb) * std::sin (0.5 * kPi * std::clamp ((h - h0) / (hb1 - h0), 0.0, 1.0));
                        return Hm + (Hn - Hm) * std::clamp ((h - hb1) / (hn - hb1), 0.0, 1.0);
                    };
                    const auto halfW = [&] (double h) {   // the back rounded in plan
                        const double q = std::clamp ((h0 + rb - h) / rb, 0.0, 1.0);
                        return w * std::sqrt (std::max (0.02, 1.0 - q * q));
                    };
                    // a line along it at fx across: over the top from the back, round the nose, down the plate's face,
                    // under the hook back to the hoop's face (the middle one stops at the slot)
                    const auto along = [&] (double fx, double hTo) {
                        std::vector<V3> pp;
                        const double gx = g (fx), rho = Rn * gx;
                        for (int i = 0; i <= 18; ++i)
                        {
                            const double h = h0 + 0.01 + (std::min (hTo, hn) - h0 - 0.01) * i / 18.0;
                            pp.push_back (Q (H (h) * gx, h, fx * halfW (h)));
                        }
                        if (hTo < hn)
                            return pp;
                        for (int i = 1; i <= 8; ++i)
                        {
                            const double a0 = 0.5 * kPi * i / 8.0;
                            pp.push_back (Q (Hn * gx - rho + rho * std::cos (a0), hf - rho + rho * std::sin (a0), fx * w));
                        }
                        pp.push_back (Q (-hook + rr, hf, fx * w));
                        pp.push_back (Q (-hook, hf - rr, fx * w));
                        pp.push_back (Q (-hook, hh1, fx * w));
                        return pp;
                    };
                    for (double fx : { -1.0, -0.6, 0.6, 1.0 })
                        poly (along (fx, hf), cc * ((std::abs (fx) > 0.9 ? 1.0 : 0.75) * bright), std::abs (fx) > 0.9 ? 1.5f : 1.0f, sideLayer);
                    poly (along (0.0, hb1), cc * (0.9 * bright), 1, sideLayer);
                    // across it: its back end, the back half's front face round the slot, the nose, and the plate's face
                    const auto across = [&] (double h, double fromFx, double toFx) {
                        std::vector<V3> pp;
                        for (int i = 0; i <= 12; ++i)
                        {
                            const double fx = fromFx + (toFx - fromFx) * i / 12;
                            pp.push_back (Q (H (h) * g (fx), h, fx * halfW (h)));
                        }
                        return pp;
                    };
                    poly (across (h0 + 0.01, -1.0, 1.0), cc * bright, 1, sideLayer);
                    poly (across (hn, -1.0, -sw / w), cc * (0.7 * bright), 1, sideLayer);
                    poly (across (hn, sw / w, 1.0), cc * (0.7 * bright), 1, sideLayer);
                    {
                        // the back half's front face: the step down from the back half to the top either side of the
                        // slot, and the slot's back wall (where the hole is)
                        for (double sd : { -1.0, 1.0 })
                        {
                            std::vector<V3> pp = across (hb1, sd * sw / w, sd * 1.0);
                            poly (pp, cc * (0.8 * bright), 1, sideLayer);
                        }
                        const double ys = Hm * g (sw / w);
                        poly ({ Q (ys, hb1, -sw), Q (floorS, hb1, -sw), Q (floorS, hb1, sw), Q (ys, hb1, sw) }, cc * bright, 1, sideLayer);
                    }
                    {
                        // the plate's face: its top where the nose meets it, down its sides to its rounded foot
                        std::vector<V3> pp;
                        for (int i = 0; i <= 20; ++i)
                        {
                            const double fx = -1.0 + 2.0 * i / 20;
                            pp.push_back (Q ((Hn - Rn) * g (fx), hf, fx * w));
                        }
                        for (const V3& q : { Q (0.0, hf, w), Q (-hook + rr, hf, w), Q (-hook, hf, w - rr), Q (-hook, hf, -w + rr), Q (-hook + rr, hf, -w), Q (0.0, hf, -w) })
                            pp.push_back (q);
                        poly (pp, cc * (0.85 * bright), 1, sideLayer, true);
                    }
                    // the slot: its edges on the top, its floor, its rounded front end
                    for (double sd : { -1.0, 1.0 })
                    {
                        std::vector<V3> edge;
                        for (int i = 0; i <= 6; ++i)
                        {
                            const double h = hb1 + (hs1 - sw - hb1) * i / 6.0;
                            edge.push_back (Q (H (h) * g (sw / w), h, sd * sw));
                        }
                        poly (edge, cc * (0.75 * bright), 1, sideLayer);
                        line (Q (floorS, hb1, sd * sw), Q (floorS, hs1 - sw, sd * sw), cc * (0.45 * bright), 1, sideLayer);
                    }
                    {
                        std::vector<V3> pp;
                        for (int i = 0; i <= 10; ++i)
                        {
                            const double ph = kPi * i / 10;
                            pp.push_back (Q (H (hs1) * g (sw / w), hs1 - sw + sw * std::sin (ph), sw * std::cos (ph)));
                        }
                        poly (pp, cc * (0.75 * bright), 1, sideLayer);
                    }
                    // the rod's hole: in a raised collar on the slot's back wall, and out of the back end
                    for (auto [rad, hh, k] : { std::tuple<double, double, double> { 0.16, hb1 + 0.04, 1.0 }, { kKickRodHalf, hb1 + 0.04, 0.55 }, { kKickRodHalf, h0 + 0.01, 0.55 } })
                    {
                        std::vector<V3> ring;
                        for (int i = 0; i <= 14; ++i)
                        {
                            const double ang = 2 * kPi * i / 14;
                            ring.push_back (Q (nr + rad * std::sin (ang), hh, rad * std::cos (ang)));
                        }
                        poly (ring, cc * (k * bright), 1, sideLayer);
                    }
                    for (double rad : { 0.15, 0.08 })   // the rod's domed head in the slot, against the collar
                    {
                        std::vector<V3> dome;
                        for (int i = 0; i <= 16; ++i)
                        {
                            const double ang = 2 * kPi * i / 16;
                            dome.push_back (Q (nr + rad * std::sin (ang), hb1 + 0.14 + (rad < 0.1 ? 0.05 : 0.0), rad * std::cos (ang)));
                        }
                        poly (dome, cc * bright, 1, sideLayer);
                    }
                    // the rubber: under its foot along the hoop, inside the hook, and on the hook's sides
                    const Rgb rubber { 62, 62, 64 };
                    for (double sd : { -1.0, 1.0 })
                    {
                        poly ({ Q (-0.03, h0 + rb, sd * (w + 0.01)), Q (-0.03, hh1 - 0.03, sd * (w + 0.01)), Q (-hook - 0.03, hh1 - 0.03, sd * (w + 0.01)) },
                              rubber * bright, 1, sideLayer);
                        line (Q (-0.02, hf - 0.05, sd * (w + 0.03)), Q (-hook + rr, hf - 0.05, sd * (w + 0.03)), rubber * bright, 1, sideLayer);
                    }
                    line (Q (-hook - 0.03, hh1 - 0.03, -w), Q (-hook - 0.03, hh1 - 0.03, w), rubber * bright, 1, sideLayer);
                    if (f < -0.35)
                        continue;
                    V3 end;
                    if (bulletLug (t, off, sgn, 1.7, 1.9, end, 0.4, 1.1))
                        line (Q (nr, h0 + 0.03, 0.0), end, kChromeD * (0.95 * bright), 1, sideLayer);
                }
            }
            return;
        }

        // die-cast hoops, two tiers: the inner tier near the head stands higher; the outer
        // tier sticks out farther and swells into an ear at each rod
        constexpr int NA = 241;
        std::array<double, NA> tt {}, ew {};
        for (int i = 0; i < NA; ++i)
        {
            tt[(size_t) i] = 2 * kPi * i / (NA - 1);
            double k = 0;
            for (double tl : lugT)
            {
                const double dd = std::remainder (tt[(size_t) i] - tl, 2 * kPi) * r;
                const double ewid = s.kind == Kind::octo ? 0.6 : 0.95;  // octobans: small ears
                k = std::max (k, std::pow (std::clamp (1 - (dd / ewid) * (dd / ewid), 0.0, 1.0), 1.5));
            }
            ew[(size_t) i] = k;
        }
        // the far end's hoop sticks out past the shell: beyond the shell's outline on screen it
        // shows until the shell covers it, not only where it faces the camera (the floor toms'
        // bottom hoops stopped short on the left, Kris 2026-11-27)
        const std::vector<Pt> shellOutline = hull (0.0, 0.0, -d);
        bool farEnd = false;
        auto hoopLine = [&] (double dr0, double drEw, double h0, double hEw, double off, double sgn, Rgb col, float th, bool allRound) {
            Pt prev {};
            V3 prevP {};
            for (int i = 0; i < NA; ++i)
            {
                const double t = tt[(size_t) i];
                const V3 n = normalAt (t);
                const V3 P = C + (off + sgn * (h0 + hEw * ew[(size_t) i])) * a + (r + dr0 + drEw * ew[(size_t) i]) * n;
                const Pt sp = cam.project (P);
                if (i > 0
                    && (allRound || vis (prevP, normalAt (tt[(size_t) i - 1]))
                        || (farEnd && ! insideConvex (shellOutline, { 0.5f * (prev.x + sp.x), 0.5f * (prev.y + sp.y) }))))
                    line2 (prev, sp, col * bright, th);
                prev = sp;
                prevP = P;
            }
        };
        const bool purpleTom = woodTom;
        const double kd = purpleTom ? 1.35 : 1.0;   // the purpleheart hoop: the die-cast shape, thicker
        for (auto [off, sgn] : ends)
        {
            const bool face = vis (C + off * a, sgn * a);
            farEnd = ! face;
            if (copper)
            {
                // the stainless hoop (Kris, 2026-12-12): a solid flat band about 1/2" thick, the same height
                // all round, its top about 1/4" above the head, set wide of the shell; its outer edge segmented
                // (flat facets, a facet centred on each rod and one between); the rods recessed into its top
                const int NF = 2 * std::max (3, s.lugs);
                const double ph = 2 * kPi * 0.5 / std::max (3, s.lugs) - kPi / NF;
                const double rI = 0.06, rO = 1.0, hT = 0.27, hB = -0.23, ch = 0.06;
                auto at = [&] (double rr, double h, double t) { return C + (off + sgn * h) * a + (r + rr) * normalAt (t); };
                auto outside = [&] (V3 p, V3 q) {
                    const Pt a0 = cam.project (p), b0 = cam.project (q);
                    return farEnd && ! insideConvex (shellOutline, { 0.5f * (a0.x + b0.x), 0.5f * (a0.y + b0.y) });
                };
                for (int k = 0; k < NF; ++k)
                {
                    const double t0 = 2 * kPi * k / NF + ph, t1 = 2 * kPi * (k + 1) / NF + ph, tm = 0.5 * (t0 + t1);
                    const V3 nm = normalAt (tm);
                    const Rgb c = kSteel * (0.72 + 0.38 * std::max (0.0, dot (nm, kLight)));
                    const bool fv = vis (at (rO, 0.0, tm), nm);
                    if (face)
                    {
                        const int seg = 6;
                        for (int q = 0; q < seg; ++q)
                        {
                            const double ta = t0 + (t1 - t0) * q / seg, tb = t0 + (t1 - t0) * (q + 1) / seg;
                            line (at (rI, hT - 0.03, ta), at (rI, hT - 0.03, tb), c * (0.9 * bright), 1);   // the inner edge (round)
                            line (at (rI + 0.1, hT, ta), at (rI + 0.1, hT, tb), c * (0.55 * bright), 1);    // its small round-over
                        }
                        line (at (rO - ch, hT, t0), at (rO - ch, hT, t1), c * (1.0 * bright), 2);           // the top's outer edge (flat)
                        line (at (rO - ch, hT, t0), at (rO - 0.35, hT, t0), c * (0.45 * bright), 1);       // the facet's corner, a short crease
                    }
                    const bool fo = fv || outside (at (rO, hT - ch, t0), at (rO, hB + ch, t1));
                    if (fo || face)
                        line (at (rO, hT - ch, t0), at (rO, hT - ch, t1), c * (0.95 * bright), fo ? 2 : 1);
                    if (fo && ! face)
                        line (at (rO - ch, hT, t0), at (rO - ch, hT, t1), c * (0.8 * bright), 1);
                    if (fo)
                    {
                        line (at (rO, hB + ch, t0), at (rO, hB + ch, t1), c * (0.9 * bright), 1);       // the face's lower edge
                        line (at (rO - ch, hB, t0), at (rO - ch, hB, t1), c * (0.55 * bright), 1);      // the chamfer under it
                        line (at (rO, hT - ch, t0), at (rO, hB + ch, t0), c * (0.85 * bright), 1);      // the facet's corner
                        line (at (rO, 0.02, t0 + 0.05 * (t1 - t0)), at (rO, 0.02, t1 - 0.05 * (t1 - t0)), c * (0.35 * bright), 1);   // brushing
                    }
                }
            }
            else if (woodSnare)
            {
                // the Snare's maple wood hoops, segmented (Kris, 2026-12-05, from his photo of a stave hoop): blocks round the hoop, each with a flat
                // outer face (the facets), seams between them, a darker accent band along the face,
                // chamfered edges; the rods through countersunk holes in the top (drawn with the lugs)
                const int NF = std::max (12, (int) std::lround (2 * kPi * r / 2.2));
                const double rI = 0.0, rO = 1.05, hT = 0.60, hB = -0.52, ch = 0.10;   // 1.12 in tall (was 1.46 in, Kris 2026-12-05)
                auto at = [&] (double rr, double h, double t) { return C + (off + sgn * h) * a + (r + rr) * normalAt (t); };
                auto tone = [&] (int k) { return (k % 2) ? kMaple * 0.92 : kMaple * 1.0; };
                for (int k = 0; k < NF; ++k)
                {
                    const double t0 = 2 * kPi * k / NF + 0.13, t1 = 2 * kPi * (k + 1) / NF + 0.13, tm = 0.5 * (t0 + t1);
                    // the facet's corners lie on the circle of radius r + rO; its face is flat between them
                    const bool fv = vis (at (rO, 0.0, tm), normalAt (tm));
                    const Rgb c = tone (k);
                    // the top: inner edge (round), the chamfer's two edges (flat)
                    if (face)
                    {
                        const int seg = 6;
                        for (int q = 0; q < seg; ++q)
                        {
                            const double ta = t0 + (t1 - t0) * q / seg, tb = t0 + (t1 - t0) * (q + 1) / seg;
                            line (at (rI + 0.08, hT - 0.04, ta), at (rI + 0.08, hT - 0.04, tb), c * (0.85 * bright), 1);
                        }
                        line (at (rO - ch, hT, t0), at (rO - ch, hT, t1), c * (1.0 * bright), 2);
                        // the seam across the top between blocks
                        line (at (rI + 0.08, hT - 0.04, t0), at (rO - ch, hT, t0), kMapleDark * (0.9 * bright), 1);
                        // grain on the top, along the block
                        for (double g : { 0.35, 0.6, 0.8 })
                            line (at (g, hT, t0 + 0.08 * (t1 - t0)), at (g, hT, t1 - 0.08 * (t1 - t0)), c * (0.45 * bright), 1);
                    }
                    // the far end's hoop: beyond the shell's outline on screen it shows all round
                    // (Kris, 2026-12-05: the bottom hoop wasn't drawn all round)
                    auto outside = [&] (V3 p, V3 q) {
                        const Pt a0 = cam.project (p), b0 = cam.project (q);
                        return farEnd && ! insideConvex (shellOutline, { 0.5f * (a0.x + b0.x), 0.5f * (a0.y + b0.y) });
                    };
                    const bool fo = fv || outside (at (rO, hT - ch, t0), at (rO, hB + ch, t1));
                    if (fo || face)
                        line (at (rO, hT - ch, t0), at (rO, hT - ch, t1), c * (0.95 * bright), fo ? 2 : 1);
                    if (fo && ! face)   // the far end: the top's outer edge past the outline
                        line (at (rO - ch, hT, t0), at (rO - ch, hT, t1), c * (0.8 * bright), 1);
                    if (fo)
                    {
                        // the face: grain lines, the accent band, the lower chamfer, the seam (a facet's edge)
                        for (double g : { 0.32, 0.18, -0.24, -0.36 })
                            line (at (rO, g, t0 + 0.04 * (t1 - t0)), at (rO, g, t1 - 0.04 * (t1 - t0)), c * (0.5 * bright), 1);
                        line (at (rO, 0.05, t0), at (rO, 0.05, t1), kMapleDark * (0.95 * bright), 1);
                        line (at (rO, -0.08, t0), at (rO, -0.08, t1), kMapleDark * (0.95 * bright), 1);
                        line (at (rO, hB + ch, t0), at (rO, hB + ch, t1), c * (0.8 * bright), 1);
                        line (at (rO - ch, hB, t0), at (rO - ch, hB, t1), c * (0.6 * bright), 1);
                        line (at (rO, hT - ch, t0), at (rO, hB + ch, t0), kMapleDark * (0.9 * bright), 1);
                    }
                }
            }
            else if (purpleTom)
            {
                // purpleheart, segmented (Kris, 2026-12-05: "this design but segmented as well, the
                // bottoms should also be flat"): the die-cast hoop's two tiers, 1.35 x, built of blocks
                // in two tones of the wood; the outer face flat on each block (the facets), no ears, the
                // lower edge level all round; the rods through the outer tier (drawn with the lugs)
                const Rgb pw = kPurpleheart;
                const int NF = std::max (12, (int) std::lround (2 * kPi * r / 2.2));
                const double rO = 0.80 * kd, hB = -0.50 * kd, ch = 0.08 * kd, hO = 0.16 * kd;
                // the top's profile, inside to out: the inner tier's edge, crown and outer edge, the step down,
                // the outer tier's top to its chamfer
                const std::array<std::pair<double, double>, 6> prof { { { 0.03 * kd, 0.52 * kd }, { 0.13 * kd, 0.58 * kd }, { 0.24 * kd, 0.50 * kd },
                                                                         { 0.27 * kd, 0.20 * kd }, { 0.32 * kd, hO }, { rO - ch, hO } } };
                auto at = [&] (double rr, double h, double t) { return C + (off + sgn * h) * a + (r + rr) * normalAt (t); };
                auto arc = [&] (double rr, double h, double t0, double t1, Rgb c, float th) {
                    const int seg = 6;
                    for (int q = 0; q < seg; ++q)
                        line (at (rr, h, t0 + (t1 - t0) * q / seg), at (rr, h, t0 + (t1 - t0) * (q + 1) / seg), c, th);
                };
                for (int k = 0; k < NF; ++k)
                {
                    const double t0 = 2 * kPi * k / NF + 0.13, t1 = 2 * kPi * (k + 1) / NF + 0.13, tm = 0.5 * (t0 + t1);
                    const bool fv = vis (at (rO, 0.0, tm), normalAt (tm));
                    const Rgb c = (k % 2) ? pw * 0.74 : pw * 1.0;
                    if (face)
                    {
                        const float w[6] { 1, 2, 1, 1, 1, 2 };
                        const double kb[6] { 0.75, 1.0, 0.8, 0.5, 0.75, 1.0 };
                        for (size_t j = 0; j < prof.size(); ++j)
                        {
                            const auto [rr, h] = prof[j];
                            if (j + 1 == prof.size())
                                line (at (rr, h, t0), at (rr, h, t1), c * (kb[j] * bright), w[j]);   // the chamfer's edge: flat
                            else
                                arc (rr, h, t0, t1, c * (kb[j] * bright), w[j]);
                        }
                        // the seam across the top between blocks, following the profile
                        for (size_t j = 0; j + 1 < prof.size(); ++j)
                            line (at (prof[j].first, prof[j].second, t0), at (prof[j + 1].first, prof[j + 1].second, t0), pw * (0.85 * bright), 1);
                        // grain along the outer tier's top
                        for (double g : { 0.50, 0.70, 0.88 })
                            line (at (g * kd, hO, t0 + 0.08 * (t1 - t0)), at (g * kd, hO, t1 - 0.08 * (t1 - t0)), c * (0.42 * bright), 1);
                    }
                    // the far end's hoop: beyond the shell's outline on screen it shows all round, as the
                    // die-cast hoops do (Kris, 2026-12-05: the bottom hoops weren't drawn all round)
                    auto outside = [&] (V3 p, V3 q) {
                        const Pt a0 = cam.project (p), b0 = cam.project (q);
                        return farEnd && ! insideConvex (shellOutline, { 0.5f * (a0.x + b0.x), 0.5f * (a0.y + b0.y) });
                    };
                    const bool fo = fv || outside (at (rO, hO - ch, t0), at (rO, hB + ch, t1));
                    if (fo || face)
                        line (at (rO, hO - ch, t0), at (rO, hO - ch, t1), c * (0.95 * bright), fo ? 2 : 1);
                    if (fo)
                    {
                        // the face: grain, the flat lower edge and its chamfer, the seam
                        for (double g : { -0.06, -0.18, -0.28 })
                            line (at (rO, g * kd, t0 + 0.04 * (t1 - t0)), at (rO, g * kd, t1 - 0.04 * (t1 - t0)), c * (0.55 * bright), 1);
                        line (at (rO, hB + ch, t0), at (rO, hB + ch, t1), c * (1.0 * bright), 2);
                        line (at (rO - ch, hB, t0), at (rO - ch, hB, t1), c * (0.65 * bright), 1);
                        line (at (rO, hO - ch, t0), at (rO, hB + ch, t0), pw * (0.9 * bright), 1);
                        if (! face)   // the far end: the outer tier's top edge and the crown past the outline
                        {
                            line (at (rO - ch, hO, t0), at (rO - ch, hO, t1), c * (0.8 * bright), 1);
                            if (outside (at (0.13 * kd, 0.58 * kd, t0), at (0.13 * kd, 0.58 * kd, t1)))
                                line (at (0.13 * kd, 0.58 * kd, t0), at (0.13 * kd, 0.58 * kd, t1), c * (0.9 * bright), 1);
                        }
                    }
                }
            }
            else if (s.kind == Kind::octo)
            {
                // a 6" hoop: the same shape in fewer, finer lines (the full set crowds together)
                hoopLine (0.10, 0, 0.50, 0, off, sgn, kChrome * 1.0, 1, face);           // rounded top
                hoopLine (0.30, 0, 0.14, 0, off, sgn, kChrome * 0.6, 1, face);           // the step down
                hoopLine (0.40, 0.16, 0.10, 0, off, sgn, kChrome * 0.95, 1, face);       // outer top edge, ears
                hoopLine (0.44, 0.18, -0.30, -0.16, off, sgn, kChrome * 0.8, 1, false);  // lower edge into the ears
            }
            else
            {
                hoopLine (0.03, 0, 0.52, 0, off, sgn, kChrome * 0.85, 1, face);          // inner tier: inner edge
                hoopLine (0.13, 0, 0.58, 0, off, sgn, kChrome * 1.0, 2, face);           // inner tier: rounded top
                hoopLine (0.24, 0, 0.50, 0, off, sgn, kChrome * 0.85, 1, face);          // inner tier: outer edge
                hoopLine (0.27, 0, 0.20, 0, off, sgn, kChrome * 0.55, 1, face);          // the step down
                hoopLine (0.32, 0, 0.16, 0, off, sgn, kChrome * 0.8, 1, face);           // outer tier: top, inner
                hoopLine (0.58, 0.30, 0.14, 0, off, sgn, kChrome * 1.0, 2, face);        // outer tier: top edge
                hoopLine (0.64, 0.30, -0.10, 0, off, sgn, kChrome * 0.55, 1, false);     // outer tier: face
                hoopLine (0.64, 0.34, -0.42, -0.30, off, sgn, kChrome * 0.9, 1, false);  // lower edge into the ears
            }
            for (double t : lugT)
            {
                V3 n, tg, ax;
                frame (t, sgn, n, tg, ax);
                const V3 e0 = C + off * a + (r + (s.kind == Kind::octo ? 0.45 : 0.62 * kd)) * n;
                const V3 vd = cam.pos - e0;
                const double f = dot (vd, n) / length (vd);
                // the wood hoops' rod heads sit on the hoop's top: seen all round where it faces the camera;
                // a roto-tom's all round (no shell hides them)
                const bool roto = s.kind == Kind::roto;
                if (f < -0.35 && ! ((woodSnare || purpleTom || copper) && face) && ! roto)
                    continue;
                const bool sideLayer = f <= 0.1 && ! ((woodSnare || purpleTom || copper) && face) && ! roto;
                const Rgb cc = chromeCol (n);
                if (copper)
                {
                    // the rod recessed in the hoop's top (a counterbore, the rod head low in it), down through
                    // the hoop into a cylinder lug: a short stainless cylinder standing out from the shell (one at
                    // each end of the drum per rod), its round end facing out
                    const Rgb sc = kSteel * (0.75 + 0.35 * std::max (0.0, dot (n, kLight)));
                    const double rr = 0.55, hT = 0.27, hB = -0.23, sink = 0.2;
                    const V3 hc = C + off * a + (r + rr) * n + hT * ax;
                    auto circ = [&] (V3 c0, V3 e1, V3 e2, double rad, int np, Rgb col, bool side) {
                        std::vector<V3> pts;
                        for (int i = 0; i <= np; ++i) { const double x = 2 * kPi * i / np; pts.push_back (c0 + rad * (std::cos (x) * e1 + std::sin (x) * e2)); }
                        poly (pts, col * bright, 1, side);
                    };
                    if (face || f > -0.35)
                    {
                        circ (hc, n, tg, 0.24, 18, sc * 0.55, sideLayer);                 // the hole's rim
                        circ (hc - sink * ax, 0.22 * n, 0.22 * tg, 1.0, 18, sc * 0.3, sideLayer);   // the counterbore's floor
                        circ (hc - (sink - 0.12) * ax, n, tg, 0.14, 7, sc * 0.95, sideLayer);       // the rod's head, its top below the hoop's
                        circ (hc - (sink - 0.12) * ax, n, tg, 0.07, 9, sc * 0.6, sideLayer);        // its key socket
                    }
                    if (f < -0.2)
                        continue;
                    const double Hl = 1.1, cr = 0.36, co = 0.92;   // the lug's centre from the shell's end, radius, how far out
                    const V3 lc = C + off * a + r * n - Hl * ax;
                    const double fl = dot (cam.pos - (lc + co * n), n);
                    if (fl > 0)
                    {
                        circ (lc + co * n, tg, ax, cr, 22, sc * 1.0, sideLayer);              // the round end
                        circ (lc + (co - 0.05) * n, tg, ax, cr * 0.72, 22, sc * 0.6, sideLayer); // its chamfer
                    }
                    for (int q = 0; q < 4; ++q)                                            // the barrel's sides
                    {
                        const double x = kPi * 0.5 * q + 0.25 * kPi;
                        const V3 e = cr * (std::cos (x) * tg + std::sin (x) * ax);
                        line (lc + 0.04 * n + e, lc + co * n + e, sc * (0.7 * bright), 1, sideLayer);
                    }
                    circ (lc + 0.04 * n, tg, ax, cr * 1.05, 22, sc * 0.5, sideLayer);          // where it meets the shell
                    // the rod from under the hoop into the lug's top
                    line (C + off * a + (r + rr) * n + hB * ax, lc + rr * n + cr * 0.85 * ax, kChromeD * (0.95 * bright), 2, sideLayer);
                    continue;
                }
                if (woodSnare || purpleTom)
                {
                    // the rod comes up through a hole in the hoop's top and stands proud of it
                    // (Kris, 2026-12-05: "the tuning lugs should protrude through more"): the hole's dark
                    // rim, a washer on the wood, the rod head a tall six-sided column with a rounded cap;
                    // below the hoop the rod runs down to the lug
                    const double hT = purpleTom ? 0.16 * kd : 0.60;          // the top the rod comes through
                    const double rr = purpleTom ? 0.56 * kd : 0.5;           // its radius on the hoop
                    const double hBot = purpleTom ? -0.50 * kd : -0.52;
                    const V3 hc = C + off * a + (r + rr) * n + hT * ax;
                    const Rgb wd = purpleTom ? kPurpleheart : kMaple;
                    auto ring = [&] (V3 c0, double rad, int np, double ph, Rgb col) {
                        std::vector<V3> pts;
                        for (int i = 0; i < np; ++i)
                        {
                            const double x = 2 * kPi * i / (np - 1) + ph;
                            pts.push_back (c0 + rad * (std::cos (x) * n + std::sin (x) * tg));
                        }
                        poly (pts, col * bright, 1, sideLayer);
                    };
                    // the Snare (Kris, 2026-12-05, "recessed into the hoop more"): the head sits down a
                    // counterbore, its washer 0.24 in below the wood, about 0.16 in of it above
                    const double sink = purpleTom ? 0.0 : 0.24;
                    ring (hc, 0.27, 17, 0.0, wd * 0.45);                       // the hole's rim, dark
                    if (sink > 0)
                        ring (hc - sink * ax, 0.25, 17, 0.0, wd * 0.25);       // the counterbore's floor, darker
                    ring (hc + (0.03 - sink) * ax, 0.22, 17, 0.0, cc * 0.75);  // the washer
                    const double hh = 0.46 - (purpleTom ? 0.0 : 0.06) - sink;  // the head's top, above the wood
                    ring (hc + (0.06 - sink) * ax, 0.15, 7, 0.4, cc * 0.95);   // the head's foot (six sides)
                    ring (hc + hh * ax, 0.15, 7, 0.4, cc * 1.0);              // its top
                    ring (hc + (hh + 0.05) * ax, 0.09, 13, 0.0, cc * 0.9);    // the rounded cap
                    for (int e = 0; e < 6; ++e)
                    {
                        const double x = 0.4 + 2 * kPi * e / 6;
                        const V3 pp = hc + 0.15 * (std::cos (x) * n + std::sin (x) * tg);
                        line (pp + (0.06 - sink) * ax, pp + hh * ax, cc * ((e % 2 ? 0.7 : 0.95) * bright), 1, sideLayer);
                    }
                    const double Lg = std::min (1.7, 0.9 + 0.1 * d);
                    V3 end;
                    // the toms' lugs as the die-cast hoops' (Kris, 2026-12-05: the side lugs at the bottom
                    // were left out on one side); the Snare's past its outline still not drawn (beside its
                    // low hoop the one at the edge showed as a stray piece, Kris 2026-11-28)
                    if (f >= (purpleTom ? -0.35 : -0.05) && bulletLug (t, off, sgn, 0.45, Lg, end))
                        line (C + off * a + (r + rr) * n + hBot * ax, end, kChromeD * (0.95 * bright), 2, sideLayer);
                    continue;
                }
                // the washer and the rod head on the ear
                const V3 rc = e0 + 0.18 * n + 0.14 * ax;
                struct W { double hh, rad, k; };
                for (const W& q : { W { 0.0, 0.26, 0.7 }, W { 0.06, 0.17, 1.0 }, W { 0.34, 0.17, 1.0 } })
                {
                    const int np = q.hh > 0 ? 7 : 17;
                    std::vector<V3> pts;
                    for (int i = 0; i < np; ++i)
                    {
                        const double x = 2 * kPi * i / (np - 1) + 0.4;
                        pts.push_back (rc + q.hh * ax + q.rad * (std::cos (x) * n + std::sin (x) * tg));
                    }
                    poly (pts, cc * (q.k * bright), 1, sideLayer);
                }
                for (double x : { 0.4, 0.4 + 2 * kPi / 3, 0.4 + 4 * kPi / 3 })
                {
                    const V3 pp = rc + 0.17 * (std::cos (x) * n + std::sin (x) * tg);
                    line (pp + 0.06 * ax, pp + 0.34 * ax, cc * (0.9 * bright), 1, sideLayer);
                }
                if (roto)
                {
                    // a roto-tom's tuning rod: straight down from the ear through the lower hoop, a nut under it
                    line (rc, rc - (kRotoLowerZ + 1.04) * ax, kChromeD * (0.95 * bright), 1);
                    for (double h : { kRotoLowerZ + 0.54, kRotoLowerZ + 0.79 })
                    {
                        std::vector<V3> nut;
                        for (int i = 0; i < 7; ++i)
                        {
                            const double x = 2 * kPi * i / 6 + 0.4;
                            nut.push_back (rc - h * ax + 0.2 * (std::cos (x) * n + std::sin (x) * tg));
                        }
                        poly (nut, cc * (0.8 * bright), 1);
                    }
                    continue;
                }
                if (piccolo)
                {
                    // one lug in the shell's middle takes both rods: drawn once, each rod from
                    // under its ear into its end of the lug
                    V3 top, bot;
                    const bool seen = singleLug (t, top, bot, off == 0.0);
                    if (seen || f > -0.35)
                        line (rc - 0.7 * ax, off == 0.0 ? top : bot, kChromeD * (0.95 * bright), 1, sideLayer);
                    continue;
                }
                // the lug, and the rod from under the ear into its flat end (octobans: the tom
                // lug; shorter, it looked tilted, Kris 2026-11-24)
                const double y0 = 0.45;
                const double Lg = s.kind == Kind::octo ? 1.6 : std::min (1.7, 0.9 + 0.1 * d);
                V3 end;
                if (bulletLug (t, off, sgn, y0, Lg, end))
                    line (rc - 0.7 * ax, end, kChromeD * (0.95 * bright), 1, sideLayer);
            }
        }
        if (s.kind == Kind::octo)
            ring (0.0, 0.0, -d, 1, palAt (1.0).dark * 1.5 + palAt (1.0).body * 0.4, 1, vis (C - d * a, -1.0 * a));
    }

    // The gong drum (TAMA's, Kris's photo, 2026-11-24): a 22" head mounted timpani style on a
    // 20" shell with no bottom head. A support ring flares from the shell's top edge out to the
    // 22" bearing edge; the head's collar is pulled down over it by a thin flat counter hoop whose
    // top sits below the playing surface. The lugs sit on the shell just under the hoop; their
    // rods angle out through ears on the hoop, their tips above it (2026-11-25).
    static constexpr double kGongLugY0 = 1.2;

    // A bass drum's lug (starLug at Lg 1.9, D0 1.1) and its rod's height over the shell: the rod hole high on the
    // lug's end face, its collar (radius kKickCollar Lg, smaller than the other drums' 0.12 Lg) topping out at the
    // lug's top (Kris, 2027-01-01: "the tuning rods need to sit higher up"). The rod runs parallel to the shell there.
    static constexpr double kKickLugLg = 1.9, kKickLugD0 = 1.1, kKickCollar = 0.065;
    static double kickRodH() { return 0.03 + 0.97 * (0.57 * kKickLugLg * (kKickLugD0 / 1.05)) - kKickCollar * kKickLugLg - 0.005; }
    // Its wood hoops sit on the head, the head's collar over the shell's edge: the hoop's inside hIn out from the
    // shell (Kris, 2027-01-01: "maybe 1/2" to 1" larger in diameter"). The claw lies on the hoop's
    // outside; a raised boss on it (Kris's photos, 2027-01-01) holds the rod (kKickRodHalf) kKickRodOverHoop over the
    // hoop, at the lug's rod height, so the rod stays parallel to the shell and the hoop's outside sits under it.
    static constexpr double kKickRodHalf = 0.11, kKickRodOverHoop = 0.29;
    static double kickHoopIn() { return 0.3; }   // its diameter 0.6" over the shell's
    static double kickHoopOut() { return kickRodH() - kKickRodOverHoop; }
    void gongHardware (const std::vector<double>& lugT)
    {
        const bool headFaces = vis (C, a);
        // the support ring and its flare, in short spokes
        ring (0.05, 0.10, 0.0, 1.0, kChrome * 0.45, 1, headFaces);
        for (int k = 0; k < 36; ++k)
        {
            const double t = 2 * kPi * k / 36;
            if (! (headFaces || vis (ringPoint (r, 0.0, t), normalAt (t))))
                continue;
            line (ringPoint (r + 0.05, 0.10, t), ringPoint (rh - 0.05, hh - 0.08, t), kChrome * (0.35 * bright));
        }
        // the head's collar, then the counter hoop: top edge, band face, bottom edge
        ring (rh - r + 0.10, hh - 0.22, 0.0, 1.0, kHead * 0.48, 1, false);
        ring (rh - r + 0.22, hh - 0.30, 0.0, 1.0, kChrome * 1.0, 1, headFaces);
        ring (rh - r + 0.24, hh - 0.55, 0.0, 1.0, kChrome * 0.5, 1, false);
        ring (rh - r + 0.24, hh - 0.80, 0.0, 1.0, kChrome * 0.85, 1, false);
        for (double t : lugT)
        {
            const V3 n = normalAt (t), tg = -std::sin (t) * u + std::cos (t) * v;
            const Rgb cc = chromeCol (n);
            // As TAMA's (Kris's photo, 2026-11-25): each rod runs from its lug, just under the
            // hoop, up and out through an ear on the hoop, its tip standing above the hoop. The ear
            // and the tip show wherever the hoop does (all round when the head faces the camera),
            // so every tension point shows; the lug only on the near side.
            const V3 earLo = ringPoint (rh + 0.40, hh - 0.80, t), earHi = ringPoint (rh + 0.40, hh - 0.30, t);
            const V3 tip = ringPoint (rh + 0.40, hh + 0.25, t);
            const bool hoopSeen = headFaces || vis (earLo, n);
            V3 end;
            const bool lugDrawn = bulletLug (t, 0.0, 1.0, kGongLugY0, 1.6, end, 0.36, 0.95); // its flat end 1.65" below the shell's edge
            if (hoopSeen || lugDrawn)
            {
                const bool sideLayer = ! hoopSeen;
                // the ear: a small bracket off the hoop's band
                for (double o : { -0.17, 0.17 })
                    poly ({ ringPoint (rh + 0.24, hh - 0.80, t) + o * tg, earLo + o * tg, earHi + o * tg, ringPoint (rh + 0.24, hh - 0.30, t) + o * tg },
                          cc * bright, 1, sideLayer);
                line (earHi - 0.17 * tg, earHi + 0.17 * tg, cc * (0.9 * bright), 1, sideLayer);
                // the rod's tip above the hoop, and its T-handle
                line (earLo, tip, kChrome * (0.85 * bright), 1, sideLayer);
                line (tip - 0.2 * tg, tip + 0.2 * tg, cc * (0.9 * bright), 1, sideLayer);
            }
            if (lugDrawn)
            {
                // the rod from the lug's flat end, angled out to the ear
                const V3 vd = cam.pos - ringPoint (r, -0.45 - kGongLugY0 - 0.7, t);
                line (end, earLo, kChrome * (0.8 * bright), 1, dot (vd, n) / length (vd) <= 0.1);
            }
        }
    }

    // A ring r + dr around the axis, h out from the end `off` (sgn: out of the drum).
    void ring (double dr, double h, double off, double sgn, Rgb col, float th, bool allRound)
    {
        constexpr int n = 121;
        for (int i = 0; i < n - 1; ++i)
        {
            const double t0 = 2 * kPi * i / (n - 1), t1 = 2 * kPi * (i + 1) / (n - 1);
            const V3 P = ringPoint (r + dr, off + sgn * h, t0);
            if (allRound || vis (P, normalAt (t0)))
                line (P, ringPoint (r + dr, off + sgn * h, t1), col * bright, th);
        }
    }

    // The snares' throw-off (Kris's photo of his snare, mockup approved 2026-11-26) in
    // the lug gap facing the camera, the butt end opposite: the lever up with the snares on, down
    // with them off (the SNARES switch). Inches: x around the shell (+ to tg), H down from the
    // batter edge, o out from the shell.
    void snareParts()
    {
        const int nl = std::max (3, s.lugs);
        const double ts = 2 * kPi * frontGap() / nl;
        if (copper)
        {
            copperThrowOff (ts, s.snaresOff);
            butt (ts + kPi);
            return;
        }
        throwOff (ts, s.snaresOff);
        butt (ts + kPi);
    }
    struct Local
    {
        V3 P0, n, tg, ax;
        V3 at (double x, double H, double o) const { return P0 + x * tg + H * ax + o * n; }
    };
    Local localAt (double t) const
    {
        Local L;
        L.n = normalAt (t);
        L.tg = -std::sin (t) * u + std::cos (t) * v;
        L.ax = -1.0 * a;
        L.P0 = C + r * L.n;
        return L;
    }
    // a box from (x0,H0,o0) to (x1,H1,o1): its front face, its edges back to the shell and its top
    void box (const Local& L, double x0, double x1, double H0, double H1, double o0, double o1, Rgb c, bool round = false)
    {
        std::vector<V3> f;
        if (round)
        {
            const double rr = std::min (0.18, 0.3 * std::min (x1 - x0, H1 - H0));
            const double cx[4] = { x1 - rr, x1 - rr, x0 + rr, x0 + rr }, cy[4] = { H0 + rr, H1 - rr, H1 - rr, H0 + rr };
            const double a0[4] = { -0.5 * kPi, 0, 0.5 * kPi, kPi };
            for (int q = 0; q < 4; ++q)
                for (int i = 0; i <= 4; ++i)
                {
                    const double t = a0[q] + 0.5 * kPi * i / 4;
                    f.push_back (L.at (cx[q] + rr * std::cos (t), cy[q] + rr * std::sin (t), o1));
                }
        }
        else
            f = { L.at (x0, H0, o1), L.at (x1, H0, o1), L.at (x1, H1, o1), L.at (x0, H1, o1) };
        poly (f, c, 1, false, true);
        for (double x : { x0, x1 })
            for (double H : { H0, H1 })
                line (L.at (x, H, o1), L.at (x, H, o0), c * 0.8);
        line (L.at (x0, H0, o0), L.at (x1, H0, o0), c * 0.7);
    }
    void circle (V3 c0, V3 e1, V3 e2, double rr, Rgb col, int n = 20)
    {
        std::vector<V3> pts;
        for (int i = 0; i < n; ++i)
        {
            const double t = 2 * kPi * i / n;
            pts.push_back (c0 + rr * std::cos (t) * e1 + rr * std::sin (t) * e2);
        }
        poly (pts, col, 1, false, true);
    }
    void throwOff (double ts, bool off)
    {
        const Local L = localAt (ts);
        if (! vis (L.at (0, 0.5 * d, 0), L.n))
            return;
        const Rgb ch = chromeCol (L.n) * bright, chD = kChromeD * bright;
        // the body (on the 3" piccolo, a shorter body between its hoops)
        const double bTop = piccolo ? 0.62 : d - 3.5, bBot = piccolo ? d - 0.72 : d - 1.3;
        // the back plate and the body, the blank plate on its front
        box (L, -0.72, 0.72, bTop - 0.1, bBot + 0.1, 0.0, 0.08, chD * 0.8, true);
        box (L, -0.62, 0.62, bTop, bBot, 0.08, 0.85, ch, true);
        box (L, -0.45, 0.45, bTop + 1.0, bBot - 0.25, 0.85, 0.9, ch * 0.85, true);
        // the knurled tension knob on top, its axis along the shell
        {
            const double kx = 0.18, ko = 0.5, kr = 0.27, h0 = bTop, h1 = bTop - 0.62;
            circle (L.at (kx, h0, ko), L.tg, L.n, kr, ch);
            circle (L.at (kx, h1, ko), L.tg, L.n, kr, ch);
            circle (L.at (kx, h1 - 0.04, ko), L.tg, L.n, kr * 0.6, ch * 0.9);
            for (int i = 0; i < 10; ++i)
            {
                const double t = 2 * kPi * i / 10;
                const V3 e = kr * (std::cos (t) * L.tg + std::sin (t) * L.n);
                line (L.at (kx, h0, ko) + e, L.at (kx, h1, ko) + e, ch * 0.8);
            }
            // its threaded post down into the body
            line (L.at (kx, h0, ko), L.at (kx, bTop + 0.05, ko), chD);
        }
        // the lever: pivot at the body's upper left, up and to the left when on, down when off
        {
            const double px = -0.5, pH = bTop + 0.55, po = 0.95;
            double dx = -0.72, dH = off ? 0.69 : -0.69;
            const double nrm = std::sqrt (dx * dx + dH * dH);
            dx /= nrm;
            dH /= nrm;
            const double qx = -dH, qH = dx; // across the lever
            auto P = [&] (double along, double across, double o) { return L.at (px + along * dx + across * qx, pH + along * dH + across * qH, o); };
            circle (L.at (px, pH, po), L.tg, -1.0 * L.ax, 0.2, ch);
            poly ({ P (0, -0.1, po), P (1.5, -0.1, po + 0.15), P (1.5, 0.1, po + 0.15), P (0, 0.1, po) }, ch, 1, false, true);
            // the grip: a block with grooves across it
            const double g0 = 1.4, g1 = 2.9, gw = 0.32, o0 = po, o1 = po + 0.45;
            std::vector<V3> top { P (g0, -gw, o1), P (g1, -gw, o1), P (g1, gw, o1), P (g0, gw, o1) };
            poly (top, kRubber * bright, 1, false, true);
            for (double al : { g0, g1 })
                for (double ac : { -gw, gw })
                    line (P (al, ac, o1), P (al, ac, o0), kRubber * (0.8 * bright));
            poly ({ P (g0, -gw, o0), P (g1, -gw, o0), P (g1, gw, o0), P (g0, gw, o0) }, kRubber * (0.7 * bright), 1, false, true);
            for (int i = 1; i <= 4; ++i)
            {
                const double al = g0 + 0.35 + (g1 - g0 - 0.5) * i / 5;
                line (P (al, -gw * 0.8, o1 + 0.01), P (al, gw * 0.8, o1 + 0.01), kRubber * (1.25 * bright));
            }
        }
        // the slide down to the clamp under the bottom hoop, its two screws, the snare cord
        box (L, -0.42, 0.42, bBot, d + 0.35, 0.1, 0.55, chD);
        box (L, -0.8, 0.8, d + 0.35, d + 0.95, 0.05, 0.75, ch, true);
        for (double x : { -0.55, 0.55 })
            circle (L.at (x, d + 0.72, 0.77), L.tg, -1.0 * L.ax, 0.12, ch * 0.9, 12);
        for (double x : { -0.3, 0.3 })
        {
            std::vector<V3> cord;
            for (int i = 0; i <= 12; ++i)
            {
                const double f = i / 12.0;
                const double o = 0.35 - 2.4 * f, H = d + 0.95 + (off ? 0.55 : 0.12) * std::sin (kPi * f) - 0.7 * f;
                cord.push_back (L.at (x * (1 - 0.6 * f) + 0.15 * std::sin (6 * f) * (x > 0 ? 1 : -1), H, o));
            }
            poly (cord, kChromeD * (0.75 * bright));
        }
    }
    // the copper snare's throw-off (Kris's photos, 2026-12-12): a stainless block on the shell with a knurled
    // tension knob on top; in front of it a flat stainless plate, a rounded rectangle with a round top, hinged at its
    // foot: standing up against the block with the snares on, flipped down and out with them off; under it the slide
    // to the clamp below the bottom hoop
    void copperThrowOff (double ts, bool off)
    {
        const Local L = localAt (ts);
        if (! vis (L.at (0, 0.5 * d, 0), L.n))
            return;
        const Rgb st = kSteel * (0.75 + 0.35 * std::max (0.0, dot (L.n, kLight))) * bright, stD = kChromeD * bright;
        const double bTop = 2.95, bBot = 4.35;                        // the block, from the batter edge: low, behind the plate's top, its knob just above the plate (Kris, mockup CU_B)
        box (L, -0.5, 0.5, bTop, bBot, 0.0, 0.62, st * 0.9, true);
        {   // the knurled knob on the block's top, its axis along the shell
            const double kx = 0.0, ko = 0.32, kr = 0.27, h0 = bTop, h1 = bTop - 0.5;
            circle (L.at (kx, h0, ko), L.tg, L.n, kr, st);
            circle (L.at (kx, h1, ko), L.tg, L.n, kr, st);
            for (int i = 0; i < 14; ++i)
            {
                const double t = 2 * kPi * i / 14;
                const V3 e = kr * (std::cos (t) * L.tg + std::sin (t) * L.n);
                line (L.at (kx, h0, ko) + e, L.at (kx, h1, ko) + e, st * 0.75);
            }
        }
        // the plate: hinged at (H = hp, o = op), 1.3" wide, 3.1" tall, round top; up (on) or down and out (off)
        const double hp = d - 0.85, op = 0.78, Lp = 3.1, wp = 0.65;
        const double phi = off ? 1.95 : 0.0;                          // radians it swings out from upright
        // along the plate from the hinge: (H, o) = (-cos phi, sin phi); its face's normal: (sin phi, cos phi)
        auto P = [&] (double x, double along, double lift) {
            return L.at (x, hp - along * std::cos (phi) + lift * std::sin (phi), op + along * std::sin (phi) + lift * std::cos (phi));
        };
        auto outline = [&] (double inset, double lift, Rgb c) {
            std::vector<V3> pts;
            const double w = wp - inset, top = Lp - inset;
            pts.push_back (P (-w, inset, lift));
            pts.push_back (P (w, inset, lift));
            for (int i = 0; i <= 12; ++i)
            {
                const double t = kPi * i / 12;
                pts.push_back (P (w * std::cos (t), top - w + w * std::sin (t), lift));
            }
            poly (pts, c, 1, false, true);
        };
        outline (0.0, 0.0, st);
        outline (0.0, 0.08, st * 0.8);
        outline (0.16, 0.08, st * 0.5);
        // the hinge's barrel across the foot, and the slot under it
        for (double rr2 : { 0.12 })
            for (double x : { -wp + 0.05, wp - 0.05 })
                circle (L.at (x, hp, op), L.n, L.ax, rr2, st * 0.9, 10);
        line (L.at (-wp + 0.05, hp - 0.12, op), L.at (wp - 0.05, hp - 0.12, op), st * 0.8);
        line (L.at (-wp + 0.05, hp + 0.12, op), L.at (wp - 0.05, hp + 0.12, op), st * 0.8);
        // the slide down to the clamp under the bottom hoop, its two screws
        box (L, -0.38, 0.38, bBot, d + 0.3, 0.1, 0.5, stD);
        box (L, -0.75, 0.75, d + 0.3, d + 0.85, 0.05, 0.7, st, true);
        for (double x : { -0.5, 0.5 })
            circle (L.at (x, d + 0.62, 0.72), L.tg, -1.0 * L.ax, 0.11, st * 0.9, 12);
        for (double x : { -0.3, 0.3 })
        {
            std::vector<V3> cord;
            for (int i = 0; i <= 12; ++i)
            {
                const double f = i / 12.0;
                const double o = 0.35 - 2.4 * f, H = d + 0.85 + (off ? 0.55 : 0.12) * std::sin (kPi * f) - 0.7 * f;
                cord.push_back (L.at (x * (1 - 0.6 * f), H, o));
            }
            poly (cord, kChromeD * (0.75 * bright));
        }
    }
    void butt (double tb)
    {
        const Local L = localAt (tb);
        if (! vis (L.at (0, 0.5 * d, 0), L.n))
            return;
        const Rgb ch = chromeCol (L.n) * bright;
        box (L, -0.55, 0.55, d - 1.9, d - 0.5, 0.05, 0.6, ch, true);
        box (L, -0.8, 0.8, d + 0.35, d + 0.95, 0.05, 0.75, ch, true);
    }

    // The air vent (mockup approved 2026-11-26): a brass grommet in a lug gap facing the camera
    // (snares: the gap to the right of the throw-off; the others: not the seam's gap). The gong
    // drum and the octobans have none (Kris).
    void vent()
    {
        if (copper)
            return;   // the copper snare's vent is its cut-out logo (not drawn: no brand names)
        if (s.kind == Kind::octo || s.kind == Kind::gong)
            return;
        const int nl = std::max (3, s.lugs);
        int g = frontGap();
        if (s.kind == Kind::snare)
            g = gapRight (g);
        else
        {
            double tTop, tBot, hTop, hBot;
            seam (tTop, tBot, hTop, hBot);
            const int seamGap = (int) std::lround (0.5 * (tTop + tBot) / (2 * kPi / nl));
            if (((seamGap % nl) + nl) % nl == g)
                g = gapRight (g);
        }
        const double t = 2 * kPi * g / nl;
        const double H = s.kind == Kind::snare ? 0.42 * d : s.kind == Kind::kick ? 0.4 * d : 0.45 * d;
        const Local L = localAt (t);
        if (! vis (L.at (0, H, 0), L.n))
            return;
        const double l = std::clamp (dot (L.n, kLight), 0.0, 1.0);
        const Rgb c = kBrass * ((0.75 + 0.45 * l) * bright);
        circle (L.at (0, H, 0.04), L.tg, L.ax, 0.3, c, 24);
        circle (L.at (0, H, 0.06), L.tg, L.ax, 0.22, c * 1.1, 20);
        circle (L.at (0, H, 0.02), L.tg, L.ax, 0.13, c * 0.6, 16);
    }

    // A roto-tom's cast frame and lower hoop (Kris's photos, 2026-12-11, mockup RT_B), satin aluminium, open:
    // every line drawn (no shell hides any). Under the head the ring it sits on, spokes (8 on the 8", 9 on
    // the larger) down to a hub with its bore (the spindle isn't drawn); 3" under the head the lower hoop,
    // a flat band out past the rods, its three arms sloping down to a lower hub. Inches below the head.
    static constexpr double kRotoLowerZ = 3.0;
    void rotoParts()
    {
        constexpr Rgb kAlu { 178, 178, 176 };
        auto around = [&] (double rad, double z, double k, float w) {
            const int np = std::max (25, (int) std::lround (rad * 16)) | 1;
            std::vector<V3> pts;
            for (int i = 0; i < np; ++i)
                pts.push_back (C - z * a + rad * normalAt (2 * kPi * i / (np - 1)));
            poly (pts, kAlu * (k * bright), w);
        };
        // the ring the head sits on, and the hub
        const double zr = 0.35, zh = 1.6, rHub = 0.75;
        around (r - 0.15, 0.15, 0.95, 1);
        around (r - 0.15, 0.55, 0.95, 1);
        around (r - 0.55, 0.55, 0.7, 1);
        around (rHub, zh - 0.25, 0.95, 1);
        around (rHub, zh + 0.25, 0.95, 1);
        around (0.28, zh - 0.25, 0.8, 1);
        const int spokes = r < 4.5 ? 8 : 9;
        for (int k = 0; k < spokes; ++k)
        {
            const double t = 2 * kPi * k / spokes + 0.12;
            const V3 n = normalAt (t), tg = -std::sin (t) * u + std::cos (t) * v;
            for (double o : { -0.22, 0.22 })   // a spoke: its two edges, 0.45" apart
                line (C - (zh - 0.15) * a + (rHub + 0.05) * n + o * tg, C - (zr + 0.2) * a + (r - 0.55) * n + o * tg, kAlu * (0.9 * bright), 1);
            circle (C - 0.5 * a + (r - 0.45) * n, n, tg, 0.3, kAlu * (0.8 * bright), 24);   // its pad at the ring
        }
        // the lower hoop: its inner and outer edges, top and bottom
        const double zl = kRotoLowerZ, rIn = r + 0.30, rOut = r + 1.05, zl2 = zl + 1.9;
        around (rIn, zl, 0.9, 1);
        around (rOut, zl, 1.0, 2);
        around (rOut, zl + 0.35, 0.75, 1);
        around (rIn, zl + 0.35, 0.55, 1);
        around (0.7, zl2 - 0.2, 0.9, 1);
        around (0.7, zl2 + 0.2, 0.9, 1);
        for (int k = 0; k < 3; ++k)
        {
            const double t = 2 * kPi * k / 3 + kPi / 3;
            const V3 n = normalAt (t), tg = -std::sin (t) * u + std::cos (t) * v;
            for (double o : { -0.3, 0.3 })
                line (C - (zl + 0.2) * a + rIn * n + o * tg, C - zl2 * a + 0.75 * n + 0.6 * o * tg, kAlu * (0.85 * bright), 1);
        }
    }

    std::vector<Pt> hull (double dr, double front, double back) const { return hull2 (r + dr, front, r + dr, back); }
    std::vector<Pt> hull2 (double rFront, double front, double rBack, double back) const
    {
        std::vector<Pt> pts;
        for (int i = 0; i < 64; ++i)
        {
            const double t = 2 * kPi * i / 63;
            pts.push_back (cam.project (ringPoint (rFront, front, t)));
            pts.push_back (cam.project (ringPoint (rBack, back, t)));
        }
        return convexHull (std::move (pts));
    }

    // The batter head's underside, seen through a drum's open end: rings and spokes, dim, within the opening.
    void headUnderside()
    {
        const V3 Ch = C + hh * a;
        const Rgb c = kHead * (0.30 * bright);
        const int nr = s.kind == Kind::octo ? 3 : 6, np = s.kind == Kind::octo ? 8 : 16;
        for (int i = 1; i <= nr; ++i)
        {
            const double rr = rh * i / (nr + 0.4);
            for (int k = 0; k < 72; ++k)
            {
                const double t0 = 2 * kPi * k / 72, t1 = 2 * kPi * (k + 1) / 72;
                out.inside.push_back ({ cam.project (Ch + rr * normalAt (t0)), cam.project (Ch + rr * normalAt (t1)), c, 1.0f, true });
            }
        }
        for (int k = 0; k < np; ++k)
        {
            const double t = 2 * kPi * k / np;
            out.inside.push_back ({ cam.project (Ch), cam.project (Ch + (rh * nr / (nr + 0.4)) * normalAt (t)), c, 1.0f, true });
        }
    }

    void headMesh()
    {
        out.headVisible = vis (C, a);
        HeadMesh& h = out.head;
        h.cam = cam;
        const V3 Ch = C + hh * a; // the gong drum's head: on its bearing edge, 22"
        h.C = Ch;
        h.a = a;
        h.u = u;
        h.v = v;
        h.r = rh;
        h.clear = s.kind == Kind::kick || s.kind == Kind::roto;
        h.bright = bright;
        h.calf = s.calf;
        h.ring = s.calf && s.kind == Kind::kick;
        // the snares' heads are white coated (Kris, 2026-12-31: "Snare heads modeled at default are actually the white
        // coated kind"; mockup SNAREHEAD A): a white mesh, lit brighter; CALFTONE keeps its own
        h.white = s.kind == Kind::snare && ! s.calf;
        // the grid (HeadGrid.h): rings 0.72" apart, the first at 1 / divisions of the radius, the edge the last
        h.divisions = HeadGrid::divisions (rh);
        h.spokesFrom = HeadGrid::spokesFrom (h.divisions, s.kind == Kind::kick);
        const int nr = (h.divisions - 1) * HeadMesh::kRadialSub + 1;
        h.radii.resize ((size_t) nr);
        for (int i = 0; i < nr; ++i)
            h.radii[(size_t) i] = (1.0 + (double) i / HeadMesh::kRadialSub) / h.divisions;
        h.radii.back() = 1.0;
        h.shapes = modeShapesAt (h.radii);
        // the lugs' tint (Kris, 2026-12-25, mockup LUGTINT B): the LUGS page's field, each turned lug's lobe from the rim
        // in, at the mesh's clock angles seen from above the head (6 o'clock the screen's down on it, where the stick
        // lands; clockwise, the mesh's angles run the other way; lug 1 half a gap past 12, as the lug model's)
        h.tintA.clear();
        h.tintR.clear();
        if (s.lugTurns.any())
        {
            const V3 down = -1.0 * cam.u;
            const double six = std::atan2 (dot (down, v), dot (down, u));
            const int nl = s.lugTurns.n;
            h.tintA.resize ((size_t) HeadMesh::kPoints);
            for (int j = 0; j < HeadMesh::kPoints; ++j)
            {
                const double th = kPi - (2 * kPi * j / HeadMesh::kPoints - six);
                double sum = 0;
                for (int i = 0; i < nl; ++i)
                {
                    const double t = s.lugTurns.t[(size_t) i];
                    if (std::abs (t) < 1.0e-9) continue;
                    const double da = std::remainder (th - 2 * kPi * (i + 0.5) / nl, 2 * kPi) / 0.55;
                    sum += t * std::exp (-da * da);
                }
                h.tintA[(size_t) j] = (float) (sum / 1.6);
            }
            h.tintR.resize (h.radii.size());
            for (size_t i = 0; i < h.radii.size(); ++i)
                h.tintR[i] = (float) std::pow (h.radii[i], 1.6);
        }
        h.rest.resize ((size_t) (nr * HeadMesh::kPoints));
        h.restScreen.resize (h.rest.size());
        h.x0 = h.y0 = 1e9f;
        h.x1 = h.y1 = -1e9f;
        for (int i = 0; i < nr; ++i)
            for (int j = 0; j < HeadMesh::kPoints; ++j)
            {
                const double t = 2 * kPi * j / HeadMesh::kPoints;
                const V3 P = Ch + rh * h.radii[(size_t) i] * normalAt (t);
                const size_t k = (size_t) (i * HeadMesh::kPoints + j);
                h.rest[k] = P;
                h.restScreen[k] = cam.project (P);
                h.x0 = std::min (h.x0, h.restScreen[k].x);
                h.x1 = std::max (h.x1, h.restScreen[k].x);
                h.y0 = std::min (h.y0, h.restScreen[k].y);
                h.y1 = std::max (h.y1, h.restScreen[k].y);
            }
        // how far the flex can move a point on the screen, per unit of displacement (at half the radius)
        const double k = 0.35 * rh / 7;
        const size_t mid = (size_t) (nr / 2);
        float reach = 0;
        for (int j = 0; j < HeadMesh::kPoints; j += 8)
        {
            const V3 P = h.rest[mid * HeadMesh::kPoints + (size_t) j];
            const Pt p0 = cam.project (P), p1 = cam.project (P + k * a);
            reach = std::max (reach, std::hypot (p1.x - p0.x, p1.y - p0.y));
        }
        h.flexReach = reach;
        // the head's point nearest the camera: where a drummer's stick lands
        const V3 toCam = cam.pos - Ch;
        h.near = std::atan2 (dot (toCam, v), dot (toCam, u));
        h.up = std::atan2 (v.z, u.z);   // straight up: a kick's beater
    }

    void bounds()
    {
        out.x0 = out.y0 = 1e9f;
        out.x1 = out.y1 = -1e9f;
        auto add = [this] (Pt p) {
            out.x0 = std::min (out.x0, p.x);
            out.x1 = std::max (out.x1, p.x);
            out.y0 = std::min (out.y0, p.y);
            out.y1 = std::max (out.y1, p.y);
        };
        for (const auto& sgm : out.segments)
        {
            add (sgm.a);
            add (sgm.b);
        }
        if (out.headVisible)
        {
            add ({ out.head.x0, out.head.y0 });
            add ({ out.head.x1, out.head.y1 });
        }
    }

    DrumDrawing build()
    {
        out.segments.reserve (12000);
        if (s.kind == Kind::roto)
        {
            // no shell: the frame and lower hoop, the die-cast hoop and its rods, the clear head
            rotoParts();
            hardware();
            out.bodyHull = hull (0.66, 0.62, -0.46);
            headMesh();
            out.silhouette = hull2 (r + 1.15, 0.7, r + 1.15, -kRotoLowerZ - 0.5);
            out.hides = { hull (0.66, 0.62, -0.46) };   // the head in its hoop
            out.depth = cam.depth (C - 0.5 * d * a);
            bounds();
            return std::move (out);
        }
        shell();
        const size_t hw0 = out.segments.size();
        hardware();
        const size_t hw1 = out.segments.size();
        vent();
        // the gong drum: only its shell hides the hardware behind it (its wider head would hide
        // the lugs at the sides, Kris 2026-11-24)
        out.bodyHull = s.kind == Kind::gong ? hull (0.0, 0.0, -d) : hull (0.25, 0.55, -d - 0.55);
        headMesh();
        const size_t sp0 = out.segments.size();
        if (s.kind == Kind::snare)
            snareParts();
        if (copper)
        {
            // the stainless hardware (hoops, lugs, rods, throw-off) bright neutral steel and 1.6 x bolder, to stand
            // out against the copper at small sizes (Kris, 2026-12-13, mockup CU_D, option A)
            auto bolder = [this] (size_t i0, size_t i1) {
                for (size_t i = i0; i < i1; ++i)
                {
                    auto& g = out.segments[i];
                    const float m = std::max ({ g.c.r, g.c.g, g.c.b, 1.0f }), k = std::min (1.25f, 250.0f / m);
                    const float n = (g.c.r + g.c.g + g.c.b) / 3 * k;
                    g.c = { n, n * 1.01f, n * 1.03f };
                    g.width *= kCopperHardwareWidth;
                }
            };
            bolder (hw0, hw1);
            bolder (sp0, out.segments.size());
        }
        out.silhouette = s.kind == Kind::gong ? hull2 (rh + 0.5, hh + 0.2, r + 0.9, -d - 0.6) : hull (0.9, 0.6, -d - 0.6);
        // What it hides on the KIT page: the shell and the hoops at its ends, not the whole
        // silhouette (0.9" past the shell all along: a dark band beside the shell between the
        // hoops, behind which the drum behind it went missing; Kris, 2026-11-28)
        out.hides.clear();
        if (s.kind == Kind::gong)
        {
            // its shell, and its head ring: the counter hoop 0.24" past the 22" head, from the head down to the
            // hoop's lower edge (the flare under it inside); not its whole outline, 0.9" past the shell all along,
            // which darkened a band round it (Kris, 2026-12-14: black edges in the KIT view)
            out.hides.push_back (hull (0.0, 0.0, -d));
            out.hides.push_back (hull2 (rh + 0.24, hh, rh + 0.24, hh - 0.80));
        }
        else if (s.kind == Kind::kick)
        {
            // the wood hoops, 2" past each end, out to kickHoopOut (the claws over them)
            out.hides.push_back (hull (0.0, 0.0, -d));
            out.hides.push_back (hull2 (r + kickHoopOut() + 0.02, 2.35, r + kickHoopOut() + 0.02, 0.0));
            out.hides.push_back (hull2 (r + kickHoopOut() + 0.02, -d, r + kickHoopOut() + 0.02, -d - 2.35));
        }
        else
        {
            // the die-cast hoops: their outer tier 0.64" out, from the top 0.58" above the shell's
            // end to the ears' lower edge 0.42" below it (the octobans: the batter end only)
            // (the Snare's segmented maple: 1.05" out, 0.62" above the end to 0.54" over the shell;
            // the toms' purpleheart: 1.08" out, its inner tier 0.78" up, its flat lower edge 0.68" down)
            const double ho = woodSnare ? 1.08 : woodTom ? 1.08 : 0.66;
            const double hp = woodSnare ? 0.62 : woodTom ? 0.78 : 0.62;
            const double hi = woodSnare ? 0.54 : woodTom ? 0.68 : 0.46;
            out.hides.push_back (hull (0.0, 0.0, -d));
            out.hides.push_back (hull2 (r + ho, hp, r + ho, -hi));
            if (s.kind != Kind::octo)
                out.hides.push_back (hull2 (r + ho, -d + hi, r + ho, -d - hp));
        }
        out.depth = cam.depth (C - 0.5 * d * a);
        bounds();
        return std::move (out);
    }
};

DrumDrawing drawDrum (const DrumSpec& spec, const Camera& cam, double sel, Finish finish)
{
    return DrumBuilder (spec, cam, sel, finish, true).build();
}

namespace
{
// Without the grain: for measuring (the grain lies inside the shell's edges and hoops).
DrumDrawing drawOutline (const DrumSpec& spec, const Camera& cam)
{
    return DrumBuilder (spec, cam, 0.0, Finish::green, false).build();
}
} // namespace

// =====================================================================================
// The bass drum pedal. Its frame: O on the floor just in front of the batter hoop, F toward the
// drum (the kick's axis, reversed), X to the drummer's right, Z up; inches.
double pedalSwing (double t)
{
    if (t < 0 || t >= 0.2)
        return 0;
    const double k = 1 - t / 0.2;
    return k * k;
}

// The beater lands where its shaft (on the axle 7.3" up, 8.4" long less the drop) meets the head
// at the hit (9 degrees past upright): 4.6" above a 22" head's centre at the default height; since the
// floor is at the hoops' bottom (2027-01-01) the pedal stands kickHoopOutIn lower, 3.9". The drawing and the
// editor's hits only: the sound's beater is the processor's (kickStrikeScale), unchanged.
double beaterRadius (double headDiameterIn, double dropIn, double riserIn)
{
    const double r = 0.5 * headDiameterIn;
    return std::clamp ((7.3 + (8.4 - dropIn) * std::cos (9.0 * kPi / 180) - riserIn - kickHoopOutIn() - r) / r, 0.0, 0.95);
}

double kickHoopOutIn() { return DrumBuilder::kickHoopOut(); }
double kickFloorZ (const DrumSpec& kick) { return kick.C.z - kick.r - kick.riser - kickHoopOutIn(); }
double kitFloorZ()
{
    bool any = false;
    double z = 0;
    for (const auto& k : kitLayout())
        if (k.spec.kind == Kind::kick)
        {
            z = any ? std::min (z, kickFloorZ (k.spec)) : kickFloorZ (k.spec);
            any = true;
        }
    return z;
}

void addSnareStand (DrumDrawing& out, const DrumSpec& snare, const Camera& cam, double floorZ, std::vector<std::pair<V3, V3>>* world)
{
    // As Kris's photo (2027-01-01, a double-braced snare stand, seen from the front: its wing bolts on the left):
    // two legs toward the player and one back, each leg an upper bar from the top collar and a lower bar from the low
    // collar meeting at a chunky rubber foot; the lower tube, the memory lock and the height clamp with its wing bolt;
    // the thin upper tube; the round tilter, its face toward the player and its wing bolt on the left; the basket's hub
    // with arms out left, right and back, each a thick sleeve then a rod, ending in a tall rubber-capped holder whose
    // top bends in over the bottom hoop; the basket's T knob under the right arm.
    V3 a, u, v;
    basis (snare.axis, a, u, v);
    const V3 Z { 0, 0, 1 };
    const V3 D = V3 { 0, -1, 0 }, X = cross (D, Z);       // toward the player; across (world -x: the left as seen from the front)
    const V3 B = snare.C - snare.d * a;                   // the bottom head's centre: the hoop sits on the holders' feet
    const V3 hubC = B - 0.6 * a;                          // the basket's arms, just under the bottom hoop
    const V3 tilt = hubC - 2.0 * Z;                       // the tilter's centre, 2" under the arms
    const V3 col { tilt.x, tilt.y, floorZ };              // the column's foot
    const auto out0 = out.segments.size();
    // whether the drum hides a point: its line of sight from the camera passes through the drum's body (between its
    // heads, inside its hoops). A hidden piece goes on the side layer (masked by the drum's outline); a seen one is
    // drawn whole, even inside the outline (the basket's arms seen under the drum from low down).
    // (in the camera's drawn space: a piece drawn larger about its place, the drum with it)
    const double bodyR = (snare.r + 0.5) * cam.scale, bodyH = snare.d * cam.scale;
    const V3 Bd = cam.drawn (B);
    auto hidden = [&] (V3 p) {
        // along the line of sight from the point toward the eye, the first 60" in quarter inches (the drum is near)
        const V3 q = cam.drawn (p), toEye = normalised (cam.pos - q);
        for (int i = 1; i < 240; ++i)
        {
            const V3 x = q + (0.25 * i) * toEye - Bd;
            const double h = dot (x, a);
            if (h < 0.05 || h > bodyH)
                continue;
            if (length (x - h * a) < bodyR)
                return true;
        }
        return false;
    };
    auto seg = [&] (V3 p, V3 q, Rgb c, float w = 1) {
        if (world != nullptr) world->push_back ({ p, q });
        // in pieces of an inch at most, each on its own layer
        const int n = std::max (1, (int) std::ceil (length (q - p) / 1.0));
        for (int i = 0; i < n; ++i)
        {
            const V3 p0 = p + (q - p) * ((double) i / n), p1 = p + (q - p) * ((double) (i + 1) / n);
            out.segments.push_back ({ cam.project (p0), cam.project (p1), c, w, hidden (0.5 * (p0 + p1)) });
        }
    };
    auto path = [&] (const std::vector<V3>& pts, Rgb c, float w = 1, bool closed = false) {
        for (size_t i = 0; i + 1 < pts.size(); ++i)
            seg (pts[i], pts[i + 1], c, w);
        if (closed && pts.size() > 2)
            seg (pts.back(), pts.front(), c, w);
    };
    auto circle = [&] (V3 c, V3 e1, V3 e2, double rr, Rgb col2, int n = 20) {
        std::vector<V3> pts;
        for (int i = 0; i <= n; ++i)
        {
            const double t = 2 * kPi * i / n;
            pts.push_back (c + rr * std::cos (t) * e1 + rr * std::sin (t) * e2);
        }
        path (pts, col2);
    };
    auto perp = [&] (V3 ax) { return normalised (cross (ax, std::abs (ax.z) > 0.9 ? X : Z)); };
    auto tube = [&] (V3 c0, V3 ax, double len, double rr, Rgb c, int n = 18) {
        const V3 e1 = perp (ax), e2 = cross (ax, e1);
        circle (c0, e1, e2, rr, c * 0.85, n);
        circle (c0 + len * ax, e1, e2, rr, c * 0.85, n);
        for (int k = 0; k < 4; ++k)
        {
            const double t = 2 * kPi * (k + 0.5) / 4;
            const V3 e = rr * (std::cos (t) * e1 + std::sin (t) * e2);
            seg (c0 + e, c0 + len * ax + e, k % 2 == 0 ? c : c * 0.75);
        }
    };
    auto bar = [&] (V3 p, V3 q, V3 side, double wd, double th, Rgb c) {
        const V3 dir = normalised (q - p), s2 = normalised (side), n = normalised (cross (dir, s2));
        const V3 w2 = 0.5 * wd * s2, t2 = 0.5 * th * n;
        path ({ p - w2 + t2, q - w2 + t2, q + w2 + t2, p + w2 + t2 }, c, 1, true);
        seg (p - w2 - t2, q - w2 - t2, c * 0.7);
        seg (p + w2 - t2, q + w2 - t2, c * 0.7);
    };
    auto box = [&] (V3 c, V3 e1, V3 e2, V3 e3, Rgb col2) {
        std::vector<V3> lo, hi;
        for (const auto& sgn : { std::pair<double, double> { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } })
        {
            lo.push_back (c + sgn.first * e1 + sgn.second * e2 - e3);
            hi.push_back (c + sgn.first * e1 + sgn.second * e2 + e3);
        }
        path (lo, col2, 1, true);
        path (hi, col2, 1, true);
        for (int k = 0; k < 4; ++k)
            seg (lo[(size_t) k], hi[(size_t) k], col2 * 0.8);
    };
    // a wing bolt: a stem out along dir from p, a flat wing across its end
    auto wing = [&] (V3 p, V3 dir, V3 across, Rgb c, double len = 0.7) {
        tube (p, dir, len, 0.1, c, 10);
        const V3 e = p + len * dir, w = normalised (across);
        path ({ e - 0.15 * w, e - 0.55 * w + 0.3 * dir, e + 0.55 * w + 0.3 * dir, e + 0.15 * w }, c, 1, true);
    };
    const Rgb chrome = kChrome, dim = kChromeD, rubber = kRubber * 0.85;

    // ---- the base (the photo: its hub about 5" up, the feet about 6" out): the top collar with its black ring, the
    // low collar at the tube's end; each leg an upper bar from the top collar to its foot and a brace from the low
    // collar up to the leg's middle
    const double collarZ = floorZ + 5.0, lowZ = floorZ + 1.5, spread = 6.2, footZ = floorZ + 1.35;
    tube (V3 { col.x, col.y, collarZ - 1.0 }, Z, 1.0, 0.72, chrome);    // the top collar
    tube (V3 { col.x, col.y, collarZ }, Z, 0.18, 0.66, dim * 0.55);     // its black ring
    tube (V3 { col.x, col.y, lowZ - 0.5 }, Z, 0.9, 0.62, chrome);       // the low collar
    for (const double deg : { 90.0, 90.0 + 120.0, 90.0 - 120.0 })   // one leg back, two toward the player
    {
        const double t = deg * kPi / 180.0;
        const V3 dir = std::cos (t) * X + std::sin (t) * (-1.0 * D);
        const V3 side = normalised (cross (Z, dir));
        const V3 foot = V3 { col.x, col.y, footZ } + spread * dir;
        const V3 up0 = V3 { col.x, col.y, collarZ - 0.6 } + 0.72 * dir, lo0 = V3 { col.x, col.y, lowZ } + 0.62 * dir;
        const V3 knee = up0 + 0.55 * (foot - up0);
        bar (up0, foot, side, 0.2, 0.5, chrome);    // the upper bar, on edge
        bar (lo0, knee, side, 0.2, 0.4, dim);       // the brace
        for (const V3& q : { up0, lo0, knee })
            circle (q, side, normalised (cross (side, dir)), 0.12, dim, 8);   // the pivot bolts
        // the rubber foot: a chunky wedge round the bar's end, tall at the back, sloping down to its toe
        const V3 f0 = V3 { foot.x, foot.y, floorZ } - 0.9 * dir, f1 = f0 + 2.6 * dir;
        const V3 t0 = f0 + V3 { 0, 0, 1.9 } + 0.3 * dir, t1 = f1 + V3 { 0, 0, 0.55 } - 0.3 * dir;
        path ({ f0 - 0.78 * side, f1 - 0.78 * side, f1 + 0.78 * side, f0 + 0.78 * side }, rubber, 1, true);
        path ({ t0 - 0.62 * side, t1 - 0.62 * side, t1 + 0.62 * side, t0 + 0.62 * side }, rubber, 1, true);
        for (const double sd : { -1.0, 1.0 })
        {
            seg (f0 + sd * 0.78 * side, t0 + sd * 0.62 * side, rubber);
            seg (f1 + sd * 0.78 * side, t1 + sd * 0.62 * side, rubber);
        }
    }

    // ---- the column: it raises and lowers at the base's collar and at the height clamp (Kris's notes); the photo's
    // lowest setting shows 4.1" of the lower tube and 2.6" of the upper, any more height shared between them
    const double tiltBottom = tilt.z - 1.0;
    const double extra = (tiltBottom - collarZ) - (4.1 + 1.9 + 2.6);
    const double l1 = std::max (1.0, 4.1 + 0.5 * extra), l2 = std::max (0.8, 2.6 + 0.5 * extra);
    const double clamp0 = collarZ + l1, clamp1 = clamp0 + 1.9;
    tube (V3 { col.x, col.y, collarZ }, Z, l1, 0.62, chrome);                             // the lower tube
    tube (V3 { col.x, col.y, clamp0 }, Z, 0.35, 0.78, dim);                               // the memory lock
    tube (V3 { col.x, col.y, clamp0 + 0.35 }, Z, 1.55, 0.75, chrome);                     // the height clamp
    circle (V3 { col.x, col.y, clamp0 + 0.75 }, X, -1.0 * D, 0.77, dim);
    circle (V3 { col.x, col.y, clamp0 + 1.45 }, X, -1.0 * D, 0.77, dim);
    wing (V3 { col.x, col.y, clamp0 + 1.1 } + 0.75 * X, X, Z, kWingNut, 0.9);              // its wing bolt, on the left
    tube (V3 { col.x, col.y, clamp1 }, Z, std::max (0.5, tiltBottom - clamp1), 0.32, chrome);   // the upper tube
    (void) l2;

    // ---- the tilter (pivot and tilt): a round housing, its face toward the player, its wing bolt on the left
    const V3 face = -1.0 * D;
    tube (tilt - 0.8 * face, face, 1.6, 1.4, chrome, 28);
    circle (tilt - 0.82 * face, X, Z, 1.0, dim, 24);
    circle (tilt - 0.82 * face, X, Z, 0.32, dim, 12);
    wing (tilt + 1.4 * X, X, Z, kWingNut, 0.8);
    // the hub block above it, and the post between
    const V3 toPlayer = normalised (D - dot (D, a) * a), across = normalised (cross (a, toPlayer));   // across: the left from the front
    tube (tilt + 1.2 * Z, normalised (hubC - 0.35 * a - (tilt + 1.2 * Z)), length (hubC - 0.35 * a - (tilt + 1.2 * Z)), 0.25, chrome, 12);
    box (hubC, 1.0 * across, 0.7 * toPlayer, 0.5 * a, chrome);
    box (hubC - 0.95 * a, 0.7 * across, 0.55 * toPlayer, 0.45 * a, chrome);   // the arms' clamp on the tilter's post

    // ---- the basket: a bar through the hub out left and right, an arm back; each ending in a holder: a chrome foot
    // the hoop sits on, a tall rubber post outside the hoop, its top bent in over it
    const double reach = snare.r + 0.3;
    const V3 arms[3] = { -1.0 * across, across, -1.0 * toPlayer };
    for (int k = 0; k < 3; ++k)
    {
        const V3 w = arms[k];
        const V3 side = normalised (cross (a, w));
        const double s0 = k < 2 ? 0.8 : 0.5;
        tube (hubC + s0 * w, w, 1.5, 0.24, chrome, 12);                                     // the sleeve
        circle (hubC + (s0 + 1.5) * w, side, a, 0.28, dim, 12);                              // its locking ring
        tube (hubC + (s0 + 1.5) * w, w, reach - s0 - 1.5, 0.13, chrome, 10);                  // the rod
        const V3 p1 = hubC + reach * w;
        box (p1 + 0.15 * w + 0.3 * a, 0.45 * w, 0.32 * side, 0.3 * a, chrome);              // the foot the hoop sits on
        const V3 r0 = p1 + 0.45 * w + 0.6 * a, r1 = r0 + 2.2 * a;
        box (0.5 * (r0 + r1), 0.24 * w, 0.26 * side, 1.1 * a, rubber);                       // the rubber post
        box (r1 - 0.3 * w - 0.18 * a, 0.5 * w, 0.26 * side, 0.18 * a, rubber);              // its top, bent in
    }
    // the basket's T knob, hanging under the right arm (from the front) near the hub
    wing (hubC - 1.6 * across - 0.3 * a, -1.0 * a, across, kWingNut, 0.8);

    for (size_t i = out0; i < out.segments.size(); ++i)   // its screen bounds join the drawing's
    {
        const auto& sg = out.segments[i];
        out.x0 = std::min ({ out.x0, sg.a.x, sg.b.x });
        out.y0 = std::min ({ out.y0, sg.a.y, sg.b.y });
        out.x1 = std::max ({ out.x1, sg.a.x, sg.b.x });
        out.y1 = std::max ({ out.y1, sg.a.y, sg.b.y });
    }
}

void addFloorTomLegs (DrumDrawing& out, const DrumSpec& tom, const Camera& cam, double floorZ, V3 towardSnare, std::vector<std::pair<V3, V3>>* world)
{
    // MOCKUP (Kris, 2027-01-01, his photos of a floor tom, its leg bracket and its legs): three legs, one toward the
    // snare. Each leg a plain rod through the middle of a bracket low on the shell (a cast base, a two-piece clamp on
    // it, a wing bolt out from the shell), straight down along the shell's axis past the bottom hoop, bent out away
    // from the drum, then straight again into a ribbed rubber foot. The rods are one length: on the angled floor tom each reaches the
    // floor at its own extension, the one nearest the snare pulled highest up through its bracket (the drum leans to
    // the snare), its top standing up past the bracket.
    V3 a, u, v;
    basis (tom.axis, a, u, v);
    const V3 Z { 0, 0, 1 };
    const auto out0 = out.segments.size();
    const V3 B = tom.C - tom.d * a;   // the bottom head's centre
    const double bodyR = (tom.r + 0.5) * cam.scale, bodyH = tom.d * cam.scale;
    const V3 Bd = cam.drawn (B);
    auto hidden = [&] (V3 p) {
        const V3 q = cam.drawn (p), toEye = normalised (cam.pos - q);
        // a point within the hoops' margin of the shell (the brackets on it) is hidden only by the shell itself: the
        // margin would hide the brackets' own sides
        const V3 x0 = q - Bd;
        const double h0 = dot (x0, a);
        const double R = length (x0 - h0 * a) < bodyR ? tom.r * cam.scale : bodyR;
        for (int i = 1; i < 240; ++i)
        {
            const V3 x = q + (0.25 * i) * toEye - Bd;
            const double h = dot (x, a);
            if (h < 0.05 || h > bodyH)
                continue;
            if (length (x - h * a) < R)
                return true;
        }
        return false;
    };
    auto seg = [&] (V3 p, V3 q, Rgb c, float w = 1) {
        if (world != nullptr) world->push_back ({ p, q });
        const int n = std::max (1, (int) std::ceil (length (q - p) / 1.0));
        for (int i = 0; i < n; ++i)
        {
            const V3 p0 = p + (q - p) * ((double) i / n), p1 = p + (q - p) * ((double) (i + 1) / n);
            out.segments.push_back ({ cam.project (p0), cam.project (p1), c, w, hidden (0.5 * (p0 + p1)) });
        }
    };
    auto path = [&] (const std::vector<V3>& pts, Rgb c, float w = 1, bool closed = false) {
        for (size_t i = 0; i + 1 < pts.size(); ++i)
            seg (pts[i], pts[i + 1], c, w);
        if (closed && pts.size() > 2)
            seg (pts.back(), pts.front(), c, w);
    };
    auto circle = [&] (V3 c, V3 e1, V3 e2, double rr, Rgb col2, int n = 16) {
        std::vector<V3> pts;
        for (int i = 0; i <= n; ++i)
        {
            const double t = 2 * kPi * i / n;
            pts.push_back (c + rr * std::cos (t) * e1 + rr * std::sin (t) * e2);
        }
        path (pts, col2);
    };
    auto perp = [&] (V3 ax) { return normalised (cross (ax, std::abs (ax.z) > 0.9 ? V3 { 1, 0, 0 } : Z)); };
    // a rod along a polyline: two side lines (toward the camera's left and right of it), rings at its joints
    auto rod = [&] (const std::vector<V3>& pts, double rr, Rgb c) {
        for (size_t i = 0; i + 1 < pts.size(); ++i)
        {
            const V3 dir = normalised (pts[i + 1] - pts[i]);
            const V3 side = normalised (cross (dir, normalised (cam.pos - cam.drawn (0.5 * (pts[i] + pts[i + 1])))));
            seg (pts[i] + rr * side, pts[i + 1] + rr * side, c);
            seg (pts[i] - rr * side, pts[i + 1] - rr * side, c * 0.7);
        }
    };
    auto tube = [&] (V3 c0, V3 ax, double len, double rr, Rgb c, int n = 16) {
        const V3 e1 = perp (ax), e2 = cross (ax, e1);
        circle (c0, e1, e2, rr, c * 0.85, n);
        circle (c0 + len * ax, e1, e2, rr, c * 0.85, n);
        for (int k = 0; k < 4; ++k)
        {
            const double t = 2 * kPi * (k + 0.5) / 4;
            const V3 e = rr * (std::cos (t) * e1 + std::sin (t) * e2);
            seg (c0 + e, c0 + len * ax + e, k % 2 == 0 ? c : c * 0.75);
        }
    };
    auto box = [&] (V3 c, V3 e1, V3 e2, V3 e3, Rgb col2) {
        std::vector<V3> lo, hi;
        for (const auto& sgn : { std::pair<double, double> { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } })
        {
            lo.push_back (c + sgn.first * e1 + sgn.second * e2 - e3);
            hi.push_back (c + sgn.first * e1 + sgn.second * e2 + e3);
        }
        path (lo, col2, 1, true);
        path (hi, col2, 1, true);
        for (int k = 0; k < 4; ++k)
            seg (lo[(size_t) k], hi[(size_t) k], col2 * 0.8);
    };
    const Rgb chrome = kChrome, dim = kChromeD, rubber = kRubber * 0.85;

    // the photo (a 16 x 16"): the brackets just above the bottom lugs (0.7 of the depth down); the leg through the
    // bracket's middle. The legs (Kris's photo of three, 2027-01-01, measured on it, 10.5 mm rods): 13.3" straight
    // from the tip to the bend, then out 47 degrees for 3.9" (2.85" out, 2.66" down), back parallel for 0.75" into a
    // ribbed rubber foot 1.8" long, 1" across at the top and 1.75" at the floor. One length: each leg reaches the
    // floor at its own extension, the rest standing up out of the bracket's top
    const double bracketDown = std::min (0.7 * tom.d, tom.d - 4.8), off = 0.7, rodR = 0.21;   // Kris: lower, just over the bottom lugs; the leg through the bracket's middle
    const double upLen = 13.3, bendOut = 2.85, bendDown = 2.66, toeLen = 0.75, footLen = 1.8, footR0 = 0.5, footR1 = 0.875;
    const V3 snareDir = normalised (towardSnare - dot (towardSnare, a) * a);
    const V3 side0 = normalised (cross (a, snareDir));
    struct Leg { V3 n, P; double L; };
    Leg legs[3];
    for (int k = 0; k < 3; ++k)
    {
        const double t = 2 * kPi * k / 3;   // leg 0 toward the snare
        const V3 n = std::cos (t) * snareDir + std::sin (t) * side0;
        const V3 P = tom.C - bracketDown * a + (tom.r + off) * n;   // the leg's line at the bracket's middle
        // its foot's bottom on the floor: P - L a + bendOut n - (bendDown + toeLen + footLen) a, at floorZ
        const double L = (P.z + bendOut * n.z - floorZ) / std::max (a.z, 0.2) - (bendDown + toeLen + footLen);
        legs[k] = { n, P, L };
    }
    const double bracketH = 1.8;
    for (const auto& lg : legs)
    {
        const V3 n = lg.n, P = lg.P, sd = normalised (cross (a, n));
        // the bracket (Kris's photos, 2027-01-01, a cast leg bracket; no gasket; "the rectangle shape is wider at the top and
        // overall the bracket is shorter and segmented into two pieces"; "the legs go through the center of these
        // brackets"): a cast base on the shell, wider at its upper end; on it the clamp in two pieces, split across; the
        // leg's bore through the middle, between the base and the clamp, along the shell's axis (the V in the base under
        // it); a wing bolt standing out from the shell, in its own colour (Kris: the wing nuts contrasted, not a mess); a
        // small catch on the lower piece
        const V3 onShell = tom.C - bracketDown * a + tom.r * n;
        const double halfL = 0.5 * bracketH, wBot = 1.4, wTop = 1.8;
        auto width = [&] (double t) { return wBot + (wTop - wBot) * (t + halfL) / (2 * halfL); };
        // one ring of a piece, from a0 to a1 along the axis, at height h out from the shell, its outline inset by in (its
        // ends inset only where they are the bracket's ends, not the split), its corners rounded (radius rc)
        auto ring = [&] (double a0, double a1, double h, double in, double rc) {
            const double t0 = a0 + (a0 <= -halfL + 1e-9 ? in : 0.0), t1 = a1 - (a1 >= halfL - 1e-9 ? in : 0.0);
            const V3 c[4] = { onShell + h * n + t0 * a - (0.5 * width (t0) - in) * sd, onShell + h * n + t1 * a - (0.5 * width (t1) - in) * sd,
                              onShell + h * n + t1 * a + (0.5 * width (t1) - in) * sd, onShell + h * n + t0 * a + (0.5 * width (t0) - in) * sd };
            std::vector<V3> pts;
            for (int q = 0; q < 4; ++q)
            {
                const V3 pv = c[(q + 3) % 4], cq = c[q], nx = c[(q + 1) % 4];
                const V3 pin = cq + rc * normalised (pv - cq), pout = cq + rc * normalised (nx - cq);
                for (int m = 0; m <= 4; ++m)
                {
                    const double u = m / 4.0;
                    pts.push_back ((1 - u) * (1 - u) * pin + 2 * u * (1 - u) * cq + u * u * pout);
                }
            }
            return pts;   // 20 points, each corner's middle at 2, 7, 12, 17
        };
        // a tier: straight sides from (h0, in0) to (h1, in1); with round set, its top edge filleted over the last rf
        auto tier = [&] (double a0, double a1, double h0, double h1, double in0, double in1, double rc, Rgb c, double rf = 0) {
            std::vector<std::vector<V3>> rings;
            rings.push_back (ring (a0, a1, h0, in0, rc));
            rings.push_back (ring (a0, a1, h1 - rf, in1, rc));
            for (int m = 1; m <= 3 && rf > 0; ++m)
            {
                const double th = 0.5 * kPi * m / 3;
                rings.push_back (ring (a0, a1, h1 - rf + rf * std::sin (th), in1 + rf * (1 - std::cos (th)), std::max (0.05, rc - rf * (1 - std::cos (th)))));
            }
            for (size_t r = 0; r < rings.size(); ++r)
                path (rings[r], c * (r == 0 ? 0.8f : (r + 1 == rings.size() ? 1.0f : 0.9f)), 1, true);
            for (const int q : { 2, 7, 12, 17 })
            {
                std::vector<V3> ln;
                for (const auto& rg : rings)
                    ln.push_back (rg[(size_t) q]);
                path (ln, c * 0.85);
            }
        };
        const double seam = off, split = halfL - 1.0, gap = 0.06;           // the clamp's upper piece 1" long
        tier (-halfL, halfL, 0.0, 0.2, 0.0, 0.05, 0.16, chrome, 0.04);       // the base's flange
        tier (-halfL, halfL, 0.2, seam, 0.1, 0.16, 0.12, chrome, 0.05);      // the base
        for (const auto& pc : { std::pair<double, double> { split + 0.5 * gap, halfL }, { -halfL, split - 0.5 * gap } })
            tier (pc.first, pc.second, seam, seam + 0.55, 0.16, 0.2, 0.1, chrome, 0.1);   // the clamp, its top rounded
        for (const double e : { -1.0, 1.0 })
        {
            // the bore at each end, round the leg, and the V in the base under it
            const V3 bc = P + (halfL * e) * a;
            circle (bc, sd, n, 0.3, dim, 14);
            path ({ bc - 0.3 * n - 0.22 * sd, bc - 0.5 * n, bc - 0.3 * n + 0.22 * sd }, dim);
        }
        {
            // the wing bolt, out from the shell, on the upper piece: its stem, then the wing (flat along the bore)
            const V3 b0 = onShell + (seam + 0.55) * n + (split + 0.42) * a + 0.12 * sd;
            const Rgb wing = kWingNut;
            tube (b0, n, 0.36, 0.15, wing, 10);
            const V3 w0 = b0 + 0.36 * n;
            for (const double t : { -0.06, 0.06 })
                path ({ w0 - 0.14 * a + t * sd, w0 - 0.46 * a + 0.2 * n + t * sd, w0 - 0.42 * a + 0.4 * n + t * sd,
                        w0 - 0.1 * a + 0.3 * n + t * sd, w0 + 0.1 * a + 0.3 * n + t * sd, w0 + 0.42 * a + 0.4 * n + t * sd,
                        w0 + 0.46 * a + 0.2 * n + t * sd, w0 + 0.14 * a + t * sd }, wing, 1, true);
            circle (w0 + 0.14 * n, a, sd, 0.13, wing * 0.8, 10);
        }
        box (onShell + (seam + 0.62) * n + (-halfL + 0.3) * a + 0.36 * sd, 0.07 * a, 0.07 * sd, 0.1 * n, chrome);   // the catch
        // the rod: one length, its top past the bracket by what the leg has left over (never below the bracket's top)
        const V3 top = P + std::max (0.5 * bracketH + 0.3, upLen - lg.L) * a;
        const V3 k1 = P - lg.L * a;                                                      // the bend
        const V3 k2 = k1 + bendOut * n - bendDown * a;
        const V3 toe = k2 - toeLen * a;
        // the bends rounded (0.45" each way)
        std::vector<V3> pts { top };
        for (const auto& kc : { std::array<V3, 3> { top, k1, k2 }, std::array<V3, 3> { k1, k2, toe } })
        {
            const V3 din = normalised (kc[1] - kc[0]), dout = normalised (kc[2] - kc[1]);
            const V3 p0 = kc[1] - 0.45 * din, p2 = kc[1] + 0.45 * dout;
            for (int m = 0; m <= 4; ++m)
            {
                const double u = m / 4.0;
                pts.push_back ((1 - u) * (1 - u) * p0 + 2 * u * (1 - u) * kc[1] + u * u * p2);
            }
        }
        pts.push_back (toe);
        rod (pts, rodR, chrome);
        {
            // its end: a short taper to the tip
            const V3 e1 = perp (a), e2 = cross (a, e1);
            circle (top, e1, e2, rodR, chrome, 10);
            for (int q = 0; q < 4; ++q)
            {
                const double t = 2 * kPi * (q + 0.5) / 4;
                seg (top + rodR * (std::cos (t) * e1 + std::sin (t) * e2), top + 0.35 * a, chrome * 0.85);
            }
        }
        // the ribbed rubber foot, flaring to the floor
        const V3 e1 = perp (a), e2 = cross (a, e1);
        const auto footR = [&] (double f) { return footR0 + (footR1 - footR0) * f; };   // f: 0 at its top, 1 at the floor
        circle (toe, e1, e2, footR0, rubber, 14);
        circle (toe - footLen * a, e1, e2, footR1, rubber, 16);
        for (const double f : { 0.45, 0.6, 0.75, 0.9 })   // the ribs, on its lower half
            circle (toe - f * footLen * a, e1, e2, footR (f) + 0.04, rubber * 0.85, 14);
        for (int q = 0; q < 4; ++q)
        {
            const double t = 2 * kPi * (q + 0.5) / 4;
            const V3 e = std::cos (t) * e1 + std::sin (t) * e2;
            seg (toe + footR0 * e, toe - footLen * a + footR1 * e, rubber);
        }
    }

    for (size_t i = out0; i < out.segments.size(); ++i)
    {
        const auto& sg = out.segments[i];
        out.x0 = std::min ({ out.x0, sg.a.x, sg.b.x });
        out.y0 = std::min ({ out.y0, sg.a.y, sg.b.y });
        out.x1 = std::max ({ out.x1, sg.a.x, sg.b.x });
        out.y1 = std::max ({ out.y1, sg.a.y, sg.b.y });
    }
}

void addGongStand (DrumDrawing& out, const DrumSpec& gong, const Camera& cam, double floorZ, std::vector<std::pair<V3, V3>>* world)
{
    // MOCKUP (Kris, 2027-01-01, TAMA's gong bass stand, his photo): the drum hangs between two posts on a pivot through
    // its sides (so it tilts); each post a lower tube from a cast foot, a height clamp with its T screw, a thinner upper
    // tube, an elbow into the mount on the shell with its T knob; the two feet on casters (one at each end), joined by
    // two cross tubes clamped to them.
    V3 a, u, v;
    basis (gong.axis, a, u, v);
    const V3 Z { 0, 0, 1 };
    const auto out0 = out.segments.size();
    const V3 B = gong.C - gong.d * a;
    const double bodyR = (gong.r + 0.5) * cam.scale, bodyH = gong.d * cam.scale;
    const V3 Bd = cam.drawn (B);
    auto hidden = [&] (V3 p) {
        const V3 q = cam.drawn (p), toEye = normalised (cam.pos - q);
        // a point within the hoops' margin of the shell (the brackets on it) is hidden only by the shell itself: the
        // margin would hide the brackets' own sides
        const V3 x0 = q - Bd;
        const double h0 = dot (x0, a);
        const double R = length (x0 - h0 * a) < bodyR ? gong.r * cam.scale : bodyR;
        for (int i = 1; i < 240; ++i)
        {
            const V3 x = q + (0.25 * i) * toEye - Bd;
            const double h = dot (x, a);
            if (h < 0.05 || h > bodyH)
                continue;
            if (length (x - h * a) < R)
                return true;
        }
        return false;
    };
    auto seg = [&] (V3 p, V3 q, Rgb c, float w = 1) {
        if (world != nullptr) world->push_back ({ p, q });
        const int n = std::max (1, (int) std::ceil (length (q - p) / 1.0));
        for (int i = 0; i < n; ++i)
        {
            const V3 p0 = p + (q - p) * ((double) i / n), p1 = p + (q - p) * ((double) (i + 1) / n);
            out.segments.push_back ({ cam.project (p0), cam.project (p1), c, w, hidden (0.5 * (p0 + p1)) });
        }
    };
    auto path = [&] (const std::vector<V3>& pts, Rgb c, float w = 1, bool closed = false) {
        for (size_t i = 0; i + 1 < pts.size(); ++i)
            seg (pts[i], pts[i + 1], c, w);
        if (closed && pts.size() > 2)
            seg (pts.back(), pts.front(), c, w);
    };
    auto circle = [&] (V3 c, V3 e1, V3 e2, double rr, Rgb col2, int n = 16) {
        std::vector<V3> pts;
        for (int i = 0; i <= n; ++i)
        {
            const double t = 2 * kPi * i / n;
            pts.push_back (c + rr * std::cos (t) * e1 + rr * std::sin (t) * e2);
        }
        path (pts, col2);
    };
    auto perp = [&] (V3 ax) { return normalised (cross (ax, std::abs (ax.z) > 0.9 ? V3 { 1, 0, 0 } : Z)); };
    auto tube = [&] (V3 c0, V3 ax, double len, double rr, Rgb c, int n = 16) {
        const V3 e1 = perp (ax), e2 = cross (ax, e1);
        circle (c0, e1, e2, rr, c * 0.85, n);
        circle (c0 + len * ax, e1, e2, rr, c * 0.85, n);
        for (int k = 0; k < 4; ++k)
        {
            const double t = 2 * kPi * (k + 0.5) / 4;
            const V3 e = rr * (std::cos (t) * e1 + std::sin (t) * e2);
            seg (c0 + e, c0 + len * ax + e, k % 2 == 0 ? c : c * 0.75);
        }
    };
    auto box = [&] (V3 c, V3 e1, V3 e2, V3 e3, Rgb col2) {
        std::vector<V3> lo, hi;
        for (const auto& sgn : { std::pair<double, double> { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } })
        {
            lo.push_back (c + sgn.first * e1 + sgn.second * e2 - e3);
            hi.push_back (c + sgn.first * e1 + sgn.second * e2 + e3);
        }
        path (lo, col2, 1, true);
        path (hi, col2, 1, true);
        for (int k = 0; k < 4; ++k)
            seg (lo[(size_t) k], hi[(size_t) k], col2 * 0.8);
    };
    // a T screw: a stem out along dir, a bar across its end
    auto tscrew = [&] (V3 p0, V3 dir, V3 across, Rgb c, double len = 0.7) {
        tube (p0, dir, len, 0.09, c, 8);
        const V3 e = p0 + len * dir, w = normalised (across);
        tube (e - 0.45 * w, w, 0.9, 0.11, c, 8);
    };
    const Rgb chrome = kChrome, dim = kChromeD, rubber = kRubber * 0.85;

    // the pivot: horizontal, across the drum's tilt, through the shell about a third of its depth down (the photo)
    const V3 p = std::abs (a.z) > 0.99 ? V3 { 1, 0, 0 } : normalised (cross (a, Z));
    const V3 q = normalised (cross (Z, p));          // along the feet
    const V3 Mc = gong.C - 0.33 * gong.d * a;
    const double postOut = gong.r + 2.2;              // the posts 2.2" out from the shell
    const double footLen = 14.0, castH = 1.5, footTop = floorZ + 0.35 + castH;   // the feet on the floor, on rubber pads (no casters: Kris)
    for (const double sgn : { -1.0, 1.0 })
    {
        const V3 side = sgn * p;
        const V3 S = Mc + gong.r * side;              // the mount on the shell
        const V3 T = Mc + postOut * side;             // the post's top, level with the pivot
        const V3 F { T.x, T.y, floorZ };              // its foot, under it
        // the mount: a plate on the shell, the pivot's stub out to the elbow, the T knob beyond it
        box (S + 0.15 * side, 0.15 * side, 0.9 * q, 1.1 * Z, chrome);
        tube (S + 0.3 * side, side, postOut - gong.r - 0.3, 0.32, chrome, 14);
        box (T, 0.6 * side, 0.6 * q, 0.75 * Z, chrome);                        // the elbow block
        tscrew (T + 0.6 * side, side, q, kWingNut, 0.8);                         // the tilt's T knob
        // the post: lower tube, memory lock, height clamp with its T screw, upper tube to the elbow
        const double hc = footTop + 0.45 * (T.z - 0.75 - footTop);
        tube (V3 { F.x, F.y, footTop }, Z, hc - footTop, 0.6, chrome, 16);
        tube (V3 { F.x, F.y, hc }, Z, 0.35, 0.74, dim, 14);
        tube (V3 { F.x, F.y, hc + 0.35 }, Z, 1.4, 0.78, chrome, 16);
        tscrew (V3 { F.x, F.y, hc + 1.05 } + 0.78 * q, q, Z, kWingNut, 0.7);
        tube (V3 { F.x, F.y, hc + 1.75 }, Z, std::max (0.5, T.z - 0.75 - (hc + 1.75)), 0.42, chrome, 14);
        // the cast foot: a long low block along q, a boss round the post, a caster at each end
        box (V3 { F.x, F.y, footTop - 0.5 * castH }, 0.5 * footLen * q, 0.8 * side, 0.5 * castH * Z, dim);
        tube (V3 { F.x, F.y, footTop - castH }, Z, castH + 0.9, 0.95, dim, 16);
        for (const double e : { -1.0, 1.0 })   // a rubber pad under each end
            box (V3 { F.x, F.y, floorZ + 0.175 } + (0.5 * footLen - 1.2) * e * q, 1.1 * q, 0.9 * side, 0.175 * Z, rubber);
    }
    // the two cross tubes between the feet, clamped to them (a T screw at each)
    const V3 FL = V3 { Mc.x, Mc.y, 0 } - postOut * p, FR = V3 { Mc.x, Mc.y, 0 } + postOut * p;
    for (const double e : { -1.0, 1.0 })
    {
        const V3 p0 = V3 { FL.x, FL.y, footTop - 0.6 } + 3.4 * e * q + 0.9 * p;
        const V3 p1 = V3 { FR.x, FR.y, footTop - 0.6 } + 3.4 * e * q - 0.9 * p;
        tube (p0, normalised (p1 - p0), length (p1 - p0), 0.45, chrome, 14);
        for (const V3& c : { p0, p1 })
            tscrew (c + 0.5 * Z, Z, q, kWingNut, 0.6);
    }

    for (size_t i = out0; i < out.segments.size(); ++i)
    {
        const auto& sg = out.segments[i];
        out.x0 = std::min ({ out.x0, sg.a.x, sg.b.x });
        out.y0 = std::min ({ out.y0, sg.a.y, sg.b.y });
        out.x1 = std::max ({ out.x1, sg.a.x, sg.b.x });
        out.y1 = std::max ({ out.y1, sg.a.y, sg.b.y });
    }
}

void addOctobanStand (DrumDrawing& out, const std::vector<DrumSpec>& tubes, const Camera& cam, double floorZ,
                      std::vector<std::pair<V3, V3>>* world)
{
    // MOCKUP (Kris, 2027-01-01, TAMA's octoban stand, his photos: "one stand for all four"): a double-braced tripod, a
    // lower tube with its height clamp and wing bolt, a thinner upper tube up to a round tilter; from it a rod along the
    // octobans' axis up the gap between the four shells to the holder in their middle, a little under the heads, a short
    // arm from the holder to a bracket on each shell.
    if (tubes.size() != 4)
        return;
    const V3 Z { 0, 0, 1 };
    const V3 a = normalised (tubes[0].axis);
    const auto out0 = out.segments.size();
    struct Body { V3 Bd, ax; double R, H; };
    std::vector<Body> bodies;
    for (const auto& t : tubes)
        bodies.push_back ({ cam.drawn (t.C - t.d * a), a, (t.r + 0.4) * cam.scale, t.d * cam.scale });
    auto hidden = [&] (V3 p) {
        const V3 q = cam.drawn (p), toEye = normalised (cam.pos - q);
        for (int i = 1; i < 320; ++i)
        {
            const V3 x0 = q + (0.25 * i) * toEye;
            for (const auto& b : bodies)
            {
                const V3 x = x0 - b.Bd;
                const double h = dot (x, b.ax);
                if (h < 0.05 || h > b.H)
                    continue;
                if (length (x - h * b.ax) < b.R)
                    return true;
            }
        }
        return false;
    };
    auto seg = [&] (V3 p, V3 q, Rgb c, float w = 1) {
        if (world != nullptr) world->push_back ({ p, q });
        const int n = std::max (1, (int) std::ceil (length (q - p) / 1.0));
        for (int i = 0; i < n; ++i)
        {
            const V3 p0 = p + (q - p) * ((double) i / n), p1 = p + (q - p) * ((double) (i + 1) / n);
            out.segments.push_back ({ cam.project (p0), cam.project (p1), c, w, hidden (0.5 * (p0 + p1)) });
        }
    };
    auto path = [&] (const std::vector<V3>& pts, Rgb c, float w = 1, bool closed = false) {
        for (size_t i = 0; i + 1 < pts.size(); ++i)
            seg (pts[i], pts[i + 1], c, w);
        if (closed && pts.size() > 2)
            seg (pts.back(), pts.front(), c, w);
    };
    auto circle = [&] (V3 c, V3 e1, V3 e2, double rr, Rgb col2, int n = 16) {
        std::vector<V3> pts;
        for (int i = 0; i <= n; ++i)
        {
            const double t = 2 * kPi * i / n;
            pts.push_back (c + rr * std::cos (t) * e1 + rr * std::sin (t) * e2);
        }
        path (pts, col2);
    };
    auto perp = [&] (V3 ax) { return normalised (cross (ax, std::abs (ax.z) > 0.9 ? V3 { 1, 0, 0 } : Z)); };
    auto tube = [&] (V3 c0, V3 ax, double len, double rr, Rgb c, int n = 16) {
        const V3 e1 = perp (ax), e2 = cross (ax, e1);
        circle (c0, e1, e2, rr, c * 0.85, n);
        circle (c0 + len * ax, e1, e2, rr, c * 0.85, n);
        for (int k = 0; k < 4; ++k)
        {
            const double t = 2 * kPi * (k + 0.5) / 4;
            const V3 e = rr * (std::cos (t) * e1 + std::sin (t) * e2);
            seg (c0 + e, c0 + len * ax + e, k % 2 == 0 ? c : c * 0.75);
        }
    };
    auto bar = [&] (V3 p, V3 q, V3 side, double wd, double th, Rgb c) {
        const V3 dir = normalised (q - p), s2 = normalised (side), n = normalised (cross (dir, s2));
        const V3 w2 = 0.5 * wd * s2, t2 = 0.5 * th * n;
        path ({ p - w2 + t2, q - w2 + t2, q + w2 + t2, p + w2 + t2 }, c, 1, true);
        seg (p - w2 - t2, q - w2 - t2, c * 0.7);
        seg (p + w2 - t2, q + w2 - t2, c * 0.7);
    };
    auto box = [&] (V3 c, V3 e1, V3 e2, V3 e3, Rgb col2) {
        std::vector<V3> lo, hi;
        for (const auto& sgn : { std::pair<double, double> { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } })
        {
            lo.push_back (c + sgn.first * e1 + sgn.second * e2 - e3);
            hi.push_back (c + sgn.first * e1 + sgn.second * e2 + e3);
        }
        path (lo, col2, 1, true);
        path (hi, col2, 1, true);
        for (int k = 0; k < 4; ++k)
            seg (lo[(size_t) k], hi[(size_t) k], col2 * 0.8);
    };
    auto wing = [&] (V3 p, V3 dir, V3 across, Rgb c, double len = 0.7) {
        tube (p, dir, len, 0.1, c, 10);
        const V3 e = p + len * dir, w = normalised (across);
        path ({ e - 0.15 * w, e - 0.55 * w + 0.3 * dir, e + 0.55 * w + 0.3 * dir, e + 0.15 * w }, c, 1, true);
    };
    const Rgb chrome = kChrome, dim = kChromeD, rubber = kRubber * 0.85;

    // the holder: in the middle of the four, 4.5" under the heads (the photos: a little under the top lugs)
    V3 G {};
    double dMax = 0;
    for (const auto& t : tubes) { G = G + 0.25 * t.C; dMax = std::max (dMax, t.d); }
    const V3 H = G - 4.5 * a;
    const V3 e1 = perp (a), e2 = cross (a, e1);
    box (H, 0.55 * e1, 0.55 * e2, 1.3 * a, chrome);
    for (const auto& t : tubes)
    {
        // the arm out to the shell, and its bracket on the shell
        const V3 onAxis = t.C - 4.5 * a;
        const V3 toT = normalised (onAxis - H);
        const V3 S = onAxis - t.r * toT;                         // the shell's point facing the middle
        tube (H + 0.55 * toT, toT, std::max (0.05, length (S - H) - 0.55 - 0.3), 0.18, chrome, 10);
        box (S - 0.15 * toT, 0.15 * toT, 0.45 * normalised (cross (a, toT)), 0.8 * a, chrome);
    }
    // Kris: "Tilting would be done from the legs only the stand goes up between the octobans and is straight"; "The stand
    // legs would be exactly as they are shown in the photos. The legs sit under the octobans center": the tripod as the
    // photos (the collar about 10.5" up, long double-braced legs curving down to rubber feet about 13" out, the braces
    // from a low collar a few inches lower), centred under the octobans' middle; the column one straight tube from its
    // collar up between the octobans to the holder (the octobans keep their angle)
    double dAvg = 0;
    for (const auto& t : tubes) dAvg += 0.25 * t.d;
    const V3 Cm = G - 0.5 * dAvg * a;                                                  // the octobans' middle
    const V3 F0 { Cm.x, Cm.y, floorZ };
    const double collarH = 10.5;
    const V3 Hb = F0 + V3 { 0, 0, collarH };                                           // the base's top collar
    const V3 Hl = H - 1.3 * a;                                                         // the holder's lower end
    const V3 u = normalised (Hl - Hb);                                                 // the column, straight
    const double colLen = length (Hl - Hb);
    const double clampAt = std::max (2.5, 0.42 * colLen);
    tube (Hb, u, clampAt, 0.7, chrome);                                                  // the lower tube
    tube (Hb + clampAt * u, u, 0.35, 0.84, dim);                                         // the memory lock
    tube (Hb + (clampAt + 0.35) * u, u, 1.6, 0.82, chrome);                              // the height clamp
    const V3 across = std::abs (u.z) > 0.99 ? V3 { 1, 0, 0 } : normalised (cross (u, Z));
    wing (Hb + (clampAt + 1.15) * u + 0.82 * across, across, u, kWingNut, 0.9);
    tube (Hb + (clampAt + 1.95) * u, u, std::max (0.5, colLen - clampAt - 1.95), 0.52, chrome);   // the upper tube
    // the base: its collars on the column, the legs to the floor round the point under the octobans' middle
    const V3 lowC = Hb - 7.0 * u;                                                        // the low collar, 3.5" up
    tube (Hb - 1.3 * u, u, 1.3, 0.82, chrome);                                           // the top collar
    tube (lowC - 0.5 * u, u, 1.0, 0.74, chrome);
    tube (lowC + 0.5 * u, u, 7.0 - 1.3 - 0.5, 0.62, chrome);                             // the tube between them
    const double spread = 13.0, footZ = floorZ + 0.9;
    const V3 hx = normalised (V3 { -a.x, -a.y, 0 } + V3 { 1e-9, 0, 0 });                 // one leg away from the octobans' lean
    const V3 hy = normalised (cross (Z, hx));
    for (const double deg : { 0.0, 120.0, 240.0 })
    {
        const double t = deg * kPi / 180.0;
        const V3 dir = std::cos (t) * hx + std::sin (t) * hy;                            // level, from under the collar
        const V3 side = normalised (cross (Z, dir));
        const V3 dirC = normalised (dir - dot (dir, u) * u);                             // across the column toward it
        const V3 up0 = Hb - 0.7 * u + 0.82 * dirC;
        const V3 bend = F0 + V3 { 0, 0, 3.2 } + (0.82 * spread) * dir;                   // the leg curves down here
        const V3 foot = F0 + V3 { 0, 0, footZ - floorZ } + spread * dir;
        const V3 mid = up0 + 0.5 * (bend - up0);
        bar (up0, bend - 0.05 * (bend - up0), side, 0.24, 0.55, chrome);
        bar (bend - 0.05 * (bend - up0), bend + 0.45 * (foot - bend) + V3 { 0, 0, 0.35 }, side, 0.24, 0.55, chrome);
        bar (bend + 0.45 * (foot - bend) + V3 { 0, 0, 0.35 }, foot, side, 0.24, 0.55, chrome);
        const V3 lo0 = lowC + 0.74 * dirC;
        bar (lo0, mid, side, 0.24, 0.45, dim);                                            // the brace
        for (const V3& q : { up0, lo0, mid })
            circle (q, side, normalised (cross (side, dir)), 0.14, dim, 8);
        const V3 f0 = V3 { foot.x, foot.y, floorZ } - 1.0 * dir, f1 = f0 + 2.4 * dir;
        const V3 t0 = f0 + V3 { 0, 0, 1.6 } + 0.2 * dir, t1 = f1 + V3 { 0, 0, 0.6 } - 0.2 * dir;
        path ({ f0 - 0.72 * side, f1 - 0.72 * side, f1 + 0.72 * side, f0 + 0.72 * side }, rubber, 1, true);
        path ({ t0 - 0.55 * side, t1 - 0.55 * side, t1 + 0.55 * side, t0 + 0.55 * side }, rubber, 1, true);
        for (const double sd : { -1.0, 1.0 })
        {
            seg (f0 + sd * 0.72 * side, t0 + sd * 0.55 * side, rubber);
            seg (f1 + sd * 0.72 * side, t1 + sd * 0.55 * side, rubber);
        }
    }

    for (size_t i = out0; i < out.segments.size(); ++i)
    {
        const auto& sg = out.segments[i];
        out.x0 = std::min ({ out.x0, sg.a.x, sg.b.x });
        out.y0 = std::min ({ out.y0, sg.a.y, sg.b.y });
        out.x1 = std::max ({ out.x1, sg.a.x, sg.b.x });
        out.y1 = std::max ({ out.y1, sg.a.y, sg.b.y });
    }
}

void addBoomStand (std::vector<Segment>& out, const Camera& cam, V3 C, V3 axis, V3 toCymbal, double floorZ,
                   std::vector<std::pair<V3, V3>>* world)
{
    // One stand for every cymbal (Kris, 2027-01-01: "one boom stand that can be used for all cymbals. Height tilt etc
    // for that stand can be changed according to where the cymbal needs to be positioned"): the photos' stand, measured
    // (the rods 10.5 mm as the floor toms' legs, the boom too: Kris), with its adjustments set to reach the cymbal:
    //  - the boom (a 21" rod through its clamp): out 4 .. 17" to the cymbal's tilter (12" if it can), the rest behind
    //    to its weighted end; tilted -30 .. 65 degrees (30 if it can)
    //  - the column: the lower tube 19.2" from the braces' collar to its height clamp, the middle section out of it
    //    2 .. 24", the upper section out of that 1 .. 24" to the main pivot
    //  - the legs: spread 12.5 .. 15.5" (wider the taller it stands), their collar sliding down the lower tube as they
    //    open (measured below)
    const V3 Z { 0, 0, 1 };
    const V3 a = normalised (axis);
    V3 h { toCymbal.x, toCymbal.y, 0 };
    h = length (h) > 1e-6 ? normalised (h) : V3 { 0, -1, 0 };
    const Rgb chrome = kChrome, dim = kChromeD, rubber = kRubber * 0.85;
    auto seg = [&] (V3 p, V3 q, Rgb c, float w = 1) {
        if (world != nullptr) world->push_back ({ p, q });
        out.push_back ({ cam.project (p), cam.project (q), c, w, false });
    };
    auto path = [&] (const std::vector<V3>& pts, Rgb c, float w = 1, bool closed = false) {
        for (size_t i = 0; i + 1 < pts.size(); ++i)
            seg (pts[i], pts[i + 1], c, w);
        if (closed && pts.size() > 2)
            seg (pts.back(), pts.front(), c, w);
    };
    auto circle = [&] (V3 c, V3 e1, V3 e2, double rr, Rgb col, int n = 16) {
        std::vector<V3> pts;
        for (int i = 0; i <= n; ++i)
        {
            const double t = 2 * kPi * i / n;
            pts.push_back (c + rr * std::cos (t) * e1 + rr * std::sin (t) * e2);
        }
        path (pts, col);
    };
    auto perp = [&] (V3 ax) { return normalised (cross (ax, std::abs (ax.z) > 0.9 ? V3 { 1, 0, 0 } : Z)); };
    auto tube = [&] (V3 c0, V3 ax, double len, double rr, Rgb c, int n = 16) {
        const V3 e1 = perp (ax), e2 = cross (ax, e1);
        circle (c0, e1, e2, rr, c * 0.85, n);
        circle (c0 + len * ax, e1, e2, rr, c * 0.85, n);
        for (int k = 0; k < 4; ++k)
        {
            const double t = 2 * kPi * (k + 0.5) / 4;
            const V3 e = rr * (std::cos (t) * e1 + std::sin (t) * e2);
            seg (c0 + e, c0 + len * ax + e, k % 2 == 0 ? c : c * 0.75);
        }
    };
    // a rod along a polyline: its two sides as the camera sees them (the floor toms' legs' way)
    auto rod = [&] (const std::vector<V3>& pts, double rr, Rgb c) {
        for (size_t i = 0; i + 1 < pts.size(); ++i)
        {
            const V3 dir = normalised (pts[i + 1] - pts[i]);
            V3 side = cross (dir, cam.f);
            side = length (side) > 1e-6 ? normalised (side) : perp (dir);
            seg (pts[i] + rr * side, pts[i + 1] + rr * side, c);
            seg (pts[i] - rr * side, pts[i + 1] - rr * side, c * 0.7);
        }
    };
    // a wing bolt: a stem out along dir from p, a flat wing across its end
    auto wing = [&] (V3 p, V3 dir, V3 across, double len = 0.7) {
        tube (p, dir, len, 0.1, kWingNut, 10);
        const V3 e = p + len * dir, w = normalised (across);
        path ({ e - 0.15 * w, e - 0.55 * w + 0.3 * dir, e + 0.55 * w + 0.3 * dir, e + 0.15 * w }, kWingNut, 1, true);
    };
    // Kris's markup (2027-01-01): the cymbal's rod rises from a round pivot at the boom's end (it tilts there; no
    // curved piece); the boom passes through the main pivot on the column's top, a larger round one that sets most of
    // the angle, and slides through it in and out; the column's two upper sections each draw out up to 2 ft, the lower
    // tube thickest, each section above thinner; the legs fold in and out together on their collar, the stand rising
    // as they close
    const V3 T = C - 3.2 * a;                                                   // the cymbal's pivot, at the boom's end
    const double tz = T.z - floorZ;
    const double colR[3] = { 0.62, 0.5, 0.4 };                                   // the lower, middle and upper tubes
    const double pivR = 1.0, midMax = 24.0, upMax = 24.0;
    // the legs (measured below) at a spread for the stand's height: their collar fixed on the lower tube, 8.4" above its
    // foot, so the tube stands higher as they close
    const double estTop = tz - 12.0 * 0.5 - pivR;
    const double spread = std::clamp (13.3 + 0.1 * (estTop - 40.0), 12.5, 15.5), kr = spread / 13.3;
    const double collar = 7.0 + std::sqrt (std::max (1.0, 7.1 * 7.1 - (kr * 5.3) * (kr * 5.3)));
    const double brace = collar - 8.4, z1 = brace + 19.2;                        // the lower tube's foot (the braces' collar), its clamp
    const double hMin = z1 + 1.65 + 2.0 + 1.65 + 1.0 + pivR, hMax = z1 + 1.65 + midMax + 1.65 + upMax + pivR;
    double ext = 12.0, tilt = 30.0 * kPi / 180.0;
    {
        const double want = std::clamp (tz - ext * std::sin (tilt), hMin, hMax);   // the main pivot's height at 30 degrees, in range
        double sn = (tz - want) / ext;                                          // the tilt that takes the boom from there
        if (std::abs (sn) > std::sin (65.0 * kPi / 180.0))
        {
            ext = std::clamp (std::abs (tz - want) / std::sin (65.0 * kPi / 180.0), 4.0, 17.0);
            sn = std::clamp ((tz - want) / ext, -1.0, 1.0);
        }
        tilt = std::clamp (std::asin (sn), -30.0 * kPi / 180.0, 65.0 * kPi / 180.0);
    }
    const double boomLen = ext, rodLen = 21.0;
    const V3 b = normalised (std::cos (tilt) * h + std::sin (tilt) * Z);      // along the boom, toward the cymbal
    const V3 Q = T - boomLen * b;                                               // the main pivot, the boom through its middle
    const V3 pb = normalised (cross (b, Z));                                    // across the boom, level
    // the cymbal's pivot: a round ratchet across the boom, its wing bolt on the side; the rod up from it into the cymbal
    tube (T - 0.38 * pb, pb, 0.76, 0.62, chrome, 18);
    wing (T + 0.38 * pb, pb, a, 0.55);
    tube (T + 0.55 * a, a, 3.0, 0.16, chrome, 10);                              // the cymbal's rod
    tube (C - 1.4 * a, a, 1.2, 0.22, kRubber, 10);                              // its black sleeve under the cymbal
    // the boom: through the main pivot, out to the cymbal's pivot, the rest behind to its rounded end
    const double back = rodLen - boomLen;
    tube (Q - back * b, b, rodLen - 0.6, 0.21, chrome, 10);
    circle (Q - back * b, pb, cross (b, pb), 0.24, chrome, 10);
    circle (Q - (back + 0.12) * b, pb, cross (b, pb), 0.16, chrome * 0.8, 8);
    // the main pivot: a larger round ratchet across the boom, the boom through its middle; its wing bolt on the side, the
    // boom's lock on top; under it the upper tube's top sleeve
    tube (Q - 0.5 * pb, pb, 1.0, pivR, chrome, 24);
    circle (Q - 0.5 * pb, b, cross (pb, b), 0.3, dim, 10);                      // where the boom passes through
    circle (Q + 0.5 * pb, b, cross (pb, b), 0.3, dim, 10);
    wing (Q + 0.5 * pb, pb, Z, 0.7);
    wing (Q + pivR * Z, Z, b, 0.5);
    const V3 Qt = Q - pivR * Z;
    tube (Qt - 1.1 * Z, Z, 1.1, colR[2] + 0.1, chrome, 14);                     // the upper tube's top sleeve

    // the column on the floor under the pivot, its sections drawn out to its height
    const V3 base { Qt.x, Qt.y, floorZ };
    const double colTop = std::clamp (Qt.z - 1.1 - floorZ, hMin - pivR - 1.1, hMax - pivR - 1.1);
    const double travel = colTop - (z1 + 1.65) - 1.65;                          // the middle and upper sections' travel together
    const double mid = std::clamp (0.5 * travel, 2.0, midMax);
    const double z2 = z1 + 1.65 + mid;
    // the legs measured on the fourth photo (its right leg side on; the lower tube 1" = 11.5 px), in the leg's plane
    // (out, up), inches, at its spread there (the boot's middle 13.3" out): the hinge on the collar (1.4, 11.7); the
    // upper segment straight down to the joint (6.7, 7.0), 42 degrees; the lower segment straight on to (11.5, 3.9),
    // 33 degrees; bent down over 2" to the boot's top (12.8, 2.2). Spread wider, the collar comes down (the upper segment
    // 7.1" long)
    tube (base + (brace - 0.4) * Z, Z, z1 - brace + 0.4, colR[0], chrome);      // the lower tube, from the braces' collar
    const auto clampAt = [&] (double z, double rr) {
        tube (base + z * Z, Z, 0.35, rr + 0.12, dim);                           // the memory lock
        tube (base + (z + 0.35) * Z, Z, 1.3, rr + 0.1, chrome);                 // the height clamp
        wing (base + (z + 1.0) * Z + (rr + 0.1) * pb, pb, Z, 0.7);
    };
    clampAt (z1, colR[0]);
    tube (base + (z1 + 1.65) * Z, Z, z2 - z1 - 1.65, colR[1], chrome);          // the middle section
    clampAt (z2, colR[1]);
    tube (base + (z2 + 1.65) * Z, Z, std::max (0.5, colTop - z2 - 1.65), colR[2], chrome);   // the upper section
    tube (base + (collar - 0.6) * Z, Z, 1.2, colR[0] + 0.18, chrome);           // the legs' collar
    tube (base + (brace - 0.4) * Z, Z, 0.8, colR[0] + 0.14, chrome);            // the braces' collar

    // the legs (the photos measured: Kris, "there are two segments to the legs"): three, one under the boom (toward the
    // cymbal). Each leg two pieces meeting at a knee (the joint, hinged there with the brace), the lower one bent down
    // into its boot; each piece a pair of bars wide at its top and together at its bottom. The brace from the low
    // collar, nearly level, turning up into the joint from under it. The boot: a rounded rubber wedge
    for (int k = 0; k < 3; ++k)
    {
        const double t = 2 * kPi * k / 3;
        const V3 u = std::cos (t) * h + std::sin (t) * cross (Z, h);
        const V3 s = cross (Z, u);
        const auto at = [&] (double r, double zz) { return base + (kr * r) * u + zz * Z; };
        const V3 H = at (1.4, collar), J = at (6.7, 7.0), L = at (11.5, 3.9), Bc = at (12.35, 3.35), B = at (12.8, 2.2);
        // two pieces, the same shape (Kris, 2027-01-01, his outline on the photo): each a pair of bars wide apart at its
        // top and together at its bottom. The upper piece 1.3" wide at the collar's hinge, narrow (0.25") at the joint;
        // the lower piece 1.0" wide at the joint, its top round the upper piece's narrow end (hinged there, with the
        // brace), narrow (0.15") along its bend into the boot
        std::vector<std::pair<V3, double>> upper, lower;
        for (int i = 0; i <= 6; ++i)
        {
            const double f = i / 6.0;
            upper.push_back ({ H + f * (J - H), 1.3 + f * (0.25 - 1.3) });
        }
        for (int i = 0; i <= 6; ++i)
        {
            const double f = i / 6.0;
            lower.push_back ({ J + f * (L - J), 1.0 + f * (0.15 - 1.0) });
        }
        for (int i = 1; i <= 5; ++i)
        {
            const double f = i / 5.0, g = 1 - f;
            lower.push_back ({ g * g * L + 2 * g * f * Bc + f * f * B, 0.15 });
        }
        for (const auto* piece : { &upper, &lower })
            for (const double sg : { -0.5, 0.5 })
            {
                std::vector<V3> pts;
                for (const auto& [q, gap] : *piece)
                    pts.push_back (q + sg * gap * s);
                rod (pts, 0.13, chrome);
            }
        {
            // the brace: from the low collar nearly level out under the joint, then up into it
            const V3 b0 = at (1.0, brace), b1 = at (5.6, 5.0), bc = at (6.6, 5.3), b2 = J - 0.35 * Z;
            std::vector<V3> pts { b0, b1 };
            for (int i = 1; i <= 5; ++i)
            {
                const double f = i / 5.0, g = 1 - f;
                pts.push_back (g * g * b1 + 2 * g * f * bc + f * f * b2);
            }
            rod (pts, 0.13, chrome * 0.85);
        }
        {
            // the joint: the hinge pin across the lower piece's top, through the upper piece's end and the brace's; a
            // black block between the lower piece's bars just under it (the brace's end)
            const V3 dl = normalised (L - J), nl = normalised (cross (dl, s));
            tube (J - 0.6 * s, s, 1.2, 0.09, dim, 8);
            const V3 jb = J + 0.45 * dl;
            const std::vector<V3> ring { jb - 0.32 * s - 0.2 * nl, jb + 0.32 * s - 0.2 * nl, jb + 0.32 * s + 0.2 * nl, jb - 0.32 * s + 0.2 * nl };
            std::vector<V3> ring2;
            for (const auto& q : ring) ring2.push_back (q + 0.5 * dl);
            path (ring, kRubber, 1, true);
            path (ring2, kRubber, 1, true);
            for (size_t q = 0; q < 4; ++q)
                seg (ring[q], ring2[q], kRubber * 0.85);
            // the hinge's bracket, from the collar out to the bars' ends
            const V3 h0 = base + 0.65 * u + collar * Z;
            std::vector<V3> in, outer;
            for (const auto& c : { std::pair<double, double> { -0.85, 0.3 }, { 0.85, 0.3 }, { 0.85, -0.3 }, { -0.85, -0.3 } })
            {
                in.push_back (h0 + c.first * s + c.second * Z);
                outer.push_back (H + 0.15 * u + c.first * s + c.second * Z);
            }
            path (in, dim, 1, true);
            path (outer, dim, 1, true);
            for (size_t q = 0; q < 4; ++q)
                seg (in[q], outer[q], dim * 0.85);
        }
        // the boot: its sole on the floor (2.4" long, 1.4" wide), its top round the leg's end, leaning back toward the leg
        const V3 fu = u;
        const V3 sole = V3 { B.x, B.y, floorZ } + 0.55 * fu;
        const auto rounded = [&] (V3 c, double back, double fwd, double half, double rr) {
            std::vector<V3> pts;
            const double cx[4] = { fwd - rr, -back + rr, -back + rr, fwd - rr }, cy[4] = { half - rr, half - rr, -half + rr, -half + rr };
            for (int q = 0; q < 4; ++q)
                for (int m = 0; m <= 3; ++m)
                {
                    const double ang = kPi / 2 * q + kPi / 2 * m / 3;
                    pts.push_back (c + (cx[q] + rr * std::cos (ang)) * fu + (cy[q] + rr * std::sin (ang)) * s);
                }
            return pts;
        };
        const auto lo = rounded (sole + 0.15 * fu, 1.1, 1.45, 0.72, 0.3);
        const auto hi = rounded (V3 { B.x, B.y, B.z - 0.1 }, 0.45, 0.4, 0.4, 0.15);
        path (lo, rubber, 1, true);
        path (hi, rubber, 1, true);
        for (const size_t q : { 1u, 6u, 9u, 14u })   // its sides, at the corners
            seg (lo[q], hi[q], rubber * 0.85);
    }
}

static std::vector<std::pair<V3, V3>>* gPedalWorld = nullptr;   // MOCKUP (mockPedalWorld)
void mockPedalWorld (std::vector<std::pair<V3, V3>>* w) { gPedalWorld = w; }

void addKickPedal (DrumDrawing& out, const DrumSpec& kick, const Camera& cam, double sel, double swing, PedalParts parts)
{
    V3 a, u, v;
    basis (kick.axis, a, u, v);
    const V3 Z { 0, 0, 1 };
    const V3 back = normalised (V3 { a.x, a.y, 0 });
    const V3 F = back * -1.0;
    const V3 X = cross (F, Z);
    // 0.55" further out since the hoops are 2" deep (Kris, 2026-11-28): the clamp keeps its place on the hoop
    const V3 O = V3 { kick.C.x, kick.C.y, kickFloorZ (kick) } + 0.9 * back;   // the pedal on the floor (the hoops' bottom)
    const double bright = 1.0 + 0.35 * sel;
    const bool fixedParts = parts != PedalParts::moving, movingParts = parts != PedalParts::fixed;
    auto P = [&] (double x, double f, double z) { return O + x * X + f * F + z * Z; };
    auto seg = [&] (V3 p, V3 q, Rgb c, float w = 1) {
        if (gPedalWorld != nullptr) gPedalWorld->push_back ({ p, q });
        out.segments.push_back ({ cam.project (p), cam.project (q), c * bright, w, false });
    };
    auto path = [&] (const std::vector<V3>& pts, Rgb c, float w = 1, bool closed = false) {
        for (size_t i = 0; i + 1 < pts.size(); ++i)
            seg (pts[i], pts[i + 1], c, w);
        if (closed && pts.size() > 2)
            seg (pts.back(), pts.front(), c, w);
    };
    // a circle of radius rr around c, in the plane of e1 and e2 (an arc from t0 to t1)
    auto arc = [&] (V3 c, V3 e1, V3 e2, double rr, Rgb col, double t0, double t1, int n = 24, float w = 1) {
        std::vector<V3> pts;
        for (int i = 0; i <= n; ++i)
        {
            const double t = t0 + (t1 - t0) * i / n;
            pts.push_back (c + rr * std::cos (t) * e1 + rr * std::sin (t) * e2);
        }
        path (pts, col, w);
    };
    auto circle = [&] (V3 c, V3 e1, V3 e2, double rr, Rgb col, int n = 24, float w = 1) { arc (c, e1, e2, rr, col, 0, 2 * kPi, n, w); };
    // a cylinder along `ax` from c0 (length len, radius rr): its two ends and four sides
    auto cylinder = [&] (V3 c0, V3 ax, V3 e1, V3 e2, double len, double rr, Rgb col, int n = 20) {
        circle (c0, e1, e2, rr, col, n);
        circle (c0 + len * ax, e1, e2, rr, col, n);
        for (int k = 0; k < 4; ++k)
        {
            const double t = 2 * kPi * (k + 0.5) / 4;
            const V3 e = rr * (std::cos (t) * e1 + std::sin (t) * e2);
            seg (c0 + e, c0 + len * ax + e, col * 0.8);
        }
    };
    // a flat plate: its outline (x, f pairs) at height z, `th` thick
    auto slab = [&] (const std::vector<std::pair<double, double>>& pts, double z, double th, Rgb top, Rgb side) {
        std::vector<V3> t, b;
        for (const auto& [x, f] : pts)
        {
            t.push_back (P (x, f, z));
            b.push_back (P (x, f, z - th));
        }
        path (t, top, 1, true);
        path (b, side, 1, true);
        for (size_t i = 0; i < t.size(); ++i)
            seg (t[i], b[i], side);
    };
    const Rgb alu = kChrome, dim = kChromeD * 0.8, dark = kChromeD * 0.45;
    // the single post on the drummer's left; the axle's housing on top; the hub and cam on the axle
    const double postX = -1.95, axleF = -1.9, axleZ = 7.3, camX = 0.95;
    // the footboard (Kris, 2026-12-15, from his photos of the Pro1-V and Black Widow): from its heel hinge at the base
    // plate's back edge to its tongue's end just ahead of the axle, 15"; 3.7" wide at the heel, narrowing toward the
    // toe; the toe 4.75" up at rest and 1" down at the hit (it sat too low and travelled too far; then a little lower
    // with the link's straight end, Kris, 2026-12-15)
    const double heelF = -16.2, toeF = -1.25, heelZ = 0.85, toeZ = 4.75 - 1.0 * swing, bwHeel = 1.85, bwToe = 1.3;
    const auto out0 = out.segments.size();

    if (fixedParts)
    {
        // the base plate: wide at the hoop, narrowing to the heel, out to just past the heel hinge, rounded
        // corners, 0.35" thick
        slab ({ { -2.5, -0.1 }, { 2.2, -0.1 }, { 2.45, -0.4 }, { 2.45, -4.6 }, { 2.1, heelF - 0.1 }, { 1.85, heelF - 0.4 }, { -1.85, heelF - 0.4 },
                { -2.1, heelF - 0.1 }, { -2.5, -4.6 }, { -2.7, -0.4 } },
              0.35, 0.35, alu * 0.75, dim * 0.7);
        // the hoop clamp and its two rubber bumpers
        path ({ P (-0.9, -0.15, 0.35), P (-0.9, 0.1, 1.3), P (0.9, 0.1, 1.3), P (0.9, -0.15, 0.35) }, dim);
        for (double x : { -1.9, 1.9 })
            circle (P (x, -0.45, 0.6), F, Z, 0.25, dark, 12);
        // the post: a machined column (0.8" x 1.3") with its long slot, its foot on the plate
        const double px0 = postX - 0.4, px1 = postX + 0.4, pf0 = axleF + 0.75, pf1 = axleF - 0.55;
        for (double x : { px0, px1 })
        {
            path ({ P (x, pf0 + 0.3, 0.35), P (x, pf0, 1.0), P (x, pf0, axleZ - 0.5), P (x, pf1, axleZ - 0.9), P (x, pf1, 1.0), P (x, pf1 - 0.5, 0.35) }, alu);
            path ({ P (x, pf0 - 0.35, 2.2), P (x, pf0 - 0.35, axleZ - 1.6), P (x, pf1 + 0.3, axleZ - 1.7), P (x, pf1 + 0.3, 2.2) }, dim * 0.8, 1, true);
        }
        for (double f : { pf0, pf1 })
            seg (P (px0, f, axleZ - (f == pf0 ? 0.5 : 0.9)), P (px1, f, axleZ - (f == pf0 ? 0.5 : 0.9)), dim);
        // the axle's housing (a drum across the post's top), its knurled knob outside, the axle
        cylinder (P (postX - 0.55, axleF, axleZ), X, F, Z, 1.1, 0.85, alu, 24);
        cylinder (P (postX - 0.95, axleF, axleZ), X, F, Z, 0.4, 0.45, dim, 16);
        for (int k = 0; k < 12; ++k)
        {
            const double t = 2 * kPi * k / 12;
            const V3 e = 0.45 * (std::cos (t) * F + std::sin (t) * Z);
            seg (P (postX - 0.95, axleF, axleZ) + e, P (postX - 0.55, axleF, axleZ) + e, dim * 0.7);
        }
        seg (P (postX + 0.55, axleF, axleZ), P (camX + 0.3, axleF, axleZ), alu);
        // the hub's dial ring (black, with its scale)
        cylinder (P (-0.85, axleF, axleZ), X, F, Z, 0.55, 0.8, dark, 24);
        for (int k = 0; k < 18; ++k)
        {
            const double t = kPi * 0.2 + kPi * 0.9 * k / 17;
            const V3 e = std::cos (t) * F + std::sin (t) * Z;
            seg (P (-0.3, axleF, axleZ) + 0.8 * e, P (-0.3, axleF, axleZ) + 0.62 * e, dim * 0.6);
        }
        // the heel at the plate's back edge: the hinge block on the plate, the hinge rod across, its two round end
        // caps outside the board, their screws
        slab ({ { -bwHeel + 0.1, heelF + 0.45 }, { bwHeel - 0.1, heelF + 0.45 }, { bwHeel - 0.1, heelF - 0.3 }, { -bwHeel + 0.1, heelF - 0.3 } }, 0.62, 0.27, dim, dark);
        seg (P (-bwHeel - 0.05, heelF, heelZ - 0.15), P (bwHeel + 0.05, heelF, heelZ - 0.15), dim);
        for (double sd : { -1.0, 1.0 })
        {
            const double x0 = sd < 0 ? -bwHeel - 0.38 : bwHeel + 0.05;
            cylinder (P (x0, heelF, heelZ - 0.15), X, F, Z, 0.33, 0.3, alu, 14);
            circle (P (sd < 0 ? x0 : x0 + 0.33, heelF, heelZ - 0.15), F, Z, 0.11, dim, 8);
        }
        // the axle's end cap outside the drive arm and link
        cylinder (P (1.02, axleF, axleZ), X, F, Z, 0.12, 0.34, alu, 18);
        circle (P (1.14, axleF, axleZ), F, Z, 0.14, dim, 6);   // its hex socket
    }

    if (movingParts)
    {
        // the footboard: one flat plate, hinged at the heel; wide at the heel, narrowing toward the toe, then
        // (a curved step on its left) a tongue on the right, clear of the post, out to the link; 0.3" thick
        auto board = [&] (double x, double f) {
            const double t = (f - heelF) / (toeF - heelF);
            return P (x, f, heelZ + t * (toeZ - heelZ));
        };
        const double notchF = toeF - 2.6;
        const auto rightEdge = [&] (double f) { return bwHeel + (bwToe - bwHeel) * (f - heelF) / (toeF - heelF); };
        const double leftAtNotch = -1.45;
        const std::vector<std::pair<double, double>> outline {
            { -bwHeel + 0.15, heelF - 0.25 }, { -bwHeel, heelF - 0.1 }, { leftAtNotch, notchF }, { -1.0, notchF + 0.06 }, { -0.35, notchF + 0.22 },
            { 0.05, notchF + 0.48 }, { 0.3, notchF + 0.9 }, { 0.3, toeF - 0.1 }, { 0.4, toeF }, { bwToe - 0.1, toeF }, { bwToe, toeF - 0.1 },
            { rightEdge (heelF - 0.1), heelF - 0.1 }, { bwHeel - 0.15, heelF - 0.25 } };
        std::vector<V3> top, bottom;
        const V3 down { 0, 0, -0.3 };
        for (const auto& [x, f] : outline)
        {
            top.push_back (board (x, f));
            bottom.push_back (board (x, f) + down);
        }
        path (top, alu, 1, true);
        path (bottom, dim * 0.75, 1, true);
        for (size_t i = 0; i < top.size(); ++i)
            seg (top[i], bottom[i], dim * 0.75);
        // the two screws at the heel end (the hinge under them), and a faint brushed line down the middle
        const V3 alongBoard = normalised (board (0, toeF) - board (0, heelF));
        for (double x : { -0.75, 0.75 })
            circle (board (x, heelF + 0.35), X, alongBoard, 0.14, dim, 10);
        seg (board (0.0, heelF + 1.4), board (0.0, notchF - 0.6), dim * 0.45);
        // the toe stop: a hex bolt out of the tongue's end, under the clevis
        {
            const V3 b = board (0.5, toeF) - V3 { 0, 0, 0.15 };
            for (int k = 0; k < 6; ++k)
            {
                const double t0 = 2 * kPi * k / 6, t1 = 2 * kPi * (k + 1) / 6;
                const V3 e0 = 0.11 * (std::cos (t0) * X + std::sin (t0) * Z), e1 = 0.11 * (std::cos (t1) * X + std::sin (t1) * Z);
                seg (b + 0.35 * alongBoard + e0, b + 0.35 * alongBoard + e1, dim);
                seg (b + e0, b + 0.35 * alongBoard + e0, dim * 0.8);
            }
        }
        // the direct drive (Kris, 2026-12-14, his photos of Trick's Pro1-V): no chain and no sprocket. A curved
        // aluminium link from a clevis on the footboard's toe up to a pivot on the black hub's drive arm: straight
        // at its foot, with three holes for the board's height (the middle one used), then bowed toward the drum.
        // The arm turns with the beater: 1.22" from the axle, 25 degrees above forward at rest, 24 below at the
        // hit, so its pivot drops 1" (the toe's travel) almost straight down and the link keeps its length (2.74"
        // pivot to pivot) through the stroke.
        const double rest = 40.0 * kPi / 180, hit = -9.0 * kPi / 180;
        const double th = rest + swing * (hit - rest);
        const double armR = 1.22, armA = th - 15.0 * kPi / 180;
        const V3 axle = P (0.0, axleF, axleZ);
        const V3 armDir = std::cos (armA) * F + std::sin (armA) * Z, armN = -std::sin (armA) * F + std::cos (armA) * Z;
        const double armX0 = 0.5, armX1 = 0.72, linkX0 = 0.78, linkX1 = 0.98;
        const V3 pivTop = axle + armR * armDir;
        const V3 pivBot = board (0.0, toeF) + 0.15 * normalised (board (0, toeF) - board (0, heelF)) + V3 { 0, 0, 0.3 };
        // the arm: a black plate from the hub (0.75" round the axle) tapering to the pivot's boss (0.3")
        const Rgb hubCol = dark * 1.7;   // black anodised: its edges catch the light
        for (double x : { armX0, armX1 })
        {
            const V3 o = x * X;
            const V3 a0 = axle + o, a1 = pivTop + o;
            seg (a0 + 0.62 * armN, a1 + 0.3 * armN, hubCol);
            seg (a0 - 0.62 * armN, a1 - 0.3 * armN, hubCol);
            arc (a1, armDir, armN, 0.3, hubCol, -kPi / 2, kPi / 2, 12);
        }
        for (double sg : { -1.0, 1.0 })
            seg (pivTop + armX0 * X + sg * 0.3 * armN, pivTop + armX1 * X + sg * 0.3 * armN, hubCol);
        // the clevis on the toe: two cheeks either side of the link's lower eye
        const V3 boardDir = normalised (board (0, toeF) - board (0, heelF));
        for (double x : { linkX0 - 0.1, linkX1 + 0.1 })
        {
            const V3 b0 = board (x, toeF - 0.45), b1 = board (x, toeF);
            path ({ b0, b0 + V3 { 0, 0, 0.42 }, pivBot + (x - 0.0) * X + 0.22 * boardDir + V3 { 0, 0, 0.12 }, pivBot + x * X + 0.25 * boardDir - V3 { 0, 0, 0.2 }, b1 },
                  alu * 0.9);
        }
        // the link: a flat bar 0.3" deep, 0.2" thick: straight from below its lowest hole to 0.6" above the middle
        // one (the pivot), then a curve bowed 0.3" toward the drum up to the top pivot; its eyes and holes
        {
            const V3 up = normalised (pivTop - pivBot);
            const V3 j0 = pivBot - 0.55 * up, j1 = pivBot + 0.6 * up;   // the straight part's ends
            const V3 mid = 0.5 * (pivTop + j1), chord = pivTop - j1;
            V3 bow = F - (dot (F, chord) / dot (chord, chord)) * chord;
            bow = normalised (bow);
            const V3 ctrl = mid + 0.6 * bow;   // a quadratic's control point: the curve's middle 0.3" out
            const int n = 12;
            for (double x : { linkX0, linkX1 })
            {
                const Rgb c = x == linkX1 ? alu : dim * 0.85;
                for (double sd : { -0.15, 0.15 })
                {
                    const V3 nn0 = normalised (cross (X, up));
                    std::vector<V3> pts { j0 + sd * nn0 + x * X };
                    for (int i = 0; i <= n; ++i)
                    {
                        const double t = (double) i / n;
                        const V3 q = (1 - t) * (1 - t) * j1 + 2 * (1 - t) * t * ctrl + t * t * pivTop;
                        const V3 tg = i == 0 ? up : normalised (2 * (1 - t) * (ctrl - j1) + 2 * t * (pivTop - ctrl));
                        const V3 nn = normalised (cross (X, tg));
                        pts.push_back (q + sd * nn + x * X);
                    }
                    path (pts, c);
                }
                // its rounded foot
                const V3 nn0 = normalised (cross (X, up));
                arc (j0 + x * X, nn0, -1.0 * up, 0.15, c, 0, kPi, 6);
            }
            for (const V3& e : { pivTop, pivBot })
            {
                circle (e + linkX1 * X, F, Z, 0.2, alu, 14);
                circle (e + (linkX1 + 0.08) * X, F, Z, 0.12, dim, 10);   // the shoulder bolt
                circle (e + linkX0 * X, F, Z, 0.2, dim * 0.8, 14);
            }
            for (double o : { -0.3, 0.3 })   // the two other holes
                circle (pivBot + o * up + linkX1 * X, F, Z, 0.08, dim, 8);
        }

        // the hoop clamp's spring unit on the plate at the front right, beside the tongue (Kris's photos): a
        // compression spring along the board between two blocks on a bracket, its rod through it, its flip lever
        // outside. It clamps the pedal to the bass drum's hoop: it does not move with the beater (Kris, 2026-12-15)
        {
            const double sx = 1.9, sz = 0.85, fFront = -1.25, fRear = -3.95;
            slab ({ { sx - 0.42, -4.5 }, { sx + 0.42, -4.5 }, { sx + 0.42, -1.05 }, { sx - 0.42, -1.05 } }, 0.5, 0.15, dim, dark);
            for (const auto& [f0, f1] : { std::pair<double, double> { fRear - 0.5, fRear }, std::pair<double, double> { fFront - 0.45, fFront } })
                slab ({ { sx - 0.36, f0 }, { sx + 0.36, f0 }, { sx + 0.36, f1 }, { sx - 0.36, f1 } }, 1.25, 0.75, dark * 1.7, dark * 1.3);
            const V3 c0 = P (sx, fRear, sz), c1 = P (sx, fFront - 0.45, sz);
            std::vector<V3> coil;
            const int turns = 8, n = turns * 12;
            for (int i = 0; i <= n; ++i)
            {
                const double t = (double) i / n, ang = 2 * kPi * turns * t;
                coil.push_back (c0 + t * (c1 - c0) + 0.27 * std::cos (ang) * X + 0.27 * std::sin (ang) * Z);
            }
            path (coil, alu * 0.85);
            seg (P (sx, fRear - 0.5, sz), P (sx, fFront + 0.25, sz), dim * 0.7);   // the rod
            circle (P (sx, fFront + 0.25, sz), X, Z, 0.12, dim, 8);
            // the flip lever, pivoted on the front block's outer side, angled down toward the hoop
            const V3 lp = P (sx + 0.42, fFront - 0.22, sz + 0.1);
            circle (lp, F, Z, 0.16, alu, 10);
            for (double o : { -0.09, 0.09 })
                seg (lp + o * Z + 0.1 * F, lp + o * Z + 1.05 * F - 0.38 * Z, alu);
            circle (lp + 1.1 * F - 0.38 * Z, F, Z, 0.1, alu, 8);
        }

        // the beater: its clamp on the hub, the shaft (back toward the drummer at rest), the
        // disc beater with its holder
        const V3 hub = P (0.25, axleF, axleZ);
        const V3 dir = -std::sin (th) * F + std::cos (th) * Z; // along the shaft, up
        const V3 face = std::cos (th) * F + std::sin (th) * Z; // the disc's face, toward the drum
        path ({ hub + 0.55 * dir - 0.35 * X - 0.45 * face, hub + 0.55 * dir + 0.35 * X - 0.45 * face, hub + 1.35 * dir + 0.35 * X - 0.45 * face,
                hub + 1.35 * dir - 0.35 * X - 0.45 * face },
              dark, 1, true);
        path ({ hub + 0.55 * dir - 0.35 * X + 0.35 * face, hub + 0.55 * dir + 0.35 * X + 0.35 * face, hub + 1.35 * dir + 0.35 * X + 0.35 * face,
                hub + 1.35 * dir - 0.35 * X + 0.35 * face },
              dark, 1, true);
        // the beater's shaft 8.4" (at the default height), shorter as the beater is lowered (its
        // Beater Height: Kris, 2026-11-29)
        const V3 tip = hub + (8.4 - kick.beaterDrop) * dir;
        for (double o : { -0.08, 0.08 })
            seg (hub + 1.0 * dir + o * X, tip + o * X, alu);
        // the felt beater (as before): a cylinder, its face toward the drum, its back a chrome cup;
        // the memory lock on the shaft
        circle (hub + 2.2 * dir, X, face, 0.22, dim, 10);
        if (kick.felt)
        {
            // the felt beater (Kris, 2026-12-05, from his photo): a fleece ball 2.6" across on the
            // shaft's end, its three great circles and many short curled strokes of fleece on it
            const double R = 1.3;
            const V3 cB = tip + 0.55 * face;
            circle (cB, X, dir, R, kWool * 0.55, 36);
            circle (cB, X, face, R, kWool * 0.45, 36);
            circle (cB, dir, face, R, kWool * 0.45, 36);
            for (int k = 0; k < 420; ++k)
            {
                const double z = -1 + 2 * (k + 0.5) / 420, ph = k * 2.39996;
                const double rz = std::sqrt (1 - z * z);
                const V3 n = rz * std::cos (ph) * X + rz * std::sin (ph) * face + z * dir;
                const V3 t1 = normalised (cross (n, std::fabs (z) < 0.9 ? dir : X)), t2 = cross (n, t1);
                const double h1 = ((k * 7919) % 97) / 97.0, h2 = ((k * 104729) % 89) / 89.0;
                const double ang = 2 * kPi * h1, rad = R * (1.0 + 0.08 * h2);
                const V3 p0 = cB + rad * n, d1 = std::cos (ang) * t1 + std::sin (ang) * t2;
                const V3 p1 = p0 + 0.16 * d1 + 0.05 * n, p2 = p1 + 0.12 * (std::cos (ang + 1.2) * t1 + std::sin (ang + 1.2) * t2);
                const Rgb c = kWool * (0.42 + 0.30 * h2);
                seg (p0, p1, c);
                seg (p1, p2, c * 0.85);
            }
            for (double o : { -0.08, 0.08 })
                seg (tip + o * X, cB + o * X, alu);
        }
        else
        {
            // the disc beater (Kris, 2026-12-15, his photos of Trick's): the rod through a round head (a ball), the
            // rod's end just out past it; from the ball a neck flaring like a bell to a lip, the black disc on it
            // (2" across, 0.3" thick, its striking face 0.75" in front of the rod, where the old one's was); a stud
            // and nut on the ball's back
            const V3 ax = face;   // the disc's axis, toward the drum
            auto revolve = [&] (const std::vector<std::pair<double, double>>& prof, Rgb col, std::initializer_list<int> rings, int meridians) {
                for (int m = 0; m < meridians; ++m)
                {
                    const double t = 2 * kPi * (m + 0.5) / meridians;
                    const V3 e = std::cos (t) * X + std::sin (t) * dir;
                    std::vector<V3> pts;
                    for (const auto& [h, r] : prof)
                        pts.push_back (tip + h * ax + r * e);
                    path (pts, col * 0.85);
                }
                for (int i : rings)
                    if (prof[(size_t) i].second > 0.02)
                        circle (tip + prof[(size_t) i].first * ax, X, dir, prof[(size_t) i].second, col, 24);
            };
            std::vector<std::pair<double, double>> body;
            const double rb = 0.38, hn = 0.24, rn = std::sqrt (rb * rb - hn * hn);
            for (int i = 0; i <= 8; ++i)   // the ball, from its back round to the neck
            {
                const double ph = kPi - (kPi - std::acos (hn / rb)) * i / 8;
                body.push_back ({ rb * std::cos (ph), rb * std::sin (ph) });
            }
            for (int i = 1; i <= 6; ++i)   // the bell: flaring out to the lip
            {
                const double u = i / 6.0;
                body.push_back ({ hn + 0.2 * u, rn + (0.86 - rn) * std::pow (u, 2.2) });
            }
            body.push_back ({ 0.44, 0.92 });
            body.push_back ({ 0.47, 0.92 });
            revolve (body, alu, { 4, 8, 11, 14, 15, 16 }, 8);
            circle (tip, dir, ax, rb, alu, 24);   // the ball's outline seen side on
            // the rod through the ball, its end out past it
            for (double o : { -0.08, 0.08 })
                seg (tip + o * X, tip + 0.48 * dir + o * X, alu);
            circle (tip + 0.48 * dir, X, ax, 0.08, alu, 8);
            // the stud and its nut on the ball's back
            cylinder (tip - 0.3 * ax, -1.0 * ax, X, dir, 0.35, 0.07, dim, 8);
            for (int k = 0; k < 6; ++k)
            {
                const double t0 = 2 * kPi * k / 6, t1 = 2 * kPi * (k + 1) / 6;
                const V3 e0 = 0.15 * (std::cos (t0) * X + std::sin (t0) * dir), e1 = 0.15 * (std::cos (t1) * X + std::sin (t1) * dir);
                const V3 n0 = tip - 0.42 * ax, n1 = tip - 0.55 * ax;
                seg (n0 + e0, n0 + e1, dim);
                seg (n1 + e0, n1 + e1, dim);
                seg (n0 + e0, n1 + e0, dim * 0.8);
            }
            // the disc: black, its edges rounded
            revolve ({ { 0.47, 0.9 }, { 0.5, 0.98 }, { 0.7, 0.98 }, { 0.75, 0.88 } }, kHead * 0.9, { 0, 1, 2, 3 }, 10);
            circle (tip + 0.75 * ax, X, dir, 0.55, kHead * 0.6, 20);   // the face's worn ring
        }
    }

    // its screen bounds join the drawing's
    for (size_t i = out0; i < out.segments.size(); ++i)
    {
        const auto& sg = out.segments[i];
        out.x0 = std::min ({ out.x0, sg.a.x, sg.b.x });
        out.x1 = std::max ({ out.x1, sg.a.x, sg.b.x });
        out.y0 = std::min ({ out.y0, sg.a.y, sg.b.y });
        out.y1 = std::max ({ out.y1, sg.a.y, sg.b.y });
    }
}

// =====================================================================================
void HeadMesh::draw (const Hit* hits, int numHits, std::vector<Segment>& out, std::vector<Flash>& flashes) const
{
    constexpr int NT = kPoints, SUB = kRadialSub;
    const int NR = (int) radii.size();
    if (NR < 2 || rest.size() != (size_t) (NR * NT))
        return;
    static thread_local std::vector<double> disp, glow;
    static thread_local std::vector<Pt> sp;
    disp.assign ((size_t) (NR * NT), 0.0);
    glow.assign (disp.size(), 0.0);
    sp.resize (disp.size());

    // the cos and sin of m theta for the mesh's angles
    static const auto trig = [] {
        std::array<std::array<double, kPoints>, 10> t {};
        for (int m = 0; m < 5; ++m)
            for (int j = 0; j < kPoints; ++j)
            {
                const double th = 2 * kPi * j / kPoints;
                t[(size_t) (2 * m)][(size_t) j] = std::cos (m * th);
                t[(size_t) (2 * m + 1)][(size_t) j] = std::sin (m * th);
            }
        return t;
    }();

    bool moving = false;
    for (int h = 0; h < numHits; ++h)
    {
        const Hit& hit = hits[h];
        for (size_t k = 0; k < modes().size(); ++k)
        {
            const auto& md = modes()[k];
            const double w = std::abs (besselJ (md.m, md.z * hit.rpos)) * std::exp (-(md.m + 1.6 * md.n) / (1.5 + 4 * hit.vel));
            if (w < 0.04)
                continue;
            const double tau = 0.15 + 0.6 / (1 + md.m + 2 * md.n);
            const double amp = hit.vel * w * std::exp (-hit.age / tau) * (1 - std::exp (-hit.age / 0.01))
                               * std::cos (2 * kPi * (1.5 + 0.7 * (md.m + md.n)) * hit.age);
            if (std::abs (amp) < 1e-5)
                continue;
            moving = true;
            // cos (m (theta - angle)) = cos m theta cos m angle + sin m theta sin m angle
            const double ca = std::cos (md.m * hit.angle), sa = std::sin (md.m * hit.angle);
            const auto& c = trig[(size_t) (2 * md.m)];
            const auto& s = trig[(size_t) (2 * md.m + 1)];
            for (int i = 0; i < NR; ++i)
            {
                const double ai = amp * shapes[k * (size_t) NR + (size_t) i];
                double* row = disp.data() + i * NT;
                for (int j = 0; j < NT; ++j)
                    row[j] += ai * (c[(size_t) j] * ca + s[(size_t) j] * sa);
            }
        }
    }
    if (moving)
    {
        double mx = 0;
        for (double x : disp)
            mx = std::max (mx, std::abs (x));
        const double scale = std::pow (std::min (1.0, mx / 0.3), 0.5);
        for (size_t k = 0; k < disp.size(); ++k)
            glow[k] = mx > 1e-9 ? std::pow (std::abs (disp[k]) / mx, 1.6) * scale : 0.0;
        const double k = 0.35 * r / 7;
        for (size_t q = 0; q < disp.size(); ++q)
            sp[q] = cam.project (rest[q] + (k * disp[q]) * a);
    }
    else
        sp = restScreen;

    float ytop = 1e9f, ybot = -1e9f;
    for (const Pt& p : sp)
    {
        ytop = std::min (ytop, p.y);
        ybot = std::max (ybot, p.y);
    }
    const double span = std::max (1.0f, ybot - ytop);
    // lit from the top, a clear head dimmer, a snare's white coated head brighter
    const double b0 = white ? 0.30 : clear ? 0.14 : 0.22, b1 = white ? 0.46 : clear ? 0.16 : 0.34;
    // a calftone bass drum head: the mesh stops at its ring (the ring is drawn below)
    auto inRing = [&] (size_t p) { return ring && radii[p / (size_t) NT] >= kRingIn; };
    // the lugs' tint (mockup LUGTINT B): bronze where tighter, slate where looser, at the line's own light, and lit
    // up to 1.45 times by how far off it is (1.9 until 2026-12-31; Kris: "half way for detune lighting")
    const bool tinted = ! tintA.empty() && tintR.size() == (size_t) NR;
    const auto tensionAt = [&] (size_t p) {
        return std::clamp ((double) tintR[p / (size_t) NT] * (double) tintA[p % (size_t) NT], -1.0, 1.0);
    };
    auto col = [&] (size_t p, size_t q, double tone) {
        const double ytl = 1 - (0.5 * (sp[p].y + sp[q].y) - ytop) / span;
        // a calftone head is opaque: lit as the coated heads, the bass drums' too
        Rgb base = (calf ? kCalf * ((0.22 + 0.34 * ytl) * bright) : (white ? kHeadWhite : kHead) * ((b0 + b1 * ytl) * bright)) * tone;
        if (tinted)
        {
            const double d = 0.5 * (tensionAt (p) + tensionAt (q)), k = std::min (1.0, std::abs (d) * 1.15);
            if (k > 0)
            {
                const Rgb hue = d > 0 ? kLugTight : kLugSlack;
                const auto lum = [] (Rgb c) { return 0.3 * c.r + 0.59 * c.g + 0.11 * c.b; };
                base = (base * (1 - k) + hue * (lum (base) / lum (hue) * k)) * (1 + 0.45 * k);
            }
        }
        const double gg = 0.5 * (glow[p] + glow[q]);
        return base + (kHot - base) * gg;
    };
    // the rings: every SUB-th radius, the first ring to the edge; the edge brighter and wider (the mockup's rim)
    for (int i = 0; i < NR; i += SUB)
    {
        const bool edge = i == NR - 1;
        for (int j = 0; j < NT; ++j)
        {
            const size_t p = (size_t) (i * NT + j), q = (size_t) (i * NT + (j + 1) % NT);
            if (inRing (p))
                continue;
            out.push_back ({ sp[p], sp[q], col (p, q, edge ? kEdgeTone : 1.0), edge ? kEdgeWidth : 1.0f, false });
        }
    }
    // the 36 spokes, from their ring (HeadGrid::spokesFrom) to the edge
    const int spoke0 = (spokesFrom - 1) * SUB;
    for (int j = 0; j < NT; j += kPointsPerSpoke)
        for (int i = spoke0; i + 1 < NR; ++i)
        {
            const size_t p = (size_t) (i * NT + j), q = (size_t) ((i + 1) * NT + j);
            if (inRing (q))
                break;
            out.push_back ({ sp[p], sp[q], col (p, q, kSpokeTone), 1.0f, false });
        }
    if (ring)
    {
        // the black felt and plastic ring (Kris's photo, no logo): its band filled with close rings in
        // a dark grey that reads on the black background, the plastic's edges light; it flexes with
        // the head (its rings follow the mesh)
        auto ringAt = [&] (double fr, Rgb c) {
            const double fi = (fr - radii[0]) / (radii[1] - radii[0]);
            const int i0 = std::clamp ((int) fi, 0, NR - 2);
            const double t = std::clamp (fi - i0, 0.0, 1.0);
            auto P = [&] (int jj) {
                const Pt a0 = sp[(size_t) (i0 * NT + jj % NT)], a1 = sp[(size_t) ((i0 + 1) * NT + jj % NT)];
                return Pt { (float) (a0.x + t * (a1.x - a0.x)), (float) (a0.y + t * (a1.y - a0.y)) };
            };
            for (int j = 0; j < NT; ++j)
                out.push_back ({ P (j), P (j + 1), c, 1, false });
        };
        for (int k = 1; k < 14; ++k)
            ringAt (kRingIn + (kRingOut - kRingIn) * k / 14.0, kRingFill * ((k % 3 == 0 ? 0.8 : 0.55) * bright));
        ringAt (kRingIn, kRingEdge * (0.80 * bright));
        ringAt (kRingIn + 0.012, kRingEdge * (0.40 * bright));
        ringAt (kRingOut, kRingEdge * (0.65 * bright));
        // the head's own edge, outside the ring
        for (int j = 0; j < NT; ++j)
        {
            const size_t p = (size_t) ((NR - 1) * NT + j), q = (size_t) ((NR - 1) * NT + (j + 1) % NT);
            out.push_back ({ sp[p], sp[q], kCalf * ((0.22 + 0.34) * bright * 0.6), 1, false });
        }
    }

    // the flash where the stick landed
    for (int h = 0; h < numHits; ++h)
    {
        const Hit& hit = hits[h];
        const double T = 0.25 + 0.25 * hit.vel;
        if (hit.age >= T)
            continue;
        const V3 q = C + (r * hit.rpos) * (std::cos (hit.angle) * u + std::sin (hit.angle) * v);
        const double kk = (1 - hit.age / T) * (1 - hit.age / T);
        const double rad = (8 + 18 * hit.vel) * (1 - 0.3 * hit.age / T);
        flashes.push_back ({ cam.project (q), (float) rad, (float) (kk * (0.4 + 0.6 * hit.vel)) });
    }
}

// =====================================================================================
namespace
{
const DrumLook& defaultLook (int drum)
{
    // KitMap.h order. The kit as Kris described it (2026-11-24): the Popcorn Snare is a 10" snare;
    // Floor Tom 1 (tom5) a 16" floor tom; the gong drum TAMA's 22" head on a 20" x 14" shell. Tom 1 is 10" x 10"
    // and the octobans 17.5", 18.5", 21" and 23.5" long (Kris, 2026-11-25). The other depths as
    // drawn in the approved mockup.
    static const std::array<DrumLook, kDefaultDrumCount> table { {
        { Kind::kick, 22, 18, 10 },  { Kind::kick, 22, 18, 10 },
        { Kind::snare, 14, 6.5, 8 }, { Kind::snare, 10, 5, 8 },   // the Snare 8 lugs (Kris, 2026-11-28; 10 before)
        { Kind::tom, 10, 10, 6 },    { Kind::tom, 12, 9, 6 },      { Kind::tom, 13, 10, 6 },     { Kind::tom, 14, 11, 6 },
        { Kind::floor, 16, 16, 8 },  { Kind::floor, 18, 16, 8 },
        { Kind::gong, 22, 14, 8, 20 },   // 8 lugs (Kris, 2026-12-02 / 2026-12-06; 10 before)
        { Kind::octo, 6, 17.5, 4 },  { Kind::octo, 6, 18.5, 4 },   { Kind::octo, 6, 21, 4 },     { Kind::octo, 6, 23.5, 4 },
    } };
    return table[(size_t) std::clamp (drum, 0, kDefaultDrumCount - 1)];
}

// The default kit's drum (KitMap.h index) a type or key is, or -1.
int defaultIndex (const std::string& key)
{
    for (size_t i = 0; i < kDrums.size(); ++i)
        if (key == kDrums[i].key)
            return (int) i;
    return -1;
}

// A type's look: the default kit's drums as above; the kit builder's (KitMap.h kExtraDrumTypes): the
// 8" tom 8" x 7" with 4 lugs, the 12", 13" and 14" toms in a floor position as the floor toms are drawn
// (their own depths, 6 lugs a head as on the rack); the roto-toms (mockup RT_B) with 5, 6 and 6 rods, their
// depth the frame's, from the head down to the lower hub.
DrumLook typeLook (const std::string& type)
{
    if (const int i = defaultIndex (type); i >= 0)
        return defaultLook (i);
    if (type == "tom8") return { Kind::tom, 8, 7, 4 };
    if (type == "tom15") return { Kind::tom, 15, 14, 8 };   // the 15" x 14" rack tom, 8 lugs (Kris, 2026-12-20)
    if (type == "kick3" || type == "kick4") return { Kind::kick, 24, 16, 10 };   // the refit kicks, 24" x 16" (Kris, 2026-12-24)
    if (type == "floor12") return { Kind::floor, 12, 9, 6 };
    if (type == "floor13") return { Kind::floor, 13, 10, 6 };
    if (type == "floor14") return { Kind::floor, 14, 11, 6 };
    if (type == "roto6") return { Kind::roto, 6, 4.9, 4 };   // the derived sizes (2026-12-29), their rod counts
    if (type == "roto14") return { Kind::roto, 14, 4.9, 8 };
    if (type == "roto16") return { Kind::roto, 16, 4.9, 8 };
    if (type == "roto8") return { Kind::roto, 8, 4.9, 5 };
    if (type == "roto10") return { Kind::roto, 10, 4.9, 6 };
    if (type == "roto12") return { Kind::roto, 12, 4.9, 6 };
    if (type == "snarecu") return { Kind::snare, 14, 7, 10, 0, true };
    // the piccolo (Kris, 2026-11-28; its own drum 2026-12-13): drawn 13" x 3" (Kris, 2026-12-13; its model, Snare 3's, plays as baked)
    if (type == "snarepic") return { Kind::snare, 13, 3, 8 };
    return defaultLook (4);
}

struct KitNow
{
    bool set = false;
    std::vector<KitSlot> slots;
    std::array<DrumLook, kDrumCount> looks {};
    std::vector<KitItem> items;
};
KitNow& kitNow()
{
    static KitNow k;
    return k;
}
std::array<bool, kDrumCount> smallKicks {};
std::vector<KitItem> buildLayout();
} // namespace

const DrumLook& drumLook (int drum)
{
    static const DrumLook small { Kind::kick, 18, 18, 8 };
    const auto& k = kitNow();
    const int d = std::clamp (drum, 0, kDrumCount - 1);
    const DrumLook& look = k.set ? k.looks[(size_t) d] : defaultLook (d);
    return look.kind == Kind::kick && kickSmall (d) ? small : look;
}

void setKickSmall (int drum, bool s)
{
    if (drum >= 0 && drum < kDrumCount)
        smallKicks[(size_t) drum] = s;
}
bool kickSmall (int drum)
{
    return drum >= 0 && drum < kDrumCount && smallKicks[(size_t) drum];
}

void setKit (const std::vector<KitSlot>& slots)
{
    auto& k = kitNow();
    k.set = true;
    k.slots = slots;
    k.slots.resize ((size_t) kDrumCount);
    for (size_t d = 0; d < (size_t) kDrumCount; ++d)
        k.looks[d] = k.slots[d].active ? typeLook (k.slots[d].type) : defaultLook (4);
    k.items = buildLayout();
}

bool slotActive (int drum)
{
    const auto& k = kitNow();
    if (! k.set)
        return drum >= 0 && drum < kDefaultDrumCount;
    return drum >= 0 && drum < kDrumCount && k.slots[(size_t) drum].active;
}

namespace
{
// A bass drum's side of the kit: shows its shell to the left on the left of the snare (Kick 1), else to
// the right.
double kickSide (int drum)
{
    const int k = kitItemForDrum (drum);
    return k >= 0 ? (kitLayout()[(size_t) k].spec.C.x < 0 ? -1.0 : 1.0) : (drum == 0 ? -1.0 : 1.0);
}

// A drum of the plugin at the origin and the DRUM page's camera, at F = 1000 and not yet centred.
// The camera aims at the middle of the drum as drawn by default (depthOffIn 0).
void pageLook (const DrumLook& look, double side, bool small, DrumSpec& spec, Camera& cam, double depthOffIn)
{
    spec.kind = look.kind;
    spec.C = { 0, 0, 0 };
    // a bass drum lies on its side, its batter head toward the drummer, turned to show its
    // shell; the gong drum tilts left and toward the drummer, seen from low down, as on its stand
    // in Kris's photo (mirrored, his choice 2026-11-25)
    // each bass drum turned as it sits in the kit's V (Kris, 2026-11-27): Kick 1, on the left, shows its
    // shell to the left; Kick 2, on the right, to the right (the view drawn for both until then)
    spec.axis = look.kind == Kind::kick ? V3 { -0.5 * side, -0.866, 0 } : look.kind == Kind::gong ? V3 { -0.8, -0.75, 1 } : V3 { 0, 0, 1 };
    spec.r = (look.shellDiameter > 0 ? look.shellDiameter : look.diameter) / 2;
    spec.headR = look.shellDiameter > 0 ? look.diameter / 2 : 0.0;
    spec.d = look.depth + depthOffIn;
    spec.lugs = look.lugs;
    spec.copper = look.copper;
    spec.riser = look.kind == Kind::kick && small ? 2.0 : 0.0;   // the 18" bass drum, raised
    V3 a, u, v;
    basis (spec.axis, a, u, v);
    const V3 target = spec.C - (0.5 * look.depth) * a;
    // the mockup's camera; a bass drum, lying on its side, and the gong drum seen from lower down
    cam = Camera::orbit (target, look.kind == Kind::kick ? 14 : look.kind == Kind::gong ? 10 : 34, 70, 1000, 0, 0, look.kind == Kind::kick ? -8 * side : -8);
}

void pageDrum (int drum, DrumSpec& spec, Camera& cam, double depthOffIn)
{
    const auto& look = drumLook (drum);
    pageLook (look, look.kind == Kind::kick ? kickSide (drum) : 1.0, kickSmall (drum), spec, cam, depthOffIn);
}

// The deepest a drum's shell is drawn (Size: up to +2"), inches more than by default.
double deepestOffIn (int drum)
{
    const auto& k = kitNow();
    const std::string type = k.set ? k.slots[(size_t) std::clamp (drum, 0, kDrumCount - 1)].type : std::string (kDrums[(size_t) std::clamp (drum, 0, kDefaultDrumCount - 1)].key);
    if (const int i = defaultIndex (type); i >= 0)
        return i >= 6 && i <= 9 ? 2.0 : 0.0; // as the default kit's drums have been drawn
    const auto* info = findDrumType (type);
    return info != nullptr && info->depth ? depthUpIn (*info) : 0.0;
}

// The outline to frame a drum by: the copper snare's both ways, its throw-off's plate up (snares on) and
// swung down and out (off), so the plate is never cut and the drum doesn't move when the snares change
// (Kris, 2026-12-13: the plate clipped on the TUNING page with the snares off)
DrumDrawing frameOutline (const DrumSpec& s, const Camera& c)
{
    DrumDrawing p = drawOutline (s, c);
    if (s.kind == Kind::snare && s.copper)
    {
        DrumSpec o = s;
        o.snaresOff = ! s.snaresOff;
        const DrumDrawing q = drawOutline (o, c);
        p.x0 = std::min (p.x0, q.x0); p.x1 = std::max (p.x1, q.x1);
        p.y0 = std::min (p.y0, q.y0); p.y1 = std::max (p.y1, q.y1);
    }
    return p;
}

double fitLook (const DrumSpec& s, const Camera& c, double maxW, double maxH)
{
    const DrumDrawing p = frameOutline (s, c);
    return std::min (maxW / std::max (1.0, (double) (p.x1 - p.x0)), maxH / std::max (1.0, (double) (p.y1 - p.y0)));
}

// The scale (F = 1000 x k) that fits a drum at its deepest into maxW x maxH.
double fitScale (int drum, double maxW, double maxH)
{
    DrumSpec s;
    Camera c;
    pageDrum (drum, s, c, deepestOffIn (drum));
    return fitLook (s, c, maxW, maxH);
}
} // namespace

void setWoodHoops (DrumSpec& spec, bool on)
{
    spec.woodHoops = on && (spec.kind == Kind::snare || spec.kind == Kind::tom || spec.kind == Kind::floor);
}

void setHeads (DrumSpec& spec, bool calf, bool felt)
{
    spec.calf = calf;
    spec.felt = felt && spec.kind == Kind::kick;
}

void setLugTurns (DrumSpec& spec, const LugTurns& turns)
{
    spec.lugTurns = (spec.kind == Kind::tom || spec.kind == Kind::floor || spec.kind == Kind::snare || spec.kind == Kind::gong
                     || spec.kind == Kind::octo || spec.kind == Kind::roto) ? turns : LugTurns {};
}

Framed frameDrum (int drum, Pt centre, double maxW, double maxH, double depthOffIn, Scale scale, bool woodHoops)
{
    Framed fr;
    Camera cam;
    pageDrum (drum, fr.spec, cam, depthOffIn);
    setWoodHoops (fr.spec, woodHoops);
    // measure at F = 1000, then scale and centre (the projection is linear in F, cx and cy)
    const DrumDrawing probe = frameOutline (fr.spec, cam);
    double k = 0;
    if (scale == Scale::kit)
    {
        // every drum at the scale that fits the largest (worked out once per box)
        static std::mutex lock;
        static std::vector<std::array<double, 3>> known; // maxW, maxH, k
        std::lock_guard<std::mutex> g (lock);
        for (const auto& e : known)
            if (e[0] == maxW && e[1] == maxH)
                k = e[2];
        if (k <= 0)
        {
            k = 1e9;
            for (int d = 0; d < kDefaultDrumCount; ++d)
            {
                DrumSpec s;
                Camera c;
                pageLook (defaultLook (d), d == 0 ? -1.0 : 1.0, false, s, c, d >= 6 && d <= 9 ? 2.0 : 0.0);
                k = std::min (k, fitLook (s, c, maxW, maxH));
            }
            known.push_back ({ maxW, maxH, k });
        }
    }
    else
        k = fitScale (drum, maxW, maxH);
    cam.F = 1000 * k;
    cam.cx = centre.x - k * 0.5 * (probe.x0 + probe.x1);
    cam.cy = centre.y - k * 0.5 * (probe.y0 + probe.y1);
    fr.cam = cam;
    return fr;
}

Framed faceOnDrum (int drum, Pt centre, double headRadius, bool woodHoops, bool calf)
{
    Framed fr;
    Camera page;
    pageDrum (drum, fr.spec, page, 0.0);
    setWoodHoops (fr.spec, woodHoops);
    setHeads (fr.spec, calf, false);
    fr.spec.axis = { 0, 0, 1 };   // its batter head up, the camera straight above it
    const double hr = fr.spec.headR > 0 ? fr.spec.headR : fr.spec.r;
    Camera& c = fr.cam;
    c.pos = fr.spec.C + V3 { 0, 0, 400 };
    c.f = { 0, 0, -1 };
    c.r = { 1, 0, 0 };
    c.u = { 0, 1, 0 };
    c.ortho = 400;
    c.F = 400 * headRadius / hr;
    c.cx = centre.x;
    c.cy = centre.y;
    return fr;
}

namespace
{
// The default kit's layout, KitMap.h order.
// The drawing order (far to near by depth): a bass drum drawn as if 25" further back, so the rack toms resting on
// it and anything beside it draw over it. Was: every rack tom drawn as if 25" nearer, which put it over the snare
// and floor toms in front of it (Kris, 2026-12-14, Offset3 kits).
constexpr double kKickDrawBack = 25.0;

const std::vector<KitItem>& defaultLayout()
{
    static const std::vector<KitItem> items = [] {
        std::vector<KitItem> it;
        // Kris's default kit (2026-12-15, his second `New_Default.modaliskit`, placed with the views of no perspective): each
        // drum's head centre and its pose (forward, sideways, turn degrees), as the kit builder places a drum
        // (poseAxis); the sizes as before. Was: the approved layout of 2026-11-25 .. 2026-12-09 (kicks in a V at
        // y 7, the Snare at 0, -14, 25, the rack toms over the kicks, the octobans tied in a square).
        const auto at = [] (double x, double y, double z, double f, double sd, double t) {
            KitPose p;
            p.x = x; p.y = y; p.z = z; p.forward = f; p.sideways = sd; p.turn = t;
            return std::make_pair (V3 { x, y, z }, poseAxis (p));
        };
        // each drum's size as a placed one's (its look: the shell's radius, the head's when larger, depth, lugs)
        const auto add = [&it] (int drum, std::pair<V3, V3> ca) {
            const DrumLook look = defaultLook (drum);
            DrumSpec s {};
            s.kind = look.kind;
            s.C = ca.first;
            s.axis = ca.second;
            s.r = (look.shellDiameter > 0 ? look.shellDiameter : look.diameter) / 2;
            s.headR = look.shellDiameter > 0 ? look.diameter / 2 : 0.0;
            s.d = look.depth;
            s.lugs = look.lugs;
            s.copper = look.copper;
            it.push_back ({ drum, s, look.kind == Kind::kick ? kKickDrawBack : 0.0 });
        };
        add (0, at (-19.0, -8.0, 11.5, 90, 20, 0));
        add (1, at (9.0, -8.5, 11.5, 90, -20, 0));
        add (2, at (-5.5, -13.0, 26.5, 6, 0, 0));        // the Snare
        add (3, at (-30.5, -32.0, 26.5, 4, 9, 6));      // the Popcorn Snare, 10"
        add (4, at (-27.0, -4.0, 35.5, 24, 8, 0));       // Toms 1-4
        add (5, at (-13.5, 0.5, 34.5, 24, 3, 0));
        add (6, at (2.0, 0.5, 35.5, 24, -3, 0));
        add (7, at (18.5, -1.0, 36.5, 24, -8, 0));
        add (8, at (23.0, -16.5, 26.5, 5, -7, 0));       // the floor toms
        add (9, at (33.0, -33.5, 26.5, 3, -8, 0));
        add (10, at (49.5, -41.5, 40.0, 4, -44, -8));    // the gong drum
        add (11, at (-45.0, -37.0, 39.0, 3, 47, 0));     // Octobans 1-4
        add (12, at (-44.5, -29.5, 39.0, 3, 47, 0));
        add (13, at (-40.0, -37.5, 34.0, 3, 47, 0));
        add (14, at (-39.5, -30.0, 34.0, 3, 47, 0));
        return it;
    }();
    return items;
}

std::vector<KitItem> buildLayout()
{
    const auto& k = kitNow();
    std::vector<KitItem> out;
    int kicks = 0;
    for (const auto& s : k.slots)
        kicks += s.active && typeLook (s.type).kind == Kind::kick ? 1 : 0;
    int spare = 0;
    for (int d = 0; d < kDrumCount; ++d)
    {
        const auto& slot = k.slots[(size_t) d];
        if (! slot.active)
            continue;
        const DrumLook look = typeLook (slot.type);
        KitItem item { d, {}, 0 };
        const auto shape = [&look] (DrumSpec& s) {
            s.kind = look.kind;
            s.r = (look.shellDiameter > 0 ? look.shellDiameter : look.diameter) / 2;
            s.headR = look.shellDiameter > 0 ? look.diameter / 2 : 0.0;
            s.d = look.depth;
            s.lugs = look.lugs;
            s.copper = look.copper;
        };
        const int di = defaultIndex (slot.key);
        if (slot.placed)
        {
            item.spec.C = { slot.pose.x, slot.pose.y, slot.pose.z };
            item.spec.axis = poseAxis (slot.pose);
            shape (item.spec);
            item.depthBias = look.kind == Kind::kick ? kKickDrawBack : 0;
            item.drawScale = slot.pose.size;
        }
        else if (look.kind == Kind::kick && kicks == 1)
        {
            // a lone bass drum straight ahead, right of the snare (the Kit 2 renders; Kris, 2026-12-10)
            item.spec.C = { 9, 7, 11.5 };
            item.spec.axis = { 0, -1, 0 };
            item.depthBias = kKickDrawBack;
            shape (item.spec);
        }
        else if (di >= 0)
        {
            // the default kit's place for its key: as drawn there, or another size of its kind in it
            for (const auto& it : defaultLayout())
                if (it.drum == di)
                    item = it;
            item.drum = d;
            if (slot.type != slot.key)
                shape (item.spec);
        }
        else
        {
            // not placed yet: beside the drums of its kind (the rack toms left of Tom 1, the floor toms right
            // of Floor Tom 2, a snare or the percussion in front on the left, a bass drum behind the others),
            // each further out than the last, until placed by hand
            const double n = (double) spare++;
            switch (look.kind)
            {
                case Kind::tom: item.spec.C = { -38.0 - 12.0 * n, 12, 33 }; item.spec.axis = { 0.16, -0.45, 1.0 }; break;
                case Kind::floor: item.spec.C = { 50.0 + 16.0 * n, -24, 21 }; item.spec.axis = { -0.12, -0.08, 1.0 }; break;
                case Kind::kick: item.spec.C = { -10.0 + 24.0 * n, 30, 11.5 }; item.spec.axis = { 0, -1, 0 }; item.depthBias = kKickDrawBack; break;
                default: item.spec.C = { -14.0 - 14.0 * n, -30, 24 }; item.spec.axis = { 0.12, -0.12, 1.0 }; break;
            }
            shape (item.spec);
        }
        out.push_back (item);
    }
    return out;
}
} // namespace

V3 defaultSnareAxis()
{
    for (const auto& it : defaultLayout())
        if (it.drum == 2)
            return it.spec.axis;
    return { 0, 0, 1 };
}

const std::vector<KitItem>& kitLayout()
{
    const auto& k = kitNow();
    return k.set ? k.items : defaultLayout();
}

V3 poseAxis (const KitPose& p)
{
    const double f = p.forward * kPi / 180, s = p.sideways * kPi / 180, t = p.turn * kPi / 180;
    const V3 a { std::sin (s), -std::sin (f) * std::cos (s), std::cos (f) * std::cos (s) };
    return { a.x * std::cos (t) - a.y * std::sin (t), a.x * std::sin (t) + a.y * std::cos (t), a.z };
}

KitPose poseOfSpec (const DrumSpec& s)
{
    const V3 a = normalised (s.axis);
    KitPose p;
    p.x = s.C.x;
    p.y = s.C.y;
    p.z = s.C.z;
    p.sideways = std::asin (std::clamp (a.x, -1.0, 1.0)) * 180 / kPi;
    p.forward = std::atan2 (-a.y, a.z) * 180 / kPi;
    return p;
}

KitPose drawnPose (int drum)
{
    const int k = kitItemForDrum (drum);
    return k >= 0 ? poseOfSpec (kitLayout()[(size_t) k].spec) : KitPose {};
}

DrumSpec kitSpec (const KitItem& item, double depthOffIn)
{
    DrumSpec s = item.spec;
    // an 18" bass drum (its Size switch; Kris, 2026-12-06): smaller, raised so its centre is where the 22"'s
    // is (2" off the floor, its pedal on the floor: the beater lands as far from the centre); 8 lugs a side
    // (the rack toms stay where they are)
    if (s.kind == Kind::kick && kickSmall (item.drum))
    {
        s.r = 9;
        s.lugs = 8;
        s.riser = 2;
    }
    if (depthOffIn != 0)
    {
        V3 a, u, v;
        basis (s.axis, a, u, v);
        s.d += depthOffIn;
        // a floor tom stands on its legs with its head at playing height: its bottom moves
        // (Kris, 2026-11-28), and so does the Snare on its stand (the piccolo); a rack tom rests
        // on the kick: its head moves
        // an octoban hangs from its stand by the top: its bottom moves too
        if (item.spec.kind != Kind::floor && item.spec.kind != Kind::snare && item.spec.kind != Kind::octo)
            s.C = s.C + depthOffIn * a;
    }
    return s;
}

namespace
{
const V3 kKitEye { tympanis::kKitEyeX, tympanis::kKitEyeY, tympanis::kKitEyeZ }, kKitAim { tympanis::kKitAimX, tympanis::kKitAimY, tympanis::kKitAimZ };
// Before (perspective): Kris, 2026-11-27, 95 % of the approved size (focal length 1480), centre 680, 575; 2026-12-07,
// 93.2 % of that for the octobans, centre 862, 605, eye (11, -128, 58); 2026-12-10 (the kit builder, CAM_3 of three):
// 95" behind the snare at kKitEye, focal length 1480 x 0.95 x 0.932 x 0.88 x 106.04 / 136.82 (about 894), centre
// 870, 600; BEHIND 83 % of that at 990, 584.
// the no-perspective scale (pixels an inch, design units), set so the default kit is drawn about as wide as it was
const double kKitPixelsPerIn = 10.1;
}

// No perspective (Kris, 2026-12-14, after his Offset3 kits: with the close camera, a drum further back and one higher
// looked the same, so a kit placed right in ABOVE looked wrong in BEHIND): the KIT page and BEHIND look along the same
// line as before (from kKitEye to kKitAim, 21 degrees down) from far away, every piece at one scale. Was: a perspective
// camera at kKitEye (CAM_3, Kris 2026-12-10), the focal lengths below.
namespace
{
constexpr double kOrthoFar = 4000;   // inches back along the line: its lines of sight all but parallel
Camera orthoKitCamera (double pixelsPerIn, double cx, double cy)
{
    const V3 back = normalised (kKitEye - kKitAim);
    Camera c (kKitAim + kOrthoFar * back, kKitAim, pixelsPerIn * kOrthoFar, cx, cy);
    c.ortho = kOrthoFar;
    return c;
}
}

int hardwareStyle()
{
    // the drawn hardware on (Kris, 2027-01-01: "Switch it on"): 71, the stands, legs and the remote hats with the floor
    // and its shadows; MODALIS_MOCK_HW picks another (0: none, 70: without the floor, the earlier mockups' numbers)
    const char* m = std::getenv ("MODALIS_MOCK_HW");
    return m != nullptr ? std::atoi (m) : 71;
}

static double gFitScale = 1.0, gFitTop = 232.0;   // (mockKitFit)
Camera kitCamera()
{
    // (Kris, 2027-01-01: "We cant have drawings cutoff"): with the drawn hardware (hardwareStyle 70, 71) the kit fitted to
    // the view, so the floor toms' and the snare stand's feet stay inside it
    const int hw = hardwareStyle();
    if (hw != 70 && hw != 71)
        return orthoKitCamera (kKitPixelsPerIn, 870, 600);
    // scaled about the line y = fitTop (mockKitFit), kept where it was
    const double cy = gFitTop + (572 - gFitTop) * gFitScale;
    return orthoKitCamera (kKitPixelsPerIn * gFitScale, 870, cy);
}
void mockKitFit (double scale, double top) { gFitScale = scale; gFitTop = top; }
double mockKitFitScale() { return gFitScale; }

Camera kitSideCamera (int side)
{
    constexpr double scale = 6.6, yMid = 7.5, zMid = 48.0, cx = 485.0 + scale * (yMid + 55.0), cy = 908.0 - scale * zMid;
    const double s = side < 0 ? -1.0 : 1.0;
    Camera c ({ 11.0 + s * kOrthoFar, yMid, zMid }, { 11.0, yMid, zMid }, scale * kOrthoFar, cx, cy);
    c.ortho = kOrthoFar;
    return c;
}

Camera kitAimCamera()
{
    return Camera ({ 11, -128, 58 }, kKitAim, 1480 * 0.95 * 0.932, 750 + 112, 605);
}

Camera kitEditCamera()
{
    return orthoKitCamera (kKitPixelsPerIn * 0.83, 990, 584);
}

int kitItemForDrum (int drum)
{
    const auto& items = kitLayout();
    for (size_t i = 0; i < items.size(); ++i)
        if (items[i].drum == drum)
            return (int) i;
    return -1;
}

} // namespace tympanis::ui::wire
