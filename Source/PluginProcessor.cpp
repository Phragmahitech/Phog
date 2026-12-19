#include "PluginProcessor.h"
#include "PluginEditor.h"

using Id = PhogAudioProcessor::Id;

namespace
{
    juce::NormalisableRange<float> skewed (float lo, float hi, float centre, float step = 0.0f)
    {
        juce::NormalisableRange<float> r (lo, hi, step);
        r.setSkewForCentre (centre);
        return r;
    }

    juce::String msText (float v)
    {
        if (v >= 1000.0f) return juce::String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " s";
        return juce::String ((int) std::round (v)) + " ms";
    }
    juce::String hzText (float v)
    {
        if (v >= 1000.0f) return juce::String (v / 1000.0f, 1) + " kHz";
        return juce::String ((int) std::round (v)) + " Hz";
    }
    juce::String pctText (float v)   { return juce::String ((int) std::round (v * 100.0f)) + " %"; }
    juce::String dbText (float v)    { return v <= -59.5f ? juce::String ("-INF") : juce::String (v, 1) + " dB"; }

    /** Un preset d'usine : valeurs qui changent par rapport aux défauts. */
    struct FactoryPreset { const char* name; std::vector<std::pair<const char*, float>> values; };

    const std::vector<FactoryPreset>& factory()
    {
        static const std::vector<FactoryPreset> list = {
            { "INIT", {} },
            { "DARK FOREST MIST", { { Id::mode, 2 }, { Id::engine, 1 }, { Id::focus, 0.45f }, { Id::position, 0.35f }, { Id::cutoff, 1400 },
                                    { Id::tone, -0.45f }, { Id::spiceType, 3 }, { Id::spiceDensity, 6 }, { Id::spiceBlur, 0.6f }, { Id::spiceVariety, 0.75f },
                                    { Id::spiceDelay, 0.35f }, { Id::airLevel, -22 }, { Id::airColor, 1800 }, { Id::space, 0.7f }, { Id::size, 0.8f }, { Id::evoDepth, 0.55f } } },
            { "GLASS CATHEDRAL", { { Id::position, 0.857f }, { Id::unison, 6 }, { Id::detune, 9 }, { Id::cutoff, 6500 }, { Id::tone, 0.25f },
                                   { Id::spiceType, 4 }, { Id::spiceDensity, 3 }, { Id::spiceRange, 3 }, { Id::spiceDecay, 1400 }, { Id::spiceRatio, 3.53f },
                                   { Id::spiceVariety, 0.4f }, { Id::space, 0.75f }, { Id::size, 0.95f }, { Id::damp, 0.25f }, { Id::evoBars, 5 } } },
            { "ALIEN BREATH", { { Id::engine, 1 }, { Id::focus, 0.85f }, { Id::drift, 0.85f }, { Id::position, 0.6f }, { Id::tape, 0.55f },
                                { Id::spiceType, 1 }, { Id::spiceDensity, 2.5f }, { Id::spiceSync, 0 }, { Id::spiceSweep, -7 }, { Id::spiceVariety, 0.6f },
                                { Id::airLevel, -20 }, { Id::airMotion, 0.9f }, { Id::evoShape, 1 }, { Id::evoDepth, 0.6f } } },
            { "NIGHT SWAMP", { { Id::mode, 2 }, { Id::position, 0.4f }, { Id::unison, 7 }, { Id::cutoff, 900 }, { Id::resonance, 0.35f },
                               { Id::tone, -0.6f }, { Id::spiceType, 6 }, { Id::spiceDensity, 10 }, { Id::spiceTone, 0.3f }, { Id::spiceVariety, 0.7f },
                               { Id::spiceDelay, 0.3f }, { Id::duckMode, 1 }, { Id::duckAmount, 0.55f }, { Id::space, 0.55f } } },
            { "CRYSTAL DRONE", { { Id::mode, 1 }, { Id::position, 0.86f }, { Id::tension, 0.3f }, { Id::spiceType, 0 }, { Id::spiceRange, 3 },
                                 { Id::spiceDensity, 5 }, { Id::spiceTone, 0.75f }, { Id::spiceRatio, 5.19f }, { Id::spiceFm, 0.3f }, { Id::attack, 2500 },
                                 { Id::space, 0.65f }, { Id::evoBars, 6 }, { Id::evoDepth, 0.5f } } },
            { "VOID CHOIR", { { Id::position, 1.0f }, { Id::unison, 7 }, { Id::detune, 22 }, { Id::width, 1.0f }, { Id::cutoff, 4200 },
                              { Id::spiceOn, 0 }, { Id::airLevel, -26 }, { Id::evoDepth, 0.7f }, { Id::space, 0.6f }, { Id::chorus, 0.55f } } },
            { "RUSTY MACHINE", { { Id::position, 0.57f }, { Id::unison, 3 }, { Id::detune, 18 }, { Id::tension, 0.92f }, { Id::tape, 0.8f },
                                 { Id::cutoff, 2200 }, { Id::resonance, 0.45f }, { Id::spiceType, 7 }, { Id::spiceDensity, 9 }, { Id::spiceCrush, 0.5f },
                                 { Id::spiceVariety, 0.6f }, { Id::tone, -0.3f }, { Id::space, 0.4f } } },
            { "DEEP SPACE", { { Id::position, 0.1f }, { Id::octave, -1 }, { Id::unison, 4 }, { Id::space, 0.9f }, { Id::size, 1.0f },
                              { Id::spiceType, 4 }, { Id::spiceDensity, 1.5f }, { Id::spiceSync, 0 }, { Id::spiceRange, 4 }, { Id::spiceDecay, 2500 },
                              { Id::spiceSpace, 1.0f }, { Id::attack, 3000 }, { Id::release, 7000 }, { Id::lowCutHz, 120 } } },
            { "PSY HALO", { { Id::position, 0.28f }, { Id::unison, 7 }, { Id::detune, 16 }, { Id::cutoff, 5000 }, { Id::attack, 400 },
                            { Id::spiceType, 5 }, { Id::spiceDensity, 8 }, { Id::spiceDelay, 0.45f }, { Id::spiceDelayFb, 0.55f }, { Id::spiceVariety, 0.5f },
                            { Id::duckMode, 1 }, { Id::duckAmount, 0.7f }, { Id::lowCutHz, 220 }, { Id::space, 0.5f } } },
            { "FROZEN LAKE", { { Id::engine, 1 }, { Id::focus, 1.0f }, { Id::position, 0.8f }, { Id::tone, 0.4f }, { Id::spiceType, 0 },
                               { Id::spiceDensity, 3 }, { Id::spiceBlur, 0.6f }, { Id::spiceTone, 0.8f }, { Id::spiceRatio, 7.0f }, { Id::spiceFm, 0.25f },
                               { Id::damp, 0.15f }, { Id::space, 0.7f }, { Id::size, 0.9f } } },
            { "TENSION RISE", { { Id::position, 0.3f }, { Id::tension, 0.72f }, { Id::evoShape, 1 }, { Id::evoBars, 4 }, { Id::evoDepth, 0.85f },
                                { Id::spiceType, 3 }, { Id::spiceDensity, 6 }, { Id::spiceVariety, 0.8f }, { Id::space, 0.5f } } },
            // v2 / v3 : GRAIN = OSC 3 (avec ou sans WAVE / NOISE)
            { "GRAIN CLOUD", { { Id::engine, 2 }, { Id::grainOn, 1 }, { Id::grainLevel, 0 }, { Id::grainPoints, 3 }, { "grainPos", 0.15f }, { "grainPos2", 0.45f },
                               { "grainPos3", 0.75f }, { "pointPan2", -0.6f }, { "pointPan3", 0.6f }, { Id::grainScan, 0.15f }, { Id::grainSpray, 0.35f },
                               { Id::grainSize, 180 }, { Id::grainDensity, 20 }, { Id::grainPitch, 0.2f }, { Id::spiceType, 8 }, { Id::spiceDensity, 4 },
                               { Id::spiceVariety, 0.6f }, { Id::space, 0.6f } } },
            { "FROZEN TIME", { { Id::engine, 2 }, { Id::grainOn, 1 }, { Id::grainLevel, 0 }, { Id::freeze, 1 }, { Id::grainPoints, 2 }, { "grainPos", 0.42f },
                               { "grainPos2", 0.61f }, { "pointTune2", -12 }, { "pointLevel2", 0.6f }, { Id::grainSpray, 0.08f }, { Id::grainSize, 260 },
                               { Id::grainDensity, 30 }, { Id::grainReverse, 0.3f }, { Id::evoDepth, 0.7f }, { Id::spiceOn, 0 }, { Id::space, 0.65f }, { Id::size, 0.85f } } },
            { "SHIMMER GRAINS", { { Id::engine, 2 }, { Id::grainOn, 1 }, { Id::grainLevel, -4 }, { Id::grainPoints, 4 }, { "grainPos", 0.2f }, { "grainPos2", 0.4f },
                                  { "grainPos3", 0.6f }, { "grainPos4", 0.8f }, { "pointTune2", 12 }, { "pointTune3", 7 }, { "pointTune4", 19 },
                                  { "pointLevel3", 0.7f }, { "pointLevel4", 0.45f }, { "pointPan2", -0.5f }, { "pointPan3", 0.5f },
                                  { Id::grainPitch, 0.3f }, { Id::grainSize, 220 }, { Id::grainDensity, 18 }, { Id::grainScan, 0.05f },
                                  { Id::tone, 0.3f }, { Id::spiceType, 4 }, { Id::spiceDensity, 2 }, { Id::space, 0.8f }, { Id::size, 0.95f } } },
            { "GRAIN CHORD", { { Id::position, 0.86f }, { Id::padLevel, -12 }, { Id::unison, 4 }, { Id::grainOn, 1 }, { Id::grainLevel, -2 }, { Id::grainPoints, 4 },
                               { "grainPos", 0.25f }, { "grainPos2", 0.38f }, { "grainPos3", 0.52f }, { "grainPos4", 0.66f }, { "pointTune2", 3 },
                               { "pointTune3", 7 }, { "pointTune4", 10 }, { "pointPan2", -0.4f }, { "pointPan3", 0.4f }, { "pointPan4", -0.2f },
                               { Id::grainSize, 200 }, { Id::grainDensity, 16 }, { Id::freeze, 1 }, { Id::evoDepth, 0.5f }, { Id::spiceType, 4 },
                               { Id::spiceDensity, 3 }, { Id::space, 0.7f } } },
            { "SCATTER FIELD", { { Id::mode, 2 }, { Id::engine, 1 }, { Id::padLevel, -14 }, { Id::grainOn, 1 }, { Id::grainLevel, 0 }, { Id::grainPoints, 8 },
                                 { "grainPos2", 0.12f }, { "grainPos3", 0.27f }, { "grainPos4", 0.41f }, { "grainPos5", 0.55f }, { "grainPos6", 0.68f },
                                 { "grainPos7", 0.81f }, { "grainPos8", 0.93f }, { "pointPan2", -0.8f }, { "pointPan3", 0.8f }, { "pointPan4", -0.4f },
                                 { "pointPan5", 0.4f }, { "pointPan6", -0.6f }, { "pointPan7", 0.6f }, { "pointTune5", -12 }, { "pointTune8", 12 },
                                 { Id::grainSize, 70 }, { Id::grainDensity, 10 }, { Id::grainSpray, 0.4f }, { Id::grainReverse, 0.4f },
                                 { Id::spiceType, 3 }, { Id::spiceVariety, 0.8f }, { Id::space, 0.6f } } },
            { "LASER RAIN", { { Id::position, 0.2f }, { Id::cutoff, 1800 }, { Id::spiceType, 5 }, { Id::spiceDensity, 14 }, { Id::spiceSweep, 12 },
                              { Id::spiceSweepTime, 140 }, { Id::spiceDelay, 0.55f }, { Id::spiceDelayFb, 0.6f }, { Id::spiceVariety, 0.7f }, { Id::spiceRange, 3 },
                              { Id::duckMode, 1 }, { Id::duckAmount, 0.5f } } },
            { "WATER CAVE", { { Id::engine, 1 }, { Id::focus, 0.7f }, { Id::position, 0.25f }, { Id::tone, -0.25f }, { Id::spiceType, 6 },
                              { Id::spiceDensity, 7 }, { Id::spiceSync, 0 }, { Id::spiceVariety, 0.5f }, { Id::spiceDelay, 0.4f }, { Id::spiceDelayTime, 4 },
                              { Id::space, 0.8f }, { Id::size, 0.9f } } },
            { "BROKEN SIGNAL", { { Id::mode, 2 }, { Id::engine, 2 }, { Id::grainOn, 1 }, { Id::grainLevel, 0 }, { Id::grainPoints, 5 }, { Id::grainSize, 40 }, { Id::grainDensity, 70 }, { Id::grainSpray, 0.6f },
                                 { Id::grainReverse, 0.5f }, { Id::spiceType, 7 }, { Id::spiceDensity, 16 }, { Id::spiceCrush, 0.7f }, { Id::spiceVariety, 0.9f },
                                 { Id::tape, 0.6f }, { Id::tone, -0.2f } } },
            { "BELL GARDEN", { { Id::position, 0.75f }, { Id::cutoff, 3000 }, { Id::spiceType, 4 }, { Id::spiceDensity, 5 }, { Id::spiceRatio, 2.76f },
                               { Id::spiceFm, 0.65f }, { Id::spiceFmDecay, 0.6f }, { Id::spiceVariety, 0.55f }, { Id::spiceDelay, 0.3f }, { Id::spiceRange, 3 } } },
        };
        return list;
    }
}

