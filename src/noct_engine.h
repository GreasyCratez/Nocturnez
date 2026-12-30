// noct_engine.h - Nocturnez: the core on its own clock, and everything round it.
//
//   in --+---------------------------------------------------------------------------------------- dry --------------+--> out
//        |                                                                                                           |
//        +- Glimmer - Drive pre - Pre-Delay - [onto the core's clock] -> CORE -> [back] - Drive post - High Cut      |
//                                                                                    (low pass) - Low Cut - Duck - Width
//   CORE, one tick at a time, 30 kHz x 2^(semitones / 12):
//        low cut -+- shimmer (input) -+-> [ Sparse | Dense | Diffuse ] --- tail ---+-> two all-pass pairs -> left, right
//                 |                   |        ^ High Cut (regen), Low Cut in the loop
//                 |                   +--------+--- shimmer (regen): shifted, back into the loop -+
//
// The one idea: Size / Pitch does nothing but turn the core's clock. A faster clock is a smaller room, and what already
// rings in it plays faster, so it rises like a tape. Nothing shifts the pitch of the tail afterwards. Length is kept in
// seconds and the TONE corners in Hz: they are worked out again for the clock of the moment.
//
// Control runs every 32 host samples on the engine's own counter, and every 32 ticks inside the core: blocks of any size
// give the same samples. One block of memory, taken in the constructor. Nothing is allocated, locked or logged in process().
//
// SPDX-License-Identifier: MIT
#pragma once

#include "noct_params.h"
#include "noct_tanks.h"

namespace noct {

struct Clock { bool playing = false; double ppq = 0.0, bpm = 120.0; };          // the song, at the first sample of a block

// ---- the core ----------------------------------------------------------------------------------------------------------
struct CoreSet                                   // what the host side asks for; times and Hz are in the core's own time
{
    float rt = 3.0f, build = 0.6f, aLp = 1.0f, aHp = 0.001f, ratio = 2.0f, breath = 1.0f, shimmer = 0.0f, modRate = 1.0f, modTicks = 0.0f, env = 0.0f;
    int texture = 1, shape = 0;
    bool regen = true, hold = false, feed = true, snap = false;
    bool bend = false; float crush = 0, leak = 0, ice = 0, owl = 0; int clock = 0;
};

// one period of a modulation shape, -1 .. 1, starting at the middle or the top edge
inline float shapeAt(int shape, float ph, uint32_t turn)
{
    ph -= std::floor(ph);
    switch (shape)
    {
        case kTri: return ph < 0.25f ? 4.0f * ph : (ph < 0.75f ? 2.0f - 4.0f * ph : 4.0f * ph - 4.0f);
        case kSquare: return ph < 0.5f ? 1.0f : -1.0f;
        case kRamp: return 2.0f * ph - 1.0f;
        case kSaw: return 1.0f - 2.0f * ph;
        default: { uint32_t h = turn * 2654435761u + 0x9e37u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; h *= 3266489917u; h ^= h >> 16; return (float)(h >> 8) * (2.0f / 16777216.0f) - 1.0f; }
    }
}

class Core
{
public:
    void want(Arena& m)
    {
        sparse_.want(m); dense_.want(m); diffuse_.want(m);
        m.ms(ring_, 345.0); m.ms(tape_, 1050.0);
        for (auto& c : out_) for (auto& a : c) m.ms(a.l, 12.5);
        for (auto& a : shAp_) m.ms(a.l, 45.0);
    }
    void reset()                                  // the arena is already zero
    {
        sparse_.prepare(); dense_.prepare(); diffuse_.prepare();
        static const float o[2][2] = { { 3.11f, 8.77f }, { 4.43f, 7.02f } };
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 2; ++i) out_[c][i].set(o[c][i], 0.6f);
        shAp_[0].set(29.3f, 0.6f); shAp_[1].set(43.7f, 0.6f);
        shift_.reset(); shIn_.clear(); shHp_.clear(); leakHp_.clear(); leakLp_.clear(); clockLp_[0].clear(); clockLp_[1].clear();
        shLp_ = hp_[0] = hp_[1] = tail_ = slowTail_ = 0.0f; gov_ = keep_ = 1.0f; ratio_ = 0.0f; from_ = true; srcMix_ = 1.0f; tick_ = 0; first_ = true;
        for (int i = 0; i < 3; ++i) { quiet_[i] = 1 << 20; pow_[i] = 0.0f; fresh_[i] = true; rtOf_[i] = 1.2f; }
        phase_ = 0.0f; turn_ = 7u; for (float& q : modS_) q = 0.0f; for (float& q : modT_) q = 0.0f;
        rng_ = Rng(0x77b1a3u); iceOn_ = false; iceG_ = 0.0f; icePos_ = 0; iceLen_ = 1000; owlPos_ = 0; crEnv_ = 0.0f; held_[0] = held_[1] = 0.0f; heldN_ = 0; clockNow_ = 0;
    }
    CoreSet s;
    float tailRms() const { return rms_; }
    void restartPhase() { phase_ = 0.0f; }

