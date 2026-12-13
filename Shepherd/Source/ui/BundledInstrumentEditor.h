#pragma once

#include <JuceHeader.h>
#include "BundledInstruments.h"

class BundledInstrumentEditor final : public juce::Component, private juce::Timer
{
public:
    using ParameterChange = std::function<void (int, float)>;
    using ProgramChange = std::function<void (int)>;

    static bool supports (const juce::PluginDescription& description)
    {
        const auto kind = BundledInstruments::kindOf (description);
        return (kind != BundledInstruments::Kind::none && kind != BundledInstruments::Kind::soundFont)
            || (description.pluginFormatName == "Shepherd" && description.fileOrIdentifier == "shepherd:circuit-mono");
    }

    BundledInstrumentEditor (juce::AudioPluginInstance& instrument, const juce::PluginDescription& description,
                             ParameterChange parameterChange, ProgramChange programChange)
        : processor (instrument), kind (BundledInstruments::kindOf (description))
    {
        using Kind = BundledInstruments::Kind;
        switch (kind)
        {
            case Kind::fmSix:           groups = {{ "ALGORITHM", { 0, 3 }, 0xff8fcfe7 }, { "PERFORMANCE", { 1, 2, 4 }, 0xff92dbc2 }}; break;
            case Kind::macroOscillator: groups = {{ "OSCILLATOR MODEL", { 0, 1, 2, 3 }, 0xffc7adff }, { "AMP CONTOUR", { 4, 5, 6, 7 }, 0xff88dac1 }}; break;
            case Kind::daisyDrums:      groups = {{ "KICK · MIDI 36", { 0, 1, 2 }, 0xffedac82 }, { "SNARE · MIDI 38", { 3, 4, 5 }, 0xfff0a8b8 },
                                                   { "HI-HAT · MIDI 42 / 46", { 6, 7 }, 0xff8ed7db }}; break;
            default:                    groups = {{ "OSCILLATORS", { 7, 6 }, 0xffe6aa73 }, { "LADDER FILTER", { 0, 1, 2 }, 0xff7bd2bf },
                                                   { "AMP CONTOUR", { 3, 4, 5 }, 0xffb5acff }}; break;
        }

        for (const auto& group : groups)
            for (const auto index : group.indices)
            {
                auto* parameter = processor.getParameters()[index];
                auto& control = controls.emplace_back();
                control.index = index;
                const auto accent = juce::Colour (group.accent);
                auto name = parameter->getName (32);
                if (kind == Kind::daisyDrums)
                    name = name.replace ("Kick ", "").replace ("Snare ", "").replace ("Hat ", "");
                control.label = std::make_unique<juce::Label> (juce::String(), name);
                control.label->setJustificationType (juce::Justification::centred);
                control.label->setColour (juce::Label::textColourId, juce::Colour (0xffe2e8ee));
                addAndMakeVisible (*control.label);
                const auto steps = parameter->getNumSteps();
                if (parameter->isDiscrete() && steps > 1 && steps <= 64)
                {
                    control.selector = std::make_unique<juce::ComboBox>();
                    for (int step = 0; step < steps; ++step)
                        control.selector->addItem (parameter->getText ((float) step / (float) (steps - 1), 32), step + 1);
                    control.selector->onChange = [selector = control.selector.get(), index, steps, parameterChange]
                    {
                        if (selector->getSelectedId() > 0)
                            parameterChange (index, (float) (selector->getSelectedId() - 1) / (float) (steps - 1));
                    };
                    addAndMakeVisible (*control.selector);
                }
                else
                {
                    control.knob = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
                    auto* knob = control.knob.get();
                    knob->setRange (0.0, 1.0, 0.001);
                    knob->setTextBoxStyle (juce::Slider::TextBoxBelow, true, 66, 21);
                    knob->textFromValueFunction = [] (double value) { return juce::String (juce::roundToInt (value * 100.0)) + "%"; };
                    knob->updateText();
                    knob->setColour (juce::Slider::rotarySliderFillColourId, accent);
                    knob->setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff475565));
                    knob->setColour (juce::Slider::thumbColourId, juce::Colour (0xffeff8fb));
                    knob->setColour (juce::Slider::textBoxTextColourId, accent);
                    knob->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
                    knob->setDoubleClickReturnValue (true, parameter->getDefaultValue());
                    knob->onValueChange = [knob, index, parameterChange] { parameterChange (index, (float) knob->getValue()); };
                    addAndMakeVisible (*knob);
                }
            }

        if (kind == Kind::fmSix)
        {
            for (int i = 0; i < processor.getNumPrograms(); ++i)
                programs.addItem (processor.getProgramName (i), i + 1);
            programs.onChange = [this, programChange]
            {
                if (programs.getSelectedId() > 0)
                    programChange (programs.getSelectedId() - 1);
            };
            addAndMakeVisible (programs);
        }
        setSize (740, 330);
        timerCallback();
        startTimerHz (24);
    }

    void resized() override
    {
        programs.setBounds (getLocalBounds().removeFromTop (68).removeFromRight (228).reduced (14, 17));
        size_t index = 0;
        for (size_t group = 0; group < groups.size(); ++group)
        {
            auto row = groupBounds (group).reduced (9).withTrimmedTop (34).withTrimmedBottom (63);
            const auto width = row.getWidth() / (int) groups[group].indices.size();
            for (size_t i = 0; i < groups[group].indices.size(); ++i)
            {
                auto column = row.removeFromLeft (width).reduced (2, 0);
                auto& control = controls[index++];
                control.label->setBounds (column.removeFromTop (26));
                if (control.knob != nullptr)
                    control.knob->setBounds (column.withSizeKeepingCentre (juce::jmin (column.getWidth(), 94), juce::jmin (column.getHeight(), 115)));
                else
                    control.selector->setBounds (column.withSizeKeepingCentre (column.getWidth(), 34));
            }
        }
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff101820));
        g.setColour (juce::Colour (0xfff2f6fa));
        g.setFont (juce::Font (juce::FontOptions (29.0f, juce::Font::bold)));
        g.drawText (processor.getName(), 22, 10, getWidth() - 250, 48, juce::Justification::centredLeft);
        for (size_t i = 0; i < groups.size(); ++i)
        {
            const auto& group = groups[i];
            const auto panel = groupBounds (i).toFloat();
            const auto accent = juce::Colour (group.accent);
            g.setColour (juce::Colour (0xff202d39).interpolatedWith (accent, 0.07f));
            g.fillRoundedRectangle (panel, 9.0f);
            g.setColour (accent.withAlpha (0.33f));
            g.drawRoundedRectangle (panel, 9.0f, 1.0f);
            g.setColour (accent);
            g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
            g.drawText (group.title, panel.withHeight (38.0f).reduced (14.0f, 0.0f), juce::Justification::centredLeft);
            drawGraph (g, panel.withTop (panel.getBottom() - 62.0f).reduced (13.0f, 9.0f), accent, i);
        }
    }

