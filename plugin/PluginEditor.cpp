#include "PluginEditor.h"
#include "ui/CymbalTab.h"
#include "ui/FaceOn.h"
#include "VelocityMapWindow.h" // Cymbalis's (shared/cymbal_ui)
#include "CymbalSpec.h"       // Cymbalis's (shared/cymbal): the cymbals' spec rows

#include <cmath>
#include <optional>
#include <iterator>

namespace tympanis::ui
{

// A setting by id (TympanisProcessor::parameter: Main Volume, Snare Buzz, or a drum's own setting,
// no longer a host parameter: Kris, 2026-12-10), and a slider attached to it.
juce::RangedAudioParameter* findSetting (const juce::AudioProcessorValueTreeState& st, const juce::String& id)
{
    return static_cast<const TympanisProcessor&> (st.processor).parameter (id);
}
std::unique_ptr<juce::SliderParameterAttachment> makeSettingAttachment (const juce::AudioProcessorValueTreeState& st, const juce::String& id,
                                                                         juce::Slider& slider)
{
    auto* p = findSetting (st, id);
    return p != nullptr ? std::make_unique<juce::SliderParameterAttachment> (*p, slider) : nullptr;
}

namespace
{
// Font sizes and letter spacing (Cymbalis's).
constexpr float kHeaderSize = 17.1f;
constexpr float kRowSize = 15.6f;
// SETTINGS: the MIDI MAP (DRUM FINISH and VELOCITY moved to the edit mode and the DRUM page, Kris 2026-12-17); the
// page scrolls under the header, from y kSettingsTop, its content settingsHeight tall
constexpr int kSettingsTop = 84, kSettingsLeft = 430;
// SETTINGS: the MIDI MAP at the page's top since DRUM FINISH moved to the edit mode's FINISH (Kris, 2026-12-17): every
// position below 292 higher than with DRUM FINISH above it (its band at 392, the grid's rows from 492)
constexpr int kMapUp = 292;
constexpr float kScrollBarX = 1516.0f, kScrollBarTop = 100.0f, kScrollBarBottom = 1186.0f;
constexpr float kBoxValueSpacing = 3.2f;
constexpr float kBoxValueLeft = 12.0f;
constexpr float kNoteValueSpacing = 1.0f;
constexpr float kPopupSpacing = 2.5f;

// The pages' common parts (as the approved mockups).
// The DRUM page's and tuning view's left column (Kris, 2026-12-06, mockup approved): the drum box and the
// TUNING / VELOCITY MAP buttons left-aligned on the title's x 36, the DRUM label and the spec line centred
// over the box; label, box, spec line and buttons 40 apart (the drum box was at 61,371, the label at 348,
// the spec line at 452, the buttons at 490 and 540). The tuning view's small drum under them: WireView.cpp.
const juce::Rectangle<int> kDrumBox (36, 342, 277, 62);
const juce::Rectangle<int> kTuneButton (36, 495, 277, 38), kVelMapButton (36, 573, 277, 38);
// The CYMBAL tab's VELOCITY MAP window: Cymbalis's window in Cymbalis's place (its kMapWindow), over the cymbal, which the
// shared page's cymbal area shares with Cymbalis's editor
const juce::Rectangle<int> kCymbalMapWindow (466, 104, 700, 636);
constexpr float kDrumLabelY = 290.0f;     // its ink top
constexpr float kLeftColumnMidX = 36.0f + 277.0f * 0.5f;       // the box's middle
// The TUNING page's left column (Kris, 2026-11-27): the DRUM box (with its label), the spec line and
// the small drum spaced evenly between the tabs (their line at y 234) and the logo (ink from y 935),
// about 97 apart; the DRUM page keeps the column as it was.
// the tuning view's left column as the DRUM page's (Kris, 2026-12-06: the DRUM label and box were 17
// higher there and the spec line at 512, before TUNING  > and VELOCITY MAP  > came under it)
const juce::Rectangle<int> kChannelBox (1404, 30, 110, 36);
// The KIT page's SELECTED, its name and NOT SHOWN IN THE KIT YET (right-aligned on 1514)
const juce::Rectangle<int> kSelectedArea (700, 96, 836, 76);
// The CYMBAL tab (Kris, 2026-12-09, mockups Modalis_CYMBAL_nova, _nova_dropdown, _hihat): Cymbalis's
// cymbal page's groups at Cymbalis's places, the hi-hat's pedal 8 units lower than Cymbalis's (48,594),
// clear of VELOCITY MAP  >; under the CYMBAL box the preset's spec rows, as Cymbalis (paintCymbalPage)
// the shared page's remote pedal (Cymbalis #140: Modalis's KIT page pedal, 324 x 125) where Kris approved it (mockup B,
// 2026-12-25): its ink's left edge on x 36 with the left column, centred at rest between VELOCITY MAP's bottom (532) and
// the logo's ink top (935); (48, 602, 228, 146) until the pin move to Cymbalis 438003d
const juce::Rectangle<int> kCymbalPedalArea (34, 661, 324, 125);
// the SIZZLE and JINGLES panels (Cymbalis #134, 312 x 310; on the rides with a sizzle chain, on PRIMAL STACK): in the left
// column as Cymbalis places them in its own (15 left of the pedal's place, its top 22 under VELOCITY MAP; Cymbalis's
// (44, 584) with its column's ink on x 61 and VELOCITY MAP's bottom at 562); no preset shows a panel and the pedal
const juce::Rectangle<int> kCymbalPanelArea (19, 554, 312, 310);
constexpr float kChannelLabelRight = 1384.0f;
constexpr float kTabTop = 208.0f,   // 258 until 2026-11-27 (Kris: the header higher, a little tighter)
                kTabLeft = 36.0f, kTabGap = 30.0f, kTabSpacing = 3.3f;
constexpr float kLogoSize = 43.2f;                  // 10 % under the mockup's 48 (Kris, 2026-11-27)
constexpr float kLogoLeft = 36.0f, kLogoMidY = 950.0f; // left-aligned with the title and the tabs
const juce::String kCopyright (juce::CharPointer_UTF8 ("\xc2\xa9 2027"));  // under the signature (Kris, 2026-12-31)
constexpr float kCopyrightSize = 12.0f, kCopyrightSpacing = 1.5f, kCopyrightGap = 12.0f;

// DRUM page: the note rows' tops, the note boxes.
constexpr std::array<int, 3> kRowTop { 140, 220, 300 };
const juce::Rectangle<int> kNoteBox (1424, 0, 66, 25);
constexpr float kKnobLabelAbove = 97.0f; // a knob's label's ink top, above its centre
constexpr float kKnobEndBelow = 77.0f;   // its end labels' ink top, below its centre
constexpr float kKnobEndSide = 73.0f;    // and their centres, each side

// TUNING page: the rows' tops, the slider, the number box, the reset arrow.
// The drum's rows are 56 apart (9 on the snares; Kris, 2026-11-26, layout A), the WHOLE KIT rows 62.
constexpr int kTuneFirstRow = 160, kTuneRowStep = 62, kDrumRowStep = 56;
constexpr int kKitBandTop = 682, kKitFirstRow = 742, kButtonsY = 892;
constexpr float kSliderX0 = 640.0f, kSliderX1 = 1236.0f;
constexpr float kThumbRadius = 7.0f;
const juce::Rectangle<int> kNumberBox (1256, -3, 104, 24); // y relative to the row's top
constexpr float kResetX = 1384.0f;

const juce::String kEmDash = juce::String::fromUTF8 ("\xe2\x80\x94");
const juce::String kDot = juce::String::fromUTF8 ("\xc2\xb7");
const juce::String kTimes = juce::String::fromUTF8 ("\xc3\x97");

float capBaseline (const juce::Font& f, juce::Rectangle<float> area)
{
    return area.getCentreY() + inkBounds (f, "H").getHeight() * 0.5f;
}

void drawValue (juce::Graphics& g, const juce::Font& f, const juce::String& text, juce::Rectangle<float> area, juce::Colour c)
{
    const auto b = inkBounds (f, text);
    drawInkText (g, f, text, { area.getCentreX() - b.getWidth() * 0.5f, capBaseline (f, area) + b.getY() }, c);
}

void drawValueLeft (juce::Graphics& g, const juce::Font& f, const juce::String& text, juce::Rectangle<float> area, juce::Colour c)
{
    drawInkText (g, f, text, { area.getX(), capBaseline (f, area) + inkBounds (f, text).getY() }, c);
}

// `text` with its ink's top at y: left from x, centred on x, or ending at x.
enum class Anchor { left, centre, right };
void drawAt (juce::Graphics& g, const juce::Font& f, const juce::String& text, float x, float y, juce::Colour c, Anchor anchor = Anchor::left)
{
    if (text.isEmpty())
        return;
    const auto b = inkBounds (f, text);
    const float left = anchor == Anchor::left ? x : (anchor == Anchor::centre ? x - b.getWidth() * 0.5f : x - b.getWidth());
    drawInkText (g, f, text, { left, y }, c);
}

void drawTriangle (juce::Graphics& g, juce::Point<float> topLeft)
{
    juce::Path p;
    p.addTriangle (topLeft, topLeft.translated (13.0f, 0.0f), topLeft.translated (6.5f, 9.0f));
    g.setColour (palette::arrow);
    g.fillPath (p);
}

void drawBoxOutline (juce::Graphics& g, juce::Rectangle<int> r, juce::Colour c, int thickness = 2)
{
    g.setColour (c);
    g.drawRect (r, thickness);
}

juce::String sizeText (double inches)
{
    return juce::String (inches, std::abs (inches - std::round (inches)) < 1e-6 ? 0 : 1) + "\"";
}

juce::String drumTitle (const TympanisProcessor& processor, int d)
{
    return juce::String (processor.drumInfo (d).name).toUpperCase() + "  " + kDot + "  " + sizeText (wire::drumLook (d).diameter);
}

// depthIn: the shell's depth played (Size on Toms 1-4 and the floor toms), < 0: as drawn by default.
// The spec line's rows (Kris, 2026-12-15): the size; the shell; the hoops and lugs (the lugs with the size when
// the hoops' row is too wide for the box); the roto-toms one row
juce::StringArray drumSpecRows (int d, double depthIn, const juce::Font& font, float width)
{
    auto look = wire::drumLook (d);
    if (depthIn > 0)
        look.depth = depthIn;
    const juce::String sep = "  " + juce::String (kDot) + "  ";
    const juce::String lugs = juce::String (look.lugs) + " LUGS";
    if (look.kind == wire::Kind::roto)
        return { sizeText (look.diameter) + " ROTO-TOM" + sep + juce::String (look.lugs) + " RODS" };
    // the maple shells 9-ply, 5 mm thick (the snares, the toms, the gong drum) and 7 mm for the bass drums (Kris, 2027-01-01)
    juce::String size = sizeText (look.diameter) + " " + kTimes + " " + sizeText (look.depth), hoops = "DIE-CAST ZINC HOOPS";
    juce::String shell = look.kind == wire::Kind::kick ? "7MM 9-PLY MAPLE SHELL" : "5MM 9-PLY MAPLE SHELL";
    if (look.copper)
    {
        shell = "2MM SEAMLESS COPPER SHELL";
        hoops = "LASER-CUT STAINLESS STEEL HOOPS";
    }
    else if (look.shellDiameter > 0) // the gong drum: its head is larger than its shell
        size = sizeText (look.diameter) + " HEAD ON A " + sizeText (look.shellDiameter) + " " + kTimes + " " + sizeText (look.depth);
    else if (look.kind == wire::Kind::octo)
        shell = "5MM FIBERGLASS SHELL";
    if (inkBounds (font, hoops + sep + lugs).getWidth() <= width)
        return { size, shell, hoops + sep + lugs };
    return { size + sep + lugs, shell, hoops };
}

const char* artLabel (Art a)
{
    switch (a)
    {
        case Art::Head: return "HEAD";
        case Art::Rim: return "RIM SHOT";
        case Art::Side: return "SIDE STICK";
    }
    return "";
}

juce::String levelText (float v)
{
    return v <= TympanisProcessor::kLevelMinDb + 1e-3f ? juce::String ("-inf") : juce::String (v, 1) + " dB";
}
} // namespace

// =====================================================================================
// A knob drawn by the plugin: knob A (Cymbalis #129, Kris, 2026-12-19): no body and no pointer, four faint lathe rings
// round the centre, the position arc (Cymbalis's, UI_SPEC section 6) and a white dot on the arc where the knob stands.
// Vertical drag, double-click resets, no mouse wheel. Drawn in design units under the editor's transform, so it is sharp
// at every size and on Retina screens. The component is 156 square so the dot's glow is never cut; only the 128 square
// in its middle takes the mouse.
// The DRUM page's PAN knob carries the drum's WIDTH (Kris, 2026-12-27, mockup WIDTH_in_PAN E, the filled wedge): inside
// the lathe rings a wedge from the centre out to the rings' edge, pointing where the knob stands, its half-angle 45
// degrees x the width (100 %: a quarter of the circle; 200 %: a half moon; 0 %: a thin line, mono), a soft bronze fill
// brightest at its edge with the rings showing through. A vertical drag that starts inside the rings sets WIDTH (the
// knob's own sensitivity: 300 units the whole range); outside them, on the arc, PAN as before; a double-click inside
// the rings resets WIDTH, outside PAN.
class Knob final : public juce::Slider
{
public:
    explicit Knob (bool isBipolar) : bipolar (isBipolar)
    {
        setSliderStyle (juce::Slider::RotaryVerticalDrag);
        setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        setMouseDragSensitivity (300);
        setScrollWheelEnabled (false);
    }
    static constexpr int margin = 14;
    static constexpr int size = 128 + 2 * margin;

    bool hitTest (int x, int y) override { return getLocalBounds().reduced (margin).contains (x, y); }

    // the slider the wedge shows and a drag inside the rings sets (the drum's <key>_width), or none
    void setWidthSlider (juce::Slider* w) { widthSlider = w; repaint(); }
    static constexpr float kWidthReach = 48.0f;   // the wedge's radius, the rings' edge; a press within 50 drags WIDTH

    void mouseDown (const juce::MouseEvent& e) override
    {
        widthDrag = widthSlider != nullptr && e.position.getDistanceFrom (getLocalBounds().toFloat().getCentre()) <= kWidthReach + 2.0f;
        if (! widthDrag) { juce::Slider::mouseDown (e); return; }
        widthGesture.emplace (*widthSlider);
        widthFrom = widthSlider->getValue();
        pressY = e.position.y;
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! widthDrag) { juce::Slider::mouseDrag (e); return; }
        const double range = widthSlider->getMaximum() - widthSlider->getMinimum();
        widthSlider->setValue (widthFrom + (double) (pressY - e.position.y) / 300.0 * range, juce::sendNotificationSync);
        repaint();
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! widthDrag) { juce::Slider::mouseUp (e); return; }
        widthGesture.reset();
        widthDrag = false;
        repaint();
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (widthSlider == nullptr || e.position.getDistanceFrom (getLocalBounds().toFloat().getCentre()) > kWidthReach + 2.0f)
        {
            juce::Slider::mouseDoubleClick (e);
            return;
        }
        if (widthSlider->isDoubleClickReturnEnabled())
        {
            juce::Slider::ScopedDragNotification n (*widthSlider);
            widthSlider->setValue (widthSlider->getDoubleClickReturnValue(), juce::sendNotificationSync);
        }
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        // p: the knob's position 0-1, which places the dot and lights the arc
        const float p = (float) juce::jlimit (0.0, 1.0, valueToProportionOfLength (getValue()));
        const auto c = getLocalBounds().toFloat().getCentre();
        paintRings (g, c);
        if (widthSlider != nullptr)
            paintWidth (g, c, -kSweep + 2.0f * kSweep * p, (float) widthSlider->getValue());
        paintArc (g, c, -kSweep, kSweep, [] (float) { return palette::arcTrack; });
        const auto gold = [] (float t) { return palette::arcDark.interpolatedWith (palette::arcBright, juce::jlimit (0.0f, 1.0f, t)); };
        if (bipolar)
            paintArc (g, c, 0.0f, 2.0f * kSweep * (p - 0.5f), [&gold] (float a) { return gold (std::abs (a) / kSweep); });
        else
            paintArc (g, c, -kSweep, -kSweep + 2.0f * kSweep * p, [&gold] (float a) { return gold ((a + kSweep) / (2.0f * kSweep)); });
        paintDot (g, onCircle (c, kRadius, -kSweep + 2.0f * kSweep * p));
    }

    // The white dot with its two glow discs (knob A's, also the DRUM page's strike dot).
    static void paintDot (juce::Graphics& g, juce::Point<float> at)
    {
        const auto disc = [&g, at] (float r, juce::Colour col) { g.setColour (col); g.fillEllipse (at.x - r, at.y - r, 2 * r, 2 * r); };
        disc (14.0f, palette::dotGlow.withAlpha (0.08f));
        disc (9.0f, palette::dotGlow.withAlpha (0.22f));
        disc (5.0f, palette::dot);
    }

private:
    static constexpr float kRadius = 63.0f, kWidth = 2.5f, kSweep = 150.0f;
    juce::Slider* widthSlider = nullptr;
    bool widthDrag = false;
    double widthFrom = 1.0;
    float pressY = 0;
    std::optional<juce::Slider::ScopedDragNotification> widthGesture;

    // the width wedge (mockup E): from the centre to the rings' edge, centred on `towards` (degrees clockwise from 12
    // o'clock), half-angle 45 x w; filled bronze-gold from 5 % at the centre to 42 % at its edge, outlined at 55 %
    static void paintWidth (juce::Graphics& g, juce::Point<float> c, float towards, float w)
    {
        const float half = 45.0f * juce::jlimit (0.0f, 2.0f, w);
        if (half < 1.0f)
        {
            g.setColour (palette::arcBright.withAlpha (0.85f));
            g.drawLine (juce::Line<float> (c, onCircle (c, kWidthReach, towards)), 2.0f);
            return;
        }
        juce::Path wedge;
        wedge.startNewSubPath (c);
        wedge.addCentredArc (c.x, c.y, kWidthReach, kWidthReach, 0.0f, juce::degreesToRadians (towards - half),
                             juce::degreesToRadians (towards + half), false);
        wedge.closeSubPath();
        g.setGradientFill (juce::ColourGradient (palette::arcBright.withAlpha (0.05f), c, palette::arcBright.withAlpha (0.42f),
                                                 c.translated (kWidthReach, 0.0f), true));
        g.fillPath (wedge);
        g.setColour (palette::arcBright.withAlpha (0.55f));
        g.strokePath (wedge, juce::PathStrokeType (1.0f, juce::PathStrokeType::mitered));
    }

    // Knob A's four lathe rings round the centre: radii 20, 29, 38, 47, 0.7 wide, bronze at 18, 22, 26, 30 %.
    static void paintRings (juce::Graphics& g, juce::Point<float> c)
    {
        constexpr float radii[4] = { 20.0f, 29.0f, 38.0f, 47.0f }, alpha[4] = { 0.18f, 0.22f, 0.26f, 0.30f };
        static_assert (wire::kDefaultDrumCount == (int) kDrums.size() && wire::kDrumCount == kMaxDrums, "plugin/ui/DrumModel.h kDefaultDrumCount and kDrumCount must match KitMap.h");
        for (int i = 0; i < 4; ++i)
        {
            g.setColour (palette::bronze.withAlpha (alpha[i]));
            g.drawEllipse (c.x - radii[i], c.y - radii[i], 2 * radii[i], 2 * radii[i], 0.7f);
        }
    }

    static juce::Point<float> onCircle (juce::Point<float> c, float radius, float degrees)
    {
        const float a = juce::degreesToRadians (degrees);
        return { c.x + radius * std::sin (a), c.y - radius * std::cos (a) };
    }

    // The arc from `from` to `to` (degrees clockwise from 12 o'clock), its colour changing
    // along it a degree at a time, clipped to the stroked arc (Cymbalis's paintArc).
    template <typename ColourAt>
    static void paintArc (juce::Graphics& g, juce::Point<float> c, float from, float to, ColourAt colourAt)
    {
        const float lo = std::min (from, to), hi = std::max (from, to);
        if (hi - lo < 1.0e-3f)
            return;
        juce::Path arc, line;
        arc.addCentredArc (c.x, c.y, kRadius, kRadius, 0.0f, juce::degreesToRadians (lo), juce::degreesToRadians (hi), true);
        juce::PathStrokeType (kWidth, juce::PathStrokeType::curved, juce::PathStrokeType::butt).createStrokedPath (line, arc);
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (line);
        const int steps = std::max (1, (int) std::ceil (hi - lo));
        const float step = (hi - lo) / (float) steps;
        const float reach = kRadius + kWidth;
        for (int i = 0; i < steps; ++i)
        {
            const float a0 = i == 0 ? lo - 1.0f : lo + step * (float) i;
            const float a1 = i == steps - 1 ? hi + 1.0f : lo + step * ((float) i + 1.5f);
            juce::Path wedge;
            wedge.startNewSubPath (c);
            wedge.lineTo (onCircle (c, reach, a0));
            wedge.lineTo (onCircle (c, reach, a1));
            wedge.closeSubPath();
            g.setColour (colourAt (lo + step * ((float) i + 0.5f)));
            g.fillPath (wedge);
        }
    }

    const bool bipolar;
};

// =====================================================================================
// The DRUM page's head, seen straight on (Kris, 2026-12-19, mockups DRUM_v2): STRIKE POSITION as a white dot on a line
// from the head's centre up to its rim, HIT VARIATION as the ring of the head the hits land in, with a handle on its
// outer edge, and each played hit flashed where it landed. On the bass drums, BEATER HEIGHT: the dot on the short line
// where the beater lands (-2 .. 0": 2.6 .. 4.6" above the centre, to scale), no ring (they have no Hit Variation).
// One size for every drum (radius kR). It drives the DRUM page's own sliders for those settings, kept bound and hidden,
// so the parameters, their gestures and double-click defaults are as with the knobs.
class HeadControl final : public juce::Component, private juce::Timer
{
public:
    static constexpr float kR = 119.0f;               // the head's radius, design units (Kris: one size, ~10 % under Tom 3's)
    static constexpr float kPadX = 40.0f, kRightRoom = 120.0f, kTop = 60.0f, kBottom = 60.0f;
    static constexpr float kVarShown = 0.4f;          // Hit Variation drawn magnified: 100 % shows +-0.4 R (to scale: +-0.3")

    explicit HeadControl (const Assets& a) : assets (a) { setInterceptsMouseClicks (true, false); }

    static juce::Rectangle<int> boundsFor (juce::Point<float> centre)
    {
        return juce::Rectangle<float> (centre.x - kR - kPadX, centre.y - kR - kTop, 2 * kR + kPadX + kRightRoom, 2 * kR + kTop + kBottom)
            .toNearestInt();
    }

    // strike: Strike Position's slider (0 .. 0.95 of the radius) or, on a bass drum, Beater Height's (-2 .. 0");
    // variation: Hit Variation's (none on a bass drum)
    void setDrum (int drumIdx, bool woodHoops, bool calftone, int lugCount, bool isKick, double diameterIn, juce::Slider* strike,
                  juce::Slider* variation)
    {
        drumIndex = drumIdx; wood = woodHoops; calf = calftone;
        lugs = lugCount; kick = isKick; sizeIn = diameterIn; strikeSlider = strike; varSlider = variation;
        hits.clear();
        repaint();
    }
    // the drum's lug turns: its head grid tinted (mockup LUGTINT B)
    void setLugTurns (const wire::LugTurns& t)
    {
        if (wire::sameTurns (t, turns)) return;
        turns = t;
        repaint();
    }

    // a head hit: where it landed (radius / the head's) and how far round from where it was aimed (rad)
    void addHit (float rpos, float angle)
    {
        if (kick || rpos < 0 || ! isVisible())
            return;
        hits.push_back ({ rpos, angle, juce::Time::getMillisecondCounterHiRes() });
        if (hits.size() > 24)
            hits.erase (hits.begin());
        if (! isTimerRunning())
            startTimerHz (30);
        repaint();
    }

    juce::Point<float> centre() const { return { kPadX + kR, kTop + kR }; }
    double strikeValue() const { return strikeSlider != nullptr ? strikeSlider->getValue() : 0.0; }
    double variationValue() const { return varSlider != nullptr ? varSlider->getValue() : 0.0; }
    // where the dot is drawn, as a fraction of the radius above the centre
    float dotR() const
    {
        if (kick) return (float) ((4.6 + strikeValue()) / (0.5 * sizeIn));
        return (float) strikeValue();
    }
    juce::Point<float> dotPoint() const { return centre().translated (0.0f, -dotR() * kR); }
    enum class Drag { none, strike, variation };
    // Hit Variation's handle: on its ring's outer edge at 9 o'clock, off the dot's line (Kris, 2026-12-25: above the dot the
    // two overlapped at low variation and one could not be reached), and at least 18 units from the dot (the dot near the
    // centre: a little out from the ring's edge)
    float handleRadius() const
    {
        const float b = dotR() * kR;
        return juce::jmax (juce::jmin (1.0f, ringOuter()) * kR, std::sqrt (juce::jmax (0.0f, 18.0f * 18.0f - b * b)));
    }
    juce::Point<float> handlePoint() const { return centre().translated (-handleRadius(), 0.0f); }
    // which a press at p takes: the handle or the dot, the nearer when both are in reach; elsewhere on the head the dot
    Drag dragAt (juce::Point<float> p) const
    {
        if (kick || varSlider == nullptr) return Drag::strike;
        const float dh = p.getDistanceFrom (handlePoint()), dd = p.getDistanceFrom (dotPoint());
        return dh <= 9.0f && (dd > 10.0f || dh < dd) ? Drag::variation : Drag::strike;
    }
    float ringOuter() const { return dotR() + kVarShown * (float) variationValue(); }
    float ringInner() const { return juce::jmax (0.0f, dotR() - kVarShown * (float) variationValue()); }

    void paint (juce::Graphics& g) override
    {
        const auto c = centre();
        // the drum straight on, as the wireframe drums are drawn (FaceOn.h): its die-cast (or wood) hoop, its lugs and
        // its head's grid, the same as on every page
        const float ppu = g.getInternalContext().getPhysicalPixelScaleFactor();
        if (face.drum != drumIndex || std::abs (face.pixelsPerUnit - ppu) > 1e-3f || face.woodHoops != wood || face.calf != calf
            || ! wire::sameTurns (face.lugTurns, turns))
            face = drawFaceOn (drumIndex, kR, ppu, wood, calf, turns);
        g.setOpacity (1.0f);
        g.drawImage (face.image, face.area.translated (c.x, c.y));
        const auto endFont = assets.font (kRowSize - 2.1f, 2.2f);
        const auto leader = [&] (float y, const juce::String& text) {
            g.setColour (palette::secondary.withAlpha (0.7f));
            juce::Path dash; dash.startNewSubPath (c.x + 8.0f, y); dash.lineTo (c.x + kR + 22.0f, y);
            juce::Path dashed; const float d[2] = { 2.0f, 3.0f }; juce::PathStrokeType (0.8f).createDashedStroke (dashed, dash, d, 2);
            g.fillPath (dashed);
            drawAt (g, endFont, text, c.x + kR + 28.0f, y - 5.0f, palette::secondary);
        };
        if (kick)
        {
            const float y0 = c.y - kR * (float) (2.6 / (0.5 * sizeIn)), y1 = c.y - kR * (float) (4.6 / (0.5 * sizeIn));
            g.setColour (palette::rowOutline); g.fillRect (c.x - 2.0f, y1, 4.0f, y0 - y1);
            leader (y0, juce::String::fromUTF8 ("\xe2\x88\x92" "2\"")); leader (y1, "0");
        }
        else
        {
            // the line from the centre to the rim
            juce::Path line; line.startNewSubPath (c.x, c.y); line.lineTo (c.x, c.y - kR);
            juce::Path dashed; const float d[2] = { 3.0f, 3.0f }; juce::PathStrokeType (1.0f).createDashedStroke (dashed, line, d, 2);
            g.setColour (palette::secondary.withAlpha (0.9f)); g.fillPath (dashed);
            leader (c.y, "CENTER"); leader (c.y - kR, "RIM");
            // Hit Variation: the ring the hits land in (+-2 spreads, drawn magnified), its outer edge's handle
            const float r0 = ringInner() * kR, r1 = juce::jmin (1.0f, ringOuter()) * kR;
            if (r1 - r0 > 0.5f)
            {
                juce::Path ring;
                ring.addEllipse (c.x - r1, c.y - r1, 2 * r1, 2 * r1);
                if (r0 > 0.5f) ring.addEllipse (c.x - r0, c.y - r0, 2 * r0, 2 * r0);
                ring.setUsingNonZeroWinding (false);
                g.setColour (palette::arcBright.withAlpha (0.13f)); g.fillPath (ring);
                for (const float r : { r0, r1 })
                    if (r > 0.5f)
                    {
                        juce::Path edge; edge.addEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
                        juce::Path de; const float dd[2] = { 2.0f, 3.0f }; juce::PathStrokeType (0.9f).createDashedStroke (de, edge, dd, 2);
                        g.setColour (palette::arcBright.withAlpha (0.55f)); g.fillPath (de);
                    }
            }
            const auto h = handlePoint();
            g.setColour (palette::arcBright.withAlpha (dragging == Drag::variation ? 1.0f : 0.9f));
            g.drawEllipse (h.x - 4.0f, h.y - 4.0f, 8.0f, 8.0f, 1.4f);
            // the played hits, fading over a second: at their radius (offset from the aim magnified as the ring is) and angle
            const double now = juce::Time::getMillisecondCounterHiRes();
            const double sd = tympanis::Drum::hitSpreadR (variationValue(), sizeIn);
            const float mag = sd > 1e-6 ? (float) (kVarShown * variationValue() / (2.0 * sd)) : 0.0f;
            for (const auto& hit : hits)
            {
                const float age = (float) ((now - hit.t) / 1000.0);
                if (age >= 1.0f) continue;
                const float r = juce::jlimit (0.0f, 1.0f, dotR() + (hit.rpos - (float) strikeValue()) * mag) * kR;
                const auto at = c.translated (r * std::sin (hit.angle), -r * std::cos (hit.angle));
                g.setColour (palette::dotGlow.withAlpha (0.8f * (1.0f - age)));
                g.fillEllipse (at.x - 3.2f, at.y - 3.2f, 6.4f, 6.4f);
            }
        }
        g.setColour (palette::secondary); g.fillEllipse (c.x - 2.0f, c.y - 2.0f, 4.0f, 4.0f);
        Knob::paintDot (g, dotPoint());

        // the title above (the value while the dot is dragged), Hit Variation's value below
        const auto f = assets.font (kHeaderSize, 3.3f);
        juce::String title = kick ? "BEATER HEIGHT" : "STRIKE POSITION";
        if (dragging == Drag::strike && strikeSlider != nullptr)
            title = kick ? juce::String (strikeSlider->getValue(), 2) + "\""
                         : juce::String (juce::roundToInt (strikeSlider->getValue() * 100.0)) + "% TO RIM";
        drawAt (g, f, title, c.x, c.y - kR - 43.0f, palette::knobLabel, Anchor::centre);
        if (! kick)
            drawAt (g, assets.font (kRowSize - 2.6f, 2.2f), "HIT VARIATION  " + juce::String (juce::roundToInt (variationValue() * 100.0)) + " %",
                    c.x, c.y + kR + 30.0f, dragging == Drag::variation ? palette::openOutline : palette::secondary, Anchor::centre);
    }

    bool hitTest (int x, int y) override
    {
        const auto p = juce::Point<float> ((float) x, (float) y);
        return p.getDistanceFrom (centre()) <= kR + 16.0f || dragAt (p) == Drag::variation;
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto p = e.position;
        dragging = dragAt (p);
        auto* s = dragging == Drag::variation ? varSlider : strikeSlider;
        if (s == nullptr) { dragging = Drag::none; return; }
        gesture.emplace (*s);
        varFrom = (float) variationValue(); varPressR = p.getDistanceFrom (centre()) / kR;
        if (dragging == Drag::strike) setFrom (p);
        repaint();
    }
    void mouseDrag (const juce::MouseEvent& e) override { setFrom (e.position); }
    void mouseUp (const juce::MouseEvent&) override { gesture.reset(); dragging = Drag::none; repaint(); }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        auto* s = dragAt (e.position) == Drag::variation ? varSlider : strikeSlider;
        if (s != nullptr && s->isDoubleClickReturnEnabled())
        {
            juce::Slider::ScopedDragNotification n (*s);
            s->setValue (s->getDoubleClickReturnValue(), juce::sendNotificationSync);
        }
        repaint();
    }

    // test hooks: a drag from the dot (or the ring's handle) to a fraction of the radius above the centre
    void dragForTest (bool variation, float toR)
    {
        const auto from = variation ? handlePoint() : dotPoint();
        mouseDownAt (from); setFrom (centre().translated (0.0f, -toR * kR)); gesture.reset(); dragging = Drag::none;
    }
    int flashesShown() const
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        int n = 0; for (const auto& h : hits) n += (now - h.t) < 1000.0; return n;
    }

private:
    struct Hit { float rpos, angle; double t; };

    void mouseDownAt (juce::Point<float> p)
    {
        dragging = dragAt (p);
        if (auto* s = dragging == Drag::variation ? varSlider : strikeSlider) gesture.emplace (*s);
        varFrom = (float) variationValue(); varPressR = p.getDistanceFrom (centre()) / kR;
    }

    // the dot from the height above the centre; Hit Variation's ring by how far the press moves out from the centre or in
    // (its handle at 9 o'clock: dragged out, wider; by the move, so a handle held clear of the dot does not jump)
    void setFrom (juce::Point<float> p)
    {
        if (dragging == Drag::strike && strikeSlider != nullptr)
        {
            const float r = (centre().y - p.y) / kR;      // a fraction of the radius above the centre
            strikeSlider->setValue (kick ? r * 0.5 * sizeIn - 4.6 : (double) r, juce::sendNotificationSync);
        }
        else if (dragging == Drag::variation && varSlider != nullptr)
            varSlider->setValue (varFrom + (p.getDistanceFrom (centre()) / kR - varPressR) / kVarShown, juce::sendNotificationSync);
        repaint();
    }

    void timerCallback() override
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        hits.erase (std::remove_if (hits.begin(), hits.end(), [now] (const Hit& h) { return now - h.t > 1000.0; }), hits.end());
        if (hits.empty()) stopTimer();
        repaint();
    }

    const Assets& assets;
    int lugs = 6;
    int drumIndex = 0;
    bool wood = false, calf = false;
    wire::LugTurns turns;
    FaceOnImage face;
    bool kick = false;
    double sizeIn = 13.0;
    juce::Slider* strikeSlider = nullptr;
    juce::Slider* varSlider = nullptr;
    Drag dragging = Drag::none;
    float varFrom = 0, varPressR = 0;   // Hit Variation and the press's distance from the centre when its handle was taken
    std::optional<juce::Slider::ScopedDragNotification> gesture;
    std::vector<Hit> hits;
};

// =====================================================================================
// The DRUM and MIDI CHANNEL boxes (Cymbalis's DropdownBox).
class DropdownBox final : public juce::Component
{
public:
    enum class Align { centre, left };
    DropdownBox (const Assets& a, juce::Point<float> arrowTopLeft, Align valueAlign) : assets (a), arrow (arrowTopLeft), align (valueAlign)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    void setText (const juce::String& t)
    {
        text = t;
        setTitle (t);
        repaint();
    }
    void setOpen (bool o)
    {
        open = o;
        repaint();
    }
    // the DRUM page's MIDI CHANNEL box: a drum on its own channel, outlined in bronze
    void setAccent (bool a)
    {
        accent = a;
        repaint();
    }
    std::function<void()> onClick;

    void paint (juce::Graphics& g) override
    {
        drawBoxOutline (g, getLocalBounds(), open ? palette::openOutline : (isMouseOver() || accent ? palette::bronze : palette::boxOutline), accent ? 2 : 1);
        drawTriangle (g, arrow);
        auto area = getLocalBounds().toFloat();
        auto font = assets.font (kHeaderSize, kBoxValueSpacing);
        if (align == Align::left)
        {
            drawValueLeft (g, font, text, area.withTrimmedLeft (kBoxValueLeft), palette::label);
            return;
        }
        const float right = arrow.x - 10.0f;
        if (area.getCentreX() + inkBounds (font, text).getWidth() * 0.5f > right)
        {
            area = area.withLeft (kBoxValueLeft).withRight (right);
            for (float sp = kBoxValueSpacing - 0.25f; sp >= 0.5f && inkBounds (font, text).getWidth() > area.getWidth(); sp -= 0.25f)
                font = assets.font (kHeaderSize, sp);
        }
        drawValue (g, font, text, area, palette::label);
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override
    {
        if (onClick)
            onClick();
    }

private:
    bool accent = false;
    const Assets& assets;
    juce::Point<float> arrow;
    Align align;
    juce::String text;
    bool open = false;
};

// =====================================================================================
// A row's MIDI NOTE box (Cymbalis's NoteBox): drag to change the note, click for the menu.
class NoteBox final : public juce::Component
{
public:
    explicit NoteBox (const Assets& a) : assets (a) { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }

    void setNote (int n)
    {
        note = n;
        repaint();
    }
    void setLearning (bool l, float p)
    {
        if (l != learning || (l && std::abs (p - pulse) > 0.01f))
        {
            learning = l;
            pulse = p;
            repaint();
        }
    }
    void setOpen (bool o)
    {
        open = o;
        repaint();
    }
    void setLit (bool l)
    {
        if (l != lit)
        {
            lit = l;
            repaint();
        }
    }
    std::function<void (int)> onNoteDragged;
    std::function<void()> onClick;
    // a MIDI CC (the hi-hat's pedal on SETTINGS' MIDI MAP): "CC" and its number in a note's place
    void setController (bool c) { controller = c; repaint(); }

