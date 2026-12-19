// Tests du moteur Phog (sans JUCE). Sortie : 0 si tout passe.
#define _USE_MATH_DEFINES
#include "PhogEngine.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <string>

using namespace phog;

static int failures = 0, checks = 0;
#define CHECK(cond, msg) do { ++checks; if (! (cond)) { ++failures; std::printf ("ECHEC : %s (%s:%d)\n", msg, __FILE__, __LINE__); } } while (0)

struct Render
{
    std::vector<float> L, R;
    double rms (int from, int to) const
    {
        double s = 0; from = std::max (0, from); to = std::min ((int) L.size(), to);
        for (int i = from; i < to; ++i) s += 0.5 * (L[(size_t) i] * L[(size_t) i] + R[(size_t) i] * R[(size_t) i]);
        return to > from ? std::sqrt (s / (to - from)) : 0.0;
    }
    float peak() const { float p = 0; for (size_t i = 0; i < L.size(); ++i) p = std::max ({ p, std::abs (L[i]), std::abs (R[i]) }); return p; }
    bool finite() const { for (size_t i = 0; i < L.size(); ++i) if (! std::isfinite (L[i]) || ! std::isfinite (R[i])) return false; return true; }
};

/** Rendu : `events` (échantillon, type, note), durée en secondes. */
static Render render (const Params& p, std::vector<MidiEvent> events, double seconds, double sr = 48000.0,
                      bool playing = false, int block = 512, std::function<void (Engine&, int)> perBlock = {},
                      const std::vector<float>* sidechain = nullptr, double bpm = 140.0)
{
    Engine e;
    e.prepare (sr, block);
    e.setParams (p);
    Render r;
    const int total = (int) (seconds * sr);
    r.L.assign ((size_t) total, 0.0f);
    r.R.assign ((size_t) total, 0.0f);
    std::sort (events.begin(), events.end(), [] (auto& a, auto& b) { return a.sample < b.sample; });
    size_t ev = 0;
    for (int pos = 0, b = 0; pos < total; pos += block, ++b)
    {
        const int n = std::min (block, total - pos);
        std::vector<MidiEvent> midi;
        while (ev < events.size() && events[ev].sample < pos + n)
        {
            auto m = events[ev++];
            m.sample -= pos;
            midi.push_back (m);
        }
        if (perBlock) perBlock (e, b);
        Transport t;
        t.playing = playing;
        t.hasPpq = playing;
        t.bpm = bpm;
        t.ppq = (double) pos / sr * bpm / 60.0;
        const float* sc = sidechain != nullptr ? sidechain->data() + pos : nullptr;
        e.process (r.L.data() + pos, r.R.data() + pos, n, midi, t, sc, sc);
    }
    return r;
}

static MidiEvent on (int sample, int note, float vel = 0.8f)  { MidiEvent m; m.sample = sample; m.type = MidiEvent::noteOn; m.note = note; m.velocity = vel; return m; }
static MidiEvent off (int sample, int note)                   { MidiEvent m; m.sample = sample; m.type = MidiEvent::noteOff; m.note = note; return m; }

static std::vector<MidiEvent> chord (int start, int end, std::vector<int> notes)
{
    std::vector<MidiEvent> v;
    for (int n : notes) { v.push_back (on (start, n)); if (end > 0) v.push_back (off (end, n)); }
    return v;
}

/** Énergie dans une bande (Goertzel moyenné sur quelques fréquences). */
static double bandEnergy (const std::vector<float>& x, int from, int to, double f, double sr)
{
    const double w = 2.0 * M_PI * f / sr, c = 2.0 * std::cos (w);
    double s1 = 0, s2 = 0;
    for (int i = from; i < to; ++i) { const double s0 = x[(size_t) i] + c * s1 - s2; s2 = s1; s1 = s0; }
    return (s1 * s1 + s2 * s2 - c * s1 * s2) / ((double) (to - from) * (to - from));
}

static void writeWav (const std::string& path, const Render& r, int sr = 48000)
{
    std::ofstream f (path, std::ios::binary);
    const int n = (int) r.L.size();
    auto w32 = [&] (uint32_t v) { f.write ((const char*) &v, 4); };
    auto w16 = [&] (uint16_t v) { f.write ((const char*) &v, 2); };
    f.write ("RIFF", 4); w32 (36 + n * 4); f.write ("WAVEfmt ", 8); w32 (16); w16 (1); w16 (2); w32 ((uint32_t) sr); w32 ((uint32_t) sr * 4); w16 (4); w16 (16);
    f.write ("data", 4); w32 ((uint32_t) n * 4);
    for (int i = 0; i < n; ++i)
    {
        const int16_t a = (int16_t) std::lround (clampf (r.L[(size_t) i], -1, 1) * 32767), b = (int16_t) std::lround (clampf (r.R[(size_t) i], -1, 1) * 32767);
        f.write ((const char*) &a, 2); f.write ((const char*) &b, 2);
    }
}

