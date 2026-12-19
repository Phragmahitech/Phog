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
        for (int type = 0; type < 9; ++type)
        {
            q.spiceType = (SpiceType) type;
            uint32_t count = 0;
            auto r = render (q, chord (0, 6 * S, { 48, 55, 60 }), 8.0, sr, true, 512, [&] (Engine& e, int) { count = e.getSpiceCount(); });
            const double v = r.rms (S, 6 * S);
            std::printf ("épices type %d : %u événements, RMS %.1f dBFS crête %.2f\n", type, count, 20 * std::log10 (v + 1e-12), r.peak());
            // 140 BPM, 8 / mesure, 6 s = 3.5 mesures -> ~28
            CHECK (count > 12 && count < 50, "densité des épices");
            CHECK (r.finite() && v > 0.0015 && r.peak() < 0.99f, "épices audibles et propres");
            if (dump) { static const char* nm[] = { "ping", "pluck", "dust", "mix", "bell", "chirp", "drop", "glitch", "grain" }; writeWav (dir + "/04_epices_" + nm[type] + ".wav", r); }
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

    // 8b. v2 : les types sonnent différemment, VARIETY varie vraiment, FM / SWEEP / delay agissent
    {
        // empreinte spectrale grossière (énergie par octave) d'un rendu
        auto profile = [&] (const Render& r) {
            std::vector<double> bands;
            for (double f = 125; f < 16000; f *= 2) bands.push_back (bandEnergy (r.L, S, 5 * S, f, sr) + bandEnergy (r.L, S, 5 * S, f * 1.41, sr));
            double sum = 0; for (double b : bands) sum += b;
            for (double& b : bands) b = std::log10 (b / sum + 1e-12);
            return bands;
        };
        auto dist = [] (const std::vector<double>& a, const std::vector<double>& b) { double d = 0; for (size_t i = 0; i < a.size(); ++i) d += std::abs (a[i] - b[i]); return d / a.size(); };
        Params q = p; q.spiceOn = true; q.spiceDensity = 12.0f; q.padLevel = -80.0f; q.spiceVariety = 0.0f; q.spiceDelay = 0; q.space = 0; q.spiceSpace = 0;
        std::vector<std::vector<double>> prof;
        const SpiceType types[] = { SpiceType::ping, SpiceType::pluck, SpiceType::dust, SpiceType::bell, SpiceType::chirp, SpiceType::drop, SpiceType::glitch, SpiceType::grain };
        for (auto ty : types) { q.spiceType = ty; prof.push_back (profile (render (q, chord (0, 6 * S, { 48, 55, 60 }), 6.0, sr, true))); }
        double minD = 1e9;
        for (size_t a = 0; a < prof.size(); ++a) for (size_t b = a + 1; b < prof.size(); ++b) minD = std::min (minD, dist (prof[a], prof[b]));
        std::printf ("épices : écart spectral minimal entre types %.2f\n", minD);
        CHECK (minD > 0.08, "les 8 types ont des spectres distincts");

        // FM : plus d'indice -> plus d'aigus
        q.spiceType = SpiceType::ping; q.spiceFm = 0.0f;
        auto pure = profile (render (q, chord (0, 6 * S, { 48 }), 6.0, sr, true));
        q.spiceFm = 1.0f; q.spiceRatio = 3.53f;
        auto rich = profile (render (q, chord (0, 6 * S, { 48 }), 6.0, sr, true));
        double hiPure = 0, hiRich = 0; for (size_t i = 4; i < pure.size(); ++i) { hiPure += pure[i]; hiRich += rich[i]; }
        CHECK (hiRich > hiPure + 1.0, "FM : l'indice enrichit le spectre");

        // VARIETY : l'enveloppe des événements varie (écart-type des crêtes par événement)
        auto spread = [&] (float var) {
            Params v = q; v.spiceVariety = var; v.spiceDensity = 4; v.spiceFm = 0.5f; v.spiceRatio = 1.41f;
            auto r = render (v, chord (0, 10 * S, { 48 }), 10.0, sr, true);
            const int step = (int) (60.0 / 140.0 * sr);   // une noire
            std::vector<double> lens;
            for (int k = 2; k * step + step < 10 * S; ++k)
            {
                double e = 0; int last = 0;
                for (int i = 0; i < step; ++i) { const double x = std::abs (r.L[(size_t) (k * step + i)]); e += x; if (x > 0.002) last = i; }
                if (e > 1.0) lens.push_back (last);
            }
            double m = 0; for (double l : lens) m += l; m /= std::max<size_t> (1, lens.size());
            double v2 = 0; for (double l : lens) v2 += (l - m) * (l - m);
            return std::sqrt (v2 / std::max<size_t> (1, lens.size())) / std::max (1.0, m);
        };
        const double s0 = spread (0.0f), s1 = spread (1.0f);
        std::printf ("VARIETY : dispersion des durées %.2f -> %.2f\n", s0, s1);
        CHECK (s1 > s0 * 1.3, "VARIETY varie les événements");

        // SWEEP : CHIRP descend (plus d'énergie aiguë au début de l'événement qu'à la fin)
        Params c = q; c.spiceType = SpiceType::chirp; c.spiceDensity = 16; c.spiceFm = 0;
        auto rc = render (c, chord (0, 4 * S, { 60 }), 4.0, sr, true);
        CHECK (rc.finite() && rc.rms (S, 3 * S) > 0.003, "CHIRP audible");

        // Delay ping-pong : après une épice isolée, de l'énergie revient à droite
        Params d = q; d.spiceDensity = 2.0f; d.spiceSpread = 0; d.spiceDelay = 0.8f; d.spiceDelayFb = 0.6f; d.spiceDecayMs = 80; d.spiceType = SpiceType::ping;
        uint32_t cnt = 0;
        auto rd = render (d, chord (0, 8 * S, { 60 }), 8.0, sr, true, 512, [&] (Engine& e, int) { cnt = e.getSpiceCount(); });
        Params dn = d; dn.spiceDelay = 0.0f; dn.spiceDelayFb = 0.0f;
        auto rdn = render (dn, chord (0, 8 * S, { 60 }), 8.0, sr, true);
        std::printf ("delay : %u épices, RMS %.4f sans / %.4f avec\n", cnt, rdn.rms (0, 8 * S), rd.rms (0, 8 * S));
        CHECK (rd.finite() && rd.rms (0, 8 * S) > rdn.rms (0, 8 * S) * 1.08, "delay : des échos s'ajoutent");

        // CRUSH : fini, audible
        Params k = q; k.spiceCrush = 1.0f; k.spiceType = SpiceType::bell;
        auto rk = render (k, chord (0, 4 * S, { 60 }), 4.0, sr, true);
        CHECK (rk.finite() && rk.peak() < 1.0f && rk.rms (S, 3 * S) > 0.002, "CRUSH propre");
        if (dump) { Params m = p; m.spiceOn = true; m.spiceType = SpiceType::mix; m.spiceVariety = 0.8f; m.spiceDensity = 8; m.padLevel = -14;
                    writeWav (dir + "/08_mix_variety.wav", render (m, chord (0, 10 * S, { 45, 52, 57 }), 12.0, sr, true)); }
    }

    // 8c. GRAIN (nappe) : texture intégrée, accord, FREEZE, sample externe
    {
        Params q = p; q.engine = PadEngine::off; q.grainOn = true;
        auto r = render (q, chord (0, 3 * S, { 48, 55, 60 }), 4.0);
        std::printf ("GRAIN texture : RMS %.1f dBFS crête %.2f\n", 20 * std::log10 (r.rms (S, 3 * S) + 1e-12), r.peak());
        CHECK (r.finite() && r.rms (S, 3 * S) > 0.02 && r.peak() < 0.99f, "GRAIN sur la texture intégrée");
        if (dump) writeWav (dir + "/09_grain_texture.wav", r);

        // sample externe : sinus à 440 Hz, note A4 (69) -> lecture à 2^(9/12) ; note C3 (60) -> 440 Hz
        Sample sine;
        sine.sampleRate = 44100.0;
        sine.L.resize (44100 * 3);
        for (size_t i = 0; i < sine.L.size(); ++i) sine.L[i] = 0.5f * std::sin (2 * M_PI * 440.0 * (double) i / 44100.0);
        Params g = q; g.detune = 0; g.grainPitch = 0; g.space = 0; g.chorus = 0; g.tape = 0; g.lowCut = false; g.unison = 1; g.drift = 0;
        Engine e; e.prepare (sr, 512); e.setParams (g); e.setSample (&sine);
        Render rr; rr.L.assign ((size_t) (3 * S), 0.0f); rr.R = rr.L;
        std::vector<MidiEvent> ev = { on (0, 60) };
        for (int pos = 0; pos < 3 * S; pos += 512)
        {
            std::vector<MidiEvent> m; if (pos == 0) m = ev;
            e.process (rr.L.data() + pos, rr.R.data() + pos, std::min (512, 3 * S - pos), m, Transport());
        }
        const double at = bandEnergy (rr.L, S, 2 * S, 440.0, sr), off = bandEnergy (rr.L, S, 2 * S, 470.0, sr);
        CHECK (at > off * 30.0, "GRAIN : C3 rejoue le sample à sa hauteur (44,1 -> 48 kHz compensé)");
        CHECK (e.hasExternalSample(), "sample externe pris en compte");

        // FREEZE : la tête ne bouge plus
        Params f = q; f.freeze = true; f.grainScan = 1.0f; f.evoDepth = 0.0f;
        float h0 = -2, h1 = -2;
        render (f, chord (0, 3 * S, { 48 }), 3.0, sr, false, 512, [&] (Engine& en, int b) { if (b == 20) h0 = en.getGrainPlayhead(); if (b == 200) h1 = en.getGrainPlayhead(); });
        CHECK (h0 >= 0 && std::abs (h0 - h1) < 0.01f, "FREEZE fige la position");
        f.freeze = false;
        render (f, chord (0, 3 * S, { 48 }), 3.0, sr, false, 512, [&] (Engine& en, int b) { if (b == 20) h0 = en.getGrainPlayhead(); if (b == 200) h1 = en.getGrainPlayhead(); });
        CHECK (std::abs (h0 - h1) > 0.1f, "SCAN avance dans le sample");

        // v3 : plusieurs points ; chacun avec sa hauteur -> énergie à chaque hauteur
        {
            Params m = g; m.grainPoints = 3; m.grainPos = 0.2f; m.pointPos[1] = 0.5f; m.pointPos[2] = 0.8f;
            m.pointTune[1] = 7.0f; m.pointTune[2] = 12.0f; m.evoDepth = 0;
            Engine e3; e3.prepare (sr, 512); e3.setParams (m); e3.setSample (&sine);
            Render r3; r3.L.assign ((size_t) (3 * S), 0.0f); r3.R = r3.L;
            int heads = 0; float hp[8] {};
            for (int pos = 0; pos < 3 * S; pos += 512)
            {
                std::vector<MidiEvent> mm; if (pos == 0) mm = ev;
                e3.process (r3.L.data() + pos, r3.R.data() + pos, std::min (512, 3 * S - pos), mm, Transport());
                if (pos >= S && heads == 0) heads = e3.getGrainPlayheads (hp);
            }
            const double e440 = bandEnergy (r3.L, S, 2 * S, 440.0, sr), e659 = bandEnergy (r3.L, S, 2 * S, 659.26, sr), e880 = bandEnergy (r3.L, S, 2 * S, 880.0, sr);
            const double gap = bandEnergy (r3.L, S, 2 * S, 550.0, sr);
            std::printf ("3 points (0, +7, +12) : 440 %.2e / 659 %.2e / 880 %.2e / entre %.2e\n", e440, e659, e880, gap);
            CHECK (e440 > gap * 10 && e659 > gap * 10 && e880 > gap * 10, "3 points : trois hauteurs");
            std::printf ("têtes : %d -> %.3f %.3f %.3f\n", heads, hp[0], hp[1], hp[2]);
            CHECK (heads == 3 && std::abs (hp[1] - hp[0] - 0.3f) < 0.05f, "3 têtes de lecture, aux bons écarts");
            // un point à LEVEL 0 se tait
            m.pointLevel[1] = 0.0f;
            Engine e4; e4.prepare (sr, 512); e4.setParams (m); e4.setSample (&sine);
            Render r4; r4.L.assign ((size_t) (3 * S), 0.0f); r4.R = r4.L;
            for (int pos = 0; pos < 3 * S; pos += 512) { std::vector<MidiEvent> mm; if (pos == 0) mm = ev; e4.process (r4.L.data() + pos, r4.R.data() + pos, std::min (512, 3 * S - pos), mm, Transport()); }
            CHECK (bandEnergy (r4.L, S, 2 * S, 659.26, sr) < e659 * 0.05, "LEVEL 0 : le point se tait");
            // le niveau total reste du même ordre avec 1 ou 8 points
            Params one = q; Params eight = q; eight.grainPoints = 8;
            const double r1 = render (one, chord (0, 3 * S, { 48 }), 3.0).rms (S, 3 * S), r8 = render (eight, chord (0, 3 * S, { 48 }), 3.0).rms (S, 3 * S);
            std::printf ("niveau : 1 point %.1f dBFS, 8 points %.1f dBFS\n", 20 * std::log10 (r1), 20 * std::log10 (r8));
            CHECK (std::abs (20 * std::log10 (r8 / r1)) < 6.0, "1 ou 8 points : niveau comparable");
        }

        // v3 : OSC 3 en couche, avec WAVE
        {
            Params w = p; w.lowCut = false; w.unison = 1; w.detune = 0; w.drift = 0; w.position = 0.0f; w.space = 0; w.chorus = 0; w.tape = 0;
            w.grainOn = true; w.evoDepth = 0;
            Engine e5; e5.prepare (sr, 512); e5.setParams (w); e5.setSample (&sine);   // sinus 440, joué en C3 -> 440 ; WAVE sinus en A3 -> 220
            Render r5; r5.L.assign ((size_t) (3 * S), 0.0f); r5.R = r5.L;
            std::vector<MidiEvent> a3 = { on (0, 57) };
            for (int pos = 0; pos < 3 * S; pos += 512) { std::vector<MidiEvent> mm; if (pos == 0) mm = a3; e5.process (r5.L.data() + pos, r5.R.data() + pos, std::min (512, 3 * S - pos), mm, Transport()); }
            // A3 : WAVE à 220 Hz ; GRAIN rejoue le sinus 440 à 2^(-3/12) -> 370 Hz
            const double wave = bandEnergy (r5.L, S, 2 * S, 220.0, sr), gr = bandEnergy (r5.L, S, 2 * S, 369.99, sr), gap = bandEnergy (r5.L, S, 2 * S, 300.0, sr);
            CHECK (wave > gap * 20 && gr > gap * 10, "WAVE + GRAIN jouent ensemble");
        }

        // réglages extrêmes du granulaire
        bool ok = true; float worst = 0; Rng rng (11);
        for (int k = 0; k < 30; ++k)
        {
            Params x = q; x.grainPos = rng.uni(); x.grainScan = rng.bi(); x.grainSpray = rng.uni(); x.grainSizeMs = 10 + rng.uni() * 490;
            x.grainDensity = 2 + rng.uni() * 118; x.grainPitch = rng.uni(); x.grainReverse = rng.uni(); x.freeze = rng.uni() < 0.3f;
            x.mode = (PlayMode) rng.range (3); x.octave = rng.range (5) - 2; x.unison = 1 + rng.range (7);
            x.grainPoints = 1 + rng.range (8); x.engine = (PadEngine) rng.range (3);
            for (int k = 0; k < 8; ++k) { x.pointPos[(size_t) k] = rng.uni(); x.pointLevel[(size_t) k] = rng.uni(); x.pointTune[(size_t) k] = rng.bi() * 24; x.pointPan[(size_t) k] = rng.bi(); }
            auto rx = render (x, chord (0, S, { 36 + rng.range (36), 60 + rng.range (20) }), 1.5, k % 2 ? 44100.0 : 96000.0, false, 1 + rng.range (900));
            ok &= rx.finite(); worst = std::max (worst, rx.peak());
        }
        CHECK (ok && worst <= 1.0f, "GRAIN : réglages au hasard propres");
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
            q.spiceTone = rng.uni(); q.spiceLevel = -30 + rng.uni() * 30;
            q.spiceType = (SpiceType) rng.range (9); q.engine = (PadEngine) rng.range (3); q.grainOn = rng.uni() < 0.5f; q.grainPoints = 1 + rng.range (8);
            for (int k = 0; k < 8; ++k) { q.pointPos[(size_t) k] = rng.uni(); q.pointLevel[(size_t) k] = rng.uni(); q.pointTune[(size_t) k] = rng.bi() * 24; q.pointPan[(size_t) k] = rng.bi(); }
            q.spiceRatio = 0.25f + rng.uni() * 12; q.spiceFm = rng.uni(); q.spiceFmDecay = rng.uni(); q.spiceSweep = rng.bi() * 24; q.spiceSweepMs = 2 + rng.uni() * 500;
            q.spiceVariety = rng.uni(); q.spiceCrush = rng.uni(); q.spiceDelay = rng.uni(); q.spiceDelayFb = rng.uni() * 0.92f; q.spiceDelayBeats = 0.25f * (1 + rng.range (8)); q.airLevel = -60 + rng.uni() * 60; q.airColor = 200 + rng.uni() * 12000;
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
        Params q; q.unison = 7; q.tension = 0.5f; q.spiceDensity = 16; q.spiceType = SpiceType::mix;
        const auto t0 = std::chrono::steady_clock::now();
        auto r = render (q, chord (0, 10 * S, { 36, 43, 48, 52, 55, 59, 60, 62, 64, 67, 71, 72 }), 10.0, sr, true);
        const double sec = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        std::printf ("CPU : 10 s d'audio (12 voix x 7) en %.2f s (%.1f %% d'un coeur)\n", sec, sec * 10.0);
        CHECK (sec < 5.0, "charge CPU acceptable");
        q.grainOn = true; q.grainPoints = 8; q.grainDensity = 60; q.grainSizeMs = 300;   // WAVE + 8 points de grains
        const auto t1 = std::chrono::steady_clock::now();
        render (q, chord (0, 10 * S, { 36, 43, 48, 52, 55, 59, 60, 62, 64, 67, 71, 72 }), 10.0, sr, true);
        const double gsec = std::chrono::duration<double> (std::chrono::steady_clock::now() - t1).count();
        std::printf ("CPU WAVE + GRAIN 8 points : 12 voix, 60 grains/s de 300 ms : %.1f %% d'un coeur\n", gsec * 10.0);
        CHECK (gsec < 5.0, "charge CPU du granulaire acceptable");
        if (dump) writeWav (dir + "/07_plein.wav", r);
    }

    std::printf ("%d vérifications, %d échec(s)\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
