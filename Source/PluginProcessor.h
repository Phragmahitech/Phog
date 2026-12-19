#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "PresetLibrary.h"
#include "PhogEngine.h"

/** Phog : synthé d'atmos et de nappes (nappe + épices + air). */
class PhogAudioProcessor final : public juce::AudioProcessor,
                                 private juce::Timer
{
public:
    //==========================================================================
    // Identifiants des paramètres (ne pas renommer : les projets sauvegardés en dépendent)
    struct Id
    {
        static constexpr const char* mode = "mode";
        // NAPPE
        static constexpr const char* engine = "engine";
        static constexpr const char* position = "position";
        static constexpr const char* unison = "unison";
        static constexpr const char* detune = "detune";
        static constexpr const char* width = "width";
        static constexpr const char* drift = "drift";
        static constexpr const char* octave = "octave";
        static constexpr const char* focus = "focus";
        static constexpr const char* padLevel = "padLevel";
        static constexpr const char* cutoff = "cutoff";
        static constexpr const char* resonance = "resonance";
        static constexpr const char* attack = "attack";
        static constexpr const char* decay = "decay";
        static constexpr const char* sustain = "sustain";
        static constexpr const char* release = "release";
        // GRAIN
        static constexpr const char* grainPos = "grainPos";
        static constexpr const char* grainScan = "grainScan";
        static constexpr const char* grainSpray = "grainSpray";
        static constexpr const char* grainSize = "grainSize";
        static constexpr const char* grainDensity = "grainDensity";
        static constexpr const char* grainPitch = "grainPitch";
        static constexpr const char* grainReverse = "grainReverse";
        static constexpr const char* freeze = "freeze";
        static constexpr const char* grainOn = "grainOn";
        static constexpr const char* grainLevel = "grainLevel";
        static constexpr const char* grainPoints = "grainPoints";
        /** Point k (0..7) : POSITION (le point 1 garde l'id « grainPos »), LEVEL, PITCH, PAN. */
        static juce::String pointPos (int k)    { return k == 0 ? juce::String ("grainPos") : "grainPos" + juce::String (k + 1); }
        static juce::String pointLevel (int k)  { return "pointLevel" + juce::String (k + 1); }
        static juce::String pointTune (int k)   { return "pointTune" + juce::String (k + 1); }
        static juce::String pointPan (int k)    { return "pointPan" + juce::String (k + 1); }
        // Macros
        static constexpr const char* tension = "tension";
        static constexpr const char* tone = "tone";
        // ÉPICES
        static constexpr const char* spiceOn = "spiceOn";
        static constexpr const char* spiceType = "spiceType";
        static constexpr const char* spiceDensity = "spiceDensity";
        static constexpr const char* spiceSync = "spiceSync";
        static constexpr const char* spiceBlur = "spiceBlur";
        static constexpr const char* spiceRange = "spiceRange";
        static constexpr const char* spiceDecay = "spiceDecay";
        static constexpr const char* spiceTone = "spiceTone";
        static constexpr const char* spiceSpread = "spiceSpread";
        static constexpr const char* spiceLevel = "spiceLevel";
        static constexpr const char* spiceSpace = "spiceSpace";
        static constexpr const char* spiceRatio = "spiceRatio";
        static constexpr const char* spiceFm = "spiceFm";
        static constexpr const char* spiceFmDecay = "spiceFmDecay";
        static constexpr const char* spiceSweep = "spiceSweep";
        static constexpr const char* spiceSweepTime = "spiceSweepTime";
        static constexpr const char* spiceVariety = "spiceVariety";
        static constexpr const char* spiceCrush = "spiceCrush";
        static constexpr const char* spiceDelay = "spiceDelay";
        static constexpr const char* spiceDelayTime = "spiceDelayTime";
        static constexpr const char* spiceDelayFb = "spiceDelayFb";
        // AIR
        static constexpr const char* airLevel = "airLevel";
        static constexpr const char* airColor = "airColor";
        static constexpr const char* airMotion = "airMotion";
        // ÉVOLUTION
        static constexpr const char* evoSync = "evoSync";
        static constexpr const char* evoBars = "evoBars";
        static constexpr const char* evoSeconds = "evoSeconds";
        static constexpr const char* evoShape = "evoShape";
        static constexpr const char* evoDepth = "evoDepth";
        // ESPACE
        static constexpr const char* space = "space";
        static constexpr const char* size = "size";
        static constexpr const char* damp = "damp";
        static constexpr const char* chorus = "chorus";
        static constexpr const char* tape = "tape";
        // PSY
        static constexpr const char* duckMode = "duckMode";
        static constexpr const char* duckRate = "duckRate";
        static constexpr const char* duckAmount = "duckAmount";
        static constexpr const char* duckRelease = "duckRelease";
        static constexpr const char* lowCut = "lowCut";
        static constexpr const char* lowCutHz = "lowCutHz";
        static constexpr const char* gain = "gain";
    };

    static const juce::StringArray& evoBarChoices();   // "1 BAR" ... "64 BARS"
    static float evoBarsFor (int index);
    static const juce::StringArray& delayChoices();    // "1/16" ... "1/2"
    static float delayBeatsFor (int index);

    //==========================================================================
    PhogAudioProcessor();
    ~PhogAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                         { return true; }

    const juce::String getName() const override             { return "Phog"; }
    bool acceptsMidi() const override                       { return true; }
    bool producesMidi() const override                      { return false; }
    bool isMidiEffect() const override                      { return false; }
    double getTailLengthSeconds() const override            { return 20.0; }

    int getNumPrograms() override                           { return 1; }
    int getCurrentProgram() override                        { return 0; }
    void setCurrentProgram (int) override                   {}
    const juce::String getProgramName (int) override        { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    PresetLibrary presets;

    //==========================================================================
    /** Dés : NAPPE, ÉPICES, ESPACE (avec des limites raisonnables). */
    enum class Dice { pad, spices, space, points };
    void roll (Dice which, juce::Random& rng);
    void roll (Dice which)                                  { juce::Random rng; roll (which, rng); }

    // Presets d'usine
    static int numFactoryPresets();
    static juce::String factoryPresetName (int index);
    void applyFactoryPreset (int index);
    int matchingFactoryPreset() const;

    //==========================================================================
    // Sample du granulaire (fil de l'interface)
    bool loadSample (const juce::File& file, juce::String* error = nullptr);
    void clearSample();
    /** Pour les tests : installe un sample déjà en mémoire. */
    void setSampleData (std::shared_ptr<phog::Sample> data, const juce::String& name);
    juce::String getSampleName() const                      { return sampleName; }
    juce::String getSamplePath() const                      { return samplePath; }
    bool isSampleMissing() const noexcept                   { return sampleMissing; }
    bool hasSample() const noexcept                         { return sample != nullptr; }
    /** min / max par bloc (mono), pour l'affichage ; texture intégrée si aucun sample. */
    const std::vector<float>& getPeaks() const noexcept     { return peaks; }
    int getSampleGeneration() const noexcept                { return sampleGeneration; }
    float grainPlayhead() const noexcept                    { return grainShown.load(); }
    /** Têtes de lecture des points de la voix la plus récente ; renvoie leur nombre (0 : rien ne joue). */
    int grainPlayheads (float* out) const noexcept
    {
        const int n = headsShown.load();
        for (int k = 0; k < n; ++k) out[k] = heads[(size_t) k].load();
        return n;
    }
    /** Répartit les points actifs régulièrement sur le sample. */
    void spreadPoints();
    juce::AudioFormatManager& getFormats() noexcept         { return formats; }

    void setParam (const juce::String& id, float realValue);
    float getParam (const juce::String& id) const           { return apvts.getRawParameterValue (id)->load(); }

    // Affichage
    const phog::Engine& getEngine() const noexcept          { return engine; }
    float takeOutputPeak() noexcept                         { return outputPeak.exchange (0.0f); }
    struct SpiceDot { float pan, height; uint32_t count; };
    SpiceDot lastSpice() const noexcept                     { return { spicePan.load(), spiceHeight.load(), spiceCount.load() }; }
    float evolutionValue() const noexcept                   { return evoShown.load(); }
    float activityValue() const noexcept                    { return activityShown.load(); }
    float duckValue() const noexcept                        { return duckShown.load(); }

    phog::Engine& engineForTests() noexcept                 { return engine; }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    phog::Params readParameters() const;
    void timerCallback() override;
    void publishSample (std::shared_ptr<phog::Sample> data);
    void computePeaks();

    juce::AudioFormatManager formats;
    std::shared_ptr<phog::Sample> sample;
    struct Retired { std::shared_ptr<phog::Sample> data; juce::uint64 after; };
    std::vector<Retired> retired;
    std::atomic<juce::uint64> blocksDone { 0 };
    juce::String sampleName, samplePath;
    bool sampleMissing = false;
    std::vector<float> peaks;
    int sampleGeneration = 0;
    std::atomic<float> grainShown { -1.0f };
    std::array<std::atomic<float>, 8> heads {};
    std::atomic<int> headsShown { 0 };
    bool isPrepared = false;

    phog::Engine engine;
    std::vector<phog::MidiEvent> midiEvents;
    juce::AudioBuffer<float> scratch;
    std::vector<float> scL, scR;

    std::atomic<float> outputPeak { 0.0f }, spicePan { 0.0f }, spiceHeight { 0.5f }, evoShown { 0.0f }, activityShown { 0.0f }, duckShown { 1.0f };
    std::atomic<uint32_t> spiceCount { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PhogAudioProcessor)
};
