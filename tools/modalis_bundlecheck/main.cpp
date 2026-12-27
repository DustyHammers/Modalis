// modalis_bundlecheck: a built plugin bundle carries its packed kit and presets, and plays from them (docs/BUILDS.md,
// "Packs in the bundle"; Cymbalis's cymbalis_bundlecheck, the same checks for Modalis's two folders). For each bundle
// given (a .vst3, or on macOS a .component):
//   - its Contents/Resources/kit holds exactly the build's packed kit (--kit DIR), and its Contents/Resources/presets
//     exactly the build's packed presets (--presets DIR), byte for byte;
//   - hosted with JUCE's plugin hosting at 48 kHz / 512, it plays: the Snare (General MIDI 38, channel 10) sounds from
//     the kit's packs, and the ride (51, kit cymbal 1's BOW, channel 10) from the presets' (a plugin that cannot find
//     its packs is silent).
// Exit status 1 on a failure. CI runs it on both formats of every build, after signing.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>

#include <cmath>
#include <cstdio>
#include <string>

namespace
{
int failures = 0;

void check (bool ok, const juce::String& what)
{
    std::printf ("  %s %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8());
    if (! ok)
        ++failures;
}

juce::File bundleBinaryFolder (const juce::File& bundle)
{
    for (const auto& name : { "MacOS", "x86_64-linux", "aarch64-linux" })
        if (bundle.getChildFile ("Contents").getChildFile (name).isDirectory())
            return bundle.getChildFile ("Contents").getChildFile (name);
    return {};
}

// One of the bundle's pack folders against the build's: the same names, the same bytes.
void checkFolder (const juce::File& bundle, const char* folder, const juce::File& built)
{
    const auto inBundle = bundle.getChildFile ("Contents/Resources").getChildFile (folder);
    auto want = built.findChildFiles (juce::File::findFiles, false, "*.bake.pack");
    auto got = inBundle.findChildFiles (juce::File::findFiles, false, "*");
    want.sort();
    got.sort();
    bool same = want.size() == got.size() && ! want.isEmpty();
    juce::int64 bytes = 0;
    for (int i = 0; same && i < want.size(); ++i)
    {
        same = want[i].getFileName() == got[i].getFileName() && want[i].hasIdenticalContentTo (got[i]);
        bytes += got[i].getSize();
    }
    check (same, juce::String (got.size()) + " packs in " + inBundle.getFullPathName() + " (" + juce::String (bytes)
                     + " bytes), the build's " + juce::String (want.size()) + " byte for byte");
}

// The peak of the left channel after `note` on channel 10 at velocity 110, struck after half a second of silence and
// again every half second until it sounds (a kit cymbal's cymbal is built on the plugin's loader thread), up to 12 tries.
float peakOf (juce::AudioPluginInstance& plugin, int note)
{
    constexpr double sr = 48000.0;
    constexpr int block = 512;
    plugin.setPlayConfigDetails (0, 2, sr, block);
    plugin.prepareToPlay (sr, block);
    juce::AudioBuffer<float> buffer (2, block);
    juce::MidiBuffer midi;
    float peak = 0.0f;
    for (int b = 0; b < 47; ++b)
    {
        buffer.clear();
        midi.clear();
        plugin.processBlock (buffer, midi);
    }
    for (int attempt = 0; attempt < 12 && peak < 1.0e-5f; ++attempt)
    {
        juce::Thread::sleep (250);
        for (int b = 0; b < 40; ++b) // about 0.43 s
        {
            buffer.clear();
            midi.clear();
            if (b == 0)
                midi.addEvent (juce::MidiMessage::noteOn (10, note, (juce::uint8) 110), 0);
            plugin.processBlock (buffer, midi);
            peak = std::max (peak, buffer.getMagnitude (0, block));
        }
    }
    plugin.releaseResources();
    return peak;
}

std::unique_ptr<juce::AudioPluginInstance> load (juce::AudioPluginFormatManager& formats, const juce::String& path, juce::String& error)
{
    juce::OwnedArray<juce::PluginDescription> found;
    for (auto* f : formats.getFormats())
        if (f->fileMightContainThisPluginType (path))
            f->findAllTypesForFile (found, path);
    if (found.isEmpty())
    {
        error = "no plugin found in " + path;
        return nullptr;
    }
    return formats.createPluginInstance (*found[0], 48000.0, 512, error);
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juce;
    juce::File kit, presets;
    juce::StringArray bundles;
    for (int i = 1; i < argc; ++i)
    {
        const juce::String a (argv[i]);
        if (a == "--kit" && i + 1 < argc)
            kit = juce::File::getCurrentWorkingDirectory().getChildFile (argv[++i]);
        else if (a == "--presets" && i + 1 < argc)
            presets = juce::File::getCurrentWorkingDirectory().getChildFile (argv[++i]);
        else
            bundles.add (juce::File::getCurrentWorkingDirectory().getChildFile (a).getFullPathName());
    }
    if (bundles.isEmpty() || ! kit.isDirectory() || ! presets.isDirectory())
    {
        std::printf ("usage: modalis_bundlecheck --kit BUILD/bake --presets BUILD/presets BUNDLE...\n");
        return 2;
    }
    juce::AudioPluginFormatManager formats;
    formats.addDefaultFormats();
    for (const auto& path : bundles)
    {
        const juce::File bundle (path);
        std::printf ("%s\n", path.toRawUTF8());
        checkFolder (bundle, "kit", kit);
        checkFolder (bundle, "presets", presets);
        // the code beside them: one binary, of every architecture
        juce::int64 codeBytes = 0;
        const auto code = bundleBinaryFolder (bundle);
        for (const auto& f : code.findChildFiles (juce::File::findFiles, false, "*"))
            codeBytes += f.getSize();
        std::printf ("  the bundle's code: %lld bytes in %s\n", (long long) codeBytes, code.getFullPathName().toRawUTF8());
        juce::String error;
        auto plugin = load (formats, path, error);
        check (plugin != nullptr, "loads" + (plugin == nullptr ? ": " + error : " (" + plugin->getPluginDescription().pluginFormatName + ")"));
        if (plugin == nullptr)
            continue;
        const float snare = peakOf (*plugin, 38);
        check (snare >= 1.0e-4f, "the Snare (38, channel 10) plays from the bundle's kit: peak " + juce::String (snare, 4));
        const float ride = peakOf (*plugin, 51);
        check (ride >= 1.0e-5f, "the ride (51, kit cymbal 1, channel 10) plays from the bundle's presets: peak " + juce::String (ride, 4));
    }
    std::printf (failures == 0 ? "bundle check: every check passed\n" : "bundle check: %d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