const juce::StringArray& PhogAudioProcessor::evoBarChoices()
{
    static const juce::StringArray c { "1 BAR", "2 BARS", "4 BARS", "8 BARS", "16 BARS", "32 BARS", "64 BARS" };
    return c;
}

float PhogAudioProcessor::evoBarsFor (int index)
{
    return (float) (1 << juce::jlimit (0, 6, index));
}

const juce::StringArray& PhogAudioProcessor::delayChoices()
{
    static const juce::StringArray c { "1/16", "1/8", "1/8 D", "1/4", "1/4 D", "1/2", "1/8 T", "1/4 T" };
    return c;
}

float PhogAudioProcessor::delayBeatsFor (int index)
{
    static const float beats[] = { 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f, 1.0f / 3.0f, 2.0f / 3.0f };
    return beats[juce::jlimit (0, 7, index)];
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout PhogAudioProcessor::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto attrs = [] (std::function<String (float)> f)
    {
        return AudioParameterFloatAttributes().withStringFromValueFunction ([f] (float v, int) { return f (v); });
    };
    auto addFloat = [&] (const char* id, const char* name, NormalisableRange<float> range, float def, std::function<String (float)> text)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, range, def, attrs (text)));
    };
    auto addChoice = [&] (const char* id, const char* name, StringArray choices, int def)
    {
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, choices, def));
    };
    auto addBool = [&] (const char* id, const char* name, bool def)
    {
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def));
    };
    auto addInt = [&] (const char* id, const char* name, int lo, int hi, int def, std::function<String (int)> text)
    {
        layout.add (std::make_unique<AudioParameterInt> (ParameterID { id, 1 }, name, lo, hi, def,
                                                         AudioParameterIntAttributes().withStringFromValueFunction ([text] (int v, int) { return text (v); })));
    };

    const phog::Params d;
    addChoice (Id::mode, "Mode", { "TUNED", "DRONE", "UNTUNED" }, 0);

    addChoice (Id::engine, "Engine", { "WAVE", "NOISE", "OFF" }, 0);   // index 2 : GRAIN en v2, OFF en v3
    addFloat (Id::position, "Position", { 0.0f, 1.0f }, d.position, [] (float v)
    {
        const float f = v * 7.0f;
        const int a = juce::jlimit (0, 7, (int) std::round (f));
        return juce::String (phog::Wavetables::frameName (a)) + (std::abs (f - (float) a) > 0.12f ? juce::String (" ~") : juce::String());
    });
    addInt (Id::unison, "Unison", 1, 7, d.unison, [] (int v) { return juce::String (v) + (v == 1 ? " VOICE" : " VOICES"); });
    addFloat (Id::detune, "Detune", { 0.0f, 50.0f }, d.detune, [] (float v) { return juce::String (v, 1) + " ct"; });
    addFloat (Id::width, "Width", { 0.0f, 1.0f }, d.width, pctText);
    addFloat (Id::drift, "Drift", { 0.0f, 1.0f }, d.drift, pctText);
    addInt (Id::octave, "Octave", -2, 2, 0, [] (int v) { return (v > 0 ? "+" : "") + juce::String (v) + " OCT"; });
    addFloat (Id::focus, "Focus", { 0.0f, 1.0f }, d.focus, pctText);
    addFloat (Id::padLevel, "Pad Level", { -60.0f, 6.0f }, d.padLevel, dbText);
    addFloat (Id::cutoff, "Cutoff", skewed (60.0f, 18000.0f, 2000.0f), d.cutoff, hzText);
    addFloat (Id::resonance, "Resonance", { 0.0f, 1.0f }, d.resonance, pctText);
    addFloat (Id::attack, "Attack", skewed (1.0f, 10000.0f, 800.0f), d.attackMs, msText);
    addFloat (Id::decay, "Decay", skewed (10.0f, 10000.0f, 1500.0f), d.decayMs, msText);
    addFloat (Id::sustain, "Sustain", { 0.0f, 1.0f }, d.sustain, pctText);
    addFloat (Id::release, "Release", skewed (10.0f, 20000.0f, 2500.0f), d.releaseMs, msText);

    addBool (Id::grainOn, "Grain On", false);
    addFloat (Id::grainLevel, "Grain Level", { -60.0f, 6.0f }, d.grainLevel, dbText);
    addInt (Id::grainPoints, "Grain Points", 1, 8, 1, [] (int v) { return juce::String (v) + (v == 1 ? " POINT" : " POINTS"); });
    for (int k = 0; k < 8; ++k)
    {
        const auto n = juce::String (k + 1);
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { Id::pointPos (k), 1 }, "Point " + n + " Position", NormalisableRange<float> (0.0f, 1.0f),
                                                           k == 0 ? d.grainPos : d.pointPos[(size_t) k], attrs (pctText)));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { Id::pointLevel (k), 1 }, "Point " + n + " Level", NormalisableRange<float> (0.0f, 1.0f), 1.0f, attrs (pctText)));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { Id::pointTune (k), 1 }, "Point " + n + " Pitch", NormalisableRange<float> (-24.0f, 24.0f, 1.0f), 0.0f,
                                                           attrs ([] (float v) { return (v > 0 ? "+" : "") + juce::String ((int) std::round (v)) + " st"; })));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { Id::pointPan (k), 1 }, "Point " + n + " Pan", NormalisableRange<float> (-1.0f, 1.0f), 0.0f,
                                                           attrs ([] (float v) { return std::abs (v) < 0.02f ? juce::String ("C") : juce::String (v < 0 ? "L" : "R") + juce::String ((int) std::round (std::abs (v) * 100.0f)); })));
    }
    addFloat (Id::grainScan, "Grain Scan", { -1.0f, 1.0f }, d.grainScan, [] (float v)
    {
        if (std::abs (v) < 0.005f) return juce::String ("STOP");
        return (v > 0 ? "+" : "") + juce::String (v, 2) + "x";
    });
    addFloat (Id::grainSpray, "Grain Spray", { 0.0f, 1.0f }, d.grainSpray, pctText);
    addFloat (Id::grainSize, "Grain Size", skewed (10.0f, 500.0f, 120.0f), d.grainSizeMs, msText);
    addFloat (Id::grainDensity, "Grain Density", skewed (2.0f, 120.0f, 24.0f), d.grainDensity, [] (float v) { return juce::String (v, v < 10 ? 1 : 0) + " /s"; });
    addFloat (Id::grainPitch, "Grain Shimmer", { 0.0f, 1.0f }, d.grainPitch, pctText);
    addFloat (Id::grainReverse, "Grain Reverse", { 0.0f, 1.0f }, d.grainReverse, pctText);
    addBool (Id::freeze, "Freeze", false);

    addFloat (Id::tension, "Tension", { 0.0f, 1.0f }, 0.0f, [] (float v)
    {
        if (v <= 0.01f) return juce::String ("OFF");
        static const char* names[] = { "5TH", "4TH", "MIN 7TH", "TRITONE", "MIN 2ND" };
        return juce::String (names[std::min (4, (int) (v * 5.0f))]);
    });
    addFloat (Id::tone, "Tone", { -1.0f, 1.0f }, 0.0f, [] (float v)
    {
        if (std::abs (v) < 0.02f) return juce::String ("NEUTRAL");
        return juce::String (v < 0 ? "DARK " : "BRIGHT ") + juce::String ((int) std::round (std::abs (v) * 100.0f));
    });

    addBool (Id::spiceOn, "Spices On", true);
    addChoice (Id::spiceType, "Spice Type", { "PING", "PLUCK", "DUST", "MIX", "BELL", "CHIRP", "DROP", "GLITCH", "GRAIN" }, 0);
    addFloat (Id::spiceDensity, "Spice Density", skewed (0.25f, 32.0f, 4.0f), d.spiceDensity, [] (float v) { return juce::String (v, v < 10 ? 1 : 0) + " / BAR"; });
    addBool (Id::spiceSync, "Spice Sync", true);
    addFloat (Id::spiceBlur, "Spice Blur", { 0.0f, 1.0f }, d.spiceBlur, pctText);
    addInt (Id::spiceRange, "Spice Range", 0, 4, d.spiceRange, [] (int v) { return juce::String (v) + " OCT"; });
    addFloat (Id::spiceDecay, "Spice Decay", skewed (20.0f, 3000.0f, 500.0f), d.spiceDecayMs, msText);
    addFloat (Id::spiceTone, "Spice Tone", { 0.0f, 1.0f }, d.spiceTone, pctText);
    addFloat (Id::spiceSpread, "Spice Spread", { 0.0f, 1.0f }, d.spiceSpread, pctText);
    addFloat (Id::spiceLevel, "Spice Level", { -60.0f, 6.0f }, d.spiceLevel, dbText);
    addFloat (Id::spiceSpace, "Spice Space", { 0.0f, 1.0f }, d.spiceSpace, pctText);
    addFloat (Id::spiceRatio, "Spice FM Ratio", skewed (0.25f, 12.0f, 2.0f), d.spiceRatio, [] (float v) { return juce::String (v, 2); });
    addFloat (Id::spiceFm, "Spice FM", { 0.0f, 1.0f }, d.spiceFm, pctText);
    addFloat (Id::spiceFmDecay, "Spice FM Env", { 0.0f, 1.0f }, d.spiceFmDecay, pctText);
    addFloat (Id::spiceSweep, "Spice Sweep", { -36.0f, 36.0f }, d.spiceSweep, [] (float v) { return (v > 0 ? "+" : "") + juce::String ((int) std::round (v)) + " st"; });
    addFloat (Id::spiceSweepTime, "Spice Sweep Time", skewed (2.0f, 1000.0f, 80.0f), d.spiceSweepMs, msText);
    addFloat (Id::spiceVariety, "Spice Variety", { 0.0f, 1.0f }, d.spiceVariety, pctText);
    addFloat (Id::spiceCrush, "Spice Crush", { 0.0f, 1.0f }, d.spiceCrush, pctText);
    addFloat (Id::spiceDelay, "Spice Delay", { 0.0f, 1.0f }, d.spiceDelay, pctText);
    addChoice (Id::spiceDelayTime, "Spice Delay Time", delayChoices(), 2);
    addFloat (Id::spiceDelayFb, "Spice Delay Feedback", { 0.0f, 0.92f }, d.spiceDelayFb, pctText);

    addFloat (Id::airLevel, "Air Level", { -60.0f, 0.0f }, d.airLevel, dbText);
    addFloat (Id::airColor, "Air Color", skewed (200.0f, 12000.0f, 2500.0f), d.airColor, hzText);
    addFloat (Id::airMotion, "Air Motion", { 0.0f, 1.0f }, d.airMotion, pctText);

    addBool (Id::evoSync, "Evolution Sync", true);
    addChoice (Id::evoBars, "Evolution Bars", evoBarChoices(), 3);
    addFloat (Id::evoSeconds, "Evolution Time", skewed (1.0f, 120.0f, 15.0f), d.evoSeconds, [] (float v) { return juce::String (v, v < 10 ? 1 : 0) + " s"; });
    addChoice (Id::evoShape, "Evolution Shape", { "WANDER", "CYCLE" }, 0);
    addFloat (Id::evoDepth, "Evolution", { 0.0f, 1.0f }, d.evoDepth, pctText);

    addFloat (Id::space, "Space", { 0.0f, 1.0f }, d.space, pctText);
    addFloat (Id::size, "Size", { 0.0f, 1.0f }, d.size, pctText);
    addFloat (Id::damp, "Damp", { 0.0f, 1.0f }, d.damp, pctText);
    addFloat (Id::chorus, "Chorus", { 0.0f, 1.0f }, d.chorus, pctText);
    addFloat (Id::tape, "Tape", { 0.0f, 1.0f }, d.tape, pctText);

    addChoice (Id::duckMode, "Duck Mode", { "OFF", "STEPS", "SIDECHAIN" }, 0);
    addChoice (Id::duckRate, "Duck Rate", { "1/4", "1/8" }, 0);
    addFloat (Id::duckAmount, "Duck Amount", { 0.0f, 1.0f }, d.duckAmount, pctText);
    addFloat (Id::duckRelease, "Duck Release", skewed (20.0f, 600.0f, 160.0f), d.duckReleaseMs, msText);
    addBool (Id::lowCut, "Low Cut", true);
    addFloat (Id::lowCutHz, "Low Cut Freq", skewed (40.0f, 500.0f, 160.0f), d.lowCutHz, hzText);
    addFloat (Id::gain, "Output", { -24.0f, 12.0f }, 0.0f, dbText);

    return layout;
}

