// Prism EQ — Dead Gold Plugins
#include "CurveView.h"
#include "../assist/SmartAssist.h"

namespace dg::ui
{
using namespace juce;

namespace
{
    constexpr double fMin = 18.0, fMax = 22000.0;
    constexpr int ringSize = 1 << 14;
    const char* noteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

    String freqText (double f)
    {
        return f >= 1000.0 ? String (f / 1000.0, f >= 10000.0 ? 1 : 2) + " kHz" : String (roundToInt (f)) + " Hz";
    }

    String noteText (double f)
    {
        const double midi = 69.0 + 12.0 * std::log2 (f / 440.0);
        const int n = roundToInt (midi);
        const int cents = roundToInt ((midi - n) * 100.0);
        return String (noteNames[((n % 12) + 12) % 12]) + String (n / 12 - 1) + (cents == 0 ? "" : (cents > 0 ? " +" : " ") + String (cents) + "c");
    }

    String bandTypeShort (BandType t) { return bandTypeNames()[(int) t]; }
}

CurveView::CurveView (PrismProcessor& p) : proc (p), state (p.getState())
{
    setWantsKeyboardFocus (true);
    for (int i = 0; i < 3; ++i)
        ffts[(size_t) i] = std::make_unique<dsp::FFT> (12 + i);
    fftBuf.assign (2 << 14, 0.0f);
    window.assign (1 << 14, 0.0f);
    for (auto* s : { &pre, &post, &side })
        s->ring.assign (ringSize, 0.0f);
    hushGr.assign (kMaxBins, 0.0f);
    autoEq.assign (kMaxBins, 0.0f);
}

var CurveView::ui (const char* key, var def) const { return state.state.getProperty (key, def); }
void CurveView::setUi (const char* key, var v)    { state.state.setProperty (key, v, nullptr); }

//==============================================================================
float CurveView::xForFreq (double f) const noexcept
{
    return plot.getX() + (float) (std::log (std::max (f, 1.0) / fMin) / std::log (fMax / fMin)) * plot.getWidth();
}
double CurveView::freqForX (float x) const noexcept
{
    return fMin * std::pow (fMax / fMin, (double) ((x - plot.getX()) / plot.getWidth()));
}
float CurveView::yForDb (double db) const noexcept
{
    const double range = (double) ui ("dbRange", 12.0);
    return plot.getCentreY() - (float) (db / range) * (plot.getHeight() * 0.5f - 12.0f);
}
double CurveView::dbForY (float y) const noexcept
{
    const double range = (double) ui ("dbRange", 12.0);
    return (plot.getCentreY() - y) / (plot.getHeight() * 0.5f - 12.0f) * range;
}
float CurveView::yForAnalyzer (float db) const noexcept
{
    const float range = (float) (double) ui ("anaRange", 90.0);
    return plot.getY() + (6.0f - db) / (range + 6.0f) * plot.getHeight();
}

void CurveView::resized()
{
    auto r = getLocalBounds().toFloat();
    keyboard = r.removeFromBottom (16.0f);
    r.removeFromRight (34.0f);
    r.removeFromLeft (4.0f);
    plot = r.reduced (0.0f, 6.0f);
    const int points = std::max (2, (int) plot.getWidth() / 2 + 1);
    for (auto* s : { &pre, &post, &side })
        s->display.assign ((size_t) points, -150.0f);
}

//==============================================================================
RangedAudioParameter* CurveView::param (int band, const char* suffix) const
{
    return state.getParameter (pid::band (band, suffix));
}
float CurveView::get (int band, const char* suffix) const
{
    auto* p = param (band, suffix);
    return p != nullptr ? p->convertFrom0to1 (p->getValue()) : 0.0f;
}
void CurveView::set (int band, const char* suffix, float plain)
{
    if (auto* p = param (band, suffix))
        p->setValueNotifyingHost (p->convertTo0to1 (plain));
}
void CurveView::gesture (int band, const char* suffix, bool begin)
{
    if (auto* p = param (band, suffix))
        begin ? p->beginChangeGesture() : p->endChangeGesture();
}

int CurveView::createBand (BandType bandType, double frequency, double gainDb, double qValue)
{
    for (int i = 0; i < kNumBands; ++i)
    {
        if (get (i, bandSuffix::used) >= 0.5f)
            continue;

        using namespace bandSuffix;
        // reset everything to defaults, then set what we need
        for (auto* suf : { bypass, solo, slope, place, dyn, range, thr, autoThr, attack, release, knee, ext })
            if (auto* p = param (i, suf))
                p->setValueNotifyingHost (p->getDefaultValue());
        set (i, type, (float) (int) bandType);
        set (i, freq, (float) jlimit (10.0, 30000.0, frequency));
        set (i, gain, (float) jlimit (-30.0, 30.0, gainDb));
        set (i, q, (float) qValue);
        set (i, used, 1.0f);
        if (bandType == BandType::Resonance && ! ParamCache::on (proc.getParams().g().hOn))
            if (auto* p = state.getParameter (pid::hOn)) p->setValueNotifyingHost (1.0f);
        return i;
    }
    return -1;
}

void CurveView::deleteBand (int band)
{
    set (band, bandSuffix::solo, 0.0f);
    set (band, bandSuffix::used, 0.0f);
    selection.removeFirstMatchingValue (band);
}

void CurveView::selectBand (int band)
{
    selection.clear();
    if (band >= 0)
        selection.add (band);
    notifySelection();
}

void CurveView::notifySelection()
{
    if (onSelectionChanged)
        onSelectionChanged (getSelectedBand());
    repaint();
}

double CurveView::curveDb (double f) const
{
    double db = 0.0;
    for (int i = 0; i < kNumBands; ++i)
    {
        auto b = eqs.bands[(size_t) i];
        b.gainDb = b.gainDb * eqs.gainScale + (b.dynamic ? dynDb[(size_t) i] : 0.0f);
        b.q = effectiveQ (b.q, b.gainDb, eqs.proportionalQ);
        db += bandResponseDb (b, f);
    }
    return db;
}

Point<float> CurveView::nodePosition (int band) const
{
    const auto& b = eqs.bands[(size_t) band];
    float y = yForDb (0.0);
    if (typeSupportsGain (b.type))
        y = yForDb (b.type == BandType::Resonance ? b.gainDb : b.gainDb * eqs.gainScale + (b.dynamic ? dynDb[(size_t) band] : 0.0f));
    else if (b.type == BandType::LowCut || b.type == BandType::HighCut)
        y = yForDb (curveDb (b.freq));
    return { xForFreq (b.freq), jlimit (plot.getY() + 6.0f, plot.getBottom() - 6.0f, y) };
}

int CurveView::hitNode (Point<float> p) const
{
    int best = -1;
    float bestD = 11.0f;
    for (int i = 0; i < kNumBands; ++i)
        if (eqs.bands[(size_t) i].used)
        {
            const float d = nodePosition (i).getDistanceFrom (p);
            if (d < bestD) { bestD = d; best = i; }
        }
    return best;
}

int CurveView::findPeakNear (float x) const
{
    const auto& d = (bool) ui ("anaPre", true) ? pre.display : post.display;
    if (d.empty()) return -1;
    const int centre = jlimit (0, (int) d.size() - 1, (int) ((x - plot.getX()) / 2.0f));
    const int span = jmax (3, (int) d.size() / 60);
    int best = -1;
    float bestDb = -100.0f;
    for (int i = jmax (1, centre - span); i < jmin ((int) d.size() - 1, centre + span); ++i)
        if (d[(size_t) i] > d[(size_t) i - 1] && d[(size_t) i] >= d[(size_t) i + 1] && d[(size_t) i] > bestDb)
        {
            bestDb = d[(size_t) i];
            best = i;
        }
    return best;
}

//==============================================================================
void CurveView::updateAnalyzer (Spectrum& s, AnalyzerFifo& fifo)
{
    float tmp[4096];
    int got;
    while ((got = fifo.pull (tmp, 4096)) > 0)
    {
        for (int i = 0; i < got; ++i)
        {
            s.ring[(size_t) s.writePos] = tmp[i];
            s.writePos = (s.writePos + 1) & (ringSize - 1);
        }
        s.fresh = true;
    }

    if (! s.fresh || (bool) ui ("anaFreeze", false) || s.display.empty())
        return;
    s.fresh = false;

    const int res = jlimit (0, 2, (int) ui ("anaRes", 1));
    const int n = 1 << (12 + res);
    auto& fft = *ffts[(size_t) res];

    double wsum = 0;
    for (int i = 0; i < n; ++i)
    {
        const float w = 0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * (float) i / (float) n);
        fftBuf[(size_t) i] = s.ring[(size_t) ((s.writePos - n + i) & (ringSize - 1))] * w;
        wsum += w;
    }
    std::fill (fftBuf.begin() + n, fftBuf.begin() + 2 * n, 0.0f);
    fft.performFrequencyOnlyForwardTransform (fftBuf.data(), true);

