// Prism EQ — Dead Gold Plugins
#include "Panels.h"
#include "../Presets.h"

namespace dg::ui
{
using namespace juce;

static void sectionBackground (Graphics& g, Rectangle<float> r, const String& title)
{
    g.setColour (colours::panel);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (colours::line);
    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
    if (title.isNotEmpty())
    {
        g.setColour (colours::gold);
        g.setFont (font (12.0f, true));
        g.drawText (title, r.reduced (12, 8).removeFromTop (16), Justification::left);
    }
}

//==============================================================================
TopBar::TopBar (PrismProcessor& p)
    : proc (p),
      eqMode (p.getState(), pid::eqMode, "Zero Latency: matched minimum-phase filters, no latency, no cramping.\nLinear Phase: no phase shift, adds latency."),
      eqRes (p.getState(), pid::eqRes, "Linear-phase FIR resolution. Higher = more accurate low end, more latency."),
      propQ (p.getState(), pid::propQ, "Prop Q", "Proportional Q: bands narrow as their gain increases.")
{
    for (Component* c : std::initializer_list<Component*> { &presetBox, &prev, &next, &save, &undoBtn, &redoBtn, &aBtn, &bBtn,
                                                           &copyAB, &analyzerBtn, &sizeBtn, &guideBtn, &assistBtn, &eqMode, &eqRes, &propQ })
        addAndMakeVisible (c);

    presetBox.setTextWhenNothingSelected ("Presets");
    presetBox.setTooltip ("Factory and user presets. User presets live in Music/Dead Gold/Prism EQ/Presets.");
    presetBox.onChange = [this] { loadPresetFromCombo(); };
    prev.onClick = [this] { step (-1); };
    next.onClick = [this] { step (1); };
    save.onClick = [this] { savePreset(); };
    save.setTooltip ("Save the current settings as a user preset.");

    undoBtn.onClick = [this] { proc.getUndoManager().undo(); };
    redoBtn.onClick = [this] { proc.getUndoManager().redo(); };
    undoBtn.setTooltip ("Undo (full history)");
    redoBtn.setTooltip ("Redo");

    aBtn.setClickingTogglesState (false);
    bBtn.setClickingTogglesState (false);
    aBtn.onClick = [this] { proc.selectAB (0); refresh(); };
    bBtn.onClick = [this] { proc.selectAB (1); refresh(); };
    copyAB.onClick = [this] { proc.copyCurrentToOther(); };
    aBtn.setTooltip ("A/B compare: switch to setting A");
    bBtn.setTooltip ("A/B compare: switch to setting B");
    copyAB.setTooltip ("Copy the current setting to the other slot");

    analyzerBtn.onClick = [this] { if (onAnalyzerMenu) onAnalyzerMenu(); };
    guideBtn.onClick = [this] { if (onGuideMenu) onGuideMenu(); };
    assistBtn.onClick = [this] { if (onAssistMenu) onAssistMenu(); };
    assistBtn.setTooltip ("Smart Assist: measures your audio and suggests EQ moves for the chosen source (vocal, guitar, mix bus, master...), or fixes a named problem (muddy, harsh, boxy, sibilant...)");
    guideBtn.setTooltip ("Instrument frequency guide: label the key regions (boom, boxy, presence, sibilance, air...) for a source");
    analyzerBtn.setTooltip ("Analyzer options: pre/post/sidechain, resolution, speed, tilt, range, freeze");

    sizeBtn.setTooltip ("Interface size");
    sizeBtn.onClick = [this]
    {
        PopupMenu m;
        const float scales[] = { 0.75f, 1.0f, 1.25f, 1.5f, 2.0f };
        for (int i = 0; i < 5; ++i) m.addItem (i + 1, String (roundToInt (scales[i] * 100)) + " %");
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&sizeBtn), [this, scales] (int r)
        {
            if (r > 0 && onScale) onScale (scales[r - 1]);
        });
    };

    rebuildPresetList();
    refresh();
}

