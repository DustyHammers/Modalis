#pragma once

#include "KitMap.h"
#include "VelocityMap.h"
#include "dsp/Engine.h"
#include "JobPool.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

class TympanisProcessor : public juce::AudioProcessor
{
public:
    TympanisProcessor();
    ~TympanisProcessor() override = default;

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
    // setMidiChannel sets every drum's channel (SETTINGS: it overrides all); getMidiChannel is the
    // channel last set for all of them. setDrumChannel sets one drum's (the DRUM page). A note on
    // a channel belongs to at most one row: setting a row's note, or moving a drum to a channel,
    // sets any other row with that note on that channel to none (when every drum is moved at
    // once, the first row in kRows order keeps it).
    int getMidiChannel() const { return midiChannel.load(); }
    void setMidiChannel(int ch);
    int getDrumChannel(int drum) const { return drumChannels[(size_t) drum].load(); }
    void setDrumChannel(int drum, int ch);
    int getRowNote(int row) const { return rowNotes[(size_t) row].load(); }
    void setRowNote(int row, int note);

    // MIDI map files (JSON text; docs/PLUGIN.md "MIDI maps"): the notes, the channel set for all
    // and each drum's channel. mapToJson is the map now; applyMapJson sets it from such text
    // (false, nothing changed, when it is not a Tympanis MIDI map). The map's name is shown in the
    // SETTINGS PRESET box: "General MIDI" or the file's name; mapModified is true when the map now
    // differs from the one loaded or saved under that name.
    juce::String mapToJson() const;
    bool applyMapJson(const juce::String& json);
    static juce::String generalMidiJson();
    void useGeneralMidi();                                   // notes and channel 10, named General MIDI
    bool saveMapFile(const juce::File& f);                   // and names the map after it
    bool loadMapFile(const juce::File& f);
    juce::String mapName() const;
    juce::File mapFile() const;                              // none for General MIDI
    bool mapModified() const;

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
    void setEditorPage(int p) noexcept { uiPage.store(juce::jlimit(0, 3, p)); }
    int drumFinish() const noexcept { return uiFinish.load(); }
    void setDrumFinish(int f) noexcept { uiFinish.store(juce::jlimit(0, 3, f)); }
    int selectedDrum() const noexcept { return uiDrum.load(); }
    void setSelectedDrum(int d) noexcept { uiDrum.store(juce::jlimit(0, (int) tympanis::kDrums.size() - 1, d)); }
    juce::Point<int> editorSize() const noexcept { return { editorWidth.load(), editorHeight.load() }; }
    void setEditorSize(int w, int h) noexcept { editorWidth.store(w); editorHeight.store(h); }

    bool isKitLoaded() const { return kitLoaded; }
    const juce::String& getLoadError() const { return loadError; }

    juce::AudioProcessorValueTreeState params;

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

    // Test only (tools/tympanis_hosttest): render the drums through a pool of `threads` threads,
    // the audio thread included, from the next prepareToPlay; timingSamples > 0 keeps the pool's
    // wake-up delays and caller waits. Not a parameter, not saved with the session, not in the
    // editor: the plugin as shipped renders on one thread (threads 1, no pool). Turning threads
    // on in the plugin is a later step, with Cymbalis's, after tests in hosts.
    void setRenderThreadsForTesting(int threads, int timingSamples = 0) { testThreads = std::max(1, threads); testTimingSamples = timingSamples; }
    dhpool::JobPool& renderPoolForTesting() { return renderPool; }
    // Test only: the loaded kit's data (read only), for engine-level checks.
    const tympanis::KitData* kitDataForTesting() const { return kitData.get(); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void applyParameters();

    std::unique_ptr<tympanis::KitData> kitData;
    tympanis::Kit kit;
    dhpool::JobPool renderPool;       // the drums' pool: only with setRenderThreadsForTesting
    int testThreads = 1, testTimingSamples = 0;
    bool kitLoaded = false;
    juce::String loadError;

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
        std::atomic<float>* velSens = nullptr;     // read at each strike
        std::atomic<float>* snares = nullptr;      // the Snares On/Off switch, read at each strike; null without one
        std::atomic<float>* wire = nullptr;        // Snare Wire Tension; null without snares
        std::atomic<float>* hoops = nullptr;       // Snare Wood Hoops; the Snare only
        std::atomic<float>* heads = nullptr;       // Heads: STANDARD / CALFTONE; null on the gong drum and octobans
        std::atomic<float>* beaterType = nullptr;  // Beater: PLASTIC / FELT; the bass drums only
        bool piccolo = false;                      // the Snare's Size at PICCOLO, as last applied
        bool kick18 = false;                       // a bass drum's Size at 18", as last applied
        float last[13] {};                         // tune, lug, decay, strike, size, wire tension, shell, hoops, snares, beater height, hit variation, heads, beater as last applied
    };
    std::array<DrumParams, tympanis::kDrums.size()> drumParams {};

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
    std::array<tympanis::VelocityMap, tympanis::kDrums.size()> velMaps {};
    std::array<VelTables, tympanis::kDrums.size()> velTables {};
    juce::CriticalSection velMapLock;
    std::atomic<int> velMapVersion { 0 };
    std::atomic<float>* buzzParam = nullptr;
    std::atomic<float>* mainParam = nullptr;
    float lastBuzz = -1;
    void applyRowTrims(int drum, double shell);

    std::atomic<int> midiChannel { tympanis::kDefaultMidiChannel };
    std::array<std::atomic<int>, tympanis::kDrums.size()> drumChannels {};
    void clearClashes(int keepRow);                          // other rows with keepRow's note on its channel: none
    // the map's name, file and its text when loaded or saved (message thread only)
    juce::String mapNameNow { "General MIDI" }, mapBase;
    juce::File mapFileNow;
    std::array<std::atomic<int>, tympanis::kRows.size()> rowNotes {};
    std::atomic<int> learnRow { -1 };

    void pushHit(int row, float velocity, float rpos = -1.0f, float angle = 0.0f, int velocityIn = 0) noexcept;
    juce::AbstractFifo hitFifo { hitFifoSize + 1 }; // room for hitFifoSize events
    std::array<HitEvent, hitFifoSize + 1> hitBuffer {};

    std::atomic<int> uiPage { 1 }, uiDrum { 8 };    // the KIT page (Kris, 2026-11-27), Tom 3
    std::atomic<int> uiFinish { 0 };                // green
    std::atomic<int> editorWidth { 0 }, editorHeight { 0 };

    std::vector<double> left, right;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TympanisProcessor)
};
