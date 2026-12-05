// Pulse73EQ - DSP core (no JUCE dependency so it can be tested offline).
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

// Trapezoidal state-variable filter (A. Simper): same curves as the RBJ designs above,
// but stays clean while its gain is being swept (EQ automation).
struct Svf {
    // g, k and the output mix are ramped sample by sample towards new targets,
    // so gain automation has no stepping (zipper) at all
    double g = 0, k = 2, m0 = 1, m1 = 0, m2 = 0, a1 = 1, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
    double dg = 0, dk = 0, d0 = 0, d1 = 0, d2 = 0;
    int ramp = 0;
    void reset() { ic1 = ic2 = 0; }
    void setIdentity(bool now = true) { set(0, 2, 1, 0, 0, now ? 0 : 16); }
    void peak(double fs, double f, double q, double db, bool now = true) {
        double A = std::pow(10.0, db / 40), kk = 1 / (q * A);
        set(std::tan(kPi * f / fs), kk, 1, kk * (A * A - 1), 0, now ? 0 : 16);
    }
    void shelf(double fs, double f, double q, double db, bool high, bool now = true) {
        double A = std::pow(10.0, db / 40), kk = 1 / q, t = std::tan(kPi * f / fs);
        if (high) set(t * std::sqrt(A), kk, A * A, kk * (1 - A) * A, 1 - A * A, now ? 0 : 16);
        else      set(t / std::sqrt(A), kk, 1, kk * (A - 1), A * A - 1, now ? 0 : 16);
    }
    void set(double G, double K, double M0, double M1, double M2, int n) {
        if (n == 0) { g = G; k = K; m0 = M0; m1 = M1; m2 = M2; ramp = 0; coeffs(); return; }
        dg = (G - g) / n; dk = (K - k) / n; d0 = (M0 - m0) / n; d1 = (M1 - m1) / n; d2 = (M2 - m2) / n; ramp = n;
    }
    void coeffs() { a1 = 1 / (1 + g * (g + k)); a2 = g * a1; a3 = g * a2; }
    inline double process(double v0) {
        if (ramp > 0) { g += dg; k += dk; m0 += d0; m1 += d1; m2 += d2; --ramp; coeffs(); }
        double v3 = v0 - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
        return m0 * v0 + m1 * v1 + m2 * v2;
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

// EQ section (B182 HPF, B205 shelves, B211 presence). Gains glide; the coefficients
// follow every few samples so automation does not zipper even with big host blocks.
struct Eq73 {
    Biquad hpA, hpB;
    Svf lf, hf, mid;
    int hpf = 0, lfFreq = 0, midFreq = 0;
    bool on = true;
    double lfDb = 0, hfDb = 0, midDb = 0;          // values the coefficients were built with
    void reset() { hpA.reset(); hpB.reset(); lf.reset(); hf.reset(); mid.reset(); }
    void setHpf(double fs, int v) {
        static const double f[] = { 0, 50, 80, 160, 300 };
        hpf = v;
        if (v > 0) { hpA.highpass1(fs, f[v]); hpB.highpass2(fs, f[v], 1.0); }
        else { hpA.setIdentity(); hpB.setIdentity(); }
    }
    // fr == 0 (Off) gives a flat band. The bell/shelf at 0 dB is flat too, so a band that
    // is on keeps its real design while its gain glides through 0 dB.
    void setLf(double fs, int fr, double db, bool now = true) {
        static const double f[] = { 0, 35, 60, 110, 220 };
        lfFreq = fr; lfDb = db;
        if (fr > 0) lf.shelf(fs, f[fr], 1.0, db, false, now); else lf.setIdentity(now);
    }
    void setHf(double fs, double db, bool now = true) {
        hfDb = db;
        hf.shelf(fs, 12000.0, 0.707, db, true, now);
    }
    void setMid(double fs, int fr, double db, bool now = true) {
        static const double f[] = { 0, 360, 700, 1600, 3200, 4800, 7200 };
        midFreq = fr; midDb = db;
        if (fr > 0) mid.peak(fs, f[fr], 0.65 + 0.02 * std::abs(db), db, now);   // narrower at big boost/cut
        else mid.setIdentity(now);
    }
    inline double process(double v) {
        if (! on) return v;
        return mid.process(hf.process(lf.process(hpB.process(hpA.process(v)))));
    }
};

class Preamp73 {
public:
    void prepare(double sampleRate) {
        fs = sampleRate;
        // two cascaded 8 ms one-poles: an S-shaped ~20 ms glide (no corner at the start -> no click)
        smooth = 1.0 - std::exp(-1.0 / (0.008 * fs));
        smooth16 = 1.0 - std::exp(-16.0 / (0.008 * fs));
        fadeLen = int(0.015 * fs);                       // 15 ms crossfade for switches
        inXf.prepare(fs, 3.0, 52000.0, 1.5);   // estimated T1 HF resonance
        outXf.prepare(fs, 4.0, 0.0, 0.0);
        outDc.highpass1(fs, 3.0);              // a transformer passes no DC (core term makes some)
        amp.prepare(fs);
        setParams(cur, true);
        reset();
    }
    void reset() {
        inXf.reset(); outXf.reset(); amp.reset(); outDc.reset();
        eq[0].reset(); eq[1].reset();
        fade = 0;
    }
    void setParams(const Params& p, bool force = false) {
        cur = p;
        gainTarget = std::pow(10.0, p.gainDb / 20);
        outTarget = std::pow(10.0, p.outDb / 20) * (p.phase ? -1 : 1);
        // input transformer: light (mic/line transformer, high inductance)
        inXf.setCore(0.08 * p.iron, 0.6 * p.iron, 400.0);
        // output transformer: gapped LO1166-type, carries 68 mA DC
        // tuned so 40 Hz @ +20 dBu gives roughly H2 -66 dB, H3 -60 dB at iron = 1
        outXf.setCore(2.4 * p.iron, 420.0 * p.iron, 60.0);
        lfT = (p.lfFreq > 0) ? p.lfDb : 0; hfT = p.hfDb; midT = (p.midFreq > 0) ? p.midDb : 0;
        if (force) {
            gainLin = gainMid = gainTarget; outLin = outMid = outTarget;
            lfS = lfM = lfT; hfS = hfM = hfT; midS = midM = midT; fade = 0;
            Eq73& e = eq[act];
            e.on = p.eqIn; e.setHpf(fs, p.hpf); e.setLf(fs, p.lfFreq, lfS); e.setHf(fs, hfS); e.setMid(fs, p.midFreq, midS);
            return;
        }
        const Eq73& a = eq[act];
        if (fade == 0 && (a.on != p.eqIn || a.hpf != p.hpf || a.lfFreq != p.lfFreq || a.midFreq != p.midFreq)) {
            // a switch moved: build the new EQ next to the running one (same filter memory)
            // and crossfade, so switching never clicks
            Eq73& b = eq[1 - act];
            b = a;
            b.on = p.eqIn;
            if (b.hpf != p.hpf) b.setHpf(fs, p.hpf);
            if (b.lfFreq != p.lfFreq) b.setLf(fs, p.lfFreq, lfS);
            if (b.midFreq != p.midFreq) b.setMid(fs, p.midFreq, midS);
            fade = fadeLen;
        }
    }
    // x: sample in full-scale units. Returns full-scale units.
    inline double process(double x) {
        if (! std::isfinite(x)) x = 0;   // a broken upstream plug-in must not lock us up
        gainMid += (gainTarget - gainMid) * smooth; gainLin += (gainMid - gainLin) * smooth;
        outMid += (outTarget - outMid) * smooth;    outLin += (outMid - outLin) * smooth;
        if (--ctr <= 0) { ctr = 16; updateEqGains(); }
        double v = x * kVoltsPerFS;
        v = inXf.process(v);
        v *= gainLin;
        if (fade > 0) {
            double g = double(fade) / fadeLen;           // 1 -> 0
            double ya = eq[act].process(v), yb = eq[1 - act].process(v);
            v = yb + (ya - yb) * g * g * (3 - 2 * g);
            if (--fade == 0) { act = 1 - act; }
        } else v = eq[act].process(v);
        v = amp.process(v);
        v = outDc.process(outXf.process(v));
        double y = v / kVoltsPerFS * outLin;
        if (! std::isfinite(y)) { reset(); y = 0; }
        return y;
    }
private:
    void updateEqGains() {
        const double eps = 0.005;
        auto step = [&](double& s, double& m, double t) {
            if (std::abs(t - s) < eps && std::abs(t - m) < eps) { s = m = t; return; }
            m += (t - m) * smooth16; s += (m - s) * smooth16; };
        bool chL = lfS != lfT, chH = hfS != hfT, chM = midS != midT;
        if (! (chL || chH || chM)) return;
        if (chL) step(lfS, lfM, lfT);
        if (chH) step(hfS, hfM, hfT);
        if (chM) step(midS, midM, midT);
        for (int i = 0; i < (fade > 0 ? 2 : 1); ++i) {
            Eq73& e = eq[i == 0 ? act : 1 - act];
            if (chL) e.setLf(fs, e.lfFreq, lfS, false);
            if (chH) e.setHf(fs, hfS, false);
            if (chM) e.setMid(fs, e.midFreq, midS, false);
        }
    }
    double fs = 48000, gainLin = 1, outLin = 1, gainMid = 1, outMid = 1, gainTarget = 1, outTarget = 1, smooth = 0.001, smooth16 = 0.016;
    double lfS = 0, hfS = 0, midS = 0, lfM = 0, hfM = 0, midM = 0, lfT = 0, hfT = 0, midT = 0;
    int act = 0, fade = 0, fadeLen = 1, ctr = 0;
    Params cur;
    Transformer inXf, outXf;
    ClassAAmp amp;
    Biquad outDc;
    Eq73 eq[2];
};

} // namespace s73
