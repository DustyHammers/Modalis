#pragma once

#include <optional>

// The wireframe drums on the editor's pages (docs/UI.md): drawn in software (DrumModel,
// WireRaster) into an image the size of the view in physical pixels, then shown 1:1. The
// still part (shells, hardware, heads at rest, the bloom, over the background) is drawn once per
// drum, selection or size; after a hit only the struck head is drawn again, in its own box, at
// 30 Hz while it moves (2 s), then the timer stops. The message thread does all of it.
//
// The KIT page's cymbals (CymbalWire: Cymbalis's wireframe cymbal in the kit's world) and the
// hi-hat's pedal are drawn the same way, each in its own box over the still drawing without them:
// again at 30 Hz while a hit moves the cymbal (6 s) or the hats open or close.
//
//   drum:  the DRUM page's drum, in the area above the bottom row and left of the right column
//   small: the TUNING page's small drum, in the left column
//   kit:   the KIT page: the kit and its cymbals; a click on a drum or cymbal selects it
//   placed: a small view in an area of its own (the SETTINGS page's finishes), its drum framed in it
//
// What is drawn when (docs/UI.md, "The KIT page's cymbals": "When it is drawn"): the still drawing
// only when the layout changes (a drum's or a kit cymbal's settings, the finish, a preset, a kit
// cymbal on or off) or once a resize has finished (while the size changes the last image is shown
// scaled, and drawn again kResizeSettleMs after the last change; a new display scale at the same
// size at once); the moving heads at 30 Hz; the moving cymbals (and the hats' pedal) at 15 Hz, half
// of them each frame; each repaint only over the boxes drawn. The cymbals' layers and the moving
// heads due in a frame are drawn at once on the drawing threads (each job its own item: its
// wireframe, canvas and layer or head), the message thread drawing one and waiting for the others;
// then put into the frame, in order, and everything else, on the message thread.

#include "CymbalWire.h"
#include "DrumModel.h"
#include "UiAssets.h"
#include "WireRaster.h"

#include <array>
#include <atomic>
#include <limits>
#include <functional>
#include <memory>
#include <vector>

namespace tympanis::ui
{

class WireView final : public juce::Component, private juce::Timer
{
public:
    // The kit builder's edit mode, BEHIND: the kit drawn by wire::kitEditCamera (smaller, right of the
    // edit panel). projectKit: a point of the kit (inches) on the editor (design units), by the camera now.
    void setEditCamera (bool on);
    bool isEditCamera() const noexcept { return editCamera; }
    // The edit mode's side views (wire::kitSideCamera): +1 from the drummer's right, -1 from the left, 0 BEHIND.
    void setSideView (int side);
    int sideView() const noexcept { return side; }
    juce::Point<float> projectKit (double x, double y, double z) const;
    wire::Camera itemCamera (const wire::KitItem& item) const;   // a drum's camera at its drawn size
    enum class Mode
    {
        drum,
        small,
        kit
    };
    WireView (const Assets& assets, Mode mode);
    WireView (const Assets& assets, juce::Rectangle<int> areaIn); // a small view placed in areaIn
    ~WireView() override;

    static juce::Rectangle<int> area (Mode mode);

    // drum, small: the drum shown; kit: the selected drum (35 % brighter, unless highlight is false:
    // a drum selected by playing it is not highlighted, Kris 2026-11-28). KitMap.h index.
    void setDrum (int drum, bool highlight = true);
    int drum() const noexcept { return shownDrum; }

    // The shells' finish (the SETTINGS page); a change redraws the still drawing.
    void setFinish (wire::Finish f);
    // What shows behind the view when it is not on the page itself (the edit mode's FINISH panel): a flat
    // colour in place of the editor's background at the view's place. Its lines are judged against what
    // is really behind them; against the page's light spot instead, the darker finishes' lines were lost
    // (Kris, 2026-12-17). Call before the view is first drawn.
    void setBackdrop (juce::Colour c);
    wire::Finish currentFinish() const noexcept { return finish; }

