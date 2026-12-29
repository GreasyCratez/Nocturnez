// noct_dsp.h - Nocturnez's building blocks: memory, delay lines, all-passes, filters, a splicing pitch shifter, an
// anti-aliased clipper, and the kernel that carries sound on and off the core's own clock. No SDK dependency.
//
// SPDX-License-Identifier: MIT
//
// Lines, all-passes, the filter and the shifter come from our own Skyz (src/sky_dsp.h). Everything is allocated once, in the
// constructor.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

namespace noct {

constexpr float kPi = 3.14159265358979f;
constexpr double kMaxFs = 96000.0;               // the host-side memory is sized for this rate
constexpr float kCoreHz = 30000.0f;              // the core's clock with Size / Pitch in the middle; inside it, always "the" rate
constexpr int kCtl = 32;                         // control step in samples (host side) and in ticks (core side), on own counters

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float smooth01(float t) { t = clampf(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
inline float lpCoef(float hz, float fs) { return 1.0f - std::exp(-2.0f * kPi * clampf(hz, 0.1f, 0.45f * fs) / fs); }
inline float dbGain(float db) { return std::pow(10.0f, db * 0.05f); }
// Linear up to the knee, then bends over and never passes `top`. Leaves normal levels untouched.
inline float softTop(float x, float knee, float top)
{
    const float a = x < 0.0f ? -x : x;
    if (a <= knee) return x;
    const float r = top - knee, e = (a - knee) / r, y = knee + r * (e / (1.0f + e));
    return x < 0.0f ? -y : y;
}

struct Rng
{
    uint32_t s;
    explicit Rng(uint32_t seed = 1) : s(seed ? seed : 1u) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return (float)(next() >> 8) * (1.0f / 16777216.0f); }
    float bi() { return uni() * 2.0f - 1.0f; }
};

// A value that glides at control rate (two poles, so a fade starts and ends softly), is ramped sample by sample, and lands
// exactly on its target.
struct Ramp
{
    float cur = 0.0f, next = 0.0f, mid = 0.0f, step = 0.0f;
    void snap(float v) { cur = next = mid = v; step = 0.0f; }
    void ctl(float target, float a)
    {
        cur = next;
        mid = std::fabs(target - mid) < 1.0e-5f ? target : mid + a * (target - mid);
        next = mid == target && std::fabs(target - next) < 2.0e-5f ? target : next + a * (mid - next);
        step = (next - cur) * (1.0f / (float)kCtl);
    }
    float run() { const float v = cur; cur += step; return step == 0.0f ? next : v; }
    bool still() const { return step == 0.0f && mid == next; }
    bool off() const { return next == 0.0f && still(); }
};

// ---- memory -------------------------------------------------------------------------------------------------------
// Power-of-two ring. at(d) read before put() = the sample put d steps ago (d >= 1).
struct Line
{
    float* b = nullptr;
    int mask = 0, w = 0;
    void put(float x) { b[w] = x; w = (w + 1) & mask; }
    float at(int d) const { return b[(w - d) & mask]; }
    float cubic(float d) const
    {
        const int i = (int)d;
        const float f = d - (float)i, m = at(i - 1), x0 = at(i), x1 = at(i + 1), x2 = at(i + 2);
        const float c1 = 0.5f * (x1 - m), c2 = m - 2.5f * x0 + 2.0f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - m) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }
};

struct Arena
{
    std::vector<float> mem;
    std::vector<std::pair<Line*, int>> want;
    void add(Line& l, double samples) { int n = 16; while (n < (int)samples + 8) n <<= 1; want.push_back({ &l, n }); }
    void ms(Line& l, double t) { add(l, t * 0.001 * kCoreHz); }             // a line inside the core
    void build()
    {
        size_t tot = 0;
        for (auto& q : want) tot += (size_t)q.second;
        mem.assign(tot, 0.0f);
        size_t at = 0;
        for (auto& q : want) { q.first->b = mem.data() + at; q.first->mask = q.second - 1; q.first->w = 0; at += (size_t)q.second; }
    }
    void clear() { std::memset(mem.data(), 0, mem.size() * sizeof(float)); for (auto& q : want) q.first->w = 0; }
    size_t bytes() const { return mem.size() * sizeof(float); }
};

// Reads a line at a moving place through a first-order all-pass: every frequency keeps its level, so a long tail does not
// go dull because its delays move.
struct ApTap
{
    float z = 0.0f, d = 8.0f, inc = 0.0f;
    void snap(float v) { d = v; inc = 0.0f; z = 0.0f; }
    void ctl(float target) { inc = (target - d) * (1.0f / (float)kCtl); }
    float read(const Line& l)
    {
        d += inc;
        const int i = (int)(d - 0.5f);
        const float f = d - (float)i, e = (1.0f - f) / (1.0f + f);
        z = e * (l.at(i) - z) + l.at(i + 1);
        return z;
    }
};

struct Ap                                       // Schroeder all-pass, fixed length
{
    Line l;
    int d = 1;
    float g = 0.6f;
    void set(float ms, float gain) { d = std::max(1, std::min(l.mask - 2, (int)(ms * 0.001f * kCoreHz + 0.5f))); g = gain; }
    float run(float x) { const float z = l.at(d), v = x + g * z; l.put(v); return z - g * v; }
};

// One lap's loss: a gain that gives the decay time, and the two TONE filters that take a little more of the lows and highs
// each lap. mix fades the filters out while the tail is held.
struct Loss
{
    float g = 1.0f, v = 1.0f, u = 1.0f, d = 0.0f, z1 = 0.0f, z2 = 0.0f;
    void clear() { z1 = z2 = 0.0f; }
    void ctl(bool snap, float a)
    {
        if (snap) { v = u = g; d = 0.0f; return; }
        v = std::fabs(g - v) < 1.0e-7f ? g : v + a * (g - v);
        const float to = std::fabs(v - u) < 1.0e-7f ? v : u + a * (v - u);
        d = (to - u) * (1.0f / (float)kCtl);
    }
    float run(float x, float aLp, float aHp, float mix)
    {
        u += d;
        z1 += aLp * (x - z1); z2 += aHp * (z1 - z2);
        return u * (x + mix * (z1 - z2 - x));
    }
    float plain(float x) { u += d; return u * x; }
};

struct Svf                                      // trapezoidal state-variable filter (safe to sweep)
{
    float a1 = 1.0f, a2 = 0.0f, a3 = 0.0f, k = 1.4142f, s1 = 0.0f, s2 = 0.0f, bp = 0.0f;
    void set(float hz, float q, float fs)
    {
        const float g = std::tan(kPi * clampf(hz, 5.0f, 0.45f * fs) / fs);
        k = 1.0f / q; a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    void same(const Svf& o) { k = o.k; a1 = o.a1; a2 = o.a2; a3 = o.a3; }     // coefficients only, never the state
    float lp(float x)
    {
        const float v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2.0f * v1 - s1; s2 = 2.0f * v2 - s2; bp = v1;
        return v2;
    }
    float hp(float x) { const float l = lp(x); return x - k * bp - l; }
    void clear() { s1 = s2 = bp = 0.0f; }
};

// A round clipper with its aliasing taken off (first-order antiderivative): clean at low level, never past +-1.
struct Clip
{
    float x1 = 0.0f;
    void clear() { x1 = 0.0f; }
    static float f(float x) { return x >= 1.5f ? 1.0f : (x <= -1.5f ? -1.0f : x - x * x * x * (4.0f / 27.0f)); }
    static float F(float x) { const float a = std::fabs(x), q = x * x; return a >= 1.5f ? a - 0.5625f : 0.5f * q - q * q * (1.0f / 27.0f); }
    float run(float x)
    {
        const float d = x - x1, y = std::fabs(d) < 2.0e-2f ? f(0.5f * (x + x1)) : (F(x) - F(x1)) / d;
        x1 = x;
        return y;
    }
};

// Half-band pair of all-pass chains (elliptic, 80 dB): one sample to two and back, for the drive.
struct Half
{
    float s[2][4] = {};
    void clear() { std::memset(s, 0, sizeof s); }
    // one chain at the low rate: H(z) = product of (a + z^-1) / (1 + a z^-1)
    static float chain(float x, const float* a, float* st)
    {
        for (int i = 0; i < 3; ++i) { const float y = a[i] * (x - st[i + 1]) + st[i]; st[i] = x; x = y; }
        st[3] = x;
        return x;
    }
    static constexpr float A[3] = { 0.06029739f, 0.41259072f, 0.77271565f }, B[3] = { 0.21597144f, 0.60435863f, 0.92388614f };
    void up(float x, float& a, float& b) { a = chain(x, A, s[0]); b = chain(x, B, s[1]); }
};
// The clipper at twice the rate: with the area method on top, what folds back stays far down even at full gain.
struct Drive
{
    Half u; Clip c; float da[4] = {}, db[4] = {};
    void clear() { u.clear(); c.clear(); std::memset(da, 0, sizeof da); std::memset(db, 0, sizeof db); }
    float run(float x)
    {
        float a, b; u.up(x, a, b);
        const float p = c.run(a), q = c.run(b);                       // the two half-steps, in order
        return 0.5f * (Half::chain(q, Half::A, da) + Half::chain(p, Half::B, db));
    }
};

// ---- pitch --------------------------------------------------------------------------------------------------------
// Reads the ring at the shifted speed. When it runs out of line it splices to the place that looks most like where it is
// (a short correlation search), so a steady note loses or gains whole periods only and stays in tune.
struct Shifter
{
    static constexpr float fs = kCoreHz;
    float d1 = 100.0f, d2 = 100.0f, corr = 1.0f, win = 4000.0f;
    int xf = -1, xfLen = 1000;
    static constexpr int stride = 2, span = (int)(0.0155f * fs), nCorr = (int)(0.011f * fs);
    void reset() { d1 = d2 = 0.05f * fs; xf = -1; corr = 1.0f; }
    float run(const Line& l, float ratio)
    {
        const float adv = ratio - 1.0f, spd = std::fabs(adv);
        float y;
        if (xf >= 0)
        {
            const float g = smooth01((float)xf / (float)xfLen), h = 1.0f - g;
            const float n = 1.0f / std::sqrt(std::max(0.2f, g * g + h * h + 2.0f * g * h * corr));
            y = (l.cubic(d1) * h + l.cubic(d2) * g) * n;
            d1 = clampf(d1 - adv, 3.0f, lim()); d2 = clampf(d2 - adv, 3.0f, lim());
            if (++xf >= xfLen) { d1 = d2; xf = -1; }
            return y;
        }
        y = l.cubic(d1);
        d1 = clampf(d1 - adv, 3.0f, lim());
        win = 0.13f * fs * clampf(spd, 1.0f, 1.7f);
        const int fade = (int)std::min(0.040f * fs, 0.30f * win / std::max(spd, 0.05f));
        const float need = spd * (float)fade + 6.0f;
        if ((adv > 0.0f && d1 < 4.0f + need) || (adv < 0.0f && d1 > win - need)) splice(l, adv, fade);
        return y;
    }
    static constexpr float lim() { return 0.33f * fs; }
private:
    void splice(const Line& l, float adv, int fade)
    {
        const int from = adv > 0.0f ? (int)win - span : 8 + (int)(std::fabs(adv) * (float)fade);
        const int ref = (int)d1;
        const float frac = d1 - (float)ref;
        float best = -2.0f; int at = from;
        for (int pass = 0; pass < 2; ++pass)
        {
            const int a = pass ? std::max(from, at - stride) : from, b = pass ? std::min(from + span, at + stride) : from + span;
            for (int d = a; d <= b; d += pass ? 1 : stride)
            {
                float sab = 0.0f, saa = 0.0f, sbb = 0.0f;
                for (int j = 0; j < nCorr; j += stride * 2)
                {
                    const float x = l.at(ref + j), y = l.at(d + j);
                    sab += x * y; saa += x * x; sbb += y * y;
                }
                const float c = sab / std::sqrt(saa * sbb + 1e-20f);
                if (c > best) { best = c; at = d; }
            }
        }
        corr = clampf(best, -0.2f, 1.0f);
        d2 = (float)at + frac; xfLen = std::max(32, fade); xf = 0;
    }
};

// ---- on and off the core's clock -----------------------------------------------------------------------------------------
typedef float v4f __attribute__((vector_size(16), aligned(4)));
inline v4f splat(float x) { return v4f{ x, x, x, x }; }
inline v4f load(const float* p) { v4f r; std::memcpy(&r, p, 16); return r; }
inline void store(float* p, v4f v) { std::memcpy(p, &v, 16); }

// Kaiser-windowed sincs, 24 taps wide at the core's own bandwidth, wider when the core runs faster than the host (then the
// host's bandwidth is the limit). Weights are laid out for core ticks -H+1 .. H round a host sample that lies `f` past tick 0.
struct Kernel
{
    static constexpr int kPhases = 128, kCuts = 8, kMaxTaps = 44;
    struct Set { float cut = 1.0f; int taps = 24; std::vector<float> w; } set[kCuts];
    Kernel()
    {
        auto bessel = [](double x) { double s = 1, t = 1; for (int k = 1; k < 30; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
        for (int c = 0; c < kCuts; ++c)
        {
            Set& s = set[c];
            s.cut = 1.0f - 0.0585f * (float)c;                                         // 1 .. 0.59
            s.taps = std::min(kMaxTaps, (int)std::ceil(24.0 / s.cut / 4.0 - 1e-6) * 4);
            s.w.assign((size_t)((kPhases + 1) * s.taps), 0.0f);
            const double fc = 0.44 * s.cut, H = 0.5 * s.taps, beta = 7.2, b0 = bessel(beta);
            for (int p = 0; p <= kPhases; ++p)
            {
                double sum = 0;
                for (int k = 0; k < s.taps; ++k)
                {
                    const double x = (double)(k - s.taps / 2 + 1) - (double)p / kPhases, u = x / H, a = 2 * fc * x;
                    const double w = u * u >= 1 ? 0 : 2 * fc * (std::fabs(a) < 1e-9 ? 1 : std::sin(3.14159265358979323846 * a) / (3.14159265358979323846 * a)) * bessel(beta * std::sqrt(1 - u * u)) / b0;
                    s.w[(size_t)(p * s.taps + k)] = (float)w; sum += w;
                }
                for (int k = 0; k < s.taps; ++k) s.w[(size_t)(p * s.taps + k)] *= (float)(1.0 / sum);
            }
        }
    }
    int pick(float cut) const { int c = 0; while (c < kCuts - 1 && set[c].cut > cut) ++c; return c; }
};

struct Bridge
{
    static constexpr int kReach = Kernel::kMaxTaps / 2;      // a tick is ready this many ticks after the host's place in core time
    static constexpr int kSize = 1024;
    float in[2][kSize], out[2][kSize];                       // core-time buffers, slid back now and then so that reads stay straight
    int q = 0; double f = 0.0;                               // the host's place: q whole ticks + f
    Bridge() { clear(); }
    void clear() { std::memset(in, 0, sizeof in); std::memset(out, 0, sizeof out); q = 128; f = 0.0; }
    void slide()
    {
        const int d = q - 128;
        for (int c = 0; c < 2; ++c)
        {
            std::memmove(in[c], in[c] + d, sizeof(float) * (size_t)(kSize - d)); std::memset(in[c] + kSize - d, 0, sizeof(float) * (size_t)d);
            std::memmove(out[c], out[c] + d, sizeof(float) * (size_t)(kSize - d));
        }
        q -= d;
    }
    // One host sample: move on by r ticks, run the core for each finished tick, put x in, take y out.
    template <class Tick> void run(const Kernel& kn, int cut, float r, float xl, float xr, float& yl, float& yr, Tick&& tick)
    {
        f += (double)r;
        while (f >= 1.0) { f -= 1.0; ++q; const int k = q - kReach; tick(in[0][k], in[1][k], out[0][k], out[1][k]); }
        if (q > kSize - 64) slide();
        const Kernel::Set& s = kn.set[cut];
        const float ph = (float)f * (float)Kernel::kPhases;
        const int p = std::min(Kernel::kPhases - 1, (int)ph);
        const v4f fr = splat(ph - (float)p), gl = splat(xl * r), gr = splat(xr * r);
        const float *a = s.w.data() + p * s.taps, *b = a + s.taps;
        float *il = in[0] + q - s.taps / 2 + 1, *ir = in[1] + q - s.taps / 2 + 1;
        const float *ol = out[0] + q - 2 * kReach - s.taps / 2 + 1, *orr = out[1] + q - 2 * kReach - s.taps / 2 + 1;
        v4f sl = splat(0.0f), sr = splat(0.0f);
        for (int k = 0; k < s.taps; k += 4)
        {
            const v4f w0 = load(a + k), w = w0 + fr * (load(b + k) - w0);
            store(il + k, load(il + k) + w * gl); store(ir + k, load(ir + k) + w * gr);
            sl += w * load(ol + k); sr += w * load(orr + k);
        }
        yl = sl[0] + sl[1] + sl[2] + sl[3]; yr = sr[0] + sr[1] + sr[2] + sr[3];
    }
};

}  // namespace noct
