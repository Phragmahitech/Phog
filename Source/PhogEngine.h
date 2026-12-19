#pragma once

/*
    Phog — moteur audio (sans JUCE, testable seul).

    Chaîne :
        NAPPE (12 voix : WAVE ou NOISE, unisson, TENSION, filtre, ADSR)
        + ÉPICES (événements courts : PING / PLUCK / DUST, tant que des notes sont tenues)
        + AIR (souffle filtré qui suit l'activité de la nappe)
          -> TON (bascule sombre / clair) -> chorus (nappe) -> bande -> reverb (FDN 8 lignes)
          -> coupe-bas -> ducking -> gain -> soft clip
    ÉVOLUTION : modulation lente (marche aléatoire ou cycle) sur la position, le filtre,
    la largeur et la densité des épices.
*/

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace phog
{
constexpr float pi = 3.14159265358979323846f;
constexpr float twoPi = 2.0f * pi;

inline float clampf (float x, float lo, float hi) noexcept { return x < lo ? lo : (x > hi ? hi : x); }
inline float dbToGain (float db) noexcept                  { return db <= -79.0f ? 0.0f : std::pow (10.0f, db * 0.05f); }
inline float noteToHz (float note) noexcept                { return 440.0f * std::exp2 ((note - 69.0f) / 12.0f); }

//==============================================================================
struct Rng
{
    uint64_t s = 0x9e3779b97f4a7c15ull;
    explicit Rng (uint64_t seed = 1) { reseed (seed); }
    void reseed (uint64_t seed) noexcept { s = seed * 0x9e3779b97f4a7c15ull + 0x632be59bd9b4e019ull; if (s == 0) s = 1; }
    uint64_t next() noexcept { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }
    float uni() noexcept     { return (float) ((next() >> 40) * (1.0 / 16777216.0)); }   // [0, 1)
    float bi() noexcept      { return uni() * 2.0f - 1.0f; }                             // [-1, 1)
    int range (int n) noexcept { return n <= 1 ? 0 : (int) (uni() * (float) n) % n; }
};

//==============================================================================
/** Filtre d'état variable (TPT, Zavalishin) : LP / BP / HP en même temps. */
struct Svf
{
    float g = 0.1f, k = 1.4f, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
    float lp = 0, bp = 0, hp = 0;

    void set (float hz, float q, float sr) noexcept
    {
        hz = clampf (hz, 10.0f, sr * 0.47f);
        g = std::tan (pi * hz / sr);
        k = 1.0f / std::max (q, 0.05f);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    void reset() noexcept { ic1 = ic2 = 0; }
    float process (float v0) noexcept
    {
        const float v3 = v0 - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        lp = v2; bp = v1; hp = v0 - k * v1 - v2;
        return lp;
    }
};

struct OnePole
{
    float a = 0.0f, z = 0.0f;
    void setHz (float hz, float sr) noexcept { a = std::exp (-twoPi * clampf (hz, 1.0f, sr * 0.45f) / sr); }
    float lp (float x) noexcept               { z = x + a * (z - x); return z; }
};

//==============================================================================
/** Wavetables intégrées : 8 formes à bande limitée (une table par octave). */
class Wavetables
{
public:
    static constexpr int size = 2048, numFrames = 8, numLevels = 11;

    static const Wavetables& get()
    {
        static const Wavetables instance;
        return instance;
    }

    static const char* frameName (int f)
    {
        static const char* names[] = { "SINE", "TRI", "SAW", "SQUARE", "PULSE", "ORGAN", "GLASS", "VOX" };
        return names[std::clamp (f, 0, numFrames - 1)];
    }

    /** Niveau de table pour une fréquence (moins d'harmoniques quand la note monte). */
    static int levelFor (float hz, float sr) noexcept
    {
        const float maxH = 0.45f * sr / std::max (hz, 1.0f);
        int level = 0;
        while (level < numLevels - 1 && (float) (1024 >> level) > maxH)
            ++level;
        return level;
    }

    const float* table (int frame, int level) const noexcept
    {
        return data.data() + ((size_t) frame * numLevels + (size_t) level) * (size + 1);
    }

    /** Lecture : position 0..1 sur les 8 formes, phase 0..1. */
    float read (float pos, int level, float phase) const noexcept
    {
        const float fp = clampf (pos, 0.0f, 1.0f) * (float) (numFrames - 1);
        const int f0 = std::min ((int) fp, numFrames - 2);
        const float ff = fp - (float) f0;
        const float x = (phase - std::floor (phase)) * (float) size;
        const int i = std::min ((int) x, size - 1);
        const float fr = x - (float) i;
        const float* t0 = table (f0, level);
        const float* t1 = table (f0 + 1, level);
        const float a = t0[i] + fr * (t0[i + 1] - t0[i]);
        const float b = t1[i] + fr * (t1[i + 1] - t1[i]);
        return a + ff * (b - a);
    }

private:
    std::vector<float> data;

    Wavetables() : data ((size_t) numFrames * numLevels * (size + 1), 0.0f)
    {
        std::vector<float> sinTab (size), cosTab (size);
        for (int i = 0; i < size; ++i)
        {
            sinTab[(size_t) i] = std::sin (twoPi * (float) i / (float) size);
            cosTab[(size_t) i] = std::cos (twoPi * (float) i / (float) size);
        }

        std::vector<float> amp (1025), buffer (size);
        for (int frame = 0; frame < numFrames; ++frame)
        {
            float framePeak = 1.0f;
            bool useCos = false;
            std::fill (amp.begin(), amp.end(), 0.0f);
            for (int n = 1; n <= 1024; ++n)
            {
                const float fn = (float) n;
                switch (frame)
                {
                    case 0: amp[(size_t) n] = n == 1 ? 1.0f : 0.0f; break;
                    case 1: amp[(size_t) n] = (n % 2 == 1) ? (((n / 2) % 2 == 0) ? 1.0f : -1.0f) / (fn * fn) : 0.0f; break;
                    case 2: amp[(size_t) n] = 1.0f / fn; break;
                    case 3: amp[(size_t) n] = (n % 2 == 1) ? 1.0f / fn : 0.0f; break;
                    case 4: amp[(size_t) n] = std::sin (pi * fn * 0.25f) / fn; useCos = true; break;
                    case 5: { static const float org[] = { 0, 1.0f, 0.6f, 0.45f, 0.3f, 0, 0.22f, 0, 0.15f };
                              amp[(size_t) n] = n <= 8 ? org[n] : 0.0f; break; }
                    case 6: amp[(size_t) n] = (n == 1 || n == 3 || n == 5 || n == 9 || n == 13 || n == 21) ? 1.0f / std::sqrt (fn) : 0.0f; break;
                    case 7: { const float f1 = std::exp (-0.5f * (fn - 5.0f) * (fn - 5.0f) / 3.0f);
                              const float f2 = std::exp (-0.5f * (fn - 13.0f) * (fn - 13.0f) / 8.0f);
                              amp[(size_t) n] = (0.25f / fn + f1 + 0.6f * f2) / std::sqrt (fn); break; }
                    default: break;
                }
            }

            for (int level = 0; level < numLevels; ++level)
            {
                const int maxH = 1024 >> level;
                std::fill (buffer.begin(), buffer.end(), 0.0f);
                for (int n = 1; n <= maxH; ++n)
                {
                    const float a = amp[(size_t) n];
                    if (std::abs (a) < 1.0e-12f)
                        continue;
                    const auto& t = useCos ? cosTab : sinTab;
                    int idx = 0;
                    for (int i = 0; i < size; ++i, idx = (idx + n) & (size - 1))
                        buffer[(size_t) i] += a * t[(size_t) idx];
                }
                float peak = 1.0e-9f;
                for (float v : buffer)
                    peak = std::max (peak, std::abs (v));
                // Même niveau à tous les étages : on normalise sur la table complète.
                if (level == 0)
                    framePeak = peak;
                float* out = data.data() + ((size_t) frame * numLevels + (size_t) level) * (size + 1);
                for (int i = 0; i < size; ++i)
                    out[i] = buffer[(size_t) i] / framePeak;
                out[size] = out[0];
            }
        }
    }
};

//==============================================================================
struct Adsr
{
    enum class Stage { idle, attack, decay, sustain, release };
    Stage stage = Stage::idle;
    float level = 0.0f, attackStep = 0.01f, decayCoef = 0.999f, releaseCoef = 0.999f, sustain = 0.8f;

    void set (float attackMs, float decayMs, float sustainLevel, float releaseMs, float sr) noexcept
    {
        attackStep = 1.0f / std::max (1.0f, attackMs * 0.001f * sr);
        decayCoef = std::exp (-6.9f / std::max (1.0f, decayMs * 0.001f * sr));      // ~ -60 dB sur la durée
        releaseCoef = std::exp (-6.9f / std::max (1.0f, releaseMs * 0.001f * sr));
        sustain = clampf (sustainLevel, 0.0f, 1.0f);
    }
    void noteOn() noexcept  { stage = Stage::attack; }
    void noteOff() noexcept { if (stage != Stage::idle) stage = Stage::release; }
    bool active() const noexcept { return stage != Stage::idle; }

    float next() noexcept
    {
        switch (stage)
        {
            case Stage::idle: return 0.0f;
            case Stage::attack:
                level += attackStep;
                if (level >= 1.0f) { level = 1.0f; stage = Stage::decay; }
                break;
            case Stage::decay:
                level = sustain + (level - sustain) * decayCoef;
                if (std::abs (level - sustain) < 1.0e-4f) { level = sustain; stage = Stage::sustain; }
                break;
            case Stage::sustain: level = sustain; break;
            case Stage::release:
                level *= releaseCoef;
                if (level < 1.0e-5f) { level = 0.0f; stage = Stage::idle; }
                break;
        }
        return level;
    }
};

//==============================================================================
enum class PlayMode { tuned = 0, drone = 1, untuned = 2 };
/** OSC 1 de la nappe. Index 2 : « GRAIN » en v2, « OFF » depuis la v3 (le granulaire est devenu l'OSC 3). */
enum class PadEngine { wave = 0, noise = 1, off = 2 };
/** Ordre fixe (les projets gardent l'index) : les types v2 viennent après MIX. */
enum class SpiceType { ping = 0, pluck = 1, dust = 2, mix = 3, bell = 4, chirp = 5, drop = 6, glitch = 7, grain = 8 };
enum class EvoShape { wander = 0, cycle = 1 };
enum class DuckMode { off = 0, steps = 1, sidechain = 2 };

/** Un sample pour le granulaire (racine : C3 = note 60). */
struct Sample
{
    std::vector<float> L, R;
    double sampleRate = 48000.0;
    int length() const noexcept { return (int) L.size(); }
    float read (const std::vector<float>& ch, double pos) const noexcept
    {
        const int n = (int) ch.size();
        if (n < 2) return 0.0f;
        if (pos >= 0.0 && pos < (double) (n - 1))
        {
            const int i = (int) pos;
            const float f = (float) (pos - (double) i);
            const float* d = ch.data() + i;
            return d[0] + f * (d[1] - d[0]);
        }
        pos = std::fmod (pos, (double) n);
        if (pos < 0.0) pos += (double) n;
        const int i = (int) pos;
        const float f = (float) (pos - (double) i);
        const float a = ch[(size_t) i], b = ch[(size_t) ((i + 1) % n)];
        return a + f * (b - a);
    }

    /** Texture intégrée (quand aucun sample n'est chargé) : voix vocales et vitreuses accordées sur C3,
        souffle résonant, le tout qui évolue sur 8 secondes. */
    static const Sample& builtin()
    {
        static const Sample t = makeTexture();
        return t;
    }

    static Sample makeTexture()
    {
        Sample t;
        t.sampleRate = 48000.0;
        const int n = 8 * 48000;
        t.L.assign ((size_t) n, 0.0f);
        t.R.assign ((size_t) n, 0.0f);
        const auto& tables = Wavetables::get();
        Rng rng (0x7e47u);
        const float f0 = 261.6256f / 2.0f;          // C3
        const float ratios[] = { 1.0f, 2.0f, 1.5f, 3.0f, 4.0f };
        std::array<float, 10> ph {};
        for (auto& x : ph) x = rng.uni();
        Svf res1, res2;
        res1.set (f0 * 4.0f, 30.0f, 48000.0f);
        res2.set (f0 * 6.0f, 30.0f, 48000.0f);
        float peak = 1.0e-6f;
        for (int i = 0; i < n; ++i)
        {
            const float tt = (float) i / 48000.0f;
            float l = 0.0f, r = 0.0f;
            for (int k = 0; k < 5; ++k)
            {
                const float pos = 0.6f + 0.4f * std::sin (0.35f * tt + (float) k);
                const float amp = (0.5f + 0.5f * std::sin (0.6f * tt * (1.0f + 0.3f * (float) k) + (float) k * 1.7f)) / (1.0f + (float) k * 0.6f);
                for (int side = 0; side < 2; ++side)
                {
                    float& p = ph[(size_t) (k * 2 + side)];
                    const float hz = f0 * ratios[k] * (1.0f + (side ? 0.0021f : -0.0019f));
                    const float v = tables.read (pos, Wavetables::levelFor (hz, 48000.0f), p) * amp;
                    p += hz / 48000.0f; if (p >= 1.0f) p -= 1.0f;
                    (side ? r : l) += v;
                }
            }
            const float nz = rng.bi() * (0.4f + 0.4f * std::sin (1.3f * tt));
            res1.process (nz); res2.process (nz);
            l += res1.bp * 0.6f; r += res2.bp * 0.6f;
            // micro-événements (craquements doux)
            if (rng.uni() < 0.00006f) { const int len = 200 + rng.range (800); const float a = 0.4f * rng.uni(); for (int j = 0; j < len && i + j < n; ++j) { const float e = a * std::exp (-(float) j / 120.0f) * rng.bi(); t.L[(size_t) (i + j)] += e; t.R[(size_t) (i + j)] += e * 0.7f; } }
            t.L[(size_t) i] += l; t.R[(size_t) i] += r;
        }
        for (int i = 0; i < n; ++i) peak = std::max ({ peak, std::abs (t.L[(size_t) i]), std::abs (t.R[(size_t) i]) });
        // fondu aux bords pour que la boucle ne claque pas
        for (int i = 0; i < n; ++i)
        {
            const float edge = std::min (1.0f, std::min ((float) i, (float) (n - 1 - i)) / 2400.0f);
            t.L[(size_t) i] *= 0.9f * edge / peak;
            t.R[(size_t) i] *= 0.9f * edge / peak;
        }
        return t;
    }
};

/** Tous les réglages, en unités réelles. */
struct Params
{
    PlayMode mode = PlayMode::tuned;

    // NAPPE
    PadEngine engine = PadEngine::wave;
    float position = 0.3f;       // 0..1 (WAVE : forme ; NOISE : brillance des résonances)
    int unison = 5;              // 1..7
    float detune = 14.0f;        // cents
    float width = 0.8f;          // 0..1
    float drift = 0.35f;         // 0..1
    int octave = 0;              // -2..+2
    float focus = 0.6f;          // NOISE : finesse des résonances 0..1
    float padLevel = -6.0f;      // dB
    float cutoff = 3500.0f;      // Hz
    float resonance = 0.15f;     // 0..1
    float attackMs = 1200.0f, decayMs = 2000.0f, sustain = 0.85f, releaseMs = 3500.0f;

    // GRAIN (OSC 3 de la nappe, en plus de WAVE / NOISE)
    bool grainOn = false;
    float grainLevel = -6.0f;    // dB
    float grainPos = 0.3f;       // 0..1 dans le sample (point 1)
    static constexpr int maxPoints = 8;
    int grainPoints = 1;         // points de lecture actifs (1..8)
    std::array<float, maxPoints> pointPos { 0.3f, 0.1f, 0.5f, 0.7f, 0.2f, 0.6f, 0.85f, 0.45f };
    std::array<float, maxPoints> pointLevel { 1, 1, 1, 1, 1, 1, 1, 1 };
    std::array<float, maxPoints> pointTune {};       // demi-tons
    std::array<float, maxPoints> pointPan {};        // -1..1
    float grainScan = 0.1f;      // -1..1 (1 = vitesse réelle)
    float grainSpray = 0.15f;    // 0..1
    float grainSizeMs = 140.0f;
    float grainDensity = 24.0f;  // grains par seconde et par voix
    float grainPitch = 0.0f;     // 0..1 : grains à l'octave / la quinte
    float grainReverse = 0.0f;   // 0..1 probabilité
    bool freeze = false;

    // Macros
    float tension = 0.0f;        // 0..1
    float tone = 0.0f;           // -1 sombre .. +1 clair

    // ÉPICES
    bool spiceOn = true;
    SpiceType spiceType = SpiceType::ping;
    float spiceDensity = 4.0f;   // événements par mesure
    bool spiceSync = true;
    float spiceBlur = 0.2f;      // 0..1
    int spiceRange = 2;          // octaves
    float spiceDecayMs = 600.0f;
    float spiceTone = 0.5f;      // 0..1
    float spiceSpread = 0.8f;    // 0..1
    float spiceLevel = -12.0f;   // dB
    float spiceSpace = 0.8f;     // 0..1 envoi reverb propre
    float spiceRatio = 1.41f;    // rapport modulateur / porteuse (PING, BELL, CHIRP)
    float spiceFm = 0.5f;        // 0..1 indice de modulation
    float spiceFmDecay = 0.35f;  // 0..1 durée de l'indice (relative au decay)
    float spiceSweep = 0.0f;     // demi-tons : départ au-dessus (+) ou au-dessous (-) de la note
    float spiceSweepMs = 60.0f;
    float spiceVariety = 0.3f;   // 0..1 : chaque événement tire ses réglages autour des valeurs
    float spiceCrush = 0.0f;     // 0..1
    float spiceDelay = 0.2f;     // 0..1 mix du delay ping-pong
    float spiceDelayBeats = 0.75f;
    float spiceDelayFb = 0.45f;

    // AIR
    float airLevel = -30.0f;     // dB
    float airColor = 3000.0f;    // Hz
    float airMotion = 0.5f;      // 0..1

    // ÉVOLUTION
    bool evoSync = true;
    float evoBars = 8.0f;
    float evoSeconds = 12.0f;
    EvoShape evoShape = EvoShape::wander;
    float evoDepth = 0.4f;       // 0..1

    // ESPACE
    float space = 0.45f;         // mix reverb 0..1
    float size = 0.6f;           // 0..1
    float damp = 0.4f;           // 0..1
    float chorus = 0.3f;         // 0..1
    float tape = 0.15f;          // 0..1

    // PSY
    DuckMode duckMode = DuckMode::off;
    float duckRate = 1.0f;       // en temps (1 = noire, 0.5 = croche)
    float duckAmount = 0.6f;     // 0..1
    float duckReleaseMs = 180.0f;
    bool lowCut = true;
    float lowCutHz = 180.0f;

    float outGain = 0.0f;        // dB
};

struct Transport
{
    bool playing = false;
    bool hasPpq = false;
    double ppq = 0.0;
    double bpm = 120.0;
};

struct MidiEvent
{
    int sample = 0;
    enum Type { noteOn, noteOff, sustain, allOff } type = noteOn;
    int note = 60;
    float velocity = 1.0f;
    bool pedalDown = false;
};

//==============================================================================
/** Une voix de nappe. */
struct PadVoice
{
    static constexpr int maxOsc = 7, maxTension = 3, numRes = 4;

    int note = -1;
    bool held = false;          // touche enfoncée (ou tenue par la pédale / le drone)
    bool released = false;
    uint64_t age = 0;
    float velocity = 1.0f;
    Adsr env;

    std::array<float, maxOsc> phase {}, randOffset {}, driftNow {}, driftTarget {};
    std::array<float, maxOsc> inc {}, panL {}, panR {};
    std::array<int, maxOsc> level {};
    std::array<float, maxTension> tPhase {}, tInc {};
    std::array<int, maxTension> tLevel {};
    std::array<Svf, numRes> resL {}, resR {};
    std::array<float, numRes> resGain {};
    Svf filterL, filterR;
    int numOsc = 1, numT = 0;
    float tGain = 0.0f, oscGain = 1.0f;

    // GRAIN
    struct Grain { bool active = false; double pos = 0.0; double inc = 1.0; int age = 0, len = 1; float panL = 0.7f, panR = 0.7f, phase = 0.0f, phaseInc = 1.0f; };
    static constexpr int maxGrains = 64;
    std::array<Grain, maxGrains> grains {};
    std::array<double, Params::maxPoints> heads {};   // une tête de lecture par point
    double playhead = 0.0;                            // (= tête du point 1, pour l'écran)
    float grainTimer = 0.0f, grainRate = 1.0f;
    int numGrains = 0;

    bool active() const noexcept { return env.active(); }
};

/** Un événement d'épice. */
struct SpiceVoice
{
    bool active = false;
    SpiceType type = SpiceType::ping;
    float freq = 440.0f, amp = 0.0f, ampCoef = 0.999f, attack = 0.0f, attackStep = 0.05f;
    float panL = 0.7f, panR = 0.7f;
    // hauteur : balayage exponentiel vers la note
    float baseInc = 0.01f, sweepSt = 0.0f, sweepEnv = 0.0f, sweepCoef = 0.99f;
    // FM (PING, BELL, CHIRP)
    float carPhase = 0.0f, modPhase = 0.0f, mod2Phase = 0.0f, modRatio = 1.41f, mod2Ratio = 3.53f;
    float index = 0.0f, index2 = 0.0f, indexCoef = 0.999f;
    // PLUCK
    std::vector<float> line;
    int linePos = 0, exciteLeft = 0;
    float lineDelay = 100.0f, loopGain = 0.99f, damp = 0.5f, last = 0.0f;
    OnePole excite;
    // DUST / DROP
    Svf band;
    int burstLeft = 0, clicksLeft = 0, clickGap = 0, clickTimer = 0;
    // GLITCH
    float hold = 0.0f, noiseMix = 0.3f;
    int holdLeft = 0, holdPeriod = 4, gateLeft = 0, gatePeriod = 1000;
    bool gateOn = true;
    // GRAIN
    double gPos = 0.0, gInc = 1.0;
    int gAge = 0, gLen = 1000;
};

//==============================================================================
/** Reverb : 4 allpass de diffusion + FDN 8 lignes (Hadamard), amortissement dans la boucle. */
class Reverb
{
public:
    void prepare (float sampleRate)
    {
        sr = sampleRate;
        const int maxLen = (int) (0.075f * 2.6f * sr) + 8;
        for (auto& l : lines) { l.buf.assign ((size_t) maxLen, 0.0f); l.pos = 0; }
        static const float apMs[] = { 4.7f, 3.6f, 12.7f, 9.3f };
        for (int i = 0; i < 4; ++i)
        {
            ap[(size_t) i].buf.assign ((size_t) (apMs[i] * 0.001f * sr) + 2, 0.0f);
            ap[(size_t) i].pos = 0;
        }
        reset();
    }
    void reset()
    {
        for (auto& l : lines) { std::fill (l.buf.begin(), l.buf.end(), 0.0f); l.damp.z = 0.0f; }
        for (auto& a : ap) std::fill (a.buf.begin(), a.buf.end(), 0.0f);
    }

    void set (float size, float damp)
    {
        static const float baseMs[] = { 29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 59.9f, 67.7f, 73.1f };
        const float scale = 0.5f + 2.0f * clampf (size, 0.0f, 1.0f);
        const float rt60 = 1.2f + 16.0f * size * size;
        for (int i = 0; i < 8; ++i)
        {
            auto& l = lines[(size_t) i];
            l.len = std::min ((int) l.buf.size() - 2, std::max (8, (int) (baseMs[i] * 0.001f * sr * scale)));
            l.gain = std::pow (10.0f, -3.0f * (float) l.len / (rt60 * sr));
            l.damp.setHz (16000.0f * std::pow (0.06f, clampf (damp, 0.0f, 1.0f)), sr);
        }
    }

    void process (float inL, float inR, float& outL, float& outR) noexcept
    {
        float x = (inL + inR) * 0.5f;
        for (auto& a : ap)
        {
            const float d = a.buf[(size_t) a.pos];
            const float y = -0.6f * x + d;
            a.buf[(size_t) a.pos] = x + 0.6f * y;
            if (++a.pos >= (int) a.buf.size()) a.pos = 0;
            x = y;
        }
        const float side = (inL - inR) * 0.5f;

        std::array<float, 8> o {};
        for (int i = 0; i < 8; ++i)
        {
            auto& l = lines[(size_t) i];
            int rp = l.pos - l.len;
            if (rp < 0) rp += (int) l.buf.size();
            o[(size_t) i] = l.damp.lp (l.buf[(size_t) rp]) * l.gain;
        }
        // Hadamard 8
        std::array<float, 8> h = o;
        for (int step = 1; step < 8; step <<= 1)
            for (int i = 0; i < 8; i += step * 2)
                for (int j = i; j < i + step; ++j)
                {
                    const float a = h[(size_t) j], b = h[(size_t) (j + step)];
                    h[(size_t) j] = a + b;
                    h[(size_t) (j + step)] = a - b;
                }
        const float norm = 0.35355339f;   // 1 / sqrt(8)
        for (int i = 0; i < 8; ++i)
        {
            auto& l = lines[(size_t) i];
            const float in = (i & 1) ? x - side * 0.5f : x + side * 0.5f;
            l.buf[(size_t) l.pos] = h[(size_t) i] * norm + in;
            if (++l.pos >= (int) l.buf.size()) l.pos = 0;
        }
        outL = (o[0] + o[2] + o[4] + o[6]) * 0.5f;
        outR = (o[1] + o[3] + o[5] + o[7]) * 0.5f;
    }

private:
    struct Line { std::vector<float> buf; int pos = 0, len = 100; float gain = 0.5f; OnePole damp; };
    struct Allpass { std::vector<float> buf; int pos = 0; };
    std::array<Line, 8> lines;
    std::array<Allpass, 4> ap;
    float sr = 48000.0f;
};

/** Ligne de retard modulée (chorus, bande). */
struct ModDelay
{
    std::vector<float> buf;
    int pos = 0;
    void prepare (int maxSamples) { buf.assign ((size_t) maxSamples + 4, 0.0f); pos = 0; }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); }
    float process (float x, float delaySamples) noexcept
    {
        buf[(size_t) pos] = x;
        const int n = (int) buf.size();
        delaySamples = clampf (delaySamples, 1.0f, (float) (n - 3));
        float rp = (float) pos - delaySamples;
        if (rp < 0.0f) rp += (float) n;
        int i = (int) rp;
        if (i >= n) { i -= n; rp -= (float) n; }
        const float f = std::max (0.0f, rp - (float) i);
        const float a = buf[(size_t) i], b = buf[(size_t) ((i + 1) % n)];
        if (++pos >= n) pos = 0;
        return a + f * (b - a);
    }
};

