#include "CymbalTab.h"

#include <cmath>
#include <limits>

namespace tympanis::ui
{

namespace
{
const juce::String middleDot = juce::String::fromUTF8 ("\xc2\xb7");

// The readouts, as Cymbalis's (its docs/UI_SPEC.md section 9): 100%, +0.0 dB, C / L 35 / R 35,
// BELL 100 · 0 BOW, BOW 100 · 0 EDGE.
juce::String percentText (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; }
juce::String volumeText (float v)
{
    const float r = std::abs (v) < 0.05f ? 0.0f : v; // "+0.0 dB", never "-0.0 dB"
    return (r >= 0.0f ? "+" : "") + juce::String (r, 1) + " dB";
}
juce::String panText (float p)
{
    const int n = juce::roundToInt (std::abs (p) * 100.0f);
    return n == 0 ? juce::String ("C") : (p < 0.0f ? "L " : "R ") + juce::String (n);
}
juce::String blendText (float v, const char* left, const char* right)
{
    const int r = juce::roundToInt (v * 100.0f);
    return juce::String (left) + " " + juce::String (100 - r) + " " + middleDot + " " + juce::String (r) + " " + right;
}

// The knob's range: linear, except Volume's curve, dB = 6 - 66 (1 - p)^2 for knob position p (0 dB at
// p = 0.70).
juce::NormalisableRange<float> knobRange (CymbalValue v)
{
    const auto& info = kCymbalValues[(size_t) v];
    if (v != CymbalValue::volumeDb)
        return { info.min, info.max };
    return { info.min, info.max, [] (float, float, float p) { return 6.0f - 66.0f * (1.0f - p) * (1.0f - p); },
             [] (float, float, float db) { return 1.0f - std::sqrt (juce::jlimit (0.0f, 66.0f, 6.0f - db) / 66.0f); } };
}

juce::AudioParameterFloatAttributes knobText (CymbalValue v)
{
    juce::AudioParameterFloatAttributes a;
    switch (v)
    {
        case CymbalValue::velocitySensitivity: return a.withStringFromValueFunction ([] (float x, int) { return percentText (x); });
        case CymbalValue::volumeDb: return a.withLabel ("dB").withStringFromValueFunction ([] (float x, int) { return volumeText (x); });
        case CymbalValue::pan: return a.withStringFromValueFunction ([] (float x, int) { return panText (x); });
        case CymbalValue::blend1: return a.withStringFromValueFunction ([] (float x, int) { return blendText (x, "BELL", "BOW"); });
        case CymbalValue::blend2: return a.withStringFromValueFunction ([] (float x, int) { return blendText (x, "BOW", "EDGE"); });
    }
    return a;
}

const char* knobName (CymbalValue v)
{
    switch (v)
    {
        case CymbalValue::velocitySensitivity: return "Velocity Sensitivity";
        case CymbalValue::volumeDb: return "Volume";
        case CymbalValue::pan: return "Pan";
        case CymbalValue::blend1: return "Blend Position 1";
        case CymbalValue::blend2: return "Blend Position 2";
    }
    return "";
}

CymbalValue valueOf (cymbalis::ui::CymbalPageModel::KnobId knob)
{
    using Id = cymbalis::ui::CymbalPageModel::KnobId;
    switch (knob)
    {
        case Id::velocitySensitivity: return CymbalValue::velocitySensitivity;
        case Id::volume: return CymbalValue::volumeDb;
        case Id::pan: return CymbalValue::pan;
        case Id::blendPosition1: return CymbalValue::blend1;
        case Id::blendPosition2: return CymbalValue::blend2;
    }
    return CymbalValue::velocitySensitivity;
}
} // namespace

// A knob's parameter: no processor's, no host's. Turned, it sets the shown kit cymbal's value; the tab
// shows the kit cymbal's value in it without setting anything (show).
class CymbalTab::KnobParameter final : public juce::AudioParameterFloat
{
public:
    KnobParameter (CymbalValue v, std::function<void (float)> changed)
        : juce::AudioParameterFloat (juce::ParameterID { kCymbalValues[(size_t) v].key, 1 }, knobName (v), knobRange (v),
                                     kCymbalValues[(size_t) v].def, knobText (v)),
          onChange (std::move (changed))
    {
    }

    // The knob at `value` (the kit cymbal's), sending nothing back.
    void show (float v)
    {
        shownValue = v;
        const juce::ScopedValueSetter<bool> quiet (showing, true);
        setValueNotifyingHost (convertTo0to1 (v));
    }
    float lastShown() const noexcept { return shownValue; }

private:
    void valueChanged (float v) override
    {
        if (! showing && onChange)
        {
            shownValue = v;
            onChange (v);
        }
    }