//==============================================================================
PhogAudioProcessor::PhogAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "Phog", createParameterLayout()),
      presets (apvts, "Phog", ".phogpreset",
               PresetLibrary::Factory { [] { return numFactoryPresets(); },
                                        [] (int i) { return factoryPresetName (i); },
                                        [this] (int i) { applyFactoryPreset (i); },
                                        [this] { return matchingFactoryPreset(); } },
               {}, "UNTITLED")
{
    formats.registerBasicFormats();
    computePeaks();
    startTimerHz (4);
}

bool PhogAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
        return false;
    for (const auto& in : layouts.inputBuses)
        if (! in.isDisabled() && in != juce::AudioChannelSet::stereo() && in != juce::AudioChannelSet::mono())
            return false;
    return true;
}

void PhogAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    isPrepared = true;
    engine.prepare (sampleRate, samplesPerBlock);
    engine.setSeed ((uint64_t) juce::Time::currentTimeMillis());
    scratch.setSize (2, samplesPerBlock, false, false, true);
    scL.assign ((size_t) samplesPerBlock, 0.0f);
    scR.assign ((size_t) samplesPerBlock, 0.0f);
    midiEvents.reserve (512);
}

void PhogAudioProcessor::reset()
{
    engine.reset();
}

phog::Params PhogAudioProcessor::readParameters() const
{
    auto v = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    auto i = [&v] (const char* id) { return (int) std::round (v (id)); };
    phog::Params p;
    p.mode = (phog::PlayMode) i (Id::mode);
    p.engine = (phog::PadEngine) i (Id::engine);
    p.position = v (Id::position);
    p.unison = i (Id::unison);
    p.detune = v (Id::detune);
    p.width = v (Id::width);
    p.drift = v (Id::drift);
    p.octave = i (Id::octave);
    p.focus = v (Id::focus);
    p.padLevel = v (Id::padLevel) <= -59.5f ? -80.0f : v (Id::padLevel);
    p.cutoff = v (Id::cutoff);
    p.resonance = v (Id::resonance);
    p.attackMs = v (Id::attack);
    p.decayMs = v (Id::decay);
    p.sustain = v (Id::sustain);
    p.releaseMs = v (Id::release);
    p.grainPos = v (Id::grainPos);
    p.grainOn = v (Id::grainOn) > 0.5f;
    p.grainLevel = v (Id::grainLevel) <= -59.5f ? -80.0f : v (Id::grainLevel);
    p.grainPoints = i (Id::grainPoints);
    for (int k = 0; k < 8; ++k)
    {
        p.pointPos[(size_t) k] = apvts.getRawParameterValue (Id::pointPos (k))->load();
        p.pointLevel[(size_t) k] = apvts.getRawParameterValue (Id::pointLevel (k))->load();
        p.pointTune[(size_t) k] = apvts.getRawParameterValue (Id::pointTune (k))->load();
        p.pointPan[(size_t) k] = apvts.getRawParameterValue (Id::pointPan (k))->load();
    }
    p.grainScan = v (Id::grainScan);
    p.grainSpray = v (Id::grainSpray);
    p.grainSizeMs = v (Id::grainSize);
    p.grainDensity = v (Id::grainDensity);
    p.grainPitch = v (Id::grainPitch);
    p.grainReverse = v (Id::grainReverse);
    p.freeze = v (Id::freeze) > 0.5f;
    p.tension = v (Id::tension);
    p.tone = v (Id::tone);
    p.spiceOn = v (Id::spiceOn) > 0.5f;
    p.spiceType = (phog::SpiceType) i (Id::spiceType);
    p.spiceDensity = v (Id::spiceDensity);
    p.spiceSync = v (Id::spiceSync) > 0.5f;
    p.spiceBlur = v (Id::spiceBlur);
    p.spiceRange = i (Id::spiceRange);
    p.spiceDecayMs = v (Id::spiceDecay);
    p.spiceTone = v (Id::spiceTone);
    p.spiceSpread = v (Id::spiceSpread);
    p.spiceLevel = v (Id::spiceLevel) <= -59.5f ? -80.0f : v (Id::spiceLevel);
    p.spiceSpace = v (Id::spiceSpace);
    p.spiceRatio = v (Id::spiceRatio);
    p.spiceFm = v (Id::spiceFm);
    p.spiceFmDecay = v (Id::spiceFmDecay);
    p.spiceSweep = v (Id::spiceSweep);
    p.spiceSweepMs = v (Id::spiceSweepTime);
    p.spiceVariety = v (Id::spiceVariety);
    p.spiceCrush = v (Id::spiceCrush);
    p.spiceDelay = v (Id::spiceDelay);
    p.spiceDelayBeats = delayBeatsFor (i (Id::spiceDelayTime));
    p.spiceDelayFb = v (Id::spiceDelayFb);
    p.airLevel = v (Id::airLevel) <= -59.5f ? -80.0f : v (Id::airLevel);
    p.airColor = v (Id::airColor);
    p.airMotion = v (Id::airMotion);
    p.evoSync = v (Id::evoSync) > 0.5f;
    p.evoBars = evoBarsFor (i (Id::evoBars));
    p.evoSeconds = v (Id::evoSeconds);
    p.evoShape = (phog::EvoShape) i (Id::evoShape);
    p.evoDepth = v (Id::evoDepth);
    p.space = v (Id::space);
    p.size = v (Id::size);
    p.damp = v (Id::damp);
    p.chorus = v (Id::chorus);
    p.tape = v (Id::tape);
    p.duckMode = (phog::DuckMode) i (Id::duckMode);
    p.duckRate = i (Id::duckRate) == 0 ? 1.0f : 0.5f;
    p.duckAmount = v (Id::duckAmount);
    p.duckReleaseMs = v (Id::duckRelease);
    p.lowCut = v (Id::lowCut) > 0.5f;
    p.lowCutHz = v (Id::lowCutHz);
    p.outGain = v (Id::gain);
    return p;
}

void PhogAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n == 0)
        return;

    engine.setParams (readParameters());

    midiEvents.clear();
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        phog::MidiEvent e;
        e.sample = juce::jlimit (0, n - 1, meta.samplePosition);
        if (m.isNoteOn())                         { e.type = phog::MidiEvent::noteOn; e.note = m.getNoteNumber(); e.velocity = m.getFloatVelocity(); }
        else if (m.isNoteOff())                   { e.type = phog::MidiEvent::noteOff; e.note = m.getNoteNumber(); }
        else if (m.isSustainPedalOn())            { e.type = phog::MidiEvent::sustain; e.pedalDown = true; }
        else if (m.isSustainPedalOff())           { e.type = phog::MidiEvent::sustain; e.pedalDown = false; }
        else if (m.isAllNotesOff() || m.isAllSoundOff()) { e.type = phog::MidiEvent::allOff; }
        else continue;
        midiEvents.push_back (e);
    }

    phog::Transport t;
    if (auto* head = getPlayHead())
        if (const auto pos = head->getPosition())
        {
            t.playing = pos->getIsPlaying();
            if (const auto bpm = pos->getBpm()) t.bpm = *bpm;
            if (const auto ppq = pos->getPpqPosition()) { t.ppq = *ppq; t.hasPpq = true; }
        }

    // sidechain (bus d'entrée, s'il est activé)
    const float* sl = nullptr;
    const float* sr = nullptr;
    if (getBusCount (true) > 0 && getBus (true, 0) != nullptr && getBus (true, 0)->isEnabled())
    {
        auto sc = getBusBuffer (buffer, true, 0);
        if (sc.getNumChannels() > 0 && (int) scL.size() >= n)
        {
            std::copy (sc.getReadPointer (0), sc.getReadPointer (0) + n, scL.begin());
            const int c2 = sc.getNumChannels() > 1 ? 1 : 0;
            std::copy (sc.getReadPointer (c2), sc.getReadPointer (c2) + n, scR.begin());
            sl = scL.data(); sr = scR.data();
        }
    }

    scratch.setSize (2, n, false, false, true);
    engine.process (scratch.getWritePointer (0), scratch.getWritePointer (1), n, midiEvents, t, sl, sr);

    auto out = getBusBuffer (buffer, false, 0);
    if (out.getNumChannels() >= 2)
    {
        out.copyFrom (0, 0, scratch, 0, 0, n);
        out.copyFrom (1, 0, scratch, 1, 0, n);
    }
    else if (out.getNumChannels() == 1)
    {
        out.copyFrom (0, 0, scratch.getReadPointer (0), n, 0.5f);
        out.addFrom (0, 0, scratch.getReadPointer (1), n, 0.5f);
    }
    for (int c = out.getNumChannels(); c < buffer.getNumChannels(); ++c)
        buffer.clear (c, 0, n);

    outputPeak.store (juce::jmax (outputPeak.load(), scratch.getMagnitude (0, n)));
    spicePan.store (engine.lastSpicePan);
    spiceHeight.store (engine.lastSpiceHeight);
    spiceCount.store (engine.getSpiceCount());
    evoShown.store (engine.getEvolution());
    activityShown.store (engine.getActivity());
    duckShown.store (engine.getDuckGain());
    grainShown.store (engine.getGrainPlayhead());
    {
        float h[8] {};
        const int nh = engine.getGrainPlayheads (h);
        for (int k = 0; k < nh; ++k) heads[(size_t) k].store (h[k]);
        headsShown.store (nh);
    }
    blocksDone.fetch_add (1);
}

