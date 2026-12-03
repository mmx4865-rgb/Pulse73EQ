// 73 Style Preamp - DSP core (no JUCE dependency so it can be tested offline).
// Signal flow follows the 1073 channel (EH10023):
//   input transformer -> pre amp (gain) -> HPF -> LF/HF shelves -> presence
//   -> class-A output amp (fixed gain, 2nd-harmonic-dominant, asymmetric clip)
//   -> output transformer.
// Levels are handled in volts: a full-scale sine (peak 1.0) = +18 dBu.
// Amp nonlinearity is fitted to an ngspice simulation of the BA283 board.
// Transformer core saturation is an ESTIMATE (no published data).
#pragma once
#include <cmath>
#include <algorithm>

namespace s73 {

constexpr double kPi = 3.14159265358979323846;
constexpr double kVoltsPerFS = 0.775 * 1.4142135623730951 * 7.943282347242815; // +18 dBu peak

struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void reset() { z1 = z2 = 0; }
    void setIdentity() { b0 = 1; b1 = b2 = a1 = a2 = 0; }
    inline double process(double x) {
        double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void norm(double B0, double B1, double B2, double A0, double A1, double A2) {
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }
    // RBJ audio-EQ-cookbook designs
    void highpass2(double fs, double f, double q) {
        double w = 2 * kPi * f / fs, c = std::cos(w), al = std::sin(w) / (2 * q);
        norm((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void highpass1(double fs, double f) {
        double k = std::tan(kPi * f / fs);
        norm(1, -1, 0, 1 + k, k - 1, 0);
    }
    void peak(double fs, double f, double q, double db) {
        double A = std::pow(10.0, db / 40), w = 2 * kPi * f / fs, c = std::cos(w), al = std::sin(w) / (2 * q);
        norm(1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void shelf(double fs, double f, double q, double db, bool high) {
        double A = std::pow(10.0, db / 40), w = 2 * kPi * f / fs, c = std::cos(w), s = std::sin(w);
        double al = s / (2 * q), sq = 2 * std::sqrt(A) * al;
        if (high)
            norm(A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq),
                 (A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq);
        else
            norm(A * ((A + 1) - (A - 1) * c + sq), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sq),
                 (A + 1) + (A - 1) * c + sq, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sq);
    }
};

// Flux-based transformer: phi = integral of v; core nonlinearity injects
// error proportional to phi^2 (DC-biased gapped core -> H2) and phi^3 (H3).
// Distortion therefore rises with level and falls ~1/f^2..1/f^3 with frequency.
struct Transformer {
    Biquad dcBlock, hfPeak;
    double phi = 0, leak = 0, dt = 0, c2 = 0, c3 = 0, k = 0;
    bool useHf = false;
    void prepare(double fs, double lfCorner, double hfPeakHz, double hfPeakDb) {
        dt = 1.0 / fs;
        leak = std::exp(-2 * kPi * 2.0 / fs);   // 2 Hz integrator leak
        dcBlock.highpass1(fs, lfCorner);
        useHf = hfPeakDb != 0 && hfPeakHz < 0.45 * fs;
        if (useHf) hfPeak.peak(fs, hfPeakHz, 0.9, hfPeakDb); else hfPeak.setIdentity();
        reset();
    }
    void reset() { phi = 0; dcBlock.reset(); hfPeak.reset(); }
    // c2, c3 : coefficients in V per (V*s)^n ; k bounds the growth for huge flux
    void setCore(double C2, double C3, double K) { c2 = C2; c3 = C3; k = K; }
    inline double process(double v) {
        v = dcBlock.process(v);
        phi = phi * leak + v * dt;
        double p2 = phi * phi;
        double soft = 1.0 / (1.0 + k * p2);
        double y = v - (c2 * p2 + c3 * p2 * phi) * soft;
        return hfPeak.process(y);
    }
};

// Class-A amp: polynomial fitted to SPICE (H2 ~ -81 dB, H3 ~ -100 dB @ +22 dBu)
// followed by an asymmetric smooth clip (2N3055 collector bottoming out).
struct ClassAAmp {
    Biquad dcBlock;
    double k2 = 1.25e-5, k3 = 2.15e-7, negLim = 18.6, posLim = 20.9, knee = 0.6;
    void prepare(double fs) { dcBlock.highpass1(fs, 3.0); dcBlock.reset(); }
    void reset() { dcBlock.reset(); }
    static inline double clip(double x, double lim, double knee) {
        // linear until (lim-knee), then smooth tanh knee to lim
        double t = lim - knee;
        if (x <= t) return x;
        return t + knee * std::tanh((x - t) / knee);
    }
    inline double process(double v) {
        double y = v + k2 * v * v + k3 * v * v * v;
        y = y >= 0 ? clip(y, posLim, knee) : -clip(-y, negLim, knee);
        return dcBlock.process(y);
    }
};

struct Params {
    double gainDb = 0;      // -20 .. +40 in 5 dB steps
    double outDb = 0;       // output trim
    int hpf = 0;            // 0 off, 1..4 = 50, 80, 160, 300 Hz
    int lfFreq = 0;         // 0 off, 1..4 = 35, 60, 110, 220 Hz
    double lfDb = 0;        // +-16
    double hfDb = 0;        // +-16 @ 12 kHz
    int midFreq = 0;        // 0 off, 1..6 = 360, 700, 1600, 3200, 4800, 7200 Hz
    double midDb = 0;       // +-18
    bool eqIn = true;
    bool phase = false;
    double iron = 1.0;      // transformer saturation amount (0..2)
};

class Preamp73 {
public:
    void prepare(double sampleRate) {
        fs = sampleRate;
        smooth = 1.0 - std::exp(-1.0 / (0.02 * fs));   // 20 ms gain smoothing
        inXf.prepare(fs, 3.0, 52000.0, 1.5);   // estimated T1 HF resonance
        outXf.prepare(fs, 4.0, 0.0, 0.0);
        amp.prepare(fs);
        lastP = Params(); lastP.hpf = -1;       // force coefficient update
        setParams(cur, true);
        reset();
    }
    void reset() {
        inXf.reset(); outXf.reset(); amp.reset();
        for (auto* b : { &hpA, &hpB, &lf, &hf, &mid }) b->reset();
    }
    void setParams(const Params& p, bool force = false) {
        cur = p;
        gainTarget = std::pow(10.0, p.gainDb / 20);
        outTarget = std::pow(10.0, p.outDb / 20) * (p.phase ? -1 : 1);
        if (force) { gainLin = gainTarget; outLin = outTarget; }
        // input transformer: light (mic/line transformer, high inductance)
        inXf.setCore(0.08 * p.iron, 0.6 * p.iron, 400.0);
        // output transformer: gapped LO1166-type, carries 68 mA DC
        // tuned so 40 Hz @ +20 dBu gives roughly H2 -66 dB, H3 -60 dB at iron = 1
        outXf.setCore(2.4 * p.iron, 420.0 * p.iron, 60.0);
        if (force || p.hpf != lastP.hpf) {
            static const double f[] = { 0, 50, 80, 160, 300 };
            if (p.hpf > 0) { hpA.highpass1(fs, f[p.hpf]); hpB.highpass2(fs, f[p.hpf], 1.0); }
            else { hpA.setIdentity(); hpB.setIdentity(); }
        }
        if (force || p.lfFreq != lastP.lfFreq || p.lfDb != lastP.lfDb) {
            static const double f[] = { 0, 35, 60, 110, 220 };
            if (p.lfFreq > 0 && p.lfDb != 0) lf.shelf(fs, f[p.lfFreq], 1.0, p.lfDb, false); else lf.setIdentity();
        }
        if (force || p.hfDb != lastP.hfDb) {
            if (p.hfDb != 0) hf.shelf(fs, 12000.0, 0.707, p.hfDb, true); else hf.setIdentity();
        }
        if (force || p.midFreq != lastP.midFreq || p.midDb != lastP.midDb) {
            static const double f[] = { 0, 360, 700, 1600, 3200, 4800, 7200 };
            if (p.midFreq > 0 && p.midDb != 0) {
                double q = 0.65 + 0.02 * std::abs(p.midDb);   // gets a little narrower at large boost/cut
                mid.peak(fs, f[p.midFreq], q, p.midDb);
            } else mid.setIdentity();
        }
        lastP = p;
    }
    // x: sample in full-scale units. Returns full-scale units.
    inline double process(double x) {
        gainLin += (gainTarget - gainLin) * smooth;
        outLin += (outTarget - outLin) * smooth;
        double v = x * kVoltsPerFS;
        v = inXf.process(v);
        v *= gainLin;
        if (cur.eqIn) v = mid.process(hf.process(lf.process(hpB.process(hpA.process(v)))));
        v = amp.process(v);
        v = outXf.process(v);
        return v / kVoltsPerFS * outLin;
    }
private:
    double fs = 48000, gainLin = 1, outLin = 1, gainTarget = 1, outTarget = 1, smooth = 0.001;
    Params cur, lastP;
    Transformer inXf, outXf;
    ClassAAmp amp;
    Biquad hpA, hpB, lf, hf, mid;
};

} // namespace s73
