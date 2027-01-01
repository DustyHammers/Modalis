#pragma once

#include "CymbalOutput.h"
#include "DrumSettings.h"
#include "KitCymbals.h"
#include "KitMap.h"
#include "VelocityMap.h"
#include "dsp/Engine.h"
#include "dsp/Lugs.h"
#include "JobPool.h"

// The cymbals: Cymbalis's instrument layer (third_party/cymbalis/shared/cymbal)
#include "CymbalInstrument.h"
#include "NoteMap.h"
#include "PresetLibrary.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <memory>
#include <vector>

class TympanisProcessor : public juce::AudioProcessor
{
public:
    TympanisProcessor();
    ~TympanisProcessor() override;

    // The packs' folders (docs/BUILDS.md, "Packs in the bundle"): the plugin reads its drums' kit and the kit cymbals'
    // presets from its own bundle's Contents/Resources/kit and /presets. A tool that links the processor runs outside
    // a bundle: it sets its build's folders here once, before it makes a processor (MODALIS_TOOL_KIT_DIR and
    // MODALIS_TOOL_PRESETS_DIR, CMakeLists.txt). The plugin never calls it.
    static void setPackFoldersForTools(std::string kitFolder, std::string presetsFolder, std::string tuningFolder = {});
    // The tuning files read from the bundle's Contents/Resources/tuning when this instance was made (Cymbalis's
    // bundle_tuning: each kit cymbal's preset plays a file's tuning over its bake; Cymbalis's docs/TUNING.md,
    // "Tuning files in the bundle"): the files applied and those refused ("<file>: <why>"). A tool reads none unless it
    // gave setPackFoldersForTools a tuning folder.
    const std::vector<std::string>& bundleTuningApplied() const noexcept { return tuningApplied; }
    const std::vector<std::string>& bundleTuningRefused() const noexcept { return tuningRefused; }

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override { renderPool.release(); }
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // MIDI map (session state; Kris, 2026-11-26): a note per row and a channel per drum.
    // setMidiChannel sets every drum's channel (SETTINGS: it overrides all; the kit cymbals' channels
    // are each set on their own, Kris 2026-12-08); getMidiChannel is the channel last set for all of
    // them. setDrumChannel sets one drum's (the DRUM page). A note on a channel belongs to at most
    // one drum row: setting a row's note, or moving a drum to a channel, sets any other drum row with
    // that note on that channel to none (when every drum is moved at once, the first row in kRows
    // order keeps it). The kit cymbals' notes are Cymbalis's, apart from this rule.
    int getMidiChannel() const { return midiChannel.load(); }
    void setMidiChannel(int ch);
    int getDrumChannel(int drum) const { return drumChannels[(size_t) drum].load(); }
    void setDrumChannel(int drum, int ch);
    int getRowNote(int row) const { return rowNote((size_t) row).load(); }
    void setRowNote(int row, int note);

    // MIDI map files (JSON text, version 2; docs/PLUGIN.md "MIDI maps"): the whole kit's MIDI. The
    // drums' notes, the channel set for all and each drum's channel; each kit cymbal's channel, pedal
    // CC and notes in both note sets, under Cymbalis's session keys (not its preset, on, sticks,
    // chain switches or five values: the kit's sound, not its MIDI). mapToJson is the map now;
    // applyMapJson sets it from such text (false, nothing changed, when it is not a Modalis MIDI
    // map); a version 1 map (drums only, from before the kit cymbals) sets every kit cymbal to its
    // default MIDI. The map's name is shown in the SETTINGS PRESET box: "General MIDI" or the file's
    // name; mapModified is true when the map now differs from the one loaded or saved under that name.
    juce::String mapToJson() const;
    bool applyMapJson(const juce::String& json);
    static juce::String generalMidiJson();                  // the default kit's
    juce::String generalMidiJsonNow() const;                 // the kit's as it is (added drums too)
    void useGeneralMidi();                                   // the drums' notes on channel 10, the kit cymbals' default MIDI; named General MIDI
    bool saveMapFile(const juce::File& f);                   // and names the map after it
    bool loadMapFile(const juce::File& f);
    juce::String mapName() const;
    juce::File mapFile() const;                              // none for General MIDI
    bool mapModified() const;

