// noct_tanks.h - the three textures of Nocturnez. Three different machines, not one with three settings. Each lives inside the
// core and thinks its clock is 30 kHz; Size / Pitch turns that clock.
//
//   Sparse   a ring of eight long lines (113 to 433 ms). What leaves one enters the next, and only a little leaks to the
//            neighbour, so a hit stays a handful of separate soft grains that wander round for seconds, while a held note
//            meets no resonance and stays clean.
//   Dense    a plate: dispersion, four diffusers a side, four coupled branches of moving all-pass, delay, loss, two
//            all-passes and a second delay, read at 16 places. Dense after some 15 ms.
//   Diffuse  sixteen taps that get louder one after the other, smeared by long all-passes, into an eight-line network with
//            long all-passes in it. It swells for a third of a second or more before it fades: almost backwards.
//
// Each gives an early stereo pair (el, er) and ONE tail (m); the core makes left and right of the tail with two different
// all-pass pairs, so no steady note can lean to one side.
//
// SPDX-License-Identifier: MIT
#pragma once

#include "noct_dsp.h"

namespace noct {

struct TankCtl
{
    float rt = 3.0f;                             // seconds of core time
    float aLp = 1.0f, aHp = 0.001f;              // the TONE filters inside the loop
    float mod[8] = {};                           // where the modulation wants each delay to be, in ticks
    float keep = 1.0f;                           // hold: gain of a whole second (1 = for ever)
    bool hold = false, snap = false;
    float glide = 0.1f;
    float breath = 1.0f;                         // a small room has fewer tones to ring with, so it breathes a little deeper
};

struct Wave                                     // two slow sines that never line up: a breath in every tank, so nothing rings
{
    float p1, p2, r1, r2;
    float q1 = p1, q2 = p2;
    void reset() { p1 = q1; p2 = q2; }
    float run(float dt)
    {
        p1 += r1 * dt; p2 += r2 * dt;
        p1 -= std::floor(p1); p2 -= std::floor(p2);
        return 0.68f * std::sin(2.0f * kPi * p1) + 0.32f * std::sin(2.0f * kPi * p2);
    }
};
constexpr float kDt = (float)kCtl / kCoreHz;

// the gain that makes `sec` of delay lose its share of 60 dB in rt, or keep all of it in a hold
inline float lapGain(const TankCtl& c, float sec, float fit) { return c.hold ? (c.keep >= 1.0f ? 1.0f : std::pow(c.keep, sec)) : std::pow(10.0f, -3.0f * sec * fit / c.rt); }
// an all-pass inside a loop rings by itself: never longer than the decay that is wanted
inline float apCap(float g, float sec, float rt) { return std::min(g, std::pow(10.0f, -3.0f * sec / (0.75f * rt))); }

struct Watch                                    // recompute the gains only when something moved
{
    float rt = -1.0f, keep = -1.0f; bool hold = false;
    bool moved(const TankCtl& c)
    {
        if (!c.snap && c.hold == hold && c.keep == keep && std::fabs(c.rt - rt) < 0.0015f * rt) return false;
        rt = c.rt; keep = c.keep; hold = c.hold;
        return true;
    }
};

// ---- Sparse ----------------------------------------------------------------------------------------------------------
struct Sparse
{
    static constexpr int N = 8;
    Line ln[N];
    Ap puff[N], soft[2][2];
    ApTap mv[N];
    Loss loss[N], out[N];                         // out: a grain heard late in its lap is as quiet as the lap's loss up to there
    Wave wv[N] = { { 0.0f, 0.3f, 0.43f, 0.171f }, { 0.13f, 0.8f, 0.57f, 0.117f }, { 0.29f, 0.1f, 0.38f, 0.213f }, { 0.41f, 0.6f, 0.66f, 0.149f },
                   { 0.53f, 0.45f, 0.49f, 0.191f }, { 0.66f, 0.95f, 0.35f, 0.131f }, { 0.79f, 0.2f, 0.62f, 0.227f }, { 0.91f, 0.7f, 0.53f, 0.103f } };
    Watch seen;
    float hp = 0.001f, lp = 1.0f, mix = 1.0f;
    static constexpr float kMs[N] = { 433.0f, 199.0f, 331.0f, 113.0f, 379.0f, 241.0f, 167.0f, 283.0f }, kPuff[N] = { 3.1f, 5.3f, 2.3f, 6.7f, 4.1f, 7.9f, 3.7f, 5.9f };
    static constexpr float kLap = 0.268f;
    int tp[N] = {};
    void want(Arena& m)
    {
        for (int i = 0; i < N; ++i) { m.ms(ln[i], kMs[i] + 8.0); m.ms(puff[i].l, 9.0); }
        for (auto& c : soft) for (auto& a : c) m.ms(a.l, 8.0);
    }
    void prepare()
    {
        static const float t[N] = { 181.0f, 23.0f, 97.0f, 7.0f, 277.0f, 43.0f, 131.0f, 71.0f };        // where each line is heard
        static const float s[2][2] = { { 1.9f, 4.7f }, { 1.9f, 4.7f } };
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 2; ++k) soft[c][k].set(s[c][k], 0.30f);
        for (int i = 0; i < N; ++i)
        {
            puff[i].set(kPuff[i], 0.18f);
            tp[i] = (int)(t[i] * 0.001f * kCoreHz);
            loss[i].clear(); wv[i].reset(); mv[i].snap(base(i));
        }
        seen = Watch();
    }
    float base(int i) const { return kMs[i] * 0.001f * kCoreHz; }
    void control(const TankCtl& c)
    {
        for (int i = 0; i < N; ++i) mv[i].ctl(base(i) + 4.0f * wv[i].run(kDt) + c.mod[i]);
        if (seen.moved(c)) for (int i = 0; i < N; ++i) { loss[i].g = lapGain(c, (kMs[i] + kPuff[i]) * 0.001f, 1.0f); out[i].g = lapGain(c, (float)tp[i] / kCoreHz, 1.0f); }
        for (int i = 0; i < N; ++i) { loss[i].ctl(c.snap, c.glide); out[i].ctl(c.snap, c.glide); }
        lp = c.aLp; hp = c.aHp;
    }
    void run(float l, float r, float feed, float shim, float& el, float& er, float& m)
    {
        float v[N];
        for (int i = 0; i < N; ++i) v[i] = puff[i].run(loss[i].run(mv[i].read(ln[i]), lp, hp, mix));
        // a small turn between neighbours: the grains multiply slowly, no energy is made or lost
        const float cs = 0.9864f, sn = 0.1644f;
        for (int i = 0; i < N; i += 2) { const float a = v[i], b = v[i + 1]; v[i] = cs * a - sn * b; v[i + 1] = sn * a + cs * b; }
        const float xl = soft[0][1].run(soft[0][0].run(l)) * feed, xr = soft[1][1].run(soft[1][0].run(r)) * feed;
        static const float si[N] = { 1, -1, 1, 1, -1, 1, -1, -1 }, in[N] = { 1.15f, -0.83f, 0.83f, 1.15f, -1.15f, 0.83f, -0.83f, -1.15f };      // four strong grains a hit and four softer ones
        float t = 0.0f;
        for (int i = 0; i < N; ++i) t += out[i].plain(ln[i].at(tp[i])) * si[i];
        for (int i = 0; i < N; ++i) { const int j = (i + N - 1) & (N - 1); ln[i].put(clampf(v[j] + in[i] * (i & 1 ? xr : xl) + (i & 2 ? -shim : shim), -8.0f, 8.0f)); }
        m = 0.60f * t; el = 0.60f * xl; er = 0.60f * xr;                   // the first grain stands where the sound stands
    }
};

