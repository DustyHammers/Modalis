// modalis_uitiming — the editor in a real window on the desktop, as a host shows it, timed
// (docs/UI.md, "Drawing times"). For the KIT page at each size it prints:
//
//   idle   nothing playing (after the page has drawn): the window's paints a second, the area they
//          covered, the message thread's CPU (% of one core), the wireframe's still drawings and frames
//   busy   a groove (Kick 1 and the Snare, a fill over Toms 1-4 and Floor Tom 1 each bar: about six
//          heads moving at once) and the six kit cymbals at their positions struck in turn (each every
//          1.5 s: all six always moving), the hats' pedal opening and closing, played in real time
//          through processBlock on an audio thread: the same, the frames' times, and how long a
//          message waits on the message thread (as a click would). Then each part alone (drums,
//          cymbals), and every drum (a different row every 125 ms: about 14 heads moving) with the
//          cymbals ("every drum")
//   drag   the window resized step by step from 960 x 640 to 1536 x 1024 (one step every 40 ms, as a
//          drag): each step's message thread time, the still drawings during the drag and after it
//   select a drum, then a kit cymbal, selected as playing them on the KIT page selects them (20 times,
//          two in turn): the call's time and the paints after it
//   gl     which components have an OpenGL context, and whether it is live, on the KIT page and on the
//          CYMBAL tab
//
//   modalis_uitiming [--scale S] [--no-opengl] [--only PARTS]
//
// --scale: JUCE's global scale (2: every component drawn at twice the pixels, as on a Retina display,
// in a window twice as large); --no-opengl: the CYMBAL tab's cymbal drawn without OpenGL (a display
// without it); --only: some of the parts, by name, e.g. "busy,drag" (idle and busy: the sizes'
// cases). The physical scale the wireframe drew at is printed with each case.
#include "KitCymbals.h"
#include "KitMap.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "CymbalView.h" // Cymbalis's (shared/cymbal_ui)

#include <juce_opengl/juce_opengl.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

#include <sys/resource.h>
#include <time.h>

namespace
{
using Content = tympanis::ui::Content;
constexpr double kRate = 48000.0;
constexpr int kBlock = 512;

double nowMs() { return juce::Time::getMillisecondCounterHiRes(); }

double threadCpuMs()
{
    timespec t {};
    clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t);
    return (double) t.tv_sec * 1000.0 + (double) t.tv_nsec * 1.0e-6;
}

double processCpuMs()
{
    rusage r {};
    getrusage (RUSAGE_SELF, &r);
    const auto ms = [] (const timeval& v) { return (double) v.tv_sec * 1000.0 + (double) v.tv_usec * 0.001; };
    return ms (r.ru_utime) + ms (r.ru_stime);
}

// Counts and times every paint of the window's content. A component with a CachedComponentImage is
// drawn by that image's paint(); this one draws the component as usual, and keeps the time and the
// area (its clip's bounds, in the component's units).
struct PaintMeter final : public juce::CachedComponentImage
{
    explicit PaintMeter (juce::Component& c) : owner (c) {}
    void paint (juce::Graphics& g) override
    {
        const double t0 = nowMs();
        owner.paintEntireComponent (g, false);
        const double ms = nowMs() - t0;
        ++count;
        total += ms;
        worst = std::max (worst, ms);
        const auto clip = g.getClipBounds().getIntersection (owner.getLocalBounds());
        area += (double) clip.getWidth() * (double) clip.getHeight();
    }
    bool invalidateAll() override { return true; }
    bool invalidate (const juce::Rectangle<int>&) override { return true; }
    void releaseResources() override {}
    void reset() { count = 0, total = worst = area = 0.0; }

    juce::Component& owner;
    int count = 0;
    double total = 0, worst = 0, area = 0;
};

struct Window final : public juce::DocumentWindow
{
    Window() : DocumentWindow ("modalis_uitiming", juce::Colours::black, 0, false)
    {
        setUsingNativeTitleBar (true);
        holder.setCachedComponentImage (meter = new PaintMeter (holder));
    }
    juce::Component holder;
    PaintMeter* meter = nullptr;
};

template <typename T>
void findAll (juce::Component& c, std::vector<T*>& out)
{
    if (auto* t = dynamic_cast<T*> (&c))
        out.push_back (t);
    for (auto* child : c.getChildren())
        findAll<T> (*child, out);
}

