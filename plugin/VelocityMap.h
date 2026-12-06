#pragma once

// A drum's VELOCITY MAP (Kris, 2026-12-06, mockups approved): two curves over the incoming velocity
// and a rim-shot threshold, saved with the session (not parameters).
//
//   strength  the velocity the drum is struck with, before Velocity Sensitivity (which then shapes
//             it as it shapes any hit): x and y in velocity 1 .. 127. Standard: y = x.
//   strike    where the stick lands, as an offset from the drum's Strike Position (the knob moves
//             the whole curve; the sum stops at centre 0 and edge 0.95). Standard: 0 everywhere.
//   rimFrom   a head note at this velocity and up plays the drum's rim shot at that velocity;
//             0: off (standard). Replaces Rim Shots by Velocity's fixed 120.
//
// Both curves go through their points smoothly: monotone cubic (Fritsch-Carlson), so a curve never
// overshoots past a point. Each has a point at velocity 1 and one at 127 (they move up and down
// only); the points in between are freely added.

#include <algorithm>
#include <cmath>
#include <vector>

namespace tympanis
{

// exactly equal (without -Wfloat-equal's complaint: these are stored values, compared as such)
inline bool sameValue (float a, float b) noexcept { return ! (a < b) && ! (b < a); }

struct VelPoint
{
    float x = 1, y = 0;
    bool operator== (const VelPoint& o) const noexcept { return sameValue (x, o.x) && sameValue (y, o.y); }
};

// The curve through pts (sorted by x, at least two) at x.
inline float evalVelCurve (const std::vector<VelPoint>& pts, float x) noexcept
{
    const size_t n = pts.size();
    if (n == 0) return 0;
    if (n == 1 || x <= pts.front().x) return pts.front().y;
    if (x >= pts.back().x) return pts.back().y;
    size_t i = 0;
    while (i + 2 < n && x > pts[i + 1].x) ++i;
    const auto slope = [&] (size_t k) { return (pts[k + 1].y - pts[k].y) / (pts[k + 1].x - pts[k].x); };
    // the tangent at point k: the end segments' slopes at the ends, flat at a turn, else the
    // harmonic mean of the two slopes
    const auto tangent = [&] (size_t k) {
        if (k == 0) return slope (0);
        if (k == n - 1) return slope (n - 2);
        const float a = slope (k - 1), b = slope (k);
        return a * b <= 0 ? 0.0f : 2.0f / (1.0f / a + 1.0f / b);
    };
    const float h = pts[i + 1].x - pts[i].x, t = (x - pts[i].x) / h, t2 = t * t, t3 = t2 * t;
    return (2 * t3 - 3 * t2 + 1) * pts[i].y + (t3 - 2 * t2 + t) * h * tangent (i)
         + (-2 * t3 + 3 * t2) * pts[i + 1].y + (t3 - t2) * h * tangent (i + 1);
}

struct VelocityMap
{
    static constexpr float kStrikeMax = 0.95f; // the Strike Position's range, 0 .. 0.95

    std::vector<VelPoint> strength { { 1, 1 }, { 127, 127 } };
    std::vector<VelPoint> strike { { 1, 0 }, { 127, 0 } };
    int rimFrom = 0;

    bool strengthIsStandard() const noexcept
    {
        return std::all_of (strength.begin(), strength.end(), [] (const VelPoint& p) { return sameValue (p.y, p.x); });
    }
    bool strikeIsFlat() const noexcept
    {
        return std::all_of (strike.begin(), strike.end(), [] (const VelPoint& p) { return sameValue (p.y, 0.0f); });
    }
    bool isStandard() const noexcept { return strengthIsStandard() && strikeIsFlat() && rimFrom == 0; }
    bool operator== (const VelocityMap& o) const noexcept { return strength == o.strength && strike == o.strike && rimFrom == o.rimFrom; }

    // Sorted, whole velocities, no two points at one velocity, the ends at 1 and 127, values in range.
    void sanitise()
    {
        const auto fix = [] (std::vector<VelPoint>& pts, float lo, float hi, float endDefault0, float endDefault1) {
            for (auto& p : pts)
            {
                p.x = std::clamp (std::round (p.x), 1.0f, 127.0f);
                p.y = std::isfinite (p.y) ? std::clamp (p.y, lo, hi) : 0.0f;
            }
            std::stable_sort (pts.begin(), pts.end(), [] (const VelPoint& a, const VelPoint& b) { return a.x < b.x; });
            pts.erase (std::unique (pts.begin(), pts.end(), [] (const VelPoint& a, const VelPoint& b) { return sameValue (a.x, b.x); }), pts.end());
            if (pts.empty() || ! sameValue (pts.front().x, 1.0f)) pts.insert (pts.begin(), { 1, pts.empty() ? endDefault0 : pts.front().y });
            if (! sameValue (pts.back().x, 127.0f)) pts.push_back ({ 127, pts.size() == 1 ? endDefault1 : pts.back().y });
        };
        fix (strength, 1.0f, 127.0f, 1.0f, 127.0f);
        fix (strike, -kStrikeMax, kStrikeMax, 0.0f, 0.0f);
        rimFrom = rimFrom <= 0 ? 0 : std::clamp (rimFrom, 1, 127);
    }
};

} // namespace tympanis