    std::function<void (float)> onChange;
    bool showing = false;
    float shownValue = std::numeric_limits<float>::quiet_NaN();
};

CymbalTab::CymbalTab (TympanisProcessor& p, const Assets& assets, const juce::Component& popupLayer, ShowPopup showPopupIn,
                      std::function<void()> closePopupIn)
    : processor (p), layer (popupLayer), show (std::move (showPopupIn)), close (std::move (closePopupIn))
{
    fonts.setTypeface (assets.typeface, assets.typefaceData, assets.typefaceDataSize);
    for (size_t i = 0; i < knobs.size(); ++i)
    {
        const auto v = (CymbalValue) i;
        knobs[i] = std::make_unique<KnobParameter> (v, [this, v] (float x) { processor.setKitCymbalValue (shown, v, x); });
    }
    shown = processor.selectedKitCymbal();
    showKnobValues();
    // The cymbal area over Modalis's own background (the same artwork as Cymbalis's there).
    const auto area = juce::Rectangle<int> (cymbalis::ui::CymbalView::frameOrigin().x, cymbalis::ui::CymbalView::frameOrigin().y,
                                            cymbalis::ui::CymbalView::designWidth, cymbalis::ui::CymbalView::designHeight);
    cymbalPage = std::make_unique<cymbalis::ui::CymbalPage> (model(), fonts, assets.background.isValid() ? assets.background.getClippedImage (area)
                                                                                                    : juce::Image());
}

CymbalTab::~CymbalTab()
{
    cymbalPage.reset(); // before the model and the parameters it is attached to
}

void CymbalTab::setKitCymbal (int k)
{
    if (k == shown || k < 0 || k >= kNumKitCymbals)
        return;
    processor.cancelKitCymbalLearn (shown);
    shown = k;
    hits.clear();
    showKnobValues();
    // the page at rest on the new one: its hits dropped, nothing replayed (as on Cymbalis's page change);
    // hidden, it takes the new one when it shows (refresh)
    if (cymbalPage->isShown())
    {
        cymbalPage->setShown (false);
        cymbalPage->setShown (true);
        cymbalPage->refresh();
    }
}

void CymbalTab::addHit (const cymbalis::HitEvent& e)
{
    if ((int) hits.size() < cymbalis::HitFifo::capacity)
    {
        hits.push_back (e);
        ++taken;
    }
    if (onHit)
        onHit (e);
}

bool CymbalTab::popHit (cymbalis::HitEvent& e)
{
    if (hits.empty())
        return false;
    e = hits.front();
    hits.pop_front();
    return true;
}

void CymbalTab::showKnobValues()
{
    for (size_t i = 0; i < knobs.size(); ++i)
    {
        const float v = processor.getKitCymbalValue (shown, (CymbalValue) i);
        if (! juce::exactlyEqual (v, knobs[i]->lastShown()))
            knobs[i]->show (v);
    }
}

void CymbalTab::refresh()
{
    showKnobValues(); // a value set elsewhere (a session, the knob's own double-click went through it)
    // Hidden (another page), the page is left as it is: it catches up when it shows (setShown), its
    // cymbal too. A kit cymbal played on the KIT page becomes the selected one, and Cymbalis's page
    // takes a new preset's cymbal (its geometry) when it changes, 20-40 ms each (docs/UI.md, "Drawing
    // times"). Its hit tracker is paused while hidden: the hits that come meanwhile are dropped.
    if (! cymbalPage->isShown())
    {
        hits.clear();
        return;
    }
    cymbalPage->refresh();
}

void CymbalTab::setShown (bool s)
{
    if (s == cymbalPage->isShown())
        return;
    cymbalPage->setShown (s);
    if (s)
        refresh();
}

int CymbalTab::presetIndex() const
{
    return juce::jmax (0, processor.getKitCymbalPreset (shown));
}

juce::String CymbalTab::presetName() const
{
    return cymbalis::kPresets[(size_t) presetIndex()].name;
}

juce::String CymbalTab::presetError() const
{
    // a kit cymbal without a preset is never selected; if none has one, the page says so
    if (processor.getKitCymbalPreset (shown) < 0)
        return "NO CYMBAL";
    return processor.getKitCymbalPresetError (shown);
}

juce::RangedAudioParameter& CymbalTab::knobParameter (KnobId knob)
{
    return *knobs[(size_t) valueOf (knob)];
}

void CymbalTab::showPopup (std::unique_ptr<juce::Component> popup, const juce::Component& from, juce::Rectangle<int> bounds,
                           std::function<void()> onClose)
{
    show (std::move (popup), layer.getLocalArea (&from, bounds), std::move (onClose));
}

} // namespace tympanis::ui