//==============================================================================
class Engine
{
public:
    static constexpr int numVoices = 12, numSpices = 16, blockSize = 32;

    Engine() : tables (Wavetables::get()), texture (Sample::builtin())
    {
        for (int i = 0; i < hannSize; ++i)
            hann[(size_t) i] = 0.5f - 0.5f * std::cos (twoPi * (float) i / (float) (hannSize - 1));
        hann[(size_t) hannSize] = 0.0f;
    }

    /** Sample du granulaire (nullptr : texture intégrée). Appelé depuis un autre fil : le sample doit
        rester vivant tant que le moteur peut le lire (voir le processeur). */
    void setSample (const Sample* sample) noexcept   { external.store (sample); }
    bool hasExternalSample() const noexcept          { return external.load() != nullptr; }
    /** Têtes de lecture (0..1) de la voix la plus récente, pour l'écran. Renvoie le nombre de points (0 si aucune voix). */
    int getGrainPlayheads (float* out) const noexcept
    {
        const PadVoice* best = nullptr;
        for (auto& v : voices) if (v.active() && (best == nullptr || v.age > best->age)) best = &v;
        const Sample* smp = current != nullptr ? current : &texture;
        if (best == nullptr || smp->length() < 2) return 0;
        const int n = std::clamp (params.grainPoints, 1, Params::maxPoints);
        for (int k = 0; k < n; ++k)
        {
            double ph = std::fmod (best->heads[(size_t) k], (double) smp->length());
            if (ph < 0) ph += smp->length();
            out[k] = (float) (ph / smp->length());
        }
        return n;
    }