void listOpenGL (juce::Component& c, int& found)
{
    if (auto* ctx = juce::OpenGLContext::getContextAttachedTo (c))
    {
        ++found;
        const auto b = c.getScreenBounds();
        std::printf ("    OpenGL on %s (%d x %d at %d, %d): %s, %s\n", typeid (c).name(), b.getWidth(), b.getHeight(), b.getX(), b.getY(),
                     c.isShowing() ? "showing" : "hidden", ctx->getRawContext() != nullptr ? "context live" : "no live context");
    }
    for (auto* child : c.getChildren())
        listOpenGL (*child, found);
}

enum class Drums
{
    none,
    groove,
    every
};

int rowOf (const char* id)
{
    for (size_t r = 0; r < tympanis::kRows.size(); ++r)
        if (juce::String (tympanis::kRows[r].id) == id)
            return (int) r;
    return 0;
}

// The notes a busy case plays: (sample, message), sorted.
std::vector<std::pair<int64_t, juce::MidiMessage>> busyEvents (const TympanisProcessor& p, double seconds, Drums drums, bool cymbals)
{
    std::vector<std::pair<int64_t, juce::MidiMessage>> ev;
    const auto at = [] (double s) { return (int64_t) (s * kRate); };
    const auto hit = [&] (double t, int r, int vel) {
        if (p.getRowNote (r) >= 0)
            ev.push_back ({ at (t), juce::MidiMessage::noteOn (p.getDrumChannel (tympanis::kRows[(size_t) r].drum), p.getRowNote (r),
                                                               (juce::uint8) vel) });
    };
    if (drums == Drums::groove)
    {
        // 120 bpm, a bar every 2 s: Kick 1 on 1, 2+ and 3, the Snare on 2 and 4, then a fill in
        // sixteenths over the last beat: Toms 1-4 and Floor Tom 1
        const int kick = rowOf ("kick1"), snare = rowOf ("snare1");
        const int fill[] = { rowOf ("tom1"), rowOf ("tom2"), rowOf ("tom3"), rowOf ("tom4"), rowOf ("tom5") };
        for (double bar = 0.05; bar < seconds; bar += 2.0)
        {
            hit (bar, kick, 110);
            hit (bar + 0.5, snare, 100);
            hit (bar + 0.75, kick, 90);
            hit (bar + 1.0, kick, 105);
            for (int k = 0; k < 4; ++k)
                hit (bar + 1.5 + 0.125 * k, fill[k], 80 + 10 * k);
            hit (bar + 1.5 + 0.5 - 0.0625, fill[4], 115);
            hit (bar + 0.5 + 1.0, snare, 100);
        }
    }
    else if (drums == Drums::every)
    {
        // a head or rim row of each drum in turn, every 125 ms
        std::vector<int> rows;
        for (size_t r = 0; r < tympanis::kRows.size(); ++r)
            if (p.getRowNote ((int) r) >= 0)
                rows.push_back ((int) r);
        int k = 0;
        for (double t = 0.05; t < seconds; t += 0.125, ++k)
            hit (t, rows[(size_t) (k * 7) % rows.size()], 60 + (k * 37) % 67);
    }
    if (! cymbals)
        return ev;
    // the six kit cymbals at their positions: one struck every 250 ms in turn (each every 1.5 s, so
    // all six always move), cycling through its rows that have notes
    const auto& positions = tympanis::ui::wire::cymbalPositions();
    int c = 0;
    for (double t = 0.08; t < seconds; t += 0.25, ++c)
    {
        const int kc = positions[(size_t) c % positions.size()].kitCymbal;
        std::vector<int> notes;
        for (int row = 0; row < tympanis::kCymbalRows; ++row)
            if (const int n = p.getKitCymbalNote (kc, row); n >= 0)
                notes.push_back (n);
        if (notes.empty())
            continue;
        ev.push_back ({ at (t), juce::MidiMessage::noteOn (p.getKitCymbalChannel (kc), notes[(size_t) (c / 6) % notes.size()],
                                                           (juce::uint8) (70 + (c * 29) % 57)) });
    }
    // the hats' pedal (with the cymbals): opening over 0.75 s and closing over 0.75 s, a CC every 10 ms
    const int cc = p.getKitCymbalPedalCc (8);
    for (double t = 0.0; t < seconds; t += 0.01)
    {
        const double ph = std::fmod (t, 1.5) / 0.75;
        const int v = juce::roundToInt (127.0 * (ph < 1.0 ? ph : 2.0 - ph));
        ev.push_back ({ at (t), juce::MidiMessage::controllerEvent (10, cc, v) });
    }
    std::stable_sort (ev.begin(), ev.end(), [] (auto& a, auto& b) { return a.first < b.first; });
    return ev;
}

