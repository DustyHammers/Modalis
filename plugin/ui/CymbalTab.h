#pragma once

// The CYMBAL tab's cymbal (docs/UI.md, "CYMBAL"): Cymbalis's cymbal page (third_party/cymbalis/shared/cymbal_ui,
// its docs/CYMBAL_PAGE.md), unchanged, for the selected kit cymbal. This is Modalis's side of it: the
// page's model (cymbalis::ui::CymbalPageModel) over the kit cymbal's state in the processor, the five
// knobs' parameters, the hits routed to it, the fonts and the cymbal area's backdrop. The editor
// (PluginEditor.cpp) places the page's groups, draws the tab's left column, and gives the popup layer.
// Everything here runs on the message thread.

#include "CymbalPage.h" // Cymbalis's (shared/cymbal_ui)
#include "PluginProcessor.h"
#include "UiAssets.h"

#include <array>
#include <deque>
#include <functional>
#include <memory>

namespace tympanis::ui
{

class CymbalTab final : private cymbalis::ui::CymbalPageModel
{
public:
    // The editor's popup layer, in `layer`'s coordinates (the editor's design units): `show` opens a
    // popup at a rectangle and calls the function given when it closes; `close` closes the open one.
    using ShowPopup = std::function<void (std::unique_ptr<juce::Component>, juce::Rectangle<int>, std::function<void()>)>;
    CymbalTab (TympanisProcessor& processor, const Assets& assets, const juce::Component& layer, ShowPopup show,
               std::function<void()> close);
    ~CymbalTab() override;

    cymbalis::ui::CymbalPage& page() noexcept { return *cymbalPage; }

    // The kit cymbal shown (the processor's selected one): set on a new selection. Its learn ends,
    // the hits of the one before go, and the page shows the new one at rest.
    int kitCymbal() const noexcept { return shown; }
    void setKitCymbal (int k);

    // A hit of the kit cymbal shown (the editor routes the processor's cymbal hits here): kept until
    // the page reads it, at most HitFifo::capacity (a full queue drops the new one).
    void addHit (const cymbalis::HitEvent& e);
    // Each hit addHit takes, as it comes (the VELOCITY MAP window lights it).
    std::function<void (const cymbalis::HitEvent&)> onHit;
    // The page's fonts (Cymbalis's VELOCITY MAP window draws with them) and its model.
    const cymbalis::ui::Fonts& pageFonts() const noexcept { return fonts; }

    // On the editor's timer: the knobs follow the kit cymbal's values, then the page's refresh.
    void refresh();

    // The page's groups show while the CYMBAL tab does (CymbalPage::setShown).
    void setShown (bool shown);

    // For the checks (tools/modalis_hosttest, tools/modalis_snapshot): the page's model as the page
    // sees it, and the queued hits.
    cymbalis::ui::CymbalPageModel& model() noexcept { return *this; }
    int queuedHits() const noexcept { return (int) hits.size(); }
    int hitsTaken() const noexcept { return taken; } // every hit addHit kept

