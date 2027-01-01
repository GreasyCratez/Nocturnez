// The real plugin class behind its VST2 face, with a host that answers audioMasterGetTime (the MPC always has a tempo):
// steps follow the song, taps count, FAVORITE recalls and lets go, Save stores, programs and projects behave, every program renders.
#include "../src/Nocturnez.cpp"

#include <algorithm>

static VstTimeInfo ti;
static int fails = 0, reports = 0, others = 0, moons = 0;
static VstIntPtr host(AEffect*, VstInt32 op, VstInt32 index, VstIntPtr, void*, float)
{
    if (op == audioMasterAutomate) { if (index == kDispStep) ++reports; else if (index == kDispMorph) ++moons; else ++others; }
    if (op == audioMasterGetTime) return reinterpret_cast<VstIntPtr>(&ti);
    return op == 1 ? 2400 : 0;
}

#define CHECK(c, ...) do { const bool ok_ = (c); if (!ok_) ++fails; std::printf(ok_ ? "ok   " : "FAIL "); std::printf(__VA_ARGS__); std::printf("\n"); } while (0)

struct Unit
{
    AEffect* e;
    explicit Unit(double bpm = 120.0)
    {
        std::memset(&ti, 0, sizeof ti);
        ti.tempo = bpm; ti.sampleRate = 44100.0; ti.flags = kVstTempoValid | kVstPpqPosValid | kVstTransportPlaying;
        e = VSTPluginMain(host);
        e->dispatcher(e, effOpen, 0, 0, nullptr, 0.0f);
        e->dispatcher(e, effSetSampleRate, 0, 0, nullptr, 44100.0f);
        e->dispatcher(e, effSetBlockSize, 0, 128, nullptr, 0.0f);
        e->dispatcher(e, effMainsChanged, 0, 1, nullptr, 0.0f);
    }
    ~Unit() { e->dispatcher(e, effClose, 0, 0, nullptr, 0.0f); }
    Unit(const Unit&) = delete;
    Unit& operator=(const Unit&) = delete;
    void set(int p, float raw) { e->setParameter(e, p, (raw - kRange[p].lo) / (kRange[p].hi - kRange[p].lo)); }
    // a click every `every` seconds (0 = one click at the start), mono sum out
    std::vector<float> run(double sec, double every = 0, float amp = 0.5f)
    {
        const int total = (int)(sec * 44100.0), gap = (int)(every * 44100.0);
        std::vector<float> out((size_t)total), L(128), R(128);
        for (int p = 0; p < total; p += 128)
        {
            const int n = std::min(128, total - p);
            for (int i = 0; i < n; ++i) { const int k = gap ? (p + i) % gap : p + i; L[(size_t)i] = R[(size_t)i] = k < 40 ? (k / 10 % 2 ? -amp : amp) : 0.0f; }
            float* io[2] = { L.data(), R.data() };
            e->processReplacing(e, io, io, n);
            for (int i = 0; i < n; ++i) out[(size_t)(p + i)] = 0.5f * (L[(size_t)i] + R[(size_t)i]);
        }
        return out;
    }
};
static double energy(const std::vector<float>& x, double a, double b)
{
    double s = 0; size_t n = 0;
    for (size_t i = (size_t)(a * 44100); i < std::min(x.size(), (size_t)(b * 44100)); ++i, ++n) s += (double)x[i] * x[i];
    return 10.0 * std::log10(s / (double)std::max<size_t>(1, n) + 1e-20);
}