// ---- Dense -----------------------------------------------------------------------------------------------------------
struct Dense
{
    static constexpr int kDisp = 12;
    Line la[4], lb[4], lc[4], d1[4], d2[4];
    Ap dif[2][4];
    ApTap mv[4];
    Loss loss[4], rest[4];                        // most of the loss right after the first delay
    static constexpr float kFirst = 0.9f, kLap = 0.276f;
    Wave wv[4] = { { 0.0f, 0.3f, 0.41f, 0.173f }, { 0.25f, 0.8f, 0.53f, 0.119f }, { 0.55f, 0.1f, 0.36f, 0.211f }, { 0.8f, 0.6f, 0.61f, 0.151f } };
    float x1[2][kDisp + 1] = {}, da[2] = { -0.9f, -0.8f }, fb[4] = {}, ga = 0.55f, gb = 0.46f, gc = 0.55f, hp = 0.001f, lp = 1.0f, mix = 1.0f;
    int nb[4] = {}, nc[4] = {}, n1[4] = {}, n2[4] = {}, tp[4][4] = {};
    Watch seen;
    static constexpr float kA[4] = { 23.9f, 31.7f, 27.1f, 35.3f }, kB[4] = { 61.3f, 50.9f, 68.9f, 56.3f }, kC[4] = { 17.3f, 22.9f, 14.9f, 19.7f };
    static constexpr float k1[4] = { 79.7f, 97.3f, 88.3f, 74.9f }, k2[4] = { 93.1f, 67.9f, 59.3f, 83.9f };

