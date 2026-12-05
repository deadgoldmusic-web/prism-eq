// Prism EQ — Dead Gold Plugins
#include "EqEngine.h"
#include <cstring>

namespace dg
{
using FVO = juce::FloatVectorOperations;

namespace
{
    inline double tdf2 (const Biquad& c, double* z, double x) noexcept
    {
        const double y = c.b0 * x + z[0];
        z[0] = c.b1 * x - c.a1 * y + z[1];
        z[1] = c.b2 * x - c.a2 * y;
        return y;
    }

    bool sameDesign (const BandParams& a, const BandParams& b) noexcept
    {
        return a.type == b.type && a.slope == b.slope && a.freq == b.freq && a.gainDb == b.gainDb && a.q == b.q;
    }
}

void EqEngine::prepare (double newSampleRate, int numChannels)
{
    sampleRate = newSampleRate;
    numCh = std::clamp (numChannels, 1, kMaxChannels);
    fir.prepare (kMaxChannels);
    binFreq.assign (kMaxBins, 0.0f);
    accDb.assign (kMaxBins, 0.0f);
    cacheDb.assign (kNumBands, std::vector<float> (kMaxBins, 0.0f));
    for (auto& r : delayRing)
        r.assign (delaySize, 0.0f);

    resolution = -1;
    configure (mode, 2, 0.0f);
}

void EqEngine::configure (EqMode newMode, int newResolution, float newLookaheadMs) noexcept
{
    mode = newMode;
    resolution = newResolution;
    lookaheadMs = newLookaheadMs;
    lookahead = (int) std::lround (std::clamp (newLookaheadMs, 0.0f, 20.0f) * 0.001 * sampleRate);
    lookahead = std::min (lookahead, delaySize - 1);

    const int order = eqOrderFor (resolution, sampleRate);
    fir.configure (order, true, 0);
    const int nb = fir.getNumBins();
    for (int k = 0; k < nb; ++k)
        binFreq[(size_t) k] = (float) (k * sampleRate / fir.getSize());

    latency = latencyFor (mode, resolution, lookaheadMs, sampleRate);
    reset();
}

void EqEngine::reset() noexcept
{
    subPos = 0;
    delayPos = 0;
    fir.reset();
    for (auto& r : delayRing)
        if (! r.empty())
            FVO::clear (r.data(), delaySize);

    for (size_t i = 0; i < bands.size(); ++i)
    {
        auto& b = bands[i];
        std::memset (b.z, 0, sizeof (b.z));
        std::memset (b.detZ, 0, sizeof (b.detZ));
        b.init = false;
        b.designed = false;
        b.cacheValid = false;
        b.env = 0.0;
        b.dynOffset = 0.0f;
        dynDisplay[i].store (0.0f);
    }
    std::memset (soloZ, 0, sizeof (soloZ));
}

bool EqEngine::applies (Placement p, int c, bool msDomain, int channels) noexcept
{
    if (channels == 1)
        return p != Placement::Side && p != Placement::Right;

    if (! msDomain)
        return p == Placement::Stereo || (p == Placement::Left && c == 0) || (p == Placement::Right && c == 1);

    // M/S domain (channel 0 = mid, 1 = side). Left/Right bands act on both in this domain.
    return p == Placement::Stereo || p == Placement::Left || p == Placement::Right
        || (p == Placement::Mid && c == 0) || (p == Placement::Side && c == 1);
}

int EqEngine::soloBand (const EqSettings& s) const noexcept
{
    for (int i = 0; i < kNumBands; ++i)
        if (s.bands[(size_t) i].solo && isActive (s.bands[(size_t) i]))
            return i;
    return -1;
}

BandParams EqEngine::effectiveParams (const Band& b, const BandParams& t, const EqSettings& s) const noexcept
{
    BandParams e = t;
    e.freq = b.smFreq;
    e.gainDb = b.smGain * s.gainScale + (t.dynamic && typeSupportsDynamics (t.type) ? b.dynOffset * s.gainScale : 0.0f);
    e.q = effectiveQ (b.smQ, typeSupportsGain (t.type) ? e.gainDb : 0.0f, s.proportionalQ);
    return e;
}

//==============================================================================
void EqEngine::process (float* const* io, int numSamples, const float* const* sc, const EqSettings& s) noexcept
{
    if (s.mode != mode || s.resolution != resolution || s.lookaheadMs != lookaheadMs)
        configure (s.mode, s.resolution, s.lookaheadMs);

    if (mode == EqMode::Linear)
    {
        bool ms = false;
        if (numCh == 2)
            for (auto& b : s.bands)
                ms |= isActive (b) && (b.placement == Placement::Mid || b.placement == Placement::Side);
        linearMsDomain = ms;
    }

    int done = 0;
    while (done < numSamples)
    {
        int chunk = std::min (numSamples - done, updateInterval - subPos);
        if (mode == EqMode::Linear)
            chunk = std::min (chunk, fir.samplesToHop());

        std::array<float*, kMaxChannels> p {};
        std::array<const float*, kMaxChannels> scp {};
        for (int c = 0; c < numCh; ++c)
        {
            p[(size_t) c] = io[c] + done;
            scp[(size_t) c] = sc != nullptr ? sc[c] + done : nullptr;
        }

        if (subPos == 0)
            updateBands (s, updateInterval);

        detect (s, p.data(), sc != nullptr ? scp.data() : nullptr, chunk);

        if (lookahead > 0)
        {
            for (int c = 0; c < numCh; ++c)
            {
                auto& ring = delayRing[(size_t) c];
                float* x = p[(size_t) c];
                for (int i = 0; i < chunk; ++i)
                {
                    const int w = (delayPos + i) % delaySize;
                    ring[(size_t) w] = x[i];
                    x[i] = ring[(size_t) ((w - lookahead + delaySize) % delaySize)];
                }
            }
            delayPos = (delayPos + chunk) % delaySize;
        }

        if (mode == EqMode::ZeroLatency)
        {
            processIIR (p.data(), chunk, s);
        }
        else
        {
            const bool ms = linearMsDomain;
            if (ms)
                for (int i = 0; i < chunk; ++i)
                {
                    const float l = p[0][i], r = p[1][i];
                    p[0][i] = 0.5f * (l + r); p[1][i] = 0.5f * (l - r);
                }

            fir.process (p.data(), numCh, chunk);

            if (ms)
                for (int i = 0; i < chunk; ++i)
                {
                    const float m = p[0][i], sd = p[1][i];
                    p[0][i] = m + sd; p[1][i] = m - sd;
                }

            if (fir.hopReady())
                runLinearHop (s);
        }

        subPos = (subPos + chunk) % updateInterval;
        done += chunk;
    }
}

//==============================================================================
void EqEngine::updateBands (const EqSettings& s, int samplesElapsed) noexcept
{
    const float coef = std::exp (-(float) samplesElapsed / (0.015f * (float) sampleRate));

    for (size_t i = 0; i < bands.size(); ++i)
    {
        auto& b = bands[i];
        const auto& t = s.bands[i];

        if (! isActive (t))
        {
            if (b.designed)
            {
                std::memset (b.z, 0, sizeof (b.z));
                b.designed = false;
            }
            b.init = false;
            b.dynOffset = 0.0f;
            dynDisplay[i].store (0.0f, std::memory_order_relaxed);
            continue;
        }

        if (! b.init)
        {
            b.smFreq = t.freq; b.smGain = t.gainDb; b.smQ = t.q;
            b.init = true;
        }
        else
        {
            b.smFreq = t.freq * std::pow (b.smFreq / t.freq, coef);
            b.smQ    = t.q * std::pow (b.smQ / t.q, coef);
            b.smGain = t.gainDb + coef * (b.smGain - t.gainDb);
            if (std::abs (b.smFreq / t.freq - 1.0f) < 1.0e-5f) b.smFreq = t.freq;
            if (std::abs (b.smQ / t.q - 1.0f) < 1.0e-5f)       b.smQ = t.q;
            if (std::abs (b.smGain - t.gainDb) < 1.0e-4f)      b.smGain = t.gainDb;
        }

        // dynamics gain computer (envelope is updated per sample in detect())
        if (t.dynamic && typeSupportsDynamics (t.type))
        {
            const float level = 10.0f * std::log10 ((float) b.env + 1.0e-12f) + 3.0103f;
            if (t.autoThreshold && level > -70.0f)
            {
                const float a = std::exp (-(float) samplesElapsed / (3.0f * (float) sampleRate));
                b.autoAvg = level + a * (b.autoAvg - level);
            }
            const float thr = t.autoThreshold ? b.autoAvg + 2.0f : t.thresholdDb;
            const float over = level - thr, w = std::max (t.kneeDb, 0.01f);
            float y;
            if (over <= -0.5f * w)     y = 0.0f;
            else if (over >= 0.5f * w) y = over;
            else                       { const float u = over + 0.5f * w; y = u * u / (2.0f * w); }
            b.dynOffset = t.rangeDb < 0.0f ? -std::min (-t.rangeDb, y) : std::min (t.rangeDb, y);
        }
        else
        {
            b.dynOffset = 0.0f;
        }
        dynDisplay[i].store (b.dynOffset * s.gainScale, std::memory_order_relaxed);

        if (mode == EqMode::ZeroLatency)
        {
            const BandParams e = effectiveParams (b, t, s);
            if (! b.designed || ! sameDesign (e, b.applied))
            {
                if (b.designed && (e.type != b.applied.type || e.slope != b.applied.slope))
                    std::memset (b.z, 0, sizeof (b.z));
                designBand (e, sampleRate, b.secs);
                b.applied = e;
                b.designed = true;
            }
        }
    }
}

void EqEngine::detect (const EqSettings& s, float* const* in, const float* const* sc, int n) noexcept
{
    for (size_t i = 0; i < bands.size(); ++i)
    {
        auto& b = bands[i];
        const auto& t = s.bands[i];
        if (! isActive (t) || ! t.dynamic || ! typeSupportsDynamics (t.type))
            continue;

        if (t.freq != b.detFreq || t.q != b.detQ)
        {
            AnalogSection bp; bp.b2 = 0; bp.b1 = 1.0 / t.q; bp.b0 = 0; bp.a2 = 1; bp.a1 = 1.0 / t.q; bp.a0 = 1; bp.f0 = t.freq;
            // shelves/tilts detect over a wider band
            if (t.type != BandType::Bell) { bp.b1 = bp.a1 = 1.4; }
            b.det = matchSection (bp, sampleRate);
            b.detFreq = t.freq; b.detQ = t.q;
        }

        const float* const* src = (t.extSidechain && sc != nullptr) ? sc : in;
        const double att = std::exp (-1.0 / (std::max (0.05f, t.attackMs)  * 0.001 * sampleRate));
        const double rel = std::exp (-1.0 / (std::max (1.0f,  t.releaseMs) * 0.001 * sampleRate));

        for (int k = 0; k < n; ++k)
        {
            double pwr = 0.0;
            if (numCh == 2)
            {
                const double l = src[0][k], r = src[1][k];
                double y0, y1;
                switch (t.placement)
                {
                    case Placement::Left:  y0 = tdf2 (b.det, b.detZ[0], l); pwr = y0 * y0; break;
                    case Placement::Right: y1 = tdf2 (b.det, b.detZ[1], r); pwr = y1 * y1; break;
                    case Placement::Mid:   y0 = tdf2 (b.det, b.detZ[0], 0.5 * (l + r)); pwr = y0 * y0; break;
                    case Placement::Side:  y0 = tdf2 (b.det, b.detZ[0], 0.5 * (l - r)); pwr = y0 * y0; break;
                    case Placement::Stereo:
                    default:
                        y0 = tdf2 (b.det, b.detZ[0], l); y1 = tdf2 (b.det, b.detZ[1], r);
                        pwr = std::max (y0 * y0, y1 * y1); break;
                }
            }
            else
            {
                const double y = tdf2 (b.det, b.detZ[0], src[0][k]);
                pwr = y * y;
            }
            b.env = pwr + (pwr > b.env ? att : rel) * (b.env - pwr);
        }
        if (b.env < 1.0e-20) b.env = 0.0;
    }
}

void EqEngine::processIIR (float* const* io, int n, const EqSettings& s) noexcept
{
    const int solo = soloBand (s);
    if (solo >= 0)
    {
        const auto& t = s.bands[(size_t) solo];
        if (t.freq != soloFreq || t.q != soloQ)
        {
            AnalogSection bp; bp.b2 = 0; bp.b1 = 1.0 / t.q; bp.b0 = 0; bp.a2 = 1; bp.a1 = 1.0 / t.q; bp.a0 = 1; bp.f0 = t.freq;
            soloFilter = matchSection (bp, sampleRate);
            soloFreq = t.freq; soloQ = t.q;
        }
        for (int c = 0; c < numCh; ++c)
            for (int i = 0; i < n; ++i)
                io[c][i] = (float) tdf2 (soloFilter, soloZ[c], io[c][i]);
        return;
    }

    auto runBand = [&] (Band& b, int c, float* x)
    {
        const auto& secs = b.secs;
        for (int k = 0; k < secs.count; ++k)
        {
            const Biquad cf = secs.sections[(size_t) k];
            double* z = b.z[k][c];
            double z0 = z[0], z1 = z[1];
            for (int i = 0; i < n; ++i)
            {
                const double xi = x[i];
                const double y = cf.b0 * xi + z0;
                z0 = cf.b1 * xi - cf.a1 * y + z1;
                z1 = cf.b2 * xi - cf.a2 * y;
                x[i] = (float) y;
            }
            z[0] = z0; z[1] = z1;
        }
        if (secs.gain != 1.0)
            FVO::multiply (x, (float) secs.gain, n);
    };

    // L/R-domain bands
    for (size_t i = 0; i < bands.size(); ++i)
    {
        const auto& t = s.bands[i];
        if (! isActive (t) || ! bands[i].designed) continue;
        if (numCh == 2 && (t.placement == Placement::Mid || t.placement == Placement::Side)) continue;
        for (int c = 0; c < numCh; ++c)
            if (applies (t.placement, c, false, numCh))
                runBand (bands[i], c, io[c]);
    }

    // M/S-domain bands
    if (numCh == 2)
    {
        bool any = false;
        for (auto& t : s.bands)
            any |= isActive (t) && (t.placement == Placement::Mid || t.placement == Placement::Side);
        if (! any) return;

        for (int i = 0; i < n; ++i)
        {
            const float l = io[0][i], r = io[1][i];
            io[0][i] = 0.5f * (l + r); io[1][i] = 0.5f * (l - r);
        }
        for (size_t i = 0; i < bands.size(); ++i)
        {
            const auto& t = s.bands[i];
            if (! isActive (t) || ! bands[i].designed) continue;
            if (t.placement == Placement::Mid)  runBand (bands[i], 0, io[0]);
            if (t.placement == Placement::Side) runBand (bands[i], 1, io[1]);
        }
        for (int i = 0; i < n; ++i)
        {
            const float m = io[0][i], sd = io[1][i];
            io[0][i] = m + sd; io[1][i] = m - sd;
        }
    }
}

void EqEngine::runLinearHop (const EqSettings& s) noexcept
{
    const int nb = fir.getNumBins();
    const int solo = soloBand (s);

    // refresh per-band response caches where the effective parameters changed
    for (size_t i = 0; i < bands.size(); ++i)
    {
        auto& b = bands[i];
        const auto& t = s.bands[i];
        if (! isActive (t) || ! b.init) { b.cacheValid = false; continue; }

        const BandParams e = effectiveParams (b, t, s);
        if (b.cacheValid && sameDesign (e, b.cacheParams)
            && std::abs (e.gainDb - b.cacheParams.gainDb) < 0.01f)
            continue;

        AnalogList al;
        designAnalog (e, al);
        auto& cache = cacheDb[i];
        cache[0] = (float) al.responseDb (1.0);
        for (int k = 1; k < nb; ++k)
            cache[(size_t) k] = (float) al.responseDb (binFreq[(size_t) k]);
        b.cacheParams = e;
        b.cacheValid = true;
    }

    for (int c = 0; c < numCh; ++c)
    {
        float* g = fir.gains (c);
        if (solo >= 0)
        {
            const auto& t = s.bands[(size_t) solo];
            for (int k = 0; k < nb; ++k)
            {
                const double x = std::max (binFreq[(size_t) k], 1.0f) / t.freq;
                const double num = x / t.q, den = std::sqrt ((1 - x * x) * (1 - x * x) + num * num);
                g[k] = (float) (num / den);
            }
            fir.setUnity (c, false);
            continue;
        }

        FVO::clear (accDb.data(), nb);
        bool any = false;
        for (size_t i = 0; i < bands.size(); ++i)
        {
            const auto& t = s.bands[i];
            if (! bands[i].cacheValid || ! isActive (t) || ! applies (t.placement, c, linearMsDomain, numCh))
                continue;
            FVO::add (accDb.data(), cacheDb[i].data(), nb);
            any = true;
        }

        if (! any)
        {
            fir.setUnity (c, true);
            continue;
        }

        float mx = 0.0f;
        for (int k = 0; k < nb; ++k)
        {
            mx = std::max (mx, std::abs (accDb[(size_t) k]));
            g[k] = dbToGain (std::clamp (accDb[(size_t) k], -120.0f, 60.0f));
        }
        fir.setUnity (c, mx < 1.0e-4f);
    }

    fir.runHop (numCh);
}

} // namespace dg
