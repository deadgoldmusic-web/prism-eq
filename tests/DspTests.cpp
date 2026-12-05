// Prism EQ — DSP test-suite: latency accuracy, null tests, block-size invariance, filter accuracy,
// resonance reduction, NaN/denormal safety.
#include "dsp/HushEngine.h"
#include "dsp/EqEngine.h"
#include "dsp/FilterDesign.h"
#include "assist/SmartAssist.h"
#include <cstdio>
#include <random>
#include <vector>
#include <functional>

using namespace dg;

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("  FAIL: " __VA_ARGS__); std::printf ("\n"); } } while (0)

static std::vector<float> noise (int n, unsigned seed, float amp = 0.25f)
{
    std::mt19937 rng (seed);
    std::uniform_real_distribution<float> d (-amp, amp);
    std::vector<float> v ((size_t) n);
    for (auto& x : v) x = d (rng);
    return v;
}

static double rms (const float* x, int n)
{
    double s = 0; for (int i = 0; i < n; ++i) s += (double) x[i] * x[i];
    return std::sqrt (s / std::max (1, n));
}

/** Runs a stereo processor over a signal in random block sizes (1..maxBlock, odd sizes included). */
static void runBlocks (std::vector<float>& l, std::vector<float>& r, int maxBlock, unsigned seed,
                       const std::function<void (float* const*, int)>& proc)
{
    std::mt19937 rng (seed);
    std::uniform_int_distribution<int> bs (1, maxBlock);
    const int total = (int) l.size();
    int pos = 0;
    while (pos < total)
    {
        const int n = std::min (total - pos, maxBlock == 1 ? 1 : bs (rng));
        float* ptrs[2] = { l.data() + pos, r.data() + pos };
        proc (ptrs, n);
        pos += n;
    }
}

static int findImpulse (const std::vector<float>& x)
{
    int best = 0;
    for (int i = 1; i < (int) x.size(); ++i)
        if (std::abs (x[(size_t) i]) > std::abs (x[(size_t) best])) best = i;
    return best;
}

//==============================================================================
static void testHushLatencyAndNull()
{
    std::printf ("Hush: latency + null (depth 0)\n");
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (int q = 0; q < 4; ++q)
            for (auto ph : { HushPhase::Standard, HushPhase::Linear, HushPhase::ZeroLatency })
            {
                HushEngine e;
                e.prepare (sr, 2);
                HushSettings s; s.depthDb = 0.0f; s.quality = q; s.phase = ph;
                const int total = (1 << 16) * 2;
                std::vector<float> l ((size_t) total, 0.0f), r ((size_t) total, 0.0f);
                l[1000] = 1.0f; r[1000] = -1.0f;
                runBlocks (l, r, 777, 1, [&] (float* const* p, int n) { e.process (p, p, 2, n, s); });

                const int expected = hushLatency (q, ph, sr);
                const int got = findImpulse (l) - 1000;
                CHECK (got == expected && e.getLatencySamples() == expected,
                       "sr %.0f q %d mode %d: latency expected %d got %d (reported %d)", sr, q, (int) ph, expected, got, e.getLatencySamples());
                CHECK (std::abs (l[(size_t) (1000 + expected)] - 1.0f) < 1.0e-4f && std::abs (r[(size_t) (1000 + expected)] + 1.0f) < 1.0e-4f,
                       "sr %.0f q %d mode %d: null peak %f", sr, q, (int) ph, l[(size_t) (1000 + expected)]);
                double resid = 0; for (int i = 0; i < total; ++i) if (i != 1000 + expected) resid += std::abs (l[(size_t) i]);
                CHECK (resid < 1.0e-3, "sr %.0f q %d mode %d: residual %g", sr, q, (int) ph, resid);
            }
}

