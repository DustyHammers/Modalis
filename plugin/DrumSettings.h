#pragma once

// Each drum's settings (Kris, 2026-12-10, the kit builder: the 171 per-drum host parameters removed;
// Main Volume and Snare Buzz stay host parameters). Each setting is a parameter object of its own,
// not the host's: it has the range, default, steps and text a host parameter had, so the editor's
// knobs, sliders and switches attach to it as before (SliderParameterAttachment), and the audio
// thread reads its value through an atomic, as it read the host's. Ids as the host parameters'
// were, `<drum key>_<setting>`, so sessions saved before keep their values (they are read by id).

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <map>
#include <memory>
#include <vector>

namespace tympanis
{

// A float setting: AudioParameterFloat (its range and text), its value mirrored for the audio thread.
class SettingFloat final : public juce::AudioParameterFloat
{
public:
    using juce::AudioParameterFloat::AudioParameterFloat;
    std::atomic<float> raw { 0.0f };
    void sync() { raw.store(get()); }

private:
    void valueChanged(float v) override { raw.store(v); }
};

// An on/off setting: AudioParameterBool, its value (0 or 1) mirrored for the audio thread.
class SettingBool final : public juce::AudioParameterBool
{
public:
    using juce::AudioParameterBool::AudioParameterBool;
    std::atomic<float> raw { 0.0f };
    void sync() { raw.store(get() ? 1.0f : 0.0f); }

private:
    void valueChanged(bool v) override { raw.store(v ? 1.0f : 0.0f); }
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
