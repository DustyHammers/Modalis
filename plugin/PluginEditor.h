#pragma once

// The editor (docs/UI.md): its pages in Cymbalis's look, 1536 x 1024 design units scaled with
// one transform. DRUM: the selected drum's wireframe, its note rows, Velocity Sensitivity,
// Level, Pan and Strike Position, and Main Volume. KIT: the kit's wireframe; a click on a drum selects it. TUNING: the
// selected drum's parameters as sliders, and the whole kit's. CYMBAL: Cymbalis's cymbal page for the
// selected kit cymbal (ui/CymbalTab.h). SETTINGS: the finishes, the MIDI map, every drum's velocity.

#include "ui/EditorSize.h"
#include "PluginProcessor.h"
#include "ui/UiAssets.h"
#include "ui/WireView.h"

#include <array>
#include <functional>
#include <memory>
#include <vector>

namespace cymbalis::ui
{
class VelocityMapWindow; // Cymbalis's (shared/cymbal_ui), the CYMBAL tab's VELOCITY MAP
}

namespace tympanis::ui
{

class Knob;
class HeadControl;
class DropdownBox;
class NoteBox;
class TabButton;
class TuneRow;
class FooterButton;
class MiniSwitch;
class FinishButton;
class PresetBox;
class VelocityMapWindow;
class LugsPage;
class CymbalTab;
class PoseBox;
struct EditTarget;

class Content final : public juce::Component, private juce::Slider::Listener
{
public:
    explicit Content (TympanisProcessor& p);
    ~Content() override;