    const double sr = proc.currentSampleRate();
    const double binHz = sr / n;
    const float norm = (float) (2.0 / wsum);
    const float tilt = (float) (double) ui ("anaTilt", 4.5);
    const int speed = jlimit (0, 2, (int) ui ("anaSpeed", 1));
    const float fall = speed == 0 ? 0.6f : (speed == 1 ? 1.4f : 3.0f);   // dB per frame

    const int points = (int) s.display.size();
    for (int i = 0; i < points; ++i)
    {
        const float x0 = plot.getX() + (float) i * 2.0f;
        const double f0 = freqForX (x0 - 1.0f), f1 = freqForX (x0 + 1.0f);
        const double fc = freqForX (x0);
        int k0 = (int) (f0 / binHz), k1 = (int) std::ceil (f1 / binHz);
        k0 = jlimit (1, n / 2, k0); k1 = jlimit (k0, n / 2, k1);

        float mag;
        if (k1 - k0 <= 1)
        {
            // interpolate between bins at low frequencies
            const double kf = jlimit (1.0, (double) (n / 2 - 1), fc / binHz);
            const int k = (int) kf;
            const float t = (float) (kf - k);
            mag = fftBuf[(size_t) k] * (1.0f - t) + fftBuf[(size_t) k + 1] * t;
        }
        else
        {
            mag = 0.0f;
            for (int k = k0; k < k1; ++k)
                mag = jmax (mag, fftBuf[(size_t) k]);
        }

        float db = Decibels::gainToDecibels (mag * norm, -150.0f) + tilt * (float) std::log2 (fc / 1000.0);
        float& d = s.display[(size_t) i];
        d = db > d ? d + 0.6f * (db - d) : jmax (db, d - fall);
    }
}

void CurveView::tick()
{
    proc.getParams().readEq (eqs);
    for (int i = 0; i < kNumBands; ++i)
        dynDb[(size_t) i] = proc.dynamicGainDb (i);

    updateAnalyzer (pre, proc.preFifo());
    {
        // long-term average of the input spectrum (time constant ~2 s), only while audio is playing
        double mean = 0;
        for (auto v : pre.display) mean += v;
        mean /= (double) std::max<size_t> (1, pre.display.size());
        if (ltPre.size() != pre.display.size()) { ltPre = pre.display; ltFrames = 0; }
        if (mean > -95.0 && ! (bool) ui ("anaFreeze", false))
        {
            const float a = ltFrames < 30 ? 1.0f / (float) (ltFrames + 1) : 0.008f;
            for (size_t i = 0; i < ltPre.size(); ++i) ltPre[i] += a * (pre.display[i] - ltPre[i]);
            ++ltFrames;
        }
    }
    updateAnalyzer (post, proc.postFifo());
    updateAnalyzer (side, proc.scFifo());

    if (auto* f = proc.hushDisplay().read())
    {
        hushBins = f->numBins;
        hushRate = f->sampleRate;
        std::copy (f->reductionDb.begin(), f->reductionDb.begin() + hushBins, hushGr.begin());
        autoActive = f->autoEqActive;
        if (autoActive)
            std::copy (f->autoEqDb.begin(), f->autoEqDb.begin() + hushBins, autoEq.begin());
    }
    if (! ParamCache::on (proc.getParams().g().aOn))
        autoActive = false;
    if (! ParamCache::on (proc.getParams().g().hOn))
        std::fill (hushGr.begin(), hushGr.end(), 0.0f);

    repaint();
}

