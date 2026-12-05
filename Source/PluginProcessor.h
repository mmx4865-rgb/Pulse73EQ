#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "Preamp73.h"

class Processor73 : public juce::AudioProcessor
{
public:
    Processor73();
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorParameter* getBypassParameter() const override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Pulse73EQ"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    s73::Params readParams() const;
    void process (juce::AudioBuffer<float>&, bool forceBypass);
    // bypass: dry signal delayed by the plug-in latency, crossfaded, so toggling
    // bypass neither clicks nor shifts the track in time
    juce::AudioBuffer<float> dryDelay, dryBuf;
    int dryPos = 0;
    float bypassMix = 0;      // 0 = processed, 1 = bypassed
    float bypassStep = 0.001f;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    std::array<s73::Preamp73, 2> chans;
    size_t maxBlock = 512;
    // Gain/output glide only while playing; a new playback or render starts at the set values.
    std::atomic<bool> snapNext { true };
    bool wasPlaying = false;
    juce::int64 expectedPos = -1;
    static constexpr int osFactorLog2 = 2;   // 4x oversampling
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor73)
};