//==============================================================================
void PhogAudioProcessor::setParam (const juce::String& id, float realValue)
{
    if (auto* p = apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (realValue));
        p->endChangeGesture();
    }
}

int PhogAudioProcessor::numFactoryPresets()                    { return (int) factory().size(); }
juce::String PhogAudioProcessor::factoryPresetName (int index) { return factory()[(size_t) juce::jlimit (0, numFactoryPresets() - 1, index)].name; }

void PhogAudioProcessor::applyFactoryPreset (int index)
{
    const auto& preset = factory()[(size_t) juce::jlimit (0, numFactoryPresets() - 1, index)];
    for (auto* p : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            float value = r->getDefaultValue();
            for (const auto& [id, real] : preset.values)
                if (r->getParameterID() == id)
                    value = r->convertTo0to1 (real);
            r->beginChangeGesture();
            r->setValueNotifyingHost (value);
            r->endChangeGesture();
        }
}

int PhogAudioProcessor::matchingFactoryPreset() const
{
    for (int i = 0; i < numFactoryPresets(); ++i)
    {
        const auto& preset = factory()[(size_t) i];
        bool same = true;
        for (auto* p : getParameters())
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
            {
                float expected = r->getDefaultValue();
                for (const auto& [id, real] : preset.values)
                    if (r->getParameterID() == id)
                        expected = r->convertTo0to1 (real);
                if (std::abs (r->getValue() - expected) > 1.0e-3f) { same = false; break; }
            }
        if (same)
            return i;
    }
    return -1;
}

