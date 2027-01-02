#pragma once

// The KIT page's cymbals (docs/UI.md, "The KIT page's cymbals"; the approved layout of 2026-12-09).
// Cymbalis's wireframe cymbal (its JUCE-free model, shared/cymbal_ui: CymbalModel, CymbalHardware,
// used as it is) placed in the kit's world in inches and seen by the kit's camera, as lines for the
// drums' rasteriser (WireRaster); the hi-hat's pedal in the bass drum pedal's style; and the
// clearance check. Plain C++, no JUCE: WireView draws what this makes.
// Cymbalis's model places a cymbal only through its own Camera, so a few of its lines are written
// out here for the kit's camera: the pose (spin, tilt, lift), the round flash's size and
// brightness, the hit's angle, the hats' share of the wobble and the pedal's toe angle. They go
// once Cymbalis gives them without a camera (a finding for Cymbalis, 2026-12-09).

#include "DrumModel.h"

#include "CymbalModel.h" // Cymbalis's (shared/cymbal_ui)
#include "SlotTable.h"   // Cymbalis's (shared/cymbal): the presets and their shapes

#include <array>
#include <memory>
#include <vector>

namespace tympanis::ui::wire
{

// ---- The positions

// A place in the kit for a cymbal, tied to a kit cymbal (plugin/KitCymbals.h). Its axis is tilted
// from level (or from the Snare's axis: the hats) toward the camera by towardDeg, then leaned to
// the right by sideDeg; yawDeg turns the tilt's direction about the vertical (- clockwise seen from
// above: toward the kit's left). Whichever preset the kit cymbal plays is drawn at its true size at
// the same centre and angle.
struct CymbalPosition
{
    const char* name;     // the place, for reports
    int kitCymbal;        // 0-based: kit cymbal 1 is 0
    V3 centre;            // inches: the cymbal's centre, its rest plane at the bell's foot
    double towardDeg, sideDeg, yawDeg;
    bool fromSnare;       // tilted from the Snare's axis, not from level
    double depthBias;     // added to its depth in the drawing order (+ further back)
    bool pedal;           // the hi-hat's pedal goes with it, drawn while it plays a hi-hat
    bool pedalSet = false;      // its pedal placed on its own (the kit builder), at pedalAt
    double pedalX = 0, pedalY = 0, pedalHeading = 0;
    double drawScale = 1;       // its drawn size on the KIT page (the kit builder)
    bool cableSet = false;      // the remote hats' cable placed by hand: its three floor points (x, y pairs)
    std::array<double, 6> cable {};
};

// The positions, one table (Kris, 2026-12-09: these six; whether nine is still his to decide). Kit
// cymbals with no position still play, but are not drawn.
const std::vector<CymbalPosition>& cymbalPositions();
// The position a kit cymbal is drawn at, or -1.
int positionOfKitCymbal (int kitCymbal);
// The kit builder (2026-12-10): a kit cymbal placed by hand (its pose: centre; forward as towardDeg,
// sideways as sideDeg, turn as yawDeg) takes its default position's place, or is drawn at its own;
// not placed: its default position (none: not drawn). Message thread; until set, the default six.
struct KitCymbalPlace
{
    bool placed = false;
    KitPose pose;
    bool pedalPlaced = false;   // a hi-hat's pedal placed on its own: x, y and turn (its heading)
    KitPose pedal;
    bool cablePlaced = false;   // the remote hats' cable's three floor points placed by hand (x, y pairs)
    std::array<double, 6> cable {};
};
void setKitCymbalPlaces (const std::vector<KitCymbalPlace>& places);
// A kit cymbal's pose as drawn (its position's), or none (not drawn).
bool drawnCymbalPose (int kitCymbal, KitPose& out);
// The position's axis (the cymbal's normal), unit length.
V3 positionAxis (const CymbalPosition& p);

// The hi-hat's pedal: its posts on the floor at (x, y), the footboard heading headingDeg (0: toward
// the drummer, + turning the heel to the right), beside the left kick's pedal. No stand.
struct HiHatPedalPlace
{
    double x, y, headingDeg;
};
constexpr HiHatPedalPlace kHiHatPedal { -27.0, -14.5, 27.0 };   // Kris's default kit, 2026-12-15 (-12.5 on 12-14; -21.27, 1.2 before)
// The pedal of the hats at a position: kHiHatPedal where the default kit has its hats, and with them where
// they are moved or turned (the kit builder, Kris 2026-12-10: it goes with its cymbals).
HiHatPedalPlace hiHatPedalPlace (const CymbalPosition& p);
// The pedal drawn for a kit cymbal (its position has one and plays hats: playsHats), or false.
bool kitCymbalPedal (int kitCymbal, HiHatPedalPlace& out);

// ---- The drawing

// A preset's wireframe geometry (Cymbalis's), built the first time it is asked for and kept
// (message thread only): its cymbal, and the hi-hat's bottom cymbal (shape->lower[0]).
std::shared_ptr<const cymbalis::ui::wire::Geometry> cymbalGeometry (const cymbalis::ui::CymbalShape& shape);
// A preset's radius on its stand, inches: its shape's, or a stack's largest piece's (20" 13" 9" PRIMAL
// STACK: its 20" china, under its 9" bell, the preset's shape).
double cymbalRadius (const cymbalis::ui::CymbalShape& shape);

// A cymbal in the kit as it looks at one moment: what it hides behind it, its lines in two groups
// with what its hardware (and the hi-hat's top cymbal) hides between them, its outline for clicks,
// its flashes.
struct CymbalDrawing
{
    std::vector<std::vector<Pt>> hides;  // darkened 0.93 first: its rim's outline (the hats: the bottom cymbal's)
    std::vector<Segment> segments;       // its mesh and surface lines (the hats: the bottom cymbal's)
    std::vector<std::vector<Pt>> clears; // darkened 0.92 after them: the hardware's solids (the hats: the top cymbal's outline)
    std::vector<Segment> segments2;      // after the clears: the hardware (the hats: the top cymbal; its clutch and rod in more)
    // A stack (PRIMAL STACK): its pieces bottom up, the china in segments, the bottom hat after the
    // clears (its outline) in segments2, then each further piece as one more layer: what it hides
    // (darkened 0.92: its outline; last, the hardware's solids), then its lines. The hats: one more
    // layer, the clutch and rod (their solids, then their lines), over both cymbals.
    struct Layer
    {
        std::vector<std::vector<Pt>> clears;
        std::vector<Segment> segments;
    };
    std::vector<Layer> more;
    std::vector<Pt> silhouette;          // the outline, convex: a click inside selects it
    std::vector<HeadMesh::Flash> flashes; // added after the bloom
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0; // the lines' bounds, design units
};

// One kit cymbal at its position: its preset's geometry and the frames it is evaluated into. The
// hits are Cymbalis's (makeHit), from the processor's cymbal hit events; the hats' opening is the
// pedal's smoothed openness.
// The level of detail (docs/UI.md, "The KIT page's cymbals"): the mesh's rings and spokes (its
// 1-unit lines) drawn every n-th, n the smallest that keeps neighbouring lines about this many
// device pixels apart or more on average (Cymbalis's own view's density); the rim, the bell ring
// and the surface lines always. Where they already are, the full mesh.
constexpr double kMeshMinGapPx = 2.0;

class KitCymbalWire
{
public:
    // Drawn with the full mesh until setDetail says otherwise.
    KitCymbalWire (const CymbalPosition& position, int preset, const Camera& cam);