    // The kit cymbals (KitCymbals.h; Kris, 2026-12-08): ten, each a cymbalis::CymbalInstrument, all
    // sharing one preset library, each with its own cymbalis::NoteMap, so its MIDI works exactly as in
    // Cymbalis. Session state, not parameters: whether each is on, its preset (an index into
    // cymbalis::kPresets, -1 none), its note map's settings (its MIDI channel, the note of each row of
    // each note set, the sticks of each preset, the hi-hat pedal's CC), its sizzle-chain switch per
    // preset and its five values (CymbalValue). A row's note, stick and chain switch here are those
    // of the kit cymbal's preset (the first preset's while it has none). Set on the message thread;
    // the audio thread reads them at each block. docs/PLUGIN.md, "The kit cymbals".
    bool isKitCymbalOn(int k) const { return cymbals[(size_t) k].on.load(); }
    void setKitCymbalOn(int k, bool on) { cymbals[(size_t) k].on.store(on); }
    int getKitCymbalPreset(int k) const { return cymbals[(size_t) k].preset.load(); }
    void setKitCymbalPreset(int k, int preset);              // -1: none (an on kit cymbal without one plays nothing)
    juce::String getKitCymbalPresetError(int k) const;       // why its preset plays nothing (empty: it plays)
    int getKitCymbalChannel(int k) const { return cymbals[(size_t) k].noteMap->midiChannel(); }
    void setKitCymbalChannel(int k, int ch) { cymbals[(size_t) k].noteMap->setMidiChannel(ch); }
    int getKitCymbalNote(int k, int row) const;              // -1: none
    void setKitCymbalNote(int k, int row, int note);         // the note set of its preset (the cymbals share one, the hi-hat has its own)
    int getKitCymbalPresetNote(int k, int preset, int row) const;        // a row's note in a given preset's note set
    void setKitCymbalPresetNote(int k, int preset, int row, int note);   // -1: none
    void resetKitCymbalMidi(int k);                          // its default MIDI: its channel (KitCymbals.h), CC 1, Cymbalis's notes in both note sets
    cymbalis::Stick getKitCymbalStick(int k, int row) const;
    void setKitCymbalStick(int k, int row, cymbalis::Stick stick); // TIP or SHOULDER, kept per preset, on a row its preset offers the choice on
    bool getKitCymbalChain(int k) const;
    void setKitCymbalChain(int k, bool on);                  // its preset's switch (each preset keeps its own)
    float getKitCymbalValue(int k, tympanis::CymbalValue v) const { return cymbals[(size_t) k].values[(size_t) v].load(); }
    // A kit cymbal's WIDTH inside its PAN knob (Cymbalis #145, with the pin move to 01a805a): 0 (mono) .. 1 (as it plays,
    // the default) .. 2, in steps of 1 %; session state, not a host parameter, saved only when not 1.
    float getKitCymbalWidth(int k) const noexcept { return cymbals[(size_t) k].width.load(); }
    void setKitCymbalWidth(int k, float w) noexcept { cymbals[(size_t) k].width.store(juce::jlimit(0.0f, 2.0f, (float) juce::roundToInt(w * 100.0f) / 100.0f)); }
    void setKitCymbalValue(int k, tympanis::CymbalValue v, float x);
    int getKitCymbalPedalCc(int k) const { return cymbals[(size_t) k].noteMap->pedalCc(); }
    void setKitCymbalPedalCc(int k, int cc) { cymbals[(size_t) k].noteMap->setPedalCc(cc); }
    // The CHOKE (Cymbalis #135, live-engine decision 46): a hand on the cymbal, held by a MIDI CC (CC 1 by default, any
    // CC, read on every channel), on every preset with a CHOKE row (cymbalis::presetHasChoke); its note map's.
    int getKitCymbalChokeCc(int k) const { return cymbals[(size_t) k].noteMap->chokeCc(); }
    void setKitCymbalChokeCc(int k, int cc) { cymbals[(size_t) k].noteMap->setChokeCc(cc); }
    // The jingle rings (Cymbalis #134, live-engine decision 45): PRIMAL STACK's china and hats, off by default; the
    // CYMBAL tab's JINGLES panel switches them, the KIT page draws them while on.
    bool kitCymbalPresetHasJingles(int k, int preset) const { return cymbals[(size_t) k].instrument->presetHasJingles(preset); }
    bool getKitCymbalJinglesOn(int k, int preset, int ring) const { return cymbals[(size_t) k].instrument->jinglesOn(preset, ring); }
    void setKitCymbalJinglesOn(int k, int preset, int ring, bool on) { cymbals[(size_t) k].instrument->setJinglesOn(preset, ring, on); }
    float getKitCymbalJingleShake(int k, int ring, int pair) const noexcept { return cymbals[(size_t) k].instrument->jingleShake(ring, pair); }
    // MIDI learn, as in Cymbalis: the next note-on on the kit cymbal's channel goes to this row of its preset.
    void startKitCymbalLearn(int k, int row) { cymbals[(size_t) k].noteMap->startMidiLearn(row); }
    void cancelKitCymbalLearn(int k) { cymbals[(size_t) k].noteMap->cancelMidiLearn(); }
    int getKitCymbalLearnRow(int k) const { return cymbals[(size_t) k].noteMap->midiLearnSlot(); }
    void resetKitCymbals();                                  // the default kit cymbals
    // What the CYMBAL tab shows of a kit cymbal (Cymbalis's cymbal page, docs/UI.md), as Cymbalis's
    // shell gives it for its one cymbal: a row's stick box (the stick it shows, whether it offers a
    // choice), its preset's sizzle chain (whether the preset has one, its switch) and the instrument's
    // own values for the drawing, published by the audio thread: the hi-hat's smoothed opening (0 closed
    // to 1 open) and the chain's envelope.
    cymbalis::Stick getKitCymbalShownStick(int k, int row) const { return cymbals[(size_t) k].noteMap->shownStick(notePreset(k), row); }
    bool getKitCymbalStickSelectable(int k, int row) const { return cymbals[(size_t) k].noteMap->stickSelectable(notePreset(k), row); }
    bool kitCymbalPresetHasChain(int k, int preset) const { return cymbals[(size_t) k].instrument->presetHasChain(preset); }
    bool getKitCymbalPresetChain(int k, int preset) const { return cymbals[(size_t) k].instrument->chainOn(preset); }
    // the CYMBAL tab's SIZZLE panel's switch (Cymbalis #134), the same switch the session saves (chain_<id>)
    void setKitCymbalPresetChain(int k, int preset, bool on) { cymbals[(size_t) k].instrument->setChainOn(preset, on); }
    float getKitCymbalPedalOpenness(int k) const noexcept { return cymbals[(size_t) k].instrument->pedalOpenness(); }
    float getKitCymbalChainEnvelope(int k) const noexcept { return cymbals[(size_t) k].instrument->chainEnvelope(); }
    // A kit cymbal's VELOCITY MAP for a preset (Cymbalis's, kept by its instrument, saved with its settings), and the
    // preset's tuned EDGE SWELL (the map window's standard swell lane). Message thread.
    cymbalis::CymbalVelocityMap getKitCymbalVelocityMap(int k, int preset) const { return cymbals[(size_t) k].instrument->velocityMap(preset); }
    void setKitCymbalVelocityMap(int k, int preset, const cymbalis::CymbalVelocityMap& m) { cymbals[(size_t) k].instrument->setVelocityMap(preset, m); }
    cymbalis::CymbalInstrument::StandardSwell getKitCymbalStandardSwell(int k, int preset) const noexcept
    {
        return cymbals[(size_t) k].instrument->standardSwell(preset);
    }
    // The hi-hats' pedal values under the VELOCITY MAP's FOOT and SPLASH curves (Cymbalis #152, with the pin move to
    // 01a805a): 0 FOOT RE-ARM %, 1 FOOT AT SHUT ms, 2 SPLASH WINDOW ms, 3 SPLASH REOPEN %, 4 SPLASH SOFTEN dB, as
    // cymbalis::ui::CymbalPageModel::PedalValue. Cymbalis keeps them as its preset's tuning values (CymbalTuning: hh_*); a
    // kit cymbal keeps its own per hi-hat preset, saved with its settings where not its start value (the bundle's tuning
    // file's, else the bake's), applied through its instrument's tuning. Message thread.
    static constexpr int kPedalValues = 5;
    static constexpr const char* kPedalValueKeys[kPedalValues] { "hh_foot_rearm", "hh_foot_shut_ms", "hh_splash_window_ms", "hh_splash_reopen",
                                                                 "hh_splash_soften_db" };
    double getKitCymbalPedalValue(int k, int preset, int v) const;
    void setKitCymbalPedalValue(int k, int preset, int v, double x);
    double kitCymbalPedalStart(int preset, int v) const noexcept { return pedalStart[(size_t) preset][(size_t) v]; }
    // A bow row's tuned EDGE SWELL (each bow row its own since Cymbalis #144: BOW, slot 1, and BOW2, slot 4).
    cymbalis::CymbalInstrument::StandardSwell getKitCymbalStandardSwell(int k, int preset, int slot) const noexcept
    {
        return cymbals[(size_t) k].instrument->standardSwell(preset, slot);
    }

