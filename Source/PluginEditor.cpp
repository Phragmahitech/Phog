#include "PluginEditor.h"
#include "BinaryData.h"

using P = PhogAudioProcessor;
using L = PhogLookAndFeel;

//==============================================================================
// Look
PhogLookAndFeel::PhogLookAndFeel()
{
    semiBoldFace = juce::Typeface::createSystemTypefaceFor (BinaryData::ChakraPetchSemiBold_ttf, (size_t) BinaryData::ChakraPetchSemiBold_ttfSize);
    boldFace = juce::Typeface::createSystemTypefaceFor (BinaryData::ChakraPetchBold_ttf, (size_t) BinaryData::ChakraPetchBold_ttfSize);

    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff24363e));
    setColour (juce::PopupMenu::textColourId, text());
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accent());
}

juce::Font PhogLookAndFeel::font (float height, bool bold, float tracking) const
{
    const juce::Font base (juce::FontOptions (bold ? boldFace : semiBoldFace).withPointHeight (height));
    return tracking > 0.0f ? base.withExtraKerningFactor (tracking) : base;
}

juce::Path PhogLookAndFeel::chamfered (juce::Rectangle<float> r, float cut)
{
    cut = juce::jmin (cut, r.getWidth() * 0.5f, r.getHeight() * 0.5f);
    juce::Path p;
    p.startNewSubPath (r.getX() + cut, r.getY());
    p.lineTo (r.getRight() - cut, r.getY());
    p.lineTo (r.getRight(), r.getY() + cut);
    p.lineTo (r.getRight(), r.getBottom() - cut);
    p.lineTo (r.getRight() - cut, r.getBottom());
    p.lineTo (r.getX() + cut, r.getBottom());
    p.lineTo (r.getX(), r.getBottom() - cut);
    p.lineTo (r.getX(), r.getY() + cut);
    p.closeSubPath();
    return p;
}

void PhogLookAndFeel::drawPanel (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title, const juce::Font& f)
{
    const auto shape = chamfered (r, 8.0f);
    juce::DropShadow (juce::Colours::black.withAlpha (0.28f), 14, { 0, 4 }).drawForPath (g, shape);
    g.setGradientFill (juce::ColourGradient (panelTop(), 0.0f, r.getY(), panelBottom(), 0.0f, r.getBottom(), false));
    g.fillPath (shape);
    g.setColour (edge().withAlpha (0.8f));
    g.strokePath (shape, juce::PathStrokeType (0.6f));
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 8.0f, r.getRight() - 8.0f);

    if (title.isNotEmpty())
    {
        g.setFont (f);
        g.setColour (lilac());
        g.drawText (title, r.withHeight (22.0f).translated (12.0f, 4.0f).withWidth (r.getWidth() - 24.0f), juce::Justification::centredLeft, false);
    }
}

void PhogLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                          float start, float end, juce::Slider& s)
{
    const bool big = (bool) s.getProperties().getWithDefault ("big", false);
    const bool bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);
    const auto colour = s.getProperties().contains ("colour") ? juce::Colour ((juce::uint32) (juce::int64) s.getProperties()["colour"]) : accent();
    const bool enabled = s.isEnabled();

    auto area = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);

    // Nom en haut, valeur en bas
    const float nameH = big ? 18.0f : 13.0f, valueH = big ? 20.0f : 14.0f;
    auto nameArea = area.removeFromTop (nameH);
    auto valueArea = area.removeFromBottom (valueH);

    g.setColour (enabled ? dim() : dim().withAlpha (0.4f));
    g.setFont (font (big ? 12.0f : 9.5f, true, 0.18f));
    g.drawText (s.getName(), nameArea, juce::Justification::centred, false);

    g.setColour (enabled ? text() : text().withAlpha (0.35f));
    g.setFont (font (big ? 15.0f : 10.5f, true, 0.04f));
    g.drawText (s.getTextFromValue (s.getValue()), valueArea, juce::Justification::centred, false);

    const float radius = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - (big ? 6.0f : 3.0f);
    const auto c = area.getCentre();
    const float arcR = radius, bodyR = radius - (big ? 10.0f : 5.5f);
    const float thick = big ? 2.6f : 1.6f;   // traits fins

    // Piste
    juce::Path track;
    track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, start, end, true);
    g.setColour (juce::Colour (0xff1a2930));
    g.strokePath (track, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Valeur (dégradé orange -> mauve ; depuis le centre pour les réglages bipolaires)
    const float angle = start + pos * (end - start);
    const float from = bipolar ? start + 0.5f * (end - start) : start;
    if (std::abs (angle - from) > 0.001f)
    {
        juce::Path value;
        value.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
        juce::ColourGradient grad (colour, c.x - arcR, c.y + arcR, mauve(), c.x + arcR, c.y - arcR, false);
        if (colour != accent())
            grad = juce::ColourGradient (colour, c.x - arcR, c.y, colour.brighter (0.25f), c.x + arcR, c.y, false);
        g.setGradientFill (grad);
        g.setOpacity (enabled ? 1.0f : 0.35f);
        g.strokePath (value, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setOpacity (1.0f);
    }

    // Corps : anneau cuivre, centre turquoise sombre
    juce::DropShadow (juce::Colours::black.withAlpha (0.35f), big ? 14 : 7, { 0, big ? 4 : 2 })
        .drawForPath (g, [&] { juce::Path p; p.addEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (c)); return p; }());
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4f6873), c.x, c.y - bodyR, juce::Colour (0xff2a3c44), c.x, c.y + bodyR, false));
    g.fillEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (c));
    g.setColour (lilac().withAlpha (enabled ? 0.85f : 0.35f));
    g.drawEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (c), big ? 0.9f : 0.6f);

    // Index
    const auto tip = c.getPointOnCircumference (bodyR - (big ? 6.0f : 3.0f), angle);
    const auto base = c.getPointOnCircumference (bodyR * (big ? 0.35f : 0.25f), angle);
    g.setColour (enabled ? text() : text().withAlpha (0.35f));
    g.drawLine ({ base, tip }, big ? 1.6f : 1.1f);
}

void PhogLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    const auto area = b.getLocalBounds().toFloat().reduced (0.5f);
    const auto shape = chamfered (area, juce::jmin (5.0f, area.getHeight() * 0.25f));
    const bool on = b.getToggleState();
    const auto tint = b.getProperties().contains ("colour") ? juce::Colour ((juce::uint32) (juce::int64) b.getProperties()["colour"]) : accent();

    if (on)
    {
        juce::ColourGradient grad (tint, area.getX(), area.getY(), tint == accent() ? mauve() : tint.darker (0.3f), area.getRight(), area.getBottom(), false);
        g.setGradientFill (grad);
        g.fillPath (shape);
        g.setColour (juce::Colours::white.withAlpha (over ? 0.35f : 0.18f));
        g.strokePath (shape, juce::PathStrokeType (0.6f));
    }
    else
    {
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a5059), 0.0f, area.getY(), juce::Colour (0xff2e424a), 0.0f, area.getBottom(), false));
        g.fillPath (shape);
        g.setColour (over ? tint.withAlpha (0.9f) : edge());
        g.strokePath (shape, juce::PathStrokeType (0.6f));
    }

    if (down)
    {
        g.setColour (juce::Colours::black.withAlpha (0.2f));
        g.fillPath (shape);
    }
}

void PhogLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const bool on = b.getToggleState();
    auto colour = on ? juce::Colour (0xff0b1216) : text();
    if (! b.isEnabled())
        colour = colour.withAlpha (0.3f);
    g.setColour (colour);
    g.setFont (font (juce::jlimit (8.5f, 11.0f, (float) b.getHeight() * 0.42f), true, 0.14f));
    g.drawText (b.getButtonText(), b.getLocalBounds().reduced (2, 0), juce::Justification::centred, true);
}

void PhogLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (juce::Colour (0xff24363e));
    g.setColour (edge());
    g.drawRect (juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h), 0.6f);
}

void PhogLookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                                           bool isHighlighted, bool isTicked, bool, const juce::String& itemText,
                                           const juce::String&, const juce::Drawable*, const juce::Colour*)
{
    if (isSeparator)
    {
        g.setColour (edge());
        g.fillRect (area.reduced (10, 0).withHeight (1).withY (area.getCentreY()));
        return;
    }

    auto r = area.reduced (3, 1);
    if (isHighlighted && isActive)
    {
        g.setGradientFill (juce::ColourGradient (accent(), (float) r.getX(), 0.0f, mauve(), (float) r.getRight(), 0.0f, false));
        g.fillRect (r);
    }
    if (isTicked)
    {
        g.setColour (isHighlighted ? juce::Colours::white : accent());
        g.fillRect (juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ (float) r.getX() + 12.0f, (float) r.getCentreY() }));
    }
    g.setColour (! isActive ? dim().withAlpha (0.6f) : isHighlighted ? juce::Colours::white : text());
    g.setFont (getPopupMenuFont());
    g.drawText (itemText, r.withTrimmedLeft (24).withTrimmedRight (10), juce::Justification::centredLeft, true);
}

void PhogLookAndFeel::getIdealPopupMenuItemSize (const juce::String& itemText, bool isSeparator, int, int& w, int& h)
{
    if (isSeparator) { w = 60; h = 9; return; }
    h = 24;
    w = juce::jmax (150, (int) std::ceil (juce::GlyphArrangement::getStringWidth (getPopupMenuFont(), itemText)) + 44);
}


//==============================================================================
// Écran
Nebula::Nebula (PhogAudioProcessor& p, PhogLookAndFeel& l) : processor (p), lf (l)
{
    setInterceptsMouseClicks (false, false);
    lastCount = processor.lastSpice().count;
    startTimerHz (30);
}

Nebula::~Nebula() { stopTimer(); }

void Nebula::timerCallback()
{
    history[(size_t) historyPos] = processor.evolutionValue();
    historyPos = (historyPos + 1) % (int) history.size();

    const auto dot = processor.lastSpice();
    if (dot.count != lastCount)
    {
        const int added = (int) juce::jmin<uint32_t> (6, dot.count - lastCount);
        for (int i = 0; i < added; ++i)
            particles.push_back ({ (dot.pan + 1.0f) * 0.5f + (i > 0 ? (rng.nextFloat() - 0.5f) * 0.2f : 0.0f),
                                   juce::jlimit (0.0f, 1.0f, dot.height + (rng.nextFloat() - 0.5f) * 0.12f),
                                   1.0f, 2.0f + rng.nextFloat() * 2.5f });
        lastCount = dot.count;
        if (particles.size() > 80) particles.erase (particles.begin(), particles.begin() + (long) (particles.size() - 80));
    }
    for (auto& pt : particles) pt.life -= 0.022f;
    particles.erase (std::remove_if (particles.begin(), particles.end(), [] (const Particle& pt) { return pt.life <= 0.0f; }), particles.end());

    activity += (processor.activityValue() - activity) * 0.12f;
    duck += (processor.duckValue() - duck) * 0.5f;
    drift += 0.004f + 0.01f * activity;
    repaint();
}

