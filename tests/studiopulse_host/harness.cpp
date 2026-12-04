// Loads Pulse73EQ through StudioPulse's own VST3 host (plugins/obs-vst3/vst3-host.cpp, unmodified)
// and drives it the way the OBS filter does: planar float blocks of 1024 frames, processed in
// place; knob moves go through the component handler exactly as the plug-in editor sends them.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/vst/hosting/plugprovider.h"
#include "public.sdk/source/vst/hosting/processdata.h"
#include "public.sdk/source/vst/utility/stringconvert.h"
#define private public // test only: reach the host's component handler (what the editor calls)
#include "vst3-host.hpp"
#undef private
#include "Preamp73.h" // Pulse73EQ DSP core, for reference values

using namespace Steinberg;
using namespace Steinberg::Vst;

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; std::printf("  ** FAIL: "); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)
static const double PI = 3.14159265358979323846;
static std::string PLUG;
static const uint32_t OBS_FRAMES = 1024;

struct Session {
	Vst3Host host;
	double sr;
	int ch;
	std::map<std::string, ParamID> ids;
	bool open(double rate, int channels)
	{
		sr = rate;
		ch = channels;
		std::string err;
		if (!host.load(PLUG, "", rate, channels, err)) {
			std::printf("  load failed: %s\n", err.c_str());
			return false;
		}
		auto c = host.controller();
		for (int32 i = 0; i < c->getParameterCount(); i++) {
			ParameterInfo pi{};
			c->getParameterInfo(i, pi);
			ids[StringConvert::convert(pi.title)] = pi.id;
		}
		return true;
	}
	// like turning a knob in the plug-in window: controller updates itself, then performEdit
	void set(const std::string &title, double normalized)
	{
		auto it = ids.find(title);
		if (it == ids.end()) {
			std::printf("  no parameter '%s'\n", title.c_str());
			++fails;
			return;
		}
		host.controller()->setParamNormalized(it->second, normalized);
		host.handler.beginEdit(it->second);
		host.handler.performEdit(it->second, normalized);
		host.handler.endEdit(it->second);
	}
	// process like the OBS filter: in place, 1024-frame blocks
	std::vector<std::vector<float>> run(const std::vector<std::vector<float>> &in)
	{
		auto out = in;
		const size_t n = in[0].size();
		for (size_t pos = 0; pos < n; pos += OBS_FRAMES) {
			uint32_t f = (uint32_t)std::min<size_t>(OBS_FRAMES, n - pos);
			float *planes[8];
			for (int c = 0; c < ch; c++)
				planes[c] = out[c].data() + pos;
			bool ok = host.process(planes, f, ch);
			if (!ok) {
				++fails;
				std::printf("  process() returned false\n");
				break;
			}
		}
		return out;
	}
};

// normalized values for Pulse73EQ's parameters
static double nGain(double db) { return (db + 20) / 60; }
static double nChoice(int idx, int count) { return (double)idx / (count - 1); }
static double nRange(double v, double lo, double hi) { return (v - lo) / (hi - lo); }

static std::vector<std::vector<float>> sine(double sr, int ch, double f, double dbfs, double secs)
{
	std::vector<std::vector<float>> b(ch, std::vector<float>((size_t)(sr * secs)));
	const double a = std::pow(10, dbfs / 20);
	for (auto &p : b)
		for (size_t i = 0; i < p.size(); i++)
			p[i] = (float)(a * std::sin(2 * PI * f * i / sr));
	return b;
}
static double tone(const std::vector<float> &x, size_t start, size_t len, double f, double sr)
{
	std::complex<double> acc = 0;
	for (size_t i = 0; i < len; i++)
		acc += (double)x[start + i] * std::polar(1.0, -2 * PI * f * (double)i / sr);
	return 2 * std::abs(acc) / len;
}
static double db(double v) { return 20 * std::log10(std::max(v, 1e-12)); }
// THD from an integer number of cycles in the last second
static void thd(const std::vector<float> &y, double f, double sr, double &lvl, double &t, double &h2, double &h3)
{
	size_t len = (size_t)(std::floor(0.5 * f) / f * sr);
	size_t start = y.size() - len;
	double h[10];
	for (int k = 1; k <= 9; k++)
		h[k] = k * f < sr / 2 ? tone(y, start, len, k * f, sr) : 0;
	double s = 0;
	for (int k = 2; k <= 9; k++)
		s += h[k] * h[k];
	lvl = db(h[1] / std::sqrt(2.0)); // dBFS rms of a full-scale sine = -3 dB
	t = 100 * std::sqrt(s) / h[1];
	h2 = db(h[2] / h[1]);
	h3 = db(h[3] / h[1]);
}
// same signal through the DSP core alone (192 kHz, no host, no oversampling filters)
static void coreThd(s73::Params p, double f, double dbfs, double &lvl, double &t)
{
	s73::Preamp73 core;
	const double fs = 192000;
	core.prepare(fs);
	core.setParams(p, true);
	std::vector<float> y((size_t)(fs * 2.0));
	const double a = std::pow(10, dbfs / 20);
	for (size_t i = 0; i < y.size(); i++)
		y[i] = (float)core.process(a * std::sin(2 * PI * f * i / fs));
	double h2, h3;
	thd(y, f, fs, lvl, t, h2, h3);
}