void TopBar::rebuildPresetList()
{
    presetBox.clear (dontSendNotification);
    auto names = presets::factoryNames();
    factoryCount = names.size();
    presetBox.addSectionHeading ("Factory");
    for (int i = 0; i < names.size(); ++i)
        presetBox.addItem (names[i], i + 1);

    userFiles = presets::userPresets();
    if (! userFiles.isEmpty())
    {
        presetBox.addSectionHeading ("User");
        for (int i = 0; i < userFiles.size(); ++i)
            presetBox.addItem (userFiles[i].getFileNameWithoutExtension(), 1000 + i);
    }
}

void TopBar::loadPresetFromCombo()
{
    const int id = presetBox.getSelectedId();
    if (id <= 0) return;
    if (id < 1000)
        proc.setCurrentProgram (id - 1);
    else if (isPositiveAndBelow (id - 1000, userFiles.size()))
    {
        proc.getUndoManager().beginNewTransaction ("Load preset");
        presets::loadUser (proc.getState(), userFiles[id - 1000]);
    }
}

void TopBar::step (int delta)
{
    const int n = presetBox.getNumItems();
    if (n == 0) return;
    int idx = presetBox.getSelectedItemIndex();
    idx = (idx + delta + n) % n;
    presetBox.setSelectedItemIndex (idx, sendNotification);
}

void TopBar::savePreset()
{
    saveDialog = std::make_unique<AlertWindow> ("Save Preset", "Name for the new user preset:", MessageBoxIconType::NoIcon);
    saveDialog->addTextEditor ("name", "My Preset");
    saveDialog->addButton ("Save", 1, KeyPress (KeyPress::returnKey));
    saveDialog->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    saveDialog->enterModalState (true, ModalCallbackFunction::create ([this] (int r)
    {
        if (r == 1 && saveDialog != nullptr)
        {
            const auto name = saveDialog->getTextEditorContents ("name").trim();
            if (name.isNotEmpty() && presets::saveUser (proc.getState(), name))
            {
                rebuildPresetList();
                for (int i = 0; i < presetBox.getNumItems(); ++i)
                    if (presetBox.getItemText (i) == name)
                        presetBox.setSelectedItemIndex (i, dontSendNotification);
            }
        }
        saveDialog.reset();
    }), false);
}

void TopBar::refresh()
{
    aBtn.setToggleState (proc.currentAB() == 0, dontSendNotification);
    bBtn.setToggleState (proc.currentAB() == 1, dontSendNotification);
    undoBtn.setEnabled (proc.getUndoManager().canUndo());
    redoBtn.setEnabled (proc.getUndoManager().canRedo());
    eqRes.setEnabled (ParamCache::v (proc.getParams().g().eqMode) >= 0.5f);
}

void TopBar::paint (Graphics& g)
{
    g.fillAll (colours::bg);
    g.setColour (colours::line);
    g.drawHorizontalLine (getHeight() - 1, 0, (float) getWidth());

    auto r = getLocalBounds().reduced (14, 0);
    g.setColour (colours::dim);
    g.setFont (font (10.5f, true));
    g.drawText ("DEAD GOLD", r.removeFromLeft (70), Justification::centredLeft);
    g.setColour (colours::gold);
    g.setFont (font (19.0f, true));
    g.drawText ("PRISM", Rectangle<int> (84, 0, 70, getHeight()), Justification::centredLeft);
    g.setColour (colours::text);
    g.setFont (font (19.0f));
    g.drawText ("EQ", Rectangle<int> (151, 0, 40, getHeight()), Justification::centredLeft);
}