void Nebula::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    const auto shape = L::chamfered (r, 8.0f);
    g.saveState();
    g.reduceClipRegion (shape);

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1b2d35), 0.0f, r.getY(), L::screen(), 0.0f, r.getBottom(), false));
    g.fillPath (shape);

    // grille fine
    g.setColour (L::edge().withAlpha (0.14f));
    for (int i = 1; i < 12; ++i) g.drawVerticalLine ((int) (r.getX() + r.getWidth() * (float) i / 12.0f), r.getY(), r.getBottom());
    for (int i = 1; i < 5; ++i)  g.drawHorizontalLine ((int) (r.getY() + r.getHeight() * (float) i / 5.0f), r.getX(), r.getRight());

    // brouillard : trois nappes de lumière qui dérivent
    const float evo = history[(size_t) ((historyPos + (int) history.size() - 1) % (int) history.size())];
    const juce::Colour fogColours[] = { L::accent(), L::mauve(), L::lilac() };
    for (int i = 0; i < 3; ++i)
    {
        const float t = drift * (0.6f + 0.25f * (float) i) + (float) i * 2.1f;
        const float cx = r.getX() + r.getWidth() * (0.5f + 0.32f * std::sin (t) + 0.08f * evo);
        const float cy = r.getY() + r.getHeight() * (0.55f + 0.18f * std::cos (t * 0.7f));
        const float rad = r.getHeight() * (0.55f + 0.25f * activity);
        const float a = 0.05f + 0.33f * activity;
        juce::ColourGradient fog (fogColours[i].withAlpha (a), cx, cy, fogColours[i].withAlpha (0.0f), cx + rad, cy, true);
        g.setGradientFill (fog);
        g.fillEllipse (cx - rad, cy - rad * 0.6f, rad * 2.0f, rad * 1.2f);
    }

    // ÉVOLUTION
    {
        juce::Path p;
        const int n = (int) history.size();
        for (int i = 0; i < n; ++i)
        {
            const float v = history[(size_t) ((historyPos + i) % n)];
            const float x = r.getX() + 14.0f + (r.getWidth() - 28.0f) * (float) i / (float) (n - 1);
            const float y = r.getCentreY() + 10.0f - v * r.getHeight() * 0.3f;
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (L::accent().withAlpha (0.25f));
        g.strokePath (p, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (L::accent().withAlpha (0.95f));
        g.strokePath (p, juce::PathStrokeType (1.1f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // épices
    for (const auto& pt : particles)
    {
        const float x = r.getX() + 18.0f + (r.getWidth() - 36.0f) * pt.x;
        const float y = r.getY() + 34.0f + (r.getHeight() - 64.0f) * (1.0f - pt.y);
        const float rad = pt.size * (1.0f + (1.0f - pt.life) * 2.2f);
        g.setColour (L::lilac().withAlpha (pt.life * 0.25f));
        g.fillEllipse (x - rad * 2.2f, y - rad * 2.2f, rad * 4.4f, rad * 4.4f);
        g.setColour (juce::Colours::white.withAlpha (pt.life * 0.9f));
        g.fillEllipse (x - rad * 0.5f, y - rad * 0.5f, rad, rad);
    }

    // ducking : une ligne en bas
    g.setColour (L::edge().withAlpha (0.5f));
    const float barY = r.getBottom() - 12.0f;
    g.fillRect (r.getX() + 14.0f, barY, r.getWidth() - 28.0f, 1.0f);
    g.setColour (L::mauve().withAlpha (0.9f));
    g.fillRect (r.getX() + 14.0f, barY - 1.0f, (r.getWidth() - 28.0f) * juce::jlimit (0.0f, 1.0f, duck), 3.0f);

    // légendes
    using Id = PhogAudioProcessor::Id;
    static const char* modes[] = { "TUNED", "DRONE", "UNTUNED" };
    const int mode = juce::jlimit (0, 2, (int) std::round (processor.getParam (Id::mode)));
    const int engine = juce::roundToInt (processor.getParam (Id::engine));
    auto* posParam = processor.apvts.getParameter (Id::position);
    juce::String engineText = engine == 1 ? juce::String ("NOISE") : engine == 2 ? juce::String() : "WAVE " + posParam->getCurrentValueAsText();
    if (processor.getParam (Id::grainOn) > 0.5f)
    {
        const int pts = juce::roundToInt (processor.getParam (Id::grainPoints));
        engineText += juce::String (engineText.isEmpty() ? "" : " + ") + "GRAIN " + (processor.hasSample() ? processor.getSampleName().toUpperCase() : juce::String ("TEXTURE"))
                    + " x" + juce::String (pts);
    }
    if (engineText.isEmpty()) engineText = "PAD OFF";
    juce::String info = juce::String (modes[mode]) + "  /  " + engineText;
    g.setFont (lf.font (10.5f, true, 0.16f));
    g.setColour (L::text().withAlpha (0.85f));
    g.drawText (info, r.reduced (14.0f, 10.0f).withHeight (14.0f), juce::Justification::centredLeft, false);
    g.setColour (L::dim().withAlpha (0.8f));
    g.drawText ("VOICES " + juce::String (processor.getEngine().getActiveVoices()), r.reduced (14.0f, 10.0f).withHeight (14.0f), juce::Justification::centredRight, false);
    g.setFont (lf.font (9.0f, true, 0.2f));
    g.setColour (L::accent().withAlpha (0.8f));
    g.drawText ("EVOLUTION", r.reduced (14.0f, 0.0f).withY (barY - 18.0f).withHeight (12.0f), juce::Justification::centredLeft, false);
    g.setColour (L::mauve().withAlpha (0.9f));
    g.drawText ("DUCK", r.reduced (14.0f, 0.0f).withY (barY - 18.0f).withHeight (12.0f), juce::Justification::centredRight, false);

    g.restoreState();
    g.setColour (L::edge().withAlpha (0.8f));
    g.strokePath (shape, juce::PathStrokeType (0.6f));
}

//==============================================================================
// Sample du granulaire
GrainView::GrainView (PhogAudioProcessor& p, PhogLookAndFeel& l) : processor (p), lf (l)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    startTimerHz (30);
}

GrainView::~GrainView() { stopTimer(); }

void GrainView::timerCallback()
{
    shownCount = processor.grainPlayheads (shownHeads.data());
    repaint();
}

int GrainView::numPoints() const
{
    return juce::jlimit (1, 8, juce::roundToInt (processor.getParam (PhogAudioProcessor::Id::grainPoints)));
}

juce::Rectangle<float> GrainView::plotArea() const
{
    return getLocalBounds().toFloat().reduced (4.0f, 16.0f).withTrimmedTop (2.0f);
}

float GrainView::xOf (float pos) const
{
    const auto plot = plotArea();
    return plot.getX() + plot.getWidth() * pos;
}

void GrainView::setPosFromX (float x)
{
    const auto plot = plotArea();
    const float pos = juce::jlimit (0.0f, 1.0f, (x - plot.getX()) / juce::jmax (1.0f, plot.getWidth()));
    if (auto* param = processor.apvts.getParameter (PhogAudioProcessor::Id::pointPos (dragPoint)))
        param->setValueNotifyingHost (param->convertTo0to1 (pos));
}

void GrainView::mouseDown (const juce::MouseEvent& e)
{
    if (! isEnabled()) return;
    // repère le plus proche (à 10 px), sinon le point sélectionné
    dragPoint = getSelected ? getSelected() : 0;
    float best = 10.0f;
    for (int k = 0; k < numPoints(); ++k)
    {
        const float d = std::abs (xOf (processor.getParam (PhogAudioProcessor::Id::pointPos (k))) - (float) e.x);
        if (d < best) { best = d; dragPoint = k; }
    }
    if (onSelect) onSelect (dragPoint);
    if (auto* param = processor.apvts.getParameter (PhogAudioProcessor::Id::pointPos (dragPoint))) param->beginChangeGesture();
    dragging = true;
    setPosFromX ((float) e.x);
}
void GrainView::mouseDrag (const juce::MouseEvent& e) { if (dragging) setPosFromX ((float) e.x); }
void GrainView::mouseUp (const juce::MouseEvent&)
{
    if (dragging)
        if (auto* param = processor.apvts.getParameter (PhogAudioProcessor::Id::pointPos (dragPoint))) param->endChangeGesture();
    dragging = false;
}

bool GrainView::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (processor.getFormats().findFormatForFileExtension (juce::File (f).getFileExtension()) != nullptr)
            return true;
    return false;
}

void GrainView::filesDropped (const juce::StringArray& files, int, int)
{
    dropping = false;
    for (const auto& f : files)
    {
        juce::String error;
        if (processor.loadSample (juce::File (f), &error))
        {
            processor.setParam (PhogAudioProcessor::Id::grainOn, 1.0f);
            break;
        }
        if (onError) onError (error);
    }
    repaint();
}

void GrainView::paint (juce::Graphics& g)
{
    using Id = PhogAudioProcessor::Id;
    const auto r = getLocalBounds().toFloat();
    const auto shape = L::chamfered (r, 6.0f);
    g.setColour (L::screen());
    g.fillPath (shape);

    const auto& peaks = processor.getPeaks();
    const int bins = (int) peaks.size() / 2;
    const auto plot = plotArea();
    const float alpha = isEnabled() ? 1.0f : 0.45f;
    const int n = numPoints();
    const int sel = getSelected ? getSelected() : 0;
    const float spray = processor.getParam (Id::grainSpray);
    const float sprayW = plot.getWidth() * juce::jmin (0.5f, spray * 0.25f);

    // zones SPRAY
    for (int k = 0; k < n; ++k)
    {
        const float x = xOf (processor.getParam (Id::pointPos (k)));
        const float lvl = processor.getParam (Id::pointLevel (k));
        g.setColour ((k == sel ? L::accent() : L::lilac()).withAlpha ((0.05f + 0.07f * lvl) * alpha));
        g.fillRect (juce::Rectangle<float> (x - sprayW, plot.getY(), sprayW * 2.0f, plot.getHeight()));
    }

    // forme d'onde
    if (bins > 0)
    {
        juce::Path wave;
        for (int b = 0; b < bins; ++b)
        {
            const float x = plot.getX() + plot.getWidth() * ((float) b + 0.5f) / (float) bins;
            const float lo = peaks[(size_t) b * 2], hi = peaks[(size_t) b * 2 + 1];
            wave.addRectangle (x - 0.4f, plot.getCentreY() - hi * plot.getHeight() * 0.5f, 0.8f, juce::jmax (0.6f, (hi - lo) * plot.getHeight() * 0.5f));
        }
        g.setGradientFill (juce::ColourGradient (L::accent().withAlpha (0.7f * alpha), plot.getX(), 0.0f, L::lilac().withAlpha (0.7f * alpha), plot.getRight(), 0.0f, false));
        g.fillPath (wave);
    }

    // têtes de lecture
    if (isEnabled())
        for (int k = 0; k < shownCount; ++k)
        {
            const float hx = xOf (shownHeads[(size_t) k]);
            g.setColour (L::lilac().withAlpha (0.3f));
            g.fillRect (hx - 2.5f, plot.getY(), 5.0f, plot.getHeight());
            g.setColour (juce::Colours::white.withAlpha (0.85f));
            g.fillRect (hx - 0.5f, plot.getY(), 1.0f, plot.getHeight());
        }

    // repères numérotés
    g.setFont (lf.font (9.0f, true, 0.0f));
    for (int k = 0; k < n; ++k)
    {
        const float x = xOf (processor.getParam (Id::pointPos (k)));
        const bool isSel = k == sel;
        const auto c = (isSel ? L::accent() : L::lilac()).withAlpha ((0.45f + 0.55f * processor.getParam (Id::pointLevel (k))) * alpha);
        g.setColour (c);
        g.fillRect (x - (isSel ? 0.8f : 0.5f), plot.getY(), isSel ? 1.6f : 1.0f, plot.getHeight() + 2.0f);
        const juce::Rectangle<float> tag (x - 7.0f, plot.getBottom() + 1.0f, 14.0f, 12.0f);
        g.fillRoundedRectangle (tag, 2.0f);
        g.setColour (L::screen());
        g.drawText (juce::String (k + 1), tag, juce::Justification::centred, false);
    }

    // nom
    juce::String name = processor.hasSample() ? processor.getSampleName().toUpperCase()
                      : processor.isSampleMissing() ? "MISSING : " + processor.getSampleName().toUpperCase()
                      : juce::String ("BUILT-IN TEXTURE  /  DROP A SAMPLE HERE");
    g.setFont (lf.font (9.5f, true, 0.16f));
    g.setColour (processor.isSampleMissing() ? juce::Colour (0xffff5a6e) : L::text().withAlpha (0.85f));
    g.drawText (name, r.reduced (8.0f, 2.0f).withHeight (14.0f), juce::Justification::centredLeft, true);
    if (processor.getParam (Id::freeze) > 0.5f)
    {
        g.setColour (L::accent());
        g.drawText ("FROZEN", r.reduced (8.0f, 2.0f).withHeight (14.0f), juce::Justification::centredRight, false);
    }

    g.setColour (dropping ? L::accent() : L::edge().withAlpha (0.8f));
    g.strokePath (shape, juce::PathStrokeType (dropping ? 1.4f : 0.6f));
}

//==============================================================================
// Façade
namespace
{
    juce::StringArray choicesOf (juce::RangedAudioParameter* p)
    {
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p)) return c->choices;
        return {};
    }
}

