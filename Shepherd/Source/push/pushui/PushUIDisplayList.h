/*
  ==============================================================================

    PushUIDisplayList.h

    A plugin's page as Shepherd has it (PushUIProtocol.h): the last frame's
    layout and display list, and the glyphs and images the plugin sent (kept
    until the page is opened again, or the plugin releases them). Draws the
    display list on the Push's display: the graphics commands, and Shepherd's
    widgets with PushDrawing (as Shepherd's own pages).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <map>
#include "PushUIProtocol.h"


class PushUIDisplayList
{
public:
    /** Forgets everything (the page is opened again: the plugin sends its glyphs and images again). */
    void reset();
    /** A frame from the plugin (a Frame message's object). */
    void applyFrame (const shepherd::pushui::Object& frame);

    bool hasFrame() const { return frameReceived; }
    uint32_t getRevision() const { return revision; }
    const shepherd::pushui::Layout& getLayout() const { return layout; }

    /** Draws the display list. trackColour: the colour of colour 0 and of roleTrack. drawList: draws a list or tile
        grid of the layout (by its id), where the display list has it. */
    void draw (juce::Graphics& g, juce::Colour trackColour, const std::function<void (juce::Graphics&, int)>& drawList = nullptr) const;
    /** An image the plugin sent (an invalid image if there is none with that id). */
    juce::Image getImage (int64_t id) const { const auto it = images.find (id); return it != images.end() ? it->second : juce::Image(); }

    /** A colour of the protocol (ARGB or a style role). */
    static juce::Colour resolve (uint32_t colour, juce::Colour trackColour, juce::Colour fallback = juce::Colours::white);
    /** Shepherd's style, for Open. */
    static shepherd::pushui::Style makeStyle (juce::Colour trackColour);

private:
    void drawWidget (juce::Graphics& g, const shepherd::pushui::Object& command, juce::Colour trackColour) const;

    shepherd::pushui::List commands;
    shepherd::pushui::Layout layout;
    std::map<int64_t, juce::Path> glyphs;
    std::map<int64_t, juce::Image> images;
    uint32_t revision = 0;
    bool frameReceived = false;
};