    // Each drum's shell, inches deeper than drawn by default (Size on Toms 1-4; KitMap.h order).
    // A change redraws the still drawing (kit: the whole kit; drum, small: if the drum shown).
    void setDepths (const std::array<double, wire::kDrumCount>& offsetsIn);

    // The snares' SNARES switches (KitMap.h order; true: off): their throw-off levers follow.
    // A change redraws the still drawing (kit: the whole kit; drum, small: if the drum shown).
    void setSnaresOff (const std::array<bool, wire::kDrumCount>& offIn);
    void setWoodHoops (const std::array<bool, wire::kDrumCount>& woodIn);
    void kickSizesChanged();
    // Each drum's HEADS at CALFTONE and each kick's BEATER at FELT (KitMap.h order; Kris, 2026-12-05).
    // A change redraws the still drawing (kit: the whole kit; drum, small: if the drum shown).
    void setHeads (const std::array<bool, wire::kDrumCount>& calfIn, const std::array<bool, wire::kDrumCount>& feltIn);
    // The toms' lug turns (the LUGS page's plus LUG DETUNE's): their head grids tinted (mockup LUGTINT B)
    void setLugTurns (const std::array<wire::LugTurns, wire::kDrumCount>& turnsIn);
    // The kicks' Beater Height: each beater lowered this far (inches), KitMap.h index (the KIT page's
    // pedals and the DRUM page's).
    void setBeaterDrops (const std::array<double, wire::kDrumCount>& dropIn);

    // A strike on a drum: its head moves and flashes (drum: only if it is the drum shown; small:
    // never). rpos: 0 centre .. 1 edge. ageSeconds: how long ago it struck (tools).
    // beater: a kick's pedal: the hit lands straight up the head at rpos (where its beater is), not
    // near the drummer give or take 35 degrees
    // angleDev: how far round from the point nearest the drummer it landed (rad); NaN: give or take
    // 35 degrees at random
    void strike (int drum, float velocity, double rpos, double ageSeconds = 0.0, bool beater = false,
                 double angleDev = std::numeric_limits<double>::quiet_NaN());

    // kit: a click on a drum (KitMap.h index).
    std::function<void (int drum)> onDrumClicked;

    // kit: each kit cymbal's preset (cymbalis::kPresets index; -1: none, or the kit cymbal off), in
    // kit cymbal order. The kit cymbals with a position (CymbalWire.h) are drawn; a position whose
    // preset changed draws the new one at the same place (a rebuild).
    void setKitCymbals (const std::vector<int>& presets);
    // kit: a hi-hat's opening, 0 closed .. 1 open (the pedal's smoothed openness): its top cymbal
    // rises and its pedal's toe with it.
    void setCymbalOpening (int kitCymbal, float opening);
    // kit: a kit cymbal's jingle rings (PRIMAL STACK's two): each ring's switch and its five pairs' shakes (0 at rest),
    // as its instrument gives them; drawn as Cymbalis's page draws them (Cymbalis #134).
    void setCymbalJingles (int kitCymbal, const bool* ringOn, const float* shakes);
    // kit: a strike on a kit cymbal, as its hit event gives it (position 0 edge .. 1 bell, engine
    // velocity, the stick, a rim strike): the cymbal moves and flashes as on Cymbalis's page.
    // random01: where round it lands (Cymbalis's 45 degrees give or take 12; 0.5: 45); -1: at random.
    void strikeCymbal (int kitCymbal, float position, float velocity, bool shoulder, bool rim, double ageSeconds = 0.0,
                       double random01 = -1.0, int row = 0);
    // kit: the selected kit cymbal, drawn 35 % brighter if highlight (a cymbal clicked); -1: none.
    void setCymbal (int kitCymbal, bool highlight);
    // kit: a click on a kit cymbal drawn (0-based).
    std::function<void (int kitCymbal)> onCymbalClicked;
    std::function<void (int kitCymbal)> onHatPedalClicked;   // the edit mode (editCamera): a hi-hat's pedal clicked

