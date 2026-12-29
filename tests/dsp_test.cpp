// dsp_test.cpp - what a time-warped reverb must prove, measured on the engine itself (no plugin, no host).
//   dsp_test [group ...]     groups: core pitch decay density tail level stereo shimmer voice tone mod seq robust smooth rates
//                                     exact bent programs cpu demos
// "ok" and "FAIL" lines are checks, "--" lines are measurements for docs/DESIGN.md.
//
// SPDX-License-Identifier: MIT
#include "../src/noct_engine.h"
#include "../src/noct_programs.h"
#include "measure.h"

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <memory>
#include <string>

using namespace noct;

static int fails = 0, checks = 0;
static void check(bool ok, const char* fmt, ...)
{
    ++checks; if (!ok) ++fails;
    std::printf(ok ? "ok   " : "FAIL ");
    va_list a; va_start(a, fmt); std::vprintf(fmt, a); va_end(a); std::printf("\n"); std::fflush(stdout);
}
static const char* kTex[3] = { "Sparse", "Dense", "Diffuse" };
static std::unique_ptr<Engine> E;

struct Set                                                   // one setting of all parameters
{
    float v[kNumParams];
    Set() { for (int i = 0; i < kNumParams; ++i) v[i] = kRange[i].def; }
    Set& operator()(int p, float x) { v[p] = x; return *this; }
};
// all reverb, nothing in the way: no modulation, tone open
static Set wetOnly(int tex, float length, float size = 50)
{
    Set s; s(kTexture, (float)tex)(kLength, length)(kSize, size)(kDry, 0)(kReverb, 50)(kLowCut, 0)(kHighCut, 0)(kDepth, 0)(kShimmer, 0)(kGlide, 0);
    return s;
}
static float sizeFor(float st, int quant = kSmooth) { return quant == kSmooth ? 50.0f - st * 100.0f / 30.0f : 50.0f - st * 100.0f / 24.0f; }

struct Host { double bpm = 120, ppq = 0; bool playing = false; uint32_t restarts = 0, steps = 0; float tapped = 0; };
typedef std::function<void(double, Set&, Host&)> Move;
static Stereo render(Set s, const Stereo& in, float fs, int block = 512, const Move& f = Move(), Host h = Host(), std::vector<float>* st = nullptr)
{
    E->prepare(fs);
    Stereo o = in;
    for (size_t p = 0; p < in.l.size(); p += (size_t)block)
    {
        const int n = (int)std::min((size_t)block, in.l.size() - p);
        if (f) f((double)p / fs, s, h);
        Clock c; c.playing = h.playing; c.bpm = h.bpm; c.ppq = h.ppq + (double)p / fs * h.bpm / 60.0;
        E->process(s.v, h.restarts, h.steps, h.tapped, c, in.l.data() + p, in.r.data() + p, o.l.data() + p, o.r.data() + p, n);
        if (st) st->push_back(E->nowSemitones());
    }
    return o;
}
static Stereo sine(float fs, double sec, double hz, float a, double stop = 1e9)
{
    Stereo s = snd::silence(fs, sec);
    for (size_t i = 0; i < s.l.size(); ++i) { const double t = (double)i / fs; const double e = std::min(1.0, t * 100) * clampf((float)((stop - t) * 100), 0, 1); s.l[i] = s.r[i] = (float)(a * e * std::sin(2 * M_PI * hz * t)); }
    return s;
}

// ---- the way onto the core's clock and back, with nothing in between ---------------------------------------------------------
static std::vector<float> through(const std::vector<float>& x, float fs, float coreHz)
{
    static Kernel k; static Bridge b; b.clear(); std::vector<float> y(x.size()); const float r = coreHz / fs; const int cut = k.pick(std::min(1.0f, 1.0f / r)); float q;
    for (size_t i = 0; i < x.size(); ++i) b.run(k, cut, r, x[i], x[i], y[i], q, [](float l, float rr, float& a, float& c) { a = l; c = rr; });
    return y;
}
static void gCore()
{
    for (float fs : { 44100.0f, 48000.0f, 96000.0f }) for (float st : { -15.0f, 0.0f, 15.0f })
    {
        const float hz = kCoreHz * std::pow(2.0f, st / 12.0f), top = 0.5f * std::min(hz, fs); double flat = 0, alias = -200, three = 0, inband = -200;
        for (double f = 100; f < 0.49 * fs; f *= 1.12)
        {
            std::vector<float> x((size_t)(0.35 * fs)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float)std::sin(2 * M_PI * f * (double)i / fs);
            const std::vector<float> y = through(x, fs, hz); const size_t a = (size_t)(0.1 * fs), b = x.size();
            double sc = 0, ss = 0, s2 = 0, c2 = 0, cs = 0; for (size_t i = a; i < b; ++i) { const double u = std::sin(2 * M_PI * f * (double)i / fs), v = std::cos(2 * M_PI * f * (double)i / fs); ss += u * y[i]; sc += v * y[i]; s2 += u * u; c2 += v * v; cs += u * v; }
            const double det = s2 * c2 - cs * cs, p = (ss * c2 - sc * cs) / det, q = (sc * s2 - ss * cs) / det, amp = std::hypot(p, q), all = snd::rms(y, a, b) * std::sqrt(2.0);
            double re = 0; for (size_t i = a; i < b; ++i) re += std::pow(y[i] - p * std::sin(2 * M_PI * f * (double)i / fs) - q * std::cos(2 * M_PI * f * (double)i / fs), 2); const double rest = std::sqrt(2 * re / (double)(b - a));
            if (f < 0.68 * top) flat = std::max(flat, std::fabs(db(amp)));
            if (amp > 0.7) three = f;
            if (f < 0.80 * top) inband = std::max(inband, db(rest));
            if (f > 1.25 * top) alias = std::max(alias, db(all));
        }
        check(flat < 0.35 && inband < -58 && alias < -58, "%2.0fk host, core %5.0f Hz (%+.0f st): flat within %.2f dB to %.0f Hz, -3 dB at about %.0f Hz; rubbish below that %.0f dB, sound from above the core's band %.0f dB", fs / 1000, hz, st, flat, 0.68 * top, three, inband, alias);
    }
}

// ---- pitch: what rings moves by exactly what is shown -----------------------------------------------------------------------
static void gPitch()
{
    // The same note rings twice: once with the room left alone, once with the knob moved at 2.2 s. The core is one machine at two
    // speeds, so over the same stretch of ITS time the two must hold the same tones, one of them at the shown interval.
    const float fs = 48000; double worst = 0; int n = 0;
    for (int tex = 0; tex < 3; ++tex)
    {
        const double f = 330, t0 = 2.3; const Stereo in = sine(fs, 9.0, f, 0.3f, 1.6); Set s = wetOnly(tex, 96); const Stereo a = render(s, in, fs, 64);
        for (int q = 0; q < 3; ++q) for (float size : { 0.0f, 12.5f, 29.0f, 41.7f, 62.5f, 80.0f, 100.0f })
        {
            s(kQuantize, (float)q); const Stereo o = render(s, in, fs, 64, [&](double t, Set& z, Host&) { z(kSize, t < 2.2 ? 50.0f : size); });
            const float st = semitones(size * 0.01f, q, 0); const double k = std::pow(2.0, st / 12.0), len = std::min(6.0, 6.0 / k), t1 = 2.2 + (t0 - 2.2) / k;
            const double c = centsAt(o.l, (size_t)(t1 * fs), (size_t)((t1 + len) * fs), f * k, fs), c0 = centsAt(a.l, (size_t)(t0 * fs), (size_t)((t0 + len * k) * fs), f, fs);
            worst = std::max(worst, std::fabs(c - c0)); ++n;
            if (std::fabs(c - c0) >= 3) check(false, "%s quantize %d Size %.0f: moved by %+.2f st, %+.1f cents off", kTex[tex], q, size, st, c - c0);
        }
    }
    check(worst < 3.0, "%d moves of a ringing note (3 textures, 3 quantize modes, 7 places): every one within %.1f cents of the shown interval", n, worst);
    // and a note that is still played stays where it is, whatever the size
    double held = 0; for (int tex = 0; tex < 3; ++tex) for (float size : { 0.0f, 30.0f, 75.0f, 100.0f }) { const Stereo o = render(wetOnly(tex, 60, size), sine(fs, 5, 440, 0.3f), fs); held = std::max(held, std::fabs(centsAt(o.l, (size_t)(2 * fs), (size_t)(5 * fs), 440, fs))); }
    check(held < 3.0, "a note that is still being played keeps its pitch at every Size (%.1f cents)", held);
    check(semitones(0, 0, 0) == 15 && semitones(1, 0, 0) == -15 && semitones(0, 1, 0) == 12 && semitones(1, 1, 0) == -12 && semitones(0, 2, 3) == 12 && semitones(1, 2, 3) == -12 && semitones(0.5f, 0, 0) == 0 && semitones(0.5f, 1, 0) == 0 && semitones(0.5f, 2, 5) == 0, "fully left is up, fully right is down, noon is the middle");
    bool in = true; int notes = 0;
    for (int k = 0; k < 8; ++k) { float last = 99; for (int i = 0; i <= 1000; ++i) { const float st = semitones((float)i / 1000, 2, k); const int d = ((int)std::lround(st) + 24) % 12; bool ok = false; for (int j = 0; j < kScales[k].n; ++j) ok = ok || kScales[k].st[j] == d; in = in && ok && st <= last; notes += st != last; last = st; } }
    check(in, "8 scales: every place of the knob is a note of the scale, falling to the right (%d notes)", notes);
    // glide: the way there has no steps and no clicks
    for (float g : { 0.0f, 40.0f, 80.0f })
    {
        std::vector<float> st; Set s = wetOnly(kDense, 96); s(kGlide, g)(kQuantize, 1);
        const Stereo o = render(s, sine(fs, 7, 330, 0.3f, 1.6), fs, 32, [&](double t, Set& z, Host&) { z(kSize, t < 2.2 ? 50.0f : 0.0f); }, Host(), &st);
        double jump = 0, arrive = 0; for (size_t i = 1; i < st.size(); ++i) { jump = std::max(jump, (double)std::fabs(st[i] - st[i - 1])); if (!arrive && st[i] > 11.9f) arrive = (double)i * 32 / fs - 2.2; }
        const double still = maxCurve(o, (size_t)(1.9 * fs), (size_t)(2.15 * fs)), after = maxCurve(o, (size_t)(6.0 * fs), (size_t)(6.5 * fs)), move = maxCurve(o, (size_t)(2.19 * fs), (size_t)(6 * fs));
        check(move < 1.5 * std::max(4 * still, after) && (g == 0 || jump < 0.5), "Glide %2.0f: an octave up in %.3f s, largest step %.3f st in 0.7 ms, roughness %.2f x that of the notes themselves", g, arrive, jump, move / std::max(4 * still, after));
        if (g > 0) check(std::fabs(arrive / glideSec(g * 0.01f) - 1) < 0.9, "Glide %2.0f says %.2f s", g, glideSec(g * 0.01f));
    }
}