using Id = PhogAudioProcessor::Id;

PhogFacade::PhogFacade (PhogAudioProcessor& p)
    : audioProcessor (p), nebula (p, lookAndFeel), grainView (p, lookAndFeel),
      presetBar (p.presets, [this] (float h, bool b, float t) { return lookAndFeel.font (h, b, t); })
{
    setLookAndFeel (&lookAndFeel);
    setSize (width, height);

    // En-tête
    choiceSwitch (modeSwitch, Id::mode, { "TUNED", "DRONE", "UNTUNED" }, { 400, 18, 340, 28 });
    addAndMakeVisible (presetBar);
    presetBar.setBounds (width - 14 - phragma::PresetBar::idealWidth - 40, 16, phragma::PresetBar::idealWidth + 40, 28);
    presetBar.attachSavePanelTo (*this);

    // Rangée A : écran, macros, air + évolution
    nebula.setBounds (16, 68, 520, 196);
    addAndMakeVisible (nebula);
    macroPanel = { 548.0f, 68.0f, 440.0f, 196.0f };
    {
        const char* ids[] = { Id::tension, Id::tone, Id::space, Id::evoDepth };
        const char* names[] = { "TENSION", "TONE", "SPACE", "EVOLUTION" };
        for (int i = 0; i < 4; ++i)
            knob (ids[i], { 548 + 10 + i * 106, 68 + 30, 104, 156 }, names[i], true, i == 1);
    }
    airPanel = { 1000.0f, 68.0f, 344.0f, 94.0f };
    {
        const char* ids[] = { Id::airLevel, Id::airColor, Id::airMotion };
        const char* names[] = { "LEVEL", "COLOR", "MOTION" };
        for (int i = 0; i < 3; ++i)
            knob (ids[i], { 1000 + 14 + i * 108, 68 + 24, 98, 68 }, names[i]);
    }
    evoPanel = { 1000.0f, 172.0f, 344.0f, 92.0f };
    choiceSwitch (evoShapeSwitch, Id::evoShape, { "WANDER", "CYCLE" }, { 1000 + 344 - 14 - 150, 176, 150, 22 });
    toggle (Id::evoSync, "SYNC", { 1000 + 14, 172 + 46, 60, 26 });
    choiceMenu (evoBarsMenu, Id::evoBars, { 1000 + 80, 172 + 46, 96, 26 });
    knob (Id::evoSeconds, { 1000 + 196, 172 + 26, 96, 64 }, "TIME");

    // Rangée B : nappe (OSC 1) + granulaire (OSC 3)
    padPanel = { 16.0f, 276.0f, 790.0f, 300.0f };
    choiceSwitch (engineSwitch, Id::engine, { "WAVE", "NOISE", "OFF" }, { 16 + 70, 280, 210, 22 });
    dice (PhogAudioProcessor::Dice::pad, padPanel, "dicePad");
    {
        const char* ids[] = { Id::position, Id::unison, Id::detune, Id::width, Id::drift, Id::octave, Id::focus };
        const char* names[] = { "SHAPE", "UNISON", "DETUNE", "WIDTH", "DRIFT", "OCTAVE", "FOCUS" };
        for (int i = 0; i < 7; ++i)
            knob (ids[i], { 16 + 12 + i * 110, 276 + 44, 104, 96 }, names[i], false, i == 5);
        const char* ids2[] = { Id::cutoff, Id::resonance, Id::padLevel, Id::attack, Id::decay, Id::sustain, Id::release };
        const char* names2[] = { "CUTOFF", "RESONANCE", "LEVEL", "ATTACK", "DECAY", "SUSTAIN", "RELEASE" };
        for (int i = 0; i < 7; ++i)
            knob (ids2[i], { 16 + 12 + i * 110, 276 + 172, 104, 96 }, names2[i]);
    }
    grainPanel = { 818.0f, 276.0f, 526.0f, 300.0f };
    toggle (Id::grainOn, "ON", { 818 + 70, 280, 46, 22 });
    toggle (Id::freeze, "FREEZE", { 818 + 122, 280, 72, 22 });
    spreadButton.setBounds (818 + 200, 280, 66, 22);
    spreadButton.setComponentID ("spreadPoints");
    spreadButton.setTooltip ("Spread the points evenly");
    spreadButton.onClick = [this] { audioProcessor.spreadPoints(); };
    addAndMakeVisible (spreadButton);
    dice (PhogAudioProcessor::Dice::points, juce::Rectangle<float> (818.0f, 276.0f, 526.0f - 140.0f, 300.0f), "dicePoints");
    loadButton.setBounds (818 + 526 - 14 - 128, 280, 62, 22);
    clearButton.setBounds (818 + 526 - 14 - 62, 280, 62, 22);
    loadButton.setComponentID ("loadSample");
    clearButton.setComponentID ("clearSample");
    loadButton.onClick = [this] { chooseSample(); };
    clearButton.onClick = [this] { audioProcessor.clearSample(); };
    addAndMakeVisible (loadButton);
    addAndMakeVisible (clearButton);
    grainView.setBounds (818 + 12, 276 + 30, 526 - 24, 78);
    grainView.setComponentID ("grainView");
    grainView.getSelected = [this] { return selectedPoint; };
    grainView.onSelect = [this] (int k) { selectPoint (k); };
    addAndMakeVisible (grainView);
    {
        const char* ids[] = { Id::grainLevel, Id::grainScan, Id::grainSpray, Id::grainSize, Id::grainDensity, Id::grainPitch, Id::grainReverse };
        const char* names[] = { "LEVEL", "SCAN", "SPRAY", "SIZE", "DENSITY", "SHIMMER", "REVERSE" };
        for (int i = 0; i < 7; ++i)
            knob (ids[i], { 818 + 10 + i * 72, 276 + 112, 70, 84 }, names[i], false, i == 1);
    }
    // points : nombre, sélecteur, réglages du point choisi
    knob (Id::grainPoints, { 818 + 10, 276 + 204, 70, 88 }, "POINTS");
    for (int k = 0; k < 8; ++k)
    {
        auto* b = pointButtons.add (new juce::TextButton (juce::String (k + 1)));
        b->setBounds (818 + 88 + (k % 4) * 37, 276 + 222 + (k / 4) * 30, 35, 27);
        b->setComponentID ("point_" + juce::String (k + 1));
        b->onClick = [this, k] { selectPoint (k); };
        addAndMakeVisible (b);
    }
    {
        const char* names[] = { "POSITION", "LEVEL", "PITCH", "PAN" };
        const char* compIds[] = { "pointPos", "pointLevel", "pointTune", "pointPan" };
        for (int i = 0; i < 4; ++i)
        {
            auto* sl = sliders.add (new juce::Slider());
            sl->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            sl->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            sl->setName (names[i]);
            sl->setComponentID (compIds[i]);
            if (i >= 2) sl->getProperties().set ("bipolar", true);
            sl->setBounds (818 + 244 + i * 68, 276 + 204, 66, 88);
            addAndMakeVisible (sl);
            pointKnobs[(size_t) i] = sl;
        }
    }
    selectPoint (0);

    // Rangée C : épices
    spicePanel = { 16.0f, 588.0f, 1328.0f, 236.0f };
    toggle (Id::spiceOn, "ON", { 16 + 84, 592, 50, 22 });
    dice (PhogAudioProcessor::Dice::spices, spicePanel, "diceSpices");
    choiceSwitch (spiceTypeSwitch, Id::spiceType, { "PING", "PLUCK", "DUST", "MIX", "BELL", "CHIRP", "DROP", "GLITCH", "GRAIN" },
                  { 16 + 14, 588 + 40, 312, 102 }, 3);
    toggle (Id::spiceSync, "SYNC", { 16 + 14, 588 + 154, 72, 28 });
    {
        const char* ids[] = { Id::spiceDensity, Id::spiceBlur, Id::spiceRange, Id::spiceDecay, Id::spiceTone, Id::spiceSpread, Id::spiceSpace, Id::spiceLevel, Id::spiceVariety };
        const char* names[] = { "DENSITY", "BLUR", "RANGE", "DECAY", "TONE", "SPREAD", "SPACE", "LEVEL", "VARIETY" };
        for (int i = 0; i < 9; ++i)
            knob (ids[i], { 16 + 350 + i * 106, 588 + 28, 100, 92 }, names[i]);
        const char* ids2[] = { Id::spiceRatio, Id::spiceFm, Id::spiceFmDecay, Id::spiceSweep, Id::spiceSweepTime, Id::spiceCrush };
        const char* names2[] = { "FM RATIO", "FM", "FM ENV", "SWEEP", "SWEEP TIME", "CRUSH" };
        for (int i = 0; i < 6; ++i)
            knob (ids2[i], { 16 + 350 + i * 106, 588 + 132, 100, 92 }, names2[i], false, i == 3);
        choiceMenu (delayTimeMenu, Id::spiceDelayTime, { 16 + 350 + 6 * 106 + 14, 588 + 168, 84, 26 });
        knob (Id::spiceDelayFb, { 16 + 350 + 7 * 106, 588 + 132, 100, 92 }, "FEEDBACK");
        knob (Id::spiceDelay, { 16 + 350 + 8 * 106, 588 + 132, 100, 92 }, "DELAY");
    }

    // Rangée D : espace, psy, sortie
    spacePanel = { 16.0f, 836.0f, 520.0f, 118.0f };
    dice (PhogAudioProcessor::Dice::space, spacePanel, "diceSpace");
    {
        const char* ids[] = { Id::size, Id::damp, Id::chorus, Id::tape };
        const char* names[] = { "SIZE", "DAMP", "CHORUS", "TAPE" };
        for (int i = 0; i < 4; ++i)
            knob (ids[i], { 16 + 26 + i * 122, 836 + 28, 100, 84 }, names[i]);
    }
    psyPanel = { 548.0f, 836.0f, 620.0f, 118.0f };
    choiceSwitch (duckSwitch, Id::duckMode, { "OFF", "STEPS", "SIDECHAIN" }, { 548 + 14, 836 + 36, 270, 26 });
    choiceMenu (duckRateMenu, Id::duckRate, { 548 + 14, 836 + 72, 76, 26 });
    toggle (Id::lowCut, "LOW CUT", { 548 + 98, 836 + 72, 110, 26 });
    {
        const char* ids[] = { Id::duckAmount, Id::duckRelease, Id::lowCutHz };
        const char* names[] = { "DUCK", "RELEASE", "LOW CUT" };
        for (int i = 0; i < 3; ++i)
            knob (ids[i], { 548 + 300 + i * 104, 836 + 28, 96, 84 }, names[i]);
    }
    outPanel = { 1180.0f, 836.0f, 164.0f, 118.0f };
    knob (Id::gain, { 1180 + 14, 836 + 28, 96, 84 }, "OUTPUT", false, true);
    meter = { 1180.0f + 124.0f, 836.0f + 32.0f, 16.0f, 76.0f };

    updateEnablement();
    startTimerHz (20);
}

