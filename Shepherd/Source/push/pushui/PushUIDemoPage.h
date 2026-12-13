/*
  ==============================================================================

    PushUIDemoPage.h

    A page made with the plugins' helper (client/ShepherdPushUI.h), inside
    Shepherd: any plugin gets it with SHEPHERD_DEBUG_PUSH_UI=demo (Shepherd
    draws everything from the declarations) or demo-drawn (the page draws
    all the regions itself, with its own drawing and Shepherd's widgets). To
    try device pages without a plugin that has one.

    demo: knobs 1-4 are the plugin's first parameters, 5-8 the page's own
    values; upper row buttons choose a mode, the lower row's first button
    shows a menu, the second asks for a text, the third a confirmation.
    demo-drawn: the same, drawn by the page, with a list (scrolled by knob 8)
    and a tile grid (the jog wheel), both kept by Shepherd.

  ==============================================================================
*/

#pragma once

#include "client/ShepherdPushUI.h"


class PushUIDemoPage : public shepherd::pushui::PushUIPage
{
public:
    PushUIDemoPage (juce::AudioProcessor& processorToUse, bool drawnToUse) : processor (processorToUse), drawn (drawnToUse) {}

    juce::String getName() override { return drawn ? "Demo (drawn)" : "Demo"; }

    void getLayout (shepherd::pushui::Layout& layout) override
    {
        using namespace shepherd::pushui;
        const auto& parameters = processor.getParameters();
        for (int k = 0; k < 4; ++k)
            if (k < parameters.size())
                layout.knobs[k].parameter = k;  // Shepherd shows and turns them
        for (int k = 4; k < 8; ++k)
        {
            auto& knob = layout.knobs[k];
            knob.title = "VALUE " + std::to_string (k - 3);
            knob.value = values[(size_t) k - 4];
            knob.valueText = std::to_string (juce::roundToInt (values[(size_t) k - 4] * 100.0f)) + "%";
            knob.bipolar = k == 5;
        }
        const char* modes[] = { "Mode A", "Mode B", "Mode C" };
        for (int i = 0; i < 3; ++i)
            layout.upperRow[i + 1] = { modes[i], i == mode ? 0xffff8c00u : 0xff5a5a5au, i == mode, false };
        layout.lowerRow[0] = { "Menu", 0xffffffffu, false, false };
        layout.lowerRow[1] = { "Text", 0xffffffffu, false, false };
        layout.lowerRow[2] = { "Confirm", 0xffffffffu, false, false };
        layout.lowerRow[7] = { textValue.toStdString(), 0xff00b294u, false, false };
        layout.usesLowerRow = true;
        layout.regions = drawn ? (regionUpperLabels | regionBody | regionLowerLabels) : 0;
        if (drawn)
        {
            ListDeclaration sounds;
            sounds.id = 1;
            sounds.x = 720.0f; sounds.y = 22.0f; sounds.width = 236.0f; sounds.height = 90.0f;
            sounds.encoder = 7;
            sounds.items.push_back ({ "Sounds", 0, false, true });
            for (const char* name : { "Kick", "Snare", "Hat", "Clap", "Tom", "Ride", "Crash", "Perc", "Shaker", "Cowbell" })
                sounds.items.push_back ({ name, 0, std::string (name) == chosenSound.toStdString() });
            sounds.selected = 1;
            layout.lists.push_back (sounds);
            ListDeclaration tiles;
            tiles.id = 2;
            tiles.x = 486.0f; tiles.y = 76.0f; tiles.width = 228.0f; tiles.height = 40.0f;
            tiles.columns = 4;
            tiles.rowHeight = 20.0f;
            tiles.encoder = -1;
            const uint32_t colours[] = { 0xffff8c00, 0xfffff100, 0xff00b294, 0xffbad80a, 0xffe81123, 0xffec008c, 0xff68217a, 0xff00188f };
            for (int i = 0; i < 12; ++i)
                tiles.items.push_back ({ std::to_string (i + 1), colours[i % 8] });
            layout.lists.push_back (tiles);
        }
    }