int main(int argc, char **argv)
{
	PLUG = argc > 1 ? argv[1] : "";
	vst3_host_global_init();

	std::printf("\n[1] Scan (VST3_PATH) - what StudioPulse lists in the filter's plug-in menu\n");
	for (auto &e : vst3_scan_plugins())
		std::printf("  found: %s  (module %s)\n", e.name.c_str(), e.module.c_str());

	std::printf("\n[2] Load at 48 kHz stereo (OBS default)\n");
	Session s;
	CHECK(s.open(48000, 2), "load");
	std::printf("  name '%s', reported latency %d samples, %zu parameters\n", s.host.pluginName().c_str(),
		    s.host.latencySamples(), s.ids.size());
	for (auto &[k, v] : s.ids)
		std::printf("    param '%s'\n", k.c_str());

	std::printf("\n[3] Latency and flat response (all knobs at default)\n");
	{
		auto in = sine(48000, 2, 1000, -20, 2.0);
		for (auto &p : in) // add a few more tones
			for (size_t i = 0; i < p.size(); i++)
				p[i] += (float)(0.1 * (std::sin(2 * PI * 97 * i / 48000.0) + std::sin(2 * PI * 7001 * i / 48000.0 + 1)));
		auto out = s.run(in);
		int best = 0;
		double bc = -1;
		for (int lag = 0; lag < 300; lag++) {
			double c = 0;
			for (size_t i = 48000; i < 72000; i++)
				c += in[0][i] * out[0][i + lag];
			if (c > bc) { bc = c; best = lag; }
		}
		std::printf("  measured delay %d samples (%.2f ms), reported %d\n", best, best / 48.0, s.host.latencySamples());
		CHECK(best == s.host.latencySamples(), "latency mismatch");
		for (double f : { 97.0, 1000.0, 7001.0 }) {
			double g = db(tone(out[0], 60000, 24000, f, 48000) / tone(in[0], 60000, 24000, f, 48000));
			std::printf("  %6.0f Hz level change %+.2f dB\n", f, g);
			CHECK(std::abs(g) < 0.5, "not flat");
		}
	}

	std::printf("\n[4] Level sweep, GAIN 0 dB: plug-in in StudioPulse vs. DSP core alone\n");
	std::printf("  %-7s %-9s | %-26s | %-18s\n", "freq", "input", "StudioPulse out / THD / H2 H3", "core out / THD");
	for (double f : { 40.0, 100.0, 1000.0 }) {
		for (double in : { -18.0, -6.0, 0.0, 3.0, 6.0 }) {
			Session t;
			t.open(48000, 2);
			auto y = t.run(sine(48000, 2, f, in, 2.0));
			double lvl, th, h2, h3, cl, ct;
			thd(y[0], f, 48000, lvl, th, h2, h3);
			coreThd(s73::Params(), f, in, cl, ct);
			std::printf("  %5.0fHz %+5.0fdBFS | %+6.1f dBFS %7.3f%% %5.0f %5.0f | %+6.1f dBFS %7.3f%%\n", f, in, lvl, th, h2, h3,
				    cl, ct);
			CHECK(std::abs(lvl - cl) < 0.2, "level differs from core");
			CHECK(std::abs(th - ct) < std::max(0.02, 0.25 * ct), "THD differs from core");
		}
	}

	std::printf("\n[5] GAIN knob (1 kHz, input -18 dBFS)\n");
	for (double g : { -20.0, 0.0, 10.0, 20.0, 25.0, 30.0, 40.0 }) {
		Session t;
		t.open(48000, 2);
		t.set("Gain", nGain(g));
		auto y = t.run(sine(48000, 2, 1000, -18, 2.0));
		double lvl, th, h2, h3;
		thd(y[0], 1000, 48000, lvl, th, h2, h3);
		std::printf("  GAIN %+3.0f dB -> out %+6.1f dBFS, THD %7.3f%%, H2 %5.0f dB, H3 %5.0f dB\n", g, lvl, th, h2, h3);
	}

	std::printf("\n[6] EQ through the host vs. DSP core (HPF 80, LOW 60 Hz +6, MID 3.2k +6, HIGH +6), response rel. input\n");
	{
		s73::Params p;
		p.hpf = 2; p.lfFreq = 2; p.lfDb = 6; p.midFreq = 4; p.midDb = 6; p.hfDb = 6;
		for (double f : { 40.0, 80.0, 200.0, 1000.0, 3200.0, 10000.0, 16000.0 }) {
			Session t;
			t.open(48000, 2);
			t.set("High Pass", nChoice(2, 5));
			t.set("Low Freq", nChoice(2, 5));
			t.set("Low Gain", nRange(6, -16, 16));
			t.set("Mid Freq", nChoice(4, 7));
			t.set("Mid Gain", nRange(6, -18, 18));
			t.set("High 12k", nRange(6, -16, 16));
			auto y = t.run(sine(48000, 2, f, -24, 2.0));
			double lvl, th, h2, h3, cl, ct;
			thd(y[0], f, 48000, lvl, th, h2, h3);
			coreThd(p, f, -24, cl, ct);
			std::printf("  %6.0f Hz: StudioPulse %+6.2f dB, core %+6.2f dB\n", f, lvl + 27, cl + 27);
			CHECK(std::abs(lvl - cl) < 0.3, "EQ differs from core at %g Hz", f);
		}
	}

	std::printf("\n[7] Turning GAIN 0 -> +20 dB during playback (click check)\n");
	{
		Session t;
		t.open(48000, 2);
		auto in = sine(48000, 2, 200, -24, 2.0);
		auto out = in;
		double maxStep = 0, steady = 0;
		for (size_t pos = 0; pos < in[0].size(); pos += OBS_FRAMES) {
			if (pos == 48000 / OBS_FRAMES * OBS_FRAMES)
				t.set("Gain", nGain(20));
			float *planes[2] = { out[0].data() + pos, out[1].data() + pos };
			t.host.process(planes, (uint32_t)std::min<size_t>(OBS_FRAMES, in[0].size() - pos), 2);
		}
		for (size_t i = 1; i < out[0].size(); i++) {
			double d = std::abs(out[0][i] - out[0][i - 1]);
			if (i > 90000) steady = std::max(steady, d);
			else if (i > 47000) maxStep = std::max(maxStep, d);
		}
		std::printf("  largest sample step during the change %.4f, at the new level steady state %.4f\n", maxStep, steady);
		CHECK(maxStep <= steady * 1.05, "jump larger than the signal itself makes (click)");
	}

	std::printf("\n[8] Save / restore state (as StudioPulse stores it with the scene)\n");
	{
		Session a;
		a.open(48000, 2);
		a.set("Gain", nGain(15));
		a.set("Mid Freq", nChoice(3, 7));
		a.set("Mid Gain", nRange(-4.5, -18, 18));
		a.set("Iron", nRange(150, 0, 200));
		a.run(sine(48000, 2, 1000, -20, 0.1)); // let the edits reach the processor
		std::vector<char> comp, ctrl;
		CHECK(a.host.getState(comp, ctrl), "getState");
		Session b;
		b.open(48000, 2);
		CHECK(b.host.setState(comp, ctrl), "setState");
		auto in = sine(48000, 2, 523, -6, 1.0);
		auto ya = a.run(in), yb = b.run(in);
		double md = 0;
		for (size_t i = 24000; i < ya[0].size(); i++)
			md = std::max(md, (double)std::abs(ya[0][i] - yb[0][i]));
		std::printf("  state %zu + %zu bytes; restored plug-in output differs by at most %.2e\n", comp.size(), ctrl.size(), md);
		CHECK(md < 1e-4, "restored state sounds different");
	}

	std::printf("\n[9] Mono source, 44.1 kHz, reload, CPU load\n");
	{
		Session m;
		CHECK(m.open(48000, 1), "mono load");
		auto y = m.run(sine(48000, 1, 1000, -20, 1.0));
		double lvl, th, h2, h3;
		thd(y[0], 1000, 48000, lvl, th, h2, h3);
		std::printf("  mono: out %+.1f dBFS, THD %.4f%%\n", lvl, th);
		CHECK(std::abs(lvl + 23) < 0.3, "mono level");

		Session r;
		CHECK(r.open(44100, 2), "44.1k load");
		auto y2 = r.run(sine(44100, 2, 1000, -20, 1.0));
		thd(y2[0], 1000, 44100, lvl, th, h2, h3);
		std::printf("  44.1 kHz: latency %d, out %+.1f dBFS, THD %.4f%%\n", r.host.latencySamples(), lvl, th);
		r.host.unload();
		CHECK(r.open(48000, 2), "reload");
		std::printf("  unload + reload: ok\n");

		Session c;
		c.open(48000, 2);
		c.set("Gain", nGain(20));
		c.set("Mid Freq", nChoice(4, 7));
		c.set("Mid Gain", nRange(6, -18, 18));
		c.run(sine(48000, 2, 1000, -12, 10.0));
		std::printf("  CPU: plug-in uses %.2f %% of real time (avg), peak %.2f %%\n", 100 * c.host.loadAverage(),
			    100 * c.host.loadPeak());
	}

	std::printf(fails ? "\n%d FAILURE(S)\n" : "\nALL CHECKS PASSED\n", fails);
	return fails ? 1 : 0;
}
