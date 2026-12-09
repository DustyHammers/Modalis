// CymbalOutput.h — a kit cymbal's Volume and Pan: Cymbalis's output stage, copied.
//
// Source: Cymbalis's shell, third_party/cymbalis/plugin/PluginProcessor.cpp at the pinned commit
// (panGains, and the Volume and Pan stages of CymbalisProcessor::prepareToPlay and processBlock;
// the law is Cymbalis's docs/UI_SPEC.md section 9). That code lives in Cymbalis's shell, not in its
// shared instrument layer (Cymbalis's docs/INSTRUMENT.md section 5), so Modalis carries this copy
// (Kris, 2026-12-08: "each cymbal enters the mix at the level Cymbalis plays it"). Keep it a direct
// transcription: change it only when Cymbalis's changes, and move the pin with it.
//
//  - Volume: dB to gain as JUCE's Decibels::decibelsToGain with -1000 dB as its floor (so -60 dB,
//    the bottom of the range, is 0.001, not silence), smoothed multiplicatively over 20 ms; while it
//    is steady, the buffer's applyGain (which leaves a buffer marked clear alone: Cymbalis's quirk
//    9.2, a fade during a silent block ignores a steady Volume, kept).
//  - Pan: constant power per input channel, smoothed linearly over 20 ms; at centre it does nothing.
//
// At 0 dB and centre a cymbal leaves this stage exactly as its instrument gave it.
#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <cmath>

namespace tympanis::cymbal_output
{

// Pan (UI_SPEC section 9): each input channel is placed at a position and panned at constant
// power, the left one at -1 + 2 max(p, 0), the right one at 1 + 2 min(p, 0). A channel at
// `pos` goes to the left output with cos((pos + 1) pi/4) and to the right with
// sin((pos + 1) pi/4), written as sines so that the ends are exactly 0 and 1. Gains: L to
// left, R to left, L to right, R to right.
inline void panGains (float p, float (&g)[4]) noexcept
{
    constexpr double quarterPi = 0.78539816339744831;
    const double posL = p > 0.0f ? -1.0 + 2.0 * p : -1.0;
    const double posR = p > 0.0f ? 1.0 : 1.0 + 2.0 * p;
    g[0] = (float) std::sin ((1.0 - posL) * quarterPi);
    g[1] = (float) std::sin ((1.0 - posR) * quarterPi);
    g[2] = (float) std::sin ((1.0 + posL) * quarterPi);
    g[3] = (float) std::sin ((1.0 + posR) * quarterPi);
}

class Stage
{
public:
    // CymbalisProcessor::prepareToPlay: both start at the values set.
    void prepare (double sampleRate, float volumeDb, float pan)
    {
        gain.reset (sampleRate, 0.02);
        gain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (volumeDb, -1000.0f));
        panPosition.reset (sampleRate, 0.02); // as the volume
        panPosition.setCurrentAndTargetValue (pan);
    }

    // Not Cymbalis's: a kit cymbal switched back on starts at its values (it was silent).
    void snap (float volumeDb, float pan)
    {
        gain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (volumeDb, -1000.0f));
        panPosition.setCurrentAndTargetValue (pan);
    }

    // CymbalisProcessor::processBlock after the instrument's endBlock: `buffer` is the block (2
    // channels of n samples), `left` and `right` its two channels as taken before the block was
    // rendered (so a buffer cleared for a silent block stays marked clear, as in Cymbalis).
    void process (juce::AudioBuffer<float>& buffer, float* left, float* right, int n, float volumeDb, float pan) noexcept
    {
        gain.setTargetValue (juce::Decibels::decibelsToGain (volumeDb, -1000.0f));
        if (gain.isSmoothing())
        {
            for (int i = 0; i < n; ++i)
            {
                const float g = gain.getNextValue();
                left[i] *= g;
                right[i] *= g;
            }
        }
        else
        {
            buffer.applyGain (0, 0, n, gain.getTargetValue());
            buffer.applyGain (1, 0, n, gain.getTargetValue());
        }

        // Pan, the last stage, smoothed like the volume. At centre it does nothing.
        panPosition.setTargetValue (pan);
        if (panPosition.isSmoothing() || ! juce::exactlyEqual (panPosition.getTargetValue(), 0.0f))
        {
            float g[4];
            const bool smoothing = panPosition.isSmoothing();
            if (! smoothing)
                panGains (panPosition.getTargetValue(), g);
            for (int i = 0; i < n; ++i)
            {
                if (smoothing)
                    panGains (panPosition.getNextValue(), g);
                const float l = left[i], r = right[i];
                left[i] = l * g[0] + r * g[1];
                right[i] = l * g[2] + r * g[3];
            }
        }
    }

private:
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> gain { 1.0f };
    juce::SmoothedValue<float> panPosition { 0.0f }; // linear: it runs through 0 to negative values
};

} // namespace tympanis::cymbal_output