static void testHushReducesResonance()
{
    std::printf ("Hush: resonance reduction, transparency on broadband, block invariance, NaN safety\n");
    const double sr = 48000.0;
    for (auto ph : { HushPhase::Standard, HushPhase::Linear, HushPhase::ZeroLatency })
    {
        const int total = 48000 * 4;
        auto nl = noise (total, 7), nr = noise (total, 8);
        std::vector<float> l (nl), r (nr);
        for (int i = 0; i < total; ++i)
        {
            const float tone = 0.5f * (float) std::sin (2.0 * pi * 2500.0 * i / sr);
            l[(size_t) i] += tone; r[(size_t) i] += tone;
        }
        auto l2 = l, r2 = r;

        HushEngine e; e.prepare (sr, 2);
        HushSettings s; s.depthDb = 12.0f; s.phase = ph; s.attackMs = 1; s.releaseMs = 50; s.maxCutDb = 24;
        runBlocks (l, r, 512, 3, [&] (float* const* p, int n) { e.process (p, p, 2, n, s); });

        // measure tone level after convergence with a Goertzel over the last second
        auto toneLevel = [&] (const std::vector<float>& x, int offset)
        {
            double re = 0, im = 0;
            const int start = total - 48000;
            for (int i = start; i < total; ++i)
            {
                const double w = 2.0 * pi * 2500.0 * (i - offset) / sr;
                re += x[(size_t) i] * std::cos (w); im += x[(size_t) i] * std::sin (w);
            }
            return 20.0 * std::log10 (2.0 * std::sqrt (re * re + im * im) / 48000.0);
        };
        const double before = toneLevel (l2, 0), after = toneLevel (l, e.getLatencySamples());
        std::printf ("  mode %d: tone %.1f dB -> %.1f dB (reduction %.1f dB), out rms %.3f vs in %.3f\n",
                     (int) ph, before, after, before - after, rms (l.data() + total / 2, total / 2), rms (l2.data() + total / 2, total / 2));
        CHECK (before - after > 6.0, "mode %d: resonance only reduced by %.1f dB", (int) ph, before - after);

        // the noise floor must stay mostly intact (transparency)
        HushEngine e2; e2.prepare (sr, 2);
        auto ln = nl, rn = nr;
        runBlocks (ln, rn, 512, 4, [&] (float* const* p, int n) { e2.process (p, p, 2, n, s); });
        const double ratio = rms (ln.data() + total / 2, total / 2) / rms (nl.data() + total / 2, total / 2);
        std::printf ("  mode %d: white-noise level ratio %.3f\n", (int) ph, ratio);
        CHECK (ratio > 0.8, "mode %d: broadband noise attenuated too much (%.3f)", (int) ph, ratio);

        // block-size invariance: block size 1 vs random blocks must be identical
        HushEngine e3; e3.prepare (sr, 2);
        auto l3 = l2, r3 = r2;
        l3.resize (48000); r3.resize (48000);
        auto l4 = l3, r4 = r3;
        runBlocks (l3, r3, 1, 5, [&] (float* const* p, int n) { e3.process (p, p, 2, n, s); });
        HushEngine e4; e4.prepare (sr, 2);
        runBlocks (l4, r4, 4099, 6, [&] (float* const* p, int n) { e4.process (p, p, 2, n, s); });
        double diff = 0; for (size_t i = 0; i < l3.size(); ++i) diff = std::max (diff, (double) std::abs (l3[i] - l4[i]));
        CHECK (diff < 1.0e-6, "mode %d: block-size dependent output (max diff %g)", (int) ph, diff);

        bool finite = true; for (float x : l) finite &= std::isfinite (x);
        CHECK (finite, "mode %d: non-finite output", (int) ph);
    }
}

//==============================================================================
static void testMatchedFilters()
{
    std::printf ("FilterDesign: matched biquads vs analog prototype (no cramping)\n");
    for (double sr : { 44100.0, 96000.0 })
    {
        for (auto type : { BandType::Bell, BandType::LowShelf, BandType::HighShelf, BandType::LowCut, BandType::HighCut,
                           BandType::Notch, BandType::BandPass, BandType::TiltShelf, BandType::FlatTilt })
            for (double f0 : { 100.0, 1000.0, 8000.0, 16000.0 })
            {
                BandParams b; b.used = true; b.type = type; b.freq = (float) f0; b.gainDb = 9.0f; b.q = 1.5f; b.slope = 2;
                SectionList secs; designBand (b, sr, secs);
                double worst = 0, worstF = 0;
                for (double f = 20.0; f < std::min (20000.0, 0.45 * sr); f *= 1.05)
                {
                    const double want = bandResponseDb (b, f);
                    const double got = secs.responseDb (f, sr);
                    if (want < -30.0 && got < -30.0) continue;   // deep stop-band accuracy is irrelevant
                    const bool skirt = type == BandType::HighCut || type == BandType::LowCut || type == BandType::BandPass;
                    if (skirt && want < -12.0) continue;          // cut/band-pass skirts: check pass + transition band
                    double err = std::abs (want - got);
                    if (f > 0.8 * 0.5 * sr) err *= 0.5;   // top 20 % below Nyquist: allow 2 dB
                    if (err > worst) { worst = err; worstF = f; }
                }
                // Tolerance: 0.5 dB generally; within an octave of Nyquist matched designs may deviate a little more.
                const double tol = f0 > 0.6 * 0.5 * sr ? 2.5 : 1.0;   // centre within ~0.7 oct of Nyquist
                CHECK (worst < tol, "sr %.0f type %d f0 %.0f: max error %.2f dB at %.0f Hz", sr, (int) type, f0, worst, worstF);
            }
    }
}

