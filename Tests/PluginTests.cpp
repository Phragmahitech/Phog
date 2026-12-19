// Tests du plugin complet (processeur JUCE + interface), sans DAW.
// Usage : PhogPluginTests [dossier où écrire les captures de l'interface]

#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <juce_gui_basics/juce_gui_basics.h>

static int failures = 0, checks = 0;
static void check (bool condition, const juce::String& message)
{
    ++checks;
    if (! condition) { ++failures; std::cout << "  ECHEC : " << message << std::endl; }
}

using P = PhogAudioProcessor;
using Id = P::Id;

struct FakeHead final : juce::AudioPlayHead
{
    bool playing = true;
    double ppq = 0.0, bpm = 145.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i;
        i.setIsPlaying (playing);
        i.setBpm (bpm);
        i.setPpqPosition (ppq);
        return i;
    }
};

static std::unique_ptr<P> makePlugin (double fs = 48000.0, int block = 512)
{
    std::unique_ptr<P> p (dynamic_cast<P*> (createPluginFilter()));
    p->setRateAndBufferSizeDetails (fs, block);
    p->prepareToPlay (fs, block);
    return p;
}

static juce::AudioBuffer<float> render (P& p, FakeHead& head, int samples, juce::MidiBuffer midiAtStart = {}, int block = 512)
{
    p.setPlayHead (&head);
    juce::AudioBuffer<float> out (2, samples), io (2, block);
    for (int pos = 0; pos < samples; pos += block)
    {
        const int n = juce::jmin (block, samples - pos);
        io.setSize (2, n, false, false, true);
        io.clear();
        juce::MidiBuffer midi;
        if (pos == 0) midi = midiAtStart;
        p.processBlock (io, midi);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, io, c, 0, n);
        if (head.playing) head.ppq += n / (60.0 / head.bpm * 48000.0);
    }
    p.setPlayHead (nullptr);
    return out;
}

static juce::MidiBuffer chord (std::initializer_list<int> notes)
{
    juce::MidiBuffer m;
    for (int n : notes) m.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) 100), 0);
    return m;
}

static void testAudio()
{
    std::cout << "Audio" << std::endl;
    auto p = makePlugin();
    FakeHead head;
    auto out = render (*p, head, 48000 * 3, chord ({ 48, 55, 60 }));
    const float rms = out.getRMSLevel (0, 48000 * 2, 48000);
    std::cout << "  accord : RMS " << juce::Decibels::gainToDecibels (rms) << " dBFS" << std::endl;
    check (rms > 0.01f && out.getMagnitude (0, out.getNumSamples()) < 1.0f, "un accord sort du plugin");
    check (p->getEngine().getSpiceCount() > 0, "des épices tombent");

    // tous les presets d'usine : son, fini, sous 0 dBFS
    for (int i = 0; i < P::numFactoryPresets(); ++i)
    {
        auto q = makePlugin();
        q->applyFactoryPreset (i);
        check (q->matchingFactoryPreset() == i, "preset reconnu : " + P::factoryPresetName (i));
        FakeHead h;
        auto o = render (*q, h, 48000 * 4, chord ({ 45, 52, 57, 60 }));
        bool finite = true;
        for (int c = 0; c < 2; ++c) for (int s = 0; s < o.getNumSamples(); ++s) finite &= std::isfinite (o.getSample (c, s));
        const float r = o.getRMSLevel (0, 48000 * 3, 48000);
        std::cout << "  " << P::factoryPresetName (i) << " : RMS " << juce::Decibels::gainToDecibels (r) << " dBFS, crête " << o.getMagnitude (0, o.getNumSamples()) << std::endl;
        check (finite && r > 0.008f && o.getMagnitude (0, o.getNumSamples()) <= 1.0f, "preset audible et propre : " + P::factoryPresetName (i));
    }

    // dés : restent dans des réglages qui sonnent
    juce::Random rng (3);
    for (int k = 0; k < 20; ++k)
    {
        auto q = makePlugin();
        q->roll (P::Dice::pad, rng); q->roll (P::Dice::spices, rng); q->roll (P::Dice::space, rng);
        FakeHead h;
        auto o = render (*q, h, 48000 * 2, chord ({ 50, 57, 62 }));
        const float r = o.getRMSLevel (0, 48000, 48000);
        check (r > 0.004f && o.getMagnitude (0, o.getNumSamples()) <= 1.0f, "dés : son correct (" + juce::String (k) + ")");
    }

    // bus sidechain : désactivé par défaut, activable
    {
        auto q = makePlugin();
        check (q->getBusCount (true) == 1 && ! q->getBus (true, 0)->isEnabled(), "sidechain présent et éteint par défaut");
        auto layout = q->getBusesLayout();
        layout.inputBuses.getReference (0) = juce::AudioChannelSet::stereo();
        check (q->setBusesLayout (layout), "sidechain activable");
        q->prepareToPlay (48000.0, 512);
        q->setParam (Id::duckMode, 2.0f);
        q->setParam (Id::duckAmount, 0.9f);
        FakeHead h;
        q->setPlayHead (&h);
        juce::AudioBuffer<float> io (2, 512);
        float minDuck = 1.0f;
        for (int b = 0; b < 200; ++b)
        {
            io.clear();
            // un « kick » au début de chaque bloc pair
            if (b % 8 == 0) for (int s = 0; s < 512; ++s) { io.setSample (0, s, 0.8f); io.setSample (1, s, 0.8f); }
            juce::MidiBuffer m;
            if (b == 0) m = chord ({ 48 });
            q->processBlock (io, m);
            if (b > 40) minDuck = juce::jmin (minDuck, q->duckValue());
        }
        q->setPlayHead (nullptr);
        check (minDuck < 0.3f, "ducking par le sidechain du plugin");
    }
}