    int preset() const noexcept { return presetIndex; }
    bool hiHat() const noexcept { return lower != nullptr; }
    // The hats: where a remote unit's felt meets the bottom cymbal under its bell (inches), and the way down its axis.
    bool hiHatUnder (V3& top, V3& down) const noexcept;
    bool stack() const noexcept { return ! pieces.empty(); }
    double depth() const noexcept { return depthInOrder; }
    const cymbalis::ui::wire::Geometry& geometry() const noexcept { return *top; }

    // A hit as Cymbalis's page makes it from a hit event (HitTracker): its position (0 edge, 0.5
    // bow, 1 bell), velocity, stick and rim strike, at angle 45 degrees +- 12 at random (`random01`
    // in 0..1), 4 to 5 o'clock on the cymbal.
    // A stack (its rows struck on their own pieces, CymbalShape::stackRows): the row's piece at the
    // row's radius, as a bow or an edge hit, with the row's wobble of the whole stack (Cymbalis's
    // HitDisplay); `position` and `rim` unused there.
    cymbalis::ui::wire::Hit makeHit (double position, double velocity, bool shoulder, bool rim, double startMs, double random01, int row = 0) const;

    // The jingle rings (Cymbalis #134; Kris, 2026-12-26: in the kit view as Cymbalis draws them): each ring's switch and
    // its five pairs' shakes (0 at rest), as the kit cymbal's instrument gives them; drawn from the next draw on.
    // PRIMAL STACK's ring 0 on its 20" china and ring 1 on its top hat (Cymbalis's CymbalView::setJingles).
    static constexpr int kJingleRings = 2, kJinglePairs = 5;
    void setJingles (const std::array<bool, kJingleRings>& on, const std::array<float, kJingleRings * kJinglePairs>& shakes);

