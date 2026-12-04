// Offline test for Distortion At Home: runs every mode and factory preset over a test loop, checks
// levels / latency / state, and snapshots the editor views to PNG.
// Usage: DistortionTest <outputDir> [site]   (site = just the 2x website screenshots)
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>

using namespace juce;

static constexpr double sr = 48000.0;

// 2 s: four kicks (pitch-swept sine) over a quiet saw bass, peaking around -6 dBFS
static AudioBuffer<float> testLoop()
{
    const int len = (int) (sr * 2.0);
    AudioBuffer<float> b (2, len);
    double kickPhase = 0.0, sawPhase = 0.0;
    Random rng (7);

    for (int i = 0; i < len; ++i)
    {
        const double t = (double) i / sr;
        const double tk = std::fmod (t, 0.5);
        const double f = 48.0 + 140.0 * std::exp (-tk * 28.0);
        kickPhase += f / sr;
        const float kick = (float) (std::sin (MathConstants<double>::twoPi * kickPhase) * std::exp (-tk * 7.0));
        sawPhase += 55.0 / sr;
        const float saw = (float) (2.0 * (sawPhase - std::floor (sawPhase)) - 1.0);
        const float hat = (std::fmod (t + 0.25, 0.5) < 0.03) ? (rng.nextFloat() - 0.5f) * 0.3f : 0.0f;
        const float v = 0.45f * kick + 0.08f * saw + hat;
        b.setSample (0, i, v);
        b.setSample (1, i, v * 0.97f);
    }
    return b;
}

static AudioBuffer<float> run (DistProcessor& p, const AudioBuffer<float>& in, int block = 256)
{
    p.prepareToPlay (sr, 256);
    AudioBuffer<float> out (in);
    MidiBuffer midi;
    for (int pos = 0; pos < in.getNumSamples(); pos += block)
    {
        const int n = jmin (block, in.getNumSamples() - pos);
        AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, n);
        p.processBlock (view, midi);
    }
    return out;
}

static bool finite (const AudioBuffer<float>& b)
{
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (b.getSample (ch, i)))
                return false;
    return true;
}

static float rmsDb (const AudioBuffer<float>& b) { return Decibels::gainToDecibels (b.getRMSLevel (0, 0, b.getNumSamples()), -120.0f); }

static void writeWav (const AudioBuffer<float>& b, const File& f)
{
    f.deleteFile();
    WavAudioFormat wav;
    std::unique_ptr<OutputStream> stream = f.createOutputStream();
    if (auto w = wav.createWriterFor (stream, AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24)))
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

