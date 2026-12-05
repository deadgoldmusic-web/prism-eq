// Prism EQ — Dead Gold Plugins
// Smart Assist: a knowledge-driven EQ assistant.
//
// It never applies "magic numbers" blindly. Each source type has search regions for common problems
// (from established mixing practice). The assistant measures the actual long-term spectrum inside
// those regions, finds where the buildup or deficit really is and how wide it is, and proposes the
// smallest useful move: a targeted cut at the measured peak, a broad cut for a broad buildup, a
// dynamic band for problems that come and go (harshness, sibilance), filters where a source has no
// useful content, or a gentle boost where something is measurably missing.
#pragma once

#include "dsp/FilterDesign.h"
#include <string>
#include <vector>

namespace dg::assist
{

enum class Symptom { Rumble, Boomy, Muddy, Boxy, Nasal, Harsh, Sibilant, Fizzy, Dull, Thin, Buried, Count };

struct SymptomInfo
{
    const char* name;
    const char* description;
    float lo, hi;          // default search region (Hz)
    bool  cut;             // true: reduce excess, false: add what is missing
    bool  dynamic;         // use a dynamic band (problem comes and goes)
    float maxDb;           // largest move the assistant will make
    float minQ, maxQ;
};

const SymptomInfo& symptomInfo (Symptom);

struct SearchOverride { Symptom symptom; float lo, hi; };

struct Source
{
    const char* name;
    float hpf;                                // 0 = no high-pass suggestion
    float lpf;                                // 0 = no low-pass suggestion
    std::vector<SearchOverride> regions;      // source-specific search regions
    std::vector<Symptom> autoChecks;          // what "Analyze & Suggest" looks at
    const char* guideName;                    // matching instrument-guide entry
};

const std::vector<Source>& sources();

/** Long-term spectrum sampled at log-spaced frequencies (dB, any calibration). */
struct Spectrum
{
    std::vector<float> freq, db;
    bool valid() const noexcept { return freq.size() > 32 && freq.size() == db.size(); }
};

struct Suggestion
{
    BandParams band;
    std::string reason;
};

struct Result
{
    std::vector<Suggestion> suggestions;
    std::vector<std::string> notes;           // human-readable explanation of what was (not) done
};

/** Investigates one symptom for a source. 'userAsked' = the user named the problem, so a gentle move is
    made even when the measurement is inconclusive (and the note says so). */
Result fixProblem (const Spectrum&, int sourceIndex, Symptom, bool userAsked = true);

/** Full scan for a source: filters + every auto-check, only acting on measured problems. */
Result analyze (const Spectrum&, int sourceIndex, int maxBands = 6);

/** Builds a log-spaced spectrum (24 points/octave, 20 Hz - 20 kHz) from any (freq, dB) curve. */
Spectrum resample (const std::vector<float>& freq, const std::vector<float>& db);

} // namespace dg::assist
