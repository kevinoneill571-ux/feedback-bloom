// Feedback Bloom DSP: guitar-style acoustic feedback as a closed loop, run one sample at a time.
//
//   input ─► strings (tuned waveguides) ─► amp (drive, tanh clip, tone, cab) ─► out
//                 ▲                                                   │
//                 └── room: delay (distance + angle + sway), air loss, harmonic tilt ◄─┘
//
// Port of prototype/index.html (AudioWorklet). Plain C++17, no JUCE.
// Differences from the prototype: the clipper uses first-order antiderivative anti-aliasing
// (ADAA) instead of plain tanh, and gains are smoothed per sample. Block oversampling is not
// used because it would put its latency inside the loop and change the loop's phase/pitch.
#pragma once

#include <array>
#include <atomic>
#include <cmath>
#include <vector>
#include <algorithm>

#if defined (__clang__)
 #pragma clang diagnostic push
 #pragma clang diagnostic ignored "-Wsign-conversion"
 #pragma clang diagnostic ignored "-Wfloat-equal"
 #pragma clang diagnostic ignored "-Wimplicit-int-float-conversion"
#endif

namespace fb
{

struct Params
{
    float distance = 1.0f;   // m, 0.1..4
    float angle    = 0.5f;   // 0..1 → 0..5 ms extra delay
    float sway     = 0.2f;   // 0..1
    float feedback = 1.4f;   // 0..3
    float harmonic = 0.25f;  // 0..1
    float focus    = 2.0f;   // 0.5..6
    float release  = 4.0f;   // s, 0.2..10
    bool  hold     = false;
    float sustain  = 5.0f;   // s, 0.5..15
    float sympathy = 0.2f;   // 0..1
    float drive    = 8.0f;   // 1..40
    float tone     = 0.55f;  // 0..1
    float squeal   = 0.0f;   // 0..1
    float mix      = 1.0f;   // 0..1
    float out      = 0.5f;   // 0..1
    bool  damp     = false;
    // Dynamics
    float compThreshold = -3.0f;  // dB: overtone compressor threshold (+6 = off)
    float overtoneFocus = 0.8f;   // 0 = compress the whole sound, 1 = only the band above Split
    float compSplit     = 600.0f; // Hz: where the overtone band starts
    float compSpeed     = 0.4f;   // 0 = slow and smooth, 1 = fast
    float limitCeiling  = -1.0f;  // dBFS: output peak limiter
};

class FeedbackLoop
{
public:
    static constexpr int lowNote = 33, highNote = 88;          // A1 .. E6
    static constexpr int numStrings = highNote - lowNote + 1;   // 56

    // Read by the editor (written once per block on the audio thread).
    std::array<std::atomic<float>, numStrings> meterEnergy {}, meterGate {};
    std::atomic<float> meterRms { 0.0f };
    std::atomic<float> meterCompGr { 0.0f }, meterLimitGr { 0.0f };   // dB of gain reduction (≥ 0)
    std::atomic<float> meterCompDb { -100.0f };                          // overtone compressor's sidechain level

    // Output limiter look-ahead (report to the host as latency).
    int getLatencySamples() const { return L; }

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        // per-string ring buffers: longest string (A1) at 192 kHz needs ~3500 samples
        M = 1; while (M < (int) std::ceil (fs / 50.0) + 4) M <<= 1;
        mask = M - 1;
        buf.assign ((size_t) (numStrings * M), 0.0f);
        A = 1; while (A < (int) std::ceil (fs * 0.06)) A <<= 1;   // ≥ 60 ms of room delay
        amask = A - 1;
        abuf.assign ((size_t) A, 0.0f);