    // The cymbal at nowMs with these hits (the hats: open by `opening`, 0..1); sel 1: 35 % brighter
    // (selected on the KIT page). Returns whether a hit still moves it.
    bool draw (const cymbalis::ui::wire::Hit* hits, int numHits, double nowMs, double opening, double sel, CymbalDrawing& out);

    // The box (design units) the cymbal can reach while it moves (the wobble, the hats' lift, the
    // flashes and their bloom).
    void reach (float& x0, float& y0, float& x1, float& y1) const noexcept;

    // The mesh for drawing at `pxPerUnit` device pixels per design unit (kMeshMinGapPx); returns
    // whether it changed. Its rings and spokes kept: every ringStride-th and spokeStride-th (1: all);
    // the gaps between neighbouring rings and spokes at rest, design units (the median of the
    // rings' and of the spokes' at the rim; the top cymbal's).
    bool setDetail (double pxPerUnit);
    int ringStride() const noexcept { return topDetail.rings; }
    int spokeStride() const noexcept { return topDetail.spokes; }
    double ringGap() const noexcept { return topGaps.ring; }
    double spokeGap() const noexcept { return topGaps.spoke; }
    // The mesh's lines drawn (the 1-unit and 2-unit lines, both cymbals of the hats), for the tools.
    size_t meshSegments() const noexcept
    {
        size_t n = topMesh.segments.size() + lowerMesh.segments.size();
        for (const auto& p : pieces)
            n += p.mesh.segments.size();
        return n;
    }

private:
    int presetIndex;
    std::shared_ptr<const cymbalis::ui::wire::Geometry> top, lower;
    Camera cam;
    struct Place
    {
        V3 C, ex, ey, ez;
        double R;
        V3 world (double X, double Y, double Z) const { return C + R * (X * ex + Y * ey + Z * ez); }
    } place;
    // A piece of a stack at its own radius (its geometry's units are fractions of its R).
    Place placeOf (const cymbalis::ui::wire::Geometry& g) const
    {
        auto p = place;
        p.R = g.shape.R;
        return p;
    }
    double depthInOrder = 0;
    double pxPerR = 1;       // design units per cymbal radius on screen, across
    cymbalis::ui::wire::Frame frame, lowerFrame;
    std::vector<float> disp, lowerDisp;
    std::vector<Pt> at;
    std::vector<double> shade;
    float rx0 = 0, ry0 = 0, rx1 = 0, ry1 = 0;
    // The mesh lines drawn (indices into lineIndices / 2) and the vertices they use.
    struct Mesh
    {
        std::vector<int> segments;
        std::vector<std::uint32_t> vertices;
    };
    Mesh topMesh, lowerMesh;
    std::vector<Segment> lowerLines; // the hats' bottom cymbal never moves: its lines once
    struct Detail
    {
        int rings = 1, spokes = 1;
        bool operator== (const Detail& o) const noexcept { return rings == o.rings && spokes == o.spokes; }
    };
    struct Gaps
    {
        double ring = 0, spoke = 0; // design units
    };
    Detail topDetail, lowerDetail;
    Gaps topGaps, lowerGaps;
    // A stack's pieces under its top piece (CymbalShape::lower: the nearest first; PRIMAL STACK the
    // top hat, the bottom hat, the china), each at its height (CymbalShape::z), moved by every hit.
    struct Piece
    {
        std::shared_ptr<const cymbalis::ui::wire::Geometry> geo;
        cymbalis::ui::wire::Frame frame;
        std::vector<float> disp;
        Mesh mesh;
        Detail detail;
        Gaps gaps;
    };
    std::vector<Piece> pieces;
    // The jingle rings (setJingles): built when first switched on, each on its piece (1 + its index in pieces).
    std::array<bool, kJingleRings> jingleOn {};
    std::array<float, kJingleRings * kJinglePairs> jingleShakes {};
    std::array<std::shared_ptr<const void>, kJingleRings> rings {}; // cymbalis::ui::wire::JingleDrawing
    std::array<int, kJingleRings> ringPiece { -1, -1 };
    bool ringsBuilt = false;
    void addJingles (int piece, double seconds, CymbalDrawing& out) const;