    // For the tools and checks: the preset a kit cymbal is drawn with (-1: not drawn), a point inside
    // its outline (design units, the editor's), the hats' opening last drawn, the hi-hat pedal's
    // (-1: no pedal drawn), whether a kit cymbal is drawn highlighted.
    int cymbalPresetDrawn (int kitCymbal) const;
    juce::Point<float> cymbalPoint (int kitCymbal) const;
    float cymbalOpeningDrawn (int kitCymbal) const;
    float hiHatPedalOpeningDrawn() const;
    bool cymbalHighlighted (int kitCymbal) const;
    int movingCymbals() const;

    // For tools/modalis_snapshot: draws the current frame now (every moving cymbal), at this
    // physical scale; the time the last still drawing and the last moving frame took.
    void renderNow (float scale);
    // For tools/modalis_hosttest: the time the view draws at (ms on its clock; below 0: the real
    // time), whether its drawing threads are used, and the frame drawn.
    void setClockForTest (double nowMs) noexcept { testClockMs = nowMs; }
    void setDrawingThreadsForTest (bool on) noexcept { drawingThreads = on; }
    // The KIT page's cymbals drawn at n times the pixels and averaged down (antialiasing: lines
    // closer than a pixel read as a tone, not moire); 0: as kitSupersample() chooses. For the tools.
    static void setSupersampleForTest (int n) noexcept;
    // How many times the pixels the KIT page's cymbals are drawn at, for a still drawing made at
    // this many device pixels per design unit.
    static int kitSupersample (float scale) noexcept;
    // How many times the pixels the KIT page's drums are drawn at (1: the other pages).
    int drumSupersample() const noexcept;
    const juce::Image& frameForTest() const noexcept { return frame; }
    // The drums in the order the KIT page draws them (far first; a later one drawn over an earlier one).
    std::vector<int> drumDrawOrderForTest() const
    {
        std::vector<int> v;
        for (const auto& it : items)
            if (it.kind == ItemKind::drum) v.push_back (it.drum);
        return v;
    }
    double lastStillMs() const noexcept { return stillMs; }
    double lastFrameMs() const noexcept { return frameMs; }
    int activeHits() const noexcept { return numHits; }
    // For tools/modalis_uitiming: the still drawings and frames drawn since the last reset, and
    // their times (ms).
    struct DrawStats
    {
        int builds = 0, frames = 0, paints = 0;
        double buildMs = 0, frameMs = 0, frameMsMax = 0, paintMs = 0;
        float scale = 0; // the physical scale last drawn at
    };
    const DrawStats& drawStats() const noexcept { return stats; }
    void resetDrawStats() noexcept { stats = {}; stats.scale = builtScale; }