// ---- reverb time ----------------------------------------------------------------------------------------------------------------
static void gDecay()
{
    const float fs = 48000; const double hz[7] = { 125, 250, 500, 1000, 2000, 4000, 8000 }; double worst[3] = {};
    for (int tex = 0; tex < 3; ++tex) for (float size : { 50.0f, 0.0f, 100.0f }) for (float k : { 0.0f, 20.0f, 48.0f, 75.0f, 88.0f, 100.0f })
    {
        const float rt = decaySec(k * 0.01f); std::vector<double> bands[7]; const int takes = rt < 1.5 ? 8 : rt < 4 ? 4 : 1;
        const double k2 = std::pow(2.0, (50 - size) * 0.3 / 12), swell = tex == kDiffuse ? (Diffuse::buildSec(rt) + 0.12) / k2 : 0.0;      // the decay starts after the swell
        for (int t = 0; t < takes; ++t)
        {
            Stereo in = burst(fs, std::min(60.0, rt * 0.95 + 0.6 + swell), 0.02, false, 5u + 77u * (uint32_t)t); const size_t lead = (size_t)(0.61 * t * fs);
            in.l.insert(in.l.begin(), lead, 0.0f); in.r.insert(in.r.begin(), lead, 0.0f);
            Stereo o = render(wetOnly(tex, k, size), in, fs); o.l.erase(o.l.begin(), o.l.begin() + (std::ptrdiff_t)(lead + (size_t)(swell * fs)));
            for (int i = 0; i < 7; ++i) { const std::vector<double> e = octave(o.l, hz[i], fs); if (!t) bands[i] = e; else for (size_t z = 0; z < e.size(); ++z) bands[i][z] += e[z]; }
        }
        std::string line; char b[32]; double mid = 0;
        for (int i = 0; i < 7; ++i) { const double r = t30(bands[i], fs) / rt; std::snprintf(b, sizeof b, " %+4.0f", (r - 1) * 100); line += b; if (i >= 2 && i <= 4) mid = std::max(mid, std::fabs(r - 1)); }
        // a big room cannot be that short: below about 0.6 s of the core's own time one lap is longer than the decay that is asked for
        if (rt * k2 < 0.59) { std::printf("-- %-7s Size %3.0f Length %3.0f = %5.2f s cannot be reached, error %% at 125..8k:%s\n", kTex[tex], size, k, rt, line.c_str()); check(mid < 0.60, "%s, the shortest Length in the largest room is still short", kTex[tex]); continue; }
        check((worst[tex] = std::max(worst[tex], mid), mid < 0.10), "%-7s Size %3.0f Length %3.0f = %5.2f s, error %% at 125..8k:%s", kTex[tex], size, k, rt, line.c_str());
    }
    for (int t = 0; t < 3; ++t) std::printf("-- %s: RT60 500 Hz to 2 kHz within %.1f %%\n", kTex[t], worst[t] * 100);
}

static void gDensity()
{
    const float fs = 48000; double full[3] = {}, half[3] = {}, d300[3] = {};
    for (int tex = 0; tex < 3; ++tex) for (float k : { 20.0f, 48.0f, 80.0f })
    {
        Stereo in = snd::silence(fs, 4); in.l[0] = in.r[0] = 1; const Stereo o = render(wetOnly(tex, k), in, fs); std::string line; char b[32]; double at = -1;
        for (double t : { 0.02, 0.05, 0.1, 0.2, 0.3, 0.5, 0.8, 1.2, 2.0 }) { std::snprintf(b, sizeof b, " %.2f", density(o.l, t, fs)); line += b; }
        for (double t = 0; t < 3.5; t += 0.005) if (density(o.l, t, fs) > 0.88 && density(o.l, t + 0.015, fs) > 0.85) { at = t; break; }
        const std::vector<double> e = octave(o.l, 1000, fs); double pk = 0; size_t pa = 0; const size_t w = (size_t)(0.05 * fs); double run = 0; for (size_t i = 0; i < e.size(); ++i) { run += e[i] - (i >= w ? e[i - w] : 0); if (run > pk) { pk = run; pa = i; } }
        double tot = 0, s = 0, h = 0; for (float x : o.l) tot += (double)x * x; for (size_t i = 0; i < o.l.size(); ++i) { s += (double)o.l[i] * o.l[i]; if (s > 0.5 * tot) { h = (double)i / fs; break; } }
        std::printf("-- %-7s Length %2.0f: echo density at 20 50 100 200 300 500 800 1200 2000 ms:%s | dense after %.0f ms | loudest 50 ms end at %.0f ms | half the energy by %.0f ms\n", kTex[tex], k, line.c_str(), at * 1000, 1000.0 * (double)pa / fs, h * 1000);
        if (k == 48.0f) { full[tex] = at; half[tex] = (double)pa / fs; { d300[tex] = 0; for (int q = 0; q < 11; ++q) d300[tex] += density(o.l, 0.2 + 0.02 * q, fs) / 11; } }
    }
    check(full[kDense] >= 0 && full[kDense] < 0.05, "Dense is dense after %.0f ms", full[kDense] * 1000);
    check(d300[kSparse] < 0.6 * d300[kDense] && (full[kSparse] < 0 || full[kSparse] > 0.6), "Sparse is still separate grains at 200 to 400 ms (mean density %.2f, Dense %.2f), and full only after %.1f s", d300[kSparse], d300[kDense], full[kSparse]);
    check(half[kDiffuse] > 0.35 && half[kDense] < 0.12, "Diffuse swells for %.0f ms, Dense peaks at %.0f ms", half[kDiffuse] * 1000, half[kDense] * 1000);
}
static void gTail()
{
    const float fs = 48000;
    double ys[2][2];
    for (int m = 0; m < 2; ++m) { const std::vector<float> o = yardstick(burst(fs, 16, 0.5), fs, 60, m == 1); ys[m][0] = peakToAverage(o, 3, 15, fs, 200, 800); ys[m][1] = peakToAverage(o, 3, 15, fs, 800, 5000); std::printf("-- the 1997 plate at 60 s, %s: %.1f dB below 800 Hz, %.1f above\n", m ? "moving" : "still", ys[m][0], ys[m][1]); }
    for (int tex = 0; tex < 3; ++tex) for (float size : { 0.0f, 50.0f, 100.0f }) for (float d : { 0.0f, 30.0f })
    {
        Set s = wetOnly(tex, 96, size); s(kDepth, d); const Stereo o = render(s, burst(fs, 16, 0.5), fs); const double a = peakToAverage(o.l, 3, 15, fs, 200, 800), b = peakToAverage(o.l, 3, 15, fs, 800, 5000);
        check(a < ys[0][0] + 0.5 && b < ys[0][1] + 0.5, "%-7s Size %3.0f, 60 s tail, Depth %2.0f: spectral peak over average %.1f dB below 800 Hz, %.1f above (yardstick, still: %.1f, %.1f)", kTex[tex], size, d, a, b, ys[0][0], ys[0][1]);
    }
}
static double loud(const Stereo& o) { return std::hypot(snd::rms(o.l), snd::rms(o.r)); }
static void gLevel()
{
    const float fs = 48000; const Stereo src[4] = { snd::drums(fs, 9), snd::chords(fs, 9), snd::pad(fs, 9), snd::voice(fs, 9) };
    for (int tex = 0; tex < 3; ++tex)
    {
        double lo = 99, hi = -99, av = 0; int n = 0;
        for (float size : { 0.0f, 50.0f, 100.0f }) for (float k : { 0.0f, 30.0f, 48.0f, 75.0f, 92.0f, 100.0f })
        {
            if (size != 50.0f && k != 0.0f && k != 48.0f && k != 92.0f) continue;
            Set s; s(kTexture, (float)tex)(kLength, k)(kSize, size)(kDry, 0); std::string line; char b[32];
            for (const Stereo& x : src) { const double d = db(loud(render(s, x, fs)) / loud(x)); std::snprintf(b, sizeof b, " %+5.1f", d); line += b; lo = std::min(lo, d); hi = std::max(hi, d); av += d; ++n; }
            std::printf("-- %-7s Size %3.0f Length %3.0f, reverb at noon against dry: drums chords pad voice%s dB\n", kTex[tex], size, k, line.c_str());
        }
        check(hi < 3.0 && lo > -11.0 && av / n > -4.5 && av / n < 0.5, "%-7s wet level %.1f .. %.1f dB of the dry, mean %.1f", kTex[tex], lo, hi, av / n);
    }
}
static void gStereo()
{
    const float fs = 48000; auto lean = [](const Stereo& o) { return db(snd::rms(o.l) / snd::rms(o.r)); }; double worstAv = 0;
    for (int tex = 0; tex < 3; ++tex) for (float k : { 20.0f, 48.0f, 88.0f })
    {
        const Set s = wetOnly(tex, k); const double rt = decaySec(k * 0.01f); double worst = 0; Stereo all = snd::silence(fs, 0.01);
        for (int n = 36; n <= 84; n += 2)
        {
            Stereo x = snd::silence(fs, 3.0); snd::pluck(x, fs, 0.0, snd::midi(n), 0.4f, 0.0f);
            const Stereo o = render(s, x, fs); worst = std::max(worst, std::fabs(lean(o)));
            all.l.insert(all.l.end(), o.l.begin(), o.l.end()); all.r.insert(all.r.end(), o.r.begin(), o.r.end());
        }
        Stereo x = snd::chords(fs, 12); for (size_t i = 0; i < x.l.size(); ++i) x.l[i] = x.r[i] = 0.5f * (x.l[i] + x.r[i]);
        const double c = lean(render(s, x, fs)), d = lean(render(s, snd::drums(fs, 12), fs)), a = lean(all);
        worstAv = std::max({ worstAv, std::fabs(a), std::fabs(c), std::fabs(d) });
        check(std::fabs(a) < 1.0 && std::fabs(c) < 1.0 && std::fabs(d) < 1.0 && worst < 3.0, "%-7s Length %2.0f: left against right: 25 notes %+.2f dB (worst single note %.1f), chords %+.2f, drums %+.2f", kTex[tex], k, a, worst, c, d);
        const Stereo b = render(s, burst(fs, 5, 0.3, true), fs); const size_t t0 = (size_t)(0.6 * fs), t1 = (size_t)(std::min(4.9, 0.6 + 0.5 * rt) * fs);
        const double cor = correlation(b, t0, t1); Stereo m = b; for (size_t i = 0; i < m.l.size(); ++i) m.l[i] = 0.5f * (m.l[i] + m.r[i]);
        const double mono = db(snd::rms(m.l)) - db(std::sqrt(0.5 * (std::pow(snd::rms(b.l), 2) + std::pow(snd::rms(b.r), 2))));
        check(std::fabs(cor) < 0.35, "%-7s Length %2.0f: left and right of the late tail correlate %+.2f", kTex[tex], k, cor);
        check(mono > -4.0, "%-7s Length %2.0f: mono sum %.1f dB (two unrelated sides: -3.0)", kTex[tex], k, mono);
        Stereo L = burst(fs, 3, 0.02); std::fill(L.r.begin(), L.r.end(), 0.0f); const Stereo o = render(s, L, fs);
        // Diffuse has hardly begun after 100 ms: it is asked over its swell
        const double w = tex == kDiffuse ? 0.4 : 0.1, early = db(snd::rms(o.l, 0, (size_t)(w * fs)) / snd::rms(o.r, 0, (size_t)(w * fs))), late = db(snd::rms(o.l, (size_t)(1.0 * fs), (size_t)(1.6 * fs)) / snd::rms(o.r, (size_t)(1.0 * fs), (size_t)(1.6 * fs)));
        check(early > 1.0 && (rt < 1.5 || std::fabs(late) < 1.0), "%-7s Length %2.0f: left-only sound: first %.0f ms %+.1f dB to the left, after a second %+.1f", kTex[tex], k, w * 1000, early, late);
    }
    std::printf("-- worst lean over notes, chords and drums: %.2f dB\n", worstAv);
}