void PhogFacade::selectPoint (int k)
{
    selectedPoint = juce::jlimit (0, 7, k);
    const juce::String ids[] = { Id::pointPos (selectedPoint), Id::pointLevel (selectedPoint), Id::pointTune (selectedPoint), Id::pointPan (selectedPoint) };
    for (int i = 0; i < 4; ++i)
    {
        pointAttachments[(size_t) i].reset();
        pointAttachments[(size_t) i] = std::make_unique<APVTS::SliderAttachment> (audioProcessor.apvts, ids[i], *pointKnobs[(size_t) i]);
        auto* param = audioProcessor.apvts.getParameter (ids[i]);
        pointKnobs[(size_t) i]->setDoubleClickReturnValue (true, (double) param->convertFrom0to1 (param->getDefaultValue()));
    }
    for (int i = 0; i < pointButtons.size(); ++i)
        pointButtons[i]->setToggleState (i == selectedPoint, juce::dontSendNotification);
    grainView.repaint();
}

void PhogFacade::chooseSample()
{
    chooser = std::make_unique<juce::FileChooser> ("Load a sample for GRAIN", juce::File(),
                                                   audioProcessor.getFormats().getWildcardForAllFormats());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
    {
        const auto file = fc.getResult();
        if (file.existsAsFile())
        {
            juce::String error;
            if (! audioProcessor.loadSample (file, &error))
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Phog", error);
            else
                audioProcessor.setParam (Id::grainOn, 1.0f);
        }
    });
}

