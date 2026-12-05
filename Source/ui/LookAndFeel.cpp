// Prism EQ — Dead Gold Plugins
#include "LookAndFeel.h"

namespace dg::ui
{
using namespace juce;

Colour colours::band (int index)
{
    static const Colour palette[] = {
        Colour (0xffd8b25a), Colour (0xffe8795e), Colour (0xff4fc1b0), Colour (0xff9b8cf2),
        Colour (0xff9fd25b), Colour (0xff5aa9e6), Colour (0xffe56fa5), Colour (0xfff0a040),
    };
    return palette[(size_t) (index % 8)];
}

Font font (float height, bool bold)
{
    return Font (FontOptions (height, bold ? Font::bold : Font::plain));
}

DeadGoldLookAndFeel::DeadGoldLookAndFeel()
{
    setColour (ResizableWindow::backgroundColourId, colours::bg);
    setColour (Slider::rotarySliderFillColourId, colours::gold);
    setColour (Slider::rotarySliderOutlineColourId, colours::line);
    setColour (Slider::thumbColourId, colours::goldHi);
    setColour (ComboBox::backgroundColourId, colours::panelHi);
    setColour (ComboBox::textColourId, colours::text);
    setColour (ComboBox::outlineColourId, colours::line);
    setColour (ComboBox::arrowColourId, colours::gold);
    setColour (PopupMenu::backgroundColourId, colours::panel);
    setColour (PopupMenu::textColourId, colours::text);
    setColour (PopupMenu::highlightedBackgroundColourId, colours::goldDim);
    setColour (PopupMenu::highlightedTextColourId, colours::text);
    setColour (TextButton::buttonColourId, colours::panelHi);
    setColour (TextButton::buttonOnColourId, colours::gold);
    setColour (TextButton::textColourOffId, colours::text);
    setColour (TextButton::textColourOnId, colours::bg);
    setColour (Label::textColourId, colours::text);
    setColour (TextEditor::backgroundColourId, colours::panelHi);
    setColour (TextEditor::textColourId, colours::text);
    setColour (TextEditor::outlineColourId, colours::line);
    setColour (TextEditor::focusedOutlineColourId, colours::gold);
    setColour (TooltipWindow::backgroundColourId, colours::panelHi);
    setColour (TooltipWindow::textColourId, colours::text);
    setColour (AlertWindow::backgroundColourId, colours::panel);
    setColour (AlertWindow::textColourId, colours::text);
}

void DeadGoldLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float start, float end, Slider& s)
{
    const auto bounds = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
    const float r = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float angle = start + pos * (end - start);
    const float track = jmax (2.0f, r * 0.12f);

    // track
    Path bg;
    bg.addCentredArc (c.x, c.y, r - track, r - track, 0.0f, start, end, true);
    g.setColour (colours::line);
    g.strokePath (bg, PathStrokeType (track, PathStrokeType::curved, PathStrokeType::rounded));

    // value arc (bipolar parameters fill from the centre)
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float from = bipolar ? start + (float) s.valueToProportionOfLength (0.0) * (end - start) : start;
    Path arc;
    arc.addCentredArc (c.x, c.y, r - track, r - track, 0.0f, jmin (from, angle), jmax (from, angle), true);
    g.setColour (s.findColour (Slider::rotarySliderFillColourId).withAlpha (s.isEnabled() ? 1.0f : 0.35f));
    g.strokePath (arc, PathStrokeType (track, PathStrokeType::curved, PathStrokeType::rounded));

    // body
    const float br = r - track * 2.2f;
    g.setGradientFill (ColourGradient (colours::panelHi.brighter (0.15f), c.x, c.y - br, colours::bg, c.x, c.y + br, false));
    g.fillEllipse (c.x - br, c.y - br, br * 2, br * 2);
    g.setColour (Colours::black.withAlpha (0.6f));
    g.drawEllipse (c.x - br, c.y - br, br * 2, br * 2, 1.0f);

    // pointer
    Path p;
    p.addRoundedRectangle (-1.25f, -br * 0.92f, 2.5f, br * 0.45f, 1.2f);
    g.setColour (colours::goldHi);
    g.fillPath (p, AffineTransform::rotation (angle).translated (c.x, c.y));
}

void DeadGoldLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    auto base = on ? b.findColour (TextButton::buttonOnColourId) : colours::panelHi;
    if (over) base = base.brighter (0.08f);
    if (down) base = base.darker (0.15f);
    g.setColour (base);
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    g.setColour (on ? base.brighter (0.2f) : colours::line);
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);
}