static void gShimmer()
{
    const float fs = 48000; double worst = 0, dirt = -99;
    for (float iv : { 12.0f, 7.0f, 5.0f, 2.0f, -2.0f, -5.0f, -7.0f, -12.0f }) for (int n : { 45, 50, 57, 61, 64, 69, 76 })
    {   // the shifter alone, at the core's own rate
        const double fc = kCoreHz, f = snd::midi(n); const float ratio = std::pow(2.0f, iv / 12.0f);
        static std::vector<float> mem; mem.assign(16384, 0.0f); Line l; l.b = mem.data(); l.mask = 16383; Shifter sh; sh.reset(); std::vector<float> o((size_t)(5 * fc));
        for (size_t i = 0; i < o.size(); ++i) { const double t = (double)i / fc; l.put((float)(0.3 * std::sin(2 * M_PI * f * t) + 0.12 * std::sin(4 * M_PI * f * t) + 0.06 * std::sin(6 * M_PI * f * t))); o[i] = sh.run(l, ratio); }
        double a = 0; const double c = centsAt(o, (size_t)fc, o.size(), f * ratio, fc, &a), d = db(snd::rms(o, (size_t)fc) / std::sqrt(0.5 * (0.09 + 0.0144 + 0.0036))), pure = db(a / 0.3);
        worst = std::max(worst, std::fabs(c)); dirt = std::max(dirt, std::max(std::fabs(d), std::fabs(pure)));
        if (std::fabs(c) >= 5.0 || std::fabs(d) > 1.5 || pure < -1.5) check(false, "shifter %+.0f st note %d: %.1f cents, level %+.1f dB, tone %+.1f dB", iv, n, c, d, pure);
    }
    check(worst < 5.0, "shifter alone: pitch within %.1f cents, level and purity within %.1f dB (8 intervals, 7 notes)", worst, dirt);
    double off = 0, offSum = 0; int offN = 0; for (int type = 0; type < 2; ++type)
    {
        double loudest = 0; int nl = 0;
        for (int tex = 0; tex < 3; ++tex) for (int iv = 0; iv < 10; ++iv) for (int n : { 50, 61 }) for (float size : { 50.0f, 25.0f })
        {
            if (iv == 4 || iv == 5) continue;
            Set s = wetOnly(tex, 70, size); s(kShimmer, 60)(kShimType, (float)type)(kInterval, (float)iv); const double f = snd::midi(n), ratio = std::pow(2.0, kIntervalSt[iv] / 12.0);
            const Stereo o = render(s, sine(fs, 6, f, 0.25f), fs); double a = 0; const double c = centsAt(o.l, (size_t)(2 * fs), o.l.size(), f * ratio, fs, &a), base = tone(o.l, (size_t)(2 * fs), o.l.size(), f, fs);
            if (db(a / base) < -25) { std::printf("-- %s %s %s note %d: too faint to tell its pitch, %.0f dB\n", kTex[tex], type ? "regen" : "input", kIntervalName[iv], n, db(a / base)); loudest += db(a / base); ++nl; continue; }
            off = std::max(off, std::fabs(c)); offSum += std::fabs(c); ++offN; loudest += db(a / base); ++nl;
            if (std::fabs(c) >= 5.0) std::printf("-- %s %s %s note %d: %.1f cents, %.1f dB against the note\n", kTex[tex], type ? "regen" : "input", kIntervalName[iv], n, c, db(a / base));
        }
        check(loudest / nl > -20, "Shimmer 60, %s: %.1f dB against the note it comes from, mean of %d", type ? "regen" : "input", loudest / nl, nl);
    }
    // the shifter itself is held to 5 cents above. Behind a tank the strongest line of a lone sine is the room's nearest resonance, up to
    // a hertz away, so single tones may stray; on average they may not.
    check(offSum / offN < 1.5 && off < 7.0, "shimmer in the pedal: %.1f cents off on average, %.1f at worst (3 textures, 8 intervals, 2 types, 2 notes, 2 sizes)", offSum / offN, off);
    for (int type = 0; type < 2; ++type) for (int tex = 0; tex < 3; ++tex)
    {
        std::string line; char b[48]; double most = -99, pk = 0;
        for (float k : { 30.0f, 70.0f, 100.0f }) for (float q : { 50.0f, 100.0f })
        {
            Set s = wetOnly(tex, k); const Stereo x = snd::chords(fs, 12), p = render(s, x, fs); s(kShimmer, q)(kShimType, (float)type); const Stereo o = render(s, x, fs);
            const double d = db(snd::rms(o.l) / snd::rms(p.l)); std::snprintf(b, sizeof b, " %+.1f", d); line += b; most = std::max(most, d); pk = std::max(pk, snd::peak(o.l));
        }
        check(most < 5.0 && pk < 0.94, "%-7s %s shimmer 50 / 100 at Length 30, 70, 100 adds%s dB, peak %.2f", kTex[tex], type ? "regen" : "input", line.c_str(), pk);
    }
    // Detune: neither pure nor shifted off, it beats
    Set s = wetOnly(kDense, 40); s(kShimmer, 100)(kShimType, 0)(kInterval, 5); const Stereo o = render(s, sine(fs, 6, 440, 0.25f), fs), p = render(s(kShimmer, 0), sine(fs, 6, 440, 0.25f), fs);
    auto sway = [&](const Stereo& z) { double lo = 9, hi = 0; for (double t = 2; t < 5.8; t += 0.05) { const double q = snd::rms(z.l, (size_t)(t * fs), (size_t)((t + 0.05) * fs)); lo = std::min(lo, q); hi = std::max(hi, q); } return db(hi / lo); };
    check(sway(o) > sway(p) + 1.5, "Detune beats against the note: level sways %.1f dB (without: %.1f)", sway(o), sway(p));
}