PhogFacade::~PhogFacade()
{
    stopTimer();
    // les liaisons des potards du point choisi d'abord : leurs potards (dans « sliders ») sont détruits avant elles
    for (auto& att : pointAttachments) att.reset();
    grainView.getSelected = nullptr;
    grainView.onSelect = nullptr;
    setLookAndFeel (nullptr);
}

juce::Slider& PhogFacade::knob (const juce::String& id, juce::Rectangle<int> area, const juce::String& name, bool big, bool bipolar)
{
    auto* s = sliders.add (new juce::Slider());
    s->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    s->setName (name);
    s->setComponentID (id);
    if (big) s->getProperties().set ("big", true);
    if (bipolar) s->getProperties().set ("bipolar", true);
    s->setBounds (area);
    addAndMakeVisible (s);
    sliderAttachments.push_back (std::make_unique<APVTS::SliderAttachment> (audioProcessor.apvts, id, *s));
    s->setDoubleClickReturnValue (true, (double) audioProcessor.apvts.getParameter (id)->convertFrom0to1 (audioProcessor.apvts.getParameter (id)->getDefaultValue()));
    return *s;
}

juce::TextButton& PhogFacade::toggle (const juce::String& id, const juce::String& text, juce::Rectangle<int> area)
{
    auto* b = buttons.add (new juce::TextButton (text));
    b->setClickingTogglesState (true);
    b->setComponentID (id);
    b->setBounds (area);
    addAndMakeVisible (b);
    buttonAttachments.push_back (std::make_unique<APVTS::ButtonAttachment> (audioProcessor.apvts, id, *b));
    b->onStateChange = [this] { updateEnablement(); };
    return *b;
}