    void tick(float inL, float inR, float& outL, float& outR)
    {
        if (tick_ == 0) control();
        tick_ = (tick_ + 1) & (kCtl - 1);
        float x[2] = { inL, inR };
        const float open = open_.run();
        for (int c = 0; c < 2; ++c) { hp_[c] += aIn_ * (x[c] - hp_[c]); x[c] = (x[c] - hp_[c]) * open * gov_; }

        // shimmer: what goes in once, or what the tank gave a moment ago, shifted
        float back = 0.0f;
        const float sg = shG_.run();
        if (shOn_)
        {
            const float y = shift_.run(ring_, ratio_);
            shLp_ += shLpA_ * (y - shLp_);
            back = shAp_[1].run(shAp_[0].run(shHp_.hp(shLp_))) * sg;
        }
        const float src = 0.5f * (x[0] + x[1]);
        if (from_) back *= gov_;
        else { x[0] += back; x[1] += back; back = 0.0f; }
        if (bent_)
        {
            const float lk = leakG_.run();
            if (lk > 0.0f) { const float y = ring_.at(1) * leakDrive_; back += leakLp_.lp(leakHp_.hp(y / (1.0f + std::fabs(y)))) * lk * gov_; }
        }

        float el = 0.0f, er = 0.0f, m = 0.0f;
        const float mix = mix_.run();
        for (int k = 0; k < 3; ++k)
        {
            const float f = feed_[k].run(), snd = send_[k].run();
            if (!runs(k)) continue;
            float a = 0.0f, b = 0.0f, t = 0.0f;
            if (k == kSparse) { sparse_.mix = mix; sparse_.run(x[0] * snd, x[1] * snd, f, back * snd, a, b, t); }
            else if (k == kDense) { dense_.mix = mix; dense_.run(x[0] * snd, x[1] * snd, f, back * snd, a, b, t); }
            else { diffuse_.mix = mix; diffuse_.run(x[0] * snd, x[1] * snd, f, back * snd, a, b, t); }
            pow_[k] += t * t + a * a + b * b;
            el += a; er += b; m += t;
        }
        tail_ += m * m;
        srcMix_ += clampf((from_ ? 1.0f : 0.0f) - srcMix_, -kFeedStep, kFeedStep);          // the tape hears no join when Shim Type moves
        ring_.put(shIn_.lp(src + srcMix_ * (m - src)));
        float l = m + el, r = m + er;
        if (bent_) bend(m, l, r);
        outL = out_[0][1].run(out_[0][0].run(l)); outR = out_[1][1].run(out_[1][0].run(r));
    }

private:
    static constexpr int kSleepTicks = 420;
    bool runs(int t) const { return quiet_[t] <= kSleepTicks; }
    // How hard a tank is driven: what piles up in it grows with decay over lap, so it is fed that much less and stays about as
    // loud as the sound itself at every Length and Size (measured in tests, "level").
    static float drive(int t, float rt)
    {
        static const float g[3] = { 1.27f, 1.47f, 2.42f }, lap[3] = { Sparse::kLap, Dense::kLap, Diffuse::kLap }, least[3] = { 2.2f, 2.2f, 0.5f };
        return g[t] * std::pow(lap[t] / std::max(rt, least[t]), 0.44f);
    }