static double harm(const Stereo& o, double f, float fs, int lo, int hi) { double s = 0; for (int h = lo; h <= hi; ++h) s += std::pow(tone(o.l, (size_t)(1.5 * fs), o.l.size(), f * h, fs), 2); return std::sqrt(s); }
static void gVoice()
{
    const float fs = 48000;
    for (int mode = 1; mode < 3; ++mode)
    {
        const double f = mode == 1 ? 2200 : 180; double rel[3]; int i = 0;
        for (float a : { 0.02f, 0.1f, 0.4f }) { Set s = wetOnly(kDense, 40); s(kGlimmer, (float)mode); const Stereo x = sine(fs, 4, f, a), o = render(s, x, fs), p = render(s(kGlimmer, 0), x, fs); rel[i++] = db(harm(o, f, fs, 2, 3) / std::hypot(harm(o, f, fs, 1, 1), 1e-9)); if (a == 0.4f) check(db(harm(p, f, fs, 2, 3) / harm(p, f, fs, 1, 1)) < -60, "without Glimmer: harmonics %.0f dB", db(harm(p, f, fs, 2, 3) / harm(p, f, fs, 1, 1))); }
        check(rel[2] > -20 && rel[2] > rel[0] + 3, "Glimmer %s: second and third harmonic %.0f / %.0f / %.0f dB for soft, normal and hard playing: it opens up", mode == 1 ? "High" : "Low", rel[0], rel[1], rel[2]);
    }
    for (int where = 1; where < 3; ++where)
    {
        double thd[3], lev[3]; int i = 0;
        for (float g : { 0.0f, 50.0f, 100.0f }) { Set s = wetOnly(kDense, 40); s(kDrive, (float)where)(kDriveGain, g); const Stereo x = snd::chords(fs, 8), o = render(s, x, fs), p = render(s(kDrive, 0), x, fs); lev[i] = db(loud(o) / loud(p)); const Stereo y = render(s(kDrive, (float)where), sine(fs, 4, 330, 0.3f), fs); thd[i++] = db(harm(y, 330, fs, 2, 9) / harm(y, 330, fs, 1, 1)); }
        check(thd[2] > -14 && thd[2] > thd[0] + 6 && std::fabs(lev[0]) < 6 && std::fabs(lev[1]) < 6 && std::fabs(lev[2]) < 6, "Drive %s: harmonics %.0f / %.0f / %.0f dB at gain 0, 50, 100; level %+.1f / %+.1f / %+.1f dB", where == 1 ? "Pre" : "Post", thd[0], thd[1], thd[2], lev[0], lev[1], lev[2]);
        // what folds back: a high note, everything that is not a multiple of it
        Set s = wetOnly(kDense, 40); s(kDrive, (float)where)(kDriveGain, 100); const double f = 5103; const Stereo o = render(s, sine(fs, 4, f, 0.4f), fs); const std::vector<double> p = power(o.l, (size_t)(2 * fs), 65536); double good = 0, bad = 0; const double bin = fs / 65536.0;
        for (size_t k = 40; k < p.size(); ++k) { const double hz = (double)k * bin, near = std::fabs(hz / f - std::floor(hz / f + 0.5)) * f; (near < 90 ? good : bad) += p[k]; }
        check(10 * std::log10(bad / good) < -30, "Drive %s, full, on a 5.1 kHz tone: mirror tones %.0f dB", where == 1 ? "Pre" : "Post", 10 * std::log10(bad / good));
    }
}

static void gTone()
{
    const float fs = 48000; const Stereo n = burst(fs, 4, 3.5, false);
    auto oct = [&](const Set& s, double hz) { const Stereo o = render(s, n, fs); const std::vector<double> e = octave(o.l, hz, fs); double t = 0; for (double q : e) t += q; return 10 * std::log10(t); };
    for (float size : { 20.0f, 50.0f, 80.0f })
    {   // the corners are where they say they are, whatever the clock
        const Set s = wetOnly(kDense, 40, size); Set lc = s, lp = s; lc(kLowCut, 70); lp(kFilter, 1)(kHighCut, 58)(kReso, 0);
        const double fl = lowCutHz(0.7f), fh = highCutHz(0.58f, true);
        const double at = oct(lc, fl) - oct(s, fl), two = oct(lc, fl / 4) - oct(s, fl / 4), hat = oct(lp, fh) - oct(s, fh), htwo = oct(lp, fh * 4) - oct(s, fh * 4);
        check(at > -10 && at < -1 && two < -20 && hat > -9 && hat < -1 && htwo < -36, "Size %2.0f: Low Cut at %.0f Hz takes %.1f dB there, %.0f two octaves lower; low pass at %.0f Hz %.1f dB there, %.0f two octaves higher", size, fl, at, two, fh, hat, htwo);
    }
    Set r = wetOnly(kDense, 40); r(kFilter, 1)(kHighCut, 55); const double fh = highCutHz(0.55f, true); r(kReso, 0); const Stereo f = sine(fs, 3, fh, 0.05f); const double a = tone(render(r, f, fs).l, (size_t)(1.5 * fs), (size_t)(2.9 * fs), fh, fs); r(kReso, 100); const double b = tone(render(r, f, fs).l, (size_t)(1.5 * fs), (size_t)(2.9 * fs), fh, fs);
    check(db(b / a) > 8 && db(b / a) < 26, "Resonance lifts the corner by %.1f dB", db(b / a));
    for (int tex = 0; tex < 3; ++tex)
    {   // in the loop the highs die sooner, the middle hardly
        Set s = wetOnly(tex, 60); auto rt = [&](double hz) { const double sw = tex == kDiffuse ? 1.0 : 0; Stereo o = render(s, burst(fs, 8, 0.05), fs); o.l.erase(o.l.begin(), o.l.begin() + (std::ptrdiff_t)(sw * fs)); return t30(octave(o.l, hz, fs), fs); };
        const double m0 = rt(500), h0 = rt(8000); s(kHighCut, 45); const double m1 = rt(500), h1 = rt(8000);
        check(h1 < 0.45 * h0 && m1 > 0.6 * m0, "%-7s High Cut in the loop: 8 kHz falls from %.1f to %.1f s, 500 Hz from %.1f to %.1f s", kTex[tex], h0, h1, m0, m1);
    }
}

static void gMod()
{
    const float fs = 48000;
    for (float v : { 0.0f, 50.0f, 100.0f }) std::printf("-- Speed %3.0f = %.2f Hz\n", v, speedHz(v * 0.01f));
    // pitch: the clock follows the wave
    for (int sh = 0; sh < 6; ++sh)
    {
        std::vector<float> st; Set s = wetOnly(kDense, 60); s(kTarget, kPitch)(kShape, (float)sh)(kDepth, 80)(kSpeed, 62); render(s, sh == kEnv ? snd::drums(fs, 5) : snd::chords(fs, 5), fs, 32, Move(), Host(), &st);
        float lo = 99, hi = -99; int ups = 0; double run = 0; for (size_t i = 1000; i < st.size(); ++i) { lo = std::min(lo, st[i]); hi = std::max(hi, st[i]); ups += st[i] > 0 && st[i - 1] <= 0; run = std::max(run, (double)std::fabs(st[i] - st[i - 1])); }
        static const char* nm[6] = { "triangle", "square", "ramp", "saw", "random", "envelope" };
        const double hz = ups / ((double)(st.size() - 1000) * 32 / fs); const bool edge = sh == kSquare || sh == kRamp || sh == kSaw || sh == kRand;
        check(hi - lo > 3.0f && (sh > kSaw || std::fabs(hz / speedHz(0.62f) - 1) < 0.25) && (edge ? run > 0.8 : run < 0.8), "%s on the pitch: %+.1f to %+.1f st, %.2f times a second (says %.2f)", nm[sh], lo, hi, hz, speedHz(0.62f));
    }
    for (float d : { 0.0f, 50.0f, 100.0f })
    {   // the envelope pulls both ways round noon
        std::vector<float> st; Set s = wetOnly(kDense, 60); s(kTarget, kPitch)(kShape, kEnv)(kDepth, d); render(s, sine(fs, 2, 220, 0.4f, 1.0), fs, 32, Move(), Host(), &st); const float at = st[(size_t)(0.8 * fs / 32)], end = st.back();
        check((d == 50 ? at == 0 : (d < 50 ? at < -3 : at > 3)) && std::fabs(end) < std::fabs(at) + 0.01f, "Envelope at Depth %3.0f: %+.1f st while playing, %+.1f a second later", d, at, end);
    }
    for (int tex = 0; tex < 3; ++tex)
    {   // verb: a held tone gets sidebands
        auto wide = [&](float depth) { Set s = wetOnly(tex, 60); s(kDepth, depth)(kSpeed, 50); const Stereo o = render(s, sine(fs, 5, 660, 0.3f), fs); const std::vector<double> p = power(o.l, (size_t)(2 * fs), 65536); double in = 0, out = 0; for (size_t i = 0; i < p.size(); ++i) (std::fabs((double)i * fs / 65536.0 - 660) < 1.6 ? in : out) += p[i]; return 10 * std::log10(out / in); };
        const double a = wide(0), b = wide(30), c = wide(100); check(b > a + 3 && c > b, "%-7s Depth 0 / 30 / 100 on the delays: %.0f / %.0f / %.0f dB of a held tone is spread", kTex[tex], a, b, c);
    }
    Set s = wetOnly(kDense, 60); s(kTarget, kFilt)(kFilter, 1)(kHighCut, 60)(kDepth, 80)(kSpeed, 50)(kShape, kSquare); const Stereo o = render(s, burst(fs, 6, 5.9), fs); double lo = 1e9, hi = 0; for (double t = 2; t < 5.5; t += 0.05) { double e = 0; const std::vector<double> p = power(o.l, (size_t)(t * fs), 2048); for (size_t i = 128; i < 512; ++i) e += p[i]; lo = std::min(lo, e); hi = std::max(hi, e); }
    check(10 * std::log10(hi / lo) > 12, "the wave on the filter moves 3 to 12 kHz by %.0f dB", 10 * std::log10(hi / lo));
}

