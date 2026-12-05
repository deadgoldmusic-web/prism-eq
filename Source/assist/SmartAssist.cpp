// Prism EQ — Dead Gold Plugins
#include "SmartAssist.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace dg::assist
{

const SymptomInfo& symptomInfo (Symptom s)
{
    static const SymptomInfo table[] = {
        { "Rumble",   "Low-frequency rumble, handling noise or bleed with no musical use",  20,    60, true,  false, 0, 0.7f, 0.7f },
        { "Boomy",    "Too much low-end weight; the bottom feels woolly or overpowering",   80,   250, true,  false, 5, 0.8f, 2.5f },
        { "Muddy",    "Low-mid buildup that blurs parts together and crowds the mix",        200,  500, true,  false, 5, 0.7f, 2.5f },
        { "Boxy",     "Hollow, cardboard-like or ringing low mids",                          300,  800, true,  false, 5, 1.0f, 4.0f },
        { "Nasal",    "Honky, nasal or telephone-like midrange",                             500, 1500, true,  false, 4, 1.5f, 5.0f },
        { "Harsh",    "Fatiguing upper mids that jump out on loud notes",                   2000, 5000, true,  true,  5, 1.0f, 3.0f },
        { "Sibilant", "Sharp S/T consonants",                                               4000, 10000, true, true,  8, 2.0f, 6.0f },
        { "Fizzy",    "Buzzy, brittle top-end (amp fizz, scratchiness, string noise)",       6000, 10000, true, false, 6, 3.0f, 10.0f },
        { "Dull",     "Lacks air and sheen",                                                8000, 16000, false, false, 3, 0.7f, 0.7f },
        { "Thin",     "Lacks body and weight",                                               100,  250, false, false, 3, 0.7f, 1.2f },
        { "Buried",   "Doesn't cut through; lacks presence, attack or intelligibility",     2000, 5000, false, false, 3, 0.8f, 1.5f },
    };
    return table[(int) s];
}

const std::vector<Source>& sources()
{
    using S = Symptom;
    static const std::vector<Source> list = {
        { "Vocal", 90, 0, { { S::Boomy, 180, 260 }, { S::Boxy, 400, 800 }, { S::Nasal, 800, 1500 }, { S::Harsh, 2500, 5000 }, { S::Sibilant, 5000, 9000 } },
          { S::Muddy, S::Boxy, S::Nasal, S::Harsh, S::Sibilant, S::Buried, S::Dull }, "Vocals" },
        { "Rap Vocal", 85, 0, { { S::Muddy, 250, 500 }, { S::Sibilant, 4000, 9000 }, { S::Buried, 1000, 3500 } },
          { S::Muddy, S::Boxy, S::Harsh, S::Sibilant, S::Buried }, "Rap Vocal" },
        { "Electric Guitar", 80, 12000, { { S::Fizzy, 6000, 10000 } },
          { S::Muddy, S::Harsh, S::Fizzy }, "Electric Guitar" },
        { "Metal Rhythm Guitar", 100, 11500, { { S::Muddy, 200, 500 }, { S::Harsh, 2000, 5000 }, { S::Fizzy, 6000, 10000 } },
          { S::Muddy, S::Fizzy, S::Harsh }, "Metal Rhythm Guitar" },
        { "Acoustic Guitar", 70, 0, { { S::Muddy, 200, 400 }, { S::Boxy, 240, 400 } },
          { S::Muddy, S::Boxy, S::Harsh, S::Dull }, "Acoustic Guitar" },
        { "Bass", 30, 0, { { S::Boomy, 40, 100 }, { S::Muddy, 250, 500 }, { S::Fizzy, 2000, 5000 }, { S::Buried, 800, 1600 } },
          { S::Boomy, S::Muddy, S::Buried }, "Bass" },
        { "808 / Sub", 25, 0, { { S::Boomy, 60, 120 } },
          { S::Muddy, S::Boomy }, "808 / Sub" },
        { "Kick", 30, 0, { { S::Boxy, 250, 600 }, { S::Boomy, 60, 120 }, { S::Buried, 2000, 5000 } },
          { S::Boxy, S::Buried }, "Kick" },
        { "Snare", 90, 0, { { S::Boxy, 400, 800 }, { S::Thin, 150, 250 }, { S::Buried, 3000, 6000 } },
          { S::Boxy, S::Thin, S::Buried }, "Snare" },
        { "Toms", 60, 0, { { S::Boxy, 300, 800 }, { S::Buried, 3000, 7000 } },
          { S::Boxy }, "Toms" },
        { "Overheads / Cymbals", 400, 0, { { S::Boxy, 500, 1000 }, { S::Dull, 12000, 18000 } },
          { S::Boxy, S::Harsh, S::Dull }, "Overheads" },
        { "Piano / Keys", 40, 0, { { S::Boomy, 100, 200 }, { S::Nasal, 800, 1000 } },
          { S::Boomy, S::Muddy, S::Nasal }, "Piano / Keys" },
        { "Horns (Sax / Brass)", 90, 0, { { S::Boxy, 300, 400 }, { S::Nasal, 1000, 2000 } },
          { S::Boxy, S::Nasal, S::Harsh }, "Sax" },
        { "Strings", 60, 0, { { S::Fizzy, 7000, 10000 } },
          { S::Muddy, S::Fizzy }, "Strings" },
        // mixing / mastering: whole-mix tonal balance (sub, bass/punch, mud, clarity, presence, air)
        { "Mix Bus", 25, 0, { { S::Boomy, 60, 250 }, { S::Muddy, 250, 500 }, { S::Buried, 1000, 5000 },
                              { S::Harsh, 2000, 5000 }, { S::Dull, 10000, 20000 }, { S::Thin, 60, 250 } },
          { S::Boomy, S::Muddy, S::Harsh, S::Buried, S::Dull, S::Thin }, "Mix Regions" },
        { "Master", 20, 0, { { S::Boomy, 60, 250 }, { S::Muddy, 250, 500 }, { S::Buried, 1000, 5000 },
                             { S::Harsh, 2000, 5000 }, { S::Sibilant, 5000, 10000 }, { S::Dull, 10000, 20000 }, { S::Thin, 60, 250 } },
          { S::Boomy, S::Muddy, S::Harsh, S::Buried, S::Dull, S::Thin }, "Mix Regions" },
    };
    return list;
}

//==============================================================================
namespace
{
    constexpr int pointsPerOct = 24;

    struct Analysis
    {
        int peak = -1, valley = -1;
        float peakExcess = 0.0f;       // narrow peak above the local (1-octave) envelope
        float broad = 0.0f;            // region mean above/below the overall tonal trend
        float valleyResidual = 0.0f;
    };

    std::vector<float> trend (const Spectrum& s)
    {
        // least-squares line (dB vs octaves) over 50 Hz - 12 kHz: the track's overall tilt
        double n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
        for (size_t i = 0; i < s.freq.size(); ++i)
            if (s.freq[i] >= 50 && s.freq[i] <= 12000 && s.db[i] > -110)
            {
                const double x = std::log2 (s.freq[i]);
                n += 1; sx += x; sy += s.db[i]; sxx += x * x; sxy += x * s.db[i];
            }
        const double b = n > 2 ? (n * sxy - sx * sy) / std::max (1e-9, n * sxx - sx * sx) : 0.0;
        const double a = n > 0 ? (sy - b * sx) / n : 0.0;
        std::vector<float> t (s.freq.size());
        for (size_t i = 0; i < t.size(); ++i)
            t[i] = (float) (a + b * std::log2 (s.freq[i]));
        return t;
    }

    std::vector<float> localEnvelope (const Spectrum& s)
    {
        std::vector<float> e (s.db.size());
        const int n = (int) s.db.size();
        for (int i = 0; i < n; ++i)
        {
            const int lo = std::max (0, i - pointsPerOct), hi = std::min (n - 1, i + pointsPerOct);
            double sum = 0;
            for (int k = lo; k <= hi; ++k) sum += std::min (s.db[(size_t) k], s.db[(size_t) i] + 6.0f);   // peak-robust
            e[(size_t) i] = (float) (sum / (hi - lo + 1));
        }
        return e;
    }

    Analysis analyseRegion (const Spectrum& s, float lo, float hi)
    {
        Analysis a;
        const auto t = trend (s);
        const auto env = localEnvelope (s);
        double sum = 0; int count = 0;
        float bestPeak = -1e9f, lowest = 1e9f;
        for (size_t i = 0; i < s.freq.size(); ++i)
        {
            if (s.freq[i] < lo || s.freq[i] > hi || s.db[i] < -110) continue;
            const float ex = s.db[i] - env[i];
            if (ex > bestPeak) { bestPeak = ex; a.peak = (int) i; }
            const float r = s.db[i] - t[i];
            if (r < lowest) { lowest = r; a.valley = (int) i; }
            sum += r; ++count;
        }
        a.peakExcess = a.peak >= 0 ? bestPeak : 0.0f;
        a.broad = count > 0 ? (float) (sum / count) : 0.0f;
        a.valleyResidual = a.valley >= 0 ? lowest : 0.0f;
        return a;
    }

    float qFromWidth (const Spectrum& s, int peak, float minQ, float maxQ)
    {
        const auto env = localEnvelope (s);
        const float top = s.db[(size_t) peak] - env[(size_t) peak];
        int l = peak, r = peak;
        const int n = (int) s.db.size();
        while (l > 0 && s.db[(size_t) l - 1] - env[(size_t) l - 1] > top - 3.0f) --l;
        while (r < n - 1 && s.db[(size_t) r + 1] - env[(size_t) r + 1] > top - 3.0f) ++r;
        const float bw = std::max (1.0f / pointsPerOct, (float) (r - l) / pointsPerOct);
        const float q = std::sqrt (std::exp2 (bw)) / (std::exp2 (bw) - 1.0f);
        return std::clamp (q, minQ, maxQ);
    }

    void region (const Source& src, Symptom sym, float& lo, float& hi)
    {
        const auto& info = symptomInfo (sym);
        lo = info.lo; hi = info.hi;
        for (auto& o : src.regions)
            if (o.symptom == sym) { lo = o.lo; hi = o.hi; }
    }

    std::string hz (float f)
    {
        char b[32];
        if (f >= 1000.0f) std::snprintf (b, sizeof b, "%.1f kHz", f / 1000.0f);
        else              std::snprintf (b, sizeof b, "%d Hz", (int) std::lround (f));
        return b;
    }

    std::string db1 (float v)
    {
        char b[32];
        std::snprintf (b, sizeof b, "%+.1f dB", v);
        return b;
    }

    bool isMaster (const Source& src) { return std::string (src.name) == "Master"; }
    bool isMixBus (const Source& src) { return std::string (src.name) == "Mix Bus"; }
    // "less is more": whole-mix moves are smaller and broader than track moves
    float sourceScale (const Source& src) { return isMaster (src) ? 0.5f : isMixBus (src) ? 0.75f : 1.0f; }

    BandParams makeBand (BandType t, float f, float g, float q)
    {
        BandParams b; b.used = true; b.type = t; b.freq = f; b.gainDb = g; b.q = q; b.slope = 1;
        return b;
    }
}

Spectrum resample (const std::vector<float>& freq, const std::vector<float>& db)
{
    Spectrum s;
    if (freq.size() < 2 || freq.size() != db.size()) return s;
    for (float f = 20.0f; f <= 20000.0f; f *= std::exp2 (1.0f / pointsPerOct))
    {
        auto it = std::lower_bound (freq.begin(), freq.end(), f);
        float v;
        if (it == freq.begin()) v = db.front();
        else if (it == freq.end()) v = db.back();
        else
        {
            const size_t i = (size_t) (it - freq.begin());
            const float t = (f - freq[i - 1]) / std::max (1e-6f, freq[i] - freq[i - 1]);
            v = db[i - 1] + t * (db[i] - db[i - 1]);
        }
        s.freq.push_back (f);
        s.db.push_back (v);
    }
    return s;
}

//==============================================================================
Result fixProblem (const Spectrum& s, int sourceIndex, Symptom sym, bool userAsked)
{
    Result r;
    const auto& srcs = sources();
    const auto& src = srcs[(size_t) std::clamp (sourceIndex, 0, (int) srcs.size() - 1)];
    const auto& info = symptomInfo (sym);

    if (! s.valid())
    {
        r.notes.push_back ("Play the track for a few seconds so I can measure it first.");
        return r;
    }

    float lo, hi;
    region (src, sym, lo, hi);
    const float scale = sourceScale (src);

    if (sym == Symptom::Rumble)
    {
        const float f = src.hpf > 0 ? src.hpf : 30.0f;
        const auto a = analyseRegion (s, 20.0f, f);
        if (userAsked || a.broad > -12.0f)
        {
            auto b = makeBand (BandType::LowCut, f, 0, 0.71f);
            b.slope = 2;
            r.suggestions.push_back ({ b, "High-pass at " + hz (f) + ": removes rumble below the useful range of a " + src.name });
        }
        return r;
    }

    const auto a = analyseRegion (s, lo, hi);
    if (a.peak < 0)
    {
        r.notes.push_back (std::string ("Not enough signal between ") + hz (lo) + " and " + hz (hi) + " to judge.");
        return r;
    }

    if (info.cut)
    {
        BandParams b;
        std::string why;
        bool act = false;

        if (a.peakExcess >= 2.0f)
        {
            float q = qFromWidth (s, a.peak, info.minQ, info.maxQ);
            if (isMaster (src) || isMixBus (src)) q = std::min (q, 1.5f);   // no surgical notches on a whole mix
            const float g = -std::min (info.maxDb, std::max (1.5f, 0.7f * a.peakExcess)) * scale;
            b = makeBand (sym == Symptom::Fizzy ? BandType::Bell : BandType::Bell, s.freq[(size_t) a.peak], g, q);
            why = std::string (info.name) + ": measured a " + db1 (a.peakExcess).substr (1) + " buildup at " + hz (s.freq[(size_t) a.peak]);
            act = true;
        }
        else if (a.broad >= 1.5f)
        {
            const float f = std::sqrt (lo * hi);
            const float g = -std::min (info.maxDb, 0.7f * a.broad) * scale;
            b = makeBand (BandType::Bell, f, g, info.minQ);
            why = std::string (info.name) + ": the whole " + hz (lo) + "-" + hz (hi) + " region sits " + db1 (a.broad).substr (1) + " above the track's balance";
            act = true;
        }
        else if (userAsked)
        {
            b = makeBand (BandType::Bell, s.freq[(size_t) a.peak], -1.5f * scale, 0.5f * (info.minQ + info.maxQ));
            why = std::string (info.name) + ": no strong buildup measured - made a small cut at the most likely spot (" + hz (s.freq[(size_t) a.peak]) + "). Check it by ear in the full mix.";
            act = true;
        }

        if (act)
        {
            if (info.dynamic)
            {
                // problems that come and go: only cut when they happen
                b.dynamic = true;
                b.rangeDb = b.gainDb;
                b.gainDb = 0.0f;
                b.autoThreshold = true;
                b.kneeDb = 6.0f;
                b.attackMs = sym == Symptom::Sibilant ? 1.0f : 5.0f;
                b.releaseMs = sym == Symptom::Sibilant ? 60.0f : 120.0f;
                why += " (dynamic: only acts when it flares up)";
            }
            r.suggestions.push_back ({ b, why });
        }
        else
        {
            r.notes.push_back (std::string (info.name) + ": nothing significant measured between " + hz (lo) + " and " + hz (hi) + ".");
        }
    }
    else
    {
        const float deficit = -a.broad;
        if (deficit >= 1.5f || userAsked)
        {
            const float g = std::clamp (0.6f * deficit, userAsked ? 1.0f : 1.5f, info.maxDb) * scale;
            BandParams b;
            if (sym == Symptom::Dull) b = makeBand (BandType::HighShelf, lo, g, 0.7f);
            else                      b = makeBand (BandType::Bell, s.freq[(size_t) a.valley], g, info.minQ);
            std::string why = std::string (info.name) + ": ";
            why += deficit >= 1.5f ? hz (lo) + "-" + hz (hi) + " measures " + db1 (deficit).substr (1) + " below the track's balance"
                                   : "region already looks balanced - added only a gentle lift, check it in context";
            r.suggestions.push_back ({ b, why });
        }
        else
        {
            r.notes.push_back (std::string (info.name) + ": " + hz (lo) + "-" + hz (hi) + " is not lacking.");
        }
    }
    return r;
}

Result analyze (const Spectrum& s, int sourceIndex, int maxBands)
{
    Result r;
    const auto& srcs = sources();
    const auto& src = srcs[(size_t) std::clamp (sourceIndex, 0, (int) srcs.size() - 1)];
    if (! s.valid())
    {
        r.notes.push_back ("Play the track for a few seconds so I can measure it first.");
        return r;
    }

    auto tooClose = [&r] (float f)
    {
        for (auto& x : r.suggestions)
            if (std::abs (std::log2 (x.band.freq / f)) < 0.33f) return true;
        return false;
    };

    // filters first: they define the source's useful range
    if (src.hpf > 25.0f)
    {
        auto b = makeBand (BandType::LowCut, src.hpf, 0, 0.71f);
        b.slope = 2;
        r.suggestions.push_back ({ b, std::string ("High-pass at ") + hz (src.hpf) + ": clears low end the " + src.name + " doesn't need" });
    }
    if (src.lpf > 0.0f)
    {
        auto b = makeBand (BandType::HighCut, src.lpf, 0, 0.71f);
        b.slope = 1;
        r.suggestions.push_back ({ b, std::string ("Low-pass at ") + hz (src.lpf) + ": little useful content above, leaves room for cymbals" });
    }

    for (auto sym : src.autoChecks)
    {
        if ((int) r.suggestions.size() >= maxBands) break;
        auto one = fixProblem (s, sourceIndex, sym, false);
        for (auto& sg : one.suggestions)
            if (! tooClose (sg.band.freq) && (int) r.suggestions.size() < maxBands)
                r.suggestions.push_back (sg);
        for (auto& n : one.notes) r.notes.push_back (n);
    }

    const bool onlyFilters = std::all_of (r.suggestions.begin(), r.suggestions.end(),
        [] (const Suggestion& x) { return x.band.type == BandType::LowCut || x.band.type == BandType::HighCut; });
    if (isMaster (src))
        r.notes.push_back ("Mastering: moves are halved and kept broad. Linear Phase mode avoids phase shift on the whole mix; compare at matched loudness (Auto Gain).");
    else if (isMixBus (src))
        r.notes.push_back ("Mix bus: gentle, broad moves only - fix individual problems on the tracks that cause them.");

    if (onlyFilters)
        r.notes.push_back (std::string ("The measured balance looks healthy for a ") + src.name + " - no corrective bands needed.");
    return r;
}

} // namespace dg::assist