    enum Page
    {
        drumPage = 0,
        kitPage = 1,
        tuningPage = 2,
        settingsPage = 3,
        cymbalPage = 4     // CYMBAL: the selected kit cymbal (Cymbalis's cymbal page; Kris, 2026-12-09)
    };
    // repaintAll: false where only what the caller repaints changes (a drum played on the KIT page)
    void showPage (int page, bool repaintAll = true);
    // fromPlay: selected by playing it on the KIT page: not highlighted there (Kris, 2026-11-28)
    void selectDrum (int drum, bool fromPlay = false);
    // The CYMBAL tab's kit cymbal (one with a preset; the processor keeps it with the session)
    void selectKitCymbal (int kitCymbal);
    // The KIT page: a kit cymbal played (clicked: true) there; what SELECTED shows (-1: the drum)
    void showKitCymbal (int kitCymbal, bool clicked);
    int kitShownCymbalForTest() const noexcept { return kitShownCymbal; }
    WireView& kitViewForTest() const { return *kitView; }
    CymbalTab& cymbalTabForTest() const { return *cymbalTab; }
    void openCymbalMenuForTest() { openCymbalMenu(); }
    void openDrumMenuForTest() { openDrumMenu(); }
    void selectDrumForTest (int d) { selectDrum (d); }
    tympanis::Pose poseOfCymbalForTest (int k) const { return poseOf ({ SelKind::cymbal, k }); }
    tympanis::Pose poseOfDrumForTest (int d) const { return poseOf ({ SelKind::drum, d }); }
    // every drum, kit cymbal drawn and hi-hat pedal with its pose as the edit mode reads it
    std::vector<std::pair<juce::String, tympanis::Pose>> posesForTest() const
    {
        std::vector<std::pair<juce::String, tympanis::Pose>> v;
        for (int d = 0; d < tympanis::kMaxDrums; ++d)
            if (processor.drumActive (d)) v.push_back ({ processor.drumInfo (d).name, poseOf ({ SelKind::drum, d }) });
        for (int k = 0; k < tympanis::kNumKitCymbals; ++k)
            if (processor.isKitCymbalOn (k) && processor.getKitCymbalPreset (k) >= 0)
            {
                v.push_back ({ "cymbal " + juce::String (k + 1), poseOf ({ SelKind::cymbal, k }) });
                v.push_back ({ "pedal " + juce::String (k + 1), poseOf ({ SelKind::pedal, k }) });
            }
        return v;
    }
    // SETTINGS' MIDI MAP: its kit cymbals' boxes ((kit cymbal, slot); slot -1 the pedal CC), one's menu
    std::vector<std::pair<int, int>> cymGridCellsForTest() const { return gridCymCells; }
    void openCymGridMenuForTest (size_t box) { openCymGridMenu (box); }
    juce::Component* popupForTest() const { return popup.get(); }
    // a scrolling list open (ScrollList): scrolled to y if y >= 0; its offset (0 when the popup does not scroll)
    int popupScrollForTest (int y = -1);
    void setSettingsScrollForTest (int y) { setSettingsScroll (y); }
    void setEditingForTest (bool on, bool above, int side = 0) { editAbove = above; editSide = above ? 0 : side; setEditing (on); layoutEdit(); }
    // test hook: the PAN knob's label as while WIDTH is dragged (WIDTH n%), or not
    void showWidthDragForTest (bool on) { draggingKnob = on ? panKnobIndex() : -1; draggingWidth = on; repaint(); }
    juce::Slider& widthSliderForTest() { return widthSlider; }
    void openAddMenuForTest() { openAddMenu(); }
    void openFinishMenuForTest() { openFinishMenu(); }
    // The CYMBAL tab's VELOCITY MAP window (Cymbalis's), for the selected kit cymbal: open or closed (on the CYMBAL tab only).
    void setCymbalMapOpen (bool open);
    bool cymbalMapOpen() const noexcept { return cymbalMapIsOpen; }
    void openEditSelMenuForTest() { openEditSelMenu(); }
    void editDragForTest (double dx, double dy, double dz, double dt, double df = 0, double ds = 0) { editDragStart(); editDrag (dx, dy, dz, dt, df, ds); }
    void selectHatPedalForTest (int k) { selectHatPedal (k); }
    void clickForTest (int kind, int index, bool shift) { shiftForTest = shift; editClick ({ (SelKind) kind, index }); shiftForTest = false; }
    void deleteSelectedForTest() { editDelete(); }
    void selectAllForTest() { selectAll(); }
    void addEntryForTest (int id) { addDrumEntry (id); }
    void addCymbalForTest (int preset) { addCymbal (preset); }
    void duplicateForTest() { editDuplicate(); }
    void deleteForTest() { editDelete(); }
    void refreshForTest() { refresh(); }
    void setFinish (int finish); // 0 green, 1 natural maple
    // The DRUM page's VELOCITY MAP window (Kris, 2026-12-06): VELOCITY MAP  > opens it in the drum's place
    void setVelocityMapOpen (bool open);
    bool velocityMapOpen() const noexcept { return velMapOpen; }
    juce::Component* velocityMapWindowForTest() const;   // tools/modalis_snapshot: drives it with the mouse
    cymbalis::ui::VelocityMapWindow* cymbalMapWindowForTest() const { return cymbalMapWindow.get(); }   // tools/modalis_snapshot: its tabs
    // tools/modalis_snapshot: a hit lit on the open map's graphs, as if it had played ageSeconds ago
    void showVelocityMapHitForTest (int velocityIn, float played, float rpos, bool hasPosition, double ageSeconds);

    // Called by the editor's timer: hits, notes learnt on the audio thread, the LEARN pulse.
    void refresh();

    // For tools/modalis_snapshot: a hit on a row as if it had just played (ageSeconds ago), and
    // the page's wireframe view (SETTINGS: the green one's).
    // rpos, angle: where it landed (radius / the head's, rad round from where it was aimed); rpos < 0:
    // not known (the drum's Strike Position, any angle near the drummer)
    void showHit (int row, float velocity, double ageSeconds = 0.0, float rpos = -1.0f, float angle = 0.0f);
    WireView* wireView (int page) const;