class Run final : private juce::Timer
{
public:
    Run (float scaleIn, bool openGL, juce::String only) : scale (scaleIn)
    {
        const auto part = [only] (const char* name) { return only.isEmpty() || only.contains (name); };
        cymbalis::ui::CymbalView::setOpenGLAllowed (openGL);
        if (std::abs (scale - 1.0f) > 1.0e-6f)
            juce::Desktop::getInstance().setGlobalScaleFactor (scale);
        processor.setPlayConfigDetails (0, 2, kRate, kBlock);
        processor.prepareToPlay (kRate, kBlock);
        audio = std::thread ([this] { audioLoop(); });
        probe = std::thread ([this] { probeLoop(); });
        std::printf ("modalis_uitiming: global scale %.1f, OpenGL %s\n", scale, openGL ? "allowed" : "off");
        for (const int w : { 960, 1104, 1536 })
        {
            if (! part ("idle") && ! part ("busy"))
                break;
            open (w);
            then (1500, [] {});
            measure ("idle", w, 3000);
            const std::pair<const char*, std::pair<Drums, bool>> cases[] = { { "busy", { Drums::groove, true } },
                                                                               { "busy, drums", { Drums::groove, false } },
                                                                               { "busy, cymbals", { Drums::none, true } },
                                                                               { "every drum + cymbals", { Drums::every, true } } };
            for (const auto& [name, what] : cases)
            {
                then (0, [this, what = what] {
                    playDrums = what.first;
                    playCymbals = what.second;
                    playing = true;
                });
                then (1500, [] {});
                measure (name, w, 6000);
                then (0, [this] { playing = false; });
                then (6500, [] {});
            }
            then (0, [this] { close(); });
        }
        if (part ("select"))
        {
        open (1104);
        then (1500, [] {});
        select ("select a drum played", [this] (int k) { editor->content().selectDrum (k % 2 == 0 ? 0 : 2, true); });
        select ("select a kit cymbal played", [this] (int k) { editor->content().showKitCymbal (k % 2 == 0 ? 0 : 6, false); });
        then (0, [this] { close(); });
        }
        if (part ("drag"))
        {
            open (960);
            then (1500, [] {});
            drag();
            then (0, [this] { close(); });
        }
        if (part ("gl"))
        {
        open (1104);
        then (1500, [this] {
            std::printf ("gl: KIT page\n");
            listGl();
            editor->content().showPage (Content::cymbalPage);
        });
        then (4000, [this] {
            std::printf ("gl: CYMBAL tab\n");
            listGl();
            editor->content().showPage (Content::kitPage);
        });
        then (1500, [this] {
            std::printf ("gl: KIT page again\n");
            listGl();
            close();
        });
        }
        then (0, [this] {
            stop = true;
            juce::JUCEApplicationBase::quit();
        });
        startTimer (1);
    }

    ~Run() override
    {
        stop = true;
        if (audio.joinable())
            audio.join();
        if (probe.joinable())
            probe.join();
        close();
    }

private:
    struct Step
    {
        double delayMs;
        std::function<void()> fn;
    };

    void then (double delayMs, std::function<void()> fn) { steps.push_back ({ delayMs, std::move (fn) }); }

    void timerCallback() override
    {
        if (steps.empty())
            return;
        if (stepStart <= 0.0)
            stepStart = nowMs();
        if (nowMs() - stepStart < steps.front().delayMs)
            return;
        auto fn = std::move (steps.front().fn);
        steps.pop_front();
        stepStart = 0.0;
        fn();
    }

    void open (int width)
    {
        then (0, [this, width] {
            processor.setEditorPage (Content::kitPage);
            editor.reset (dynamic_cast<TympanisEditor*> (processor.createEditorIfNeeded()));
            editor->setSize (width, width * 2 / 3);
            window = std::make_unique<Window>();
            window->holder.setSize (editor->getWidth(), editor->getHeight());
            window->holder.addAndMakeVisible (*editor);
            window->setContentNonOwned (&window->holder, true);
            window->addToDesktop (window->getDesktopWindowStyleFlags()
                                  | (editor->wantsLayerBackedView() ? 0 : juce::ComponentPeer::windowRequiresSynchronousCoreGraphicsRendering));
            window->setTopLeftPosition (20, 20);
            window->setVisible (true);
        });
    }