int main()
{
    {   // the steps: with the song, right after a jump, tapped, by hand; the screen hears about it and nothing else
        Unit u; u.set(kRun, 1); u.set(kRate, 10); u.set(kReverb, 60);
        auto now = [&] { return (int)std::lround(u.e->getParameter(u.e, kDispStep) * 8); };
        reports = others = 0; ti.ppqPos = 0; u.run(1.9);
        CHECK(reports == 0, "no report in the first two seconds (%d)", reports);
        auto play = [&](double from, double beats) { const double per = 128.0 / 44100.0 * 2.0; double p = from; for (; p < from + beats; p += per) { ti.ppqPos = p; std::vector<float> z(128), y(128); float* io[2] = { z.data(), y.data() }; u.e->processReplacing(u.e, io, io, 128); } return p; };
        play(0, 1.0); reports = 0;
        bool ok = true; for (int k = 0; k < 12; ++k) { play(4.0 + 0.5 * k, 0.45); ok = ok && now() == k % 4 + 1; }
        CHECK(ok, "1/8 steps follow the song, four lit steps");
        CHECK(reports >= 10 && reports <= 14 && others == 0, "the screen is told only when the step changes: %d reports in 12 steps, %d of other controls", reports, others);
        play(17.1, 0.2); CHECK(now() == (int)(17.1 / 0.5) % 4 + 1, "after a jump to beat 17.1 the right step sounds (%d)", now());
        ti.flags = kVstTempoValid; u.set(kRun, 0); u.run(0.2, 0, 0); reports = 0; u.run(1.0, 0, 0); CHECK(reports == 0 && now() == 0, "stopped: silent and dark");
        for (int k = 1; k < 7; ++k) { u.set(kStep, 1); u.run(0.05, 0, 0); u.set(kStep, 0); u.run(0.05, 0, 0); if (now() != (k - 1) % 4 + 1) ok = false; } CHECK(ok, "Step by hand walks round the lit steps");
        u.set(kRate, 0); u.set(kRun, 1); for (int k = 0; k < 3; ++k) { u.set(kTap, 1); u.run(0.1, 0, 0); u.set(kTap, 0); u.run(0.2, 0, 0); }
        char text[64] = {}; u.e->dispatcher(u.e, effGetParamDisplay, kStepTime, 0, text, 0); CHECK(std::atoi(text) >= 295 && std::atoi(text) <= 305, "three taps 300 ms apart: Step Time says %s", text);
        u.set(kStepTime, 60); u.run(0.05, 0, 0); u.e->dispatcher(u.e, effGetParamDisplay, kStepTime, 0, text, 0); CHECK(std::atoi(text) != 300, "turning Step Time takes over again: %s", text);
        void* chunk = nullptr; const VstIntPtr size = u.e->dispatcher(u.e, effGetChunk, 0, 0, &chunk, 0); const std::string all((char*)chunk, (size_t)size); CHECK(all.find("d_step") == std::string::npos && all.find("d_morph") == std::string::npos && all.find("b_bend") != std::string::npos && all.find("NCZ1") != std::string::npos, "the display is not saved, the last control and the favourite are");
    }

    {   // HOLD: the moon goes across while the key is down and comes back; the screen hears about it
        Unit u; u.run(2.5); moons = 0; others = 0;
        u.set(kMorphKey, 1); u.run(1.5);
        CHECK((int)std::lround(u.e->getParameter(u.e, kDispMorph) * 7) == 7 && moons >= 5 && moons <= 7 && others == 0, "HOLD: the moon arrives (%d reports, %d others)", moons, others);
        u.set(kMorphKey, 0); u.run(1.5);
        CHECK((int)std::lround(u.e->getParameter(u.e, kDispMorph) * 7) == 0, "let go: the moon is back");
        for (float at : { 0.03f, 0.4f, 1.0f })                                    // the key is a touch strip: the finger's place is the value
        {
            u.e->setParameter(u.e, kMorphTouch, at); u.run(0.7); u.e->setParameter(u.e, kMorphTouch, at * 0.9f); u.run(0.8);
            CHECK((int)std::lround(u.e->getParameter(u.e, kDispMorph) * 7) == 7, "touched at %.2f: the moon arrives", at);
            u.e->setParameter(u.e, kMorphTouch, 0); u.run(1.5);
            CHECK((int)std::lround(u.e->getParameter(u.e, kDispMorph) * 7) == 0, "touched at %.2f, let go: the moon is back", at);
        }
        u.e->setParameter(u.e, kMorphTouch, 0.5f); u.run(0.1); void* chunk = nullptr; const VstIntPtr size = u.e->dispatcher(u.e, effGetChunk, 0, 0, &chunk, 0);
        const std::string all((char*)chunk, (size_t)size); u.e->setParameter(u.e, kMorphTouch, 0); u.run(1.5);
        u.e->dispatcher(u.e, effSetChunk, 0, size, (void*)all.data(), 0); u.run(4.0);
        CHECK((int)std::lround(u.e->getParameter(u.e, kDispMorph) * 7) == 0, "a project saved with a finger on HOLD does not open held");
        u.e->setParameter(u.e, kMorphTouch, 0.6f); u.run(1.5); CHECK((int)std::lround(u.e->getParameter(u.e, kDispMorph) * 7) == 7, "and the key works after the load");
    }

    {   // a project saved while the steps run: the light is right at once after loading, the host hears about it 2 s later
        Unit u; ti.flags = kVstTempoValid; u.run(2.5); u.set(kRun, 1); u.run(0.05);
        void* chunk = nullptr; const VstIntPtr size = u.e->dispatcher(u.e, effGetChunk, 0, 0, &chunk, 0); const std::string all((char*)chunk, (size_t)size);
        u.set(kRun, 0); u.run(0.05); u.e->dispatcher(u.e, effSetChunk, 0, size, (void*)all.data(), 0); reports = 0; u.run(0.006);
        CHECK(std::lround(u.e->getParameter(u.e, kDispStep) * 8) >= 1 && reports == 0, "after a load: step %ld lights at once, %d reports", std::lround(u.e->getParameter(u.e, kDispStep) * 8), reports);
        u.run(2.2); CHECK(reports >= 1, "and the host hears about it later (%d reports)", reports);
    }

    // FAV: the tail tells which sound plays (long Decay = favourite, short = the panel)
    auto tail = [](Unit& u) { const std::vector<float> o = u.run(2.2, 2.2); return energy(o, 1.7, 2.2) - energy(o, 0.05, 0.25); };
    {
        Unit u;
        u.set(kDry, 0); u.set(kLength, 70); u.run(0.1);
        const double longT = tail(u);
        u.set(kSave, 1); u.run(0.1); u.set(kSave, 0); u.run(0.1);          // keep it
        u.set(kLength, 5); u.run(6.0);
        const double shortT = tail(u);
        CHECK(longT > shortT + 20, "the two sounds differ: tail %.1f and %.1f dB", longT, shortT);
        u.set(kFav, 1); u.run(0.3);
        const double fav = tail(u);
        CHECK(std::fabs(fav - longT) < 4, "FAV on plays the saved sound: tail %.1f dB", fav);
        u.e->dispatcher(u.e, effMainsChanged, 0, 0, nullptr, 0); u.e->dispatcher(u.e, effSetSampleRate, 0, 0, nullptr, 44100.0f); u.e->dispatcher(u.e, effMainsChanged, 0, 1, nullptr, 0);
        u.run(0.3);
        const double again = tail(u);
        CHECK(std::fabs(again - longT) < 4, "a restart of the audio keeps the favourite: tail %.1f dB", again);
        {
            Unit w; w.set(kDry, 0); w.set(kLength, 5); w.set(kFav, 1); w.run(0.3);
            const double lit = tail(w);
            CHECK(lit > shortT + 20, "FAV lit before the first sound is recalled too: tail %.1f dB", lit);
        }
        u.set(kLowCut, 30); u.run(0.3);
        const double other = tail(u);
        CHECK(other > shortT + 20, "turning another control keeps the favourite's DECAY: tail %.1f dB", other);
        // the project, saved while the favourite plays, comes back the same
        void* chunk = nullptr;
        const VstIntPtr size = u.e->dispatcher(u.e, effGetChunk, 0, 0, &chunk, 0);
        std::vector<uint8_t> kept((uint8_t*)chunk, (uint8_t*)chunk + size);
        u.set(kLength, 6); u.run(6.0);
        const double turned = tail(u);
        CHECK(turned < longT - 20, "turning DECAY takes over from the favourite: tail %.1f dB", turned);
        {
            Unit w;
            w.run(0.1);
            w.e->dispatcher(w.e, effSetChunk, 0, (VstIntPtr)kept.size(), kept.data(), 0); w.run(0.3);
            const double back = tail(w);
            CHECK(std::fabs(back - other) < 4, "a project saved with FAV lit sounds the same when loaded: tail %.1f dB", back);
            w.set(kFav, 0); w.run(6.0);
            const double off = tail(w);
            CHECK(off < longT - 20, "and FAV off goes back to the panel: tail %.1f dB", off);
        }
        for (uint8_t cut : { (uint8_t)3, (uint8_t)40 }) { std::vector<uint8_t> bad(kept.begin(), kept.end() - cut); Unit w; w.e->dispatcher(w.e, effSetChunk, 0, (VstIntPtr)bad.size(), bad.data(), 0); const auto o = w.run(0.5); bool f = true; for (float x : o) f = f && std::isfinite(x); CHECK(f, "a chunk cut short by %d bytes does no harm", cut); }
        // picking programs neither stores nor recalls
        for (int p = 0; p < 6; ++p) { u.e->dispatcher(u.e, effSetProgram, 0, p, nullptr, 0); u.run(0.05); }
        u.e->dispatcher(u.e, effSetProgram, 0, 0, nullptr, 0); u.set(kDry, 0); u.run(6.0);
        u.set(kFav, 1); u.run(0.3);
        const double after = tail(u);
        CHECK(std::fabs(after - longT) < 5, "program picks leave the favourite alone: tail %.1f dB", after);
    }
    for (int trails = 0; trails < 2; ++trails)
    {
        Unit u;
        u.set(kLength, 70); u.set(kDry, 0); u.set(kTrails, (float)trails); u.run(0.4);
        u.set(kEngage, 0);
        const double left = energy(u.run(0.6, 0, 0.0f), 0.3, 0.6);
        CHECK(trails ? left > -60 : left < -150, "TRAILS %s: half a second after switching off the tail is at %.1f dB", trails ? "on" : "off", left);
    }
    {
        Unit a;
        a.set(kEngage, 0); a.set(kTrails, 0); a.run(1.0);
        const std::vector<float> o = a.run(0.5);
        double worst = 0;
        for (size_t i = 0; i < o.size(); ++i) worst = std::max(worst, std::fabs((double)o[i] - (i < 40 ? (i / 10 % 2 ? -0.5 : 0.5) : 0.0)));
        CHECK(worst < 1e-6, "Engage off is the dry sound, bit for bit (largest difference %.1e)", worst);
    }
    for (int k = 0; k < kNumPrograms; ++k)
    {
        Unit u;
        u.e->dispatcher(u.e, effSetProgram, 0, k, nullptr, 0);
        const std::vector<float> o = u.run(4.0, 0.5);
        double pk = 0; bool finite = true;
        for (float x : o) { finite = finite && std::isfinite(x); pk = std::max(pk, (double)std::fabs(x)); }
        CHECK(finite && pk < 0.99 && energy(o, 0, 4) > -60, "program %-22s peak %.3f, %.1f dB", kPrograms[k].name, pk, energy(o, 0, 4));
    }
    std::printf(fails ? "host_test: %d FAILURES\n" : "host_test: all passed\n", fails);
    return fails ? 1 : 0;
}