    void paint (juce::Graphics& g) override
    {
        drawBoxOutline (g, getLocalBounds(), open ? palette::openOutline : (isMouseOver() || lit ? palette::bronze : palette::rowOutline));
        const auto area = getLocalBounds().toFloat();
        const auto f = assets.font (kRowSize, kNoteValueSpacing);
        if (learning)
        {
            drawValue (g, f, "LEARN", area, palette::label.withMultipliedAlpha (pulse));
            return;
        }
        if (note < 0)
        {
            drawValue (g, f, kEmDash, area, palette::secondary);
            return;
        }
        const juce::String name = controller ? juce::String ("CC") : noteName (note), number (note);
        const auto bn = inkBounds (f, name), bm = inkBounds (f, number);
        const float gap = 6.0f;
        const float x0 = area.getCentreX() - (bn.getWidth() + gap + bm.getWidth()) * 0.5f;
        const float base = capBaseline (f, area);
        drawInkText (g, f, name, { x0, base + bn.getY() }, palette::label);
        drawInkText (g, f, number, { x0 + bn.getWidth() + gap, base + bm.getY() }, palette::secondary);
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override
    {
        dragStartNote = note;
        dragged = false;
    }
    // one semitone per 8 design units, up is higher; below 0 is none
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const int dy = e.getDistanceFromDragStartY();
        if (! dragged && std::abs (dy) < 4)
            return;
        dragged = true;
        const int start = dragStartNote < 0 ? 60 : dragStartNote;
        const int n = juce::jlimit (-1, 127, start - dy / 8);
        if (n != note && onNoteDragged)
            onNoteDragged (n);
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (! dragged && onClick)
            onClick();
    }

private:
    const Assets& assets;
    int note = -1;
    bool learning = false, open = false, lit = false, dragged = false, controller = false;
    float pulse = 1.0f;
    int dragStartNote = -1;
};

// =====================================================================================
// The note menu: MIDI LEARN, RESET DEFAULT, NONE, then every note (Cymbalis's NoteMenu).
class NoteMenu final : public juce::Component
{
public:
    enum Action { learn = 0, resetDefault = 1, none = 2 };
    static constexpr int width = 170, inset = 8, actionHeight = 34, gap = 8, rowHeight = 26, visibleRows = 10, rowsAboveCurrent = 4;
    static int height() { return 2 * inset + 3 * actionHeight + gap + visibleRows * rowHeight; }

    NoteMenu (const Assets& a, int currentNote) : assets (a), list (a, currentNote)
    {
        list.onNote = [this] (int n) {
            if (onNote)
                onNote (n);
        };
        viewport.setScrollBarsShown (true, false);
        viewport.setScrollBarThickness (8);
        viewport.setSingleStepSizes (rowHeight, rowHeight);
        viewport.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, palette::bronze);
        viewport.getVerticalScrollBar().setColour (juce::ScrollBar::trackColourId, palette::popup);
        viewport.setViewedComponent (&list, false);
        addAndMakeVisible (viewport);
        setSize (width, height());
        const int first = juce::jlimit (0, 128 - visibleRows, (currentNote < 0 ? 60 : currentNote) - rowsAboveCurrent);
        viewport.setViewPosition (0, first * rowHeight);
    }
    std::function<void (int)> onAction, onNote;

    void resized() override
    {
        viewport.setBounds (inset, inset + 3 * actionHeight + gap, width - 2 * inset, visibleRows * rowHeight);
        list.setSize (viewport.getMaximumVisibleWidth(), 128 * rowHeight);
    }
    void paint (juce::Graphics& g) override
    {
        static const char* const names[] = { "MIDI LEARN", "RESET DEFAULT", "NONE" };
        g.fillAll (palette::popup);
        drawBoxOutline (g, getLocalBounds(), palette::boxOutline);
        const auto f = assets.font (kRowSize, kPopupSpacing);
        for (int i = 0; i < 3; ++i)
        {
            const auto r = actionBounds (i);
            if (i == hover)
            {
                g.setColour (palette::bronze);
                g.drawRect (r.reduced (2), 1);
            }
            drawValue (g, f, names[i], r.toFloat(), palette::label);
        }
        g.setColour (palette::divider);
        g.fillRect (inset, inset + 3 * actionHeight + gap / 2, width - 2 * inset, 1);
    }
    void mouseMove (const juce::MouseEvent& e) override { setHover (actionAt (e.getPosition())); }
    void mouseExit (const juce::MouseEvent&) override { setHover (-1); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const int i = actionAt (e.getPosition());
        if (i >= 0 && onAction)
            onAction (i);
    }

private:
    class List final : public juce::Component
    {
    public:
        List (const Assets& a, int current) : assets (a), currentNote (current) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        std::function<void (int)> onNote;
        void paint (juce::Graphics& g) override
        {
            const auto clip = g.getClipBounds();
            const auto f = assets.font (kRowSize, kNoteValueSpacing);
            for (int n = juce::jmax (0, clip.getY() / rowHeight); n <= juce::jmin (127, clip.getBottom() / rowHeight); ++n)
            {
                const juce::Rectangle<int> r (0, n * rowHeight, getWidth(), rowHeight);
                if (n == currentNote || n == hover)
                {
                    g.setColour (n == currentNote ? palette::openOutline : palette::bronze);
                    g.drawRect (r.reduced (2, 1), 1);
                }
                const juce::String name = noteName (n), number (n);
                const auto area = r.toFloat();
                const float base = capBaseline (f, area);
                const auto bn = inkBounds (f, name), bm = inkBounds (f, number);
                drawInkText (g, f, name, { area.getX() + 14.0f, base + bn.getY() }, palette::label);
                drawInkText (g, f, number, { area.getRight() - 14.0f - bm.getWidth(), base + bm.getY() }, palette::secondary);
            }
        }
        void mouseMove (const juce::MouseEvent& e) override { setHover (e.y / rowHeight); }
        void mouseExit (const juce::MouseEvent&) override { setHover (-1); }
        void mouseUp (const juce::MouseEvent& e) override
        {
            const int n = e.y / rowHeight;
            if (e.mouseWasClicked() && n >= 0 && n <= 127 && onNote)
                onNote (n);
        }

    private:
        void setHover (int h)
        {
            if (h == hover)
                return;
            hover = h;
            repaint();
        }
        const Assets& assets;
        int currentNote, hover = -1;
    };

    juce::Rectangle<int> actionBounds (int i) const { return { inset, inset + i * actionHeight, width - 2 * inset, actionHeight }; }
    int actionAt (juce::Point<int> p) const
    {
        for (int i = 0; i < 3; ++i)
            if (actionBounds (i).contains (p))
                return i;
        return -1;
    }
    void setHover (int h)
    {
        if (h != hover)
        {
            hover = h;
            repaint();
        }
    }

    const Assets& assets;
    List list;
    juce::Viewport viewport;
    int hover = -1;
};

// =====================================================================================
// A popup list or grid (Cymbalis's PopupPanel).
class PopupPanel final : public juce::Component
{
public:
    static constexpr int border = 2, padding = 6;
    PopupPanel (const Assets& a, juce::StringArray i, int sel, int cols, juce::Point<int> size)
        : assets (a), items (std::move (i)), selected (sel), columns (juce::jmax (1, cols)), itemSize (size)
    {
        const int rows = (items.size() + columns - 1) / columns;
        setSize (columns * itemSize.x + 2 * (border + padding), rows * itemSize.y + 2 * (border + padding));
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    std::function<void (int)> onChoose;

    void paint (juce::Graphics& g) override
    {
        g.fillAll (palette::popup);
        drawBoxOutline (g, getLocalBounds(), palette::boxOutline);
        const auto f = assets.font (kRowSize, kPopupSpacing);
        // a name wider than its cell (POPCORN SNARE in the drum menu) gets tighter letter spacing
        const auto tight = assets.font (kRowSize, 1.0f);
        for (int i = 0; i < items.size(); ++i)
        {
            const auto r = itemBounds (i);
            if (i == hover)
            {
                g.setColour (palette::bronze);
                g.drawRect (r.reduced (2), 1);
            }
            const bool fits = inkBounds (f, items[i]).getWidth() <= (float) r.getWidth() - 16.0f;
            drawValue (g, fits ? f : tight, items[i], r.toFloat(), selected < 0 || i == selected || i == hover ? palette::label : palette::secondary);
        }
    }
    void mouseMove (const juce::MouseEvent& e) override { setHover (itemAt (e.getPosition())); }
    void mouseExit (const juce::MouseEvent&) override { setHover (-1); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const int i = itemAt (e.getPosition());
        if (i >= 0 && onChoose)
            onChoose (i);
    }

private:
    juce::Rectangle<int> itemBounds (int index) const
    {
        const int in = border + padding;
        return { in + (index % columns) * itemSize.x, in + (index / columns) * itemSize.y, itemSize.x, itemSize.y };
    }
    int itemAt (juce::Point<int> p) const
    {
        for (int i = 0; i < items.size(); ++i)
            if (itemBounds (i).contains (p))
                return i;
        return -1;
    }
    void setHover (int h)
    {
        if (h != hover)
        {
            hover = h;
            repaint();
        }
    }
    const Assets& assets;
    juce::StringArray items;
    int selected, columns;
    juce::Point<int> itemSize;
    int hover = -1;
};

namespace
{
// Catches clicks outside the popup and closes it.
class PopupLayer final : public juce::Component
{
public:
    explicit PopupLayer (std::function<void()> close) : onClose (std::move (close)) {}
    void mouseDown (const juce::MouseEvent&) override
    {
        if (onClose)
            onClose();
    }

private:
    std::function<void()> onClose;
};
} // namespace

// =====================================================================================
// A page tab: DRUM, KIT or TUNING; the active one bright with a bronze line under it.
class TabButton final : public juce::Component
{
public:
    TabButton (const Assets& a, const char* t) : assets (a), text (t)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTitle (t);
    }
    std::function<void()> onClick;
    void setActive (bool a)
    {
        active = a;
        repaint();
    }
    // the ink's width
    float inkWidth() const { return inkBounds (assets.font (kHeaderSize, kTabSpacing), text).getWidth(); }

    void paint (juce::Graphics& g) override
    {
        const auto f = assets.font (kHeaderSize, kTabSpacing);
        const auto c = active ? palette::label : (isMouseOver() ? palette::openOutline.withMultipliedBrightness (0.8f) : palette::secondary);
        drawInkText (g, f, text, { 0.0f, 6.0f }, c);
        if (active)
        {
            g.setColour (palette::bronze);
            g.fillRect (juce::Rectangle<float> (0.0f, 6.0f + 25.0f, inkWidth(), 2.0f));
        }
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mouseWasClicked() && onClick)
            onClick();
    }

private:
    const Assets& assets;
    juce::String text;
    bool active = false;
};

// =====================================================================================
// The SETTINGS page's MIDI MAP (Kris, 2026-11-26, mockups approved): the PRESET box (the map's
// name, " *" when changed since it was loaded or saved) and its list: GENERAL MIDI, the recent
// maps, LOAD... Maps are files wherever Kris saves them (no fixed folder, as Cymbalis); the
// recent ones and the last folder are kept in Modalis's settings file.
class PresetBox final : public juce::Component
{
public:
    explicit PresetBox (const Assets& a) : assets (a)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTitle ("Preset");
    }
    std::function<void()> onClick;
    void setText (const juce::String& t)
    {
        text = t;
        repaint();
    }
    void setOpen (bool o)
    {
        open = o;
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        drawBoxOutline (g, getLocalBounds(), open ? palette::openOutline : (isMouseOver() ? palette::bronze : palette::boxOutline));
        const auto f = assets.font (kRowSize, 2.4f);
        auto shown = text.toUpperCase();
        while (shown.length() > 3 && inkBounds (f, shown).getWidth() > (float) getWidth() - 46.0f)
            shown = shown.dropLastCharacters (2) + juce::String::charToString (0x2026);
        drawAt (g, f, shown, 13.0f, 7.0f, palette::label);
        juce::Path tri;
        const float tx = (float) getWidth() - 22.0f, ty = (float) getHeight() * 0.5f - 3.0f;
        tri.addTriangle (tx, ty, tx + 11.0f, ty, tx + 5.5f, ty + 7.0f);
        g.setColour (palette::arrow);
        g.fillPath (tri);
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mouseWasClicked() && onClick)
            onClick();
    }

private:
    const Assets& assets;
    juce::String text;
    bool open = false;
};

class PresetList final : public juce::Component
{
public:
    enum Kind { map, chosen, separator, heading, action };
    struct Item
    {
        juce::String text;
        Kind kind;
        int id; // what onChoose gets: -1 General MIDI, 0.. a recent map, 1000 LOAD...
    };
    static constexpr int kItemH = 30;
    PresetList (const Assets& a, std::vector<Item> it) : assets (a), items (std::move (it)) {}
    std::function<void (int)> onChoose;
    int preferredHeight() const
    {
        int h = 14;
        for (const auto& i : items)
            h += i.kind == separator ? 11 : kItemH;
        return h;
    }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (palette::popup);
        drawBoxOutline (g, getLocalBounds(), palette::boxOutline, 1);
        int y = 8;
        for (size_t k = 0; k < items.size(); ++k)
        {
            const auto& i = items[k];
            if (i.kind == separator)
            {
                g.setColour (palette::divider);
                g.fillRect (10, y + 5, getWidth() - 20, 1);
                y += 11;
                continue;
            }
            const bool hover = (int) k == hovered && i.kind != heading;
            if (hover)
            {
                g.setColour (palette::bronze.withAlpha (0.25f));
                g.fillRect (4, y, getWidth() - 8, kItemH);
            }
            auto shown = i.text.toUpperCase();
            const auto f = assets.font (kRowSize, i.kind == heading ? 2.0f : 2.4f);
            while (shown.length() > 3 && inkBounds (f, shown).getWidth() > (float) getWidth() - 60.0f)
                shown = shown.dropLastCharacters (2) + juce::String::charToString (0x2026);
            drawAt (g, f, shown, 20.0f, (float) y + 9.0f,
                    i.kind == chosen || hover ? palette::label : (i.kind == heading ? palette::secondary.withAlpha (0.7f) : palette::secondary));
            if (i.kind == chosen)
            {
                juce::Path tick;
                tick.startNewSubPath ((float) getWidth() - 30.0f, (float) y + 15.0f);
                tick.lineTo ((float) getWidth() - 25.0f, (float) y + 20.0f);
                tick.lineTo ((float) getWidth() - 16.0f, (float) y + 9.0f);
                g.setColour (palette::bronze);
                g.strokePath (tick, juce::PathStrokeType (1.6f));
            }
            y += kItemH;
        }
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        const int h = itemAt (e.y);
        if (h != hovered)
        {
            hovered = h;
            repaint();
        }
    }
    void mouseExit (const juce::MouseEvent&) override
    {
        hovered = -1;
        repaint();
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const int k = itemAt (e.y);
        if (k >= 0 && items[(size_t) k].kind != heading && items[(size_t) k].kind != separator && onChoose)
            onChoose (items[(size_t) k].id);
    }

private:
    int itemAt (int py) const
    {
        int y = 8;
        for (size_t k = 0; k < items.size(); ++k)
        {
            const int h = items[k].kind == separator ? 11 : kItemH;
            if (py >= y && py < y + h)
                return (int) k;
            y += h;
        }
        return -1;
    }
    const Assets& assets;
    std::vector<Item> items;
    int hovered = -1;
};

// =====================================================================================
// The CYMBAL and DRUM boxes' lists (mockups Modalis_CYMBAL_dropdown_all, Kris 2026-12-09, and
// Modalis_DRUM_dropdown_groups, Kris 2026-12-10): items under group headers, a tick at the current
// one. A group can be greyed: its header and items are drawn dimmer and can't be chosen (the CYMBAL
// list: like replaces like). In list units from its top (406 on the page): a group's header's ink 17
// below the top (13 below the divider above it), its first item's 28 below that, then 32 an item; a
// divider (the box outline's colour, inset 8) 19 below a group's last item's ink; the list's bottom
// edge 25 below the last.
class GroupedList final : public juce::Component
{
public:
    static constexpr int kLineH = 32;
    static inline const juce::Colour greyed { 0xff4a4744 }; // a greyed group's header and items
    struct Item
    {
        int id;
        juce::String text;
    };
    struct Group
    {
        juce::String header;
        std::vector<Item> items;
        bool on = true; // choosable
    };
    GroupedList (const Assets& a, const std::vector<Group>& groups, int current, int width)
        : assets (a), chosen (current)
    {
        int y = 0;
        for (const auto& g : groups)
        {
            if (g.items.empty())
                continue;
            if (! lines.empty())
            {
                y += 19;
                dividers.push_back (y);
            }
            lines.push_back ({ -1, y + (lines.empty() ? 17 : 13), g.on, g.header });
            y = lines.back().ink + 28;
            for (const auto& it : g.items)
            {
                lines.push_back ({ it.id, y, g.on, it.text });
                y += kLineH;
            }
            y -= kLineH; // the last item's ink
        }
        setSize (width, y + 26);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    std::function<void (int)> onChoose; // the item's id, of a choosable group only
    // inside a ScrollList: the list draws no background or outline of its own (the ScrollList does)
    void setFramed (bool f) { framed = f; }
    // the chosen line's ink top, or -1
    int chosenInk() const
    {
        for (const auto& l : lines)
            if (l.id >= 0 && l.id == chosen) return l.ink;
        return -1;
    }

    void paint (juce::Graphics& g) override
    {
        if (framed)
        {
            g.fillAll (palette::popup);
            drawBoxOutline (g, getLocalBounds(), palette::boxOutline, 1);
        }
        g.setColour (palette::boxOutline);
        for (int d : dividers)
            g.fillRect (8, d, getWidth() - 16, 1);
        for (size_t i = 0; i < lines.size(); ++i)
        {
            const auto& l = lines[i];
            if (l.id < 0)
            {
                drawAt (g, assets.font (13.0f, 3.0f), l.text, 16.0f, (float) l.ink, l.on ? palette::secondary : greyed);
                continue;
            }
            if ((int) i == hovered)
            {
                g.setColour (palette::bronze.withAlpha (0.25f));
                g.fillRect (4, l.ink - 11, getWidth() - 8, kLineH - 1);
            }
            drawAt (g, assets.font (15.0f, 2.0f), l.text, 16.0f, (float) l.ink, l.on ? palette::label : greyed);
            if (l.id == chosen)
            {
                // the tick's corner 31 from the right edge (318 on the CYMBAL list, 348 wide)
                const float x = (float) getWidth() - 30.0f;
                juce::Path tick;
                tick.startNewSubPath (x, (float) l.ink + 2.0f);
                tick.lineTo (x + 5.0f, (float) l.ink + 7.0f);
                tick.lineTo (x + 13.0f, (float) l.ink - 5.0f);
                g.setColour (l.on ? palette::label : greyed);
                g.strokePath (tick, juce::PathStrokeType (2.0f));
            }
        }
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        const int i = lineAt (e.y);
        setHover (i);
        setMouseCursor (i >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    }
    void mouseExit (const juce::MouseEvent&) override { setHover (-1); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const int i = lineAt (e.y);
        if (i >= 0 && onChoose)
            onChoose (lines[(size_t) i].id);
    }

private:
    struct Line
    {
        int id;   // -1: a header
        int ink;  // its ink's top
        bool on;  // choosable
        juce::String text;
    };
    // the choosable item under y (a 32-unit band round its ink), or -1
    int lineAt (int y) const
    {
        for (size_t i = 0; i < lines.size(); ++i)
            if (lines[i].id >= 0 && lines[i].on && y >= lines[i].ink - 11 && y < lines[i].ink + 21)
                return (int) i;
        return -1;
    }
    void setHover (int h)
    {
        if (h != hovered)
        {
            hovered = h;
            repaint();
        }
    }
    const Assets& assets;
    std::vector<Line> lines;
    std::vector<int> dividers;
    int chosen;
    int hovered = -1;
    bool framed = true;
};

// A list that would run past kListBottom stops there and scrolls inside (Kris, 2026-12-16: every drum and cymbal
// list one column, with a scroll bar when it is too tall). Its background and outline stay put; the lines scroll
// under them, by the wheel or trackpad or by dragging the bar: a thin thumb in the box outline's colour, 4 wide,
// 6 in from the right edge, over a 1-unit track, shown only when the list scrolls. Opened, it shows the chosen line.
constexpr int kListBottom = 960;
class ScrollList final : public juce::Component
{
public:
    ScrollList (std::unique_ptr<GroupedList> l, int maxHeight) : list (std::move (l))
    {
        const int w = list->getWidth(), full = list->getHeight(), h = std::min (full, std::max (maxHeight, 4 * GroupedList::kLineH));
        list->setFramed (false);
        view.onMoved = [this] { repaint(); };
        view.setScrollBarsShown (false, false, true, false);
        view.setViewedComponent (list.get(), false);
        addAndMakeVisible (view);
        addAndMakeVisible (thumb);
        thumb.owner = this;
        setSize (w, h);
        view.setBounds (getLocalBounds());
        thumb.setBounds (w - 14, 0, 14, h);
        thumb.setVisible (scrolls());
        if (const int ink = list->chosenInk(); ink >= 0 && ink + 30 > h)
            view.setViewPosition (0, std::min (full - h, ink - h / 2));
    }
    GroupedList& items() { return *list; }
    bool scrolls() const { return list->getHeight() > getHeight(); }
    int offset() const { return view.getViewPositionY(); }
    void scrollTo (int y) { view.setViewPosition (0, juce::jlimit (0, list->getHeight() - getHeight(), y)); }
    void paint (juce::Graphics& g) override { g.fillAll (palette::popup); }
    void paintOverChildren (juce::Graphics& g) override
    {
        drawBoxOutline (g, getLocalBounds(), palette::boxOutline, 1);
        if (! scrolls())
            return;
        const auto t = thumbArea();
        g.setColour (palette::boxOutline);
        g.fillRect (t.getCentreX(), 6, 1, getHeight() - 12);
        g.setColour (palette::secondary);
        g.fillRoundedRectangle (t.toFloat(), 2.0f);
    }

private:
    struct View final : public juce::Viewport
    {
        std::function<void()> onMoved;
        void visibleAreaChanged (const juce::Rectangle<int>&) override { if (onMoved) onMoved(); }
    };
    struct Thumb final : public juce::Component
    {
        ScrollList* owner = nullptr;
        int startOffset = 0;
        void mouseDown (const juce::MouseEvent&) override { startOffset = owner->offset(); }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            const int track = owner->getHeight() - 12, full = owner->list->getHeight(), h = owner->getHeight();
            owner->scrollTo (startOffset + (int) std::lround (e.getDistanceFromDragStartY() * (double) full / (double) std::max (track, 1)));
            juce::ignoreUnused (h);
        }
        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override { owner->view.mouseWheelMove (e.getEventRelativeTo (&owner->view), w); }
    };
    juce::Rectangle<int> thumbArea() const
    {
        const int track = getHeight() - 12, full = list->getHeight(), h = getHeight();
        const int len = std::max (24, track * h / std::max (full, 1));
        const int top = 6 + (full > h ? (track - len) * view.getViewPositionY() / (full - h) : 0);
        return { getWidth() - 10, top, 4, len };
    }
    std::unique_ptr<GroupedList> list;
    View view;
    Thumb thumb;
};

// A grouped list in a ScrollList that ends at kListBottom at most, its top at y (the editor's units)
std::unique_ptr<ScrollList> scrollList (std::unique_ptr<GroupedList> l, int top)
{
    return std::make_unique<ScrollList> (std::move (l), kListBottom - top);
}

// The CYMBAL list: every preset under its type (RIDE, CRASH, HI HAT, MULTI, CHINA, SPLASH; no plurals, Kris
// 2026-12-16); only the kit cymbal's own type choosable. 348 wide (36 to 383 on the page).
constexpr int kCymbalListWidth = 348;
std::vector<GroupedList::Group> cymbalListGroups (int allowedType)
{
    std::vector<GroupedList::Group> groups;
    for (int t = 0; t < (int) kCymbalTypes.size(); ++t)
    {
        GroupedList::Group g { kCymbalTypes[(size_t) t].name, {}, t == allowedType };
        for (int pr = 0; pr < cymbalis::kNumPresets; ++pr)
            if ((int) cymbalType (pr) == t)
                g.items.push_back ({ pr, cymbalis::kPresets[(size_t) pr].name });
        groups.push_back (std::move (g));
    }
    return groups;
}

// The CYMBAL list as the DRUM list (Kris, 2026-12-19): the kit's cymbals (on, with a preset) under their type, in
// kit order, each named by its preset (a preset the kit has twice: each with its kit cymbal's number); choosing one
// shows it, nothing in the kit changes. (2026-12-09 .. 12-19 the list was every preset, choosing one set the kit
// cymbal's preset.)
std::vector<GroupedList::Group> kitCymbalListGroups (const TympanisProcessor& processor)
{
    std::array<int, (size_t) cymbalis::kNumPresets> uses {};
    for (int k = 0; k < tympanis::kNumKitCymbals; ++k)
        if (const int pr = processor.getKitCymbalPreset (k); processor.isKitCymbalOn (k) && pr >= 0 && pr < cymbalis::kNumPresets)
            ++uses[(size_t) pr];
    std::vector<GroupedList::Group> groups;
    for (int t = 0; t < (int) kCymbalTypes.size(); ++t)
    {
        GroupedList::Group g { kCymbalTypes[(size_t) t].name, {}, true };
        for (int k = 0; k < tympanis::kNumKitCymbals; ++k)
        {
            const int pr = processor.getKitCymbalPreset (k);
            if (! processor.isKitCymbalOn (k) || pr < 0 || pr >= cymbalis::kNumPresets || (int) cymbalType (pr) != t)
                continue;
            juce::String text (cymbalis::kPresets[(size_t) pr].name);
            if (uses[(size_t) pr] > 1)
                text << "  " << kDot << "  " << juce::String (k + 1);
            g.items.push_back ({ k, text });
        }
        groups.push_back (std::move (g));
    }
    return groups;
}

// The DRUM list (Kris, 2026-12-10): the drums by kind, every one choosable, in the box's width (277):
// the default kit's in its order, then the others by slot.
std::vector<GroupedList::Group> drumListGroups (const TympanisProcessor& processor)
{
    struct G { const char* header; std::vector<KitKind> kinds; std::vector<const char*> keys; };
    const G kinds[] { { "SNARE DRUM", { KitKind::snare }, { "snare1", "snare4" } },
                      { "BASS DRUM", { KitKind::bass }, { "kick1", "kick2" } },
                      // RACK TOM and FLOOR TOM each its own, as + ADD's (Kris, 2026-12-16)
                      { "RACK TOM", { KitKind::rack }, { "tom1", "tom2", "tom3", "tom4" } },
                      { "FLOOR TOM", { KitKind::floor }, { "tom5", "tom6" } },
                      // the roto-toms with the percussion (Kris, 2026-12-14)
                      { "PERCUSSION", { KitKind::percussion, KitKind::roto }, { "octo1", "octo2", "octo3", "octo4", "gong" } } };
    std::vector<GroupedList::Group> groups;
    for (const auto& k : kinds)
    {
        GroupedList::Group g { k.header, {}, true };
        std::vector<std::pair<int, int>> order; // (rank, slot)
        for (int d = 0; d < kMaxDrums; ++d)
            if (processor.drumActive (d) && std::find (k.kinds.begin(), k.kinds.end(), drumKind (processor.drumInfo (d))) != k.kinds.end())
            {
                int rank = 100 + d;
                for (size_t i = 0; i < k.keys.size(); ++i)
                    if (juce::String (processor.drumInfo (d).key) == k.keys[i])
                        rank = (int) i;
                order.push_back ({ rank, d });
            }
        std::sort (order.begin(), order.end());
        for (const auto& [rank, d] : order)
            g.items.push_back ({ d, juce::String (processor.drumInfo (d).name).toUpperCase() });
        groups.push_back (std::move (g));
    }
    return groups;
}

// The recent maps (up to 8, newest first, files that still exist) and the folder last used, in
// Modalis's settings file (Application Support/DHammers/Modalis on a Mac).
juce::PropertiesFile& mapSettings()
{
    static juce::PropertiesFile file ([] {
        juce::PropertiesFile::Options o;
        o.applicationName = "Modalis";
        o.folderName = "DHammers/Modalis";
        o.filenameSuffix = ".settings";
        o.osxLibrarySubFolder = "Application Support";
        return o;
    }());
    return file;
}
juce::Array<juce::File> recentMaps()
{
    juce::Array<juce::File> out;
    for (const auto& line : juce::StringArray::fromLines (mapSettings().getValue ("recentMaps")))
        if (line.isNotEmpty() && juce::File::isAbsolutePath (line) && juce::File (line).existsAsFile())
            out.addIfNotAlreadyThere (juce::File (line));
    return out;
}
void rememberMap (const juce::File& f)
{
    auto list = recentMaps();
    list.removeFirstMatchingValue (f);
    list.insert (0, f);
    juce::StringArray lines;
    for (int i = 0; i < juce::jmin (8, list.size()); ++i)
        lines.add (list[i].getFullPathName());
    mapSettings().setValue ("recentMaps", lines.joinIntoString ("\n"));
    mapSettings().setValue ("lastMapFolder", f.getParentDirectory().getFullPathName());
    mapSettings().saveIfNeeded();
}
juce::File lastMapFolder()
{
    const juce::String p = mapSettings().getValue ("lastMapFolder");
    if (p.isNotEmpty() && juce::File::isAbsolutePath (p) && juce::File (p).isDirectory())
        return juce::File (p);
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
}

// =====================================================================================
// A finish on the SETTINGS page: its box (outlined in bronze when chosen) and name; its drum is
// a WireView over it. A click chooses it.
class FinishButton final : public juce::Component
{
public:
    FinishButton (const Assets& a, const char* t) : assets (a), text (t)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTitle (t);
    }
    std::function<void()> onClick;
    void setChosen (bool c)
    {
        chosen = c;
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        if (chosen)
        {
            g.setColour (palette::bronze);
            g.drawRect (getLocalBounds(), 2);
        }
        else
            drawBoxOutline (g, getLocalBounds(), isMouseOver() ? palette::bronze.withAlpha (0.6f) : palette::boxOutline, 1);
        drawAt (g, assets.font (kRowSize, 2.6f), text, (float) getWidth() * 0.5f, (float) getHeight() - 34.0f,
                chosen ? palette::label : (isMouseOver() ? palette::openOutline.withMultipliedBrightness (0.8f) : palette::secondary),
                Anchor::centre);
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mouseWasClicked() && onClick)
            onClick();
    }

private:
    const Assets& assets;
    juce::String text;
    bool chosen = false;
};

// =====================================================================================
// RESET DRUM and RESET ALL on the TUNING page.
class FooterButton final : public juce::Component
{
public:
    FooterButton (const Assets& a, const char* t) : assets (a), text (t)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTitle (t);
    }
    std::function<void()> onClick;
    void setText (const juce::String& t) { text = t; setTitle (t); repaint(); }
    // lit: outlined in bronze, its text brighter (VELOCITY MAP  < while its window is open)
    void setLit (bool l) { lit = l; repaint(); }
    // dim: the other of a pair of switches (the kit builder's BEHIND / ABOVE), its text and outline darker
    void setDim (bool d) { dim = d; repaint(); }
    // its text's size and spacing (the kit builder's four view buttons: smaller, to fit)
    void setFont (float size, float tracking) { fontSize = size; fontTracking = tracking; repaint(); }
    void paint (juce::Graphics& g) override
    {
        drawBoxOutline (g, getLocalBounds(), isMouseButtonDown() ? palette::openOutline : (isMouseOver() || lit ? palette::bronze : (dim ? palette::rowOutline : palette::boxOutline)));
        drawValue (g, assets.font (fontSize, fontTracking), text, getLocalBounds().toFloat(), lit ? palette::openOutline : (dim ? palette::secondary : palette::label));
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        repaint();
        if (e.mouseWasClicked() && onClick)
            onClick();
    }

private:
    const Assets& assets;
    juce::String text;
    bool lit = false, dim = false;
    float fontSize = kRowSize, fontTracking = 2.6f;
};

// =====================================================================================
// The LUGS page (Kris, 2026-12-25, mockup LUGS_page_A; docs/LUGS.md): each lug of a tom's top and bottom heads turned on
// its own, in whole turns, 8 either way (+ tighter). It takes the TUNING page's whole area (440, 100, 1060 x 840) while it
// is open, opened by LUGS  > at the end of the LUG DETUNE row; the X in its bar goes back to the rows. The drum straight
// on as every page draws it (FaceOn.*: its own hoop, lugs and head grid), the head shaded where it is tighter (bronze)
// or slacker (slate) than even (a sketch: a lobe in from each turned lug), each lug's turns outside its ear: the
// selected one bronze with its arrows (a turn a step); drag a number up or down; double-click it: 0. TOP HEAD / BOTTOM
// HEAD; EVEN: the head shown back to even; PITCH FROM LUGS: the fundamental's move (TympanisProcessor::lugFundCents).
// A drum with one head (the gong drum, the octobans; Kris, 2026-12-26): HEAD alone, and the numbers out past the
// octobans' large lug casings; the gong drum's selected ear ringed where its ears are drawn, in over the head's edge.
class LugsPage final : public juce::Component, private juce::Timer
{
public:
    LugsPage (const Assets& a, TympanisProcessor& p) : assets (a), processor (p) { startTimerHz (30); }   // the pitch follows a turn within a frame or two of its solve
    ~LugsPage() override { stopTimer(); }
    std::function<void()> onClose;
    void setDrum (int d)
    {
        drum = d;
        lugs = processor.lugCount (d);
        if (processor.lugSingleHead (d)) bottom = false;
        sel = juce::jlimit (0, juce::jmax (0, lugs - 1), sel);
        face = {};
        shadeKey.clear();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        if (drum < 0 || lugs <= 0)
            return;
        const auto key = juce::String (processor.drumInfo (drum).key);
        // the bar, as the TUNING page's drum band: the drum and LUGS, EVEN and the X
        g.setColour (palette::popup);
        g.fillRect (0, 0, getWidth(), 34);
        g.setColour (palette::bronze);
        g.fillRect (0, 33, getWidth(), 2);
        drawAt (g, assets.font (kHeaderSize, 3.3f), juce::String (processor.drumInfo (drum).name).toUpperCase() + juce::String::fromUTF8 ("   \xc2\xb7   LUGS"),
                18.0f, 10.0f, palette::label);
        drawBoxOutline (g, kEven, palette::bronze);
        drawValue (g, assets.font (11.0f, 1.6f), "EVEN", kEven.toFloat(), palette::label);
        g.setColour (palette::label);
        g.drawLine (1014.0f, 10.0f, 1028.0f, 24.0f, 1.6f);
        g.drawLine (1028.0f, 10.0f, 1014.0f, 24.0f, 1.6f);
        // TOP HEAD / BOTTOM HEAD
        const auto tabFont = assets.font (kRowSize - 2.1f, 2.4f);
        const bool one = processor.lugSingleHead (drum);
        for (int t = 0; t < (one ? 1 : 2); ++t)
        {
            const juce::String name (one ? "HEAD" : t == 0 ? "TOP HEAD" : "BOTTOM HEAD");
            const float x = t == 0 ? 19.0f : 155.0f;
            drawAt (g, tabFont, name, x, 68.0f, (t == 1) == bottom ? palette::label : palette::secondary);
            if ((t == 1) == bottom)
            {
                g.setColour (palette::bronze);
                g.fillRect (x, 88.0f, inkBounds (tabFont, name).getWidth(), 2.0f);
            }
        }
        drawAt (g, assets.font (11.0f, 1.8f), "LUG TURNS", 1040.0f, 70.0f, palette::secondary, Anchor::right);
        // the head: its shading, then the drum straight on
        const float ppu = g.getInternalContext().getPhysicalPixelScaleFactor();
        paintShade (g);
        const bool wood = rawOn (key + "_hoops"), calf = rawOn (key + "_heads");
        if (face.drum != drum || std::abs (face.pixelsPerUnit - ppu) > 1e-3f || face.woodHoops != wood || face.calf != calf)
            face = drawFaceOn (drum, kR, ppu, wood, calf);
        g.setOpacity (1.0f);
        g.drawImage (face.image, face.area.translated (kCx, kCy));
        // the stick, toward 6 o'clock
        {
            const auto st = at (6.0f, 0.35f * kR);
            g.setColour (palette::bronze.withAlpha (0.95f));
            g.drawEllipse (st.x - 7.0f, st.y - 7.0f, 14.0f, 14.0f, 1.6f);
            g.fillEllipse (st.x - 2.0f, st.y - 2.0f, 4.0f, 4.0f);
            drawAt (g, assets.font (11.0f, 2.0f), "STICK", st.x, st.y + 18.0f, palette::secondary, Anchor::centre);
        }
        // the selected lug's ear ringed, every lug's turns outside it
        {
            const auto e = at (clock (sel), earAt());
            const float er = juce::jmax (12.0f, earOut() * 0.76f);
            g.setColour (palette::bronze);
            g.drawEllipse (e.x - er, e.y - er, 2 * er, 2 * er, 1.8f);
        }
        for (int i = 0; i < lugs; ++i)
        {
            const auto c = at (clock (i), kR + numOut());
            const int t = turns (i);
            const bool s = i == sel;
            const auto f = assets.font (s ? 19.0f : 17.0f, 0.5f);
            const juce::String txt = t == 0 ? juce::String ("0") : (t > 0 ? "+" + juce::String (t) : juce::String::fromUTF8 ("\xe2\x88\x92") + juce::String (-t));
            drawValue (g, f, txt, juce::Rectangle<float> (c.x - 30.0f, c.y - 12.0f, 60.0f, 24.0f), s ? palette::bronze : (t != 0 ? palette::label : palette::secondary));
            if (s)
            {
                g.setColour (palette::bronze);
                for (const float sgn : { -1.0f, 1.0f })
                {
                    const float ty = c.y + sgn * 21.0f;
                    juce::Path tri;
                    tri.addTriangle (c.x - 7.0f, ty, c.x + 7.0f, ty, c.x, ty + sgn * 9.0f);
                    g.fillPath (tri);
                }
            }
        }
        // the pitch, and the shading's legend
        drawAt (g, assets.font (kRowSize - 2.1f, 2.4f), "PITCH FROM LUGS", 19.0f, 800.0f, palette::label);
        drawBoxOutline (g, kPitchBox, palette::boxOutline);
        const int cents = juce::roundToInt (processor.lugFundCents (drum));
        const juce::String ct = (cents == 0 ? juce::String ("0") : (cents > 0 ? "+" + juce::String (cents) : juce::String::fromUTF8 ("\xe2\x88\x92") + juce::String (-cents))) + " cents";
        drawValue (g, assets.font (kRowSize - 2.1f, 1.2f), ct, kPitchBox.toFloat(), palette::label);
        const juce::Colour warm (165, 122, 74), slack (70, 84, 100);
        for (int i = 0; i < 2; ++i)
        {
            const float x = 892.0f + 84.0f * (float) i;
            g.setColour (i == 0 ? warm : slack);
            g.fillRect (x, 796.0f, 14.0f, 14.0f);
            g.setColour (palette::boxOutline);
            g.drawRect (x, 796.0f, 14.0f, 14.0f, 1.0f);
            drawAt (g, assets.font (11.0f, 1.8f), i == 0 ? "TIGHT" : "SLACK", x + 22.0f, 799.0f, palette::secondary);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto p = e.position;
        dragLug = -1;
        if (kClose.contains (p.toInt())) { if (onClose) onClose(); return; }
        if (kEven.contains (p.toInt()))
        {
            for (int i = 0; i < lugs; ++i) setTurns (i, 0);
            return;
        }
        for (int t = 0; t < (processor.lugSingleHead (drum) ? 1 : 2); ++t)
            if (juce::Rectangle<float> (t == 0 ? 10.0f : 146.0f, 56.0f, t == 0 ? 120.0f : 160.0f, 40.0f).contains (p))
            {
                bottom = t == 1;
                shadeKey.clear();
                repaint();
                return;
            }
        // the selected lug's arrows: a turn a step
        {
            const auto c = at (clock (sel), kR + numOut());
            for (const float sgn : { -1.0f, 1.0f })
                if (p.getDistanceFrom ({ c.x, c.y + sgn * 25.0f }) < 10.0f)
                {
                    setTurns (sel, turns (sel) - (int) sgn);
                    return;
                }
        }
        for (int i = 0; i < lugs; ++i)
        {
            const bool onNumber = p.getDistanceFrom (at (clock (i), kR + numOut())) < 24.0f;
            const bool onEar = p.getDistanceFrom (at (clock (i), earAt())) < juce::jmax (16.0f, earOut());
            if (onNumber || onEar)
            {
                sel = i;
                if (onNumber) { dragLug = i; dragFrom = turns (i); dragY = p.y; }
                repaint();
                return;
            }
        }
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragLug < 0) return;
        const int v = juce::jlimit (-8, 8, dragFrom + juce::roundToInt ((dragY - e.position.y) / 14.0f));
        if (v != turns (dragLug)) setTurns (dragLug, v);
    }
    void mouseUp (const juce::MouseEvent&) override { dragLug = -1; }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < lugs; ++i)
            if (e.position.getDistanceFrom (at (clock (i), kR + numOut())) < 24.0f) { setTurns (i, 0); return; }
    }