    void paint (juce::Graphics& g) override;
    void paintOverChildren (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override;
    void setSettingsScroll (int y);   // the SETTINGS page scrolled down by y design units (clamped)
    int settingsScrollMax() const;

private:
    struct KnobSpec
    {
        const char* suffix; // the drum's parameter (<drum key>_<suffix>), or a whole parameter ID
        bool perDrum;
        juce::Point<float> centre;
        const char* label;
        const char* leftEnd;
        const char* rightEnd;
        bool bipolar;
    };

    void sliderValueChanged (juce::Slider*) override;
    void sliderDragStarted (juce::Slider*) override;
    void sliderDragEnded (juce::Slider*) override;

    void attachDrum();
    void layoutTuningRows();
    // the TUNING rows the selected drum has (Kris, 2026-12-05: a row that does nothing on a drum is
    // left out, not greyed): the per-drum rows (kDrumTuneSpecs order), HOOPS, HEADS
    std::array<bool, 5> drumRowShown {};
    bool hoopsShown = false, tomHoopsShown = false, headsShown = false;
    std::array<bool, tympanis::kMaxDrums> shownKickSmall {};   // the bass drums' Size at 18", as drawn
    juce::Rectangle<int> knobLabelArea (int knob) const;
    void showPopup (std::unique_ptr<juce::Component> panel, juce::Rectangle<int> bounds, std::function<void()> onClose);
    void closePopup();
    void openDrumMenu();
    void openChannelMenu();
    void openNoteMenu (int box);
public:
    void openGridMenu (int row); // the SETTINGS grid's note menu for a row (public for the snapshot tool)
    void openPresetMenuForTest() { openPresetMenu(); }
private:
    void resetParams (bool wholeKit);
    bool drumModified() const;
    juce::String paramId (const char* suffix) const;

    void paintCommon (juce::Graphics& g);
    void paintDrumPage (juce::Graphics& g);
    void paintKitPage (juce::Graphics& g);
    void paintTuningPage (juce::Graphics& g);
    void paintSettingsPage (juce::Graphics& g);
    void paintSettingsContent (juce::Graphics& g);   // the page's content, before scrolling
    void paintCymbalPage (juce::Graphics& g);
    void openCymbalMenu();
    juce::Rectangle<int> rowLabelArea (int box) const;

    TympanisProcessor& processor;
    Assets assets;
    int page = kitPage;
    int drum = 8;

    std::unique_ptr<WireView> drumView, kitView, smallView;
    std::array<std::unique_ptr<TabButton>, 5> tabs;
    std::unique_ptr<DropdownBox> drumBox, channelBox;
    juce::Path logoPath;
    // The header's title and subtitle, drawn here rather than painted into the background (Kris,
    // 2026-12-08), so the name can change without new artwork: kHeaders in PluginEditor.cpp, one per
    // kind of page (Kris, 2026-12-31: MODALIS, TYMPANIS on the DRUM page, CYMBALIS on the CYMBAL tab).
    // One run per word, each filled with its part of its line's left-to-right gradient.
    struct TitleRun { juce::Path path; juce::Colour c0, c1; float x0 = 0, x1 = 0; };
    std::array<std::vector<TitleRun>, 3> titleRuns;
    void buildTitle();
    void paintTitle (juce::Graphics&) const;

    // DRUM page
    std::array<KnobSpec, 5> knobSpecs;
    std::array<std::unique_ptr<Knob>, 5> knobs;
    std::array<std::unique_ptr<juce::SliderParameterAttachment>, 5> knobAttachments;
    int draggingKnob = -1;
    // the drum's WIDTH inside the PAN knob (Kris, 2026-12-27, mockup WIDTH_in_PAN E): a hidden slider bound to
    // <key>_width, driven by a drag inside the PAN knob's rings; while it is dragged the PAN label reads WIDTH n%
    juce::Slider widthSlider;
    std::unique_ptr<juce::SliderParameterAttachment> widthAttachment;
    bool draggingWidth = false;
    int panKnobIndex() const;
    std::unique_ptr<HeadControl> headControl;   // STRIKE POSITION / BEATER HEIGHT and HIT VARIATION on the head, under the drum
    void placeHeadControl();
public:
    HeadControl& headControlForTest() { return *headControl; }
    // STRIKE POSITION: what a press on the dot (false) or Hit Variation's handle (true) takes: 0 the dot, 1 the handle
    int headPressForTest (bool atHandle) const;
    void setLugsOpenForTest (bool open) { setLugsOpen (open); }
private:
    static constexpr int kMaxRows = 3;
    std::array<std::unique_ptr<NoteBox>, kMaxRows> noteBoxes;
    std::vector<int> drumRows; // the selected drum's rows (kRows indices), shown in this order
    std::array<int, kMaxRows> shownNotes {};
    std::unique_ptr<FooterButton> tuneButton, velMapButton;
    std::unique_ptr<VelocityMapWindow> velMapWindow;
    bool velMapOpen = false;
    // the LUGS page (docs/LUGS.md): LUGS  > at the end of the TUNING page's LUG DETUNE row (the toms), the page in the
    // rows' place while open
    std::unique_ptr<FooterButton> lugsButton;
    std::unique_ptr<LugsPage> lugsPage;
    bool lugsOpen = false;
    void setLugsOpen (bool open);

    // SETTINGS page: the two finishes, each a box with Tom 3 drawn in it; a click chooses
    int finish = 0;
    // SETTINGS page: the MIDI MAP: a note box per row in a grid (drums down, articulations
    // across), the PRESET box and SAVE AS... (Kris, 2026-11-26, mockups approved)
    std::vector<std::unique_ptr<NoteBox>> gridBoxes;
    std::vector<int> shownGridNotes;
    // the MIDI MAP's kit cymbals (Kris, 2026-12-14): a row per kit cymbal that plays, a note box per row of its
    // preset, the hi-hat's pedal CC in its RIM column
    std::vector<std::unique_ptr<NoteBox>> gridCymBoxes;
    std::vector<std::pair<int, int>> gridCymCells;   // (kit cymbal, slot) of each box; slot -1: the pedal CC
    std::vector<int> shownCymNotes;
    std::vector<int> shownCymSig;                    // each kit cymbal's preset while on (-1 off): the rows follow it
    std::vector<int> cymbalSignature() const;
    void openCymGridMenu (size_t box);
    std::vector<int> gridCymbals() const;            // the kit cymbals listed, in kit order
    int cymBlockY() const;                           // the CYMBAL header's top
    int cymRowY (int index) const;                   // the index-th listed kit cymbal's row
    static int cymCellX (int slot);                  // a slot column's centre
    std::unique_ptr<PresetBox> presetBox;
    std::unique_ptr<FooterButton> saveAsButton;
    // SETTINGS: the VELOCITY section under MIDI MAP (Kris, 2026-11-30, mockup 2): each drum's VELOCITY
    // SENSITIVITY (RIM SHOT AT 120+ beside it until 2026-12-06: the velocity map's threshold now)
    // The SETTINGS page scrolls under the header: its components sit in settingsPane, which clips
    // them at its edges; each one's place on the unscrolled page (design units)
    std::unique_ptr<juce::Component> settingsPane;
    std::vector<std::pair<juce::Component*, juce::Rectangle<int>>> settingsItems;
    int settingsScroll = 0;
    int scrollGrab = -1;   // dragging the scroll bar: where the thumb was grabbed (design units), or -1
    void addSettingsItem (juce::Component& c, juce::Rectangle<int> pageBounds);
    void layoutSettings();
    juce::Rectangle<float> scrollThumb() const;
    juce::Rectangle<int> onSettingsPage (const juce::Component& c) const;   // its bounds in this component
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String shownMapText, shownOwnChannels;
    int gridRowY (int drum) const;
    static int gridCellX (int column);
    juce::Rectangle<int> gridCell (int row) const;
    // The kit builder: the drums' rows on SETTINGS follow the kit (a drum's place among the active
    // slots; the VELOCITY band and the page's height below the MIDI MAP's rows).
    int drumRank (int d) const;
    int settingsHeight() const;
    void buildKitItems();       // the MIDI MAP's note boxes and VELOCITY's sliders for the kit now
    void kitChanged();          // the processor's kit changed (kitVersion): the drawings, lists and rows
    void pushKit();             // this editor's kit to the drawings (wire::setKit; shared by every editor)
    static const void* wireOwner;
    int shownKitVersion = -1;
    std::vector<std::string> shownSlotSig;   // the kit's drums as last built (a move alone: the drawings only)
    std::vector<std::string> slotSignature() const;

    // The kit builder's edit mode (the KIT page; mockups KB_A .. KB_D, approved 2026-12-10)
    bool editing = false, editAbove = false;
    int editSide = 0;   // the side views: -1 LEFT, +1 RIGHT, 0 BEHIND (or ABOVE)
    std::unique_ptr<FooterButton> editKitButton, doneButton, behindButton, aboveButton, leftButton, rightButton, addButton, finishButton, deleteButton, duplicateButton,
        saveKitButton, loadKitButton;
    std::unique_ptr<DropdownBox> editSelBox;
    std::array<std::unique_ptr<PoseBox>, 7> poseBoxes;   // the pose, then DRAWN SIZE
    std::unique_ptr<juce::Component> planView, handles, sideGrid;
    tympanis::Pose dragStartPose;
    juce::String shownCounts;
    void buildEditMode();
    void setEditing (bool on);
    void layoutEdit();
    void refreshEdit();
    void paintEditPanel (juce::Graphics& g);
    int kitCymbalsShown() const;
    tympanis::Pose selectedPose() const;
    void setSelectedPose (const tympanis::Pose& p);
    void editDragStart();
    void editDrag (double dx, double dy, double dz, double dTurn, double dForward = 0, double dSideways = 0);
    int editPedal = -1;          // a hi-hat's pedal selected (its kit cymbal), or -1
    void selectHatPedal (int kitCymbal);
    // The edit mode's selection (SHIFT-click, mockup KB_F): the one the handles are on (the drum, cymbal
    // or pedal selected) and the others with it.
    enum class SelKind { drum, cymbal, pedal };
    struct Sel
    {
        SelKind kind;
        int index;
    };
    std::vector<Sel> extraSel;
    std::vector<tympanis::Pose> dragStarts;   // the others' poses when the drag started
    bool shiftForTest = false;
    Sel leadSel() const;
    tympanis::Pose poseOf (Sel s) const;
    void setPoseOf (Sel s, const tympanis::Pose& p);
    void editClick (Sel s);
    void selectAll();
    void editSetSize (double size);   // DRAWN SIZE for every one selected
    EditTarget drawnOf (Sel s, EditTarget t) const;
    bool keyPressed (const juce::KeyPress& key) override;
    EditTarget targetOf (Sel s) const;
    int addCymbalAt (int preset, const tympanis::Pose& p);
    void openAddMenu();
    void openFinishMenu();
    void addDrumEntry (int id);
    void addCymbal (int preset);
    void openEditSelMenu();
    void replaceWithEntry (int id);
    void editDelete();
    void editDuplicate();
    void saveKit();
    void loadKit();
    void openPresetMenu();
    void saveMapAs();
    void loadMap();
    void loadMapFile (const juce::File& f);
    juce::String ownChannelsText() const; // the drums on their own channel, for the MIDI MAP band

    // CYMBAL page: Cymbalis's cymbal page for the selected kit cymbal (its groups placed here), the
    // CYMBAL box (the kit cymbal's preset; its list: the presets of its type), the line under it and
    // VELOCITY MAP  >, which opens Cymbalis's VELOCITY MAP window over the cymbal
    std::unique_ptr<CymbalTab> cymbalTab;
    std::unique_ptr<DropdownBox> cymbalBox;
    std::unique_ptr<FooterButton> cymbalVelMapButton;
    std::unique_ptr<cymbalis::ui::VelocityMapWindow> cymbalMapWindow;
    bool cymbalMapIsOpen = false;
    int shownCymbalPreset = -2;
    int kitHitCymbal = -1; // the KIT page: the kit cymbal last played since the last refresh()
    // The KIT page's SELECTED: the kit cymbal last played or clicked there (-1: the drum), and the
    // kit cymbal and preset it was painted with
    int kitShownCymbal = -1, kitShownKey = -1;
    void setKitShown (int kitCymbal);

    // TUNING page
    std::vector<std::unique_ptr<TuneRow>> drumTuneRows;
    std::unique_ptr<TuneRow> snaresRow, wireRow; // the Snares switch and Wire Tension (snares only)
    std::unique_ptr<TuneRow> hoopsRow;           // the Snare's HOOPS switch (the Snare only)
    std::unique_ptr<TuneRow> headsRow;           // HEADS, STANDARD / CALFTONE: last in every drum's section
    std::unique_ptr<TuneRow> tomHoopsRow;        // the toms' HOOPS, DIE-CAST / PURPLEHEART, above HEADS
    std::unique_ptr<TuneRow> beaterRow;          // a bass drum's BEATER, PLASTIC / FELT, under HEADS
    std::unique_ptr<TuneRow> kickSizeRow;        // a bass drum's SIZE switch, 22" / 18"
    std::array<std::unique_ptr<TuneRow>, 2> kitTuneRows;
    std::unique_ptr<FooterButton> resetDrumButton, resetAllButton;
    bool shownModified = false;

    // Popup: a transparent layer that closes it on any click outside, and the panel.
    std::unique_ptr<juce::Component> popupLayer;
    std::unique_ptr<juce::Component> popup;
    std::function<void()> popupClosed;

    // Hits: each row lit until its hit's flash ends (0.25 + 0.25 v seconds).
    std::array<double, tympanis::kMaxDrums * tympanis::kArtsPerDrum> litUntilMs {};
    std::array<bool, tympanis::kMaxDrums * tympanis::kArtsPerDrum> lit {};
    int shownChannel = -1;
    std::array<double, tympanis::kMaxDrums> shownDepthOff {}; // Size on Toms 1-4, inches off the drawn depth
    std::array<bool, tympanis::kMaxDrums> shownSnaresOff {};  // the SNARES switches off (all on to start)
    std::array<bool, tympanis::kMaxDrums> shownWoodHoops {};  // HOOPS on wood (the Snare, the toms)
    std::array<bool, tympanis::kMaxDrums> shownCalf {}, shownFelt {};  // HEADS at CALFTONE, BEATER at FELT
    std::array<wire::LugTurns, tympanis::kMaxDrums> shownLugTurns {};  // the toms' lug turns, tinting their heads
    int kitHitDrum = -1; // the KIT page: the drum last played since the last refresh()
    int shownLearn = -1;
    double learnStartMs = 0.0;
};

} // namespace tympanis::ui

class TympanisEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit TympanisEditor (TympanisProcessor&);
    ~TympanisEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    tympanis::ui::Content& content() noexcept { return *contentComponent; }

private:
    void timerCallback() override;

    class ResizerLookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        void drawCornerResizer (juce::Graphics&, int w, int h, bool isMouseOver, bool isMouseDragging) override;
    };

    TympanisProcessor& processorRef;
    ResizerLookAndFeel resizerLookAndFeel;
    bool sizeIsSet = false;
    std::unique_ptr<tympanis::ui::Content> contentComponent;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TympanisEditor)
};
