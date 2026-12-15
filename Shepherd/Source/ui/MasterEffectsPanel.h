/*
  ==============================================================================

    MasterEffectsPanel.h

    The master bus's EQ and limiter, in the mixer's master strip:

    - MasterEffectThumbnail: the small view in the strip (the EQ's curve, or
      the limiter's threshold and gain reduction). A tap opens the editor.
    - MasterEffectEditor: in a callout. On (turns the effect on or off), then
      for the EQ the curve with a handle per band (as the track EQ) and the
      selected band's frequency, gain and Q; for the limiter its threshold and
      release, and the gain reduction.

    They change the session with /session/setMasterEffect (TrackAudioEngine::
    setMasterEffect) and read it back on a timer.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "FxVisualizations.h"
#include "ShepherdWidgets.h"
#include "TrackAudioEngine.h"


namespace MasterEffects
{
    inline void set (TrackAudioEngine& engine, const juce::String& effect, const juce::String& parameter, float value)
    {
        engine.performUiAction (ACTION_ADDRESS_SESSION_SET_MASTER_EFFECT, { effect, parameter, juce::String (value) });
    }

    inline EqVisualization::Bands getEqBands (TrackAudioEngine& engine)
    {
        const auto specs = BuiltInEffects::getParameters ("eq");
        EqVisualization::Bands bands;
        for (int b = 0; b < BuiltInEffects::numEqBands; ++b)
        {
            auto value = [&] (int k) { return engine.getMasterEffectValue ("eq", specs[(size_t) (b * 3 + k)].id); };
            bands[(size_t) b] = { value (0), value (1), value (2) };
        }
        return bands;
    }
}


/** The master EQ or limiter's editor (in a callout). */
class MasterEffectEditor : public juce::Component,
                           private juce::Timer
{
public:
    MasterEffectEditor (TrackAudioEngine& engineToUse, const juce::String& effectToEdit)
        : engine (engineToUse), effect (effectToEdit), specs (BuiltInEffects::getParameters (effectToEdit))
    {
        lookAndFeel.setColour (juce::Slider::rotarySliderFillColourId, accent);
        lookAndFeel.setColour (juce::Slider::rotarySliderOutlineColourId, ShepherdColours::control);
        lookAndFeel.setColour (juce::Slider::thumbColourId, ShepherdColours::white);
        setLookAndFeel (&lookAndFeel);

        title.setText (effect == "eq" ? "Master EQ" : "Master limiter", juce::dontSendNotification);
        title.setFont (juce::Font (juce::FontOptions (16.0f, juce::Font::bold)));
        title.setColour (juce::Label::textColourId, ShepherdColours::white);
        addAndMakeVisible (title);
        onButton.onTap = [this] { MasterEffects::set (engine, effect, "on", engine.isMasterEffectOn (effect) ? 0.0f : 1.0f); refresh(); };
        addAndMakeVisible (onButton);

        if (effect == "eq")
        {
            eq = std::make_unique<EqVisualization> (accent);
            eq->onBandSelected = [this] (int b) { selectBand (b); };
            eq->onBandChanged = [this] (int b, EqVisualization::Band values)
            {
                MasterEffects::set (engine, effect, specs[(size_t) (b * 3)].id, values.frequency);
                MasterEffects::set (engine, effect, specs[(size_t) (b * 3 + 1)].id, values.gain);
                MasterEffects::set (engine, effect, specs[(size_t) (b * 3 + 2)].id, values.q);
                selectBand (b);
            };
            addAndMakeVisible (*eq);
            for (int b = 0; b < BuiltInEffects::numEqBands; ++b)
                bandBox.addItem (juce::String (b + 1) + " " + BuiltInEffects::getEqBandName (b), b + 1);
            bandBox.onChange = [this] { selectBand (bandBox.getSelectedId() - 1); };
            addAndMakeVisible (bandBox);
            for (int k = 0; k < 3; ++k)
                addKnob (juce::StringArray ({ "Freq", "Gain", "Q" })[k]);
            selectBand (0);
            setSize (470, 330);
        }
        else
        {
            limiter = std::make_unique<LimiterVisualization> (accent);
            addAndMakeVisible (*limiter);
            for (int i = 0; i < (int) specs.size(); ++i)
            {
                addKnob (specs[(size_t) i].name);
                configure (*knobs.getLast(), i);
            }
            setSize (300, 220);
        }
        refresh();
        startTimerHz (15);
    }

    ~MasterEffectEditor() override { setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override { g.fillAll (ShepherdColours::panel); }

    void resized() override
    {
        auto b = getLocalBounds().reduced (10);
        auto top = b.removeFromTop (28);
        onButton.setBounds (top.removeFromRight (64));
        title.setBounds (top);
        b.removeFromTop (8);
        auto controls = b.removeFromBottom (90);
        if (eq != nullptr)
        {
            auto band = controls.removeFromLeft (110).withSizeKeepingCentre (110, 28);
            bandBox.setBounds (band);
        }
        const int width = controls.getWidth() / juce::jmax (1, knobs.size());
        for (int i = 0; i < knobs.size(); ++i)
        {
            auto area = controls.removeFromLeft (width);
            knobLabels[i]->setBounds (area.removeFromTop (16));
            knobs[i]->setBounds (area);
        }
        b.removeFromBottom (8);
        if (eq != nullptr) eq->setBounds (b);
        if (limiter != nullptr) limiter->setBounds (b);
    }

private:
    void addKnob (const juce::String& name)
    {
        auto* knob = knobs.add (std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow));
        knob->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        knob->setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        knob->setColour (juce::Slider::textBoxTextColourId, ShepherdColours::white);
        knob->setTextBoxStyle (juce::Slider::TextBoxBelow, true, 76, 16);
        knob->onValueChange = [this, knob]
        {
            const int index = knob->getProperties()["index"];
            MasterEffects::set (engine, effect, specs[(size_t) index].id, (float) knob->getValue());
            refresh();
        };
        addAndMakeVisible (*knob);
        auto* label = knobLabels.add (std::make_unique<juce::Label> (juce::String(), name));
        label->setJustificationType (juce::Justification::centred);
        label->setFont (juce::Font (juce::FontOptions (12.0f)));
        label->setColour (juce::Label::textColourId, ShepherdColours::dimText);
        addAndMakeVisible (*label);
    }

    /** Sets a knob's range and value from a parameter. */
    void configure (juce::Slider& knob, int index)
    {
        const auto& spec = specs[(size_t) index];
        knob.getProperties().set ("index", index);
        knob.setSkewFactor (1.0);
        knob.setRange (spec.minimum, spec.maximum);
        if (spec.isSkewed())
            knob.setSkewFactorFromMidPoint (spec.centre);
        knob.setDoubleClickReturnValue (true, spec.defaultValue);
        knob.setNumDecimalPlacesToDisplay (spec.maximum - spec.minimum > 50.0f ? 0 : 1);
        knob.setTextValueSuffix (spec.suffix);
        knob.setValue (engine.getMasterEffectValue (effect, spec.id), juce::dontSendNotification);
    }

    void selectBand (int b)
    {
        selectedBand = juce::jlimit (0, BuiltInEffects::numEqBands - 1, b);
        bandBox.setSelectedId (selectedBand + 1, juce::dontSendNotification);
        eq->setSelectedBand (selectedBand);
        for (int k = 0; k < 3; ++k)
            configure (*knobs[k], selectedBand * 3 + k);
    }

    void refresh()
    {
        const bool on = engine.isMasterEffectOn (effect);
        onButton.setLabel (on ? "On" : "Off");
        onButton.setLed (on ? ShepherdColours::green.darker (0.3f) : ShepherdColours::control);
        for (auto* knob : knobs)
            if (! knob->isMouseButtonDown())
                knob->setValue (engine.getMasterEffectValue (effect, specs[(size_t) (int) knob->getProperties()["index"]].id), juce::dontSendNotification);
        if (eq != nullptr)
        {
            eq->setEffectOn (on);
            eq->setBands (MasterEffects::getEqBands (engine));
        }
        if (limiter != nullptr)
        {
            limiter->setEffectOn (on);
            limiter->setThreshold (engine.getMasterEffectValue (effect, "threshold"));
        }
    }

    void timerCallback() override
    {
        refresh();
        if (limiter != nullptr)
            limiter->setReduction (engine.getLimiterReductionForDisplay());
    }

    TrackAudioEngine& engine;
    const juce::String effect;
    const std::vector<EffectParameterSpec> specs;
    const juce::Colour accent = ShepherdColours::white;
    ShepherdLookAndFeel lookAndFeel { juce::LookAndFeel_V4::getMidnightColourScheme() };
    juce::Label title;
    LedButton onButton;
    std::unique_ptr<EqVisualization> eq;
    std::unique_ptr<LimiterVisualization> limiter;
    juce::ComboBox bandBox;
    juce::OwnedArray<juce::Slider> knobs;
    juce::OwnedArray<juce::Label> knobLabels;
    int selectedBand = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterEffectEditor)
};