    void control()
    {
        const bool snap = first_ || s.snap;
        const float fast = snap ? 1.0f : 1.0f - std::exp(-kDt / 0.010f), slow = snap ? 1.0f : 1.0f - std::exp(-kDt / 0.050f);
        auto ramp = [&](Ramp& r, float target, float a) { if (snap) r.snap(target); else r.ctl(target, a); };
        aIn_ = std::min(0.4f, s.aHp + lpCoef(10.0f, kCoreHz));

        // the modulation of the delays: every line on its own place of the wave, edges rounded so that nothing jumps
        phase_ += s.modRate * kDt;
        if (phase_ >= 1.0f) { const float n = std::floor(phase_); phase_ -= n; turn_ += (uint32_t)n; }
        TankCtl c;
        const float round = 1.0f - std::exp(-kDt / 0.014f);
        for (int i = 0; i < 8; ++i)
        {
            const float ph = phase_ + 0.125f * (float)((i * 3) & 7);
            const float w = s.shape == kEnv ? (i & 1 ? -s.env : s.env) : shapeAt(s.shape, ph, turn_ * 8u + (uint32_t)(i * 5) + (ph >= 1.0f ? 8u : 0u));
            const float to = s.modTicks * w;
            modS_[i] = snap ? to : modS_[i] + round * (to - modS_[i]);
            modT_[i] = snap ? to : modT_[i] + round * (modS_[i] - modT_[i]);
            c.mod[i] = modT_[i];
        }

        // held: no loss at all, until new sound has filled the tank; then the oldest makes room for it
        rms_ = std::sqrt(tail_ / (float)kCtl);
        slowTail_ += 0.012f * (tail_ / (float)kCtl - slowTail_);
        const float have = std::sqrt(slowTail_);
        keep_ = have > kFull ? std::max(0.02f, 1.0f - 6.0f * (have / kFull - 1.0f)) : 1.0f;
        const float g = rms_ > 0.50f ? 0.50f / rms_ : 1.0f;                     // too much in the tank: the feeding goes down, never the tail
        gov_ += (g < gov_ ? 0.3f : 0.01f) * (g - gov_);
        tail_ = 0.0f;
        ramp(mix_, s.hold ? 0.0f : 1.0f, fast);
        ramp(open_, s.feed ? 1.0f : 0.0f, fast);

        const int cur = std::min(2, std::max(0, s.texture));
        const float rtFeed = s.hold ? std::max(s.rt, cur == kSparse ? 12.0f : (cur == kDense ? 36.0f : 24.0f)) : s.rt;
        for (int t = 0; t < 3; ++t)
        {
            const bool on = t == cur;
            const float goal = on ? s.rt : std::min(s.rt, 1.4f);
            rtOf_[t] = snap || (on && std::fabs(goal / rtOf_[t] - 1.0f) < 0.001f) ? goal : rtOf_[t] * std::pow(goal / rtOf_[t], slow);
            ramp(feed_[t], on ? drive(t, rtFeed) : 0.0f, fast);
            ramp(send_[t], on ? 1.0f : 0.0f, fast);
            if (on) quiet_[t] = 0;
            else if (quiet_[t] <= kSleepTicks) quiet_[t] = pow_[t] > 1.0e-11f ? 0 : quiet_[t] + 1;
            pow_[t] = 0.0f;
            if (!runs(t)) { fresh_[t] = true; continue; }
            c.snap = snap || fresh_[t]; fresh_[t] = false; c.glide = 1.0f - std::exp(-kDt / 0.012f);
            c.rt = rtOf_[t]; c.hold = s.hold && on; c.keep = keep_; c.breath = s.breath;
            c.aLp = s.aLp; c.aHp = s.aHp;
            if (t == kSparse) sparse_.control(c);
            else if (t == kDense) dense_.control(c);
            else diffuse_.control(c, s.build);
        }

        // --- shimmer ---
        static const float lap[3] = { Sparse::kLap, Dense::kLap, Diffuse::kLap }, trim[3] = { 0.49f, 0.62f, 0.88f };
        const float lapLoss = clampf(1.0f - std::pow(10.0f, -6.0f * lap[cur] / s.rt), 1.0e-4f, 1.0f);
        const bool change = s.ratio != ratio_ || s.regen != from_;
        const float amt = s.shimmer <= 0.0f || change || (s.hold && s.regen) ? 0.0f : std::pow(s.shimmer, 1.25f);
        ramp(shG_, amt * (s.regen ? 1.25f * trim[cur] * std::sqrt(lapLoss) : 1.1f), fast);
        if (snap || (change && shG_.next < 1.0e-5f))
        {
            ratio_ = s.ratio; from_ = s.regen;
            if (snap) { shG_.snap(0.0f); srcMix_ = from_ ? 1.0f : 0.0f; }
            const float top = ratio_ > 1.05f ? std::min(5200.0f, 9000.0f / ratio_) : 5000.0f;         // soft-edged
            shIn_.set(top, 0.6f, kCoreHz); shLpA_ = lpCoef(ratio_ > 0.95f ? 7000.0f : 4200.0f, kCoreHz);
            shHp_.set(ratio_ > 1.05f ? 150.0f : 60.0f, 0.7071f, kCoreHz);
        }
        shOn_ = shG_.next > 0.0f || !shG_.still();
        bentControl(snap, lapLoss, cur);
        first_ = false;
    }

    void bentControl(bool snap, float lapLoss, int cur)
    {
        auto ramp = [&](Ramp& r, float target) { if (snap) r.snap(target); else r.ctl(target, 0.08f); };
        const bool on = s.bend;
        ramp(leakG_, on && !s.hold ? s.leak * (cur == kSparse ? 0.06f : 0.095f) * std::sqrt(lapLoss) : 0.0f);
        leakDrive_ = 3.0f + 26.0f * s.leak;
        ramp(crush_, on ? s.crush : 0.0f); ramp(iceMix_, on ? s.ice : 0.0f); ramp(owl_, on ? s.owl : 0.0f);
        const int want = on ? s.clock : 0;                                                     // fade out, change, fade in
        ramp(clockG_, want == clockNow_ && want > 0 ? 1.0f : 0.0f);
        if (snap || clockG_.next < 1.0e-5f) clockNow_ = want;
        if (snap) clockG_.snap(want > 0 ? 1.0f : 0.0f);
        const bool was = bent_;
        bent_ = on || clockNow_ > 0 || !leakG_.off() || !crush_.off() || !iceMix_.off() || !owl_.off() || !clockG_.off();
        if (!bent_) { iceOn_ = false; return; }
        if (!was) { leakHp_.set(190.0f, 0.7071f, kCoreHz); leakLp_.set(2400.0f, 0.7071f, kCoreHz); for (auto& f : clockLp_) f.set(9000.0f, 0.7071f, kCoreHz); }
        if (!iceOn_ && s.ice > 0.0f && rng_.uni() < kDt * (0.7f + 3.3f * s.ice))
        {
            iceOn_ = true; icePos_ = 0; iceLen_ = (int)((0.055f + 0.19f * rng_.uni()) * kCoreHz);
            iceTurns_ = 2 + (int)(rng_.uni() * (2.0f + 6.0f * s.ice)); iceFrom_ = tape_.w;
        }
    }