    void paint (juce::Graphics& g) override;
    void visibilityChanged() override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;

private:
    enum class ItemKind
    {
        drum,
        cymbal,   // kit: a cymbal at its position
        hatPedal  // kit: the hi-hat's pedal
    };
    struct Item
    {
        ItemKind kind = ItemKind::drum;
        int drum = -1;
        int kitIndex = -1;         // kit: index into wire::kitLayout()
        int position = -1;         // a cymbal, the hi-hat pedal: index into wire::cymbalPositions()
        double depth = 0.0;        // the drawing order: far first
        wire::DrumDrawing drawing;
        // MOCKUP (scratch): its hardware's lines, and where it meets the floor (its shadow)
        std::vector<wire::Segment> hw;
        wire::V3 floorAt {};
        double floorR = 0;
        bool hasFloor = false;
        wire::V3 hwTop {};          // MOCKUP: where its hardware meets it
        bool onRail = false;        // MOCKUP (style 23): hung on the rack's rail
        bool footOnKick = false;    // MOCKUP: its post stands on a bass drum (a rack tom's holder)
        std::vector<wire::Pt> cover;        // MOCKUP: its whole outline on the screen (both hoops' hull)
        std::vector<wire::V3> feet;         // MOCKUP: where its stand meets the floor (the ripples)
        bool octoShared = false;            // MOCKUP: an octoban on the shared stand
        std::vector<wire::V3> standPts;     // MOCKUP: points along its stand (which drums it would pass through)
        wire::V3 dBottom {}, dAx {};        // MOCKUP: a drum's body: its bottom head's centre, its axis, radius, depth
        double dR = 0, dD = 0;
        double standDepth = 0;              // MOCKUP: when its stand is drawn (behind every drum it passes)
        bool hasSpec = false;               // MOCKUP (51, 52): its spec and camera, for its reflection and shadow
        wire::DrumSpec mspec {};
        wire::Camera mcam {};
        std::vector<std::pair<wire::V3, wire::V3>> shadowLines;   // MOCKUP (52): its stand's lines, casting shadows
        std::vector<wire::Segment> hatUnit;   // MOCKUP (70, 71): the hats' remote unit and cable, drawn in the hats' turn
        juce::Rectangle<int> box;  // physical pixels in the view: where its moving head can be drawn
        bool keepReady = false;
        std::vector<float> keep;   // kit: what the drums in front leave of it, over `box`
        // kit, the kicks: the pedal's moving parts (the still drawing has its fixed parts), drawn
        // over the frame in their own box, at rest or swinging after a hit
        bool pedal = false;
        wire::DrumSpec pedalKick {};
        wire::Camera pedalCam {};   // the KIT page's camera, or the DRUM page's
        juce::Rectangle<int> pedalBox;
        bool pedalKeepReady = false;
        std::vector<float> pedalKeep;
        double pedalDrawn = 0.0;   // the swing last drawn
        // a cymbal, the hi-hat pedal: drawn in its own box over the still drawing without it (the
        // layer: its lines, bloomed, times what the items in front leave of it)
        wire::CymbalDrawing cymbal; // its drawing at rest (what it hides; its outline for clicks)
        std::vector<std::uint8_t> layer; // RGB over `box`
        bool layerSel = false;     // the layer drawn brighter (highlighted)
        bool wasMoving = false;    // moved in the last frame: drawn once more at rest
        int phase = 0;             // the frames it is drawn on while it moves: those with (tick & 1) == phase
        juce::Rectangle<int> content; // where its layer's lines were last drawn (in `box`; empty: nothing)
        double drawnOpening = 0.0; // the hats' opening last drawn
        // the hats: their top cymbal and its hardware rise with the opening, so what they hide is not
        // in the base: the kit's lines over `box` without it (and the background), and what the top
        // cymbal leaves of them at the opening last drawn
        std::vector<std::uint8_t> under, bgUnder;
        std::vector<float> topKeep;
    };
    // A kit cymbal position: the preset drawn there, its wireframe, its hits, the hats' opening.
    struct CymbalSlot
    {
        int preset = -1;
        std::unique_ptr<wire::KitCymbalWire> wire;
        std::array<cymbalis::ui::wire::Hit, cymbalis::ui::wire::kMaxHits> hits {};
        int numHits = 0;
        double opening = 0.0;
        std::array<bool, wire::KitCymbalWire::kJingleRings> jingleOn {};
        std::array<float, wire::KitCymbalWire::kJingleRings * wire::KitCymbalWire::kJinglePairs> jingleShakes {};
        bool jingleSwitched = false; // a ring switched on or off since last drawn
    };
    struct ActiveHit
    {
        int item;
        double startMs;
        double vel, rpos, angle;
        bool beater = false;
    };

