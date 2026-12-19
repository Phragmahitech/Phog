#pragma once

#include "PluginProcessor.h"
#include "PresetBar.h"

/** Look de la série Phragma (clair, traits fins). Police Chakra Petch embarquée. */
class PhogLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    PhogLookAndFeel();

    static juce::Colour ground()      { return juce::Colour (0xff1d2a31); }
    static juce::Colour panelTop()    { return juce::Colour (0xff344a53); }
    static juce::Colour panelBottom() { return juce::Colour (0xff2b3e46); }
    static juce::Colour edge()        { return juce::Colour (0xff557282); }
    static juce::Colour screen()      { return juce::Colour (0xff17262d); }
    static juce::Colour text()        { return juce::Colour (0xfff2f7fa); }
    static juce::Colour dim()         { return juce::Colour (0xffb3c6d0); }
    static juce::Colour accent()      { return juce::Colour (0xff3cd2f8); }
    static juce::Colour mauve()       { return juce::Colour (0xff9850e8); }
    static juce::Colour lilac()       { return juce::Colour (0xffc898f8); }

    static juce::Path chamfered (juce::Rectangle<float> r, float cut);
    static void drawPanel (juce::Graphics&, juce::Rectangle<float> r, const juce::String& title, const juce::Font& font);

    juce::Font font (float height, bool bold, float tracking = 0.0f) const;

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                           float rotaryStartAngle, float rotaryEndAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;

    juce::Font getPopupMenuFont() override                  { return font (12.0f, true, 0.06f); }
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                            bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& text,
                            const juce::String& shortcutKeyText, const juce::Drawable* icon, const juce::Colour* textColour) override;
    void getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int standardMenuItemHeight, int& w, int& h) override;

private:
    juce::Typeface::Ptr semiBoldFace, boldFace;
};

//==============================================================================
/** L'écran : brouillard (activité de la nappe), courbe de l'ÉVOLUTION, épices (points qui s'éteignent). */
class Nebula final : public juce::Component,
                     private juce::Timer
{
public:
    Nebula (PhogAudioProcessor&, PhogLookAndFeel&);
    ~Nebula() override;
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;

    PhogAudioProcessor& processor;
    PhogLookAndFeel& lf;
    std::array<float, 200> history {};
    int historyPos = 0;
    struct Particle { float x, y, life, size; };
    std::vector<Particle> particles;
    uint32_t lastCount = 0;
    float activity = 0.0f, duck = 1.0f, drift = 0.0f;
    juce::Random rng;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Nebula)
};

//==============================================================================
/**
    Sample du granulaire : forme d'onde, POSITION (trait bleu), tête de lecture (lilas), zone SPRAY.
      clic / glisser      règle la POSITION
      déposer un fichier  le charge (wav, aiff, flac, ogg, mp3)
*/
class GrainView final : public juce::Component,
                        public juce::FileDragAndDropTarget,
                        private juce::Timer
{
public:
    GrainView (PhogAudioProcessor&, PhogLookAndFeel&);
    ~GrainView() override;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override  { dropping = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override              { dropping = false; repaint(); }

    std::function<void (const juce::String&)> onError;
    /** Point en cours d'édition (0..7) et changement de sélection (clic sur un repère). */
    std::function<int()> getSelected;
    std::function<void (int)> onSelect;

private:
    void timerCallback() override;
    void setPosFromX (float x);
    int numPoints() const;
    float xOf (float pos) const;
    juce::Rectangle<float> plotArea() const;

    PhogAudioProcessor& processor;
    PhogLookAndFeel& lf;
    bool dropping = false, dragging = false;
    std::array<float, 8> shownHeads {};
    int shownCount = 0;
    int dragPoint = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GrainView)
};

//==============================================================================
class PhogFacade final : public juce::Component,
                         private juce::Timer
{
public:
    static constexpr int width = 1360, height = 970;

    explicit PhogFacade (PhogAudioProcessor&);
    ~PhogFacade() override;

    phragma::PresetBar& getPresetBar() noexcept         { return presetBar; }
    void paint (juce::Graphics&) override;
    juce::Component* findControl (const juce::String& componentId);

private:
    using APVTS = juce::AudioProcessorValueTreeState;

    struct ChoiceSwitch
    {
        juce::OwnedArray<juce::TextButton> buttons;
        std::unique_ptr<juce::ParameterAttachment> attachment;
    };
    struct ChoiceMenu
    {
        juce::TextButton button;
        std::unique_ptr<juce::ParameterAttachment> attachment;
    };

    juce::Slider& knob (const juce::String& id, juce::Rectangle<int> area, const juce::String& name, bool big = false, bool bipolar = false);
    juce::TextButton& toggle (const juce::String& id, const juce::String& text, juce::Rectangle<int> area);
    void choiceSwitch (ChoiceSwitch&, const juce::String& id, const juce::StringArray& texts, juce::Rectangle<int> area, int columns = 0);
    void choiceMenu (ChoiceMenu&, const juce::String& id, juce::Rectangle<int> area);
    juce::TextButton& dice (PhogAudioProcessor::Dice, juce::Rectangle<float> panel, const juce::String& componentId);
    void timerCallback() override;
    void updateEnablement();

    PhogAudioProcessor& audioProcessor;
    PhogLookAndFeel lookAndFeel;
    Nebula nebula;
    GrainView grainView;
    juce::TextButton loadButton { "LOAD" }, clearButton { "CLEAR" }, spreadButton { "SPREAD" };
    std::unique_ptr<juce::FileChooser> chooser;
    void chooseSample();

    // Points du granulaire : sélecteur 1..8 et réglages du point choisi
    juce::OwnedArray<juce::TextButton> pointButtons;
    std::array<juce::Slider*, 4> pointKnobs {};
    std::array<std::unique_ptr<APVTS::SliderAttachment>, 4> pointAttachments;
    int selectedPoint = 0;
    void selectPoint (int k);

    juce::OwnedArray<juce::Slider> sliders;
    juce::OwnedArray<juce::TextButton> buttons;
    ChoiceSwitch modeSwitch, engineSwitch, spiceTypeSwitch, evoShapeSwitch, duckSwitch;
    ChoiceMenu evoBarsMenu, duckRateMenu, delayTimeMenu;
    std::vector<std::unique_ptr<APVTS::SliderAttachment>> sliderAttachments;
    std::vector<std::unique_ptr<APVTS::ButtonAttachment>> buttonAttachments;

    // Panneaux (pour le dessin)
    juce::Rectangle<float> macroPanel, padPanel, grainPanel, airPanel, evoPanel, spicePanel, spacePanel, psyPanel, outPanel;
    juce::Rectangle<float> meter;
    float outLevel = -60.0f;

    phragma::PresetBar presetBar;   // déclarée en dernier, détruite en premier

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PhogFacade)
};

//==============================================================================
class PhogAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit PhogAudioProcessorEditor (PhogAudioProcessor&);
    ~PhogAudioProcessorEditor() override;

    void resized() override;

    PhogFacade& getFacade() noexcept                    { return facade; }
    float getUiScale() const                            { return (float) getWidth() / (float) PhogFacade::width; }
    void setUiScale (float scale);

private:
    PhogAudioProcessor& audioProcessor;
    PhogFacade facade;
    bool sized = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PhogAudioProcessorEditor)
};
