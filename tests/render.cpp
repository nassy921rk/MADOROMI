// Automatic sound test. Also writes a demo WAV:  render demo.wav
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include "../Source/dsp/Engine.h"
using namespace madoromi;

static int fails = 0;
static void check(bool ok, const char* what) { std::printf("%s %s\n", ok ? "PASS" : "FAIL", what); if (! ok) ++fails; }

struct Stats { float peak = 0, rms = 0; bool finite = true; std::vector<float> l, r; };
static Stats run(Engine& e, float seconds, float sr = 44100.0f, int block = 256)
{
    Stats s; std::vector<float> l((size_t) block), r((size_t) block);
    double sum = 0; const int total = (int) (seconds * sr);
    for (int done = 0; done < total; done += block)
    {
        e.process(l.data(), r.data(), block);
        for (int i = 0; i < block; ++i)
        {
            const float a = l[(size_t) i], b = r[(size_t) i];
            s.finite = s.finite && std::isfinite(a) && std::isfinite(b);
            s.peak = std::max({ s.peak, std::abs(a), std::abs(b) });
            sum += a * a + b * b; s.l.push_back(a); s.r.push_back(b);
        }
    }
    s.rms = (float) std::sqrt(sum / (2.0 * (double) s.l.size()));
    return s;
}
// strength of one frequency
static float tone(const Stats& s, float freq, float sr = 44100.0f)
{
    double re = 0, im = 0;
    for (size_t i = 0; i < s.l.size(); ++i) { const double p = 6.283185307179586 * freq * (double) i / sr; re += s.l[i] * std::cos(p); im += s.l[i] * std::sin(p); }
    return (float) (std::sqrt(re * re + im * im) / (double) s.l.size());
}

int main(int argc, char** argv)
{
    auto e = std::make_unique<Engine>();
    auto fresh = [&] { e = std::make_unique<Engine>(); e->params[p_hiss] = 0; e->params[p_wobble] = 0; e->prepare(44100); };

    fresh();
    auto s = run(*e, 1.0f);
    check(s.peak < 1.0e-9f, "silent before any note");

    fresh(); e->params[p_recall] = 0;
    e->noteOn(69, 0.8f); s = run(*e, 0.5f);
    check(s.finite && s.rms > 0.01f, "a note sounds");
    check(tone(s, 440) > 5.0f * tone(s, 466), "pitch is A4");
    const float bellEarly = tone(s, 440 * 2.76f);
    run(*e, 4.0f); s = run(*e, 1.0f);
    check(tone(s, 440 * 2.76f) < 0.2f * bellEarly, "bell overtone is gone once asleep");
    check(tone(s, 880) > 0.0005f, "choir harmonics appear once asleep");
    check(s.rms > 0.005f, "held note keeps singing");
    e->noteOff(69); run(*e, 25.0f); s = run(*e, 1.0f);
    check(s.peak < 0.001f && e->activeVoices() == 0, "note dies away after release");

    fresh(); e->params[p_recall] = 0; e->params[p_depth] = 0;
    e->noteOn(69, 0.8f); run(*e, 5.0f); s = run(*e, 1.0f);
    check(tone(s, 880) < 0.0003f, "depth 0: stays a bell (no choir)");

    fresh(); e->params[p_recall] = 0.8f;
    e->noteOn(60, 0.8f); run(*e, 0.3f); e->noteOff(60); e->noteOn(67, 0.8f); run(*e, 0.3f); e->noteOff(67);
    NoteEvent ev; while (e->popEvent(ev)) {}
    run(*e, 40.0f);
    int recalled = 0; while (e->popEvent(ev)) recalled += ev.recalled ? 1 : 0;
    check(recalled > 2, "remembers played notes while you rest");
    run(*e, 90.0f); while (e->popEvent(ev)) {}
    run(*e, 30.0f); int late = 0; while (e->popEvent(ev)) ++late;
    s = run(*e, 1.0f);
    check(late == 0 && s.peak < 0.001f, "memory fades: silent in the end");

    fresh(); e->params[p_recall] = 0;
    e->noteOn(60, 0.8f); run(*e, 0.3f); e->noteOff(60); while (e->popEvent(ev)) {}
    run(*e, 30.0f); check(! e->popEvent(ev), "recall off: never plays by itself");

    fresh(); e->noteOn(60, 0.8f); e->noteOff(60); e->forget(); while (e->popEvent(ev)) {}
    run(*e, 30.0f); check(! e->popEvent(ev), "forget() clears the memory");

    fresh(); e->params[p_recall] = 0; e->sustain(true);
    e->noteOn(64, 0.8f); e->noteOff(64); run(*e, 8.0f); s = run(*e, 1.0f);
    check(s.rms > 0.005f, "sustain pedal holds the note");
    e->sustain(false); run(*e, 25.0f); s = run(*e, 1.0f);
    check(s.peak < 0.001f, "pedal up releases it");

    // worst case: everything up, many notes
    for (float sr : { 44100.0f, 48000.0f, 96000.0f })
    {
        e = std::make_unique<Engine>(); e->prepare(sr);
        e->params.fill(1.0f);
        e->params[p_muffle] = 0.0f;
        bool finite = true; float peak = 0;
        const auto t0 = std::chrono::steady_clock::now();
        for (int n = 0; n < 60; ++n)
        {
            e->noteOn(36 + (n * 7) % 60, 1.0f);
            s = run(*e, 0.1f, sr, 64); finite = finite && s.finite; peak = std::max(peak, s.peak);
        }
        s = run(*e, 4.0f, sr, 64);
        const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        check(finite && s.finite && std::max(peak, s.peak) <= 1.0f, "stress: no broken values, no clipping over 0 dB");
        std::printf("     %.0f Hz: 10 s of audio took %.2f s\n", sr, took);
    }

    if (argc > 1)
    {
        e = std::make_unique<Engine>(); e->prepare(44100);
        Stats all;
        auto add = [&](float sec) { auto x = run(*e, sec); all.l.insert(all.l.end(), x.l.begin(), x.l.end()); all.r.insert(all.r.end(), x.r.begin(), x.r.end()); };
        const int notes[] = { 69, 76, 73, 81, 78, 76, 69, 73 };
        for (int i = 0; i < 8; ++i) { if (i == 0) e->noteOn(45, 0.6f); e->noteOn(notes[i], 0.7f); add(0.45f); e->noteOff(notes[i]); add(0.35f); }
        add(3.0f); e->noteOff(45); add(22.0f);
        float peak = 0; for (size_t i = 0; i < all.l.size(); ++i) peak = std::max({ peak, std::abs(all.l[i]), std::abs(all.r[i]) });
        std::printf("     demo peak %.2f\n", peak);
        FILE* f = std::fopen(argv[1], "wb");
        auto u32 = [&](std::uint32_t v) { std::fwrite(&v, 4, 1, f); }; auto u16 = [&](std::uint16_t v) { std::fwrite(&v, 2, 1, f); };
        const auto bytes = (std::uint32_t) all.l.size() * 4;
        std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f); u32(16); u16(1); u16(2); u32(44100); u32(176400); u16(4); u16(16);
        std::fwrite("data", 1, 4, f); u32(bytes);
        const float g = peak > 0 ? 0.8f / peak : 1.0f;
        for (size_t i = 0; i < all.l.size(); ++i) { u16((std::uint16_t) (std::int16_t) (all.l[i] * g * 32767)); u16((std::uint16_t) (std::int16_t) (all.r[i] * g * 32767)); }
        std::fclose(f);
    }
    std::printf("%d failure(s)\n", fails);
    return fails ? 1 : 0;
}