    void bend(float m, float& l, float& r)
    {
        const float ic = iceMix_.run(), ow = owl_.run(), cr = crush_.run(), ck = clockG_.run();
        float add = 0.0f, keep = 1.0f;
        tape_.put(m);
        if (ow > 0.0f)
        {   // two heads read the tape backwards, half a turn apart
            const int len = (int)(0.42f * kCoreHz);
            float y = 0.0f;
            for (int h = 0; h < 2; ++h)
            {
                const int p = (owlPos_ + h * len / 2) % len;
                const float u = (float)p / (float)len, w = u < 0.5f ? 2.0f * u : 2.0f - 2.0f * u;
                y += tape_.at(2 * p + 1) * std::sqrt(w);
            }
            owlPos_ = (owlPos_ + 1) % len;
            add += y * ow; keep *= 1.0f - 0.9f * ow;
        }
        if (iceOn_)
        {
            const float fd = 0.006f * kCoreHz, p = (float)icePos_, w = std::min(1.0f, std::min(p, (float)(iceLen_ - icePos_)) / fd);
            const float y = tape_.b[(iceFrom_ - iceLen_ + icePos_) & tape_.mask] * w;
            iceG_ += 0.006f * (1.0f - iceG_);
            add += y * ic * iceG_ * 1.1f; keep *= 1.0f - 0.85f * ic * iceG_;
            if (++icePos_ >= iceLen_) { icePos_ = 0; if (--iceTurns_ <= 0) iceOn_ = false; }
        }
        else iceG_ += 0.006f * (0.0f - iceG_);
        l = l * keep + add; r = r * keep + add;
        if (cr > 0.0f)
        {   // the converter loses its bits; steps follow the level, so a quiet tail is as torn as a loud one
            const float a = std::fabs(m);
            crEnv_ += (a > crEnv_ ? 0.01f : 0.0006f) * (a - crEnv_);
            const float st = (0.03f + 1.3f * cr * cr) * crEnv_ + 1.0e-6f, w = std::min(1.0f, cr * 6.0f);
            const float up = st * (1.0f + 0.5f * cr * cr); l += w * ((float)(int)(l / st) * up - l); r += w * ((float)(int)(r / st) * up - r);
        }
        if (clockNow_ > 0)
        {   // the clock divided: every second or fourth step is heard, the mirror tones stay
            if (heldN_ == 0) { held_[0] = l; held_[1] = r; }
            if (++heldN_ >= (clockNow_ == 1 ? 3 : 6)) heldN_ = 0;
            l = lerpf(l, clockLp_[0].lp(held_[0]), ck); r = lerpf(r, clockLp_[1].lp(held_[1]), ck);
        }
    }

    static constexpr float kFull = 0.22f;        // how loud a held tail may get, as RMS
    Sparse sparse_; Dense dense_; Diffuse diffuse_;
    Line ring_, tape_;
    Ap out_[2][2], shAp_[2];
    Shifter shift_;
    Svf shIn_, shHp_, leakHp_, leakLp_, clockLp_[2];
    Ramp feed_[3], send_[3], shG_, mix_, open_, leakG_, crush_, iceMix_, owl_, clockG_;
    Rng rng_;
    float shLp_ = 0, shLpA_ = 0.5f, hp_[2] = {}, aIn_ = 0.002f, tail_ = 0, slowTail_ = 0, rms_ = 0, gov_ = 1, keep_ = 1, ratio_ = 0, phase_ = 0, modS_[8] = {}, modT_[8] = {};
    float rtOf_[3] = {}, pow_[3] = {}, leakDrive_ = 3, iceG_ = 0, crEnv_ = 0, held_[2] = {};
    uint32_t turn_ = 0;
    int tick_ = 0, quiet_[3] = {}, icePos_ = 0, iceLen_ = 1000, iceTurns_ = 0, iceFrom_ = 0, owlPos_ = 0, heldN_ = 0, clockNow_ = 0;
    static constexpr float kFeedStep = 1.0f / (0.030f * kCoreHz);
    float srcMix_ = 1.0f;
    bool fresh_[3] = { true, true, true }, first_ = true, from_ = true, shOn_ = false, bent_ = false, iceOn_ = false;
};

// ---- the pedal -----------------------------------------------------------------------------------------------------------
class Engine
{
public:
    Engine()
    {
        core_.want(mem_);
        for (auto& p : pre_) mem_.add(p, 0.81 * kMaxFs);
        mem_.build();
    }
    void prepare(double sampleRate) { fs_ = (float)std::min(kMaxFs, std::max(16000.0, sampleRate)); reset(); }
    void reset()
    {
        mem_.clear(); core_.reset(); bridge_.clear();
        for (int c = 0; c < 2; ++c) { lpA_[c].clear(); lpB_[c].clear(); cut_[c].clear(); clipPre_[c].clear(); clipPost_[c].clear(); dcOut_[c] = 0.0f; }
        gIn_[0].clear(); gIn_[1].clear(); gHp_.clear(); gEnv_[0] = gEnv_[1] = gDc_ = 0.0f;
        tick_ = 0; first_ = true; env_ = modEnv_ = inPow_ = 0.0f; idle_ = 0; asleep_ = false; preFade_ = 1.0f; preFading_ = false;
        phase_ = 0.0f; turn_ = 3u; st_ = st1_ = 0.0f; r_ = rTo_ = kCoreHz / fs_; rInc_ = 0.0f; key_ = 0.0f; morphWas_ = -1.0f;
        seqPhase_ = 0.0; manual_ = false; manualAt_ = 0; shown_ = -1; wasRun_ = false; slipT_ = 0.0f; slipIn_ = 0.4f; slipSt_ = 0.0f; wowA_ = wowB_ = 0.0f; rng_ = Rng(0x51a7u);
        wowT_ = wowR_ = bentSt_ = manualPos_ = 0.0f; coreHzWas_ = kCoreHz; haveV_ = false; cutWas_ = lpWas_ = qWas_ = -1.0f; coreHz_ = kCoreHz;
    }