    /** Position de lecture du granulaire (0..1) de la voix la plus récente, pour l'écran ; -1 si aucune. */
    float getGrainPlayhead() const noexcept
    {
        const PadVoice* best = nullptr;
        for (auto& v : voices) if (v.active() && (best == nullptr || v.age > best->age)) best = &v;
        const Sample* smp = current != nullptr ? current : &texture;
        if (best == nullptr || smp->length() < 2) return -1.0f;
        double ph = std::fmod (best->playhead, (double) smp->length());
        if (ph < 0) ph += smp->length();
        return (float) (ph / smp->length());
    }

    void prepare (double sampleRate, int maxBlock)
    {
        sr = (float) sampleRate;
        (void) maxBlock;
        reverb.prepare (sr);
        chorusL.prepare ((int) (0.04f * sr));
        chorusR.prepare ((int) (0.04f * sr));
        tapeL.prepare ((int) (0.02f * sr));
        tapeR.prepare ((int) (0.02f * sr));
        const int lineLen = (int) (sr / 30.0f) + 8;
        for (auto& s : spices)
            s.line.assign ((size_t) lineLen, 0.0f);
        delayL.assign ((size_t) (2.5f * sr) + 8, 0.0f);
        delayR.assign ((size_t) (2.5f * sr) + 8, 0.0f);
        reset();
    }