void PhogFacade::choiceSwitch (ChoiceSwitch& sw, const juce::String& id, const juce::StringArray& texts, juce::Rectangle<int> area, int columns)
{
    auto* param = audioProcessor.apvts.getParameter (id);
    const int n = texts.size();
    const int cols = columns > 0 ? columns : n;
    const int rows = (n + cols - 1) / cols;
    const int w = area.getWidth() / cols, h = area.getHeight() / rows;
    for (int i = 0; i < n; ++i)
    {
        auto* b = sw.buttons.add (new juce::TextButton (texts[i]));
        b->setBounds (area.getX() + (i % cols) * w, area.getY() + (i / cols) * h, w - 2, h - 2);
        b->setComponentID (id + "_" + juce::String (i));
        b->onClick = [&sw, i] { if (sw.attachment) sw.attachment->setValueAsCompleteGesture ((float) i); };
        addAndMakeVisible (b);
    }
    sw.attachment = std::make_unique<juce::ParameterAttachment> (*param, [this, &sw] (float v)
    {
        const int idx = juce::roundToInt (v);
        for (int i = 0; i < sw.buttons.size(); ++i)
            sw.buttons[i]->setToggleState (i == idx, juce::dontSendNotification);
        updateEnablement();
    });
    sw.attachment->sendInitialUpdate();
}

void PhogFacade::choiceMenu (ChoiceMenu& m, const juce::String& id, juce::Rectangle<int> area)
{
    auto* param = audioProcessor.apvts.getParameter (id);
    m.button.setBounds (area);
    m.button.setComponentID (id);
    addAndMakeVisible (m.button);
    m.button.onClick = [&m, param]
    {
        juce::PopupMenu menu;
        const auto items = choicesOf (param);
        const int current = juce::roundToInt (param->convertFrom0to1 (param->getValue()));
        for (int i = 0; i < items.size(); ++i)
            menu.addItem (i + 1, items[i], true, i == current);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&m.button), [&m] (int r)
        {
            if (r > 0 && m.attachment) m.attachment->setValueAsCompleteGesture ((float) (r - 1));
        });
    };
    m.attachment = std::make_unique<juce::ParameterAttachment> (*param, [&m, param] (float v)
    {
        m.button.setButtonText (choicesOf (param)[juce::roundToInt (v)]);
    });
    m.attachment->sendInitialUpdate();
}

juce::TextButton& PhogFacade::dice (PhogAudioProcessor::Dice which, juce::Rectangle<float> panel, const juce::String& componentId)
{
    auto* b = buttons.add (new juce::TextButton ("DICE"));
    b->setComponentID (componentId);
    b->setTooltip ("Random settings for this section");
    b->setBounds ((int) panel.getRight() - 14 - 56, (int) panel.getY() + 4, 56, 22);
    b->getProperties().set ("colour", (juce::int64) PhogLookAndFeel::lilac().getARGB());
    b->onClick = [this, which] { audioProcessor.roll (which); };
    addAndMakeVisible (b);
    return *b;
}

void PhogFacade::updateEnablement()
{
    auto setEnabled = [this] (const juce::String& id, bool on)
    {
        if (auto* c = findControl (id)) c->setEnabled (on);
    };
    const int engine = juce::roundToInt (audioProcessor.getParam (Id::engine));
    const bool noise = engine == 1, grain = audioProcessor.getParam (Id::grainOn) > 0.5f;
    setEnabled (Id::focus, noise);
    setEnabled (Id::unison, engine == 0);
    const bool osc1 = engine != 2;
    for (auto* id : { Id::position, Id::detune, Id::width, Id::drift, Id::padLevel })
        setEnabled (id, osc1 || (grain && (juce::String (id) == Id::detune || juce::String (id) == Id::width || juce::String (id) == Id::drift)));
    setEnabled (Id::position, engine == 0);
    for (auto* id : { Id::grainLevel, Id::grainSpray, Id::grainSize, Id::grainDensity, Id::grainPitch, Id::grainReverse, Id::freeze, Id::grainPoints,
                      "grainView", "spreadPoints", "dicePoints", "pointPos", "pointLevel", "pointTune", "pointPan" })
        setEnabled (id, grain);
    setEnabled (Id::grainScan, grain && audioProcessor.getParam (Id::freeze) < 0.5f);
    const int points = juce::jlimit (1, 8, juce::roundToInt (audioProcessor.getParam (Id::grainPoints)));
    for (int i = 0; i < pointButtons.size(); ++i)
        pointButtons[i]->setEnabled (grain && i < points);
    if (selectedPoint >= points)
        selectPoint (points - 1);
    const int type = juce::roundToInt (audioProcessor.getParam (Id::spiceType));
    const bool fmType = type == 0 || type == 3 || type == 4 || type == 5;    // PING, MIX, BELL, CHIRP
    clearButton.setEnabled (audioProcessor.hasSample() || audioProcessor.isSampleMissing());
    const bool sync = audioProcessor.getParam (Id::evoSync) > 0.5f;
    setEnabled (Id::evoBars, sync);
    setEnabled (Id::evoSeconds, ! sync);
    const int duck = juce::roundToInt (audioProcessor.getParam (Id::duckMode));
    setEnabled (Id::duckAmount, duck != 0);
    setEnabled (Id::duckRelease, duck != 0);
    setEnabled (Id::duckRate, duck == 1);
    setEnabled (Id::lowCutHz, audioProcessor.getParam (Id::lowCut) > 0.5f);
    const bool spices = audioProcessor.getParam (Id::spiceOn) > 0.5f;
    for (auto* id : { Id::spiceDensity, Id::spiceBlur, Id::spiceRange, Id::spiceDecay, Id::spiceTone, Id::spiceSpread, Id::spiceSpace, Id::spiceLevel, Id::spiceSync,
                      Id::spiceVariety, Id::spiceSweep, Id::spiceSweepTime, Id::spiceCrush, Id::spiceDelay, Id::spiceDelayTime, Id::spiceDelayFb })
        setEnabled (id, spices);
    for (auto* id : { Id::spiceRatio, Id::spiceFm, Id::spiceFmDecay })
        setEnabled (id, spices && fmType);
    for (auto* b : spiceTypeSwitch.buttons) b->setEnabled (spices);
}

