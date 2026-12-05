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
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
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
    // mono->mono, stereo->stereo, mono->stereo
    auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    if (out != mono && out != stereo) return false;
    if (in != mono && in != stereo) return false;
    return in == out || (in == mono && out == stereo);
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
    // linear-phase FIR half-band filters + integer latency so the host's
    // plugin-delay compensation lines this track up exactly with the others
    oversampler = std::make_unique<juce::dsp::Oversampling<float>> (2, osFactorLog2,
                      juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
    maxBlock = (size_t) juce::jmax (1, samplesPerBlock);
    oversampler->initProcessing (maxBlock);
    oversampler->reset();
    for (auto& c : chans) { c.prepare (sampleRate * (1 << osFactorLog2)); c.setParams (readParams(), true); }
    snapNext = true;
    wasPlaying = false;
    expectedPos = -1;
    const int L = juce::roundToInt (oversampler->getLatencyInSamples());
    setLatencySamples (L);
    dryDelay.setSize (2, juce::jmax (1, L));
    dryDelay.clear();
    dryBuf.setSize (2, (int) maxBlock);
    dryPos = 0;
    bypassMix = apvts.getRawParameterValue ("bypass")->load() > 0.5f ? 1.f : 0.f;
    bypassStep = (float) (1.0 / (0.015 * sampleRate));
}

juce::AudioProcessorParameter* Processor73::getBypassParameter() const { return apvts.getParameter ("bypass"); }

void Processor73::reset()
{
    // host stopped processing (JUCE calls this from VST3 setProcessing(false)): clear the
    // filter/transformer memory and start the next block at the current knob values
    if (oversampler) oversampler->reset();
    for (auto& c : chans) c.reset();
    dryDelay.clear();
    snapNext = true;
}

void Processor73::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) { process (buffer, false); }
void Processor73::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) { process (buffer, true); }

void Processor73::process (juce::AudioBuffer<float>& buffer, bool forceBypass)
{
    juce::ScopedNoDenormals noDenormals;
    const int numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels();
    const int nCh = juce::jmin (numIn, numOut, buffer.getNumChannels(), 2);
    for (int c = nCh; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, buffer.getNumSamples());
    if (nCh == 0 || buffer.getNumSamples() == 0) return;

    // Knob moves glide (20 ms) during playback so they never click. But when playback or a
    // render starts, or the play position jumps, the plug-in must start at the knob values
    // already set, not glide to them from whatever was there before (renders would otherwise
    // depend on the order the knobs were moved in while stopped).
    bool snap = snapNext.exchange (false);
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            const bool playing = pos->getIsPlaying();
            const auto t = pos->getTimeInSamples();
            if (playing && (! wasPlaying || (t.hasValue() && expectedPos >= 0 && *t != expectedPos)))
                snap = true;
            wasPlaying = playing;
            expectedPos = (playing && t.hasValue()) ? *t + buffer.getNumSamples() : -1;
        }

    auto p = readParams();
    for (int c = 0; c < nCh; ++c) chans[(size_t) c].setParams (p, snap);
    const float bypassTarget = (forceBypass || apvts.getRawParameterValue ("bypass")->load() > 0.5f) ? 1.f : 0.f;
    if (snap) bypassMix = bypassTarget;

    // non-finite input (a broken plug-in before us) is treated as silence
    for (int c = 0; c < nCh; ++c)
    {
        auto* d = buffer.getWritePointer (c);
        for (int i = 0; i < buffer.getNumSamples(); ++i) if (! std::isfinite (d[i])) d[i] = 0;
    }
    // bypass: a latency-delayed copy of the input is kept all the time, so (un)bypass
    // is a click-free crossfade with no shift in time
    const int L = dryDelay.getNumSamples();
    float mixEnd = bypassMix;
    juce::dsp::AudioBlock<float> whole (buffer.getArrayOfWritePointers(), (size_t) nCh, (size_t) buffer.getNumSamples());
    // hosts may send blocks larger than announced: process in chunks
    for (size_t start = 0; start < whole.getNumSamples(); start += maxBlock)
    {
        const int n = (int) juce::jmin (maxBlock, whole.getNumSamples() - start);
        auto block = whole.getSubBlock (start, (size_t) n);
        for (int c = 0; c < nCh; ++c)
        {
            auto* d = block.getChannelPointer ((size_t) c);
            auto* line = dryDelay.getWritePointer (c);
            auto* o = dryBuf.getWritePointer (c);
            int pos = dryPos;
            for (int i = 0; i < n; ++i)
            {
                o[i] = line[pos];
                line[pos] = d[i];
                if (++pos == L) pos = 0;
            }
        }
        dryPos = (dryPos + n) % L;

        auto os = oversampler->processSamplesUp (block);
        for (size_t c = 0; c < os.getNumChannels(); ++c)
        {
            auto* d = os.getChannelPointer (c);
            auto& dsp = chans[c];
            for (size_t i = 0; i < os.getNumSamples(); ++i)
                d[i] = (float) dsp.process (d[i]);
        }
        oversampler->processSamplesDown (block);

        if (bypassMix > 0 || bypassTarget > 0)
            for (int c = 0; c < nCh; ++c)
            {
                auto* d = block.getChannelPointer ((size_t) c);
                auto* o = dryBuf.getReadPointer (c);
                float m = bypassMix;
                for (int i = 0; i < n; ++i)
                {
                    m += juce::jlimit (-bypassStep, bypassStep, bypassTarget - m);
                    d[i] += (o[i] - d[i]) * m;
                }
                mixEnd = m;
            }
        bypassMix = mixEnd;
    }

    // mono in -> stereo out: duplicate the processed channel
    if (numIn == 1 && numOut == 2 && buffer.getNumChannels() >= 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());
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