    void timerCallback() override;
    void build (float scale);
    void applySelection();
    // A frame: the moving heads and pedals, the cymbals whose highlight changed, and the moving
    // cymbals: none, those due on this timer frame (half of them), or all of them.
    enum class Moving { none, half, all };
    void drawFrame (double nowMs, Moving cymbals = Moving::none);
    void repaintBoxes (const std::vector<juce::Rectangle<int>>& boxes);
    void countFrame() noexcept;
    double clockMs() const noexcept;
    juce::Rectangle<int> pixelBox (float x0, float y0, float x1, float y1, float margin) const;
    void boxCanvas (juce::Rectangle<int> box);
    std::vector<float> keepFor (size_t itemIndex, juce::Rectangle<int> box);
    void drawDrumLines (const wire::DrumDrawing& dr, bool withHead);
    void restore (juce::Rectangle<int> box);
    // An item's moving head: drawn (its hits at nowMs) into its own canvas, touching nothing else,
    // so heads are drawn at once on several threads; then into the frame on the message thread
    // (over what is there, or over the still drawing), the box it drew in returned.
    struct HeadWork
    {
        wire::Canvas canvas;
        wire::Canvas fine; // the head drawn at kitSupersample() times the pixels, then averaged down into canvas
        std::vector<wire::Segment> segs;
        std::vector<wire::HeadMesh::Flash> flashes;
        std::array<ActiveHit, 16> hits {};
        int count = 0;
        juce::Rectangle<int> box; // where the canvas is drawn (empty: nothing to draw)
    };
    HeadWork& headWorkFor (size_t itemIndex);
    void drawHead (size_t itemIndex, double nowMs, HeadWork& work) const;
    juce::Rectangle<int> blendHead (size_t itemIndex, const HeadWork& work, bool fromStill);
    // Runs the jobs at once: the first on this thread, the others on the drawing threads.
    void runAtOnce (std::vector<std::function<void()>>& jobs);
    int itemAt (juce::Point<float> designPoint) const;
    // kit: the pedals' moving parts over the frame: those swinging, and the others where a box
    // was just restored from the still drawing (drawing one again at the same swing changes nothing)
    double pedalSwingOf (size_t itemIndex, double nowMs) const;
    void drawPedal (size_t itemIndex, double swing);
    void drawPedals (const std::vector<juce::Rectangle<int>>& restored, double nowMs);
    // kit, the cymbals: their wireframes for the presets set; a cymbal's or the pedal's layer at
    // nowMs; the still drawing again over a box (the still drawing without them, their layers, the
    // highlighted drum); the cymbals and pedal that moved since the last frame drawn again, their
    // boxes returned; whether any still moves (or must be drawn again)
    void makeCymbalWires();
    // What a layer is drawn with (one per item: the layers due in a frame are drawn at once).
    struct LayerWork
    {
        wire::Canvas canvas;
        wire::Canvas fine; // the cymbal drawn at kitSupersample() times the pixels, then averaged down into canvas
        wire::CymbalDrawing drawing;
        std::vector<wire::Segment> segs;
        juce::Rectangle<int> changed; // the box the last drawing changed
    };
    // Draws a layer again into its item's layer (work.changed: only where its lines were or are);
    // touches nothing of the other items', so layers are drawn at once on several threads.
    void drawLayer (size_t itemIndex, double nowMs, LayerWork& work);
    // What these items' layers are drawn with, and what keeps them, made (on the message thread).
    void prepareLayers (const std::vector<size_t>& itemIndices);
    // The layers of these items drawn again (at once).
    void drawLayers (const std::vector<size_t>& itemIndices, double nowMs);
    void boxCanvas (wire::Canvas& c, juce::Rectangle<int> box) const;
    void compose (juce::Rectangle<int> box);
    // The cymbals and the pedal due this frame; after their layers are drawn, the still drawing
    // composed again over what they changed, those boxes returned.
    std::vector<size_t> cymbalsDue (double nowMs, Moving cymbals);
    std::vector<juce::Rectangle<int>> composeLayers (const std::vector<size_t>& itemIndices);
    bool cymbalsAnimating() const;
    int itemOfKitCymbal (int kitCymbal) const;
    int hatPedalItem() const;
    bool layerSelected (const Item& it) const;