    void close()
    {
        if (window != nullptr)
        {
            window->clearContentComponent();
            window->holder.removeChildComponent (editor.get());
        }
        editor.reset();
        window.reset();
    }

    tympanis::ui::WireView& kit() { return editor->content().kitViewForTest(); }

    void begin()
    {
        window->meter->reset();
        kit().resetDrawStats();
        {
            std::lock_guard<std::mutex> l (waitsLock);
            waits.clear();
        }
        cpu0 = threadCpuMs();
        proc0 = processCpuMs();
        t0 = nowMs();
    }

    void measure (const char* what, int width, double ms)
    {
        then (0, [this] { begin(); });
        then (ms, [this, what, width] {
            const double secs = (nowMs() - t0) * 0.001;
            const double cpu = threadCpuMs() - cpu0, proc = processCpuMs() - proc0;
            const auto& m = *window->meter;
            const auto& d = kit().drawStats();
            std::vector<double> w;
            {
                std::lock_guard<std::mutex> l (waitsLock);
                w = waits;
            }
            std::sort (w.begin(), w.end());
            const auto pct = [&w] (double q) { return w.empty() ? 0.0 : w[std::min (w.size() - 1, (size_t) (q * (double) w.size()))]; };
            std::printf ("%s %d x %d (wireframe at %.2f px a unit): message thread %.1f %% of a core, process %.1f %%; "
                         "paints %.1f/s, %.2f Mpx/s (mean %.2f ms, worst %.1f ms); "
                         "still drawings %d (%.0f ms); frames %.1f/s (mean %.2f ms, worst %.1f ms); "
                         "a message waits: median %.1f ms, p95 %.1f ms, worst %.1f ms\n",
                         what, width, width * 2 / 3, d.scale, 0.1 * cpu / secs, 0.1 * proc / secs, m.count / secs,
                         m.area * scale * scale / secs * 1.0e-6, m.count > 0 ? m.total / m.count : 0.0, m.worst, d.builds, d.buildMs,
                         d.frames / secs, d.frames > 0 ? d.frameMs / d.frames : 0.0, d.frameMsMax, pct (0.5), pct (0.95),
                         w.empty() ? 0.0 : w.back());
            std::fflush (stdout);
        });
    }

    // A selection made 20 times, 200 ms apart: the call's time (message thread), and the paints in
    // the 200 ms after each.
    void select (const char* what, std::function<void (int)> fn)
    {
        then (0, [this] {
            window->meter->reset();
            selectMs.clear();
        });
        for (int k = 0; k < 20; ++k)
            then (200, [this, fn, k] {
                const double c0 = threadCpuMs();
                fn (k);
                selectMs.push_back (threadCpuMs() - c0);
            });
        then (200, [this, what] {
            const auto& m = *window->meter;
            double sum = 0, worst = 0;
            for (double v : selectMs)
                sum += v, worst = std::max (worst, v);
            std::printf ("%s: the call %.2f ms (worst %.2f); then paints %.1f each, %.2f Mpx each (mean %.2f ms, worst %.1f ms)\n", what,
                         sum / (double) selectMs.size(), worst, m.count / 20.0, m.area * scale * scale / 20.0 * 1.0e-6,
                         m.count > 0 ? m.total / m.count : 0.0, m.worst);
            std::fflush (stdout);
        });
    }

    // The window resized as a drag does: a step every 40 ms from 960 x 640 to 1536 x 1024, then
    // left for 1.5 s.
    void drag()
    {
        then (0, [this] { begin(); });
        constexpr int dragSteps = 24;
        for (int k = 1; k <= dragSteps; ++k)
            then (40, [this, k] {
                const int w = 960 + (1536 - 960) * k / dragSteps;
                editor->setSize (w, w * 2 / 3);
                window->holder.setSize (editor->getWidth(), editor->getHeight());
            });
        then (40, [this] {
            const auto& d = kit().drawStats();
            const double secs = (nowMs() - t0) * 0.001;
            const double cpu = threadCpuMs() - cpu0;
            std::vector<double> w;
            {
                std::lock_guard<std::mutex> l (waitsLock);
                w = waits;
            }
            std::printf ("drag 960 x 640 to 1536 x 1024, %d steps in %.2f s: message thread %.0f ms (%.1f ms a step, %.0f %% of a core); "
                         "still drawings during it %d (%.0f ms); a message waited up to %.0f ms\n",
                         dragSteps, secs, cpu, cpu / dragSteps, 0.1 * cpu / secs, d.builds, d.buildMs,
                         w.empty() ? 0.0 : *std::max_element (w.begin(), w.end()));
            kit().resetDrawStats();
        });
        then (1500, [this] {
            const auto& d = kit().drawStats();
            std::printf ("drag, the 1.5 s after it: still drawings %d (%.0f ms), at %.2f px a unit\n", d.builds, d.buildMs, d.scale);
            std::fflush (stdout);
        });
    }