    // Hits for the editor from the kit cymbals: one event per strike, the kit cymbal and what its
    // instrument reports (cymbalis::HitEvent: the row, its stick, a rim strike, the place struck after
    // the blend knobs, the engine velocity; Cymbalis's hit display picks the angle). On the audio
    // thread, after each kit cymbal's block, its instrument's events go into one preallocated
    // single-producer, single-consumer FIFO; when it is full, as when no editor reads it, an event is
    // dropped. The editor takes them on its timer; clearHits() drops these too. A cymbal hit never
    // changes the selected drum.
    struct CymbalHitEvent
    {
        std::int8_t kitCymbal;
        cymbalis::HitEvent hit;
    };
    static constexpr int cymbalHitFifoSize = 64;
    bool popCymbalHit(CymbalHitEvent& e) noexcept;

    // MIDI learn: the next note-on on the row's drum's channel goes to this row (and plays it).
    void startMidiLearn(int row) noexcept { learnRow.store(row); }
    void cancelMidiLearn() noexcept { learnRow.store(-1); }
    int midiLearnRow() const noexcept { return learnRow.load(); }

    // Hits for the editor (the lit rows and the moving heads): one event per strike. The audio
    // thread writes it into a preallocated single-producer, single-consumer FIFO; when the FIFO
    // is full, as when no editor reads it, the event is dropped. The editor takes them on its timer.
    struct HitEvent
    {
        std::int8_t row;   // index into kRows
        float velocity;    // 0..1, as the drum plays it (after its Velocity Sensitivity)
        float rpos = -1;   // where it landed: radius / the head's (< 0: not known)
        float angle = 0;   // and how far round from where it was aimed (rad)
        std::uint8_t velocityIn = 0; // the note's velocity, 1..127 (the VELOCITY MAP window lights it there)
    };
    static constexpr int hitFifoSize = 64;
    bool popHit(HitEvent& e) noexcept;
    void clearHits() noexcept; // the editor, when it opens: drops what waited without one

