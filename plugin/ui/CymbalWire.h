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
};

// The positions, one table (Kris, 2026-12-09: these six; whether nine is still his to decide). Kit
// cymbals with no position still play, but are not drawn.
const std::vector<CymbalPosition>& cymbalPositions();
// The position a kit cymbal is drawn at, or -1.
int positionOfKitCymbal (int kitCymbal);
// The position's axis (the cymbal's normal), unit length.
V3 positionAxis (const CymbalPosition& p);

// The hi-hat's pedal: its posts on the floor at (x, y), the footboard heading headingDeg (0: toward
// the drummer, + turning the heel to the right), beside the left kick's pedal. No stand.
struct HiHatPedalPlace
{
    double x, y, headingDeg;
};
constexpr HiHatPedalPlace kHiHatPedal { -21.27, 1.2, 27.0 };

// ---- The drawing

// A preset's wireframe geometry (Cymbalis's), built the first time it is asked for and kept
// (message thread only): its cymbal, and the hi-hat's bottom cymbal (shape->lower).
std::shared_ptr<const cymbalis::ui::wire::Geometry> cymbalGeometry (const cymbalis::ui::CymbalShape& shape);

// A cymbal in the kit as it looks at one moment: what it hides behind it, its lines in two groups
// with what its hardware (and the hi-hat's top cymbal) hides between them, its outline for clicks,
// its flashes.
struct CymbalDrawing
{
    std::vector<std::vector<Pt>> hides;  // darkened 0.93 first: its rim's outline (the hats: the bottom cymbal's)
    std::vector<Segment> segments;       // its mesh and surface lines (the hats: the bottom cymbal's)
    std::vector<std::vector<Pt>> clears; // darkened 0.92 after them: the hardware's solids (the hats: the top cymbal's outline too)
    std::vector<Segment> segments2;      // after the clears: the hardware (the hats: the top cymbal, its clutch and rod)
    std::vector<Pt> silhouette;          // the outline, convex: a click inside selects it
    std::vector<HeadMesh::Flash> flashes; // added after the bloom
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0; // the lines' bounds, design units
};

// One kit cymbal at its position: its preset's geometry and the frames it is evaluated into. The
// hits are Cymbalis's (makeHit), from the processor's cymbal hit events; the hats' opening is the
// pedal's smoothed openness.
// Whether the kit cymbals' meshes are thinned at the kit's size (every other ring and spoke, as the
// octobans draw; the rim and bell lines kept). Off (Kris, 2026-12-09): the full mesh, as the
// approved mockups (docs/UI.md, "The KIT page's cymbals").
constexpr bool kThinKitCymbals = false;

class KitCymbalWire
{
public:
    KitCymbalWire (const CymbalPosition& position, int preset, const Camera& cam, bool thin = kThinKitCymbals);

    int preset() const noexcept { return presetIndex; }
    bool hiHat() const noexcept { return lower != nullptr; }
    double depth() const noexcept { return depthInOrder; }
    const cymbalis::ui::wire::Geometry& geometry() const noexcept { return *top; }

    // A hit as Cymbalis's page makes it from a hit event (HitTracker): its position (0 edge, 0.5
    // bow, 1 bell), velocity, stick and rim strike, at angle 45 degrees +- 12 at random (`random01`
    // in 0..1), 4 to 5 o'clock on the cymbal.
    cymbalis::ui::wire::Hit makeHit (double position, double velocity, bool shoulder, bool rim, double startMs, double random01) const;

    // The cymbal at nowMs with these hits (the hats: open by `opening`, 0..1); sel 1: 35 % brighter
    // (selected on the KIT page). Returns whether a hit still moves it.
    bool draw (const cymbalis::ui::wire::Hit* hits, int numHits, double nowMs, double opening, double sel, CymbalDrawing& out);

    // The box (design units) the cymbal can reach while it moves (the wobble, the hats' lift, the
    // flashes and their bloom).
    void reach (float& x0, float& y0, float& x1, float& y1) const noexcept;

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

    static Mesh meshFor (const cymbalis::ui::wire::Geometry& g, bool thin);
    void addLines (const cymbalis::ui::wire::Geometry& g, const Mesh& mesh, const cymbalis::ui::wire::Frame& f, std::vector<Segment>& out);
    std::vector<Pt> rimOutline (const cymbalis::ui::wire::Geometry& g, const cymbalis::ui::wire::Frame& f) const;
};

// The hi-hat's pedal (in the bass drum pedal's style, addKickPedal's parts and sizes): the base
// plate, two posts with the axle's housing across them, the sprocket, the chain to the toe, the
// footboard hinged at the heel, the pull rod's stub. Its toe rises with the hats' opening, 4 degrees
// closed to 20 open (as Cymbalis). sel 1: 35 % brighter (the hats selected).
void drawHiHatPedal (const HiHatPedalPlace& place, const Camera& cam, double opening, double sel, std::vector<Segment>& out,
                     float& x0, float& y0, float& x1, float& y1);
// Its place in the drawing order.
double hiHatPedalDepth (const HiHatPedalPlace& place, const Camera& cam);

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