    void paint (juce::Graphics& g, shepherd::pushui::PushCanvas& c) override
    {
        using namespace shepherd::pushui;
        if (! drawn)
        {
            // Over the knobs Shepherd draws: a line under them
            c.text ({ 6.0f, 118.0f, 600.0f, 16.0f }, "Demo page  |  mode " + juce::String (mode + 1) + "  |  " + lastEvent, 12.0f, PushCanvas::role (roleDimText));
            return;
        }
        Layout layout;
        getLayout (layout);
        // Own drawing: a gradient background and a moving shape
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff101830), 0.0f, 0.0f, juce::Colour (0xff301018), 960.0f, 160.0f, false));
        g.fillAll();
        g.setColour (juce::Colours::white.withAlpha (0.15f));
        g.fillEllipse (480.0f + 300.0f * (values[0] - 0.5f), 40.0f, 80.0f, 80.0f);
        // Shepherd's widgets: labels, knobs, sliders, a list, a meter, text
        for (int i = 1; i < 7; ++i)
            c.upperLabel (c.upperLabelArea (i + 1), layout.upperRow[i]);
        for (int i = 0; i < 8; ++i)
            c.lowerLabel (c.lowerLabelArea (i), layout.lowerRow[i]);
        const auto& parameters = processor.getParameters();
        for (int k = 0; k < 2 && k < parameters.size(); ++k)
        {
            Knob knob;
            knob.title = parameters[k]->getName (14).toUpperCase().toStdString();
            knob.valueText = parameters[k]->getCurrentValueAsText().toStdString();
            knob.value = parameters[k]->getValue();
            c.knob (c.part (k, 22.0f), knob);
        }
        for (int k = 2; k < 4 && k < parameters.size(); ++k)
            c.slider (c.part (k, 26.0f, 112.0f).reduced (20.0f, 0.0f), parameters[k]->getValue(), true, PushCanvas::role (roleTrack), false,
                      parameters[k]->getName (8), parameters[k]->getCurrentValueAsText());
        c.meter ({ 466.0f, 30.0f, 8.0f, 80.0f }, values[2]);
        c.slider (c.part (4, 30.0f, 70.0f).withWidth (230.0f).reduced (8.0f, 0.0f), values[0], false, PushCanvas::role (roleAccent), false, "VALUE 1",
                  juce::String (juce::roundToInt (values[0] * 100.0f)) + "%");
        c.list (1);
        c.list (2);
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (13.0f));
        g.drawText ("Drawn by the page  |  " + lastEvent, juce::Rectangle<float> (6.0f, 118.0f, 700.0f, 18.0f), juce::Justification::centredLeft);
    }

    void knobTurned (int knob, int increment, uint32_t modifiers) override
    {
        if (knob >= 4)
        {
            const float step = (modifiers & shepherd::pushui::modShift) != 0 ? 0.001f : 0.01f;
            values[(size_t) knob - 4] = juce::jlimit (0.0f, 1.0f, values[(size_t) knob - 4] + step * (float) increment);
        }
    }

    void buttonPressed (int row, int index, bool, uint32_t) override
    {
        using namespace shepherd::pushui;
        lastEvent = (row == rowUpper ? "upper " : "lower ") + juce::String (index + 1);
        if (row == rowUpper && index >= 1 && index <= 3)
            mode = index - 1;
        if (row == rowLower && index == 0)
            showMenu (1, "Demo menu", { { "First", 1 }, { "Second", 2, mode == 1 }, { "More", 0, false, false, { { "Third", 3 }, { "Fourth", 4 } } } });
        if (row == rowLower && index == 1)
            askText (2, "Demo text", textValue, { "One", "Two" });
        if (row == rowLower && index == 2)
            confirm (3, "Reset the demo values?", "Reset");
    }

    void listEvent (int listId, int index, bool pressed) override
    {
        lastEvent = "list " + juce::String (listId) + ": " + juce::String (index) + (pressed ? " pressed" : "");
        const char* names[] = { "Sounds", "Kick", "Snare", "Hat", "Clap", "Tom", "Ride", "Crash", "Perc", "Shaker", "Cowbell" };
        if (listId == 1 && juce::isPositiveAndBelow (index, 11))
            chosenSound = names[index];
    }

    void requestResult (int requestId, bool cancelled, int index, const juce::String& text) override
    {
        if (cancelled)
            return;
        if (requestId == 1)
            notify ("Menu item " + juce::String (index));
        if (requestId == 2)
            textValue = text;
        if (requestId == 3)
            values = { 0.5f, 0.5f, 0.5f, 0.5f };
    }

private:
    juce::AudioProcessor& processor;
    bool drawn;
    int mode = 0;
    std::array<float, 4> values { 0.5f, 0.5f, 0.3f, 0.0f };
    juce::String textValue { "Text" }, lastEvent { "(no event yet)" }, chosenSound { "Kick" };
};