    // Each drum's VELOCITY MAP (VelocityMap.h; Kris, 2026-12-06): saved with the session, not
    // parameters. Set and read on the message thread; setVelocityMap sanitises the map and fills
    // the tables the audio thread reads at each strike (no locks there). velocityMapVersion counts
    // changes (the editor's window follows a map loaded with a session).
    tympanis::VelocityMap getVelocityMap(int drum) const;
    void setVelocityMap(int drum, tympanis::VelocityMap m);
    int velocityMapVersion() const noexcept { return velMapVersion.load(); }

    // Editor state, saved with the session (not host parameters): the page shown (0 DRUM,
    // 1 KIT, 2 TUNING, 3 SETTINGS), the selected drum (KitMap.h index), the shells' finish (0 British
    // Racing Green, 1 Antique Maple, 2 Brown Fade, 3 Violet Shade: a look, not a sound) and the editor's size (0 x 0: never set).
    int editorPage() const noexcept { return uiPage.load(); }
    void setEditorPage(int p) noexcept { uiPage.store(juce::jlimit(0, 4, p)); }
    int drumFinish() const noexcept { return uiFinish.load(); }
    void setDrumFinish(int f) noexcept { uiFinish.store(juce::jlimit(0, 3, f)); }
    int selectedDrum() const noexcept { return uiDrum.load(); }
    void setSelectedDrum(int d) noexcept { if (drumActive(d)) uiDrum.store(d); }
    // The selected kit cymbal (the CYMBAL tab's; kit cymbal 1 at first), saved with the session as the
    // drum is. A kit cymbal without a preset is never selected: setting one does nothing, and when the
    // selected one has none (a session's) the first with a preset is selected.
    int selectedKitCymbal() const noexcept { return uiCymbal.load(); }
    void setSelectedKitCymbal(int k) noexcept;
    juce::Point<int> editorSize() const noexcept { return { editorWidth.load(), editorHeight.load() }; }
    void setEditorSize(int w, int h) noexcept { editorWidth.store(w); editorHeight.store(h); }

    // The kit's drums (the kit builder, Kris 2026-12-10; claude/modalis-kit-builder-design.md): up to
    // kMaxDrums slots; a drum index is a slot, 0 .. kMaxDrums - 1, and an inactive slot is no drum.
    // The default kit is the 15 drums of kDrums in slots 0 .. 14, each with its own key as its id
    // (so every id, row, map and session matches). A drum's info is its type's, with the slot's key
    // and name and its engine drums (indices into the engine kit). The rows are the active slots'
    // (head, rim shot, side stick as their types have them), in slot order. Changing the drums
    // (add, remove, replace, duplicate, a session, resetKit) builds a new engine kit off the audio
    // thread and swaps it in between blocks. Message thread.
    bool drumActive(int d) const noexcept { return d >= 0 && d < tympanis::kMaxDrums && slotActive[(size_t) d]; }
    const tympanis::DrumInfo& drumInfo(int d) const { return slots[(size_t) d]; }
    int drumCount() const;
    std::vector<int> activeDrumIndices() const;
    const std::vector<tympanis::NoteRow>& rows() const noexcept { return rowsNow; }
    int addDrum(const juce::String& typeKey, const juce::String& name = {});   // its slot, or -1 (the kit is full, or no such type)
    bool removeDrum(int d);
    bool replaceDrum(int d, const juce::String& typeKey);     // another type in its place: its key, name and MIDI channel kept
    int duplicateDrum(int d);                                 // a drum of its type with its settings; -1 when full
    void resetKit();                                          // the default kit, every setting at its default
    int kitVersion() const noexcept { return kitVersionNow.load(); }   // counts changes to the drums and poses (the editor follows)
    // Where each drum and kit cymbal stands (Pose; not placed: the default place). Message thread.
    tympanis::Pose drumPose(int d) const { return d >= 0 && d < tympanis::kMaxDrums ? drumPoses[(size_t) d] : tympanis::Pose {}; }
    void setDrumPose(int d, const tympanis::Pose& p);
    tympanis::Pose kitCymbalPose(int k) const { return k >= 0 && k < tympanis::kNumKitCymbals ? cymbalPoses[(size_t) k] : tympanis::Pose {}; }
    void setKitCymbalPose(int k, const tympanis::Pose& p);
    // A hi-hat kit cymbal's pedal placed on its own (x, y and turn as its heading; not placed: it goes with
    // its hats). Saved with the kit cymbal.
    tympanis::Pose hatPedalPose(int k) const { return k >= 0 && k < tympanis::kNumKitCymbals ? hatPedalPoses[(size_t) k] : tympanis::Pose {}; }
    void setHatPedalPose(int k, const tympanis::Pose& p);
    // The remote hi-hat's cable from under kit cymbal k's hats to its pedal (KitMap.h, HatCable).
    tympanis::HatCable hatCable(int k) const { return k >= 0 && k < tympanis::kNumKitCymbals ? hatCables[(size_t) k] : tympanis::HatCable {}; }
    void setHatCable(int k, const tympanis::HatCable& c);
    // The kit file (SAVE KIT, LOAD KIT): JSON "Modalis kit", version 1. The kit as the session has it:
    // the drums (types, keys, names, settings, poses), the Snare Buzz, the MIDI (map, channels, notes),
    // the velocity maps, the kit cymbals (presets, settings, MIDI, poses) and the finish. Not in it: the
    // Main Volume, the editor's page and size. Loading keeps those.
    juce::String kitFileJson() const;
    bool loadKitJson(const juce::String& json);               // false: not a Modalis kit (nothing changed)
    bool saveKitFile(const juce::File& f) const;
    bool loadKitFile(const juce::File& f);