void PhogAudioProcessor::spreadPoints()
{
    const int n = juce::jlimit (1, 8, juce::roundToInt (getParam (Id::grainPoints)));
    for (int k = 0; k < n; ++k)
        setParam (Id::pointPos (k), n == 1 ? 0.5f : 0.06f + 0.88f * (float) k / (float) (n - 1));
}

void PhogAudioProcessor::roll (Dice which, juce::Random& rng)
{
    auto uni = [&rng] (float lo, float hi) { return lo + rng.nextFloat() * (hi - lo); };
    auto logUni = [&rng] (float lo, float hi) { return lo * std::pow (hi / lo, rng.nextFloat()); };
    switch (which)
    {
        case Dice::pad:
            setParam (Id::engine, rng.nextFloat() < 0.7f ? 0.0f : 1.0f);
            setParam (Id::grainOn, rng.nextFloat() < 0.35f ? 1.0f : 0.0f);
            setParam (Id::position, rng.nextFloat());
            setParam (Id::unison, (float) (2 + rng.nextInt (6)));
            setParam (Id::detune, uni (4.0f, 28.0f));
            setParam (Id::width, uni (0.5f, 1.0f));
            setParam (Id::drift, uni (0.1f, 0.8f));
            setParam (Id::focus, uni (0.2f, 1.0f));
            setParam (Id::cutoff, logUni (700.0f, 9000.0f));
            setParam (Id::resonance, uni (0.0f, 0.5f));
            setParam (Id::tension, rng.nextFloat() < 0.6f ? 0.0f : uni (0.05f, 1.0f));
            setParam (Id::tone, uni (-0.6f, 0.5f));
            setParam (Id::evoDepth, uni (0.2f, 0.8f));
            setParam (Id::evoShape, (float) rng.nextInt (2));
            break;
        case Dice::spices:
            setParam (Id::spiceOn, 1.0f);
            setParam (Id::spiceType, (float) rng.nextInt (4));
            setParam (Id::spiceDensity, logUni (1.0f, 16.0f));
            setParam (Id::spiceSync, rng.nextFloat() < 0.65f ? 1.0f : 0.0f);
            setParam (Id::spiceBlur, uni (0.0f, 0.8f));
            setParam (Id::spiceRange, (float) (1 + rng.nextInt (4)));
            setParam (Id::spiceDecay, logUni (120.0f, 2000.0f));
            setParam (Id::spiceTone, uni (0.15f, 0.9f));
            setParam (Id::spiceSpread, uni (0.5f, 1.0f));
            setParam (Id::spiceSpace, uni (0.5f, 1.0f));
            break;
        case Dice::points:
        {
            static const float tunes[] = { 0, 0, 0, 12, -12, 7, 5, 3, 19, -5 };
            const int n = juce::jlimit (1, 8, juce::roundToInt (getParam (Id::grainPoints)));
            for (int k = 0; k < n; ++k)
            {
                setParam (Id::pointPos (k), rng.nextFloat());
                setParam (Id::pointTune (k), k == 0 ? 0.0f : tunes[rng.nextInt (10)]);
                setParam (Id::pointPan (k), n == 1 ? 0.0f : uni (-0.8f, 0.8f));
                setParam (Id::pointLevel (k), uni (0.5f, 1.0f));
            }
            break;
        }
        case Dice::space:
            setParam (Id::space, uni (0.3f, 0.85f));
            setParam (Id::size, uni (0.4f, 1.0f));
            setParam (Id::damp, uni (0.15f, 0.7f));
            setParam (Id::chorus, uni (0.0f, 0.6f));
            setParam (Id::tape, uni (0.0f, 0.6f));
            setParam (Id::airLevel, uni (-40.0f, -18.0f));
            setParam (Id::airColor, logUni (800.0f, 7000.0f));
            setParam (Id::airMotion, uni (0.2f, 1.0f));
            break;
    }
}