//==============================================================================
void CurveView::paint (Graphics& g)
{
    g.fillAll (colours::bg);
    g.setGradientFill (ColourGradient (colours::panel, 0, plot.getY(), colours::bg, 0, plot.getBottom(), false));
    g.fillRect (plot);

    // ---- grid -------------------------------------------------------------------------------
    g.setFont (font (11.0f));
    for (double f : { 20.0, 30.0, 40.0, 50.0, 60.0, 80.0, 100.0, 200.0, 300.0, 400.0, 500.0, 600.0, 800.0,
                      1000.0, 2000.0, 3000.0, 4000.0, 5000.0, 6000.0, 8000.0, 10000.0, 20000.0 })
    {
        const float x = xForFreq (f);
        const bool major = f == 100.0 || f == 1000.0 || f == 10000.0;
        g.setColour (major ? colours::line : colours::grid);
        g.drawVerticalLine (roundToInt (x), plot.getY(), plot.getBottom());
        if (major || f == 50.0 || f == 200.0 || f == 500.0 || f == 2000.0 || f == 5000.0 || f == 20000.0)
        {
            g.setColour (colours::dim);
            g.drawText (f >= 1000.0 ? String (roundToInt (f / 1000.0)) + "k" : String (roundToInt (f)),
                        Rectangle<float> (x + 3, plot.getY() + 2, 40, 14), Justification::left);
        }
    }

    const double range = (double) ui ("dbRange", 12.0);
    const double step = range <= 3 ? 1 : range <= 6 ? 2 : range <= 12 ? 3 : range <= 24 ? 6 : 10;
    for (double db = -range; db <= range + 1e-6; db += step)
    {
        const float y = yForDb (db);
        g.setColour (std::abs (db) < 1e-6 ? colours::line.brighter (0.15f) : colours::grid);
        g.drawHorizontalLine (roundToInt (y), plot.getX(), plot.getRight());
        g.setColour (colours::dim);
        g.drawText ((db > 0 ? "+" : "") + String (roundToInt (db)), Rectangle<float> (plot.getRight() + 2, y - 7, 30, 14), Justification::left);
    }

    // ---- instrument guide zones ---------------------------------------------------------------
    const int guide = (int) ui ("guide", -1);
    const auto& guides = instrumentGuide();
    if (isPositiveAndBelow (guide, (int) guides.size()))
    {
        g.setFont (font (11.0f, true));
        int row = 0;
        for (auto& z : guides[(size_t) guide].zones)
        {
            const float x0 = xForFreq (z.lo), x1 = xForFreq (z.hi);
            const bool hovered = plot.contains (mousePos) && mousePos.x >= x0 && mousePos.x <= x1;
            g.setColour (colours::gold.withAlpha (hovered ? 0.07f : 0.03f));
            g.fillRect (Rectangle<float> (x0, plot.getY(), x1 - x0, plot.getHeight()));
            const auto label = Rectangle<float> (x0, plot.getY() + 18.0f + (float) (row % 2) * 15.0f, jmax (x1 - x0, 4.0f), 13.0f);
            g.setColour (colours::gold.withAlpha (hovered ? 0.55f : 0.28f));
            g.fillRoundedRectangle (label, 3.0f);
            g.setColour (colours::text.withAlpha (hovered ? 1.0f : 0.85f));
            g.drawFittedText (z.name, label.toNearestInt().expanded (30, 0), Justification::centred, 1, 0.8f);
            ++row;
        }
    }

    // ---- analyzer ---------------------------------------------------------------------------
    auto spectrumPath = [this] (const Spectrum& s, bool closed)
    {
        Path p;
        const int n = (int) s.display.size();
        for (int i = 0; i < n; ++i)
        {
            const float x = plot.getX() + (float) i * 2.0f;
            const float y = jlimit (plot.getY(), plot.getBottom(), yForAnalyzer (s.display[(size_t) i]));
            i == 0 ? p.startNewSubPath (x, closed ? plot.getBottom() : y) : p.lineTo (x, y);
            if (i == 0 && closed) p.lineTo (x, y);
        }
        if (closed) { p.lineTo (plot.getX() + (float) (n - 1) * 2.0f, plot.getBottom()); p.closeSubPath(); }
        return p;
    };

    if ((bool) ui ("anaPre", true))
    {
        g.setColour (colours::text.withAlpha (0.07f));
        g.fillPath (spectrumPath (pre, true));
    }
    if ((bool) ui ("anaSc", true) && proc.hasSidechain())
    {
        g.setColour (colours::sidechain.withAlpha (0.6f));
        g.strokePath (spectrumPath (side, false), PathStrokeType (1.0f));
    }
    if ((bool) ui ("anaPost", true))
    {
        auto p = spectrumPath (post, true);
        g.setColour (colours::gold.withAlpha (0.10f));
        g.fillPath (p);
        g.setColour (colours::gold.withAlpha (0.35f));
        g.strokePath (spectrumPath (post, false), PathStrokeType (1.0f));
    }

    // ---- resonance (Hush) reduction -----------------------------------------------------------
    if (hushBins > 0)
    {
        Path gr;
        const float y0 = yForDb (0.0);
        gr.startNewSubPath (plot.getX(), y0);
        float maxGr = 0.0f;
        for (float x = plot.getX(); x <= plot.getRight(); x += 2.0f)
        {
            const double f = freqForX (x);
            const int k = jlimit (0, hushBins - 1, (int) (f / (hushRate / ((hushBins - 1) * 2))));
            const float v = hushGr[(size_t) k];
            maxGr = jmax (maxGr, v);
            gr.lineTo (x, yForDb (-v));
        }
        gr.lineTo (plot.getRight(), y0);
        gr.closeSubPath();
        if (maxGr > 0.05f)
        {
            g.setColour (colours::reduction.withAlpha (0.28f));
            g.fillPath (gr);
            g.setColour (colours::reduction.withAlpha (0.8f));
            g.strokePath (gr, PathStrokeType (1.0f));
        }
    }

    // Auto EQ correction (live)
    if (autoActive && hushBins > 0)
    {
        Path p;
        for (float x = plot.getX(); x <= plot.getRight(); x += 2.0f)
        {
            const double f = freqForX (x);
            const int k = jlimit (0, hushBins - 1, (int) (f / (hushRate / ((hushBins - 1) * 2))));
            const float y = yForDb (autoEq[(size_t) k]);
            x == plot.getX() ? p.startNewSubPath (x, y) : p.lineTo (x, y);
        }
        g.setColour (colours::sidechain.withAlpha (0.25f));
        g.strokePath (p, PathStrokeType (5.0f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (colours::sidechain);
        g.strokePath (p, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // resonance sensitivity bands (dashed)
    {
        bool any = false;
        for (auto& b : eqs.bands) any |= b.used && b.type == BandType::Resonance;
        if (any)
        {
            Path p;
            for (float x = plot.getX(); x <= plot.getRight(); x += 2.0f)
            {
                const double f = freqForX (x);
                float db = 0.0f;
                for (auto& b : eqs.bands)
                    if (b.used && ! b.bypass && b.type == BandType::Resonance)
                        db += sensBandDb ({ true, b.freq, b.gainDb, b.q }, (float) f);
                x == plot.getX() ? p.startNewSubPath (x, yForDb (db)) : p.lineTo (x, yForDb (db));
            }
            Path dashed;
            const float dashes[] = { 5.0f, 4.0f };
            PathStrokeType (1.5f).createDashedStroke (dashed, p, dashes, 2);
            g.setColour (colours::resonance.withAlpha (0.85f));
            g.fillPath (dashed);
        }
    }

    // ---- per-band curves -----------------------------------------------------------------------
    const int sel = getSelectedBand();
    for (int i = 0; i < kNumBands; ++i)
    {
        const auto& src = eqs.bands[(size_t) i];
        if (! src.used || src.type == BandType::Resonance)
            continue;
        const bool hi = i == sel || i == hoverNode || selection.contains (i);
        auto b = src;
        b.bypass = false;
        b.gainDb = b.gainDb * eqs.gainScale + (b.dynamic ? dynDb[(size_t) i] : 0.0f);
        b.q = effectiveQ (b.q, b.gainDb, eqs.proportionalQ);
        AnalogList al;
        designAnalog (b, al);

        Path p;
        const float y0 = yForDb (0.0);
        p.startNewSubPath (plot.getX(), y0);
        for (float x = plot.getX(); x <= plot.getRight(); x += 2.0f)
            p.lineTo (x, jlimit (plot.getY(), plot.getBottom(), yForDb (al.responseDb (freqForX (x)))));
        p.lineTo (plot.getRight(), y0);
        p.closeSubPath();

        auto c = colours::band (i);
        g.setColour (c.withAlpha (src.bypass ? 0.04f : (hi ? 0.22f : 0.08f)));
        g.fillPath (p);
        if (hi)
        {
            g.setColour (c.withAlpha (0.7f));
            g.strokePath (p, PathStrokeType (1.0f));
        }
    }

    // ---- total curve ---------------------------------------------------------------------------
    {
        Path total;
        for (float x = plot.getX(); x <= plot.getRight(); x += 1.5f)
        {
            const float y = jlimit (plot.getY() - 2.0f, plot.getBottom() + 2.0f, yForDb (curveDb (freqForX (x))));
            x == plot.getX() ? total.startNewSubPath (x, y) : total.lineTo (x, y);
        }
        g.setColour (colours::goldHi.withAlpha (0.25f));
        g.strokePath (total, PathStrokeType (5.0f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (colours::goldHi);
        g.strokePath (total, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // ---- nodes ------------------------------------------------------------------------------------
    for (int i = 0; i < kNumBands; ++i)
    {
        const auto& b = eqs.bands[(size_t) i];
        if (! b.used) continue;
        const auto pos = nodePosition (i);
        const bool selected = selection.contains (i);
        const auto c = b.type == BandType::Resonance ? colours::resonance : colours::band (i);
        const float r = (i == hoverNode || selected) ? 8.5f : 7.0f;

        if (b.dynamic && typeSupportsDynamics (b.type))
        {
            // dynamic range indicator
            const float yStatic = yForDb (b.gainDb * eqs.gainScale);
            const float yRange = yForDb ((b.gainDb + b.rangeDb) * eqs.gainScale);
            g.setColour (c.withAlpha (0.5f));
            g.drawLine (pos.x, yStatic, pos.x, yRange, 2.0f);
            g.drawEllipse (pos.x - 3, yStatic - 3, 6, 6, 1.0f);
        }

        g.setColour (Colours::black.withAlpha (0.5f));
        g.fillEllipse (pos.x - r - 1, pos.y - r + 1, (r + 1) * 2, (r + 1) * 2);
        g.setColour (b.bypass ? colours::panelHi : c);
        g.fillEllipse (pos.x - r, pos.y - r, r * 2, r * 2);
        if (selected)
        {
            g.setColour (colours::text);
            g.drawEllipse (pos.x - r - 2.5f, pos.y - r - 2.5f, (r + 2.5f) * 2, (r + 2.5f) * 2, 1.5f);
        }
        g.setColour (b.bypass ? c : colours::bg);
        g.setFont (font (10.5f, true));
        g.drawText (String (i + 1), Rectangle<float> (pos.x - r, pos.y - r, r * 2, r * 2), Justification::centred);
        if (b.solo)
        {
            g.setColour (colours::goldHi);
            g.drawText ("S", Rectangle<float> (pos.x + r, pos.y - r - 10, 12, 10), Justification::left);
        }
    }

    // ---- lasso -------------------------------------------------------------------------------------
    if (lassoActive)
    {
        g.setColour (colours::gold.withAlpha (0.1f));
        g.fillRect (lasso);
        g.setColour (colours::gold.withAlpha (0.6f));
        g.drawRect (lasso, 1.0f);
    }

    // ---- piano keyboard ------------------------------------------------------------------------
    g.setColour (colours::panel);
    g.fillRect (keyboard);
    for (int note = 12; note < 128; ++note)
    {
        const double f0 = 440.0 * std::pow (2.0, (note - 69 - 0.5) / 12.0), f1 = f0 * std::pow (2.0, 1.0 / 12.0);
        const float x0 = xForFreq (f0), x1 = xForFreq (f1);
        if (x1 < plot.getX() || x0 > plot.getRight()) continue;
        const int pc = note % 12;
        const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
        g.setColour (black ? colours::bg : colours::text.withAlpha (0.55f));
        g.fillRect (Rectangle<float> (x0, keyboard.getY() + 2, jmax (1.0f, x1 - x0 - 0.5f), keyboard.getHeight() - 3));
        if (pc == 0 && x1 - x0 > 2.0f)
        {
            g.setColour (colours::goldDim);
            g.fillRect (Rectangle<float> (x0, keyboard.getY() + 2, 1.0f, keyboard.getHeight() - 3));
        }
    }

    // ---- hover read-out ------------------------------------------------------------------------
    if (plot.contains (mousePos) && dragBand < 0 && ! lassoActive)
    {
        const double f = freqForX (mousePos.x);
        const int peak = findPeakNear (mousePos.x);
        String txt = freqText (f) + "  " + noteText (f) + "   EQ " + String (curveDb (f), 1) + " dB";
        if (isPositiveAndBelow (guide, (int) guides.size()))
            for (auto& z : guides[(size_t) guide].zones)
                if (f >= z.lo && f <= z.hi)
                    txt = String (z.name) + "  |  " + txt;
        if (peak >= 0)
        {
            const float px = plot.getX() + (float) peak * 2.0f;
            const auto& d = (bool) ui ("anaPre", true) ? pre.display : post.display;
            g.setColour (colours::goldHi.withAlpha (0.8f));
            g.fillEllipse (px - 3, yForAnalyzer (d[(size_t) peak]) - 3, 6, 6);
            txt << "   peak " << freqText (freqForX (px)) << " " << noteText (freqForX (px));
        }
        g.setColour (colours::text.withAlpha (0.85f));
        g.setFont (font (12.0f));
        g.drawText (txt, Rectangle<float> (plot.getX() + 8, plot.getBottom() - 20, plot.getWidth() - 16, 16), Justification::right);
        g.setColour (colours::text.withAlpha (0.12f));
        g.drawVerticalLine (roundToInt (mousePos.x), plot.getY(), plot.getBottom());
    }

    if (! assistNotes.isEmpty() && Time::getMillisecondCounterHiRes() < assistNotesUntil)
    {
        auto box = plot.reduced (14).removeFromTop (22.0f + 17.0f * (float) assistNotes.size());
        box = box.withWidth (jmin (box.getWidth(), 620.0f)).withX (plot.getCentreX() - jmin (box.getWidth(), 620.0f) * 0.5f);
        g.setColour (colours::bg.withAlpha (0.92f));
        g.fillRoundedRectangle (box, 6.0f);
        g.setColour (colours::gold.withAlpha (0.8f));
        g.drawRoundedRectangle (box, 6.0f, 1.0f);
        auto r = box.reduced (12, 8);
        g.setFont (font (12.5f, true));
        g.drawText ("SMART ASSIST", r.removeFromTop (16), Justification::left);
        g.setColour (colours::text);
        g.setFont (font (12.0f));
        for (auto& line : assistNotes)
            g.drawFittedText (line, r.removeFromTop (17).toNearestInt(), Justification::left, 1, 0.8f);
    }

    if ((bool) ui ("anaFreeze", false))
    {
        g.setColour (colours::sidechain);
        g.setFont (font (12.0f, true));
        g.drawText ("ANALYZER FROZEN", plot.reduced (10).removeFromTop (16), Justification::left);
    }
}

//==============================================================================
void CurveView::updateTooltip()
{
    if (hoverNode >= 0)
    {
        const auto& b = eqs.bands[(size_t) hoverNode];
        String t = "Band " + String (hoverNode + 1) + " - " + bandTypeShort (b.type) + " - " + freqText (b.freq);
        if (typeSupportsGain (b.type)) t << " - " << String (b.gainDb, 1) << " dB";
        t << " - Q " << String (b.q, 2)
          << "\nDrag: frequency/gain (Shift = fine). Wheel: Q. Alt-click: bypass. Double-click: delete. Right-click: options.";
        setTooltip (t);
    }
    else
    {
        setTooltip ("Double-click or click on the curve to add a band. Drag a spectrum peak to grab it. "
                    "Shift-drag to lasso-select. Right-click for analyzer options. Cmd/Ctrl+C / V copies bands between instances.");
    }
}

void CurveView::mouseMove (const MouseEvent& e)
{
    mousePos = e.position;
    const int h = hitNode (e.position);
    if (h != hoverNode) { hoverNode = h; updateTooltip(); }
}

void CurveView::mouseExit (const MouseEvent&)
{
    mousePos = { -1, -1 };
    hoverNode = -1;
}

void CurveView::mouseDown (const MouseEvent& e)
{
    grabKeyboardFocus();
    mousePos = e.position;
    dragBand = -1;
    lassoActive = false;
    dragStarts.clear();
    dragOrigin = e.position;

    const int hit = hitNode (e.position);

    if (e.mods.isPopupMenu())
    {
        if (hit >= 0) { if (! selection.contains (hit)) selectBand (hit); showBandMenu (hit); }
        else showAnalyzerMenu();
        return;
    }

    state.undoManager->beginNewTransaction ("Edit bands");

    if (hit >= 0)
    {
        if (e.mods.isAltDown())
        {
            set (hit, bandSuffix::bypass, get (hit, bandSuffix::bypass) >= 0.5f ? 0.0f : 1.0f);
            return;
        }
        if (e.mods.isShiftDown() && ! e.mods.isCommandDown())
        {
            if (selection.contains (hit)) selection.removeFirstMatchingValue (hit); else selection.add (hit);
            notifySelection();
            return;
        }
        if (! selection.contains (hit))
            selection = { hit };
        else
        {
            selection.removeFirstMatchingValue (hit);
            selection.add (hit);            // make it primary
        }
        notifySelection();
        dragBand = hit;
    }
    else if (e.mods.isShiftDown())
    {
        lassoActive = true;
        lasso = Rectangle<float> (e.position, e.position);
        return;
    }
    else
    {
        // click on the curve adds a band; dragging an analyzer peak grabs it
        const double f = freqForX (e.position.x);
        int created = -1;
        if (std::abs (yForDb (curveDb (f)) - e.position.y) < 6.0f)
        {
            created = createBand (BandType::Bell, f, 0.0, 1.0);
        }
        else
        {
            const int peak = findPeakNear (e.position.x);
            if (peak >= 0)
            {
                const auto& d = (bool) ui ("anaPre", true) ? pre.display : post.display;
                const float py = yForAnalyzer (d[(size_t) peak]);
                if (std::abs (py - e.position.y) < 14.0f)
                    created = createBand (BandType::Bell, freqForX (plot.getX() + (float) peak * 2.0f), 0.0, 4.0);
            }
        }

        if (created >= 0)
        {
            selection = { created };
            notifySelection();
            dragBand = created;
            proc.getParams();   // parameters update on the next tick
            eqs.bands[(size_t) created].used = true;
            eqs.bands[(size_t) created].freq = get (created, bandSuffix::freq);
            eqs.bands[(size_t) created].gainDb = 0.0f;
        }
        else
        {
            selection.clear();
            notifySelection();
            return;
        }
    }

    for (int b : selection)
    {
        dragStarts.add ({ b, get (b, bandSuffix::freq), get (b, bandSuffix::gain) });
        gesture (b, bandSuffix::freq, true);
        gesture (b, bandSuffix::gain, true);
    }
}

void CurveView::mouseDrag (const MouseEvent& e)
{
    mousePos = e.position;

    if (lassoActive)
    {
        lasso = Rectangle<float> (dragOrigin, e.position);
        selection.clear();
        for (int i = 0; i < kNumBands; ++i)
            if (eqs.bands[(size_t) i].used && lasso.contains (nodePosition (i)))
                selection.add (i);
        notifySelection();
        return;
    }

    if (dragBand < 0 || dragStarts.isEmpty())
        return;

    const float fine = e.mods.isShiftDown() ? 0.1f : 1.0f;
    const auto delta = (e.position - dragOrigin) * fine;
    const double octaves = (double) delta.x / plot.getWidth() * std::log2 (fMax / fMin);
    const double scale = jmax (0.05f, eqs.gainScale);
    double ddb = dbForY (dragOrigin.y + delta.y) - dbForY (dragOrigin.y);
    ddb /= scale;

    for (auto& s : dragStarts)
    {
        set (s.band, bandSuffix::freq, (float) jlimit (10.0, 30000.0, s.freq * std::pow (2.0, octaves)));
        const auto type = (BandType) (int) get (s.band, bandSuffix::type);
        if (typeSupportsGain (type))
            set (s.band, bandSuffix::gain, (float) jlimit (-30.0, 30.0, s.gain + ddb));
    }
}

void CurveView::mouseUp (const MouseEvent&)
{
    for (auto& s : dragStarts)
    {
        gesture (s.band, bandSuffix::freq, false);
        gesture (s.band, bandSuffix::gain, false);
    }
    dragStarts.clear();
    dragBand = -1;
    lassoActive = false;
}

void CurveView::mouseDoubleClick (const MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        return;
    state.undoManager->beginNewTransaction ("Add/delete band");
    const int hit = hitNode (e.position);
    if (hit >= 0)
    {
        deleteBand (hit);
        notifySelection();
        return;
    }

    const double f = freqForX (e.position.x);
    BandType t = BandType::Bell;
    double gain = dbForY (e.position.y), q = 1.0;
    if (f < 30.0)      { t = BandType::LowCut;  gain = 0.0; q = 0.7071; }
    else if (f > 15000.0 && std::abs (gain) < 1.0) { t = BandType::HighCut; gain = 0.0; q = 0.7071; }
    const int b = createBand (t, f, gain, q);
    if (b >= 0) selectBand (b);
}

void CurveView::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    int target = hitNode (e.position);
    if (target < 0) target = getSelectedBand();
    if (target < 0) return;

    const float factor = std::pow (1.15f, w.deltaY * (e.mods.isShiftDown() ? 1.0f : 4.0f));
    gesture (target, bandSuffix::q, true);
    set (target, bandSuffix::q, jlimit (0.025f, 40.0f, get (target, bandSuffix::q) * factor));
    gesture (target, bandSuffix::q, false);
}

bool CurveView::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey)
    {
        state.undoManager->beginNewTransaction ("Delete bands");
        for (int b : Array<int> (selection))
            deleteBand (b);
        notifySelection();
        return true;
    }
    if (k == KeyPress ('a', ModifierKeys::commandModifier, 0))
    {
        selection.clear();
        for (int i = 0; i < kNumBands; ++i) if (eqs.bands[(size_t) i].used) selection.add (i);
        notifySelection();
        return true;
    }
    if (k == KeyPress ('c', ModifierKeys::commandModifier, 0)) { copySelection(); return true; }
    if (k == KeyPress ('v', ModifierKeys::commandModifier, 0)) { paste(); return true; }
    if (k == KeyPress::escapeKey) { selection.clear(); notifySelection(); return true; }
    return false;
}

//==============================================================================
void CurveView::copySelection()
{
    XmlElement root ("PrismBands");
    using namespace bandSuffix;
    for (int b : selection)
    {
        auto* e = root.createNewChildElement ("Band");
        for (auto* suf : { bypass, type, freq, gain, q, slope, place, dyn, range, thr, autoThr, attack, release, knee, ext })
            e->setAttribute (suf, get (b, suf));
    }
    SystemClipboard::copyTextToClipboard (root.toString());
}

void CurveView::paste()
{
    auto xml = parseXML (SystemClipboard::getTextFromClipboard());
    if (xml == nullptr || ! xml->hasTagName ("PrismBands"))
        return;

    state.undoManager->beginNewTransaction ("Paste bands");
    selection.clear();
    using namespace bandSuffix;
    for (auto* e : xml->getChildIterator())
    {
        const int b = createBand ((BandType) e->getIntAttribute (type), e->getDoubleAttribute (freq, 1000),
                                  e->getDoubleAttribute (gain), e->getDoubleAttribute (q, 1));
        if (b < 0) break;
        for (auto* suf : { bypass, slope, place, dyn, range, thr, autoThr, attack, release, knee, ext })
            if (e->hasAttribute (suf))
                set (b, suf, (float) e->getDoubleAttribute (suf));
        selection.add (b);
    }
    notifySelection();
}

void CurveView::showBandMenu (int band)
{
    PopupMenu m, types, slopes, places;
    const auto cur = (BandType) (int) get (band, bandSuffix::type);
    auto names = bandTypeNames();
    for (int i = 0; i < names.size(); ++i) types.addItem (100 + i, names[i], true, i == (int) cur);
    auto sn = slopeNames();
    for (int i = 0; i < sn.size(); ++i) slopes.addItem (200 + i, sn[i], true, i == (int) get (band, bandSuffix::slope));
    auto pn = placementNames();
    for (int i = 0; i < pn.size(); ++i) places.addItem (300 + i, pn[i], true, i == (int) get (band, bandSuffix::place));

    m.addSectionHeader ("Band " + String (band + 1));
    m.addSubMenu ("Shape", types);
    m.addSubMenu ("Slope", slopes, typeSupportsSlope (cur));
    m.addSubMenu ("Stereo Placement", places);
    m.addSeparator();
    m.addItem (1, "Dynamic", typeSupportsDynamics (cur), get (band, bandSuffix::dyn) >= 0.5f);
    m.addItem (2, "Solo (audition)", true, get (band, bandSuffix::solo) >= 0.5f);
    m.addItem (3, "Bypass", true, get (band, bandSuffix::bypass) >= 0.5f);
    m.addSeparator();
    m.addItem (4, "Copy selected bands");
    m.addItem (5, "Paste bands");
    m.addItem (6, "Delete");

    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withMousePosition(),
        [this, band] (int r)
        {
            if (r == 0) return;
            state.undoManager->beginNewTransaction ("Band menu");
            auto toggle = [&] (const char* suf) { set (band, suf, get (band, suf) >= 0.5f ? 0.0f : 1.0f); };
            if (r >= 100 && r < 200)      set (band, bandSuffix::type, (float) (r - 100));
            else if (r >= 200 && r < 300) set (band, bandSuffix::slope, (float) (r - 200));
            else if (r >= 300 && r < 400) set (band, bandSuffix::place, (float) (r - 300));
            else if (r == 1) toggle (bandSuffix::dyn);
            else if (r == 2)
            {
                const bool wasOn = get (band, bandSuffix::solo) >= 0.5f;
                for (int i = 0; i < kNumBands; ++i) set (i, bandSuffix::solo, 0.0f);
                if (! wasOn) set (band, bandSuffix::solo, 1.0f);
            }
            else if (r == 3) toggle (bandSuffix::bypass);
            else if (r == 4) copySelection();
            else if (r == 5) paste();
            else if (r == 6) { deleteBand (band); }
            notifySelection();
        });
}

void CurveView::showGuideMenu()
{
    PopupMenu m;
    const int cur = (int) ui ("guide", -1);
    m.addSectionHeader ("Instrument frequency guide");
    m.addItem (1, "Off", true, cur < 0);
    const auto& guides = instrumentGuide();
    for (int i = 0; i < (int) guides.size(); ++i)
        m.addItem (100 + i, guides[(size_t) i].name, true, cur == i);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this] (int r)
    {
        if (r == 1) setUi ("guide", -1);
        else if (r >= 100) setUi ("guide", r - 100);
    });
}

//==============================================================================
int CurveView::assistSourceIndex() const
{
    const auto name = ui ("assistSrc", "Vocal").toString();
    const auto& src = assist::sources();
    for (int i = 0; i < (int) src.size(); ++i)
        if (name == src[(size_t) i].name) return i;
    return 0;
}

void CurveView::showAssistMenu()
{
    using namespace assist;
    const int cur = assistSourceIndex();
    const auto& src = sources();
    PopupMenu m, srcMenu, fix;
    for (int i = 0; i < (int) src.size(); ++i)
        srcMenu.addItem (100 + i, src[(size_t) i].name, true, i == cur);
    for (int i = 0; i < (int) Symptom::Count; ++i)
    {
        const auto& info = symptomInfo ((Symptom) i);
        fix.addItem (200 + i, String (info.name) + "  -  " + info.description);
    }
    m.addSectionHeader ("Smart Assist  (" + String (src[(size_t) cur].name) + ")");
    if (proc.getDetectedRole().isNotEmpty())
        m.addItem (-1, "Track: " + proc.getTrackName() + "  ->  " + proc.getDetectedRole(), false, false);
    m.addSubMenu ("Source / job", srcMenu);
    m.addItem (1, "Analyze & suggest EQ");
    m.addSubMenu ("Fix a problem", fix);
    m.addSeparator();
    m.addItem (2, "Reset measurement");
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this] (int r)
    {
        const auto& srcs = assist::sources();
        if (r >= 100 && r < 100 + (int) srcs.size())
        {
            const auto& sel = srcs[(size_t) (r - 100)];
            setUi ("assistSrc", sel.name);
            const auto& guides = instrumentGuide();
            for (int i = 0; i < (int) guides.size(); ++i)
                if (String (guides[(size_t) i].name) == sel.guideName) setUi ("guide", i);
        }
        else if (r == 1) runAssist (-1);
        else if (r >= 200) runAssist (r - 200);
        else if (r == 2) { ltFrames = 0; ltPre.clear(); }
    });
}

