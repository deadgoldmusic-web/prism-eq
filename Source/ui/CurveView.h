// Prism EQ — Dead Gold Plugins
// The main display: real-time analyzer (pre/post/sidechain), EQ curve with draggable band nodes,
// resonance (Hush) gain-reduction overlay, spectrum grab, piano keyboard and hover read-outs.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "../PluginProcessor.h"
#include "LookAndFeel.h"
#include "InstrumentGuide.h"

namespace dg::ui
{

class CurveView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit CurveView (PrismProcessor&);

    void tick();                                   // called at display rate by the editor

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;

    int getSelectedBand() const noexcept { return selection.isEmpty() ? -1 : selection.getLast(); }
    void selectBand (int band);
    juce::Point<float> nodePosition (int band) const;
    std::function<void (int)> onSelectionChanged;

    void showAnalyzerMenu();
    void showGuideMenu();
    void showAssistMenu();
    void copySelection();
    void paste();

    juce::Rectangle<float> getPlotArea() const noexcept { return plot; }

private:
    struct Spectrum
    {
        std::vector<float> ring, display;
        int writePos = 0;
        bool fresh = false;
    };

    // coordinate mapping
    float xForFreq (double f) const noexcept;
    double freqForX (float x) const noexcept;
    float yForDb (double db) const noexcept;
    double dbForY (float y) const noexcept;
    float yForAnalyzer (float db) const noexcept;

    // parameter helpers (message thread)
    juce::RangedAudioParameter* param (int band, const char* suffix) const;
    float get (int band, const char* suffix) const;
    void set (int band, const char* suffix, float plain);
    void gesture (int band, const char* suffix, bool begin);
    int createBand (BandType, double freq, double gain, double q);
    void deleteBand (int band);
    void notifySelection();

    double curveDb (double f) const;
    int hitNode (juce::Point<float>) const;
    int findPeakNear (float x) const;
    void updateAnalyzer (Spectrum&, AnalyzerFifo&);
    void updateTooltip();
    void showBandMenu (int band);
    juce::var ui (const char* key, juce::var def) const;
    void setUi (const char* key, juce::var v);

    PrismProcessor& proc;
    juce::AudioProcessorValueTreeState& state;

    juce::Rectangle<float> plot, keyboard;
    EqSettings eqs;
    std::array<float, kNumBands> dynDb {};

    Spectrum pre, post, side;
    std::array<std::unique_ptr<juce::dsp::FFT>, 3> ffts;
    std::vector<float> fftBuf, window;
    std::vector<float> hushGr, autoEq;
    bool autoActive = false;
    int hushBins = 0;
    double hushRate = 48000.0;

    // Smart Assist: long-term (several seconds) pre-EQ spectrum it measures, plus its message overlay
    std::vector<float> ltPre;
    int ltFrames = 0;
    juce::StringArray assistNotes;
    double assistNotesUntil = 0.0;
    int assistSourceIndex() const;
    void runAssist (int symptom);   // -1 = full analysis

    juce::Array<int> selection;
    int hoverNode = -1, dragBand = -1;
    juce::Point<float> mousePos { -1, -1 };
    bool lassoActive = false;
    juce::Rectangle<float> lasso;
    struct DragStart { int band; float freq, gain; };
    juce::Array<DragStart> dragStarts;
    juce::Point<float> dragOrigin;
};

} // namespace dg::ui