    static Mesh meshFor (const cymbalis::ui::wire::Geometry& g, Detail detail);
    Gaps gapsOf (const cymbalis::ui::wire::Geometry& g) const;
    void addLines (const cymbalis::ui::wire::Geometry& g, const Mesh& mesh, const cymbalis::ui::wire::Frame& f, std::vector<Segment>& out);
    std::vector<Pt> rimOutline (const cymbalis::ui::wire::Geometry& g, const cymbalis::ui::wire::Frame& f) const;
    bool drawStack (const cymbalis::ui::wire::Hit* hits, int numHits, double nowMs, double sel, CymbalDrawing& out);
};

// The hi-hat's pedal, a remote (cable) pedal (Kris, 2026-12-15, his photos of Trick's Predator): the base plate,
// the footboard hinged at its back edge, at the front a crank and short link from the board's toe to a pulley that
// winds the cable, its guide wheel, block and ferrule (the sheathed cable not drawn yet). Its toe rises with the
// hats' opening, 8 degrees closed to 17 open. sel 1: 35 % brighter (the hats selected).
void drawHiHatPedal (const HiHatPedalPlace& place, const Camera& cam, double opening, double sel, std::vector<Segment>& out,
                     float& x0, float& y0, float& x1, float& y1);
// Its place in the drawing order.
double hiHatPedalDepth (const HiHatPedalPlace& place, const Camera& cam);
// Where the sheathed cable leaves it: the top of its ferrule, pointing up (inches).
V3 hiHatPedalCableEnd (const HiHatPedalPlace& place);

// MOCKUP (Kris, 2027-01-01, his photos of the remote hi-hat): the hats' remote unit under the bottom cymbal and its
// blue cable to the pedal. The unit hangs from `top` (where its felt meets the bottom cymbal) along `down`: the felt,
// a flange, the aluminium tube, its spring housing with the helical slots, a knurled ring, the cable's knurled nut
// and ferrule, the black sleeve; the cable (as the photos: blue, ribbed, long) hanging from it, swinging out past the
// unit to the floor, a wide sweep along the floor round to the pedal's front (`pedalForward`), up over and down into
// its ferrule (`cableEnd`), through `handles` if placed (remoteHatCable). `world`: its lines in inches too (the floor's
// shadows).
void addRemoteHatUnit (std::vector<Segment>& out, const Camera& cam, V3 top, V3 down, V3 cableEnd, V3 pedalForward, double floorZ,
                       const std::array<V3, 3>* handles = nullptr, std::vector<std::pair<V3, V3>>* world = nullptr);
// Its pedal's forward direction (away from the drummer, level).
V3 hiHatPedalForward (const HiHatPedalPlace& place);
// The cable's route, inches: from the unit's sleeve at U (hanging along d) to the pedal's ferrule, a smooth curve
// through three points on the floor (MOCKUP, Kris 2027-01-01: "cable to be able to be freely positioned while still
// being connected to the pedal and bottom portion"): where it touches down, its middle, where it comes to the
// pedal's front. `handles`: those three (x, y) as placed, or null for where they fall by themselves; `where`: the
// three as used.
std::vector<V3> remoteHatCable (V3 U, V3 d, V3 cableEnd, V3 pedalForward, double floorZ, const std::array<V3, 3>* handles,
                                std::array<V3, 3>* where = nullptr);
// The sleeve's end, where the cable leaves the unit, from `top` along `down`.
constexpr double kRemoteHatUnitLength = 10.35;
// A hats position's cable handles on the floor (z 0): as placed, or where they fall by themselves (the unit's top taken
// at the position's centre, its axis down: for EDIT KIT and ABOVE). Its route for ABOVE in `route` if asked.
std::array<V3, 3> hatCableHandles (const CymbalPosition& q, std::vector<V3>* route = nullptr);
// The handles as placed, for remoteHatCable (null: not placed).
const std::array<V3, 3>* placedCableHandles (const CymbalPosition& q, std::array<V3, 3>& store);

// ---- The clearance check (docs/UI.md): every cymbal at its position clears every drum and the
// other cymbals, at rest and swung 10 degrees in any direction about its centre; the cymbal taken
// 1" thick for its bell and bend, a drum its shell's radius plus 1.3" for its hoops and lugs (the
// mockup session's kitc.py).

struct ClearanceResult
{
    double rest = 0, swung = 0;          // inches; below 0: they touch
    int nearestRest = -1, nearestSwung = -1; // the nearest drum (KitMap.h index)
};
// A preset at a position against the kit's drums (its default layout).
ClearanceResult clearanceFromDrums (const CymbalPosition& p, int preset);
// Two cymbals at their positions, both swung: their nearest points (inches).
double clearanceBetween (const CymbalPosition& a, int presetA, const CymbalPosition& b, int presetB);

} // namespace tympanis::ui::wire
