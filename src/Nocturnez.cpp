// Nocturnez.cpp - a midnight-blue reverb pedal whose room runs on its own clock: turn Size / Pitch and what already rings
// climbs or sinks with it. Eight steps can turn it for you. For standalone MPCs and, as Knob FX, the MPC Sample.
//
// SPDX-License-Identifier: MIT
//
// The sound (and the signal-flow picture) is in src/noct_engine.h, the three textures in src/noct_tanks.h, the parameter list
// in src/noct_params.h and the programs in src/noct_programs.h. This file maps parameters, song position and taps to the
// engine, keeps the favourite and tells the screen which step sounds.
//
// The favourite: with FAVORITE lit the saved sound plays although no control has moved. As soon as a control is turned, that
// one takes over. A tap on Save stores the sound that plays now. It is saved with the project; programs never touch it.
//
// Threads: no worker threads. Host calls of our own: gc_preset_report.h's short report after a preset pick, and one display
// parameter (the step that sounds), sent only when it changes and never in the first two seconds after a load.
// prepare() / reset() may come from the UI thread, so they only leave a note for the audio thread.

#include "mpc_plugin.h"
#include "gc_preset_report.h"   // the MPC's knobs follow a preset pick
#include "noct_engine.h"
#include "noct_programs.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

using namespace noct;