//==============================================================================
void PhogAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("samplePath", samplePath, nullptr);
    state.setProperty ("sampleName", sampleName, nullptr);
    if (const auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void PhogAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto tree = juce::ValueTree::fromXml (*xml);
    // v2 -> v3 : « GRAIN » (moteur 2) devient OSC 1 = OFF + OSC 3 GRAIN allumé
    if (! tree.getChildWithProperty ("id", Id::grainOn).isValid())
    {
        const auto engineNode = tree.getChildWithProperty ("id", Id::engine);
        if (engineNode.isValid() && (int) std::round ((double) engineNode.getProperty ("value")) == 2)
        {
            juce::ValueTree on ("PARAM");
            on.setProperty ("id", Id::grainOn, nullptr);
            on.setProperty ("value", 1.0, nullptr);
            tree.appendChild (on, nullptr);
        }
    }
    const auto path = tree.getProperty ("samplePath").toString();
    const auto name = tree.getProperty ("sampleName").toString();
    apvts.replaceState (tree);
    presets.restoreFromState();

    if (path.isEmpty())
        clearSample();
    else if (path != samplePath || sample == nullptr)
    {
        if (! loadSample (juce::File (path)))
        {
            clearSample();
            samplePath = path;              // gardé : on le retrouvera si le fichier revient
            sampleName = name;
            sampleMissing = true;
        }
    }
}

