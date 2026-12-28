// LNcleaner - AGPL-3.0-only
#include "PluginEditor.h"

using namespace juce;
using State = AudioProcessorValueTreeState;

namespace {
void focusRing (Graphics& g, const Component& c)
{
    if (! c.hasKeyboardFocus (false)) return;
    g.setColour (theme::dim);
    g.drawRoundedRectangle (c.getLocalBounds().toFloat().reduced (0.75f), theme::radius, 1.5f);
}
} // namespace

//==============================================================================
ValueBlock::ValueBlock (State& s, const String& id, const String& label, const String& tip) : param (*s.getParameter (id))
{
    setSliderStyle (LinearBar);
    setTextBoxStyle (NoTextBox, false, 0, 0);
    setSliderSnapsToMousePosition (false);
    setMouseClickGrabsKeyboardFocus (false);
    setWantsKeyboardFocus (true);
    setTitle (label);
    setTooltip (tip);
    attachment = std::make_unique<State::SliderAttachment> (s, id, *this);
}

String ValueBlock::getTextFromValue (double v) { return param.getText (param.convertTo0to1 ((float) v), 0); }

void ValueBlock::paint (Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    Path shape;
    shape.addRoundedRectangle (r, theme::radius);
    g.setColour (theme::field);
    g.fillPath (shape);
    {
        const Graphics::ScopedSaveState saved (g);
        g.reduceClipRegion (shape);
        const auto at = (float) valueToProportionOfLength (getValue()) * r.getWidth();
        const auto zero = getMinimum() < 0 ? (float) valueToProportionOfLength (0) * r.getWidth() : 0.0f;
        const auto left = jmin (at, zero), width = jmax (2.0f, std::abs (at - zero));
        g.setColour (theme::fill);
        g.fillRect (jmin (left, r.getWidth() - 2.0f), 0.0f, width, r.getHeight());
    }
    g.setColour (theme::dim);
    g.setFont (theme::font (13));
    g.drawText (getTitle(), 12, 10, getWidth() - 20, 16, Justification::centredLeft, true);
    if (typing == nullptr)
    {
        g.setColour (theme::text);
        g.setFont (theme::font (15));
        g.drawText (getTextFromValue (getValue()), 12, 26, getWidth() - 20, 20, Justification::centredLeft, true);
    }
    focusRing (g, *this);
}

void ValueBlock::mouseDown (const MouseEvent& e)
{
    ignoreDrag = e.mods.isAltDown() || e.mods.isPopupMenu();
    if (e.mods.isAltDown()) setValue (param.convertFrom0to1 (param.getDefaultValue()), sendNotificationSync);
    if (! ignoreDrag) Slider::mouseDown (e);
}
void ValueBlock::mouseDrag (const MouseEvent& e) { if (! ignoreDrag) Slider::mouseDrag (e); }
void ValueBlock::mouseUp (const MouseEvent& e) { if (! ignoreDrag) Slider::mouseUp (e); ignoreDrag = false; }

void ValueBlock::mouseDoubleClick (const MouseEvent&)
{
    typing = std::make_unique<TextEditor>();
    typing->setFont (theme::font (15));
    typing->setBorder ({ 0, 0, 0, 0 });
    typing->setIndents (0, 0);
    typing->setBounds (12, 26, getWidth() - 20, 22);
    typing->setText (getTextFromValue (getValue()), dontSendNotification);
    typing->onReturnKey = [this] { finishTyping (true); };
    typing->onEscapeKey = [this] { finishTyping (false); };
    typing->onFocusLost = [this] { finishTyping (true); };
    addAndMakeVisible (*typing);
    typing->grabKeyboardFocus();
    typing->selectAll();
    repaint();
}

void ValueBlock::finishTyping (bool keep)
{
    if (typing == nullptr) return;
    auto editor = std::move (typing);
    editor->onFocusLost = nullptr;
    // Une saisie sans aucun chiffre laisse la valeur telle quelle.
    if (keep && editor->getText().containsAnyOf ("0123456789"))
        setValue (param.convertFrom0to1 (param.getValueForText (editor->getText())), sendNotificationSync);
    // Le champ est peut-etre en train de nous appeler : il est detruit juste apres.
    MessageManager::callAsync ([e = std::shared_ptr<TextEditor> (editor.release())] {});
    repaint();
}

//==============================================================================
FlatButton::FlatButton (const String& t, Style, const String& tip) : Button (t)
{
    setButtonText (t);
    setTitle (t);
    setTooltip (tip);
    setMouseClickGrabsKeyboardFocus (false);
}

void FlatButton::paintButton (Graphics& g, bool, bool)
{
    g.setColour (theme::text);
    g.setFont (theme::font (13));
    g.drawText (getButtonText(), getLocalBounds(), Justification::centredLeft, false);
    focusRing (g, *this);
}

//==============================================================================
void ReductionView::setCaption (const String& t) { if (t != caption) { caption = t; repaint(); } }

void ReductionView::set (float barDb, float numberDb)
{
    const float b = jlimit (0.0f, 1.0f, -barDb / fullScaleDb);
    auto n = String (numberDb, 1);
    if (n == "-0.0") n = "0.0";
    if (std::abs (b - bar) < 0.002f && n == number) return;
    bar = b; number = n;
    repaint();
}