    // The knobs' parameters: Modalis's own, no host parameters (the kit cymbals' five values are
    // session state, KitCymbals.h). Range, knob curve, default and readout as Cymbalis's five
    // parameters (its docs/UI_SPEC.md section 9).
    class KnobParameter;

private:
    // cymbalis::ui::CymbalPageModel
    int presetIndex() const override;
    juce::String presetName() const override;
    juce::String presetError() const override;
    int slotNote (int slot) const override { return processor.getKitCymbalNote (shown, slot); }
    void setSlotNote (int slot, int note) override { processor.setKitCymbalNote (shown, slot, note); }
    void startMidiLearn (int slot) override { processor.startKitCymbalLearn (shown, slot); }
    void cancelMidiLearn() override { processor.cancelKitCymbalLearn (shown); }
    int midiLearnSlot() const override { return processor.getKitCymbalLearnRow (shown); }
    cymbalis::Stick shownStick (int slot) const override { return processor.getKitCymbalShownStick (shown, slot); }
    bool stickSelectable (int slot) const override { return processor.getKitCymbalStickSelectable (shown, slot); }
    cymbalis::Stick slotStick (int slot) const override { return processor.getKitCymbalStick (shown, slot); }
    void setSlotStick (int slot, cymbalis::Stick stick) override { processor.setKitCymbalStick (shown, slot, stick); }
    int pedalCc() const override { return processor.getKitCymbalPedalCc (shown); }
    void setPedalCc (int cc) override { processor.setKitCymbalPedalCc (shown, cc); }
    int chokeCc() const override { return processor.getKitCymbalChokeCc (shown); }
    void setChokeCc (int cc) override { processor.setKitCymbalChokeCc (shown, cc); }
    float pedalOpenness() const override { return processor.getKitCymbalPedalOpenness (shown); }
    bool presetHasChain (int preset) const override { return processor.kitCymbalPresetHasChain (shown, preset); }
    bool chainOn (int preset) const override { return processor.getKitCymbalPresetChain (shown, preset); }
    void setChainOn (int preset, bool on) override { processor.setKitCymbalPresetChain (shown, preset, on); }
    bool presetHasJingles (int preset) const override { return processor.kitCymbalPresetHasJingles (shown, preset); }
    bool jinglesOn (int preset, int ring) const override { return processor.getKitCymbalJinglesOn (shown, preset, ring); }
    float jingleShake (int ring, int pair) const override { return processor.getKitCymbalJingleShake (shown, ring, pair); }
    void setJinglesOn (int preset, int ring, bool on) override { processor.setKitCymbalJinglesOn (shown, preset, ring, on); }
    float chainEnvelope() const override { return processor.getKitCymbalChainEnvelope (shown); }
    bool popHit (cymbalis::HitEvent& e) override;
    void clearHits() override { hits.clear(); }
    juce::RangedAudioParameter& knobParameter (KnobId knob) override;
    void showPopup (std::unique_ptr<juce::Component> popup, const juce::Component& from, juce::Rectangle<int> bounds,
                    std::function<void()> onClose) override;
    void closePopup() override { close(); }
    cymbalis::CymbalVelocityMap velocityMap() const override { return processor.getKitCymbalVelocityMap (shown, presetIndex()); }
    void setVelocityMap (const cymbalis::CymbalVelocityMap& m) override { processor.setKitCymbalVelocityMap (shown, presetIndex(), m); }
    cymbalis::CymbalInstrument::StandardSwell standardSwell() const override { return processor.getKitCymbalStandardSwell (shown, presetIndex()); }
    cymbalis::CymbalInstrument::StandardSwell rowStandardSwell (int slot) const override { return processor.getKitCymbalStandardSwell (shown, presetIndex(), slot); }
    bool hasPedalValues() const override { return presetIndex() >= 0 && cymbalis::kPresets[(size_t) presetIndex()].pedal; }
    double pedalValue (PedalValue v) const override { return processor.getKitCymbalPedalValue (shown, presetIndex(), (int) v); }
    double pedalValueBaked (PedalValue v) const override { return processor.kitCymbalPedalStart (presetIndex(), (int) v); }
    void setPedalValue (PedalValue v, double x) override { processor.setKitCymbalPedalValue (shown, presetIndex(), (int) v, x); }
    bool hasPanWidth() const override { return true; }
    float panWidth() const override { return processor.getKitCymbalWidth (shown); }
    void setPanWidth (float w) override { processor.setKitCymbalWidth (shown, w); }

    void showKnobValues(); // the knobs at the kit cymbal's values now

    TympanisProcessor& processor;
    const juce::Component& layer;
    ShowPopup show;
    std::function<void()> close;
    cymbalis::ui::Fonts fonts;
    std::array<std::unique_ptr<KnobParameter>, 5> knobs;
    int shown = 0;
    std::deque<cymbalis::HitEvent> hits;
    int taken = 0;
    std::unique_ptr<cymbalis::ui::CymbalPage> cymbalPage; // last: it reads the model from its constructor on
};

} // namespace tympanis::ui
