// Prism EQ — Dead Gold Plugins
// Stereo-linked, zero-latency feed-forward compressor with soft knee, parallel mix and an Auto mode:
//  - Auto threshold follows the programme's long-term level (level-independent behaviour)
//  - programme-dependent release (faster on transient material, slower on sustained material)
//  - auto make-up gain from the long-term average gain reduction
#pragma once

#include "Common.h"
#include <atomic>

namespace dg
{

struct CompSettings
{
    bool  on = false;
    bool  autoMode = false;
    float thresholdDb = -18.0f;   // -60..0 (manual mode)
    float ratio = 3.0f;           // 1..20
    float attackMs = 10.0f;       // 0.1..200
    float releaseMs = 150.0f;     // 10..2000
    float kneeDb = 6.0f;          // 0..24
    float makeupDb = 0.0f;        // -12..24
    float mix = 1.0f;             // 0..1
};

class Compressor
{
public:
    void prepare (double sr) noexcept { sampleRate = sr; reset(); }

    void reset() noexcept
    {
        peakEnv = rmsEnv = 0.0;
        grDb = 0.0f; longTermDb = -30.0f; avgGrDb = 0.0f; mixCur = 1.0f;
        meter.store (0.0f);
    }

    float getGainReductionDb() const noexcept { return meter.load (std::memory_order_relaxed); }

    void process (float* const* io, int numChannels, int n, const CompSettings& s) noexcept
    {
        if (! s.on)
        {
            if (grDb != 0.0f) reset();
            return;
        }

        const double sr = sampleRate;
        auto coef = [sr] (double ms) { return (float) std::exp (-1.0 / (std::max (ms, 0.05) * 0.001 * sr)); };

        const float att = coef (s.autoMode ? 8.0 : s.attackMs);
        const float baseRel = s.autoMode ? 180.0f : s.releaseMs;
        const float rmsC = coef (30.0), peakRel = coef (60.0), ltC = coef (3000.0), grAvgC = coef (2000.0);
        const float ratio = std::max (1.0f, s.ratio);
        const float slope = 1.0f - 1.0f / ratio;
        const float knee = std::max (0.0f, s.kneeDb);
        const float mixStep = 1.0f - coef (20.0);

        for (int i = 0; i < n; ++i)
        {
            float x = 0.0f;
            for (int c = 0; c < numChannels; ++c)
                x = std::max (x, std::abs (io[c][i]));

            // detectors: peak (instant attack) and RMS
            const double x2 = (double) x * x;
            peakEnv = x > peakEnv ? x : x + peakRel * (peakEnv - x);
            rmsEnv = x2 + rmsC * (rmsEnv - x2);
            const float rmsDb = 10.0f * std::log10 ((float) rmsEnv + 1.0e-12f);
            const float peakDb = 20.0f * std::log10 ((float) peakEnv + 1.0e-9f);
            const float level = 0.5f * (rmsDb + 3.0f) + 0.5f * peakDb;

            // auto threshold follows the gated long-term level
            if (rmsDb > -70.0f)
                longTermDb = rmsDb + ltC * (longTermDb - rmsDb);
            const float thr = s.autoMode ? longTermDb + 1.0f : s.thresholdDb;

            const float over = level - thr;
            float target;
            if (over <= -0.5f * knee)      target = 0.0f;
            else if (over >= 0.5f * knee)  target = over * slope;
            else                           { const float t = over + 0.5f * knee; target = slope * t * t / (2.0f * std::max (knee, 1.0e-3f)); }

            // programme-dependent release: high crest factor = faster release
            const float crest = std::clamp (peakDb - rmsDb, 3.0f, 20.0f);
            const float relMs = s.autoMode ? baseRel * (1.6f - 1.2f * (crest - 3.0f) / 17.0f) : baseRel;
            const float rel = coef (relMs);
            grDb = target + (target > grDb ? att : rel) * (grDb - target);
            avgGrDb = grDb + grAvgC * (avgGrDb - grDb);

            const float makeup = s.makeupDb + (s.autoMode ? 0.8f * avgGrDb : 0.0f);
            const float g = dbToGain (makeup - grDb);
            mixCur += (s.mix - mixCur) * mixStep;

            for (int c = 0; c < numChannels; ++c)
            {
                const float dry = io[c][i];
                io[c][i] = dry + mixCur * (dry * g - dry);
            }
        }

        if (std::abs (grDb) < 1.0e-6f) grDb = 0.0f;
        meter.store (grDb, std::memory_order_relaxed);
    }

private:
    double sampleRate = 48000.0;
    double peakEnv = 0.0, rmsEnv = 0.0;
    float grDb = 0.0f, longTermDb = -30.0f, avgGrDb = 0.0f, mixCur = 1.0f;
    std::atomic<float> meter { 0.0f };
};

} // namespace dg
