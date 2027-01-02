// modalis_snapshot — renders the editor's pages to PNG files (docs/UI.md).
//
//   modalis_snapshot OUT_DIR [kit-cymbals]
//
// kit-cymbals: only the KIT page's cymbals (below). Writes, at 1536 x 1024 unless said:
//   drum-tom3.png           DRUM page, Tom 3 at rest
//   drum-tom3-960.png       the same at the smallest size, 960 x 640
//   drum-snare-hit.png      DRUM page, the Snare 50 ms after a full-velocity head hit
//   drum-<key>.png          DRUM page, every other drum at rest
//   kit-tom3.png            KIT page, Tom 3 selected (the gong drum on the right)
//   kit-snare1-hit.png      KIT page, Tom 3 selected, the Snare 50 ms after a hit
//   kit-pedals.png          KIT page at rest: the bass drum pedals
//   kit-kick-hits.png       KIT page: Kick 1's pedal at its hit, Kick 2's 60 ms after its hit
//   kit-kick1-beater.png, kit-kick1-beater-low.png, drum-kick1-beater.png, drum-kick1-beater-low.png:
//                           Kick 1 hit, its beater at the default height and lowered 2" (Beater Height)
//   kit-kick1-played.png    KIT page: Kick 1 played (selected, not highlighted, its head lit)
//   kit-kick1-clicked.png   KIT page: then Kick 1 clicked (highlighted)
//   kit-octo3-hit.png       KIT page: then Octoban 3 clicked (highlighted), 50 ms after a hit
//   tuning-tom3.png         TUNING page, Tom 3
//   tuning-kick1.png        TUNING page, Kick 1 (no Strike Position)
//   tuning-snare1.png       TUNING page, the Snare: its SNARES switch on (Size greyed out)
//   tuning-snare1-off.png   the same with the switch off (the throw-off's lever down)
//   tuning-snare4.png       TUNING page, the Popcorn Snare
//   tuning-gong.png         TUNING page, the gong drum (no SIZE, no HEADS)
//   tuning-snare1-wood.png, drum-snare1-wood.png, kit-snare1-wood.png: the Snare's HOOPS on WOOD
//   kit-calftone.png, tuning-kick1-calftone.png, drum-kick1-calftone.png, drum-tom3-calftone.png,
//   tuning-snare1-calftone.png: HEADS at CALFTONE on the toms, kicks and Snare (the Popcorn Snare,
//                           gong drum and octobans Standard), the kicks' BEATER at FELT
//   drum-snare1-velmap.png  DRUM page, the Snare's VELOCITY MAP window open: an example map (soft hits near
//                           the edge, lifted; the centre by 88; rim shots from 112), a strength point selected
//   drum-snare1-velmap-hits.png  the same, hits lit on its graphs (87 just played, 64, 40, a 118 rim shot fading)
//   drum-snare1-velmap-played.png  the same, three notes (30, 96, 121: a rim shot) played through the processor
//   drum-kick1-18.png, tuning-kick1-18.png, kit-kicks-18.png: the bass drums' SIZE at 18" (drawn 18 x 18, 8 lugs a
//                           side, raised 2": its centre as the 22"'s); kit-kick2-18.png: Kick 2 alone at 18"
//   tuning-floortom1-8.png, kit-floortom1-8.png: Floor Tom 1 at its shallowest, 8"
//   drum-tom3-velmap.png    the same, Tom 3's standard map (today's behaviour), VELOCITY MAP  < lit
//   drum-kick1-velmap.png   the same, Kick 1: HIT STRENGTH only (no Strike Position, no rim shot)
//   and drives Tom 3's VELOCITY MAP window with the mouse (adding, dragging, removing points, the
//   rim-shot handle, RESET, the X), and the DRUM page's TUNING  > and VELOCITY MAP  >, printing ok / FAIL
//   settings-end.png        SETTINGS scrolled to the end (the MIDI MAP's last rows)
//   settings-scroll-mid.png SETTINGS scrolled part way: the MIDI MAP cut cleanly under the header
//   kit-toms-shallow.png    KIT page, Toms 1-4 at their shallowest (Size -4"): lower on the kicks
//   drum-tom1-shallow.png   DRUM page, Tom 1 at 6" deep
//   tuning-tom1-shallow.png TUNING page, the same
//   drum-snare-hit-2x.png   the DRUM page's hit at twice the pixels (a Retina display)
//   settings.png            SETTINGS page, British Racing Green chosen, the MIDI MAP (General MIDI)
//   settings-midimap-note.png    the MIDI MAP with the Snare rim shot's note menu open
//   settings-midimap-preset.png  the MIDI MAP's PRESET list open
//   drum-snare1-channel2.png, settings-own-channel.png: the Snare on its own MIDI channel 2
//   settings-natural.png    the same, Antique Maple chosen
//   settings-fade.png, drum-tom3-fade.png, kit-fade.png, drum-kick1-fade.png: Brown Fade
//   settings-violet.png, drum-tom3-violet.png, kit-violet.png, drum-kick1-violet.png: Violet Shade
//   drum-tom3-natural.png, kit-natural.png, tuning-tom3-natural.png, drum-kick1-natural.png:
//                           the pages in Antique Maple
//   cymbal-<preset>.png     the CYMBAL tab on each kit cymbal of the default kit (its preset's id); the
//                           cymbal drawn still, without OpenGL (CymbalView::setOpenGLAllowed)
//   cymbal-nova_ride-list.png, cymbal-azcrash-list.png, cymbal-medium_thin_hihats_14-list.png: the CYMBAL box's list open
//   cymbal-960.png          the CYMBAL tab at 960 x 640
//   kit-cymbals.png, kit-cymbals-2x.png: the KIT page with its cymbals at rest (Tom 3 selected)
//   kit-nova-{bow,edge}-{0.12,0.45}-2x.png: the 20" NOVA struck at full velocity on its bow (TIP) and
//                           its edge (SHOULDER), 0.12 s and 0.45 s after, at 2x (it selected, by playing)
//   kit-hats-closed-2x.png, kit-hats-open-2x.png: the hats closed, then opened (the top cymbal and
//                           the pedal's toe up), at 2x; kit-hats-open-built-2x.png: drawn open from the start
//   kit-nova-clicked.png    the 20" NOVA clicked: highlighted, SELECTED shows it
//   kit-pos-<position>-<preset id>.png: each position with each preset of its type (docs/UI.md)
//   kit-lod-{960,1104}[-2x].png: the KIT page's cymbals at 960 x 640 and 1104 x 736, 1x and 2x (their
//                           level of detail); cymbal-lod-<preset id>-{960,1104,1536}[-2x].png: the CYMBAL
//                           tab on each kit cymbal drawn on the KIT page, at those sizes (Cymbalis's own)
// and prints how long the wireframes took to draw: the still drawing, and one moving frame.
//
//   modalis_snapshot OUT pedals: only the pedals close up (pedals-kick-*, pedals-hats-*: docs/UI.md, "Bass drum pedals").
//
// The plugin is built without JUCE's splash logo (JUCE_DISPLAY_SPLASH_SCREEN=0).
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "ui/FaceOn.h"
#include "CymbalView.h" // Cymbalis's (shared/cymbal_ui)
#include "CymbalSpec.h" // Cymbalis's (shared/cymbal)
#include "VelocityMapWindow.h" // Cymbalis's (shared/cymbal_ui): the cymbal map window's tabs

#include <algorithm>
#include <cstdio>
#include <tuple>
#include <vector>

namespace
{
int failures = 0;

void save (juce::AudioProcessorEditor& editor, const juce::File& file)
{
    const auto image = editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.0f);
    file.deleteFile();
    juce::FileOutputStream out (file);
    juce::PNGImageFormat png;
    if (! out.openedOk() || ! png.writeImageToStream (image, out))
    {
        std::fprintf (stderr, "cannot write %s\n", file.getFullPathName().toRawUTF8());
        ++failures;
        return;
    }
    std::printf ("%s (%d x %d)\n", file.getFileName().toRawUTF8(), image.getWidth(), image.getHeight());
}

void save2x (juce::AudioProcessorEditor& editor, const juce::File& file)
{
    const auto image = editor.createComponentSnapshot (editor.getLocalBounds(), true, 2.0f);
    file.deleteFile();
    juce::FileOutputStream out (file);
    juce::PNGImageFormat png;
    if (! out.openedOk() || ! png.writeImageToStream (image, out))
        ++failures;
    else
        std::printf ("%s (%d x %d)\n", file.getFileName().toRawUTF8(), image.getWidth(), image.getHeight());
}

int drumOf (const char* key)
{
    for (size_t d = 0; d < tympanis::kDrums.size(); ++d)
        if (juce::String (tympanis::kDrums[d].key) == key)
            return (int) d;
    return 0;
}

int rowOf (const char* id)
{
    for (size_t r = 0; r < tympanis::kRows.size(); ++r)
        if (juce::String (tympanis::kRows[r].id) == id)
            return (int) r;
    return 0;
}
} // namespace

#include <cstdlib>