    void reset()
    {
        for (auto& v : voices) { v.env = Adsr(); v.note = -1; v.held = v.released = false; v.filterL.reset(); v.filterR.reset(); }
        for (auto& s : spices) s.active = false;
        for (auto& v : voices) v.numGrains = 0;
        liveGrains = 0;
        std::fill (delayL.begin(), delayL.end(), 0.0f);
        std::fill (delayR.begin(), delayR.end(), 0.0f);
        delayPos = 0; delayDampL.z = delayDampR.z = 0.0f; crushHoldL = crushHoldR = 0.0f; crushCount = 0;
        reverb.reset();
        chorusL.reset(); chorusR.reset(); tapeL.reset(); tapeR.reset();
        for (auto& f : lowCutL) f.reset();
        for (auto& f : lowCutR) f.reset();
        airL.reset(); airR.reset();
        sustainPedal = false;
        keysDown = 0;
        pendingSpices.clear();
        duckGain = duckSmooth = 1.0f;
        duckPhase = 1.0e9f;
        scEnv = 0.0f;
        activity = 0.0f;
        evoValue = evoCurrent = evoTarget = 0.0f;
        samplesSinceTarget = 1 << 30;
        freeBeat = 0.0;
        lastDuckStep = lastSpiceStep = -1;
        nextFreeSpice = 0.0;
        reverbSet = false;
        tiltL.z = tiltR.z = 0.0f;
    }

    void setParams (const Params& p) noexcept { params = p; }
    const Params& getParams() const noexcept  { return params; }
    void setSeed (uint64_t seed) noexcept     { rng.reseed (seed); }

    /** Sidechain optionnel (nullptr si absent), même longueur que le bloc. */
    void process (float* outL, float* outR, int numSamples, const std::vector<MidiEvent>& midi,
                  const Transport& transport, const float* scL = nullptr, const float* scR = nullptr)
    {
        updateBlockState (numSamples, transport);

        size_t ev = 0;
        int done = 0;
        while (done < numSamples)
        {
            while (ev < midi.size() && midi[ev].sample <= done)
                handleMidi (midi[ev++]);
            int chunk = std::min (blockSize, numSamples - done);
            if (ev < midi.size())
                chunk = std::min (chunk, std::max (1, midi[ev].sample - done));
            renderChunk (outL + done, outR + done, chunk, done, transport,
                         scL != nullptr ? scL + done : nullptr, scR != nullptr ? scR + done : nullptr);
            done += chunk;
        }
        while (ev < midi.size())
            handleMidi (midi[ev++]);

        beatAtBlockStart += (double) numSamples * beatsPerSample;
    }

    // Affichage / tests
    float getEvolution() const noexcept         { return evoValue; }
    float getActivity() const noexcept          { return activity; }
    float getDuckGain() const noexcept          { return duckSmooth; }
    int getActiveVoices() const noexcept        { int n = 0; for (auto& v : voices) n += v.active() ? 1 : 0; return n; }
    int getActiveSpices() const noexcept        { int n = 0; for (auto& s : spices) n += s.active ? 1 : 0; return n; }
    uint32_t getSpiceCount() const noexcept     { return spiceCounter; }
    /** Dernier événement d'épice : position stéréo (-1..1) et hauteur relative (0..1), pour l'écran. */
    float lastSpicePan = 0.0f, lastSpiceHeight = 0.5f;
    const PadVoice& voice (int i) const noexcept { return voices[(size_t) i]; }

private:
    //--------------------------------------------------------------------------
    void handleMidi (const MidiEvent& e)
    {
        switch (e.type)
        {
            case MidiEvent::noteOn:  noteOn (e.note, e.velocity); break;
            case MidiEvent::noteOff: noteOff (e.note); break;
            case MidiEvent::sustain:
                sustainPedal = e.pedalDown;
                if (! sustainPedal && params.mode != PlayMode::drone)
                    for (auto& v : voices)
                        if (v.active() && ! v.held && ! v.released) { v.released = true; v.env.noteOff(); }
                break;
            case MidiEvent::allOff:
                for (auto& v : voices) { v.held = false; v.released = true; v.env.noteOff(); }
                keysDown = 0;
                break;
        }
    }

    void noteOn (int note, float velocity)
    {
        if (params.mode == PlayMode::drone && keysDown == 0)
            for (auto& v : voices)                      // nouvel accord : l'ancien drone s'éteint
                if (v.active() && ! v.released) { v.released = true; v.held = false; v.env.noteOff(); }
        ++keysDown;

        // Même note déjà en jeu : on la relance sur la même voix
        PadVoice* target = nullptr;
        for (auto& v : voices)
            if (v.active() && v.note == note) { target = &v; break; }
        if (target == nullptr)
            for (auto& v : voices)
                if (! v.active()) { target = &v; break; }
        if (target == nullptr)
        {
            // vol : la voix relâchée la plus faible, sinon la plus ancienne
            float best = 2.0f;
            for (auto& v : voices)
                if (v.released && v.env.level < best) { best = v.env.level; target = &v; }
            if (target == nullptr)
            {
                uint64_t oldest = UINT64_MAX;
                for (auto& v : voices)
                    if (v.age < oldest) { oldest = v.age; target = &v; }
            }
        }

        auto& v = *target;
        const bool fresh = ! v.active();
        v.note = note;
        v.held = true;
        v.released = false;
        v.velocity = 0.55f + 0.45f * clampf (velocity, 0.0f, 1.0f);
        v.age = ++voiceCounter;
        for (int i = 0; i < PadVoice::maxOsc; ++i)
        {
            if (fresh)
                v.phase[(size_t) i] = rng.uni();
            v.randOffset[(size_t) i] = rng.bi();
            v.driftNow[(size_t) i] = v.driftTarget[(size_t) i] = rng.bi() * 0.5f;
        }
        for (int i = 0; i < PadVoice::maxTension; ++i)
            if (fresh) v.tPhase[(size_t) i] = rng.uni();
        if (fresh)
        {
            v.filterL.reset(); v.filterR.reset();
            for (auto& r : v.resL) r.reset();
            for (auto& r : v.resR) r.reset();
        }
        if (fresh)
        {
            const Sample* smp = external.load();
            if (smp == nullptr || smp->length() < 2) smp = &texture;
            for (int k = 0; k < Params::maxPoints; ++k)
                v.heads[(size_t) k] = (double) modPointPos[(size_t) k] * smp->length();
            v.playhead = v.heads[0];
            v.grainTimer = 0.0f;
            liveGrains -= v.numGrains;
            v.numGrains = 0;
        }
        v.env.set (params.attackMs, params.decayMs, params.sustain, params.releaseMs, sr);
        v.env.noteOn();
        configureVoice (v);
    }

    void noteOff (int note)
    {
        keysDown = std::max (0, keysDown - 1);
        if (params.mode == PlayMode::drone)
        {
            for (auto& v : voices)                          // le drone tient jusqu'au prochain accord
                if (v.active() && v.note == note) v.held = false;
            return;
        }
        for (auto& v : voices)
            if (v.active() && v.note == note && v.held)
            {
                v.held = false;
                if (! sustainPedal) { v.released = true; v.env.noteOff(); }
            }
    }

    //--------------------------------------------------------------------------
    void updateBlockState (int numSamples, const Transport& t)
    {
        bpm = (t.bpm > 1.0 && t.bpm < 1000.0) ? t.bpm : 120.0;
        beatsPerSample = bpm / 60.0 / (double) sr;
        if (t.playing && t.hasPpq)
            beatAtBlockStart = t.ppq;
        else if (! t.playing)
            beatAtBlockStart = freeBeat;                    // horloge interne quand l'hôte est à l'arrêt
        freeBeat = beatAtBlockStart + (double) numSamples * beatsPerSample;

        if (! reverbSet || std::abs (params.size - lastSize) > 1.0e-6f || std::abs (params.damp - lastDamp) > 1.0e-6f)
        {
            reverb.set (params.size, params.damp);
            lastSize = params.size; lastDamp = params.damp;
            reverbSet = true;
        }

        // ÉVOLUTION
        const double periodSec = params.evoSync ? params.evoBars * 4.0 * 60.0 / bpm : params.evoSeconds;
        const float period = (float) std::max (0.25, periodSec);
        if (params.evoShape == EvoShape::cycle)
        {
            double ph;
            if (params.evoSync)
                ph = beatAtBlockStart / (params.evoBars * 4.0);
            else
                ph = evoFreePhase;
            evoFreePhase += (double) numSamples / ((double) period * sr);
            evoValue = std::sin (twoPi * (float) (ph - std::floor (ph)));
        }
        else
        {
            samplesSinceTarget += numSamples;
            if ((float) samplesSinceTarget > period * 0.25f * sr)
            {
                evoTarget = clampf (evoTarget * 0.3f + rng.bi() * 0.9f, -1.0f, 1.0f);
                samplesSinceTarget = 0;
            }
            const float coef = std::exp (-(float) numSamples / (period / 6.0f * sr));
            evoCurrent = evoTarget + (evoCurrent - evoTarget) * coef;
            evoValue = evoCurrent;
        }

        current = external.load();
        if (current == nullptr || current->length() < 2) current = &texture;

        // Paramètres dépendants de l'ÉVOLUTION et des macros
        const float e = evoValue * params.evoDepth;
        modGrainPos = clampf (params.grainPos + 0.25f * e, 0.0f, 1.0f);
        {
            numPoints = std::clamp (params.grainPoints, 1, Params::maxPoints);
            float total = 0.0f;
            for (int k = 0; k < Params::maxPoints; ++k)
            {
                const float base = k == 0 ? params.grainPos : params.pointPos[(size_t) k];
                modPointPos[(size_t) k] = clampf (base + 0.25f * e, 0.0f, 1.0f);
                const float lvl = k < numPoints ? clampf (params.pointLevel[(size_t) k], 0.0f, 1.0f) : 0.0f;
                total += lvl;
                pointCdf[(size_t) k] = total;
            }
            pointTotal = total;
        }
        modPosition = clampf (params.position + 0.35f * e, 0.0f, 1.0f);
        modCutoff = clampf (params.cutoff * std::exp2 (2.0f * e + 1.5f * params.tone), 40.0f, 20000.0f);
        modWidth = clampf (params.width * (1.0f + 0.4f * e), 0.0f, 1.0f);
        modDensity = params.spiceDensity * std::exp2 (1.2f * e);

        const float tiltDb = 6.0f * params.tone;
        tiltLow = dbToGain (-tiltDb);
        tiltHigh = dbToGain (tiltDb);
        tiltL.setHz (700.0f, sr); tiltR.a = tiltL.a;

        for (auto& f : lowCutL) f.set (params.lowCutHz, 0.707f, sr);
        for (auto& f : lowCutR) f.set (params.lowCutHz, 0.707f, sr);

        airMotionPhase += (float) numSamples / sr * (0.03f + 0.15f * params.airMotion);
        const float airMod = std::exp2 (params.airMotion * 1.5f * std::sin (twoPi * airMotionPhase) + params.tone);
        airL.set (params.airColor * airMod, 0.9f, sr);
        airR.set (params.airColor * airMod * 1.07f, 0.9f, sr);

        // en quittant DRONE : les notes lâchées s'éteignent
        if (params.mode != PlayMode::drone && ! sustainPedal)
            for (auto& v : voices)
                if (v.active() && ! v.held && ! v.released) { v.released = true; v.env.noteOff(); }

        for (auto& v : voices)
            if (v.active())
            {
                v.env.set (params.attackMs, params.decayMs, params.sustain, params.releaseMs, sr);
                configureVoice (v);
                updateDrift (v, numSamples);
            }
    }

