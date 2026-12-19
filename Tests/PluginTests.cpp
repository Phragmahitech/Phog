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

static juce::File writeTestWav (const juce::File& f, double rate, int channels, double hz, double seconds)
{
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
    auto writer = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (channels).withBitsPerSample (24));
    juce::AudioBuffer<float> b (channels, (int) (rate * seconds));
    for (int c = 0; c < channels; ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            b.setSample (c, i, 0.3f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * hz * i / rate));
    writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    writer.reset();
    return f;
}

static void testSample()
{
    std::cout << "Sample" << std::endl;
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("phog_tests");
    dir.createDirectory();
    const auto wavFile = writeTestWav (dir.getChildFile ("sine440.wav"), 44100.0, 2, 440.0, 2.0);

    auto p = makePlugin();
    check (! p->hasSample(), "pas de sample au départ (texture intégrée)");
    juce::String err;
    check (p->loadSample (wavFile, &err), "chargement d'un wav : " + err);
    check (p->hasSample() && p->getSampleName() == "sine440", "nom du sample");
    check (! p->loadSample (dir.getChildFile ("nope.wav"), &err) && err.isNotEmpty(), "fichier absent : erreur");
    check (p->hasSample(), "un échec ne retire pas le sample en place");

    p->setParam (Id::engine, 2.0f);       // OSC 1 OFF
    p->setParam (Id::grainOn, 1.0f);      // OSC 3 GRAIN
    p->setParam (Id::detune, 0.0f);
    p->setParam (Id::lowCut, 0.0f);
    p->setParam (Id::spiceOn, 0.0f);
    FakeHead head;
    auto out = render (*p, head, 48000 * 3, chord ({ 60 }));
    check (out.getRMSLevel (0, 48000, 48000) > 0.01f, "GRAIN joue le sample chargé");

    // l'état garde le chemin ; un autre plugin le recharge
    juce::MemoryBlock mb;
    p->getStateInformation (mb);
    auto q = makePlugin();
    q->setStateInformation (mb.getData(), (int) mb.getSize());
    check (q->hasSample() && q->getSamplePath() == wavFile.getFullPathName(), "état : sample rechargé");

    // fichier disparu : MISSING, et le chemin reste
    const auto moved = dir.getChildFile ("moved.wav");
    wavFile.moveFileTo (moved);
    auto m = makePlugin();
    m->setStateInformation (mb.getData(), (int) mb.getSize());
    check (! m->hasSample() && m->isSampleMissing() && m->getSamplePath() == wavFile.getFullPathName(), "état : sample manquant signalé");
    juce::MemoryBlock mb2;
    m->getStateInformation (mb2);
    moved.moveFileTo (wavFile);

    // effacer : retour à la texture, et des remplacements rapides restent sûrs
    q->clearSample();
    check (! q->hasSample(), "CLEAR");
    for (int k = 0; k < 20; ++k)
    {
        q->loadSample (wavFile);
        render (*q, head, 2048, chord ({ 48 + k }));
    }
    dir.deleteRecursively();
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
    check (P::numFactoryPresets() >= 20, "presets d'usine");

    // un état v2 en « GRAIN » (moteur 2, sans grainOn) devient OSC 1 OFF + OSC 3 allumé
    {
        auto v2 = makePlugin();
        v2->setParam (Id::engine, 2.0f);
        auto tree = v2->apvts.copyState();
        tree.removeChild (tree.getChildWithProperty ("id", Id::grainOn), nullptr);
        juce::MemoryBlock old;
        if (auto xml = tree.createXml()) v2->copyXmlToBinary (*xml, old);
        auto v3 = makePlugin();
        v3->setStateInformation (old.getData(), (int) old.getSize());
        check (v3->getParam (Id::grainOn) > 0.5f && juce::roundToInt (v3->getParam (Id::engine)) == 2, "état v2 GRAIN converti");
        auto plain = makePlugin();
        juce::MemoryBlock cur; plain->getStateInformation (cur);
        auto back = makePlugin(); back->setStateInformation (cur.getData(), (int) cur.getSize());
        check (back->getParam (Id::grainOn) < 0.5f, "état v3 : GRAIN reste éteint par défaut");
    }
    // dés des points : positions et hauteurs bougent, dans les bornes
    {
        auto d = makePlugin();
        d->setParam (Id::grainPoints, 6.0f);
        juce::Random rng (5);
        d->roll (P::Dice::points, rng);
        bool inRange = true, moved = false;
        for (int k = 0; k < 6; ++k) { const float pos = d->getParam (Id::pointPos (k)); inRange &= pos >= 0 && pos <= 1; moved |= std::abs (d->getParam (Id::pointTune (k))) > 0.5f; }
        check (inRange && moved, "dés des points");
    }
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
    check (std::abs (ed->getWidth() - juce::roundToInt (PhogFacade::width * 0.8)) <= 1, "taille par défaut 80 %");
    ed->setUiScale (1.0f);

    auto& f = ed->getFacade();
    for (auto* id : { Id::position, Id::tension, Id::tone, Id::space, Id::evoDepth, Id::spiceDensity, Id::size, Id::duckAmount, Id::gain, Id::airLevel, Id::evoSeconds,
                      Id::grainScan, Id::grainSize, Id::freeze, Id::grainOn, Id::grainLevel, Id::grainPoints, "pointPos", "pointLevel", "pointTune", "pointPan",
                      "point_1", "point_8", "spreadPoints", "dicePoints", Id::spiceRatio, Id::spiceFm, Id::spiceSweep, Id::spiceVariety, Id::spiceDelay, Id::spiceDelayTime, Id::spiceCrush })
        check (f.findControl (id) != nullptr, juce::String ("contrôle ") + id);
    check (f.findControl ("grainView") != nullptr && f.findControl ("loadSample") != nullptr, "panneau GRAIN");
    check (f.findControl ("dicePad") != nullptr && f.findControl ("diceSpices") != nullptr && f.findControl ("diceSpace") != nullptr, "dés");

    // points : sélection du point 3 -> le potard POSITION pilote grainPos3
    p->setParam (Id::grainOn, 1.0f);
    p->setParam (Id::grainPoints, 4.0f);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
    if (auto* b = dynamic_cast<juce::Button*> (f.findControl ("point_3"))) { check (b->isEnabled(), "point 3 actif avec 4 points"); b->triggerClick(); }
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    if (auto* sl = dynamic_cast<juce::Slider*> (f.findControl ("pointPos"))) sl->setValue (0.77, juce::sendNotificationSync);
    check (std::abs (p->getParam (Id::pointPos (2)) - 0.77f) < 0.01f, "le potard POSITION règle le point choisi");
    if (auto* b = dynamic_cast<juce::Button*> (f.findControl ("point_6"))) check (! b->isEnabled(), "point 6 grisé avec 4 points");
    if (auto* b = dynamic_cast<juce::Button*> (f.findControl ("spreadPoints"))) b->triggerClick();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    check (p->getParam (Id::pointPos (0)) < p->getParam (Id::pointPos (1)) && p->getParam (Id::pointPos (2)) < p->getParam (Id::pointPos (3))
           && std::abs (p->getParam (Id::pointPos (3)) - 0.94f) < 0.01f, "SPREAD répartit les points");
    p->setParam (Id::grainPoints, 2.0f);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
    if (auto* sl = dynamic_cast<juce::Slider*> (f.findControl ("pointPos"))) { sl->setValue (0.33, juce::sendNotificationSync); }
    check (std::abs (p->getParam (Id::pointPos (1)) - 0.33f) < 0.01f, "moins de points : la sélection se replie sur le dernier");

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
        p->applyFactoryPreset (15);   // GRAIN CHORD (WAVE + 4 points)
        for (int k = 0; k < 10; ++k) { render (*p, head, 4800, k == 0 ? chord ({ 45, 52, 57 }) : juce::MidiBuffer()); juce::MessageManager::getInstance()->runDispatchLoopUntil (40); }
        shoot ("phog_grain.png");
        ed->setUiScale (0.75f);
        shoot ("phog_75.png");
    }
    editor.reset();

    // ouvrir / fermer l'éditeur plusieurs fois (comme pluginval), avec des points sélectionnés
    for (int k = 0; k < 6; ++k)
    {
        std::unique_ptr<juce::AudioProcessorEditor> e2 (p->createEditor());
        if (auto* pe = dynamic_cast<PhogAudioProcessorEditor*> (e2.get()))
            if (auto* b = dynamic_cast<juce::Button*> (pe->getFacade().findControl ("point_" + juce::String (1 + k % 2)))) b->triggerClick();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (30);
        e2.reset();
    }
    check (true, "éditeur ouvert et fermé 6 fois");
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    testAudio();
    testSample();
    testState();
    testEditor (argc > 1 ? juce::File (juce::String (argv[1])) : juce::File());
    std::cout << checks << " vérifications, " << failures << " échec(s)" << std::endl;
    return failures == 0 ? 0 : 1;
}