private:
    static constexpr float kCx = 530.0f, kCy = 428.0f, kR = 250.0f, kNumOut = 84.0f;
    const juce::Rectangle<int> kEven { 920, 7, 60, 20 }, kClose { 1006, 2, 30, 30 }, kPitchBox { 255, 792, 100, 24 };

    // lug i's place, o'clock seen from the throne (half a gap past 12, as the drum's lugs and the lug model's)
    float clock (int i) const { return 12.0f * ((float) i + 0.5f) / (float) juce::jmax (1, lugs); }
    juce::Point<float> at (float clk, float r) const
    {
        const float a = juce::MathConstants<float>::twoPi * clk / 12.0f;
        return { kCx + r * std::sin (a), kCy - r * std::cos (a) };
    }
    // the hoop's ears past the head's edge (0.65" on every drum, scaled as the head is drawn)
    float earOut() const { return 0.65f * kR / (float) (0.5 * wire::drumLook (drum).diameter); }
    // a lug's ear's distance out from the centre: the gong drum's ears sit in over its head's edge, on its hoop
    float earAt() const { return wire::drumLook (drum).kind == wire::Kind::gong ? 0.95f * kR : kR + earOut(); }
    // the numbers' distance out from the head: kNumOut, further on a small drum whose ears reach past it (the octobans)
    float numOut() const { return juce::jmax (kNumOut, 2.25f * earOut()); }
    juce::String settingId (int i) const
    {
        return juce::String (processor.drumInfo (drum).key) + (bottom ? "_lug_bottom_" : "_lug_top_") + juce::String (i + 1);
    }
    int turns (int i) const
    {
        const auto* r = processor.parameterRaw (settingId (i));
        return r != nullptr ? juce::roundToInt (r->load()) : 0;
    }
    void setTurns (int i, int v)
    {
        if (auto* prm = processor.parameter (settingId (i)))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 ((float) juce::jlimit (-8, 8, v)));
            prm->endChangeGesture();
        }
        repaint();
    }
    bool rawOn (const juce::String& id) const
    {
        const auto* r = processor.parameterRaw (id);
        return r != nullptr && r->load() > 0.5f;
    }
    // the head's shading (a sketch: each turned lug's lobe from the rim toward the centre), cached by the turns.
    // Made on a fixed grid (kShadeN square) and drawn smoothly scaled: each pixel's lobe weights are worked out
    // once for the lug count, so a turn changed (a drag's step) is a weighted sum, well under a millisecond
    static constexpr int kShadeN = 200;
    void paintShade (juce::Graphics& g)
    {
        juce::String k (bottom ? "b" : "t");
        for (int i = 0; i < lugs; ++i) k << "," << turns (i);
        if (k != shadeKey)
        {
            shadeKey = k;
            constexpr int n = kShadeN;
            if (shadeLugs != lugs)
            {
                shadeLugs = lugs;
                shadeEdge.assign ((size_t) n * n, 0.0f);
                shadeLobe.assign ((size_t) (n * n * lugs), 0.0f);
                for (int y = 0; y < n; ++y)
                    for (int x = 0; x < n; ++x)
                    {
                        const float dx = ((float) x + 0.5f) / (float) n * 2.0f - 1.0f, dy = 1.0f - ((float) y + 0.5f) / (float) n * 2.0f;
                        const float r = std::hypot (dx, dy);
                        const size_t px = (size_t) (y * n + x);
                        shadeEdge[px] = juce::jlimit (0.0f, 1.0f, (0.985f - r) * 0.5f * (float) n + 0.5f);   // the head's edge, antialiased
                        if (shadeEdge[px] <= 0.0f) continue;
                        const float th = std::atan2 (dx, dy), rr = std::pow (r, 1.6f);
                        for (int i = 0; i < lugs; ++i)
                        {
                            const float a = juce::MathConstants<float>::twoPi * clock (i) / 12.0f;
                            const float da = std::remainder (th - a, juce::MathConstants<float>::twoPi);
                            shadeLobe[px * (size_t) lugs + (size_t) i] = std::exp (-(da / 0.55f) * (da / 0.55f)) * rr;
                        }
                    }
            }
            int t[lugs::kMaxLugs] = {};
            for (int i = 0; i < lugs; ++i) t[i] = turns (i);
            shade = juce::Image (juce::Image::ARGB, n, n, true);
            juce::Image::BitmapData bd (shade, juce::Image::BitmapData::writeOnly);
            const juce::Colour warm (165, 122, 74), slackC (70, 84, 100);
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x)
                {
                    const size_t px = (size_t) (y * n + x);
                    if (shadeEdge[px] <= 0.0f) continue;
                    const float* w = &shadeLobe[px * (size_t) lugs];
                    float d = 0;
                    for (int i = 0; i < lugs; ++i) d += (float) t[i] * w[i];
                    d = juce::jlimit (-1.0f, 1.0f, d / 1.6f);
                    if (d == 0) continue;
                    bd.setPixelColour (x, y, (d > 0 ? warm : slackC).withAlpha (0.7f * std::abs (d) * shadeEdge[px]));
                }
        }
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (shade, juce::Rectangle<float> (kCx - kR, kCy - kR, 2 * kR, 2 * kR));
    }
    void timerCallback() override
    {
        if (! isShowing() || drum < 0) return;
        juce::String k;
        for (int h = 0; h < 2; ++h)
            for (int i = 0; i < lugs; ++i)
            {
                const auto* r = processor.parameterRaw (juce::String (processor.drumInfo (drum).key) + (h ? "_lug_bottom_" : "_lug_top_") + juce::String (i + 1));
                k << (r != nullptr ? juce::roundToInt (r->load()) : 0) << ",";
            }
        k << juce::roundToInt (processor.lugFundCents (drum)) << (rawOn (juce::String (processor.drumInfo (drum).key) + "_hoops") ? "w" : "d")
          << (rawOn (juce::String (processor.drumInfo (drum).key) + "_heads") ? "c" : "s");
        if (k != watched) { watched = k; repaint(); }
    }

    const Assets& assets;
    TympanisProcessor& processor;
    int drum = -1, lugs = 0, sel = 2, dragLug = -1, dragFrom = 0;
    float dragY = 0;
    bool bottom = false;
    FaceOnImage face;
    juce::Image shade;
    juce::String shadeKey, watched;
    int shadeLugs = -1;
    std::vector<float> shadeEdge, shadeLobe;
};

// =====================================================================================
// A TUNING page row: the label, the slider (a bronze fill, from its centre for Tune and Pan),
// the value in its box (double-click to type one), the reset arrow; a bronze mark at the left
// when the value is not the default.
class TuneRow final : public juce::Component, private juce::Slider::Listener
{
public:
    enum class Format { semitones, plain, times, inches, decibels, pan, onOff };
    struct Spec
    {
        const char* suffix; // <drum key>_<suffix>, or a whole parameter ID
        bool perDrum;
        const char* label;
        Format format;
        bool bipolar;
        const char* leftEnd;
        const char* rightEnd;
        // a switch's (Format::onOff) value in its box, and its slide's width
        const char* offValue = "OFF";
        const char* onValue = "ON";
        float switchWidth = 96.0f;
    };

    TuneRow (const Assets& a, juce::AudioProcessorValueTreeState& s, const Spec& sp) : assets (a), state (s), spec (sp)
    {
        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setScrollWheelEnabled (false);
        slider.setLookAndFeel (&look);
        slider.setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
        slider.addListener (this);
        addAndMakeVisible (slider);
        look.row = this;
        setTitle (sp.label);
    }
    ~TuneRow() override
    {
        attachment.reset();
        slider.removeListener (this);
        slider.setLookAndFeel (nullptr);
    }

    // The parameter (per drum: that drum's) and the row's top, design units.
    void attach (const juce::String& id, int top, const juce::String& leftEnd = {}, const juce::String& rightEnd = {})
    {
        paramId = id;
        rowTop = top;
        ends[0] = leftEnd.isNotEmpty() ? leftEnd : juce::String (spec.leftEnd != nullptr ? spec.leftEnd : "");
        ends[1] = rightEnd.isNotEmpty() ? rightEnd : juce::String (spec.rightEnd != nullptr ? spec.rightEnd : "");
        setBounds (440, top - 6, 1060, 46);
        slider.setBounds (juce::roundToInt (kSliderX0 - kThumbRadius) - getX(), top + 1 - getY(), juce::roundToInt (x1() - kSliderX0 + 2 * kThumbRadius), 16);
        attachment.reset();
        attachment = makeSettingAttachment (state, paramId, slider);
        if (auto* p = param())
            slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
        cancelEdit();
        repaint();
    }
    // A switch's off value in its box for the drum shown (HEADS: COATED on a snare, CLEAR on a tom or bass drum); empty:
    // the spec's
    void setOffValue (const juce::String& v)
    {
        if (v == offValueNow)
            return;
        offValueNow = v;
        repaint();
    }

    juce::RangedAudioParameter* param() const { return findSetting (state, paramId); }
    float x1() const { return spec.format == Format::onOff ? kSliderX0 + spec.switchWidth : kSliderX1; }

    // Greyed out: shown, not editable (Size on the drums whose depth does not play).
    void setGreyed (bool g)
    {
        if (g == greyed)
            return;
        greyed = g;
        cancelEdit();
        setAlpha (g ? 0.35f : 1.0f);
        setInterceptsMouseClicks (! g, ! g);
        slider.setEnabled (! g);
    }
    bool changed() const
    {
        auto* p = param();
        return p != nullptr && std::abs (p->getValue() - p->getDefaultValue()) > 1.0e-4f;
    }
    void reset()
    {
        if (auto* p = param())
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->getDefaultValue());
            p->endChangeGesture();
        }
    }

    juce::String valueText() const
    {
        const double v = slider.getValue();
        switch (spec.format)
        {
            case Format::semitones: return (v >= 0 ? "+" : "") + juce::String (v, 2) + " st";
            case Format::plain: return juce::String (v, 2);
            case Format::times: return juce::String (v, 2) + " x";
            case Format::inches: return juce::String (v, 1) + " in";
            case Format::decibels: return levelText ((float) v);
            case Format::onOff: return v > 0.5 ? juce::String (spec.onValue) : (offValueNow.isNotEmpty() ? offValueNow : juce::String (spec.offValue));
            case Format::pan:
                if (std::abs (v) < 0.005)
                    return "C";
                return (v < 0 ? "L " : "R ") + juce::String (juce::roundToInt (std::abs (v) * 100.0));
        }
        return {};
    }

    void paint (juce::Graphics& g) override
    {
        g.addTransform (juce::AffineTransform::translation ((float) -getX(), (float) -getY()));
        const float y = (float) rowTop;
        const bool isChanged = changed();
        if (isChanged)
        {
            g.setColour (palette::bronze);
            g.fillRect (juce::Rectangle<float> (444.0f, y - 4.0f, 4.0f, 27.0f));
        }
        drawAt (g, assets.font (kRowSize, 2.6f), spec.label, 460.0f, y + 4.0f, palette::label);
        const auto endFont = assets.font (12.5f, 1.6f);
        drawAt (g, endFont, ends[0], kSliderX0, y + 24.0f, palette::secondary);
        drawAt (g, endFont, ends[1], x1(), y + 24.0f, palette::secondary, Anchor::right);
        // the value's box
        const auto box = kNumberBox.translated (0, rowTop);
        g.setColour (palette::popup);
        g.fillRect (box);
        drawBoxOutline (g, box, editor != nullptr ? palette::openOutline : palette::rowOutline, 1);
        if (editor == nullptr)
        {
            // a long word (PURPLEHEART) is set tighter and smaller to stay inside the box
            const auto text = valueText();
            auto font = assets.font (kRowSize, 1.2f);
            if (font.getStringWidthFloat (text) > (float) kNumberBox.getWidth() - 14.0f)
                font = assets.font (kRowSize - 2.0f, 0.4f);
            drawAt (g, font, text, 1350.0f, y + 4.0f, palette::label, Anchor::right);
        }
        // the reset arrow
        const juce::Point<float> c (kResetX, y + 9.0f);
        const auto colour = isChanged ? palette::bronze : palette::secondary;
        juce::Path arc;
        arc.addCentredArc (c.x, c.y, 8.0f, 8.0f, 0.0f, juce::degreesToRadians (-70.0f), juce::degreesToRadians (200.0f), true);
        g.setColour (colour);
        g.strokePath (arc, juce::PathStrokeType (2.0f));
        juce::Path tri;
        tri.addTriangle (c.x + 3.0f, c.y - 12.0f, c.x + 9.0f, c.y - 8.0f, c.x + 3.0f, c.y - 3.0f);
        g.fillPath (tri);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        const auto p = e.position + getPosition().toFloat();
        if (e.mouseWasClicked() && resetArea().contains (p))
            reset();
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (kNumberBox.translated (0, rowTop).toFloat().contains (e.position + getPosition().toFloat()))
            startEdit();
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto p = e.position + getPosition().toFloat();
        setMouseCursor (resetArea().contains (p) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    }

private:
    // The slider's track, fill, centre mark and thumb.
    struct Look final : public juce::LookAndFeel_V4
    {
        TuneRow* row = nullptr;
        int getSliderThumbRadius (juce::Slider&) override { return (int) kThumbRadius; }
        void drawLinearSlider (juce::Graphics& g, int x, int, int width, int, float pos, float, float, const juce::Slider::SliderStyle,
                               juce::Slider& s) override
        {
            const float cy = 8.0f;
            const auto track = juce::Rectangle<float> ((float) x, cy - 2.0f, (float) width, 4.0f);
            g.setColour (palette::rowOutline);
            g.fillRoundedRectangle (track, 2.0f);
            float from = (float) x;
            if (row->spec.bipolar)
            {
                from = (float) s.getPositionOfValue (0.0);
                g.setColour (palette::secondary);
                g.fillRect (juce::Rectangle<float> (from - 0.5f, cy - 6.0f, 1.0f, 12.0f));
            }
            g.setColour (palette::bronze);
            g.fillRoundedRectangle (juce::Rectangle<float>::leftTopRightBottom (std::min (from, pos), cy - 2.0f, std::max (from, pos), cy + 2.0f), 2.0f);
            g.setColour (s.isMouseButtonDown() ? palette::label : palette::openOutline);
            g.fillEllipse (pos - kThumbRadius, cy - kThumbRadius, 2 * kThumbRadius, 2 * kThumbRadius);
        }
    };

    juce::Rectangle<float> resetArea() const { return { kResetX - 13.0f, (float) rowTop - 5.0f, 26.0f, 28.0f }; }

    void sliderValueChanged (juce::Slider*) override { repaint(); }

    void startEdit()
    {
        editor = std::make_unique<juce::TextEditor>();
        editor->setFont (assets.font (kRowSize, 1.2f));
        editor->setJustification (juce::Justification::centredRight);
        editor->setColour (juce::TextEditor::backgroundColourId, palette::popup);
        editor->setColour (juce::TextEditor::textColourId, palette::label);
        editor->setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        editor->setColour (juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
        editor->setColour (juce::TextEditor::highlightColourId, palette::bronze.withAlpha (0.6f));
        editor->setColour (juce::CaretComponent::caretColourId, palette::label);
        editor->setIndents (4, 3);
        editor->setText (valueText(), false);
        editor->selectAll();
        editor->onReturnKey = [this] { commitEdit(); };
        editor->onEscapeKey = [this] { cancelEdit(); };
        editor->onFocusLost = [this] { cancelEdit(); };
        editor->setBounds (kNumberBox.translated (-getX(), rowTop - getY()).reduced (2, 1));
        addAndMakeVisible (*editor);
        editor->grabKeyboardFocus();
        repaint();
    }
    void commitEdit()
    {
        if (editor == nullptr)
            return;
        const auto t = editor->getText().trim().toUpperCase();
        double v = t.getDoubleValue();
        if (spec.format == Format::pan)
        {
            if (t.startsWith ("C"))
                v = 0.0;
            else if (t.startsWith ("L") || t.startsWith ("R"))
                v = (t.startsWith ("L") ? -1.0 : 1.0) * t.substring (1).trim().getDoubleValue() / 100.0;
        }
        else if (spec.format == Format::decibels && t.contains ("INF"))
            v = TympanisProcessor::kLevelMinDb;
        else if (spec.format == Format::onOff && (t.startsWith (juce::String (spec.onValue).substring (0, 2)) || t.startsWith (juce::String (spec.offValue).substring (0, 2))))
            v = t.startsWith (juce::String (spec.onValue).substring (0, 2)) ? 1.0 : 0.0;
        if (auto* p = param(); p != nullptr && (t.containsAnyOf ("0123456789") || t.contains ("INF") || t.startsWith ("C") || t.startsWith ("O")
                                  || (spec.format == Format::onOff && (t.startsWith (juce::String (spec.onValue).substring (0, 2)) || t.startsWith (juce::String (spec.offValue).substring (0, 2))))))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 ((float) juce::jlimit ((double) p->getNormalisableRange().start, (double) p->getNormalisableRange().end, v)));
            p->endChangeGesture();
        }
        cancelEdit();
    }
    void cancelEdit()
    {
        if (editor == nullptr)
            return;
        auto* e = editor.release();
        e->setVisible (false);
        juce::MessageManager::callAsync ([e] { delete e; }); // not from inside its own callback
        repaint();
    }

    const Assets& assets;
    juce::AudioProcessorValueTreeState& state;
    const Spec spec;
    Look look;
    juce::Slider slider;
    std::unique_ptr<juce::SliderParameterAttachment> attachment;
    std::unique_ptr<juce::TextEditor> editor;
    juce::String paramId;
    juce::String ends[2];
    juce::String offValueNow;   // setOffValue
    int rowTop = 0;
    bool greyed = false;
};

namespace
{
// The TUNING page's rows: this drum's, then the whole kit's (Kris, 2026-11-24). Level, Pan and
// Strike Position are on the DRUM page only (Kris, 2026-11-28). Shell Resonance last, under Size
// (Kris, 2026-11-28, mockup 69).
const std::array<TuneRow::Spec, 5> kDrumTuneSpecs { {
    { "tune", true, "TUNE", TuneRow::Format::semitones, true, nullptr, nullptr },
    { "lug_detune", true, "LUG DETUNE", TuneRow::Format::plain, false, "EVEN", "UNEVEN" },
    { "decay", true, "DECAY", TuneRow::Format::times, false, "SHORT", "LONG" },
    { "size", true, "SIZE", TuneRow::Format::inches, false, nullptr, nullptr },
    { "shell", true, "SHELL RESONANCE", TuneRow::Format::plain, false, "OFF", "FULL" },
} };
const TuneRow::Spec kSnaresSpec { "snares", true, "SNARES", TuneRow::Format::onOff, false, "OFF", "ON" };
// the Snare's hoops (Kris, 2026-11-28, mockups 75-78): die-cast or maple wood, a wider switch for its words
// the bass drums' SIZE (Kris, 2026-12-06): the head's diameter, 22" or 18"
const TuneRow::Spec kKickSizeSpec { "size", true, "SIZE", TuneRow::Format::onOff, false, "22\"", "18\"", "22\"", "18\"" };
const TuneRow::Spec kHoopsSpec { "hoops", true, "HOOPS", TuneRow::Format::onOff, false, "DIE-CAST", "WOOD", "DIE-CAST", "WOOD", 150.0f };
// HEADS (Kris, 2026-12-05): every drum, last in its section; a bass drum's BEATER under it
// (its left end and value as recorded per drum: COATED on the snares, CLEAR on the toms and bass drums, Kris 2026-12-31)
const TuneRow::Spec kHeadsSpec { "heads", true, "HEADS", TuneRow::Format::onOff, false, "STANDARD", "CALFTONE", "STANDARD", "CALFTONE", 150.0f };
const TuneRow::Spec kBeaterSpec { "beater", true, "BEATER", TuneRow::Format::onOff, false, "PLASTIC", "FELT", "PLASTIC", "FELT", 150.0f };
// the toms' HOOPS (Kris, 2026-12-05, mockup approved): DIE-CAST / PURPLEHEART, above HEADS, wider for its word
const TuneRow::Spec kTomHoopsSpec { "hoops", true, "HOOPS", TuneRow::Format::onOff, false, "DIE-CAST", "PURPLEHEART", "DIE-CAST", "PURPLEHEART", 210.0f };
const TuneRow::Spec kWireSpec { "wire_tension", true, "WIRE TENSION", TuneRow::Format::plain, false, "TIGHT", "LOOSE" };
const std::array<TuneRow::Spec, 2> kKitTuneSpecs { {
    { "snare_buzz", false, "SNARE BUZZ", TuneRow::Format::plain, false, "OFF", "FULL" },
    { "main_volume", false, "MAIN VOLUME", TuneRow::Format::decibels, false, nullptr, nullptr },
} };
} // namespace

// =====================================================================================
// The VELOCITY MAP window's VELOCITY SENSITIVITY (Cymbalis #129; Kris, 2026-12-19, mockup VELMAP_v2): the knob moved
// into the window as a slider under the lanes, in the TUNING rows' look (TuneRow): the label at x 34, its ink top 580;
// the 4-unit track from 26 after the label's ink to x 524, the bronze fill to the 7-unit thumb (lit while held), - and
// + under its ends; the value box (540, 573, 72, 24) with the parameter's text; the reset arrow at x 646 (bronze while
// changed); the change mark at x 18, 4 x 27. Double-click on the slider returns the default. Window coordinates.
class VelSensRow final : public juce::Component, private juce::Slider::Listener
{
public:
    static constexpr int kRowTop = 576, kTop = 556;          // the row's top (window y), the component's top
    VelSensRow (const Assets& a, juce::AudioProcessorValueTreeState& s) : assets (a), state (s)
    {
        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setScrollWheelEnabled (false);
        slider.setLookAndFeel (&look);
        slider.setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
        slider.addListener (this);
        addAndMakeVisible (slider);
        setTitle ("VELOCITY SENSITIVITY");
    }
    ~VelSensRow() override
    {
        attachment.reset();
        slider.removeListener (this);
        slider.setLookAndFeel (nullptr);
    }

    void attach (const juce::String& id)
    {
        paramId = id;
        setBounds (0, kTop, 740, 56);
        const float x0 = trackX0();
        slider.setBounds (juce::roundToInt (x0 - kThumbRadius), kRowTop + 1 - kTop, juce::roundToInt (kTrackX1 - x0 + 2 * kThumbRadius), 16);
        attachment.reset();
        attachment = makeSettingAttachment (state, paramId, slider);
        if (auto* p = param())
            slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
        repaint();
    }
    juce::Slider& sliderForTest() { return slider; }
    void resetForTest() { reset(); }
    juce::RangedAudioParameter* param() const { return findSetting (state, paramId); }
    bool changed() const
    {
        auto* p = param();
        return p != nullptr && std::abs (p->getValue() - p->getDefaultValue()) > 1.0e-4f;
    }

    void paint (juce::Graphics& g) override
    {
        g.addTransform (juce::AffineTransform::translation (0.0f, (float) -kTop));
        const float y = (float) kRowTop;
        const bool isChanged = changed();
        if (isChanged)
        {
            g.setColour (palette::bronze);
            g.fillRect (juce::Rectangle<float> (18.0f, y - 4.0f, 4.0f, 27.0f));
        }
        drawAt (g, labelFont(), "VELOCITY SENSITIVITY", 34.0f, y + 4.0f, palette::label);
        // - and + under the track's ends (drawn, like the knobs' marks)
        const float x0 = trackX0(), my = y + 19.0f;
        g.setColour (palette::secondary);
        g.fillRect (juce::Rectangle<float> (x0, my, 8.0f, 1.0f));
        g.fillRect (juce::Rectangle<float> (kTrackX1 - 8.0f, my, 8.0f, 1.0f));
        g.fillRect (juce::Rectangle<float> (kTrackX1 - 4.5f, my - 3.5f, 1.0f, 8.0f));
        const auto box = kBox;
        g.setColour (palette::popup);
        g.fillRect (box);
        drawBoxOutline (g, box, palette::rowOutline, 1);
        if (auto* p = param())
            drawAt (g, assets.font (kRowSize, 1.2f), p->getCurrentValueAsText(), (float) box.getCentreX(), y + 4.0f, palette::label, Anchor::centre);
        const juce::Point<float> c (kResetX, y + 9.0f);
        juce::Path arc;
        arc.addCentredArc (c.x, c.y, 8.0f, 8.0f, 0.0f, juce::degreesToRadians (-70.0f), juce::degreesToRadians (200.0f), true);
        g.setColour (isChanged ? palette::bronze : palette::secondary);
        g.strokePath (arc, juce::PathStrokeType (2.0f));
        juce::Path tri;
        tri.addTriangle (c.x + 3.0f, c.y - 12.0f, c.x + 9.0f, c.y - 8.0f, c.x + 3.0f, c.y - 3.0f);
        g.fillPath (tri);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mouseWasClicked() && resetArea().contains (e.position.translated (0.0f, (float) kTop)))
            reset();
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        setMouseCursor (resetArea().contains (e.position.translated (0.0f, (float) kTop)) ? juce::MouseCursor::PointingHandCursor
                                                                                       : juce::MouseCursor::NormalCursor);
    }

private:
    static constexpr float kTrackX1 = 524.0f, kResetX = 646.0f;
    const juce::Rectangle<int> kBox { 540, 573, 72, 24 };

    struct Look final : public juce::LookAndFeel_V4
    {
        int getSliderThumbRadius (juce::Slider&) override { return (int) kThumbRadius; }
        void drawLinearSlider (juce::Graphics& g, int x, int, int width, int, float pos, float, float, const juce::Slider::SliderStyle,
                               juce::Slider& s) override
        {
            const float cy = 8.0f;
            g.setColour (palette::rowOutline);
            g.fillRoundedRectangle (juce::Rectangle<float> ((float) x, cy - 2.0f, (float) width, 4.0f), 2.0f);
            g.setColour (palette::bronze);
            g.fillRoundedRectangle (juce::Rectangle<float>::leftTopRightBottom ((float) x, cy - 2.0f, pos, cy + 2.0f), 2.0f);
            g.setColour (s.isMouseButtonDown() ? palette::label : palette::openOutline);
            g.fillEllipse (pos - kThumbRadius, cy - kThumbRadius, 2 * kThumbRadius, 2 * kThumbRadius);
        }
    };

    juce::Font labelFont() const { return assets.font (kRowSize, 2.6f); }
    float trackX0() const { return 34.0f + inkBounds (labelFont(), "VELOCITY SENSITIVITY").getWidth() + 26.0f; }
    juce::Rectangle<float> resetArea() const { return { kResetX - 13.0f, (float) kRowTop - 5.0f, 26.0f, 28.0f }; }
    void reset()
    {
        if (auto* p = param())
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->getDefaultValue());
            p->endChangeGesture();
        }
    }
    void sliderValueChanged (juce::Slider*) override
    {
        repaint();
        if (auto* w = getParentComponent()) w->repaint();   // the lanes' "as played" curves follow it
    }

    const Assets& assets;
    juce::AudioProcessorValueTreeState& state;
    Look look;
    juce::Slider slider;
    std::unique_ptr<juce::SliderParameterAttachment> attachment;
    juce::String paramId;
};

// =====================================================================================
// The VELOCITY MAP window (Kris, 2026-12-06, mockups approved): the selected drum's map (VelocityMap.h)
// in the drum's place on the DRUM page. Two lanes on one velocity axis: HIT STRENGTH (the velocity the
// drum is struck with, after its VELOCITY SENSITIVITY, which bends the whole curve; the dotted diagonal
// is as played) over STRIKE POSITION (CENTER .. EDGE, the Strike Position knob moving the whole curve;
// not on the bass drums). The rim-shot threshold, dashed through both, its handle on top, parked at the
// right edge when off (drag it in; out past 127 turns it off); right of it the lanes are shaded (those
// notes play the rim shot), both curves drawn as before: the rim shot is struck as hard as HIT STRENGTH
// says, and STRIKE POSITION shapes it as the knob shapes a rim shot (Kris, 2026-12-06). Drag a point; double-click to add one or to
// remove one (the ends at 1 and 127 stay, up and down only); RESET: today's behaviour.
class VelocityMapWindow final : public juce::Component, private juce::Timer
{
public:
    VelocityMapWindow (const Assets& a, TympanisProcessor& p) : assets (a), processor (p), sensRow (a, p.params) { addAndMakeVisible (sensRow); }
    std::function<void()> onClose;
    VelSensRow& sensRowForTest() { return sensRow; }

    void setDrum (int d)
    {
        drum = d;
        sensRow.attach (juce::String (processor.drumInfo (d).key) + "_vel_sens");
        map = processor.getVelocityMap (d);
        shownVersion = processor.velocityMapVersion();
        sel = {};
        drag = Drag::none;
        repaint();
    }
    // for tools/modalis_snapshot: a point selected, as after a click on it
    void selectForTest (int lane, int index) { sel = { lane, index }; repaint(); }

    // A hit on this drum lights the graphs where it played (Kris, 2026-12-06): a glow on HIT STRENGTH at
    // its incoming velocity and the velocity it was struck with (played: 0..1, after Velocity Sensitivity), one on STRIKE POSITION where it landed
    // (Hit Variation's scatter included; not for a side stick), a faint line up the velocity; fading out
    // over kHitFadeS. ageSeconds: as if it had played that long ago (tools/modalis_snapshot).
    void showHit (int velocityIn, float played, float rpos, bool hasPosition, double ageSeconds = 0.0)
    {
        lit.push_back ({ velocityIn, played, rpos, hasPosition, juce::Time::getMillisecondCounterHiRes() - ageSeconds * 1000.0 });
        if (lit.size() > 16)
            lit.erase (lit.begin());
        repaint();
    }

    void visibilityChanged() override
    {
        if (isVisible()) startTimerHz (30);
        else stopTimer();
    }

    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds();
        g.setColour (juce::Colour (0xff121110));
        g.fillRect (b);
        drawBoxOutline (g, b, palette::boxOutline, 1);
        drawInkText (g, assets.font (kHeaderSize, 3.3f), "VELOCITY MAP", { 34.0f, 30.0f }, palette::label);
        // no drum name in the header (Kris, 2026-12-19): the DRUM box beside it says which
        {
            const auto c = closeArea().toFloat().getCentre();
            g.setColour (closeOver ? palette::openOutline : palette::label);
            g.drawLine (c.x - 7.0f, c.y - 7.0f, c.x + 7.0f, c.y + 7.0f, 1.5f);
            g.drawLine (c.x - 7.0f, c.y + 7.0f, c.x + 7.0f, c.y - 7.0f, 1.5f);
        }
        const auto endFont = assets.font (kRowSize, 2.0f);
        for (int lane = 0; lane < lanes(); ++lane)
            paintLane (g, lane);

        // the rim-shot threshold through the lanes
        if (hasRim())
        {
            const auto top = laneArea (0), bottom = laneArea (lanes() - 1);
            const float tx = thresholdX();
            juce::Path h;
            h.addTriangle (tx - 8.0f, top.getY() - 13.0f, tx + 8.0f, top.getY() - 13.0f, tx, top.getY() - 1.0f);
            if (map.rimFrom > 0)
            {
                const float dashes[] = { 6.0f, 5.0f };
                g.setColour (palette::bronze);
                g.drawDashedLine ({ tx, top.getY(), tx, bottom.getBottom() }, dashes, 2, 1.5f);
                g.fillPath (h);
                drawAt (g, endFont, "RIM SHOT " + juce::String (map.rimFrom) + "+", tx, top.getY() - 38.0f, palette::label, Anchor::centre);
            }
            else
            {
                g.setColour (palette::secondary);
                g.fillPath (h);
                drawAt (g, endFont, "RIM SHOT OFF", tx, top.getY() - 38.0f, palette::secondary, Anchor::centre);
            }
        }

        // the velocity axis under the lanes
        const auto last = laneArea (lanes() - 1);
        for (int v : { 1, 16, 32, 48, 64, 80, 96, 112, 127 })
            drawAt (g, endFont, juce::String (v), X ((float) v), last.getBottom() + 14.0f, palette::secondary, Anchor::centre);
        // no VELOCITY IN and no hint (Cymbalis #129: double-click still adds and removes points)

        // a selected point's readout, after its lane's title (clear of the RIM SHOT label above HIT STRENGTH)
        const auto readFont = assets.font (12.5f, 1.6f);
        const auto readout = [&] (int lane, const juce::String& text) {
            const auto a = laneArea (lane);
            const float titleW = inkBounds (assets.font (kRowSize, 2.6f), lane == 0 ? "HIT STRENGTH" : "STRIKE POSITION").getWidth();
            drawAt (g, readFont, text, a.getX() + titleW + 20.0f, a.getY() - 24.0f, palette::arcBright);
        };
        if (sel.lane == 0 && sel.index >= 0 && sel.index < (int) map.strength.size())
        {
            const auto& q = map.strength[(size_t) sel.index];
            readout (0, "VEL " + juce::String (juce::roundToInt (q.x)) + "  " + kDot + "  PLAYS AS " + juce::String (juce::roundToInt (shownStrength (q.y))));
        }
        else if (sel.lane == 1 && sel.index >= 0 && sel.index < (int) map.strike.size())
        {
            const auto& q = map.strike[(size_t) sel.index];
            readout (1, "VEL " + juce::String (juce::roundToInt (q.x)) + "  " + kDot + "  "
                            + juce::String (juce::roundToInt (shownStrike (q.y) / VelocityMap::kStrikeMax * 100.0f)) + "% TO EDGE");
        }
        // RESET: small, in the header left of the close x (the drum window's RIM SHOT label and handle sit where Cymbalis has it)
        drawBoxOutline (g, resetArea(), resetDown ? palette::openOutline : (resetOver ? palette::openOutline : palette::bronze));
        drawValue (g, assets.font (12.5f, 1.6f), "RESET", resetArea().toFloat(), palette::label);
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const bool c = closeArea().contains (e.getPosition()), r = resetArea().contains (e.getPosition());
        if (c != closeOver || r != resetOver) { closeOver = c; resetOver = r; repaint(); }
        setMouseCursor (c || r || pointAt (e.position).lane >= 0 || onThreshold (e.position) ? juce::MouseCursor::PointingHandCursor
                                                                                            : juce::MouseCursor::NormalCursor);
    }
    void mouseExit (const juce::MouseEvent&) override
    {
        if (closeOver || resetOver) { closeOver = resetOver = false; repaint(); }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        drag = Drag::none;
        if (closeArea().contains (e.getPosition())) { drag = Drag::close; return; }
        if (resetArea().contains (e.getPosition())) { drag = Drag::reset; resetDown = true; repaint(); return; }
        if (onThreshold (e.position)) { drag = Drag::threshold; return; }
        const auto hit = pointAt (e.position);
        sel = hit;
        if (hit.lane >= 0) drag = Drag::point;
        repaint();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (drag == Drag::threshold)
        {
            const float right = X (127.0f);
            const int from = e.position.x > right + 10.0f ? 0 : juce::jlimit (1, 127, juce::roundToInt (velAt (e.position.x)));
            if (from != map.rimFrom) { map.rimFrom = from; push(); }
        }
        else if (drag == Drag::point && sel.lane >= 0)
        {
            auto& pts = sel.lane == 0 ? map.strength : map.strike;
            auto& q = pts[(size_t) sel.index];
            if (sel.index > 0 && sel.index + 1 < (int) pts.size()) // the ends stay at 1 and 127
                q.x = (float) juce::jlimit ((int) pts[(size_t) sel.index - 1].x + 1, (int) pts[(size_t) sel.index + 1].x - 1,
                                            juce::roundToInt (velAt (e.position.x)));
            q.y = valueAt (sel.lane, e.position.y, q.y);
            push();
        }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (drag == Drag::close && closeArea().contains (e.getPosition()) && onClose)
            onClose();
        else if (drag == Drag::reset)
        {
            resetDown = false;
            if (resetArea().contains (e.getPosition()))
            {
                map = VelocityMap {};
                sel = {};
                push();
            }
            repaint();
        }
        drag = Drag::none;
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const auto hit = pointAt (e.position);
        if (hit.lane >= 0)
        {
            auto& pts = hit.lane == 0 ? map.strength : map.strike;
            if (hit.index > 0 && hit.index + 1 < (int) pts.size())
            {
                pts.erase (pts.begin() + hit.index);
                sel = {};
                push();
            }
            return;
        }
        for (int lane = 0; lane < lanes(); ++lane)
            if (laneArea (lane).contains (e.position))
            {
                auto& pts = lane == 0 ? map.strength : map.strike;
                const float v = (float) juce::jlimit (2, 126, juce::roundToInt (velAt (e.position.x)));
                auto it = std::lower_bound (pts.begin(), pts.end(), v, [] (const VelPoint& q, float x) { return q.x < x; });
                if (it != pts.end() && sameValue (it->x, v))
                    return;
                const float y = valueAt (lane, e.position.y, evalVelCurve (pts, v));
                sel = { lane, (int) (pts.insert (it, { v, y }) - pts.begin()) };
                push();
                return;
            }
    }