private:
    struct Group { juce::String title; std::vector<int> indices; uint32_t accent; };
    struct Control
    {
        int index = 0;
        std::unique_ptr<juce::Label> label;
        std::unique_ptr<juce::Slider> knob;
        std::unique_ptr<juce::ComboBox> selector;
    };

    juce::Rectangle<int> groupBounds (size_t index) const
    {
        const int width = (getWidth() - 32) / (int) groups.size();
        return { 16 + width * (int) index, 67, width - 8, juce::jmax (0, getHeight() - 84) };
    }

    float value (int index) const { return processor.getParameters()[index]->getValue(); }

    void drawGraph (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour accent, size_t i) const
    {
        using Kind = BundledInstruments::Kind;
        g.setColour (juce::Colour (0xff121c26));
        g.fillRoundedRectangle (area, 4.0f);
        area = area.reduced (8.0f, 4.0f);
        if (kind == Kind::fmSix && i == 0)
        {
            const auto routes = BundledInstruments::getFmRouting (juce::roundToInt (value (0) * 31.0f));
            const auto step = area.getWidth() / 6.0f;
            const auto y = area.getCentreY() + 4.0f;
            auto x = [&] (size_t op) { return area.getX() + (0.5f + (float) op) * step; };
            g.setColour (accent.withAlpha (0.5f));
            for (size_t op = 0; op < 6; ++op)
            {
                if (routes[op].output)
                    g.drawLine (x (op), y, x (op), area.getBottom(), 1.2f);
                for (size_t input = 0; input < op; ++input)
                    if ((routes[op].inputs & (1u << input)) != 0)
                    {
                        juce::Path wire;
                        wire.startNewSubPath (x (input), y);
                        wire.cubicTo (x (input), area.getY() - 5, x (op), area.getY() - 5, x (op), y);
                        g.strokePath (wire, juce::PathStrokeType (1.3f));
                    }
            }
            g.drawLine (x (0), area.getBottom(), x (5), area.getBottom(), 1.2f);
            for (size_t op = 0; op < 6; ++op)
            {
                const auto node = juce::Rectangle<float> (24.0f, 18.0f).withCentre ({ x (op), y });
                g.setColour (routes[op].output ? accent : juce::Colour (0xff374c5f));
                g.fillRoundedRectangle (node, 3.0f);
                if (routes[op].feedback && value (3) > 0.0f)
                {
                    g.setColour (accent);
                    g.drawRoundedRectangle (node.expanded (2.0f), 4.0f, 1.0f);
                }
                g.setColour (routes[op].output ? juce::Colour (0xff101820) : accent);
                g.drawText (juce::String (6 - (int) op), node, juce::Justification::centred);
            }
            return;
        }

        juce::Path curve;
        for (int point = 0; point <= 96; ++point)
        {
            const auto t = (float) point / 96.0f;
            float y = 0.5f;
            if (kind == Kind::daisyDrums)
            {
                const int tuning = (int) i * 3;
                y += 0.43f * std::sin (t * (18.0f + 32.0f * (float) i) * (1.0f + value (tuning)))
                    * std::exp (-t * (9.0f - 6.0f * value (tuning + 1)));
            }
            else if (kind == Kind::none && i == 1)
            {
                const auto cutoff = 0.12f + value (0) * 0.74f;
                const auto offset = (t - cutoff) * 16.0f;
                y = 0.14f + 0.55f / (1.0f + std::exp (offset)) + value (1) * 0.26f * std::exp (-offset * offset);
            }
            else if (i == 0)
            {
                const auto phase = t * juce::MathConstants<float>::twoPi * 2.0f;
                if (kind == Kind::none)
                {
                    const auto shape = juce::roundToInt (value (7) * 3.0f);
                    const auto p = t * 2.0f - std::floor (t * 2.0f);
                    y += 0.32f * (shape == 0 ? 1.0f - 4.0f * std::abs (p - 0.5f)
                                      : shape == 1 ? 2.0f * p - 1.0f : p < (shape == 2 ? 0.5f : 0.25f) ? 1.0f : -1.0f);
                    y += 0.09f * value (6) * std::sin (phase * 0.5f);
                }
                else
                    y += 0.27f * std::sin (phase + value (3) * std::sin (phase * 2.0f))
                        + 0.15f * value (1) * std::sin (phase * (2.0f + value (2) * 3.0f));
            }
            else
            {
                const auto attack = 0.04f + 0.44f * (kind == Kind::none ? value (3) : kind == Kind::fmSix ? value (2) * 0.45f : value (4));
                const auto decay = kind == Kind::none ? value (4) : kind == Kind::fmSix ? value (2) : value (5);
                const auto sustain = kind == Kind::none ? value (5) * 0.8f : 0.0f;
                y = 0.06f + 0.86f * (t < attack ? t / attack : sustain + (1.0f - sustain) * std::exp (-(t - attack) * (8.0f - decay * 6.8f)));
            }
            const auto x = area.getX() + t * area.getWidth(), pixel = area.getBottom() - y * area.getHeight();
            if (point == 0) curve.startNewSubPath (x, pixel); else curve.lineTo (x, pixel);
        }
        g.setColour (accent);
        g.strokePath (curve, juce::PathStrokeType (1.6f));
    }

    void timerCallback() override
    {
        bool changed = false;
        for (const auto& control : controls)
        {
            const auto current = value (control.index);
            if (control.knob != nullptr && ! control.knob->isMouseButtonDown())
            {
                changed |= (float) control.knob->getValue() != current;
                control.knob->setValue (current, juce::dontSendNotification);
            }
            if (control.selector != nullptr && ! control.selector->isPopupActive())
            {
                const int id = 1 + juce::roundToInt (current * (control.selector->getNumItems() - 1));
                changed |= id != control.selector->getSelectedId();
                control.selector->setSelectedId (id, juce::dontSendNotification);
            }
        }
        if (programs.isVisible() && ! programs.isPopupActive())
            programs.setSelectedId (processor.getCurrentProgram() + 1, juce::dontSendNotification);
        if (changed || isMouseOver (true))
            repaint();
    }

    juce::AudioPluginInstance& processor;
    BundledInstruments::Kind kind;
    std::vector<Group> groups;
    std::vector<Control> controls;
    juce::ComboBox programs;
};