void PhogFacade::timerCallback()
{
    const float peak = audioProcessor.takeOutputPeak();
    const float db = peak > 1.0e-5f ? 20.0f * std::log10 (peak) : -60.0f;
    outLevel = db > outLevel ? db : outLevel - 1.5f;
    updateEnablement();
    repaint (meter.toNearestInt().expanded (2));
}

void PhogFacade::paint (juce::Graphics& g)
{
    g.fillAll (L::ground());
    // halo léger en haut
    g.setGradientFill (juce::ColourGradient (L::mauve().withAlpha (0.10f), (float) width * 0.5f, 0.0f, L::mauve().withAlpha (0.0f), (float) width * 0.5f, 320.0f, false));
    g.fillRect (0, 0, width, 320);

    // titre
    g.setFont (lookAndFeel.font (28.0f, true, 0.32f));
    g.setGradientFill (juce::ColourGradient (L::accent(), 24.0f, 0.0f, L::lilac(), 150.0f, 0.0f, false));
    g.drawText ("PHOG", 24, 12, 160, 34, juce::Justification::centredLeft, false);
    g.setFont (lookAndFeel.font (9.5f, true, 0.24f));
    g.setColour (L::dim());
    g.drawText ("ATMOS & PAD SYNTH  /  PHRAGMA", 26, 44, 300, 14, juce::Justification::centredLeft, false);

    const auto titleFont = lookAndFeel.font (11.0f, true, 0.22f);
    L::drawPanel (g, macroPanel, "MACROS", titleFont);
    L::drawPanel (g, padPanel, "PAD", titleFont);
    L::drawPanel (g, grainPanel, "GRAIN", titleFont);
    g.setFont (lookAndFeel.font (9.5f, true, 0.18f));
    g.setColour (L::dim());
    g.drawText ("EDIT POINT", juce::Rectangle<float> (818.0f + 88.0f, 276.0f + 206.0f, 146.0f, 14.0f), juce::Justification::centred, false);
    g.setColour (L::edge().withAlpha (0.45f));
    g.fillRect (818.0f + 10.0f, 276.0f + 200.0f, 502.0f, 0.6f);
    L::drawPanel (g, airPanel, "AIR", titleFont);
    L::drawPanel (g, evoPanel, "EVOLUTION", titleFont);
    L::drawPanel (g, spicePanel, "SPICES", titleFont);
    L::drawPanel (g, spacePanel, "SPACE", titleFont);
    L::drawPanel (g, psyPanel, "PSY", titleFont);
    L::drawPanel (g, outPanel, "OUT", titleFont);

    // séparateur filtre / enveloppe dans PAD
    g.setColour (L::edge().withAlpha (0.45f));
    g.fillRect (16.0f + 12.0f + 3.0f * 110.0f - 4.0f, 276.0f + 180.0f, 0.6f, 80.0f);
    // séparateurs dans SPICES : FM / balayage / delay
    g.fillRect (16.0f + 350.0f + 3.0f * 106.0f - 3.0f, 588.0f + 140.0f, 0.6f, 76.0f);
    g.fillRect (16.0f + 350.0f + 6.0f * 106.0f - 3.0f, 588.0f + 140.0f, 0.6f, 76.0f);
    g.setFont (lookAndFeel.font (9.5f, true, 0.18f));
    g.setColour (L::dim());
    g.drawText ("TIME", juce::Rectangle<float> (16.0f + 350.0f + 6.0f * 106.0f + 14.0f, 588.0f + 146.0f, 84.0f, 14.0f), juce::Justification::centred, false);

    // vu-mètre
    g.setColour (L::screen());
    g.fillRect (meter);
    const float lvl = juce::jlimit (0.0f, 1.0f, (outLevel + 60.0f) / 60.0f);
    g.setGradientFill (juce::ColourGradient (L::accent(), 0.0f, meter.getBottom(), L::mauve(), 0.0f, meter.getY(), false));
    if (outLevel > -0.5f) g.setColour (juce::Colour (0xffff5a6e));
    g.fillRect (meter.withTop (meter.getBottom() - meter.getHeight() * lvl));
    g.setColour (L::edge());
    g.drawRect (meter, 0.6f);
}

juce::Component* PhogFacade::findControl (const juce::String& componentId)
{
    for (auto* child : getChildren())
        if (child->getComponentID() == componentId)
            return child;
    return nullptr;
}

//==============================================================================
PhogAudioProcessorEditor::PhogAudioProcessorEditor (PhogAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p), facade (p)
{
    addAndMakeVisible (facade);

    const int savedWidth = (int) audioProcessor.apvts.state.getProperty ("editorWidth", juce::roundToInt (PhogFacade::width * 0.8));

    setResizable (true, true);
    setResizeLimits (juce::roundToInt (PhogFacade::width * 0.6), juce::roundToInt (PhogFacade::height * 0.6),
                     juce::roundToInt (PhogFacade::width * 1.5), juce::roundToInt (PhogFacade::height * 1.5));
    getConstrainer()->setFixedAspectRatio ((double) PhogFacade::width / (double) PhogFacade::height);

    facade.getPresetBar().getScale = [this] { return getUiScale(); };
    facade.getPresetBar().setScale = [this] (float scale) { setUiScale (scale); };

    const int shownWidth = juce::jlimit (juce::roundToInt (PhogFacade::width * 0.6), juce::roundToInt (PhogFacade::width * 1.5), savedWidth);
    setSize (shownWidth, juce::roundToInt ((double) shownWidth * PhogFacade::height / PhogFacade::width));
    sized = true;
    resized();
}

PhogAudioProcessorEditor::~PhogAudioProcessorEditor() = default;

void PhogAudioProcessorEditor::setUiScale (float scale)
{
    scale = juce::jlimit (0.6f, 1.5f, scale);
    setSize (juce::roundToInt ((float) PhogFacade::width * scale), juce::roundToInt ((float) PhogFacade::height * scale));
}

void PhogAudioProcessorEditor::resized()
{
    facade.setTransform (juce::AffineTransform::scale (getUiScale()));
    facade.getPresetBar().refresh();

    if (sized)
        audioProcessor.apvts.state.setProperty ("editorWidth", getWidth(), nullptr);
}