    void updateDrift (PadVoice& v, int numSamples)
    {
        const float coef = std::exp (-(float) numSamples / (1.6f * sr));
        for (int i = 0; i < v.numOsc; ++i)
        {
            if (rng.uni() < (float) numSamples / (2.5f * sr))
                v.driftTarget[(size_t) i] = rng.bi();
            v.driftNow[(size_t) i] = v.driftTarget[(size_t) i] + (v.driftNow[(size_t) i] - v.driftTarget[(size_t) i]) * coef;
        }
    }

    /** Fréquences, niveaux de table, panoramiques et résonances d'une voix (appelé chaque bloc). */
    void configureVoice (PadVoice& v)
    {
        const bool untuned = params.mode == PlayMode::untuned;
        const float baseNote = (float) v.note + 12.0f * (float) params.octave;
        const int n = std::clamp (params.unison, 1, PadVoice::maxOsc);
        v.numOsc = n;
        v.oscGain = 1.0f / std::sqrt ((float) n);

        for (int i = 0; i < n; ++i)
        {
            // ordre : centre, puis alternance gauche / droite qui s'écarte
            const float s = n == 1 ? 0.0f : -1.0f + 2.0f * (float) i / (float) (n - 1);
            float cents = params.detune * s + params.drift * 18.0f * v.driftNow[(size_t) i];
            if (untuned)
                cents += 700.0f * v.randOffset[(size_t) i];       // grappe sans hauteur nette
            const float hz = noteToHz (baseNote + cents / 100.0f);
            v.inc[(size_t) i] = std::min (hz / sr, 0.45f);          // au-delà de Nyquist : borné
            v.level[(size_t) i] = Wavetables::levelFor (hz, sr);
            const float pan = clampf (s * modWidth * ((i & 1) ? -1.0f : 1.0f), -1.0f, 1.0f);
            v.panL[(size_t) i] = std::cos ((pan + 1.0f) * pi * 0.25f);
            v.panR[(size_t) i] = std::sin ((pan + 1.0f) * pi * 0.25f);
        }

        // TENSION : un intervalle de plus en plus dissonant
        static const float intervals[] = { 7.0f, 5.0f, 10.0f, 6.0f, 1.0f };
        if (params.tension > 0.01f)
        {
            const int idx = std::min (4, (int) (params.tension * 5.0f));
            v.numT = std::min (n, PadVoice::maxTension);
            v.tGain = 0.55f / std::sqrt ((float) v.numT);
            for (int i = 0; i < v.numT; ++i)
            {
                const float s = v.numT == 1 ? 0.0f : -1.0f + 2.0f * (float) i / (float) (v.numT - 1);
                float cents = params.detune * s * 1.3f;
                if (untuned) cents += 700.0f * v.randOffset[(size_t) (6 - i)];
                const float hz = noteToHz (baseNote + intervals[idx] + cents / 100.0f);
                v.tInc[(size_t) i] = std::min (hz / sr, 0.45f);
                v.tLevel[(size_t) i] = Wavetables::levelFor (hz, sr);
            }
        }
        else
            v.numT = 0;

        // NOISE : 4 résonateurs accordés (ou inharmoniques en UNTUNED)
        static const float harmonic[] = { 1.0f, 2.0f, 3.0f, 4.0f };
        static const float inharmonic[] = { 1.0f, 1.37f, 2.21f, 3.63f };
        const float f0 = noteToHz (baseNote);
        const float q = 2.0f + 220.0f * params.focus * params.focus;
        for (int r = 0; r < PadVoice::numRes; ++r)
        {
            const float ratio = untuned ? inharmonic[r] : harmonic[r];
            const float hz = f0 * ratio * (1.0f + 0.003f * params.drift * v.driftNow[(size_t) r]);
            v.resL[(size_t) r].set (hz, q, sr);
            v.resR[(size_t) r].set (hz * (1.0f + 0.002f * modWidth), q, sr);
            // position : de la fondamentale seule vers les harmoniques hautes
            const float w = std::exp (-std::abs ((float) r - modPosition * 3.0f) * 1.2f);
            // bruit blanc dans un passe-bande : RMS ~ sqrt (2 pi f Q / sr) -> on compense
            v.resGain[(size_t) r] = w * 0.7f / std::sqrt (std::max (1.0e-4f, twoPi * clampf (hz, 20.0f, sr * 0.45f) * q / sr));
        }

        // GRAIN : vitesse de lecture (racine C3) ; en UNTUNED la note ne compte plus
        v.grainRate = untuned ? std::exp2 ((float) params.octave) : std::exp2 ((baseNote - 60.0f) / 12.0f);

        const float q2 = 0.6f + params.resonance * 8.0f;
        v.filterL.set (modCutoff, q2, sr);
        v.filterR.set (modCutoff, q2, sr);
    }

    //--------------------------------------------------------------------------
    void renderChunk (float* outL, float* outR, int n, int offsetInBlock, const Transport& t,
                      const float* scL, const float* scR)
    {
        std::array<float, blockSize> padL {}, padR {}, spL {}, spR {};

        // NAPPE
        const float padGain = 0.5f;
        float maxEnv = 0.0f;
        for (auto& v : voices)
        {
            if (! v.active())
                continue;
            renderVoice (v, padL.data(), padR.data(), n, padGain);
            maxEnv = std::max (maxEnv, v.env.level);
        }

        // ÉPICES
        scheduleSpices (n, offsetInBlock, t);
        const float spGain = dbToGain (params.spiceLevel) * 0.5f;
        for (auto& s : spices)
            if (s.active)
                renderSpice (s, spL.data(), spR.data(), n, spGain);
        processSpiceBus (spL.data(), spR.data(), n);

        // activité (pour l'AIR)
        const float actCoef = std::exp (-(float) n / (0.05f * sr));
        activity = maxEnv + (activity - maxEnv) * actCoef;

        const float airGain = dbToGain (params.airLevel) * 2.2f * activity;
        const float chorusMix = params.chorus * 0.5f;
        const float tapeDepth = params.tape * 0.0012f * sr;
        const float revMix = params.space;
        const float dryMix = 1.0f - 0.55f * params.space;
        const float spiceSend = std::max (params.space, params.spiceSpace);
        const float outG = dbToGain (params.outGain);

        const float stepBeats = std::max (0.125f, params.duckRate);
        const float duckTau = std::max (0.005f, params.duckReleaseMs * 0.001f) * sr;
        const float duckSmoothA = std::exp (-1.0f / (0.0015f * sr));
        const float scRelease = std::exp (-1.0f / std::max (1.0f, params.duckReleaseMs * 0.001f * sr * 0.5f));

        for (int i = 0; i < n; ++i)
        {
            // AIR
            const float nL = rng.bi(), nR = rng.bi();
            airL.process (nL); airR.process (nR);
            float aL = airL.bp * airGain, aR = airR.bp * airGain;

            float pL = padL[(size_t) i], pR = padR[(size_t) i];

            // TON : bascule grave / aigu
            const float lowL = tiltL.lp (pL), lowR = tiltR.lp (pR);
            pL = lowL * tiltLow + (pL - lowL) * tiltHigh;
            pR = lowR * tiltLow + (pR - lowR) * tiltHigh;

            // chorus sur la nappe
            chorusPhase += 0.31f / sr;
            if (chorusPhase >= 1.0f) chorusPhase -= 1.0f;
            const float mL = std::sin (twoPi * chorusPhase), mR = std::cos (twoPi * chorusPhase * 1.13f);
            const float cL = chorusL.process (pL, (0.011f + 0.004f * mL) * sr);
            const float cR = chorusR.process (pR, (0.013f + 0.004f * mR) * sr);
            pL = pL * (1.0f - chorusMix * 0.5f) + cL * chorusMix;
            pR = pR * (1.0f - chorusMix * 0.5f) + cR * chorusMix;

            float mixL = pL + spL[(size_t) i] + aL;
            float mixR = pR + spR[(size_t) i] + aR;

            // bande : wow + flutter, légère saturation
            if (params.tape > 0.001f)
            {
                tapePhase += 0.55f / sr; if (tapePhase >= 1.0f) tapePhase -= 1.0f;
                flutterPhase += 6.3f / sr; if (flutterPhase >= 1.0f) flutterPhase -= 1.0f;
                const float d = (0.004f * sr) + tapeDepth * (0.5f + 0.5f * std::sin (twoPi * tapePhase))
                              + tapeDepth * 0.12f * std::sin (twoPi * flutterPhase);
                mixL = tapeL.process (mixL, d);
                mixR = tapeR.process (mixR, d);
                const float drive = 1.0f + params.tape * 1.5f;
                mixL = std::tanh (mixL * drive) / drive;
                mixR = std::tanh (mixR * drive) / drive;
            }

            // reverb (les épices y vont plus fort)
            const float sendL = (pL + aL) * revMix + spL[(size_t) i] * spiceSend;
            const float sendR = (pR + aR) * revMix + spR[(size_t) i] * spiceSend;
            float rL = 0.0f, rR = 0.0f;
            reverb.process (sendL * 0.5f, sendR * 0.5f, rL, rR);
            float yL = mixL * dryMix + rL * (0.4f + 0.6f * revMix);
            float yR = mixR * dryMix + rR * (0.4f + 0.6f * revMix);

            // coupe-bas 24 dB/oct
            if (params.lowCut)
            {
                for (auto& f : lowCutL) { f.process (yL); yL = f.hp; }
                for (auto& f : lowCutR) { f.process (yR); yR = f.hp; }
            }

            // ducking
            float target = 1.0f;
            if (params.duckMode == DuckMode::steps && t.playing)
            {
                const double beat = beatAtBlockStart + (double) (offsetInBlock + i) * beatsPerSample;
                const long long step = (long long) std::floor (beat / stepBeats);
                if (step != lastDuckStep) { lastDuckStep = step; duckPhase = 0.0f; }
                target = 1.0f - params.duckAmount * std::exp (-duckPhase / (duckTau * 0.35f));
                duckPhase += 1.0f;
            }
            else if (params.duckMode == DuckMode::sidechain && scL != nullptr)
            {
                const float x = std::max (std::abs (scL[i]), scR != nullptr ? std::abs (scR[i]) : 0.0f);
                scEnv = x > scEnv ? x : x + (scEnv - x) * scRelease;
                target = 1.0f - params.duckAmount * clampf (scEnv * 2.0f, 0.0f, 1.0f);
            }
            duckSmooth = target + (duckSmooth - target) * (target < duckSmooth ? duckSmoothA * 0.5f : duckSmoothA);
            yL *= duckSmooth;
            yR *= duckSmooth;

            yL *= outG; yR *= outG;
            outL[i] = softClip (yL);
            outR[i] = softClip (yR);
        }
    }

