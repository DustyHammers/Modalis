// modalis_bundlecheck: a built plugin bundle carries its packed kit and presets, and plays from them (docs/BUILDS.md,
// "Packs in the bundle"; Cymbalis's cymbalis_bundlecheck, the same checks for Modalis's two folders). For each bundle
// given (a .vst3, or on macOS a .component):
//   - its Contents/Resources/kit holds exactly the build's packed kit (--kit DIR), and its Contents/Resources/presets
//     exactly the build's packed presets (--presets DIR), byte for byte;
//   - hosted with JUCE's plugin hosting at 48 kHz / 512, it plays: the Snare (General MIDI 38, channel 10) sounds from
//     the kit's packs, and the ride (51, kit cymbal 1's BOW, channel 10) from the presets' (a plugin that cannot find
//     its packs is silent);
//   - it has its empty tuning folder, Contents/Resources/tuning (Cymbalis's docs/TUNING.md, "Tuning files in the bundle").
// With --tuning-test, for each bundle also: a copy of it with a tuning file for the ride's preset (20" MEDIUM NOVA RIDE,
// OUTPUT GAIN -40 dB) in that folder plays the ride at least 20 dB quieter, hosted in a process of its own (two bundles
// of one plugin in one process could share one loaded binary), and with a refused file (another preset's) as built. On
// macOS a copy that won't load as it is is re-signed (ad-hoc), and the check says which it needed: Kris's case of a
// file dropped into an installed bundle. Cymbalis's cymbalis_bundlecheck makes the same test on its own plugin.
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
    auto want = built.findChildFiles (juce::File::findFiles, false, "*.pack");   // the bakes' packs (and the kit's shapes.pack)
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