    bool isKitLoaded() const { return kitLoaded; }
    const juce::String& getLoadError() const { return loadError; }

    // The host parameters: Main Volume and Snare Buzz only (Kris, 2026-12-10).
    juce::AudioProcessorValueTreeState params;
    // A setting by id: a host parameter (main_volume, snare_buzz) or a drum's (`<drum key>_<setting>`,
    // DrumSettings.h; not the host's). parameterRaw: its value as the audio thread reads it. Null: none.
    juce::RangedAudioParameter* parameter(const juce::String& id) const;
    std::atomic<float>* parameterRaw(const juce::String& id) const;
    // every drum setting, drum by drum (sessions, the editor's resets)
    const std::vector<juce::RangedAudioParameter*>& drumSettingList() const noexcept { return drumSettings.all(); }

    // Fixed output gain under the Main Volume parameter: 0.4 (Kris, 2026-11-24: about Cymbalis's
    // loudness; was 0.2). Full-velocity head hits peak near 1.0 in engine units, about -8 dBFS out
    // at 0 dB level, centre pan, and measure -20 to -30 LUFS momentary (a full Nova Ride bow hit
    // in Cymbalis: -25). The four hottest tom rim shots are trimmed (KitMap.h kRowTrims) so no
    // single hit peaks above -3 dBFS.
    static constexpr double kOutputGain = 0.4;
    // Level span from velocity 0 to 127 (as in every render Kris approved).
    static constexpr double kVelRangeDb = 24.0;
    // Level and Main Volume: -60 dB at the bottom of the range means off.
    static constexpr float kLevelMinDb = -60.0f, kLevelMaxDb = 6.0f;
    // Snare Buzz 0 .. 1 x this: the engine's buzz (Kris, 2026-11-29, render 102 D)
    static constexpr double kBuzzScale = 1.1;

