#pragma once
#include "PluginProcessor.h"

class Look73 : public juce::LookAndFeel_V4
{
public:
    Look73();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float start, float end, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;
};

class Editor73 : public juce::AudioProcessorEditor
{
public:
    explicit Editor73 (Processor73&);
    ~Editor73() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };
    void setupKnob (Knob&, const juce::String& paramId, const juce::String& name, juce::Colour cap);
    void place (Knob&, juce::Rectangle<int>);

    Processor73& proc;
    Look73 look;
    Knob gain, hpf, lfFreq, lfDb, midFreq, midDb, hfDb, iron, out;
    juce::ToggleButton eqIn { "EQ IN" }, phase { "PHASE" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> eqAtt, phAtt;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Editor73)
};