    // v: the plain parameter values for this block. taps, steps: counters of the two action keys.
    void process(const float* v, uint32_t restarts, uint32_t steps, float tappedSec, const Clock& song, const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        if (!haveV_ || std::memcmp(v_, v, sizeof(float) * kNumSound) != 0) { std::memcpy(v_, v, sizeof(float) * kNumSound); fresh_ = true; haveV_ = true; }
        const double beat = song.bpm / 60.0 / fs_;
        for (int i = 0; i < n; ++i)
        {
            if (tick_ == 0) control(restarts, steps, tappedSec, song.playing, song.ppq + beat * i, song.bpm);
            tick_ = (tick_ + 1) & (kCtl - 1);
            float l = inL[i], r = inR[i];
            if (dry_.still() && dry_.next == 1.0f && wetGate_.still() && (asleep_ || wetGate_.next == 0.0f))
            {   // bypassed, or nothing left to hear: the input, bit for bit
                if (!asleep_) { float a, b; wet(clean(l), clean(r), a, b); }
                else meter(clean(l), clean(r));
                outL[i] = l; outR[i] = r;
                continue;
            }
            l = clean(l); r = clean(r);
            float wl = 0.0f, wr = 0.0f;
            if (!asleep_) wet(l, r, wl, wr); else meter(l, r);
            const float d = dry_.run(), w = wetGate_.run(), bl = d * l, br = d * r;
            outL[i] = over(bl, w * (wl - dcOut_[0])); outR[i] = over(br, w * (wr - dcOut_[1]));
            if (asleep_) dcOut_[0] = dcOut_[1] = 0.0f;                          // nothing below 7 Hz comes out, not even from the soft top
            else { dcOut_[0] += dcA_ * (outL[i] - bl); dcOut_[1] += dcA_ * (outR[i] - br); }
        }
    }

    // the step that sounds, 1 .. 8, 0 = none (for the lights)
    int step() const { return shown_ + 1; }
    // how far the morph has moved, 0 .. 1: the knob and the held key together (for the moon)
    float morphNow() const { return morphWas_ < 0.0f ? 0.0f : morphWas_; }
    // for the tests
    size_t memoryBytes() const { return mem_.bytes(); }
    bool asleep() const { return asleep_; }
    float nowSemitones() const { return st_; }
    float coreHz() const { return coreHz_; }

private:
    static float clean(float x) { return x > -16.0f && x < 16.0f ? x : (x >= 16.0f ? 16.0f : (x <= -16.0f ? -16.0f : 0.0f)); }
    // The reverb on top of the dry sound: the sum bends over from 0.60 and the reverb never lifts it past 0.93; the dry sound
    // itself is never touched, however loud it is.
    static float over(float dry, float wet)
    {
        const float a = std::fabs(dry), knee = std::max(0.60f, a), sum = dry + wet;
        if (knee > 0.929f) return clampf(sum, -knee, knee);
        return softTop(sum, knee, 0.93f);
    }
    void meter(float l, float r)
    {
        const float q = std::max(std::fabs(l), std::fabs(r));
        env_ += (q > env_ ? envA_ : envR_) * (q - env_);
        modEnv_ += (q > modEnv_ ? mEnvA_ : mEnvR_) * (q - modEnv_);
        inPow_ += l * l + r * r;
    }

    // The sequencer: which of the lit steps sounds now. Off steps are left out, not rests. Fewer than two lit: no sequence.
    int sequence(const Settings& s, uint32_t restarts, uint32_t steps, float tapped, bool playing, double ppq, double bpm, float dt)
    {
        int lit[8], n = 0;
        for (int i = 0; i < 8; ++i) if (s.stepOn[i]) lit[n++] = i;
        if (first_) { restartsWas_ = restarts; stepsWas_ = steps; }
        const bool restart = restarts != restartsWas_, step = steps != stepsWas_;
        restartsWas_ = restarts; stepsWas_ = steps;
        if (s.run != wasRun_) { wasRun_ = s.run; seqPhase_ = 0.0; manual_ = false; }
        if (restart) { seqPhase_ = 0.0; manual_ = false; }
        if (n < 2) { manual_ = false; return -1; }
        if (!s.run)
        {   // by hand: every press is one step; turning Size / Pitch takes over again
            if (step) { manualAt_ = manual_ ? (manualAt_ + 1) % n : 0; manual_ = true; manualPos_ = s.pos; }
            if (manual_ && s.pos != manualPos_) manual_ = false;
            return manual_ ? lit[manualAt_ % n] : -1;
        }
        if (step) seqPhase_ = 0.0;                                    // while it runs, the key goes back to the first step
        if (s.stepQuarters > 0.0 && playing)
        {
            const double k = std::floor(ppq / s.stepQuarters + 1.0e-6);
            seqPhase_ = k - std::floor(k / n) * n;
            return lit[std::min(n - 1, (int)seqPhase_)];
        }
        const int at = lit[(int)seqPhase_ % n];
        const double sec = s.stepQuarters > 0.0 ? s.stepQuarters * 60.0 / std::max(20.0, bpm) : (double)(tapped > 0.0f ? tapped : s.stepSeconds);
        seqPhase_ += dt / sec;
        if (seqPhase_ >= n) seqPhase_ -= n * std::floor(seqPhase_ / n);
        return at;
    }

