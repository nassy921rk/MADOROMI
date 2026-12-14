#pragma once
// MADOROMI sound engine: a bell that falls asleep, becomes a choir, and later remembers what you played.
// Everything is calculated (no samples). No JUCE here, so it can be tested on its own.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>
#include "../Params.h"

namespace madoromi
{
struct NoteEvent { int note; float velocity; bool recalled; };

class Engine
{
public:
    std::array<float, numParams> params {};

    Engine()
    {
        for (int i = 0; i < numParams; ++i) params[(size_t) i] = paramInfo[i].def;
        for (int i = 0; i <= tableSize; ++i) table[(size_t) i] = std::sin(twoPi * (float) i / (float) tableSize);
        prepare(44100.0);
    }

    void prepare(double sampleRate)
    {
        sr = (float) sampleRate;
        delayL.assign((size_t) (sr * 0.05f) + 4, 0.0f);
        delayR = delayL;
        static const float ms[lines] = { 37.3f, 43.9f, 53.1f, 61.7f, 71.3f, 79.9f, 89.3f, 97.1f };
        for (int i = 0; i < lines; ++i) fdn[(size_t) i].assign((size_t) (ms[i] * 0.001f * sr) + 1, 0.0f);
        reset();
    }

    void reset()
    {
        for (auto& v : voices) v = Voice {};
        forget();
        std::fill(delayL.begin(), delayL.end(), 0.0f);
        std::fill(delayR.begin(), delayR.end(), 0.0f);
        for (auto& l : fdn) std::fill(l.begin(), l.end(), 0.0f);
        fdnPos.fill(0); damp.fill(0.0f);
        lp.fill(0.0f); hp.fill(0.0f);
        delayPos = 0; lfo1 = lfo2 = 0.0f; envFollow = 0.0f; controlCount = 0;
        seed = 0x1234567u; sustainDown = false; smoothVol = smoothMuffle = -1.0f;
    }

    // Forget everything played so far (transport stop, "all notes off").
    void forget()
    {
        memoryCount = memoryHead = 0; queueCount = 0; recallWait = 3.0f; sinceLastNote = 1.0e6f;
        for (auto& v : voices) if (v.active && v.recalled) v.held = v.keyDown = false;
    }

    void noteOn(int note, float velocity)
    {
        for (auto& v : voices)
            if (v.active && ! v.recalled && v.note == note) { v.fast = true; v.held = v.keyDown = false; }
        memory[(size_t) memoryHead] = { note, velocity, clock };
        memoryHead = (memoryHead + 1) % memorySize;
        memoryCount = std::min(memoryCount + 1, (int) memorySize);
        sinceLastNote = 0.0f; queueCount = 0; recallWait = 1.0f;
        start(note, velocity, false, 0.0f, 0.0f);
    }

    void noteOff(int note)
    {
        for (auto& v : voices)
            if (v.active && ! v.recalled && v.note == note && v.keyDown)
            {
                v.keyDown = false;
                if (! sustainDown) v.held = false;
            }
    }

    void sustain(bool down)
    {
        sustainDown = down;
        if (! down) for (auto& v : voices) if (v.active && ! v.recalled && ! v.keyDown) v.held = false;
    }

    void releaseAll() { sustainDown = false; for (auto& v : voices) v.held = v.keyDown = false; }

    int activeVoices() const { int n = 0; for (auto& v : voices) n += v.active ? 1 : 0; return n; }

    // Screen side: take the next "a note sounded" message.
    bool popEvent(NoteEvent& e)
    {
        const auto r = readPos.load();
        if (r == writePos.load()) return false;
        e = events[(size_t) r]; readPos.store((r + 1) % eventSize);
        return true;
    }

    void process(float* outL, float* outR, int numSamples)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            if (controlCount == 0) control();
            controlCount = (controlCount + 1) % controlRate;

            float l = 0.0f, r = 0.0f;
            for (auto& v : voices)
            {
                if (! v.active) continue;
                float bell = 0.0f, a = 0.0f, b = 0.0f;
                for (int k = 0; k < 4; ++k) bell += v.bellAmp[(size_t) k] * osc(v.bellPh[(size_t) k], v.bellInc[(size_t) k]);
                for (int h = 0; h < v.harmonics; ++h)
                {
                    a += v.choirAmp[(size_t) h] * osc(v.phA[(size_t) h], v.incA[(size_t) h]);
                    b += v.choirAmp[(size_t) h] * osc(v.phB[(size_t) h], v.incB[(size_t) h]);
                }
                v.gain += v.gainStep;
                const float g = v.gain;
                l += g * (bell * v.panL + a * 0.85f + b * 0.25f);
                r += g * (bell * v.panR + b * 0.85f + a * 0.25f);
            }
            effects(l, r);
            outL[i] = l; outR[i] = r;
        }
        clock += (float) numSamples / sr;
    }