static void gSeq()
{
    const float fs = 48000; const Stereo x = snd::silence(fs, 6); const float up[8] = { 0, 3, 7, 12, 5, -5, -12, 2 };
    Set s = wetOnly(kDense, 60); s(kQuantize, kHalf)(kRun, 1); for (int i = 0; i < 8; ++i) s(kP1 + i, sizeFor(up[i], kHalf))(kOn1 + i, 1);
    auto steps = [&](const Set& q, Host h, const Move& mv = Move(), int block = 32) { std::vector<float> st; render(q, x, fs, block, mv, h, &st); return st; };
    auto at = [&](const std::vector<float>& st, double t) { return st[std::min(st.size() - 1, (size_t)(t * fs / 32))]; };
    { Host h; h.playing = true; h.bpm = 120; s(kRate, 10); const std::vector<float> st = steps(s, h); bool ok = true; for (int k = 0; k < 20; ++k) ok = ok && std::fabs(at(st, 0.25 * k + 0.2) - up[k % 8]) < 0.02f; check(ok, "1/8 at 120: every step at its place and pitch, twenty in a row"); 
      double late = 0; for (int k = 1; k < 20; ++k) { size_t i = (size_t)((0.25 * k - 0.05) * fs / 32); while (i < st.size() && std::fabs(st[i] - up[(k - 1) % 8]) < 0.02f) ++i; late = std::max(late, std::fabs((double)i * 32 / fs - 0.25 * k)); } check(late < 0.0021, "steps start within %.1f ms of the beat", late * 1000); }
    { Host h; h.playing = true; h.bpm = 97; h.ppq = 101.3; s(kRate, 12); const std::vector<float> st = steps(s, h); bool ok = true; for (double t = 0.1; t < 5.8; t += 0.0371) { const double ph = (h.ppq + t * 97 / 60) / 0.25, fr = ph - std::floor(ph); if (fr < 0.35) continue; ok = ok && std::fabs(at(st, t) - up[(long long)std::floor(ph) % 8]) < 0.02f; } check(ok, "started in the middle of a song: the step is the one that belongs to the place in the song"); }
    { Host h; h.playing = true; s(kRate, 10); const std::vector<float> st = steps(s, h, [](double t, Set&, Host& q) { q.ppq = t >= 2.0 ? -4.0 + 0.5 : 0.0; }); const double ph = (-3.5 + 2.7 * 2) / 0.5; check(std::fabs(at(st, 2.7) - up[(int)ph % 8]) < 0.02f, "right again after the song jumps back"); }
    { Set q = s; q(kOn2, 0)(kOn5, 0)(kOn6, 0)(kRate, 10); Host h; h.playing = true; const std::vector<float> st = steps(q, h); const float w[5] = { 0, 7, 12, -12, 2 }; bool ok = true; for (int k = 0; k < 20; ++k) ok = ok && std::fabs(at(st, 0.25 * k + 0.2) - w[k % 5]) < 0.02f; check(ok, "steps that are off are left out, not played as rests"); }
    { Set q = s; for (int i = 1; i < 8; ++i) q(kOn1 + i, 0); q(kOn1, 1)(kP1, sizeFor(9, kHalf))(kSize, sizeFor(-3, kHalf)); const std::vector<float> st = steps(q, Host()); check(std::fabs(at(st, 4) + 3) < 0.02f, "one lit step is no sequence: Size / Pitch counts"); }
    { Set q = s; q(kRate, 0)(kStepTime, 45); const float sec = stepSec(0.45f); const std::vector<float> st = steps(q, Host()); bool ok = true; for (int k = 0; (k + 1) * sec < 5.5f; ++k) ok = ok && std::fabs(at(st, (k + 0.7) * sec) - up[k % 8]) < 0.02f; check(ok, "Free: a step every %.2f s without a song", sec);
      Host h; h.tapped = 0.31f; const std::vector<float> tt = steps(q, h); ok = true; for (int k = 0; (k + 1) * 0.31 < 5.5; ++k) ok = ok && std::fabs(at(tt, (k + 0.7) * 0.31) - up[k % 8]) < 0.02f; check(ok, "tapped: a step every 0.31 s"); }
    { Set q = s; q(kRun, 0)(kSize, sizeFor(-1, kHalf)); const std::vector<float> st = steps(q, Host(), [](double t, Set& z, Host& h) { h.steps = t < 1 ? 0 : t < 2 ? 1 : t < 3 ? 2 : 3; if (t > 4) z(kSize, sizeFor(4, kHalf)); });
      check(std::fabs(at(st, 0.9) + 1) < 0.02f && std::fabs(at(st, 1.9) - up[0]) < 0.02f && std::fabs(at(st, 2.9) - up[1]) < 0.02f && std::fabs(at(st, 3.9) - up[2]) < 0.02f && std::fabs(at(st, 4.9) - 4) < 0.02f, "by hand: every press the next step; turning Size / Pitch takes over again"); }
    { Set q = s; q(kGlide, 45)(kRate, 7); Host h; h.playing = true; const std::vector<float> st = steps(q, h); double jump = 0; for (size_t i = 100; i < st.size(); ++i) jump = std::max(jump, (double)std::fabs(st[i] - st[i - 1])); check(jump < 0.4, "with Glide the steps slide: largest move %.2f st in 0.7 ms", jump); }
    // morph: the nine knobs go to their other places in Morph Time and come back
    { Set q = wetOnly(kDense, 60); q(kMSize, sizeFor(-6) - 50)(kMorphTime, 40); const float mt = morphSec(0.4f); std::vector<float> st = steps(q, Host(), [](double t, Set& z, Host&) { z(kMorphKey, t > 1 && t < 3.5); });
      check(std::fabs(at(st, 0.9)) < 0.01f && std::fabs(at(st, 1 + 0.5 * mt) + 3) < 0.4f && std::fabs(at(st, 1 + mt + 0.1) + 6) < 0.02f && std::fabs(at(st, 3.5 + mt + 0.1)) < 0.02f, "Morph held: there in %.2f s, half way %+.1f st, there %+.1f, back %+.1f", mt, at(st, 1 + 0.5 * mt), at(st, 1 + mt + 0.1), at(st, 3.5 + mt + 0.1));
      q(kMorph, 50); st = steps(q, Host()); check(std::fabs(at(st, 3) + 3) < 0.02f, "the Morph knob at half: half way (%+.1f st)", at(st, 3)); }
}