    void want(Arena& m)
    {
        for (int i = 0; i < 4; ++i) { m.ms(la[i], kA[i] + 8.0); m.ms(lb[i], kB[i]); m.ms(lc[i], kC[i]); m.ms(d1[i], k1[i]); m.ms(d2[i], k2[i]); }
        for (auto& c : dif) for (auto& a : c) m.ms(a.l, 17.0);
    }
    void prepare()
    {
        const float ms = 0.001f * kCoreHz;
        static const float dl[4] = { 4.31f, 5.93f, 10.9f, 15.3f };
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 4; ++i) dif[c][i].set(dl[i], i < 2 ? 0.74f : 0.66f);
        static const float t[4][4] = { { 1.7f, 33.1f, 11.9f, 58.3f }, { 5.3f, 47.9f, 23.7f, 41.1f }, { 3.1f, 39.7f, 17.3f, 36.7f }, { 8.9f, 29.3f, 7.1f, 49.3f } };
        for (int i = 0; i < 4; ++i)
        {
            nb[i] = (int)(kB[i] * ms); nc[i] = (int)(kC[i] * ms); n1[i] = (int)(k1[i] * ms); n2[i] = (int)(k2[i] * ms);
            for (int k = 0; k < 4; ++k) tp[i][k] = std::max(1, (int)(t[i][k] * ms));
            wv[i].reset(); mv[i].snap(kA[i] * ms); loss[i].clear(); rest[i].clear(); fb[i] = 0.0f;
        }
        const float g0 = 0.00075f * kCoreHz, g1 = 0.00022f * kCoreHz;       // highs arrive about 6 ms before the lows
        da[0] = -(g0 - 1.0f) / (g0 + 1.0f); da[1] = -(g1 - 1.0f) / (g1 + 1.0f);
        std::memset(x1, 0, sizeof x1);
        seen = Watch();
    }
    void control(const TankCtl& c)
    {
        for (int i = 0; i < 4; ++i) mv[i].ctl(kA[i] * 0.001f * kCoreHz + 8.0f * c.breath * wv[i].run(kDt) + c.mod[i]);
        if (seen.moved(c))
        {
            const float rt = c.hold ? 99.0f : c.rt;
            for (int i = 0; i < 4; ++i)
            {
                const float sec = (kA[i] + kB[i] + kC[i] + k1[i] + k2[i]) * 0.001f, o = 0.9f * std::log2(rt / 0.52f), fit = 1.055f + 0.015f * std::exp(-o * o);
                loss[i].g = lapGain(c, sec * kFirst, fit); rest[i].g = lapGain(c, sec * (1.0f - kFirst), fit);
            }
            gaTo = apCap(0.55f, 0.030f, rt); gbTo = apCap(0.46f, 0.059f, rt); gcTo = apCap(0.55f, 0.019f, rt);
        }
        const float q = c.snap ? 1.0f : 0.08f;
        ga += q * (gaTo - ga); gb += q * (gbTo - gb); gc += q * (gcTo - gc);
        for (int i = 0; i < 4; ++i) { loss[i].ctl(c.snap, c.glide); rest[i].ctl(c.snap, c.glide); }
        lp = c.aLp; hp = c.aHp;
    }
    float gaTo = 0.55f, gbTo = 0.46f, gcTo = 0.55f;
    void run(float l, float r, float feed, float shim, float& el, float& er, float& m)
    {
        float in[2] = { l, r };
        for (int c = 0; c < 2; ++c)
        {
            float x = in[c], *s = x1[c];
            for (int k = 0; k < kDisp; ++k) { const float a = da[k < 6 ? 0 : 1], y = a * (x - s[k + 1]) + s[k]; s[k] = x; x = y; }
            s[kDisp] = x;
            for (auto& a : dif[c]) x = a.run(x);
            in[c] = x;
        }
        el = 0.33f * in[0]; er = 0.33f * in[1];
        const float il = in[0] * feed, ir = in[1] * feed;
        const float p = fb[0] + fb[1], q = fb[0] - fb[1], u = fb[2] + fb[3], v = fb[2] - fb[3];
        const float w[4] = { 0.5f * (p + u) + il + shim, 0.5f * (q + v) + ir - shim, 0.5f * (p - u) + il + shim, 0.5f * (q - v) + ir + shim };
        float t = 0.0f;
        for (int i = 0; i < 4; ++i)
        {
            float z = mv[i].read(la[i]), b = w[i] + ga * z;
            la[i].put(b); b = z - ga * b;
            const float o1 = d1[i].at(n1[i]);
            t += (i & 1 ? -1.0f : 1.0f) * d1[i].at(tp[i][0]) + d1[i].at(tp[i][1]) - d2[i].at(tp[i][2]) + (i & 2 ? -1.0f : 1.0f) * d2[i].at(tp[i][3]);
            d1[i].put(b);
            b = loss[i].run(o1, lp, hp, mix);
            z = lb[i].at(nb[i]); b += gb * z; lb[i].put(b); b = z - gb * b;
            z = lc[i].at(nc[i]); b += gc * z; lc[i].put(b); b = z - gc * b;
            fb[i] = rest[i].plain(d2[i].at(n2[i]));
            d2[i].put(clampf(b, -8.0f, 8.0f));
        }
        m = 0.35f * t;
    }
};

