#pragma once

// The drum heads' grid: one design on every head and every page (from the LUGS mockup). The rings are a fixed
// distance apart on the head itself, the 13" head's radius in nine (0.72"), so a larger head has more of them;
// 36 spokes run from the first ring to the edge, none inside it, so nothing knots at the centre. The wireframe
// drums (HeadMesh) and the DRUM page's head control draw it. No JUCE.

#include <algorithm>
#include <cmath>

namespace tympanis::ui::wire
{
struct HeadGrid
{
    static constexpr double kRingPitch = 6.5 / 9.0;   // inches between rings
    static constexpr int kSpokes = 36;

    // The head's radius in this many equal steps: the rings at radius i / n, i = 1 .. n, the edge the last.
    // A 6" head 4, 10" 7, 13" 9, 16" 11, 22" 15, 24" 17.
    static int divisions (double radiusIn) noexcept
    {
        return std::max (3, (int) std::lround (radiusIn / kRingPitch));
    }
    // The ring the spokes start from, so they don't bunch toward the centre: the third on the bass drums, the second on
    // every other head, the gong drum's too (Kris, 2026-12-25; never the edge).
    static int spokesFrom (int n, bool bassDrum) noexcept { return std::min (bassDrum ? 3 : 2, n - 1); }
};
} // namespace tympanis::ui::wire