class Nocturnez : public mpc::Plugin
{
public:
    Nocturnez() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        auto knob = [&](int p, const char* id, const char* name) { addParam(floatParam(id, name, kRange[p].lo, kRange[p].hi, kRange[p].def, "", 1)); };
        auto key = [&](int p, const char* id, const char* name) { addParam(boolParam(id, name, kRange[p].def > 0.5f)); };
        auto pick = [&](int p, const char* id, const char* name, std::vector<std::string> list) { addParam(choiceParam(id, name, list, (int)kRange[p].def)); };
        auto tap = [&](const char* id, const char* name) { Param q = boolParam(id, name, false); q.automatable = false; addParam(q); };     // an action, not a setting
        knob(kLevel, "level", "Level");
        knob(kSpeed, "speed", "Speed");
        pick(kTarget, "target", "Target", { "Verb", "Pitch", "Filter" });
        knob(kDepth, "depth", "Depth");
        pick(kShape, "shape", "Shape", { "Tri", "Square", "Ramp", "Saw", "Random", "Env" });
        knob(kLength, "length", "Length");
        pick(kTexture, "texture", "Texture", { "Sparse", "Dense", "Diffuse" });
        knob(kSize, "size", "Size/Pitch");
        pick(kQuantize, "quantize", "Quantize", { "Smooth", "Half Step", "Scale" });
        knob(kReverb, "reverb", "Reverb");
        knob(kDry, "dry", "Dry");
        knob(kLowCut, "lowcut", "Low Cut");
        pick(kFilter, "filter", "Filter", { "Regen", "Low Pass" });
        knob(kHighCut, "highcut", "High Cut");
        pick(kInterval, "interval", "Interval", std::vector<std::string>(kIntervalName, kIntervalName + 10));
        pick(kShimType, "shimtype", "Shim Type", { "Input", "Regen" });
        knob(kShimmer, "shimmer", "Shimmer");
        pick(kGlimmer, "glimmer", "Glimmer", { "Off", "High", "Low" });
        pick(kDrive, "drive", "Drive", { "Off", "Pre", "Post" });
        key(kEngage, "engage", "Engage");
        key(kFav, "fav", "Favorite");
        key(kInfinite, "infinite", "Infinite");
        // functions behind the face controls (more pages)
        knob(kPreDelay, "predelay", "Pre-Delay");
        knob(kReso, "reso", "Resonance");
        knob(kGlimGain, "glimgain", "Glim Gain");
        knob(kDriveGain, "drivegain", "Drive Gain");
        knob(kGlide, "glide", "Glide");
        pick(kScale, "scale", "Scale", std::vector<std::string>(kScaleName, kScaleName + 8));
        key(kInfInput, "infinput", "Inf Input");
        // sequencer
        key(kRun, "run", "Run");
        pick(kRate, "rate", "Rate", std::vector<std::string>(kRateName, kRateName + kNumRate));
        knob(kStepTime, "steptime", "Step Time");
        tap("tap", "Tap");
        tap("step", "Step");
        static const char* pid[8] = { "p1", "p2", "p3", "p4", "p5", "p6", "p7", "p8" };
        static const char* pname[8] = { "Step 1", "Step 2", "Step 3", "Step 4", "Step 5", "Step 6", "Step 7", "Step 8" };
        static const char* oid[8] = { "on1", "on2", "on3", "on4", "on5", "on6", "on7", "on8" };
        static const char* oname[8] = { "On 1", "On 2", "On 3", "On 4", "On 5", "On 6", "On 7", "On 8" };
        for (int i = 0; i < 8; ++i) knob(kP1 + i, pid[i], pname[i]);
        for (int i = 0; i < 8; ++i) key(kOn1 + i, oid[i], oname[i]);
        // morph
        key(kMorphKey, "morphkey", "Morph Key");
        knob(kMorph, "morph", "Morph");
        knob(kMorphTime, "morphtime", "Morph Time");
        static const char* mid[9] = { "m_length", "m_size", "m_shimmer", "m_reverb", "m_highcut", "m_lowcut", "m_speed", "m_depth", "m_dry" };
        static const char* mname[9] = { "M Length", "M Size", "M Shimmer", "M Reverb", "M High Cut", "M Low Cut", "M Speed", "M Depth", "M Dry" };
        for (int i = 0; i < 9; ++i) knob(kMLength + i, mid[i], mname[i]);
        // ours
        knob(kWidth, "width", "Width");
        knob(kDuck, "duck", "Duck");
        key(kTrails, "trails", "Trails");
        tap("save", "Save Fav");
        // BENT: every one is inert while Bend is down
        knob(kBWow, "b_wow", "Wow");
        knob(kBSlip, "b_slip", "Slip");
        knob(kBCrush, "b_crush", "Crush");
        knob(kBLeak, "b_leak", "Leak");
        knob(kBIce, "b_ice", "Ice");
        knob(kBOwl, "b_owl", "Owl");
        pick(kBClock, "b_clock", "Clock", { "STOCK", "THIRD", "SIXTH" });
        key(kBend, "b_bend", "Bend");
        { Param q = choiceParam("d_step", "Step Now", { "-", "1", "2", "3", "4", "5", "6", "7", "8" }, 0); q.automatable = false; addParam(q); }
        { Param q = choiceParam("d_morph", "Morph Now", { "0", "1", "2", "3", "4", "5", "6", "7" }, 0); q.automatable = false; addParam(q); }
        { Param q = floatParam("morphtouch", "Morph Touch", 0, 1, 0, "", 2); q.automatable = false; addParam(q); }      // shows a number: two words would make the touch strip a two-step switch
        if (numParams() != kNumParams) mpc::log("Nocturnez: parameter count mismatch");
        for (int i = 0; i < numParams() && i < kNumParams; ++i) if (std::fabs(param(i).def - kRange[i].def) > 1.0e-3f) mpc::log("Nocturnez: default of parameter %d differs", i);
        for (int p = 0; p < kNumPrograms; ++p)
        {
            std::vector<float> v((size_t)kNumParams);
            programValues(p, v.data());
            addProgram(kPrograms[p].name, v);
        }
        for (int i = 0; i < kNumParams; ++i) { eff_[i].store(get(i)); held_[i].store(false); }
        float v[kNumParams]; programValues(1, v);                      // the first favourite is the second program
        for (int k = 0; k < kNumFav; ++k) fav_[k].store(factory_[k] = v[kFavParams[k]]);
    }

    void prepare(double sampleRate, int /*maxBlockSize*/) override { pendingFs_.store(sampleRate > 1000.0 ? sampleRate : 48000.0, std::memory_order_release); }
    void reset() override { resetPending_.store(true, std::memory_order_release); }

    // Save, Tap and Step count presses. A program pick or a loaded project sets every parameter in turn: that is not a press.
    void parameterChanged(int index, float value) override
    {
        const int run = index == lastIndex_.load(std::memory_order_relaxed) + 1 ? run_.load(std::memory_order_relaxed) + 1 : 0;
        lastIndex_.store(index, std::memory_order_relaxed); run_.store(run, std::memory_order_relaxed);
        if (index == kMorphTouch) touched_.store(true, std::memory_order_relaxed);
        const int k = index == kSave ? 0 : index == kTap ? 1 : index == kStep ? 2 : -1;
        if (k < 0) return;
        const bool on = value >= 0.5f;
        if (on != down_[k].exchange(on) && run < 6 && (on || k == 0)) presses_[k].fetch_add(1, std::memory_order_release);
    }

    void process(mpc::ProcessContext& ctx) override
    {
        mpc::ScopedDenormalsOff noDenormals;
        const double newFs = pendingFs_.exchange(0.0, std::memory_order_acq_rel);
        if (newFs > 0.0) { const bool first = fs_ == 0.0; engine_.prepare(newFs); fs_ = newFs; resetPending_.store(false); if (first) start(); }
        else if (fs_ == 0.0) { engine_.prepare(ctx.sampleRate); fs_ = ctx.sampleRate; start(); }
        if (resetPending_.exchange(false, std::memory_order_acq_rel)) engine_.reset();
        int ready = kReady;
        if (stage_.compare_exchange_strong(ready, kReading, std::memory_order_acq_rel))
        {
            for (int k = 0; k < kNumFav; ++k)
            {
                fav_[k].store(staged_.fav[k]);
                const int i = kFavParams[k];
                if (staged_.held[k]) hold(i, staged_.eff[k]); else held_[i].store(false);
            }
            lastFav_ = getBool(kFav);                 // the project brings its own picture of what was recalled
            tapped_.store(staged_.tapped); timeAt_ = getNormalised(kStepTime);
            stage_.store(kIdle, std::memory_order_release);
            quiet_ = (long long)(2.0 * fs_);
        }
        favourite();
        tapping(ctx.numFrames);

        float v[kNumParams];
        for (int i = 0; i < kNumParams; ++i) v[i] = eff_[i].load(std::memory_order_relaxed);
        if (v[kMorphTouch] > 0.0f && touched_.load(std::memory_order_relaxed)) v[kMorphKey] = 1.0f;      // a finger anywhere on a HOLD key, not one from a saved project
        const mpc::Transport& t = ctx.transport;
        Clock song;
        song.playing = t.valid && t.playing && t.ppqValid && std::isfinite(t.ppqPos);
        song.ppq = song.playing ? t.ppqPos : 0.0;
        song.bpm = t.valid && t.tempoValid && t.bpm > 1.0 && t.bpm < 1000.0 ? t.bpm : 120.0;
        const float* inL = ctx.inputs[0];
        const float* inR = ctx.numInputs > 1 ? ctx.inputs[1] : ctx.inputs[0];
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : ctx.outputs[0];
        engine_.process(v, tapsSeen_[1], presses_[2].load(std::memory_order_acquire), tapped_.load(std::memory_order_relaxed), song, inL, inR, outL, outR, ctx.numFrames);
        show(ctx.numFrames);
        showMorph(ctx.numFrames);
    }

    bool formatValue(int index, float v, std::string& out) override
    {
        char buf[32];
        const int iv = (int)std::lround(v);
        const float f = v * 0.01f;
        auto hz = [&](float x) { if (x < 999.5f) std::snprintf(buf, sizeof buf, "%.0f Hz", (double)x); else std::snprintf(buf, sizeof buf, "%.1f kHz", (double)x * 0.001); };
        auto sec = [&](float x) { if (x < 0.9995f) std::snprintf(buf, sizeof buf, "%.0f ms", (double)x * 1000.0); else std::snprintf(buf, sizeof buf, x < 9.95f ? "%.2f s" : "%.1f s", (double)x); };
        auto semis = [&](float pos) {
            const int q = getInt(kQuantize); const float st = semitones(pos, q, getInt(kScale));
            if (q == kSmooth && std::fabs(st - std::round(st)) > 0.04f) std::snprintf(buf, sizeof buf, "%+.1f st", (double)st);
            else std::snprintf(buf, sizeof buf, std::lround(st) == 0 ? "0 st" : "%+.0f st", (double)st);
        };
        if (index >= kMLength && index <= kMDry)
        {   // where the morph takes this knob
            if (iv == 0) { out = "Stay"; return true; }
            const int p = kMorphFrom[index - kMLength];
            return formatValue(p, clampf(get(p) + v, 0.0f, 100.0f), out);
        }
        switch (index)
        {
            case kLevel: std::snprintf(buf, sizeof buf, "%+.1f dB", (double)v); break;
            case kSpeed: std::snprintf(buf, sizeof buf, speedHz(f) < 9.95f ? "%.2f Hz" : "%.1f Hz", (double)speedHz(f)); break;
            case kDepth:
                if (getInt(kShape) == kEnv) { if (iv == 50) { out = "0 %"; return true; } std::snprintf(buf, sizeof buf, "%+d %%", 2 * iv - 100); }
                else std::snprintf(buf, sizeof buf, "%d %%", iv);
                break;
            case kLength: sec(decaySec(f)); break;
            case kSize: case kP1: case kP2: case kP3: case kP4: case kP5: case kP6: case kP7: case kP8: semis(f); break;
            case kReverb: case kDry:
            {
                const float g = index == kReverb ? reverbGain(f) : dryGain(f);
                if (g <= 0.0f) { out = "Off"; return true; }
                const float d = 20.0f * std::log10(g); std::snprintf(buf, sizeof buf, std::fabs(d) < 0.05f ? "0 dB" : "%+.1f dB", (double)d); break;
            }
            case kLowCut: if (f <= 0.004f) { out = "Off"; return true; } hz(lowCutHz(f)); break;
            case kHighCut: if (f <= 0.004f) { out = "Open"; return true; } hz(highCutHz(f, getBool(kFilter))); break;
            case kPreDelay: if (iv <= 0) { out = "Off"; return true; } sec(0.001f * preDelayMs(f)); break;
            case kGlide: if (glideSec(f) <= 0.0f) { out = "Off"; return true; } sec(glideSec(f)); break;
            case kStepTime: { const float q = tapped_.load(std::memory_order_relaxed); sec(q > 0.0f && std::fabs(v - get(kStepTime)) < 0.01f ? q : stepSec(f)); break; }
            case kMorphTime: sec(morphSec(f)); break;
            case kDriveGain: std::snprintf(buf, sizeof buf, "+%.0f dB", (double)(4.0f + 24.0f * f)); break;
            case kDuck: if (iv <= 0) { out = "Off"; return true; } std::snprintf(buf, sizeof buf, "-%.1f dB", (double)(26.0f * f)); break;
            case kShimmer: case kMorph: case kBWow: case kBSlip: case kBCrush: case kBLeak: case kBIce: case kBOwl:
                if (iv <= 0) { out = "Off"; return true; }
                std::snprintf(buf, sizeof buf, "%d %%", iv); break;
            case kReso: case kGlimGain: case kWidth: std::snprintf(buf, sizeof buf, "%d %%", iv); break;
            default: return false;
        }
        out = buf;
        return true;
    }

    void saveExtraState(std::vector<uint8_t>& out) override
    {
        out.clear();
        auto put = [&](const void* p, size_t n) { const uint8_t* b = (const uint8_t*)p; out.insert(out.end(), b, b + n); };
        const uint32_t magic = kMagic, n = kNumFav;
        const float tapped = tapped_.load();
        put(&magic, 4); put(&n, 4); put(&tapped, 4);
        for (int k = 0; k < kNumFav; ++k)
        {
            const float a = fav_[k].load(), b = eff_[kFavParams[k]].load();
            const uint8_t h = held_[kFavParams[k]].load() ? 1 : 0;
            put(&a, 4); put(&b, 4); put(&h, 1);
        }
    }

    void loadExtraState(const uint8_t* data, size_t size) override
    {
        touched_.store(false, std::memory_order_relaxed);               // the parameters are loaded before this: no finger is there
        uint32_t magic = 0, n = 0;
        float tapped = 0.0f;
        if (data == nullptr || size < 12) return;
        std::memcpy(&magic, data, 4); std::memcpy(&n, data + 4, 4); std::memcpy(&tapped, data + 8, 4);
        if (magic != kMagic || n == 0 || n > (uint32_t)kNumFav || size < 12 + (size_t)n * 9) return;
        for (;;)                                    // microseconds at most: the audio thread is reading the one before
        {
            int st = stage_.load(std::memory_order_acquire);
            if (st != kReading && stage_.compare_exchange_weak(st, kWriting, std::memory_order_acq_rel)) break;
            std::this_thread::yield();
        }
        staged_.tapped = tapped >= 0.05f && tapped <= 5.0f ? tapped : 0.0f;
        for (int k = 0; k < kNumFav; ++k) { staged_.fav[k] = factory_[k]; staged_.held[k] = false; staged_.eff[k] = 0.0f; }
        for (uint32_t k = 0; k < n; ++k)
        {
            const Range g = kRange[kFavParams[k]];
            float a = 0, b = 0;
            std::memcpy(&a, data + 12 + k * 9, 4); std::memcpy(&b, data + 16 + k * 9, 4);
            if (a >= g.lo && a <= g.hi) staged_.fav[k] = a;
            if (b >= g.lo && b <= g.hi) { staged_.eff[k] = b; staged_.held[k] = data[20 + k * 9] != 0; }
        }
        stage_.store(kReady, std::memory_order_release);
    }

