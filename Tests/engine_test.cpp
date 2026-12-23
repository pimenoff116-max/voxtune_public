// Standalone DSP smoke tests for the VoxTune pitch engine (no JUCE required).
// Build: g++ -O2 -std=c++17 Tests/engine_test.cpp Source/dsp/PitchEngine.cpp -o engine_test

#include "../Source/dsp/PitchEngine.h"

#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

using namespace voxtune;

static constexpr double kSr = 48000.0;

// --- simple signal helpers ---------------------------------------------------

static std::vector<float> makeSine (double hz, double seconds, double amp = 0.4,
                                    double vibRateHz = 0.0, double vibDepthCents = 0.0)
{
    const int n = (int) (seconds * kSr);
    std::vector<float> x ((size_t) n);
    double phase = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / kSr;
        const double f = hz * std::exp2 ((vibDepthCents / 1200.0) * std::sin (2.0 * M_PI * vibRateHz * t));
        phase += 2.0 * M_PI * f / kSr;
        x[(size_t) i] = (float) (amp * (std::sin (phase) + 0.35 * std::sin (2.0 * phase) + 0.15 * std::sin (3.0 * phase)));
    }
    return x;
}

// Normalised autocorrelation pitch estimator on x[from, to)
static double estimateHz (const std::vector<float>& x, int from, int to, double sr = kSr)
{
    if (to - from < 4096) { to = from + 4096; }
    if (to > (int) x.size()) to = (int) x.size();

    int minLag = (int) (sr / 1500.0);
    int maxLag = (int) (sr / 60.0);
    std::vector<double> r ((size_t) maxLag + 2, 0.0);

    for (int lag = minLag; lag <= maxLag; ++lag)
    {
        double s = 0, e1 = 0, e2 = 0;
        for (int i = from; i + lag < to; ++i)
        {
            const double a = x[(size_t) i], b = x[(size_t) i + lag];
            s += a * b; e1 += a * a; e2 += b * b;
        }
        r[(size_t) lag] = s / std::sqrt (e1 * e2 + 1e-30);
    }

    double best = 0;
    for (int lag = minLag; lag <= maxLag; ++lag) best = std::max (best, r[(size_t) lag]);

    int pick = -1;
    for (int lag = minLag + 1; lag < maxLag; ++lag)
        if (r[(size_t) lag] >= 0.9 * best && r[(size_t) lag] >= r[(size_t) lag - 1] && r[(size_t) lag] >= r[(size_t) lag + 1])
        { pick = lag; break; }
    if (pick < 0) return 0.0;

    const double s0 = r[(size_t) pick - 1], s1 = r[(size_t) pick], s2 = r[(size_t) pick + 1];
    const double denom = s0 - 2 * s1 + s2;
    double shift = 0.0;
    if (std::fabs (denom) > 1e-12) shift = 0.5 * (s0 - s2) / denom;
    return sr / (pick + shift);
}

static double centsBetween (double a, double b) { return 1200.0 * std::log2 (a / b); }

struct RunResult { std::vector<float> out; std::vector<float> outR; double latencyMs = 0; };

static RunResult run (const std::vector<float>& in, EngineParams p, int channels = 1)
{
    PitchEngine e;
    e.prepare (kSr);

    RunResult res;
    res.out.assign (in.size(), 0.0f);
    if (channels == 2)
        res.outR.assign (in.size(), 0.0f);
    res.latencyMs = 1000.0 * e.getLatencySamples() / kSr;

    const int block = 512;
    for (int pos = 0; pos < (int) in.size(); pos += block)
    {
        const int n = std::min (block, (int) in.size() - pos);
        const float* ins[2] = { in.data() + pos, nullptr };
        float* outs[2] = { res.out.data() + pos, nullptr };
        if (channels == 2)
        {
            ins[1] = in.data() + pos;
            outs[1] = res.outR.data() + pos;
        }
        e.processBlock (ins, outs, channels, n, p);
    }
    return res;
}

// --- tests -------------------------------------------------------------------

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf ("  FAIL: " __VA_ARGS__); std::printf ("\n"); } } while (0)