static void gRobust()
{
    const float fs = 44100; Rng r(99); double worst = 0, dcMax = 0; int runs = 0;
    Stereo x = snd::pad(fs, 60); for (size_t i = 0; i < x.l.size(); ++i) { x.l[i] = clampf(x.l[i] * 3.0f, -0.95f, 0.95f); x.r[i] = clampf(x.r[i] * 3.0f, -0.95f, 0.95f); }
    auto judge = [&](const Set& s, const Stereo& in, const char* what) {
        const Stereo o = render(s, in, fs); const size_t n = o.l.size(), t = (size_t)(10 * fs); double dc = 0; bool fin = true;
        for (size_t i = n - t; i < n; ++i) dc += o.l[i]; for (float q : o.l) fin = fin && std::isfinite(q); for (float q : o.r) fin = fin && std::isfinite(q);
        dc = std::fabs(dc) / (double)t; const double pk = std::max(snd::peak(o.l), snd::peak(o.r)), a = snd::rms(o.l, n - 4 * t, n - 2 * t), b = snd::rms(o.l, n - 2 * t, n);
        worst = std::max(worst, pk); dcMax = std::max(dcMax, dc); ++runs;
        if (!(fin && pk < 0.94 && dc < 0.005 * std::max(b, 0.1) && (b < a * 1.33 || b < 1e-4))) check(false, "%s tex %.0f size %.0f interval %.0f: finite %d peak %.2f dc %.5f, 20 to 40 s %.3f, 40 to 60 s %.3f", what, s.v[kTexture], s.v[kSize], s.v[kInterval], fin, pk, dc, a, b);
    };
    const int was = fails;
    for (int tex = 0; tex < 3; ++tex) for (int q = 0; q < 4; ++q)
    {
        Set s = wetOnly(tex, 100, (float)(q * 33)); s(kShimmer, 100)(kReverb, 100)(kShimType, (float)(q & 1))(kInterval, (float)(q < 2 ? 9 : q == 2 ? 0 : 5))(kGlimmer, (float)(q % 3))(kGlimGain, 100)(kDrive, (float)(q % 3))(kDriveGain, 100)(kReso, 100)(kFilter, (float)(q & 1))(kHighCut, 30)(kDepth, 100)(kTarget, (float)(q % 3));
        judge(s, x, "loud, longest, everything up"); s(kInfinite, 1); judge(s, x, "infinite, fed");
        s(kInfinite, 0)(kBend, 1); for (int p = kBWow; p < kBClock; ++p) s(p, 100); s(kBClock, (float)(q % 3)); judge(s, x, "every bend at full"); s(kInfinite, 1); judge(s, x, "every bend, infinite");
        for (int p = kBWow; p < kBClock; ++p) s(p, 100 * r.uni()); s(kInfinite, 0)(kLength, 100 * r.uni())(kShimmer, 100 * r.uni()); judge(s, snd::drums(fs, 60), "random bends, drums");
    }
    check(fails == was, "%d runs of 60 s (loud, longest tails, infinite, shimmer, drive, resonance and bends at full): peak %.2f, DC %.5f, nothing runs away", runs, worst, dcMax);
    for (int tex = 0; tex < 3; ++tex)
    {
        Set s = wetOnly(tex, 50); s(kHighCut, 45)(kLowCut, 50)(kInfInput, 0); const Stereo in = snd::chords(fs, 70); const Stereo o = render(s, in, fs, 512, [](double t, Set& q, Host&) { q(kInfinite, t > 3.0); });
        const double a = snd::rms(o.l, (size_t)(5 * fs), (size_t)(15 * fs)), b = snd::rms(o.l, (size_t)(58 * fs), (size_t)(68 * fs)); check(std::fabs(db(b / a)) < 1.5 && a > 0.005, "%-7s Infinite, input off: %.1f dB after a minute (level %.1f dB)", kTex[tex], db(b / a), db(a));
        // with the input on, a new note is taken in and stays, and the hold is bounded
        s(kInfInput, 1); Stereo y = sine(fs, 14, 330, 0.3f, 2.0); const Stereo z = sine(fs, 14, 523.25, 0.3f, 1.0); for (size_t i = (size_t)(5 * fs); i < y.l.size(); ++i) y.l[i] = y.r[i] = z.l[i - (size_t)(5 * fs)];
        double got[2]; int k = 0; for (float feed : { 0.0f, 1.0f }) { const Stereo w = render(s(kInfInput, feed), y, fs, 512, [](double t, Set& q, Host&) { q(kInfinite, t > 1.9); }); got[k++] = db(tone(w.l, (size_t)(9 * fs), (size_t)(13.5 * fs), 523.25, fs) / tone(w.l, (size_t)(9 * fs), (size_t)(13.5 * fs), 330, fs)); }
        check(got[1] > -14 && got[0] < got[1] - 25, "%-7s Infinite: a new note joins the held one (%.0f dB), with Infinite Input off it does not (%.0f dB)", kTex[tex], got[1], got[0]);
    }
    for (int tex = 0; tex < 3; ++tex) for (float k : { 30.0f, 75.0f })
    {
        Set s = wetOnly(tex, k); s(kShimmer, 60)(kPreDelay, 80); Stereo in = snd::silence(fs, decaySec(k * 0.01f) * 3.0 + 9); const Stereo c = snd::chords(fs, 2); std::copy(c.l.begin(), c.l.end(), in.l.begin()); std::copy(c.r.begin(), c.r.end(), in.r.begin());
        const Stereo o = render(s, in, fs); size_t last = 0; for (size_t i = 0; i < o.l.size(); ++i) if (o.l[i] != 0.0f || o.r[i] != 0.0f) last = i;
        check(E->asleep() && last < o.l.size() - 100, "%-7s Length %2.0f: silent again after %.1f s", kTex[tex], k, (double)last / fs - 2);
    }
    Stereo bad = snd::chords(fs, 3); bad.l[5000] = NAN; bad.r[6000] = INFINITY; bad.l[7000] = 1e30f; const Stereo o = render(wetOnly(kDense, 90), bad, fs); bool fin = true; for (float q : o.l) fin = fin && std::isfinite(q) && std::fabs(q) < 1.0f; for (float q : o.r) fin = fin && std::isfinite(q);
    check(fin, "one NaN, one infinity and one 1e30 in the input do no lasting harm");
}

// Controls that only work together with another one: each of them, over its range, with that other one set.
static void gPairs()
{
    const float fs = 48000; Stereo x = snd::drums(fs, 6); const Stereo ch = snd::chords(fs, 6); for (size_t i = 0; i < x.l.size(); ++i) { x.l[i] += 0.6f * ch.l[i]; x.r[i] += 0.6f * ch.r[i]; }
    struct P { int p; const char* name; std::vector<std::pair<int, float>> with; };
    std::vector<P> all; static const char* mn[9] = { "M Length", "M Size", "M Shimmer", "M Reverb", "M High Cut", "M Low Cut", "M Speed", "M Depth", "M Dry" };
    for (int i = 0; i < 9; ++i) all.push_back({ kMLength + i, mn[i], { { kMorph, 100 }, { kReverb, 40 }, { kDry, 40 }, { kShimmer, 30 }, { kHighCut, 40 }, { kLowCut, 40 }, { kSpeed, 50 }, { kDepth, 40 } } });
    all.push_back({ kMorphTime, "Morph Time", { { kMorphKey, 1 } } });
    all.push_back({ kStepTime, "Step Time", { { kRun, 1 }, { kRate, 0 } } });
    for (int i = 5; i < 8; ++i) all.push_back({ kP1 + i, i == 5 ? "Step 6" : (i == 6 ? "Step 7" : "Step 8"), { { kRun, 1 }, { kRate, 0 }, { kStepTime, 20 }, { kOn1 + 4, 1 }, { kOn1 + 5, 1 }, { kOn1 + 6, 1 }, { kOn1 + 7, 1 } } });
    all.push_back({ kBSlip, "Slip", { { kBend, 1 } } });
    for (const P& q : all)
    {
        Range g = kRange[q.p]; if (g.lo < 0) { g.lo = -30; g.hi = 40; }     // an offset past the knob's own end changes nothing more
        Stereo last; double least = 99; std::string line; char b[24];
        for (int k = 0; k <= 5; ++k)
        {
            const float v = g.lo + (g.hi - g.lo) * (float)k / 5.0f;
            Stereo o = render(Set(), x, fs, 512, [&](double t, Set& s, Host&) { for (const auto& w : q.with) s(w.first, w.first == kMorphKey && t < 1.0 ? 0.0f : w.second); s(q.p, v); });
            if (k) { double d = 0; for (size_t i = 0; i < o.l.size(); ++i) d += std::pow((double)o.l[i] - last.l[i], 2); const double r = db(std::sqrt(d / (double)o.l.size()) / snd::rms(o.l)); std::snprintf(b, sizeof b, " %.0f", r); line += b; least = std::min(least, r); }
            last = o;
        }
        check(least > -60, "%-10s five steps over its range, change in dB:%s", q.name, line.c_str());
    }
}