private:
    static constexpr uint32_t kMagic = 0x315A434E;   // "NCZ1"
    enum { kIdle, kWriting, kReady, kReading };
    struct Staged { float fav[kNumFav], eff[kNumFav], tapped; bool held[kNumFav]; };

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Nocturnez";
        i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('N', 'c', 't', 'z');   // == "uid" in plugin.json
        i.version = 2020;
        i.isInstrument = false;
        i.numInputs = 2;
        i.numOutputs = 2;
        i.sendsMidi = false;
        i.wantsMidi = false;
        i.tailSamples = 441000;
        return i;
    }

    // ---- audio thread only ----
    void hold(int i, float value) { held_[i].store(true); heldAt_[i] = getNormalised(i); eff_[i].store(value); }
    void start()                                    // the first block: a FAVORITE that is already lit is recalled; presses before it do not count
    {                                               // (a loaded project then puts back exactly what was held). Later restarts change nothing here.
        lastFav_ = false;
        for (int k = 0; k < 2; ++k) tapsSeen_[k] = presses_[k].load(std::memory_order_acquire);
        timeAt_ = getNormalised(kStepTime);
        quiet_ = (long long)(2.0 * fs_);
    }
    void favourite()
    {
        const uint32_t taps = presses_[0].load(std::memory_order_acquire);
        if (taps != tapsSeen_[0]) { tapsSeen_[0] = taps; for (int k = 0; k < kNumFav; ++k) fav_[k].store(eff_[kFavParams[k]].load()); }
        const bool on = getBool(kFav);
        if (on != lastFav_)
        {
            lastFav_ = on;
            for (int k = 0; k < kNumFav; ++k) { if (on) hold(kFavParams[k], fav_[k].load()); else held_[kFavParams[k]].store(false); }
        }
        for (int i = 0; i < kNumParams; ++i)
        {
            if (held_[i].load(std::memory_order_relaxed)) { if (getNormalised(i) == heldAt_[i]) continue; held_[i].store(false); }
            eff_[i].store(get(i), std::memory_order_relaxed);
        }
    }
    void tapping(int frames)                        // two presses of Tap set the Free step time; turning Step Time takes it back
    {
        const uint32_t n = presses_[1].load(std::memory_order_acquire);
        sinceTap_ = std::min(sinceTap_ + frames, (long long)(60.0 * fs_));
        if (n != tapsSeen_[1])
        {
            tapsSeen_[1] = n;
            const double sec = (double)sinceTap_ / fs_;
            if (sec >= 0.05 && sec <= 4.5) { tapped_.store((float)sec); timeAt_ = getNormalised(kStepTime); }
            sinceTap_ = 0;
        }
        const float at = getNormalised(kStepTime);
        if (at != timeAt_) { timeAt_ = at; tapped_.store(0.0f); }
    }
    void showMorph(int frames)                      // and where the moon is: the same way
    {
        const int now = (int)std::lround(engine_.morphNow() * (float)(kMorphFrames - 1));
        if (quiet_ > 0) { moon_ = now; moonTold_ = false; }
        if (getInt(kDispMorph) != moon_) set(kDispMorph, (float)moon_);
        if (quiet_ > 0) return;
        if ((moonWait_ -= frames) > 0 || (now == moon_ && moonTold_)) return;
        moonWait_ = (int)(fs_ / 40.0); moon_ = now; moonTold_ = true;
        set(kDispMorph, (float)now);
        notifyHostParameterChanged(kDispMorph);
    }
    void show(int frames)                           // tell the screen which step sounds: only a change, at most 40 a second
    {
        const int now = engine_.step();
        if (quiet_ > 0) { sent_ = now; told_ = false; }                    // just after a load: the value is right at once, the host hears it later
        if (getInt(kDispStep) != sent_) set(kDispStep, (float)sent_);      // whatever a host or a program wrote there is put right
        if (quiet_ > 0) { quiet_ -= frames; return; }
        if ((wait_ -= frames) > 0 || (now == sent_ && told_)) return;
        wait_ = (int)(fs_ / 40.0); sent_ = now; told_ = true;
        set(kDispStep, (float)now);
        notifyHostParameterChanged(kDispStep);
    }

    Engine engine_;
    std::atomic<double> pendingFs_{ 0.0 };
    std::atomic<bool> resetPending_{ false }, down_[3] = {};
    std::atomic<uint32_t> presses_[3] = {};
    std::atomic<int> lastIndex_{ -10 }, run_{ 0 }, stage_{ kIdle };
    std::atomic<float> eff_[kNumParams], fav_[kNumFav], tapped_{ 0.0f };
    std::atomic<bool> held_[kNumParams], touched_{ false };
    float heldAt_[kNumParams] = {}, factory_[kNumFav] = {}, timeAt_ = -1.0f;
    Staged staged_{};
    double fs_ = 0.0;
    long long quiet_ = 0, sinceTap_ = 1LL << 40;
    uint32_t tapsSeen_[2] = {};
    int sent_ = 0, wait_ = 0, moon_ = 0, moonWait_ = 0;
    bool lastFav_ = false, told_ = true, moonTold_ = true;
};