// ---- Diffuse ---------------------------------------------------------------------------------------------------------
struct Diffuse
{
    static constexpr int kTaps = 16;
    Line sw[2], ln[8], ap[8];
    Ap dif[2][4];
    ApTap mv[8];
    Loss loss[8];
    Wave wv[8] = { { 0.0f, 0.3f, 0.43f, 0.171f }, { 0.13f, 0.8f, 0.57f, 0.117f }, { 0.29f, 0.1f, 0.38f, 0.213f }, { 0.41f, 0.6f, 0.66f, 0.149f },
                   { 0.53f, 0.45f, 0.49f, 0.191f }, { 0.66f, 0.95f, 0.35f, 0.131f }, { 0.79f, 0.2f, 0.62f, 0.227f }, { 0.91f, 0.7f, 0.53f, 0.103f } };
    static constexpr float kN[8] = { 88.7f, 100.9f, 115.3f, 131.9f, 146.3f, 163.1f, 180.7f, 201.1f }, kP[8] = { 43.7f, 59.3f, 36.7f, 69.7f, 51.7f, 77.3f, 33.1f, 63.1f };
    static constexpr float kLap = 0.196f;
    int na[8] = {}, tap[2][2][kTaps] = {};
    float tg[kTaps] = {}, g = 0.6f, gTo = 0.6f, dg = 0.6f, hp = 0.001f, lp = 1.0f, mix = 1.0f, buildAt = 0.0f, xf = 1.0f, xs = 0.0f, xInc = 0.0f;
    bool fading = false;
    Watch seen;
    // how long it swells, in seconds of core time
    static float buildSec(float rt) { return clampf(0.10f + 0.14f * rt, 0.15f, 0.70f); }
    void want(Arena& m)
    {
        for (int i = 0; i < 8; ++i) { m.ms(ln[i], kN[i] + 8.0); m.ms(ap[i], kP[i]); }
        for (int c = 0; c < 2; ++c) { m.ms(sw[c], 880.0); for (auto& a : dif[c]) m.ms(a.l, 60.0); }
    }
    void place(int set, float sec)
    {
        static const float jit[kTaps] = { 0.21f, -0.17f, 0.33f, -0.29f, 0.11f, 0.37f, -0.23f, 0.07f, -0.35f, 0.27f, -0.05f, 0.31f, -0.13f, 0.19f, -0.27f, 0.03f };
        for (int c = 0; c < 2; ++c) for (int k = 0; k < kTaps; ++k) tap[set][c][k] = std::min(sw[c].mask - 2, (int)(sec * kCoreHz * ((float)k + 0.5f + jit[k]) / (float)kTaps) + 1);
    }
    void prepare()
    {
        static const float dl[4] = { 7.3f, 19.3f, 33.7f, 53.9f };                     // the same on both sides, so no note leans
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 4; ++k) dif[c][k].set(dl[k], 0.62f);
        float e = 0.0f;
        for (int k = 0; k < kTaps; ++k) { tg[k] = std::pow(((float)k + 0.5f) / (float)kTaps, 1.6f); e += tg[k] * tg[k]; }
        for (int k = 0; k < kTaps; ++k) tg[k] *= (k % 3 == 1 ? -1.0f : 1.0f) / std::sqrt(e);
        for (int i = 0; i < 8; ++i) { na[i] = (int)(kP[i] * 0.001f * kCoreHz); wv[i].reset(); mv[i].snap(kN[i] * 0.001f * kCoreHz); loss[i].clear(); }
        fading = false; xf = 1.0f; buildAt = 0.0f; seen = Watch();
    }
    void control(const TankCtl& c, float build)
    {
        for (int i = 0; i < 8; ++i) mv[i].ctl(kN[i] * 0.001f * kCoreHz + 7.0f * wv[i].run(kDt) + c.mod[i]);
        if (seen.moved(c))
        {
            const float rt = c.hold ? 99.0f : c.rt;
            for (int i = 0; i < 8; ++i) loss[i].g = lapGain(c, (kN[i] + kP[i]) * 0.001f, 1.033f + 0.36f * clampf((1.7f - rt) / 1.1f, 0.0f, 1.0f) + 0.24f * clampf((0.90f - rt) / 0.30f, 0.0f, 1.0f));
            gTo = apCap(0.55f, 0.044f, rt); dgTo = apCap(0.62f, 0.056f, rt);
        }
        const float q = c.snap ? 1.0f : 0.08f;
        g += q * (gTo - g); dg += q * (dgTo - dg);
        for (auto& a : dif) for (auto& b : a) b.g = dg;
        for (auto& l : loss) l.ctl(c.snap, c.glide);
        lp = c.aLp; hp = c.aHp;
        if (c.snap || buildAt == 0.0f) { place(0, build); place(1, build); buildAt = build; fading = false; xf = 1.0f; }
        if (fading) { xf += kDt / 0.06f; if (xf >= 1.0f) { fading = false; std::memcpy(tap[0], tap[1], sizeof tap[0]); } }
        if (!fading && std::fabs(build - buildAt) > 0.004f) { place(1, build); buildAt = build; fading = true; xf = 0.0f; }
        xs = xf; xInc = fading ? 1.0f / (0.06f * kCoreHz) : 0.0f;
    }
    float dgTo = 0.62f;
    void run(float l, float r, float feed, float shim, float& el, float& er, float& m)
    {
        float x[2] = { l, r }, v[8];
        const float t1 = fading ? smooth01(xs) : 0.0f, t0 = 1.0f - t1;
        xs += xInc;
        for (int c = 0; c < 2; ++c)
        {
            sw[c].put(x[c]);
            float s = 0.0f;
            if (fading) for (int k = 0; k < kTaps; ++k) s += tg[k] * (t0 * sw[c].at(tap[0][c][k]) + t1 * sw[c].at(tap[1][c][k]));
            else for (int k = 0; k < kTaps; ++k) s += tg[k] * sw[c].at(tap[0][c][k]);
            for (auto& a : dif[c]) s = a.run(s);
            x[c] = s;
        }
        el = 0.45f * x[0]; er = 0.45f * x[1];
        x[0] *= feed; x[1] *= feed;
        for (int i = 0; i < 8; ++i)
        {
            float y = loss[i].run(mv[i].read(ln[i]), lp, hp, mix);
            const float z = ap[i].at(na[i]);
            y += g * z; ap[i].put(y); v[i] = z - g * y;
        }
        m = 0.42f * (v[0] - v[1] + v[2] + v[3] - v[4] + v[5] - v[6] - v[7]);
        for (int h = 1; h < 8; h <<= 1)
            for (int i = 0; i < 8; i += h * 2)
                for (int j = i; j < i + h; ++j) { const float p = v[j], q = v[j + h]; v[j] = p + q; v[j + h] = p - q; }
        static const float in[8] = { 1, 1, -1, 1, 1, -1, -1, -1 };
        for (int i = 0; i < 8; ++i) ln[i].put(clampf(v[i] * 0.35355339f + in[i] * (i & 1 ? x[1] : x[0]) + (i & 2 ? -shim : shim), -8.0f, 8.0f));
    }
};

}  // namespace noct