    // ---- once per 32 samples --------------------------------------------------------------------------------------
    void control(uint32_t restarts, uint32_t steps, float tapped, bool playing, double ppq, double bpm)
    {
        const float dt = (float)kCtl / fs_;
        const bool snap = first_;
        const float fast = snap ? 1.0f : 1.0f - std::exp(-dt / 0.010f), slow = snap ? 1.0f : 1.0f - std::exp(-dt / 0.040f);
        auto ramp = [&](Ramp& r, float target, float a) { if (snap) r.snap(target); else r.ctl(target, a); };
        if (snap) { envA_ = lpCoef(60.0f, fs_); envR_ = lpCoef(0.9f, fs_); mEnvA_ = lpCoef(28.0f, fs_); mEnvR_ = lpCoef(0.65f, fs_); dcA_ = lpCoef(7.0f, fs_); gEnvA_ = lpCoef(35.0f, fs_); gEnvR_ = lpCoef(3.0f, fs_); gDcA_ = lpCoef(20.0f, fs_); }

        // the morph: how far the nine knobs have moved to their other places
        const float mt = morphSec(v_[kMorphTime] * 0.01f), keyTo = v_[kMorphKey] > 0.5f ? 1.0f : 0.0f;
        if (snap) key_ = keyTo;
        else key_ = keyTo > key_ ? std::min(keyTo, key_ + dt / mt) : std::max(keyTo, key_ - dt / mt);
        const float amount = v_[kMorph] * 0.01f, morph = amount + (1.0f - amount) * smooth01(key_);
        if (fresh_ || morph != morphWas_) { s_ = settingsOf(v_, morph); fresh_ = false; morphWas_ = morph; }
        const Settings& s = s_;

        // --- the modulation, one wave for pitch and filter; the core runs its own for the delays ---
        phase_ += s.speed * dt;
        if (phase_ >= 1.0f) { const float k = std::floor(phase_); phase_ -= k; turn_ += (uint32_t)k; }
        const float level = clampf(1.6f * std::sqrt(std::max(0.0f, modEnv_ - 0.004f)), 0.0f, 1.0f);
        const float wave = s.shape == kEnv ? level : shapeAt(s.shape, phase_, turn_);
        const float depth = s.shape == kEnv ? envDepth(s.depth) : s.depth, bow = depth * std::fabs(depth);     // fine at the start of the knob

        // --- Size / Pitch: step or knob, modulation, quantize, glide -> the core's clock ---
        const int at = sequence(s, restarts, steps, tapped, playing, ppq, bpm, dt);
        shown_ = at;
        float pos = at >= 0 ? s.stepPos[at] : s.pos;
        if (s.target == kPitch) pos = clampf(pos - 0.5f * bow * wave, 0.0f, 1.0f);                       // the wave up = the pitch up
        const float goal = semitones(pos, s.quant, s.scale);
        const float ga = s.glide > 0.0f && !snap ? 1.0f - std::exp(-dt / (0.145f * s.glide)) : (snap ? 1.0f : 1.0f - std::exp(-dt / 0.0012f));
        st1_ = std::fabs(goal - st1_) < 1.0e-4f ? goal : st1_ + ga * (goal - st1_);
        st_ = st1_ == goal && std::fabs(goal - st_) < 2.0e-4f ? goal : st_ + ga * (st1_ - st_);
        float bent = 0.0f;
        if (s.bend && (s.wow > 0.0f || s.slip > 0.0f)) bent = tapeFaults(s, dt); else { slipT_ = slipSt_ = 0.0f; slipIn_ = 0.4f; }
        bentSt_ = snap || (bent == 0.0f && std::fabs(bentSt_) < 1.0e-4f) ? bent : bentSt_ + (1.0f - std::exp(-dt / 0.004f)) * (bent - bentSt_);
        const float hz = kCoreHz * std::pow(2.0f, clampf(st_ + bentSt_, -15.0f, 15.0f) * (1.0f / 12.0f));
        coreHz_ = hz;
        const float r = hz / fs_;
        if (snap) { r_ = r; rInc_ = 0.0f; } else { r_ = rTo_; rInc_ = (r - r_) * (1.0f / (float)kCtl); }
        rTo_ = r;
        cutSet_ = kernel_.pick(std::min(1.0f, fs_ / std::max(hz, coreHzWas_)));
        coreHzWas_ = hz;

        // --- the core's orders, in its own time ---
        const float k = hz / kCoreHz;
        CoreSet& c = core_.s;
        const bool ring = s.engage || s.trails;
        c.rt = ring ? s.rt * k : std::min(s.rt, 0.4f) * k;
        c.build = Diffuse::buildSec(s.rt); c.breath = clampf(k, 1.0f, 2.0f);
        c.texture = s.texture; c.shape = s.shape; c.regen = s.regen; c.shimmer = s.shimmer;
        c.ratio = std::pow(2.0f, kIntervalSt[s.interval] / 12.0f);
        c.hold = s.infinite && ring; c.feed = !s.infinite || s.infInput; c.snap = snap;
        const float hi = clampf(s.highPos + (s.target == kFilt ? -0.5f * bow * wave : 0.0f), 0.0f, 1.0f);   // the wave up = brighter
        hiNow_ = snap || std::fabs(hi - hiNow_) < 1.0e-4f ? hi : hiNow_ + 0.35f * (hi - hiNow_);
        c.aLp = s.lowpass || hiNow_ <= 0.004f ? 1.0f : lpCoef(highCutHz(hiNow_, false) * (s.texture == kDiffuse ? 1.4f : 1.0f) / k, kCoreHz);
        c.aHp = lpCoef(std::max(3.0f, 0.22f * s.lowHz) / k, kCoreHz);
        c.modRate = s.speed / k; c.env = level;
        // slower waves may move the delays further: the pitch sways about as much at every speed
        const float ms = s.target == kVerb ? 5.5f * bow / std::max(1.0f, 0.75f * s.speed) : 0.0f;
        c.modTicks = std::min(7.0f, std::fabs(ms)) * (ms < 0.0f ? -1.0f : 1.0f) * 0.001f * kCoreHz;
        c.bend = s.bend; c.crush = s.crush; c.leak = s.leak; c.ice = s.ice; c.owl = s.owl; c.clock = s.clock;

        // --- before and after the core ---
        const float pre = clampf(s.preMs, 0.0f, 800.0f) * 0.001f * fs_;
        if (snap) { preD_[0] = preD_[1] = (int)(pre + 0.5f) + 1; preAt_ = pre; preFading_ = false; }
        if (preFading_) { preFade_ += dt / 0.05f; if (preFade_ >= 1.0f) { preFading_ = false; preD_[0] = preD_[1]; } }
        if (!preFading_ && std::fabs(pre - preAt_) > 0.5f) { preD_[1] = (int)(pre + 0.5f) + 1; preAt_ = pre; preFading_ = true; preFade_ = 0.0f; }
        preS_ = preFade_; preInc_ = preFading_ ? 1.0f / (0.05f * fs_) : 0.0f;

        ramp(glHi_, s.glimmer == 1 ? 0.4f + 2.4f * s.glimGain : 0.0f, slow); ramp(glLo_, s.glimmer == 2 ? 0.3f + 1.9f * s.glimGain : 0.0f, slow);
        glOn_ = !glHi_.off() || !glLo_.off();
        if (snap) { gIn_[0].set(std::min(2600.0f, 0.2f * fs_), 0.8f, fs_); gIn_[1].set(190.0f, 0.8f, fs_); gHp_.set(2800.0f, 0.7071f, fs_); }
        const float dg = dbGain(4.0f + 24.0f * s.driveGain);
        ramp(drG_, dg, slow); ramp(drOut_, 1.15f * std::pow(dg, -0.66f), slow);
        ramp(drPre_, s.drive == 1 ? 1.0f : 0.0f, fast); ramp(drPost_, s.drive == 2 ? 1.0f : 0.0f, fast);

        ramp(lpMix_, s.lowpass ? 1.0f : 0.0f, fast);
        lpOn_ = !lpMix_.off();
        if (lpOn_ && (hiNow_ != lpWas_ || s.reso != qWas_ || snap))
        {
            lpWas_ = hiNow_; qWas_ = s.reso;
            const float f = highCutHz(hiNow_, true), q = 1.3f * std::pow(6.5f, s.reso);         // Resonance 0: flat to the corner, 24 dB an octave
            lpA_[0].set(f, 0.56f, fs_); lpA_[1].same(lpA_[0]); lpB_[0].set(f, q, fs_); lpB_[1].same(lpB_[0]);
        }
        ramp(lpGain_, 1.0f / std::sqrt(1.0f + 0.55f * s.reso * 3.0f * s.reso), slow);
        const float lo = s.lowHz > 0.0f ? s.lowHz : 14.0f;
        loNow_ = snap || std::fabs(lo / loNow_ - 1.0f) < 1.0e-3f ? lo : loNow_ * std::pow(lo / loNow_, slow);
        if (loNow_ != cutWas_) { cutWas_ = loNow_; cut_[0].set(loNow_, 0.7071f, fs_); cut_[1].same(cut_[0]); }

        // --- the way out ---
        const float lev = s.engage ? s.level : 1.0f;
        float duckG = 1.0f;
        if (s.duck > 0.0f) duckG = dbGain(-26.0f * s.duck * smooth01((20.0f * std::log10(env_ + 1.0e-6f) + 46.0f) / 30.0f));
        ramp(duck_, duckG, snap ? 1.0f : 0.35f);
        ramp(open_, s.engage ? 1.0f : 0.0f, fast);
        ramp(dry_, s.engage ? lev * s.dry : 1.0f, fast);
        ramp(wetGate_, s.engage ? lev * s.wet : (s.trails ? s.level * s.wet : 0.0f), fast);
        ramp(side_, s.width, slow);

        // --- sleep when there is nothing left ---
        const bool silent = inPow_ < 1.0e-12f && core_.tailRms() < 2.0e-6f;
        inPow_ = 0.0f;
        idle_ = silent && !s.infinite ? std::min(idle_ + 1, 1 << 20) : 0;
        asleep_ = (float)idle_ * dt > 2.6f;
        first_ = false;
    }