    // Test only (tools/modalis_hosttest): render the drums through a pool of `threads` threads,
    // the audio thread included, from the next prepareToPlay; timingSamples > 0 keeps the pool's
    // wake-up delays and caller waits. Not a parameter, not saved with the session, not in the
    // editor: the plugin as shipped renders on one thread (threads 1, no pool). Turning threads
    // on in the plugin is a later step, with Cymbalis's, after tests in hosts.
    void setRenderThreadsForTesting(int threads, int timingSamples = 0) { testThreads = std::max(1, threads); testTimingSamples = timingSamples; }
    dhpool::JobPool& renderPoolForTesting() { return renderPool; }
    // Test only: the loaded kit's data (read only), for engine-level checks.
    const tympanis::KitData* kitDataForTesting() const { return kitData.get(); }
    // Per-lug tuning (docs/LUGS.md): a slot's lugs a head (0: it has no lug model: not a tom), the fundamental's move its
    // lugs make (cents, the LUGS page's PITCH FROM LUGS); solveLugsNow: the turns solved and posted now (the solver does
    // it within 40 ms on its own; host test renders call it after setting turns)
    int lugCount(int d) const;
    bool lugSingleHead(int d) const;   // one head (the gong drum, the octobans, the roto-toms): top lugs only
    float lugFundCents(int d) const;
    // a snare's Wire Tension as the wires feel it: the knob, less kResoWire a turn of its snare-side head's lugs' mean
    // (tighter, crisper; looser, looser); the knob alone with those lugs at 0. Audio thread.
    double wireNow(size_t d) const;
    // drum d's top head lugs' turns as the views tint them (its own turns plus LUG DETUNE's pattern times its amount);
    // returns the lug count (0: no per-lug model). Message thread.
    int lugTurnsShown(int d, float* turns) const;
    void solveLugsNow();
    double drumGlideForTesting(int d) const { return kit->drum(slots[(size_t) d].engine).glideAmt(); }
    // Test only: the cymbals' shared preset library, and a kit cymbal's instrument (its hit events,
    // which the processor never reads, and its state between blocks).
    std::shared_ptr<const cymbalis::PresetLibrary> cymbalLibraryForTesting() const { return cymbalLibrary; }
    cymbalis::CymbalInstrument& kitCymbalInstrumentForTesting(int k) { return *cymbals[(size_t) k].instrument; }
    cymbalis::NoteMap& kitCymbalNoteMapForTesting(int k) { return *cymbals[(size_t) k].noteMap; }
    // Test only: whether a kit cymbal's instrument is called each block (on, or fading out after it was switched off).
    bool kitCymbalActiveForTesting(int k) const { return cymbals[(size_t) k].mode.load() != KitCymbal::Mode::idle; }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    tympanis::DrumSettings drumSettings;
    void makeSlotSettings(size_t d);                  // slot d's settings, for its type, under its key
    void bindSlot(size_t d);                          // drumParams[d] from its settings
    juce::String pid(size_t d, const char* what) const { return juce::String(slots[d].key) + "_" + what; }
    juce::String pid(size_t d, const juce::String& what) const { return juce::String(slots[d].key) + "_" + what; }
    std::vector<tympanis::DrumInfo> activeDrums() const;
    int rimRow(int d) const;                          // drum d's rim shot row, or -1
    void configureKit(tympanis::Kit& kk);             // the engine kit's fixed settings for its drums
    void defaultSlots();                              // the default kit's 15 slots (no engine kit built)
    void setSlot(size_t d, const tympanis::DrumInfo& type, const juce::String& key, const juce::String& name);
    void rebuildKit();                                // a new engine kit and rows for the slots; swapped in
    juce::String freeKey() const;
    int freeNote(int channel) const;
    std::array<tympanis::DrumInfo, tympanis::kMaxDrums> slots {};
    std::array<bool, tympanis::kMaxDrums> slotActive {};
    std::array<std::string, tympanis::kMaxDrums> slotKey, slotName, slotType;
    std::vector<tympanis::NoteRow> rowsNow;
    std::deque<std::string> rowText;                  // the rows' ids and names (stable addresses)
    // held by processBlock (try) and by every kit edit (adding, removing, replacing a drum, a session or kit
    // file): an edit changes the slots, their settings and the audio thread's pointers to them, then rebuilds the
    // kit; recursive, as an edit's rebuild takes it again (Kris, 2026-12-12: REAPER crashed changing a drum)
    std::recursive_mutex structureLock;
    std::atomic<int> kitVersionNow { 0 };
    std::array<tympanis::Pose, tympanis::kMaxDrums> drumPoses {};
    std::array<tympanis::Pose, tympanis::kNumKitCymbals> cymbalPoses {};
    std::array<tympanis::Pose, tympanis::kNumKitCymbals> hatPedalPoses {};
    std::array<tympanis::HatCable, tympanis::kNumKitCymbals> hatCables {};
    juce::ValueTree stateTree() const;                        // the session's state (getStateInformation)
    void applyStateTree(const juce::ValueTree& root);         // a session's state (setStateInformation)
    double preparedRate = 0;
    bool buildingKit = false;
    int preparedBlock = 0;
    void applyParameters();

    std::unique_ptr<tympanis::KitData> kitData;
    std::unique_ptr<tympanis::Kit> kit;   // swapped whole when the kit's drums change (rebuildKit)
    // Per-lug tuning (Kris, 2026-12-25; plugin/dsp/Lugs.h, docs/LUGS.md): each tom's lug model (made with the kit), its
    // lugs' turns (settings <key>_lug_top_N, _lug_bottom_N) and LUG DETUNE's random turns solved off the audio thread
    // (LugSolver: lugSolvePass), the tones posted per slot and handed to its drum by the audio thread (applyParameters)
    struct LugSlot
    {
        tympanis::lugs::Model model;
        std::string modelName;
        int lugs = 0, engine = -1, engineOff = -1;   // a snare's wires-off engine plays the same tones (or modelOff's)
        // a snare's wires-off model solved on its own when its recording has the batter / snare-side pair and the
        // wires-on one doesn't (the main Snare): the shared slots can't be the pair's for one and not the other
        tympanis::lugs::Model modelOff;
        // its settings' values (taken at the kit's build: the solver reads nothing else of the slot)
        std::atomic<float>* detune = nullptr;
        std::array<std::atomic<float>*, tympanis::lugs::kMaxLugs> top {}, bottom {};
        std::vector<double> lastIn;
        bool lastValid = false;
        std::vector<std::unique_ptr<tympanis::lugs::Tones>> keep;   // alive until the drum has moved past them
        std::atomic<const tympanis::lugs::Tones*> post { nullptr }, postOff { nullptr };   // postOff: modelOff's
        std::atomic<bool> fresh { false };
        std::atomic<float> fundCents { 0.0f };
    };
    std::array<LugSlot, tympanis::kMaxDrums> lugSlots;
    std::mutex lugLock;   // held by the solver's pass and by the kit's swap (rebuildKit; after structureLock)
    class LugSolver;
    std::unique_ptr<LugSolver> lugSolver;
    void lugSolvePass();
    void rebuildLugModels();   // with lugLock held: each slot's model for the slots now
    dhpool::JobPool renderPool;       // the drums' pool: only with setRenderThreadsForTesting
    int testThreads = 1, testTimingSamples = 0;
    bool kitLoaded = false;
    // the wires thrown on or off (Drum::throwWires) play only for a Snares switch moved while the plugin plays: not for the
    // values a prepare or a loaded session or kit sets (off until the first block after them has rendered)
    std::atomic<bool> throwArmed { false };
    juce::String loadError;
    std::vector<std::string> tuningApplied, tuningRefused; // the bundle's tuning files (bundleTuningApplied)
    std::array<std::array<double, kPedalValues>, cymbalis::kNumPresets> pedalStart {}; // the hi-hats' start pedal values (getKitCymbalPedalValue)