private:
    static constexpr int tableSize = 2048, maxVoices = 32, maxHarmonics = 12, controlRate = 32,
                         memorySize = 32, lines = 8, eventSize = 128;
    static constexpr float twoPi = 6.283185307f;

    struct Voice
    {
        bool active = false, held = false, keyDown = false, recalled = false, fast = false;
        int note = 0, harmonics = 0;
        float vel = 0, age = 0, env = 0, gain = 0, gainStep = 0, panL = 0.7f, panR = 0.7f,
              detune = 0, gate = 0, seedPhase = 0;
        std::array<float, 4> bellPh {}, bellInc {}, bellAmp {};
        std::array<float, maxHarmonics> phA {}, phB {}, incA {}, incB {}, choirAmp {};
    };
    struct Memory { int note; float vel; float time; };
    struct Pending { int note; float vel, delay, cents, gate; };

    float osc(float& ph, float inc)
    {
        ph += inc; if (ph >= 1.0f) ph -= 1.0f;
        const float x = ph * (float) tableSize; const int i = (int) x;
        return table[(size_t) i] + (table[(size_t) i + 1] - table[(size_t) i]) * (x - (float) i);
    }
    float rnd() { seed = seed * 1664525u + 1013904223u; return (float) (seed >> 8) / 16777216.0f; }
    static float smooth(float x, float a, float b) { const float u = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return u * u * (3.0f - 2.0f * u); }

    void start(int note, float vel, bool recalled, float cents, float gate)
    {
        // keep the number of ringing notes under control: fade out the oldest of the same kind
        const int limit = recalled ? 6 : 14;
        int count = 0; Voice* oldest = nullptr;
        for (auto& v : voices)
            if (v.active && ! v.fast && v.recalled == recalled)
            {
                ++count;
                if (oldest == nullptr || (v.held ? 0.0f : 1000.0f) + v.age > (oldest->held ? 0.0f : 1000.0f) + oldest->age) oldest = &v;
            }
        if (count >= limit && oldest != nullptr) { oldest->fast = true; oldest->held = oldest->keyDown = false; }

        Voice* slot = nullptr;
        for (auto& v : voices) if (! v.active) { slot = &v; break; }
        if (slot == nullptr)
            for (auto& v : voices) if (slot == nullptr || v.env * v.vel < slot->env * slot->vel) slot = &v;

        Voice& v = *slot;
        v = Voice {};
        v.active = v.held = true; v.keyDown = ! recalled; v.recalled = recalled;
        v.note = note; v.vel = vel; v.env = 1.0f; v.detune = cents; v.gate = gate; v.seedPhase = rnd();
        const float pan = 0.5f + (rnd() - 0.5f) * (recalled ? 0.9f : 0.4f);
        v.panL = std::cos(pan * 1.5708f); v.panR = std::sin(pan * 1.5708f);
        for (auto& p : v.phA) p = rnd();
        for (auto& p : v.phB) p = rnd();

        const int w = writePos.load();
        if ((w + 1) % eventSize != readPos.load()) { events[(size_t) w] = { note, vel, recalled }; writePos.store((w + 1) % eventSize); }
    }

    // Called every 32 samples: how asleep each note is, and what the instrument is remembering.
    void control()
    {
        const float dt = (float) controlRate / sr;
        sinceLastNote += dt;
        remember(dt);

        const float sleep = params[p_sleep], depth = params[p_depth];
        const float fall = 9.0f * std::pow(0.08f, sleep);              // 9 s .. 0.7 s to fall asleep
        const float releaseTau = 0.25f + 2.4f * depth;

        for (auto& v : voices)
        {
            if (! v.active) continue;
            v.age += dt;
            if (v.recalled && v.held && v.age > v.gate) v.held = false;
            if (v.fast)        v.env *= std::exp(-dt / 0.03f);
            else if (! v.held) v.env *= std::exp(-dt / releaseTau);
            if (v.env < 0.0008f && std::abs(v.gain) < 0.0004f) { v.active = false; continue; }

            const float dream = depth * smooth(v.age, 0.1f * fall, fall);
            const float mid = (v.age - 0.55f * fall) / (0.25f * fall);
            const float sag = 1.0f - 0.012f * depth * std::exp(-mid * mid);     // the pitch droops while dozing
            const float breathe = std::sin(twoPi * (0.23f * v.age + v.seedPhase));
            const float vib = 1.0f + 0.0035f * dream * std::sin(twoPi * (4.6f * v.age + v.seedPhase * 3.0f));
            const float f = 440.0f * std::pow(2.0f, ((float) v.note - 69.0f + v.detune * 0.01f) / 12.0f) * sag;

            static const float ratio[4] = { 1.0f, 2.76f, 5.40f, 8.93f };
            static const float amp[4]   = { 1.0f, 0.42f, 0.18f, 0.06f };
            static const float tau[4]   = { 2.4f, 0.8f, 0.3f, 0.15f };
            const float attack = std::min(1.0f, v.age / 0.004f);
            for (int k = 0; k < 4; ++k)
            {
                const float fk = f * ratio[k];
                v.bellInc[(size_t) k] = fk / sr;
                const float bright = k == 0 ? 1.0f : 0.4f + 0.9f * v.vel;
                v.bellAmp[(size_t) k] = fk < 0.45f * sr ? amp[k] * bright * std::exp(-v.age / tau[k]) * (1.0f - 0.8f * dream) * attack : 0.0f;
            }

            float power = 0.0f; int n = 0;
            const float vowel = 0.5f + 0.5f * breathe;
            for (int h = 1; h <= maxHarmonics && f * (float) h < std::min(5500.0f, 0.45f * sr); ++h)
            {
                const float fh = f * (float) h;
                const float x1 = (fh - (430.0f + 220.0f * vowel)) / 250.0f, x2 = (fh - (850.0f + 300.0f * vowel)) / 300.0f, x3 = (fh - 2700.0f) / 500.0f;
                const float a = (std::exp(-x1 * x1) + 0.5f * std::exp(-x2 * x2) + 0.1f * std::exp(-x3 * x3) + 0.07f) / std::pow((float) h, 0.6f);
                v.choirAmp[(size_t) n] = a; power += a * a;
                v.incA[(size_t) n] = fh * vib * (1.0f - 0.0036f) / sr;
                v.incB[(size_t) n] = fh * (2.0f - vib) * (1.0f + 0.0037f) / sr;
                ++n;
            }
            v.harmonics = n;
            const float choir = dream * (0.85f + 0.15f * breathe) * 0.62f / std::sqrt(power + 1.0e-6f);
            for (int h = 0; h < n; ++h) v.choirAmp[(size_t) h] *= choir;

            const float target = v.env * (0.25f + 0.75f * v.vel) * (v.recalled ? 0.5f : 1.0f) * 0.27f;
            v.gainStep = (target - v.gain) / (float) controlRate;
        }
    }

    void remember(float dt)
    {
        const float recall = params[p_recall], wrong = params[p_wrong];
        if (recall <= 0.001f) { queueCount = 0; return; }

        for (int i = 0; i < queueCount;)
        {
            auto& q = queue[(size_t) i];
            q.delay -= dt;
            if (q.delay > 0.0f) { ++i; continue; }
            start(q.note, q.vel, true, q.cents, q.gate);
            queue[(size_t) i] = queue[(size_t) --queueCount];
        }

        bool playing = false;
        for (auto& v : voices) playing = playing || (v.active && v.keyDown);
        // it only remembers while you rest, and the memory fades after about 90 seconds
        if (playing || memoryCount == 0 || sinceLastNote < 2.5f || sinceLastNote > 90.0f || queueCount > 0) return;
        recallWait -= dt;
        if (recallWait > 0.0f) return;

        recallWait = (12.0f - 10.0f * recall) * (0.7f + 0.6f * rnd());
        const float fade = std::exp(-sinceLastNote / 60.0f);
        const int length = std::min(memoryCount, 1 + (int) (rnd() * (1.0f + 3.0f * recall)));
        const int oldest = (memoryHead - memoryCount + memorySize) % memorySize;
        const int first = (int) (rnd() * (float) (memoryCount - length + 1));
        const int octave = rnd() < wrong ? (rnd() < 0.6f ? 12 : -12) : 0;
        float delay = 0.0f, previous = -1.0f;
        for (int i = 0; i < length; ++i)
        {
            const Memory m = memory[(size_t) ((oldest + first + i) % memorySize)];
            int note = m.note;
            if (rnd() < wrong * 0.5f) note = memory[(size_t) ((oldest + (int) (rnd() * (float) memoryCount)) % memorySize)].note;
            if (rnd() < wrong * wrong * 0.5f) note += rnd() < 0.5f ? -1 : 1;
            if (previous >= 0.0f) delay += std::clamp(m.time - previous, 0.18f, 1.1f) * (1.0f + wrong * (rnd() - 0.3f));
            previous = m.time;
            queue[(size_t) queueCount++] = { std::clamp(note + octave, 24, 108), m.vel * fade, delay,
                                             (rnd() - 0.5f) * 40.0f * wrong, 0.25f + 1.2f * rnd() };
        }
    }

    void effects(float& l, float& r)
    {
        // worn tape: a slowly wandering delay
        const float wob = params[p_wobble];
        lfo1 += 0.47f / sr; if (lfo1 >= 1.0f) lfo1 -= 1.0f;
        lfo2 += 5.3f / sr;  if (lfo2 >= 1.0f) lfo2 -= 1.0f;
        const float d = (0.006f + wob * (0.0038f * osc0(lfo1) + 0.00022f * osc0(lfo2))) * sr;
        const int size = (int) delayL.size();
        delayL[(size_t) delayPos] = l; delayR[(size_t) delayPos] = r;
        float read = (float) delayPos - d; if (read < 0.0f) read += (float) size;
        const int i0 = (int) read % size, i1 = (i0 + 1) % size; const float fr = read - std::floor(read);
        l = delayL[(size_t) i0] + (delayL[(size_t) i1] - delayL[(size_t) i0]) * fr;
        r = delayR[(size_t) i0] + (delayR[(size_t) i1] - delayR[(size_t) i0]) * fr;
        delayPos = (delayPos + 1) % size;

        // haze: eight echo lines feeding each other
        std::array<float, lines> out;
        float sum = 0.0f;
        for (int i = 0; i < lines; ++i) { out[(size_t) i] = fdn[(size_t) i][(size_t) fdnPos[(size_t) i]]; sum += out[(size_t) i]; }
        const float house = sum * (2.0f / (float) lines);
        for (int i = 0; i < lines; ++i)
        {
            const auto k = (size_t) i;
            damp[k] += 0.45f * ((out[k] - house) * 0.86f - damp[k]);
            fdn[k][(size_t) fdnPos[k]] = damp[k] + ((i & 1) ? r : l) * 0.4f + 1.0e-18f;
            fdnPos[k] = (fdnPos[k] + 1) % (int) fdn[k].size();
        }
        const float wet = 0.22f + 0.22f * params[p_depth];
        l = l * 0.8f + wet * (out[0] + out[2] - out[4] + out[6]);
        r = r * 0.8f + wet * (out[1] - out[3] + out[5] + out[7]);

        // muffle
        const float cut = 14000.0f * std::pow(0.065f, params[p_muffle]);
        const float k = 1.0f - std::exp(-twoPi * std::min(cut, 0.45f * sr) / sr);
        smoothMuffle = smoothMuffle < 0.0f ? k : smoothMuffle + 0.002f * (k - smoothMuffle);
        lp[0] += smoothMuffle * (l - lp[0]); lp[1] += smoothMuffle * (lp[0] - lp[1]);
        lp[2] += smoothMuffle * (r - lp[2]); lp[3] += smoothMuffle * (lp[2] - lp[3]);
        l = lp[1]; r = lp[3];

        // hiss only while something is sounding, so the plug-in is silent when idle
        const float level = std::abs(l) + std::abs(r);
        envFollow += (level > envFollow ? 0.01f : 0.00002f) * (level - envFollow);
        const float h = params[p_hiss] * 0.025f * std::min(1.0f, envFollow * 12.0f);
        const float n1 = rnd() - 0.5f, n2 = rnd() - 0.5f;
        hp[0] += 0.12f * (n1 - hp[0]); hp[1] += 0.12f * (n2 - hp[1]);
        l += h * (n1 - hp[0]); r += h * (n2 - hp[1]);

        const float vol = params[p_volume] * params[p_volume] * 2.0f;
        smoothVol = smoothVol < 0.0f ? vol : smoothVol + 0.002f * (vol - smoothVol);
        l = soft(l * smoothVol); r = soft(r * smoothVol);
    }
    float osc0(float ph) const { return table[(size_t) (ph * (float) tableSize)]; }
    static float soft(float x) { x = std::clamp(x, -3.0f, 3.0f); return 0.98f * x * (27.0f + x * x) / (27.0f + 9.0f * x * x); }

    std::array<float, tableSize + 1> table {};
    std::array<Voice, maxVoices> voices {};
    std::array<Memory, memorySize> memory {};
    std::array<Pending, 8> queue {};
    std::array<NoteEvent, eventSize> events {};
    std::atomic<int> writePos { 0 }, readPos { 0 };
    int memoryCount = 0, memoryHead = 0, queueCount = 0, delayPos = 0, controlCount = 0;
    float sr = 44100.0f, clock = 0, recallWait = 3.0f, sinceLastNote = 1.0e6f, lfo1 = 0, lfo2 = 0,
          envFollow = 0, smoothVol = -1, smoothMuffle = -1;
    std::uint32_t seed = 0x1234567u;
    bool sustainDown = false;
    std::vector<float> delayL, delayR;
    std::array<std::vector<float>, lines> fdn;
    std::array<int, lines> fdnPos {};
    std::array<float, lines> damp {};
    std::array<float, 4> lp {};
    std::array<float, 2> hp {};
};
}
