#pragma once

// A drum's batter head straight on, drawn as the wireframe drums are drawn (the same hoop, lugs and head grid as on
// every page): the DRUM page's head control, and the LUGS window to come. JUCE.

#include "DrumModel.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace tympanis::ui
{

struct FaceOnImage
{
    juce::Image image;             // premultiplied ARGB, its lines' light as alpha (drawn over the page as they are)
    juce::Rectangle<float> area;   // where it goes, design units about the head's centre
    int drum = -1;
    float headRadius = 0, pixelsPerUnit = 0;
    bool woodHoops = false, calf = false;
    wire::LugTurns lugTurns;       // its head grid's tint (none on the LUGS page, which shades the head its own way)
};

// The drum seen from straight above its head, the head's radius `headRadius` design units, at `pixelsPerUnit`
// device pixels a design unit (antialiased as the DRUM page's drum).
FaceOnImage drawFaceOn (int drum, float headRadius, float pixelsPerUnit, bool woodHoops, bool calf, const wire::LugTurns& lugTurns = {});

} // namespace tympanis::ui