int main()
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    std::printf ("latency: ");
    {
        PitchEngine e; e.prepare (kSr);
        std::printf ("%d samples (%.1f ms @ 48k)\n", e.getLatencySamples(), 1000.0 * e.getLatencySamples() / kSr);
    }

    // 1. In-tune note passes through unchanged (chromatic scale)
    {
        auto x = makeSine (440.0, 2.0);
        EngineParams p; p.scale = 0; p.key = 0; p.amount = 1.0f; p.retuneMs = 10.0f;
        auto r = run (x, p);
        const double hz = estimateHz (r.out, (int) (1.2 * kSr), (int) (1.9 * kSr));
        std::printf ("1) steady 440 Hz in-tune -> %.2f Hz\n", hz);
        CHECK (std::fabs (centsBetween (hz, 440.0)) < 5.0, "in-tune note moved: %.2f Hz", hz);
    }

    // 2. Off-note is snapped to the nearest scale note (C major: 452 Hz -> A4 = 440)
    {
        auto x = makeSine (452.0, 2.0);
        EngineParams p; p.scale = 1; p.key = 0; p.amount = 1.0f; p.retuneMs = 10.0f;
        auto r = run (x, p);
        const double hz = estimateHz (r.out, (int) (1.2 * kSr), (int) (1.9 * kSr));
        std::printf ("2) 452 Hz in C major -> %.2f Hz (target 440)\n", hz);
        CHECK (std::fabs (centsBetween (hz, 440.0)) < 8.0, "did not snap to A4: %.2f Hz", hz);
    }

    // 3. Chromatic: 458 Hz -> A#4 (466.16)
    {
        auto x = makeSine (458.0, 2.0);
        EngineParams p; p.scale = 0; p.amount = 1.0f; p.retuneMs = 10.0f;
        auto r = run (x, p);
        const double hz = estimateHz (r.out, (int) (1.2 * kSr), (int) (1.9 * kSr));
        std::printf ("3) 458 Hz chromatic -> %.2f Hz (target 466.16)\n", hz);
        CHECK (std::fabs (centsBetween (hz, 466.1638)) < 8.0, "wrong chromatic target: %.2f Hz", hz);
    }

    // 4. Vibrato gets flattened
    {
        auto x = makeSine (440.0, 3.0, 0.4, 5.0, 40.0);   // +-40 cents @ 5 Hz
        EngineParams p; p.scale = 1; p.key = 0; p.amount = 1.0f; p.retuneMs = 5.0f;

        double mnIn = 1e9, mxIn = 0;
        for (double t = 1.0; t < 2.3; t += 0.05)
        {
            double hz = estimateHz (x, (int) (t * kSr), (int) ((t + 0.12) * kSr));
            if (hz > 0) { mnIn = std::min (mnIn, hz); mxIn = std::max (mxIn, hz); }
        }

        auto r = run (x, p);
        double mn = 1e9, mx = 0;
        for (double t = 1.0; t < 2.3; t += 0.05)
        {
            double hz = estimateHz (r.out, (int) (t * kSr), (int) ((t + 0.12) * kSr));
            if (hz > 0) { mn = std::min (mn, hz); mx = std::max (mx, hz); }
        }
        const double spreadIn  = centsBetween (mxIn, mnIn);
        const double spreadOut = centsBetween (mx, mn);
        std::printf ("4) vibrato +-40c: input spread %.1f c, output spread %.1f c\n", spreadIn, spreadOut);
        CHECK (spreadOut < spreadIn * 0.35, "vibrato not corrected enough: %.1f vs %.1f cents", spreadOut, spreadIn);
    }

    // 5. Step change snaps to the new note (retune 5 ms)
    {
        auto a = makeSine (440.0, 1.5);
        auto b = makeSine (493.88, 1.5);       // B4
        a.insert (a.end(), b.begin(), b.end());
        EngineParams p; p.scale = 1; p.amount = 1.0f; p.retuneMs = 5.0f;
        auto r = run (a, p);
        const double hz1 = estimateHz (r.out, (int) (1.0 * kSr), (int) (1.4 * kSr));
        const double hz2 = estimateHz (r.out, (int) (1.5 * kSr) + 2000, (int) (2.9 * kSr));
        std::printf ("5) A4 -> B4 step: %.2f Hz then %.2f Hz\n", hz1, hz2);
        CHECK (std::fabs (centsBetween (hz1, 440.0)) < 10.0, "first note wrong: %.2f", hz1);
        CHECK (std::fabs (centsBetween (hz2, 493.88)) < 10.0, "second note wrong: %.2f", hz2);
    }

    // 6. Amount = 0 leaves pitch alone
    {
        auto x = makeSine (452.0, 2.0);
        EngineParams p; p.scale = 1; p.amount = 0.0f; p.retuneMs = 10.0f;
        auto r = run (x, p);
        const double hz = estimateHz (r.out, (int) (1.2 * kSr), (int) (1.9 * kSr));
        std::printf ("6) amount 0: 452 Hz -> %.2f Hz\n", hz);
        CHECK (std::fabs (centsBetween (hz, 452.0)) < 8.0, "amount=0 changed pitch: %.2f", hz);
    }

    // 7. Bypass leaves pitch alone
    {
        auto x = makeSine (452.0, 2.0);
        EngineParams p; p.scale = 1; p.amount = 1.0f; p.retuneMs = 10.0f; p.bypass = true;
        auto r = run (x, p);
        const double hz = estimateHz (r.out, (int) (1.2 * kSr), (int) (1.8 * kSr));
        std::printf ("7) bypass: 452 Hz -> %.2f Hz\n", hz);
        CHECK (std::fabs (centsBetween (hz, 452.0)) < 5.0, "bypass changed pitch: %.2f", hz);
    }

    // 8. Transpose: 440 Hz, target +3 semitones -> C5 (523.25)
    {
        auto x = makeSine (440.0, 2.0);
        EngineParams p; p.scale = 1; p.key = 0; p.transpose = 3; p.amount = 1.0f; p.retuneMs = 10.0f;
        auto r = run (x, p);
        const double hz = estimateHz (r.out, (int) (1.2 * kSr), (int) (1.9 * kSr));
        std::printf ("8) transpose +3 on 440 Hz -> %.2f Hz (target 523.25)\n", hz);
        CHECK (std::fabs (centsBetween (hz, 523.2511)) < 10.0, "transpose wrong: %.2f", hz);
    }

    // 9. Latency alignment (bypass, impulse)
    {
        std::vector<float> x (24000, 0.0f);
        x[5000] = 1.0f;
        EngineParams p; p.bypass = true;
        auto r = run (x, p);
        int peak = 0; float mx = 0;
        for (int i = 0; i < (int) r.out.size(); ++i)
            if (std::fabs (r.out[(size_t) i]) > mx) { mx = std::fabs (r.out[(size_t) i]); peak = i; }
        PitchEngine e; e.prepare (kSr);
        const int expect = e.getLatencySamples();
        std::printf ("9) impulse delay %d samples (reported latency %d)\n", peak - 5000, expect);
        CHECK (std::abs ((peak - 5000) - expect) < 64, "latency mismatch: %d vs %d", peak - 5000, expect);
    }

    // 10. Stereo: both channels processed identically, output finite
    {
        auto x = makeSine (452.0, 2.0);
        EngineParams p; p.scale = 1; p.amount = 1.0f; p.retuneMs = 10.0f;
        auto r = run (x, p, 2);
        bool finite = true;
        for (float v : r.out)  if (! std::isfinite (v)) finite = false;
        for (float v : r.outR) if (! std::isfinite (v)) finite = false;
        float maxDiff = 0.0f;
        for (size_t i = 0; i < r.out.size(); ++i) maxDiff = std::max (maxDiff, std::fabs (r.out[i] - r.outR[i]));
        const double hz = estimateHz (r.out, (int) (1.2 * kSr), (int) (1.9 * kSr));
        std::printf ("10) stereo run finite=%d, L/R diff=%.6f, pitch %.2f Hz\n", (int) finite, maxDiff, hz);
        CHECK (finite, "non-finite output in stereo run");
        CHECK (maxDiff == 0.0f, "L/R differ");
        CHECK (std::fabs (centsBetween (hz, 440.0)) < 10.0, "stereo run wrong pitch: %.2f", hz);
    }

    std::printf (failures == 0 ? "\nALL TESTS PASSED\n" : "\n%d TEST(S) FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
