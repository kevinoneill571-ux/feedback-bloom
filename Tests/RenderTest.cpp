// Offline render test for Feedback Bloom.
//   RenderTest                      renders test sounds through every preset at 44.1/48/96 kHz
//   RenderTest --snapshot ui.png    also writes a picture of the editor
//   RenderTest --vst3 path.vst3     also loads the built VST3 and checks it renders the same
//   RenderTest --wav dir            also writes each Default-preset render as a WAV
// Reports level per second, the dominant note per 2 s, NaNs, and real-time CPU load.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "../Source/PluginProcessor.h"
#include <iostream>

using namespace juce;

namespace
{
    const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    String noteName (int m) { return String (names[m % 12]) + String (m / 12 - 1); }
    double mtof (int m) { return 440.0 * std::pow (2.0, (m - 69) / 12.0); }

    // Test sounds (same as the prototype's sound bank).
    std::vector<float> decayingSine (double sr, double secs)
    {
        std::vector<float> d ((size_t) (sr * secs));
        for (size_t i = 0; i < d.size(); ++i) { const double t = (double) i / sr; d[i] = (float) (0.6 * std::min (1.0, t / 0.003) * std::exp (-t / 0.8) * std::sin (2 * MathConstants<double>::pi * 220 * t)); }
        return d;
    }
    void rhodesAdd (std::vector<float>& d, double sr, double t0, int midi, double vel, double len)
    {
        const double f = mtof (midi), w = 2 * MathConstants<double>::pi * f / sr, bellF = f * 7.02, wb = 2 * MathConstants<double>::pi * bellF / sr;
        const bool bellOn = bellF < sr * 0.42; const double tau2 = 3.6 * std::pow (220.0 / f, 0.45);
        const size_t n0 = (size_t) (t0 * sr), nl = (size_t) ((len + 0.4) * sr);
        for (size_t k = 0; k < nl && n0 + k < d.size(); ++k)
        {
            const double t = (double) k / sr;
            double env = (1 - std::exp (-t / 0.0015)) * (0.55 * std::exp (-t / 0.35) + 0.45 * std::exp (-t / tau2));
            if (t > len) env *= std::exp (-(t - len) / 0.05);
            const double I = vel * (1.8 * std::exp (-t / 0.05) + 0.4 * std::exp (-t / 0.9));
            double s = std::sin (w * (double) k + I * std::sin (w * (double) k));
            if (bellOn) s += 0.18 * vel * std::exp (-t / 0.12) * std::sin (wb * (double) k);
            s = s + 0.22 * vel * s * s;
            d[n0 + k] += (float) (0.35 * vel * env * s);
        }
    }
    void normalise (std::vector<float>& d)
    {
        float x1 = 0, y1 = 0, mx = 0;
        for (auto& v : d) { const float y = v - x1 + 0.999f * y1; x1 = v; y1 = y; v = y; mx = std::max (mx, std::abs (y)); }
        if (mx > 0) for (auto& v : d) v *= 0.7f / mx;
    }

    struct Result { String levels, notes; bool bad = false; double cpu = 0; std::vector<float> out; };

    Result render (AudioProcessor& p, const std::vector<float>& input, double sr, int block, double secs)
    {
        p.setPlayConfigDetails (2, 2, sr, block);
        p.prepareToPlay (sr, block);
        p.reset();
        const int total = (int) (sr * secs);
        Result r; r.out.resize ((size_t) total);
        AudioBuffer<float> buf (2, block); MidiBuffer midi;
        const auto t0 = Time::getMillisecondCounterHiRes();
        for (int pos = 0; pos < total; pos += block)
        {
            const int n = std::min (block, total - pos);
            AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, n);
            for (int i = 0; i < n; ++i)
            {
                const float v = (size_t) (pos + i) < input.size() ? input[(size_t) (pos + i)] : 0.0f;
                view.setSample (0, i, v); view.setSample (1, i, v);
            }
            p.processBlock (view, midi);
            for (int i = 0; i < n; ++i) r.out[(size_t) (pos + i)] = view.getSample (0, i);
        }
        r.cpu = (Time::getMillisecondCounterHiRes() - t0) / 1000.0 / secs;
        p.releaseResources();