    // BENT: the clock is not steady any more
    float tapeFaults(const Settings& s, float dt)
    {
        wowA_ += 0.55f * dt; wowB_ += 6.3f * dt; wowA_ -= std::floor(wowA_); wowB_ -= std::floor(wowB_);
        wowT_ += (1.0f - std::exp(-dt / 0.7f)) * (wowR_ - wowT_);
        if (rng_.uni() < dt * 1.5f) wowR_ = rng_.bi();
        const float w = s.wow * s.wow;
        float st = w * (1.1f * std::sin(2.0f * kPi * wowA_) + 1.6f * wowT_ + 0.16f * std::sin(2.0f * kPi * wowB_));
        if (slipT_ > 0.0f) { slipT_ -= dt; if (slipT_ <= 0.0f) slipSt_ = 0.0f; }
        else if (s.slip > 0.0f && (slipIn_ -= dt * (0.4f + 2.85f * s.slip)) <= 0.0f)
        {
            static const float jump[6] = { 12.0f, -12.0f, 7.0f, -5.0f, 12.0f, 5.0f };
            slipIn_ = -std::log(1.0f - 0.999f * rng_.uni());                      // the first drag comes soon, the next ones when they like
            slipT_ = 0.05f + (0.10f + 0.12f * s.slip) * rng_.uni(); slipSt_ = jump[(int)(rng_.uni() * 5.999f)];
        }
        return st + slipSt_;
    }