void TopBar::resized()
{
    auto r = getLocalBounds().reduced (10, 9);
    r.removeFromLeft (180);

    auto right = r.removeFromRight (450);
    sizeBtn.setBounds (right.removeFromRight (46)); right.removeFromRight (6);
    guideBtn.setBounds (right.removeFromRight (54)); right.removeFromRight (6);
    assistBtn.setBounds (right.removeFromRight (58)); right.removeFromRight (6);
    analyzerBtn.setBounds (right.removeFromRight (76)); right.removeFromRight (8);
    propQ.setBounds (right.removeFromRight (62)); right.removeFromRight (6);
    eqRes.setBounds (right.removeFromRight (86)); right.removeFromRight (6);
    eqMode.setBounds (right);

    r.removeFromRight (10);
    copyAB.setBounds (r.removeFromRight (40)); r.removeFromRight (4);
    bBtn.setBounds (r.removeFromRight (28)); r.removeFromRight (4);
    aBtn.setBounds (r.removeFromRight (28)); r.removeFromRight (10);
    redoBtn.setBounds (r.removeFromRight (46)); r.removeFromRight (4);
    undoBtn.setBounds (r.removeFromRight (46)); r.removeFromRight (10);
    save.setBounds (r.removeFromRight (46)); r.removeFromRight (6);
    next.setBounds (r.removeFromRight (24)); r.removeFromRight (4);
    prev.setBounds (r.removeFromLeft (24)); r.removeFromLeft (4);
    presetBox.setBounds (r);
}

//==============================================================================
HushPanel::HushPanel (PrismProcessor& p)
    : proc (p),
      onBtn (p.getState(), pid::hOn, "RESONANCE", "Enable the Hush dynamic resonance suppressor."),
      transient (p.getState(), pid::hTransient, "Transient", "Transient-aware: eases suppression on attacks to keep punch."),
      sidechain (p.getState(), pid::hSidechain, "SC", "Detect resonances from the sidechain input (unmasking / ducking)."),
      delta (p.getState(), pid::hDelta, "Delta", "Listen to only what is being removed."),
      mode (p.getState(), pid::hMode, "Soft: adaptive, level-independent threshold (transparent).\nHard: fixed threshold, reacts to dynamics like a multiband compressor."),
      phase (p.getState(), pid::hPhase, "Standard: minimum-phase, moderate latency. Linear Phase: no phase shift. Zero Latency: filter bank, 0 samples."),
      quality (p.getState(), pid::hQuality, "Analysis resolution (FFT size). Higher = finer frequency detail, more latency."),
      stereo (p.getState(), pid::hStereo, "Process Left/Right or Mid/Side."),
      focus (p.getState(), pid::hFocus, "Process both channels, or only Left/Mid or Right/Side."),
      depth (p.getState(), pid::hDepth, "Depth", "Overall amount of resonance suppression."),
      detail (p.getState(), pid::hDetail, "Detail", "Selectivity + sharpness: higher = only narrow, surgical resonances."),
      attack (p.getState(), pid::hAttack, "Attack", "How fast suppression engages."),
      release (p.getState(), pid::hRelease, "Release", "How fast suppression lets go."),
      maxCut (p.getState(), pid::hMaxCut, "Max Cut", "Caps the reduction at any single frequency."),
      threshold (p.getState(), pid::hThreshold, "Thresh", "Hard mode: fixed detection threshold."),
      mix (p.getState(), pid::hMix, "Mix", "Dry/wet of the resonance stage (latency compensated)."),
      detailTilt (p.getState(), pid::hDetailTilt, "Det Tilt", "Tilt Detail across frequency (+ = more detail in the highs)."),
      attackTilt (p.getState(), pid::hAttackTilt, "Att Tilt", "Tilt Attack across frequency (+ = faster highs, slower lows)."),
      releaseTilt (p.getState(), pid::hReleaseTilt, "Rel Tilt", "Tilt Release across frequency (+ = faster highs, slower lows)."),
      transAmt (p.getState(), pid::hTransAmt, "Trans", "How much suppression is eased on transients."),
      lowCut (p.getState(), pid::hLowCut, "Low", "Lowest frequency processed."),
      highCut (p.getState(), pid::hHighCut, "High", "Highest frequency processed."),
      link (p.getState(), pid::hLink, "Link", "Stereo detection link.")
{
    for (Component* c : std::initializer_list<Component*> { &onBtn, &transient, &sidechain, &delta, &mode, &phase, &quality, &stereo, &focus,
                                                           &depth, &detail, &attack, &release, &maxCut, &threshold, &mix,
                                                           &detailTilt, &attackTilt, &releaseTilt, &transAmt, &lowCut, &highCut, &link })
        addAndMakeVisible (c);

    for (auto* k : { &depth, &detail, &attack, &release, &maxCut, &threshold, &mix, &detailTilt, &attackTilt, &releaseTilt,
                     &transAmt, &lowCut, &highCut, &link })
        k->setAccent (colours::resonance);
}

