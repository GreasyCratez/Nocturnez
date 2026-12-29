// measure.h - what the tests measure with: octave bands, reverb time, spectra, single tones, echo density, clicks.
// From our own Skyz (tests/dsp_test.cpp). SPDX-License-Identifier: MIT
#pragma once
#include "sounds.h"
#include <complex>
#include <functional>

using noct::Rng;
using snd::Stereo;
using snd::db;

static Stereo burst(float fs, double sec, double len = 0.02, bool same = false, uint32_t seed = 5)
{
    Stereo s = snd::silence(fs, sec); Rng r(seed);
    const float g = 0.5f * std::sqrt(fs / 48000.0f);
    for (size_t i = 0; i < (size_t)(len * fs); ++i) { s.l[i] = g * r.bi(); s.r[i] = same ? s.l[i] : g * r.bi(); }
    return s;
}

static std::vector<double> octave(const std::vector<float>& x, double hz, double fs)      // energy of one octave band
{
    const double g = std::tan(M_PI * hz / fs), k = 1.0, a1 = 1 / (1 + g * (g + k)), a2 = g * a1, a3 = g * a2;       // three stages: 18 dB / octave a side, as in a standard octave filter
    double s1[3] = {}, s2[3] = {}; std::vector<double> e(x.size());
    for (size_t i = 0; i < x.size(); ++i)
    {
        double v = x[i];
        for (int q = 0; q < 3; ++q) { const double v3 = v - s2[q], v1 = a1 * s1[q] + a2 * v3, v2 = s2[q] + a2 * s1[q] + a3 * v3; s1[q] = 2 * v1 - s1[q]; s2[q] = 2 * v2 - s2[q]; v = v1 * k; }
        e[i] = v * v;
    }
    return e;
}
static double t30(const std::vector<double>& e, double fs)                                // Schroeder, -5 to -35 dB
{
    std::vector<double> c(e.size() + 1, 0.0); for (size_t i = e.size(); i-- > 0;) c[i] = c[i + 1] + e[i];
    double sx = 0, sy = 0, sxx = 0, sxy = 0; int n = 0;
    for (size_t i = 0; i < e.size(); i += 64)
    {
        const double d = 10 * std::log10(c[i] / c[0] + 1e-30);
        if (d < -5 && d > -35) { const double t = (double)i / fs; sx += t; sy += d; sxx += t * t; sxy += t * d; ++n; }
    }
    return n < 4 ? -1 : -60.0 / ((n * sxy - sx * sy) / (n * sxx - sx * sx));
}
typedef std::complex<double> cd;
static void fft(std::vector<cd>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) { size_t b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap(a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const cd w = std::polar(1.0, -2 * M_PI / (double)len);
        for (size_t i = 0; i < n; i += len) { cd q = 1; for (size_t k = 0; k < len / 2; ++k) { const cd u = a[i + k], v = a[i + k + len / 2] * q; a[i + k] = u + v; a[i + k + len / 2] = u - v; q *= w; } }
    }
}
static std::vector<double> power(const std::vector<float>& x, size_t at, size_t n)
{
    std::vector<cd> a(n); for (size_t i = 0; i < n; ++i) a[i] = (at + i < x.size() ? (double)x[at + i] : 0.0) * (0.5 - 0.5 * std::cos(2 * M_PI * (double)i / (double)n));
    fft(a); std::vector<double> p(n / 2); for (size_t i = 0; i < n / 2; ++i) p[i] = std::norm(a[i]);
    return p;
}
static double tone(const std::vector<float>& x, size_t a, size_t b, double hz, double fs)      // amplitude at one frequency (Hann)
{
    cd s = 0; for (size_t i = a; i < b; ++i) s += (double)x[i] * (0.5 - 0.5 * std::cos(2 * M_PI * (double)(i - a) / (double)(b - a))) * std::polar(1.0, -2 * M_PI * hz * (double)i / fs);
    return std::abs(s) * 4.0 / (double)(b - a);
}
static double correlation(const Stereo& o, size_t a, size_t b)
{
    double lr = 0, ll = 0, rr = 0; for (size_t i = a; i < b; ++i) { lr += (double)o.l[i] * o.r[i]; ll += (double)o.l[i] * o.l[i]; rr += (double)o.r[i] * o.r[i]; }
    return lr / std::sqrt(ll * rr + 1e-30);
}
// echo density: the share of samples outside one deviation, against what noise has (Abel and Huang)
static double density(const std::vector<float>& x, double at, double fs)
{
    const size_t w = (size_t)(0.02 * fs), a = (size_t)(at * fs); const double s = snd::rms(x, a, a + w); size_t n = 0;
    for (size_t i = a; i < a + w; ++i) if (std::fabs(x[i]) > s) ++n;
    return (double)n / (double)w / 0.3173;
}
static double peakToAverage(const std::vector<float>& x, double a, double b, double fs, double f0 = 200, double f1 = 5000)
{
    const size_t n = 65536; std::vector<double> p(n / 2, 0.0); int m = 0;
    for (size_t at = (size_t)(a * fs); at + n <= (size_t)(b * fs) && at + n <= x.size(); at += n / 2)
    {
        const std::vector<double> q = power(x, at, n); double s = 0; for (double v : q) s += v;
        for (size_t i = 0; i < p.size(); ++i) p[i] += q[i] / (s + 1e-30); ++m;
    }
    double worst = 0; const double bin = fs / (double)n;
    for (double f = f0; f < f1; f *= 1.06)
    {
        const size_t i0 = (size_t)(f / 1.09 / bin), i1 = (size_t)(f * 1.09 / bin); double av = 0, mx = 0;
        for (size_t i = i0; i < i1; ++i) { av += p[i]; mx = std::max(mx, p[i]); }
        worst = std::max(worst, 10 * std::log10(mx / (av / (double)(i1 - i0))));
    }
    return m ? worst : -1;
}
// The yardstick for "metallic": the plate of Dattorro's 1997 paper (Effect Design, part 1), written here from its figure with
// its own delays, all-pass gains and modulation, set to the same decay. A tail of ours must not ring more than that one.
static std::vector<float> yardstick(const Stereo& in, double fs, double rt, bool moving)
{
    struct D { std::vector<double> b; size_t w = 0; void size(double n) { b.assign((size_t)n + 40, 0.0); } void put(double x) { b[w] = x; w = (w + 1) % b.size(); } double at(double d) const { const size_t i = (size_t)d; const double f = d - (double)i; const size_t n = b.size(); const double p = b[(w + n - i) % n], q = b[(w + n - i - 1) % n]; return p + f * (q - p); } };
    const double k = fs / 29761.0; const double di[4] = { 142, 107, 379, 277 }, gi[4] = { .75, .75, .625, .625 }, m[2] = { 672, 908 }, l1[2] = { 4453, 4217 }, a2[2] = { 1800, 2656 }, l2[2] = { 3720, 3163 };
    D id[4], ma[2], la[2], ab[2], lb[2]; for (int i = 0; i < 4; ++i) id[i].size(di[i] * k); for (int i = 0; i < 2; ++i) { ma[i].size((m[i] + 20) * k); la[i].size(l1[i] * k); ab[i].size(a2[i] * k); lb[i].size(l2[i] * k); }
    const double g = std::pow(10.0, -3.0 * (m[0] + m[1] + l1[0] + l1[1] + a2[0] + a2[1] + l2[0] + l2[1]) / 29761.0 / rt / 4.0); double fb[2] = {}; std::vector<float> o(in.l.size());
    for (size_t n = 0; n < o.size(); ++n)
    {
        double x = 0.5 * (in.l[n] + in.r[n]); for (int i = 0; i < 4; ++i) { const double z = id[i].at(std::floor(di[i] * k)), v = x - gi[i] * z; id[i].put(v); x = z + gi[i] * v; }
        double nb[2]; double y = 0;
        for (int i = 0; i < 2; ++i)
        {
            double v = x + g * fb[1 - i]; const double z = ma[i].at((m[i] + (moving ? 8.0 * std::sin(2 * M_PI * (double)n / fs + i * 1.57) : 0.0)) * k), w = v + 0.7 * z; ma[i].put(w); v = z - 0.7 * w;
            const double d = la[i].at(std::floor(l1[i] * k)); y += la[i].at(std::floor(l1[i] * k * 0.43)) - la[i].at(std::floor(l1[i] * k * 0.81)); la[i].put(v); v = d * g;
            const double q = ab[i].at(std::floor(a2[i] * k)), u = v - 0.5 * q; ab[i].put(u); v = q + 0.5 * u; nb[i] = lb[i].at(std::floor(l2[i] * k)); y += lb[i].at(std::floor(l2[i] * k * 0.55)); lb[i].put(v);
        }
        fb[0] = nb[0]; fb[1] = nb[1]; o[n] = (float)(0.6 * y);
    }
    return o;
}
static double centsAt(const std::vector<float>& x, size_t a, size_t b, double hz, double fs, double* amp = nullptr)
{
    double best = -1, at = 0; for (double c = -80; c <= 80; c += 2) { const double q = tone(x, a, b, hz * std::pow(2, c / 1200), fs); if (q > best) { best = q; at = c; } }
    const double mid = at; for (double c = mid - 2; c <= mid + 2; c += 0.2) { const double q = tone(x, a, b, hz * std::pow(2, c / 1200), fs); if (q > best) { best = q; at = c; } }
    if (amp) *amp = best;
    return at;
}
static double maxCurve(const Stereo& o, size_t a, size_t b)
{
    double m = 0; for (size_t i = std::max<size_t>(a, 2); i < b; ++i) m = std::max({ m, (double)std::fabs(o.l[i] - 2 * o.l[i - 1] + o.l[i - 2]), (double)std::fabs(o.r[i] - 2 * o.r[i - 1] + o.r[i - 2]) });
    return m;
}