void DeadGoldLookAndFeel::drawButtonText (Graphics& g, TextButton& b, bool, bool)
{
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.setColour (b.getToggleState() ? colours::bg : (b.isEnabled() ? colours::text : colours::dim));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (6, 0), Justification::centred, 1);
}

void DeadGoldLookAndFeel::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box)
{
    auto r = Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (box.isMouseOver (true) ? colours::panelHi.brighter (0.06f) : colours::panelHi);
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (colours::line);
    g.drawRoundedRectangle (r, 5.0f, 1.0f);

    Path arrow;
    const float ax = (float) w - 13.0f, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
    g.setColour (colours::gold);
    g.fillPath (arrow);
}

void DeadGoldLookAndFeel::positionComboBoxText (ComboBox& box, Label& label)
{
    label.setBounds (6, 0, box.getWidth() - 24, box.getHeight());
    label.setFont (getComboBoxFont (box));
}

void DeadGoldLookAndFeel::drawTooltip (Graphics& g, const String& text, int w, int h)
{
    g.setColour (colours::panelHi);
    g.fillRoundedRectangle (0, 0, (float) w, (float) h, 5.0f);
    g.setColour (colours::goldDim);
    g.drawRoundedRectangle (0.5f, 0.5f, (float) w - 1, (float) h - 1, 5.0f, 1.0f);
    g.setColour (colours::text);
    g.setFont (font (13.0f));
    g.drawFittedText (text, Rectangle<int> (w, h).reduced (8, 4), Justification::centredLeft, 12, 1.0f);
}

Rectangle<int> DeadGoldLookAndFeel::getTooltipBounds (const String& text, Point<int> pos, Rectangle<int> parent)
{
    const auto f = font (13.0f);
    int lines = 0, widest = 0;
    for (auto& para : StringArray::fromLines (text))
    {
        const int pw = GlyphArrangement::getStringWidthInt (f, para);
        widest = jmax (widest, pw);
        lines += 1 + pw / 300;
    }
    const int w = jmin (320, 18 + widest);
    const int h = 12 + jmax (1, lines) * 17;
    return Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 18,
                           pos.y > parent.getCentreY() ? pos.y - (h + 12) : pos.y + 18, w, h).constrainedWithin (parent);
}

//==============================================================================
Knob::Knob (AudioProcessorValueTreeState& s, const String& paramId, const String& n, const String& tip) : name (n)
{
    slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    slider.setVelocityModeParameters (0.4, 1, 0.02, false, ModifierKeys::shiftModifier);
    slider.setTooltip (tip);
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (slider);
    rebind (s, paramId);
}

void Knob::rebind (AudioProcessorValueTreeState& s, const String& paramId)
{
    attachment.reset();
    attachment = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, paramId, slider);
    if (auto* p = s.getParameter (paramId))
        slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    repaint();
}

void Knob::resized()
{
    auto r = getLocalBounds();
    r.removeFromTop (14);
    r.removeFromBottom (14);
    slider.setBounds (r);
}

void Knob::paint (Graphics& g)
{
    g.setColour (colours::dim);
    g.setFont (font (11.5f, true));
    g.drawText (name.toUpperCase(), getLocalBounds().removeFromTop (14), Justification::centred);
    g.setColour (slider.isMouseOverOrDragging() ? colours::goldHi : colours::text);
    g.setFont (font (12.0f));
    g.drawText (slider.getTextFromValue (slider.getValue()), getLocalBounds().removeFromBottom (14), Justification::centred);
}

Toggle::Toggle (AudioProcessorValueTreeState& s, const String& paramId, const String& label, const String& tip)
{
    setButtonText (label);
    setClickingTogglesState (true);
    setTooltip (tip);
    rebind (s, paramId);
}

void Toggle::rebind (AudioProcessorValueTreeState& s, const String& paramId)
{
    attachment.reset();
    attachment = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (s, paramId, *this);
}

Choice::Choice (AudioProcessorValueTreeState& s, const String& paramId, const String& tip)
{
    setTooltip (tip);
    rebind (s, paramId);
}

void Choice::rebind (AudioProcessorValueTreeState& s, const String& paramId)
{
    attachment.reset();
    clear (dontSendNotification);
    if (auto* p = dynamic_cast<AudioParameterChoice*> (s.getParameter (paramId)))
        addItemList (p->choices, 1);
    attachment = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (s, paramId, *this);
}

} // namespace dg::ui
