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
    enum class Icon { none, source, modulators };
    Icon icon = Icon::none;    // Drawn left of the label (upper row): the source (a keyboard), the modulators (a wave)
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
    /** True: the page gets its pads' presses and releases (padDown, padUp) instead of taps and long presses. */
    virtual bool wantsPadPressesAndReleases() const { return false; }
    virtual void padDown (int /*column*/, int /*row*/, int /*velocity*/) {}
    virtual void padUp (int /*column*/, int /*row*/) {}

    // Other buttons ---------------------------------------------------------------------------------------------------
    /** A button of the Push (CC): true if the page handled it (then nothing else does). */
    virtual bool buttonPressed (int /*cc*/, bool /*shift*/) { return false; }
    /** A button released (any; the rows' too). */
    virtual void buttonReleased (int /*cc*/) {}
    /** The colour of a button the page uses (false: as without the page). */
    virtual bool getButtonColour (int /*cc*/, juce::Colour& /*colour*/) { return false; }
    /** Back (Left, or a Push 3's jog wheel moved left): true if the page went back inside itself (a submenu, a device
        of the chain); otherwise ShepherdUI closes it if it is a nested panel. Upper row button 1 of nested panels is
        Back too (each page handles that one). */
    virtual bool goBack() { return false; }
    /** False for pages that use Left themselves (the text page's cursor). */
    virtual bool backWithLeft() const { return true; }

    // Display ---------------------------------------------------------------------------------------------------------
    /** The parts of the display that the page draws itself (or of DisplayRegion), instead of Shepherd: the upper row's
        labels, the body (the knobs) or the lower row's labels (or the track names). */
    enum DisplayRegion { upperLabelsRegion = 1, bodyRegion = 2, lowerLabelsRegion = 4 };
    virtual int getRegionsDrawnByPage() { return 0; }
    /** Draws the page on the 960x160 display, over the knobs (if any) and under the rows' labels (unless the page
        draws them, see getRegionsDrawnByPage). */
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

    /** The area of a part (0..7) of the display, between two heights. */
    inline juce::Rectangle<float> part (int index, float top = 0.0f, float bottom = displayHeight)
    {
        return { partWidth * (float) index, top, partWidth, bottom - top };
    }

    /** An upper row button's label (as Shepherd's pages): a dark box, inverted (in its colour) if highlighted. The
        area is a part's top row (see upperLabelArea). */
    inline void upperLabel (juce::Graphics& g, juce::Rectangle<float> area, const PushButtonInfo& button)
    {
        if (button.label.isEmpty())
            return;
        area = area.reduced (2.0f, 0.0f).withHeight (juce::jmin (15.0f, area.getHeight()));
        const bool coloured = button.colour.getSaturation() > 0.1f && button.colour.getBrightness() > 0.3f;
        g.setColour (button.highlighted ? (coloured ? button.colour : ShepherdColours::white) : juce::Colour (0xff171717));
        g.fillRect (area);
        g.setColour (button.highlighted ? ShepherdColours::black : ShepherdColours::white);
        g.setFont (juce::Font (juce::FontOptions (12.0f)));
        if (button.icon == PushButtonInfo::Icon::none)
        {
            g.drawText (button.label, area, juce::Justification::centred, true);
            return;
        }
        // The icon left of the label, both centred
        const float textWidth = juce::jmin (area.getWidth() - 22.0f, juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), button.label));
        auto content = area.withSizeKeepingCentre (textWidth + 18.0f, area.getHeight());
        auto icon = content.removeFromLeft (14.0f).withSizeKeepingCentre (14.0f, 9.0f);
        content.removeFromLeft (4.0f);
        if (button.icon == PushButtonInfo::Icon::source)
        {
            // A keyboard: three white keys, two black ones
            g.drawRect (icon, 1.0f);
            for (int k = 1; k < 3; ++k)
                g.fillRect (icon.getX() + icon.getWidth() * (float) k / 3.0f - 0.5f, icon.getY(), 1.0f, icon.getHeight());
            for (int k = 1; k < 3; ++k)
                g.fillRect (icon.getX() + icon.getWidth() * (float) k / 3.0f - 1.5f, icon.getY(), 3.0f, icon.getHeight() * 0.6f);
        }
        else
        {
            // A wave
            juce::Path wave;
            for (int i = 0; i <= 16; ++i)
            {
                const juce::Point<float> point (icon.getX() + icon.getWidth() * (float) i / 16.0f,
                                                icon.getCentreY() - std::sin ((float) i / 16.0f * juce::MathConstants<float>::twoPi) * icon.getHeight() * 0.5f);
                i == 0 ? wave.startNewSubPath (point) : wave.lineTo (point);
            }
            g.strokePath (wave, juce::PathStrokeType (1.3f));
        }
        g.drawText (button.label, content, juce::Justification::centredLeft, true);
    }
    inline juce::Rectangle<float> upperLabelArea (int index) { return part (index, 0.0f, upperRowHeight); }

    /** A lower row button's label (as the track names): in its colour, inverted if highlighted. */
    inline void lowerLabel (juce::Graphics& g, juce::Rectangle<float> area, const PushButtonInfo& button)
    {
        if (button.label.isEmpty())
            return;
        const auto colour = button.colour == ShepherdColours::black ? ShepherdColours::white : button.colour;
        if (button.highlighted)
        {
            g.setColour (colour);
            g.fillRect (area);
        }
        const float fontSize = std::round (area.getHeight() * 0.8f);
        g.setColour (button.highlighted ? ShepherdColours::black : colour);
        g.setFont (juce::Font (juce::FontOptions (fontSize)));
        g.drawText (button.label, area.withTrimmedLeft (4.0f), juce::Justification::centredLeft, false);
    }
    inline juce::Rectangle<float> lowerLabelArea (int index) { return part (index, lowerRowTop, displayHeight); }

    /** Marks at the values (0..1) modulation gives a bar (a slider, or a knob drawn as a bar). */
    inline void modulationMarks (juce::Graphics& g, juce::Rectangle<float> bar, const std::vector<float>& values, bool vertical)
    {
        for (const auto value : values)
        {
            const float v = juce::jlimit (0.0f, 1.0f, value);
            const auto mark = vertical ? juce::Rectangle<float> (bar.getX() - 2.0f, bar.getBottom() - bar.getHeight() * v - 1.5f, bar.getWidth() + 4.0f, 3.0f)
                                       : juce::Rectangle<float> (bar.getX() + bar.getWidth() * v - 1.5f, bar.getY() - 2.0f, 3.0f, bar.getHeight() + 4.0f);
            g.setColour (ShepherdColours::black);
            g.fillRect (mark.expanded (1.0f));
            g.setColour (ShepherdColours::white);
            g.fillRect (mark);
        }
    }

    /** A knob as Shepherd's pages draw it, in an area as wide as a part (120) from the knob's top: its title, a round
        knob or a bar (if it has a position) and its value. Other widths scale it. */
    inline void knob (juce::Graphics& g, juce::Rectangle<float> area, const PushDisplay::KnobInfo& knob)
    {
        if (knob.title.isEmpty())
            return;
        juce::Graphics::ScopedSaveState saved (g);
        const float scale = area.getWidth() / partWidth;
        g.addTransform (juce::AffineTransform::scale (scale).translated (area.getX(), area.getY()));
        g.setColour (ShepherdColours::white);
        g.setFont (juce::Font (juce::FontOptions (displayHeight / 12.0f)));
        if (knob.round)
        {
            // The title, a round knob (an arc from 7 to 5 o'clock, lit up to the value) and the value under it
            g.drawText (knob.title, juce::Rectangle<float> (3.0f, 4.0f, partWidth - 6.0f, 18.0f), juce::Justification::centred, true);
            // (the arc's gap is at the bottom: its centre a little lower than the middle, so it looks centred)
            const juce::Point<float> centre (partWidth * 0.5f, 52.0f);
            const float radius = 24.0f, start = -2.36f, end = 2.36f;
            juce::Path track, lit;
            track.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, start, end, true);
            g.setColour (ShepherdColours::control);
            g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            const auto angleOf = [&] (float position) { return start + (end - start) * juce::jlimit (0.0f, 1.0f, position); };
            if (knob.position >= 0.0f)
            {
                // Lit from the start (bipolar: from the top) to the value
                const float angle = angleOf (knob.position), from = knob.bipolar ? 0.0f : start;
                lit.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
                g.setColour (knob.colour);
                g.strokePath (lit, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.drawLine (juce::Line<float> (centre, centre.getPointOnCircumference (radius - 8.0f, angle)), 1.75f);
                // Modulation: a thin arc from the value to a single modulated value, and a dot at each
                if (knob.modulation.size() == 1)
                {
                    const float to = angleOf (knob.modulation[0]);
                    juce::Path modulated;
                    modulated.addCentredArc (centre.x, centre.y, radius + 5.5f, radius + 5.5f, 0.0f, juce::jmin (angle, to), juce::jmax (angle, to), true);
                    g.setColour (knob.colour.brighter (0.6f).withAlpha (0.8f));
                    g.strokePath (modulated, juce::PathStrokeType (1.5f));
                }
            }
            for (const auto value : knob.modulation)
            {
                const auto dot = centre.getPointOnCircumference (radius, angleOf (value));
                g.setColour (ShepherdColours::black);
                g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (dot));
                g.setColour (ShepherdColours::white);
                g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (dot));
            }
            g.setColour (knob.colour);
            g.setFont (juce::Font (juce::FontOptions (15.0f)));
            g.drawText (knob.value, juce::Rectangle<float> (3.0f, 76.0f, partWidth - 6.0f, 18.0f), juce::Justification::centred, true);
            return;
        }
        g.drawText (knob.title, juce::Rectangle<float> (3.0f, 6.0f, partWidth - 6.0f, 18.0f), juce::Justification::centredLeft, true);
        g.setColour (knob.colour);
        g.setFont (juce::Font (juce::FontOptions (displayHeight / 8.0f)));
        g.drawText (knob.value, juce::Rectangle<float> (3.0f, 26.0f, partWidth - 6.0f, 24.0f), juce::Justification::centredLeft, true);
        if (knob.position >= 0.0f)
        {
            const juce::Rectangle<float> bar (4.0f, 60.0f, partWidth - 8.0f, 4.0f);
            g.setColour (ShepherdColours::control);
            g.fillRect (bar);
            g.setColour (knob.colour);
            const float value = juce::jlimit (0.0f, 1.0f, knob.position), from = knob.bipolar ? 0.5f : 0.0f;
            g.fillRect (bar.getX() + bar.getWidth() * juce::jmin (from, value), bar.getY(), juce::jmax (1.0f, bar.getWidth() * std::abs (value - from)), bar.getHeight());
            modulationMarks (g, bar, knob.modulation, false);
        }
    }

    /** A slider: a bar (horizontal or vertical) lit up to the value (bipolar: from the middle), with an optional
        label above it (or left of it) and a value text. */
    inline void slider (juce::Graphics& g, juce::Rectangle<float> area, float value, bool vertical, juce::Colour colour,
                        bool bipolar = false, const juce::String& label = {}, const juce::String& valueText = {},
                        const std::vector<float>& modulation = {})
    {
        value = juce::jlimit (0.0f, 1.0f, value);
        auto bar = area;
        g.setFont (juce::Font (juce::FontOptions (12.0f)));
        if (vertical)
        {
            if (label.isNotEmpty())
            {
                g.setColour (ShepherdColours::white);
                g.drawText (label, bar.removeFromTop (15.0f), juce::Justification::centred, true);
            }
            if (valueText.isNotEmpty())
            {
                g.setColour (colour);
                g.drawText (valueText, bar.removeFromBottom (15.0f), juce::Justification::centred, true);
            }
            bar = bar.withSizeKeepingCentre (juce::jmin (10.0f, bar.getWidth()), bar.getHeight());
            g.setColour (ShepherdColours::control);
            g.fillRect (bar);
            g.setColour (colour);
            const float from = bipolar ? 0.5f : 0.0f;
            const float y1 = bar.getBottom() - bar.getHeight() * juce::jmax (from, value), y2 = bar.getBottom() - bar.getHeight() * juce::jmin (from, value);
            g.fillRect (bar.getX(), y1, bar.getWidth(), juce::jmax (1.0f, y2 - y1));
            modulationMarks (g, bar, modulation, true);
            return;
        }
        if (label.isNotEmpty() || valueText.isNotEmpty())
        {
            auto top = bar.removeFromTop (juce::jmin (16.0f, bar.getHeight() * 0.5f));
            g.setColour (ShepherdColours::white);
            g.drawText (label, top, juce::Justification::centredLeft, true);
            g.setColour (colour);
            g.drawText (valueText, top, juce::Justification::centredRight, true);
        }
        bar = bar.withSizeKeepingCentre (bar.getWidth(), juce::jmin (6.0f, bar.getHeight()));
        g.setColour (ShepherdColours::control);
        g.fillRect (bar);
        g.setColour (colour);
        const float from = bipolar ? 0.5f : 0.0f;
        const float x1 = bar.getX() + bar.getWidth() * juce::jmin (from, value), x2 = bar.getX() + bar.getWidth() * juce::jmax (from, value);
        g.fillRect (x1, bar.getY(), juce::jmax (1.0f, x2 - x1), bar.getHeight());
        modulationMarks (g, bar, modulation, false);
    }

    /** A level meter (0..1): green, then yellow and red near the top. */
    inline void meter (juce::Graphics& g, juce::Rectangle<float> area, float level, bool vertical = true)
    {
        level = juce::jlimit (0.0f, 1.0f, level);
        g.setColour (ShepherdColours::control);
        g.fillRect (area);
        const auto colour = level > 0.9f ? ShepherdColours::red : level > 0.7f ? ShepherdColours::yellow : ShepherdColours::green;
        g.setColour (colour);
        if (vertical)
            g.fillRect (area.withTop (area.getBottom() - area.getHeight() * level));
        else
            g.fillRect (area.withWidth (area.getWidth() * level));
    }

    /** A row of a list: selected rows inverted, checked ones green with a mark, headers dim. */
    inline void listRow (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& label, bool selected, bool checked = false, bool header = false)
    {
        if (selected)
        {
            g.setColour (ShepherdColours::white);
            g.fillRect (area);
        }
        const float size = juce::jmin (14.0f, area.getHeight() * 0.8f);
        g.setColour (selected ? ShepherdColours::black : header ? ShepherdColours::grayLight : checked ? ShepherdColours::green : ShepherdColours::white);
        g.setFont (juce::Font (juce::FontOptions (size, header ? juce::Font::bold : juce::Font::plain)));
        g.drawText ((checked ? "* " : "") + label, area.reduced (4.0f, 0.0f), juce::Justification::centredLeft, true);
    }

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
