// Prism EQ — Dead Gold Plugins
#pragma once

#include "PluginProcessor.h"
#include "ui/LookAndFeel.h"
#include "ui/CurveView.h"
#include "ui/BandPanel.h"
#include "ui/Panels.h"

namespace dg
{

class PrismEditor : public juce::AudioProcessorEditor
{
public:
    explicit PrismEditor (PrismProcessor&);
    ~PrismEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void frame();
    void placeBandPanel();

    PrismProcessor& proc;
    ui::DeadGoldLookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 700 };

    ui::TopBar topBar;
    ui::CurveView curve;
    ui::BandPanel bandPanel;
    ui::HushPanel hushPanel;
    ui::AutoEqPanel autoEqPanel;
    ui::CompPanel compPanel;
    juce::TextButton tabRes { "Resonance" }, tabAuto { "Auto EQ" }, tabComp { "Compressor" };
    int tab = 0;
    void showTab (int);
    ui::OutputPanel outputPanel;
    std::unique_ptr<juce::VBlankAttachment> vblank;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PrismEditor)
};

} // namespace dg