// The bundle's tuning folder: there, and what it holds.
void checkTuningFolder (const juce::File& bundle)
{
    const auto folder = bundle.getChildFile ("Contents/Resources/tuning");
    const auto files = folder.findChildFiles (juce::File::findFiles, false, "*");
    check (folder.isDirectory(), "its tuning folder " + folder.getFullPathName()
                                     + (folder.isDirectory() ? " (" + juce::String (files.size()) + " files)" : juce::String (" is missing")));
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
// Hosts `path` in a process of its own (this program with --peak) and returns the ride's peak, or a negative value when
// it would not load.
float peakInOwnProcess (const juce::String& path, juce::String& output)
{
    juce::ChildProcess child;
    const auto self = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName();
    if (! child.start (juce::StringArray { self, "--peak", path }))
        return -1.0f;
    output = child.readAllProcessOutput().trim();
    child.waitForProcessToFinish (60000);
    if (child.getExitCode() != 0 || ! output.startsWith ("peak "))
        return -1.0f;
    return output.fromFirstOccurrenceOf ("peak ", false, false).getFloatValue();
}

void writeTuningFile (const juce::File& file, const char* preset)
{
    file.replaceWithText (juce::String ("{\"format\": \"cymbalis-tuning\", \"version\": 1, \"preset\": \"") + preset
                          + "\", \"bake_format_version\": 1, \"producer\": \"modalis_bundlecheck\", \"cymbal\": "
                            "{\"output_gain_db\": -40.0, \"fixed_phases\": true, \"spaced_stereo\": true}}\n");
}

#if JUCE_MAC
void resign (const juce::File& bundle)
{
    juce::ChildProcess sign;
    if (sign.start (juce::StringArray { "codesign", "--force", "--deep", "-s", "-", bundle.getFullPathName() }))
        sign.waitForProcessToFinish (60000);
}
#endif

// A copy of the bundle with nova_ride.tuning.json in its tuning folder (OUTPUT GAIN -40 dB) plays the ride at least 20 dB
// quieter than the bundle as built; with a refused file there (another preset's, under nova_ride's name), as built.
void checkTuningFile (const juce::File& bundle, float builtPeak)
{
    const auto temp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("modalis_bundlecheck_tuning")
                          .getNonexistentChildFile ("run", "", false);
    const auto copy = temp.getChildFile (bundle.getFileName());
    if (! temp.createDirectory() || ! bundle.copyDirectoryTo (copy))
    {
        check (false, "a copy of the bundle in " + temp.getFullPathName());
        return;
    }
    const auto file = copy.getChildFile ("Contents/Resources/tuning/nova_ride.tuning.json");
    file.getParentDirectory().createDirectory();
    writeTuningFile (file, "nova_ride");
    juce::String output;
    float peak = peakInOwnProcess (copy.getFullPathName(), output);
    juce::String how = "as it is";
#if JUCE_MAC
    if (peak < 0.0f)
    {
        resign (copy);
        peak = peakInOwnProcess (copy.getFullPathName(), output);
        how = "after re-signing";
    }
#endif
    const bool quieter = peak >= 0.0f && builtPeak > 0.0f && peak <= builtPeak * std::pow (10.0f, -20.0f / 20.0f);
    check (quieter, "with " + file.getFileName() + " in its tuning folder (OUTPUT GAIN -40 dB), loaded " + how + ", the ride plays "
                        + (peak >= 0.0f ? juce::String (20.0f * std::log10 (std::max (peak, 1.0e-9f) / builtPeak), 1) + " dB against the bundle as built"
                                        : juce::String ("nothing (it would not load: ") + output + ")"));
    if (quieter)
    {
        writeTuningFile (file, "stine_flat_ride");
#if JUCE_MAC
        if (how != "as it is")
            resign (copy);
#endif
        const float refused = peakInOwnProcess (copy.getFullPathName(), output);
        const float db = refused > 0.0f ? 20.0f * std::log10 (refused / builtPeak) : -999.0f;
        check (refused > 0.0f && std::abs (db) <= 1.0f, "with a refused file there (another preset's), it plays as built: " + juce::String (db, 1) + " dB");
    }
    temp.deleteRecursively();
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juce;
    juce::File kit, presets;
    juce::StringArray bundles;
    bool tuningTest = false;
    juce::AudioPluginFormatManager formats;
    formats.addDefaultFormats();
    if (argc == 3 && juce::String (argv[1]) == "--peak") // the child of --tuning-test: one bundle's ride
    {
        juce::String error;
        auto plugin = load (formats, juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]).getFullPathName(), error);
        if (plugin == nullptr)
        {
            std::printf ("%s\n", error.toRawUTF8());
            return 1;
        }
        std::printf ("peak %.9g\n", (double) peakOf (*plugin, 51));
        return 0;
    }
    for (int i = 1; i < argc; ++i)
    {
        const juce::String a (argv[i]);
        if (a == "--tuning-test")
            tuningTest = true;
        else if (a == "--kit" && i + 1 < argc)
            kit = juce::File::getCurrentWorkingDirectory().getChildFile (argv[++i]);
        else if (a == "--presets" && i + 1 < argc)
            presets = juce::File::getCurrentWorkingDirectory().getChildFile (argv[++i]);
        else
            bundles.add (juce::File::getCurrentWorkingDirectory().getChildFile (a).getFullPathName());
    }
    if (bundles.isEmpty() || ! kit.isDirectory() || ! presets.isDirectory())
    {
        std::printf ("usage: modalis_bundlecheck --kit BUILD/bake --presets BUILD/presets [--tuning-test] BUNDLE...\n");
        return 2;
    }
    for (const auto& path : bundles)
    {
        const juce::File bundle (path);
        std::printf ("%s\n", path.toRawUTF8());
        checkFolder (bundle, "kit", kit);
        checkFolder (bundle, "presets", presets);
        checkTuningFolder (bundle);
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
        if (tuningTest && ride >= 1.0e-5f)
        {
            plugin.reset();
            checkTuningFile (bundle, ride);
        }
    }
    std::printf (failures == 0 ? "bundle check: every check passed\n" : "bundle check: %d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
