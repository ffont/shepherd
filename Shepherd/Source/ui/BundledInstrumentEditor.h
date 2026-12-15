/*
  ==============================================================================

    BundledInstrumentEditor.h

    The editor of the bundled instruments (FM Six, Macro Oscillator, Macro
    Drums) and Ladder Synth: their presets, and all their controls, a row per
    page of BundledInstruments::getControlPages (the pages of the Push), in
    groups with a graph (drawControlGraph, which the Push page draws too).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "BundledInstruments.h"
#include "ShepherdWidgets.h"

class BundledInstrumentEditor final : public juce::Component, private juce::Timer
{
public:
    using ParameterChange = std::function<void (int, float)>;
    using ShowPresets = std::function<void (juce::Component& button)>;  // The host's preset menu, at the button

    static bool supports (const juce::PluginDescription& description)
    {
        const auto kind = BundledInstruments::kindOf (description);
        return (kind != BundledInstruments::Kind::none && kind != BundledInstruments::Kind::soundFont)
            || BundledInstruments::isLadderSynth (description);
    }

    /** Whether a parameter's text is only its normalised value (a plain parameter: shown as a percentage instead). */
    static bool isPlain (juce::AudioProcessorParameter& parameter)
    {
        const auto text = parameter.getText (0.37f, 16);
        return text.containsOnly ("0123456789.-") && std::abs (text.getFloatValue() - 0.37f) < 0.006f;
    }

    /** A parameter's name without its page's prefix: "Pad 3 Timbre" on page "Pad 3" (Macro Drums), "Op 2 Rate 1" on
        page "Op 2 Env" (FM Six). */
    static juce::String withoutNumberedPrefix (const juce::String& name, const juce::String& page)
    {
        for (const juce::String prefix : { "Pad ", "Op " })
            if (name.startsWith (prefix))
            {
                const auto number = name.substring (prefix.length()).upToFirstOccurrenceOf (" ", false, false);
                const auto own = prefix + number;
                if (number.containsOnly ("0123456789") && name.length() > own.length() + 1 && (page == own || page.startsWith (own + " ")))
                    return name.substring (own.length() + 1);
            }
        return name;
    }

    /** The graph of a group of controls (value: a parameter's normalised value), in area. */
    static void drawControlGraph (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour accent,
                                  const BundledInstruments::ControlGroup& group, const std::function<float (int)>& value,
                                  float stroke = 1.6f)
    {
        using Graph = BundledInstruments::ControlGroup::Graph;
        const auto& p = group.graphParameters;
        auto at = [&value] (int index, float fallback) { return index >= 0 ? juce::jlimit (0.0f, 1.0f, value (index)) : fallback; };
        if (group.graph == Graph::none)
            return;
        if (group.graph == Graph::fmRouting)
        {
            const auto routes = BundledInstruments::getFmRouting (juce::roundToInt (at (p[0], 0.0f) * 31.0f));
            const auto step = area.getWidth() / 6.0f;
            const auto nodeHeight = juce::jmin (18.0f, area.getHeight() * 0.4f);
            const auto y = area.getBottom() - nodeHeight * 0.5f - 6.0f;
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
                        const auto bend = juce::jmax (area.getY(), y - nodeHeight - 3.0f * (float) (op - input));
                        wire.cubicTo (x (input), bend, x (op), bend, x (op), y);
                        g.strokePath (wire, juce::PathStrokeType (1.3f));
                    }
            }
            g.drawLine (x (0), area.getBottom(), x (5), area.getBottom(), 1.2f);
            for (size_t op = 0; op < 6; ++op)
            {
                const auto node = juce::Rectangle<float> (juce::jmin (24.0f, step - 4.0f), nodeHeight).withCentre ({ x (op), y });
                g.setColour (routes[op].output ? accent : accent.withAlpha (0.25f));
                g.fillRoundedRectangle (node, 3.0f);
                if (routes[op].feedback && at (p[1], 0.0f) > 0.0f)
                {
                    g.setColour (accent);
                    g.drawRoundedRectangle (node.expanded (2.0f), 4.0f, 1.0f);
                }
                g.setColour (routes[op].output ? juce::Colours::black : accent);
                g.setFont (juce::Font (juce::FontOptions (11.0f)));
                g.drawText (juce::String (6 - (int) op), node, juce::Justification::centred);
            }
            return;
        }

        juce::Path curve;
        auto plot = [&] (auto shape)
        {
            for (int point = 0; point <= 96; ++point)
            {
                const auto t = (float) point / 96.0f;
                const auto pixel = area.getBottom() - juce::jlimit (0.0f, 1.0f, shape (t)) * area.getHeight();
                point == 0 ? curve.startNewSubPath (area.getX() + t * area.getWidth(), pixel) : curve.lineTo (area.getX() + t * area.getWidth(), pixel);
            }
        };
        switch (group.graph)
        {
            case Graph::waveform:
            {
                // Two periods of the waveform (triangle, saw, square, pulse)
                const auto shape = juce::roundToInt (at (p[0], 1.0f / 3.0f) * 3.0f);
                plot ([shape] (float t)
                {
                    const auto phase = t * 2.0f - std::floor (t * 2.0f);
                    const float wave = shape == 0 ? 1.0f - 4.0f * std::abs (phase - 0.5f)
                                     : shape == 1 ? 2.0f * phase - 1.0f
                                     : phase < (shape == 2 ? 0.5f : 0.25f) ? 1.0f : -1.0f;
                    return 0.5f + 0.42f * wave;
                });
                break;
            }
            case Graph::panelWave:
            {
                // Two periods of a panel waveform: triangle, shark tooth, saw, square, wide and narrow rectangles
                const auto shape = juce::roundToInt (at (p[0], 0.4f) * 5.0f);
                plot ([shape] (float t)
                {
                    const auto phase = t * 2.0f - std::floor (t * 2.0f);
                    const float wave = shape == 0 ? 1.0f - 4.0f * std::abs (phase - 0.5f)
                                     : shape == 1 ? (phase < 0.5f ? 4.0f * phase - 1.0f : 1.0f - 2.0f * (phase - 0.5f) * 2.0f)
                                     : shape == 2 ? 2.0f * phase - 1.0f
                                     : phase < (shape == 3 ? 0.5f : shape == 4 ? 0.3f : 0.15f) ? 1.0f : -1.0f;
                    return 0.5f + 0.42f * wave;
                });
                break;
            }
            case Graph::macroWave:
            {
                const auto model = juce::roundToInt (at (p[0], 0.0f) * 23.0f);
                plot ([&] (float t)
                {
                    const auto phase = t * juce::MathConstants<float>::twoPi * (float) (2 + model % 3);
                    return 0.5f + 0.27f * std::sin (phase + at (p[3], 0.5f) * std::sin (phase * 2.0f))
                                + 0.15f * at (p[1], 0.5f) * std::sin (phase * (2.0f + at (p[2], 0.5f) * 3.0f));
                });
                break;
            }
            case Graph::filter:
            {
                const auto cutoff = 0.12f + at (p[0], 0.5f) * 0.74f, resonance = at (p[1], 0.0f);
                plot ([&] (float t)
                {
                    const auto offset = (t - cutoff) * 16.0f;
                    return 0.14f + 0.55f / (1.0f + std::exp (offset)) + resonance * 0.3f * std::exp (-offset * offset);
                });
                break;
            }
            case Graph::envelope:
            {
                // Attack, decay to the sustain (if it has one), held, then the release (if it has one)
                const auto attack = 0.02f + 0.3f * at (p[0], 0.0f);
                const auto decay = 0.03f + 0.35f * at (p[1], 0.4f);
                const auto sustain = p[2] >= 0 ? at (p[2], 0.5f) : 0.0f;
                const auto release = p[3] >= 0 ? 0.03f + 0.3f * at (p[3], 0.4f) : 0.0f;
                const auto releaseStart = p[3] >= 0 ? 1.0f - release : 1.0f;
                plot ([=] (float t)
                {
                    if (t < attack)
                        return 0.05f + 0.9f * t / attack;
                    const auto held = sustain + (1.0f - sustain) * std::exp (-(t - attack) * 4.0f / decay);
                    if (t < releaseStart)
                        return 0.05f + 0.9f * held;
                    const auto atRelease = sustain + (1.0f - sustain) * std::exp (-(releaseStart - attack) * 4.0f / decay);
                    return 0.05f + 0.9f * atRelease * std::exp (-(t - releaseStart) * 4.0f / juce::jmax (0.01f, release));
                });
                break;
            }
            case Graph::dx7Envelope:
            {
                // A DX7 envelope (4 rates then 4 levels, from p[0]): from level 4 to levels 1, 2 and 3 (held while the
                // note is), then back to level 4. A rate of 99 is the fastest
                const auto first = p[0];
                std::array<float, 4> times {}, levels {};
                for (int i = 0; i < 4; ++i)
                {
                    times[(size_t) i] = 0.02f + 0.3f * (1.0f - at (first + i, 1.0f));
                    levels[(size_t) i] = at (first + 4 + i, 0.0f);
                }
                const auto hold = 0.2f;
                const auto total = times[0] + times[1] + times[2] + hold + times[3];
                plot ([=] (float t)
                {
                    auto x = t * total, from = levels[3];
                    for (const auto [time, to] : { std::pair (times[0], levels[0]), std::pair (times[1], levels[1]),
                                                    std::pair (times[2], levels[2]), std::pair (hold, levels[2]),
                                                    std::pair (times[3], levels[3]) })
                    {
                        if (x <= time)
                            return 0.05f + 0.9f * (from + (to - from) * x / time);
                        x -= time;
                        from = to;
                    }
                    return 0.05f + 0.9f * levels[3];
                });
                break;
            }
            case Graph::none:
            case Graph::fmRouting:
                break;
        }
        g.setColour (accent.withAlpha (0.2f));
        g.drawHorizontalLine (juce::roundToInt (area.getCentreY()), area.getX(), area.getRight());
        g.setColour (accent);
        g.strokePath (curve, juce::PathStrokeType (stroke));
    }

    ~BundledInstrumentEditor() override { setLookAndFeel (nullptr); }

    BundledInstrumentEditor (juce::AudioPluginInstance& instrument, const juce::PluginDescription& description,
                             ParameterChange parameterChange, ShowPresets showPresets)
        : processor (instrument), pages (BundledInstruments::getControlPages (description))
    {
        setLookAndFeel (&lookAndFeel);
        for (size_t page = 0; page < pages.size(); ++page)
            for (const auto& group : pages[page].groups)
                for (const auto index : group.parameters)
                {
                    auto* parameter = processor.getParameters()[index];
                    auto& control = controls.emplace_back();
                    control.index = index;
                    control.page = (int) page;
                    const auto accent = juce::Colour (group.colour);
                    auto name = parameter->getName (32);
                    // Without the group's name ("Osc 1 Range" in OSC 1: "Range")
                    for (const juce::String prefix : { "Osc 1 ", "Osc 2 ", "Osc 3 ", "Noise ", "Filter ", "LFO " })
                        if (name.startsWith (prefix) && group.name.startsWithIgnoreCase (prefix.trim()) && name.length() > prefix.length())
                            name = name.substring (prefix.length());
                    name = withoutNumberedPrefix (name, pages[page].name);
                    control.label = std::make_unique<juce::Label> (juce::String(), name);
                    control.label->setJustificationType (juce::Justification::centred);
                    control.label->setFont (juce::Font (juce::FontOptions (12.5f)));
                    control.label->setMinimumHorizontalScale (0.7f);
                    control.label->setColour (juce::Label::textColourId, juce::Colour (0xffe2e8ee));
                    addAndMakeVisible (*control.label);
                    const auto steps = parameter->getNumSteps();
                    if (parameter->isDiscrete() && steps > 1 && steps <= 64)
                    {
                        control.selector = std::make_unique<juce::ComboBox>();
                        control.selector->setJustificationType (juce::Justification::centred);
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
                        // The parameter's own text (0 to 10, semitones...), or a percentage if it is only its 0..1 value
                        knob->textFromValueFunction = [parameter] (double value)
                        {
                            return isPlain (*parameter) ? juce::String (juce::roundToInt (value * 100.0)) + "%" : parameter->getText ((float) value, 16);
                        };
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

        // The preset chosen; its menu (factory and user presets) is the host's
        programs.onClick = [this, showPresets] { if (showPresets) showPresets (programs); };
        addAndMakeVisible (programs);
        // A page a row (in two columns, if it has more than 3 pages), or with many pages, tabs (a page each, as Macro
        // Drums' pads, or the pages with the same tab name, as FM Six's operators) and the tab chosen
        for (size_t page = 0; page < pages.size(); ++page)
        {
            const auto name = pages[page].tab.isNotEmpty() ? pages[page].tab : juce::String ((int) page + 1);
            if (tabNames.isEmpty() || tabNames[tabNames.size() - 1] != name || ! tabbed())
                tabNames.add (name);
            const int tab = tabNames.size() - 1;
            pageTab.push_back (tab);
            pageSlot.push_back ((int) std::count (pageTab.begin(), pageTab.end(), tab) - 1);
            maxPagesInTab = juce::jmax (maxPagesInTab, pageSlot.back() + 1);
        }
        if (tabbed())
        {
            for (int index = 0; index < tabNames.size(); ++index)
            {
                auto& tab = *tabs.add (new juce::TextButton (tabNames[index]));
                const auto first = (size_t) std::distance (pageTab.begin(), std::find (pageTab.begin(), pageTab.end(), index));
                tab.setClickingTogglesState (false);
                tab.setConnectedEdges (juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight);  // (Less margin for the text)
                tab.setColour (juce::TextButton::buttonOnColourId, juce::Colour (pages[first].groups.front().colour));
                tab.setColour (juce::TextButton::textColourOnId, juce::Colour (0xff101820));
                tab.onClick = [this, index] { showTab (index); };
                addAndMakeVisible (tab);
            }
        }
        rows = ((tabbed() ? maxPagesInTab : (int) juce::jmax ((size_t) 1, pages.size())) + columns() - 1) / columns();
        setSize (columnWidth * columns(), headerHeight + (tabbed() ? tabsHeight : 0) + rowHeight * rows + 16);  // Its size by default
        if (tabbed())
            showTab (0);
        timerCallback();
        startTimerHz (24);
    }

    void resized() override
    {
        programs.setBounds (getLocalBounds().removeFromTop (headerHeight).removeFromRight (240).reduced (12, 11));
        if (tabbed())
        {
            auto strip = getLocalBounds().withTrimmedTop (headerHeight).removeFromTop (tabsHeight).reduced (16, 0);
            for (auto* tab : tabs)
                tab->setBounds (strip.removeFromLeft (strip.getWidth() / juce::jmax (1, tabs.size() - tabs.indexOf (tab))).reduced (1, 4));
        }
        size_t index = 0;
        for (size_t page = 0; page < pages.size(); ++page)
            for (size_t group = 0; group < pages[page].groups.size(); ++group)
            {
                const auto& parameters = pages[page].groups[group].parameters;
                auto row = groupBounds (page, group).reduced (7).withTrimmedTop (titleHeight).withTrimmedBottom (graphHeight (page, group));
                // Menus a bit wider than knobs (their text)
                float weights = 0.0f;
                for (size_t i = 0; i < parameters.size(); ++i)
                    weights += controls[index + i].selector != nullptr ? 1.35f : 1.0f;
                const auto unit = (float) row.getWidth() / weights;
                for (size_t i = 0; i < parameters.size(); ++i)
                {
                    auto& control = controls[index++];
                    auto column = row.removeFromLeft (juce::roundToInt (unit * (control.selector != nullptr ? 1.35f : 1.0f))).reduced (2, 0);
                    control.label->setBounds (column.removeFromTop (18));
                    if (control.knob != nullptr)
                        control.knob->setBounds (column.withSizeKeepingCentre (juce::jmin (column.getWidth(), 84), juce::jmin (column.getHeight(), 100)));
                    else
                        control.selector->setBounds (column.withSizeKeepingCentre (column.getWidth(), 28));
                }
            }
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff101820));
        g.setColour (juce::Colour (0xfff2f6fa));
        g.setFont (juce::Font (juce::FontOptions (24.0f, juce::Font::bold)));
        g.drawText (processor.getName(), 18, 6, getWidth() - 260, headerHeight - 8, juce::Justification::centredLeft);
        for (size_t page = 0; page < pages.size(); ++page)
            for (size_t i = 0; i < pages[page].groups.size(); ++i)
            {
                if (tabbed() && pageTab[page] != shownTab)
                    continue;
                const auto& group = pages[page].groups[i];
                const auto panel = groupBounds (page, i).toFloat();
                const auto accent = juce::Colour (group.colour);
                g.setColour (juce::Colour (0xff202d39).interpolatedWith (accent, 0.07f));
                g.fillRoundedRectangle (panel, 9.0f);
                g.setColour (accent.withAlpha (0.33f));
                g.drawRoundedRectangle (panel, 9.0f, 1.0f);
                g.setColour (accent);
                g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
                g.drawText (group.name, panel.withHeight ((float) titleHeight + 6.0f).reduced (12.0f, 0.0f), juce::Justification::centredLeft);
                if (const int height = graphHeight (page, i); height > 0)
                {
                    auto area = panel.withTop (panel.getBottom() - (float) height).reduced (10.0f, 6.0f);
                    g.setColour (juce::Colour (0xff121c26));
                    g.fillRoundedRectangle (area, 4.0f);
                    drawControlGraph (g, area.reduced (8.0f, 4.0f), accent, group, [this] (int index) { return value (index); });
                }
            }
    }

