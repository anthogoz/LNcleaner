// LNcleaner - AGPL-3.0-only
#pragma once
#include "PluginProcessor.h"
#include "Theme.h"

/** Reglage numerique : on glisse dans le bloc, double-clic pour saisir une valeur, Alt+clic pour revenir au defaut. */
class ValueBlock final : public juce::Slider
{
public:
    ValueBlock (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::String& label, const juce::String& tip);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    juce::String getTextFromValue (double) override;
private:
    void finishTyping (bool keep);
    juce::RangedAudioParameter& param;
    std::unique_ptr<juce::TextEditor> typing;
    bool ignoreDrag = false;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

/** Lien texte, pour la version autonome. */
class FlatButton final : public juce::Button
{
public:
    enum class Style { link };
    FlatButton (const juce::String& text, Style, const juce::String& tip);
    void paintButton (juce::Graphics&, bool over, bool down) override;
};

/** Bruit retire, en grand et en barre. Orange seulement quand le plugin agit. */
class ReductionView final : public juce::Component
{
public:
    static constexpr float fullScaleDb = 26.0f;    // la profondeur maximale du moteur
    void set (float barDb, float numberDb);
    void paint (juce::Graphics&) override;
    const juce::String& text() const { return number; }
    void setCaption (const juce::String&);
    const juce::String& captionText() const { return caption; }
private:
    float bar = 0;
    juce::String number { "0.0" }, caption { "Noise reduction" };
};

class LNcleanerEditor final : public juce::AudioProcessorEditor,
                              private juce::Timer
{
public:
    static constexpr int baseWidth = 320, baseHeight = 288, standaloneHeight = 324;

    explicit LNcleanerEditor (LNcleanerProcessor&);
    ~LNcleanerEditor() override;
    void paint (juce::Graphics& g) override { g.fillAll (theme::background); }
    void resized() override;
    /** Appele 30 fois par seconde ; public pour les tests. */
    void refresh();

    /** Version autonome seulement : ajoute en bas la coupure de l'entree et l'acces a la carte son. */
    struct Standalone
    {
        std::function<bool()> inputOn;
        std::function<void (bool)> setInput;
        std::function<bool()> deviceReady;
        std::function<void()> openSettings;
    };
    void setStandalone (Standalone);

    ReductionView reduction;

private:
    /** Dessine a taille fixe, puis mis a l'echelle : tout reste proportionnel au redimensionnement. */
    struct Content final : public juce::Component { void paint (juce::Graphics&) override; };

    void timerCallback() override { refresh(); }
    void updateStandalone();
    void applySize (int width);
    int contentHeight() const { return standalone.inputOn ? standaloneHeight : baseHeight; }

    LNcleanerProcessor& processor;
    theme::LookAndFeel look;
    Content content;
    ValueBlock amount;
    FlatButton inputSwitch, audioSettings;
    Standalone standalone;
    juce::TooltipWindow tooltips { &content, 600 };
    uint32_t lastBlocks = 0;
    int idle = 0, tick = 0;
    float shown = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LNcleanerEditor)
};