    void listGl()
    {
        int found = 0;
        if (window != nullptr)
            listOpenGL (*window, found);
        if (found == 0)
            std::printf ("    no OpenGL context attached\n");
        std::fflush (stdout);
    }

    // The audio thread: blocks in real time; while `playing`, the busy events from the start.
    void audioLoop()
    {
        juce::AudioBuffer<float> buf (2, kBlock);
        const auto period = std::chrono::nanoseconds ((int64_t) (1.0e9 * kBlock / kRate));
        auto deadline = std::chrono::steady_clock::now();
        std::vector<std::pair<int64_t, juce::MidiMessage>> ev;
        int64_t s = 0;
        size_t ei = 0;
        bool was = false;
        while (! stop)
        {
            const bool on = playing;
            if (on && ! was)
            {
                ev = busyEvents (processor, 30.0, playDrums, playCymbals);
                s = 0;
                ei = 0;
            }
            was = on;
            juce::MidiBuffer midi;
            if (on)
                for (; ei < ev.size() && ev[ei].first < s + kBlock; ++ei)
                    midi.addEvent (ev[ei].second, (int) std::max<int64_t> (0, ev[ei].first - s));
            buf.clear();
            processor.processBlock (buf, midi);
            s += kBlock;
            deadline += period;
            std::this_thread::sleep_until (deadline);
        }
    }

    // How long a message waits: one posted every 20 ms, timed when the message thread runs it.
    void probeLoop()
    {
        while (! stop)
        {
            const double posted = nowMs();
            juce::MessageManager::callAsync ([this, posted] {
                std::lock_guard<std::mutex> l (waitsLock);
                waits.push_back (nowMs() - posted);
            });
            std::this_thread::sleep_for (std::chrono::milliseconds (20));
        }
    }

    const float scale;
    TympanisProcessor processor;
    std::unique_ptr<TympanisEditor> editor;
    std::unique_ptr<Window> window;
    std::deque<Step> steps;
    double stepStart = 0.0;
    double cpu0 = 0, proc0 = 0, t0 = 0;
    std::atomic<bool> playing { false }, stop { false };
    Drums playDrums = Drums::groove; // set before `playing`
    bool playCymbals = true;
    std::thread audio, probe;
    std::mutex waitsLock;
    std::vector<double> waits;
    std::vector<double> selectMs;
};

class App final : public juce::JUCEApplicationBase
{
public:
    const juce::String getApplicationName() override { return "modalis_uitiming"; }
    const juce::String getApplicationVersion() override { return "1"; }
    bool moreThanOneInstanceAllowed() override { return true; }
    void anotherInstanceStarted (const juce::String&) override {}
    void suspended() override {}
    void resumed() override {}
    void systemRequestedQuit() override { quit(); }
    void unhandledException (const std::exception*, const juce::String&, int) override {}
    void initialise (const juce::String&) override
    {
        // not in a plugin bundle: the build's packed kit and presets (CMakeLists.txt; docs/BUILDS.md, "Packs in the bundle")
        TympanisProcessor::setPackFoldersForTools (MODALIS_TOOL_KIT_DIR, MODALIS_TOOL_PRESETS_DIR);
        float scale = 1.0f;
        bool gl = true;
        juce::String only;
        const auto args = getCommandLineParameterArray();
        for (int i = 0; i < args.size(); ++i)
        {
            if (args[i] == "--scale" && i + 1 < args.size())
                scale = args[++i].getFloatValue();
            else if (args[i] == "--no-opengl")
                gl = false;
            else if (args[i] == "--only" && i + 1 < args.size())
                only = args[++i];
        }
        run = std::make_unique<Run> (scale, gl, only);
    }
    void shutdown() override { run.reset(); }

private:
    std::unique_ptr<Run> run;
};
} // namespace

START_JUCE_APPLICATION (App)
