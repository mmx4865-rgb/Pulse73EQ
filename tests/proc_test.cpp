// Plugin-level tests: latency vs. reported latency, block-size independence
// (realtime vs. bounce), NaN safety, state save/restore. All sample rates and layouts.
#include "../Source/PluginProcessor.h"
#include <random>
#include <cstdio>
#include <complex>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; printf("  FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static std::unique_ptr<juce::AudioProcessor> make (double sr, int block, int in, int out)
{
    std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
    juce::AudioProcessor::BusesLayout l;
    l.inputBuses.add (in == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
    l.outputBuses.add (out == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
    CHECK (p->setBusesLayout (l), "layout %d->%d rejected", in, out);
    p->setRateAndBufferSizeDetails (sr, block);
    p->prepareToPlay (sr, block);
    return p;
}
static void setParam (juce::AudioProcessor& p, const char* id, float v)
{
    auto& ap = dynamic_cast<Processor73&> (p).apvts;
    auto* prm = ap.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}
// run whole signal through the processor using the given block sizes
static juce::AudioBuffer<float> render (juce::AudioProcessor& p, const juce::AudioBuffer<float>& in, int outCh,
                                        std::function<int()> nextBlock)
{
    juce::AudioBuffer<float> out (outCh, in.getNumSamples());
    juce::MidiBuffer midi;
    int pos = 0;
    while (pos < in.getNumSamples())
    {
        int n = juce::jmin (nextBlock(), in.getNumSamples() - pos);
        juce::AudioBuffer<float> b (juce::jmax (outCh, in.getNumChannels()), n);
        b.clear();
        for (int c = 0; c < in.getNumChannels(); ++c) b.copyFrom (c, 0, in, c, pos, n);
        p.processBlock (b, midi);
        for (int c = 0; c < outCh; ++c) out.copyFrom (c, pos, b, c, 0, n);
        pos += n;
    }
    return out;
}
static juce::AudioBuffer<float> testSignal (double sr, int ch, float amp)
{
    juce::AudioBuffer<float> b (ch, (int) (sr * 2));
    std::mt19937 rng (1);
    std::uniform_real_distribution<float> ph (0, 6.283f);
    float phs[8]; for (auto& x : phs) x = ph (rng);
    const double f[] = { 97, 233, 557, 1013, 2111, 3907, 7001, 9973 };
    for (int c = 0; c < ch; ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            double v = 0; for (int k = 0; k < 8; ++k) v += std::sin (2 * juce::MathConstants<double>::pi * f[k] * i / sr + phs[k] + c);
            b.setSample (c, i, (float) (amp * v / 8));
        }
    return b;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
        for (auto [in, out] : { std::pair { 2, 2 }, { 1, 1 }, { 1, 2 } })
        {
            printf ("sr %6.0f  %d->%d\n", sr, in, out);
            auto sig = testSignal (sr, in, 0.1f);

            // 1) latency: output must line up with input delayed by reported latency
            auto p = make (sr, 512, in, out);
            int L = p->getLatencySamples();
            auto y = render (*p, sig, out, [] { return 512; });
            int best = -1; double bestC = -1;
            int start = (int) sr, len = (int) (sr / 2);
            for (int lag = 0; lag < 200; ++lag)
            {
                double c = 0; for (int i = 0; i < len; ++i) c += sig.getSample (0, start + i) * y.getSample (0, start + i + lag);
                if (c > bestC) { bestC = c; best = lag; }
            }
            // flat settings: every test tone must keep its level within +-0.5 dB
            // (transformer models add a little LF phase shift, so a sample null is not expected)
            auto tone = [&] (const juce::AudioBuffer<float>& x, int off, double f) {
                std::complex<double> acc = 0;
                for (int i = 0; i < len; ++i) acc += (double) x.getSample (0, start + off + i) * std::polar (1.0, -2 * juce::MathConstants<double>::pi * f * i / sr);
                return std::abs (acc); };
            double worst = 0;
            for (double f : { 97.0, 233.0, 557.0, 1013.0, 2111.0, 3907.0, 7001.0, 9973.0 })
                worst = std::max (worst, std::abs (20 * std::log10 (tone (y, L, f) / tone (sig, 0, f))));
            printf ("  reported latency %d, measured %d, worst tone level change %.2f dB\n", L, best, worst);
            CHECK (best == L, "latency mismatch");
            CHECK (worst < 0.5, "flat setting not flat");
            if (out == 2) {
                double d = 0; for (int i = 0; i < y.getNumSamples(); ++i) d = std::max (d, (double) std::abs (y.getSample (1, i) - (in == 1 ? y.getSample (0, i) : y.getSample (1, i))));
                CHECK (d == 0, "mono->stereo channels differ");
            }

            // 2) realtime (random block sizes, incl. larger than announced) vs bounce (fixed blocks)
            auto settings = [] (juce::AudioProcessor& q) {
                setParam (q, "gain", 25); setParam (q, "hpf", 2); setParam (q, "lfFreq", 2); setParam (q, "lfDb", 8);
                setParam (q, "midFreq", 4); setParam (q, "midDb", 6); setParam (q, "hfDb", 5); setParam (q, "iron", 150); };
            auto hot = testSignal (sr, in, 0.6f);
            auto a = make (sr, 512, in, out); settings (*a);
            auto b = make (sr, 512, in, out); settings (*b);
            auto ya = render (*a, hot, out, [] { return 512; });
            std::mt19937 rng (7); std::uniform_int_distribution<int> bs (1, 2048);
            auto yb = render (*b, hot, out, [&] { return bs (rng); });
            double md = 0; for (int c = 0; c < out; ++c) for (int i = 0; i < ya.getNumSamples(); ++i) md = std::max (md, (double) std::abs (ya.getSample (c, i) - yb.getSample (c, i)));
            printf ("  realtime vs bounce max diff %.2e\n", md);
            CHECK (md < 1e-5, "block-size dependent output");

            // 3) NaN / Inf safety with extreme settings and a +6 dBFS signal
            auto e = make (sr, 256, in, out);
            setParam (*e, "gain", 40); setParam (*e, "lfFreq", 1); setParam (*e, "lfDb", 16); setParam (*e, "midFreq", 6);
            setParam (*e, "midDb", 18); setParam (*e, "hfDb", 16); setParam (*e, "iron", 200); setParam (*e, "out", 12);
            auto ye = render (*e, testSignal (sr, in, 2.0f), out, [] { return 256; });
            bool finite = true; float pk = 0;
            for (int c = 0; c < out; ++c) for (int i = 0; i < ye.getNumSamples(); ++i) { float v = ye.getSample (c, i); finite &= std::isfinite (v); pk = std::max (pk, std::abs (v)); }
            printf ("  extreme settings: finite %d, peak %.2f\n", finite, pk);
            CHECK (finite, "NaN/Inf output");
        }

    // 5) transport: knob moved while stopped -> playback/render starts at the new value (no glide);
    //    knob moved while playing -> still glides (no click); reset() also snaps
    {
        struct FakeHead : juce::AudioPlayHead {
            bool playing = false; juce::int64 pos = 0;
            juce::Optional<PositionInfo> getPosition() const override {
                PositionInfo i; i.setIsPlaying (playing); i.setTimeInSamples (pos); return i; }
        } head;
        auto p = make (48000, 512, 2, 2);
        p->setPlayHead (&head);
        auto tone = testSignal (48000, 2, 0.05f);
        juce::MidiBuffer midi;
        auto block = [&] (int start) {
            juce::AudioBuffer<float> b (2, 512);
            for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, tone, c, start, 512);
            p->processBlock (b, midi);
            if (head.playing) head.pos += 512;
            return b; };
        auto rms = [] (const juce::AudioBuffer<float>& b) { return b.getRMSLevel (0, 0, b.getNumSamples()); };
        for (int i = 0; i < 20; ++i) block (i * 512);           // stopped, gain 0 dB
        setParam (*p, "gain", 20);                               // turned while stopped
        for (int i = 0; i < 3; ++i) block (i * 512);            // still stopped
        head.playing = true; head.pos = 0;                       // play / render from start
        auto first = block (24000);
        float steady = 0; for (int i = 1; i < 40; ++i) steady = rms (block (24000 + i * 512));
        double startDb = 20 * std::log10 (rms (first) / steady);
        printf ("transport start after a stopped knob change: first block %.2f dB vs steady\n", startDb);
        CHECK (std::abs (startDb) < 0.5, "playback start glides from the old gain");

        setParam (*p, "gain", 0);                                // turned while playing
        auto during = block (24000 + 40 * 512);
        double duringDb = 20 * std::log10 (rms (during) / steady);
        printf ("knob moved during playback: first block %.2f dB vs old level (glides, no jump)\n", duringDb);
        CHECK (duringDb > -15, "change during playback jumped instead of gliding");

        head.playing = false;
        setParam (*p, "gain", 20);
        p->reset();
        head.playing = false;
        for (int i = 0; i < 1; ++i) {}
        auto afterReset = block (24000);
        double resetDb = 20 * std::log10 (rms (afterReset) / steady);
        printf ("after reset(): first block %.2f dB vs +20 dB steady\n", resetDb);
        CHECK (std::abs (resetDb) < 1.5, "reset() did not snap to the knob value");
    }

    // 4) state save / restore
    {
        auto a = make (48000, 512, 2, 2);
        setParam (*a, "gain", 15); setParam (*a, "midFreq", 3); setParam (*a, "midDb", -4.5f); setParam (*a, "phase", 1); setParam (*a, "iron", 37);
        juce::MemoryBlock mb; a->getStateInformation (mb);
        auto b = make (48000, 512, 2, 2);
        b->setStateInformation (mb.getData(), (int) mb.getSize());
        auto& pa = dynamic_cast<Processor73&> (*a).apvts; auto& pb = dynamic_cast<Processor73&> (*b).apvts;
        for (auto id : { "gain", "midFreq", "midDb", "phase", "iron" })
            CHECK (pa.getRawParameterValue (id)->load() == pb.getRawParameterValue (id)->load(), "state mismatch %s", id);
        printf ("state save/restore checked\n");
    }
    printf (failures ? "\n%d FAILURE(S)\n" : "\nALL TESTS PASSED\n", failures);
    return failures ? 1 : 0;
}