/** The small view of a master effect in the master strip; a tap opens its editor in a callout. */
class MasterEffectThumbnail : public juce::Component
{
public:
    MasterEffectThumbnail (TrackAudioEngine& engineToUse, const juce::String& effectToShow)
        : engine (engineToUse), effect (effectToShow)
    {
        if (effect == "eq")
            view = std::make_unique<EqVisualization> (ShepherdColours::white);
        else
            view = std::make_unique<LimiterVisualization> (ShepherdColours::white);
        view->setCompact (true);
        view->setInterceptsMouseClicks (false, false);
        addAndMakeVisible (*view);
    }

    void update()
    {
        view->setEffectOn (engine.isMasterEffectOn (effect));
        if (auto* eq = dynamic_cast<EqVisualization*> (view.get()))
            eq->setBands (MasterEffects::getEqBands (engine));
        else if (auto* limiter = dynamic_cast<LimiterVisualization*> (view.get()))
        {
            limiter->setThreshold (engine.getMasterEffectValue (effect, "threshold"));
            limiter->setReduction (engine.getLimiterReductionForDisplay());
        }
    }

    void resized() override { view->setBounds (getLocalBounds()); }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! e.mouseWasDraggedSinceMouseDown())
            openEditor();
    }

    void openEditor()
    {
        // In the app's main component (the mixer's parent), as its other popups
        auto* sheet = findParentComponentOfClass<BottomSheet>();
        auto* parent = sheet != nullptr && sheet->getParentComponent() != nullptr ? sheet->getParentComponent() : getTopLevelComponent();
        auto editor = std::make_unique<MasterEffectEditor> (engine, effect);
        juce::CallOutBox::launchAsynchronously (std::move (editor), parent->getLocalArea (this, getLocalBounds()), parent);
    }

private:
    TrackAudioEngine& engine;
    const juce::String effect;
    std::unique_ptr<FxVisualization> view;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterEffectThumbnail)
};