static void gSmooth()
{
    const float fs = 48000; Stereo x = snd::silence(fs, 5);
    for (size_t i = 0; i < x.l.size(); ++i) { const double t = (double)i / fs; x.l[i] = x.r[i] = (float)(std::min(1.0, t * 4) * (0.22 * std::sin(2 * M_PI * 110 * t) + 0.12 * std::sin(2 * M_PI * 277.2 * t))); }
    auto run = [&](const std::function<void(double, Set&)>& f, int tex, int p) {
        Set s; s(kTexture, (float)tex)(kReverb, 60)(kDry, 40)(kLength, 60)(kShimmer, 30); if (p >= kBWow) s(kBend, 1)(kBWow, 20)(kBLeak, 30);
        if (p == kReso) s(kFilter, 1)(kHighCut, 50); if (p == kGlimGain) s(kGlimmer, 1); if (p == kDriveGain) s(kDrive, 1); if (p >= kMLength && p <= kMDry) s(kMorph, 60)(kMSize, 0); if (p == kMorphKey || p == kMorph) s(kMorphTime, 0); if (p == kInfInput) s(kInfinite, 1);
        if (p == kGlide || p == kScale || p == kRate || p == kStepTime || p == kRun || (p >= kP1 && p <= kOn8)) { s(kRun, p == kRun ? 0 : 1)(kQuantize, p == kScale ? 2 : 1)(kRate, 0)(kStepTime, 20); for (int i = 0; i < 8; ++i) s(kP1 + i, sizeFor(i & 1 ? 3.0f : 0.0f, kHalf)); }
        return render(s, x, fs, 64, [&](double t, Set& q, Host&) { f(t, q); });
    };
    static const char* nm[kNumSound] = { "Level", "Speed", "Target", "Depth", "Shape", "Length", "Texture", "Size", "Quantize", "Reverb", "Dry", "Low Cut", "Filter", "High Cut", "Interval", "Shim Type", "Shimmer", "Glimmer", "Drive", "Engage", "Fav", "Infinite",
        "Pre-Delay", "Resonance", "Glim Gain", "Drive Gain", "Glide", "Scale", "Inf Input", "Run", "Rate", "Step Time", "Tap", "Step", "P1", "P2", "P3", "P4", "P5", "P6", "P7", "P8", "On1", "On2", "On3", "On4", "On5", "On6", "On7", "On8",
        "Morph Key", "Morph", "Morph Time", "M Length", "M Size", "M Shimmer", "M Reverb", "M High Cut", "M Low Cut", "M Speed", "M Depth", "M Dry", "Width", "Duck", "Trails", "Save", "Wow", "Slip", "Crush", "Leak", "Ice", "Owl", "Clock", "Bend" };
    double worst = 0; std::string who; const size_t a = (size_t)(1.5 * fs), b = (size_t)(4.9 * fs); int n = 0;
    for (int tex = 0; tex < 3; ++tex) for (int p = 0; p < kNumSound; ++p)
    {
        if (p == kFav || p == kSave || p == kTrails || p == kTap || p == kStep || p == kBCrush || p == kBIce || (p > kP2 && p <= kP8) || (p > kOn2 && p <= kOn8)) continue;       // Crush tears by design
        Range g = kRange[p]; double up = 1; const bool choice = g.hi - g.lo < 13;
        // what already rings is played faster while the clock goes up, and a sound that is n half steps higher is that much steeper
        if (p == kSize) { g.lo = 37; g.hi = 63; up = std::pow(2.0, 7.8 / 6); } if (p == kMSize) { g.lo = -20; g.hi = 20; up = std::pow(2.0, 7.2 / 6); } if (p == kMorphKey || p == kMorph) up = std::pow(2.0, 9.0 / 6); if (p == kP1 || p == kP2) { g.lo = 35; g.hi = 65; up = std::pow(2.0, 8.0 / 6); } if (p == kBSlip) up = 4;
        double ref = 1e-9; for (float q : { g.lo, 0.5f * (g.lo + g.hi), g.hi }) ref = std::max(ref, maxCurve(run([&](double, Set& v) { v(p, choice ? std::floor(q) : q); }, tex, p), a, b));
        const Stereo o = run([&](double t, Set& v) { if (t < 1.6) return; const double u = std::fmod(t - 1.6, 0.4) / 0.4, w = u < 0.5 ? 2 * u : 2 - 2 * u; v(p, choice ? g.lo + std::floor((float)std::fmod((t - 1.6) / 0.35, (double)(g.hi - g.lo + 1.0f))) : g.lo + (g.hi - g.lo) * (float)w); }, tex, p);
        const double q = maxCurve(o, a, b) / (ref * up); ++n; if (q > worst) { worst = q; who = std::string(kTex[tex]) + " " + nm[p]; }
        if (q >= 3.0) check(false, "%-7s %-9s moved fast: roughest sample %.2f x the still sound", kTex[tex], nm[p], q);
    }
    check(worst < 3.0, "%d controls moved fast (every knob, key and choice, 3 textures): roughest of all %s, %.2f x the still sound", n, who.c_str(), worst);
    Stereo c = run([](double, Set&) {}, 0, 0); const double still = maxCurve(c, a, b); for (size_t i = (size_t)(2 * fs); i < (size_t)(3 * fs); ++i) c.l[i] = 0;
    check(maxCurve(c, a, b) / still > 8, "a hard cut reads %.0f x on this meter", maxCurve(c, a, b) / still);
    for (int v = 0; v < 3; ++v)
    {
        const Stereo o = render(wetOnly(v, 50), sine(fs, 4, 440, 0.3f), fs, 64, [](double t, Set& s, Host&) { s(kLength, (float)(50 + 45 * std::sin(2 * M_PI * 1.5 * std::max(0.0, t - 1)))); });
        const std::vector<double> p = power(o.l, (size_t)(1.2 * fs), 65536); double in = 0, out = 0; for (size_t i = 0; i < p.size(); ++i) (std::fabs((double)i * fs / 65536.0 - 440) < 440 * 0.045 ? in : out) += p[i];
        check(10 * std::log10(out / in) < -26, "%-7s Length turned to and fro on a held A: %.0f dB outside the note", kTex[v], 10 * std::log10(out / in));
    }
}

static void gRates()
{
    const double hz[6] = { 125, 250, 500, 1000, 2000, 4000 };
    for (int v = 0; v < 3; ++v)
    {
        double e[3][6], rt[3][6], worst = 0, worstT = 0; int q = 0;
        for (float fs : { 44100.0f, 48000.0f, 96000.0f })
        {
            for (int i = 0; i < 6; ++i) e[q][i] = rt[q][i] = 0;
            for (uint32_t take = 0; take < 3; ++take)
            {
                Set s = wetOnly(v, 45); s(kHighCut, 30)(kLowCut, 30); Stereo o = render(s, burst(fs, 5, 0.3, false, 5u + 31u * take), fs);
                for (int i = 0; i < 6; ++i) { const std::vector<double> b = octave(o.l, hz[i], fs); double t = 0; for (double z : b) t += z / fs; e[q][i] += 10 * std::log10(t) / 3; rt[q][i] += t30(b, fs) / 3; }
            }
            ++q;
        }
        for (int k = 0; k < 3; k += 2) { double n = 0; for (int j = 0; j < 6; ++j) n += (e[k][j] - e[1][j]) / 6; for (int i = 0; i < 6; ++i) { worst = std::max(worst, std::fabs(e[k][i] - e[1][i] - n)); worstT = std::max(worstT, std::fabs(rt[k][i] / rt[1][i] - 1)); } }
        check(worst < 2.0 && worstT < 0.10, "%-7s at 44.1 and 96 kHz against 48: octave levels within %.1f dB, decay within %.0f %%", kTex[v], worst, worstT * 100);
    }
}

static Set program(int p) { Set s; programValues(p, s.v); return s; }
static void gExact()
{
    const float fs = 48000; const Stereo x = snd::chords(fs, 3);
    for (int p = 0; p < kNumPrograms; ++p)
    {
        const Set s = program(p); const Stereo a = render(s, x, fs, 512); bool same = true; for (int b : { 1, 7, 32, 100, 480 }) { const Stereo o = render(s, x, fs, b); same = same && o.l == a.l && o.r == a.r; }
        check(same, "%s: blocks of 1, 7, 32, 100, 480 and 512 give the same samples", kPrograms[p].name);
    }
    for (int k = 0; k < 3; ++k)
    {
        Set s = wetOnly(k, 60); s(kDry, 50)(kReverb, 60)(kShimmer, 50)(kEngage, 0)(kLevel, 6); const Stereo o = render(s, x, fs); check(o.l == x.l && o.r == x.r, "%s: Engage off is the input, bit for bit", kTex[k]);
        s(kEngage, 1)(kLevel, 0)(kReverb, 0); const Stereo m = render(s, x, fs); check(m.l == x.l && m.r == x.r, "%s: Reverb 0 with Dry at noon is the input, bit for bit", kTex[k]);
        s(kReverb, 60); Set t = s; for (int p = kBWow; p < kBClock; ++p) t(p, 80); t(kBClock, 2); const Stereo a = render(s, x, fs), b = render(t, x, fs); check(a.l == b.l && a.r == b.r, "%s: Bend down, its knobs anywhere: not one sample differs", kTex[k]);
        t = s; t(kShimmer, 0); Set u = t; u(kInterval, 2)(kShimType, 0); const Stereo c = render(t, x, fs), d = render(u, x, fs); check(c.l == d.l && c.r == d.r, "%s: at Shimmer 0 the shifter is out of the circuit", kTex[k]);
    }
    for (int trails = 0; trails < 2; ++trails)
    {
        Set s = wetOnly(kDense, 30); s(kDry, 50)(kReverb, 60)(kTrails, (float)trails); Stereo y = snd::silence(fs, 9); std::copy(x.l.begin(), x.l.end(), y.l.begin()); y.r = y.l;
        const Stereo o = render(s, y, fs, 512, [](double t, Set& q, Host&) { q(kEngage, t < 2.0); }); double late = 0; for (size_t i = (size_t)(3.05 * fs); i < (size_t)(3.4 * fs); ++i) late = std::max(late, (double)std::fabs(o.l[i] - y.l[i])); bool end = true; for (size_t i = (size_t)(8.8 * fs); i < o.l.size(); ++i) end = end && o.l[i] == y.l[i];
        if (trails) check(late > 1e-3 && end, "Trails on: the tail rings over the bypass (%.4f), then the input exactly", late); else check(late == 0.0 && end, "Trails off: the input exactly, at once");
    }
    for (float d : { 25.0f, 50.0f, 100.0f }) { Set s; s(kReverb, 0)(kDry, d); const Stereo o = render(s, sine(fs, 1, 440, 0.2f), fs); std::printf("-- Dry %3.0f = %+.2f dB\n", d, db(snd::peak(o.l) / 0.2)); }
    { Set s = wetOnly(kDense, 48); const Stereo a = render(s, x, fs); check(snd::rms(a.l, 0, 4800) > 0.02, "the first note after loading sounds at once (%.3f)", snd::rms(a.l, 0, 4800));
      Stereo i = snd::silence(fs, 2); i.l[0] = i.r[0] = 1; double ms[2]; int k = 0; for (float p : { 0.0f, 50.0f }) { const Stereo o = render(s(kPreDelay, p), i, fs); size_t q = 0; while (std::fabs(o.l[q]) < 0.01f) ++q; ms[k++] = 1000.0 * (double)q / fs; } check(std::fabs(ms[1] - ms[0] - preDelayMs(0.5f)) < 0.2 && ms[0] < 8, "the reverb begins %.1f ms after the note; Pre-Delay %.0f ms makes it %.1f", ms[0], preDelayMs(0.5f), ms[1]); }
    std::printf("-- delay memory: %.2f MB in one block\n", (double)E->memoryBytes() / 1048576.0); check(E->memoryBytes() < 8u * 1048576u, "memory under 8 MB");
}