void HushPanel::refresh()
{
    const auto& G = proc.getParams().g();
    const bool on = ParamCache::on (G.hOn);
    for (Component* c : std::initializer_list<Component*> { &transient, &sidechain, &delta, &mode, &phase, &quality, &stereo, &focus,
                                                           &depth, &detail, &attack, &release, &maxCut, &mix, &detailTilt,
                                                           &attackTilt, &releaseTilt, &lowCut, &highCut, &link })
        c->setAlpha (on ? 1.0f : 0.45f);
    threshold.setEnabled (ParamCache::v (G.hMode) >= 0.5f);
    transAmt.setEnabled (ParamCache::on (G.hTransient));
    sidechain.setEnabled (proc.hasSidechain() || ParamCache::on (G.hSidechain));
}

void HushPanel::paint (Graphics& g)
{
    sectionBackground (g, getLocalBounds().toFloat(), {});
}

void HushPanel::resized()
{
    auto r = getLocalBounds().reduced (10, 8);
    auto left = r.removeFromLeft (150);
    onBtn.setBounds (left.removeFromTop (26)); left.removeFromTop (6);
    const int ch = (left.getHeight() - 30 - 4 * 4) / 5;
    for (auto* c : { &mode, &phase, &quality, &stereo, &focus })
    {
        c->setBounds (left.removeFromTop (ch).reduced (0, 1));
        left.removeFromTop (4);
    }
    auto tg = left.removeFromBottom (24);
    const int tw = (tg.getWidth() - 8) / 3;
    transient.setBounds (tg.removeFromLeft (tw + 10)); tg.removeFromLeft (4);
    sidechain.setBounds (tg.removeFromLeft (tw - 5)); tg.removeFromLeft (4);
    delta.setBounds (tg);

    r.removeFromLeft (10);
    auto row1 = r.removeFromTop (r.getHeight() / 2);
    auto row2 = r;
    const int k1 = row1.getWidth() / 7;
    for (auto* k : { &depth, &detail, &attack, &release, &maxCut, &threshold, &mix })
        k->setBounds (row1.removeFromLeft (k1));
    const int k2 = row2.getWidth() / 7;
    for (auto* k : { &detailTilt, &attackTilt, &releaseTilt, &transAmt, &lowCut, &highCut, &link })
        k->setBounds (row2.removeFromLeft (k2));
}

//==============================================================================
AutoEqPanel::AutoEqPanel (PrismProcessor& p)
    : proc (p),
      onBtn (p.getState(), pid::aOn, "AUTO EQ", "Adaptive Auto EQ: continuously learns the track's long-term tonal balance and "
                                                 "steers a smooth correction curve toward the chosen target, live."),
      profile (p.getState(), pid::aProfile, "Target tonal balance. 'Match Sidechain' matches the sidechain input's tone in real time."),
      amount (p.getState(), pid::aAmount, "Amount", "How strongly the correction is applied."),
      speed (p.getState(), pid::aSpeed, "Speed", "Learning time: shorter follows changes faster, longer is steadier."),
      maxDb (p.getState(), pid::aMax, "Max", "Maximum boost/cut the Auto EQ may apply at any frequency.")
{
    for (Component* c : std::initializer_list<Component*> { &onBtn, &profile, &amount, &speed, &maxDb })
        addAndMakeVisible (c);
    for (auto* k : { &amount, &speed, &maxDb })
        k->setAccent (colours::sidechain);
}