    // ---- one sample of reverb -------------------------------------------------------------------------------------------
    void wet(float l, float r, float& wl, float& wr)
    {
        meter(l, r);
        const float open = open_.run();
        float x[2] = { l * open, r * open };
        if (glOn_) glimmer(x);
        const float dp = drPre_.run(), dq = drPost_.run(), dg = drG_.run(), dn = drOut_.run();
        for (int c = 0; c < 2; ++c)
        {
            if (dp > 0.0f) x[c] = lerpf(x[c], clipPre_[c].run(x[c] * dg) * dn, dp);
            pre_[c].put(x[c]);
        }
        preS_ += preInc_;
        const float pf = preFading_ ? smooth01(preS_) : 0.0f;
        for (int c = 0; c < 2; ++c) x[c] = preFading_ ? (1.0f - pf) * pre_[c].at(preD_[0]) + pf * pre_[c].at(preD_[1]) : pre_[c].at(preD_[0]);

        float y[2];
        r_ += rInc_;
        bridge_.run(kernel_, cutSet_, r_, x[0], x[1], y[0], y[1], [this](float a, float b, float& p, float& q) { core_.tick(a, b, p, q); });

        const float lm = lpMix_.run(), lg = lpGain_.run();
        for (int c = 0; c < 2; ++c)
        {
            if (dq > 0.0f) y[c] = lerpf(y[c], clipPost_[c].run(y[c] * dg) * dn, dq);
            if (lpOn_) y[c] = lerpf(y[c], lpB_[c].lp(lpA_[c].lp(y[c])) * lg, lm);
            y[c] = cut_[c].hp(y[c]);
        }
        const float dk = duck_.run(), sd = side_.run(), mid = 0.5f * (y[0] + y[1]), side = 0.5f * (y[0] - y[1]) * sd;
        wl = (mid + side) * dk; wr = (mid - side) * dk;
    }

    // Glimmer: one band of the input, brought to one level, bent into its second and third harmonic, and given back the level it
    // had, a little more than in proportion: play harder and it opens up. The band is low enough that nothing folds back.
    void glimmer(float* x)
    {
        const float m = 0.5f * (x[0] + x[1]), hi = glHi_.run(), lo = glLo_.run();
        float add = 0.0f;
        auto part = [&](Svf& f, float& e) {
            f.lp(m);
            const float b = f.bp * f.k, a = std::fabs(b);
            e += (a > e ? gEnvA_ : gEnvR_) * (a - e);
            const float u = clampf(b / (1.5f * e + 1.0e-4f), -1.0f, 1.0f);
            return (1.1f * u * u + u * (4.0f * u * u - 3.0f) * 0.7f) * e * std::min(1.0f, 0.35f + 5.0f * e);
        };
        if (hi > 0.0f) add += gHp_.hp(part(gIn_[0], gEnv_[0])) * hi * 2.2f;
        if (lo > 0.0f) { const float y = part(gIn_[1], gEnv_[1]); gDc_ += gDcA_ * (y - gDc_); add += (y - gDc_) * lo; }
        x[0] += add; x[1] += add;
    }

    float fs_ = 48000.0f;
    Arena mem_;
    Core core_;
    Kernel kernel_;
    Bridge bridge_;
    Line pre_[2];
    Settings s_;
    float v_[kNumParams] = {};
    Svf lpA_[2], lpB_[2], cut_[2], gIn_[2], gHp_;
    Drive clipPre_[2], clipPost_[2];
    Ramp glHi_, glLo_, drG_, drOut_, drPre_, drPost_, lpMix_, lpGain_, duck_, open_, dry_, wetGate_, side_;
    Rng rng_;
    float env_ = 0, envA_ = 0, envR_ = 0, modEnv_ = 0, mEnvA_ = 0, mEnvR_ = 0, inPow_ = 0, dcOut_[2] = {}, dcA_ = 0, gEnv_[2] = {}, gEnvA_ = 0, gEnvR_ = 0, gDc_ = 0, gDcA_ = 0;
    float phase_ = 0, st_ = 0, st1_ = 0, bentSt_ = 0, r_ = 1, rTo_ = 1, rInc_ = 0, key_ = 0, morphWas_ = -1, hiNow_ = 0, loNow_ = 20, cutWas_ = -1, lpWas_ = -1, qWas_ = -1, coreHz_ = kCoreHz, coreHzWas_ = kCoreHz;
    float preAt_ = 0, preFade_ = 1, preS_ = 0, preInc_ = 0, slipT_ = 0, slipIn_ = 0.4f, slipSt_ = 0, wowA_ = 0, wowB_ = 0, wowT_ = 0, wowR_ = 0, manualPos_ = 0;
    double seqPhase_ = 0;
    uint32_t turn_ = 0, restartsWas_ = 0, stepsWas_ = 0;
    int tick_ = 0, preD_[2] = {}, idle_ = 0, cutSet_ = 0, shown_ = -1, manualAt_ = 0;
    bool first_ = true, asleep_ = false, preFading_ = false, glOn_ = false, lpOn_ = false, fresh_ = true, haveV_ = false, manual_ = false, wasRun_ = false;
};

}  // namespace noct