        for (int s = 0; s < (int) secs; ++s)
        {
            double a = 0; for (int i = (int) (s * sr); i < (int) ((s + 1) * sr); ++i) { a += r.out[(size_t) i] * r.out[(size_t) i]; if (! std::isfinite (r.out[(size_t) i])) r.bad = true; }
            r.levels << String (roundToInt (10 * std::log10 (a / sr + 1e-12))) << " ";
        }
        for (int s = 0; s + 2 <= (int) secs; s += 2)
        {
            double best = -1; int bm = 0;
            for (int m = 33; m < 100; ++m)
            {
                const double c = 2 * std::cos (2 * MathConstants<double>::pi * mtof (m) / sr); double s1 = 0, s2 = 0;
                for (int i = (int) (s * sr); i < (int) ((s + 2) * sr); ++i) { const double s0 = r.out[(size_t) i] + c * s1 - s2; s2 = s1; s1 = s0; }
                const double pw = s1 * s1 + s2 * s2 - c * s1 * s2; if (pw > best) { best = pw; bm = m; }
            }
            r.notes << noteName (bm) << " ";
        }
        return r;
    }

    void writeWav (const File& f, const std::vector<float>& d, double sr)
    {
        f.deleteFile();
        WavAudioFormat wav;
        std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (new FileOutputStream (f), sr, 1, 24, {}, 0));
        if (! w) return;
        AudioBuffer<float> b (1, (int) d.size()); b.copyFrom (0, 0, d.data(), (int) d.size());
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    String snapshot, vst3, wavDir; bool calibrate = false;
    for (int i = 1; i < argc; ++i) if (String (argv[i]) == "--dynamics") calibrate = true;
    for (int i = 1; i + 1 < argc; ++i)
    {
        const String a (argv[i]);
        if (a == "--snapshot") snapshot = argv[i + 1];
        if (a == "--vst3") vst3 = argv[i + 1];
        if (a == "--wav") wavDir = argv[i + 1];
    }

    int failures = 0;
    const double secs = 12;

    // Dynamics: per preset, each Bloom Ceiling: peak sidechain, bloom GR, limiter GR and output peak per 2 s.
    if (calibrate)
    {
        const double sr = 48000;
        std::vector<float> rhodes ((size_t) (sr * 6)); rhodesAdd (rhodes, sr, 0.02, 57, 0.85, 4.5); normalise (rhodes);
        std::vector<float> chord ((size_t) (sr * 7)); { int j = 0; for (int m : { 48, 52, 55, 59, 62 }) rhodesAdd (chord, sr, 0.02 + j++ * 0.018, m, 0.7, 5); } normalise (chord);
        FeedbackBloomProcessor proc;
        for (int pr = 0; pr < proc.getNumPrograms(); ++pr)
            for (float ceil : { 0.0f, -12.0f, -20.0f })
                for (auto* snd : { &rhodes, &chord })
                {
                    proc.setCurrentProgram (pr);
                    auto* c = proc.apvts.getParameter ("compThreshold"); c->setValueNotifyingHost (c->convertTo0to1 (ceil));
                    proc.setPlayConfigDetails (2, 2, sr, 512); proc.prepareToPlay (sr, 512); proc.reset();
                    AudioBuffer<float> buf (2, 512); MidiBuffer midi;
                    String line; float side = -100, gr = 0, lgr = 0, pk = 0, rms = 0; int cnt = 0;
                    for (int b = 0; b < (int) (sr * secs / 512); ++b)
                    {
                        for (int i = 0; i < 512; ++i) { const size_t k = (size_t) (b * 512 + i); const float v = k < snd->size() ? (*snd)[k] : 0; buf.setSample (0, i, v); buf.setSample (1, i, v); }
                        proc.processBlock (buf, midi);
                        side = std::max (side, proc.loop.meterCompDb.load()); gr = std::max (gr, proc.loop.meterCompGr.load());
                        lgr = std::max (lgr, proc.loop.meterLimitGr.load()); pk = std::max (pk, buf.getMagnitude (0, 0, 512));
                        rms += buf.getRMSLevel (0, 0, 512) * buf.getRMSLevel (0, 0, 512); ++cnt;
                        if ((b + 1) % (int) (sr * 2 / 512) == 0)
                        {
                            line << "[" << String (side, 0) << " " << String (gr, 1) << " " << String (lgr, 1) << " " << String (Decibels::gainToDecibels (pk), 1)
                                 << " " << String (Decibels::gainToDecibels (std::sqrt (rms / cnt)), 0) << "] ";
                            side = -100; gr = lgr = pk = rms = 0; cnt = 0;
                        }
                    }
                    std::cout << String (proc.getProgramName (pr)).paddedRight (' ', 14) << (snd == &rhodes ? "A3    " : "Cmaj9 ")
                              << "ceil " << String (ceil, 0).paddedLeft (' ', 3) << "  " << line << "\n";
                }
        std::cout << "[sidechain dB, bloom GR dB, limiter GR dB, out peak dBFS, out rms dB] per 2 s\n";
        return 0;
    }
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        auto sine = decayingSine (sr, 6);
        std::vector<float> rhodes ((size_t) (sr * 6)); rhodesAdd (rhodes, sr, 0.02, 57, 0.85, 4.5); normalise (rhodes);
        std::vector<float> chord ((size_t) (sr * 7)); { int j = 0; for (int m : { 48, 52, 55, 59, 62 }) rhodesAdd (chord, sr, 0.02 + j++ * 0.018, m, 0.7, 5); } normalise (chord);
        const std::pair<const char*, std::vector<float>*> sounds[] = { { "decaying sine A3", &sine }, { "Rhodes A3", &rhodes }, { "Rhodes Cmaj9", &chord } };

        std::cout << "=== " << sr << " Hz\n";
        FeedbackBloomProcessor proc;
        for (int pr = 0; pr < proc.getNumPrograms(); ++pr)
        {
            if (sr != 48000.0 && pr != 0) continue;   // every preset at 48 kHz, Default at the others
            proc.setCurrentProgram (pr);
            for (auto& [name, data] : sounds)
            {
                const int block = pr == 0 && sr == 44100.0 ? 333 : 512;   // odd block size once
                auto r = render (proc, *data, sr, block, secs);
                std::cout << String (proc.getProgramName (pr)).paddedRight (' ', 14) << String (name).paddedRight (' ', 18)
                          << "dB/s: " << r.levels << "| notes: " << r.notes << "| cpu " << String (r.cpu * 100, 1) << "%"
                          << (r.bad ? "  NaN/Inf!" : "") << "\n";
                if (r.bad) ++failures;
                if (wavDir.isNotEmpty() && pr == 0 && sr == 48000.0)
                    writeWav (File (wavDir).getChildFile (String (name).replaceCharacter (' ', '-') + ".wav"), r.out, sr);
            }
        }
    }

    // Damp must choke a bloom fast.
    {
        FeedbackBloomProcessor proc; proc.setCurrentProgram (0);
        auto* damp = proc.apvts.getParameter ("damp");
        const double sr = 48000; auto sine = decayingSine (sr, 6);
        proc.setPlayConfigDetails (2, 2, sr, 512); proc.prepareToPlay (sr, 512);
        AudioBuffer<float> buf (2, 512); MidiBuffer midi; double before = 0, after = 0;
        for (int b = 0; b < (int) (sr * 6 / 512); ++b)
        {
            if (b == (int) (sr * 4 / 512)) damp->setValueNotifyingHost (1.0f);
            for (int i = 0; i < 512; ++i) { const size_t k = (size_t) (b * 512 + i); const float v = k < sine.size() ? sine[k] : 0; buf.setSample (0, i, v); buf.setSample (1, i, v); }
            proc.processBlock (buf, midi);
            const double t = b * 512 / sr;
            for (int i = 0; i < 512; ++i) { const double y = buf.getSample (0, i); if (t > 3.5 && t < 4) before += y * y; if (t > 5.5) after += y * y; }
        }
        const double drop = 10 * std::log10 ((after + 1e-12) / (before + 1e-12));
        std::cout << "Damp: level 1.5 s after damping vs before: " << String (drop, 1) << " dB\n";
        if (drop > -30) ++failures;
    }

    // The limiter must hold its ceiling even when driven hard.
    {
        FeedbackBloomProcessor proc; proc.setCurrentProgram (3);   // Wall of Sound
        auto set = [&] (const char* id, float v) { auto* q = proc.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        set ("output", 1.0f); set ("limitCeiling", -3.0f); set ("compThreshold", 6.0f);
        const double sr = 48000;
        std::vector<float> chord ((size_t) (sr * 7)); { int j = 0; for (int m : { 48, 52, 55, 59, 62 }) rhodesAdd (chord, sr, 0.02 + j++ * 0.018, m, 0.7, 5); } normalise (chord);
        auto r = render (proc, chord, sr, 512, 8);
        float pk = 0; for (float v : r.out) pk = std::max (pk, std::abs (v));
        std::cout << "Limiter at -3 dB, Volume 100%: output peak " << String (Decibels::gainToDecibels (pk), 2) << " dBFS, latency "
                  << proc.getLatencySamples() << " samples\n";
        if (pk > Decibels::decibelsToGain (-3.0f) + 1e-5f) ++failures;
    }

    if (snapshot.isNotEmpty())
    {
        FeedbackBloomProcessor proc;
        std::unique_ptr<AudioProcessorEditor> ed (proc.createEditor());
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        File f (snapshot); f.deleteFile(); FileOutputStream os (f); PNGImageFormat().writeImageToStream (img, os);
        std::cout << "Snapshot written: " << snapshot << "\n";
    }

    if (vst3.isNotEmpty())
    {
        AudioPluginFormatManager fm; fm.addDefaultFormats();
        OwnedArray<PluginDescription> types;
        for (auto* f : fm.getFormats()) f->findAllTypesForFile (types, vst3);
        String err;
        std::unique_ptr<AudioPluginInstance> plugin = types.isEmpty() ? nullptr : fm.createPluginInstance (*types[0], 48000.0, 512, err);
        if (! plugin) { std::cout << "VST3 failed to load: " << err << "\n"; ++failures; }
        else
        {
            auto sine = decayingSine (48000, 6);
            auto host = render (*plugin, sine, 48000, 512, secs);
            FeedbackBloomProcessor direct;
            auto ref = render (direct, sine, 48000, 512, secs);
            double diff = 0; for (size_t i = 0; i < ref.out.size(); ++i) diff = std::max (diff, (double) std::abs (ref.out[i] - host.out[i]));
            std::cout << "VST3 " << plugin->getName() << ": dB/s " << host.levels << "| notes " << host.notes
                      << "| max diff vs direct " << String (diff, 6) << "\n";
            if (host.bad || diff > 1e-3) ++failures;
        }
    }

    std::cout << (failures == 0 ? "ALL OK\n" : "FAILURES\n");
    return failures == 0 ? 0 : 1;
}