void AutoEqPanel::refresh()
{
    const auto& G = proc.getParams().g();
    const bool on = ParamCache::on (G.aOn);
    for (Component* c : std::initializer_list<Component*> { &profile, &amount, &speed, &maxDb })
        c->setAlpha (on ? 1.0f : 0.45f);

    String t;
    if (! on) t = "Off";
    else if ((int) ParamCache::v (G.aProfile) == kAutoMatchProfile && ! proc.hasSidechain()) t = "Connect a sidechain to match its tone";
    else t = "Learning live - correction shown as the blue curve";
    if (t != status) { status = t; repaint(); }
}

void AutoEqPanel::paint (Graphics& g)
{
    sectionBackground (g, getLocalBounds().toFloat(), {});
    g.setColour (colours::dim);
    g.setFont (font (12.0f));
    g.drawText (status, getLocalBounds().reduced (14, 10).removeFromBottom (16), Justification::left);
}

void AutoEqPanel::resized()
{
    auto r = getLocalBounds().reduced (10, 8);
    r.removeFromBottom (18);
    auto left = r.removeFromLeft (180);
    onBtn.setBounds (left.removeFromTop (26)); left.removeFromTop (10);
    profile.setBounds (left.removeFromTop (26));
    r.removeFromLeft (16);
    const int kw = jmin (110, r.getWidth() / 3);
    for (auto* k : { &amount, &speed, &maxDb })
        k->setBounds (r.removeFromLeft (kw));
}

//==============================================================================
CompPanel::CompPanel (PrismProcessor& p)
    : proc (p),
      onBtn (p.getState(), pid::cOn, "COMPRESSOR", "Stereo-linked, zero-latency compressor after the EQ and resonance stages."),
      autoBtn (p.getState(), pid::cAuto, "Auto", "Auto: threshold follows the programme level, release adapts to the material, "
                                                 "make-up gain is automatic. Ratio and Mix stay under your control."),
      thresh (p.getState(), pid::cThresh, "Thresh", "Level where compression starts (manual mode)."),
      ratio (p.getState(), pid::cRatio, "Ratio", "Compression ratio."),
      attack (p.getState(), pid::cAttack, "Attack", "How fast gain reduction engages (manual mode)."),
      release (p.getState(), pid::cRelease, "Release", "How fast gain reduction recovers (manual mode)."),
      knee (p.getState(), pid::cKnee, "Knee", "Softness of the threshold."),
      makeup (p.getState(), pid::cMakeup, "Makeup", "Make-up gain (added to automatic make-up in Auto mode)."),
      mix (p.getState(), pid::cMix, "Mix", "Parallel compression: blend of dry and compressed signal.")
{
    for (Component* c : std::initializer_list<Component*> { &onBtn, &autoBtn, &thresh, &ratio, &attack, &release, &knee, &makeup, &mix })
        addAndMakeVisible (c);
}

void CompPanel::refresh()
{
    const auto& G = proc.getParams().g();
    const bool on = ParamCache::on (G.cOn), isAuto = ParamCache::on (G.cAuto);
    for (Component* c : std::initializer_list<Component*> { &autoBtn, &ratio, &knee, &makeup, &mix })
        c->setAlpha (on ? 1.0f : 0.45f);
    for (auto* k : { &thresh, &attack, &release })
    {
        k->setEnabled (! isAuto);
        k->setAlpha (on && ! isAuto ? 1.0f : 0.45f);
    }
    const float gr = on ? proc.compGainReductionDb() : 0.0f;
    if (std::abs (gr - shownGr) > 0.05f) { shownGr = gr; repaint (meterArea); }
}