void CurveView::runAssist (int symptom)
{
    using namespace assist;
    assistNotes.clear();
    Result res;
    if (ltFrames < 90)   // ~1.5 s of audio at display rate
    {
        res.notes.push_back ("Play the track for a few seconds first - I measure what is really there before suggesting anything.");
    }
    else
    {
        std::vector<float> f, d;
        for (size_t i = 0; i < ltPre.size(); ++i)
        {
            f.push_back ((float) freqForX (plot.getX() + (float) i * 2.0f));
            d.push_back (ltPre[i]);
        }
        const auto spec = resample (f, d);
        res = symptom < 0 ? analyze (spec, assistSourceIndex())
                          : fixProblem (spec, assistSourceIndex(), (Symptom) symptom, true);
    }

    if (! res.suggestions.empty())
    {
        proc.getUndoManager().beginNewTransaction ("Smart Assist");
        selection.clear();
        for (auto& sg : res.suggestions)
        {
            const auto& b = sg.band;
            const int i = createBand (b.type, b.freq, b.gainDb, b.q);
            if (i < 0) { assistNotes.add ("No free bands left."); break; }
            using namespace bandSuffix;
            set (i, slope, (float) b.slope);
            if (b.dynamic)
            {
                set (i, dyn, 1.0f);
                set (i, range, b.rangeDb);
                set (i, autoThr, b.autoThreshold ? 1.0f : 0.0f);
                set (i, attack, b.attackMs);
                set (i, release, b.releaseMs);
                set (i, knee, b.kneeDb);
            }
            selection.add (i);
            assistNotes.add (sg.reason);
        }
        notifySelection();
    }
    for (auto& n : res.notes) assistNotes.add (n);
    while (assistNotes.size() > 10) assistNotes.remove (assistNotes.size() - 1);
    assistNotesUntil = Time::getMillisecondCounterHiRes() + 9000.0;
}

