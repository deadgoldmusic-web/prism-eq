// Prism EQ — Dead Gold Plugins
#include "FilterDesign.h"
#include <complex>

namespace dg
{

double AnalogSection::magnitudeSquared (double freqHz) const noexcept
{
    if (allPass)
        return 1.0;
    const double x = freqHz / f0, x2 = x * x;
    const double nr = b0 - b2 * x2, ni = b1 * x;
    const double dr = a0 - a2 * x2, di = a1 * x;
    return (nr * nr + ni * ni) / std::max (dr * dr + di * di, 1.0e-300);
}

double AnalogList::responseDb (double freqHz) const noexcept
{
    double m2 = gain * gain;
    for (int i = 0; i < count; ++i)
        m2 *= sections[(size_t) i].magnitudeSquared (freqHz);

    double db = 10.0 * std::log10 (std::max (m2, 1.0e-30));

    if (brickwallLow || brickwallHigh)
    {
        // linear-phase brickwall: raised-cosine transition over 1/12 octave, -120 dB stop band
        const double oct = std::log2 (std::max (freqHz, 1.0) / brickwallFreq);
        const double t = std::clamp ((brickwallLow ? oct : -oct) * 12.0 + 0.5, 0.0, 1.0);
        const double g = 0.5 - 0.5 * std::cos (pi * t);
        db += 20.0 * std::log10 (std::max (g, 1.0e-6));
    }
    return db;
}

double SectionList::responseDb (double freqHz, double sampleRate) const noexcept
{
    const double w = 2.0 * pi * freqHz / sampleRate;
    const std::complex<double> z1 = std::polar (1.0, -w), z2 = z1 * z1;
    double m = gain;
    for (int i = 0; i < count; ++i)
    {
        const auto& s = sections[(size_t) i];
        const auto num = s.b0 + s.b1 * z1 + s.b2 * z2;
        const auto den = 1.0 + s.a1 * z1 + s.a2 * z2;
        m *= std::abs (num) / std::max (std::abs (den), 1.0e-300);
    }
    return 20.0 * std::log10 (std::max (m, 1.0e-15));
}

//==============================================================================
namespace
{
    AnalogSection make2 (double b2, double b1, double b0, double a2, double a1, double a0, double f0)
    {
        AnalogSection s; s.b2 = b2; s.b1 = b1; s.b0 = b0; s.a2 = a2; s.a1 = a1; s.a0 = a0; s.f0 = f0; return s;
    }
    AnalogSection make1 (double b1, double b0, double a1, double a0, double f0)
    {
        return make2 (0, b1, b0, 0, a1, a0, f0);
    }

    void addShelf (AnalogList& l, bool low, double gainDb, double q, double f0)
    {
        const double A = std::pow (10.0, gainDb / 40.0), sA = std::sqrt (A);
        if (low) l.add (make2 (A, A * sA / q, A * A, A, sA / q, 1.0, f0));
        else     l.add (make2 (A * A, A * sA / q, A, 1.0, sA / q, A, f0));
    }

    void addShelf1 (AnalogList& l, bool low, double gainDb, double f0)
    {
        const double G = std::pow (10.0, gainDb / 20.0), sG = std::sqrt (G);
        if (low) l.add (make1 (1.0, sG, 1.0, 1.0 / sG, f0));
        else     l.add (make1 (G, sG, 1.0, sG, f0)); // G (s + 1/sG) / (s + sG)
    }