private:
    static constexpr float kPlotX = 85.0f, kPlotW = 530.0f;   // 85 since 2026-12-19 (Cymbalis #129: centred with the side labels)
    struct Sel { int lane = -1, index = -1; };
    enum class Drag { none, point, threshold, close, reset };

    const Assets& assets;
    TympanisProcessor& processor;
    VelSensRow sensRow;
    int drum = 0;
    VelocityMap map;
    int shownVersion = -1;
    float shownSens = -1.0f, shownKnob = -1.0f;
    Sel sel;
    Drag drag = Drag::none;
    struct LitHit { int vin; float played, rpos; bool hasPosition; double startMs; };
    static constexpr double kHitFadeS = 1.2;
    std::vector<LitHit> lit;
    bool closeOver = false, resetOver = false, resetDown = false;

    bool hasStrike() const { return processor.drumInfo (drum).strikePos; }
    bool hasRim() const { return rimRowOf (drum) >= 0; }
    int lanes() const { return hasStrike() ? 2 : 1; }
    // the lanes: HIT STRENGTH, then STRIKE POSITION; a bass drum's HIT STRENGTH has both lanes' room
    juce::Rectangle<float> laneArea (int lane) const
    {
        if (! hasStrike())
            return { kPlotX, 104.0f, kPlotW, 402.0f };
        return { kPlotX, lane == 0 ? 104.0f : 326.0f, kPlotW, 180.0f };
    }
    juce::Rectangle<int> closeArea() const { return { getWidth() - 56, 21, 32, 32 }; }
    juce::Rectangle<int> resetArea() const { return { getWidth() - 128, 27, 58, 20 }; }   // left of the close x
    static float X (float vel) { return kPlotX + (vel - 1.0f) / 126.0f * kPlotW; }
    static float velAt (float x) { return 1.0f + (x - kPlotX) / kPlotW * 126.0f; }
    float thresholdX() const { return map.rimFrom > 0 ? X ((float) map.rimFrom) : X (127.0f); }

    float sens() const
    {
        const auto* v = processor.parameterRaw (juce::String (processor.drumInfo (drum).key) + "_vel_sens");
        return v != nullptr ? v->load() : 1.0f;
    }
    float knob() const
    {
        const auto* v = hasStrike() ? processor.parameterRaw (juce::String (processor.drumInfo (drum).key) + "_strike_pos") : nullptr;
        return v != nullptr ? v->load() : 0.0f;
    }
    // as played: the strength curve's velocity through VELOCITY SENSITIVITY (the processor's
    // vf + s (v - vf), vf velocity 100); the strike curve's offset on the knob, between CENTER and EDGE
    float shownStrength (float c) const { return 100.0f + sens() * (c - 100.0f); }
    float shownStrike (float off) const { return juce::jlimit (0.0f, VelocityMap::kStrikeMax, knob() + off); }
    float shownValue (int lane, float y) const { return lane == 0 ? shownStrength (y) : shownStrike (y); }
    float laneY (int lane, float shown) const
    {
        const auto a = laneArea (lane);
        return lane == 0 ? a.getBottom() - (shown - 1.0f) / 126.0f * a.getHeight()
                         : a.getBottom() - shown / VelocityMap::kStrikeMax * a.getHeight();
    }
    // a point's value for the mouse at y in its lane (unchanged where VELOCITY SENSITIVITY at 0 flattens it)
    float valueAt (int lane, float y, float current) const
    {
        const auto a = laneArea (lane);
        const float f = juce::jlimit (0.0f, 1.0f, (a.getBottom() - y) / a.getHeight());
        if (lane == 0)
        {
            const float s = sens();
            if (s < 0.005f)
                return current;
            return juce::jlimit (1.0f, 127.0f, 100.0f + ((1.0f + f * 126.0f) - 100.0f) / s);
        }
        return juce::jlimit (-VelocityMap::kStrikeMax, VelocityMap::kStrikeMax, f * VelocityMap::kStrikeMax - knob());
    }
    juce::Point<float> pointPos (int lane, int i) const
    {
        const auto& q = (lane == 0 ? map.strength : map.strike)[(size_t) i];
        return { X (q.x), laneY (lane, shownValue (lane, q.y)) };
    }
    Sel pointAt (juce::Point<float> m) const
    {
        Sel best;
        float bestD = 10.0f;
        for (int lane = 0; lane < lanes(); ++lane)
        {
            const int n = (int) (lane == 0 ? map.strength : map.strike).size();
            for (int i = 0; i < n; ++i)
                if (const float d = pointPos (lane, i).getDistanceFrom (m); d <= bestD)
                {
                    bestD = d;
                    best = { lane, i };
                }
        }
        return best;
    }
    bool onThreshold (juce::Point<float> m) const
    {
        if (! hasRim())
            return false;
        const float tx = thresholdX();
        const auto top = laneArea (0), bottom = laneArea (lanes() - 1);
        // the handle (above the lane only: HIT STRENGTH's point at 127 sits just under it when the
        // threshold is off), or the dashed line itself when it is on
        return (std::abs (m.x - tx) <= 9.0f && m.y >= top.getY() - 18.0f && m.y <= top.getY() - 6.0f)
            || (map.rimFrom > 0 && std::abs (m.x - tx) <= 4.0f && m.y >= top.getY() && m.y <= bottom.getBottom() && pointAt (m).lane < 0);
    }
    void push()
    {
        processor.setVelocityMap (drum, map);
        map = processor.getVelocityMap (drum);
        shownVersion = processor.velocityMapVersion();
        repaint();
    }
    void timerCallback() override
    {
        // a map loaded with a session, or VELOCITY SENSITIVITY / Strike Position moved (the host, SETTINGS)
        if (const int v = processor.velocityMapVersion(); v != shownVersion && drag == Drag::none)
        {
            map = processor.getVelocityMap (drum);
            shownVersion = v;
            if (sel.lane >= 0 && sel.index >= (int) (sel.lane == 0 ? map.strength : map.strike).size())
                sel = {};
            repaint();
        }
        if (! lit.empty())
        {
            const double now = juce::Time::getMillisecondCounterHiRes();
            lit.erase (std::remove_if (lit.begin(), lit.end(), [now] (const LitHit& h) { return now - h.startMs > kHitFadeS * 1000.0; }), lit.end());
            repaint();
        }
        if (const float s = sens(), k = knob(); ! sameValue (s, shownSens) || ! sameValue (k, shownKnob))
        {
            shownSens = s;
            shownKnob = k;
            repaint();
        }
    }

    // the hits' light in a lane, oldest first so the newest is on top
    void paintHits (juce::Graphics& g, int lane)
    {
        const auto a = laneArea (lane);
        const double now = juce::Time::getMillisecondCounterHiRes();
        const juce::Colour glow (0xfff6e8c8);
        for (const auto& h : lit)
        {
            const float b = (float) (1.0 - (now - h.startMs) / (kHitFadeS * 1000.0));
            if (b <= 0.0f || (lane == 1 && ! h.hasPosition))
                continue;
            const float x = X ((float) h.vin);
            // a faint line up the velocity
            g.setGradientFill (juce::ColourGradient::vertical (glow.withAlpha (0.0f), a.getY(), glow.withAlpha (0.28f * b), a.getBottom()));
            g.fillRect (juce::Rectangle<float> (x - 1.0f, a.getY(), 2.0f, a.getHeight()));
            // the glow where it played
            const float y = lane == 0 ? laneY (0, juce::jlimit (1.0f, 127.0f, h.played * 127.0f)) : laneY (1, h.rpos);
            for (const auto& [r, al] : { std::pair { 13.0f, 0.10f }, std::pair { 8.0f, 0.25f }, std::pair { 4.5f, 1.0f } })
            {
                g.setColour (glow.withAlpha (al * b));
                g.fillEllipse (juce::Rectangle<float> (2 * r, 2 * r).withCentre ({ x, y }));
            }
        }
    }

    void paintLane (juce::Graphics& g, int lane)
    {
        const auto a = laneArea (lane);
        const auto endFont = assets.font (kRowSize, 2.0f);
        drawAt (g, assets.font (kRowSize, 2.6f), lane == 0 ? "HIT STRENGTH" : "STRIKE POSITION", a.getX(), a.getY() - 26.0f, palette::label);
        g.setColour (palette::divider);
        for (int v = 16; v < 127; v += 16)
            g.fillRect (juce::Rectangle<float> (X ((float) v), a.getY(), 1.0f, a.getHeight()));
        for (int i = 1; i < 4; ++i)
            g.fillRect (juce::Rectangle<float> (a.getX(), a.getY() + a.getHeight() * (float) i / 4.0f, a.getWidth(), 1.0f));
        drawBoxOutline (g, a.toNearestInt().expanded (1), palette::rowOutline, 1);
        drawAt (g, endFont, lane == 0 ? "HARD" : "EDGE", a.getX() - 14.0f, a.getY() - 5.0f, palette::secondary, Anchor::right);
        drawAt (g, endFont, lane == 0 ? "SOFT" : "CENTER", a.getX() - 14.0f, a.getBottom() - 8.0f, palette::secondary, Anchor::right);

        const bool rimOn = hasRim() && map.rimFrom > 0;
        const float tx = rimOn ? X ((float) map.rimFrom) : a.getRight();
        if (rimOn)
        {
            g.setColour (palette::bronze.withAlpha (0.10f));
            g.fillRect (juce::Rectangle<float> (tx, a.getY(), a.getRight() - tx, a.getHeight()));
        }
        if (lane == 0) // as played, for reference
        {
            const float dashes[] = { 3.0f, 5.0f };
            g.setColour (palette::secondary.withAlpha (0.6f));
            g.drawDashedLine ({ X (1.0f), laneY (0, 1.0f), X (127.0f), laneY (0, 127.0f) }, dashes, 2, 1.0f);
        }

        // the curve as played, through its points
        const auto& pts = lane == 0 ? map.strength : map.strike;
        juce::Path line, fill;
        fill.startNewSubPath (a.getX(), a.getBottom());
        for (int k = 0; k <= 252; ++k)
        {
            const float v = 1.0f + (float) k * 0.5f;
            const juce::Point<float> q (X (v), laneY (lane, shownValue (lane, evalVelCurve (pts, v))));
            if (k == 0) line.startNewSubPath (q);
            else line.lineTo (q);
            fill.lineTo (q);
        }
        fill.lineTo (a.getRight(), a.getBottom());
        fill.closeSubPath();
        g.setColour (palette::bronze.withAlpha (0.07f));
        g.fillPath (fill);
        g.setColour (palette::bronze);
        g.strokePath (line, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        // the points: the ends square, the others round; the selected one lit
        for (int i = 0; i < (int) pts.size(); ++i)
        {
            const auto q = pointPos (lane, i);
            const bool end = i == 0 || i + 1 == (int) pts.size();
            const auto c = (sel.lane == lane && sel.index == i) ? palette::openOutline : palette::bronze;
            const auto r = juce::Rectangle<float> (end ? 11.0f : 13.0f, end ? 11.0f : 13.0f).withCentre (q);
            g.setColour (juce::Colour (0xff121110));
            if (end) g.fillRect (r); else g.fillEllipse (r);
            g.setColour (c);
            if (end) g.drawRect (r, 2.0f); else g.drawEllipse (r.reduced (1.0f), 2.0f);
        }
        paintHits (g, lane); // the hits' light over the points
    }
};

// =====================================================================================
Content::Content (TympanisProcessor& p)
    : processor (p),
      knobSpecs { {
          // LEVEL and PAN on the right, in Cymbalis's VOLUME's and PAN's places (Kris, 2026-12-17), knob A (2026-12-19).
          // STRIKE POSITION, BEATER HEIGHT and HIT VARIATION: hidden, bound sliders the head control under the drum drives
          // (Kris, 2026-12-19); VELOCITY SENSITIVITY: a slider in the VELOCITY MAP window (Cymbalis #129)
          { "strike_pos", true, { 787.0f, 881.0f }, "STRIKE POSITION", "CENTER", "RIM", false },
          // the bass drums in Strike Position's place (Kris, 2026-11-29)
          { "beater_height", true, { 787.0f, 881.0f }, "BEATER HEIGHT", "-2\"", "0", false },
          // not on the bass drums (Kris, 2026-11-29)
          { "hit_variation", true, { 1087.0f, 881.0f }, "HIT VARIATION", "-", "+", false },
          { "level", true, { 1349.0f, 642.0f }, "LEVEL", "-", "+", false },
          { "pan", true, { 1350.0f, 881.0f }, "PAN", "L", "R", true },
      } }
{
    setSize (kDesignWidth, kDesignHeight);
    setOpaque (true);
    processor.clearHits(); // hits from before the editor opened are not shown
    pushKit();

    drumView = std::make_unique<WireView> (assets, WireView::Mode::drum);
    kitView = std::make_unique<WireView> (assets, WireView::Mode::kit);
    smallView = std::make_unique<WireView> (assets, WireView::Mode::small);
    for (auto* v : { drumView.get(), kitView.get(), smallView.get() })
        addChildComponent (*v);
    drumView->setBounds (WireView::area (WireView::Mode::drum));
    kitView->setBounds (WireView::area (WireView::Mode::kit));
    smallView->setBounds (WireView::area (WireView::Mode::small));
    kitView->onDrumClicked = [this] (int d) { editClick ({ SelKind::drum, d }); };
    kitView->onCymbalClicked = [this] (int k) { editClick ({ SelKind::cymbal, k }); };
    kitView->onHatPedalClicked = [this] (int k) { editClick ({ SelKind::pedal, k }); };

    // TUNING  > and VELOCITY MAP  > in the left column under the drum's spec line (Kris, 2026-12-06), on
    // the DRUM page and the tuning view: TUNING opens the tuning view (the TUNING page as it was), the
    // VELOCITY MAP its window in the drum's place on the DRUM page; pressed again, back to the drum
    tuneButton = std::make_unique<FooterButton> (assets, "TUNING  >");
    tuneButton->setBounds (kTuneButton);
    tuneButton->onClick = [this] { showPage (page == tuningPage ? drumPage : tuningPage); };
    addChildComponent (*tuneButton);
    velMapButton = std::make_unique<FooterButton> (assets, "VELOCITY MAP  >");
    velMapButton->setBounds (kVelMapButton);
    velMapButton->onClick = [this] { setVelocityMapOpen (! velMapOpen); };
    addChildComponent (*velMapButton);
    velMapWindow = std::make_unique<VelocityMapWindow> (assets, processor);
    velMapWindow->setBounds (420, 104, 740, 636);
    velMapWindow->onClose = [this] { setVelocityMapOpen (false); };
    addChildComponent (*velMapWindow);
    lugsPage = std::make_unique<LugsPage> (assets, processor);
    lugsPage->setBounds (440, 100, 1060, 840);
    lugsPage->onClose = [this] { setLugsOpen (false); };
    addChildComponent (*lugsPage);

    // SETTINGS: its components in a pane that clips them under the header as the page scrolls
    settingsPane = std::make_unique<juce::Component>();
    settingsPane->setInterceptsMouseClicks (false, true);
    settingsPane->setBounds (kSettingsLeft, kSettingsTop, kDesignWidth - kSettingsLeft, kDesignHeight - kSettingsTop);
    addChildComponent (*settingsPane);

    // SETTINGS: the MIDI MAP grid (buildKitItems), the PRESET box and SAVE AS...
    presetBox = std::make_unique<PresetBox> (assets);
    presetBox->onClick = [this] { openPresetMenu(); };
    addSettingsItem (*presetBox, { 1124, 396 - kMapUp, 224, 26 });
    saveAsButton = std::make_unique<FooterButton> (assets, "SAVE AS...");
    saveAsButton->onClick = [this] { saveMapAs(); };
    addSettingsItem (*saveAsButton, { 1358, 396 - kMapUp, 132, 26 });
    buildKitItems();
    shownKitVersion = processor.kitVersion();
    shownSlotSig = slotSignature();
    buildEditMode();

    // the tabs, 30 units apart, KIT first (Kris, 2026-11-27); tabs[] stays indexed by page
    const char* tabNames[] = { "DRUM", "KIT", "TUNING", "SETTINGS", "CYMBAL" };
    const size_t tabOrder[] = { kitPage, drumPage, cymbalPage, tuningPage, settingsPage };
    float x = kTabLeft;
    for (size_t i : tabOrder)
    {
        tabs[i] = std::make_unique<TabButton> (assets, tabNames[i]);
        if (i == tuningPage)
        {
            // no TUNING tab (Kris, 2026-12-06): TUNING  > on the DRUM page opens it; the DRUM tab stays lit
            addChildComponent (*tabs[i]);
            continue;
        }
        const float w = tabs[i]->inkWidth();
        tabs[i]->setBounds (juce::roundToInt (x), juce::roundToInt (kTabTop) - 6, juce::roundToInt (w) + 2, 36);
        tabs[i]->onClick = [this, i] { showPage ((int) i); };
        addAndMakeVisible (*tabs[i]);
        x += w + kTabGap;
    }

    drumBox = std::make_unique<DropdownBox> (assets, juce::Point<float> { 245.0f, 27.0f }, // the arrow, in the box
                                             DropdownBox::Align::centre);
    drumBox->setBounds (kDrumBox);
    drumBox->onClick = [this] { openDrumMenu(); };
    addChildComponent (*drumBox);
    channelBox = std::make_unique<DropdownBox> (assets, juce::Point<float> { 1484.0f - (float) kChannelBox.getX(), 44.0f - (float) kChannelBox.getY() },
                                                DropdownBox::Align::left);
    channelBox->setBounds (kChannelBox);
    channelBox->onClick = [this] { openChannelMenu(); };
    addAndMakeVisible (*channelBox);

    // CYMBAL: Cymbalis's cymbal page for the selected kit cymbal, its groups at their places (the
    // cymbal area, the knob row and the rows column at Cymbalis's, the pedal 8 lower); the page
    // shows and hides them (showPage). Its popups open in this page's popup layer.
    cymbalTab = std::make_unique<CymbalTab> (
        processor, assets, *this,
        [this] (std::unique_ptr<juce::Component> panel, juce::Rectangle<int> b, std::function<void()> onClose) {
            showPopup (std::move (panel), b, std::move (onClose));
        },
        [this] { closePopup(); });
    {
        using namespace cymbalis::ui;
        auto& cp = cymbalTab->page();
        cp.cymbal().setBounds ({ CymbalView::frameOrigin().x, CymbalView::frameOrigin().y, CymbalView::designWidth, CymbalView::designHeight });
        addChildComponent (cp.cymbal());
        cp.knobs().setBounds ({ KnobRow::frameOrigin().x, KnobRow::frameOrigin().y, KnobRow::designWidth, KnobRow::designHeight });
        addChildComponent (cp.knobs());
        cp.rows().setBounds ({ RowsColumn::frameOrigin().x, RowsColumn::frameOrigin().y, RowsColumn::designWidth, RowsColumn::designHeight });
        addChildComponent (cp.rows());
        cp.pedal().setBounds (kCymbalPedalArea);
        addChildComponent (cp.pedal());
        cp.jingles().setBounds (kCymbalPanelArea);
        addChildComponent (cp.jingles());
        cp.sizzle().setBounds (kCymbalPanelArea);
        addChildComponent (cp.sizzle());
    }
    // the CYMBAL box in the DRUM box's place, VELOCITY MAP  > in TUNING  >'s: it opens Cymbalis's VELOCITY MAP window for
    // the selected kit cymbal's preset over the cymbal, as Cymbalis's button does (Cymbalis #123; Kris, 2026-12-17)
    cymbalBox = std::make_unique<DropdownBox> (assets, juce::Point<float> { 245.0f, 27.0f }, DropdownBox::Align::centre);
    cymbalBox->setBounds (kDrumBox);
    cymbalBox->onClick = [this] { openCymbalMenu(); };
    addChildComponent (*cymbalBox);
    cymbalVelMapButton = std::make_unique<FooterButton> (assets, "VELOCITY MAP  >");
    cymbalVelMapButton->setBounds (kTuneButton);
    cymbalVelMapButton->onClick = [this] { setCymbalMapOpen (! cymbalMapIsOpen); };
    addChildComponent (*cymbalVelMapButton);
    cymbalMapWindow = std::make_unique<cymbalis::ui::VelocityMapWindow> (cymbalTab->model(), cymbalTab->pageFonts());
    cymbalMapWindow->setBounds (kCymbalMapWindow);
    cymbalMapWindow->onClose = [this] { setCymbalMapOpen (false); };
    addChildComponent (*cymbalMapWindow);
    cymbalTab->onHit = [this] (const cymbalis::HitEvent& e) { cymbalMapWindow->showHit (e); }; // lit where it played

    buildTitle();
    if (assets.logoTypeface != nullptr)
    {
        juce::GlyphArrangement ga;
        ga.addLineOfText (assets.logoFont (kLogoSize), "DHammers", 0.0f, 0.0f);
        ga.createPath (logoPath);
        const auto ink = logoPath.getBounds();
        logoPath.applyTransform (juce::AffineTransform::translation (kLogoLeft - ink.getX(), kLogoMidY - ink.getCentreY()));
    }

    // DRUM page: knobs and note boxes
    for (size_t i = 0; i < knobs.size(); ++i)
    {
        knobs[i] = std::make_unique<Knob> (knobSpecs[i].bipolar);
        const auto c = knobSpecs[i].centre;
        knobs[i]->setBounds (juce::roundToInt (c.x) - Knob::size / 2, juce::roundToInt (c.y) - Knob::size / 2, Knob::size, Knob::size);
        knobs[i]->setTitle (knobSpecs[i].label);
        knobs[i]->addListener (this);
        addChildComponent (*knobs[i]);
        if (juce::String (knobSpecs[i].suffix) == "pan")
        {
            knobs[i]->setWidthSlider (&widthSlider); // the drum's WIDTH inside it (mockup WIDTH_in_PAN E)
            widthSlider.addListener (this);
        }
    }
    headControl = std::make_unique<HeadControl> (assets);
    addChildComponent (*headControl);
    for (int b = 0; b < kMaxRows; ++b)
    {
        auto box = std::make_unique<NoteBox> (assets);
        box->setBounds (kNoteBox.withY (kRowTop[(size_t) b]));
        box->onNoteDragged = [this, b] (int n) {
            if ((size_t) b < drumRows.size())
                processor.setRowNote (drumRows[(size_t) b], n);
            refresh();
        };
        box->onClick = [this, b] { openNoteMenu (b); };
        addChildComponent (*box);
        noteBoxes[(size_t) b] = std::move (box);
    }
    shownNotes.fill (-2);

    // TUNING page
    for (const auto& spec : kDrumTuneSpecs)
    {
        drumTuneRows.push_back (std::make_unique<TuneRow> (assets, processor.params, spec));
        addChildComponent (*drumTuneRows.back());
    }
    snaresRow = std::make_unique<TuneRow> (assets, processor.params, kSnaresSpec);
    addChildComponent (*snaresRow);
    wireRow = std::make_unique<TuneRow> (assets, processor.params, kWireSpec);
    addChildComponent (*wireRow);
    hoopsRow = std::make_unique<TuneRow> (assets, processor.params, kHoopsSpec);
    addChildComponent (*hoopsRow);
    headsRow = std::make_unique<TuneRow> (assets, processor.params, kHeadsSpec);
    addChildComponent (*headsRow);
    tomHoopsRow = std::make_unique<TuneRow> (assets, processor.params, kTomHoopsSpec);
    addChildComponent (*tomHoopsRow);
    beaterRow = std::make_unique<TuneRow> (assets, processor.params, kBeaterSpec);
    addChildComponent (*beaterRow);
    kickSizeRow = std::make_unique<TuneRow> (assets, processor.params, kKickSizeSpec);
    addChildComponent (*kickSizeRow);
    for (size_t i = 0; i < kitTuneRows.size(); ++i)
    {
        kitTuneRows[i] = std::make_unique<TuneRow> (assets, processor.params, kKitTuneSpecs[i]);
        kitTuneRows[i]->attach (kKitTuneSpecs[i].suffix, kKitFirstRow + (int) i * kTuneRowStep);
        addChildComponent (*kitTuneRows[i]);
    }
    resetDrumButton = std::make_unique<FooterButton> (assets, "RESET DRUM");
    resetDrumButton->setBounds (1124, kButtonsY, 160, 34);
    resetDrumButton->onClick = [this] { resetParams (false); };
    addChildComponent (*resetDrumButton);
    resetAllButton = std::make_unique<FooterButton> (assets, "RESET ALL");
    resetAllButton->setBounds (1300, kButtonsY, 160, 34);
    resetAllButton->onClick = [this] { resetParams (true); };
    addChildComponent (*resetAllButton);
    // LUGS  > on the LUG DETUNE row: added after the rows, so above them (a row takes clicks across its width)
    lugsButton = std::make_unique<FooterButton> (assets, "LUGS  >");
    lugsButton->setBounds (1410, 212, 80, 25);
    lugsButton->setFont (12.0f, 2.2f);
    lugsButton->onClick = [this] { setLugsOpen (true); };
    addChildComponent (*lugsButton);

    addMouseListener (this, true); // a click anywhere cancels MIDI learn
    const int savedPage = processor.editorPage();
    page = savedPage;
    drum = -1;
    selectDrum (processor.selectedDrum());
    finish = -1;
    setFinish (processor.drumFinish());
    showPage (savedPage);
    refresh();
}

Content::~Content()
{
    // an open popup goes now, with the editor: closePopup() leaves it to the message loop, which would delete it after the
    // editor (and maybe the plugin) is gone, and never in a tool without a message loop, where its scroll bars' timers then
    // outlived JUCE (ThreadSanitizer, 2026-12-17)
    popupClosed = nullptr;
    popup.reset();
    popupLayer.reset();
    removeMouseListener (this);
    for (auto& k : knobs)
        k->removeListener (this);
    for (auto& a : knobAttachments)
        a.reset();
}

juce::String Content::paramId (const char* suffix) const
{
    return juce::String (processor.drumInfo (drum).key) + "_" + suffix;
}

WireView* Content::wireView (int pg) const
{
    return pg == drumPage ? drumView.get() : (pg == kitPage ? kitView.get() : (pg == settingsPage ? nullptr : smallView.get()));
}

void Content::showPage (int pg, bool repaintAll)
{
    closePopup();
    page = juce::jlimit (0, (int) cymbalPage, pg);
    processor.setEditorPage (page);
    for (size_t i = 0; i < tabs.size(); ++i)
        tabs[i]->setActive ((int) i == page || ((int) i == drumPage && page == tuningPage)); // the tuning view is the DRUM tab's
    const bool drumP = page == drumPage, kitP = page == kitPage, tuneP = page == tuningPage;
    if (! drumP)
        velMapOpen = false;   // the window closes with its page
    if (! tuneP || processor.lugCount (drum) <= 0)
        lugsOpen = false;     // the LUGS page too (and on a drum without lugs to turn)
    lugsButton->setVisible (tuneP && ! lugsOpen && processor.lugCount (drum) > 0);
    lugsPage->setVisible (tuneP && lugsOpen);
    if (lugsOpen)
        lugsPage->setDrum (drum);
    drumView->setVisible (drumP && ! velMapOpen);
    velMapWindow->setVisible (drumP && velMapOpen);
    velMapButton->setVisible (drumP || tuneP);
    tuneButton->setVisible (drumP || tuneP);
    tuneButton->setText (tuneP ? "TUNING  <" : "TUNING  >");
    tuneButton->setLit (tuneP);
    velMapButton->setText (velMapOpen ? "VELOCITY MAP  <" : "VELOCITY MAP  >");
    velMapButton->setLit (velMapOpen);
    kitView->setVisible (kitP);
    smallView->setVisible (tuneP);
    layoutEdit();
    const bool setP = page == settingsPage;
    settingsPane->setVisible (setP);
    layoutSettings();
    // the MIDI CHANNEL box: the drum's own on the DRUM page, every drum's on SETTINGS, the kit cymbal's
    // on CYMBAL; none elsewhere
    const bool cymP = page == cymbalPage;
    channelBox->setVisible (drumP || setP || cymP);
    shownChannel = -1;
    cymbalTab->setShown (cymP); // shown again: the cymbal at rest, the pedal at its opening now
    cymbalBox->setVisible (cymP);
    cymbalVelMapButton->setVisible (cymP);
    if (! cymP)
        cymbalMapIsOpen = false; // the window closes with its page, as the drum's
    cymbalTab->page().setCymbalCovered (cymP && cymbalMapIsOpen);
    cymbalMapWindow->setVisible (cymP && cymbalMapIsOpen);
    cymbalVelMapButton->setText (cymbalMapIsOpen ? "VELOCITY MAP  <" : "VELOCITY MAP  >");
    cymbalVelMapButton->setLit (cymbalMapIsOpen);
    shownCymbalPreset = -2;
    drumBox->setVisible (drumP || tuneP);
    drumBox->setBounds (kDrumBox);
    for (size_t i = 0; i < knobs.size(); ++i)
    {
        const juce::String sfx (knobSpecs[i].suffix);
        knobs[i]->setVisible (drumP && (sfx == "level" || sfx == "pan"));   // the others: the head control's
    }
    headControl->setVisible (drumP && ! velMapOpen);   // like the drum view: the window covers it
    for (size_t b = 0; b < noteBoxes.size(); ++b)
        noteBoxes[b]->setVisible (drumP && b < drumRows.size());
    const bool rowsP = tuneP && ! lugsOpen;   // the LUGS page takes the rows' place
    for (size_t i = 0; i < drumTuneRows.size(); ++i)
        drumTuneRows[i]->setVisible (rowsP && drumRowShown[i]);
    snaresRow->setVisible (rowsP && processor.drumInfo (drum).engineOff >= 0);
    wireRow->setVisible (rowsP && processor.drumInfo (drum).engineOff >= 0);
    hoopsRow->setVisible (rowsP && hoopsShown);
    headsRow->setVisible (rowsP && headsShown);
    tomHoopsRow->setVisible (rowsP && tomHoopsShown);
    beaterRow->setVisible (rowsP && ! processor.drumInfo (drum).strikePos);
    kickSizeRow->setVisible (rowsP && ! processor.drumInfo (drum).strikePos && processor.drumInfo (drum).sizeIn < 23.0);   // the 22" kicks only
    for (auto& r : kitTuneRows)
        r->setVisible (rowsP);
    resetDrumButton->setVisible (rowsP);
    resetAllButton->setVisible (rowsP);
    if (repaintAll)
        repaint();
}

int Content::headPressForTest (bool atHandle) const
{
    return headControl->dragAt (atHandle ? headControl->handlePoint() : headControl->dotPoint()) == HeadControl::Drag::variation ? 1 : 0;
}

juce::Component* Content::velocityMapWindowForTest() const
{
    return velMapWindow.get();
}

void Content::showVelocityMapHitForTest (int velocityIn, float played, float rpos, bool hasPosition, double ageSeconds)
{
    velMapWindow->showHit (velocityIn, played, rpos, hasPosition, ageSeconds);
}

void Content::setLugsOpen (bool open)
{
    lugsOpen = open && page == tuningPage && processor.lugCount (drum) > 0;
    showPage (page);
}

void Content::setVelocityMapOpen (bool open)
{
    // from the tuning view too: the window opens on the DRUM page
    velMapOpen = open && (page == drumPage || page == tuningPage);
    if (velMapOpen)
        velMapWindow->setDrum (drum);
    showPage (velMapOpen ? drumPage : page);
}

void Content::setCymbalMapOpen (bool open)
{
    cymbalMapIsOpen = open && page == cymbalPage;
    if (cymbalMapIsOpen)
        cymbalMapWindow->refreshFromModel();
    showPage (page);
}

void Content::setFinish (int f)
{
    f = juce::jlimit (0, 3, f);
    if (f == finish)
        return;
    finish = f;
    processor.setDrumFinish (f);
    const auto wf = (wire::Finish) f;
    for (auto* v : { drumView.get(), kitView.get(), smallView.get() })
        v->setFinish (wf);
}

void Content::selectKitCymbal (int k)
{
    processor.setSelectedKitCymbal (k); // kept only if it has a preset
    if (processor.selectedKitCymbal() != cymbalTab->kitCymbal())
    {
        cymbalTab->setKitCymbal (processor.selectedKitCymbal());
        shownCymbalPreset = -2;
        shownChannel = -1;
        if (cymbalMapIsOpen)
            cymbalMapWindow->refreshFromModel(); // another kit cymbal's map (its preset may be the same)
    }
}

// The KIT page: a kit cymbal played or clicked there becomes the selected kit cymbal (the CYMBAL
// tab's) and what SELECTED shows; one clicked is highlighted, and the drum is not (one highlight).
void Content::showKitCymbal (int k, bool clicked)
{
    editPedal = -1;
    selectKitCymbal (k);
    kitView->setCymbal (k, clicked);
    kitView->setDrum (drum, false);
    setKitShown (k);
}

// What SELECTED shows on the KIT page: a kit cymbal (its preset), or the drum (-1).
void Content::setKitShown (int k)
{
    const int pr = k >= 0 ? processor.getKitCymbalPreset (k) : -1;
    const int key = k >= 0 ? k * 64 + pr + 1 : -1;
    if (key == kitShownKey)
        return;
    kitShownCymbal = k;
    kitShownKey = key;
    repaint (kSelectedArea);
}

void Content::selectDrum (int d, bool fromPlay)
{
    editPedal = -1;
    d = juce::jlimit (0, kMaxDrums - 1, d);
    if (! processor.drumActive (d))
        return;
    // SELECTED on the KIT page shows the drum again, and no cymbal is highlighted there
    kitView->setCymbal (-1, false);
    setKitShown (-1);
    if (d == drum)
    {
        if (! fromPlay)
            kitView->setDrum (d, true);   // clicked: highlighted, even if playing it had selected it
        return;
    }
    drum = d;
    processor.setSelectedDrum (d);
    drumView->setDrum (d);
    // the KIT page highlights a drum clicked or chosen, not one played (Kris, 2026-11-28: the bass
    // drums lit up as they were played); its head lights on the hit as before
    kitView->setDrum (d, ! fromPlay);
    smallView->setDrum (d);
    drumBox->setText (drumTitle (processor, d));
    drumRows.clear();
    for (size_t r = 0; r < processor.rows().size(); ++r)
        if (processor.rows()[r].drum == d)
            drumRows.push_back ((int) r);
    shownNotes.fill (-2);
    attachDrum();
    layoutTuningRows();
    if (page == kitPage && fromPlay)
    {
        // played on the KIT page: there only SELECTED shows it (the rest is the other pages')
        showPage (page, false);
        repaint (kSelectedArea);
    }
    else
        showPage (page);
}

// The DRUM page's knobs to the selected drum's parameters (and its velocity map to the window).
// The head control for the selected drum: its lugs and size, the sliders it drives, its place under the drum (the
// bass drums' lower, under their pedal; Kris, 2026-12-19, mockups DRUM_v2).
void Content::placeHeadControl()
{
    const bool kick = ! processor.drumInfo (drum).strikePos;
    const auto& look = wire::drumLook (drum);
    const auto knobFor = [this] (const char* sfx) -> juce::Slider* {
        for (size_t i = 0; i < knobSpecs.size(); ++i)
            if (juce::String (knobSpecs[i].suffix) == sfx) return knobs[i].get();
        return nullptr;
    };
    headControl->setDrum (drum, shownWoodHoops[(size_t) drum], shownCalf[(size_t) drum], look.lugs, kick, look.diameter, knobFor (kick ? "beater_height" : "strike_pos"), kick ? nullptr : knobFor ("hit_variation"));
    headControl->setBounds (HeadControl::boundsFor (kick ? juce::Point<float> (787.0f, 872.0f) : juce::Point<float> (787.0f, 815.0f)));
}

void Content::attachDrum()
{
    velMapWindow->setDrum (drum);
    if (lugsOpen && processor.lugCount (drum) > 0)
        lugsPage->setDrum (drum);
    else if (lugsOpen)
        setLugsOpen (false);
    placeHeadControl();
    for (size_t i = 0; i < knobs.size(); ++i)
    {
        knobAttachments[i].reset();
        const auto& spec = knobSpecs[i];
        if (spec.perDrum && (juce::String (spec.suffix) == "strike_pos" || juce::String (spec.suffix) == "hit_variation") && ! processor.drumInfo (drum).strikePos)
            continue; // the bass drums have none
        if (spec.perDrum && juce::String (spec.suffix) == "beater_height" && processor.drumInfo (drum).strikePos)
            continue; // the bass drums only
        const juce::String id = spec.perDrum ? paramId (spec.suffix) : juce::String (spec.suffix);
        knobAttachments[i] = makeSettingAttachment (processor.params, id, *knobs[i]);
        if (auto* prm = processor.parameter (id))
            knobs[i]->setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
    }
    // the drum's WIDTH, shown and dragged inside the PAN knob
    widthAttachment.reset();
    widthAttachment = makeSettingAttachment (processor.params, paramId ("width"), widthSlider);
    if (auto* prm = processor.parameter (paramId ("width")))
        widthSlider.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
    for (size_t i = 0; i < knobs.size(); ++i)
        if (juce::String (knobSpecs[i].suffix) == "pan")
            knobs[i]->repaint();
}

// The TUNING page's drum rows, 56 apart from y 160: only those the drum has (Kris, 2026-12-05: a row
// that does nothing on a drum is left out, not greyed out; the rows below move up).
void Content::layoutTuningRows()
{
    const auto& info = processor.drumInfo (drum);
    const juce::String key (info.key);
    // which rows the drum has (Kris, 2026-12-05: a row that does nothing on a drum is left out)
    // the Snare's HOOPS; by type, so another type in the Snare's slot (the copper snare: no wood hoops, Kris
    // 2026-12-12; the piccolo: die-cast only) has none
    hoopsShown = tympanis::typeKey (info) == "snare1";
    // by the slot's own info (the default kit's table by slot read past its end for an added drum in slot 16 on)
    tomHoopsShown = hasTomWoodHoops (info);                     // the toms' HOOPS
    headsShown = hasHeadChoice (info);
    const bool snares = info.engineOff >= 0, kick = ! info.strikePos;
    for (size_t i = 0; i < drumTuneRows.size(); ++i)
    {
        const juce::String sfx (kDrumTuneSpecs[i].suffix);
        // Lug Detune does nothing on the bass drums (Kris, 2026-11-27); Size (the shell's depth) plays on Toms
        // 1-4 and the floor toms only; the bass drums have their SIZE switch in its place, the snares none; Shell
        // Resonance not on the roto-toms (no shell; Kris, 2026-12-28: until then its row stayed shown on one chosen
        // after a drum with it, still holding that drum's setting, and RESET DRUM reset it)
        drumRowShown[i] = ! (sfx == "lug_detune" && kick) && ! (sfx == "size" && ! info.depth) && ! (sfx == "shell" && ! hasShell (info));
    }
    // the rows by name: put one at a row's top
    const auto put = [this, &info] (const juce::String& what, int top) {
        if (what == "snares") snaresRow->attach (paramId ("snares"), top);
        else if (what == "wire") wireRow->attach (paramId ("wire_tension"), top);
        else if (what == "hoops") (hoopsShown ? hoopsRow : tomHoopsRow)->attach (paramId ("hoops"), top);
        else if (what == "heads")
        {
            // the heads as recorded (Kris, 2026-12-31): COATED on the snares, CLEAR on the toms and bass drums (STANDARD
            // before); CALFTONE the other way
            const juce::String asRecorded = drumKind (info) == KitKind::snare ? "COATED" : "CLEAR";
            headsRow->attach (paramId ("heads"), top, asRecorded);
            headsRow->setOffValue (asRecorded);
        }
        else if (what == "beater") beaterRow->attach (paramId ("beater"), top);
        else if (what == "size" && ! info.strikePos) kickSizeRow->attach (paramId ("size"), top);         // a bass drum: 22" / 18"
        else
            for (size_t i = 0; i < drumTuneRows.size(); ++i)
                if (what == kDrumTuneSpecs[i].suffix)
                {
                    if (what == "size") // the shell's depth, -4 .. +2" (the floor toms down to 8")
                        drumTuneRows[i]->attach (paramId ("size"), top, sizeText (info.depthIn - depthDownIn (info)), sizeText (info.depthIn + depthUpIn (info)));
                    else
                        drumTuneRows[i]->attach (paramId (kDrumTuneSpecs[i].suffix), top);
                }
    };
    const auto has = [&] (const juce::String& what) {
        if (what == "snares" || what == "wire") return snares;
        if (what == "hoops") return hoopsShown || tomHoopsShown;
        if (what == "heads") return headsShown;
        if (what == "beater") return kick;
        if (what == "size") return info.depth || kick;
        if (what == "lug_detune") return ! kick;
        if (what == "shell") return hasShell (info);   // not the roto-toms (Kris, 2026-12-11)
        return true;   // tune, decay
    };
    // every row in its own place on every drum, a gap where a drum has none (Kris, 2026-12-06, layout B: the
    // rows all drums have in the same place); SNARES and a bass drum's BEATER share one, never on one drum.
    // Until then the rows were packed, the Snare's SNARES, WIRE TENSION and HOOPS first.
    const std::array<juce::StringArray, 9> slots { { { "tune" }, { "lug_detune" }, { "decay" }, { "size" }, { "shell" }, { "hoops" },
                                                     { "heads" }, { "snares", "beater" }, { "wire" } } };
    for (size_t k = 0; k < slots.size(); ++k)
        for (const auto& what : slots[k])
            if (has (what))
                put (what, kTuneFirstRow + (int) k * kDrumRowStep);
}