//==============================================================================
bool PhogAudioProcessor::loadSample (const juce::File& file, juce::String* error)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr)
    {
        if (error != nullptr) *error = file.existsAsFile() ? "Format not supported" : "File not found";
        return false;
    }
    const auto maxLen = (juce::int64) (reader->sampleRate * 60.0);     // 60 s au plus
    const int len = (int) juce::jlimit<juce::int64> (0, maxLen, reader->lengthInSamples);
    if (len < 64)
    {
        if (error != nullptr) *error = "Sample too short";
        return false;
    }
    juce::AudioBuffer<float> buf ((int) juce::jmin (2u, reader->numChannels), len);
    reader->read (&buf, 0, len, 0, true, buf.getNumChannels() > 1);

    auto data = std::make_shared<phog::Sample>();
    data->sampleRate = reader->sampleRate > 0 ? reader->sampleRate : 48000.0;
    const float peak = juce::jmax (1.0e-6f, buf.getMagnitude (0, len));
    const float g = 0.9f / peak;                                         // crête à -1 dBFS
    data->L.assign (buf.getReadPointer (0), buf.getReadPointer (0) + len);
    for (auto& x : data->L) x *= g;
    if (buf.getNumChannels() > 1)
    {
        data->R.assign (buf.getReadPointer (1), buf.getReadPointer (1) + len);
        for (auto& x : data->R) x *= g;
    }
    publishSample (data);
    samplePath = file.getFullPathName();
    sampleName = file.getFileNameWithoutExtension();
    sampleMissing = false;
    return true;
}

void PhogAudioProcessor::setSampleData (std::shared_ptr<phog::Sample> data, const juce::String& name)
{
    publishSample (std::move (data));
    samplePath = {};
    sampleName = name;
    sampleMissing = false;
}

void PhogAudioProcessor::clearSample()
{
    publishSample (nullptr);
    samplePath = {};
    sampleName = {};
    sampleMissing = false;
}

void PhogAudioProcessor::publishSample (std::shared_ptr<phog::Sample> data)
{
    if (sample != nullptr)
        retired.push_back ({ sample, blocksDone.load() + 8 });
    sample = std::move (data);
    engine.setSample (sample.get());
    computePeaks();
    ++sampleGeneration;
}

void PhogAudioProcessor::computePeaks()
{
    const phog::Sample& s = sample != nullptr ? *sample : phog::Sample::builtin();
    const int bins = 512, n = s.length();
    peaks.assign ((size_t) bins * 2, 0.0f);
    for (int b = 0; b < bins && n > 0; ++b)
    {
        const int from = (int) ((juce::int64) b * n / bins), to = juce::jmax (from + 1, (int) ((juce::int64) (b + 1) * n / bins));
        float lo = 0.0f, hi = 0.0f;
        for (int i = from; i < to && i < n; ++i)
        {
            const float v = s.R.size() == s.L.size() ? 0.5f * (s.L[(size_t) i] + s.R[(size_t) i]) : s.L[(size_t) i];
            lo = juce::jmin (lo, v); hi = juce::jmax (hi, v);
        }
        peaks[(size_t) b * 2] = lo;
        peaks[(size_t) b * 2 + 1] = hi;
    }
}

void PhogAudioProcessor::timerCallback()
{
    // libère les anciens samples quand le fil audio ne peut plus les lire
    const auto done = blocksDone.load();
    retired.erase (std::remove_if (retired.begin(), retired.end(), [done] (const Retired& r) { return done >= r.after; }), retired.end());
}

juce::AudioProcessorEditor* PhogAudioProcessor::createEditor()
{
    return new PhogAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PhogAudioProcessor();
}
