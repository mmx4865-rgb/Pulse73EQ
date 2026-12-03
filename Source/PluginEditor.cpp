#include "PluginEditor.h"

namespace col
{
    const juce::Colour panel   { 0xff2b2d31 };
    const juce::Colour panelHi { 0xff36393f };
    const juce::Colour text    { 0xffe8e1d0 };
    const juce::Colour accent  { 0xffe0a040 };
    const juce::Colour knob    { 0xff1c1d20 };
}

Look73::Look73()
{
    setColour (juce::Label::textColourId, col::text);
    setColour (juce::Slider::textBoxTextColourId, col::text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
}

void Look73::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                               float start, float end, juce::Slider& s)
{
    auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (6.f);
    auto r = juce::jmin (b.getWidth(), b.getHeight()) / 2.f;
    auto c = b.getCentre();
    auto ang = start + pos * (end - start);
    auto cap = s.findColour (juce::Slider::thumbColourId);

    // tick marks
    g.setColour (col::text.withAlpha (0.35f));
    const int ticks = s.getInterval() > 0 && (s.getMaximum() - s.getMinimum()) / s.getInterval() <= 12
                          ? (int) ((s.getMaximum() - s.getMinimum()) / s.getInterval()) + 1 : 11;
    for (int i = 0; i < ticks; ++i)
    {
        float a = start + (end - start) * (float) i / (float) (ticks - 1);
        juce::Point<float> p1 (c.x + (r + 1.f) * std::sin (a), c.y - (r + 1.f) * std::cos (a));
        juce::Point<float> p2 (c.x + (r - 5.f) * std::sin (a), c.y - (r - 5.f) * std::cos (a));
        g.drawLine ({ p1, p2 }, 1.2f);
    }
    // body
    auto kr = r - 8.f;
    g.setGradientFill (juce::ColourGradient (cap.brighter (0.35f), c.x - kr, c.y - kr, cap.darker (0.6f), c.x + kr, c.y + kr, true));
    g.fillEllipse (c.x - kr, c.y - kr, kr * 2, kr * 2);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawEllipse (c.x - kr, c.y - kr, kr * 2, kr * 2, 1.5f);
    // pointer
    juce::Path ptr;
    ptr.addRoundedRectangle (-1.8f, -kr + 3.f, 3.6f, kr * 0.55f, 1.5f);
    g.setColour (col::text);
    g.fillPath (ptr, juce::AffineTransform::rotation (ang).translated (c));
}

void Look73::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (2.f);
    bool on = b.getToggleState();
    g.setColour (on ? col::accent : col::knob);
    g.fillRoundedRectangle (r, 5.f);
    g.setColour (over ? col::text : col::text.withAlpha (0.5f));
    g.drawRoundedRectangle (r, 5.f, 1.f);
    g.setColour (on ? col::knob : col::text);
    g.setFont (juce::FontOptions (13.f, juce::Font::bold));
    g.drawText (b.getButtonText(), r, juce::Justification::centred);
}

Editor73::Editor73 (Processor73& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&look);
    const juce::Colour red  { 0xffa8322d }, grey { 0xff4a4d55 }, blue { 0xff3d5a80 }, dark { 0xff26282c };
    setupKnob (gain, "gain", "GAIN", red);
    setupKnob (hpf, "hpf", "HIGH PASS", grey);
    setupKnob (lfFreq, "lfFreq", "LOW FREQ", grey);
    setupKnob (lfDb, "lfDb", "LOW", blue);
    setupKnob (midFreq, "midFreq", "MID FREQ", grey);
    setupKnob (midDb, "midDb", "MID", blue);
    setupKnob (hfDb, "hfDb", "HIGH 12k", blue);
    setupKnob (iron, "iron", "IRON", dark);
    setupKnob (out, "out", "OUTPUT", dark);
    for (auto* b : { &eqIn, &phase }) addAndMakeVisible (*b);
    eqAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "eqIn", eqIn);
    phAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "phase", phase);
    setSize (860, 330);
}

Editor73::~Editor73() { setLookAndFeel (nullptr); }

void Editor73::setupKnob (Knob& k, const juce::String& id, const juce::String& name, juce::Colour cap)
{
    k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 90, 18);
    k.slider.setColour (juce::Slider::thumbColourId, cap);
    k.slider.setRotaryParameters (juce::degreesToRadians (225.f), juce::degreesToRadians (495.f), true);
    addAndMakeVisible (k.slider);
    k.label.setText (name, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setFont (juce::FontOptions (12.f, juce::Font::bold));
    addAndMakeVisible (k.label);
    k.att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k.slider);
}

void Editor73::place (Knob& k, juce::Rectangle<int> r)
{
    k.label.setBounds (r.removeFromTop (18));
    k.slider.setBounds (r);
}

void Editor73::paint (juce::Graphics& g)
{
    g.fillAll (col::panel);
    auto r = getLocalBounds();
    auto title = r.removeFromTop (40);
    g.setColour (col::panelHi);
    g.fillRect (title);
    g.setColour (col::accent);
    g.setFont (juce::FontOptions (20.f, juce::Font::bold));
    g.drawText ("73 STYLE PREAMP", title.reduced (16, 0), juce::Justification::centredLeft);
    g.setColour (col::text.withAlpha (0.55f));
    g.setFont (juce::FontOptions (12.f));
    g.drawText ("class-A preamp + inductor-style EQ", title.reduced (16, 0), juce::Justification::centredRight);
    // section dividers
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    for (int x : { 170, 300, 690 })
        g.fillRect (x, 52, 2, getHeight() - 64);
}

void Editor73::resized()
{
    auto r = getLocalBounds().withTrimmedTop (48).reduced (10, 6);
    auto colW = [&] (int w) { return r.removeFromLeft (w); };

    auto gainCol = colW (150);
    place (gain, gainCol.withSizeKeepingCentre (150, 200));
    r.removeFromLeft (20);

    auto c2 = colW (120);
    place (hpf, c2.removeFromTop (130));
    c2.removeFromTop (10);
    eqIn.setBounds (c2.removeFromTop (36).reduced (12, 3));
    phase.setBounds (c2.removeFromTop (36).reduced (12, 3));
    r.removeFromLeft (10);

    for (auto pair : { std::pair<Knob*, Knob*> { &lfFreq, &lfDb }, { &midFreq, &midDb }, { nullptr, &hfDb } })
    {
        auto c = colW (125);
        auto top = c.removeFromTop (c.getHeight() / 2);
        if (pair.first) place (*pair.first, top);
        place (*pair.second, c);
    }
    r.removeFromLeft (20);
    auto c6 = colW (130);
    place (iron, c6.removeFromTop (c6.getHeight() / 2));
    place (out, c6);
}
