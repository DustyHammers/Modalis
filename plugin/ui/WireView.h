#pragma once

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

#include "CymbalWire.h"
#include "DrumModel.h"
#include "UiAssets.h"
#include "WireRaster.h"

#include <array>
#include <limits>
#include <functional>
#include <memory>
#include <vector>

namespace tympanis::ui
{

class WireView final : public juce::Component, private juce::Timer
{
public:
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
    // kit: a strike on a kit cymbal, as its hit event gives it (position 0 edge .. 1 bell, engine
    // velocity, the stick, a rim strike): the cymbal moves and flashes as on Cymbalis's page.
    // random01: where round it lands (Cymbalis's 45 degrees give or take 12; 0.5: 45); -1: at random.
    void strikeCymbal (int kitCymbal, float position, float velocity, bool shoulder, bool rim, double ageSeconds = 0.0,
                       double random01 = -1.0);
    // kit: the selected kit cymbal, drawn 35 % brighter if highlight (a cymbal clicked); -1: none.
    void setCymbal (int kitCymbal, bool highlight);
    // kit: a click on a kit cymbal drawn (0-based).
    std::function<void (int kitCymbal)> onCymbalClicked;

    // For the tools and checks: the preset a kit cymbal is drawn with (-1: not drawn), a point inside
    // its outline (design units, the editor's), the hats' opening last drawn, the hi-hat pedal's
    // (-1: no pedal drawn), whether a kit cymbal is drawn highlighted.
    int cymbalPresetDrawn (int kitCymbal) const;
    juce::Point<float> cymbalPoint (int kitCymbal) const;
    float cymbalOpeningDrawn (int kitCymbal) const;
    float hiHatPedalOpeningDrawn() const;
    bool cymbalHighlighted (int kitCymbal) const;
    int movingCymbals() const;

    // For tools/modalis_snapshot: draws the current frame now, at this physical scale; the time
    // the last still drawing and the last moving frame took.
    void renderNow (float scale);
    double lastStillMs() const noexcept { return stillMs; }
    double lastFrameMs() const noexcept { return frameMs; }
    int activeHits() const noexcept { return numHits; }

    void paint (juce::Graphics& g) override;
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
    void drawFrame (double nowMs);
    juce::Rectangle<int> pixelBox (float x0, float y0, float x1, float y1, float margin) const;
    void boxCanvas (juce::Rectangle<int> box);
    std::vector<float> keepFor (size_t itemIndex, juce::Rectangle<int> box);
    void drawDrumLines (const wire::DrumDrawing& dr, bool withHead);
    void restore (juce::Rectangle<int> box);
    // Draws an item's moving head into the frame (over what is there, or over the still drawing);
    // returns the box it drew in.
    juce::Rectangle<int> overlay (size_t itemIndex, const ActiveHit* hits, int count, double nowMs, bool fromStill);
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
    void drawLayer (size_t itemIndex, double nowMs);
    void compose (juce::Rectangle<int> box);
    std::vector<juce::Rectangle<int>> updateCymbals (double nowMs);
    bool cymbalsAnimating() const;
    int itemOfKitCymbal (int kitCymbal) const;
    int hatPedalItem() const;
    bool layerSelected (const Item& it) const;

    const Assets& assets;
    const Mode mode;
    const juce::Rectangle<int> designArea;
    const bool placed = false;
    wire::Finish finish = wire::Finish::green;
    int shownDrum = 8;
    std::array<double, wire::kDrumCount> depthOff {};
    std::array<bool, wire::kDrumCount> snaresOff {};
    std::array<bool, wire::kDrumCount> woodHoops {};
    std::array<bool, wire::kDrumCount> calfHeads {}, feltBeaters {};
    std::array<double, wire::kDrumCount> beaterDrops {};

    float builtScale = 0.0f;
    bool needsBuild = true;
    std::vector<Item> items;           // kit: far first
    std::vector<std::uint8_t> base;    // RGB: the still drawing over the background (kit: without the cymbals' and pedal's lines)
    std::vector<std::uint8_t> still;   // base with the cymbals' layers and the selected kit drum brighter
    juce::Image frame;                 // still with the moving heads: what paint() shows
    int pw = 0, ph = 0;                // their size in pixels
    wire::Canvas canvas;
    std::vector<float> mask;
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
    wire::CymbalDrawing layerDrawing; // scratch: a cymbal's drawing for its layer

    std::array<ActiveHit, 16> hits {};
    int numHits = 0;
    std::vector<juce::Rectangle<int>> drawnBoxes; // moving heads drawn in the last frame
    juce::Random random;
    double stillMs = 0.0, frameMs = 0.0;

    static constexpr double kMoveMs = 2000.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WireView)
};

} // namespace tympanis::ui