    static float softClip (float x) noexcept
    {
        if (! std::isfinite (x)) return 0.0f;
        const float a = std::abs (x);
        if (a < 0.7f) return x;
        const float s = x < 0.0f ? -1.0f : 1.0f;
        return s * (0.7f + 0.3f * std::tanh ((a - 0.7f) / 0.3f));
    }

    void renderVoice (PadVoice& v, float* L, float* R, int n, float gain)
    {
        const bool noise = params.engine == PadEngine::noise;
        const bool grain = params.grainOn;
        const bool osc1 = params.engine != PadEngine::off;
        const float g = gain * v.velocity;
        const float osc1Gain = dbToGain (params.padLevel);
        const float grainMix = dbToGain (params.grainLevel);

        // GRAIN : réglages du bloc
        const Sample& smp = *current;
        const int smpLen = std::max (2, smp.length());
        const double srRatio = smp.sampleRate / (double) sr;
        const float grainLen = std::max (0.005f, params.grainSizeMs * 0.001f) * sr;
        // DENSITY est par point : le total grandit avec le nombre de points, le niveau reste constant
        const float activePoints = std::max (1.0f, pointTotal);
        const float interval = sr / std::max (1.0f, params.grainDensity * activePoints);
        const float overlap = std::max (1.0f, std::min ((float) PadVoice::maxGrains, params.grainDensity * activePoints * params.grainSizeMs * 0.001f));
        const float grainGain = 3.6f / std::sqrt (overlap);
        const double sprayFrames = std::min ((double) smpLen * 0.5, (double) params.grainSpray * 2.0 * smp.sampleRate);
        const double scanStep = params.freeze ? 0.0 : (double) params.grainScan * srRatio;
        const bool stereo = smp.R.size() == smp.L.size();
        const bool untuned = params.mode == PlayMode::untuned;

        for (int i = 0; i < n; ++i)
        {
            const float env = v.env.next();
            float sl = 0.0f, sr_ = 0.0f, gl = 0.0f, grr = 0.0f;
            if (grain)
            {
                if (params.freeze)
                    for (int k = 0; k < numPoints; ++k) v.heads[(size_t) k] = (double) modPointPos[(size_t) k] * smpLen;
                else
                    for (int k = 0; k < numPoints; ++k) v.heads[(size_t) k] += scanStep;
                v.playhead = v.heads[0];

                v.grainTimer -= 1.0f;
                if (v.grainTimer <= 0.0f && pointTotal > 1.0e-4f)
                {
                    // point tiré au sort, au prorata de son LEVEL
                    const float pick = rng.uni() * pointTotal;
                    int pt = 0;
                    while (pt < numPoints - 1 && pick > pointCdf[(size_t) pt]) ++pt;
                    v.grainTimer += interval * (0.6f + 0.8f * rng.uni());
                    if (v.numGrains < PadVoice::maxGrains && liveGrains < maxLiveGrains)
                        {
                            auto& gr = v.grains[(size_t) v.numGrains++];
                            ++liveGrains;
                            gr.active = true;
                            gr.age = 0;
                            gr.len = std::max (16, (int) (grainLen * (0.75f + 0.5f * rng.uni())));
                            float semis = (params.detune * 0.6f * rng.bi()) / 100.0f + params.pointTune[(size_t) pt];
                            if (rng.uni() < params.grainPitch)
                            {
                                static const float jumps[] = { 12.0f, -12.0f, 7.0f, 19.0f, 24.0f };
                                semis += jumps[rng.range (params.grainPitch > 0.6f ? 5 : 2)];
                            }
                            if (untuned) semis += 7.0f * rng.bi() * params.drift;
                            gr.inc = (double) v.grainRate * srRatio * (double) std::exp2 (semis / 12.0f);
                            gr.pos = v.heads[(size_t) pt] + sprayFrames * (double) rng.bi();
                            if (rng.uni() < params.grainReverse)
                            {
                                gr.pos += gr.inc * gr.len;
                                gr.inc = -gr.inc;
                            }
                            const float pp = clampf (params.pointPan[(size_t) pt], -1.0f, 1.0f);
                            const float pan = clampf (pp + rng.bi() * modWidth * (1.0f - 0.6f * std::abs (pp)), -1.0f, 1.0f);
                            gr.panL = std::cos ((pan + 1.0f) * pi * 0.25f);
                            gr.panR = std::sin ((pan + 1.0f) * pi * 0.25f);
                            gr.phase = 0.0f;
                            gr.phaseInc = (float) hannSize / (float) gr.len;
                        }
                }

                for (int k = 0; k < v.numGrains;)
                {
                    auto& gr = v.grains[(size_t) k];
                    const float w = hann[(size_t) (gr.phase)];
                    gr.phase += gr.phaseInc;
                    const float a = smp.read (smp.L, gr.pos) * w;
                    const float b = stereo ? smp.read (smp.R, gr.pos) * w : a;
                    gl += (a * 0.8f + b * 0.2f) * gr.panL;
                    grr += (b * 0.8f + a * 0.2f) * gr.panR;
                    gr.pos += gr.inc;
                    if (++gr.age >= gr.len)
                    {
                        gr = v.grains[(size_t) --v.numGrains];      // retire en échangeant avec le dernier
                        --liveGrains;
                    }
                    else
                        ++k;
                }
                gl *= grainGain * grainMix; grr *= grainGain * grainMix;
            }

            if (osc1 && ! noise)
            {
                for (int o = 0; o < v.numOsc; ++o)
                {
                    float& ph = v.phase[(size_t) o];
                    const float s = tables.read (modPosition, v.level[(size_t) o], ph);
                    ph += v.inc[(size_t) o];
                    if (ph >= 1.0f) ph -= 1.0f;
                    sl += s * v.panL[(size_t) o];
                    sr_ += s * v.panR[(size_t) o];
                }
                sl *= v.oscGain; sr_ *= v.oscGain;
            }
            else if (osc1)
            {
                const float nl = rng.bi(), nr = rng.bi();
                const float nc = (nl + nr) * 0.5f;
                const float wl = 0.5f + 0.5f * modWidth, wc = 1.0f - 0.5f * modWidth;
                for (int r = 0; r < PadVoice::numRes; ++r)
                {
                    v.resL[(size_t) r].process (nl * wl + nc * wc);
                    v.resR[(size_t) r].process (nr * wl + nc * wc);
                    sl += v.resL[(size_t) r].bp * v.resGain[(size_t) r];
                    sr_ += v.resR[(size_t) r].bp * v.resGain[(size_t) r];
                }
            }

            if (v.numT > 0 && osc1)
            {
                float t = 0.0f;
                for (int o = 0; o < v.numT; ++o)
                {
                    float& ph = v.tPhase[(size_t) o];
                    t += tables.read (modPosition, v.tLevel[(size_t) o], ph);
                    ph += v.tInc[(size_t) o];
                    if (ph >= 1.0f) ph -= 1.0f;
                }
                t *= v.tGain;
                sl += t * 0.75f; sr_ += t * 0.75f;
            }

            sl = sl * osc1Gain + gl;
            sr_ = sr_ * osc1Gain + grr;
            v.filterL.process (sl);
            v.filterR.process (sr_);
            L[i] += v.filterL.lp * env * g;
            R[i] += v.filterR.lp * env * g;
        }
        if (! v.env.active())
        {
            v.note = -1;
            liveGrains -= v.numGrains;           // la voix s'est tue : ses grains aussi
            v.numGrains = 0;
        }
    }

    //--------------------------------------------------------------------------
    /** Notes qui peuvent donner des épices (voix tenues, pas relâchées). */
    int heldNotes (std::array<int, numVoices>& out) const
    {
        int k = 0;
        for (auto& v : voices)
            if (v.active() && ! v.released)
                out[(size_t) k++] = v.note;
        return k;
    }