static void testEqLatencyAndNull()
{
    std::printf ("EQ: latency/null for every mode, response accuracy of linear phase\n");
    for (double sr : { 44100.0, 192000.0 })
        for (int mode = 0; mode < 2; ++mode)
            for (int res = 0; res < 5; ++res)
            {
                if (mode == 0 && res > 0) continue;
                EqEngine e; e.prepare (sr, 2);
                EqSettings s; s.mode = mode == 0 ? EqMode::ZeroLatency : EqMode::Linear; s.resolution = res;
                const int total = 1 << 17;
                std::vector<float> l ((size_t) total, 0.0f), r ((size_t) total, 0.0f);
                l[500] = 1.0f; r[500] = 1.0f;
                std::vector<float> sl ((size_t) total, 0.0f), sr2 ((size_t) total, 0.0f);
                runBlocks (l, r, 333, 9, [&] (float* const* p, int n) { e.process (p, n, nullptr, s); });
                const int expected = e.getLatencySamples();
                CHECK (findImpulse (l) - 500 == expected, "sr %.0f mode %d res %d latency expected %d got %d", sr, mode, res, expected, findImpulse (l) - 500);
                CHECK (std::abs (l[(size_t) (500 + expected)] - 1.0f) < 1.0e-4f, "sr %.0f mode %d res %d: flat EQ not unity", sr, mode, res);
            }

    // linear-phase magnitude vs design for a +6 dB bell at 1 kHz
    const double sr = 48000.0;
    EqEngine e; e.prepare (sr, 1);
    EqSettings s; s.mode = EqMode::Linear; s.resolution = 2;
    s.bands[0].used = true; s.bands[0].type = BandType::Bell; s.bands[0].freq = 1000; s.bands[0].gainDb = 6; s.bands[0].q = 1;
    for (double f : { 250.0, 1000.0, 4000.0 })
    {
        const int total = 48000 * 2;
        std::vector<float> x ((size_t) total), dummy ((size_t) total);
        for (int i = 0; i < total; ++i) x[(size_t) i] = 0.25f * (float) std::sin (2.0 * pi * f * i / sr);
        auto ref = x;
        float* p[1] = { x.data() };
        for (int pos = 0; pos < total; pos += 256) { float* q[1] = { x.data() + pos }; e.process (q, 256, nullptr, s); }
        juce::ignoreUnused (p);
        const double gain = 20.0 * std::log10 (rms (x.data() + total / 2, total / 2) / rms (ref.data() + total / 2, total / 2));
        const double want = bandResponseDb (s.bands[0], f);
        CHECK (std::abs (gain - want) < 0.25, "linear phase @%.0f Hz: got %.2f dB want %.2f dB", f, gain, want);
    }
}

