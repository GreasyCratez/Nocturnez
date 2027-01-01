// noct_params.h - Nocturnez's parameter list, the knob laws, and the way from parameter values (and the morph) to the
// engine's settings. Shared by the plugin (Nocturnez.cpp), the engine and the tests.
//
// SPDX-License-Identifier: MIT
//
// PARAMETER ORDER IS FROZEN once released (saved projects, the skin and Q-Links depend on it). Only ever append.
#pragma once

#include "noct_dsp.h"

namespace noct {

enum P
{
    kLevel,                                                                          // 0: output boost / cut in dB, harmless
    kSpeed, kTarget, kDepth, kShape,                                                 // MOD
    kLength, kTexture, kSize, kQuantize,                                             // DECAY
    kReverb, kDry,                                                                   // MIX
    kLowCut, kFilter, kHighCut,                                                      // TONE
    kInterval, kShimType, kShimmer, kGlimmer, kDrive,                                // VOICE
    kEngage, kFav, kInfinite,                                                        // the footswitches
    kPreDelay, kReso, kGlimGain, kDriveGain, kGlide, kScale, kInfInput,              // hidden functions
    kRun, kRate, kStepTime, kTap, kStep,                                             // sequencer
    kP1, kP2, kP3, kP4, kP5, kP6, kP7, kP8, kOn1, kOn2, kOn3, kOn4, kOn5, kOn6, kOn7, kOn8,
    kMorphKey, kMorph, kMorphTime,                                                   // the second sound
    kMLength, kMSize, kMShimmer, kMReverb, kMHighCut, kMLowCut, kMSpeed, kMDepth, kMDry,
    kWidth, kDuck, kTrails, kSave,                                                   // ours
    kBWow, kBSlip, kBCrush, kBLeak, kBIce, kBOwl, kBClock, kBend,                    // BENT
    kDispStep,                                                                       // display only: the step that sounds, never saved
    kDispMorph,                                                                      // display only: how far the morph has moved, never saved
    kMorphTouch,                                                                     // the finger on a HOLD key: anything above 0 is down
    kNumParams
};
constexpr int kNumSound = kDispStep;             // what a project keeps
constexpr int kMorphFrames = 8;                  // pictures of the moon's way on the MORPH page

enum Target { kVerb, kPitch, kFilt };
enum Shape { kTri, kSquare, kRamp, kSaw, kRand, kEnv };
enum Texture { kSparse, kDense, kDiffuse };
enum Quant { kSmooth, kHalf, kScaleQ };

struct Range { float lo, hi, def; };
constexpr Range kRange[kNumParams] = {
    { -12, 12, 0 },
    { 0, 100, 40 }, { 0, 2, 0 }, { 0, 100, 25 }, { 0, 5, 0 },
    { 0, 100, 48 }, { 0, 2, 1 }, { 0, 100, 50 }, { 0, 2, 0 },
    { 0, 100, 50 }, { 0, 100, 50 },
    { 0, 100, 20 }, { 0, 1, 0 }, { 0, 100, 22 },
    { 0, 9, 9 }, { 0, 1, 1 }, { 0, 100, 0 }, { 0, 2, 0 }, { 0, 2, 0 },
    { 0, 1, 1 }, { 0, 1, 0 }, { 0, 1, 0 },
    { 0, 100, 0 }, { 0, 100, 40 }, { 0, 100, 50 }, { 0, 100, 40 }, { 0, 100, 12 }, { 0, 7, 0 }, { 0, 1, 1 },
    { 0, 1, 0 }, { 0, 14, 7 }, { 0, 100, 45 }, { 0, 1, 0 }, { 0, 1, 0 },
    { 0, 100, 50 }, { 0, 100, 37.5f }, { 0, 100, 20.833333f }, { 0, 100, 37.5f }, { 0, 100, 50 }, { 0, 100, 70.833333f }, { 0, 100, 100 }, { 0, 100, 70.833333f },
    { 0, 1, 1 }, { 0, 1, 1 }, { 0, 1, 1 }, { 0, 1, 1 }, { 0, 1, 0 }, { 0, 1, 0 }, { 0, 1, 0 }, { 0, 1, 0 },
    { 0, 1, 0 }, { 0, 100, 0 }, { 0, 100, 45 },
    { -100, 100, 35 }, { -100, 100, 30 }, { -100, 100, 40 }, { -100, 100, 10 }, { -100, 100, 0 }, { -100, 100, 0 }, { -100, 100, 0 }, { -100, 100, 0 }, { -100, 100, 0 },
    { 0, 150, 100 }, { 0, 100, 0 }, { 0, 1, 1 }, { 0, 1, 0 },
    { 0, 100, 0 }, { 0, 100, 0 }, { 0, 100, 0 }, { 0, 100, 0 }, { 0, 100, 0 }, { 0, 100, 0 }, { 0, 2, 0 }, { 0, 1, 0 },
    { 0, 8, 0 }, { 0, 7, 0 }, { 0, 1, 0 } };

// The nine knobs the morph moves, and by which offset
constexpr int kMorphFrom[9] = { kLength, kSize, kShimmer, kReverb, kHighCut, kLowCut, kSpeed, kDepth, kDry };

// What FAV remembers: everything on the face, the hidden functions, the steps and the morph's offsets.
constexpr int kFavParams[] = { kSpeed, kTarget, kDepth, kShape, kLength, kTexture, kSize, kQuantize, kReverb, kDry, kLowCut, kFilter, kHighCut, kInterval, kShimType, kShimmer, kGlimmer, kDrive,
    kPreDelay, kReso, kGlimGain, kDriveGain, kGlide, kScale, kInfInput, kRate, kStepTime, kP1, kP2, kP3, kP4, kP5, kP6, kP7, kP8, kOn1, kOn2, kOn3, kOn4, kOn5, kOn6, kOn7, kOn8,
    kMorphTime, kMLength, kMSize, kMShimmer, kMReverb, kMHighCut, kMLowCut, kMSpeed, kMDepth, kMDry, kWidth, kDuck };
constexpr int kNumFav = (int)(sizeof kFavParams / sizeof kFavParams[0]);

// ---- knob laws (shared with the read-outs) ---------------------------------------------------------------------------
constexpr int kNumRate = 15;
constexpr const char* kRateName[kNumRate] = { "Free", "4 Bars", "2 Bars", "1 Bar", "1/2", "1/2T", "1/4D", "1/4", "1/4T", "1/8D", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
constexpr double kRateQuarters[kNumRate] = { 0, 16, 8, 4, 2, 4.0 / 3, 1.5, 1, 2.0 / 3, 0.75, 0.5, 1.0 / 3, 0.25, 1.0 / 6, 0.125 };
constexpr const char* kIntervalName[10] = { "-8va", "-5th", "-4th", "-2nd", "-Detune", "+Detune", "+2nd", "+4th", "+5th", "+8va" };
constexpr float kIntervalSt[10] = { -12, -7, -5, -2, -0.14f, 0.14f, 2, 5, 7, 12 };
constexpr const char* kScaleName[8] = { "Min Penta", "Maj Penta", "Major", "Dorian", "Min Blues", "Harm Minor", "Whole Tone", "Diminished" };
struct ScaleNotes { int n; int st[8]; };
constexpr ScaleNotes kScales[8] = { { 5, { 0, 3, 5, 7, 10 } }, { 5, { 0, 2, 4, 7, 9 } }, { 7, { 0, 2, 4, 5, 7, 9, 11 } }, { 7, { 0, 2, 3, 5, 7, 9, 10 } },
                                    { 6, { 0, 3, 5, 6, 7, 10 } }, { 7, { 0, 2, 3, 5, 7, 8, 11 } }, { 6, { 0, 2, 4, 6, 8, 10 } }, { 8, { 0, 2, 3, 5, 6, 8, 9, 11 } } };

inline float decaySec(float v) { return v <= 0.88f ? 0.6f * std::pow(20.0f / 0.6f, v / 0.88f) : 20.0f * std::pow(4.5f, (v - 0.88f) / 0.12f); }     // 0.6 s .. 20 s .. 90 s
inline float speedHz(float v) { return 0.06f * std::pow(200.0f, v); }                                                                             // 0.06 .. 12 Hz
inline float preDelayMs(float v) { return 800.0f * v * v; }
inline float reverbGain(float v) { return v <= 0.0f ? 0.0f : (v <= 0.5f ? std::pow(2.0f * v, 1.7f) : dbGain((v - 0.5f) * 12.0f)); }              // off, unity at noon, +6 dB
inline float dryGain(float v) { return v <= 0.0f ? 0.0f : (v < 0.4999f ? std::pow(2.0f * v, 1.5f) : (v < 0.5001f ? 1.0f : dbGain((v - 0.5f) * 6.0f))); }   // off, unity, +3 dB
inline float lowCutHz(float v) { return 20.0f * std::pow(50.0f, v); }                                                                             // 20 Hz .. 1 kHz
inline float highCutHz(float v, bool lowpass) { return 16000.0f * std::pow((lowpass ? 140.0f : 350.0f) / 16000.0f, v); }
inline float glideSec(float v) { return v <= 0.004f ? 0.0f : 0.012f * std::pow(210.0f, v); }                                                      // off, 12 ms .. 2.5 s
inline float stepSec(float v) { return 0.06f * std::pow(4.0f / 0.06f, v); }                                                                       // 60 ms .. 4 s
inline float morphSec(float v) { return 0.05f * std::pow(400.0f, v); }                                                                            // 50 ms .. 20 s
inline float envDepth(float v) { return 2.0f * v - 1.0f; }

// Size / Pitch: where the knob is (0 = up, small; 1 = down, large) -> semitones of the core's clock.
inline float semitones(float pos, int quant, int scale)
{
    pos = clampf(pos, 0.0f, 1.0f);
    if (quant == kSmooth) return std::fabs(pos - 0.5f) < 1.0e-4f ? 0.0f : 15.0f - 30.0f * pos;
    if (quant == kHalf) return std::floor(12.5f - 24.0f * pos + 1.0e-3f);
    const ScaleNotes& s = kScales[std::min(7, std::max(0, scale))];
    const int j = (int)std::floor((1.0f - pos) * 2.0f * (float)s.n + 0.5f - 1.0e-3f);
    return 12.0f * (float)(j / s.n) + (float)s.st[j % s.n] - 12.0f;
}

struct Settings
{
    float level = 1.0f, rt = 3.0f, pos = 0.5f, wet = 1.0f, dry = 1.0f, lowHz = 0.0f, highPos = 0.0f, shimmer = 0.0f;
    float speed = 1.0f, depth = 0.0f, preMs = 0.0f, reso = 0.0f, glimGain = 0.0f, driveGain = 0.0f, glide = 0.0f, width = 1.0f, duck = 0.0f;
    float stepSeconds = 0.5f, morphTime = 1.0f;
    double stepQuarters = 0.0;
    int target = 0, shape = 0, texture = 1, quant = 0, scale = 0, interval = 9, glimmer = 0, drive = 0;
    bool lowpass = false, regen = true, engage = true, infinite = false, infInput = true, run = false, trails = true;
    float stepPos[8] = {}; bool stepOn[8] = {};
    bool bend = false; float wow = 0, slip = 0, crush = 0, leak = 0, ice = 0, owl = 0; int clock = 0;
};

// v: plain parameter values. morph 0..1: how far the nine morphing knobs have moved by their offsets.
inline Settings settingsOf(const float* v, float morph)
{
    auto pick = [&](int p) { return (int)(v[p] + 0.5f); };
    auto on = [&](int p) { return v[p] > 0.5f; };
    auto part = [&](int p) { return v[p] * 0.01f; };
    float m[9];
    for (int i = 0; i < 9; ++i) m[i] = morph > 0.0f ? clampf(part(kMorphFrom[i]) + morph * part(kMLength + i), 0.0f, 1.0f) : part(kMorphFrom[i]);
    Settings s;
    s.level = v[kLevel] == 0.0f ? 1.0f : dbGain(v[kLevel]);
    s.rt = decaySec(m[0]); s.pos = m[1]; s.shimmer = m[2]; s.wet = reverbGain(m[3]); s.highPos = m[4];
    s.lowHz = m[5] <= 0.004f ? 0.0f : lowCutHz(m[5]); s.speed = speedHz(m[6]); s.depth = m[7]; s.dry = dryGain(m[8]);
    s.target = pick(kTarget); s.shape = pick(kShape); s.texture = pick(kTexture); s.quant = pick(kQuantize); s.scale = pick(kScale);
    s.lowpass = on(kFilter); s.interval = std::min(9, std::max(0, pick(kInterval))); s.regen = on(kShimType); s.glimmer = pick(kGlimmer); s.drive = pick(kDrive);
    s.engage = on(kEngage); s.infinite = on(kInfinite); s.infInput = on(kInfInput); s.trails = on(kTrails);
    s.preMs = preDelayMs(part(kPreDelay)); s.reso = part(kReso); s.glimGain = part(kGlimGain); s.driveGain = part(kDriveGain); s.glide = glideSec(part(kGlide));
    s.width = part(kWidth); s.duck = part(kDuck);
    s.run = on(kRun); s.stepSeconds = stepSec(part(kStepTime)); s.stepQuarters = kRateQuarters[std::min(kNumRate - 1, std::max(0, pick(kRate)))];
    for (int i = 0; i < 8; ++i) { s.stepPos[i] = part(kP1 + i); s.stepOn[i] = on(kOn1 + i); }
    s.morphTime = morphSec(part(kMorphTime));
    s.bend = on(kBend); s.wow = part(kBWow); s.slip = part(kBSlip); s.crush = part(kBCrush); s.leak = part(kBLeak); s.ice = part(kBIce); s.owl = part(kBOwl); s.clock = pick(kBClock);
    return s;
}

}  // namespace noct
