// Prism EQ — Dead Gold Plugins
#include "BandPanel.h"

namespace dg::ui
{
using namespace juce;
using namespace bandSuffix;

BandPanel::BandPanel (PrismProcessor& p)
    : proc (p), state (p.getState()),
      type (state, pid::band (0, bandSuffix::type), "Band shape. 'Resonance' turns this band into a sensitivity region for the Resonance (Hush) suppressor."),
      slope (state, pid::band (0, bandSuffix::slope), "Filter slope for cuts and shelves. Brickwall is linear-phase only (96 dB/oct in Zero Latency)."),
      place (state, pid::band (0, bandSuffix::place), "Which part of the stereo image this band processes."),
      freq (state, pid::band (0, bandSuffix::freq), "Freq", "Band frequency (10 Hz - 30 kHz)."),
      gain (state, pid::band (0, bandSuffix::gain), "Gain", "Band gain. For Resonance bands: sensitivity offset (+ = suppress more here)."),
      q (state, pid::band (0, bandSuffix::q), "Q", "Bandwidth / resonance. Mouse wheel over the node also changes Q."),
      range (state, pid::band (0, bandSuffix::range), "Range", "Dynamic range: negative = compress (cut when loud), positive = expand (boost when loud)."),
      thr (state, pid::band (0, bandSuffix::thr), "Thresh", "Level (band-filtered) above which dynamic gain starts."),
      att (state, pid::band (0, bandSuffix::attack), "Attack", "How fast the dynamic gain reacts."),
      rel (state, pid::band (0, bandSuffix::release), "Release", "How fast the dynamic gain recovers."),
      knee (state, pid::band (0, bandSuffix::knee), "Knee", "Softness of the dynamic threshold."),
      bypass (state, pid::band (0, bandSuffix::bypass), "Bypass", "Bypass this band (Alt-click the node)."),
      solo (state, pid::band (0, bandSuffix::solo), "Solo", "Audition only this band's frequency region."),
      dyn (state, pid::band (0, bandSuffix::dyn), "Dynamic", "Make this band dynamic."),
      autoThr (state, pid::band (0, bandSuffix::autoThr), "Auto Thr", "Threshold follows the band's long-term level."),
      ext (state, pid::band (0, bandSuffix::ext), "Ext SC", "Detect from the external sidechain input instead of the track.")
{
    for (Component* c : std::initializer_list<Component*> { &type, &slope, &place, &freq, &gain, &q, &range, &thr, &att, &rel, &knee,
                                                           &bypass, &solo, &dyn, &autoThr, &ext, &del, &close })
        addAndMakeVisible (c);

    for (Component* c : std::initializer_list<Component*> { &range, &thr, &att, &rel, &knee, &autoThr, &ext })
        c->setVisible (false);
    del.setTooltip ("Delete this band (or double-click its node).");
    del.onClick = [this] { if (onDelete) onDelete(); };
    close.onClick = [this] { if (onClose) onClose(); };
    setBand (0);
}

void BandPanel::setBand (int b)
{
    band = jlimit (0, kNumBands - 1, b);
    type.rebind (state, pid::band (band, bandSuffix::type));
    slope.rebind (state, pid::band (band, bandSuffix::slope));
    place.rebind (state, pid::band (band, bandSuffix::place));
    freq.rebind (state, pid::band (band, bandSuffix::freq));
    gain.rebind (state, pid::band (band, bandSuffix::gain));
    q.rebind (state, pid::band (band, bandSuffix::q));
    range.rebind (state, pid::band (band, bandSuffix::range));
    thr.rebind (state, pid::band (band, bandSuffix::thr));
    att.rebind (state, pid::band (band, bandSuffix::attack));
    rel.rebind (state, pid::band (band, bandSuffix::release));
    knee.rebind (state, pid::band (band, bandSuffix::knee));
    bypass.rebind (state, pid::band (band, bandSuffix::bypass));
    solo.rebind (state, pid::band (band, bandSuffix::solo));
    dyn.rebind (state, pid::band (band, bandSuffix::dyn));
    autoThr.rebind (state, pid::band (band, bandSuffix::autoThr));
    ext.rebind (state, pid::band (band, bandSuffix::ext));

    const auto c = colours::band (band);
    for (auto* k : { &freq, &gain, &q, &range, &thr, &att, &rel, &knee })
        k->setAccent (c);
    refresh();
    resized();
    repaint();
}

void BandPanel::refresh()
{
    BandParams b;
    ParamCache::readBand (proc.getParams().band (band), b);

    gain.setEnabled (typeSupportsGain (b.type));
    slope.setEnabled (typeSupportsSlope (b.type));
    dyn.setEnabled (typeSupportsDynamics (b.type));
    thr.setEnabled (! b.autoThreshold);
    ext.setEnabled (proc.hasSidechain() || b.extSidechain);

    const bool shouldShow = b.dynamic && typeSupportsDynamics (b.type);
    if (shouldShow != dynVisible)
    {
        dynVisible = shouldShow;
        for (Component* c : std::initializer_list<Component*> { &range, &thr, &att, &rel, &knee, &autoThr, &ext })
            c->setVisible (dynVisible);
        setSize (getWidth(), preferredHeight());
        resized();
        repaint();
    }
}

int BandPanel::preferredHeight() const noexcept { return dynVisible ? 250 : 150; }

void BandPanel::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (r.translated (0, 3), 9.0f);
    g.setColour (colours::panel.withAlpha (0.97f));
    g.fillRoundedRectangle (r, 9.0f);
    const auto c = colours::band (band);
    g.setColour (c.withAlpha (0.8f));
    g.drawRoundedRectangle (r, 9.0f, 1.2f);