bool Content::drumModified() const
{
    if (processor.drumInfo (drum).engineOff >= 0 && (snaresRow->changed() || wireRow->changed()))
        return true;
    if ((hoopsShown && hoopsRow->changed()) || (tomHoopsShown && tomHoopsRow->changed()))
        return true;
    if ((headsShown && headsRow->changed()) || (! processor.drumInfo (drum).strikePos && beaterRow->changed()))
        return true;
    if (! processor.drumInfo (drum).strikePos && kickSizeRow->changed())
        return true;
    for (size_t i = 0; i < drumTuneRows.size(); ++i)
        if (drumRowShown[i] && drumTuneRows[i]->changed())
            return true;
    for (auto& r : kitTuneRows)
        if (r->changed())
            return true;
    return false;
}

void Content::resetParams (bool wholeKit)
{
    if (wholeKit)
    {
        for (auto* prm : processor.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm))
            {
                rp->beginChangeGesture();
                rp->setValueNotifyingHost (rp->getDefaultValue());
                rp->endChangeGesture();
            }
        for (auto* rp : processor.drumSettingList())
            rp->setValueNotifyingHost (rp->getDefaultValue());
        return;
    }
    // the rows shown only: a row left out may still hold the drum chosen before
    for (size_t i = 0; i < drumTuneRows.size(); ++i)
        if (drumRowShown[i])
            drumTuneRows[i]->reset();
    if (! processor.drumInfo (drum).strikePos)
        kickSizeRow->reset();
    if (processor.drumInfo (drum).engineOff >= 0)
    {
        snaresRow->reset();
        wireRow->reset();
    }
    if (hoopsShown)
        hoopsRow->reset();
    if (tomHoopsShown)
        tomHoopsRow->reset();
    if (headsShown)
        headsRow->reset();
    if (! processor.drumInfo (drum).strikePos)
        beaterRow->reset();
}

// ---------------------------------------------------------------------------------------------
void Content::showHit (int row, float velocity, double ageSeconds, float landedR, float landedAngle)
{
    const auto& nr = processor.rows()[(size_t) row];
    const double now = juce::Time::getMillisecondCounterHiRes();
    litUntilMs[(size_t) row] = now + 250.0 + 250.0 * velocity - ageSeconds * 1000.0;
    // where the stick lands: the head at its Strike Position, a bass drum's beater where it is
    // (straight above the centre, by its Beater Height: Kris, 2026-11-29), a rim shot at the edge,
    // a side stick at the edge and softer
    double rpos = 0.3;
    float v = velocity;
    bool beater = false;
    if (nr.art == Art::Head)
    {
        if (processor.drumInfo (nr.drum).strikePos)
        {
            if (landedR >= 0.0f)
                rpos = landedR;   // where it landed (Hit Variation: Kris, 2026-11-29)
            else if (auto* s = processor.parameterRaw (juce::String (processor.drumInfo (nr.drum).key) + "_strike_pos"))
                rpos = s->load();
        }
        else if (auto* b = processor.parameterRaw (juce::String (processor.drumInfo (nr.drum).key) + "_beater_height"))
        {
            const bool small = wire::kickSmall (nr.drum);   // the 18" bass drum, raised 2"
            rpos = wire::beaterRadius (small ? 18.0 : processor.drumInfo (nr.drum).sizeIn, -b->load(), small ? 2.0 : 0.0);
            beater = true;
        }
    }
    else if (nr.art == Art::Rim)
        rpos = 0.97;
    else
    {
        rpos = 0.9;
        v *= 0.5f;
    }
    // round the head: where it landed from where it was aimed (near the drummer), when known
    const double dev = landedR >= 0.0f ? (double) landedAngle : std::numeric_limits<double>::quiet_NaN();
    if (page == drumPage)
        drumView->strike (nr.drum, v, rpos, ageSeconds, beater, dev);
    else if (page == kitPage)
    {
        kitView->strike (nr.drum, v, rpos, ageSeconds, beater, dev);
        kitHitDrum = nr.drum; // refresh() selects it (Kris, 2026-11-26)
    }
}

void Content::pushKit()
{
    std::vector<wire::KitSlot> ks ((size_t) kMaxDrums);
    for (int d = 0; d < kMaxDrums; ++d)
        if (processor.drumActive (d))
        {
            auto& s = ks[(size_t) d];
            s.active = true;
            s.type = std::string (typeKey (processor.drumInfo (d)));
            s.key = processor.drumInfo (d).key;
            const auto p = processor.drumPose (d);
            s.placed = p.placed;
            s.pose = { p.x, p.y, p.z, p.forward, p.sideways, p.turn, p.size };
        }
    wire::setKit (ks);
    std::vector<wire::KitCymbalPlace> cs ((size_t) kNumKitCymbals);
    for (int k = 0; k < kNumKitCymbals; ++k)
    {
        const auto p = processor.kitCymbalPose (k);
        cs[(size_t) k].placed = p.placed;
        cs[(size_t) k].pose = { p.x, p.y, p.z, p.forward, p.sideways, p.turn, p.size };
        const auto pp = processor.hatPedalPose (k);
        cs[(size_t) k].pedalPlaced = pp.placed;
        cs[(size_t) k].pedal = { pp.x, pp.y, 0, 0, 0, pp.turn };
        const auto cb = processor.hatCable (k);
        cs[(size_t) k].cablePlaced = cb.placed;
        cs[(size_t) k].cable = cb.xy;
    }
    wire::setKitCymbalPlaces (cs);
    wireOwner = this;
}

const void* Content::wireOwner = nullptr;

// The processor's kit changed (a drum added, removed, replaced or moved; a session or kit file): the
// drawings, the DRUM list's drum, the SETTINGS rows follow.
void Content::kitChanged()
{
    shownKitVersion = processor.kitVersion();
    pushKit();
    for (auto* v : { drumView.get(), kitView.get(), smallView.get() })
        v->kickSizesChanged();
    kitView->setKitCymbals ({});   // their places again
    const auto sig = slotSignature();
    if (sig == shownSlotSig)
    {
        // a drum or cymbal moved: the drawings only
        refreshEdit();
        return;
    }
    shownSlotSig = sig;
    buildKitItems();
    layoutSettings();
    setSettingsScroll (settingsScroll);
    shownKickSmall.fill (false);
    for (int d = 0; d < kMaxDrums; ++d)
        wire::setKickSmall (d, false);
    // the drum shown: its settings may be new objects (another type), its rows others
    int d = processor.drumActive (drum) ? drum : processor.selectedDrum();
    if (! processor.drumActive (d))
        for (int e = 0; e < kMaxDrums; ++e)
            if (processor.drumActive (e)) { d = e; break; }
    const int cym = kitShownCymbal, ped = editPedal;
    drum = -1;
    selectDrum (d, false);
    // a cymbal or the hi-hat pedal selected stays selected
    if (cym >= 0 && processor.isKitCymbalOn (cym) && processor.getKitCymbalPreset (cym) >= 0)
        showKitCymbal (cym, true);
    editPedal = ped;
    refreshEdit();
    repaint();
}

std::vector<std::string> Content::slotSignature() const
{
    std::vector<std::string> sig;
    for (int d = 0; d < kMaxDrums; ++d)
        if (processor.drumActive (d))
            sig.push_back (std::to_string (d) + ":" + std::string (typeKey (processor.drumInfo (d))) + ":" + processor.drumInfo (d).key + ":" + processor.drumInfo (d).name);
    return sig;
}

void Content::refresh()
{
    // the kit drawn is this editor's (another instance's editor may have drawn its own)
    if (processor.kitVersion() != shownKitVersion)
        kitChanged();
    else if (wireOwner != this)
    {
        pushKit();
        for (auto* v : { drumView.get(), kitView.get(), smallView.get() })
            v->kickSizesChanged();
        kitView->setKitCymbals ({});
        shownKickSmall.fill (false);
    }
    if (editing && page == kitPage)
        refreshEdit();
    TympanisProcessor::HitEvent e;
    kitHitDrum = -1;
    while (processor.popHit (e))
        if (e.row >= 0 && (size_t) e.row < processor.rows().size())
        {
            showHit (e.row, e.velocity, 0.0, e.rpos, e.angle);
            // the VELOCITY MAP window lights the hits on its drum (no strike position for a side stick)
            const auto& row = processor.rows()[(size_t) e.row];
            if (row.drum == drum && row.art == Art::Head)
                headControl->addHit (e.rpos, e.angle);   // where it landed, on the head control (rim shots don't move)
            if (velMapOpen && row.drum == drum && e.velocityIn > 0)
                velMapWindow->showHit (e.velocityIn, e.velocity, e.rpos, processor.drumInfo (drum).strikePos && row.art != Art::Side && e.rpos >= 0.0f);
        }
    // the KIT page: a drum played becomes the selected drum (the last one this tick), so the DRUM
    // page shows it; not while a menu is open (selecting closes it)
    if (kitHitDrum >= 0 && popup == nullptr && ! editing)   // the edit mode: playing leaves the selection
        selectDrum (kitHitDrum, true);

    // The kit cymbals' hits: the selected one's to its page; on the KIT page a kit cymbal played
    // becomes the selected kit cymbal (the last one this tick), not while a menu is open. A
    // cymbal hit never changes the selected drum.
    {
        TympanisProcessor::CymbalHitEvent ce;
        kitHitCymbal = -1;
        while (processor.popCymbalHit (ce))
        {
            if (ce.kitCymbal == cymbalTab->kitCymbal())
                cymbalTab->addHit (ce.hit);
            if (page == kitPage && processor.getKitCymbalPreset (ce.kitCymbal) >= 0)
            {
                kitHitCymbal = ce.kitCymbal;
                // its drawing moves and flashes as on Cymbalis's page (one with a position)
                kitView->strikeCymbal (ce.kitCymbal, ce.hit.position, ce.hit.velocity,
                                       ce.hit.stick == (std::int8_t) cymbalis::Stick::shoulder, ce.hit.rim, 0.0, -1.0, ce.hit.slot);
            }
        }
        if (kitHitCymbal >= 0 && popup == nullptr && ! editing)
            showKitCymbal (kitHitCymbal, false);
        // the selection moved by the processor (a session, its preset taken away)
        if (processor.selectedKitCymbal() != cymbalTab->kitCymbal())
            selectKitCymbal (processor.selectedKitCymbal());
        cymbalTab->refresh();
        // the KIT page's cymbals: each kit cymbal on with a preset (drawn if it has a position), the
        // hats' opening; SELECTED back to the drum when the kit cymbal it shows has none or is off,
        // its name again when its preset changed
        std::vector<int> presets ((size_t) kNumKitCymbals, -1);
        for (int c = 0; c < kNumKitCymbals; ++c)
            if (processor.isKitCymbalOn (c))
                presets[(size_t) c] = processor.getKitCymbalPreset (c);
        kitView->setKitCymbals (presets);
        if (page == kitPage)
            for (int c = 0; c < kNumKitCymbals; ++c)
            {
                const int p = presets[(size_t) c];
                if (p >= 0 && cymbalis::kPresets[(size_t) p].pedal)
                    kitView->setCymbalOpening (c, processor.getKitCymbalPedalOpenness (c));
                // the jingle rings (PRIMAL STACK's), each switched and shaking as the kit cymbal's instrument has them
                std::array<bool, wire::KitCymbalWire::kJingleRings> on {};
                std::array<float, wire::KitCymbalWire::kJingleRings * wire::KitCymbalWire::kJinglePairs> shakes {};
                if (p >= 0 && processor.kitCymbalPresetHasJingles (c, p))
                    for (int r = 0; r < wire::KitCymbalWire::kJingleRings && r < cymbalis::jingleRingCount (p); ++r)
                    {
                        on[(size_t) r] = processor.getKitCymbalJinglesOn (c, p, r);
                        for (int q = 0; on[(size_t) r] && q < wire::KitCymbalWire::kJinglePairs; ++q)
                            shakes[(size_t) (r * wire::KitCymbalWire::kJinglePairs + q)] = processor.getKitCymbalJingleShake (c, r, q);
                    }
                kitView->setCymbalJingles (c, on.data(), shakes.data());
            }
        if (kitShownCymbal >= 0)
        {
            if (presets[(size_t) kitShownCymbal] < 0)
            {
                kitView->setCymbal (-1, false);
                setKitShown (-1);
            }
            else
                setKitShown (kitShownCymbal);
        }
        const int k = cymbalTab->kitCymbal(), pr = processor.getKitCymbalPreset (k);
        if (const int key = k * 64 + pr + 1; key != shownCymbalPreset)
        {
            shownCymbalPreset = key;
            cymbalBox->setText (pr >= 0 ? juce::String (cymbalis::kPresets[(size_t) pr].name) : juce::String ("NO CYMBAL"));
            repaint (juce::Rectangle<int> (0, kDrumBox.getBottom(), 400, kTuneButton.getY() - kDrumBox.getBottom())); // the rows under it
        }
    }

    // Size (the shell's depth) on Toms 1-4 and the floor toms: the drawings follow it
    std::array<double, kMaxDrums> depthOff {};
    for (size_t d = 0; d < (size_t) kMaxDrums; ++d)
        if (processor.drumActive ((int) d))
        if (processor.drumInfo ((int) d).depth)
            if (auto* v = processor.parameterRaw (juce::String (processor.drumInfo ((int) d).key) + "_size"))
                depthOff[d] = (double) v->load() - processor.drumInfo ((int) d).depthIn;
    if (depthOff != shownDepthOff)
    {
        shownDepthOff = depthOff;
        drumView->setDepths (depthOff);
        kitView->setDepths (depthOff);
        smallView->setDepths (depthOff);
        repaint (juce::Rectangle<int> (0, kDrumBox.getBottom(), 400, kTuneButton.getY() - kDrumBox.getBottom())); // the spec line's rows
    }
    // the SNARES switches: the throw-offs' levers follow
    std::array<bool, kMaxDrums> snaresOff {};
    for (size_t d = 0; d < (size_t) kMaxDrums; ++d)
        if (processor.drumActive ((int) d))
        if (processor.drumInfo ((int) d).engineOff >= 0)
            if (auto* v = processor.parameterRaw (juce::String (processor.drumInfo ((int) d).key) + "_snares"))
                snaresOff[d] = v->load() < 0.5f;
    if (snaresOff != shownSnaresOff)
    {
        shownSnaresOff = snaresOff;
        drumView->setSnaresOff (snaresOff);
        kitView->setSnaresOff (snaresOff);
        smallView->setSnaresOff (snaresOff);
    }
    // HOOPS: the Snare's (maple) and the toms' (purpleheart) drawn wood or die-cast on every page
    std::array<bool, kMaxDrums> wood {};
    for (size_t d = 0; d < (size_t) kMaxDrums; ++d)
        if (processor.drumActive ((int) d))
        if (auto* v = processor.parameterRaw (juce::String (processor.drumInfo ((int) d).key) + "_hoops"))
            wood[d] = v->load() > 0.5f;
    // the bass drums' SIZE: 18" drawn on every page, the title and spec line following
    {
        std::array<bool, kMaxDrums> small {};
        for (int d = 0; d < kMaxDrums; ++d)
            if (processor.drumActive (d) && ! processor.drumInfo (d).strikePos)
                if (auto* v = processor.parameterRaw (juce::String (processor.drumInfo (d).key) + "_size"))
                    small[(size_t) d] = v->load() > 0.5f;
        if (small != shownKickSmall)
        {
            shownKickSmall = small;
            for (int d = 0; d < kMaxDrums; ++d)
                wire::setKickSmall (d, small[(size_t) d]);
            for (auto* v : { drumView.get(), kitView.get(), smallView.get() })
                v->kickSizesChanged();
            drumBox->setText (drumTitle (processor, drum));
            repaint();
        }
    }
    if (wood != shownWoodHoops)
    {
        shownWoodHoops = wood;
        drumView->setWoodHoops (wood);
        kitView->setWoodHoops (wood);
        smallView->setWoodHoops (wood);
        placeHeadControl();
    }
    // HEADS and BEATER: calftone heads and the felt beater drawn on every page
    std::array<bool, kMaxDrums> calf {}, felt {};
    for (size_t d = 0; d < (size_t) kMaxDrums; ++d)
    if (processor.drumActive ((int) d))
    {
        if (auto* v = processor.parameterRaw (juce::String (processor.drumInfo ((int) d).key) + "_heads"))
            calf[d] = v->load() > 0.5f;
        if (auto* v = processor.parameterRaw (juce::String (processor.drumInfo ((int) d).key) + "_beater"))
            felt[d] = v->load() > 0.5f;
    }
    if (calf != shownCalf || felt != shownFelt)
    {
        shownCalf = calf;
        shownFelt = felt;
        drumView->setHeads (calf, felt);
        kitView->setHeads (calf, felt);
        smallView->setHeads (calf, felt);
        placeHeadControl();
    }
    // the toms' lug turns (the LUGS page's and LUG DETUNE's): their head grids tinted on every page (Kris, 2026-12-25,
    // mockup LUGTINT B)
    {
        std::array<wire::LugTurns, kMaxDrums> turns {};
        for (size_t d = 0; d < (size_t) kMaxDrums; ++d)
            if (processor.drumActive ((int) d))
                turns[d].n = processor.lugTurnsShown ((int) d, turns[d].t.data());
        bool same = true;
        for (size_t d = 0; d < turns.size() && same; ++d)
            same = wire::sameTurns (turns[d], shownLugTurns[d]);
        if (! same)
        {
            shownLugTurns = turns;
            drumView->setLugTurns (turns);
            kitView->setLugTurns (turns);
            smallView->setLugTurns (turns);
        }
        if (drum >= 0 && drum < kMaxDrums)
            headControl->setLugTurns (shownLugTurns[(size_t) drum]);
    }
    {
        // the bass drums' Beater Height: the KIT page's pedals follow it
        std::array<double, kMaxDrums> drops {};
        for (size_t d = 0; d < (size_t) kMaxDrums; ++d)
            if (processor.drumActive ((int) d))
            if (auto* b = processor.parameterRaw (juce::String (processor.drumInfo ((int) d).key) + "_beater_height"))
                drops[d] = -b->load();
        kitView->setBeaterDrops (drops);
        drumView->setBeaterDrops (drops);
    }

    const double now = juce::Time::getMillisecondCounterHiRes();
    for (size_t b = 0; b < noteBoxes.size(); ++b)
    {
        if (b >= drumRows.size())
            continue;
        const int row = drumRows[b];
        const bool on = now < litUntilMs[(size_t) row];
        if (on != lit[(size_t) row])
        {
            lit[(size_t) row] = on;
            noteBoxes[b]->setLit (on);
            repaint (rowLabelArea ((int) b));
        }
        const int n = processor.getRowNote (row);
        if (n != shownNotes[b])
        {
            shownNotes[b] = n;
            noteBoxes[b]->setNote (n);
        }
    }
    // the MIDI CHANNEL box: the selected drum's own channel on the DRUM page (bronze when it
    // differs from the channel set for all), the channel set for all on SETTINGS
    // (the CYMBAL page: the kit cymbal's own channel, never bronze: each kit cymbal has its own)
    const int all = processor.getMidiChannel();
    const int ch = page == drumPage ? processor.getDrumChannel (drum) : (page == cymbalPage ? processor.getKitCymbalChannel (cymbalTab->kitCymbal()) : all);
    const int shownKey = ch * 2 + (page == drumPage && ch != all ? 1 : 0);
    if (shownKey != shownChannel)
    {
        shownChannel = shownKey;
        channelBox->setText (juce::String (ch));
        channelBox->setAccent (page == drumPage && ch != all);
    }
    // SETTINGS: the grid's notes, the map's name, the drums on their own channel
    if (page == settingsPage)
    {
        for (size_t r = 0; r < gridBoxes.size(); ++r)
            if (const int n = processor.getRowNote ((int) r); n != shownGridNotes[r])
            {
                shownGridNotes[r] = n;
                gridBoxes[r]->setNote (n);
            }
        // a kit cymbal switched on or off, or another preset chosen for it: its rows again
        if (cymbalSignature() != shownCymSig)
        {
            closePopup();
            buildKitItems();
            layoutSettings();
            setSettingsScroll (settingsScroll);
            repaint();
        }
        for (size_t i = 0; i < gridCymBoxes.size(); ++i)
        {
            const auto [k, s] = gridCymCells[i];
            if (const int n = s == -2 ? processor.getKitCymbalChokeCc (k) : s < 0 ? processor.getKitCymbalPedalCc (k) : processor.getKitCymbalNote (k, s);
                n != shownCymNotes[i])
            {
                shownCymNotes[i] = n;
                gridCymBoxes[i]->setNote (n);
            }
        }
        const auto mapText = processor.mapName() + (processor.mapModified() ? " *" : "");
        if (mapText != shownMapText)
        {
            shownMapText = mapText;
            presetBox->setText (mapText);
        }
        const auto own = ownChannelsText();
        if (own != shownOwnChannels)
        {
            shownOwnChannels = own;
            repaint (440, 392 - kMapUp - settingsScroll, 600, 34);
        }
    }
    const int learn = processor.midiLearnRow();
    if (learn != shownLearn)
    {
        shownLearn = learn;
        learnStartMs = now;
    }
    const float pulse = 0.6f + 0.4f * (float) std::cos (juce::MathConstants<double>::twoPi * 1.25 * (now - learnStartMs) * 0.001);
    for (size_t b = 0; b < noteBoxes.size(); ++b)
        noteBoxes[b]->setLearning (b < drumRows.size() && drumRows[b] == learn, pulse);
    if (page == settingsPage) // MIDI MAP: the row learning pulses LEARN, a drum's or a kit cymbal's
    {
        for (size_t r = 0; r < gridBoxes.size(); ++r)
            gridBoxes[r]->setLearning ((int) r == learn, pulse);
        for (size_t i = 0; i < gridCymBoxes.size(); ++i)
            gridCymBoxes[i]->setLearning (gridCymCells[i].second >= 0 && processor.getKitCymbalLearnRow (gridCymCells[i].first) == gridCymCells[i].second, pulse);
    }
    if (page == tuningPage)
    {
        const bool m = drumModified();
        if (m != shownModified)
        {
            shownModified = m;
            repaint (440, 820, 300, 50);
        }
    }
}

void Content::mouseDown (const juce::MouseEvent& e)
{
    scrollGrab = -1;
    if (page == cymbalPage && popup == nullptr)
        cymbalTab->page().clicked (e.eventComponent); // a click anywhere ends the kit cymbal's MIDI learn
    if (page == settingsPage && e.eventComponent == this && popup == nullptr && e.position.x >= kScrollBarX - 10.0f
        && e.position.x <= kScrollBarX + 14.0f && e.position.y >= kScrollBarTop && e.position.y <= kScrollBarBottom)
    {
        // the scroll bar: grab the thumb, or jump so it centres on the click
        auto t = scrollThumb();
        if (! t.contains (t.getCentreX(), e.position.y))
        {
            const float len = kScrollBarBottom - kScrollBarTop;
            setSettingsScroll (juce::roundToInt ((e.position.y - t.getHeight() * 0.5f - kScrollBarTop) / juce::jmax (1.0f, len - t.getHeight())
                                                 * (float) settingsScrollMax()));
            t = scrollThumb();
        }
        scrollGrab = juce::roundToInt (e.position.y - t.getY());
    }
    const int learn = processor.midiLearnRow();
    if (learn < 0 || popup != nullptr)
        return;
    for (size_t b = 0; b < drumRows.size(); ++b)
        if (drumRows[b] == learn && e.eventComponent == noteBoxes[b].get())
            return;
    processor.cancelMidiLearn();
    refresh();
}

// ---------------------------------------------------------------------------------------------
juce::Rectangle<int> Content::knobLabelArea (int k) const
{
    const auto c = knobSpecs[(size_t) k].centre;
    return juce::Rectangle<float> (c.x - 150.0f, c.y - kKnobLabelAbove - 8.0f, 300.0f, 30.0f).toNearestInt();
}

int Content::panKnobIndex() const
{
    for (size_t i = 0; i < knobSpecs.size(); ++i)
        if (juce::String (knobSpecs[i].suffix) == "pan")
            return (int) i;
    return -1;
}

void Content::sliderValueChanged (juce::Slider* s)
{
    if (s == &widthSlider)
    {
        if (const int k = panKnobIndex(); k >= 0)
            knobs[(size_t) k]->repaint(); // the wedge
    }
    if (draggingKnob >= 0 && (knobs[(size_t) draggingKnob].get() == s || (draggingWidth && s == &widthSlider)))
        repaint (knobLabelArea (draggingKnob));
}

void Content::sliderDragStarted (juce::Slider* s)
{
    for (size_t i = 0; i < knobs.size(); ++i)
        if (knobs[i].get() == s)
            draggingKnob = (int) i;
    if (s == &widthSlider)
    {
        draggingKnob = panKnobIndex(); // the PAN label reads WIDTH n% while it is dragged
        draggingWidth = true;
    }
    if (draggingKnob >= 0)
        repaint (knobLabelArea (draggingKnob));
}

void Content::sliderDragEnded (juce::Slider*)
{
    if (draggingKnob >= 0)
        repaint (knobLabelArea (draggingKnob));
    draggingKnob = -1;
    draggingWidth = false;
}

void Content::showPopup (std::unique_ptr<juce::Component> panel, juce::Rectangle<int> bounds, std::function<void()> onClose)
{
    closePopup();
    popupClosed = std::move (onClose);
    popupLayer = std::make_unique<PopupLayer> ([this] { closePopup(); });
    popupLayer->setBounds (getLocalBounds());
    addAndMakeVisible (*popupLayer);
    popup = std::move (panel);
    popup->setBounds (bounds.constrainedWithin (getLocalBounds()));
    addAndMakeVisible (*popup);
}

int Content::popupScrollForTest (int y)
{
    auto* l = dynamic_cast<ScrollList*> (popup.get());
    if (l == nullptr)
        return 0;
    if (y >= 0)
        l->scrollTo (y);
    return l->offset();
}

void Content::closePopup()
{
    if (popup == nullptr)
        return;
    auto* p = popup.release();
    auto* l = popupLayer.release();
    p->setVisible (false);
    l->setVisible (false);
    juce::MessageManager::callAsync ([p, l] {
        delete p;
        delete l;
    });
    if (auto f = std::move (popupClosed))
        f();
    popupClosed = nullptr;
}

// The drums by kind (SNARE DRUM, BASS DRUM, RACK TOM, FLOOR TOM, PERCUSSION; no plurals, Kris 2026-12-16) below the DRUM box, in its width.
void Content::openDrumMenu()
{
    auto items = std::make_unique<GroupedList> (assets, drumListGroups (processor), drum, kDrumBox.getWidth());
    items->onChoose = [this] (int i) {
        closePopup();
        selectDrum (i);
    };
    auto list = scrollList (std::move (items), kDrumBox.getBottom() + 2);   // scrolls past kListBottom (2026-12-16)
    const int h = list->getHeight();
    drumBox->setOpen (true);
    showPopup (std::move (list), { kDrumBox.getX(), kDrumBox.getBottom() + 2, kDrumBox.getWidth(), h }, [this] { drumBox->setOpen (false); });
}

void Content::openChannelMenu()
{
    juce::StringArray items;
    for (int c = 1; c <= 16; ++c)
        items.add (juce::String (c));
    // the DRUM page: this drum's channel; SETTINGS: every drum's (it overrides their own); CYMBAL: the
    // kit cymbal's
    const bool one = page == drumPage, cym = page == cymbalPage;
    const int k = cymbalTab->kitCymbal();
    const int current = one ? processor.getDrumChannel (drum) : (cym ? processor.getKitCymbalChannel (k) : processor.getMidiChannel());
    auto panel = std::make_unique<PopupPanel> (assets, items, current - 1, 4, juce::Point<int> { 61, 40 });
    panel->onChoose = [this, one, cym, k] (int i) {
        if (one)
            processor.setDrumChannel (drum, i + 1);
        else if (cym)
            processor.setKitCymbalChannel (k, i + 1);
        else
            processor.setMidiChannel (i + 1);
        closePopup();
        refresh();
    };
    const int w = panel->getWidth(), h = panel->getHeight();
    channelBox->setOpen (true);
    showPopup (std::move (panel), { kChannelBox.getRight() - w, kChannelBox.getBottom() + 3, w, h }, [this] { channelBox->setOpen (false); });
}

// The kit's cymbals below the CYMBAL box, as the DRUM box's drums (Kris, 2026-12-19): choosing one shows it.
void Content::openCymbalMenu()
{
    const int k = cymbalTab->kitCymbal();
    if (processor.getKitCymbalPreset (k) < 0)
        return;
    auto items = std::make_unique<GroupedList> (assets, kitCymbalListGroups (processor), k, kCymbalListWidth);
    items->onChoose = [this] (int kc) {
        closePopup();
        selectKitCymbal (kc);
        refresh();
    };
    auto list = scrollList (std::move (items), kDrumBox.getBottom() + 2);   // scrolls past kListBottom (2026-12-16)
    const int w = list->getWidth(), h = list->getHeight();
    cymbalBox->setOpen (true);
    showPopup (std::move (list), { kDrumBox.getX(), kDrumBox.getBottom() + 2, w, h }, [this] { cymbalBox->setOpen (false); });
}

void Content::openNoteMenu (int b)
{
    if ((size_t) b >= drumRows.size())
        return;
    const int row = drumRows[(size_t) b];
    auto menu = std::make_unique<NoteMenu> (assets, processor.getRowNote (row));
    menu->onAction = [this, row] (int action) {
        closePopup();
        if (action == NoteMenu::learn)
            processor.startMidiLearn (row);
        else
        {
            processor.cancelMidiLearn();
            processor.setRowNote (row, action == NoteMenu::resetDefault ? processor.rows()[(size_t) row].defaultNote : kNoteNone);
        }
        refresh();
    };
    menu->onNote = [this, row] (int note) {
        closePopup();
        processor.cancelMidiLearn();
        processor.setRowNote (row, note);
        refresh();
    };
    auto* box = noteBoxes[(size_t) b].get();
    const int w = menu->getWidth(), h = menu->getHeight();
    box->setOpen (true);
    showPopup (std::move (menu), { box->getRight() - w, box->getBottom() + 3, w, h }, [box] { box->setOpen (false); });
}

// ---------------------------------------------------------------------------------------------
// The header (Kris, 2026-12-08: drawn by the editor, the background carries no text; 2026-12-31: Jost, a
// title per kind of page, the subtitle faded, the two 20 higher). Everything from x 36. The title in Jost
// Light 49.5 with 14.5 between letters, its capitals' ink from y 54 (to 86), a gradient #665E53 -> #A5A299
// across it; the subtitle in Jost Regular 17.1 (the tabs' size) with 2.68 between letters and 8.92 between
// words, its capitals' ink from y 129, one gradient across the line from the DHammers signature's colour
// (palette::logoTop) into the title's silver. Until 2026-12-31: Carlito, the title's ink from y 74 with 13.3
// between letters, the subtitle's from y 149, each word its own colour (MAPLE and BRONZE in their own).
namespace
{
struct Header { const char* title; std::vector<const char*> subtitle; };
const std::array<Header, 3> kHeaders = { {
    { "MODALIS",  { "MEMBRANE", "&", "BRONZE", "MODELING" } },   // KIT, SETTINGS
    { "TYMPANIS", { "MEMBRANE", "MODELING", "ENGINE" } },        // DRUM, the tuning view
    { "CYMBALIS", { "BRONZE", "MODELING", "ENGINE" } },          // CYMBAL
} };
constexpr float kTitleLeft = 36.0f;
constexpr float kTitleSize = 49.5f, kTitleSpacing = 14.5f, kTitleInkTop = 54.0f;
constexpr juce::uint32 kTitleC0 = 0xff665e53, kTitleC1 = 0xffa5a299;
constexpr float kSubSize = 17.1f, kSubSpacing = 2.68f, kSubWordGap = 8.92f, kSubInkTop = 129.0f;

// the header for page `page` (an index into kHeaders and titleRuns)
int headerOf (int page)
{
    return page == Content::cymbalPage ? 2 : (page == Content::drumPage || page == Content::tuningPage) ? 1 : 0;
}
} // namespace

void Content::buildTitle()
{
    for (auto& runs : titleRuns)
        runs.clear();
    if (assets.typeface == nullptr)
        return;
    // the capital H's ink top in `f`, with the glyph's baseline at y 0
    const auto capTop = [] (const juce::Font& f) {
        juce::GlyphArrangement ga;
        ga.addLineOfText (f, "H", 0.0f, 0.0f);
        juce::Path p;
        ga.createPath (p);
        return p.getBounds().getY();
    };
    // one word in `f` from x, its capitals' ink top at inkTop, sp between letters; returns its width
    const auto addRun = [&] (std::vector<TitleRun>& runs, const juce::String& text, const juce::Font& f, float x, float inkTop, float sp,
                             juce::Colour c0, juce::Colour c1) {
        TitleRun r;
        const float y = inkTop - capTop (f);
        float cx = x;
        for (int i = 0; i < text.length(); ++i)
        {
            const auto ch = juce::String::charToString (text[i]);
            juce::GlyphArrangement ga;
            ga.addLineOfText (f, ch, cx, y);
            juce::Path p;
            ga.createPath (p);
            r.path.addPath (p);
            cx += f.getStringWidthFloat (ch) + (i + 1 < text.length() ? sp : 0.0f);
        }
        r.c0 = c0;
        r.c1 = c1;
        r.x0 = x;
        r.x1 = cx;
        runs.push_back (std::move (r));
        return cx - x;
    };
    const auto titleFont = assets.titleFont (kTitleSize), subFont = assets.font (kSubSize);
    for (size_t h = 0; h < kHeaders.size(); ++h)
    {
        auto& runs = titleRuns[h];
        addRun (runs, kHeaders[h].title, titleFont, kTitleLeft, kTitleInkTop, kTitleSpacing, juce::Colour (kTitleC0), juce::Colour (kTitleC1));
        float x = kTitleLeft;
        for (const char* w : kHeaders[h].subtitle)
            x += addRun (runs, w, subFont, x, kSubInkTop, kSubSpacing, {}, {}) + kSubWordGap;
        // the subtitle's one gradient: each word its part of it
        const juce::Colour from (palette::logoTop), to (kTitleC1);
        const float l = runs[1].x0, r = runs.back().x1;
        for (size_t i = 1; i < runs.size(); ++i)
        {
            runs[i].c0 = from.interpolatedWith (to, (runs[i].x0 - l) / (r - l));
            runs[i].c1 = from.interpolatedWith (to, (runs[i].x1 - l) / (r - l));
        }
    }
}

void Content::paintTitle (juce::Graphics& g) const
{
    for (const auto& r : titleRuns[(size_t) headerOf (page)])
    {
        if (r.c0 == r.c1)
            g.setColour (r.c0);
        else
            g.setGradientFill (juce::ColourGradient (r.c0, r.x0, 0.0f, r.c1, r.x1, 0.0f, false));
        g.fillPath (r.path);
    }
}

void Content::paint (juce::Graphics& g)
{
    g.fillAll (palette::background);
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    if (assets.background.isValid())
        g.drawImage (assets.background, getLocalBounds().toFloat());
    paintTitle (g);
    paintCommon (g);
    if (page == drumPage)
        paintDrumPage (g);
    else if (page == kitPage)
        paintKitPage (g);
    else if (page == settingsPage)
        paintSettingsPage (g);
    else if (page == tuningPage)
        paintTuningPage (g);
    else if (page == cymbalPage)
        paintCymbalPage (g);
}

// The CYMBAL tab's own drawing (its groups draw themselves): the CYMBAL label and the line under the box, where
// the DRUM page has its own. No dividers since 2026-12-19, as Cymbalis's page (#129) and the DRUM page (#113): until
// then one above the bottom row (39,757 to 1161) and one left of the rows column (x 1188, 110 to 850).
void Content::paintCymbalPage (juce::Graphics& g)
{
    drawAt (g, assets.font (kHeaderSize, 3.45f), "CYMBAL", kLeftColumnMidX, kDrumLabelY, palette::label, Anchor::centre);
    // The spec line as Cymbalis draws it (its paintSpecLine, approved 2026-12-17, option A; Kris 2026-12-20: "exactly
    // like Cymbalis"): the preset's spec rows (cymbalis::specRows) under the box, the row font at tracking 2.4 in the
    // secondary colour, each row centred on the box and inside it (10 in from either edge; a row still too wide closes
    // its letters up, to 0.6 at most), the rows 19 apart, the block centred in the 91 under the box. A preset without a
    // spec draws nothing. (Until 2026-12-20 the line here read the type and the kit cymbal, RIDE  .  KIT CYMBAL 2.)
    std::vector<juce::String> rows;
    if (const int pr = processor.getKitCymbalPreset (cymbalTab->kitCymbal()); pr >= 0)
        for (const auto& r : cymbalis::specRows (pr))
            rows.push_back (juce::String::fromUTF8 (r.c_str()));
    if (rows.empty())
        return;
    const auto specFont = assets.font (kRowSize, 2.4f);
    const float capH = inkBounds (specFont, "H").getHeight(), pitch = 19.0f, inset = 10.0f;
    const float block = (float) (rows.size() - 1) * pitch + capH;
    const float top = (float) kDrumBox.getBottom() + ((float) (kTuneButton.getY() - kDrumBox.getBottom()) - block) * 0.5f;
    for (size_t i = 0; i < rows.size(); ++i)
    {
        auto font = specFont;
        for (float track = 2.4f; inkBounds (font, rows[i]).getWidth() > (float) kDrumBox.getWidth() - 2.0f * inset && track > 0.6f + 1.0e-4f;)
            font = assets.font (kRowSize, track -= 0.2f);
        drawInkText (g, font, rows[i], { kLeftColumnMidX - inkBounds (font, rows[i]).getWidth() * 0.5f, top + (float) i * pitch }, palette::secondary);
    }
}