    void scheduleSpices (int n, int offsetInBlock, const Transport& t)
    {
        // événements en attente (flou)
        for (size_t i = 0; i < pendingSpices.size();)
        {
            pendingSpices[i] -= n;
            if (pendingSpices[i] <= 0) { triggerSpice(); pendingSpices.erase (pendingSpices.begin() + (long) i); }
            else ++i;
        }

        if (! params.spiceOn || modDensity <= 0.0f)
            return;
        std::array<int, numVoices> notes {};
        if (heldNotes (notes) == 0)
            return;

        const double beat0 = beatAtBlockStart + (double) offsetInBlock * beatsPerSample;
        const double beat1 = beat0 + (double) n * beatsPerSample;
        const double samplesPerBeat = 1.0 / beatsPerSample;

        if (params.spiceSync)
        {
            const double stepBeats = modDensity > 16.0f ? 0.125 : 0.25;
            const double stepsPerBar = 4.0 / stepBeats;
            const float prob = clampf ((float) (modDensity / stepsPerBar), 0.0f, 1.0f);
            const long long s0 = (long long) std::ceil (beat0 / stepBeats - 1.0e-9);
            for (long long s = s0; (double) s * stepBeats < beat1; ++s)
            {
                if (s == lastSpiceStep) continue;
                lastSpiceStep = s;
                if (rng.uni() < prob)
                    queueSpice ((int) (params.spiceBlur * rng.uni() * stepBeats * samplesPerBeat));
            }
            (void) t;
        }
        else
        {
            // Poisson : temps exponentiels entre événements
            const double perSample = (double) modDensity / (4.0 * samplesPerBeat);
            if (nextFreeSpice <= 0.0)
                nextFreeSpice = -std::log (std::max (1.0e-6, (double) rng.uni())) / perSample;
            nextFreeSpice -= n;
            while (nextFreeSpice <= 0.0)
            {
                queueSpice (0);
                nextFreeSpice += -std::log (std::max (1.0e-6, (double) rng.uni())) / perSample;
            }
        }
    }

    void queueSpice (int delaySamples)
    {
        if (delaySamples <= 0) triggerSpice();
        else if (pendingSpices.size() < 64) pendingSpices.push_back (delaySamples);
    }

    void triggerSpice()
    {
        std::array<int, numVoices> notes {};
        const int count = heldNotes (notes);
        if (count == 0)
            return;

        SpiceVoice* s = nullptr;
        for (auto& c : spices) if (! c.active) { s = &c; break; }
        if (s == nullptr)
        {
            float lowest = 1.0e9f;
            for (auto& c : spices) if (c.amp < lowest) { lowest = c.amp; s = &c; }
        }
        auto& sp = *s;

        // VARIETY : chaque événement s'écarte des réglages
        const float var = clampf (params.spiceVariety, 0.0f, 1.0f);
        auto vary = [this, var] (float amount) { return rng.bi() * var * amount; };

        const int range = std::clamp (params.spiceRange, 0, 4);
        float hz;
        float note = 60.0f;
        if (params.mode == PlayMode::untuned)
        {
            const float lo = std::log (250.0f), hi = std::log (250.0f * std::exp2 ((float) range + 2.0f));
            hz = std::exp (lo + rng.uni() * (hi - lo));
            lastSpiceHeight = (std::log (hz) - lo) / std::max (0.01f, hi - lo);
            note = 69.0f + 12.0f * std::log2 (hz / 440.0f);
        }
        else
        {
            const int base = notes[(size_t) rng.range (count)];
            const int oct = rng.range (range + 1);
            const float fifth = rng.uni() < 0.25f ? 7.0f : 0.0f;
            note = (float) base + 12.0f + 12.0f * (float) (oct + params.octave) + fifth;
            hz = noteToHz (note);
            lastSpiceHeight = range > 0 ? (float) oct / (float) range : 0.5f;
        }
        hz = clampf (hz, 40.0f, sr * 0.4f);

        SpiceType type = params.spiceType;
        if (type == SpiceType::mix)
        {
            static const SpiceType all[] = { SpiceType::ping, SpiceType::pluck, SpiceType::dust, SpiceType::bell,
                                             SpiceType::chirp, SpiceType::drop, SpiceType::glitch, SpiceType::grain };
            type = all[rng.range (8)];
        }

        sp.active = true;
        sp.type = type;
        sp.freq = hz;
        const float vel = 0.45f + 0.55f * rng.uni();
        const float pan = rng.bi() * params.spiceSpread;
        lastSpicePan = pan;
        sp.panL = std::cos ((pan + 1.0f) * pi * 0.25f) * vel;
        sp.panR = std::sin ((pan + 1.0f) * pi * 0.25f) * vel;
        const float decay = std::max (0.01f, params.spiceDecayMs * 0.001f * std::exp2 (vary (1.5f)));
        const float tone = clampf (params.spiceTone + vary (0.3f), 0.0f, 1.0f);
        sp.amp = 1.0f;
        sp.attack = 0.0f;
        sp.attackStep = 1.0f / (0.001f * sr);

        // Hauteur : balayage vers la note (SWEEP de l'utilisateur + celui du type)
        float sweep = params.spiceSweep + vary (12.0f);
        float sweepMs = std::max (2.0f, params.spiceSweepMs * std::exp2 (vary (1.0f)));
        if (type == SpiceType::chirp) { sweep += 30.0f; sweepMs *= 0.7f; }
        if (type == SpiceType::drop)  { sweep -= 16.0f; sweepMs = std::min (sweepMs, 40.0f); }
        sp.baseInc = hz / sr;
        sp.sweepSt = sweep;
        sp.sweepEnv = 1.0f;
        sp.sweepCoef = std::exp (-1.0f / (sweepMs * 0.001f * sr / 3.0f));

        // FM
        static const float altRatios[] = { 1.0f, 2.0f, 0.5f, 1.5f, 2.76f, 3.53f, 5.19f, 7.0f };
        float ratio = std::max (0.25f, params.spiceRatio);
        if (rng.uni() < var * 0.7f) ratio = altRatios[rng.range (8)];
        sp.modRatio = ratio;
        sp.mod2Ratio = ratio * (2.31f + vary (0.8f));
        const float fm = clampf (params.spiceFm + vary (0.4f), 0.0f, 1.0f);
        sp.index = fm * 9.0f * (0.6f + 0.6f * tone);
        sp.index2 = fm * 3.0f;
        const float fmDecay = std::max (0.005f, decay * (0.08f + 1.2f * params.spiceFmDecay));
        sp.indexCoef = std::exp (-6.9f / (fmDecay * sr));
        sp.carPhase = sp.modPhase = sp.mod2Phase = 0.0f;

        switch (type)
        {
            case SpiceType::ping:
                sp.ampCoef = std::exp (-6.9f / (decay * sr));
                break;
            case SpiceType::bell:
                sp.ampCoef = std::exp (-6.9f / (decay * 1.8f * sr));
                sp.indexCoef = std::exp (-6.9f / (fmDecay * 1.6f * sr));
                break;
            case SpiceType::chirp:
                sp.index *= 0.35f;
                sp.ampCoef = std::exp (-6.9f / (decay * 0.5f * sr));
                break;
            case SpiceType::drop:
                sp.index = 0.0f;
                sp.ampCoef = std::exp (-6.9f / (std::min (decay, 0.6f) * 0.35f * sr));
                break;
            case SpiceType::pluck:
            {
                const float period = sr / hz;
                sp.damp = 0.2f + 0.78f * tone;
                sp.lineDelay = clampf (period - (1.0f - sp.damp) / sp.damp, 2.0f, (float) sp.line.size() - 3.0f);
                std::fill (sp.line.begin(), sp.line.end(), 0.0f);
                sp.linePos = 0;
                sp.loopGain = std::pow (10.0f, -3.0f * period / (decay * sr));
                sp.excite.setHz (600.0f + 9000.0f * tone, sr);
                sp.excite.z = 0.0f;
                sp.exciteLeft = (int) sp.lineDelay;
                sp.last = 0.0f;
                sp.amp = 1.0f;
                break;
            }
            case SpiceType::glitch:
            {
                sp.holdPeriod = 1 + (int) ((1.0f - tone) * 28.0f * (0.5f + rng.uni()));
                sp.holdLeft = 0;
                sp.gatePeriod = (int) ((0.012f + 0.05f * rng.uni()) * sr);
                sp.gateLeft = sp.gatePeriod;
                sp.gateOn = true;
                sp.noiseMix = 0.15f + 0.5f * rng.uni();
                sp.ampCoef = std::exp (-6.9f / (decay * 0.7f * sr));
                break;
            }
            case SpiceType::grain:
            {
                const Sample& smp = *current;
                const double srRatio = smp.sampleRate / (double) sr;
                const float semis = params.mode == PlayMode::untuned ? 12.0f * rng.bi() : note - 60.0f;
                sp.gInc = (double) std::exp2 (semis / 12.0f) * srRatio;
                if (rng.uni() < 0.3f * (0.3f + var)) sp.gInc = -sp.gInc;
                if (params.grainOn)
                {
                    // épice GRAIN : autour d'un des points de la nappe
                    const int pt = rng.range (numPoints);
                    sp.gPos = (double) modPointPos[(size_t) pt] * smp.length() + (double) rng.bi() * 0.25 * smp.sampleRate;
                    sp.gInc *= (double) std::exp2 (params.pointTune[(size_t) pt] / 12.0f);
                }
                else
                    sp.gPos = (double) rng.uni() * std::max (2, smp.length());
                sp.gLen = std::max (64, (int) (clampf (decay * 0.5f, 0.015f, 0.5f) * sr));
                sp.gAge = 0;
                sp.ampCoef = 1.0f;
                break;
            }
            case SpiceType::dust:
            case SpiceType::mix:
            default:
            {
                sp.band.reset();
                sp.band.set (std::min (hz * 2.0f, sr * 0.4f), 3.0f + 8.0f * tone, sr);
                sp.burstLeft = (int) ((0.001f + 0.012f * rng.uni()) * sr);
                sp.clicksLeft = rng.range (4);
                sp.clickGap = (int) ((0.006f + 0.03f * rng.uni()) * sr);
                sp.clickTimer = sp.clickGap;
                sp.ampCoef = std::exp (-6.9f / (decay * 0.2f * sr));
                break;
            }
        }
        ++spiceCounter;
    }

