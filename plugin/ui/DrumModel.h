#pragma once

// The wireframe drums (the approved mockup, docs/ui/tympanis_mockup.py, ported line for line):
// geometry, camera, colours and the head's motion after hits. Plain C++, no JUCE: WireView
// rasterises what this produces.
//
// Units: inches in the world (x to the right, y away from the drummer, z up); the screen is in
// design units of the 1536 x 1024 artwork. Colours are RGB 0..255 and may go above 255 (the
// bloom looks for lines brighter than 140; the final image clips at 255), as in the mockup.

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace tympanis::ui::wire
{

struct V3
{
    double x = 0, y = 0, z = 0;
};
inline V3 operator+ (V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline V3 operator- (V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline V3 operator* (V3 a, double k) { return { a.x * k, a.y * k, a.z * k }; }
inline V3 operator* (double k, V3 a) { return a * k; }
double dot (V3 a, V3 b);
V3 cross (V3 a, V3 b);
double length (V3 a);
V3 normalised (V3 a);

struct Rgb
{
    float r = 0, g = 0, b = 0;
};
inline Rgb operator+ (Rgb a, Rgb b) { return { a.r + b.r, a.g + b.g, a.b + b.b }; }
inline Rgb operator- (Rgb a, Rgb b) { return { a.r - b.r, a.g - b.g, a.b - b.b }; }
inline Rgb operator* (Rgb a, double k) { return { (float) (a.r * k), (float) (a.g * k), (float) (a.b * k) }; }

struct Pt
{
    float x = 0, y = 0;
};

// The mockup's Cam: a pinhole camera at `pos` looking at `look`, z up; focal length F (design
// units) and the screen position cx, cy of the line of sight.
struct Camera
{
    Camera() = default;
    Camera (V3 pos, V3 look, double F, double cx, double cy);
    // The mockup's orbit(): at `dist` from `target`, `elevDeg` above it, turned `azDeg` about z
    // (0: looking along +y).
    static Camera orbit (V3 target, double elevDeg, double dist, double F, double cx, double cy, double azDeg);

    Pt project (V3 p) const noexcept;
    double depth (V3 p) const noexcept { return dot (drawn (p) - pos, f); }
    // The same camera drawing every point scaled by s about c (a piece's drawn size about its place; Kris,
    // 2026-12-14: to make up for the perspective): its drawing only.
    Camera scaledAbout (V3 c, double s) const noexcept
    {
        Camera k = *this;
        k.about = c;
        k.scale = s;
        return k;
    }

    V3 pos, f, r, u;
    double F = 1000, cx = 0, cy = 0;
    // Above 0: no perspective (Kris, 2026-12-14): every point drawn as if this far in front of the camera, so a piece
    // is drawn at one size wherever it stands (F / ortho pixels an inch). Its eye stays where its lines of sight come
    // from (which faces show), far back along them.
    double ortho = 0;
    V3 about {};
    double scale = 1;
    V3 drawn (V3 p) const noexcept { return scale == 1 ? p : about + scale * (p - about); }
};

enum class Kind : std::uint8_t
{
    tom,
    floor,
    snare,
    kick,
    octo,
    gong,
    roto    // a roto-tom (Kris, 2026-12-11, mockup RT_B): no shell; die-cast hoop, clear head, cast frame, lower hoop
};

// One line segment on the screen. Side-layer segments (hardware just past the drum's
// silhouette) show only outside the drum's body hull.
struct Segment
{
    Pt a, b;
    Rgb c;
    float width; // design units: 1 or 2
    bool side;
};

// A hit on a head, for the head's motion and flash.
struct Hit
{
    double age;   // seconds since the strike
    double vel;   // 0..1
    double rpos;  // 0 centre .. 1 edge
    double angle; // radians, about the axis, from u
};

// The batter head's mesh (25 rings x 96 points), which flexes in its membrane modes after hits.
// A small head (the octobans' 6") draws every other ring and point, so its lines stay apart.
class HeadMesh
{
public:
    static constexpr int kRings = 25, kPoints = 96;

    // Lines of the mesh for these hits (none: at rest) into `out`; and the flash spots, as
    // centre (design units), radius and strength.
    struct Flash
    {
        Pt centre;
        float radius, strength;
    };
    void draw (const Hit* hits, int numHits, std::vector<Segment>& out, std::vector<Flash>& flashes) const;

    // The angle (about the axis, from u) of the head's point nearest the camera.
    double nearAngle() const noexcept { return near; }
    // The head's angle straight up (a kick's beater lands there).
    double upAngle() const noexcept { return up; }
    // Screen bounds of the mesh at rest, design units.
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    // On screen, the flex moves a point at most this far (design units) per unit of displacement.
    float flexReach = 0;
    // The spokes (the lines between rings) kept at least this far apart on screen at rest (design
    // units; 0: all drawn): toward the centre, between rings where they fall closer, every other one
    // stops, then every other of those, so they never knot at the centre (the view sets it).
    float minGap = 0;
    // The rings kept at least this far apart on screen at rest (design units, where they are closest:
    // across a head seen at an angle; 0: every ringStep-th drawn): every other one, or more, left out.
    float minRingGap = 0;
    // The mesh's plan as minRingGap and minGap choose it: the rings drawn (ring indices, the edge last) and the
    // spokes' step (in points) from each to the next one out.
    void meshPlan (std::vector<int>& rings, std::vector<int>& spokeSteps) const;
    // If given (the same length, the edge last): this plan drawn instead, and the mesh's lines this wide (design
    // units). The DRUM and TUNING pages take the KIT page's plan and its lines scaled up with the head, so a drum's
    // head is meshed alike on every page (Kris, 2026-12-19).
    std::vector<int> rings, spokeSteps;
    float lineWidth = 1;

private:
    friend struct DrumBuilder;
    Camera cam;
    V3 C, a, u, v;
    double r = 1;
    bool clear = false;
    double bright = 1;
    int ringStep = 1, pointStep = 1;
    int firstRing = 0;  // the first ring drawn (a roto-tom's clear head: none near the centre, no dot)
    bool calf = false;  // a CALFTONE head: the mesh in kCalf (Kris, 2026-12-05)
    bool ring = false;  // a calftone bass drum head's black felt and plastic ring round its edge
    double near = 0, up = 1.5707963267948966;
    std::vector<V3> rest; // kRings x kPoints
    std::vector<Pt> restScreen;
};

// A drum as the mockup's Drum: C the batter head's centre (the gong drum: its shell's top
// edge), the axis out of the batter head, radius r and depth d of the shell (inches), lugs per
// head. headR: the gong drum's head radius, larger than its shell's (0: the shell's).
struct DrumSpec
{
    Kind kind;
    V3 C;
    V3 axis;
    double r, d;
    int lugs;
    double headR = 0;
    bool snaresOff = false; // a snare: its throw-off's lever down (the SNARES switch off)
    bool woodHoops = false; // a snare: maple wood hoops; a rack or floor tom: purpleheart (their HOOPS switches)
    bool copper = false;    // the copper snare (mockup CU_C): rose gold copper shell, stainless hoops, cylinder lugs, flip-down throw-off
    bool calf = false;      // its HEADS at CALFTONE (Kris, 2026-12-05): the batter head's mesh light yellow-brown
    bool felt = false;      // a kick: its BEATER at FELT, the fleece beater on its pedal
    double beaterDrop = 0;  // a kick: its pedal's beater lowered this far (inches; its Beater Height)
    double riser = 0;       // a kick: raised this far off the floor, its pedal on the floor (the 18": 2", its centre as the 22"'s)
};

// A kick's beater on its batter head: how far from the centre it lands (a fraction of the head's
// radius), straight above it, with the beater lowered dropIn (Kris, 2026-11-29: it lands in one
// place; its height is the Beater Height parameter).
double beaterRadius (double headDiameterIn, double dropIn, double riserIn = 0);

// A drum drawn by a camera: its lines (without the batter head's mesh), the hull of its body
// (masks the side layer) and of its silhouette (the KIT page's clicks), what it hides on the KIT
// page (its shell and its hoops, convex pieces: the outline as drawn, Kris 2026-11-28), and
// the head mesh if the batter head faces the camera.
struct DrumDrawing
{
    std::vector<Segment> segments;
    std::vector<Pt> bodyHull, silhouette;
    std::vector<std::vector<Pt>> hides;
    // A drum with no bottom head (the gong drum, the octobans) whose open end faces the camera (Kris, 2026-12-14:
    // seen from that end it looked half drawn, a black hole): what shows inside it, the inner wall and the head's
    // underside, drawn only within the opening (its outline on the screen).
    std::vector<Segment> inside;
    std::vector<Pt> opening;
    bool headVisible = false;
    HeadMesh head;
    double depth = 0; // the KIT page's drawing order: far first
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0; // screen bounds of everything, design units
};

// The shells' finish (the SETTINGS page; a look, not a sound): British Racing Green lacquer,
// Antique Maple, or Brown Fade (deep red-brown at the batter end to amber at the bottom; Kris,
// 2026-11-28). Saved with the session, not a parameter.
enum class Finish
{
    green,
    natural,   // Antique Maple
    fade,      // Brown Fade
    violet     // Violet Shade
};

// sel: 1 for the selected drum on the KIT page (35 % brighter), else 0. The shell is drawn as
// the maple's grain (lines along its growth rings, the outer ply's diagonal seam on the
// camera's side) in the finish's colours.
DrumDrawing drawDrum (const DrumSpec& spec, const Camera& cam, double sel = 0.0, Finish finish = Finish::green);

// A bass drum pedal (the KIT page; the shape of Kris's photos of Trick Big Foot / Black Widow
// pedals, 2026-11-25), added to a drawing: clamped to a kick's batter hoop on the floor, the
// footboard toward the drummer. Fixed parts: the base plate (wide at the hoop, tapering to the
// heel), the hoop clamp and bumpers, the single post on the drummer's left with the axle's
// housing and knurled knob, the hub's dial ring, the heel hinge and its end caps. Moving parts:
// the flat footboard (13" x 2.75": full width, then a tongue on the right clear of the post; no
// logo), the toe link, the arc cam, the chain, the low spring and its lever, the beater (clamp,
// shaft, memory lock, the felt beater of the first mockup). swing: 0 at rest (beater back, toe
// up), 1 against the head (toe down).
enum class PedalParts { fixed, moving, all };
void addKickPedal (DrumDrawing& out, const DrumSpec& kick, const Camera& cam, double sel = 0.0, double swing = 0.0,
                   PedalParts parts = PedalParts::all);
// The beater's swing a time after a kick's hit: against the head at the hit, back at rest by 0.2 s.
double pedalSwing (double secondsSinceHit);

// ---- The drums of the plugin (KitMap.h order) as drawn on the DRUM and TUNING pages, and the kit.

// The default kit's drums (KitMap.h kDrums.size(); the editor checks they agree), and the kit's slots
// (KitMap.h kMaxDrums: a drum index is a slot; the kit builder, 2026-12-10).
constexpr int kDefaultDrumCount = 15;
constexpr int kDrumCount = 24;

// Where a drum or kit cymbal stands (KitMap.h Pose): its position (inches; a drum's batter head's
// centre) and its angles (degrees): tilted forward (toward the drummer) from level, then sideways (to
// the right), then turned about the vertical.
struct KitPose
{
    double x = 0, y = 0, z = 0, forward = 0, sideways = 0, turn = 0;
    double size = 1;   // its drawn size (tympanis::Pose::size)
};
// A slot of the kit as the editor draws it: its type (a KitMap.h type key), its key, and its pose when
// placed (not placed: the default kit's place for its key, a lone bass drum straight ahead right of the
// snare as in the Kit 2 renders, or else a spot in front).
struct KitSlot
{
    bool active = false;
    std::string type, key;
    bool placed = false;
    KitPose pose;
};
// The kit drawn (the DRUM, TUNING and KIT pages; kitLayout). Message thread. Until set: the default kit.
void setKit (const std::vector<KitSlot>& slots);
bool slotActive (int drum);

struct DrumLook
{
    Kind kind;
    double diameter, depth; // inches, as drawn and as the spec line under the DRUM box says
    int lugs;
    double shellDiameter = 0; // the gong drum's shell, under its larger head (0: the diameter)
    bool copper = false;      // the copper snare (Kris, 2026-12-12, mockup CU_C)
};
const DrumLook& drumLook (int drum);
// A bass drum's head at 18" (its Size switch; Kris, 2026-12-06): drawn 18 x 18 with 8 lugs a side, on the
// DRUM and KIT pages, the spec line and the title following (drumLook). Set from the message thread.
void setKickSmall (int drum, bool small);
bool kickSmall (int drum);

// The DRUM page's (and the TUNING page's) single drum: the drum at the origin, seen by the
// mockup's camera (34 degrees up, 70" away, turned 8 degrees), scaled to fit `maxW` x `maxH`
// design units and centred on `centre`. The gong drum is tilted toward the camera, as on its
// stand. depthOffIn: the shell this much deeper (or shallower) than drawn by default (Size on
// Toms 1-4; the camera stays on the default drum's middle). Scale: kit — one scale for every drum
// (the DRUM page, Kris 2026-11-25: the drums proportional to each other), the one that fits the
// largest with the toms at their deepest; own — this drum's, at its deepest (the TUNING page's
// small drum), so a change of depth shows as a longer or shorter shell.
struct Framed
{
    DrumSpec spec;
    Camera cam;
};
enum class Scale { kit, own };
Framed frameDrum (int drum, Pt centre, double maxW, double maxH, double depthOffIn = 0, Scale scale = Scale::own, bool woodHoops = false);

// The wood hoops (the HOOPS switches): on a snare, the maple wood hoops (Kris, 2026-11-28); on a rack or
// floor tom, purpleheart (Kris, 2026-12-05).
void setWoodHoops (DrumSpec& spec, bool on);
// The drum's HEADS and a kick's BEATER (Kris, 2026-12-05): calftone heads, the felt beater.
void setHeads (DrumSpec& spec, bool calf, bool felt);

// The KIT page: the drums drawn, in the approved layout (the octobans since 2026-12-07).
struct KitItem
{
    int drum;       // KitMap.h index
    DrumSpec spec;
    double depthBias; // the rack toms sit in front of the kicks they rest on
    double drawScale = 1; // its drawn size on the KIT page (its pose's size)
};
const std::vector<KitItem>& kitLayout();
// A kit item with its shell depthOffIn deeper (a rack tom: its bottom stays where it rests on the
// kick; the head moves along the axis, down when shallower; Kris, 2026-11-25; a floor tom: its head
// stays at playing height and its bottom moves; Kris, 2026-11-28).
DrumSpec kitSpec (const KitItem& item, double depthOffIn);
Camera kitCamera();
// The camera the kit cymbals' angles were set against (their towardDeg leans toward it; the KIT page's
// camera until 2026-12-10), kept so the cymbals' angles stay as approved whatever the KIT page's camera.
Camera kitAimCamera();
// The KIT page's camera in the kit builder's edit mode, BEHIND (mockup KB_B, approved 2026-12-10): the kit
// smaller (83 %) and right of the edit panel; the same eye and aim, so every angle is drawn as before.
Camera kitEditCamera();
// The kit builder's side views (Kris, 2026-12-14, mockup approved): the kit from the drummer's right (side +1: the throne
// on the left) or left (-1: the throne on the right), level, no perspective, at the ABOVE plan's scale (6.6 an inch),
// in the plan's place on the page: back / front across (y -55 .. 70), height up (the floor 70 above the plan's
// bottom, 100" at its top).
Camera kitSideCamera (int side);
// The default kit's Snare's axis, where it stands in the default kit (the hats' tilt is set from it).
V3 defaultSnareAxis();
// The kit item a drum is drawn as, or -1.
int kitItemForDrum (int drum);
// A pose's axis (unit), and a spec's pose (turn 0: the axis's tilt as forward, then sideways).
V3 poseAxis (const KitPose& p);
KitPose poseOfSpec (const DrumSpec& s);
// The drum's pose as drawn now (its kit item's).
KitPose drawnPose (int drum);

} // namespace tympanis::ui::wire
