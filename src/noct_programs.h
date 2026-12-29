// noct_programs.h - the built-in programs: only what differs from Init.  SPDX-License-Identifier: MIT
#pragma once

#include "noct_params.h"

namespace noct {

struct Program { const char* name; int n; struct { int p; float v; } set[26]; };

// a step or a Size / Pitch place that gives this many half steps (Quantize: half step or scale)
constexpr float st(float semis) { return 50.0f - semis * (100.0f / 24.0f); }

constexpr Program kPrograms[] = {
    { "Init", 0, {} },
    { "Lamplight Pad", 11, { { kTexture, kDiffuse }, { kLength, 70 }, { kSize, 60 }, { kShimmer, 24 }, { kDepth, 38 }, { kSpeed, 28 }, { kHighCut, 30 }, { kReverb, 53 }, { kDry, 44 }, { kLowCut, 34 }, { kDuck, 15 } } },
    { "Tiled Kitchen", 9, { { kTexture, kDense }, { kLength, 12 }, { kSize, 14 }, { kDepth, 10 }, { kReverb, 46 }, { kLowCut, 48 }, { kHighCut, 26 }, { kPreDelay, 12 }, { kGlimmer, 1 } } },
    { "Slow Bloom", 8, { { kTexture, kDiffuse }, { kLength, 62 }, { kSize, 66 }, { kReverb, 54 }, { kDry, 42 }, { kDepth, 30 }, { kGlimmer, 1 }, { kLowCut, 36 } } },
    { "Melting Piano", 10, { { kTexture, kDense }, { kTarget, kPitch }, { kShape, kTri }, { kSpeed, 20 }, { kDepth, 36 }, { kLength, 66 }, { kSize, 55 }, { kReverb, 51 }, { kHighCut, 32 }, { kLowCut, 30 } } },
    { "Held Chord Steps", 17, { { kTexture, kDense }, { kLength, 88 }, { kQuantize, kScaleQ }, { kScale, 0 }, { kRun, 1 }, { kRate, 10 }, { kGlide, 6 }, { kDepth, 0 }, { kReverb, 52 }, { kDry, 40 }, { kLowCut, 36 },
        { kP1, st(0) }, { kP2, st(3) }, { kP3, st(7) }, { kP4, st(12) }, { kP5, st(7) }, { kOn5, 1 } } },
    { "Octave Rain", 11, { { kTexture, kSparse }, { kLength, 60 }, { kSize, 42 }, { kShimType, 0 }, { kShimmer, 66 }, { kInterval, 9 }, { kLowCut, 46 }, { kHighCut, 14 }, { kReverb, 53 }, { kDepth, 22 }, { kPreDelay, 25 } } },
    { "Dark Regen", 10, { { kTexture, kDense }, { kLength, 80 }, { kSize, 72 }, { kHighCut, 60 }, { kFilter, 0 }, { kShimmer, 38 }, { kInterval, 0 }, { kReverb, 53 }, { kLowCut, 26 }, { kDepth, 34 } } },
    { "Almost Backwards", 9, { { kTexture, kDiffuse }, { kLength, 26 }, { kSize, 74 }, { kPreDelay, 30 }, { kReverb, 73 }, { kDry, 38 }, { kDuck, 40 }, { kDepth, 12 }, { kLowCut, 34 } } },
    { "Loose Marbles", 9, { { kTexture, kSparse }, { kLength, 44 }, { kSize, 24 }, { kShape, kRand }, { kSpeed, 58 }, { kDepth, 42 }, { kReverb, 47 }, { kLowCut, 40 }, { kWidth, 130 } } },
    { "Fifth Nave", 9, { { kTexture, kDiffuse }, { kLength, 74 }, { kSize, 58 }, { kShimmer, 52 }, { kInterval, 8 }, { kReverb, 54 }, { kDry, 45 }, { kLowCut, 38 }, { kHighCut, 26 } } },
    { "Drunk Elevator", 11, { { kTexture, kDense }, { kTarget, kPitch }, { kShape, kRand }, { kSpeed, 52 }, { kDepth, 62 }, { kQuantize, kScaleQ }, { kScale, 1 }, { kGlide, 38 }, { kLength, 64 }, { kReverb, 50 }, { kLowCut, 34 } } },
    { "Night Bus Window", 10, { { kTexture, kDense }, { kFilter, 1 }, { kHighCut, 52 }, { kReso, 66 }, { kTarget, kFilt }, { kShape, kTri }, { kSpeed, 24 }, { kDepth, 66 }, { kLength, 64 }, { kReverb, 57 } } },
    { "Blown Cone Hall", 9, { { kTexture, kDense }, { kDrive, 2 }, { kDriveGain, 62 }, { kLength, 52 }, { kReverb, 46 }, { kFilter, 1 }, { kHighCut, 34 }, { kLowCut, 40 }, { kDuck, 25 } } },
    { "Deep Stairs", 17, { { kTexture, kDiffuse }, { kLength, 84 }, { kQuantize, kHalf }, { kRun, 1 }, { kRate, 7 }, { kGlide, 42 }, { kFilter, 1 }, { kHighCut, 40 }, { kReso, 48 }, { kReverb, 56 }, { kDry, 44 },
        { kP1, st(0) }, { kP2, st(-5) }, { kP3, st(-7) }, { kP4, st(-12) }, { kLowCut, 26 }, { kDepth, 10 } } },
    { "Sinking Notes", 10, { { kTexture, kSparse }, { kTarget, kPitch }, { kShape, kEnv }, { kDepth, 86 }, { kLength, 66 }, { kSize, 66 }, { kGlide, 24 }, { kReverb, 52 }, { kLowCut, 32 }, { kHighCut, 28 } } },
    { "Bent: Worn Reel", 9, { { kTexture, kDense }, { kLength, 58 }, { kSize, 58 }, { kBWow, 62 }, { kBLeak, 34 }, { kBCrush, 22 }, { kHighCut, 42 }, { kLowCut, 36 }, { kBend, 1 } } },
    { "Bent: Owl In The Attic", 9, { { kTexture, kDiffuse }, { kLength, 64 }, { kBOwl, 78 }, { kBWow, 26 }, { kShimmer, 30 }, { kInterval, 8 }, { kReverb, 54 }, { kLowCut, 38 }, { kBend, 1 } } },
    { "Bent: Half Asleep", 9, { { kTexture, kDense }, { kLength, 54 }, { kSize, 64 }, { kBClock, 1 }, { kBCrush, 40 }, { kBIce, 36 }, { kReverb, 51 }, { kLowCut, 36 }, { kBend, 1 } } },
    { "Bent: Missing Stair", 9, { { kTexture, kSparse }, { kLength, 60 }, { kBSlip, 68 }, { kBIce, 48 }, { kBWow, 20 }, { kReverb, 51 }, { kLowCut, 38 }, { kDepth, 10 }, { kBend, 1 } } },
};
constexpr int kNumPrograms = (int)(sizeof kPrograms / sizeof kPrograms[0]);

inline void programValues(int i, float* v)
{
    for (int p = 0; p < kNumParams; ++p) v[p] = kRange[p].def;
    const Program& q = kPrograms[i];
    for (int k = 0; k < q.n; ++k) v[q.set[k].p] = q.set[k].v;
}

}  // namespace noct
