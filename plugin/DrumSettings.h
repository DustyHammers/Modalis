#pragma once

// Each drum's settings (Kris, 2026-12-10, the kit builder: the 171 per-drum host parameters removed;
// Main Volume and Snare Buzz stay host parameters). Each setting is a parameter object of its own,
// not the host's: it has the range, default, steps and text a host parameter had, so the editor's
// knobs, sliders and switches attach to it as before (SliderParameterAttachment), and the audio
// thread reads its value through an atomic, as it read the host's. Ids as the host parameters'
// were, `<drum key>_<setting>`, so sessions saved before keep their values (they are read by id).

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <atomic>
#include <iterator>
#include <map>
#include <memory>
#include <vector>

namespace tympanis
{

// A float setting: AudioParameterFloat (its range and text), its value mirrored for the audio
// thread exactly as AudioProcessorValueTreeState mirrored a host parameter's: from the normalised
// value each change sends (listeners), denormalised and snapped to the range's steps; at first,
// its default so. (Mirroring the stored value instead differs by a rounding on a skewed range.)
class SettingFloat final : public juce::AudioParameterFloat, private juce::AudioProcessorParameter::Listener
{
public:
    using juce::AudioParameterFloat::AudioParameterFloat;
    ~SettingFloat() override { removeListener(this); }
    std::atomic<float> raw { 0.0f };
    void sync()
    {
        // as AudioProcessorValueTreeState starts: the normalised default through the range (not
        // snapped: a skewed range's 1 is 0.99999994, as the drums played as host parameters)
        raw.store(getNormalisableRange().convertFrom0to1(static_cast<const juce::AudioProcessorParameter&>(*this).getDefaultValue()));
        addListener(this);
    }

private:
    // a change as AudioProcessorValueTreeState follows it: the value now, denormalised and snapped
    void parameterValueChanged(int, float) override { raw.store(convertFrom0to1(static_cast<const juce::AudioProcessorParameter&>(*this).getValue())); }
    void parameterGestureChanged(int, bool) override {}
};

// An on/off setting: AudioParameterBool, its value (0 or 1) mirrored for the audio thread as above.
class SettingBool final : public juce::AudioParameterBool, private juce::AudioProcessorParameter::Listener
{
public:
    using juce::AudioParameterBool::AudioParameterBool;
    ~SettingBool() override { removeListener(this); }
    std::atomic<float> raw { 0.0f };
    void sync()
    {
        // as AudioProcessorValueTreeState starts: the normalised default through the range (not
        // snapped: a skewed range's 1 is 0.99999994, as the drums played as host parameters)
        raw.store(getNormalisableRange().convertFrom0to1(static_cast<const juce::AudioProcessorParameter&>(*this).getDefaultValue()));
        addListener(this);
    }

private:
    // a change as AudioProcessorValueTreeState follows it: the value now, denormalised and snapped
    void parameterValueChanged(int, float) override { raw.store(convertFrom0to1(static_cast<const juce::AudioProcessorParameter&>(*this).getValue())); }
    void parameterGestureChanged(int, bool) override {}
};

// The drums' settings, found by id. Made on the message thread when the processor is; never
// destroyed while it lives (the audio thread holds their atomics).
class DrumSettings
{
public:
    template <typename S>
    S& add(std::unique_ptr<S> s)
    {
        s->sync();
        auto& ref = *s;
        byId[s->getParameterID()] = { s.get(), &s->raw };
        order.push_back(s.get());
        owned.push_back(std::move(s));
        return ref;
    }
    juce::RangedAudioParameter* find(const juce::String& id) const
    {
        const auto it = byId.find(id);
        return it != byId.end() ? it->second.param : nullptr;
    }
    std::atomic<float>* raw(const juce::String& id) const
    {
        const auto it = byId.find(id);
        return it != byId.end() ? it->second.raw : nullptr;
    }
    // every setting, in the order made (drum by drum)
    const std::vector<juce::RangedAudioParameter*>& all() const noexcept { return order; }
    // A drum's settings no longer found (its slot deleted, or remade as another type): ids starting
    // with prefix. The objects stay alive (the audio thread may still hold their atomics until the
    // kit it plays is swapped), so a removed setting is only forgotten, never freed.
    void forget(const juce::String& prefix)
    {
        for (auto it = byId.begin(); it != byId.end();)
            it = it->first.startsWith(prefix) ? byId.erase(it) : std::next(it);
        order.erase(std::remove_if(order.begin(), order.end(), [&](auto* p) { return p->getParameterID().startsWith(prefix); }), order.end());
    }

private:
    struct Entry
    {
        juce::RangedAudioParameter* param = nullptr;
        std::atomic<float>* raw = nullptr;
    };
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> owned;
    std::vector<juce::RangedAudioParameter*> order;
    std::map<juce::String, Entry> byId;
};

} // namespace tympanis