    struct DrumParams
    {
        std::atomic<float>* tune = nullptr;
        std::atomic<float>* lug = nullptr;
        std::atomic<float>* decay = nullptr;
        std::atomic<float>* strike = nullptr;     // null for the bass drums
        std::atomic<float>* beater = nullptr;     // the bass drums' Beater Height; null for the others
        std::atomic<float>* hitVar = nullptr;     // Hit Variation; null for the bass drums
        std::atomic<float>* size = nullptr;
        std::atomic<float>* shell = nullptr;       // Shell Resonance
        std::atomic<float>* level = nullptr;
        std::atomic<float>* pan = nullptr;
        std::atomic<float>* width = nullptr;   // <key>_width: the drum's image, 0 .. 2 (Kit::setDrumWidth)
        std::atomic<float>* velSens = nullptr;     // read at each strike
        std::atomic<float>* snares = nullptr;      // the Snares On/Off switch, read at each strike; null without one
        std::atomic<float>* wire = nullptr;        // Snare Wire Tension; null without snares
        std::array<std::atomic<float>*, tympanis::lugs::kMaxLugs> resoLugs {};   // a snare's snare-side head's lug turns (wireNow)
        std::atomic<float>* hoops = nullptr;       // Snare Wood Hoops; the Snare only
        std::atomic<float>* heads = nullptr;       // Heads: STANDARD / CALFTONE; null on the gong drum and octobans
        std::atomic<float>* beaterType = nullptr;  // Beater: PLASTIC / FELT; the bass drums only
        bool kick18 = false;                       // a bass drum's Size at 18", as last applied
        float last[13] {};                         // tune, lug, decay, strike, size, wire tension, shell, hoops, snares, beater height, hit variation, heads, beater as last applied
    };
    std::array<DrumParams, tympanis::kMaxDrums> drumParams {};

    // The velocity maps (message thread, under velMapLock) and, for the audio thread, their curves
    // at each velocity 1 .. 127: the strength (0 .. 1, before Velocity Sensitivity), the strike
    // offset, the rim shot's threshold (0 off). strengthOn / strikeOn: false while the curve is
    // standard, so a standard map plays exactly as before it existed.
    struct VelTables
    {
        std::array<std::atomic<float>, 128> strength {};
        std::array<std::atomic<float>, 128> strike {};
        std::atomic<bool> strengthOn { false }, strikeOn { false };
        std::atomic<int> rimFrom { 0 };
    };
    std::array<tympanis::VelocityMap, tympanis::kMaxDrums> velMaps {};
    std::array<VelTables, tympanis::kMaxDrums> velTables {};
    juce::CriticalSection velMapLock;
    std::atomic<int> velMapVersion { 0 };
    std::atomic<float>* buzzParam = nullptr;
    std::atomic<float>* mainParam = nullptr;
    float lastBuzz = -1;
    void applyRowTrims(tympanis::Kit& kk, int drum, double shell);