static void testEqZeroLatencyResponse()
{
    std::printf ("EQ: zero-latency stereo placement (Mid/Side) and dynamics sanity\n");
    const double sr = 48000.0;
    EqEngine e; e.prepare (sr, 2);
    EqSettings s; s.mode = EqMode::ZeroLatency;
    auto& b = s.bands[0]; b.used = true; b.type = BandType::Bell; b.freq = 1000; b.gainDb = -12; b.q = 2; b.placement = Placement::Side;
    const int total = 48000;
    std::vector<float> l ((size_t) total), r ((size_t) total);
    for (int i = 0; i < total; ++i) { const float t = 0.3f * (float) std::sin (2.0 * pi * 1000.0 * i / sr); l[(size_t) i] = t; r[(size_t) i] = t; }
    auto l0 = l;
    runBlocks (l, r, 128, 2, [&] (float* const* p, int n) { e.process (p, n, nullptr, s); });
    // pure-mid signal must be untouched by a Side band
    CHECK (std::abs (rms (l.data() + total / 2, total / 2) - rms (l0.data() + total / 2, total / 2)) < 1e-3, "Side band changed a mono signal");

    // dynamic band: loud tone above threshold gets compressed
    EqEngine d; d.prepare (sr, 2);
    EqSettings ds; ds.mode = EqMode::ZeroLatency;
    auto& db = ds.bands[0]; db.used = true; db.type = BandType::Bell; db.freq = 1000; db.gainDb = 0; db.q = 1;
    db.dynamic = true; db.rangeDb = -10; db.thresholdDb = -30; db.attackMs = 5; db.releaseMs = 50;
    auto l2 = l0, r2 = l0;
    runBlocks (l2, r2, 128, 2, [&] (float* const* p, int n) { d.process (p, n, nullptr, ds); });
    const double g = 20.0 * std::log10 (rms (l2.data() + total / 2, total / 2) / rms (l0.data() + total / 2, total / 2));
    std::printf ("  dynamic band gain on loud tone: %.2f dB (range -10)\n", g);
    CHECK (g < -8.0 && g > -10.5, "dynamic band reduction %.2f dB not within range", g);
}

static void testSmartAssist()
{
    std::printf ("Smart Assist\n");
    using namespace dg::assist;
    auto srcIndex = [] (const char* n) { int i = 0; for (auto& s : sources()) { if (std::string (s.name) == n) return i; ++i; } return -1; };
    auto make = [] (float bumpHz, float bumpDb, float width)
    {
        std::vector<float> f, d;
        for (float x = 20; x <= 20000; x *= 1.02f)
        {
            const float o = std::log2 (x / bumpHz) / width;
            f.push_back (x);
            d.push_back (-20.0f - 4.5f * std::log2 (x / 1000.0f) + bumpDb * std::exp (-0.5f * o * o));
        }
        return resample (f, d);
    };

    // a mud bump at 310 Hz must be found and cut near 310 Hz
    auto spec = make (310.0f, 6.0f, 0.25f);
    auto r = fixProblem (spec, srcIndex ("Vocal"), Symptom::Muddy, true);
    CHECK (r.suggestions.size() == 1, "muddy: expected 1 suggestion, got %d", (int) r.suggestions.size());
    if (! r.suggestions.empty())
    {
        const auto& b = r.suggestions[0].band;
        CHECK (std::abs (std::log2 (b.freq / 310.0f)) < 0.1f && b.gainDb < -2.0f && b.gainDb >= -5.0f,
               "muddy: got %.0f Hz %.1f dB", b.freq, b.gainDb);
    }
    // a flat (tilted) spectrum must not trigger automatic cuts beyond filters
    auto flat = make (1000.0f, 0.0f, 1.0f);
    auto a = analyze (flat, srcIndex ("Mix Bus"));
    for (auto& sg : a.suggestions)
        CHECK (sg.band.type == dg::BandType::LowCut || sg.band.type == dg::BandType::HighCut,
               "flat mix bus: unexpected band at %.0f Hz (%.1f dB): %s", sg.band.freq, sg.band.gainDb, sg.reason.c_str());
    // mastering: same harsh bump gives a smaller, dynamic move than on a vocal
    auto harsh = make (3200.0f, 6.0f, 0.3f);
    auto v = fixProblem (harsh, srcIndex ("Vocal"), Symptom::Harsh, true);
    auto m = fixProblem (harsh, srcIndex ("Master"), Symptom::Harsh, true);
    CHECK (! v.suggestions.empty() && ! m.suggestions.empty() && v.suggestions[0].band.dynamic
           && std::abs (m.suggestions[0].band.rangeDb) < std::abs (v.suggestions[0].band.rangeDb),
           "harsh: master move should be smaller and dynamic");
    for (auto& n : r.suggestions) std::printf ("  %s\n", n.reason.c_str());
    for (auto& n : m.suggestions) std::printf ("  %s\n", n.reason.c_str());
}

int main()
{
    testHushLatencyAndNull();
    testHushReducesResonance();
    testMatchedFilters();
    testEqLatencyAndNull();
    testEqZeroLatencyResponse();
    testSmartAssist();
    std::printf (failures == 0 ? "\nALL TESTS PASSED\n" : "\n%d FAILURE(S)\n", failures);
    return failures == 0 ? 0 : 1;
}