static void testState()
{
    std::cout << "État" << std::endl;
    auto a = makePlugin();
    a->setParam (Id::mode, 1.0f);
    a->setParam (Id::cutoff, 1234.0f);
    a->setParam (Id::spiceType, 2.0f);
    a->setParam (Id::evoBars, 5.0f);
    juce::MemoryBlock mb;
    a->getStateInformation (mb);
    auto b = makePlugin();
    b->setStateInformation (mb.getData(), (int) mb.getSize());
    check (std::abs (b->getParam (Id::cutoff) - 1234.0f) < 2.0f, "état : cutoff");
    check ((int) b->getParam (Id::mode) == 1 && (int) b->getParam (Id::spiceType) == 2 && (int) b->getParam (Id::evoBars) == 5, "état : choix");
    check (P::numFactoryPresets() >= 10, "presets d'usine");
    a->applyFactoryPreset (0);
    check (a->matchingFactoryPreset() == 0, "INIT = défauts");
}

static void testEditor (const juce::File& dir)
{
    std::cout << "Interface" << std::endl;
    auto p = makePlugin();
    p->applyFactoryPreset (1);
    FakeHead head;
    render (*p, head, 48000, chord ({ 45, 52, 57 }));
    std::unique_ptr<juce::AudioProcessorEditor> editor (p->createEditor());
    check (editor != nullptr, "éditeur");
    auto* ed = dynamic_cast<PhogAudioProcessorEditor*> (editor.get());
    check (ed->getWidth() == PhogFacade::width && ed->getHeight() == PhogFacade::height, "taille 100 %");

    auto& f = ed->getFacade();
    for (auto* id : { Id::position, Id::tension, Id::tone, Id::space, Id::evoDepth, Id::spiceDensity, Id::size, Id::duckAmount, Id::gain, Id::airLevel, Id::evoSeconds })
        check (f.findControl (id) != nullptr, juce::String ("contrôle ") + id);
    check (f.findControl ("dicePad") != nullptr && f.findControl ("diceSpices") != nullptr && f.findControl ("diceSpace") != nullptr, "dés");

    // un clic sur NOISE change le moteur
    if (auto* b = dynamic_cast<juce::Button*> (f.findControl (juce::String (Id::engine) + "_1"))) b->triggerClick();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    check (p->getParam (Id::engine) > 0.5f, "bouton NOISE");
    if (auto* c = f.findControl (Id::focus)) check (c->isEnabled(), "FOCUS actif en NOISE");
    if (auto* b = dynamic_cast<juce::Button*> (f.findControl (juce::String (Id::engine) + "_0"))) b->triggerClick();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);

    // l'écran avance
    for (int k = 0; k < 10; ++k) { render (*p, head, 4800); juce::MessageManager::getInstance()->runDispatchLoopUntil (40); }

    if (dir != juce::File())
    {
        dir.createDirectory();
        auto shoot = [&] (const juce::String& name)
        {
            const auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
            juce::FileOutputStream os (dir.getChildFile (name));
            os.setPosition (0); os.truncate();
            juce::PNGImageFormat().writeImageToStream (img, os);
        };
        shoot ("phog_100.png");
        ed->setUiScale (0.75f);
        shoot ("phog_75.png");
    }
    editor.reset();
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    testAudio();
    testState();
    testEditor (argc > 1 ? juce::File (juce::String (argv[1])) : juce::File());
    std::cout << checks << " vérifications, " << failures << " échec(s)" << std::endl;
    return failures == 0 ? 0 : 1;
}