static void set (DistProcessor& p, const char* id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

static void report (const String& name, const AudioBuffer<float>& in, const AudioBuffer<float>& out)
{
    std::cout << name.paddedRight (' ', 26) << " peak " << String (out.getMagnitude (0, out.getNumSamples()), 3)
              << "  rms " << String (rmsDb (out), 1) << " dB (in " << String (rmsDb (in), 1) << ")"
              << (finite (out) ? "" : "  NON-FINITE!") << std::endl;
}

static void snapshot (Component& c, const File& f)
{
    auto img = c.createComponentSnapshot (c.getLocalBounds());
    f.deleteFile();
    FileOutputStream fos (f);
    PNGImageFormat().writeImageToStream (img, fos);
    std::cout << "snapshot " << f.getFileName() << std::endl;
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    const File outDir { String (argc > 1 ? argv[1] : "dist_test") };
    outDir.createDirectory();
    const auto in = testLoop();
    writeWav (in, outDir.getChildFile ("input.wav"));

    // screenshots for the website, at 2x: DistortionTest <dir> site
    if (argc > 2 && String (argv[2]) == "site")
    {
        AudioBuffer<float> part (2, (int) (sr * 1.03));   // ends just after a kick, so the scope shows it
        for (int ch = 0; ch < 2; ++ch)
            part.copyFrom (ch, 0, in, ch, 0, part.getNumSamples());

        struct Shot { const char* file; int preset, view; };
        for (auto s : { Shot { "site_crank.png", 0, 0 }, Shot { "site_shape.png", 7, 1 }, Shot { "site_draw.png", 14, 1 } })
        {
            auto p = std::make_unique<DistProcessor>();
            p->presets->loadFactory (s.preset);
            if (s.preset == 0)
                set (*p, "drive", 22.0f);
            p->view = s.view;
            p->uiScale = 2.0f;
            run (*p, part);
            std::unique_ptr<AudioProcessorEditor> ed (p->createEditorAndMakeActive());
            auto* e = dynamic_cast<DistEditor*> (ed.get());
            e->tickForTest();
            snapshot (*e, outDir.getChildFile (s.file));
            p->editorBeingDeleted (ed.get());
        }
        return 0;
    }

    // --- every mode at +24 dB drive, auto gain on ---
    std::cout << "== modes (drive +24 dB, auto gain) ==" << std::endl;
    for (int m = 0; m < dist::NumModes; ++m)
    {
        auto p = std::make_unique<DistProcessor>();
        set (*p, "mode", (float) m);
        set (*p, "drive", 24.0f);
        auto out = run (*p, in);
        report (dist::modeNames()[m], in, out);
        writeWav (out, outDir.getChildFile ("mode_" + String (m) + "_" + dist::modeNames()[m].removeCharacters (" ") + ".wav"));
    }

    // --- auto gain across drive amounts (should stay roughly level) ---
    std::cout << "== auto gain, soft clip ==" << std::endl;
    for (float d : { 0.0f, 12.0f, 24.0f, 36.0f, 48.0f })
    {
        auto p = std::make_unique<DistProcessor>();
        set (*p, "mode", (float) dist::SoftClip);
        set (*p, "drive", d);
        report ("drive " + String (d, 0), in, run (*p, in));
    }

    // --- latency: MIX 0 must give back the input, delayed by the reported latency ---
    {
        auto p = std::make_unique<DistProcessor>();
        set (*p, "mix", 0.0f);
        set (*p, "drive", 30.0f);
        auto out = run (*p, in);
        const int lat = p->getLatencySamples();
        float maxDiff = 0.0f;
        for (int i = lat; i < in.getNumSamples(); ++i)
            maxDiff = jmax (maxDiff, std::abs (out.getSample (0, i) - in.getSample (0, i - lat)));
        std::cout << "latency " << lat << " samples, mix 0 vs delayed input max diff " << maxDiff << std::endl;

        // 50% mix of a clean (drive 0, soft clip) signal should not comb-filter: compare with the input level
        auto q = std::make_unique<DistProcessor>();
        set (*q, "mode", (float) dist::SoftClip);
        set (*q, "drive", 0.0f);
        set (*q, "mix", 50.0f);
        set (*q, "auto_gain", 0.0f);
        AudioBuffer<float> quiet (in);
        quiet.applyGain (0.1f);
        auto o2 = run (*q, quiet);
        std::cout << "mix 50% clean: rms " << rmsDb (o2) << " dB vs input " << rmsDb (quiet) << " dB" << std::endl;
    }

    // --- big host blocks (bigger than prepared) ---
    {
        auto p = std::make_unique<DistProcessor>();
        set (*p, "drive", 20.0f);
        auto a = run (*p, in, 256);
        auto q = std::make_unique<DistProcessor>();
        set (*q, "drive", 20.0f);
        auto b = run (*q, in, 1000);
        float d = 0.0f;
        for (int i = 0; i < in.getNumSamples(); ++i)
            d = jmax (d, std::abs (a.getSample (0, i) - b.getSample (0, i)));
        std::cout << "block 256 vs 1000 max diff " << d << std::endl;
    }

    // --- horse ---
    std::cout << "== horse ==" << std::endl;
    for (float h : { 0.0f, 0.5f, 1.0f })
    {
        auto p = std::make_unique<DistProcessor>();
        set (*p, "horse_mode", 1.0f);
        set (*p, "horse", h);
        auto out = run (*p, in);
        report ("horse " + String (h, 1), in, out);
        if (h == 1.0f)
            writeWav (out, outDir.getChildFile ("horse_max.wav"));
    }

    // --- factory presets ---
    std::cout << "== factory presets ==" << std::endl;
    {
        auto p = std::make_unique<DistProcessor>();
        for (int i = 0; i < p->presets->numFactory(); ++i)
        {
            p->presets->loadFactory (i);
            report (p->presets->factoryName (i), in, run (*p, in));
        }
    }

    // --- state: params + drawn curve survive a save / load; undo of a preset load ---
    {
        auto a = std::make_unique<DistProcessor>();
        a->presets->loadFactory (13);   // Drawn Staircase
        set (*a, "drive", 17.5f);
        auto c = a->getCurve();
        c[40] = 0.77f;
        a->setCurve (c);
        a->commitCurve();
        a->view = 1;
        MemoryBlock mb;
        a->getStateInformation (mb);

        auto b = std::make_unique<DistProcessor>();
        b->setStateInformation (mb.getData(), (int) mb.getSize());
        int diffs = 0;
        for (auto* prm : a->getParameters())
            if (auto* r = dynamic_cast<RangedAudioParameter*> (prm))
                if (std::abs (r->getValue() - b->apvts.getParameter (r->getParameterID())->getValue()) > 1.0e-5f)
                    ++diffs;
        const auto bc = b->getCurve();
        std::cout << "state roundtrip: param diffs " << diffs << ", curve[40] " << bc[40] << " (want 0.77), view " << b->view
                  << ", name '" << b->presets->currentName() << "'" << std::endl;

        auto u = std::make_unique<DistProcessor>();
        u->presets->loadFactory (7);   // Fold City
        const int modeAfter = u->currentMode();
        u->undoManager.undo();
        std::cout << "undo preset load: mode " << modeAfter << " -> " << u->currentMode() << " (want 4 -> 0), name '"
                  << u->presets->currentName() << "'" << std::endl;
        u->undoManager.redo();
        std::cout << "redo: mode " << u->currentMode() << std::endl;
    }

    // --- editor snapshots ---
    {
        auto p = std::make_unique<DistProcessor>();
        set (*p, "drive", 20.0f);
        run (*p, in);
        std::unique_ptr<AudioProcessorEditor> ed (p->createEditorAndMakeActive());
        auto* e = dynamic_cast<DistEditor*> (ed.get());
        e->tickForTest();
        snapshot (*e, outDir.getChildFile ("ui_crank.png"));
        e->setView (1);
        snapshot (*e, outDir.getChildFile ("ui_shape.png"));

        p->presets->loadFactory (14);   // Drawn Wobble
        run (*p, in);
        e->tickForTest();
        snapshot (*e, outDir.getChildFile ("ui_draw.png"));

        p->presets->loadFactory (11);   // 8-bit Garbage
        run (*p, in);
        e->tickForTest();
        snapshot (*e, outDir.getChildFile ("ui_quantize.png"));

        set (*p, "horse_mode", 1.0f);
        run (*p, in);
        e->tickForTest();
        snapshot (*e, outDir.getChildFile ("ui_horse.png"));

        p->editorBeingDeleted (ed.get());
        ed.reset();
    }

    return 0;
}