private:
    struct Control
    {
        int index = 0, page = 0;
        std::unique_ptr<juce::Label> label;
        std::unique_ptr<juce::Slider> knob;
        std::unique_ptr<juce::ComboBox> selector;
    };
    // The default size of a column and a row; at other sizes the columns and rows share the editor (rows at least
    // minimumRowHeight)
    static constexpr int headerHeight = 50, rowHeight = 184, columnWidth = 580, titleHeight = 24, minimumRowHeight = 150;
    int rows = 1;
    int currentRowHeight() const
    {
        return juce::jmax (minimumRowHeight, (getHeight() - headerHeight - (tabbed() ? tabsHeight : 0) - 16) / juce::jmax (1, rows));
    }
    int columns() const { return tabbed() ? (maxPagesInTab > 1 ? 2 : 1) : pages.size() > 3 ? 2 : 1; }
    static constexpr int tabsHeight = 34;
    bool tabbed() const { return pages.size() > 8; }
    void showTab (int tab)
    {
        shownTab = tab;
        for (int i = 0; i < tabs.size(); ++i)
            tabs[i]->setToggleState (i == tab, juce::dontSendNotification);
        for (auto& control : controls)
            for (juce::Component* c : { (juce::Component*) control.label.get(), (juce::Component*) control.knob.get(), (juce::Component*) control.selector.get() })
                if (c != nullptr)
                    c->setVisible (pageTab[(size_t) control.page] == tab);
        resized();
        repaint();
    }

    /** A group's panel: the groups of a page share its row, in proportion to their controls. */
    juce::Rectangle<int> groupBounds (size_t page, size_t group) const
    {
        const auto& groups = pages[page].groups;
        int total = 0, before = 0;
        for (size_t i = 0; i < groups.size(); ++i)
        {
            const int count = (int) groups[i].parameters.size() + 1;
            total += count;
            if (i < group)
                before += count;
        }
        const int slot = tabbed() ? pageSlot[page] : (int) page;
        const int column = slot % columns(), row = slot / columns();
        const int top = headerHeight + (tabbed() ? tabsHeight : 0);
        // The columns share the width, with the same gap (8) between them as between groups
        const int width = (getWidth() - 32 + 8) / columns(), left = 16 + column * width;
        const int x = left + width * before / total;
        const int w = width * ((int) groups[group].parameters.size() + 1) / total;
        const int height = currentRowHeight();
        return { x, top + height * row, w - 8, height - 10 };
    }
    int graphHeight (size_t page, size_t group) const
    {
        return pages[page].groups[group].graph == BundledInstruments::ControlGroup::Graph::none ? 0 : 46;
    }

    float value (int index) const { return processor.getParameters()[index]->getValue(); }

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
        // The preset, with a "*" once a control changed
        const auto label = presetLabel ? presetLabel() : juce::String();
        if (const auto text = (label.isNotEmpty() ? label : juce::String ("Presets")) + juce::String::fromUTF8 ("  \u25be"); programs.getButtonText() != text)
            programs.setButtonText (text);
        if (changed || isMouseOver (true))
            repaint();
    }

    juce::AudioPluginInstance& processor;
    std::vector<BundledInstruments::ControlPage> pages;
    std::vector<Control> controls;
public:
    std::function<juce::String()> presetLabel;  // The preset chosen, with " *" if modified (set by the host)
private:
    juce::OwnedArray<juce::TextButton> tabs;
    juce::StringArray tabNames;
    std::vector<int> pageTab, pageSlot;  // Each page's tab, and its place in it
    int shownTab = 0, maxPagesInTab = 0;
    juce::TextButton programs;
    /** Smaller text in menus and values, so the controls fit. */
    struct CompactLookAndFeel : ShepherdLookAndFeel
    {
        juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::Font (juce::FontOptions (12.5f)); }
        juce::Font getPopupMenuFont() override { return juce::Font (juce::FontOptions (14.0f)); }
        juce::Font getTextButtonFont (juce::TextButton&, int height) override { return juce::Font (juce::FontOptions (juce::jmin (14.0f, (float) height * 0.55f))); }
        void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
        {
            label.setBounds (1, 1, box.getWidth() - 20, box.getHeight() - 2);
            label.setFont (getComboBoxFont (box));
            label.setMinimumHorizontalScale (0.75f);
        }
    } lookAndFeel;
};