void ReductionView::paint (Graphics& g)
{
    const auto big = theme::font (54, theme::Weight::semibold).withExtraKerningFactor (-0.035f);
    const auto unit = theme::font (15, theme::Weight::semibold);
    g.setColour (number == "0.0" ? theme::off : theme::accent);
    g.setFont (big);
    g.drawText (number, 0, 0, getWidth(), 56, Justification::centredLeft, false);
    const float w = GlyphArrangement::getStringWidth (big, number);
    const float base = 28 + (big.getAscent() - big.getDescent()) / 2;     // meme ligne de base que le nombre
    g.setFont (unit);
    g.drawSingleLineText ("dB", roundToInt (w + 6), roundToInt (base));
    g.setColour (theme::dim);
    g.setFont (theme::font (13));
    g.drawText (caption, 0, 58, getWidth(), 16, Justification::centredLeft, false);
    const Rectangle<float> track (0, 90, (float) getWidth(), 6);
    g.setColour (theme::field);
    g.fillRoundedRectangle (track, 2);
    if (bar > 0.004f) { g.setColour (theme::accent); g.fillRoundedRectangle (track.withTrimmedLeft ((1 - bar) * track.getWidth()), 2); }
}

//==============================================================================
LNcleanerEditor::LNcleanerEditor (LNcleanerProcessor& p)
    : AudioProcessorEditor (p), processor (p),
      amount (p.state, "amount", "Amount", "How much background noise is removed. Raise it until the noise stops bothering you."),
      inputSwitch ("Turn input on", FlatButton::Style::link, "Lets your microphone in. Wear headphones to avoid feedback."),
      audioSettings ("Audio settings", FlatButton::Style::link, "Choose your microphone, your output and the delay.")
{
    setLookAndFeel (&look);
    addAndMakeVisible (content);
    content.addAndMakeVisible (reduction);
    content.addAndMakeVisible (amount);
    content.addChildComponent (inputSwitch);
    content.addChildComponent (audioSettings);
    lastBlocks = processor.blocks.load();
    // A lire avant tout : poser les limites redimensionne la fenetre, donc ecrase la taille enregistree.
    const int width = jlimit (256, 800, (int) processor.state.state.getProperty ("uiWidth", baseWidth));
    setResizable (true, true);
    applySize (width);
    startTimerHz (30);
}

void LNcleanerEditor::applySize (int width)
{
    const double ratio = baseWidth / (double) contentHeight();
    getConstrainer()->setFixedAspectRatio (ratio);
    setResizeLimits (256, roundToInt (256 / ratio), 800, roundToInt (800 / ratio));
    setSize (width, roundToInt (width / ratio));
}

void LNcleanerEditor::setStandalone (Standalone s)
{
    const int width = getWidth();
    standalone = std::move (s);
    inputSwitch.onClick = [this] { standalone.setInput (! standalone.inputOn()); updateStandalone(); };
    audioSettings.onClick = [this] { standalone.openSettings(); };
    inputSwitch.setVisible (true);
    audioSettings.setVisible (true);
    updateStandalone();
    applySize (width);
}

void LNcleanerEditor::updateStandalone()
{
    if (! standalone.inputOn) return;
    const bool on = standalone.inputOn();
    inputSwitch.setButtonText (on ? "Turn input off" : "Turn input on");
    reduction.setCaption (! standalone.deviceReady() ? "No sound device. Open Audio settings."
                          : on ? "Noise reduction" : "Put headphones on, then turn the input on");
    auto width = [] (const FlatButton& b) { return GlyphArrangement::getStringWidthInt (theme::font (13), b.getButtonText()) + 2; };
    inputSwitch.setBounds (20, 284, width (inputSwitch), 24);
    audioSettings.setBounds (300 - width (audioSettings), 284, width (audioSettings), 24);
}

LNcleanerEditor::~LNcleanerEditor() { stopTimer(); setLookAndFeel (nullptr); }

void LNcleanerEditor::resized()
{
    content.setTransform (AffineTransform::scale ((float) getWidth() / (float) baseWidth));
    content.setBounds (0, 0, baseWidth, contentHeight());
    reduction.setBounds (20, 64, 280, 100);
    amount.setBounds (20, 212, 280, 56);
    processor.state.state.setProperty ("uiWidth", getWidth(), nullptr);
}

void LNcleanerEditor::refresh()
{
    const auto now = processor.blocks.load (std::memory_order_relaxed);
    idle = now == lastBlocks ? idle + 1 : 0;       // lecture arretee : l'affichage revient a zero
    lastBlocks = now;
    const float db = idle > 10 ? 0.0f : processor.reductionDb.load (std::memory_order_relaxed);
    if (tick % 3 == 0) updateStandalone();
    if (++tick % 3 == 0 || idle > 10) shown = db;  // le nombre change 10 fois par seconde, pour rester lisible
    reduction.set (db, shown);
}

void LNcleanerEditor::Content::paint (Graphics& g)
{
    g.setColour (theme::text);
    g.setFont (theme::font (15, theme::Weight::semibold));
    g.drawText ("LNcleaner", 20, 20, 200, 20, Justification::centredLeft, false);
}