int main (int argc, char** argv)
{
    const bool dump = argc > 1;
    const std::string dir = dump ? argv[1] : "";
    const double sr = 48000.0;
    const int S = (int) sr;

    // 1. Tables
    {
        auto& t = Wavetables::get();
        float peak = 0; bool fin = true;
        for (int f = 0; f < Wavetables::numFrames; ++f)
            for (int l = 0; l < Wavetables::numLevels; ++l)
                for (int i = 0; i <= Wavetables::size; ++i) { const float v = t.table (f, l)[i]; fin &= std::isfinite (v); peak = std::max (peak, std::abs (v)); }
        CHECK (fin, "tables finies");
        CHECK (peak > 0.9f && peak < 1.6f, "tables normalisées");
        CHECK (Wavetables::levelFor (20.0f, 48000.0f) == 0, "grave : table complète");
        CHECK (Wavetables::levelFor (4000.0f, 48000.0f) >= 7, "aigu : peu d'harmoniques");
    }

    // 2. Accord de base : non muet, fini, pas de saturation
    Params p;
    p.spiceOn = false; p.airLevel = -80.0f;
    {
        auto r = render (p, chord (0, 4 * S, { 48, 55, 60, 63 }), 9.0);
        CHECK (r.finite(), "accord fini");
        const double held = r.rms (3 * S, 4 * S);
        std::printf ("accord 4 notes : RMS %.1f dBFS, crête %.2f\n", 20 * std::log10 (held + 1e-12), r.peak());
        CHECK (held > 0.03 && held < 0.5, "niveau d'un accord raisonnable");
        CHECK (r.peak() < 0.99f, "pas de saturation");
        CHECK (r.rms (0, S / 20) < held * 0.5, "attaque lente");
        CHECK (r.rms (8 * S + S / 2, 9 * S) < held * 0.1, "release terminée");
        if (dump) writeWav (dir + "/01_accord_wave.wav", r);
    }

    // 3. Chaque forme et le moteur NOISE
    for (int f = 0; f < 8; ++f)
    {
        Params q = p; q.position = (float) f / 7.0f;
        auto r = render (q, chord (0, 2 * S, { 52 }), 2.5);
        const double v = r.rms (S, 2 * S);
        CHECK (r.finite() && v > 0.005 && r.peak() < 0.99f, (std::string ("forme ") + Wavetables::frameName (f)).c_str());
    }
    {
        Params q = p; q.engine = PadEngine::noise;
        for (float focus : { 0.0f, 0.5f, 1.0f })
        {
            q.focus = focus;
            auto r = render (q, chord (0, 3 * S, { 48, 55, 60 }), 3.5);
            const double v = r.rms (2 * S, 3 * S);
            std::printf ("NOISE focus %.1f : RMS %.1f dBFS crête %.2f\n", focus, 20 * std::log10 (v + 1e-12), r.peak());
            CHECK (r.finite() && v > 0.01 && r.peak() < 0.99f, "moteur NOISE audible, sans saturation");
            if (dump && focus == 0.5f) writeWav (dir + "/02_accord_noise.wav", r);
        }
        // accordé : énergie à la fondamentale (C3 = 130.8 Hz) bien plus forte qu'à côté
        q.focus = 0.9f; q.lowCut = false; q.position = 0.0f; q.space = 0.0f; q.chorus = 0.0f; q.tape = 0.0f;
        auto r = render (q, chord (0, 3 * S, { 48 }), 3.0);
        const double at = bandEnergy (r.L, S, 2 * S, 130.81, sr), beside = bandEnergy (r.L, S, 2 * S, 180.0, sr);
        CHECK (at > beside * 20.0, "NOISE accordé sur la note");
    }

    // 4. Accord WAVE : la fondamentale est là (tuned)
    {
        Params q = p; q.lowCut = false; q.unison = 1; q.detune = 0; q.drift = 0; q.position = 0.0f; q.space = 0; q.chorus = 0; q.tape = 0;
        auto r = render (q, chord (0, 3 * S, { 57 }), 3.0);   // A3 = 220 Hz
        const double at = bandEnergy (r.L, S, 2 * S, 220.0, sr), beside = bandEnergy (r.L, S, 2 * S, 233.0, sr);
        CHECK (at > beside * 100.0, "TUNED : sinus à 220 Hz");
        // UNTUNED : plus de pic net
        q.mode = PlayMode::untuned; q.unison = 7;
        auto u = render (q, chord (0, 3 * S, { 57 }), 3.0);
        const double uat = bandEnergy (u.L, S, 2 * S, 220.0, sr), total = u.rms (S, 2 * S);
        CHECK (uat < at * 0.2 && total > 0.005, "UNTUNED : la note ne domine plus");
        if (dump) { Params d = p; d.mode = PlayMode::untuned; writeWav (dir + "/03_untuned.wav", render (d, chord (0, 4 * S, { 48, 55, 60 }), 7.0)); }
    }

    // 5. DRONE : tient après relâchement, nouvel accord remplace l'ancien
    {
        Params q = p; q.mode = PlayMode::drone; q.releaseMs = 300; q.space = 0;
        std::vector<MidiEvent> ev = { on (0, 48), off (S / 2, 48), on (3 * S, 55), off (3 * S + 100, 55) };
        int voicesAt2 = 0, voicesAt5 = 0;
        auto r = render (q, ev, 6.0, sr, false, 512, [&] (Engine& e, int b) { if (b == 2 * S / 512) voicesAt2 = e.getActiveVoices(); if (b == 5 * S / 512) voicesAt5 = e.getActiveVoices(); });
        CHECK (r.rms (2 * S, 2 * S + S / 2) > 0.008, "DRONE tient après relâchement");
        CHECK (voicesAt2 == 1 && voicesAt5 == 1, "DRONE : un nouvel accord remplace l'ancien");
        // repasser en TUNED éteint le drone
        int after = -1;
        render (q, { on (0, 48), off (100, 48) }, 3.0, sr, false, 512, [&] (Engine& e, int b) {
            if (b == S / 512) { auto pp = e.getParams(); pp.mode = PlayMode::tuned; e.setParams (pp); }
            if (b == 2 * S / 512) after = e.getActiveVoices(); });
        CHECK (after == 0, "DRONE -> TUNED : les notes lâchées s'éteignent");
    }

    // 6. Pédale de sustain
    {
        Params q = p; q.releaseMs = 200; q.space = 0;
        MidiEvent down; down.type = MidiEvent::sustain; down.pedalDown = true; down.sample = 0;
        MidiEvent up = down; up.pedalDown = false; up.sample = 3 * S;
        auto r = render (q, { down, on (10, 60), off (S, 60), up }, 4.0);
        CHECK (r.rms (2 * S, 3 * S) > 0.008, "sustain : la note tient");
        CHECK (r.rms (3 * S + S / 2, 4 * S) < 0.002, "sustain relâchée : la note s'éteint");
    }

    // 7. Polyphonie pleine + vol de voix : stable
    {
        std::vector<MidiEvent> ev;
        for (int k = 0; k < 40; ++k) { ev.push_back (on (k * S / 10, 36 + (k * 7) % 48)); ev.push_back (off (k * S / 10 + S, 36 + (k * 7) % 48)); }
        auto r = render (p, ev, 8.0);
        CHECK (r.finite() && r.peak() < 1.0f, "40 notes en rafale : stable");
    }

    // 8. ÉPICES : des événements quand on tient, rien sans notes, tous les types
    {
        Params q = p; q.spiceOn = true; q.spiceDensity = 8.0f; q.padLevel = -80.0f;
        for (int type = 0; type < 4; ++type)
        {
            q.spiceType = (SpiceType) type;
            uint32_t count = 0;
            auto r = render (q, chord (0, 6 * S, { 48, 55, 60 }), 8.0, sr, true, 512, [&] (Engine& e, int) { count = e.getSpiceCount(); });
            const double v = r.rms (S, 6 * S);
            std::printf ("épices type %d : %u événements, RMS %.1f dBFS crête %.2f\n", type, count, 20 * std::log10 (v + 1e-12), r.peak());
            // 140 BPM, 8 / mesure, 6 s = 3.5 mesures -> ~28
            CHECK (count > 12 && count < 50, "densité des épices");
            CHECK (r.finite() && v > 0.0015 && r.peak() < 0.99f, "épices audibles et propres");
            if (dump) { static const char* nm[] = { "ping", "pluck", "dust", "mix" }; writeWav (dir + "/04_epices_" + nm[type] + ".wav", r); }
        }
        uint32_t none = 0;
        render (q, {}, 3.0, sr, true, 512, [&] (Engine& e, int) { none = e.getSpiceCount(); });
        CHECK (none == 0, "pas d'épices sans notes");

        // libre (Poisson), hôte à l'arrêt
        q.spiceSync = false; q.spiceType = SpiceType::ping;
        uint32_t freeCount = 0;
        render (q, chord (0, 6 * S, { 48 }), 6.0, sr, false, 512, [&] (Engine& e, int) { freeCount = e.getSpiceCount(); });
        CHECK (freeCount > 10 && freeCount < 55, "épices en temps libre");

        // pluck accordé : A4 à 440 Hz -> épice A5 (880) ; vérifier qu'il y a de l'énergie près de 880 Hz
        Params k = q; k.spiceSync = true; k.spiceType = SpiceType::pluck; k.spiceRange = 0; k.spiceDensity = 16; k.space = 0; k.spiceSpace = 0; k.chorus = 0; k.tape = 0; k.spiceDecayMs = 1500;
        auto rp = render (k, chord (0, 4 * S, { 57 }), 4.0, sr, true);
        double best = 0, bestF = 0;
        for (double f = 820; f <= 940; f += 2) { const double eF = bandEnergy (rp.L, S, 3 * S, f, sr); if (eF > best) { best = eF; bestF = f; } }
        // la quinte (25 %) peut aussi sortir : on demande juste que le pic soit près de 880
        std::printf ("pluck : pic à %.0f Hz\n", bestF);
        CHECK (std::abs (bestF - 880.0) < 18.0, "PLUCK accordé");
    }

    // 9. AIR suit l'activité
    {
        Params q = p; q.airLevel = -12.0f; q.padLevel = -80.0f;
        auto r = render (q, chord (0, 2 * S, { 60 }), 5.0);
        CHECK (r.rms (S, 2 * S) > 0.005, "AIR présent quand on joue");
        CHECK (r.rms (4 * S + S / 2, 5 * S) < r.rms (S, 2 * S) * 0.1, "AIR s'éteint sans notes");
    }

    // 10. Coupe-bas
    {
        Params q = p; q.position = 0.0f; q.unison = 1; q.space = 0; q.chorus = 0; q.tape = 0;
        q.lowCut = false;
        auto a = render (q, chord (0, 3 * S, { 33 }), 3.0);   // A1 = 55 Hz
        q.lowCut = true; q.lowCutHz = 180;
        auto b = render (q, chord (0, 3 * S, { 33 }), 3.0);
        const double ea = bandEnergy (a.L, S, 2 * S, 55.0, sr), eb = bandEnergy (b.L, S, 2 * S, 55.0, sr);
        std::printf ("coupe-bas à 55 Hz : %.1f dB\n", 10 * std::log10 (eb / ea));
        CHECK (eb < ea * 0.001, "coupe-bas : -30 dB ou plus à 55 Hz");
    }

    // 11. Ducking par pas : creux sur chaque temps
    {
        Params q = p; q.duckMode = DuckMode::steps; q.duckAmount = 0.8f; q.duckReleaseMs = 200; q.attackMs = 10; q.space = 0;
        float minG = 1, maxG = 0;
        auto r = render (q, chord (0, 4 * S, { 48, 55 }), 4.0, sr, true, 64, [&] (Engine& e, int b) {
            if (b * 64 > S) { minG = std::min (minG, e.getDuckGain()); maxG = std::max (maxG, e.getDuckGain()); } });
        std::printf ("duck : gain de %.2f à %.2f\n", minG, maxG);
        CHECK (minG < 0.35f && maxG > 0.85f, "ducking par pas");
        // juste après un temps (140 BPM -> 0.4286 s) le niveau est bas, avant le suivant il est remonté
        const int beat = (int) (60.0 / 140.0 * sr);
        const double justAfter = r.rms (4 * beat + 100, 4 * beat + 1200), later = r.rms (4 * beat + beat - 2500, 5 * beat - 100);
        CHECK (justAfter < later * 0.6, "creux juste après le temps");
        if (dump) writeWav (dir + "/05_duck.wav", r);

        // sidechain : un kick toutes les noires
        std::vector<float> kick ((size_t) (4 * S), 0.0f);
        for (int k = 0; k * beat < 4 * S; ++k)
            for (int i = 0; i < 2000 && k * beat + i < 4 * S; ++i)
                kick[(size_t) (k * beat + i)] = 0.9f * std::sin (2 * M_PI * 55 * i / sr) * std::exp (-i / 600.0);
        q.duckMode = DuckMode::sidechain;
        float scMin = 1;
        render (q, chord (0, 4 * S, { 48 }), 4.0, sr, true, 64, [&] (Engine& e, int b) { if (b * 64 > S) scMin = std::min (scMin, e.getDuckGain()); }, &kick);
        CHECK (scMin < 0.35f, "ducking sidechain");
    }

    // 12. ÉVOLUTION bouge le son
    {
        Params q = p; q.evoDepth = 1.0f; q.evoSync = false; q.evoSeconds = 4.0f; q.evoShape = EvoShape::cycle;
        float lo = 1, hi = -1;
        render (q, chord (0, 8 * S, { 48 }), 8.0, sr, false, 512, [&] (Engine& e, int) { lo = std::min (lo, e.getEvolution()); hi = std::max (hi, e.getEvolution()); });
        CHECK (lo < -0.9f && hi > 0.9f, "cycle complet");
        q.evoShape = EvoShape::wander;
        lo = 1; hi = -1;
        render (q, chord (0, 20 * S, { 48 }), 20.0, sr, false, 512, [&] (Engine& e, int) { lo = std::min (lo, e.getEvolution()); hi = std::max (hi, e.getEvolution()); });
        CHECK (hi - lo > 0.5f, "marche aléatoire qui bouge");
        if (dump) { Params d = p; d.evoDepth = 1.0f; d.evoSync = false; d.evoSeconds = 6.0f; d.spiceOn = true; d.airLevel = -28.0f;
                    writeWav (dir + "/06_evolution.wav", render (d, chord (0, 14 * S, { 45, 52, 57, 60 }), 18.0, sr, true)); }
    }

    // 13. TENSION, TON, réglages extrêmes : stable et fini
    {
        Rng rng (7);
        bool ok = true; float worst = 0;
        for (int k = 0; k < 60; ++k)
        {
            Params q;
            q.mode = (PlayMode) rng.range (3); q.engine = (PadEngine) rng.range (2);
            q.position = rng.uni(); q.unison = 1 + rng.range (7); q.detune = rng.uni() * 50; q.width = rng.uni(); q.drift = rng.uni();
            q.octave = rng.range (5) - 2; q.focus = rng.uni(); q.cutoff = 60 + rng.uni() * 18000; q.resonance = rng.uni();
            q.attackMs = 1 + rng.uni() * 3000; q.releaseMs = 10 + rng.uni() * 6000; q.sustain = rng.uni();
            q.tension = rng.uni(); q.tone = rng.bi(); q.spiceType = (SpiceType) rng.range (4); q.spiceDensity = 0.25f + rng.uni() * 32;
            q.spiceSync = rng.uni() < 0.5f; q.spiceBlur = rng.uni(); q.spiceRange = rng.range (5); q.spiceDecayMs = 20 + rng.uni() * 3000;
            q.spiceTone = rng.uni(); q.spiceLevel = -30 + rng.uni() * 30; q.airLevel = -60 + rng.uni() * 60; q.airColor = 200 + rng.uni() * 12000;
            q.evoDepth = rng.uni(); q.evoShape = (EvoShape) rng.range (2); q.space = rng.uni(); q.size = rng.uni(); q.damp = rng.uni();
            q.chorus = rng.uni(); q.tape = rng.uni(); q.duckMode = (DuckMode) rng.range (2); q.duckAmount = rng.uni();
            q.lowCut = rng.uni() < 0.5f; q.lowCutHz = 40 + rng.uni() * 460; q.padLevel = -20 + rng.uni() * 20;
            const double rate = k % 3 == 0 ? 44100.0 : (k % 3 == 1 ? 48000.0 : 96000.0);
            auto r = render (q, chord (0, (int) rate, { 36 + rng.range (12), 48 + rng.range (12), 60 + rng.range (12) }), 1.6, rate, rng.uni() < 0.5f, 1 + rng.range (1024));
            ok &= r.finite();
            worst = std::max (worst, r.peak());
        }
        std::printf ("60 réglages au hasard : crête max %.2f\n", worst);
        CHECK (ok, "réglages au hasard : rien d'infini");
        CHECK (worst <= 1.0f, "réglages au hasard : jamais au-dessus de 0 dBFS");
    }

    // 14. Charge CPU : 12 voix x 7 unisson + tension + épices, à 48 kHz
    {
        Params q; q.unison = 7; q.tension = 0.5f; q.spiceDensity = 16;
        const auto t0 = std::chrono::steady_clock::now();
        auto r = render (q, chord (0, 10 * S, { 36, 43, 48, 52, 55, 59, 60, 62, 64, 67, 71, 72 }), 10.0, sr, true);
        const double sec = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        std::printf ("CPU : 10 s d'audio (12 voix x 7) en %.2f s (%.1f %% d'un coeur)\n", sec, sec * 10.0);
        CHECK (sec < 5.0, "charge CPU acceptable");
        if (dump) writeWav (dir + "/07_plein.wav", r);
    }

    std::printf ("%d vérifications, %d échec(s)\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
