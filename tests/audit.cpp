// Detailed audit: things the basic tests don't cover.
//  DC at the output, recovery after a NaN/Inf input, clicks when EQ/iron/switches are
//  automated, host bypass timing, aliasing, silence/denormals, sample-rate consistency.
#include "../Source/PluginProcessor.h"
#include <cstdio>
#include <complex>
#include <random>
#include <chrono>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; printf("  FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)
using Buf = juce::AudioBuffer<float>;
static constexpr double PI = juce::MathConstants<double>::pi;

static std::unique_ptr<Processor73> make (double sr, int block)
{
    std::unique_ptr<Processor73> p (dynamic_cast<Processor73*> (createPluginFilter()));
    p->setRateAndBufferSizeDetails (sr, block);
    p->prepareToPlay (sr, block);
    return p;
}
static void setP (Processor73& p, const char* id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}
static Buf sine (double sr, double f, float amp, double secs)
{
    Buf b (2, (int) (sr * secs));
    for (int i = 0; i < b.getNumSamples(); ++i)
        for (int c = 0; c < 2; ++c) b.setSample (c, i, (float) (amp * std::sin (2 * PI * f * i / sr)));
    return b;
}
// process in blocks; optional per-block callback (for automation)
static Buf run (Processor73& p, const Buf& in, int block, std::function<void (int)> perBlock = {}, bool bypass = false)
{
    Buf out (in);
    juce::MidiBuffer m;
    for (int pos = 0, k = 0; pos < in.getNumSamples(); pos += block, ++k)
    {
        int n = juce::jmin (block, in.getNumSamples() - pos);
        if (perBlock) perBlock (k);
        Buf b (out.getArrayOfWritePointers(), 2, pos, n);
        if (bypass) p.processBlockBypassed (b, m); else p.processBlock (b, m);
    }
    return out;
}
// Click detector: energy above 'hp' Hz after removing the test tone's harmonics,
// in dB relative to the tone. Uses a steep 4th-order highpass on the output.
static double clickDb (const Buf& y, double sr, double tone, int from, int to = -1)
{
    if (to < 0) to = y.getNumSamples();
    // high-pass well above the tone and its first harmonics
    juce::dsp::IIR::Filter<float> h1, h2;
    auto c = juce::dsp::IIR::Coefficients<float>::makeHighPass (sr, (float) (tone * 6), 0.54f);
    auto c2 = juce::dsp::IIR::Coefficients<float>::makeHighPass (sr, (float) (tone * 6), 1.31f);
    h1.coefficients = c; h2.coefficients = c2;
    double pk = 0, rms = 0;
    for (int i = 0; i < y.getNumSamples(); ++i)
    {
        float v = h2.processSample (h1.processSample (y.getSample (0, i)));
        if (i >= from && i < to) pk = std::max (pk, (double) std::abs (v));
        rms += (double) y.getSample (0, i) * y.getSample (0, i);
    }
    rms = std::sqrt (rms / y.getNumSamples()) * std::sqrt (2.0);
    return 20 * std::log10 (pk / rms + 1e-20);
}
static double toneAmp (const Buf& y, int ch, int from, int len, double f, double sr)
{
    std::complex<double> a = 0;
    for (int i = 0; i < len; ++i) a += (double) y.getSample (ch, from + i) * std::polar (1.0, -2 * PI * f * i / sr);
    return 2 * std::abs (a) / len;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = 48000;

    // 1) DC at the output: a transformer cannot pass DC
    printf ("[1] DC offset at the output\n");
    for (auto [f, a, g, iron] : { std::tuple { 40.0, 0.7f, 0.f, 200.f }, { 40.0, 0.7f, 0.f, 100.f }, { 100.0, 0.25f, 20.f, 200.f }, { 1000.0, 0.7f, 0.f, 100.f } })
    {
        auto p = make (sr, 512);
        setP (*p, "gain", g); setP (*p, "iron", iron);
        auto y = run (*p, sine (sr, f, a, 4.0), 512);
        double dc = 0; int n0 = (int) (sr * 2), n = (int) (sr * 2);
        for (int i = n0; i < n0 + n; ++i) dc += y.getSample (0, i);
        dc /= n;
        double fund = toneAmp (y, 0, n0, n, f, sr);
        double rel = 20 * std::log10 (std::abs (dc) / fund + 1e-20);
        printf ("  %5.0f Hz in %.2f FS, gain %+3.0f, iron %3.0f%%: DC %.2e FS (%.0f dB re tone)\n", f, a, g, iron, dc, rel);
        CHECK (rel < -80, "DC offset at output");
    }

    // 2) one bad input block (NaN/Inf from a broken upstream plug-in): must recover
    printf ("[2] recovery after NaN/Inf input\n");
    for (float bad : { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity() })
    {
        auto p = make (sr, 512);
        auto in = sine (sr, 1000, 0.1f, 2.0);
        for (int i = 4800; i < 4810; ++i) in.setSample (0, i, bad);
        auto y = run (*p, in, 512);
        bool ok = true; for (int i = (int) sr; i < y.getNumSamples(); ++i) ok &= std::isfinite (y.getSample (0, i));
        bool other = true; for (int i = 0; i < y.getNumSamples(); ++i) other &= std::isfinite (y.getSample (1, i));
        printf ("  %s burst: output finite 1 s later: %s, other channel clean: %s\n", std::isnan (bad) ? "NaN" : "Inf", ok ? "yes" : "NO", other ? "yes" : "NO");
        CHECK (ok, "stuck at NaN/Inf after a bad input block");
    }

    // 3) clicks when parameters change during playback (200 Hz tone, change at 0.5 s).
    //    HF burst around the change vs the steady HF content before/after (distortion), in dB.
    printf ("[3] clicks on parameter changes (burst above the steady-state HF content)\n");
    {
        struct Case { const char* name; const char* id; float from, to; } cases[] = {
            { "midDb -18 -> +18 (360 Hz)", "midDb", -18, 18 }, { "lfDb -16 -> +16 (110 Hz)", "lfDb", -16, 16 },
            { "hfDb -16 -> +16", "hfDb", -16, 16 }, { "iron 0 -> 200 %", "iron", 0, 200 },
            { "eqIn on -> off (mid +18)", "eqIn", 1, 0 }, { "hpf off -> 300 Hz", "hpf", 0, 4 },
            { "midFreq 360 -> 7200 (+18)", "midFreq", 1, 6 }, { "lfFreq 35 -> 220 (lf +16)", "lfFreq", 1, 4 },
            { "gain 0 -> +5", "gain", 0, 5 }, { "phase", "phase", 0, 1 }, { "out 0 -> -20", "out", 0, -20 },
            { "bypass on", "bypass", 0, 1 }, { "bypass off", "bypass", 1, 0 } };
        const int at = 47 * 512;
        for (auto& cs : cases)
        {
            auto p = make (sr, 512);
            std::string id (cs.id);
            setP (*p, "midFreq", 1); setP (*p, "midDb", id == "midDb" ? 0.f : 18.f);
            setP (*p, "lfFreq", 3); setP (*p, "lfDb", 16);
            setP (*p, cs.id, cs.from);
            auto y = run (*p, sine (sr, 200, 0.05f, 1.5), 512, [&] (int k) { if (k == 47) setP (*p, cs.id, cs.to); });
            double steady = std::max (clickDb (y, sr, 200, (int) (sr * 0.3), at - 64), clickDb (y, sr, 200, at + (int) (sr * 0.2), y.getNumSamples()));
            double burst = clickDb (y, sr, 200, at - 64, at + (int) (sr * 0.1));
            double d = burst - steady;
            printf ("  %-30s burst %6.1f dB, steady %6.1f dB -> %+5.1f dB%s\n", cs.name, burst, steady, d, d > 6 ? "   <-- click" : "");
            CHECK (d < 6 || id == "gain", "click on %s", cs.name);
        }
    }

    // 4) slow EQ automation (zipper noise): mid gain swept over 1 s, big host blocks
    printf ("[4] zipper noise during slow EQ sweeps\n");
    for (int blk : { 64, 512, 4096 })
    {
        auto p = make (sr, blk);
        setP (*p, "midFreq", 2);
        int nb = (int) (sr * 2) / blk;
        auto y = run (*p, sine (sr, 200, 0.1f, 2.0), blk, [&] (int k) { setP (*p, "midDb", -18.f + 36.f * (float) k / (float) nb); });
        auto r = make (sr, blk); setP (*r, "midFreq", 2); setP (*r, "midDb", 0);
        double base = clickDb (run (*r, sine (sr, 200, 0.1f, 2.0), blk), sr, 200, (int) (sr * 0.3));
        double d = clickDb (y, sr, 200, (int) (sr * 0.3));
        printf ("  block %4d: %6.1f dB (static %6.1f)\n", blk, d, base);
        CHECK (d < base + 6, "zipper noise with block %d", blk);
    }

    // 5) host bypass (VST3/AU bypass button) must keep the reported latency
    printf ("[5] host bypass timing\n");
    {
        auto p = make (sr, 512);
        int L = p->getLatencySamples();
        Buf imp (2, 4096); imp.clear(); imp.setSample (0, 1000, 1.f); imp.setSample (1, 1000, 1.f);
        auto y = run (*p, imp, 512, {}, true);
        int pk = 0; for (int i = 0; i < 4096; ++i) if (std::abs (y.getSample (0, i)) > std::abs (y.getSample (0, pk))) pk = i;
        printf ("  reported latency %d, bypassed impulse delay %d\n", L, pk - 1000);
        CHECK (pk - 1000 == L, "bypass does not keep the latency (timing shift when bypass is toggled)");
        printf ("  plug-in provides its own bypass parameter: %s\n", p->getBypassParameter() ? "yes" : "no (host wrapper adds one)");
    }

    // 6) aliasing: hot high tones at 44.1 kHz, look for non-harmonic content
    printf ("[6] aliasing (strongest non-harmonic tone re fundamental)\n");
    for (auto [f, a, g] : { std::tuple { 7000.0, 0.9f, 0.f }, { 11025.0 * 0.95, 0.5f, 10.f }, { 15000.0, 0.9f, 5.f } })
    {
        const double fs = 44100;
        auto p = make (fs, 512); setP (*p, "gain", g); setP (*p, "out", -g);
        auto y = run (*p, sine (fs, f, a, 2.0), 512);
        // spectrum with Blackman-Harris window
        int N = 32768, o = (int) fs;
        std::vector<std::complex<double>> X (N);
        for (int i = 0; i < N; ++i) {
            double w = 0.35875 - 0.48829 * std::cos (2 * PI * i / N) + 0.14128 * std::cos (4 * PI * i / N) - 0.01168 * std::cos (6 * PI * i / N);
            X[i] = y.getSample (0, o + i) * w; }
        juce::dsp::FFT fft (15); std::vector<std::complex<float>> in (N), out (N);
        for (int i = 0; i < N; ++i) in[i] = (std::complex<float>) X[i];
        fft.perform (in.data(), out.data(), false);
        double fund = 0, worst = 0, worstF = 0;
        for (int k = 1; k < N / 2; ++k) {
            double fk = k * fs / N, m = std::abs (out[k]);
            bool harm = false;
            for (int h = 1; h * f < fs / 2; ++h) harm |= std::abs (fk - h * f) < 8 * fs / N;
            if (std::abs (fk - f) < 8 * fs / N) fund = std::max (fund, m);
            else if (! harm && fk > 20 && m > worst) { worst = m; worstF = fk; }
        }
        double rel = 20 * std::log10 (worst / fund);
        printf ("  %7.0f Hz %.1f FS gain %+3.0f: worst alias %6.1f dB at %.0f Hz\n", f, a, g, rel, worstF);
        CHECK (rel < -60, "aliasing above -60 dB");
    }

    // 7) silence in -> silence out, and CPU stays flat on silence (denormals)
    printf ("[7] silence and denormals\n");
    {
        auto p = make (sr, 512); setP (*p, "lfFreq", 1); setP (*p, "lfDb", 16); setP (*p, "gain", 40);
        auto loud = run (*p, sine (sr, 1000, 0.5f, 1.0), 512);
        Buf z (2, (int) sr * 20); z.clear();
        auto t0 = std::chrono::steady_clock::now();
        auto y = run (*p, z, 512);
        auto t1 = std::chrono::steady_clock::now();
        double pk = 0; for (int i = (int) sr * 10; i < y.getNumSamples(); ++i) pk = std::max (pk, (double) std::abs (y.getSample (0, i)));
        double secs = std::chrono::duration<double> (t1 - t0).count();
        printf ("  peak after 10 s of silence %.2e (%.0f dBFS), CPU on silence %.2f%% of one core\n", pk, 20 * std::log10 (pk + 1e-30), 100 * secs / 20);
        CHECK (pk < 1e-6, "output does not decay to silence");
    }

    // 8) same settings, different sample rates: response should match
    printf ("[8] sample-rate consistency (gain 0, mid 3.2k +12, hf +10, lf 60 +8, hpf 50)\n");
    {
        const double fr[] = { 30, 60, 100, 1000, 3200, 8000, 12000, 16000, 19000 };
        std::vector<double> ref;
        for (double fs : { 96000.0, 44100.0, 48000.0, 192000.0 })
        {
            auto p = make (fs, 512);
            setP (*p, "midFreq", 4); setP (*p, "midDb", 12); setP (*p, "hfDb", 10); setP (*p, "lfFreq", 2); setP (*p, "lfDb", 8); setP (*p, "hpf", 1);
            Buf in (2, (int) fs * 2); in.clear();
            for (double f : fr) for (int i = 0; i < in.getNumSamples(); ++i) for (int c = 0; c < 2; ++c)
                in.setSample (c, i, in.getSample (c, i) + (float) (0.01 * std::sin (2 * PI * f * i / fs + f)));
            auto y = run (*p, in, 512);
            int L = p->getLatencySamples();
            printf ("  %6.0f:", fs);
            double worst = 0;
            for (size_t k = 0; k < std::size (fr); ++k) {
                double db = 20 * std::log10 (toneAmp (y, 0, (int) fs + L, (int) fs / 2, fr[k], fs) / 0.01);
                printf (" %6.2f", db);
                if (fs == 96000.0) ref.push_back (db); else worst = std::max (worst, std::abs (db - ref[k]));
            }
            if (fs != 96000.0) printf ("   max diff vs 96k %.2f dB", worst);
            printf ("\n");
            if (fs != 96000.0) CHECK (worst < 0.5, "response depends on sample rate");
        }
        printf ("          (tones: 30 60 100 1k 3.2k 8k 12k 16k 19k Hz)\n");
    }

    printf (failures ? "\n%d FAILURE(S)\n" : "\nALL AUDIT CHECKS PASSED\n", failures);
    return failures ? 1 : 0;
}