int main (int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf (stderr, "usage: modalis_snapshot OUT_DIR\n");
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI gui;
    // not in a plugin bundle: the build's packed kit and presets (CMakeLists.txt; docs/BUILDS.md, "Packs in the bundle")
    TympanisProcessor::setPackFoldersForTools (MODALIS_TOOL_KIT_DIR, MODALIS_TOOL_PRESETS_DIR);
    cymbalis::ui::CymbalView::setOpenGLAllowed (false); // the CYMBAL tab's cymbal drawn still, without OpenGL
    // MODALIS_KIT_SS=n: the KIT page's cymbals drawn at n times the pixels (1: no antialiasing; 8: the
    // reference the drawing is judged against); unset: as the plugin draws them
    if (const char* ss = std::getenv ("MODALIS_KIT_SS"))
        tympanis::ui::WireView::setSupersampleForTest (std::atoi (ss));
    const juce::File dir = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]);
    dir.createDirectory();

    TympanisProcessor processor;
    if (! processor.isKitLoaded())
        std::fprintf (stderr, "warning: kit failed to load: %s\n", processor.getLoadError().toRawUTF8());

    using Content = tympanis::ui::Content;
    auto open = [&processor] (int page, int drum, int width = 1536) {
        processor.setEditorPage (page);
        processor.setSelectedDrum (drum);
        std::unique_ptr<TympanisEditor> e (dynamic_cast<TympanisEditor*> (processor.createEditor()));
        e->setSize (width, width * 2 / 3);
        return e;
    };
    auto timing = [] (const char* what, tympanis::ui::WireView* v) {
        std::printf ("  %s: still %.1f ms, moving frame %.1f ms\n", what, v->lastStillMs(), v->lastFrameMs());
    };

    // The heads' grid (HeadGrid.h): the drum heads on every page, heads-*.png
    if (argc > 2 && juce::String (argv[2]) == "heads")
    {
        bool failed = false;
        for (const char* key : { "tom3", "kick1", "octo1", "snare1" })
        {
            { auto e = open (Content::drumPage, drumOf (key)); save (*e, dir.getChildFile (juce::String ("heads-drum-") + key + ".png")); }
        }
        { auto e = open (Content::tuningPage, drumOf ("snare1")); save (*e, dir.getChildFile ("heads-tuning-snare1.png")); }
        { auto e = open (Content::tuningPage, drumOf ("tom3")); save (*e, dir.getChildFile ("tuning-tom3.png")); }
        // the LUGS page (docs/LUGS.md), Tom 3's 5 o'clock lug 2 turns down and its 11 o'clock 1 up
        {
            for (const auto& [id, v] : { std::pair<const char*, float> { "tom3_lug_top_3", -2.0f }, { "tom3_lug_top_6", 1.0f } })
                if (auto* prm = processor.parameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
            processor.solveLugsNow();
            auto e = open (Content::tuningPage, drumOf ("tom3"));
            {   // a click on LUGS  > reaches the button (not the LUG DETUNE row under it)
                const auto* hit = e->content().getComponentAt (juce::Point<int> (1450, 224));
                const bool ok = hit != nullptr && hit->getBounds() == juce::Rectangle<int> (1410, 212, 80, 25);
                std::cout << "LUGS button takes its click: " << (ok ? "yes" : "NO") << "\n";
                if (! ok) failed = true;
            }
            e->content().setLugsOpenForTest (true);
            {   // the open page takes the clicks on its drum, a lug's number, EVEN, the tabs and the X
                auto& c = e->content();
                const juce::Point<int> pts[] = { { 970, 528 }, { 970, 528 - 334 }, { 1390, 117 }, { 560, 160 }, { 1461, 117 } };
                for (const auto pt : pts)
                {
                    const auto* hit = c.getComponentAt (pt);
                    while (hit != nullptr && hit->getParentComponent() != &c)
                        hit = hit->getParentComponent();
                    const bool ok = hit != nullptr && hit->getBounds() == juce::Rectangle<int> (440, 100, 1060, 840);
                    std::cout << "LUGS page takes its click at " << pt.x << ", " << pt.y << ": " << (ok ? "yes" : "NO") << "\n";
                    if (! ok) failed = true;
                }
            }
            save (*e, dir.getChildFile ("heads-lugs-page.png"));
            save2x (*e, dir.getChildFile ("heads-lugs-page-2x.png"));
            e->content().setLugsOpenForTest (false);
            for (const char* id : { "tom3_lug_top_3", "tom3_lug_top_6" })
                if (auto* prm = processor.parameter (id)) prm->setValueNotifyingHost (prm->getDefaultValue());
            processor.solveLugsNow();
        }
        // Tom 3 straight on for the LUGS mockups (head radius 150 and 250), its light as alpha
        for (const int radius : { 150, 250 })
        {
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            const auto f = tympanis::ui::drawFaceOn (drumOf ("tom3"), (float) radius, 1.0f, false, false);
            std::printf ("  Tom 3 straight on, head radius %d: drawn in %.1f ms\n", radius, juce::Time::getMillisecondCounterHiRes() - t0);
            const auto name = "faceon-tom3-" + juce::String (radius) + ".png";
            juce::FileOutputStream os (dir.getChildFile (name));
            os.setPosition (0); os.truncate();
            juce::PNGImageFormat().writeImageToStream (f.image, os);
            std::printf ("%s at %.1f, %.1f (%.0f x %.0f) about the head's centre\n", name.toRawUTF8(), f.area.getX(), f.area.getY(), f.area.getWidth(), f.area.getHeight());
        }
        // STRIKE POSITION's two handles close together (Kris, 2026-12-25): Hit Variation's at 9 o'clock, a press on each takes it
        {
            auto set = [&processor] (const char* id, float v) { if (auto* prm = processor.parameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v)); };
            for (const auto& sv : { std::pair<float, float> { 0.3f, 0.1f }, std::pair<float, float> { 0.0f, 0.05f }, std::pair<float, float> { 0.6f, 0.6f } })
            {
                set ("tom3_strike_pos", sv.first); set ("tom3_hit_variation", sv.second);
                auto e = open (Content::drumPage, drumOf ("tom3"));
                const bool dotOk = e->content().headPressForTest (false) == 0;
                const bool handleOk = e->content().headPressForTest (true) == 1;
                std::cout << "STRIKE POSITION " << sv.first << ", HIT VARIATION " << sv.second << ": dot takes its press " << (dotOk ? "yes" : "NO")
                          << ", handle takes its press " << (handleOk ? "yes" : "NO") << "\n";
                if (! dotOk || ! handleOk) failed = true;
                save2x (*e, dir.getChildFile ("heads-strike-" + juce::String (juce::roundToInt (sv.first * 100)) + "-" + juce::String (juce::roundToInt (sv.second * 100)) + "-2x.png"));
            }
            set ("tom3_strike_pos", processor.parameter ("tom3_strike_pos")->convertFrom0to1 (processor.parameter ("tom3_strike_pos")->getDefaultValue()));
            set ("tom3_hit_variation", processor.parameter ("tom3_hit_variation")->convertFrom0to1 (processor.parameter ("tom3_hit_variation")->getDefaultValue()));
        }
        // the lugs' tint (mockup LUGTINT B): Tom 3 as the LUGS page's shot on the DRUM page, every tom at LUG DETUNE 1 on the KIT page
        {
            auto set = [&processor] (const char* id, float v) { if (auto* prm = processor.parameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v)); };
            set ("tom3_lug_top_3", -2.0f); set ("tom3_lug_top_6", 1.0f);
            { auto e = open (Content::drumPage, drumOf ("tom3")); save (*e, dir.getChildFile ("heads-lugtint-drum.png")); save2x (*e, dir.getChildFile ("heads-lugtint-drum-2x.png")); }
            { auto e = open (Content::tuningPage, drumOf ("tom3")); save (*e, dir.getChildFile ("heads-lugtint-tuning.png")); }
            set ("tom3_lug_top_3", 0.0f); set ("tom3_lug_top_6", 0.0f);
            for (const char* id : { "tom1_lug_detune", "tom2_lug_detune", "tom3_lug_detune", "tom4_lug_detune", "tom5_lug_detune", "tom6_lug_detune" }) set (id, 1.0f);
            { auto e = open (Content::kitPage, drumOf ("tom3")); save (*e, dir.getChildFile ("heads-lugtint-kit.png")); save2x (*e, dir.getChildFile ("heads-lugtint-kit-2x.png")); }
            for (const char* id : { "tom1_lug_detune", "tom2_lug_detune", "tom3_lug_detune", "tom4_lug_detune", "tom5_lug_detune", "tom6_lug_detune" }) set (id, 0.0f);
            processor.solveLugsNow();
        }
        { auto e = open (Content::kitPage, drumOf ("tom3")); save (*e, dir.getChildFile ("heads-kit-1536.png")); save2x (*e, dir.getChildFile ("heads-kit-1536-2x.png")); }
        { auto e = open (Content::kitPage, drumOf ("tom3"), 1104); save (*e, dir.getChildFile ("heads-kit-1104.png")); }
        const int d = processor.addDrum ("kick3");
        { auto e = open (Content::drumPage, d); save (*e, dir.getChildFile ("heads-drum-kick3.png")); }
        processor.removeDrum (d);
        return failed ? 1 : 0;
    }

    // The roto-toms (Kris, 2026-12-11, mockup RT_B): added to the kit, on the DRUM, TUNING, KIT and SETTINGS pages
    // The pedals close up (Kris, 2026-12-15: the bass drum pedal's direct drive and the hi-hat's remote cable pedal):
    // pedals-kick-<view>-{rest,hit}.png and pedals-hats-<view>-{closed,open}.png, the pedal alone, 800 x 800 (2x
    // antialiased), from the drummer's right front, its side, and its left front
    if (argc > 2 && juce::String (argv[2]) == "pedals")
    {
        namespace wire = tympanis::ui::wire;
        const auto write = [&dir] (const std::vector<wire::Segment>& segs, const char* name) {
            wire::Canvas c;
            c.reset (1600, 1600, 0, 0, 2.0f);
            c.draw (segs, false);
            juce::Image im (juce::Image::RGB, 800, 800, false);
            for (int y = 0; y < 800; ++y)
                for (int x = 0; x < 800; ++x)
                {
                    float v[3] = { 0, 0, 0 };
                    for (int k = 0; k < 4; ++k)
                    {
                        const float* q = c.pixel (2 * x + (k & 1), 2 * y + (k >> 1));
                        for (int ch = 0; ch < 3; ++ch)
                            v[ch] += 0.25f * q[ch];
                    }
                    const auto b = [] (float f) { return (juce::uint8) juce::jlimit (0, 255, (int) (17 + f)); };
                    im.setPixelAt (x, y, juce::Colour (b (v[0]), b (v[1]), b (v[2])));
                }
            const auto file = dir.getChildFile (name);
            file.deleteFile();
            juce::FileOutputStream out (file);
            juce::PNGImageFormat png;
            if (! out.openedOk() || ! png.writeImageToStream (im, out))
                ++failures;
            else
                std::printf ("%s\n", name);
        };
        struct View { const char* name; double elev, az; };
        const View views[] = { { "right", 18, 270 }, { "side", 4, 90 }, { "left", 18, 130 } };
        // the bass drum pedal: Kick 1's
        const auto& item = wire::kitLayout()[(size_t) wire::kitItemForDrum (drumOf ("kick1"))];
        const wire::V3 a = wire::normalised (item.spec.axis);
        const wire::V3 kb = wire::normalised (wire::V3 { a.x, a.y, 0 });
        const wire::V3 kO = wire::V3 { item.spec.C.x, item.spec.C.y, item.spec.C.z - item.spec.r - item.spec.riser } + 0.9 * kb;
        const double kAz = std::atan2 (kb.x, kb.y) * 180 / juce::MathConstants<double>::pi;
        for (const auto& v : views)
            for (double sw : { 0.0, 1.0 })
            {
                const auto cam = wire::Camera::orbit (kO + 7.0 * kb + wire::V3 { 0, 0, 6.5 }, v.elev, 60, 1000 * 60 / 29.0, 400, 400, kAz + v.az);
                wire::DrumDrawing d;
                d.x0 = d.y0 = 1e9f;
                d.x1 = d.y1 = -1e9f;
                wire::addKickPedal (d, item.spec, cam, 0.0, sw);
                write (d.segments, (juce::String ("pedals-kick-") + v.name + (sw > 0 ? "-hit.png" : "-rest.png")).toRawUTF8());
            }
        // the beater's head close up at rest, from three sides
        for (const auto& v : { View { "beater-front", 10, 300 }, View { "beater-side", 2, 90 }, View { "beater-back", 25, 200 } })
        {
            const auto cam = wire::Camera::orbit (kO + 7.6 * kb + wire::V3 { 0, 0, 13.9 }, v.elev, 60, 1000 * 60 / 5.0, 400, 400, kAz + v.az);
            wire::DrumDrawing d;
            d.x0 = d.y0 = 1e9f;
            d.x1 = d.y1 = -1e9f;
            wire::addKickPedal (d, item.spec, cam, 0.0, 0.0);
            write (d.segments, (juce::String ("pedals-kick-") + v.name + ".png").toRawUTF8());
        }
        // the hi-hat pedal where the default kit has it
        const auto& hats = wire::cymbalPositions()[0];
        const auto hp = wire::hiHatPedalPlace (hats);
        const double hd = hp.headingDeg * juce::MathConstants<double>::pi / 180;
        const wire::V3 hF { -std::sin (hd), std::cos (hd), 0 }, hO { hp.x, hp.y, 0 };
        const double hAz = std::atan2 (-hF.x, -hF.y) * 180 / juce::MathConstants<double>::pi;
        // its front close up (the pulley, guide wheel and linkage) from three sides, and the whole pedal
        const View hv[] = { { "right", 20, 250 }, { "side", 5, 90 }, { "left", 22, 130 }, { "whole", 16, 290 } };
        for (const auto& v : hv)
            for (double op : { 0.0, 1.0 })
            {
                const bool whole = std::string (v.name) == "whole";
                const auto cam = wire::Camera::orbit (whole ? hO - 7.5 * hF + wire::V3 { 0, 0, 2.5 } : hO - 0.3 * hF + wire::V3 { 0, 0, 2.0 }, v.elev, 60,
                                                      1000 * 60 / (whole ? 24.0 : 9.0), 400, 400, hAz + v.az);
                std::vector<wire::Segment> segs;
                float x0, y0, x1, y1;
                wire::drawHiHatPedal (hp, cam, op, 0.0, segs, x0, y0, x1, y1);
                write (segs, (juce::String ("pedals-hats-") + v.name + (op > 0 ? "-open.png" : "-closed.png")).toRawUTF8());
            }
        return failures == 0 ? 0 : 1;
    }

    // + ADD and SELECTED's lists (Kris, 2026-12-30): the bass drums as KICK 1 .. KICK 4 (no 18" entry), a roto-tom in
    // a snare's, rack tom's or floor tom's place, and a roto-tom's list with those back; then the Snare and Tom 1
    // replaced by roto-toms on the KIT page
    // The Cymbalis pin at 01a805a (2026-12-30): a kit cymbal's WIDTH inside PAN, the VELOCITY MAP's tabs (a bow row's own EDGE
    // SWELL, the hats' FOOT and SPLASH with their pedal values), the new presets on the CYMBAL tab and the KIT page; it
    // prints the default kit's level of detail
    if (argc > 2 && juce::String (argv[2]) == "pin")
    {
        const auto presetIndex = [] (const char* id) { return cymbalis::presetIndexOfId (id); };
        const auto tabs = [&] (int k, const char* name, int count) {
            processor.setSelectedKitCymbal (k);
            auto c = open (Content::cymbalPage, drumOf ("tom3"));
            c->content().refresh();
            save (*c, dir.getChildFile (juce::String ("pin-cymbal-") + name + ".png"));
            c->content().setCymbalMapOpen (true);
            for (int t = 0; t < count; ++t)
            {
                if (auto* w = c->content().cymbalMapWindowForTest()) w->choose (t);
                save (*c, dir.getChildFile (juce::String ("pin-cymbal-") + name + "-map-" + juce::String (t) + ".png"));
            }
            c->content().setCymbalMapOpen (false);
        };
        processor.setKitCymbalWidth (0, 1.6f);
        tabs (0, "nova-width160", 3);
        processor.setKitCymbalWidth (0, 1.0f);
        tabs (8, "medium-thin-hats", 8);
        processor.setKitCymbalPreset (0, presetIndex ("medium_turk_ride_21"));
        tabs (0, "medium-turk-ride", 0);
        processor.setKitCymbalPreset (8, presetIndex ("medium_turk_hihats_14"));
        tabs (8, "medium-turk-hats", 0);
        {
            auto e = open (Content::kitPage, drumOf ("tom3"));
            save2x (*e, dir.getChildFile ("pin-kit-turk-ride-turk-hats-2x.png"));
        }
        processor.setKitCymbalPreset (0, presetIndex ("nova_ride"));
        processor.setKitCymbalPreset (8, presetIndex ("medium_thin_hihats_14"));
        {
            auto e = open (Content::kitPage, drumOf ("tom3"));
            save2x (*e, dir.getChildFile ("pin-kit-default-2x.png"));
            // the hats half open and open (their clutch and rod over both cymbals)
            for (const float op : { 0.5f, 1.0f })
            {
                e->content().kitViewForTest().setCymbalOpening (8, op);
                e->content().kitViewForTest().renderNow (2.0f);
                save2x (*e, dir.getChildFile (juce::String ("pin-kit-hats-") + (op < 1.0f ? "half" : "open") + "-2x.png"));
            }
        }
        // the default kit's level of detail (docs/UI.md's table): each position's rings apart and the ring stride at
        // 960 x 640, 1104 x 736 and 1536 x 1024, at 1x and 2x
        namespace wire = tympanis::ui::wire;
        for (const auto& pos : wire::cymbalPositions())
        {
            const int pr = processor.getKitCymbalPreset (pos.kitCymbal);
            if (pr < 0)
                continue;
            wire::KitCymbalWire w (pos, pr, wire::kitCamera());
            std::printf ("  detail %-22s rings apart %.2f, every", cymbalis::kPresets[(size_t) pr].id, w.ringGap());
            for (const double px : { 960.0 / 1536.0, 1104.0 / 1536.0, 1.0, 2.0 * 960.0 / 1536.0, 2.0 * 1104.0 / 1536.0, 2.0 })
            {
                w.setDetail (px);
                std::printf (" %d", w.ringStride());
            }
            std::printf (" (spokes every");
            for (const double px : { 960.0 / 1536.0, 2.0 })
            {
                w.setDetail (px);
                std::printf (" %d", w.spokeStride());
            }
            std::printf (")\n");
        }
        return 0;
    }

    if (argc > 2 && juce::String (argv[2]) == "replace")
    {
        auto list = [&] (const char* name, int d, bool add) {
            auto e = open (Content::kitPage, d);
            e->content().setEditingForTest (true, false);
            if (add) e->content().openAddMenuForTest();
            else e->content().openEditSelMenuForTest();
            save (*e, dir.getChildFile (name));
        };
        list ("replace-add.png", drumOf ("kick1"), true);
        list ("replace-sel-kick1.png", drumOf ("kick1"), false);
        list ("replace-sel-kick2.png", drumOf ("kick2"), false);
        list ("replace-sel-snare.png", drumOf ("snare1"), false);
        list ("replace-sel-tom1.png", drumOf ("tom1"), false);
        list ("replace-sel-floor1.png", drumOf ("tom5"), false);
        const int sn = drumOf ("snare1"), t1 = drumOf ("tom1");
        processor.replaceDrum (sn, "roto12");
        processor.replaceDrum (t1, "roto8");
        list ("replace-sel-roto-in-tom1.png", t1, false);
        { auto e = open (Content::kitPage, t1); save (*e, dir.getChildFile ("replace-kit-rotos.png")); }
        return 0;
    }

    if (argc > 2 && juce::String (argv[2]) == "roto")
    {
        auto shot = [&] (const char* name, int page, int d) {
            auto e = open (page, d);
            save (*e, dir.getChildFile (name));
        };
        // the six sizes (the 6", 14" and 16" made from the 8"'s and 12"'s models, 2026-12-29), smallest on the left
        const int sizes[] { 6, 8, 10, 12, 14, 16 };
        int rs[6];
        for (int i = 0; i < 6; ++i) rs[i] = processor.addDrum ((juce::String ("roto") + juce::String (sizes[i])).toRawUTF8());
        const int r8 = rs[1], r10 = rs[2], r12 = rs[3];
        const double xs[] { -50, -40, -29, -16, -2, 14 };
        for (int i = 0; i < 6; ++i)
        {
            tympanis::Pose pose;
            pose.placed = true; pose.x = xs[i]; pose.y = -16 + 2.5 * i; pose.z = 37 - 1.6 * i; pose.forward = 12; pose.sideways = 0;
            processor.setDrumPose (rs[i], pose);
        }
        for (int i = 0; i < 6; ++i)
            shot ((juce::String ("roto-drum-") + juce::String (sizes[i]) + ".png").toRawUTF8(), Content::drumPage, rs[i]);
        shot ("roto-tuning-10.png", Content::tuningPage, r10);
        shot ("roto-kit.png", Content::kitPage, r10);
        {
            auto e = open (Content::drumPage, r10);   // the DRUM list with the three roto-toms in the kit
            e->content().openDrumMenuForTest();
            save (*e, dir.getChildFile ("roto-drum-list.png"));
        }
        {
            auto e = open (Content::kitPage, r10);
            e->content().setEditingForTest (true, false);
            e->content().openAddMenuForTest();
            save (*e, dir.getChildFile ("roto-edit-add.png"));
        }
        {   // the selected roto-tom's list: the six sizes (2026-12-29)
            auto e = open (Content::kitPage, r10);
            e->content().setEditingForTest (true, false);
            e->content().openEditSelMenuForTest();
            save (*e, dir.getChildFile ("roto-edit-sel.png"));
        }
        {
            auto e = open (Content::settingsPage, r10);
            e->content().setSettingsScrollForTest (10000);
            save (*e, dir.getChildFile ("roto-settings-bottom.png"));
        }
        // their LUGS pages (Kris, 2026-12-28: one head each): lug 2 two turns down and lug 4 one up
        for (int i = 0; i < 6; ++i)
        {
            const juce::String key (processor.drumInfo (rs[i]).key);
            for (const auto& [n, v] : { std::pair<int, float> { 2, -2.0f }, { 4, 1.0f } })
                if (auto* prm = processor.parameter (key + "_lug_top_" + juce::String (n))) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
            processor.solveLugsNow();
            auto e = open (Content::tuningPage, rs[i]);
            e->content().setLugsOpenForTest (true);
            save (*e, dir.getChildFile ("roto-lugs-" + juce::String (sizes[i]) + ".png"));
            e->content().setLugsOpenForTest (false);
        }
        shot ("roto-drum-10-lugs.png", Content::drumPage, r10);
        {   // the TUNING page on Tom 3, then the 8" roto-tom chosen: no SHELL RESONANCE row left over (Kris, 2026-12-28)
            auto e = open (Content::tuningPage, drumOf ("tom3"));
            e->content().selectDrumForTest (r8);
            save (*e, dir.getChildFile ("roto-tuning-8-after-tom3.png"));
        }
        return 0;
    }

    // The 15" x 14" rack tom (Kris, 2026-12-20): + ADD's list, added to the kit, its DRUM and TUNING pages
    if (argc > 2 && juce::String (argv[2]) == "tom15")
    {
        auto shot = [&] (const char* name, int page, int d, int w = 1536) {
            auto e = open (page, d, w);
            save (*e, dir.getChildFile (name));
        };
        {
            auto e = open (Content::kitPage, drumOf ("tom3"));
            e->content().setEditingForTest (true, false);
            e->content().openAddMenuForTest();
            save (*e, dir.getChildFile ("tom15-edit-add.png"));
        }
        const int t = processor.addDrum ("tom15");
        shot ("tom15-drum.png", Content::drumPage, t);
        shot ("tom15-tuning.png", Content::tuningPage, t);
        shot ("tom15-kit.png", Content::kitPage, t);
        {
            auto e = open (Content::kitPage, t);
            e->content().setEditingForTest (true, false);
            save (*e, dir.getChildFile ("tom15-kit-edit.png"));
        }
        return 0;
    }

    // WIDTH inside the PAN knob (Kris, 2026-12-27, mockup WIDTH_in_PAN E): Tom 3's DRUM page at 2x with its pan and width
    // set, the PAN knob's label as while WIDTH is dragged on the third
    if (argc > 2 && juce::String (argv[2]) == "width")
    {
        const int t3 = drumOf ("tom3");
        const auto set = [&] (const char* id, float v) {
            if (auto* p = processor.parameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v));
        };
        const struct { float pan, width; bool dragging; const char* name; } shots[] = {
            { 0.0f, 1.0f, false, "width-100-centre.png" }, { -0.3f, 0.6f, false, "width-60-L30.png" },
            { 0.5f, 1.6f, true, "width-160-R50-dragging.png" }, { 0.0f, 2.0f, false, "width-200-centre.png" },
            { 0.0f, 0.0f, false, "width-0-centre.png" } };
        for (const auto& s : shots)
        {
            set ("tom3_pan", s.pan);
            set ("tom3_width", s.width);
            auto e = open (Content::drumPage, t3, 3072);
            e->content().showWidthDragForTest (s.dragging);
            save (*e, dir.getChildFile (s.name));
        }
        return 0;
    }

    // The copper snare (Kris, 2026-12-12, mockup CU_C): added to the kit and in the main snare's place
    if (argc > 2 && juce::String (argv[2]) == "copper")
    {
        auto shot = [&] (const char* name, int page, int d, int w = 1536) {
            auto e = open (page, d, w);
            save (*e, dir.getChildFile (name));
        };
        const int cu = processor.addDrum ("snarecu");
        shot ("copper-drum.png", Content::drumPage, cu);
        shot ("copper-drum-big.png", Content::drumPage, cu, 3072);
        shot ("copper-tuning.png", Content::tuningPage, cu);
        {
            auto e = open (Content::kitPage, cu);
            e->content().setEditingForTest (true, false);
            e->content().openAddMenuForTest();
            save (*e, dir.getChildFile ("copper-edit-add.png"));
        }
        {
            auto e = open (Content::settingsPage, cu);
            e->content().setSettingsScrollForTest (10000);
            save (*e, dir.getChildFile ("copper-settings-bottom.png"));
        }
        processor.removeDrum (cu);
        processor.parameter ("snare1_hoops")->setValueNotifyingHost (1.0f);   // the Snare on wood hoops first
        processor.replaceDrum (drumOf ("snare1"), "snarecu");
        shot ("copper-tuning-in-snare-slot.png", Content::tuningPage, drumOf ("snare1"));
        shot ("copper-kit.png", Content::kitPage, drumOf ("snare1"));
        shot ("copper-kit-big.png", Content::kitPage, drumOf ("snare1"), 3072);
        return 0;
    }

    // DRAWN SIZE (Kris, 2026-12-14): the KIT page as is, then the hats at 80 % and both crashes at 85 %; the edit
    // panel with the hats selected; a floor tom at 85 % (it stays on the floor)
    if (argc > 2 && juce::String (argv[2]) == "drawn-size")
    {
        const auto shoot = [&] (const char* name, bool edit, int cym) {
            auto e = open (Content::kitPage, drumOf ("snare1"));
            if (edit) e->content().setEditingForTest (true, false);
            if (cym >= 0) e->content().showKitCymbal (cym, true);
            e->content().refresh();
            save (*e, dir.getChildFile (name));
        };
        shoot ("size-kit-before.png", false, -1);
        shoot ("size-edit-before.png", true, 8);
        const auto sized = [&] (int k, double sz) { auto p = processor.kitCymbalPose (k); auto e = open (Content::kitPage, drumOf ("snare1"));
            p = e->content().poseOfCymbalForTest (k); p.size = sz; processor.setKitCymbalPose (k, p); };
        sized (8, 0.80);
        sized (6, 0.85);
        sized (7, 0.85);
        shoot ("size-kit-after.png", false, -1);
        shoot ("size-edit-after.png", true, 8);
        {
            auto e = open (Content::kitPage, drumOf ("snare1"));
            auto p = e->content().poseOfDrumForTest (drumOf ("tom6"));
            p.size = 0.85;
            processor.setDrumPose (drumOf ("tom6"), p);
        }
        shoot ("size-kit-floor-tom.png", false, -1);
        {
            // hits on the scaled pieces: the 16" crash (85 %) and Floor Tom 2 (85 %), then the kick (true size), 0.1 s in
            auto e = open (Content::kitPage, drumOf ("snare1"));
            auto& v = e->content().kitViewForTest();
            v.strikeCymbal (6, 0.0f, 1.0f, false, false, 0.10, 0.5);
            v.strike (drumOf ("tom6"), 1.0f, 0.5, 0.10);
            v.strike (drumOf ("tom5"), 1.0f, 0.5, 0.10);
            save2x (*e, dir.getChildFile ("size-hits-2x.png"));
        }
        {
            // the edit mode's ring on Floor Tom 2 (85 %) and on the hats (80 %)
            auto e = open (Content::kitPage, drumOf ("tom6"));
            e->content().setEditingForTest (true, false);
            e->content().refresh();
            save (*e, dir.getChildFile ("size-edit-floor-tom.png"));
        }
        return 0;
    }

    // The MIDI MAP with the kit cymbals (Kris, 2026-12-14): the default kit scrolled to its cymbals, then
    // PRIMAL STACK in kit cymbal 1's place
    if (argc > 2 && juce::String (argv[2]) == "midi-map")
    {
        for (const int scroll : { 0, 420, 760 })
        {
            auto e = open (Content::settingsPage, drumOf ("tom3"));
            e->content().setSettingsScrollForTest (scroll);
            save (*e, dir.getChildFile ("midi-map-" + juce::String (scroll) + ".png"));
        }
        {
            // a kit cymbal's note menu (the 18" crash's EDGE) and the hats' pedal CC grid
            auto e = open (Content::settingsPage, drumOf ("tom3"));
            e->content().setSettingsScrollForTest (420);
            const auto cells = e->content().cymGridCellsForTest();
            for (size_t i = 0; i < cells.size(); ++i)
                if ((cells[i].first == 7 && cells[i].second == 2) || cells[i].second < 0)
                {
                    e->content().openCymGridMenuForTest (i);
                    save (*e, dir.getChildFile (cells[i].second < 0 ? "midi-map-pedal-menu.png" : "midi-map-note-menu.png"));
                    e->content().refresh();
                    auto f = open (Content::settingsPage, drumOf ("tom3"));
                    e = std::move (f);
                    e->content().setSettingsScrollForTest (420);
                }
        }
        processor.setKitCymbalChannel (3, 4); // the 22" SWISH on its own channel: named in MIDI MAP's note
        for (int k = 0; k < cymbalis::kNumPresets; ++k)
            if (juce::String (cymbalis::kPresets[(size_t) k].id) == "primal_stack") processor.setKitCymbalPreset (0, k);
        auto e = open (Content::settingsPage, drumOf ("tom3"));
        e->content().setSettingsScrollForTest (420);
        save (*e, dir.getChildFile ("midi-map-stack.png"));
        e->content().setSettingsScrollForTest (0);
        save (*e, dir.getChildFile ("midi-map-stack-top.png"));
        return 0;
    }

    // The cymbal page's parts the Cymbalis pin at 438003d brings (Kris, 2026-12-26: as Cymbalis has them): the CYMBAL
    // tab on the hats (the pedal, Cymbalis's remote pedal, beside the KIT page's), on the ride (its CHOKE row, SIZZLE),
    // on 20" 13" 9" PRIMAL STACK with its jingle rings on (JINGLES); the KIT page with the rings at rest and shaking,
    // and the three new presets drawn at their kit cymbals' places
    if (argc > 2 && juce::String (argv[2]) == "cymbal-panels")
    {
        const auto presetIndex = [] (const char* id) {
            for (int k = 0; k < cymbalis::kNumPresets; ++k)
                if (juce::String (cymbalis::kPresets[(size_t) k].id) == id)
                    return k;
            return -1;
        };
        const auto tab = [&] (int k, const juce::String& name) {
            processor.setSelectedKitCymbal (k);
            auto c = open (Content::cymbalPage, drumOf ("tom3"));
            c->content().refresh();
            save (*c, dir.getChildFile ("panels-tab-" + name + ".png"));
            save2x (*c, dir.getChildFile ("panels-tab-" + name + "-2x.png"));
        };
        tab (8, "hats");
        tab (0, "ride");
        {
            auto e = open (Content::kitPage, drumOf ("tom3"));
            save2x (*e, dir.getChildFile ("panels-kit-2x.png"));
        }
        const int stack = presetIndex ("primal_stack");
        processor.setKitCymbalPreset (0, stack);
        for (int r = 0; r < cymbalis::jingleRingCount (stack); ++r)
            processor.setKitCymbalJinglesOn (0, stack, r, true);
        tab (0, "stack-jingles");
        {
            auto e = open (Content::kitPage, drumOf ("tom3"));
            e->content().refresh();
            save2x (*e, dir.getChildFile ("panels-kit-stack-jingles-2x.png"));
            const bool on[2] { true, true };
            float shakes[10];
            for (int q = 0; q < 10; ++q)
                shakes[q] = 1.0f;
            e->content().kitViewForTest().setCymbalJingles (0, on, shakes);
            e->content().kitViewForTest().strikeCymbal (0, 0.0f, 1.0f, false, false, 0.10, 0.5, 1);
            save2x (*e, dir.getChildFile ("panels-kit-stack-jingles-shaking-2x.png"));
        }
        processor.setKitCymbalPreset (0, presetIndex ("heavy_earth_ride"));
        processor.setKitCymbalPreset (8, presetIndex ("medium_turk_hihats_14"));
        {
            auto e = open (Content::kitPage, drumOf ("tom3"));
            save2x (*e, dir.getChildFile ("panels-kit-earth-turk-hats-2x.png"));
        }
        tab (0, "earth");
        tab (8, "turk-hats");
        processor.setKitCymbalPreset (8, presetIndex ("medium_thin_hihats_14"));
        {
            auto e = open (Content::kitPage, drumOf ("tom3"));
            save2x (*e, dir.getChildFile ("panels-kit-medium-thin-hats-2x.png"));
        }
        tab (8, "medium-thin-hats");
        return 0;
    }

    // The spec lines (Kris, 2026-12-14: each drum's shell and hoops named) on the DRUM page of every drum
    // type (the default kit's and the added ones), a tom and the Snare with wood hoops; the DRUM list with a
    // roto-tom; + ADD
    // Kick 3 and Kick 4, the refit 24" x 16" kicks (Kris, 2026-12-24): + ADD's BASS DRUM, their DRUM and TUNING pages,
    // Kick 3 in Kick 1's place on the KIT page and in the edit mode
    if (argc > 2 && juce::String (argv[2]) == "kicks")
    {
        {
            auto e = open (Content::kitPage, drumOf ("snare1"));
            e->content().setEditingForTest (true, false);
            e->content().openAddMenuForTest();
            save (*e, dir.getChildFile ("kicks-edit-add.png"));
        }
        for (const char* type : { "kick3", "kick4" })
        {
            const int d = processor.addDrum (type);
            { auto e = open (Content::drumPage, d); save (*e, dir.getChildFile (juce::String ("kicks-drum-") + type + ".png")); }
            { auto e = open (Content::tuningPage, d); save (*e, dir.getChildFile (juce::String ("kicks-tuning-") + type + ".png")); }
            processor.removeDrum (d);
        }
        { auto e = open (Content::tuningPage, drumOf ("kick1")); save (*e, dir.getChildFile ("kicks-tuning-kick1.png")); }
        processor.replaceDrum (drumOf ("kick1"), "kick3");
        { auto e = open (Content::kitPage, drumOf ("kick1")); save (*e, dir.getChildFile ("kicks-kit-kick3-for-kick1.png")); }
        {
            auto e = open (Content::kitPage, drumOf ("kick1"));
            e->content().setEditingForTest (true, false);
            save (*e, dir.getChildFile ("kicks-edit-kick3-for-kick1.png"));
        }
        return 0;
    }
    if (argc > 2 && juce::String (argv[2]) == "spec-lines")
    {
        auto shot = [&] (const juce::String& name, int page, int d) {
            auto e = open (page, d);
            save (*e, dir.getChildFile (name));
        };
        for (const char* key : { "kick1", "kick2", "snare1", "snare4", "tom1", "tom2", "tom3", "tom4", "tom5", "tom6",
                                 "octo1", "gong" })
            shot (juce::String ("drum-") + key + ".png", Content::drumPage, drumOf (key));
        for (const char* type : { "snarepic", "snarecu", "tom8", "floor12", "roto10" })
        {
            const int d = processor.addDrum (type);
            shot (juce::String ("drum-") + type + ".png", Content::drumPage, d);
            if (juce::String (type) == "roto10") // the DRUM list: the roto-toms under PERCUSSION
            {
                auto e = open (Content::drumPage, d);
                e->content().openDrumMenuForTest();
                save (*e, dir.getChildFile ("drum-list-roto.png"));
            }
            processor.removeDrum (d);
        }
        for (const char* key : { "snare1", "tom2" }) // HOOPS on wood: the line as at the defaults
        {
            if (auto* v = processor.parameterRaw (juce::String (key) + "_hoops")) v->store (1.0f);
            shot (juce::String ("drum-") + key + "-wood.png", Content::drumPage, drumOf (key));
            shot (juce::String ("tuning-") + key + "-wood.png", Content::tuningPage, drumOf (key));
            if (auto* v = processor.parameterRaw (juce::String (key) + "_hoops")) v->store (0.0f);
        }
        shot ("tuning-tom1.png", Content::tuningPage, drumOf ("tom1"));
        {
            auto e = open (Content::kitPage, drumOf ("snare1"));
            e->content().setEditingForTest (true, false);
            e->content().openAddMenuForTest();
            save (*e, dir.getChildFile ("edit-add.png"));
        }
        {
            auto e = open (Content::kitPage, drumOf ("snare1"));   // the edit mode, and its FINISH panel (Kris, 2026-12-17)
            e->content().setEditingForTest (true, false);
            save (*e, dir.getChildFile ("edit.png"));
            e->content().openFinishMenuForTest();
            save (*e, dir.getChildFile ("edit-finish.png"));
        }
        return 0;
    }

    // The piccolo, a drum of its own (Kris, 2026-12-13): the Snare's TUNING and DRUM pages without SIZE, + ADD's list,
    // the piccolo added (TUNING, DRUM, KIT) and in the Snare's slot (piccolo)
    if (argc > 2 && juce::String (argv[2]) == "piccolo")
    {
        auto shot = [&] (const juce::String& name, int page, int d, int w = 1536) {
            auto e = open (page, d, w);
            save (*e, dir.getChildFile (name));
        };
        const int sn = drumOf ("snare1");
        shot ("snare-tuning.png", Content::tuningPage, sn);
        shot ("snare-drum.png", Content::drumPage, sn);
        {
            auto e = open (Content::kitPage, sn);
            e->content().setEditingForTest (true, false);
            e->content().openAddMenuForTest();
            save (*e, dir.getChildFile ("edit-add.png"));
        }
        const int pc = processor.addDrum ("snarepic");
        shot ("piccolo-added-tuning.png", Content::tuningPage, pc);
        shot ("piccolo-added-drum.png", Content::drumPage, pc);
        shot ("piccolo-added-kit.png", Content::kitPage, pc);
        {
            auto e = open (Content::kitPage, pc);
            e->content().setEditingForTest (true, false);
            e->content().openEditSelMenuForTest();
            save (*e, dir.getChildFile ("piccolo-selected-list.png"));
        }
        processor.removeDrum (pc);
        processor.replaceDrum (sn, "snarepic");
        shot ("piccolo-in-snare-slot-tuning.png", Content::tuningPage, sn);
        shot ("piccolo-in-snare-slot-kit.png", Content::kitPage, sn);
        return 0;
    }

    // Kit files in the edit mode, BEHIND and ABOVE (the ABOVE offset: Kris, 2026-12-13). argv[3..]: kit files;
    // each shot named after its file, then the default kit
    if (argc > 3 && juce::String (argv[2]) == "kit-files")
    {
        auto views = [&] (const juce::String& stem) {
            save (*open (Content::kitPage, drumOf ("snare1")), dir.getChildFile (stem + "-kit.png"));
            for (const bool above : { false, true })
            {
                auto e = open (Content::kitPage, drumOf ("snare1"));
                e->content().setEditingForTest (true, above);
                save (*e, dir.getChildFile (stem + (above ? "-above.png" : "-behind.png")));
            }
            for (const int side : { -1, 1 })
            {
                auto e = open (Content::kitPage, drumOf ("snare1"));
                e->content().setEditingForTest (true, false, side);
                save (*e, dir.getChildFile (stem + (side < 0 ? "-left.png" : "-right.png")));
            }
        };
        for (int i = 3; i < argc; ++i)
        {
            const juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile (argv[i]);
            std::printf ("%s: %s\n", argv[i], processor.loadKitFile (f) ? "loaded" : "FAILED");
            views (f.getFileNameWithoutExtension());
        }
        processor.resetKit();
        for (int k = 0; k < tympanis::kNumKitCymbals; ++k) { processor.setKitCymbalPose (k, {}); processor.setHatPedalPose (k, {}); }
        views ("default-kit");
        return 0;
    }

    // 20" 13" 9" PRIMAL STACK (Kris, 2026-12-13; the approved mockups): a kit file, then kit cymbal K (a stack)
    // at rest and struck on four rows at 2x, the page at 1x, the edit mode, + ADD and the SELECTED lists of K,
    // the 18" crash and the hats, the CYMBAL tab and its list (argv: primal-stack FILE K)
    if (argc > 4 && juce::String (argv[2]) == "primal-stack")
    {
        const juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile (argv[3]);
        const int k = juce::String (argv[4]).getIntValue();
        auto kitView = [] (TympanisEditor& e) -> tympanis::ui::WireView& { return e.content().kitViewForTest(); };
        std::printf ("%s: %s\n", argv[3], processor.loadKitFile (f) ? "loaded" : "FAILED");
        const auto stem = f.getFileNameWithoutExtension();
        {
            auto e = open (Content::kitPage, drumOf ("tom3"));
            save (*e, dir.getChildFile (stem + "-page.png"));
            save2x (*e, dir.getChildFile (stem + "-rest-2x.png"));
        }
        const char* rowNames[] { "china-tip", "china-edge", "hats-tip", "hats-edge", "chime-tip", "chime-edge" };
        for (const int row : { 1, 3, 5, 0 })
            for (const double age : { 0.10, 0.40 })
            {
                auto e = open (Content::kitPage, drumOf ("tom3"));
                e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f);
                e->content().showKitCymbal (k, false);
                kitView (*e).strikeCymbal (k, 0.0f, 1.0f, false, false, age, 0.5, row);
                save2x (*e, dir.getChildFile (stem + "-" + rowNames[row] + "-" + juce::String (age, 2) + "-2x.png"));
            }
        for (const bool above : { false, true })
        {
            auto e = open (Content::kitPage, drumOf ("snare1"));
            e->content().setEditingForTest (true, above);
            save (*e, dir.getChildFile (stem + (above ? "-edit-above.png" : "-edit-behind.png")));
        }
        {
            processor.setSelectedKitCymbal (k);
            auto c = open (Content::cymbalPage, drumOf ("tom3"));
            c->content().refresh();
            save (*c, dir.getChildFile (stem + "-cymbal-tab.png"));
            c->content().openCymbalMenuForTest();
            save (*c, dir.getChildFile (stem + "-cymbal-tab-list.png"));
        }
        {
            auto e = open (Content::kitPage, drumOf ("tom3"));
            e->content().setEditingForTest (true, false);
            e->content().openAddMenuForTest();
            save (*e, dir.getChildFile (stem + "-add.png"));
        }
        for (const int sel : { k, 7, 8 })   // the stack, the 18" crash, the hats: their SELECTED lists
        {
            auto e = open (Content::kitPage, drumOf ("tom3"));
            auto& c = e->content();
            c.setEditingForTest (true, false);
            c.showKitCymbal (sel, true);
            c.refreshForTest();
            c.openEditSelMenuForTest();
            save (*e, dir.getChildFile (stem + "-selected-list-" + juce::String (sel + 1) + ".png"));
        }
        return 0;
    }

    // The ABOVE offset's test kit (Kris, 2026-12-13): a few items from the default kit at their own places, at
    // well-spread heights (Kick 1, the Snare, Floor Tom 1, Tom 2, the hats with their pedal, the 16" crash,
    // the ride, the 18" crash), every one placed, the rest removed; saved as a kit file, and drawn in the edit
    // mode BEHIND and ABOVE. argv[3]: the kit file to write
    if (argc > 3 && juce::String (argv[2]) == "offset-kit")
    {
        {
            auto e = open (Content::kitPage, drumOf ("snare1"));   // the editor sets the drawings' kit
        }
        const char* keepDrums[] { "kick1", "snare1", "tom5", "tom2" };
        const int keepCymbals[] { 0, 6, 7, 8 };   // the ride (NOVA), the 16" and 18" crashes, the hats
        std::vector<std::pair<juce::String, tympanis::Pose>> drums;
        for (const char* k : keepDrums)
        {
            const auto q = tympanis::ui::wire::drawnPose (drumOf (k));
            drums.push_back ({ k, { true, q.x, q.y, q.z, q.forward, q.sideways, q.turn } });
        }
        std::vector<std::pair<int, tympanis::Pose>> cyms;
        for (const int k : keepCymbals)
        {
            tympanis::ui::wire::KitPose q;
            if (tympanis::ui::wire::drawnCymbalPose (k, q))
                cyms.push_back ({ k, { true, q.x, q.y, q.z, q.forward, q.sideways, q.turn } });
        }
        // the three upper cymbals apart (none over another item from above), forward where the default kit has its
        // cymbals (room behind them in ABOVE for the second file's moves) and spread in height: the 16" crash at 42",
        // the ride at 46", the 18" crash at 50"; their tilts as drawn; then everything 6" toward the throne, for room
        constexpr double kForward = 6;
        for (auto& [k, p] : cyms)
        {
            if (k == 6) { p.x = -32; p.y = -6; p.z = 42; }
            if (k == 0) { p.x = 47; p.y = 0; p.z = 46; }
            if (k == 7) { p.x = 8; p.y = 2; p.z = 50; }
            p.y -= kForward;
        }
        for (auto& [k, p] : drums) p.y -= kForward;
        tympanis::ui::wire::HiHatPedalPlace hp;
        const bool pedal = tympanis::ui::wire::kitCymbalPedal (8, hp);
        hp.y -= kForward;
        for (int d = tympanis::kMaxDrums; --d >= 0;)
            if (processor.drumActive (d))
            {
                bool keep = false;
                for (const char* k : keepDrums) keep = keep || juce::String (processor.drumInfo (d).key) == k;
                if (! keep) processor.removeDrum (d);
            }
        for (const auto& [k, pose] : drums) processor.setDrumPose (drumOf (k.toRawUTF8()), pose);
        for (int k = 0; k < tympanis::kNumKitCymbals; ++k)
        {
            bool keep = false;
            for (const int c : keepCymbals) keep = keep || c == k;
            if (! keep) processor.setKitCymbalOn (k, false);
        }
        for (const auto& [k, pose] : cyms) processor.setKitCymbalPose (k, pose);
        if (pedal) processor.setHatPedalPose (8, { true, hp.x, hp.y, 0, 0, 0, hp.headingDeg });
        const juce::File kitFile = juce::File::getCurrentWorkingDirectory().getChildFile (argv[3]);
        std::printf ("kit file %s: %s\n", kitFile.getFullPathName().toRawUTF8(), processor.saveKitFile (kitFile) ? "written" : "FAILED");
        for (const auto& [k, p] : drums)
            std::printf ("  %-8s x %6.1f  y %6.1f  z %5.1f  forward %5.1f  sideways %5.1f  turn %6.1f\n", k.toRawUTF8(), p.x, p.y, p.z, p.forward, p.sideways, p.turn);
        for (const auto& [k, p] : cyms)
            std::printf ("  cymbal%-2d x %6.1f  y %6.1f  z %5.1f  forward %5.1f  sideways %5.1f  turn %6.1f\n", k + 1, p.x, p.y, p.z, p.forward, p.sideways, p.turn);
        if (pedal) std::printf ("  hat pedal x %6.1f  y %6.1f  heading %6.1f\n", hp.x, hp.y, hp.headingDeg);
        for (const bool above : { false, true })
        {
            auto e = open (Content::kitPage, drumOf ("snare1"));
            e->content().setEditingForTest (true, above);
            save (*e, dir.getChildFile (above ? "offset-kit-above.png" : "offset-kit-behind.png"));
        }
        save (*open (Content::kitPage, drumOf ("snare1")), dir.getChildFile ("offset-kit-kit.png"));
        // the file loads back to the same poses
        TympanisProcessor back;
        const bool loaded = back.loadKitFile (kitFile);
        bool same = loaded && back.drumCount() == (int) drums.size();
        for (const auto& [k, p] : cyms) same = same && back.kitCymbalPose (k) == p && back.isKitCymbalOn (k);
        std::printf ("loads back: %s\n", same ? "same poses" : "DIFFERENT");
        return 0;
    }

    // The copper snare's drawing (Kris, 2026-12-13): wires on and off, the plugin's sizes (copper-ui)
    // MOCKUP (scratch): the snare stand alone, as in Kris's photo (from the front, a little above), stand-alone.png and
    // with its snare, stand-snare.png
    // MOCKUP (Kris, 2027-01-01): the floor toms' legs, each floor tom alone: as in the kit (legs-kit-K.png, from the
    // KIT page's direction) and level from the front a little above, as his photo (legs-photo-K.png)
    // MOCKUP (Kris, 2027-01-01): the gong drum on its stand, alone: from the KIT page's direction (gong-kit.png), along its
    // pivot (gong-pivot.png, the stand's posts one behind the other) and across it (gong-across.png, as the photo)
    // MOCKUP (Kris, 2027-01-01): the octobans on their one stand, alone: from the KIT page's direction (octo-kit.png) and
    // from the front (octo-front.png)
    if (argc > 2 && juce::String (argv[2]) == "octo")
    {
        namespace wire = tympanis::ui::wire;
        const auto& layout = wire::kitLayout();
        double fz = 0.0;
        for (const auto& l : layout)
            if (l.spec.kind == wire::Kind::kick) { const auto ks = wire::kitSpec (l, 0.0); fz = ks.C.z - ks.r - ks.riser; break; }
        std::vector<wire::DrumSpec> tubes;
        for (const auto& l : layout)
            if (l.spec.kind == wire::Kind::octo) tubes.push_back (wire::kitSpec (l, 0.0));
        if (tubes.size() != 4) return 1;
        wire::V3 G {};
        for (const auto& t : tubes) G = G + 0.25 * t.C;
        const auto a = wire::normalised (tubes[0].axis);
        std::printf ("octobans: axis (%.2f, %.2f, %.2f), tilt %.1f deg, heads' middle %.1f\" over the floor, r %.2f, depths %.1f %.1f %.1f %.1f\n",
                     a.x, a.y, a.z, std::acos (std::min (1.0, a.z)) * 180.0 / 3.14159265, G.z - fz, tubes[0].r, tubes[0].d, tubes[1].d, tubes[2].d, tubes[3].d);
        struct View { const char* name; double az, el; };
        const View views[] = { { "octo-kit", 0.0, 21.0 }, { "octo-front", 180.0, 8.0 }, { "octo-side", 90.0, 8.0 } };
        for (const auto& vw : views)
        {
            const int W = 900, H = 900;
            const wire::V3 target { G.x, G.y, fz + 0.5 * (G.z - fz) };
            const auto cam = wire::Camera::orbit (target, vw.el, 110.0, 1400.0, W * 0.5, H * 0.5, vw.az);
            std::vector<wire::DrumDrawing> drs;
            for (const auto& t : tubes) drs.push_back (wire::drawDrum (t, cam, 0.0));
            wire::DrumDrawing st;
            wire::addOctobanStand (st, tubes, cam, fz);
            wire::Canvas c;
            c.reset (W, H, 0.0f, 0.0f, 1.0f);
            c.clear();
            std::vector<size_t> order (drs.size());
            for (size_t i = 0; i < order.size(); ++i) order[i] = i;
            std::sort (order.begin(), order.end(), [&] (size_t x, size_t y) { return cam.depth (tubes[x].C) > cam.depth (tubes[y].C); });
            for (auto& sg : st.segments) sg.width *= 2.0f;
            c.draw (st.segments, false);
            c.draw (st.segments, true);
            for (const size_t i : order)
            {
                auto& dr = drs[i];
                for (auto& sg : dr.segments) sg.width *= 2.0f;
                c.darken (dr.hides, 0.93f);
                std::vector<float> m ((size_t) W * H, 0.0f);
                c.draw (dr.segments, false);
                c.fillMask (dr.bodyHull, m);
                c.draw (dr.segments, true, m.data());
            }
            juce::Image img (juce::Image::RGB, W, H, true);
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x)
                {
                    const float* q = c.pixel (x, y);
                    const auto cl = [] (float v) { return (juce::uint8) std::min (255.0f, std::max (14.0f, v)); };
                    img.setPixelAt (x, y, juce::Colour (cl (q[0]), cl (q[1]), cl (q[2])));
                }
            const auto f = dir.getChildFile (juce::String (vw.name) + ".png");
            f.deleteFile();
            juce::FileOutputStream out (f);
            juce::PNGImageFormat png;
            png.writeImageToStream (img, out);
        }
        return 0;
    }

    if (argc > 2 && juce::String (argv[2]) == "gong")
    {
        namespace wire = tympanis::ui::wire;
        const auto& layout = wire::kitLayout();
        double fz = 0.0;
        for (const auto& l : layout)
            if (l.spec.kind == wire::Kind::kick) { const auto ks = wire::kitSpec (l, 0.0); fz = ks.C.z - ks.r - ks.riser; break; }
        for (const auto& l : layout)
        {
            if (l.spec.kind != wire::Kind::gong)
                continue;
            const auto spec = wire::kitSpec (l, 0.0);
            const auto a = wire::normalised (spec.axis);
            const wire::V3 pv = wire::normalised (wire::cross (a, wire::V3 { 0, 0, 1 }));
            const double pivotAz = std::atan2 (pv.x, pv.y) * 180.0 / 3.14159265;   // the view along +pv
            struct View { const char* name; double az, el; };
            const View views[] = { { "gong-kit", 0.0, 21.0 }, { "gong-pivot", pivotAz, 10.0 }, { "gong-across", pivotAz + 90.0, 10.0 } };
            for (const auto& vw : views)
            {
                const int W = 900, H = 900;
                const wire::V3 target { spec.C.x, spec.C.y, fz + 0.5 * (spec.C.z - fz) };
                const auto cam = wire::Camera::orbit (target, vw.el, 110.0, 1500.0, W * 0.5, H * 0.5, vw.az);
                wire::DrumDrawing dr = wire::drawDrum (spec, cam, 0.0);
                wire::addGongStand (dr, spec, cam, fz);
                for (auto& sg : dr.segments)
                    sg.width *= 2.0f;
                wire::Canvas c;
                c.reset (W, H, 0.0f, 0.0f, 1.0f);
                c.clear();
                std::vector<float> m ((size_t) W * H, 0.0f);
                c.draw (dr.segments, false);
                c.fillMask (dr.bodyHull, m);
                c.draw (dr.segments, true, m.data());
                juce::Image img (juce::Image::RGB, W, H, true);
                for (int y = 0; y < H; ++y)
                    for (int x = 0; x < W; ++x)
                    {
                        const float* q = c.pixel (x, y);
                        const auto cl = [] (float v) { return (juce::uint8) std::min (255.0f, std::max (14.0f, v)); };
                        img.setPixelAt (x, y, juce::Colour (cl (q[0]), cl (q[1]), cl (q[2])));
                    }
                const auto f = dir.getChildFile (juce::String (vw.name) + ".png");
                f.deleteFile();
                juce::FileOutputStream out (f);
                juce::PNGImageFormat png;
                png.writeImageToStream (img, out);
            }
            std::printf ("gong: axis (%.2f, %.2f, %.2f), tilt %.1f deg from vertical, head %.1f\" over the floor\n", a.x, a.y, a.z,
                         std::acos (std::min (1.0, a.z)) * 180.0 / 3.14159265, spec.C.z - fz);
        }
        return 0;
    }

    if (argc > 2 && juce::String (argv[2]) == "boom")
    {
        // MOCKUP (Kris, 2027-01-01, his photos): a boom stand alone, a 16" cymbal's rim on it, from the side as the photos
        namespace wire = tympanis::ui::wire;
        const auto dir = juce::File (argv[1]);
        dir.createDirectory();
        const int W = 900, H = 1100;
        for (int view = 0; view < 6; ++view)
        {
            // view 0: the one stand at three cymbal heights (36", 50", 64"), side by side; view 1: the middle one, angled;
            // views 2 and 3: its top and its base close up
            // (views 1-3 as the photos: the cymbal up to the left, the stand from the front and a little above)
            // (view 4: the base as the fourth photo sees it: nearly level, one leg side on to the right)
            // (view 5: the stand alone, large, for marking up)
            const wire::V3 at = view == 2 ? wire::V3 { 14.0, 0, 44 } : view == 3 ? wire::V3 { 23.0, 0, 7 } : view == 4 ? wire::V3 { 25.0, -1.0, 8 }
                              : view == 5 ? wire::V3 { 17.0, 0, 27 } : view == 1 ? wire::V3 { 16.0, 0, 28 } : wire::V3 { 14.0, 0, 30 };
            const wire::V3 eye = at + 200.0 * wire::normalised (view == 0 ? wire::V3 { -0.05, -1.0, 0.15 } : view == 4 ? wire::V3 { -0.866, -0.5, 0.2 } : wire::V3 { 0.25, -1.0, 0.22 });
            wire::Camera cz (eye, at, view == 0 ? 1500.0 : view == 1 ? 2000.0 : view == 2 ? 5600.0 : view == 4 ? 4200.0 : view == 5 ? 3300.0 : 4600.0, W * 0.5, H * 0.5);
            std::vector<wire::Segment> segs;
            for (int k = 0; k < 3; ++k)
            {
                if (view >= 1 && k != 1)
                    continue;
                const wire::V3 C = view >= 1 ? wire::V3 { 10.0, 0, 50.0 } : wire::V3 { -14.0 + 24.0 * k, 0, 36.0 + 14.0 * k };
                const wire::V3 axis = wire::normalised (wire::V3 { 0.0, -0.35, 1.0 });
                wire::addBoomStand (segs, cz, C, axis, { view >= 1 ? -1.0 : 1.0, 0, 0 }, 0.0);
                const wire::V3 e1 = wire::normalised (wire::cross (axis, { 0, 1, 0 })), e2 = wire::cross (axis, e1);
                for (int i = 0; i < 64; ++i)
                {
                    const double t0 = 2 * 3.14159265 * i / 64, t1 = 2 * 3.14159265 * (i + 1) / 64;
                    segs.push_back ({ cz.project (C + 8.0 * (std::cos (t0) * e1 + std::sin (t0) * e2)), cz.project (C + 8.0 * (std::cos (t1) * e1 + std::sin (t1) * e2)),
                                      { 200, 160, 96 }, 1.0f, false });
                }
            }
            for (auto& sg : segs)
                sg.width *= 1.6f;
            wire::Canvas cc;
            cc.reset (W, H, 0.0f, 0.0f, 1.0f);
            cc.clear();
            cc.draw (segs, false);
            juce::Image iz (juce::Image::RGB, W, H, true);
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x)
                {
                    const float* q = cc.pixel (x, y);
                    const auto cl = [] (float v) { return (juce::uint8) std::min (255.0f, std::max (14.0f, v)); };
                    iz.setPixelAt (x, y, juce::Colour (cl (q[0]), cl (q[1]), cl (q[2])));
                }
            const auto f = dir.getChildFile (juce::String ("boom-") + (view == 0 ? "side" : view == 1 ? "angle" : view == 2 ? "top" : view == 3 ? "base" : view == 4 ? "base-photo" : "alone") + ".png");
            f.deleteFile();
            juce::FileOutputStream os (f);
            juce::PNGImageFormat png;
            png.writeImageToStream (iz, os);
        }
        return 0;
    }

    if (argc > 2 && juce::String (argv[2]) == "hatunit")
    {
        // MOCKUP (Kris, 2027-01-01): the hats' remote unit and the start of its cable, close up, from the front and a
        // little above, beside the pedal's ferrule
        namespace wire = tympanis::ui::wire;
        const auto dir = juce::File (argv[1]);
        dir.createDirectory();
        const int W = 900, H = 900;
        const wire::V3 top { 0, 0, 20 }, down { 0, 0, -1 };
        const wire::HiHatPedalPlace hp { 10.0, -14.0, 20.0 };
        for (int view = 0; view < 2; ++view)
        {
            const wire::V3 at = view == 0 ? top + wire::V3 { 0, 0, -5.2 } : wire::V3 { 4.0, -8.0, 6.0 };
            const wire::V3 eye = at + (view == 0 ? 40.0 : 90.0) * wire::normalised (wire::V3 { 0.15, -1.0, 0.35 });
            const wire::Camera cz (eye, at, view == 0 ? 2600.0 : 1900.0, W * 0.5, H * 0.5);
            std::vector<wire::Segment> segs;
            wire::addRemoteHatUnit (segs, cz, top, down, wire::hiHatPedalCableEnd (hp), wire::hiHatPedalForward (hp), 0.0);
            std::vector<wire::Segment> ped;
            float a0, b0, a1, b1;
            wire::drawHiHatPedal (hp, cz, 0.0, 0.0, ped, a0, b0, a1, b1);
            segs.insert (segs.end(), ped.begin(), ped.end());
            for (auto& sg : segs)
                sg.width *= 2.0f;
            wire::Canvas cc;
            cc.reset (W, H, 0.0f, 0.0f, 1.0f);
            cc.clear();
            cc.draw (segs, false);
            juce::Image iz (juce::Image::RGB, W, H, true);
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x)
                {
                    const float* q = cc.pixel (x, y);
                    const auto cl = [] (float v) { return (juce::uint8) std::min (255.0f, std::max (14.0f, v)); };
                    iz.setPixelAt (x, y, juce::Colour (cl (q[0]), cl (q[1]), cl (q[2])));
                }
            const auto f = dir.getChildFile (juce::String ("hatunit-") + (view == 0 ? "close" : "cable") + ".png");
            f.deleteFile();
            juce::FileOutputStream os (f);
            juce::PNGImageFormat png;
            png.writeImageToStream (iz, os);
        }
        return 0;
    }

    if (argc > 2 && juce::String (argv[2]) == "legs")
    {
        namespace wire = tympanis::ui::wire;
        const auto& layout = wire::kitLayout();
        double fz = 0.0;
        wire::V3 snareC { 0, 0, 0 };
        for (const auto& l : layout)
        {
            if (l.spec.kind == wire::Kind::kick && fz == 0.0) { const auto ks = wire::kitSpec (l, 0.0); fz = ks.C.z - ks.r - ks.riser; }
            if (l.spec.kind == wire::Kind::snare) snareC = wire::kitSpec (l, 0.0).C;
        }
        for (size_t k = 0; k < layout.size(); ++k)
        {
            if (layout[k].spec.kind != wire::Kind::floor)
                continue;
            for (const bool photo : { false, true })
            {
                auto spec = wire::kitSpec (layout[k], 0.0);
                wire::V3 toSnare = snareC - spec.C;
                if (photo) { spec.axis = { 0, 0, 1 }; toSnare = { 0, 1, 0 }; }   // level; a leg at the back, as the photo
                const int W = 900, H = 900;
                const double az = photo ? 0.0 : (std::getenv ("MODALIS_LEGS_AZ") != nullptr ? std::atof (std::getenv ("MODALIS_LEGS_AZ")) : 0.0);
                const double el = photo ? 12.0 : 21.0;
                const wire::V3 target { spec.C.x, spec.C.y, fz + 0.5 * (spec.C.z - fz) };
                const auto cam = wire::Camera::orbit (target, el, 90.0, 1900.0, W * 0.5, H * 0.5, az);
                wire::DrumDrawing dr = wire::drawDrum (spec, cam, 0.0);
                wire::addFloorTomLegs (dr, spec, cam, fz, toSnare);
                for (auto& sg : dr.segments)
                    sg.width *= 2.0f;
                wire::Canvas c;
                c.reset (W, H, 0.0f, 0.0f, 1.0f);
                c.clear();
                std::vector<float> m ((size_t) W * H, 0.0f);
                c.draw (dr.segments, false);
                c.fillMask (dr.bodyHull, m);
                c.draw (dr.segments, true, m.data());
                juce::Image img (juce::Image::RGB, W, H, true);
                for (int y = 0; y < H; ++y)
                    for (int x = 0; x < W; ++x)
                    {
                        const float* q = c.pixel (x, y);
                        const auto cl = [] (float v) { return (juce::uint8) std::min (255.0f, std::max (14.0f, v)); };
                        img.setPixelAt (x, y, juce::Colour (cl (q[0]), cl (q[1]), cl (q[2])));
                    }
                if (photo)
                {
                    // MOCKUP: a close-up of the bracket on the right (seen from the front and a little to its side)
                    const auto ax = wire::normalised (spec.axis);
                    const double bd = std::min (0.7 * spec.d, spec.d - 4.8);
                  for (int view = 0; view < 2; ++view)
                  {
                    // the leg 120 degrees round from the one toward the snare, as addFloorTomLegs places it
                    const double t = 2.0 * 3.14159265 / 3.0;
                    const wire::V3 ts = toSnare - wire::dot (toSnare, ax) * ax;
                    const wire::V3 snd = wire::normalised (ts), sid = wire::normalised (wire::cross (ax, snd));
                    const wire::V3 nrm = snd * std::cos (t) + sid * std::sin (t);
                    const wire::V3 sdv = wire::normalised (wire::cross (ax, nrm));
                    const wire::V3 bc = spec.C - bd * ax + (spec.r + 0.8) * nrm;
                    const wire::V3 look = view == 0 ? nrm + 0.3 * ax + 0.25 * sdv : nrm + 0.75 * sdv + 0.55 * ax;
                    const wire::Camera cz (bc + 40.0 * wire::normalised (look), bc, 9000.0, W * 0.5, H * 0.5);
                    wire::DrumDrawing dz = wire::drawDrum (spec, cz, 0.0);
                    wire::addFloorTomLegs (dz, spec, cz, fz, toSnare);
                    for (auto& sg : dz.segments)
                        sg.width *= 2.0f;
                    wire::Canvas cc;
                    cc.reset (W, H, 0.0f, 0.0f, 1.0f);
                    cc.clear();
                    std::vector<float> mz ((size_t) W * H, 0.0f);
                    cc.draw (dz.segments, false);
                    cc.fillMask (dz.bodyHull, mz);
                    cc.draw (dz.segments, true, mz.data());
                    juce::Image iz (juce::Image::RGB, W, H, true);
                    for (int y = 0; y < H; ++y)
                        for (int x = 0; x < W; ++x)
                        {
                            const float* q = cc.pixel (x, y);
                            const auto cl = [] (float v) { return (juce::uint8) std::min (255.0f, std::max (14.0f, v)); };
                            iz.setPixelAt (x, y, juce::Colour (cl (q[0]), cl (q[1]), cl (q[2])));
                        }
                    const auto fzf = dir.getChildFile ("legs-bracket-" + juce::String ((int) k) + (view ? "b" : "a") + ".png");
                    fzf.deleteFile();
                    juce::FileOutputStream oz (fzf);
                    juce::PNGImageFormat pz;
                    pz.writeImageToStream (iz, oz);
                  }
                }
                const auto f = dir.getChildFile (juce::String (photo ? "legs-photo-" : "legs-kit-") + juce::String ((int) k) + ".png");
                f.deleteFile();
                juce::FileOutputStream out (f);
                juce::PNGImageFormat png;
                png.writeImageToStream (img, out);
                const auto bottom = spec.C - wire::normalised (spec.axis) * spec.d;
                std::printf ("%s floor tom %d: bottom %.1f\" over the floor, axis tilt %.1f deg\n", photo ? "photo" : "kit", (int) k,
                             bottom.z - fz, std::acos (std::min (1.0, wire::normalised (spec.axis).z)) * 180.0 / 3.14159265);
            }
        }
        return 0;
    }

    if (argc > 2 && juce::String (argv[2]) == "kickhoop")
    {
        // MOCKUP: the bass drums' hoops, claws and rods close up: from the side at the top (the rod against the
        // shell), from the front (the hoop against the shell), and the whole drum; Kick 1 (22") and Kick 3 (24")
        namespace wire = tympanis::ui::wire;
        const auto& layout = wire::kitLayout();
        int n = 0;
        for (const auto& l : layout)
        {
            if (l.spec.kind != wire::Kind::kick || n++ > 0)
                continue;
            for (const bool big : { false, true })
            {
                auto spec = wire::kitSpec (l, 0.0);
                if (big) { spec.r = 12.0; spec.d = 16.0; }
                const wire::V3 ax = wire::normalised (spec.axis), up { 0, 0, 1 };
                const wire::V3 side = wire::normalised (wire::cross (ax, up));
                const int W = 900, H = 900;
                struct View { const char* name; wire::V3 at, look; double F; };
                const wire::V3 top = spec.C + (spec.r + 0.6) * up;
                const double t18 = 18.0 * 3.14159265 / 180.0;
                const wire::V3 topN = wire::normalised (std::cos (t18) * up + std::sin (t18) * side), topT = wire::normalised (wire::cross (ax, topN));
                const std::vector<View> views {
                    { "side", top - 0.6 * ax, side, 5200.0 },                              // the batter end's top, side on
                    { "front", top + 1.0 * ax, 0.55 * ax + up + 0.25 * side, 4200.0 },     // the batter hoop's top, from above
                    { "drum", spec.C - 0.5 * spec.d * ax, ax + 0.6 * side + 0.35 * up, 1300.0 },
                    // the lug straight out at the side (a gap is straight down: a lug at 90 degrees), from in front
                    { "lug", spec.C + (spec.r + 0.6) * side - 1.0 * ax, 0.6 * side + ax + 0.3 * up, 4200.0 },
                    { "claw", spec.C + (spec.r + 0.9) * side + 1.2 * ax, side + 0.8 * ax + 0.55 * up, 12000.0 },
                    // the claw nearest the top (18 degrees round), its top up in the picture, as the two claw photos
                    { "clawA", spec.C + (spec.r + 0.95) * topN + 1.3 * ax, 1.0 * topT + 0.75 * topN + 0.55 * ax, 14000.0 },
                    { "clawB", spec.C + (spec.r + 0.95) * topN + 1.4 * ax, 0.95 * ax + 1.0 * topN - 0.4 * topT, 14000.0 },
                    { "lugside", spec.C + (spec.r + 0.6) * side - 1.0 * ax, up + 0.15 * side, 4600.0 },
                };
                for (const auto& vw : views)
                {
                    const wire::Camera cz (vw.at + 40.0 * wire::normalised (vw.look), vw.at, vw.F, W * 0.5, H * 0.5);
                    wire::DrumDrawing dz = wire::drawDrum (spec, cz, 0.0);
                    for (auto& sg : dz.segments)
                        sg.width *= 2.0f;
                    wire::Canvas cc;
                    cc.reset (W, H, 0.0f, 0.0f, 1.0f);
                    cc.clear();
                    std::vector<float> mz ((size_t) W * H, 0.0f);
                    cc.draw (dz.segments, false);
                    cc.fillMask (dz.bodyHull, mz);
                    cc.draw (dz.segments, true, mz.data());
                    juce::Image iz (juce::Image::RGB, W, H, true);
                    for (int y = 0; y < H; ++y)
                        for (int x = 0; x < W; ++x)
                        {
                            const float* q = cc.pixel (x, y);
                            const auto cl = [] (float v) { return (juce::uint8) std::min (255.0f, std::max (14.0f, v)); };
                            iz.setPixelAt (x, y, juce::Colour (cl (q[0]), cl (q[1]), cl (q[2])));
                        }
                    const auto f = dir.getChildFile (juce::String ("kickhoop-") + (big ? "24-" : "22-") + vw.name + ".png");
                    f.deleteFile();
                    juce::FileOutputStream os (f);
                    juce::PNGImageFormat png;
                    png.writeImageToStream (iz, os);
                }
            }
        }
        // the KICK 1 page and the KIT page, large
        { auto e = open (Content::drumPage, drumOf ("kick1"), 2304); save (*e, dir.getChildFile ("kickhoop-page-kick1.png")); }
        { auto e = open (Content::kitPage, drumOf ("kick1"), 3072); save (*e, dir.getChildFile ("kickhoop-kit.png")); }
        return 0;
    }

    if (argc > 2 && juce::String (argv[2]) == "stand")
    {
        namespace wire = tympanis::ui::wire;
        const auto& layout = wire::kitLayout();
        for (size_t k = 0; k < layout.size(); ++k)
        {
            if (layout[k].spec.kind != wire::Kind::snare)
                continue;
            auto spec = wire::kitSpec (layout[k], 0.0);
            double fz = 0.0;
            for (const auto& l : layout)
                if (l.spec.kind == wire::Kind::kick) { const auto ks = wire::kitSpec (l, 0.0); fz = ks.C.z - ks.r - ks.riser; break; }
            // MODALIS_STAND_LOW: the drum's bottom at the photo's setting (the arms about 16.6" up), level
            if (std::getenv ("MODALIS_STAND_LOW") != nullptr)
            {
                spec.axis = { 0, 0, 1 };
                spec.C.z = fz + 16.6 + 0.6 + spec.d;
            }
            const int W = 900, H = 900;
            const double az = std::getenv ("MODALIS_STAND_AZ") != nullptr ? std::atof (std::getenv ("MODALIS_STAND_AZ")) : -25.0;
            const double el = std::getenv ("MODALIS_STAND_EL") != nullptr ? std::atof (std::getenv ("MODALIS_STAND_EL")) : 14.0;
            const wire::V3 target { spec.C.x, spec.C.y, fz + (std::getenv ("MODALIS_STAND_LOW") != nullptr ? 9.0 : 10.5) };
            const auto cam = wire::Camera::orbit (target, el, 80.0, 2700.0, W * 0.5, H * 0.5, az);
            for (const bool withDrum : { false, true })
            {
                wire::DrumDrawing dr = withDrum ? wire::drawDrum (spec, cam, 0.0) : wire::DrumDrawing {};
                wire::addSnareStand (dr, spec, cam, fz);
                for (auto& sg : dr.segments)   // the lines twice as wide, to read at this size
                    sg.width *= 2.0f;
                wire::Canvas c;
                c.reset (W, H, 0.0f, 0.0f, 1.0f);
                c.clear();
                if (withDrum)
                {
                    std::vector<float> m ((size_t) W * H, 0.0f);
                    c.draw (dr.segments, false);
                    c.fillMask (dr.bodyHull, m);
                    c.draw (dr.segments, true, m.data());
                }
                else
                    c.draw (dr.segments, true);
                juce::Image img (juce::Image::RGB, W, H, true);
                for (int y = 0; y < H; ++y)
                    for (int x = 0; x < W; ++x)
                    {
                        const float* q = c.pixel (x, y);
                        const auto cl = [] (float v) { return (juce::uint8) std::min (255.0f, std::max (14.0f, v)); };
                        img.setPixelAt (x, y, juce::Colour (cl (q[0]), cl (q[1]), cl (q[2])));
                    }
                const auto f = dir.getChildFile (juce::String (withDrum ? "stand-snare-" : "stand-alone-") + juce::String ((int) k) + ".png");
                f.deleteFile();
                juce::FileOutputStream out (f);
                juce::PNGImageFormat png;
                png.writeImageToStream (img, out);
            }
        }
        return 0;
    }

    // The header (Kris, 2026-12-31): the title per kind of page, the Jost labels, (c) 2027 under the signature,
    // on the five pages and the KIT page's edit mode, header-*.png
    if (argc > 2 && juce::String (argv[2]) == "header")
    {
        auto shot = [&] (const juce::String& name, int page, int d) {
            auto e = open (page, d);
            save (*e, dir.getChildFile (name));
        };
        const int sn = drumOf ("snare1");
        shot ("header-kit.png", Content::kitPage, sn);
        shot ("header-drum.png", Content::drumPage, sn);
        shot ("header-tuning.png", Content::tuningPage, sn);
        shot ("header-settings.png", Content::settingsPage, sn);
        shot ("header-cymbal.png", Content::cymbalPage, sn);
        auto e = open (Content::kitPage, sn);   // the edit mode: DONE in EDIT KIT's place
        e->content().setEditingForTest (true, false);
        save (*e, dir.getChildFile ("header-kit-edit.png"));
        return 0;
    }

    if (argc > 2 && juce::String (argv[2]) == "copper-ui")
    {
        auto shot = [&] (const juce::String& name, int page, int d, int w) {
            auto e = open (page, d, w);
            save (*e, dir.getChildFile (name));
        };
        processor.replaceDrum (drumOf ("snare1"), "snarecu");
        const int cu = drumOf ("snare1");
        const juce::String key (processor.drumInfo (cu).key);
        for (const int w : { 960, 1536 })
            for (const bool wires : { true, false })
            {
                processor.parameter ((key + "_snares").toRawUTF8())->setValueNotifyingHost (wires ? 1.0f : 0.0f);
                const juce::String sfx = juce::String (wires ? "on" : "off") + "-" + juce::String (w) + ".png";
                shot ("copper-tuning-" + sfx, Content::tuningPage, cu, w);
                shot ("copper-drum-" + sfx, Content::drumPage, cu, w);
                shot ("copper-kit-" + sfx, Content::kitPage, cu, w);
            }
        return 0;
    }

    // The kit builder: kits other than the default (MODALIS_SNAPSHOT=kit-builder: these only)
    if (argc > 2 && juce::String (argv[2]) == "kit-builder")
    {
        auto shot = [&] (const char* name, int page, int d) {
            auto e = open (page, d);
            save (*e, dir.getChildFile (name));
        };
        processor.replaceDrum (drumOf ("tom1"), "tom8");
        processor.replaceDrum (drumOf ("tom5"), "floor12");
        shot ("kb-kit-replaced.png", Content::kitPage, drumOf ("tom1"));
        shot ("kb-drum-tom8.png", Content::drumPage, drumOf ("tom1"));
        shot ("kb-tuning-floor12.png", Content::tuningPage, drumOf ("tom5"));
        processor.resetKit();
        processor.removeDrum (drumOf ("kick1"));
        shot ("kb-kit-one-kick.png", Content::kitPage, drumOf ("kick2"));
        processor.resetKit();
        const int a8 = processor.addDrum ("tom8");
        const int dup = processor.duplicateDrum (drumOf ("tom3"));
        processor.addDrum ("floor14");
        tympanis::Pose pose;
        pose.placed = true; pose.x = -40; pose.y = 10; pose.z = 40; pose.forward = 30; pose.sideways = 10;
        processor.setDrumPose (a8, pose);
        shot ("kb-kit-added.png", Content::kitPage, dup);
        shot ("kb-drum-dup.png", Content::drumPage, dup);
        shot ("kb-settings-18.png", Content::settingsPage, a8);
        {
            auto e = open (Content::settingsPage, a8);
            e->content().setSettingsScrollForTest (10000);
            save (*e, dir.getChildFile ("kb-settings-18-bottom.png"));
        }
        processor.resetKit();
        // the edit mode (mockups KB_B, KB_C, KB_D)
        for (const bool above : { false, true })
        {
            auto e = open (Content::kitPage, drumOf ("tom3"));
            e->content().setEditingForTest (true, above);
            save (*e, dir.getChildFile (above ? "kb-edit-above.png" : "kb-edit-behind.png"));
            if (! above)
            {
                e->content().openAddMenuForTest();
                save (*e, dir.getChildFile ("kb-edit-add.png"));
            }
        }
        {
            // a floor tom's SELECTED list: the 12", 13" and 14" that can take its place, the 16" and 18"
            auto e = open (Content::kitPage, drumOf ("tom5"));
            e->content().setEditingForTest (true, false);
            e->content().openEditSelMenuForTest();
            save (*e, dir.getChildFile ("kb-edit-floor-list.png"));
        }
        {
            // COMMAND-A: the whole kit selected and moved 10" left on the floor
            auto e = open (Content::kitPage, drumOf ("snare1"));
            auto& c = e->content();
            c.setEditingForTest (true, true);
            c.selectAllForTest();
            c.refreshForTest();
            save (*e, dir.getChildFile ("kb-all-selected-above.png"));
            c.editDragForTest (-10, 0, 0, 0);
            c.refreshForTest();
            save (*e, dir.getChildFile ("kb-all-moved-above.png"));
            c.setEditingForTest (true, false);
            c.selectAllForTest();
            save (*e, dir.getChildFile ("kb-all-moved-behind.png"));
            processor.resetKit();
            for (int k = 0; k < tympanis::kNumKitCymbals; ++k)
            {
                processor.setKitCymbalPose (k, {});
                processor.setHatPedalPose (k, {});
            }
        }
        {
            // SHIFT-click Toms 2, 3 and 4 together (mockup KB_F); the group moved 4" back and swung 20 degrees,
            // then tilted 5 more toward the drummer; Tom 3 SHIFT-clicked out again
            auto e = open (Content::kitPage, drumOf ("tom2"));
            auto& c = e->content();
            c.setEditingForTest (true, false);
            c.clickForTest (0, drumOf ("tom2"), false);
            c.clickForTest (0, drumOf ("tom3"), true);
            c.clickForTest (0, drumOf ("tom4"), true);
            c.refreshForTest();
            save (*e, dir.getChildFile ("kb-multi-selected.png"));
            c.editDragForTest (0, 4, 0, 20, 5, 0);
            c.refreshForTest();
            save (*e, dir.getChildFile ("kb-multi-moved.png"));
            c.setEditingForTest (true, true);
            save (*e, dir.getChildFile ("kb-multi-moved-above.png"));
            c.clickForTest (0, drumOf ("tom3"), true);
            c.refreshForTest();
            save (*e, dir.getChildFile ("kb-multi-tom3-out-above.png"));
            processor.resetKit();
        }
        {
            // the Snare moved 6" right and 4" back, tilted and turned: the hats stay as they are
            auto e = open (Content::kitPage, drumOf ("snare1"));
            auto& c = e->content();
            c.setEditingForTest (true, false);
            c.refreshForTest();
            save (*e, dir.getChildFile ("kb-edit-snare-before.png"));
            c.editDragForTest (6, 4, 0, 30, 10, 8);
            c.refreshForTest();
            save (*e, dir.getChildFile ("kb-edit-snare-after.png"));
            processor.resetKit();
        }
        {
            // the 18" crash (kit cymbal 8) selected: moved 6" right, raised 4", tilted 15 toward the drummer and
            // 10 to the right by the handles, turned 40
            auto e = open (Content::kitPage, drumOf ("tom3"));
            auto& c = e->content();
            c.setEditingForTest (true, false);
            c.showKitCymbal (7, true);
            c.refreshForTest();
            save (*e, dir.getChildFile ("kb-edit-cymbal-before.png"));
            c.editDragForTest (6, 0, 4, 40, 15, 10);
            c.refreshForTest();
            save (*e, dir.getChildFile ("kb-edit-cymbal-after.png"));
            c.setEditingForTest (true, true);
            save (*e, dir.getChildFile ("kb-edit-cymbal-above.png"));
            processor.setKitCymbalPose (7, {});
        }
        {
            // Tom 3 tilted 10 degrees more toward the drummer and 15 to the right by its handles; the hi-hat
            // pedal moved on its own and turned
            auto e = open (Content::kitPage, drumOf ("tom3"));
            auto& c = e->content();
            c.setEditingForTest (true, false);
            save (*e, dir.getChildFile ("kb-edit-tilt-before.png"));
            c.editDragForTest (0, 0, 0, 0, 10, 15);
            c.refreshForTest();
            save (*e, dir.getChildFile ("kb-edit-tilt-after.png"));
            c.selectHatPedalForTest (8);
            c.editDragForTest (-6, 4, 0, 25);
            c.refreshForTest();
            save (*e, dir.getChildFile ("kb-edit-pedal-behind.png"));
            c.setEditingForTest (true, true);
            save (*e, dir.getChildFile ("kb-edit-pedal-above.png"));
            {
                // the remote hats' cable: its middle handle dragged 10" toward the kit's left and 4" back
                const int qi = tympanis::ui::wire::positionOfKitCymbal (8);
                if (qi >= 0)
                {
                    const auto hs = tympanis::ui::wire::hatCableHandles (tympanis::ui::wire::cymbalPositions()[(size_t) qi]);
                    tympanis::HatCable cb;
                    cb.placed = true;
                    for (size_t h = 0; h < 3; ++h) { cb.xy[2 * h] = hs[h].x; cb.xy[2 * h + 1] = hs[h].y; }
                    cb.xy[2] -= 10.0;
                    cb.xy[3] += 4.0;
                    processor.setHatCable (8, cb);
                    auto e2 = open (Content::kitPage, drumOf ("snare1"));
                    auto& c2 = e2->content();
                    c2.setEditingForTest (true, false);
                    c2.selectHatPedalForTest (8);
                    save (*e2, dir.getChildFile ("kb-edit-cable-behind.png"));
                    c2.setEditingForTest (true, true);
                    save (*e2, dir.getChildFile ("kb-edit-cable-above.png"));
                    processor.setHatCable (8, {});
                }
            }
            processor.resetKit();
            processor.setHatPedalPose (8, {});
        }
        {
            // the hats moved 8" left and 10" toward the drummer and turned 30 degrees: their pedal goes with them
            tympanis::ui::wire::KitPose q;
            tympanis::ui::wire::drawnCymbalPose (8, q);
            tympanis::Pose hp;
            hp.placed = true; hp.x = q.x - 8; hp.y = q.y - 10; hp.z = q.z; hp.forward = q.forward; hp.sideways = q.sideways; hp.turn = q.turn + 30;
            processor.setKitCymbalPose (8, hp);
            auto e = open (Content::kitPage, drumOf ("snare1"));
            e->content().setEditingForTest (true, false);
            save (*e, dir.getChildFile ("kb-edit-hats-behind.png"));
            e->content().setEditingForTest (true, true);
            save (*e, dir.getChildFile ("kb-edit-hats-above.png"));
            processor.setKitCymbalPose (8, {});
        }
        {
            // Kick 1 moved 8" left and 6" back, turned 25 degrees
            auto e = open (Content::kitPage, drumOf ("kick1"));
            auto& c = e->content();
            c.setEditingForTest (true, false);
            c.editDragForTest (-8, 6, 0, 25);
            c.refreshForTest();
            save (*e, dir.getChildFile ("kb-edit-kick-behind.png"));
            c.setEditingForTest (true, true);
            save (*e, dir.getChildFile ("kb-edit-kick-above.png"));
            processor.resetKit();
        }
        {
            // Tom 3 moved 10" right and turned; an 8" rack tom added; Tom 2 duplicated; the 16" crash's twin added
            auto e = open (Content::kitPage, drumOf ("tom3"));
            auto& c = e->content();
            c.setEditingForTest (true, false);
            c.editDragForTest (10, -4, 2, 30);
            c.refreshForTest();
            c.addEntryForTest (10);
            c.refreshForTest();
            processor.setSelectedDrum (drumOf ("tom2"));
            c.refreshForTest();
            c.addCymbalForTest (6);
            c.refreshForTest();
            save (*e, dir.getChildFile ("kb-edit-changed-behind.png"));
            c.setEditingForTest (true, true);
            save (*e, dir.getChildFile ("kb-edit-changed-above.png"));
            c.deleteForTest();
            c.refreshForTest();
            c.setEditingForTest (false, false);
            save (*e, dir.getChildFile ("kb-edit-done.png"));
            std::printf ("kit now: %d drums\n", processor.drumCount());
        }
        return failures == 0 ? 0 : 1;
    }

    // The KIT page's cymbals (docs/UI.md, "The KIT page's cymbals")
    {
        namespace wire = tympanis::ui::wire;
        const auto& positions = wire::cymbalPositions();
        auto kitView = [] (TympanisEditor& e) -> tympanis::ui::WireView& { return e.content().kitViewForTest(); };
        {
            auto e = open (Content::kitPage, drumOf ("tom3"));
            save (*e, dir.getChildFile ("kit-cymbals.png"));
            timing ("KIT page with the cymbals", &kitView (*e));
            e->content().showHit (rowOf ("snare1"), 1.0f, 0.05);
            timing ("KIT page with the cymbals, a drum head moving", &kitView (*e));
            save2x (*e, dir.getChildFile ("kit-cymbals-2x.png"));
            timing ("KIT page with the cymbals at 2x", &kitView (*e));
            e->content().showHit (rowOf ("snare1"), 1.0f, 0.05);
            timing ("KIT page with the cymbals at 2x, a drum head moving", &kitView (*e));
        }
        // the 20" NOVA (kit cymbal 1) played: a bow hit with the tip, an edge hit with the shoulder, at
        // full velocity, 45 degrees round (Cymbalis's middle)
        for (const bool edge : { false, true })
            for (const double age : { 0.12, 0.45 })
            {
                auto e = open (Content::kitPage, drumOf ("tom3"));
                e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f);
                e->content().showKitCymbal (0, false);
                kitView (*e).strikeCymbal (0, edge ? 0.0f : 0.5f, 1.0f, edge, false, age, 0.5);
                save2x (*e, dir.getChildFile (juce::String ("kit-nova-") + (edge ? "edge-" : "bow-") + juce::String (age, 2) + "-2x.png"));
            }
        {
            // the hats (kit cymbal 9): closed, then opened as the pedal's CC would; and drawn open from the start
            auto e = open (Content::kitPage, drumOf ("tom3"));
            save2x (*e, dir.getChildFile ("kit-hats-closed-2x.png"));
            kitView (*e).setCymbalOpening (8, 1.0f);
            kitView (*e).renderNow (2.0f);
            save2x (*e, dir.getChildFile ("kit-hats-open-2x.png"));
            timing ("KIT page at 2x, the hats opening", &kitView (*e));
            auto o = open (Content::kitPage, drumOf ("tom3"));
            kitView (*o).setCymbalOpening (8, 1.0f);
            save2x (*o, dir.getChildFile ("kit-hats-open-built-2x.png"));
        }
        {
            auto e = open (Content::kitPage, drumOf ("tom3"));
            save (*e, dir.getChildFile ("scratch.png"));
            e->content().showKitCymbal (0, true);
            save (*e, dir.getChildFile ("kit-nova-clicked.png"));
            dir.getChildFile ("scratch.png").deleteFile();
        }
        // a moving frame per cymbal (an edge hit at full velocity, from 50 ms after), at 1x and 2x, against
        // a moving drum head's (the Snare's, at full velocity): the median of 9 frames each
        const auto median = [] (tympanis::ui::WireView& v, float scale) {
            std::vector<double> ms;
            for (int f = 0; f < 9; ++f)
            {
                v.renderNow (scale);
                ms.push_back (v.lastFrameMs());
            }
            std::sort (ms.begin(), ms.end());
            return ms[4];
        };
        double head[2] {};
        for (int x = 0; x < 2; ++x)
        {
            auto e = open (Content::kitPage, drumOf ("tom3"));
            e->createComponentSnapshot (e->getLocalBounds(), true, x == 0 ? 1.0f : 2.0f);
            e->content().showHit (rowOf ("snare1"), 1.0f, 0.05);
            head[x] = median (kitView (*e), x == 0 ? 1.0f : 2.0f);
        }
        std::printf ("  KIT page, a drum head moving (the Snare): frame %.1f ms at 1x, %.1f ms at 2x (median of 9)\n", head[0], head[1]);
        for (const auto& pos : positions)
        {
            double ms[2] {};
            for (int x = 0; x < 2; ++x)
            {
                auto e = open (Content::kitPage, drumOf ("tom3"));
                e->createComponentSnapshot (e->getLocalBounds(), true, x == 0 ? 1.0f : 2.0f);
                kitView (*e).strikeCymbal (pos.kitCymbal, 0.0f, 1.0f, true, false, 0.05, 0.5);
                ms[x] = median (kitView (*e), x == 0 ? 1.0f : 2.0f);
            }
            std::printf ("  KIT page, the %s moving: frame %.1f ms at 1x (%.1fx the head's), %.1f ms at 2x (%.1fx)\n", pos.name, ms[0],
                         ms[0] / head[0], ms[1], ms[1] / head[1]);
        }
        // each position with each preset of its type (the kit cymbal's preset changed, as on the CYMBAL tab)
        for (const auto& pos : positions)
        {
            const int k = pos.kitCymbal, was = processor.getKitCymbalPreset (k);
            for (int q = 0; q < cymbalis::kNumPresets; ++q)
            {
                if (was < 0 || tympanis::cymbalType (q) != tympanis::cymbalType (was))
                    continue;
                processor.setKitCymbalPreset (k, q);
                auto e = open (Content::kitPage, drumOf ("tom3"));
                const auto name = juce::String (pos.name).replace ("\"", "").replace (",", "").replace (" ", "-");
                save (*e, dir.getChildFile ("kit-pos-" + name + "-" + cymbalis::kPresets[(size_t) q].id + ".png"));
            }
            processor.setKitCymbalPreset (k, was);
        }
        // the level of detail (docs/UI.md, "The KIT page's cymbals"): the KIT page at 960 x 640 and
        // 1104 x 736, at 1x and 2x (1536 x 1024: kit-cymbals.png, kit-cymbals-2x.png); beside it,
        // Cymbalis's own cymbal: the CYMBAL tab on each kit cymbal drawn, at the three sizes, 1x and 2x
        for (const int w : { 960, 1104 })
        {
            auto e = open (Content::kitPage, drumOf ("tom3"), w);
            save (*e, dir.getChildFile ("kit-lod-" + juce::String (w) + ".png"));
            save2x (*e, dir.getChildFile ("kit-lod-" + juce::String (w) + "-2x.png"));
        }
        for (const auto& pos : positions)
        {
            const int pr = processor.getKitCymbalPreset (pos.kitCymbal);
            if (pr < 0)
                continue;
            processor.setSelectedKitCymbal (pos.kitCymbal);
            for (const int w : { 960, 1104, 1536 })
            {
                auto c = open (Content::cymbalPage, drumOf ("tom3"), w);
                c->content().refresh();
                const auto stem = juce::String ("cymbal-lod-") + cymbalis::kPresets[(size_t) pr].id + "-" + juce::String (w);
                save (*c, dir.getChildFile (stem + ".png"));
                save2x (*c, dir.getChildFile (stem + "-2x.png"));
            }
        }
        processor.setSelectedKitCymbal (0);
        if (argc > 2 && juce::String (argv[2]) == "kit-cymbals")
            return failures == 0 ? 0 : 1;
    }

    {
        auto e = open (Content::drumPage, drumOf ("tom3"));
        save (*e, dir.getChildFile ("drum-tom3.png"));
        timing ("DRUM page", e->content().wireView (Content::drumPage));
    }
    {
        auto e = open (Content::drumPage, drumOf ("tom3"), 960);
        save (*e, dir.getChildFile ("drum-tom3-960.png"));
    }
    {
        auto e = open (Content::drumPage, drumOf ("snare1"));
        save (*e, dir.getChildFile ("drum-snare1.png")); // builds the drawing
        e->content().showHit (rowOf ("snare1"), 1.0f, 0.05);
        save (*e, dir.getChildFile ("drum-snare-hit.png"));
        timing ("DRUM page, hit", e->content().wireView (Content::drumPage));
    }
    for (int d = 0; d < (int) tympanis::kDrums.size(); ++d)
    {
        if (d == drumOf ("snare1") || d == drumOf ("tom3"))
            continue;
        auto e = open (Content::drumPage, d);
        save (*e, dir.getChildFile (juce::String ("drum-") + tympanis::kDrums[(size_t) d].key + ".png"));
    }
    {
        auto e = open (Content::kitPage, drumOf ("tom3"));
        save (*e, dir.getChildFile ("kit-tom3.png"));
        timing ("KIT page", e->content().wireView (Content::kitPage));
        e->content().showHit (rowOf ("snare1"), 0.9f, 0.05);
        save (*e, dir.getChildFile ("kit-snare1-hit.png"));
        timing ("KIT page, hit", e->content().wireView (Content::kitPage));
    }
    {
        // a kick's pedal: against the head at the hit, on its way back 60 ms later
        auto e = open (Content::kitPage, drumOf ("tom3"));
        save (*e, dir.getChildFile ("kit-pedals.png"));
        {
            // Kick 1 played on the KIT page: selected (the DRUM page shows it) but not highlighted,
            // its head lit by the hit (Kris, 2026-11-28); then clicked: highlighted
            auto k = open (Content::kitPage, drumOf ("tom3"));
            k->content().selectDrum (drumOf ("kick1"), true);
            k->content().showHit (rowOf ("kick1"), 1.0f, 0.0);
            save (*k, dir.getChildFile ("kit-kick1-played.png"));
            k->content().selectDrum (drumOf ("kick1"));
            save (*k, dir.getChildFile ("kit-kick1-clicked.png"));
            // the octobans on the KIT page (Kris, 2026-12-07): Octoban 3 clicked, then hit
            k->content().selectDrum (drumOf ("octo3"));
            k->content().showHit (rowOf ("octo3"), 1.0f, 0.05);
            save (*k, dir.getChildFile ("kit-octo3-hit.png"));
        }
        {
            // the bass drums' Beater Height (Kris, 2026-11-29): Kick 1 hit at the default height
            // and lowered 2" (its head lit where the beater lands); the DRUM page's knob
            auto* bh = processor.parameter ("kick1_beater_height");
            for (const float drop : { 0.0f, 2.0f })
            {
                bh->setValueNotifyingHost (bh->convertTo0to1 (-drop));
                auto k = open (Content::kitPage, drumOf ("tom3"));
                save (*k, dir.getChildFile ("scratch.png"));   // built first: a hit lands on a built view
                k->content().showHit (rowOf ("kick1"), 1.0f, 0.0);
                save (*k, dir.getChildFile (drop == 0.0f ? "kit-kick1-beater.png" : "kit-kick1-beater-low.png"));
                auto dk = open (Content::drumPage, drumOf ("kick1"));
                save (*dk, dir.getChildFile ("scratch.png"));
                dk->content().showHit (rowOf ("kick1"), 1.0f, 0.0);
                save (*dk, dir.getChildFile (drop == 0.0f ? "drum-kick1-beater.png" : "drum-kick1-beater-low.png"));
            }
            bh->setValueNotifyingHost (bh->getDefaultValue());
            dir.getChildFile ("scratch.png").deleteFile();
        }
        e->content().showHit (rowOf ("kick1"), 1.0f, 0.0);
        e->content().showHit (rowOf ("kick2"), 1.0f, 0.06);
        save (*e, dir.getChildFile ("kit-kick-hits.png"));
        timing ("KIT page, kick hits", e->content().wireView (Content::kitPage));
    }
    {
        // a Retina display: twice the pixels (timings only)
        auto e = open (Content::drumPage, drumOf ("snare1"));
        e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f);
        timing ("DRUM page at 2x", e->content().wireView (Content::drumPage));
        e->content().showHit (rowOf ("snare1"), 1.0f, 0.05);
        save2x (*e, dir.getChildFile ("drum-snare-hit-2x.png"));
        timing ("DRUM page at 2x, hit", e->content().wireView (Content::drumPage));
    }
    {
        auto e = open (Content::kitPage, drumOf ("tom3"));
        e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f);
        timing ("KIT page at 2x", e->content().wireView (Content::kitPage));
        e->content().selectDrum (drumOf ("tom5"));
        timing ("KIT page at 2x, another drum selected", e->content().wireView (Content::kitPage));
        e->content().showHit (rowOf ("tom5"), 1.0f, 0.05);
        timing ("KIT page at 2x, hit", e->content().wireView (Content::kitPage));
    }
    {
        auto e = open (Content::tuningPage, drumOf ("tom3"));
        save (*e, dir.getChildFile ("tuning-tom3.png"));
        timing ("TUNING page", e->content().wireView (Content::tuningPage));
    }
    {
        auto e = open (Content::tuningPage, 0);
        save (*e, dir.getChildFile ("tuning-kick1.png"));
    }
    {
        auto e = open (Content::tuningPage, drumOf ("snare1"));
        save (*e, dir.getChildFile ("tuning-snare1.png"));
    }
    {
        auto* sw = processor.parameter ("snare1_snares");
        sw->setValueNotifyingHost (0.0f);
        auto e = open (Content::tuningPage, drumOf ("snare1"));
        save (*e, dir.getChildFile ("tuning-snare1-off.png"));
        sw->setValueNotifyingHost (sw->getDefaultValue());
    }
    {
        auto e = open (Content::tuningPage, drumOf ("snare4"));
        save (*e, dir.getChildFile ("tuning-snare4.png"));
    }
    {
        // the gong drum's TUNING: no SIZE, no HEADS (left out, not greyed: Kris, 2026-12-05)
        auto e = open (Content::tuningPage, drumOf ("gong"));
        save (*e, dir.getChildFile ("tuning-gong.png"));
    }
    {
        // the Snare's HOOPS switch on WOOD: maple wood hoops on every page
        auto* wh = processor.parameter ("snare1_hoops");
        wh->setValueNotifyingHost (1.0f);
        const std::pair<int, const char*> shots[] = { { Content::tuningPage, "tuning-snare1-wood.png" }, { Content::drumPage, "drum-snare1-wood.png" },
                                                      { Content::kitPage, "kit-snare1-wood.png" } };
        for (const auto& [page, name] : shots)
        {
            auto e = open (page, drumOf ("snare1"));
            save (*e, dir.getChildFile (name));
        }
        wh->setValueNotifyingHost (wh->getDefaultValue());
    }
    {
        // the toms' HOOPS on PURPLEHEART (and the Snare's on WOOD): segmented purpleheart hoops on every page
        std::vector<juce::RangedAudioParameter*> set;
        for (const char* k : { "snare1", "tom1", "tom2", "tom3", "tom4", "tom5", "tom6" })
            if (auto* q = processor.parameter (juce::String (k) + "_hoops"))
            {
                q->setValueNotifyingHost (1.0f);
                set.push_back (q);
            }
        const std::tuple<int, const char*, const char*> shots[] = { { Content::tuningPage, "tom3", "tuning-tom3-wood.png" },
                                                                    { Content::drumPage, "tom6", "drum-tom6-wood.png" },
                                                                    { Content::drumPage, "tom2", "drum-tom2-wood.png" },
                                                                    { Content::kitPage, "tom3", "kit-wood.png" } };
        for (const auto& [page, key, name] : shots)
        {
            auto e = open (page, drumOf (key));
            save (*e, dir.getChildFile (name));
        }
        for (auto* q : set)
            q->setValueNotifyingHost (q->getDefaultValue());
    }
    {
        // HEADS at CALFTONE on the toms, kicks and the Snare, the kicks' BEATER at FELT: the calftone mesh,
        // the bass drums' ring, the felt beater; the drums left Standard drawn as before
        std::vector<juce::RangedAudioParameter*> set;
        for (const auto& info : tympanis::kDrums)
        {
            const juce::String key (info.key);
            if (key.startsWith ("tom") || key.startsWith ("kick") || key == "snare1")
                if (auto* q = processor.parameter (key + "_heads")) set.push_back (q);
            if (auto* q = processor.parameter (key + "_beater")) set.push_back (q);
        }
        for (auto* q : set) q->setValueNotifyingHost (1.0f);
        const std::tuple<int, const char*, const char*> shots[] = { { Content::kitPage, "kick1", "kit-calftone.png" },
                                                                    { Content::tuningPage, "kick1", "tuning-kick1-calftone.png" },
                                                                    { Content::drumPage, "kick1", "drum-kick1-calftone.png" },
                                                                    { Content::drumPage, "tom3", "drum-tom3-calftone.png" },
                                                                    { Content::tuningPage, "snare1", "tuning-snare1-calftone.png" } };
        for (const auto& [page, key, name] : shots)
        {
            auto e = open (page, drumOf (key));
            save (*e, dir.getChildFile (name));
        }
        for (auto* q : set) q->setValueNotifyingHost (q->getDefaultValue());
    }
    {
        // the piccolo (14 x 3", its own lugs, die-cast hoops), a drum of its own (Kris, 2026-12-13), in the Snare's slot
        const int sn = drumOf ("snare1");
        processor.replaceDrum (sn, "snarepic");
        const std::pair<int, const char*> shots[] = { { Content::tuningPage, "tuning-snare1-piccolo.png" }, { Content::drumPage, "drum-snare1-piccolo.png" },
                                                      { Content::kitPage, "kit-snare1-piccolo.png" } };
        for (const auto& [page, name] : shots)
        {
            auto e = open (page, sn);
            save (*e, dir.getChildFile (name));
        }
        processor.replaceDrum (sn, "snare1");
    }
    {
        // Size (the shell's depth) on Toms 1-4 at its lowest: the drawings follow it
        for (int d = drumOf ("tom1"); d <= drumOf ("tom4"); ++d)
            if (auto* p = processor.parameter (juce::String (tympanis::kDrums[(size_t) d].key) + "_size"))
                p->setValueNotifyingHost (0.0f);
        const std::pair<int, const char*> shots[] = { { Content::kitPage, "kit-toms-shallow.png" }, { Content::drumPage, "drum-tom1-shallow.png" },
                                                       { Content::tuningPage, "tuning-tom1-shallow.png" } };
        for (const auto& [page, name] : shots)
        {
            auto e = open (page, page == Content::kitPage ? drumOf ("tom3") : drumOf ("tom1"));
            e->content().refresh();
            save (*e, dir.getChildFile (name));
        }
        for (int d = drumOf ("tom1"); d <= drumOf ("tom4"); ++d)
            if (auto* p = processor.parameter (juce::String (tympanis::kDrums[(size_t) d].key) + "_size"))
                p->setValueNotifyingHost (p->getDefaultValue());
    }
    {
        // SETTINGS: the three finishes (British Racing Green chosen), then Antique Maple chosen,
        // then Brown Fade, then Violet Shade: the pages follow it
        auto e = open (Content::settingsPage, drumOf ("tom3"));
        save (*e, dir.getChildFile ("settings.png"));
        {
            auto c = open (Content::cymbalPage, drumOf ("tom3"));
            save (*c, dir.getChildFile ("cymbal.png"));
        }
        {
            // the CYMBAL tab: every kit cymbal of the default kit (each preset), the CYMBAL box's
            // list open on a ride, a crash and the hi-hat, and the tab at 960 x 640
            for (int k = 0; k < tympanis::kNumKitCymbals; ++k)
                if (const int pr = processor.getKitCymbalPreset (k); pr >= 0)
                {
                    processor.setSelectedKitCymbal (k);
                    auto c = open (Content::cymbalPage, drumOf ("tom3"));
                    c->content().refresh();
                    save (*c, dir.getChildFile (juce::String ("cymbal-") + cymbalis::kPresets[(size_t) pr].id + ".png"));
                    {
                        // the spec line under the CYMBAL box, as Cymbalis (2026-12-20): drawn where the preset has a spec
                        // (cymbalis::specRows), nothing there where it has none
                        const auto img = c->createComponentSnapshot ({ 40, 406, 270, 88 }, true, 1.0f);
                        int lit = 0;
                        for (int y = 0; y < img.getHeight(); ++y)
                            for (int x = 0; x < img.getWidth(); ++x)
                                lit += img.getPixelAt (x, y).getBrightness() > 0.2f ? 1 : 0;
                        const bool hasSpec = ! cymbalis::specRows (pr).empty();
                        const bool ok = hasSpec ? lit > 100 : lit == 0;
                        std::printf ("  %s  the spec line under the CYMBAL box %s %s\n", ok ? "ok  " : "FAIL", hasSpec ? "drawn for" : "left blank for",
                                     cymbalis::kPresets[(size_t) pr].name);
                        if (! ok) ++failures;
                    }
                    if (k == 0 || k == 6 || k == 8)
                    {
                        // the VELOCITY MAP window open (Cymbalis's, Cymbalis #123): a ride, a crash, the hats
                        c->content().setCymbalMapOpen (true);
                        save (*c, dir.getChildFile (juce::String ("cymbal-") + cymbalis::kPresets[(size_t) pr].id + "-velmap.png"));
                        c->content().setCymbalMapOpen (false);
                        c->content().openCymbalMenuForTest();
                        save (*c, dir.getChildFile (juce::String ("cymbal-") + cymbalis::kPresets[(size_t) pr].id + "-list.png"));
                    }
                }
            {
                // the DRUM box's list open (the drums by kind), Tom 3 selected
                auto dl = open (Content::drumPage, drumOf ("tom3"));
                dl->content().openDrumMenuForTest();
                save (*dl, dir.getChildFile ("drum-tom3-list.png"));
            }
            processor.setSelectedKitCymbal (0);
            auto c = open (Content::cymbalPage, drumOf ("tom3"), 960);
            c->content().refresh();
            save (*c, dir.getChildFile ("cymbal-960.png"));
        }
        // scrolled to the end, then part way
        e->content().setSettingsScroll (e->content().settingsScrollMax());
        save (*e, dir.getChildFile ("settings-end.png"));
        e->content().setSettingsScroll (263);
        save (*e, dir.getChildFile ("settings-scroll-mid.png"));
        e->content().setSettingsScroll (0);
        // the MIDI MAP: a grid note menu open (the Snare's rim shot), the PRESET list
        for (int r = 0; r < (int) tympanis::kRows.size(); ++r)
            if (juce::String (tympanis::kRows[(size_t) r].id) == "snare1_rim")
                e->content().openGridMenu (r);
        save (*e, dir.getChildFile ("settings-midimap-note.png"));
        e->content().openPresetMenuForTest();
        save (*e, dir.getChildFile ("settings-midimap-preset.png"));
        // no drawing on SETTINGS since DRUM FINISH moved to the edit mode (2026-12-17)
        processor.setDrumFinish (1);
        const std::pair<int, const char*> shots[] = { { Content::settingsPage, "settings-natural.png" }, { Content::drumPage, "drum-tom3-natural.png" },
                                                       { Content::kitPage, "kit-natural.png" }, { Content::tuningPage, "tuning-tom3-natural.png" },
                                                       { Content::drumPage, "drum-kick1-natural.png" } };
        for (const auto& [page, name] : shots)
        {
            auto en = open (page, juce::String (name).contains ("kick1") ? 0 : drumOf ("tom3"));
            save (*en, dir.getChildFile (name));
        }
        processor.setDrumFinish (2);
        const std::pair<int, const char*> fades[] = { { Content::settingsPage, "settings-fade.png" }, { Content::drumPage, "drum-tom3-fade.png" },
                                                      { Content::kitPage, "kit-fade.png" }, { Content::drumPage, "drum-kick1-fade.png" } };
        for (const auto& [page, name] : fades)
        {
            auto en = open (page, juce::String (name).contains ("kick1") ? 0 : drumOf ("tom3"));
            save (*en, dir.getChildFile (name));
        }
        processor.setDrumFinish (3);
        const std::pair<int, const char*> violets[] = { { Content::settingsPage, "settings-violet.png" }, { Content::drumPage, "drum-tom3-violet.png" },
                                                        { Content::kitPage, "kit-violet.png" }, { Content::drumPage, "drum-kick1-violet.png" } };
        for (const auto& [page, name] : violets)
        {
            auto en = open (page, juce::String (name).contains ("kick1") ? 0 : drumOf ("tom3"));
            save (*en, dir.getChildFile (name));
        }
        processor.setDrumFinish (0);
    }
    {
        // the Snare on its own MIDI channel (2): the DRUM page's box, and SETTINGS naming it
        processor.setDrumChannel (drumOf ("snare1"), 2);
        auto ed = open (Content::drumPage, drumOf ("snare1"));
        save (*ed, dir.getChildFile ("drum-snare1-channel2.png"));
        auto es = open (Content::settingsPage, drumOf ("snare1"));
        save (*es, dir.getChildFile ("settings-own-channel.png"));
        processor.setMidiChannel (10);
    }
    {
        // the VELOCITY MAP window: the Snare's example map, Tom 3's standard one, Kick 1's
        tympanis::VelocityMap m;
        m.strength = { { 1, 48 }, { 64, 92 }, { 127, 127 } };
        m.strike = { { 1, 0.45f }, { 38, 0.37f }, { 88, -0.19f }, { 127, -0.23f } }; // round the knob's 0.35
        m.rimFrom = 112;
        processor.setVelocityMap (drumOf ("snare1"), m);
        auto e = open (Content::drumPage, drumOf ("snare1"));
        e->content().setVelocityMapOpen (true);
        save (*e, dir.getChildFile ("drum-snare1-velmap.png"));
        // hits lit on the graphs: 118 (a rim shot, 0.9 s ago), 40 (0.6 s), 64 (0.3 s), 87 (just now);
        // each struck with the curve's velocity, landing round the curve (Hit Variation's scatter)
        {
            const float knob = 0.35f, scatter[] = { 0.0f, 0.014f, -0.011f, 0.008f };
            const std::pair<int, double> hits[] = { { 118, 0.9 }, { 40, 0.6 }, { 64, 0.3 }, { 87, 0.0 } };
            for (int i = 0; i < 4; ++i)
            {
                const int v = hits[i].first;
                const float played = tympanis::evalVelCurve (m.strength, (float) v) / 127.0f;
                const float rpos = juce::jlimit (0.0f, 0.95f, knob + tympanis::evalVelCurve (m.strike, (float) v) + scatter[i]);
                e->content().showVelocityMapHitForTest (v, played, rpos, true, hits[i].second);
            }
            save (*e, dir.getChildFile ("drum-snare1-velmap-hits.png"));
        }
        {
            // the whole way: notes played through the processor, the editor's timer picking them up
            auto ep = open (Content::drumPage, drumOf ("snare1"));
            ep->content().setVelocityMapOpen (true);
            processor.setPlayConfigDetails (0, 2, 48000.0, 512);
            processor.prepareToPlay (48000.0, 512);
            juce::AudioBuffer<float> buf (2, 512);
            juce::MidiBuffer midi;
            int snNote = 38;
            for (const auto& r : tympanis::kRows)
                if (juce::String (r.id) == "snare1") snNote = r.defaultNote;
            midi.addEvent (juce::MidiMessage::noteOn (10, snNote, (juce::uint8) 30), 0);
            midi.addEvent (juce::MidiMessage::noteOn (10, snNote, (juce::uint8) 96), 200);
            midi.addEvent (juce::MidiMessage::noteOn (10, snNote, (juce::uint8) 121), 400);
            processor.processBlock (buf, midi);
            ep->content().refresh();
            save (*ep, dir.getChildFile ("drum-snare1-velmap-played.png"));
            processor.releaseResources();
        }
        {
            // the head control's flashes (Kris, 2026-12-19): Tom 3 played with Hit Variation at 60 %
            juce::RangedAudioParameter* hv = nullptr;
            for (auto* q : processor.drumSettingList())
                if (q->getParameterID() == "tom3_hit_variation")
                    hv = q;
            if (hv != nullptr) hv->setValueNotifyingHost (hv->convertTo0to1 (0.6f));
            auto eh = open (Content::drumPage, drumOf ("tom3"));
            processor.setPlayConfigDetails (0, 2, 48000.0, 512);
            processor.prepareToPlay (48000.0, 512);
            juce::AudioBuffer<float> buf (2, 512);
            int note = 47;
            for (const auto& r : tympanis::kRows)
                if (juce::String (r.id) == "tom3") note = r.defaultNote;
            for (int i = 0; i < 7; ++i)
            {
                juce::MidiBuffer midi;
                midi.addEvent (juce::MidiMessage::noteOn (10, note, (juce::uint8) (70 + 7 * i)), 0);
                processor.processBlock (buf, midi);
            }
            eh->content().refresh();
            save (*eh, dir.getChildFile ("drum-tom3-hits.png"));
            processor.releaseResources();
            if (hv != nullptr) hv->setValueNotifyingHost (hv->getDefaultValue());
        }
        auto et = open (Content::drumPage, drumOf ("tom3"));
        et->content().setVelocityMapOpen (true);
        save (*et, dir.getChildFile ("drum-tom3-velmap.png"));
        auto ek = open (Content::drumPage, drumOf ("kick1"));
        ek->content().setVelocityMapOpen (true);
        save (*ek, dir.getChildFile ("drum-kick1-velmap.png"));
        processor.setVelocityMap (drumOf ("snare1"), {});
    }
    {
        // the window with the mouse (Tom 3, Strike Position 0.35, Velocity Sensitivity 100 %): the
        // lanes at x 85 .. 615 (velocity 1 .. 127), HIT STRENGTH y 104 .. 284, STRIKE POSITION 326 .. 506
        auto e = open (Content::drumPage, drumOf ("tom3"));
        e->content().setVelocityMapOpen (true);
        auto* w = e->content().velocityMapWindowForTest();
        auto src = juce::Desktop::getInstance().getMainMouseSource();
        const auto X = [] (float v) { return 85.0f + (v - 1.0f) / 126.0f * 530.0f; };
        const auto ev = [&] (juce::Point<float> p, juce::Point<float> down, int clicks, bool dragged) {
            return juce::MouseEvent (src, p, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, w, w,
                                     juce::Time::getCurrentTime(), down, juce::Time::getCurrentTime(), clicks, dragged);
        };
        const auto click = [&] (juce::Point<float> p) { w->mouseDown (ev (p, p, 1, false)); w->mouseUp (ev (p, p, 1, false)); };
        const auto doubleClick = [&] (juce::Point<float> p) {
            click (p);
            w->mouseDown (ev (p, p, 2, false));
            w->mouseDoubleClick (ev (p, p, 2, false));
            w->mouseUp (ev (p, p, 2, false));
        };
        const auto dragTo = [&] (juce::Point<float> from, juce::Point<float> to) {
            w->mouseDown (ev (from, from, 1, false));
            w->mouseDrag (ev (to, from, 1, true));
            w->mouseUp (ev (to, from, 1, true));
        };
        const int t3 = drumOf ("tom3");
        const auto expect = [&] (bool ok, const char* what) {
            std::printf ("  %s  velocity map window: %s\n", ok ? "ok  " : "FAIL", what);
            if (! ok) ++failures;
        };
        // double-click in STRIKE POSITION at velocity 64 near the edge (0.95 at y 326): a point there
        doubleClick ({ X (64.0f), 326.0f + 180.0f * 0.1f });
        auto m = processor.getVelocityMap (t3);
        expect (m.strike.size() == 3 && tympanis::sameValue (m.strike[1].x, 64.0f) && std::abs (0.35f + m.strike[1].y - 0.855f) < 0.01f,
                "double-click adds a strike point where clicked (velocity 64, 0.855)");
        // drag it to velocity 80, the centre
        dragTo ({ X (64.0f), 326.0f + 180.0f * 0.1f }, { X (80.0f), 506.0f });
        m = processor.getVelocityMap (t3);
        expect (m.strike.size() == 3 && tympanis::sameValue (m.strike[1].x, 80.0f) && std::abs (0.35f + m.strike[1].y) < 0.01f,
                "dragging moves it (velocity 80, the centre)");
        // the end point at 127 moves up and down only
        dragTo ({ X (127.0f), 326.0f + 180.0f * (1.0f - 0.35f / 0.95f) }, { X (100.0f), 326.0f });
        m = processor.getVelocityMap (t3);
        expect (tympanis::sameValue (m.strike.back().x, 127.0f) && std::abs (0.35f + m.strike.back().y - 0.95f) < 0.01f,
                "the end at 127 stays at 127, dragged to the edge");
        // double-click the middle point: removed; double-click an end: stays
        doubleClick ({ X (80.0f), 506.0f });
        doubleClick ({ X (1.0f), 326.0f + 180.0f * (1.0f - 0.35f / 0.95f) });
        m = processor.getVelocityMap (t3);
        expect (m.strike.size() == 2, "double-click removes a middle point, not an end");
        // HIT STRENGTH: add at 32, drag it up to 96 (y for 96: 284 - 95/126 x 180)
        doubleClick ({ X (32.0f), 284.0f - 31.0f / 126.0f * 180.0f });
        dragTo ({ X (32.0f), 284.0f - 31.0f / 126.0f * 180.0f }, { X (32.0f), 284.0f - 95.0f / 126.0f * 180.0f });
        m = processor.getVelocityMap (t3);
        expect (m.strength.size() == 3 && tympanis::sameValue (m.strength[1].x, 32.0f) && std::abs (m.strength[1].y - 96.0f) < 0.6f,
                "a strength point added at 32 and dragged up plays velocity 32 as 96");
        {
            // the selected point's readout after its lane's title, the change mark at a changed Velocity Sensitivity
            juce::RangedAudioParameter* vs = nullptr;
            for (auto* q : processor.drumSettingList())
                if (q->getParameterID() == juce::String (processor.drumInfo (t3).key) + "_vel_sens")
                    vs = q;
            if (vs != nullptr) vs->setValueNotifyingHost (vs->convertTo0to1 (0.62f));
            save (*e, dir.getChildFile ("drum-tom3-velmap-selected.png"));
            if (vs != nullptr) vs->setValueNotifyingHost (vs->getDefaultValue());
        }
        // the rim-shot threshold: off, its handle parked over 127; dragged to 100, then out past 127
        dragTo ({ X (127.0f), 104.0f - 8.0f }, { X (100.0f), 200.0f });
        const int on = processor.getVelocityMap (t3).rimFrom;
        dragTo ({ X (100.0f), 104.0f - 8.0f }, { X (127.0f) + 20.0f, 200.0f });
        expect (on == 100 && processor.getVelocityMap (t3).rimFrom == 0, "the threshold handle drags in (100) and out past 127 (off)");
        // HIT STRENGTH's point at 127 is still grabbed under the parked handle
        dragTo ({ X (127.0f), 104.0f + 2.0f }, { X (127.0f), 104.0f + 90.0f });
        m = processor.getVelocityMap (t3);
        expect (processor.getVelocityMap (t3).rimFrom == 0 && m.strength.back().y < 70.0f, "HIT STRENGTH's end at 127 is grabbed under the parked handle");
        // RESET (in the header, left of the X): standard
        click ({ 740.0f - 128.0f + 29.0f, 37.0f });
        expect (processor.getVelocityMap (t3).isStandard(), "RESET puts the standard map back");
        // VELOCITY SENSITIVITY (Cymbalis #129: the knob moved into the window as a slider)
        {
            juce::Slider* slp = nullptr;
            for (auto* c : w->getChildren())
                for (auto* cc : c->getChildren())
                    if (auto* found = dynamic_cast<juce::Slider*> (cc))
                        slp = found;
            const auto vsId = [&] (int d) { return juce::String (processor.drumInfo (d).key) + "_vel_sens"; };
            auto* t3vs = processor.parameterRaw (vsId (t3));
            bool ok = slp != nullptr && t3vs != nullptr && slp->getParentComponent()->isVisible() && slp->getParentComponent()->getY() > 506
                   && std::abs (slp->getValue() - 1.0) < 1.0e-6;
            if (! ok) { expect (false, "the VELOCITY SENSITIVITY slider is in the window"); }
            else
            {
                auto& sl = *slp;
                auto* row = sl.getParentComponent();
                {
                    juce::Slider::ScopedDragNotification drag (sl);
                    sl.setValue (0.4, juce::sendNotificationSync);
                }
                ok = std::abs (t3vs->load() - 0.4f) < 1.0e-4f;
                expect (ok, "the VELOCITY SENSITIVITY slider shows and moves the drum's Velocity Sensitivity");
                // the reset arrow (window 646, 585)
                const juce::Point<float> at (646.0f, 585.0f - (float) row->getY());
                const auto rev = juce::MouseEvent (src, at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, row, row,
                                                   juce::Time::getCurrentTime(), at, juce::Time::getCurrentTime(), 1, false);
                row->mouseDown (rev);
                row->mouseUp (rev);
                expect (std::abs (t3vs->load() - 1.0f) < 1.0e-4f, "its reset arrow returns the default (100 %)");
                expect (sl.isDoubleClickReturnEnabled() && std::abs (sl.getDoubleClickReturnValue() - 1.0) < 1.0e-6, "double-click on it returns the default");
                // another drum: the slider follows that drum's own setting
                const int s1 = drumOf ("snare1");
                auto* s1vs = processor.parameterRaw (vsId (s1));
                juce::RangedAudioParameter* s1p = nullptr;   // a drum setting (session state), not a host parameter
                for (auto* q : processor.drumSettingList())
                    if (q->getParameterID() == vsId (s1))
                        s1p = q;
                if (s1p != nullptr) s1p->setValueNotifyingHost (s1p->convertTo0to1 (0.25f));
                e->content().selectDrum (s1);
                ok = s1p != nullptr && s1vs != nullptr && e->content().velocityMapOpen() && std::abs (sl.getValue() - 0.25) < 1.0e-4;
                {
                    juce::Slider::ScopedDragNotification drag (sl);
                    sl.setValue (0.6, juce::sendNotificationSync);
                }
                ok = ok && std::abs (s1vs->load() - 0.6f) < 1.0e-4f && std::abs (t3vs->load() - 1.0f) < 1.0e-4f;
                expect (ok, "after a drum switch it follows and moves that drum's setting only");
                if (s1p != nullptr) s1p->setValueNotifyingHost (s1p->getDefaultValue());
                e->content().selectDrum (t3);
            }
        }
        // the X closes it
        click ({ 740.0f - 40.0f, 37.0f });
        expect (! e->content().velocityMapOpen(), "the X closes it");
    }
    {
        // TUNING  > and VELOCITY MAP  > in the DRUM page's left column (Kris, 2026-12-06)
        auto e = open (Content::drumPage, drumOf ("tom3"));
        auto& c = e->content();
        auto src = juce::Desktop::getInstance().getMainMouseSource();
        const auto press = [&] (juce::Point<int> at) {
            auto* b = c.getComponentAt (at);
            if (b == nullptr || b == &c) return false;
            const auto p = (at - b->getPosition()).toFloat();
            const auto ev = juce::MouseEvent (src, p, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, b, b,
                                              juce::Time::getCurrentTime(), p, juce::Time::getCurrentTime(), 1, false);
            b->mouseDown (ev);
            b->mouseUp (ev);
            return true;
        };
        const auto expect = [&] (bool ok, const char* what) {
            std::printf ("  %s  DRUM page buttons: %s\n", ok ? "ok  " : "FAIL", what);
            if (! ok) ++failures;
        };
        const juce::Point<int> tuning (174, 514), velmap (174, 592);
        bool ok = press (tuning) && processor.editorPage() == Content::tuningPage;
        ok = ok && press (tuning) && processor.editorPage() == Content::drumPage;
        expect (ok, "TUNING  > opens the tuning view; pressed again, the DRUM page");
        ok = press (tuning) && press (velmap) && processor.editorPage() == Content::drumPage && c.velocityMapOpen();
        ok = ok && press (velmap) && ! c.velocityMapOpen() && processor.editorPage() == Content::drumPage;
        expect (ok, "VELOCITY MAP  > from the tuning view opens the map on the DRUM page; pressed again, the drum");
        ok = press (velmap) && c.velocityMapOpen() && press (tuning) && processor.editorPage() == Content::tuningPage && ! c.velocityMapOpen();
        expect (ok, "TUNING  > with the map open: the tuning view, the map closed");
        c.showPage (Content::drumPage);
    }
    {
        // the bass drums at 18" (Kris, 2026-12-06): Kick 1's DRUM and TUNING pages, the KIT page with both, then
        // Kick 2 alone (kit 2's); Floor Tom 1 at 8"
        auto set = [&processor] (const char* id, float v) { processor.parameter (id)->setValueNotifyingHost (v); };
        set ("kick1_size", 1.0f);
        set ("kick2_size", 1.0f);
        { auto e = open (Content::drumPage, drumOf ("kick1")); e->content().refresh(); save (*e, dir.getChildFile ("drum-kick1-18.png")); }
        { auto e = open (Content::tuningPage, drumOf ("kick1")); e->content().refresh(); save (*e, dir.getChildFile ("tuning-kick1-18.png")); }
        { auto e = open (Content::kitPage, drumOf ("tom3")); e->content().refresh(); save (*e, dir.getChildFile ("kit-kicks-18.png")); }
        set ("kick1_size", 0.0f);
        { auto e = open (Content::kitPage, drumOf ("tom3")); e->content().refresh(); save (*e, dir.getChildFile ("kit-kick2-18.png")); }
        set ("kick2_size", 0.0f);
        // Floor Tom 1 at 8" (its SIZE's new bottom)
        set ("tom5_size", processor.parameter ("tom5_size")->convertTo0to1 (8.0f));
        { auto e = open (Content::tuningPage, drumOf ("tom5")); e->content().refresh(); save (*e, dir.getChildFile ("tuning-floortom1-8.png")); }
        { auto e = open (Content::kitPage, drumOf ("tom5")); e->content().refresh(); save (*e, dir.getChildFile ("kit-floortom1-8.png")); }
        set ("tom5_size", processor.parameter ("tom5_size")->getDefaultValue());
    }
    return failures == 0 ? 0 : 1;
}