    void renderSpice (SpiceVoice& s, float* L, float* R, int n, float gain)
    {
        for (int i = 0; i < n; ++i)
        {
            float y = 0.0f;
            if (s.attack < 1.0f) s.attack = std::min (1.0f, s.attack + s.attackStep);
            const float pitchMul = std::abs (s.sweepSt) > 0.01f ? std::exp2 (s.sweepSt * s.sweepEnv / 12.0f) : 1.0f;
            s.sweepEnv *= s.sweepCoef;
            const float inc = std::min (0.45f, s.baseInc * pitchMul);
            switch (s.type)
            {
                case SpiceType::ping:
                case SpiceType::chirp:
                case SpiceType::drop:
                {
                    const float m = std::sin (twoPi * s.modPhase) * s.index;
                    y = std::sin (twoPi * s.carPhase + m) * s.amp * s.attack * (s.type == SpiceType::ping ? 1.0f : 1.5f);
                    s.carPhase += inc; if (s.carPhase >= 1.0f) s.carPhase -= 1.0f;
                    s.modPhase += inc * s.modRatio; s.modPhase -= std::floor (s.modPhase);
                    s.index *= s.indexCoef;
                    s.amp *= s.ampCoef;
                    if (s.amp < 1.0e-4f) s.active = false;
                    break;
                }
                case SpiceType::bell:
                {
                    const float m2 = std::sin (twoPi * s.mod2Phase) * s.index2;
                    const float m1 = std::sin (twoPi * s.modPhase + m2) * s.index;
                    y = std::sin (twoPi * s.carPhase + m1) * s.amp * s.attack;
                    s.carPhase += inc; if (s.carPhase >= 1.0f) s.carPhase -= 1.0f;
                    s.modPhase += inc * s.modRatio; s.modPhase -= std::floor (s.modPhase);
                    s.mod2Phase += inc * s.mod2Ratio; s.mod2Phase -= std::floor (s.mod2Phase);
                    s.index *= s.indexCoef;
                    s.index2 *= s.indexCoef;
                    s.amp *= s.ampCoef;
                    if (s.amp < 1.0e-4f) s.active = false;
                    break;
                }
                case SpiceType::pluck:
                {
                    const int size = (int) s.line.size();
                    float rp = (float) s.linePos - s.lineDelay;
                    if (rp < 0.0f) rp += (float) size;
                    int ri = (int) rp;
                    if (ri >= size) { ri -= size; rp -= (float) size; }
                    const float fr = rp - (float) ri;
                    const float a = s.line[(size_t) ri], b = s.line[(size_t) ((ri + 1) % size)];
                    const float out = a + fr * (b - a);
                    const float filtered = out * s.damp + s.last * (1.0f - s.damp);
                    s.last = filtered;
                    float exc = 0.0f;
                    if (s.exciteLeft > 0) { exc = s.excite.lp (rng.bi()); --s.exciteLeft; }
                    s.line[(size_t) s.linePos] = filtered * s.loopGain + exc;
                    if (++s.linePos >= size) s.linePos = 0;
                    y = out * s.attack * 3.6f;
                    s.amp = std::max (std::abs (out), s.amp * 0.9997f);
                    if (s.exciteLeft <= 0 && s.amp < 1.0e-4f) s.active = false;
                    break;
                }
                case SpiceType::glitch:
                {
                    if (--s.holdLeft <= 0)
                    {
                        s.holdLeft = s.holdPeriod;
                        const float sq = s.carPhase < 0.5f ? 1.0f : -1.0f;
                        s.hold = sq * (1.0f - s.noiseMix) + rng.bi() * s.noiseMix;
                        s.hold = std::round (s.hold * 4.0f) / 4.0f;      // 3 bits
                    }
                    s.carPhase += inc; if (s.carPhase >= 1.0f) s.carPhase -= 1.0f;
                    if (--s.gateLeft <= 0) { s.gateLeft = s.gatePeriod; s.gateOn = rng.uni() < 0.6f; }
                    y = (s.gateOn ? s.hold : 0.0f) * s.amp * s.attack * 1.3f;
                    s.amp *= s.ampCoef;
                    if (s.amp < 1.0e-4f) s.active = false;
                    break;
                }
                case SpiceType::grain:
                {
                    const Sample& smp = *current;
                    const float w = hann[(size_t) ((s.gAge * hannSize) / s.gLen)];
                    const float a = smp.read (smp.L, s.gPos);
                    const float b = smp.R.size() == smp.L.size() ? smp.read (smp.R, s.gPos) : a;
                    y = (a + b) * 0.5f * w * s.attack * 2.2f;
                    s.gPos += s.gInc * (double) pitchMul;
                    if (++s.gAge >= s.gLen) s.active = false;
                    break;
                }
                case SpiceType::dust:
                case SpiceType::mix:
                default:
                {
                    float exc = 0.0f;
                    if (s.burstLeft > 0) { exc = rng.bi(); --s.burstLeft; }
                    else if (s.clicksLeft > 0 && --s.clickTimer <= 0)
                    {
                        s.burstLeft = (int) (0.0008f * sr) + 1;
                        --s.clicksLeft;
                        s.clickTimer = s.clickGap;
                    }
                    s.band.process (exc);
                    y = s.band.bp * s.amp * 5.0f;
                    s.amp *= s.ampCoef;
                    if (s.amp < 1.0e-4f && s.burstLeft <= 0 && s.clicksLeft <= 0) s.active = false;
                    break;
                }
            }
            L[i] += y * s.panL * gain;
            R[i] += y * s.panR * gain;
            if (! s.active) break;
        }
    }

    /** Bus des épices : CRUSH (échantillonnage + bits) puis delay ping-pong calé au tempo. */
    void processSpiceBus (float* L, float* R, int n)
    {
        const bool crush = params.spiceCrush > 0.001f;
        const int holdN = 1 + (int) (params.spiceCrush * params.spiceCrush * 24.0f);
        const float steps = std::exp2 (12.0f - 9.0f * params.spiceCrush);
        const float mix = params.spiceDelay;
        const int size = (int) delayL.size();
        const float delaySamples = clampf ((float) (params.spiceDelayBeats * 60.0 / bpm) * sr, 16.0f, (float) size - 4.0f);
        const float fb = clampf (params.spiceDelayFb, 0.0f, 0.92f);
        delayDampL.setHz (5200.0f, sr); delayDampR.a = delayDampL.a;
        for (int i = 0; i < n; ++i)
        {
            float l = L[i], r = R[i];
            if (crush)
            {
                if (++crushCount >= holdN) { crushCount = 0; crushHoldL = l; crushHoldR = r; }
                l = std::round (crushHoldL * steps) / steps;
                r = std::round (crushHoldR * steps) / steps;
            }
            if (mix > 0.001f || fb > 0.0f)
            {
                float rp = (float) delayPos - delaySamples;
                if (rp < 0.0f) rp += (float) size;
                int ri = (int) rp;
                if (ri >= size) { ri -= size; rp -= (float) size; }       // arrondi float au bord du tampon
                const float fr = rp - (float) ri;
                const int rj = (ri + 1) % size;
                const float dl = delayL[(size_t) ri] + fr * (delayL[(size_t) rj] - delayL[(size_t) ri]);
                const float dr = delayR[(size_t) ri] + fr * (delayR[(size_t) rj] - delayR[(size_t) ri]);
                delayL[(size_t) delayPos] = (l + r) * 0.5f + delayDampR.lp (dr) * fb;    // ping-pong
                delayR[(size_t) delayPos] = delayDampL.lp (dl) * fb;
                if (++delayPos >= size) delayPos = 0;
                l += dl * mix;
                r += dr * mix;
            }
            L[i] = l; R[i] = r;
        }
    }

    //--------------------------------------------------------------------------
    const Wavetables& tables;
    const Sample& texture;
    std::atomic<const Sample*> external { nullptr };
    const Sample* current = nullptr;
    static constexpr int hannSize = 1024;
    std::array<float, hannSize + 1> hann {};
    float modGrainPos = 0.3f;
    std::array<float, Params::maxPoints> modPointPos {}, pointCdf {};
    float pointTotal = 1.0f;
    int numPoints = 1;
    /** Budget CPU : grains actifs, toutes voix confondues. */
    static constexpr int maxLiveGrains = 192;
    int liveGrains = 0;
    std::vector<float> delayL, delayR;
    int delayPos = 0, crushCount = 0;
    OnePole delayDampL, delayDampR;
    float crushHoldL = 0.0f, crushHoldR = 0.0f;
    Params params;
    float sr = 48000.0f;
    Rng rng { 0x5eedu };

    std::array<PadVoice, numVoices> voices;
    std::array<SpiceVoice, numSpices> spices;
    std::vector<int> pendingSpices;
    uint64_t voiceCounter = 0;
    uint32_t spiceCounter = 0;
    bool sustainPedal = false;
    int keysDown = 0;

    double bpm = 120.0, beatsPerSample = 120.0 / 60.0 / 48000.0, beatAtBlockStart = 0.0, freeBeat = 0.0;
    long long lastDuckStep = -1, lastSpiceStep = -1;
    double nextFreeSpice = 0.0;

    float evoValue = 0.0f, evoCurrent = 0.0f, evoTarget = 0.0f;
    double evoFreePhase = 0.0;
    int samplesSinceTarget = 1 << 30;
    float modPosition = 0.3f, modCutoff = 3500.0f, modWidth = 0.8f, modDensity = 4.0f;

    float activity = 0.0f;
    Svf airL, airR;
    float airMotionPhase = 0.0f;

    OnePole tiltL, tiltR;
    float tiltLow = 1.0f, tiltHigh = 1.0f;

    ModDelay chorusL, chorusR, tapeL, tapeR;
    float chorusPhase = 0.0f, tapePhase = 0.0f, flutterPhase = 0.0f;
    Reverb reverb;
    bool reverbSet = false;
    float lastSize = -1.0f, lastDamp = -1.0f;
    std::array<Svf, 2> lowCutL {}, lowCutR {};

    float duckGain = 1.0f, duckSmooth = 1.0f, duckPhase = 1.0e9f, scEnv = 0.0f;
};

} // namespace phog