void CurveView::showAnalyzerMenu()
{
    PopupMenu m, res, speed, tilt, range, scale;
    res.addItem (10, "Low (4096)", true, (int) ui ("anaRes", 1) == 0);
    res.addItem (11, "Medium (8192)", true, (int) ui ("anaRes", 1) == 1);
    res.addItem (12, "High (16384)", true, (int) ui ("anaRes", 1) == 2);
    speed.addItem (20, "Slow", true, (int) ui ("anaSpeed", 1) == 0);
    speed.addItem (21, "Medium", true, (int) ui ("anaSpeed", 1) == 1);
    speed.addItem (22, "Fast", true, (int) ui ("anaSpeed", 1) == 2);
    const double tilts[] = { 0.0, 3.0, 4.5, 6.0 };
    for (int i = 0; i < 4; ++i) tilt.addItem (30 + i, String (tilts[i], 1) + " dB/oct", true, std::abs ((double) ui ("anaTilt", 4.5) - tilts[i]) < 0.01);
    const double ranges[] = { 60.0, 90.0, 120.0 };
    for (int i = 0; i < 3; ++i) range.addItem (40 + i, String (roundToInt (ranges[i])) + " dB", true, std::abs ((double) ui ("anaRange", 90.0) - ranges[i]) < 0.01);
    const double scales[] = { 3.0, 6.0, 12.0, 24.0, 30.0 };
    for (int i = 0; i < 5; ++i) scale.addItem (50 + i, "+/- " + String (roundToInt (scales[i])) + " dB", true, std::abs ((double) ui ("dbRange", 12.0) - scales[i]) < 0.01);

    m.addSectionHeader ("Analyzer");
    m.addItem (1, "Show pre-EQ", true, (bool) ui ("anaPre", true));
    m.addItem (2, "Show post-EQ", true, (bool) ui ("anaPost", true));
    m.addItem (3, "Show sidechain", true, (bool) ui ("anaSc", true));
    m.addItem (4, "Freeze", true, (bool) ui ("anaFreeze", false));
    m.addSubMenu ("Resolution", res);
    m.addSubMenu ("Speed", speed);
    m.addSubMenu ("Tilt", tilt);
    m.addSubMenu ("Range", range);
    m.addSeparator();
    m.addSubMenu ("EQ display scale", scale);
    m.addItem (5, "Paste bands");

    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withMousePosition(),
        [this, tilts, ranges, scales] (int r)
        {
            auto flip = [this] (const char* k, bool def) { setUi (k, ! (bool) ui (k, def)); };
            if (r == 1) flip ("anaPre", true);
            else if (r == 2) flip ("anaPost", true);
            else if (r == 3) flip ("anaSc", true);
            else if (r == 4) flip ("anaFreeze", false);
            else if (r == 5) paste();
            else if (r >= 10 && r < 13) setUi ("anaRes", r - 10);
            else if (r >= 20 && r < 23) setUi ("anaSpeed", r - 20);
            else if (r >= 30 && r < 34) setUi ("anaTilt", tilts[r - 30]);
            else if (r >= 40 && r < 43) setUi ("anaRange", ranges[r - 40]);
            else if (r >= 50 && r < 55) setUi ("dbRange", scales[r - 50]);
        });
}

} // namespace dg::ui
