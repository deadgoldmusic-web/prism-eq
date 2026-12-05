// Prism EQ — Dead Gold Plugins
#include "PluginEditor.h"

namespace dg
{
using namespace juce;

PrismEditor::PrismEditor (PrismProcessor& p)
    : AudioProcessorEditor (p), proc (p), topBar (p), curve (p), bandPanel (p), hushPanel (p), autoEqPanel (p), compPanel (p), outputPanel (p)
{
    setLookAndFeel (&lnf);
    tooltips.setLookAndFeel (&lnf);

    addAndMakeVisible (topBar);
    addAndMakeVisible (curve);
    addAndMakeVisible (hushPanel);
    addChildComponent (autoEqPanel);
    addChildComponent (compPanel);
    int idx = 0;
    for (auto* t : { &tabRes, &tabAuto, &tabComp })
    {
        addAndMakeVisible (t);
        t->setRadioGroupId (77);
        t->setClickingTogglesState (true);
        t->onClick = [this, idx] { showTab (idx); };
        ++idx;
    }
    tabRes.setTooltip ("Dynamic resonance suppressor (Hush)");
    tabAuto.setTooltip ("Real-time adaptive Auto EQ");
    tabComp.setTooltip ("Compressor with Auto mode");
    showTab ((int) proc.getState().state.getProperty ("tab", 0));
    addAndMakeVisible (outputPanel);
    addChildComponent (bandPanel);

    curve.onSelectionChanged = [this] (int band)
    {
        if (band >= 0)
        {
            if (band != bandPanel.getBand()) bandPanel.setBand (band);
            bandPanel.setVisible (true);
            placeBandPanel();
        }
        else
        {
            bandPanel.setVisible (false);
        }
    };
    bandPanel.onClose = [this] { curve.selectBand (-1); };
    bandPanel.onDelete = [this]
    {
        proc.getUndoManager().beginNewTransaction ("Delete band");
        if (auto* used = proc.getState().getParameter (pid::band (bandPanel.getBand(), bandSuffix::used)))
            used->setValueNotifyingHost (0.0f);
        curve.selectBand (-1);
    };

    topBar.onAnalyzerMenu = [this] { curve.showAnalyzerMenu(); };
    topBar.onGuideMenu = [this] { curve.showGuideMenu(); };
    topBar.onAssistMenu = [this] { curve.showAssistMenu(); };
    topBar.onScale = [this] (float s) { setSize (roundToInt (1180 * s), roundToInt (760 * s)); };

    setResizable (true, true);
    setResizeLimits (1080, 660, 3000, 1900);
    setSize (proc.uiWidth, proc.uiHeight);

    vblank = std::make_unique<VBlankAttachment> (this, [this] { frame(); });
}

PrismEditor::~PrismEditor()
{
    vblank.reset();
    tooltips.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void PrismEditor::showTab (int t)
{
    tab = jlimit (0, 2, t);
    proc.getState().state.setProperty ("tab", tab, nullptr);
    hushPanel.setVisible (tab == 0);
    autoEqPanel.setVisible (tab == 1);
    compPanel.setVisible (tab == 2);
    tabRes.setToggleState (tab == 0, dontSendNotification);
    tabAuto.setToggleState (tab == 1, dontSendNotification);
    tabComp.setToggleState (tab == 2, dontSendNotification);
}

void PrismEditor::frame()
{
    curve.tick();
    if (bandPanel.isVisible())
    {
        bandPanel.refresh();
        placeBandPanel();
    }
    topBar.refresh();
    hushPanel.refresh();
    autoEqPanel.refresh();
    compPanel.refresh();
    const auto& G = proc.getParams().g();
    tabRes.setButtonText (String (ParamCache::on (G.hOn) ? "* " : "") + "Resonance");
    tabAuto.setButtonText (String (ParamCache::on (G.aOn) ? "* " : "") + "Auto EQ");
    tabComp.setButtonText (String (ParamCache::on (G.cOn) ? "* " : "") + "Compressor");
    outputPanel.refresh();
}

void PrismEditor::placeBandPanel()
{
    const int band = curve.getSelectedBand();
    if (band < 0) return;

    const auto plot = curve.getPlotArea().toNearestInt().translated (curve.getX(), curve.getY());
    const auto node = curve.nodePosition (band).toInt().translated (curve.getX(), curve.getY());
    const int w = 470, h = bandPanel.preferredHeight();

    // prefer below the node, otherwise above; keep inside the plot area
    int y = node.y + 22;
    if (y + h > plot.getBottom()) y = node.y - 22 - h;
    Rectangle<int> r (node.x - w / 2, y, w, h);
    r = r.constrainedWithin (plot);
    if (r != bandPanel.getBounds())
        bandPanel.setBounds (r);
}

void PrismEditor::paint (Graphics& g)
{
    g.fillAll (ui::colours::bg);
}

void PrismEditor::resized()
{
    auto r = getLocalBounds();
    proc.uiWidth = r.getWidth();
    proc.uiHeight = r.getHeight();

    topBar.setBounds (r.removeFromTop (44));
    auto bottom = r.removeFromBottom (jlimit (236, 316, getHeight() / 4 + 26)).reduced (8, 6);
    outputPanel.setBounds (bottom.removeFromRight (jlimit (300, 380, getWidth() / 4)));
    bottom.removeFromRight (8);
    auto tabs = bottom.removeFromTop (24);
    for (auto* t : { &tabRes, &tabAuto, &tabComp })
    {
        t->setBounds (tabs.removeFromLeft (120));
        tabs.removeFromLeft (6);
    }
    bottom.removeFromTop (4);
    hushPanel.setBounds (bottom);
    autoEqPanel.setBounds (bottom);
    compPanel.setBounds (bottom);
    curve.setBounds (r.reduced (6, 4));
    placeBandPanel();
}

} // namespace dg