// The SETTINGS page (mockups approved 2026-11-26; 2026-11-28, mockup 72 A: three finishes): DRUM
// FINISH, the finish boxes (their own
// components); MIDI MAP: the drums on their own channel, PRESET and SAVE AS... (components), and
// the grid's labels (the note boxes are components).
void Content::paintSettingsPage (juce::Graphics& g)
{
    {
        // the page's content, scrolled, under the header
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (kSettingsLeft, kSettingsTop, kDesignWidth - kSettingsLeft, kDesignHeight - kSettingsTop);
        g.addTransform (juce::AffineTransform::translation (0.0f, (float) -settingsScroll));
        paintSettingsContent (g);
    }
    // the scroll bar: a thin track, the bronze thumb the part shown
    g.setColour (palette::rowOutline);
    g.fillRoundedRectangle ({ kScrollBarX, kScrollBarTop, 4.0f, kScrollBarBottom - kScrollBarTop }, 2.0f);
    g.setColour (palette::bronze);
    g.fillRoundedRectangle (scrollThumb(), 3.0f);
}

juce::Rectangle<float> Content::scrollThumb() const
{
    const float len = kScrollBarBottom - kScrollBarTop;
    const float thumb = len * (float) (kDesignHeight - kSettingsTop) / (float) (settingsHeight() - kSettingsTop);
    const float at = kScrollBarTop + (len - thumb) * (float) settingsScroll / (float) juce::jmax (1, settingsScrollMax());
    return { kScrollBarX - 1.0f, at, 6.0f, thumb };
}

int Content::settingsScrollMax() const { return juce::jmax (0, settingsHeight() - kDesignHeight); }

void Content::setSettingsScroll (int y)
{
    const int s = juce::jlimit (0, settingsScrollMax(), y);
    if (s == settingsScroll)
        return;
    closePopup();
    settingsScroll = s;
    layoutSettings();
    repaint();
}

void Content::addSettingsItem (juce::Component& c, juce::Rectangle<int> pageBounds)
{
    settingsPane->addAndMakeVisible (c);
    settingsItems.push_back ({ &c, pageBounds });
    c.setBounds (pageBounds.translated (-kSettingsLeft, -kSettingsTop));
}

// The SETTINGS components at their places on the scrolled page (the pane clips what passes its edges).
void Content::layoutSettings()
{
    for (auto& [c, r] : settingsItems)
        c->setBounds (r.translated (-kSettingsLeft, -kSettingsTop - settingsScroll));
}

juce::Rectangle<int> Content::onSettingsPage (const juce::Component& c) const
{
    return c.getBounds() + settingsPane->getPosition();
}

void Content::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (page == settingsPage && popup == nullptr)
        setSettingsScroll (settingsScroll - juce::roundToInt (w.deltaY * 240.0f));
    else
        juce::Component::mouseWheelMove (e, w);
}

void Content::mouseDrag (const juce::MouseEvent& e)
{
    if (scrollGrab < 0)
        return;
    const float len = kScrollBarBottom - kScrollBarTop, thumb = scrollThumb().getHeight();
    const float at = e.position.y - (float) scrollGrab - kScrollBarTop;
    setSettingsScroll (juce::roundToInt (at / juce::jmax (1.0f, len - thumb) * (float) settingsScrollMax()));
}

void Content::paintSettingsContent (juce::Graphics& g)
{
    const auto band = [this, &g] (int y, const juce::String& title, const juce::String& note) {
        g.setColour (palette::popup);
        g.fillRect (440, y, 1060, 34);
        g.setColour (palette::bronze);
        g.fillRect (440, y + 33, 1060, 2);
        const auto f = assets.font (kHeaderSize, 3.3f);
        drawAt (g, f, title, 458.0f, (float) y + 10.0f, palette::label);
        // the note stops short of PRESET (x 1020): a long one ends in "..."
        const auto nf = assets.font (14.0f, 1.6f);
        const float x = 458.0f + inkBounds (f, title).getWidth() + 22.0f;
        auto shown = note;
        while (shown.length() > 3 && x + inkBounds (nf, shown).getWidth() > 1020.0f)
            shown = shown.dropLastCharacters (2) + juce::String::charToString (0x2026);
        drawAt (g, nf, shown, x, (float) y + 12.0f, palette::secondary);
    };
    // DRUM FINISH moved to the edit mode's FINISH (Kris, 2026-12-17)
    band (392 - kMapUp, "MIDI MAP", ownChannelsText());
    drawAt (g, assets.font (kRowSize, 3.0f), "PRESET", 1040.0f, (float) (403 - kMapUp), palette::secondary);
    const auto hf = assets.font (kRowSize, 3.0f);
    drawAt (g, hf, "DRUM", 460.0f, (float) (456 - kMapUp), palette::label);
    const char* cols[] = { "HEAD", "RIM SHOT", "SIDE STICK" };
    for (int c = 0; c < 3; ++c)
        drawAt (g, hf, cols[c], (float) gridCellX (c) + 100.0f, (float) (456 - kMapUp), palette::label, Anchor::centre);
    g.setColour (palette::divider);
    g.fillRect (452, 482 - kMapUp, 1036, 1);
    for (size_t d = 0; d < (size_t) kMaxDrums; ++d)
    if (processor.drumActive ((int) d))
    {
        const int y = gridRowY ((int) d);
        drawAt (g, assets.font (kRowSize, 2.6f), juce::String (processor.drumInfo ((int) d).name).toUpperCase(), 460.0f, (float) y + 8.0f, palette::secondary);
        for (int c = 0; c < 3; ++c)
        {
            bool has = false;
            for (const auto& r : processor.rows())
                has = has || (r.drum == (int) d && (int) r.art == c);
            if (! has)
                drawAt (g, hf, kEmDash, (float) gridCellX (c) + 100.0f, (float) y + 13.0f, palette::secondary.withAlpha (0.4f), Anchor::centre);
        }
        if (drumRank ((int) d) + 1 < processor.drumCount())
        {
            g.setColour (palette::divider.withAlpha (0.5f));
            g.fillRect (452, y + 29, 1036, 1);
        }
    }
    // the kit cymbals: a row each, named by its preset (its letters closed up to fit before the BELL column)
    if (const auto ks = gridCymbals(); ! ks.empty())
    {
        const int y0 = cymBlockY();
        g.setColour (palette::divider);
        g.fillRect (452, y0, 1036, 1);
        drawAt (g, hf, "CYMBAL", 460.0f, (float) y0 + 24.0f, palette::label);
        const char* slots[] = { "BELL", "BOW", "EDGE", "BELL 2", "BOW 2", "RIM", "CHOKE" };
        for (int s = 0; s <= cymbalis::kNumSlots; ++s)
            drawAt (g, hf, slots[s], (float) cymCellX (s), (float) y0 + 24.0f, palette::label, Anchor::centre);
        g.fillRect (452, y0 + 50, 1036, 1);
        const auto small = assets.font (12.0f, 1.6f);
        for (size_t i = 0; i < ks.size(); ++i)
        {
            const int k = ks[i], pr = processor.getKitCymbalPreset (k), y = cymRowY ((int) i);
            const juce::String name (cymbalis::kPresets[(size_t) pr].name);
            float track = 2.6f;
            auto nf = assets.font (kRowSize, track);
            while (inkBounds (nf, name).getWidth() > (float) (cymCellX (0) - 48 - 14 - 460) && track > 0.6f)
                nf = assets.font (kRowSize, track -= 0.2f);
            drawAt (g, nf, name, 460.0f, (float) y + 8.0f, palette::secondary);
            const bool stack = cymbalis::kPresets[(size_t) pr].numParts > 1;
            for (int s = 0; s < cymbalis::kNumSlots; ++s)
            {
                if (! cymbalis::rowPlays (pr, s) && ! (s == cymbalis::kNumSlots - 1 && cymbalis::kPresets[(size_t) pr].pedal))
                    drawAt (g, hf, kEmDash, (float) cymCellX (s), (float) y + 13.0f, palette::secondary.withAlpha (0.4f), Anchor::centre);
                else if (stack)
                    drawAt (g, small, cymbalis::rowLabel (pr, s), (float) cymCellX (s), (float) y - 14.0f, palette::secondary, Anchor::centre);
            }
            if (! cymbalis::presetHasChoke (pr))
                drawAt (g, hf, kEmDash, (float) cymCellX (cymbalis::kNumSlots), (float) y + 13.0f, palette::secondary.withAlpha (0.4f), Anchor::centre);
            if (i + 1 < ks.size())
            {
                g.setColour (palette::divider.withAlpha (0.5f));
                g.fillRect (452, y + 29, 1036, 1);
            }
        }
    }
}

// The MIDI MAP grid: a row per drum from y 200 (492 with DRUM FINISH above it), 30 apart; HEAD, RIM SHOT, SIDE STICK columns
// 240 apart from x 790 (200 wide), a 96 x 25 note box in the middle of each.
int Content::drumRank (int d) const
{
    int n = 0;
    for (int e = 0; e < d; ++e)
        n += processor.drumActive (e) ? 1 : 0;
    return n;
}
// The MIDI MAP's kit cymbals (Kris, 2026-12-14: everything mapped by default; mockup approved with his answers):
// under the drums a CYMBAL header with Cymbalis's six rows as columns (BELL, BOW, EDGE, BELL 2, BOW 2, RIM), 128
// apart from x 790, then a row per kit cymbal that is on with a preset, in kit order, named by its preset (the row
// follows a preset chosen for it), its note box in each column its preset plays (a dash where it has none); the
// hi-hat's pedal CC in its RIM column; a preset naming its rows its own way (PRIMAL STACK) gets its names over its
// boxes. The channels as the drums': not on the rows; a kit cymbal off the MIDI CHANNEL is named in MIDI MAP's note.
// The CHOKE (Cymbalis #135; Kris, 2026-12-26: "Make exactly like cymbalis does it now"): a seventh column, its CC box
// on every preset with a CHOKE row as Cymbalis's cymbal page has it (not the hi-hats, whose pedal chokes them, nor
// PRIMAL STACK), drawn and chosen as the pedal's (CC 1 by default, 1-127 in a grid); the columns 106 apart (128 before).
std::vector<int> Content::gridCymbals() const
{
    std::vector<int> v;
    for (int k = 0; k < kNumKitCymbals; ++k)
        if (processor.isKitCymbalOn (k) && processor.getKitCymbalPreset (k) >= 0) v.push_back (k);
    return v;
}
int Content::cymBlockY() const { return 492 - kMapUp + processor.drumCount() * 30 + 26; }
int Content::cymRowY (int index) const
{
    int y = cymBlockY() + 64;
    const auto ks = gridCymbals();
    for (int i = 0; i < index && i < (int) ks.size(); ++i)
        y += cymbalis::kPresets[(size_t) processor.getKitCymbalPreset (ks[(size_t) i])].numParts > 1 ? 48 : 30;
    if (index < (int) ks.size() && cymbalis::kPresets[(size_t) processor.getKitCymbalPreset (ks[(size_t) index])].numParts > 1)
        y += 18; // its row names over its boxes
    return y;
}
int Content::cymCellX (int slot) { return 790 + slot * 106; }
std::vector<int> Content::cymbalSignature() const
{
    std::vector<int> v;
    for (int k = 0; k < kNumKitCymbals; ++k)
        v.push_back (processor.isKitCymbalOn (k) ? processor.getKitCymbalPreset (k) : -1);
    return v;
}
// the page ends 30 below the MIDI MAP's last row (VELOCITY SENSITIVITY back on the DRUM page, Kris 2026-12-17)
int Content::settingsHeight() const
{
    const auto ks = gridCymbals();
    return (ks.empty() ? 492 - kMapUp + processor.drumCount() * 30 : cymRowY ((int) ks.size())) + 30;
}
int Content::gridRowY (int d) const { return 492 - kMapUp + drumRank (d) * 30; }

void Content::buildKitItems()
{
    const auto gone = [this] (juce::Component* c) {
        settingsPane->removeChildComponent (c);
        settingsItems.erase (std::remove_if (settingsItems.begin(), settingsItems.end(), [c] (const auto& it) { return it.first == c; }), settingsItems.end());
    };
    for (auto& b : gridBoxes) gone (b.get());
    gridBoxes.clear();
    for (size_t r = 0; r < processor.rows().size(); ++r)
    {
        auto box = std::make_unique<NoteBox> (assets);
        box->onClick = [this, r] { openGridMenu ((int) r); };
        addSettingsItem (*box, gridCell ((int) r));
        gridBoxes.push_back (std::move (box));
    }
    shownGridNotes.assign (processor.rows().size(), -2);
    for (auto& b : gridCymBoxes) gone (b.get());
    gridCymBoxes.clear();
    gridCymCells.clear();
    {
        const auto ks = gridCymbals();
        for (size_t i = 0; i < ks.size(); ++i)
        {
            const int k = ks[i], pr = processor.getKitCymbalPreset (k);
            for (int s = 0; s < cymbalis::kNumSlots; ++s)
            {
                const bool pedal = ! cymbalis::rowPlays (pr, s) && s == cymbalis::kNumSlots - 1 && cymbalis::kPresets[(size_t) pr].pedal;
                if (! cymbalis::rowPlays (pr, s) && ! pedal)
                    continue;
                auto box = std::make_unique<NoteBox> (assets);
                box->setController (pedal);
                const size_t b = gridCymBoxes.size();
                box->onClick = [this, b] { openCymGridMenu (b); };
                addSettingsItem (*box, { cymCellX (s) - 48, cymRowY ((int) i) + 1, 96, 25 });
                gridCymBoxes.push_back (std::move (box));
                gridCymCells.push_back ({ k, pedal ? -1 : s });
            }
            if (cymbalis::presetHasChoke (pr))
            {
                auto box = std::make_unique<NoteBox> (assets);
                box->setController (true);
                const size_t b = gridCymBoxes.size();
                box->onClick = [this, b] { openCymGridMenu (b); };
                addSettingsItem (*box, { cymCellX (cymbalis::kNumSlots) - 48, cymRowY ((int) i) + 1, 96, 25 });
                gridCymBoxes.push_back (std::move (box));
                gridCymCells.push_back ({ k, -2 }); // the CHOKE
            }
        }
    }
    shownCymNotes.assign (gridCymBoxes.size(), -2);
    shownCymSig = cymbalSignature();

}
int Content::gridCellX (int c) { return 790 + c * 240; }
juce::Rectangle<int> Content::gridCell (int row) const
{
    return { gridCellX ((int) processor.rows()[(size_t) row].art) + 52, gridRowY (processor.rows()[(size_t) row].drum) + 1, 96, 25 };
}

juce::String Content::ownChannelsText() const
{
    juce::StringArray own;
    for (size_t d = 0; d < (size_t) kMaxDrums; ++d)
        if (processor.drumActive ((int) d))
        if (processor.getDrumChannel ((int) d) != processor.getMidiChannel())
            own.add (juce::String (processor.drumInfo ((int) d).name) + " " + juce::String (processor.getDrumChannel ((int) d)));
    // the kit cymbals in the map as the drums (Kris, 2026-12-14): one off the MIDI CHANNEL is named here
    for (const int k : gridCymbals())
        if (processor.getKitCymbalChannel (k) != processor.getMidiChannel())
            own.add (juce::String (cymbalis::kPresets[(size_t) processor.getKitCymbalPreset (k)].name) + " " + juce::String (processor.getKitCymbalChannel (k)));
    if (own.isEmpty())
        return {};   // every drum on the set channel: no note (Kris, 2026-11-28)
    return juce::String (own.size()) + (own.size() == 1 ? " on its own channel: " : " on their own channels: ") + own.joinIntoString (", ");
}

// A kit cymbal's box in the MIDI MAP: its row's note menu (MIDI LEARN, RESET DEFAULT: the kit's default for
// it, NONE, every note), as the drums'; the hi-hat's pedal CC and the CHOKE's: 1-127 in a grid, as on the CYMBAL tab.
void Content::openCymGridMenu (size_t b)
{
    const auto [k, s] = gridCymCells[b];
    auto* box = gridCymBoxes[b].get();
    const auto bb = onSettingsPage (*box);
    std::unique_ptr<juce::Component> panel;
    if (s < 0)
    {
        juce::StringArray items;
        for (int c = 1; c <= 127; ++c)
            items.add (juce::String (c));
        const bool choke = s == -2;
        auto p = std::make_unique<PopupPanel> (assets, items, (choke ? processor.getKitCymbalChokeCc (k) : processor.getKitCymbalPedalCc (k)) - 1, 8,
                                               juce::Point<int> { 40, 24 });
        p->onChoose = [this, k, choke] (int i) {
            if (choke)
                processor.setKitCymbalChokeCc (k, i + 1);
            else
                processor.setKitCymbalPedalCc (k, i + 1);
            closePopup();
            refresh();
        };
        panel = std::move (p);
    }
    else
    {
        auto m = std::make_unique<NoteMenu> (assets, processor.getKitCymbalNote (k, s));
        m->onAction = [this, k, s] (int action) {
            closePopup();
            if (action == NoteMenu::learn)
                processor.startKitCymbalLearn (k, s);
            else
                processor.setKitCymbalNote (k, s, action == NoteMenu::resetDefault
                                                       ? kitCymbalDefaultNote (k, processor.getKitCymbalPreset (k), s) : -1);
            refresh();
        };
        m->onNote = [this, k, s] (int note) {
            closePopup();
            processor.setKitCymbalNote (k, s, note);
            refresh();
        };
        panel = std::move (m);
    }
    const int w = panel->getWidth(), h = panel->getHeight();
    const int y = bb.getBottom() + 3 + h <= kDesignHeight ? bb.getBottom() + 3 : bb.getY() - 3 - h; // up near the bottom
    box->setOpen (true);
    showPopup (std::move (panel), { bb.getRight() - w, y, w, h }, [box] { box->setOpen (false); });
}

void Content::openGridMenu (int row)
{
    auto menu = std::make_unique<NoteMenu> (assets, processor.getRowNote (row));
    menu->onAction = [this, row] (int action) {
        closePopup();
        if (action == NoteMenu::learn)
            processor.startMidiLearn (row);
        else
            processor.setRowNote (row, action == NoteMenu::resetDefault ? processor.rows()[(size_t) row].defaultNote : kNoteNone);
        refresh();
    };
    menu->onNote = [this, row] (int note) {
        closePopup();
        processor.setRowNote (row, note);
        refresh();
    };
    auto* box = gridBoxes[(size_t) row].get();
    const auto bb = onSettingsPage (*box);
    const int w = menu->getWidth(), h = menu->getHeight();
    const int y = bb.getBottom() + 3 + h <= kDesignHeight ? bb.getBottom() + 3 : bb.getY() - 3 - h; // up near the bottom
    box->setOpen (true);
    showPopup (std::move (menu), { bb.getRight() - w, y, w, h }, [box] { box->setOpen (false); });
}

void Content::openPresetMenu()
{
    std::vector<PresetList::Item> items;
    const auto file = processor.mapFile();
    items.push_back ({ "General MIDI", file == juce::File() ? PresetList::chosen : PresetList::map, -1 });
    const auto recent = recentMaps();
    if (! recent.isEmpty())
    {
        items.push_back ({ "", PresetList::separator, 0 });
        items.push_back ({ "Recent", PresetList::heading, 0 });
        for (int i = 0; i < recent.size(); ++i)
            items.push_back ({ recent[i].getFileNameWithoutExtension(), recent[i] == file ? PresetList::chosen : PresetList::map, i });
    }
    items.push_back ({ "", PresetList::separator, 0 });
    items.push_back ({ "Load...", PresetList::action, 1000 });
    auto list = std::make_unique<PresetList> (assets, std::move (items));
    list->onChoose = [this, recent] (int id) {
        closePopup();
        if (id == -1)
            processor.useGeneralMidi();
        else if (id == 1000)
            loadMap();
        else if (id >= 0 && id < recent.size())
            loadMapFile (recent[id]);
        refresh();
    };
    const int h = list->preferredHeight();
    presetBox->setOpen (true);
    const auto pb = onSettingsPage (*presetBox);
    showPopup (std::move (list), { pb.getX(), pb.getBottom() + 3, 250, h }, [this] { presetBox->setOpen (false); });
}

void Content::loadMapFile (const juce::File& f)
{
    if (processor.loadMapFile (f))
        rememberMap (f);
    else
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Modalis", "That file is not a Modalis MIDI map:\n" + f.getFullPathName());
    refresh();
}

void Content::loadMap()
{
    chooser = std::make_unique<juce::FileChooser> ("Load a MIDI map", lastMapFolder(), "*.json");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc) {
        if (fc.getResult() != juce::File())
            loadMapFile (fc.getResult());
    });
}

void Content::saveMapAs()
{
    const auto name = processor.mapFile() == juce::File() ? juce::String ("My MIDI map") : processor.mapName();
    chooser = std::make_unique<juce::FileChooser> ("Save the MIDI map", lastMapFolder().getChildFile (name + ".json"), "*.json");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc) {
                              auto f = fc.getResult();
                              if (f == juce::File())
                                  return;
                              if (! f.hasFileExtension ("json"))
                                  f = f.withFileExtension ("json");
                              if (processor.saveMapFile (f))
                                  rememberMap (f);
                              else
                                  juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Modalis",
                                                                          "Could not save the MIDI map:\n" + f.getFullPathName());
                              refresh();
                          });
}

void Content::paintCommon (juce::Graphics& g)
{
    const auto header = assets.font (kHeaderSize, 3.11f);
    const auto ink = inkBounds (header, "MIDI CHANNEL");
    if (page == drumPage || page == settingsPage || page == cymbalPage) // the MIDI CHANNEL box shows on these only
        drawInkText (g, header, "MIDI CHANNEL", { kChannelLabelRight - ink.getWidth(), kChannelBox.toFloat().getCentreY() - ink.getHeight() * 0.5f },
                     palette::label);
    if (page == drumPage || page == tuningPage)
    {
        drawAt (g, assets.font (kHeaderSize, 3.45f), "DRUM", kLeftColumnMidX, kDrumLabelY, palette::label, Anchor::centre);
        // the spec line in rows (Kris, 2026-12-15): size, shell, hoops and lugs, each centred on the box and
        // inside it (10 in from either edge; a row still too wide closes its letters up), the rows 19 apart and
        // centred between the drum box and TUNING  >
        const auto specFont = assets.font (kRowSize, 2.4f);
        const float specWidth = (float) kDrumBox.getWidth() - 20.0f;
        const auto rows = drumSpecRows (drum, processor.drumInfo (drum).depth ? processor.drumInfo (drum).depthIn + shownDepthOff[(size_t) drum] : -1.0,
                                        specFont, specWidth);
        auto fitted = [&] (const juce::String& t) {
            float track = 2.4f;
            auto f = specFont;
            while (inkBounds (f, t).getWidth() > specWidth && track > 0.6f)
                f = assets.font (kRowSize, track -= 0.2f);
            return f;
        };
        const float capH = inkBounds (specFont, "H").getHeight(), pitch = 19.0f;
        const float block = (float) (rows.size() - 1) * pitch + capH;
        const float top = (float) kDrumBox.getBottom() + ((float) (kTuneButton.getY() - kDrumBox.getBottom()) - block) * 0.5f;
        for (int i = 0; i < rows.size(); ++i)
            drawAt (g, fitted (rows[i]), rows[i], kLeftColumnMidX, top + (float) i * pitch, palette::secondary, Anchor::centre);
    }
    if (! logoPath.isEmpty())
    {
        const auto b = logoPath.getBounds();
        g.setGradientFill (juce::ColourGradient::vertical (palette::logoTop, b.getY(), palette::logoBottom, b.getBottom()));
        g.fillPath (logoPath);
        // (c) 2027 centred under the signature (Kris, 2026-12-31), its ink 12 below the signature's
        drawAt (g, assets.font (kCopyrightSize, kCopyrightSpacing), kCopyright, b.getCentreX(), b.getBottom() + kCopyrightGap,
                palette::secondary, Anchor::centre);
    }
}

juce::Rectangle<int> Content::rowLabelArea (int b) const
{
    return { 1196, kRowTop[(size_t) b] - 2, 220, 29 };
}

void Content::paintDrumPage (juce::Graphics& g)
{
    // no dividers since 2026-12-19 (Kris, with the head control; the CYMBAL tab keeps its own)

    const auto header = [this, &g] (const char* text, float x, float y, float spacing) {
        drawInkText (g, assets.font (kHeaderSize, spacing), text, { x, y }, palette::label);
    };
    header ("ARTICULATION", 1201.0f, 98.0f, 3.29f);
    header ("MIDI NOTE", 1424.0f, 98.0f, 3.0f);
    for (size_t b = 0; b < drumRows.size() && b < (size_t) kMaxRows; ++b)
    {
        const int row = drumRows[b];
        drawInkText (g, assets.font (kRowSize, 3.0f), artLabel (processor.rows()[(size_t) row].art), { 1201.0f, (float) kRowTop[b] + 8.0f },
                     lit[(size_t) row] ? palette::openOutline : palette::secondary);
    }

    // knob labels (a dragged knob's readout in its place) and their end marks
    const auto endFont = assets.font (kRowSize, 2.0f);
    for (size_t i = 0; i < knobSpecs.size(); ++i)
    {
        if (! knobs[i]->isVisible())
            continue;
        const auto& spec = knobSpecs[i];
        const auto c = spec.centre;
        // VELOCITY SENSITIVITY at Cymbalis's spacing (3.09); the others 3.3
        const auto f = assets.font (kHeaderSize, juce::String (spec.label).length() > 16 ? 3.09f : 3.3f);
        juce::String text (spec.label);
        if ((int) i == draggingKnob && draggingWidth)
            text = "WIDTH " + juce::String (juce::roundToInt (widthSlider.getValue() * 100.0)) + "%";
        else if ((int) i == draggingKnob)
        {
            const juce::String id = spec.perDrum ? paramId (spec.suffix) : juce::String (spec.suffix);
            if (auto* prm = processor.parameter (id))
            {
                text = prm->getCurrentValueAsText();
                if (juce::String (spec.suffix) == "level" || juce::String (spec.suffix) == "main_volume")
                    text = levelText (prm->convertFrom0to1 (prm->getValue()));
                else if (juce::String (spec.suffix) == "hit_variation")
                    text = juce::String (juce::roundToInt (prm->getValue() * 100.0f)) + "%";
            }
        }
        drawAt (g, f, text, c.x, c.y - kKnobLabelAbove, palette::knobLabel, Anchor::centre);
        g.setColour (palette::secondary);
        if (juce::String (spec.leftEnd) == "-")
        {
            // - and + (Cymbalis's marks)
            g.fillRect (juce::Rectangle<float> (c.x - 81.0f, c.y + 81.0f, 11.0f, 1.0f));
            g.fillRect (juce::Rectangle<float> (c.x + 73.0f - 5.0f, c.y + 82.0f - 0.5f, 10.0f, 1.0f));
            g.fillRect (juce::Rectangle<float> (c.x + 73.0f - 0.5f, c.y + 82.0f - 4.5f, 1.0f, 9.0f));
        }
        else
        {
            drawAt (g, endFont, spec.leftEnd, c.x - kKnobEndSide, c.y + kKnobEndBelow, palette::secondary, Anchor::centre);
            drawAt (g, endFont, spec.rightEnd, c.x + kKnobEndSide, c.y + kKnobEndBelow, palette::secondary, Anchor::centre);
        }
    }
}

void Content::paintKitPage (juce::Graphics& g)
{
    if (editing)
    {
        paintEditPanel (g);
        return;
    }
    // the last drum or kit cymbal played or clicked there (a kit cymbal: its preset's name)
    const int pr = kitShownCymbal >= 0 ? processor.getKitCymbalPreset (kitShownCymbal) : -1;
    const juce::String title = pr >= 0 ? juce::String (cymbalis::kPresets[(size_t) pr].name) : drumTitle (processor, drum);
    drawAt (g, assets.font (kRowSize, 3.0f), "SELECTED", 1514.0f, 104.0f, palette::secondary, Anchor::right);
    drawAt (g, assets.font (kHeaderSize, 3.2f), title, 1514.0f, 128.0f, palette::label, Anchor::right);
}

// The KIT page's NOT SHOWN IN THE KIT YET, under SELECTED: over the kit's view, which starts above
// its last line (a drum, or a kit cymbal with no position in the kit).
void Content::paintOverChildren (juce::Graphics& g)
{
    if (page != kitPage || popup != nullptr)
        return;
    const bool notShown = kitShownCymbal >= 0 && processor.getKitCymbalPreset (kitShownCymbal) >= 0
                              ? wire::positionOfKitCymbal (kitShownCymbal) < 0
                              : wire::kitItemForDrum (drum) < 0;
    if (notShown)
        drawAt (g, assets.font (12.5f, 1.6f), "NOT SHOWN IN THE KIT YET", 1514.0f, 156.0f, palette::secondary, Anchor::right);
}

void Content::paintTuningPage (juce::Graphics& g)
{
    if (lugsOpen)
        return;   // the LUGS page draws its own bar in the rows' place
    // the section bands, their titles only (Kris, 2026-11-28: no "affects ..." notes)
    const auto band = [this, &g] (int y, const juce::String& title) {
        g.setColour (palette::popup);
        g.fillRect (440, y, 1060, 34);
        g.setColour (palette::bronze);
        g.fillRect (440, y + 33, 1060, 2);
        drawAt (g, assets.font (kHeaderSize, 3.3f), title, 458.0f, (float) y + 10.0f, palette::label);
    };
    band (100, juce::String (processor.drumInfo (drum).name).toUpperCase());
    band (kKitBandTop, "WHOLE KIT");
    if (shownModified)
        drawAt (g, assets.font (kRowSize, 2.6f), "MODIFIED", 460.0f, 841.0f, palette::bronze);
}


// =====================================================================================
// The kit builder's edit mode (the KIT page; mockups KB_A .. KB_D, approved by Kris 2026-12-10): EDIT KIT
// opens it; DONE closes it. BEHIND: the kit smaller, right of the panel (wire::kitEditCamera), with
// handles on the selected drum or cymbal; ABOVE: a floor plan of outlines on a 6" grid. The panel: + ADD
// (three columns), the counts, the selection's box (another size of its kind, or another preset), its
// place and angles typed or dragged, DELETE, DUPLICATE, SAVE KIT, LOAD KIT.

namespace
{
const juce::Colour kKickGreen { 0xff3f9a5a };
const juce::Colour kCableBlue { 0xff3e80d4 };   // the remote hats' cable in ABOVE (its colour on the KIT page)
constexpr double kPlanScale = 6.6;                       // design units per inch (a 6" square: 39.6; 7.4 before the cymbals' height offset)
// the plan from y 170 (Kris, 2026-12-13: the grid higher, room for the cymbals drawn further back; 340 before), the
// kit where it was on the page
const juce::Rectangle<int> kPlanArea (430, 170, 935, 808);
const juce::Point<float> kPlanOrigin (410.0f, 452.0f);   // x 0, y 0 in the plan's own coordinates (840, 622 on the page; 600 before the offset)
// the view buttons, four in BEHIND and ABOVE's row (the side views, Kris 2026-12-14, mockup approved)
const juce::Rectangle<int> kEditLeft (178, 322, 64, 36), kEditRight (249, 322, 64, 36);
// EDIT KIT and, in its place, DONE: small, left under the tabs (Kris, 2026-12-31, mockup C: room beside and under it
// for MAIN KIT and the alternate kits to come; 277 x 44 until then), in the view buttons' lettering
const juce::Rectangle<int> kEditDone (36, 262, 98, 30), kEditBehind (36, 322, 64, 36), kEditAbove (107, 322, 64, 36),
    kEditAdd (36, 376, 134, 44), kEditFinish (179, 376, 134, 44), kEditSel (36, 494, 277, 46), kEditDelete (36, 814, 134, 40), kEditDuplicate (179, 814, 134, 40),
    kEditSave (36, 880, 134, 40), kEditLoad (179, 880, 134, 40);
// the pose rows and, under them, DRAWN SIZE (Kris, 2026-12-14): seven rows 36 apart (six 40 apart before), clear of
// DELETE / DUPLICATE (y 814)
constexpr int kPoseRowTop = 557, kPoseRowStep = 36;
const char* const kPoseLabels[] { "LEFT / RIGHT", "BACK / FRONT", "HEAD HEIGHT", "TILT FORWARD", "TILT SIDEWAYS", "TURN", "DRAWN SIZE" };

// A drum type for + ADD and the selection's box: its label and its type key. No entry sets a Size switch: the 22"
// bass drums' 18" is their TUNING page's SIZE (Kris, 2026-12-30; until then an 18" BASS DRUM entry, a bass drum with
// its Size switch on).
struct AddEntry
{
    int id;
    const char* label;
    const char* type;
};
const std::vector<AddEntry>& addEntries()
{
    static const std::vector<AddEntry> e {
        // Kick 1 and Kick 2 by name, as Kick 3 and Kick 4 (Kris, 2026-12-30)
        { 0, "22\" BASS DRUM  KICK 1", "kick1" },  { 1, "22\" BASS DRUM  KICK 2", "kick2" },
        { 2, "14\" SNARE", "snare1" },       { 3, "13\" PICCOLO SNARE", "snarepic" },  { 4, "10\" POPCORN SNARE", "snare4" },
        { 5, "OCTOBAN 1  6\" x 17.5\"", "octo1" }, { 6, "OCTOBAN 2  6\" x 18.5\"", "octo2" },
        { 7, "OCTOBAN 3  6\" x 21\"", "octo3" },   { 8, "OCTOBAN 4  6\" x 23.5\"", "octo4" },
        { 9, "22\" GONG DRUM", "gong" },
        { 10, "8\" RACK TOM", "tom8" },      { 11, "10\" RACK TOM", "tom1" },        { 12, "12\" RACK TOM", "tom2" },
        { 13, "13\" RACK TOM", "tom3" },     { 14, "14\" RACK TOM", "tom4" },
        { 15, "12\" FLOOR TOM", "floor12" }, { 16, "13\" FLOOR TOM", "floor13" },   { 17, "14\" FLOOR TOM", "floor14" },
        { 18, "16\" FLOOR TOM", "tom5" },    { 19, "18\" FLOOR TOM", "tom6" },
        { 20, "8\" ROTO-TOM", "roto8" },     { 21, "10\" ROTO-TOM", "roto10" },     { 22, "12\" ROTO-TOM", "roto12" },
        { 23, "14\" COPPER SNARE", "snarecu" },
        { 24, "15\" RACK TOM", "tom15" },
        { 25, "24\" BASS DRUM  KICK 3", "kick3" }, { 26, "24\" BASS DRUM  KICK 4", "kick4" },
        // the roto-toms made from the 8"'s and 12"'s models (Kris, 2026-12-29)
        { 27, "6\" ROTO-TOM", "roto6" },     { 28, "14\" ROTO-TOM", "roto14" },    { 29, "16\" ROTO-TOM", "roto16" },
    };
    return e;
}

GroupedList::Group addGroup (const char* header, std::initializer_list<int> entries)
{
    GroupedList::Group g { header, {}, true };
    for (const int i : entries)
        g.items.push_back ({ addEntries()[(size_t) i].id, addEntries()[(size_t) i].label });
    return g;
}
GroupedList::Group addGroup (const char* header, int from, int to)
{
    GroupedList::Group g { header, {}, true };
    for (int i = from; i <= to; ++i)
        g.items.push_back ({ addEntries()[(size_t) i].id, addEntries()[(size_t) i].label });
    return g;
}
// SNARE DRUM by size: the 14", the copper snare (Kris, 2026-12-12), the 13" piccolo (Kris, 2026-12-13), the Popcorn Snare
GroupedList::Group snareGroup() { return addGroup ("SNARE DRUM", { 2, 23, 3, 4 }); }
// BASS DRUM: the 22" Kick 1 and Kick 2 (their 18" by their Size switch), then the 24" Kick 3 and Kick 4 (Kris,
// 2026-12-24; by name since 2026-12-30)
GroupedList::Group bassGroup() { return addGroup ("BASS DRUM", { 0, 1, 25, 26 }); }
// RACK TOM by size, the 15" (Kris, 2026-12-20) after the 14"
GroupedList::Group rackGroup() { return addGroup ("RACK TOM", { 10, 11, 12, 13, 14, 24 }); }
// ROTO-TOM by size: the 6", 8", 10", 12", 14" and 16" (the 6", 14" and 16" made from the 8"'s and 12"'s models, 2026-12-29)
GroupedList::Group rotoGroup() { return addGroup ("ROTO-TOM", { 27, 20, 21, 22, 28, 29 }); }

// A slot's entry (its type), or -1.
int entryOf (const TympanisProcessor& p, int d)
{
    if (! p.drumActive (d))
        return -1;
    const auto type = std::string (typeKey (p.drumInfo (d)));
    for (const auto& e : addEntries())
        if (type == e.type)
            return e.id;
    return -1;
}

// FLOOR TOM in the box's list: with the 12", 13" and 14" that can take a floor tom's place, which + ADD doesn't offer
GroupedList::Group floorGroup() { return addGroup ("FLOOR TOM", 15, 19); }

// The entries that can take the selection's place (the box's list): its kind's other sizes, and a roto-tom in any
// snare's, rack tom's or floor tom's place (Kris, 2026-12-30); a roto-tom's list has those back.
std::vector<GroupedList::Group> kindGroups (int entry)
{
    if (entry <= 1 || entry == 25 || entry == 26) return { bassGroup() };
    if (entry <= 4 || entry == 23) return { snareGroup(), rotoGroup() };
    if (entry <= 8) return { addGroup ("OCTOBAN", 5, 8) };
    if (entry == 9) return { addGroup ("PERCUSSION", 9, 9) };
    if (entry <= 14 || entry == 24) return { rackGroup(), rotoGroup() };
    if (entry <= 19) return { floorGroup(), rotoGroup() };
    return { rotoGroup(), snareGroup(), rackGroup(), floorGroup() };
}

wire::KitPose toWire (const tympanis::Pose& p) { return { p.x, p.y, p.z, p.forward, p.sideways, p.turn }; }
} // namespace

