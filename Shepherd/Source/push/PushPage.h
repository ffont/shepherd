/*
  ==============================================================================

    PushPage.h

    A page of the Push: what its encoders, upper and lower rows, pads and
    other buttons do, and what the display shows, while it is open. Pages
    don't use the app's window, so that the Push works without a screen: the
    menus, the confirmations, the text entry, Setup, the device chain...
    (see PushPages.h). ShepherdUI keeps a stack of them: the top one is the
    one shown, closing it shows the one below.

    The display is drawn by Push2DisplayRenderer: the upper row's labels at
    the top, the knobs' titles and values below them (if the page has knobs),
    then the page's own drawing (draw), and the lower row's labels at the
    bottom (the track names if the page doesn't use the lower row).

    Pages change the session only with actions (Sequencer::performAction).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "PushDisplay.h"
#include "ShepherdWidgets.h"


/** A button of a row (or a menu item): its label on the display and its colour on the Push. */
struct PushButtonInfo
{
    juce::String label;
    juce::Colour colour = ShepherdColours::black;  // Black: off (and no label drawn)
    bool pulse = false;
    bool highlighted = false;  // Drawn inverted on the display (selected)
};

class PushPage
{
public:
    virtual ~PushPage() = default;

    /** Closes the page (set by ShepherdUI when it opens it). */
    std::function<void()> close;

    // Encoders 0..7 ---------------------------------------------------------------------------------------------------
    virtual std::array<PushDisplay::KnobInfo, 8> getKnobs() { return {}; }
    virtual void knobIncrement (int /*knob*/, int /*increment*/) {}
    virtual void knobTouched (int /*knob*/, bool /*touched*/) {}
    /** A Push 3's jog wheel turned: true if the page used it (its press is the button Push2::jogPress). */
    virtual bool jogIncrement (int /*increment*/) { return false; }

    // Upper and lower rows --------------------------------------------------------------------------------------------
    virtual std::array<PushButtonInfo, 8> getUpperRow() { return {}; }
    virtual void upperRowPressed (int /*index*/) {}
    /** Whether the page uses the lower row (otherwise it selects tracks, and the display shows their names). */
    virtual bool usesLowerRow() const { return false; }
    virtual std::array<PushButtonInfo, 8> getLowerRow() { return {}; }
    virtual void lowerRowPressed (int /*index*/) {}

    // Pads (rows from the top) ----------------------------------------------------------------------------------------
    virtual bool usesPads() const { return false; }
    virtual std::array<std::array<BottomSheet::PadLed, 8>, 8> getPads() { return {}; }
    virtual void padPressed (int /*column*/, int /*row*/, int /*velocity*/, bool /*longPress*/) {}

    // Other buttons ---------------------------------------------------------------------------------------------------
    /** A button of the Push (CC): true if the page handled it (then nothing else does). */
    virtual bool buttonPressed (int /*cc*/, bool /*shift*/) { return false; }
    /** The colour of a button the page uses (false: as without the page). */
    virtual bool getButtonColour (int /*cc*/, juce::Colour& /*colour*/) { return false; }

    // Display ---------------------------------------------------------------------------------------------------------
    /** Draws the page on the 960x160 display, over the knobs (if any) and under the rows' labels. */
    virtual void draw (juce::Graphics& /*g*/) {}
    /** Whether the frames change by themselves (e.g. a playhead or meters). */
    virtual bool isAnimating() const { return false; }
    /** Called at 30 Hz while it is the page shown (e.g. to close itself if what it shows is gone). */
    virtual void update() {}
};


/** Drawing helpers for the pages (the display's parts: 8 of 120 pixels, as the encoders). */
namespace PushDrawing
{
    constexpr float partWidth = 120.0f;
    constexpr float displayWidth = 960.0f, displayHeight = 160.0f;
    constexpr float upperRowHeight = 18.0f, lowerRowTop = 140.0f;

    inline void text (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, float size, juce::Colour colour,
                      juce::Justification justification = juce::Justification::centredLeft, bool bold = false)
    {
        g.setColour (colour);
        g.setFont (juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain)));
        g.drawText (text, area, justification, true);
    }

    /** A waveform (peaks 0..1, one per column) in an area, mirrored around its centre. Columns from dimFrom on (and
        before dimTo... ) can be drawn in another colour: the part outside the clip. */
    inline void waveform (juce::Graphics& g, const std::vector<float>& peaks, juce::Rectangle<float> area, juce::Colour colour,
                          juce::Range<float> lit = { 0.0f, 1.0f }, juce::Colour dimColour = juce::Colours::transparentBlack)
    {
        if (peaks.empty())
            return;
        const float columnWidth = area.getWidth() / (float) peaks.size();
        for (size_t i = 0; i < peaks.size(); ++i)
        {
            const float position = ((float) i + 0.5f) / (float) peaks.size();
            g.setColour (lit.contains (position) ? colour : dimColour);
            const float h = juce::jmax (0.5f, juce::jlimit (0.0f, 1.0f, peaks[i]) * area.getHeight() * 0.5f);
            g.fillRect (area.getX() + (float) i * columnWidth, area.getCentreY() - h, juce::jmax (1.0f, columnWidth - 0.5f), 2.0f * h);
        }
    }
}