// The step that sounds and the moon's place are for the screen only, so they are taken out of the saved state again
// (they stand between the sound and Morph Touch).
inline VstIntPtr nocturnezDispatcher(AEffect* e, VstInt32 op, VstInt32 index, VstIntPtr value, void* ptr, float opt)
{
    const VstIntPtr size = gc::PresetReporting<Nocturnez>::dispatcher(e, op, index, value, ptr, opt);
    if (op != effGetChunk || ptr == nullptr || size < 16) return size;
    uint8_t* d = *static_cast<uint8_t**>(ptr);
    if (d == nullptr || std::memcmp(d, "MPCP", 4) != 0 || d[8] != kNumParams) return size;
    VstIntPtr at = 12;
    for (int i = 0; i < kNumSound; ++i) { if (at >= size) return size; at += 9 + d[at]; }
    VstIntPtr next = at;
    for (int i = kNumSound; i < kMorphTouch; ++i) { if (next >= size) return size; next += 9 + d[next]; }
    if (next > size) return size;
    std::memmove(d + at, d + next, (size_t)(size - next));
    d[8] = (uint8_t)(kNumParams - (kMorphTouch - kNumSound));
    return size - (next - at);
}
template <> inline AEffect* gc::PresetReporting<Nocturnez>::create(audioMasterCallback host)
{
    if (host != nullptr && host(nullptr, audioMasterVersion, 0, 0, nullptr, 0.0f) == 0) return nullptr;
    AEffect* e = mpc::detail::createEffect(new PresetReporting<Nocturnez>(), host);
    if (e != nullptr) e->dispatcher = &nocturnezDispatcher;
    return e;
}
GC_PLUGIN_ENTRY(Nocturnez)