// A value of the selection's pose: its number in a box; drag up or down or turn the wheel to change it,
// click to type it.
class PoseBox final : public juce::Component
{
public:
    PoseBox (const Assets& a, bool degreesIn) : assets (a), degrees (degreesIn) { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
    // DRAWN SIZE: a percentage, 1 a step, 50 .. 150 (kDrawnSizeMin .. Max)
    void setPercent() { percent = true; degrees = true; }
    std::function<void (double)> onChange;   // the new value
    std::function<void()> onDragStart;
    void setValue (double v)
    {
        if (editor != nullptr || std::abs (v - value) < 1e-9)
            return;
        value = v;
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        drawBoxOutline (g, getLocalBounds(), isMouseOver() || dragging ? palette::bronze : palette::rowOutline, 1);
        drawValue (g, assets.font (kRowSize, 1.2f), text(), getLocalBounds().toFloat(), palette::label);
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override
    {
        start = value;
        dragging = false;
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging && std::abs (e.getDistanceFromDragStartY()) < 3)
            return;
        if (! dragging && onDragStart)
            onDragStart();
        dragging = true;
        const double step = degrees ? 1.0 : 0.5;
        set (start - step * std::round (e.getDistanceFromDragStartY() / 4.0));
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const bool was = dragging;
        dragging = false;
        repaint();
        if (! was && e.mouseWasClicked())
            startEdit();
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        if (onDragStart)
            onDragStart();
        set (value + (w.deltaY > 0 ? 1.0 : -1.0) * (degrees ? 1.0 : 0.5));
    }

private:
    juce::String text() const
    {
        if (percent)
            return juce::String (juce::roundToInt (value)) + "%";
        return degrees ? juce::String (juce::roundToInt (value)) + juce::String::charToString (0x00b0) : juce::String (std::round (value * 10.0) / 10.0, 1) + "\"";
    }
    void set (double v)
    {
        v = percent ? juce::jlimit (kDrawnSizeMin * 100.0, kDrawnSizeMax * 100.0, std::round (v))
                    : degrees ? juce::jlimit (-180.0, 180.0, v) : juce::jlimit (-120.0, 120.0, v);
        if (std::abs (v - value) < 1e-9)
            return;
        value = v;
        repaint();
        if (onChange)
            onChange (v);
    }
    void startEdit()
    {
        editor = std::make_unique<juce::TextEditor>();
        editor->setFont (assets.font (kRowSize, 1.2f));
        editor->setJustification (juce::Justification::centred);
        editor->setColour (juce::TextEditor::backgroundColourId, palette::popup);
        editor->setColour (juce::TextEditor::textColourId, palette::label);
        editor->setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        editor->setColour (juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
        editor->setColour (juce::TextEditor::highlightColourId, palette::bronze.withAlpha (0.6f));
        editor->setColour (juce::CaretComponent::caretColourId, palette::label);
        editor->setText (degrees ? juce::String (juce::roundToInt (value)) : juce::String (std::round (value * 10.0) / 10.0, 1), false);
        editor->selectAll();
        editor->onReturnKey = [this] {
            const auto t = editor->getText().trim();
            const bool ok = t.containsAnyOf ("0123456789");
            const double v = t.getDoubleValue();
            cancelEdit();
            if (ok)
            {
                if (onDragStart)
                    onDragStart();
                set (v);
            }
        };
        editor->onEscapeKey = [this] { cancelEdit(); };
        editor->onFocusLost = [this] { cancelEdit(); };
        editor->setBounds (getLocalBounds().reduced (2, 2));
        addAndMakeVisible (*editor);
        editor->grabKeyboardFocus();
    }
    void cancelEdit()
    {
        if (editor == nullptr)
            return;
        auto* e = editor.release();
        e->setVisible (false);
        juce::MessageManager::callAsync ([e] { delete e; });
        repaint();
    }

    const Assets& assets;
    bool degrees;
    bool percent = false;
    double value = 0, start = 0;
    bool dragging = false;
    std::unique_ptr<juce::TextEditor> editor;
};

// What the handles and the plan act on: the selection's place, its axis and its radius (inches).
struct EditTarget
{
    bool valid = false;
    bool cymbal = false;
    wire::V3 C {}, axis { 0, 0, 1 };
    double r = 0;
    bool flat = false;   // the hi-hat's pedal: on the floor, no height or tilts
    bool operator== (const EditTarget& o) const
    {
        return valid == o.valid && cymbal == o.cymbal && flat == o.flat && C.x == o.C.x && C.y == o.C.y && C.z == o.C.z && axis.x == o.axis.x && axis.y == o.axis.y
               && axis.z == o.axis.z && r == o.r;
    }
};

// The handles over the KIT view (BEHIND): a ring round the selection (drag inside it: along the floor),
// an arrow above it (drag: up and down), a knob on the ring (drag round: TURN). Clicks elsewhere go to the
// kit's view under it.
class KitHandles final : public juce::Component
{
public:
    KitHandles (WireView& v) : view (v) { setInterceptsMouseClicks (true, false); }
    std::function<void (int kitCymbal, int handle, double x, double y)> onCableDrag;   // a cable handle to (x, y) on the floor
    std::function<void (int kitCymbal)> onCableReset;                                  // back to its own route
    // The remote hats' cable whose handles show (its kit cymbal, or -1): three dots on the floor
    void setCable (int k)
    {
        cableK = k;
        repaint();
    }
    std::function<void()> onDragStart;
    std::function<void (double dx, double dy, double dz, double dTurn, double dForward, double dSideways)> onDrag;   // since the drag started
    void setTarget (const EditTarget& t)
    {
        if (t == target)
            return;
        target = t;
        repaint();
    }
    void setOthers (const std::vector<EditTarget>& o)
    {
        if (o.size() == others.size() && std::equal (o.begin(), o.end(), others.begin()))
            return;
        others = o;
        repaint();
    }
    bool hitTest (int x, int y) override
    {
        if (! target.valid)
            return false;
        const auto p = juce::Point<float> ((float) x, (float) y) + getPosition().toFloat();
        return part (p) != Part::none;
    }
    void paint (juce::Graphics& g) override
    {
        if (! target.valid)
            return;
        g.addTransform (juce::AffineTransform::translation (-getPosition().toFloat()));
        for (const auto& o : others)
        {
            g.setColour (palette::bronze.withAlpha (0.9f));
            g.strokePath (ringPath (o), juce::PathStrokeType (1.6f));
        }
        if (view.sideView() != 0)
        {
            // a side view: a box round the selection's head (drag in it: back / front and height); no tilts or TURN
            g.setColour (palette::bronze.withAlpha (0.9f));
            for (const auto& o : others)
                g.drawRoundedRectangle (sideBox (o), 4.0f, 1.6f);
            g.drawRoundedRectangle (sideBox (target), 4.0f, 1.6f);
            return;
        }
        for (const auto& c : cableHandles())   // the cable's handles, on the floor
        {
            g.setColour (palette::bronze);
            g.fillEllipse (c.x - 5.5f, c.y - 5.5f, 11.0f, 11.0f);
            g.setColour (palette::openOutline);
            g.drawEllipse (c.x - 5.5f, c.y - 5.5f, 11.0f, 11.0f, 1.0f);
        }
        const auto ring = ringPath();
        g.setColour (palette::bronze.withAlpha (0.9f));
        g.strokePath (ring, juce::PathStrokeType (1.6f));
        if (! target.flat)
        {
            const auto top = arrowBase(), tip = top - juce::Point<float> (0.0f, 30.0f);
            g.setColour (palette::openOutline);
            g.drawLine ({ top, tip }, 1.6f);
            juce::Path head;
            head.addTriangle (tip.x, tip.y - 7.0f, tip.x - 6.0f, tip.y + 3.0f, tip.x + 6.0f, tip.y + 3.0f);
            g.fillPath (head);
            // the tilt handles: a curved double arrow each (up / down at the front, left / right at the side)
            const auto curved = [&g] (juce::Point<float> c, bool vertical) {
                juce::Path a;
                const int n = 16;
                std::vector<juce::Point<float>> pts;
                for (int i = 0; i <= n; ++i)
                {
                    const float t = juce::jmap ((float) i, 0.0f, (float) n, -1.25f, 1.25f);
                    pts.push_back (vertical ? c + juce::Point<float> (6.0f * std::cos (t) - 6.0f, 15.0f * std::sin (t))
                                            : c + juce::Point<float> (15.0f * std::sin (t), 6.0f - 6.0f * std::cos (t) - 6.0f));
                }
                a.startNewSubPath (pts[0]);
                for (size_t i = 1; i < pts.size(); ++i)
                    a.lineTo (pts[i]);
                g.setColour (palette::openOutline);
                g.strokePath (a, juce::PathStrokeType (1.6f));
                for (const auto& [from, to] : { std::make_pair (pts[1], pts[0]), std::make_pair (pts[pts.size() - 2], pts.back()) })
                {
                    const auto d = (to - from) / std::max (0.001f, to.getDistanceFrom (from));
                    const juce::Point<float> nrm (-d.y, d.x);
                    juce::Path h;
                    h.addTriangle (to + d * 6.0f, to + nrm * 4.5f, to - nrm * 4.5f);
                    g.fillPath (h);
                }
                g.setColour (palette::bronze.brighter (0.3f));
                g.fillEllipse (c.x - 6.0f, c.y - 6.0f, 12.0f, 12.0f);
            };
            curved (frontHandle(), true);
            curved (sideHandle(), false);
        }
        const auto k = knob();
        g.setColour (palette::bronze);
        g.fillEllipse (k.x - 7.0f, k.y - 7.0f, 14.0f, 14.0f);
        g.setColour (palette::openOutline);
        g.drawEllipse (k.x - 7.0f, k.y - 7.0f, 14.0f, 14.0f, 1.0f);
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        dragPart = part (e.position + getPosition().toFloat());
        startMouse = e.position + getPosition().toFloat();
        startTarget = target;
        if (dragPart == Part::cable)
        {
            cableStart = cableWorld()[(size_t) cableHandle];
            return;
        }
        if (dragPart != Part::none && onDragStart)
            onDragStart();
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (part (e.position + getPosition().toFloat()) == Part::cable && onCableReset)
            onCableReset (cableK);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const auto m = e.position + getPosition().toFloat();
        const auto d = m - startMouse;
        if (dragPart == Part::cable)
        {
            // the floor's x and y as they look here, at the handle: the point that lands under the mouse
            const auto C = cableStart;
            const auto p0 = view.projectKit (C.x, C.y, 0), px = view.projectKit (C.x + 1, C.y, 0) - p0, py = view.projectKit (C.x, C.y + 1, 0) - p0;
            const double det = (double) px.x * py.y - (double) py.x * px.y;
            if (std::abs (det) > 1e-9 && onCableDrag)
                onCableDrag (cableK, cableHandle, C.x + ((double) d.x * py.y - (double) py.x * d.y) / det, C.y + ((double) px.x * d.y - (double) d.x * px.y) / det);
            return;
        }
        if (dragPart == Part::none || ! onDrag)
            return;
        const auto C = startTarget.C;
        const auto p0 = view.projectKit (C.x, C.y, C.z);
        if (dragPart == Part::move && view.sideView() != 0)
        {
            // a side view: back / front across, height up, as they look from here
            const auto py = view.projectKit (C.x, C.y + 1, C.z) - p0, pz = view.projectKit (C.x, C.y, C.z + 1) - p0;
            const double det = (double) py.x * pz.y - (double) pz.x * py.y;
            if (std::abs (det) < 1e-9)
                return;
            const double dy = ((double) d.x * pz.y - (double) pz.x * d.y) / det;
            const double dz = ((double) py.x * d.y - (double) d.x * py.y) / det;
            onDrag (0, dy, target.flat ? 0 : dz, 0, 0, 0);
        }
        else if (dragPart == Part::move)
        {
            // the floor's x and y as they look from here: solve for the move that lands under the mouse
            const auto px = view.projectKit (C.x + 1, C.y, C.z) - p0, py = view.projectKit (C.x, C.y + 1, C.z) - p0;
            const double det = (double) px.x * py.y - (double) py.x * px.y;
            if (std::abs (det) < 1e-9)
                return;
            const double dx = ((double) d.x * py.y - (double) py.x * d.y) / det;
            const double dy = ((double) px.x * d.y - (double) d.x * px.y) / det;
            onDrag (dx, dy, 0, 0, 0, 0);
        }
        else if (dragPart == Part::height)
        {
            const auto pz = view.projectKit (C.x, C.y, C.z + 1) - p0;
            onDrag (0, 0, -(double) d.y / std::max (0.5, (double) -pz.y), 0, 0, 0);
        }
        else if (dragPart == Part::tiltForward)
            onDrag (0, 0, 0, 0, 0.5 * (double) d.y, 0);    // down: toward the drummer
        else if (dragPart == Part::tiltSideways)
            onDrag (0, 0, 0, 0, 0, 0.5 * (double) d.x);    // right: to the right
        else
        {
            const auto a0 = std::atan2 ((double) (startMouse.y - p0.y), (double) (startMouse.x - p0.x));
            const auto a1 = std::atan2 ((double) (m.y - p0.y), (double) (m.x - p0.x));
            double da = (a1 - a0) * 180.0 / juce::MathConstants<double>::pi;
            while (da > 180) da -= 360;
            while (da < -180) da += 360;
            onDrag (0, 0, 0, -da, 0, 0);   // the screen's clockwise is the kit's clockwise seen from above (and behind)
        }
    }
    void mouseUp (const juce::MouseEvent&) override { dragPart = Part::none; }

private:
    enum class Part { none, move, height, turn, tiltForward, tiltSideways, cable };
    int cableK = -1, cableHandle = -1;
    wire::V3 cableStart {};
    std::array<wire::V3, 3> cableWorld() const
    {
        const int i = cableK >= 0 ? wire::positionOfKitCymbal (cableK) : -1;
        return i >= 0 ? wire::hatCableHandles (wire::cymbalPositions()[(size_t) i]) : std::array<wire::V3, 3> {};
    }
    // the cable's handles on screen (none in a side view, or with no cable)
    std::vector<juce::Point<float>> cableHandles() const
    {
        std::vector<juce::Point<float>> out;
        if (cableK < 0 || view.sideView() != 0 || wire::positionOfKitCymbal (cableK) < 0)
            return out;
        for (const auto& c : cableWorld())
            out.push_back (view.projectKit (c.x, c.y, 0));
        return out;
    }
    // the ring: the selection's head (a cymbal: its rim) 1.2 x as wide, round its axis
    std::vector<juce::Point<float>> ringPoints() const { return ringPoints (target); }
    std::vector<juce::Point<float>> ringPoints (const EditTarget& target) const
    {
        std::vector<juce::Point<float>> pts;
        wire::V3 a = wire::normalised (target.axis), u = wire::normalised (wire::cross (a, std::abs (a.z) < 0.9 ? wire::V3 { 0, 0, 1 } : wire::V3 { 1, 0, 0 }));
        const wire::V3 v = wire::cross (a, u);
        const double r = target.r * 1.2 + 1.0;
        for (int i = 0; i < 48; ++i)
        {
            const double t = i * 2 * juce::MathConstants<double>::pi / 48;
            const wire::V3 q = target.C + (r * std::cos (t)) * u + (r * std::sin (t)) * v;
            pts.push_back (view.projectKit (q.x, q.y, q.z));
        }
        return pts;
    }
    // a side view's box round a selection: its ring (from the side about a line) at least 24 high
    juce::Rectangle<float> sideBox (const EditTarget& t) const
    {
        const auto b = ringPath (t).getBounds();
        return b.expanded (4.0f, std::max (4.0f, 12.0f - 0.5f * b.getHeight()));
    }
    juce::Path ringPath() const { return ringPath (target); }
    juce::Path ringPath (const EditTarget& t) const
    {
        juce::Path p;
        const auto pts = ringPoints (t);
        p.startNewSubPath (pts[0]);
        for (size_t i = 1; i < pts.size(); ++i)
            p.lineTo (pts[i]);
        p.closeSubPath();
        return p;
    }
    juce::Point<float> arrowBase() const
    {
        float top = 1e9f, x = 0;
        for (const auto& p : ringPoints())
            if (p.y < top) { top = p.y; x = p.x; }
        return { x, top - 4.0f };
    }
    juce::Point<float> knob() const
    {
        juce::Point<float> best;
        float bx = -1e9f;
        for (const auto& p : ringPoints())
            if (p.x - 0.5f * p.y > bx) { bx = p.x - 0.5f * p.y; best = p; }
        return best;
    }
    // the tilt handles (mockup KB_E, approved 2026-12-10): on the ring's front (nearest the drummer, lowest
    // on the screen) and on its left
    juce::Point<float> frontHandle() const
    {
        juce::Point<float> best { 0, -1e9f };
        for (const auto& p : ringPoints())
            if (p.y > best.y) best = p;
        return best + juce::Point<float> (0.0f, 10.0f);
    }
    juce::Point<float> sideHandle() const
    {
        juce::Point<float> best { 1e9f, 0 };
        for (const auto& p : ringPoints())
            if (p.x < best.x) best = p;
        return best - juce::Point<float> (12.0f, 0.0f);
    }
    Part part (juce::Point<float> p) const
    {
        const auto ch = cableHandles();
        for (size_t i = 0; i < ch.size(); ++i)
            if (p.getDistanceFrom (ch[i]) < 9.0f)
            {
                const_cast<KitHandles*> (this)->cableHandle = (int) i;
                return Part::cable;
            }
        if (view.sideView() != 0)
        {
            for (const auto& o : others)
                if (sideBox (o).contains (p))
                    return Part::move;
            return sideBox (target).contains (p) ? Part::move : Part::none;
        }
        if (p.getDistanceFrom (knob()) < 11.0f)
            return Part::turn;
        if (! target.flat && p.getDistanceFrom (frontHandle()) < 13.0f)
            return Part::tiltForward;
        if (! target.flat && p.getDistanceFrom (sideHandle()) < 13.0f)
            return Part::tiltSideways;
        for (const auto& o : others)
            if (ringPath (o).contains (p))
                return Part::move;   // one of the others selected: the group moves
        if (target.flat)
            return ringPath().contains (p) ? Part::move : Part::none;
        const auto b = arrowBase();
        if (juce::Rectangle<float> (b.x - 10.0f, b.y - 40.0f, 20.0f, 42.0f).contains (p))
            return Part::height;
        return ringPath().contains (p) ? Part::move : Part::none;
    }
    WireView& view;
    EditTarget target, startTarget;
    std::vector<EditTarget> others;
    Part dragPart = Part::none;
    juce::Point<float> startMouse;
};

// The side views' grid (Kris, 2026-12-14, mockup approved), under the kit's drawing in the ABOVE plan's place: 6" squares
// (back / front across, height up), the floor, the heights every 12", the throne from the side (its 15.4" seat 23" up).
class KitSideGrid final : public juce::Component
{
public:
    KitSideGrid (const Assets& a) : assets (a) { setInterceptsMouseClicks (false, false); }
    void setSide (int s)
    {
        if (s != side) { side = s; repaint(); }
    }
    void paint (juce::Graphics& g) override
    {
        if (side == 0)
            return;
        g.addTransform (juce::AffineTransform::translation (-getPosition().toFloat()));
        const auto cam = wire::kitSideCamera (side);
        const auto at = [&cam] (double y, double z) { const auto p = cam.project ({ 11.0, y, z }); return juce::Point<float> (p.x, p.y); };
        const double y0 = -54, y1 = 66, z1 = 96;
        g.setColour (palette::divider.withAlpha (0.55f));
        for (double y = y0; y <= y1 + 1e-9; y += 6)
            g.drawLine ({ at (y, 0), at (y, z1) }, 1.0f);
        for (double z = 6; z <= z1 + 1e-9; z += 6)
            g.drawLine ({ at (y0, z), at (y1, z) }, 1.0f);
        g.setColour (palette::divider);
        g.drawRect (getBounds(), 1);
        g.setColour (palette::secondary);
        g.drawLine ({ at (y0, 0), at (y1, 0) }, 1.6f);   // the floor
        const auto fnt = assets.font (11.0f, 2.0f);
        const bool right = side > 0;   // the throne's side of the page: left from the right
        for (int z = 0; z <= 96; z += 12)
        {
            const auto p = at (right ? y0 : y1, z);
            drawAt (g, fnt, juce::String (z) + "\"", p.x - 8.0f, p.y, palette::secondary, Anchor::right);
        }
        // the throne: its seat 15.4" across, 20" .. 23" up, on a post to the floor
        const double ty = -41, tr = 7.7;
        juce::Path seat;
        seat.addQuadrilateral (at (ty - tr, 23).x, at (ty - tr, 23).y, at (ty + tr, 23).x, at (ty + tr, 23).y,
                               at (ty + tr, 20).x, at (ty + tr, 20).y, at (ty - tr, 20).x, at (ty - tr, 20).y);
        g.strokePath (seat, juce::PathStrokeType (1.0f));
        g.drawLine ({ at (ty, 20), at (ty, 0) }, 1.0f);
        g.drawLine ({ at (ty - 6, 0), at (ty + 6, 0) }, 1.6f);
        const auto th = at (ty, 23);
        drawAt (g, fnt, "THRONE", th.x, th.y - 12.0f, palette::secondary, Anchor::centre);
        const auto b = getBounds().toFloat();
        drawAt (g, fnt, "1 SQUARE = 6\"", b.getRight() - 12.0f, b.getBottom() - 20.0f, palette::secondary, Anchor::right);
    }

private:
    const Assets& assets;
    int side = 0;
};

// ABOVE: the kit from above, its outlines on a 6" grid (mockup KB_C): the drums white, the bass drums
// green, the cymbals bronze, the pedals and the throne; the selection ringed, with arrows and the TURN knob.
class KitPlanView final : public juce::Component
{
public:
    KitPlanView (const Assets& a, const TympanisProcessor& p) : assets (a), processor (p) {}
    std::function<void (bool cymbal, int index)> onSelect;
    std::function<void (int kitCymbal)> onSelectPedal;   // a hi-hat's pedal
    std::function<void (int kitCymbal, int handle, double x, double y)> onCableDrag;   // a cable handle to (x, y) on the floor
    std::function<void (int kitCymbal)> onCableReset;                                  // back to its own route
    // The remote hats' cable whose handles show (its kit cymbal, or -1)
    void setCable (int k)
    {
        if (k == cableK)
            return;
        cableK = k;
        repaint();
    }
    std::function<void()> onDragStart;
    std::function<void (double dx, double dy, double dz, double dTurn, double dForward, double dSideways)> onDrag;
    void setTarget (const EditTarget& t, bool cymbal, int index)
    {
        if (t == target && cymbal == selCymbal && index == selIndex)
            return;
        target = t;
        selCymbal = cymbal;
        selIndex = index;
        repaint();
    }
    void setOthers (const std::vector<EditTarget>& o)
    {
        if (o.size() == others.size() && std::equal (o.begin(), o.end(), others.begin()))
            return;
        others = o;
        repaint();
    }
    static juce::Point<float> at (double x, double y) { return kPlanOrigin + juce::Point<float> ((float) (x * kPlanScale), (float) (-y * kPlanScale)); }
    // ABOVE is a true plan (Kris, 2026-12-14: BEHIND has no perspective now): every piece drawn where it stands. Was
    // (#97, 2026-12-13): a cymbal drawn further back and spread sideways by its height, as the perspective BEHIND showed it.
    static juce::Point<float> at3 (wire::V3 p, bool) { return at (p.x, p.y); }
    static juce::Point<float> atH (double x, double y, double z) { return at3 ({ x, y, z }, false); }

    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds();
        g.setColour (palette::divider.withAlpha (0.55f));
        for (int k = -20; k <= 20; ++k)
        {
            const float x = kPlanOrigin.x + (float) (k * 6 * kPlanScale), y = kPlanOrigin.y + (float) (k * 6 * kPlanScale);
            if (x >= 0 && x <= (float) b.getWidth()) g.fillRect (x, 0.0f, 1.0f, (float) b.getHeight());
            if (y >= 0 && y <= (float) b.getHeight()) g.fillRect (0.0f, y, (float) b.getWidth(), 1.0f);
        }
        g.setColour (palette::divider);
        g.drawRect (b, 1);
        // the throne, the pedals
        const auto th = at (0, -41);
        g.setColour (palette::secondary);
        { const float tr = (float) (7.7 * kPlanScale); g.drawEllipse (th.x - tr, th.y - tr, 2 * tr, 2 * tr, 1.0f); }   // a 15.4" seat
        drawAt (g, assets.font (11.0f, 2.0f), "THRONE", th.x, th.y - 4.0f, palette::secondary, Anchor::centre);
        for (const auto& it : wire::kitLayout())
            if (it.spec.kind == wire::Kind::kick)
            {
                const auto a = wire::normalised ({ it.spec.axis.x, it.spec.axis.y, 0 });
                const wire::V3 c = it.spec.C + 1.0 * a;
                rect (g, c.x, c.y, -1.0 * a, 3.5, 12, palette::secondary, it.spec.C.z);   // from the hoop toward the drummer, with its drum
            }
        for (const auto& q : wire::cymbalPositions())
            if (const int pr = processor.isKitCymbalOn (q.kitCymbal) ? processor.getKitCymbalPreset (q.kitCymbal) : -1; q.pedal && pr >= 0 && cymbalis::kPresets[(size_t) pr].pedal)
            {
                const auto hp = wire::hiHatPedalPlace (q);
                const double h = hp.headingDeg * juce::MathConstants<double>::pi / 180;
                rect (g, hp.x, hp.y, { -std::sin (h), std::cos (h), 0 }, 3.5, 12, palette::secondary, 0.0);   // on the floor
                // the remote hats' cable from under the hats to the pedal (Kris, 2027-01-01); its three handles while
                // the hats or their pedal are selected (drag them; double-click one: back to its own route)
                std::vector<wire::V3> route;
                const auto hs = wire::hatCableHandles (q, &route);
                juce::Path cable;
                for (size_t i = 0; i < route.size(); ++i)
                {
                    const auto o = at (route[i].x, route[i].y);
                    if (i == 0) cable.startNewSubPath (o); else cable.lineTo (o);
                }
                g.setColour (kCableBlue);
                g.strokePath (cable, juce::PathStrokeType (1.6f));
                if (q.kitCymbal == cableK)
                    for (const auto& hq : hs)
                    {
                        const auto o = at (hq.x, hq.y);
                        g.setColour (palette::bronze);
                        g.fillEllipse (o.x - 5.5f, o.y - 5.5f, 11.0f, 11.0f);
                        g.setColour (palette::openOutline);
                        g.drawEllipse (o.x - 5.5f, o.y - 5.5f, 11.0f, 11.0f, 1.0f);
                    }
            }
        // the cymbals under the drums
        for (const auto& c : cymbals())
        {
            const auto o = at3 (c.C, true);
            g.setColour (palette::bronze.brighter (0.25f));
            g.drawEllipse (o.x - (float) (c.r * kPlanScale), o.y - (float) (c.r * kPlanScale), (float) (2 * c.r * kPlanScale), (float) (2 * c.r * kPlanScale), 1.4f);
        }
        for (const auto& it : wire::kitLayout())
        {
            g.setColour (it.spec.kind == wire::Kind::kick ? kKickGreen : palette::label.brighter (0.4f));
            g.strokePath (outline (it.spec), juce::PathStrokeType (1.4f));
        }
        for (const auto& ot : others)
        {
            const auto o = at3 (ot.C, ot.cymbal);
            const float r = (float) ((ot.r + 2.0) * kPlanScale);
            g.setColour (palette::bronze);
            g.drawEllipse (o.x - r, o.y - r, 2 * r, 2 * r, 1.6f);
        }
        if (target.valid)
        {
            const auto o = at3 (target.C, target.cymbal);
            const float r = ringRadius();
            g.setColour (palette::bronze);
            g.drawEllipse (o.x - r, o.y - r, 2 * r, 2 * r, 1.6f);
            g.setColour (palette::openOutline);
            for (int k = 0; k < 4; ++k)
            {
                const float ang = (float) k * juce::MathConstants<float>::halfPi;
                const juce::Point<float> dir (std::cos (ang), std::sin (ang));
                const auto s = o + dir * (r + 6.0f), e = o + dir * (r + 28.0f);
                g.drawLine ({ s, e }, 1.6f);
                juce::Path head;
                const juce::Point<float> n (-dir.y, dir.x);
                head.addTriangle (e + dir * 7.0f, e + n * 5.0f, e - n * 5.0f);
                g.fillPath (head);
            }
            const auto k = knob();
            g.setColour (palette::bronze);
            g.fillEllipse (k.x - 7.0f, k.y - 7.0f, 14.0f, 14.0f);
        }
        drawAt (g, assets.font (11.0f, 2.0f), "1 SQUARE = 6\"", (float) b.getWidth() - 12.0f, (float) b.getHeight() - 20.0f, palette::secondary, Anchor::right);
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        mode = 0;
        start = e.position;
        if (const int h = cableHandleAt (e.position); h >= 0)
        {
            mode = 3;
            cableHandle = h;
            return;
        }
        if (target.valid && e.position.getDistanceFrom (knob()) < 11.0f)
            mode = 2;
        else if (const int k = pedalAt (e.position); k >= 0)
        {
            if (onSelectPedal)
                onSelectPedal (k);
            mode = 1;
        }
        else
        {
            // the drum under the mouse (the smallest), else a cymbal
            int best = -1;
            double bestArea = 1e18;
            const auto& items = wire::kitLayout();
            for (size_t i = 0; i < items.size(); ++i)
            {
                const auto o = outline (items[i].spec);
                if (o.contains (e.position) && o.getBounds().getWidth() * o.getBounds().getHeight() < bestArea)
                {
                    bestArea = o.getBounds().getWidth() * o.getBounds().getHeight();
                    best = (int) i;
                }
            }
            if (best >= 0)
            {
                if (onSelect)
                    onSelect (false, items[(size_t) best].drum);
                mode = 1;
            }
            else
                for (const auto& c : cymbals())
                    if (e.position.getDistanceFrom (at3 (c.C, true)) < (float) (c.r * kPlanScale))
                    {
                        if (onSelect)
                            onSelect (true, c.kitCymbal);
                        mode = 1;
                        break;
                    }
        }
        if (mode != 0 && onDragStart)
            onDragStart();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (mode == 3)
        {
            if (onCableDrag)
                onCableDrag (cableK, cableHandle, (e.position.x - kPlanOrigin.x) / kPlanScale, -(e.position.y - kPlanOrigin.y) / kPlanScale);
            return;
        }
        if (mode == 0 || ! onDrag)
            return;
        if (mode == 1)
            onDrag ((e.position.x - start.x) / kPlanScale, -(e.position.y - start.y) / kPlanScale, 0, 0, 0, 0);
        else
        {
            const auto o = at3 (target.C, target.cymbal);
            double da = (std::atan2 (e.position.y - o.y, e.position.x - o.x) - std::atan2 (start.y - o.y, start.x - o.x)) * 180.0 / juce::MathConstants<double>::pi;
            while (da > 180) da -= 360;
            while (da < -180) da += 360;
            onDrag (0, 0, 0, -da, 0, 0);   // clockwise on the plan: clockwise seen from above
        }
    }
    void mouseUp (const juce::MouseEvent&) override { mode = 0; }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (cableHandleAt (e.position) >= 0 && onCableReset)
            onCableReset (cableK);
    }

private:
    int cableK = -1, cableHandle = -1;
    // the cable handle under p (its index), or -1
    int cableHandleAt (juce::Point<float> p) const
    {
        const int i = cableK >= 0 ? wire::positionOfKitCymbal (cableK) : -1;
        if (i < 0)
            return -1;
        const auto hs = wire::hatCableHandles (wire::cymbalPositions()[(size_t) i]);
        for (int h = 0; h < 3; ++h)
            if (p.getDistanceFrom (at (hs[(size_t) h].x, hs[(size_t) h].y)) < 9.0f)
                return h;
        return -1;
    }
    struct Cym
    {
        int kitCymbal;
        wire::V3 C;
        double r;
    };
    std::vector<Cym> cymbals() const
    {
        std::vector<Cym> out;
        for (const auto& q : wire::cymbalPositions())
        {
            const int pr = processor.isKitCymbalOn (q.kitCymbal) ? processor.getKitCymbalPreset (q.kitCymbal) : -1;
            if (pr >= 0 && cymbalis::kPresets[(size_t) pr].shape != nullptr)
                out.push_back ({ q.kitCymbal, q.centre, wire::cymbalRadius (*cymbalis::kPresets[(size_t) pr].shape) });
        }
        return out;
    }
    // a drum from above: the hull of its two heads
    juce::Path outline (const wire::DrumSpec& s) const
    {
        const wire::V3 a = wire::normalised (s.axis), u = wire::normalised (wire::cross (a, std::abs (a.z) < 0.9 ? wire::V3 { 0, 0, 1 } : wire::V3 { 1, 0, 0 }));
        const wire::V3 v = wire::cross (a, u);
        std::vector<juce::Point<float>> pts;
        const double r = std::max (s.r, s.headR);
        // a bass drum lying on its side: its shell's outline; the others: their batter heads (mockup KB_C)
        for (const double depth : { 0.0, s.kind == wire::Kind::kick ? s.d : 0.0 })
            for (int i = 0; i < 40; ++i)
            {
                const double t = i * 2 * juce::MathConstants<double>::pi / 40;
                const wire::V3 q = s.C - depth * a + (r * std::cos (t)) * u + (r * std::sin (t)) * v;
                pts.push_back (atH (q.x, q.y, s.C.z));   // the whole drum moved by its head's height
            }
        // the convex hull (gift wrapping)
        std::sort (pts.begin(), pts.end(), [] (auto p, auto q) { return p.x < q.x || (p.x == q.x && p.y < q.y); });
        std::vector<juce::Point<float>> h;
        const auto turn = [] (juce::Point<float> o, juce::Point<float> p, juce::Point<float> q) { return (p.x - o.x) * (q.y - o.y) - (p.y - o.y) * (q.x - o.x); };
        for (int pass = 0; pass < 2; ++pass)
        {
            const size_t base = h.size();
            for (size_t i = 0; i < pts.size(); ++i)
            {
                const auto p = pass == 0 ? pts[i] : pts[pts.size() - 1 - i];
                while (h.size() >= base + 2 && turn (h[h.size() - 2], h.back(), p) <= 0)
                    h.pop_back();
                h.push_back (p);
            }
            h.pop_back();
        }
        juce::Path path;
        if (! h.empty())
        {
            path.startNewSubPath (h[0]);
            for (size_t i = 1; i < h.size(); ++i)
                path.lineTo (h[i]);
            path.closeSubPath();
        }
        return path;
    }
    void rect (juce::Graphics& g, double x, double y, wire::V3 dir, double halfW, double len, juce::Colour c, double z) const
    {
        const wire::V3 n { -dir.y, dir.x, 0 };
        juce::Path p;
        const auto c0 = atH (x + halfW * n.x, y + halfW * n.y, z), c1 = atH (x - halfW * n.x, y - halfW * n.y, z);
        const auto c2 = atH (x - halfW * n.x - len * dir.x, y - halfW * n.y - len * dir.y, z), c3 = atH (x + halfW * n.x - len * dir.x, y + halfW * n.y - len * dir.y, z);
        p.addQuadrilateral (c0.x, c0.y, c1.x, c1.y, c2.x, c2.y, c3.x, c3.y);
        g.setColour (c);
        g.strokePath (p, juce::PathStrokeType (1.0f));
    }
    float ringRadius() const { return (float) ((target.r + 2.0) * kPlanScale); }
    // the hi-hat pedal under the mouse (its kit cymbal), or -1
    int pedalAt (juce::Point<float> m) const
    {
        for (const auto& q : wire::cymbalPositions())
            if (const int pr = processor.isKitCymbalOn (q.kitCymbal) ? processor.getKitCymbalPreset (q.kitCymbal) : -1; q.pedal && pr >= 0 && cymbalis::kPresets[(size_t) pr].pedal)
            {
                const auto hp = wire::hiHatPedalPlace (q);
                const double h = hp.headingDeg * juce::MathConstants<double>::pi / 180;
                if (m.getDistanceFrom (atH (hp.x + 6 * std::sin (h), hp.y - 6 * std::cos (h), 0.0)) < 7.0f * (float) kPlanScale)
                    return q.kitCymbal;
            }
        return -1;
    }
    juce::Point<float> knob() const
    {
        const auto o = at3 (target.C, target.cymbal);
        const float r = ringRadius();
        return o + juce::Point<float> (r * 0.7071f, -r * 0.7071f);
    }
    const Assets& assets;
    const TympanisProcessor& processor;
    EditTarget target;
    std::vector<EditTarget> others;
    bool selCymbal = false;
    int selIndex = -1;
    int mode = 0;
    juce::Point<float> start;
};

// FINISH (Kris, 2026-12-17): the four finishes as SETTINGS' DRUM FINISH shows them, Tom 3 in each, the same tiles (240 x 214,
// 20 apart) in a row from + ADD's top; a click chooses one for the whole kit and closes the panel.
class FinishPanel final : public juce::Component
{
public:
    FinishPanel (const Assets& a, int chosen)
    {
        const char* names[] = { "BRITISH RACING GREEN", "ANTIQUE MAPLE", "BROWN FADE", "VIOLET SHADE" };
        for (int i = 0; i < 4; ++i)
        {
            auto b = std::make_unique<FinishButton> (a, names[i]);
            b->setBounds (12 + i * 260, 12, 240, 214);
            b->setChosen (i == chosen);
            b->onClick = [this, i] { if (onChoose) onChoose (i); };
            addAndMakeVisible (*b);
            const juce::Rectangle<int> fa (18 + i * 260, 18, 228, 160);
            auto v = std::make_unique<WireView> (a, fa);
            v->setDrum (6);   // the default kit's Tom 3, as SETTINGS'
            v->setFinish ((wire::Finish) i);
            v->setBackdrop (palette::popup);   // the panel behind it, not the page's light spot at (18, 18)
            v->setBounds (fa);
            addAndMakeVisible (*v);
            tiles.push_back (std::move (b));
            views.push_back (std::move (v));
        }
        setSize (12 + 4 * 240 + 3 * 20 + 12, 12 + 214 + 12);
    }
    std::function<void (int)> onChoose;
    void paint (juce::Graphics& g) override
    {
        g.fillAll (palette::popup);
        drawBoxOutline (g, getLocalBounds(), palette::boxOutline, 1);
    }

private:
    std::vector<std::unique_ptr<FinishButton>> tiles;
    std::vector<std::unique_ptr<WireView>> views;
};

