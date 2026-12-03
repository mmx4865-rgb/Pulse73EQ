// Offline measurement of the DSP core: THD/harmonics vs level, frequency response.
#include "../Source/Preamp73.h"
#include <cstdio>
#include <vector>
#include <complex>
#include <cstdlib>
#include <cstring>
using namespace s73;

static double goertzel(const std::vector<double>& x, double f, double fs) {
    std::complex<double> acc = 0; double w = 2 * kPi * f / fs;
    for (size_t n = 0; n < x.size(); ++n) acc += x[n] * std::polar(1.0, -w * n);
    return 2 * std::abs(acc) / x.size();
}
// run a sine at dBu (rms) in -> returns harmonic amplitudes (V peak)
static std::vector<double> run(Params p, double f, double dbuIn, double fs, double& outDbu) {
    Preamp73 pre; pre.prepare(fs); pre.setParams(p, true);
    double A = 0.775 * std::sqrt(2.0) * std::pow(10, dbuIn / 20) / kVoltsPerFS;
    int settle = int(fs * 1.0), cycles = std::max(20, int(f * 0.5));
    int N = int(std::round(cycles * fs / f));
    std::vector<double> y; y.reserve(N);
    for (int n = 0; n < settle + N; ++n) {
        double o = pre.process(A * std::sin(2 * kPi * f * n / fs));
        if (n >= settle) y.push_back(o * kVoltsPerFS);
    }
    std::vector<double> h;
    for (int k = 1; k <= 9; ++k) h.push_back(k * f < fs / 2 ? goertzel(y, k * f, fs) : 0);
    outDbu = 20 * std::log10(h[0] / std::sqrt(2.0) / 0.775);
    return h;
}
int main(int argc, char** argv) {
    double fs = 192000;
    Params p; p.gainDb = 0;
    if (argc > 1 && !strcmp(argv[1], "fr")) {
        // frequency response at low level, given settings via env-like args
        if (argc > 2) p.hpf = atoi(argv[2]);
        if (argc > 3) p.lfFreq = atoi(argv[3]);
        if (argc > 4) p.lfDb = atof(argv[4]);
        if (argc > 5) p.midFreq = atoi(argv[5]);
        if (argc > 6) p.midDb = atof(argv[6]);
        if (argc > 7) p.hfDb = atof(argv[7]);
        for (double f : {10., 20., 30., 50., 80., 100., 200., 500., 1000., 2000., 5000., 10000., 15000., 20000., 30000.}) {
            double o; run(p, f, -20, fs, o); printf("%7.0f Hz %+6.2f dB\n", f, o + 20);
        }
        return 0;
    }
    p.iron = argc > 2 ? atof(argv[2]) : 1.0;
    double f = argc > 1 ? atof(argv[1]) : 1000;
    for (double lv = 0; lv <= 26.01; lv += (lv < 18 ? 4 : 0.5)) {
        double o; auto h = run(p, f, lv, fs, o);
        double thd = 0; for (int k = 1; k < 9; ++k) thd += h[k] * h[k];
        thd = std::sqrt(thd) / h[0];
        printf("%5.0fHz out %5.1f dBu THD %8.4f%%  H2 %6.1f H3 %6.1f H4 %6.1f H5 %6.1f\n", f, o, 100 * thd,
               20 * std::log10(h[1] / h[0] + 1e-15), 20 * std::log10(h[2] / h[0] + 1e-15),
               20 * std::log10(h[3] / h[0] + 1e-15), 20 * std::log10(h[4] / h[0] + 1e-15));
    }
}