    std::atomic<int> midiChannel { tympanis::kDefaultMidiChannel };
    std::array<std::atomic<int>, tympanis::kMaxDrums> drumChannels {};
    void clearClashes(int keepRow);                          // other rows with keepRow's note on its channel: none
    // MIDI learn replaces (Kris, 2026-12-14): the note a learn takes is taken from every other drum row and
    // kit cymbal row on its channel, before the block plays (claimLearnedNote, at the block's start).
    void claimLearnedNote(const juce::MidiBuffer& midi) noexcept;
    void clearDrumNotes(int channel, int note) noexcept;                  // every drum row on it: none
    void clearCymbalNotes(int channel, int note, int keepCymbal) noexcept; // every kit cymbal row on it but keepCymbal's
    // the map's name, file and its text when loaded or saved (message thread only)
    juce::String mapNameNow { "General MIDI" }, mapBase;
    juce::File mapFileNow;
    // each slot's rows' notes, by slot and art (Art: head, rim shot, side stick); rowNote(r): row r's
    std::array<std::atomic<int>, tympanis::kMaxDrums * tympanis::kArtsPerDrum> slotNotes {};
    std::array<int, tympanis::kMaxDrums * tympanis::kArtsPerDrum> slotDefaultNotes {};   // RESET DEFAULT's (the rows' defaultNote)
    std::atomic<int>& rowNote(size_t r) { return slotNotes[(size_t) (rowsNow[r].drum * tympanis::kArtsPerDrum + (int) rowsNow[r].art)]; }
    const std::atomic<int>& rowNote(size_t r) const { return slotNotes[(size_t) (rowsNow[r].drum * tympanis::kArtsPerDrum + (int) rowsNow[r].art)]; }
    std::atomic<int> learnRow { -1 };

    // The kit cymbals. The audio thread calls an instrument while its kit cymbal is on (playing) and,
    // after it is switched off while ringing, until the ring has faded (parking: the instrument is
    // switched to another preset, never struck, so the ringing cymbal fades out over 30 ms as at
    // any preset switch, CymbalInstrument::setPreset); then not at all (idle) until it is on again.
    struct KitCymbal
    {
        std::unique_ptr<cymbalis::CymbalInstrument> instrument;
        std::unique_ptr<cymbalis::NoteMap> noteMap; // its MIDI, as Cymbalis's (channel, notes, learn, pedal CC, sticks)
        std::atomic<bool> on { false };
        std::atomic<int> preset { -1 };
        std::array<std::atomic<float>, tympanis::kCymbalValues.size()> values {};
        std::atomic<float> width { 1.0f };   // WIDTH (setKitCymbalWidth)
        // audio thread (mode is read by the test only)
        enum class Mode { idle, playing, parking };
        std::atomic<Mode> mode { Mode::idle };
        int parkPreset = -1;
        bool waitPreset = false;      // back on, its preset not built yet: strikes are dropped until it is
        bool silent = true;           // its instrument's last block was silence (exact zeros)
        juce::AudioBuffer<float> buffer; // 2 x the prepared block, allocated in prepareToPlay
        tympanis::cymbal_output::Stage output;
    };
    std::shared_ptr<const cymbalis::PresetLibrary> cymbalLibrary;
    std::array<KitCymbal, tympanis::kNumKitCymbals> cymbals;
    juce::SmoothedValue<float> cymbalMain { 1.0f };   // Main Volume on the cymbals (20 ms, linear)
    std::vector<float> cymbalMainGains;               // its gain at each sample of a block
    class CymbalLoader;
    std::unique_ptr<CymbalLoader> cymbalLoader;       // calls every instrument's loaderTick every 10 ms
    int notePreset(int k) const { return std::max(0, cymbals[(size_t) k].preset.load()); } // the preset its rows' settings are read for
    void renderCymbals(juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi, int n) noexcept;
    void renderDrums(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi);
    void renderKitCymbal(KitCymbal& c, const juce::MidiBuffer& midi, int from, int len, int total, int nch, float* outL, float* outR) noexcept;
    void writeKitCymbals(juce::ValueTree& root) const;
    void readKitCymbals(const juce::ValueTree& root);
    juce::var kitCymbalsMap() const;                         // the map's "cymbals" part, now
    void applyKitCymbalsMap(const juce::var& part);          // a map's "cymbals" part (none: the default MIDI)
    juce::String upgradedMapBase(const juce::String& base) const; // a version 1 base: with the kit cymbals' MIDI now

    void pushHit(int row, float velocity, float rpos = -1.0f, float angle = 0.0f, int velocityIn = 0) noexcept;
    juce::AbstractFifo hitFifo { hitFifoSize + 1 }; // room for hitFifoSize events
    std::array<HitEvent, hitFifoSize + 1> hitBuffer {};
    void pushCymbalHit(int kitCymbal, const cymbalis::HitEvent& h) noexcept;
    juce::AbstractFifo cymbalHitFifo { cymbalHitFifoSize + 1 };
    std::array<CymbalHitEvent, cymbalHitFifoSize + 1> cymbalHitBuffer {};
    void keepSelectedKitCymbal() noexcept; // the selected one has a preset, if any kit cymbal has one

    std::atomic<int> uiPage { 1 }, uiDrum { 8 };    // the KIT page (Kris, 2026-11-27), Tom 3
    std::atomic<int> uiCymbal { 0 };                // kit cymbal 1
    std::atomic<int> uiFinish { 0 };                // green
    std::atomic<int> editorWidth { 0 }, editorHeight { 0 };

    std::vector<double> left, right;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TympanisProcessor)
};