// + ADD: two columns (Kris, 2026-12-16; three in mockup KB_D): the drums, BASS DRUM, SNARE DRUM, RACK TOM, FLOOR TOM,
// PERCUSSION (the roto-toms with it since 2026-12-14); the cymbals by type. Each scrolls past kListBottom, as the DRUM
// page's list. An id below 1000: a drum entry (addEntries); 1000 + preset: a cymbal.
class AddPanel final : public juce::Component
{
public:
    AddPanel (const Assets& a, bool drumsFull, bool cymbalsFull, int top)
    {
        // FLOOR TOM: the 16" and 18" only (Kris, 2026-12-11); the 12", 13" and 14" in a floor tom's place come by
        // replacing a floor tom (SELECTED's list), taking its position. PERCUSSION: the octobans, the gong drum and the
        // roto-toms (Kris, 2026-12-14). The toms below the snares (Kris, 2026-12-16)
        std::vector<GroupedList::Group> c1 { bassGroup(), snareGroup(), rackGroup(),
                                             addGroup ("FLOOR TOM", 18, 19), addGroup ("PERCUSSION", { 5, 6, 7, 8, 9, 27, 20, 21, 22, 28, 29 }) };
        for (auto& g : c1)
            g.on = ! drumsFull;
        auto c3 = cymbalListGroups (-1);
        for (auto& g : c3)
        {
            g.on = ! cymbalsFull;
            for (auto& it : g.items)
                it.id += 1000;
        }
        int x = 0, h = 0;
        for (auto* col : { &c1, &c3 })
        {
            const int w = col == &c3 ? kCymbalListWidth : 262;
            auto items = std::make_unique<GroupedList> (a, *col, -1, w);
            items->onChoose = [this] (int id) { if (onChoose) onChoose (id); };
            auto l = scrollList (std::move (items), top);
            l->setTopLeftPosition (x, 0);
            h = std::max (h, l->getHeight());
            x += w + 8;
            addAndMakeVisible (*l);
            lists.push_back (std::move (l));
        }
        setSize (x - 8, h);
    }
    std::function<void (int)> onChoose;

private:
    std::vector<std::unique_ptr<ScrollList>> lists;
};

// ---- Content: the edit mode

void Content::buildEditMode()
{
    editKitButton = std::make_unique<FooterButton> (assets, "EDIT KIT");
    editKitButton->setBounds (kEditDone);
    editKitButton->setFont (12.5f, 1.6f);
    editKitButton->onClick = [this] { setEditing (true); };
    addChildComponent (*editKitButton);
    const auto button = [this] (std::unique_ptr<FooterButton>& b, const char* text, juce::Rectangle<int> r, std::function<void()> f) {
        b = std::make_unique<FooterButton> (assets, text);
        b->setBounds (r);
        b->onClick = std::move (f);
        addChildComponent (*b);
    };
    button (doneButton, "DONE", kEditDone, [this] { setEditing (false); });
    doneButton->setFont (12.5f, 1.6f);
    button (behindButton, "BEHIND", kEditBehind, [this] { editAbove = false; editSide = 0; showPage (page); });
    button (aboveButton, "ABOVE", kEditAbove, [this] { editAbove = true; editSide = 0; showPage (page); });
    button (leftButton, "LEFT", kEditLeft, [this] { editAbove = false; editSide = -1; showPage (page); });
    button (rightButton, "RIGHT", kEditRight, [this] { editAbove = false; editSide = 1; showPage (page); });
    for (auto* b : { behindButton.get(), aboveButton.get(), leftButton.get(), rightButton.get() })
        b->setFont (12.5f, 1.6f);
    button (addButton, "+  ADD", kEditAdd, [this] { openAddMenu(); });
    // FINISH beside + ADD (Kris, 2026-12-17: the drum finish kit-wide, in the edit mode, the tiles at SETTINGS' size)
    button (finishButton, "FINISH", kEditFinish, [this] { openFinishMenu(); });
    button (deleteButton, "DELETE", kEditDelete, [this] { editDelete(); });
    button (duplicateButton, "DUPLICATE", kEditDuplicate, [this] { editDuplicate(); });
    button (saveKitButton, "SAVE KIT", kEditSave, [this] { saveKit(); });
    button (loadKitButton, "LOAD KIT", kEditLoad, [this] { loadKit(); });
    editSelBox = std::make_unique<DropdownBox> (assets, juce::Point<float> ((float) kEditSel.getWidth() - 33.0f, 19.0f), DropdownBox::Align::centre);
    editSelBox->setBounds (kEditSel);
    editSelBox->onClick = [this] { openEditSelMenu(); };
    addChildComponent (*editSelBox);
    for (size_t i = 0; i < poseBoxes.size(); ++i)
    {
        auto b = std::make_unique<PoseBox> (assets, i >= 3);
        b->setBounds (213, kPoseRowTop + (int) i * kPoseRowStep, 100, 30);
        b->onDragStart = [this] { editDragStart(); };
        if (i == 6)
        {
            // DRAWN SIZE: the same size for every one selected (the drawing only)
            b->setPercent();
            b->onChange = [this] (double v) { editSetSize (v / 100.0); };
            addChildComponent (*b);
            poseBoxes[i] = std::move (b);
            continue;
        }
        b->onChange = [this, i] (double v) {
            // the change to the one the handles are on, made to every one selected (TURN: the group swings)
            const auto& p = dragStartPose;
            const double was[] { p.x, p.y, p.z, p.forward, p.sideways, p.turn };
            double d[6] {};
            d[i] = v - was[i];
            editDrag (d[0], d[1], d[2], d[5], d[3], d[4]);
        };
        addChildComponent (*b);
        poseBoxes[i] = std::move (b);
    }
    auto plan = std::make_unique<KitPlanView> (assets, processor);
    plan->setBounds (kPlanArea);
    plan->onSelect = [this] (bool cymbal, int i) { editClick ({ cymbal ? SelKind::cymbal : SelKind::drum, i }); };
    plan->onSelectPedal = [this] (int k) { editClick ({ SelKind::pedal, k }); };
    plan->onDragStart = [this] { editDragStart(); };
    plan->onDrag = [this] (double dx, double dy, double dz, double dt, double df, double ds) { editDrag (dx, dy, dz, dt, df, ds); };
    // the remote hats' cable's handles (Kris, 2027-01-01): a handle dragged to (x, y) on the floor, half inches; the
    // first drag places all three where they stand; a double-click puts the cable back on its own route
    const auto cableDrag = [this] (int k, int handle, double x, double y) {
        const int i = wire::positionOfKitCymbal (k);
        if (i < 0 || handle < 0 || handle > 2)
            return;
        auto c = processor.hatCable (k);
        if (! c.placed)
        {
            const auto hs = wire::hatCableHandles (wire::cymbalPositions()[(size_t) i]);
            for (size_t h = 0; h < 3; ++h)
            {
                c.xy[2 * h] = hs[h].x;
                c.xy[2 * h + 1] = hs[h].y;
            }
            c.placed = true;
        }
        c.xy[(size_t) (2 * handle)] = std::round (x * 2.0) / 2.0;
        c.xy[(size_t) (2 * handle + 1)] = std::round (y * 2.0) / 2.0;
        processor.setHatCable (k, c);
    };
    const auto cableReset = [this] (int k) { processor.setHatCable (k, {}); };
    plan->onCableDrag = cableDrag;
    plan->onCableReset = cableReset;
    addChildComponent (*plan);
    planView = std::move (plan);
    auto grid = std::make_unique<KitSideGrid> (assets);
    grid->setBounds (kPlanArea);
    addChildComponent (*grid);
    grid->toBehind (kitView.get());
    sideGrid = std::move (grid);
    auto h = std::make_unique<KitHandles> (*kitView);
    h->setBounds (WireView::area (WireView::Mode::kit));
    h->onDragStart = [this] { editDragStart(); };
    h->onDrag = [this] (double dx, double dy, double dz, double dt, double df, double ds) { editDrag (dx, dy, dz, dt, df, ds); };
    h->onCableDrag = cableDrag;
    h->onCableReset = cableReset;
    addChildComponent (*h);
    handles = std::move (h);
}

void Content::setEditing (bool on)
{
    editing = on;
    extraSel.clear();
    setWantsKeyboardFocus (on);
    if (on && isShowing())
        grabKeyboardFocus();
    kitView->setEditCamera (on);
    showPage (page);
    refreshEdit();
    repaint();
}

// The edit mode's components for the page now (showPage).
void Content::layoutEdit()
{
    const bool kitP = page == kitPage, ed = kitP && editing;
    editKitButton->setVisible (kitP && ! editing);
    for (auto* b : { doneButton.get(), behindButton.get(), aboveButton.get(), leftButton.get(), rightButton.get(), addButton.get(), finishButton.get(),
                     deleteButton.get(), duplicateButton.get(), saveKitButton.get(), loadKitButton.get() })
        b->setVisible (ed);
    const int view = editAbove ? 1 : editSide < 0 ? 2 : editSide > 0 ? 3 : 0;   // BEHIND, ABOVE, LEFT, RIGHT
    int i = 0;
    for (auto* b : { behindButton.get(), aboveButton.get(), leftButton.get(), rightButton.get() })
    {
        b->setLit (i == view);
        b->setDim (i++ != view);
    }
    editSelBox->setVisible (ed);
    for (auto& b : poseBoxes)
        b->setVisible (ed);
    planView->setVisible (ed && editAbove);
    const int side = ed && ! editAbove ? editSide : 0;
    sideGrid->setVisible (side != 0);
    static_cast<KitSideGrid&> (*sideGrid).setSide (side);
    handles->setVisible (ed && ! editAbove);
    kitView->setVisible (kitP && ! (editing && editAbove));
    kitView->setEditCamera (editing);
    kitView->setSideView (editing ? side : 0);
    handles->repaint();
}

int Content::kitCymbalsShown() const
{
    int n = 0;
    for (int k = 0; k < kNumKitCymbals; ++k)
        n += processor.isKitCymbalOn (k) && processor.getKitCymbalPreset (k) >= 0 && wire::positionOfKitCymbal (k) >= 0 ? 1 : 0;
    return n;
}

void Content::selectHatPedal (int k)
{
    editPedal = k;
    refreshEdit();
    repaint (0, 540, 360, 260);
}

Content::Sel Content::leadSel() const
{
    if (editPedal >= 0) return { SelKind::pedal, editPedal };
    if (kitShownCymbal >= 0) return { SelKind::cymbal, kitShownCymbal };
    return { SelKind::drum, drum };
}

tympanis::Pose Content::selectedPose() const { return poseOf (leadSel()); }
void Content::setSelectedPose (const tympanis::Pose& p) { setPoseOf (leadSel(), p); }

tympanis::Pose Content::poseOf (Sel s) const
{
    tympanis::Pose p;
    const int editPedal = s.kind == SelKind::pedal ? s.index : -1;
    const int kitShownCymbal = s.kind == SelKind::cymbal ? s.index : -1;
    const int drum = s.index;
    if (editPedal >= 0)
    {
        p = processor.hatPedalPose (editPedal);
        wire::HiHatPedalPlace hp;
        if (! p.placed && wire::kitCymbalPedal (editPedal, hp))
            p = { true, hp.x, hp.y, 0, 0, 0, hp.headingDeg };
    }
    else if (kitShownCymbal >= 0)
    {
        p = processor.kitCymbalPose (kitShownCymbal);
        wire::KitPose q;
        if (! p.placed && wire::drawnCymbalPose (kitShownCymbal, q))
            p = { true, q.x, q.y, q.z, q.forward, q.sideways, q.turn };
        else if (! p.placed)
            p = { true, 0, 10, 50, 20, 0, 0 };
    }
    else
    {
        p = processor.drumPose (drum);
        if (! p.placed)
        {
            const auto q = wire::drawnPose (drum);
            p = { true, q.x, q.y, q.z, q.forward, q.sideways, q.turn };
        }
    }
    p.placed = true;
    return p;
}

void Content::setPoseOf (Sel s, const tympanis::Pose& p)
{
    const int editPedal = s.kind == SelKind::pedal ? s.index : -1;
    const int kitShownCymbal = s.kind == SelKind::cymbal ? s.index : -1;
    const int drum = s.index;
    if (editPedal >= 0)
    {
        auto q = p;
        q.z = q.forward = q.sideways = 0;   // on the floor
        processor.setHatPedalPose (editPedal, q);
    }
    else if (kitShownCymbal >= 0)
        processor.setKitCymbalPose (kitShownCymbal, p);
    else
        processor.setDrumPose (drum, p);
}

void Content::editDragStart()
{
    dragStartPose = selectedPose();
    dragStarts.clear();
    for (const auto& s : extraSel)
        dragStarts.push_back (poseOf (s));
}

// A drag (or a value typed) since editDragStart: the same move, height and tilts to every one selected; a
// turn swings the group about its middle (Kris, 2026-12-10), each turning with it. Half inches, degrees.
void Content::editDrag (double dx, double dy, double dz, double dTurn, double dForward, double dSideways)
{
    std::vector<Sel> sels { leadSel() };
    std::vector<tympanis::Pose> starts { dragStartPose };
    for (size_t i = 0; i < extraSel.size() && i < dragStarts.size(); ++i)
    {
        sels.push_back (extraSel[i]);
        starts.push_back (dragStarts[i]);
    }
    double cx = 0, cy = 0;
    for (const auto& p : starts)
    {
        cx += p.x / (double) starts.size();
        cy += p.y / (double) starts.size();
    }
    const double t = dTurn * juce::MathConstants<double>::pi / 180;
    const auto half = [] (double v) { return std::round (v * 2.0) / 2.0; };
    // the kit area (KitMap.h; Kris, 2026-12-14): a move stops where the first of the selection meets its edge, so
    // a group keeps its shape (the processor keeps any one pose inside it too); each axis on its own, so a drag
    // along an edge still slides
    if (! std::isfinite (dx) || ! std::isfinite (dy) || ! std::isfinite (dz))
        return;
    {
        const auto fits = [&] (double ax, double ay, double az) {
            for (size_t i = 0; i < sels.size(); ++i)
            {
                const bool cym = sels[i].kind == SelKind::cymbal;
                auto q = starts[i];
                if (! (inKitArea (q, cym).x == q.x && inKitArea (q, cym).y == q.y && inKitArea (q, cym).z == q.z))
                    continue;   // one already outside (never kept so): no edge for the others to stop at
                q.x += ax;
                q.y += ay;
                q.z += az;
                const auto c = inKitArea (q, cym);
                if (std::abs (c.x - q.x) > 1e-9 || std::abs (c.y - q.y) > 1e-9 || std::abs (c.z - q.z) > 1e-9)
                    return false;
            }
            return true;
        };
        const auto limit = [] (double want, auto&& ok) {
            if (want == 0 || ok (want))
                return want;
            double lo = 0, hi = 1;
            for (int it = 0; it < 30; ++it)
                (ok (want * (lo + hi) / 2) ? lo : hi) = (lo + hi) / 2;
            return want * lo;
        };
        dx = limit (dx, [&] (double v) { return fits (v, 0, 0); });
        dz = limit (dz, [&] (double v) { return fits (dx, 0, v); });
        dy = limit (dy, [&] (double v) { return fits (dx, v, dz); });
    }
    for (size_t i = 0; i < sels.size(); ++i)
    {
        auto p = starts[i];
        if (sels.size() > 1 && dTurn != 0)
        {
            const double x = p.x - cx, y = p.y - cy;
            p.x = cx + x * std::cos (t) - y * std::sin (t);
            p.y = cy + x * std::sin (t) + y * std::cos (t);
        }
        p.x = half (p.x + dx);
        p.y = half (p.y + dy);
        p.z = half (p.z + dz);
        p.forward = juce::jlimit (-180.0, 180.0, std::round (p.forward + dForward));
        p.sideways = juce::jlimit (-180.0, 180.0, std::round (p.sideways + dSideways));
        p.turn = std::round (p.turn + dTurn);
        while (p.turn > 180) p.turn -= 360;
        while (p.turn < -180) p.turn += 360;
        setPoseOf (sels[i], p);
    }
}

// DRAWN SIZE (Kris, 2026-12-14: a piece drawn larger or smaller than its true size, to make up for the KIT
// camera's perspective): the size for every one selected, the drawing only.
void Content::editSetSize (double size)
{
    std::vector<Sel> sels { leadSel() };
    sels.insert (sels.end(), extraSel.begin(), extraSel.end());
    for (const auto& s : sels)
    {
        if (s.kind == SelKind::pedal)
            continue;
        auto p = poseOf (s);
        p.size = size;
        setPoseOf (s, p);
    }
}

// A click on a drum, cymbal or the hi-hat pedal in the edit mode: alone, it is the selection; with SHIFT
// (mockup KB_F, approved 2026-12-10) it joins the selection, or leaves it if it was in it. The handles go
// on the last one clicked.
void Content::editClick (Sel s)
{
    const bool shift = juce::ModifierKeys::currentModifiers.isShiftDown() || shiftForTest;
    const auto same = [] (Sel a, Sel b) { return a.kind == b.kind && a.index == b.index; };
    const auto lead = [this] (Sel x) {
        if (x.kind == SelKind::drum) selectDrum (x.index);
        else if (x.kind == SelKind::cymbal) showKitCymbal (x.index, true);
        else selectHatPedal (x.index);
    };
    const bool member = same (s, leadSel()) || std::any_of (extraSel.begin(), extraSel.end(), [&] (Sel x) { return same (x, s); });
    if (! editing || ! shift)
    {
        if (member && ! extraSel.empty())
            return;   // a click (or the start of a drag) on one of the group: the group stays
        extraSel.clear();
        lead (s);
    }
    else if (same (s, leadSel()))
    {
        if (extraSel.empty())
            return;   // the only one: stays selected
        const Sel next = extraSel.back();
        extraSel.pop_back();
        lead (next);
    }
    else if (auto it = std::find_if (extraSel.begin(), extraSel.end(), [&] (Sel x) { return same (x, s); }); it != extraSel.end())
        extraSel.erase (it);
    else
    {
        extraSel.push_back (leadSel());
        lead (s);
    }
    refreshEdit();
    repaint (0, 480, 360, 80);
    if (editing && isShowing())
        grabKeyboardFocus();   // for COMMAND-A and ESC
}

// COMMAND-A (CTRL-A on Windows) in the edit mode: everything in the kit selected, every drum, every cymbal
// drawn and the hi-hat pedals, so the whole kit moves as one (Kris, 2026-12-11: the whole kit left or right
// on the floor: drag it, or LEFT / RIGHT); ESC: back to the one the handles are on.
void Content::selectAll()
{
    const Sel lead = leadSel();
    const auto same = [] (Sel a, Sel b) { return a.kind == b.kind && a.index == b.index; };
    extraSel.clear();
    const auto add = [&] (Sel s) {
        if (! same (s, lead) && targetOf (s).valid)
            extraSel.push_back (s);
    };
    for (int d = 0; d < kMaxDrums; ++d)
        if (processor.drumActive (d))
            add ({ SelKind::drum, d });
    for (int k = 0; k < kNumKitCymbals; ++k)
    {
        add ({ SelKind::cymbal, k });
        if (const int pr = processor.isKitCymbalOn (k) ? processor.getKitCymbalPreset (k) : -1; pr >= 0 && cymbalis::kPresets[(size_t) pr].pedal)
            add ({ SelKind::pedal, k });
    }
    refreshEdit();
    repaint (0, 480, 360, 80);
}

bool Content::keyPressed (const juce::KeyPress& key)
{
    if (! editing || page != kitPage)
        return false;
    if (key == juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0))
    {
        selectAll();
        return true;
    }
    if (key == juce::KeyPress::escapeKey && ! extraSel.empty())
    {
        extraSel.clear();
        refreshEdit();
        repaint (0, 480, 360, 80);
        return true;
    }
    return false;
}

EditTarget Content::targetOf (Sel s) const
{
    EditTarget t;
    if (s.kind == SelKind::pedal)
    {
        wire::HiHatPedalPlace hp;
        if (wire::kitCymbalPedal (s.index, hp))
            t = { true, false, { hp.x, hp.y, 0.5 }, { 0, 0, 1 }, 7.0, true };
    }
    else if (s.kind == SelKind::cymbal)
    {
        const int pr = processor.getKitCymbalPreset (s.index);
        if (const int i = wire::positionOfKitCymbal (s.index); i >= 0 && pr >= 0 && processor.isKitCymbalOn (s.index) && cymbalis::kPresets[(size_t) pr].shape != nullptr)
        {
            const auto& q = wire::cymbalPositions()[(size_t) i];
            t = { true, true, q.centre, wire::positionAxis (q), wire::cymbalRadius (*cymbalis::kPresets[(size_t) pr].shape) };
        }
    }
    else if (const int k = wire::kitItemForDrum (s.index); k >= 0 && processor.drumActive (s.index))
    {
        const auto& sp = wire::kitLayout()[(size_t) k].spec;
        t = { true, false, sp.C, sp.axis, std::max (sp.r, sp.headR) };
    }
    return t;
}

// A selection's place as BEHIND draws it (its DRAWN SIZE: Kris, 2026-12-14): a cymbal's ring that much smaller or
// larger round its centre; a drum's round its head as drawn (scaled about its head's centre, a bass drum or floor
// tom about the floor under it, as WireView::itemCamera draws it). The ABOVE plan keeps the true place and size.
EditTarget Content::drawnOf (Sel s, EditTarget t) const
{
    if (! t.valid || s.kind == SelKind::pedal)
        return t;
    if (s.kind == SelKind::cymbal)
    {
        if (const int i = wire::positionOfKitCymbal (s.index); i >= 0)
            t.r *= wire::cymbalPositions()[(size_t) i].drawScale;
        return t;
    }
    if (const int k = wire::kitItemForDrum (s.index); k >= 0)
    {
        const auto& item = wire::kitLayout()[(size_t) k];
        const auto& C = item.spec.C;
        const bool floor = item.spec.kind == wire::Kind::kick || item.spec.kind == wire::Kind::floor;
        const wire::V3 about = floor ? wire::V3 { C.x, C.y, 0 } : C;
        t.C = about + item.drawScale * (t.C - about);
        t.r *= item.drawScale;
    }
    return t;
}

// The panel's values, the selection's box, the handles and the plan, as the kit is now.
void Content::refreshEdit()
{
    if (! editing)
        return;
    const auto p = selectedPose();
    const double v[] { p.x, p.y, p.z, p.forward, p.sideways, p.turn, p.size * 100.0 };
    for (size_t i = 0; i < poseBoxes.size(); ++i)
        poseBoxes[i]->setValue (v[i]);
    EditTarget t;
    wire::HiHatPedalPlace hp;
    if (editPedal >= 0 && ! wire::kitCymbalPedal (editPedal, hp))
        editPedal = -1;   // its hats gone
    for (size_t i : { 2, 3, 4, 6 })   // the pedal: on the floor, place and turn only, its true size
        poseBoxes[i]->setVisible (editing && page == kitPage && editPedal < 0);
    if (editPedal >= 0)
    {
        editSelBox->setText ("HI-HAT PEDAL");
        t = { true, false, { hp.x, hp.y, 0.5 }, { 0, 0, 1 }, 7.0, true };
    }
    else if (kitShownCymbal >= 0)
    {
        const int pr = processor.getKitCymbalPreset (kitShownCymbal);
        editSelBox->setText (pr >= 0 ? juce::String (cymbalis::kPresets[(size_t) pr].name) : juce::String ("NO CYMBAL"));
        if (const int i = wire::positionOfKitCymbal (kitShownCymbal); i >= 0 && pr >= 0 && cymbalis::kPresets[(size_t) pr].shape != nullptr)
        {
            const auto& q = wire::cymbalPositions()[(size_t) i];
            t = { true, true, q.centre, wire::positionAxis (q), wire::cymbalRadius (*cymbalis::kPresets[(size_t) pr].shape) };
        }
    }
    else
    {
        editSelBox->setText (drumTitle (processor, drum));
        if (const int k = wire::kitItemForDrum (drum); k >= 0)
        {
            const auto& s = wire::kitLayout()[(size_t) k].spec;
            t = { true, false, s.C, s.axis, std::max (s.r, s.headR) };
        }
    }
    // the others selected (SHIFT): ringed, without handles; gone from the kit: out of the selection
    std::vector<EditTarget> others;
    for (size_t i = extraSel.size(); i-- > 0;)
    {
        const auto ot = targetOf (extraSel[i]);
        if (! ot.valid)
            extraSel.erase (extraSel.begin() + (long) i);
    }
    std::vector<EditTarget> drawnOthers;
    for (const auto& s : extraSel)
    {
        others.push_back (targetOf (s));
        drawnOthers.push_back (drawnOf (s, others.back()));
    }
    if (! extraSel.empty())
        editSelBox->setText (juce::String ((int) extraSel.size() + 1) + " SELECTED");
    // BEHIND rings what it draws (DRAWN SIZE); ABOVE, the plan, the true place and size
    static_cast<KitHandles&> (*handles).setOthers (drawnOthers);
    static_cast<KitPlanView&> (*planView).setOthers (others);
    static_cast<KitHandles&> (*handles).setTarget (drawnOf (leadSel(), t));
    static_cast<KitPlanView&> (*planView).setTarget (t, kitShownCymbal >= 0, editPedal >= 0 ? 1000 + editPedal : kitShownCymbal >= 0 ? kitShownCymbal : drum);
    // the remote hats' cable's handles: while its hats or its pedal are selected alone (the drawn hardware on)
    int cableK = -1;
    if (extraSel.empty() && wire::hardwareStyle() >= 70)
    {
        const int k = editPedal >= 0 ? editPedal : kitShownCymbal;
        wire::HiHatPedalPlace php;
        const int pr = k >= 0 ? processor.getKitCymbalPreset (k) : -1;
        if (k >= 0 && wire::kitCymbalPedal (k, php) && processor.isKitCymbalOn (k) && pr >= 0 && cymbalis::kPresets[(size_t) pr].pedal)
            cableK = k;
    }
    static_cast<KitHandles&> (*handles).setCable (cableK);
    static_cast<KitPlanView&> (*planView).setCable (cableK);
    const juce::String counts = "DRUMS " + juce::String (processor.drumCount()) + " / " + juce::String (kMaxDrums) + "  " + kDot + "  CYMBALS "
                                + juce::String (kitCymbalsShown()) + " / " + juce::String (kNumKitCymbals);
    if (counts != shownCounts)
    {
        shownCounts = counts;
        repaint (0, 430, 360, 24);
    }
}

void Content::paintEditPanel (juce::Graphics& g)
{
    drawAt (g, assets.font (11.5f, 2.6f), shownCounts, (float) kEditSel.getCentreX(), 437.0f, palette::secondary, Anchor::centre);
    drawAt (g, assets.font (kRowSize, 3.0f), "SELECTED", (float) kEditSel.getCentreX(), 473.0f, palette::secondary, Anchor::centre);
    for (int i = 0; i < 7; ++i)
    {
        if (editPedal >= 0 && i >= 2 && i != 5)
            continue;   // the pedal: on the floor, place and turn only
        const juce::String label = i == 2 && kitShownCymbal >= 0 ? juce::String ("HEIGHT") : juce::String (kPoseLabels[i]);
        drawAt (g, assets.font (11.5f, 2.6f), label, 36.0f, (float) (kPoseRowTop + i * kPoseRowStep + 9), palette::secondary);
    }
}

void Content::openFinishMenu()
{
    auto panel = std::make_unique<FinishPanel> (assets, finish);
    panel->onChoose = [this] (int f) {
        closePopup();
        setFinish (f);
    };
    const int w = panel->getWidth(), h = panel->getHeight();
    finishButton->setLit (true);
    showPopup (std::move (panel), { 330, kEditFinish.getY(), w, h }, [this] { finishButton->setLit (false); });
}

void Content::openAddMenu()
{
    int freeCymbal = 0;
    for (int k = 0; k < kNumKitCymbals; ++k)
        freeCymbal += ! (processor.isKitCymbalOn (k) && processor.getKitCymbalPreset (k) >= 0 && wire::positionOfKitCymbal (k) >= 0) ? 1 : 0;
    auto panel = std::make_unique<AddPanel> (assets, processor.drumCount() >= kMaxDrums, freeCymbal == 0, kEditAdd.getY());
    panel->onChoose = [this] (int id) {
        closePopup();
        if (id >= 1000)
            addCymbal (id - 1000);
        else
            addDrumEntry (id);
    };
    const int w = panel->getWidth(), h = panel->getHeight();
    addButton->setLit (true);
    showPopup (std::move (panel), { 330, kEditAdd.getY(), w, h }, [this] { addButton->setLit (false); });
}

// A drum of an entry added, selected, placed in front of the kit if its key has no place in the default kit.
void Content::addDrumEntry (int id)
{
    const auto& e = addEntries()[(size_t) id];
    const int d = processor.addDrum (juce::String (e.type));
    if (d < 0)
        return;
    kitChanged();
    selectDrum (d);
    refreshEdit();
}

// A cymbal added: an off kit cymbal that kept the preset (the default kit's 20" PAPER-THIN, 22" SWISH and 22" RAVEN,
// or one deleted: its notes come back with it), else the first free kit cymbal, on, playing it; placed over the kit.
// A kit cymbal playing the preset (as addCymbal finds one) at a pose; its index, or -1.
int Content::addCymbalAt (int preset, const tympanis::Pose& p)
{
    if (preset < 0)
        return -1;
    int k = -1;
    for (int c = 0; c < kNumKitCymbals && k < 0; ++c)
        if (! processor.isKitCymbalOn (c) && processor.getKitCymbalPreset (c) == preset)
            k = c;
    for (int c = 0; c < kNumKitCymbals && k < 0; ++c)
        if (! processor.isKitCymbalOn (c) || processor.getKitCymbalPreset (c) < 0)
            k = c;
    if (k < 0)
        return -1;
    processor.setKitCymbalPreset (k, preset);
    processor.setKitCymbalOn (k, true);
    processor.setKitCymbalPose (k, p);
    return k;
}

void Content::addCymbal (int preset)
{
    int k = -1;
    for (int c = 0; c < kNumKitCymbals && k < 0; ++c)
        if (! processor.isKitCymbalOn (c) && processor.getKitCymbalPreset (c) == preset)
            k = c;
    for (int c = 0; c < kNumKitCymbals && k < 0; ++c)
        if (! processor.isKitCymbalOn (c) || processor.getKitCymbalPreset (c) < 0)
            k = c;
    if (k < 0)
        return;
    processor.setKitCymbalPreset (k, preset);
    processor.setKitCymbalOn (k, true);
    tympanis::Pose p;
    p.placed = true;
    p.x = -10.0 + 8.0 * (kitCymbalsShown() % 5);
    p.y = 4;
    p.z = 58;
    p.forward = 20;
    processor.setKitCymbalPose (k, p);
    kitChanged();
    showKitCymbal (k, true);
    refreshEdit();
}

void Content::openEditSelMenu()
{
    if (editPedal >= 0 || ! extraSel.empty())
        return;   // the pedal, or several: no list
    std::vector<GroupedList::Group> groups;
    int current = -1;
    if (kitShownCymbal >= 0)
    {
        groups = cymbalListGroups (-1);
        current = processor.getKitCymbalPreset (kitShownCymbal);
        // MULTI (Kris, 2026-12-13): a stack takes a ride's or a crash's place, never the hats'; a china or a splash
        // likewise (Kris, 2026-12-16)
        for (size_t t = 0; t < groups.size(); ++t)
            groups[t].on = cymbalCanReplace (cymbalType (current), (CymbalType) t);
    }
    else
    {
        current = entryOf (processor, drum);
        if (current < 0)
            return;
        groups = kindGroups (current);
    }
    const auto chosen = [this] (int id) {
        closePopup();
        if (kitShownCymbal >= 0)
        {
            processor.setKitCymbalPreset (kitShownCymbal, id);
            kitView->setKitCymbals ({});
        }
        else
            replaceWithEntry (id);
        refreshEdit();
    };
    auto items = std::make_unique<GroupedList> (assets, groups, current, kEditSel.getWidth());
    items->onChoose = chosen;
    auto popup = scrollList (std::move (items), kEditSel.getBottom() + 2);   // scrolls past kListBottom (2026-12-16)
    const int w = popup->getWidth(), h = popup->getHeight();
    editSelBox->setOpen (true);
    showPopup (std::move (popup), { kEditSel.getX(), kEditSel.getBottom() + 2, w, h }, [this] { editSelBox->setOpen (false); });
}

// The selected drum as another entry of its list: its type (its place, MIDI and name kept; a bass drum's
// Size switch as it was, its TUNING page's).
void Content::replaceWithEntry (int id)
{
    const auto& e = addEntries()[(size_t) id];
    const auto now = std::string (typeKey (processor.drumInfo (drum)));
    if (e.type != now)
        processor.replaceDrum (drum, juce::String (e.type));
    kitChanged();
}

void Content::editDelete()
{
    if (! extraSel.empty())
    {
        // every one selected: drums out of the kit (never the last), cymbals off; a pedal stays with its hats
        auto all = extraSel;
        all.push_back (leadSel());
        extraSel.clear();
        for (const auto& s : all)
            if (s.kind == SelKind::drum && processor.drumCount() > 1)
                processor.removeDrum (s.index);
            else if (s.kind == SelKind::cymbal)
            {
                processor.setKitCymbalOn (s.index, false);
                processor.setKitCymbalPose (s.index, {});
            }
        kitView->setCymbal (-1, false);
        setKitShown (-1);
        editPedal = -1;
        kitChanged();
        refreshEdit();
        return;
    }
    if (editPedal >= 0)
        return;   // the pedal goes with its hats
    if (kitShownCymbal >= 0)
    {
        const int k = kitShownCymbal;
        processor.setKitCymbalOn (k, false);
        processor.setKitCymbalPose (k, {});
        kitView->setCymbal (-1, false);
        setKitShown (-1);
        kitChanged();
    }
    else if (processor.drumCount() > 1)
    {
        processor.removeDrum (drum);
        kitChanged();
    }
    refreshEdit();
}

void Content::editDuplicate()
{
    if (! extraSel.empty())
    {
        // every one selected, copied 18" to the right as a group; the copies become the selection
        auto all = extraSel;
        all.insert (all.begin(), leadSel());
        std::vector<Sel> made;
        for (const auto& s : all)
        {
            auto p = poseOf (s);
            p.x += 18;
            if (s.kind == SelKind::drum)
            {
                if (const int n = processor.duplicateDrum (s.index); n >= 0)
                {
                    processor.setDrumPose (n, p);
                    made.push_back ({ SelKind::drum, n });
                }
            }
            else if (s.kind == SelKind::cymbal)
                if (const int k = addCymbalAt (processor.getKitCymbalPreset (s.index), p); k >= 0)
                    made.push_back ({ SelKind::cymbal, k });
        }
        kitChanged();
        extraSel.clear();
        if (! made.empty())
        {
            const Sel last = made.back();
            made.pop_back();
            if (last.kind == SelKind::drum) selectDrum (last.index); else showKitCymbal (last.index, true);
            extraSel = made;
        }
        refreshEdit();
        return;
    }
    if (editPedal >= 0)
        return;
    if (kitShownCymbal >= 0)
    {
        if (const int pr = processor.getKitCymbalPreset (kitShownCymbal); pr >= 0)
            addCymbal (pr);
        return;
    }
    const auto from = selectedPose();
    const int n = processor.duplicateDrum (drum);
    if (n < 0)
        return;
    auto p = from;
    p.x += 2.0 * std::max (6.0, wire::drumLook (drum).diameter / 2) + 2.0;   // beside it, to the right
    processor.setDrumPose (n, p);
    kitChanged();
    selectDrum (n);
    refreshEdit();
}

void Content::saveKit()
{
    chooser = std::make_unique<juce::FileChooser> ("Save the kit", lastMapFolder().getChildFile ("My kit.modaliskit"), "*.modaliskit");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc) {
                              auto f = fc.getResult();
                              if (f == juce::File())
                                  return;
                              if (! f.hasFileExtension ("modaliskit"))
                                  f = f.withFileExtension ("modaliskit");
                              if (! processor.saveKitFile (f))
                                  juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Modalis", "Could not save the kit:\n" + f.getFullPathName());
                          });
}

void Content::loadKit()
{
    chooser = std::make_unique<juce::FileChooser> ("Load a kit", lastMapFolder(), "*.modaliskit");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc) {
        const auto f = fc.getResult();
        if (f == juce::File())
            return;
        if (! processor.loadKitFile (f))
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Modalis", "Not a Modalis kit:\n" + f.getFullPathName());
            return;
        }
        kitChanged();
        refresh();
        refreshEdit();
    });
}

} // namespace tympanis::ui

// =====================================================================================
TympanisEditor::TympanisEditor (TympanisProcessor& p) : AudioProcessorEditor (&p), processorRef (p)
{
    using namespace tympanis::ui;
    int w = p.editorSize().x;
    contentComponent = std::make_unique<Content> (p);
    addAndMakeVisible (*contentComponent);

    // resizable at a fixed 3:2, from 960 x 640 to 1536 x 1024 (as Cymbalis)
    setResizable (true, true);
    setResizeLimits (kEditorMinWidth, kEditorMinHeight, kDesignWidth, kDesignHeight);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) kDesignWidth / (double) kDesignHeight);
    setLookAndFeel (&resizerLookAndFeel);

    // The saved size, or 1104 x 736, smaller where the primary display leaves no room for a
    // host's window around it (editorOpeningWidth, as Cymbalis). It used to open as large as
    // the screen allowed (its height - 80), which ran past the bottom in hosts with their own
    // title and preset bars.
    if (w < kEditorMinWidth)
    {
        juce::Rectangle<int> area (0, 0, kDesignWidth, kDesignHeight);
        if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            area = d->userArea;
        w = editorOpeningWidth (area.getWidth(), area.getHeight(), kDesignWidth);
    }
    w = juce::jlimit (kEditorMinWidth, kDesignWidth, w);
    sizeIsSet = true;
    setSize (w, juce::roundToInt (w * (double) kDesignHeight / (double) kDesignWidth));
    startTimerHz (30);
}

TympanisEditor::~TympanisEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void TympanisEditor::paint (juce::Graphics& g)
{
    g.fillAll (tympanis::ui::palette::background);
}

void TympanisEditor::resized()
{
    using namespace tympanis::ui;
    const float scale = juce::jmin ((float) getWidth() / (float) kDesignWidth, (float) getHeight() / (float) kDesignHeight);
    contentComponent->setTransform (juce::AffineTransform::scale (scale).translated (((float) getWidth() - scale * (float) kDesignWidth) * 0.5f,
                                                                                     ((float) getHeight() - scale * (float) kDesignHeight) * 0.5f));
    contentComponent->setBounds (0, 0, kDesignWidth, kDesignHeight);
    if (sizeIsSet)
        processorRef.setEditorSize (getWidth(), getHeight());
}

void TympanisEditor::timerCallback()
{
    contentComponent->refresh();
}

void TympanisEditor::ResizerLookAndFeel::drawCornerResizer (juce::Graphics& g, int w, int h, bool isMouseOver, bool isMouseDragging)
{
    using namespace tympanis::ui;
    g.setColour (isMouseDragging ? palette::openOutline : (isMouseOver ? palette::bronze : palette::boxOutline));
    const float s = (float) juce::jmin (w, h);
    for (float i = 0.3f; i < 1.0f; i += 0.3f)
        g.drawLine ((float) w - s * i, (float) h, (float) w, (float) h - s * i, 1.0f);
}