    void addCut (AnalogList& l, bool highPass, int order, double q, double f0)
    {
        const int pairs = order / 2;
        // Butterworth pole Qs; the highest-Q pair takes the user's resonance.
        for (int k = 1; k <= pairs; ++k)
        {
            double qk = 1.0 / (2.0 * std::cos ((2 * k - 1) * pi / (2.0 * order)));
            if (k == 1) qk *= q / 0.70710678;
            if (highPass) l.add (make2 (1, 0, 0, 1, 1.0 / qk, 1, f0));
            else          l.add (make2 (0, 0, 1, 1, 1.0 / qk, 1, f0));
        }
        if (order % 2 == 1)
        {
            if (highPass) l.add (make1 (1, 0, 1, 1, f0));
            else          l.add (make1 (0, 1, 1, 1, f0));
        }
    }
}

void designAnalog (const BandParams& b, AnalogList& l) noexcept
{
    l = {};
    const double f0 = std::clamp ((double) b.freq, 5.0, 40000.0);
    const double q  = std::clamp ((double) b.q, 0.025, 40.0);
    const double g  = std::clamp ((double) b.gainDb, -60.0, 60.0);
    const int order = slopeToDbPerOct (b.slope) / 6;

    switch (b.type)
    {
        case BandType::Bell:
        {
            const double A = std::pow (10.0, g / 40.0);
            l.add (make2 (1, A / q, 1, 1, 1.0 / (A * q), 1, f0));
            break;
        }
        case BandType::LowShelf:
        case BandType::HighShelf:
        {
            const bool low = b.type == BandType::LowShelf;
            if (order == 1) { addShelf1 (l, low, g, f0); break; }
            const int n2 = order / 2, n1 = order % 2;
            const double perOrder = g / order;
            for (int i = 0; i < n2 && l.count < kMaxSections - 1; ++i) addShelf (l, low, 2.0 * perOrder, q, f0);
            if (n1) addShelf1 (l, low, perOrder, f0);
            break;
        }
        case BandType::LowCut:
        case BandType::HighCut:
        {
            const bool hp = b.type == BandType::LowCut;
            if (b.slope >= kBrickwall)
            {
                (hp ? l.brickwallLow : l.brickwallHigh) = true;
                l.brickwallFreq = f0;
            }
            else
            {
                addCut (l, hp, order, q, f0);
            }
            break;
        }
        case BandType::Notch:    l.add (make2 (1, 0, 1, 1, 1.0 / q, 1, f0)); break;
        case BandType::BandPass: l.add (make2 (0, 1.0 / q, 0, 1, 1.0 / q, 1, f0)); break;
        case BandType::TiltShelf:
        {
            // tilt around f0: lows at -g/2, highs at +g/2
            if (order <= 1) addShelf1 (l, false, g, f0);
            else            addShelf (l, false, g, std::clamp (q, 0.3, 2.0), f0);
            l.gain = std::pow (10.0, -g / 40.0);
            break;
        }
        case BandType::FlatTilt:
        {
            // whole-spectrum tilt of (gain / 5) dB per octave pivoting at f0, from 10 octave shelves
            const double perOct = g / 5.0;
            for (int i = 0; i < 10; ++i)
                addShelf1 (l, false, perOct, 20.0 * std::pow (2.0, i + 0.5));
            l.gain = 1.0;
            const double atPivot = l.responseDb (f0);
            l.gain = std::pow (10.0, -atPivot / 20.0);
            break;
        }
        case BandType::AllPass:
        {
            auto s = make2 (1, -1.0 / q, 1, 1, 1.0 / q, 1, f0);
            s.allPass = true;
            l.add (s);
            break;
        }
        case BandType::Resonance:
        case BandType::NumTypes:
            break;
    }
}

double bandResponseDb (const BandParams& b, double freqHz) noexcept
{
    if (! b.used || b.bypass || b.type == BandType::Resonance)
        return 0.0;
    AnalogList l;
    designAnalog (b, l);
    return l.responseDb (freqHz);
}

//==============================================================================
Biquad matchSection (const AnalogSection& s, double sampleRate) noexcept
{
    Biquad d;
    const double T = 1.0 / sampleRate;
    const double w0 = 2.0 * pi * s.f0;
    const double nyq = 0.5 * sampleRate;

    if (s.a2 == 0.0)
    {
        // first order: pole by impulse invariance, numerator matched at DC and Nyquist
        const double p = -(s.a0 / s.a1) * w0;
        d.a1 = -std::exp (p * T);
        const double v0 = std::sqrt (s.magnitudeSquared (0.0)) * (1.0 + d.a1);
        const double v1 = std::sqrt (s.magnitudeSquared (nyq)) * (1.0 - d.a1);
        d.b0 = 0.5 * (v0 + v1);
        d.b1 = 0.5 * (v0 - v1);
        return d;
    }

    // second order: poles by impulse invariance
    const double wp = std::sqrt (s.a0 / s.a2) * w0;
    const double zeta = (s.a1 / s.a2) * w0 / (2.0 * wp);
    if (zeta < 1.0)
    {
        const double r = std::exp (-zeta * wp * T);
        d.a1 = -2.0 * r * std::cos (wp * T * std::sqrt (1.0 - zeta * zeta));
        d.a2 = r * r;
    }
    else
    {
        const double sq = std::sqrt (zeta * zeta - 1.0);
        const double p1 = -wp * (zeta - sq), p2 = -wp * (zeta + sq);
        d.a1 = -(std::exp (p1 * T) + std::exp (p2 * T));
        d.a2 = std::exp ((p1 + p2) * T);
    }

    if (s.allPass)
    {
        d.b0 = d.a2; d.b1 = d.a1; d.b2 = 1.0;
        return d;
    }

    const double nyqMag = std::sqrt (s.magnitudeSquared (nyq));

    // pure s^2 numerator (high-pass): double zero at DC, gain matched at Nyquist
    if (s.b0 == 0.0 && s.b1 == 0.0)
    {
        const double g = nyqMag * (1.0 - d.a1 + d.a2) / 4.0;
        d.b0 = g; d.b1 = -2.0 * g; d.b2 = g;
        return d;
    }

    // notch (s^2 + 1): zeros exactly on the unit circle at w0, gain matched at DC
    if (s.b1 == 0.0 && s.b2 != 0.0 && std::abs (s.b0 / s.b2 - 1.0) < 1.0e-12 && w0 * T < pi)
    {
        const double c = std::cos (w0 * T);
        const double g = std::sqrt (s.magnitudeSquared (0.0)) * (1.0 + d.a1 + d.a2) / (2.0 - 2.0 * c);
        d.b0 = g; d.b1 = -2.0 * c * g; d.b2 = g;
        return d;
    }

    // numerator: match |H|^2 at DC, Nyquist and a mid frequency (Vicanek's phi-form)
    auto phi = [] (double w, double& p0, double& p1, double& p2)
    {
        const double sn = std::sin (0.5 * w);
        p1 = sn * sn; p0 = 1.0 - p1; p2 = 4.0 * p0 * p1;
    };

    const double A0 = (1.0 + d.a1 + d.a2) * (1.0 + d.a1 + d.a2);
    const double A1 = (1.0 - d.a1 + d.a2) * (1.0 - d.a1 + d.a2);
    const double A2 = -4.0 * d.a2;

    const double B0 = s.magnitudeSquared (0.0) * A0;
    const double B1 = s.magnitudeSquared (nyq) * A1;

    double wm = w0 * T;   // match at the section's nominal frequency
    if (wm > 0.9 * pi) wm = 0.5 * pi;
    double p0, p1, p2;
    phi (wm, p0, p1, p2);
    const double den = A0 * p0 + A1 * p1 + A2 * p2;
    const double B2 = (s.magnitudeSquared (wm / (2.0 * pi * T)) * den - B0 * p0 - B1 * p1) / p2;

    const double sB0 = std::sqrt (std::max (B0, 0.0)), sB1 = std::sqrt (std::max (B1, 0.0));
    const double W = 0.5 * (sB0 + sB1);
    d.b0 = 0.5 * (W + std::sqrt (std::max (W * W + B2, 0.0)));
    d.b1 = 0.5 * (sB0 - sB1);
    d.b2 = d.b0 != 0.0 ? -B2 / (4.0 * d.b0) : 0.0;
    return d;
}

void designBand (const BandParams& b, double sampleRate, SectionList& out) noexcept
{
    BandParams p = b;
    if ((p.type == BandType::LowCut || p.type == BandType::HighCut) && p.slope >= kBrickwall)
        p.slope = 15;   // 96 dB/oct is the closest minimum-phase equivalent

    AnalogList l;
    designAnalog (p, l);
    out.count = l.count;
    out.gain = l.gain;
    for (int i = 0; i < l.count; ++i)
        out.sections[(size_t) i] = matchSection (l.sections[(size_t) i], sampleRate);
}

} // namespace dg