        for (int i = 0; i < numStrings; ++i)
        {
            const double f = 440.0 * std::pow (2.0, (lowNote + i - 69) / 12.0);
            freq[i] = (float) f;
            D[i] = (float) (fs / f - (1.0 - lpc) / lpc);         // compensate loss-filter delay
            const double w0 = 2.0 * pi * f / fs, Q = 25.0, al = std::sin (w0) / (2.0 * Q), a0 = 1.0 + al;
            b0[i] = (float) (al / a0); a1[i] = (float) (-2.0 * std::cos (w0) / a0); a2[i] = (float) ((1.0 - al) / a0);
        }
        cabHp = Biquad::make (Biquad::HP, 90.0, 0.7, fs);
        cabLp = Biquad::make (Biquad::LP, 5200.0, 0.8, fs);
        sqBp  = Biquad::make (Biquad::BP, 3300.0, 14.0, fs);
        splitHz = -1;                                                       // recompute the split filter for this rate
        L = std::max (1, (int) std::lround (0.0015 * fs));                 // 1.5 ms look-ahead
        limReq.assign ((size_t) (L + 1), 1.0f); limDelay.assign ((size_t) (L + 1), 0.0f); limBox.assign ((size_t) (L + 1), 1.0f);
        updateCoefficients (true);
        reset();
    }

    void reset()
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        std::fill (abuf.begin(), abuf.end(), 0.0f);
        lp.fill (0); x1.fill (0); x2.fill (0); y1.fill (0); y2.fill (0);
        act.fill (0); gateS.fill (0); en.fill (0);
        w = 0; aw = 0; swayPh = 0; airS = 0; hpS = 0;
        dcx = dcy = toneS = sq = 0; adaaPrev = 0; adaaPrevF = logCosh (0.0f);
        cabHp.clear(); cabLp.clear(); sqBp.clear();
        delayS = baseDelay;
        fbgS = fbg; driveS = p.drive; mixS = p.mix; outS = p.out;
        split.clear(); compEnv = 0;
        std::fill (limReq.begin(), limReq.end(), 1.0f); std::fill (limDelay.begin(), limDelay.end(), 0.0f);
        std::fill (limBox.begin(), limBox.end(), 1.0f);
        limBoxSum = (double) (L + 1); limG = 1; li = 0; bi = 0;
    }

    void setParams (const Params& np)
    {
        const bool stringsChanged = np.sustain != p.sustain;
        p = np;
        updateCoefficients (stringsChanged);
    }

    // Mono in, mono out (may be the same pointer). Runs in fixed 64-sample chunks so the
    // string gating behaves the same at any host block size.
    void process (const float* in, float* out, int n)
    {
        double sumSq = 0;
        blockCompGr = 0; blockLimitGr = 0; blockSide = 0;
        for (int start = 0; start < n; start += chunk)
            sumSq += processChunk (in + start, out + start, std::min (chunk, n - start));

        for (int i = 0; i < numStrings; ++i)
        {
            if (! std::isfinite (lp[i])) { reset(); break; }   // never let a NaN latch the loop
            meterEnergy[(size_t) i].store (en[i], std::memory_order_relaxed);
            meterGate[(size_t) i].store (gateS[i], std::memory_order_relaxed);
        }
        meterRms.store ((float) std::sqrt (sumSq / std::max (1, n)), std::memory_order_relaxed);
        meterCompGr.store (blockCompGr, std::memory_order_relaxed);
        meterLimitGr.store (blockLimitGr, std::memory_order_relaxed);
        meterCompDb.store (20.0f * std::log10 (blockSide + 1e-9f), std::memory_order_relaxed);
    }

    static float noteFrequency (int stringIndex) { return 440.0f * std::pow (2.0f, (lowNote + stringIndex - 69) / 12.0f); }