    const Assets& assets;
    const Mode mode;
    const juce::Rectangle<int> designArea;
    const bool placed = false;
    std::optional<juce::Colour> backdrop;
    wire::Finish finish = wire::Finish::green;
    int shownDrum = 8;
    bool editCamera = false;
    int side = 0;
    wire::Camera kitCam() const;
    std::array<double, wire::kDrumCount> depthOff {};
    std::array<bool, wire::kDrumCount> snaresOff {};
    std::array<bool, wire::kDrumCount> woodHoops {};
    std::array<bool, wire::kDrumCount> calfHeads {}, feltBeaters {};
    std::array<wire::LugTurns, wire::kDrumCount> lugTurns {};
    std::array<double, wire::kDrumCount> beaterDrops {};

    float builtScale = 0.0f;
    bool needsBuild = true;
    // a resize: the scale it is now at (0: none pending), since when; whether the view has just been
    // shown (another page: its new size is drawn at once)
    float pendingScale = 0.0f;
    double pendingSince = 0.0;
    float builtLayout = 0.0f; // the editor's size the still drawing was made at (its scale)
    bool justShown = false;
    int tick = 0; // the timer's frames
    std::vector<Item> items;
    std::vector<wire::Segment> railSegs;   // MOCKUP (style 23): the rack's rail and legs           // kit: far first
    std::vector<float> insideKeep;     // drawDrumLines: 0 within a drum's opening, 1 elsewhere
    std::vector<std::uint8_t> base;    // RGB: the still drawing over the background (kit: without the cymbals' and pedal's lines)
    std::vector<std::uint8_t> bgRGB;   // RGB: the view's copy of the editor's background; a pixel still equal to it is left
                                       // transparent in `frame`, so the editor's own background shows there (no seam at the view's edges)
    std::vector<std::uint8_t> still;   // base with the cymbals' layers and the selected kit drum brighter
    juce::Image frame;                 // still with the moving heads: what paint() shows
    int pw = 0, ph = 0;                // their size in pixels
    wire::Canvas canvas;
    std::vector<float> mask;
    wire::Canvas fineCanvas;      // drawDrumLines: a drum at kitSupersample() times the pixels
    std::vector<float> fineMask;
    std::vector<wire::Segment> segs;
    std::vector<wire::HeadMesh::Flash> flashes;

    // kit: the selected drum, drawn 35 % brighter over the base
    int selItem = -1;
    bool highlight = true;   // kit: the selected drum drawn brighter
    wire::DrumDrawing selDrawing;
    juce::Rectangle<int> selBox;
    std::vector<std::uint8_t> selLayer; // RGB over selBox: the selected drum brighter

    // kit: the cymbals at their positions, the selected kit cymbal and whether it is highlighted
    std::vector<int> kitCymbalPresets;
    std::vector<CymbalSlot> cymbalSlots; // wire::cymbalPositions() order
    int shownCymbal = -1;
    bool cymbalHighlight = false;
    std::vector<std::unique_ptr<LayerWork>> layerWork; // per item (kit: the cymbals' and pedal's)
    std::vector<std::unique_ptr<HeadWork>> headWork;   // per item (the drums')
    std::unique_ptr<juce::ThreadPool> drawPool;        // made the first time two jobs are due at once
    std::atomic<int> jobsLeft { 0 };
    juce::WaitableEvent jobsDone;
    bool drawingThreads = true;
    double testClockMs = -1.0;

    std::array<ActiveHit, 16> hits {};
    int numHits = 0;
    std::vector<juce::Rectangle<int>> drawnBoxes; // moving heads drawn in the last frame
    juce::Random random;
    double stillMs = 0.0, frameMs = 0.0;
    DrawStats stats;

    static constexpr double kMoveMs = 2000.0;
    static constexpr double kResizeSettleMs = 250.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WireView)
};

} // namespace tympanis::ui