static void gBent()
{
    const float fs = 48000; const Stereo x = [&] { Stereo a = snd::chords(fs, 6), b = snd::drums(fs, 6); for (size_t i = 0; i < a.l.size(); ++i) { a.l[i] = 0.6f * (a.l[i] + b.l[i]); a.r[i] = 0.6f * (a.r[i] + b.r[i]); } return a; }();
    static const char* nm[7] = { "Wow", "Slip", "Crush", "Leak", "Ice", "Owl", "Clock" };
    for (int v = 0; v < 3; ++v)
    {
        Set s; s(kTexture, (float)v)(kLength, 60)(kReverb, 58)(kDry, 35)(kBend, 1); const Stereo base = render(s, x, fs); std::string line; char b[48]; { Set t = s; t(kBend, 0); check(render(t, x, fs).l == base.l, "%s: Bend up with every knob at 0 changes nothing", kTex[v]); }
        for (int k = 0; k < 7; ++k) for (float q : { 0.5f, 1.0f })
        {
            Set t = s; t(kBWow + k, k < 6 ? 100 * q : (q < 0.7f ? 1 : 2)); const Stereo o = render(t, x, fs); double d = 0; for (size_t i = 0; i < o.l.size(); ++i) d += std::pow((double)o.l[i] - base.l[i], 2);
            const double diff = db(std::sqrt(d / (double)o.l.size()) / snd::rms(base.l)), lev = db(snd::rms(o.l) / snd::rms(base.l)); std::snprintf(b, sizeof b, " %s %.0f:%.0f/%+.1f", nm[k], q * 100, diff, lev); line += b;
            if (diff < -32 || std::fabs(lev) > 4.0 || snd::peak(o.l) > 0.94) check(false, "%s %s %.0f: change %.0f dB, level %+.1f dB, peak %.2f", kTex[v], nm[k], q * 100, diff, lev, snd::peak(o.l));
        }
        std::printf("-- %s, bend: change / level in dB:%s\n", kTex[v], line.c_str());
    }
}

static void gPrograms()
{
    const float fs = 48000; const Stereo src[4] = { snd::drums(fs, 8), snd::chords(fs, 8), snd::pad(fs, 8), snd::voice(fs, 8) };
    for (int p = 0; p < kNumPrograms; ++p)
    {
        const Set s = program(p); double pk = 0, lo = 99, hi = -99, av = 0; for (const Stereo& x : src) { const Stereo o = render(s, x, fs); pk = std::max({ pk, snd::peak(o.l), snd::peak(o.r) }); const double d = db(loud(o) / loud(x)); lo = std::min(lo, d); hi = std::max(hi, d); av += d / 4; }
        check(pk < 0.94 && lo > -5 && hi < 4, "%-22s level %+.1f .. %+.1f dB (mean %+.1f), peak %.2f", kPrograms[p].name, lo, hi, av, pk);
    }
}

static void gCpu()
{
    const float fs = 44100; const Stereo x = snd::chords(fs, 8); double worst = 0; std::string who;
    auto cost = [&](const Set& s) { double best = 99; for (int k = 0; k < 4; ++k) { const auto t = std::chrono::steady_clock::now(); render(s, x, fs, 128); best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count() / 8 * 100); } return best; };
    for (int p = 0; p < kNumPrograms; ++p) { const double c = cost(program(p)); std::printf("-- cpu %-22s %.2f %% of one core\n", kPrograms[p].name, c); if (c > worst) { worst = c; who = kPrograms[p].name; } }
    for (int tex = 0; tex < 3; ++tex) { Set s = wetOnly(tex, 60, 0); s(kShimmer, 50)(kDrive, 2)(kGlimmer, 1); std::printf("-- cpu %s at the smallest Size, everything on: %.2f %%\n", kTex[tex], cost(s)); }
    check(worst < 3.0, "worst program: %s, %.2f %% of one core of this PC", who.c_str(), worst);
}

static void wav(const std::string& path, const Stereo& s, int fs)
{
    FILE* f = std::fopen(path.c_str(), "wb"); if (!f) { check(false, "cannot write %s", path.c_str()); return; }
    const uint32_t n = (uint32_t)s.l.size() * 4; auto u32 = [&](uint32_t q) { std::fwrite(&q, 4, 1, f); }; auto u16 = [&](uint16_t q) { std::fwrite(&q, 2, 1, f); };
    std::fwrite("RIFF", 4, 1, f); u32(36 + n); std::fwrite("WAVEfmt ", 8, 1, f); u32(16); u16(1); u16(2); u32((uint32_t)fs); u32((uint32_t)fs * 4); u16(4); u16(16); std::fwrite("data", 4, 1, f); u32(n);
    for (size_t i = 0; i < s.l.size(); ++i) for (float q : { s.l[i], s.r[i] }) { const int16_t z = (int16_t)std::lround(clampf(q * 0.8f, -1.0f, 1.0f) * 32767.0f); std::fwrite(&z, 2, 1, f); }
    std::fclose(f);
}
static void gDemos()                                       // build/demos: dry first, then the effect
{
    const float fs = 48000; Stereo note = snd::silence(fs, 9); snd::pluck(note, fs, 0.05, snd::midi(57), 0.38f, 0.0f); snd::pluck(note, fs, 0.05, snd::midi(64), 0.30f, 0.0f);
    struct D { const char* file; Stereo src; std::vector<const char*> prog; };
    auto cut = [&](Stereo s, double at) { const size_t a = (size_t)(at * fs); for (size_t i = a; i < s.l.size(); ++i) { const float g = std::max(0.0f, 1.0f - (float)(i - a) / (0.05f * fs)); s.l[i] *= g; s.r[i] *= g; } return s; };
    const D d[5] = { { "1_drums", cut(snd::drums(fs, 9), 6), { "", "Tiled Kitchen", "Loose Marbles", "Almost Backwards", "Bent: Missing Stair" } }, { "2_plucked_chords", cut(snd::chords(fs, 14), 8.6), { "", "Init", "Octave Rain", "Fifth Nave", "Bent: Worn Reel" } },
                     { "3_voice", cut(snd::voice(fs, 10), 6), { "", "Blown Cone Hall", "Night Bus Window", "Bent: Owl In The Attic" } }, { "4_pad", cut(snd::pad(fs, 16), 8), { "", "Lamplight Pad", "Dark Regen", "Deep Stairs" } },
                     { "5_one_chord", note, { "", "Held Chord Steps", "Melting Piano", "Sinking Notes", "Drunk Elevator" } } };
    for (const D& q : d)
    {
        Stereo all; std::string names; bool ok = true;
        for (const char* n : q.prog)
        {
            Stereo o = q.src; bool found = !*n; for (int p = 0; p < kNumPrograms; ++p) if (!std::strcmp(n, kPrograms[p].name)) { found = true; Host h; h.playing = true; h.bpm = 100; o = render(program(p), q.src, fs, 512, Move(), h); }
            ok = ok && found; all.l.insert(all.l.end(), o.l.begin(), o.l.end()); all.r.insert(all.r.end(), o.r.begin(), o.r.end()); names += std::string(names.empty() ? "" : ", ") + (*n ? n : "dry");
        }
        wav(std::string("build/demos/") + q.file + ".wav", all, (int)fs); check(ok && snd::peak(all.l) < 0.94 && snd::rms(all.l) > 0.01, "build/demos/%s.wav: %s (peak %.2f, level %.1f dB)", q.file, names.c_str(), snd::peak(all.l), db(snd::rms(all.l)));
    }
}

int main(int argc, char** argv)
{
    E.reset(new Engine);
    struct G { const char* n; void (*f)(); };
    const G g[] = { { "core", gCore }, { "pitch", gPitch }, { "decay", gDecay }, { "density", gDensity }, { "tail", gTail }, { "level", gLevel }, { "stereo", gStereo }, { "shimmer", gShimmer }, { "voice", gVoice }, { "tone", gTone }, { "mod", gMod }, { "seq", gSeq }, { "robust", gRobust }, { "pairs", gPairs }, { "smooth", gSmooth }, { "rates", gRates }, { "exact", gExact }, { "bent", gBent }, { "programs", gPrograms }, { "cpu", gCpu }, { "demos", gDemos } };
    int ran = 0;
    for (const G& q : g) { bool on = argc < 2; for (int i = 1; i < argc; ++i) on = on || !std::strcmp(argv[i], q.n); if (on) { std::printf("== %s\n", q.n); q.f(); ++ran; } }
    std::printf("dsp_test: %d checks, %d failed\n", checks, fails);
    return fails || !ran ? 1 : 0;                 // an unknown name has tested nothing
}
