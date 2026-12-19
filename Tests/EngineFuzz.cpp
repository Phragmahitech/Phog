// Fuzzing du moteur (réglages et MIDI au hasard, tous les blocs). À compiler avec AddressSanitizer :
//   g++ -std=c++17 -O1 -g -fsanitize=address,undefined -ISource Tests/EngineFuzz.cpp -o fuzz && ./fuzz 200 1
#include "PhogEngine.h"
#include <cstdio>
using namespace phog;
static void randomize (Params& q, Rng& rng)
{
    q.mode = (PlayMode) rng.range (3); q.engine = (PadEngine) rng.range (3);
    q.position = rng.uni(); q.unison = 1 + rng.range (7); q.detune = rng.uni() * 50; q.width = rng.uni(); q.drift = rng.uni();
    q.octave = rng.range (5) - 2; q.focus = rng.uni(); q.cutoff = 60 + rng.uni() * 18000; q.resonance = rng.uni();
    q.attackMs = 1 + rng.uni() * 10000; q.decayMs = 10 + rng.uni() * 10000; q.releaseMs = 10 + rng.uni() * 20000; q.sustain = rng.uni();
    q.padLevel = -80 + rng.uni() * 86;
    q.grainOn = rng.uni() < 0.6f; q.grainLevel = -60 + rng.uni() * 66; q.grainPoints = 1 + rng.range (8);
    for (int k = 0; k < 8; ++k) { q.pointPos[(size_t) k] = rng.uni(); q.pointLevel[(size_t) k] = rng.uni(); q.pointTune[(size_t) k] = rng.bi() * 24; q.pointPan[(size_t) k] = rng.bi(); }
    q.grainPos = rng.uni(); q.grainScan = rng.bi(); q.grainSpray = rng.uni(); q.grainSizeMs = 10 + rng.uni() * 490; q.grainDensity = 2 + rng.uni() * 118;
    q.grainPitch = rng.uni(); q.grainReverse = rng.uni(); q.freeze = rng.uni() < 0.3f;
    q.tension = rng.uni(); q.tone = rng.bi(); q.spiceOn = rng.uni() < 0.8f; q.spiceType = (SpiceType) rng.range (9);
    q.spiceDensity = 0.25f + rng.uni() * 32; q.spiceSync = rng.uni() < 0.5f; q.spiceBlur = rng.uni(); q.spiceRange = rng.range (5);
    q.spiceDecayMs = 20 + rng.uni() * 2980; q.spiceTone = rng.uni(); q.spiceSpread = rng.uni(); q.spiceLevel = -80 + rng.uni() * 86; q.spiceSpace = rng.uni();
    q.spiceRatio = 0.25f + rng.uni() * 11.75f; q.spiceFm = rng.uni(); q.spiceFmDecay = rng.uni(); q.spiceSweep = rng.bi() * 36; q.spiceSweepMs = 2 + rng.uni() * 998;
    q.spiceVariety = rng.uni(); q.spiceCrush = rng.uni(); q.spiceDelay = rng.uni(); q.spiceDelayFb = rng.uni() * 0.92f;
    static const float beats[] = { 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f, 1.0f / 3.0f, 2.0f / 3.0f }; q.spiceDelayBeats = beats[rng.range (8)];
    q.airLevel = -80 + rng.uni() * 80; q.airColor = 200 + rng.uni() * 11800; q.airMotion = rng.uni();
    q.evoSync = rng.uni() < 0.5f; q.evoBars = (float) (1 << rng.range (7)); q.evoSeconds = 1 + rng.uni() * 119; q.evoShape = (EvoShape) rng.range (2); q.evoDepth = rng.uni();
    q.space = rng.uni(); q.size = rng.uni(); q.damp = rng.uni(); q.chorus = rng.uni(); q.tape = rng.uni();
    q.duckMode = (DuckMode) rng.range (3); q.duckRate = rng.uni() < 0.5f ? 1.0f : 0.5f; q.duckAmount = rng.uni(); q.duckReleaseMs = 20 + rng.uni() * 580;
    q.lowCut = rng.uni() < 0.5f; q.lowCutHz = 40 + rng.uni() * 460; q.outGain = -24 + rng.uni() * 36;
}
int main (int argc, char** argv)
{
    const int runs = argc > 1 ? atoi (argv[1]) : 200;
    Rng rng (argc > 2 ? atoi (argv[2]) : 1);
    Sample mono; mono.sampleRate = 22050; mono.L.resize (3000); for (size_t i = 0; i < mono.L.size(); ++i) mono.L[i] = rng.bi();
    for (int run = 0; run < runs; ++run)
    {
        const double rates[] = { 44100, 48000, 88200, 96000, 192000, 22050 };
        const double sr = rates[rng.range (6)];
        const int block = 1 + rng.range (2048);
        Engine e; e.prepare (sr, block);
        if (rng.uni() < 0.3f) e.setSample (&mono);
        std::vector<float> L ((size_t) block), R ((size_t) block), sc ((size_t) block);
        Params q; randomize (q, rng); e.setParams (q);
        Transport t; t.playing = rng.uni() < 0.6f; t.hasPpq = t.playing; t.bpm = rng.uni() < 0.1f ? 0.0 : 40 + rng.uni() * 260;
        const int blocks = 20 + rng.range (150);
        for (int b = 0; b < blocks; ++b)
        {
            std::vector<MidiEvent> midi;
            const int nEv = rng.range (6);
            for (int k = 0; k < nEv; ++k)
            {
                MidiEvent m; m.sample = rng.range (block); const int ty = rng.range (10);
                m.type = ty < 5 ? MidiEvent::noteOn : ty < 9 ? MidiEvent::noteOff : (rng.uni() < 0.5f ? MidiEvent::sustain : MidiEvent::allOff);
                m.note = rng.range (128); m.velocity = rng.uni(); m.pedalDown = rng.uni() < 0.5f; midi.push_back (m);
            }
            std::sort (midi.begin(), midi.end(), [] (auto& a, auto& c) { return a.sample < c.sample; });
            if (rng.uni() < 0.5f) { randomize (q, rng); e.setParams (q); }
            if (rng.uni() < 0.05f) e.reset();
            if (rng.uni() < 0.05f) e.setSample (rng.uni() < 0.5f ? nullptr : &mono);
            for (auto& x : sc) x = rng.bi();
            t.ppq += block / sr * t.bpm / 60.0;
            if (rng.uni() < 0.03f) t.ppq = rng.uni() * 1000.0;
            e.process (L.data(), R.data(), block, midi, t, rng.uni() < 0.5f ? sc.data() : nullptr, sc.data());
            for (int i = 0; i < block; ++i) if (! std::isfinite (L[(size_t) i]) || std::abs (L[(size_t) i]) > 1.001f) { std::printf ("BAD sample run %d\n", run); return 1; }
        }
    }
    std::printf ("fuzz OK (%d runs)\n", runs);
}