void CompPanel::paint (Graphics& g)
{
    sectionBackground (g, getLocalBounds().toFloat(), {});
    auto m = meterArea.toFloat();
    g.setColour (colours::bg);
    g.fillRoundedRectangle (m, 3.0f);
    const float frac = jlimit (0.0f, 1.0f, shownGr / 24.0f);
    g.setColour (colours::reduction);
    g.fillRoundedRectangle (m.withHeight (m.getHeight() * frac), 3.0f);
    g.setColour (colours::dim);
    g.setFont (font (11.0f));
    g.drawText ("GR", meterArea.withY (meterArea.getBottom() + 2).withHeight (14), Justification::centred);
    g.setColour (colours::text);
    g.drawText (String (-shownGr, 1), meterArea.withY (meterArea.getY() - 16).withHeight (14).expanded (10, 0), Justification::centred);
}

void CompPanel::resized()
{
    auto r = getLocalBounds().reduced (10, 8);
    auto left = r.removeFromLeft (150);
    onBtn.setBounds (left.removeFromTop (26)); left.removeFromTop (8);
    autoBtn.setBounds (left.removeFromTop (26));
    meterArea = r.removeFromRight (18).reduced (0, 20);
    r.removeFromRight (10);
    const int kw = r.getWidth() / 7;
    for (auto* k : { &thresh, &ratio, &attack, &release, &knee, &makeup, &mix })
        k->setBounds (r.removeFromLeft (kw).withSizeKeepingCentre (kw, jmin (r.getHeight(), 110)));
}

//==============================================================================
OutputPanel::OutputPanel (PrismProcessor& p)
    : proc (p),
      gainScale (p.getState(), pid::gainScale, "Scale", "Gain Scale: scales every band's gain (and dynamic range)."),
      lookahead (p.getState(), pid::lookahead, "Look", "Dynamics lookahead (adds latency)."),
      outGain (p.getState(), pid::outGain, "Output", "Output gain."),
      pan (p.getState(), pid::outPan, "Pan", "Output balance."),
      autoGain (p.getState(), pid::autoGain, "Auto Gain", "Loudness-compensates the EQ curve so you hear tone, not level."),
      phase (p.getState(), pid::phaseInv, "Phase", "Invert polarity."),
      bypass (p.getState(), pid::bypass, "Bypass", "Latency-compensated global bypass.")
{
    for (Component* c : std::initializer_list<Component*> { &gainScale, &lookahead, &outGain, &pan, &autoGain, &phase, &bypass })
        addAndMakeVisible (c);
}

void OutputPanel::refresh()
{
    const double sr = proc.currentSampleRate();
    const int lat = proc.getLatencySamples();
    const String t = "Latency " + String (lat) + " smp / " + String (1000.0 * lat / sr, 1) + " ms";
    if (t != latencyText) { latencyText = t; repaint(); }
}

void OutputPanel::paint (Graphics& g)
{
    sectionBackground (g, getLocalBounds().toFloat(), "OUTPUT");
    g.setColour (colours::dim);
    g.setFont (font (11.5f));
    g.drawText (latencyText, getLocalBounds().reduced (12, 8).removeFromBottom (14), Justification::left);
}

void OutputPanel::resized()
{
    auto r = getLocalBounds().reduced (10, 8);
    r.removeFromTop (20);
    r.removeFromBottom (18);
    auto buttons = r.removeFromBottom (26);
    r.removeFromBottom (6);
    const int kw = r.getWidth() / 4;
    outGain.setBounds (r.removeFromLeft (kw));
    pan.setBounds (r.removeFromLeft (kw));
    gainScale.setBounds (r.removeFromLeft (kw));
    lookahead.setBounds (r);
    const int bw = (buttons.getWidth() - 8) / 3;
    autoGain.setBounds (buttons.removeFromLeft (bw + 12)); buttons.removeFromLeft (4);
    phase.setBounds (buttons.removeFromLeft (bw - 6)); buttons.removeFromLeft (4);
    bypass.setBounds (buttons);
}

} // namespace dg::ui