    g.setColour (c);
    g.fillEllipse (12, 11, 12, 12);
    g.setColour (colours::text);
    g.setFont (font (14.0f, true));
    g.drawText ("BAND " + String (band + 1), 30, 8, 100, 18, Justification::left);

    if (dynVisible)
    {
        g.setColour (colours::line);
        g.drawHorizontalLine (146, 10.0f, (float) getWidth() - 10.0f);
        g.setColour (colours::dim);
        g.setFont (font (11.0f, true));
        g.drawText ("DYNAMICS", 12, 150, 100, 14, Justification::left);
    }
}

void BandPanel::resized()
{
    auto r = getLocalBounds().reduced (10, 6);
    auto top = r.removeFromTop (24);
    close.setBounds (top.removeFromRight (24));
    top.removeFromRight (6);
    del.setBounds (top.removeFromRight (64));
    top.removeFromLeft (100);
    const int cw = (top.getWidth() - 12) / 3;
    type.setBounds (top.removeFromLeft (cw)); top.removeFromLeft (6);
    slope.setBounds (top.removeFromLeft (cw)); top.removeFromLeft (6);
    place.setBounds (top);

    r.removeFromTop (6);
    auto row = r.removeFromTop (100);
    auto toggles = row.removeFromRight (96);
    const int kw = row.getWidth() / 3;
    freq.setBounds (row.removeFromLeft (kw));
    gain.setBounds (row.removeFromLeft (kw));
    q.setBounds (row);
    toggles.reduce (4, 6);
    const int th = (toggles.getHeight() - 8) / 3;
    bypass.setBounds (toggles.removeFromTop (th)); toggles.removeFromTop (4);
    solo.setBounds (toggles.removeFromTop (th)); toggles.removeFromTop (4);
    dyn.setBounds (toggles);

    if (dynVisible)
    {
        r.removeFromTop (22);
        auto drow = r.removeFromTop (88);
        auto dt = drow.removeFromRight (96).reduced (4, 10);
        const int dk = drow.getWidth() / 5;
        range.setBounds (drow.removeFromLeft (dk));
        thr.setBounds (drow.removeFromLeft (dk));
        att.setBounds (drow.removeFromLeft (dk));
        rel.setBounds (drow.removeFromLeft (dk));
        knee.setBounds (drow);
        const int h2 = (dt.getHeight() - 6) / 2;
        autoThr.setBounds (dt.removeFromTop (h2)); dt.removeFromTop (6);
        ext.setBounds (dt);
    }
}

} // namespace dg::ui