private:
    static constexpr int chunk = 64;

    double processChunk (const float* in, float* out, int n)
    {
        // Which strings get fed back this block: driven by what the input is playing.
        float mx = 0;
        for (int i = 0; i < numStrings; ++i) mx = std::max (mx, act[i]);
        for (int i = 0; i < numStrings; ++i)
        {
            float gt = 0;
            if (! p.damp && mx > 1e-5f)
                gt = std::pow (act[i] / mx, p.focus) * std::min (1.0f, act[i] / 0.003f);
            gateS[i] += gateSmooth * (gt - gateS[i]);
        }

        const float* gArr = p.damp ? gd.data() : g.data();
        const float sym = p.sympathy, harm = p.harmonic;
        const float sm = paramSmooth;
        double sumSq = 0;

        for (int s = 0; s < n; ++s)
        {
            const float x = in[s];
            fbgS += sm * (fbg - fbgS); driveS += sm * (p.drive - driveS);
            mixS += sm * (p.mix - mixS); outS += sm * (p.out - outS);

            // --- room: what the speaker played a moment ago ---
            swayPh += swayInc; if (swayPh > twoPi) swayPh -= twoPi;
            const float target = baseDelay + swayDepth * (1.0f + std::sin (swayPh));
            delayS += delaySmooth * (target - delayS);
            float rp = (float) aw - std::max (1.0f, delayS); if (rp < 0) rp += (float) A;
            const int k0 = (int) rp; const float fr = rp - (float) k0; const int k1 = (k0 + 1) & amask;
            const float a = abuf[(size_t) k0] + (abuf[(size_t) k1] - abuf[(size_t) k0]) * fr;
            airS += airA * (a - airS);
            hpS += hpA * (airS - hpS);
            const float fbSig = (airS * (1.0f - harm) + (airS - hpS) * harm * 2.2f) * fbgS;

            // --- strings ---
            float sum = 0;
            for (int i = 0; i < numStrings; ++i)
            {
                const float y = b0[i] * (x - x2[i]) - a1[i] * y1[i] - a2[i] * y2[i];
                x2[i] = x1[i]; x1[i] = x; y2[i] = y1[i]; y1[i] = y;
                const float ay = std::abs (y);
                act[i] += (ay > act[i] ? atk : rel) * (ay - act[i]);

                float* line = buf.data() + (size_t) i * (size_t) M;
                float r = (float) w - D[i]; if (r < 0) r += (float) M;
                const int i0 = (int) r; const float f2 = r - (float) i0; const int i1 = (i0 + 1) & mask;
                const float v = line[i0] + (line[i1] - line[i0]) * f2;
                lp[i] += lpc * (v - lp[i]);
                line[w] = lp[i] * gArr[i] + inj[i] * (x * sym + fbSig * gateS[i]);
                sum += v;
                en[i] += 0.0005f * (std::abs (v) - en[i]);
            }
            w = (w + 1) & mask;

            // --- amp ---
            const float pre = (x + sum * 0.8f + sq) * driveS + bias;
            const float am = tanhAdaa (pre) - tanhBias;
            const float dc = am - dcx + 0.995f * dcy; dcx = am; dcy = dc;
            toneS += toneA * (dc - toneS);
            const float amp = cabLp.process (cabHp.process (toneS));
            sq = sqBp.process (amp) * sqAmt;

            // --- speaker into the room ---
            abuf[(size_t) aw] = amp; aw = (aw + 1) & amask;

            // --- overtone compressor: on what you hear, after the speaker feeds the room, so the bloom itself
            // behaves the same. Overtone Focus moves it from the whole sound onto the band above Split. ---
            const float lo = split.process (amp), hi = amp - lo, of = p.overtoneFocus;
            const float sc = std::abs (lo * (1.0f - of) + hi);
            compEnv += (sc > compEnv ? cAtk : cRel) * (sc - compEnv);
            const float over = 20.0f * std::log10 (compEnv + 1e-9f) - p.compThreshold;
            float grDb = 0;
            if (over > knee * 0.5f) grDb = over * slope;
            else if (over > -knee * 0.5f) { const float k = over + knee * 0.5f; grDb = k * k / (2.0f * knee) * slope; }
            const float cg = std::pow (10.0f, -grDb / 20.0f);
            const float heard = lo * (1.0f - of * (1.0f - cg)) + hi * cg;
            blockCompGr = std::max (blockCompGr, grDb); blockSide = std::max (blockSide, compEnv);

            // --- output: mix, volume (50% = -6 dB), then the look-ahead peak limiter ---
            const float o = limit ((heard * mixS + x * (1.0f - mixS)) * outS);
            out[s] = o;
            sumSq += (double) o * o;
        }
        return sumSq;
    }

    static constexpr double pi = 3.14159265358979323846;
    static constexpr float twoPi = 6.283185307f;
    static constexpr float lpc = 0.62f;
    static constexpr float bias = 0.2f;

    struct Biquad
    {
        enum Type { LP, HP, BP };
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        static Biquad make (Type t, double f, double Q, double fs)
        {
            const double w0 = 2.0 * pi * f / fs, c = std::cos (w0), al = std::sin (w0) / (2.0 * Q), a0 = 1.0 + al;
            double B0, B1, B2;
            if (t == LP)      { B0 = (1 - c) / 2; B1 = 1 - c;    B2 = (1 - c) / 2; }
            else if (t == HP) { B0 = (1 + c) / 2; B1 = -(1 + c); B2 = (1 + c) / 2; }
            else              { B0 = al;          B1 = 0;        B2 = -al; }
            Biquad q; q.b0 = (float) (B0 / a0); q.b1 = (float) (B1 / a0); q.b2 = (float) (B2 / a0);
            q.a1 = (float) (-2 * c / a0); q.a2 = (float) ((1 - al) / a0); return q;
        }
        float process (float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
        void clear() { z1 = z2 = 0; }
        void setCoefficients (const Biquad& o) { b0 = o.b0; b1 = o.b1; b2 = o.b2; a1 = o.a1; a2 = o.a2; }
    };

    // Look-ahead peak limiter: never lets a sample past the ceiling. The window minimum of the gain each
    // sample needs, box-averaged over the same window, reaches every peak in time; then a smooth release.
    float limit (float v)
    {
        const int N = L + 1;
        limReq[(size_t) li] = std::min (1.0f, limCeil / std::max (1e-9f, std::abs (v)));
        limDelay[(size_t) li] = v;
        float m = 1.0f;
        for (int k = 0; k < N; ++k) m = std::min (m, limReq[(size_t) k]);
        limBoxSum += (double) m - (double) limBox[(size_t) bi]; limBox[(size_t) bi] = m; bi = (bi + 1) % N;
        const float b = (float) (limBoxSum / N);
        limG = b < limG ? b : limG + limRel * (b - limG);
        li = (li + 1) % N;
        const float y = limDelay[(size_t) li] * limG;                   // the sample from L samples ago
        blockLimitGr = std::max (blockLimitGr, -20.0f * std::log10 (std::max (1e-6f, limG)));
        return std::clamp (y, -limCeil, limCeil);
    }

    // log(cosh(x)), overflow-safe: the antiderivative of tanh.
    static float logCosh (float x) { const float ax = std::abs (x); return ax + std::log1p (std::exp (-2.0f * ax)) - 0.69314718f; }

    // First-order ADAA tanh: far less aliasing than plain tanh at high drive, half a sample of delay.
    float tanhAdaa (float x)
    {
        const float Fx = logCosh (x);
        const float d = x - adaaPrev;
        const float y = std::abs (d) > 1e-4f ? (Fx - adaaPrevF) / d : std::tanh (0.5f * (x + adaaPrev));
        adaaPrev = x; adaaPrevF = Fx;
        return y;
    }

    void updateCoefficients (bool strings)
    {
        if (strings)
            for (int i = 0; i < numStrings; ++i)
            {
                const double f = freq[i];
                const double t60 = p.sustain * std::pow (220.0 / f, 0.3);
                g[i] = (float) std::pow (10.0, -3.0 / (t60 * f));
                gd[i] = (float) std::pow (10.0, -3.0 / (0.06 * f));
                const double wv = 2.0 * pi * f / fs, c = lpc;
                const double H = c / std::sqrt (1.0 - 2.0 * (1.0 - c) * std::cos (wv) + (1.0 - c) * (1.0 - c));
                inj[i] = (float) std::max (1e-5, 1.0 - g[i] * H);   // ≈ unity gain at resonance
            }
        const double d = p.distance;
        baseDelay = (float) ((d / 343.0 + p.angle * 0.005) * fs);
        const double airGain = std::min (1.5, 0.75 / std::pow (d, 0.7));
        airA = (float) (1.0 - std::exp (-2.0 * pi * (14000.0 / (1.0 + d * 0.6)) / fs));
        hpA = (float) (1.0 - std::exp (-2.0 * pi * 350.0 / fs));
        fbg = (float) (p.feedback * airGain * 2.3 / p.drive);
        atk = (float) (1.0 - std::exp (-1.0 / (0.01 * fs)));
        rel = p.hold ? 0.0f : (float) (1.0 - std::exp (-1.0 / (p.release * fs)));
        toneA = (float) (1.0 - std::exp (-2.0 * pi * (600.0 * std::pow (2.0, p.tone * 4.5)) / fs));
        sqAmt = p.squeal * p.squeal * 0.5f;
        const double sp = p.compSpeed;
        cAtk = (float) (1.0 - std::exp (-1.0 / ((0.040 + (0.003 - 0.040) * sp) * fs)));
        cRel = (float) (1.0 - std::exp (-1.0 / ((0.800 + (0.080 - 0.800) * sp) * fs)));
        limCeil = (float) std::pow (10.0, p.limitCeiling / 20.0);
        if (std::abs (p.compSplit - splitHz) > 0.5f) { splitHz = p.compSplit; split.setCoefficients (Biquad::make (Biquad::LP, splitHz, 0.5, fs)); }
        limRel = (float) (1.0 - std::exp (-1.0 / (0.08 * fs)));
        swayInc = (float) (2.0 * pi * 0.21 / fs);
        swayDepth = (float) (p.sway * 0.0015 * fs);
        delaySmooth = (float) (1.0 - std::exp (-1.0 / (0.026 * fs)));
        paramSmooth = (float) (1.0 - std::exp (-1.0 / (0.02 * fs)));
        gateSmooth = (float) (1.0 - std::exp (-(double) chunk / (0.032 * fs)));   // per chunk, ~32 ms
    }

    double fs = 48000.0;
    Params p;
    int M = 4096, mask = 4095, A = 16384, amask = 16383, w = 0, aw = 0;
    std::vector<float> buf, abuf;
    std::array<float, numStrings> freq {}, D {}, lp {}, g {}, gd {}, inj {}, b0 {}, a1 {}, a2 {},
                                  x1 {}, x2 {}, y1 {}, y2 {}, act {}, gateS {}, en {};
    Biquad cabHp, cabLp, sqBp;
    float baseDelay = 0, delayS = 0, swayPh = 0, swayInc = 0, swayDepth = 0, airS = 0, hpS = 0, airA = 0, hpA = 0;
    float fbg = 0, fbgS = 0, driveS = 8, mixS = 1, outS = 0.5f, atk = 0, rel = 0, toneA = 0, sqAmt = 0;
    float dcx = 0, dcy = 0, toneS = 0, sq = 0, adaaPrev = 0, adaaPrevF = 0;
    float delaySmooth = 0, paramSmooth = 0, gateSmooth = 0.04f;
    // dynamics
    static constexpr float knee = 6.0f, slope = 1.0f - 1.0f / 6.0f;      // 6 dB soft knee, 6:1
    Biquad split; float splitHz = -1, compEnv = 0, cAtk = 0, cRel = 0;
    int L = 72, li = 0, bi = 0;
    std::vector<float> limReq, limDelay, limBox;
    double limBoxSum = 0;
    float limG = 1, limCeil = 0.89f, limRel = 0;
    float blockCompGr = 0, blockLimitGr = 0, blockSide = 0;
    const float tanhBias = std::tanh (bias);
};

} // namespace fb

#if defined (__clang__)
 #pragma clang diagnostic pop
#endif
