#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;

APVTS::ParameterLayout Processor73::createLayout()
{
    using namespace juce;
    APVTS::ParameterLayout l;
    auto db = [] (float v, int) { return String (v, 1) + " dB"; };
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "gain", 1 }, "Gain",
           NormalisableRange<float> (-20.f, 40.f, 5.f), 0.f, AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0 ? "+" : "") + String ((int) v) + " dB"; })));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "hpf", 1 }, "High Pass", StringArray { "Off", "50 Hz", "80 Hz", "160 Hz", "300 Hz" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "lfFreq", 1 }, "Low Freq", StringArray { "Off", "35 Hz", "60 Hz", "110 Hz", "220 Hz" }, 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "lfDb", 1 }, "Low Gain", NormalisableRange<float> (-16.f, 16.f, 0.1f), 0.f, AudioParameterFloatAttributes().withStringFromValueFunction (db)));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "midFreq", 1 }, "Mid Freq", StringArray { "Off", "360 Hz", "700 Hz", "1.6 kHz", "3.2 kHz", "4.8 kHz", "7.2 kHz" }, 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "midDb", 1 }, "Mid Gain", NormalisableRange<float> (-18.f, 18.f, 0.1f), 0.f, AudioParameterFloatAttributes().withStringFromValueFunction (db)));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "hfDb", 1 }, "High 12k", NormalisableRange<float> (-16.f, 16.f, 0.1f), 0.f, AudioParameterFloatAttributes().withStringFromValueFunction (db)));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "eqIn", 1 }, "EQ In", true));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "phase", 1 }, "Phase", false));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "iron", 1 }, "Iron", NormalisableRange<float> (0.f, 200.f, 1.f), 100.f, AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String ((int) v) + " %"; })));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "out", 1 }, "Output", NormalisableRange<float> (-30.f, 12.f, 0.1f), 0.f, AudioParameterFloatAttributes().withStringFromValueFunction (db)));
    return l;
}

Processor73::Processor73()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

bool Processor73::isBusesLayoutSupported (const BusesLayout& l) const
{
    auto out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return out == l.getMainInputChannelSet();
}

s73::Params Processor73::readParams() const
{
    auto v = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    s73::Params p;
    p.gainDb = v ("gain");    p.outDb = v ("out");
    p.hpf = (int) v ("hpf");  p.lfFreq = (int) v ("lfFreq"); p.lfDb = v ("lfDb");
    p.midFreq = (int) v ("midFreq"); p.midDb = v ("midDb"); p.hfDb = v ("hfDb");
    p.eqIn = v ("eqIn") > 0.5f; p.phase = v ("phase") > 0.5f; p.iron = v ("iron") / 100.0;
    return p;
}

void Processor73::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    oversampler = std::make_unique<juce::dsp::Oversampling<float>> (2, osFactorLog2,
                      juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    oversampler->initProcessing ((size_t) samplesPerBlock);
    for (auto& c : chans) { c.prepare (sampleRate * (1 << osFactorLog2)); c.setParams (readParams(), true); }
    setLatencySamples (juce::roundToInt (oversampler->getLatencyInSamples()));
}

void Processor73::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int nCh = juce::jmin (buffer.getNumChannels(), 2);
    for (int c = nCh; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, buffer.getNumSamples());

    auto p = readParams();
    for (int c = 0; c < nCh; ++c) chans[(size_t) c].setParams (p);

    juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), (size_t) nCh, (size_t) buffer.getNumSamples());
    auto os = oversampler->processSamplesUp (block);
    for (size_t c = 0; c < os.getNumChannels(); ++c)
    {
        auto* d = os.getChannelPointer (c);
        auto& dsp = chans[c];
        for (size_t i = 0; i < os.getNumSamples(); ++i)
            d[i] = (float) dsp.process (d[i]);
    }
    oversampler->processSamplesDown (block);
}

void Processor73::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void Processor73::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* Processor73::createEditor() { return new Editor73 (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Processor73(); }
