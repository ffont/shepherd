/*
  ==============================================================================

    ShepherdWidgets.cpp

  ==============================================================================
*/

#include "ShepherdWidgets.h"
#if JUCE_MAC || JUCE_IOS
 #include <mach/mach.h>
#endif

using namespace ShepherdUIHelpers;

//==============================================================================
// EncoderKnob

EncoderKnob::EncoderKnob()
{
    style.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    style.setColour (juce::Slider::rotarySliderOutlineColourId, ShepherdColours::control);
}

void EncoderKnob::setDisplay (float newPosition, juce::Colour newColour, bool isActive)
{
    if (newPosition == position && newColour == colour && isActive == active)
        return;
    position = newPosition;
    colour = newColour;
    active = isActive;
    repaint();
}

void EncoderKnob::paint (juce::Graphics& g)
{
    // Drawn as the JUCE rotary sliders (like the knobs of the track panel)
    const auto bounds = getLocalBounds().reduced (2);
    const float startAngle = juce::MathConstants<float>::pi * 1.2f, endAngle = juce::MathConstants<float>::pi * 2.8f;
    const auto fill = ! active ? ShepherdColours::control : colour == ShepherdColours::white ? ShepherdColours::orange : colour;
    style.setColour (juce::Slider::rotarySliderFillColourId, position >= 0.0f ? fill : juce::Colours::transparentBlack);
    style.setColour (juce::Slider::thumbColourId, active ? ShepherdColours::white : ShepherdColours::grayDark);
    // Endless (no position): the thumb turns with the increments, stopping at the ends (it doesn't wrap around)
    const float drawnPosition = position >= 0.0f ? position : turned;
    getLookAndFeel().drawRotarySlider (g, bounds.getX(), bounds.getY(), bounds.getWidth(), bounds.getHeight(),
                                       juce::jlimit (0.0f, 1.0f, drawnPosition), startAngle, endAngle, style);
}

void EncoderKnob::mouseDown (const juce::MouseEvent& e)
{
    lastY = e.position.y;
    accumulated = 0.0f;
    dragged = false;
    longPressed = false;
    if (e.mods.isPopupMenu())
    {
        longPressed = true;  // A right click: as a long press (no tap, no turning)
        if (onLongPress)
            onLongPress();
        return;
    }
    if (onLongPress)
        startTimer ((int) (LedButton::longPressSeconds * 1000.0));
}

void EncoderKnob::timerCallback()
{
    stopTimer();
    if (dragged)
        return;
    longPressed = true;
    if (onLongPress)
        onLongPress();
}

void EncoderKnob::mouseDrag (const juce::MouseEvent& e)
{
    // Up increases, down decreases
    if (longPressed)
        return;
    accumulated += (lastY - e.position.y);
    lastY = e.position.y;
    if (e.getDistanceFromDragStart() > 4)
    {
        dragged = true;
        stopTimer();
    }
    while (std::abs (accumulated) >= pixelsPerStep)
    {
        const int increment = accumulated > 0.0f ? 1 : -1;
        accumulated -= (float) increment * pixelsPerStep;
        step (increment);
    }
}

void EncoderKnob::mouseUp (const juce::MouseEvent&)
{
    stopTimer();
    if (! dragged && ! longPressed && onTap)
        onTap();
}

void EncoderKnob::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    const float delta = (std::abs (wheel.deltaY) >= std::abs (wheel.deltaX) ? wheel.deltaY : wheel.deltaX) * (wheel.isReversed ? -1.0f : 1.0f);
    accumulated += delta * 60.0f;
    while (std::abs (accumulated) >= pixelsPerStep)
    {
        const int increment = accumulated > 0.0f ? 1 : -1;
        accumulated -= (float) increment * pixelsPerStep;
        step (increment);
    }
}

void EncoderKnob::step (int increment)
{
    turned = juce::jlimit (0.0f, 1.0f, turned + (float) increment / 32.0f);
    repaint();
    if (onIncrement)
        onIncrement (increment);
}

//==============================================================================
// LedButton

void LedButton::setLed (juce::Colour newColour, bool shouldPulse)
{
    if (! led.has_value() || *led != newColour || shouldPulse != pulse || shouldPulse)
    {
        led = newColour;
        pulse = shouldPulse;
        repaint();
    }
}

void LedButton::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat().reduced (1.5f);
    auto colour = led.value_or (ShepherdColours::control);
    if (pulse)
        colour = colour.withMultipliedBrightness (pulseAmount ((float) nowSeconds() * 2.0f));
    if (pressed)
        colour = colour.brighter (0.3f);
    g.setColour (colour);
    g.fillRoundedRectangle (bounds, 5.0f);
    const auto textColour = enabledLook ? labelColour : labelColour.withAlpha (0.35f);
    if (icon != Icon::none)
    {
        const auto subLabel = label.fromFirstOccurrenceOf ("\n", false, false);
        if (subLabel.isNotEmpty())
        {
            // The icon, and the second line of the label beside it (wide buttons) or below it
            auto area = bounds.reduced (4.0f, 4.0f);
            g.setFont (juce::Font (juce::FontOptions (juce::jlimit (9.0f, 12.0f, bounds.getHeight() * 0.3f), juce::Font::bold)));
            if (area.getWidth() > area.getHeight() * 1.6f)
            {
                const float size = area.getHeight() * 0.7f;
                const float textWidth = juce::jmin (area.getWidth() - size - 4.0f, juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), subLabel) + 2.0f);
                const float left = area.getCentreX() - (size + 4.0f + textWidth) * 0.5f;
                drawIcon (g, icon, juce::Rectangle<float> (left, area.getCentreY() - size * 0.5f, size, size), textColour);
                g.setColour (textColour);
                g.drawFittedText (subLabel, juce::Rectangle<float> (left + size + 4.0f, area.getY(), textWidth, area.getHeight()).toNearestInt(),
                                  juce::Justification::centredLeft, 1, 0.8f);
                return;
            }
            auto textArea = area.removeFromBottom (g.getCurrentFont().getHeight() + 1.0f);
            const float size = juce::jmin (area.getWidth(), area.getHeight()) * 0.75f;
            drawIcon (g, icon, juce::Rectangle<float> (size, size).withCentre (area.getCentre()), textColour);
            g.setColour (textColour);
            g.drawFittedText (subLabel, textArea.toNearestInt(), juce::Justification::centred, 1, 0.8f);
            return;
        }
        const float size = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        drawIcon (g, icon, juce::Rectangle<float> (size, size).withCentre (bounds.getCentre()), textColour);
        return;
    }
    if (progress >= 0.0f)
    {
        auto bar = bounds.reduced (5.0f, 0.0f).removeFromBottom (3.0f).translated (0.0f, -3.0f);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (bar, 1.5f);
        g.setColour (textColour.withAlpha (0.85f));
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, progress)), 1.5f);
    }
    auto labelArea = bounds.reduced (4.0f);
    if (badge.isNotEmpty())
    {
        g.setColour (textColour.withAlpha (0.75f));
        g.setFont (juce::Font (juce::FontOptions (juce::jlimit (9.0f, 11.0f, bounds.getHeight() * 0.2f))));
        const float badgeHeight = g.getCurrentFont().getHeight();
        g.drawText (badge, bounds.reduced (6.0f, progress >= 0.0f ? 8.0f : 4.0f).removeFromBottom (badgeHeight), juce::Justification::bottomRight, true);
        labelArea.removeFromBottom (badgeHeight * 0.5f);
    }
    g.setColour (textColour);
    g.setFont (juce::Font (juce::FontOptions (juce::jlimit (11.0f, 16.0f, bounds.getHeight() * 0.32f), juce::Font::bold)));
    g.drawFittedText (label, labelArea.toNearestInt(), juce::Justification::centred, 2);
}

void LedButton::drawIcon (juce::Graphics& g, Icon icon, juce::Rectangle<float> r, juce::Colour colour)
{
    g.setColour (colour);
    const float s = r.getWidth(), x = r.getX(), y = r.getY();
    const float stroke = juce::jmax (1.5f, s * 0.09f);
    auto px = [&] (float fx, float fy) { return juce::Point<float> (x + fx * s, y + fy * s); };
    switch (icon)
    {
        case Icon::play:
        {
            juce::Path p;
            p.addTriangle (px (0.2f, 0.08f), px (0.2f, 0.92f), px (0.92f, 0.5f));
            g.fillPath (p);
            break;
        }
        case Icon::stop:
            g.fillRoundedRectangle (r.reduced (s * 0.12f), s * 0.06f);
            break;
        case Icon::record:
            g.fillEllipse (r.reduced (s * 0.08f));
            break;
        case Icon::metronome:
        {
            // Two beats: the first one accented
            const float d = s * 0.42f;
            g.fillEllipse (juce::Rectangle<float> (d, d).withCentre (px (0.25f, 0.5f)));
            g.drawEllipse (juce::Rectangle<float> (d, d).withCentre (px (0.75f, 0.5f)).reduced (stroke * 0.5f), stroke);
            break;
        }
        case Icon::setup:
        {
            // A cog: teeth around a ring
            juce::Path p;
            const auto c = r.getCentre();
            const int teeth = 8;
            const float outer = s * 0.5f, inner = s * 0.37f;
            for (int i = 0; i < teeth * 4; ++i)
            {
                const float angle = juce::MathConstants<float>::twoPi * ((float) i - 0.5f) / (float) (teeth * 4);
                const float radius = (i % 4 == 0 || i % 4 == 1) ? outer : inner;
                const auto point = c.getPointOnCircumference (radius, angle);
                if (i == 0) p.startNewSubPath (point); else p.lineTo (point);
            }
            p.closeSubPath();
            p.addEllipse (juce::Rectangle<float> (s * 0.34f, s * 0.34f).withCentre (c));
            p.setUsingNonZeroWinding (false);
            g.fillPath (p);
            break;
        }
        case Icon::keys:
        {
            // A piano keyboard: 4 white keys and 3 black ones
            auto area = juce::Rectangle<float> (x - s * 0.15f, y + s * 0.12f, s * 1.3f, s * 0.76f);
            g.drawRect (area, stroke * 0.8f);
            const float keyWidth = area.getWidth() / 4.0f;
            for (int i = 1; i < 4; ++i)
            {
                const float kx = area.getX() + keyWidth * (float) i;
                g.drawLine (kx, area.getY(), kx, area.getBottom(), stroke * 0.6f);
                g.fillRect (juce::Rectangle<float> (kx - keyWidth * 0.3f, area.getY(), keyWidth * 0.6f, area.getHeight() * 0.58f));
            }
            break;
        }
        case Icon::undo:
        {
            // The usual undo arrow: pointing left, then turning back down to the left (a U turn)
            juce::Path p;
            p.startNewSubPath (px (0.3f, 0.3f));
            p.lineTo (px (0.62f, 0.3f));
            p.addArc (x + s * 0.4f, y + s * 0.3f, s * 0.48f, s * 0.48f, 0.0f, juce::MathConstants<float>::pi, false);
            p.lineTo (px (0.3f, 0.78f));
            g.strokePath (p, juce::PathStrokeType (stroke * 1.1f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            juce::Path head;
            head.addTriangle (px (0.02f, 0.3f), px (0.34f, 0.08f), px (0.34f, 0.52f));
            g.fillPath (head);
            break;
        }
        case Icon::redo:
        {
            // The undo arrow, mirrored
            juce::Graphics::ScopedSaveState saved (g);
            g.addTransform (juce::AffineTransform::scale (-1.0f, 1.0f, r.getCentreX(), r.getCentreY()));
            drawIcon (g, Icon::undo, r, colour);
            break;
        }
        case Icon::mixer:
        {
            // Three faders: their lines and knobs at different heights
            const float knobs[] = { 0.62f, 0.3f, 0.5f };
            for (int i = 0; i < 3; ++i)
            {
                const float fx = x + s * (0.18f + 0.32f * (float) i);
                g.drawLine (fx, y + s * 0.04f, fx, y + s * 0.96f, stroke * 0.7f);
                g.fillRoundedRectangle (juce::Rectangle<float> (s * 0.24f, s * 0.15f).withCentre ({ fx, y + s * knobs[i] }), stroke * 0.5f);
            }
            break;
        }
        case Icon::save:
        {
            // A floppy disk: its body, the shutter and the label
            juce::Path p;
            p.startNewSubPath (px (0.08f, 0.08f));
            p.lineTo (px (0.74f, 0.08f));
            p.lineTo (px (0.92f, 0.26f));
            p.lineTo (px (0.92f, 0.92f));
            p.lineTo (px (0.08f, 0.92f));
            p.closeSubPath();
            g.strokePath (p, juce::PathStrokeType (stroke, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
            g.fillRect (juce::Rectangle<float> (x + s * 0.26f, y + s * 0.08f, s * 0.4f, s * 0.24f));
            g.drawRect (juce::Rectangle<float> (x + s * 0.24f, y + s * 0.54f, s * 0.52f, s * 0.38f), stroke * 0.8f);
            break;
        }
        case Icon::freeze:
        {
            // A snowflake: three lines crossing, with small branches
            const auto c = r.getCentre();
            for (int i = 0; i < 6; ++i)
            {
                const float angle = juce::MathConstants<float>::pi * (float) i / 3.0f;
                const auto end = c.getPointOnCircumference (s * 0.48f, angle);
                g.drawLine ({ c, end }, stroke * 0.9f);
                const auto mid = c.getPointOnCircumference (s * 0.3f, angle);
                g.drawLine ({ mid, mid.getPointOnCircumference (s * 0.14f, angle - 0.8f) }, stroke * 0.8f);
                g.drawLine ({ mid, mid.getPointOnCircumference (s * 0.14f, angle + 0.8f) }, stroke * 0.8f);
            }
            break;
        }
        case Icon::plugin:
        {
            // A window with a knob and a slider (a plugin's UI)
            g.drawRoundedRectangle (r.reduced (s * 0.06f), stroke, stroke);
            g.drawLine (x + s * 0.06f, y + s * 0.26f, x + s * 0.94f, y + s * 0.26f, stroke * 0.8f);
            g.drawEllipse (juce::Rectangle<float> (s * 0.28f, s * 0.28f).withCentre (px (0.33f, 0.6f)), stroke * 0.8f);
            g.drawLine (x + s * 0.68f, y + s * 0.4f, x + s * 0.68f, y + s * 0.82f, stroke * 0.8f);
            break;
        }
        case Icon::doubleClip:
            g.setFont (juce::Font (juce::FontOptions (s * 0.8f, juce::Font::bold)));
            g.drawText (juce::CharPointer_UTF8 ("\xc3\x97" "2"), r.expanded (s * 0.3f, 0.0f), juce::Justification::centred, false);
            break;
        case Icon::deleteClip:
        {
            // A bin: lid, handle and the body with its lines
            g.fillRoundedRectangle (juce::Rectangle<float> (x + s * 0.1f, y + s * 0.14f, s * 0.8f, stroke), stroke * 0.4f);
            g.drawRoundedRectangle (juce::Rectangle<float> (x + s * 0.36f, y + s * 0.02f, s * 0.28f, s * 0.13f), stroke * 0.3f, stroke * 0.7f);
            juce::Path body;
            body.startNewSubPath (px (0.2f, 0.3f));
            body.lineTo (px (0.26f, 0.96f));
            body.lineTo (px (0.74f, 0.96f));
            body.lineTo (px (0.8f, 0.3f));
            g.strokePath (body, juce::PathStrokeType (stroke, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
            for (float fx : { 0.4f, 0.6f })
                g.drawLine (x + fx * s, y + s * 0.42f, x + fx * s, y + s * 0.82f, stroke * 0.7f);
            break;
        }
        case Icon::quantize:
        {
            // Notes snapped to the grid lines
            for (int i = 0; i < 3; ++i)
            {
                const float gx = x + s * (0.05f + 0.38f * (float) i);
                const float dash = s * 0.08f;
                for (float gy = y; gy < y + s; gy += dash * 2.0f)
                    g.drawLine (gx, gy, gx, juce::jmin (y + s, gy + dash), juce::jmax (1.0f, stroke * 0.45f));
            }
            g.fillRoundedRectangle (juce::Rectangle<float> (x + s * 0.05f, y + s * 0.12f, s * 0.3f, s * 0.2f), stroke * 0.3f);
            g.fillRoundedRectangle (juce::Rectangle<float> (x + s * 0.43f, y + s * 0.62f, s * 0.42f, s * 0.2f), stroke * 0.3f);
            g.fillRoundedRectangle (juce::Rectangle<float> (x + s * 0.81f, y + s * 0.37f, s * 0.3f, s * 0.2f), stroke * 0.3f);
            break;
        }
        case Icon::duplicate:
        {
            // Two overlapping clips: the copy in front
            const float side = s * 0.62f;
            g.drawRoundedRectangle (juce::Rectangle<float> (x + s * 0.06f, y + s * 0.06f, side, side), stroke * 0.8f, stroke);
            const auto front = juce::Rectangle<float> (x + s * 0.32f, y + s * 0.32f, side, side);
            g.fillRoundedRectangle (front, stroke * 0.8f);
            break;
        }
        case Icon::previous:
        case Icon::next:
        {
            // A chevron to the left (previous) or right (next)
            const bool left = icon == Icon::previous;
            juce::Path p;
            p.startNewSubPath (px (left ? 0.66f : 0.34f, 0.15f));
            p.lineTo (px (left ? 0.3f : 0.7f, 0.5f));
            p.lineTo (px (left ? 0.66f : 0.34f, 0.85f));
            g.strokePath (p, juce::PathStrokeType (stroke * 1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            break;
        }
        case Icon::expand:
        case Icon::collapse:
        {
            // A chevron up (expand) or down (collapse), under (or over) a line
            const bool up = icon == Icon::expand;
            juce::Path p;
            p.startNewSubPath (px (0.15f, up ? 0.72f : 0.4f));
            p.lineTo (px (0.5f, up ? 0.4f : 0.72f));
            p.lineTo (px (0.85f, up ? 0.72f : 0.4f));
            g.strokePath (p, juce::PathStrokeType (stroke * 1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.drawLine (x + s * 0.1f, y + s * (up ? 0.16f : 0.96f), x + s * 0.9f, y + s * (up ? 0.16f : 0.96f), stroke);
            break;
        }
        case Icon::none:
            break;
    }
}

void LedButton::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() && onRightClick != nullptr)
    {
        rightClicked = true;
        onRightClick();
        return;
    }
    rightClicked = false;
    press (true);
}
void LedButton::mouseUp (const juce::MouseEvent& e)
{
    if (dragging)
    {
        dragging = false;
        if (onDragged)
            onDragged ((float) e.getDistanceFromDragStartY(), true);
        return;
    }
    if (! rightClicked)
        release();
    rightClicked = false;
}

void LedButton::mouseDrag (const juce::MouseEvent& e)
{
    if (onDragged == nullptr || rightClicked)
        return;
    if (! dragging && std::abs (e.getDistanceFromDragStartY()) > 8)
    {
        // A drag, not a press: released without a tap
        dragging = true;
        longPressTriggered = true;
        release();
    }
    if (dragging)
        onDragged ((float) e.getDistanceFromDragStartY(), false);
}

void LedButton::press (bool byTouch)
{
    if (pressed)
        return;
    pressed = true;
    pressedByTouch = byTouch;
    longPressTriggered = false;
    pressTime = nowSeconds();
    repaint();
    if (onLongPress != nullptr || onTouchLongPress != nullptr)
        startTimer (50);
    if (onPressedChanged)
        onPressedChanged (true);
}

void LedButton::release()
{
    if (! pressed)
        return;
    stopTimer();
    pressed = false;
    repaint();
    if (onPressedChanged)
        onPressedChanged (false);
    if (! longPressTriggered && onTap)
        onTap();
}

void LedButton::cancelPress()
{
    longPressTriggered = true;
    dragging = false;
    release();
}

void LedButton::timerCallback()
{
    auto& callback = pressedByTouch && onTouchLongPress != nullptr ? onTouchLongPress : onLongPress;
    if (pressed && ! longPressTriggered && callback != nullptr && nowSeconds() - pressTime >= longPressSeconds)
    {
        longPressTriggered = true;
        stopTimer();
        callback();
    }
}

//==============================================================================
// TrackButton

void TrackButton::setTrack (const juce::String& newName, const juce::String& newOutput, juce::Colour newColour, bool isSelected, bool isMonitoring)
{
    if (newName == name && newOutput == output && newColour == colour && isSelected == selected && isMonitoring == monitoring)
        return;
    name = newName;
    output = newOutput;
    colour = newColour;
    selected = isSelected;
    monitoring = isMonitoring;
    repaint();
}

void TrackButton::setRecording (Recording newRecording, float newProgress, float newProgressStart)
{
    // Repainted continuously while cued (it glows)
    if (newRecording == recording && newProgress == progress && newProgressStart == progressStart && newRecording != Recording::cued)
        return;
    recording = newRecording;
    progress = newProgress;
    progressStart = newProgressStart;
    repaint();
}

void TrackButton::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat().reduced (1.5f);
    // Not selected: "inverted" (track colour background, black text). Selected: black with the track colour.
    const auto background = selected ? ShepherdColours::black : (pressed ? colour.brighter (0.2f) : colour);
    const auto text = selected ? colour : ShepherdColours::black;
    g.setColour (background);
    g.fillRoundedRectangle (bounds, 5.0f);
    if (selected)
    {
        g.setColour (colour);
        g.drawRoundedRectangle (bounds.reduced (1.0f), 5.0f, 2.0f);
    }
    auto content = bounds.reduced (8.0f, 3.0f);
    if (monitoring)
    {
        // Input monitoring: a dot before the name
        const float dot = 8.0f;
        g.setColour (text);
        g.fillEllipse (juce::Rectangle<float> (dot, dot).withCentre ({ content.getX() + dot * 0.5f, content.getCentreY() }));
        content.removeFromLeft (dot + 6.0f);
    }
    g.setColour (text);
    const bool twoLines = output.isNotEmpty() && content.getHeight() >= 30.0f;
    if (twoLines)
    {
        g.setFont (juce::Font (juce::FontOptions (juce::jlimit (11.0f, 15.0f, content.getHeight() * 0.42f), juce::Font::bold)));
        g.drawText (name, content.removeFromTop (content.getHeight() * 0.5f), juce::Justification::bottomLeft, true);
        g.setFont (juce::Font (juce::FontOptions (juce::jlimit (10.0f, 13.0f, content.getHeight() * 0.8f))));
        g.drawText (output, content, juce::Justification::topLeft, true);
    }
    else
    {
        g.setFont (juce::Font (juce::FontOptions (juce::jlimit (11.0f, 15.0f, content.getHeight() * 0.5f), juce::Font::bold)));
        g.drawText (output.isNotEmpty() ? output : name, content, juce::Justification::centredLeft, true);
    }

    // Recording (or freezing) one of its clips: a frame (glowing while cued) and the progress as a bar at the bottom
    if (recording != Recording::none)
    {
        const auto frameColour = recording == Recording::freezing ? ShepherdColours::frozen : ShepherdColours::red;
        float alpha = 1.0f;
        if (recording == Recording::cued)
        {
            // A glow that breathes about once per second
            const double t = juce::Time::getMillisecondCounterHiRes() / 1000.0;
            alpha = 0.45f + 0.55f * (float) (0.5 + 0.5 * std::sin (t * juce::MathConstants<double>::twoPi));
            for (int i = 3; i >= 1; --i)
            {
                g.setColour (frameColour.withAlpha (alpha * 0.18f));
                g.drawRoundedRectangle (bounds.reduced (1.0f).expanded ((float) i * 0.8f), 5.0f + (float) i, 1.5f);
            }
        }
        g.setColour (frameColour.withAlpha (alpha));
        g.drawRoundedRectangle (bounds.reduced (1.0f), 5.0f, 2.5f);
        if (progress >= 0.0f)
        {
            auto bar = bounds.reduced (5.0f, 3.0f).removeFromBottom (4.0f);
            g.setColour (juce::Colours::black.withAlpha (0.45f));
            g.fillRoundedRectangle (bar, 2.0f);
            g.setColour (frameColour);
            // From progressStart, wrapping at the end
            const float start = juce::jlimit (0.0f, 1.0f, progressStart);
            const float end = start + juce::jlimit (0.0f, 1.0f, progress);
            auto segment = [&] (float from, float to)
            {
                const float x = bar.getX() + bar.getWidth() * from;
                g.fillRoundedRectangle (juce::Rectangle<float> (x, bar.getY(), juce::jmax (2.0f, bar.getWidth() * (to - from)), bar.getHeight()), 2.0f);
            };
            segment (start, juce::jmin (1.0f, end));
            if (end > 1.0f)
                segment (0.0f, end - 1.0f);
        }
    }
}

void TrackButton::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() && onRightClick != nullptr)
    {
        rightClicked = true;
        onRightClick();
        return;
    }
    rightClicked = false;
    press();
    pressedByTouch = true;
}
void TrackButton::mouseUp (const juce::MouseEvent& e)
{
    if (! rightClicked)
        release (getLocalBounds().contains (e.getPosition()));
    rightClicked = false;
}

void TrackButton::press()
{
    if (pressed)
        return;
    pressed = true;
    pressedByTouch = false;
    longPressTriggered = false;
    pressTime = nowSeconds();
    startTimer (50);
    repaint();
}

void TrackButton::release (bool tap)
{
    if (! pressed)
        return;
    stopTimer();
    pressed = false;
    repaint();
    if (! longPressTriggered && tap && onTap)
        onTap();
}

void TrackButton::timerCallback()
{
    if (pressed && ! longPressTriggered && nowSeconds() - pressTime >= LedButton::longPressSeconds)
    {
        longPressTriggered = true;
        stopTimer();
        if (pressedByTouch && onTouchLongPress)
            onTouchLongPress();
        else if (onLongPress)
            onLongPress();
    }
}

//==============================================================================
// ScrollTapGuard

void ScrollTapGuard::mouseDown (const juce::MouseEvent& e)
{
    auto& press = presses[e.source.getIndex()];
    press.component = e.originalComponent;
    press.cancelled = false;
    if (e.originalComponent != nullptr)
        press.screenPosition = e.originalComponent->getScreenPosition();
}

void ScrollTapGuard::mouseDrag (const juce::MouseEvent& e)
{
    auto found = presses.find (e.source.getIndex());
    if (found == presses.end())
        return;
    auto& press = found->second;
    auto* pressedComponent = press.component.getComponent();
    if (press.cancelled || pressedComponent == nullptr || e.originalComponent != pressedComponent)
        return;
    if (pressedComponent->getScreenPosition().getDistanceFrom (press.screenPosition) < 6)
        return;
    // The component moved under the finger: the touch scrolls, it is not a tap (called after the component's own
    // mouseDrag, which sets a juce::Button down again, so its mouseUp sees it up and does not click)
    for (auto* c = pressedComponent; c != nullptr; c = c->getParentComponent())
    {
        if (auto* led = dynamic_cast<LedButton*> (c))
        {
            led->cancelPress();
            press.cancelled = true;
        }
        else if (auto* track = dynamic_cast<TrackButton*> (c))
        {
            track->cancelPress();
            press.cancelled = true;
        }
        else if (auto* button = dynamic_cast<juce::Button*> (c))
        {
            button->setState (juce::Button::buttonNormal);
            return;  // Set again on every drag (the button sets itself down)
        }
        if (press.cancelled)
            return;
    }
}

//==============================================================================
// LoadMeter

juce::int64 LoadMeter::getMemoryUsage()
{
   #if JUCE_MAC || JUCE_IOS
    // The physical footprint (as Xcode and the Activity Monitor show it)
    task_vm_info_data_t info;
    mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
    if (task_info (mach_task_self(), TASK_VM_INFO, (task_info_t) &info, &count) == KERN_SUCCESS)
        return (juce::int64) info.phys_footprint;
   #endif
    return 0;
}

void LoadMeter::timerCallback()
{
    const float newCpu = getCpu != nullptr ? (float) juce::jlimit (0.0, 1.0, getCpu()) : 0.0f;
    const auto newMemory = getMemoryUsage();
    if (std::abs (newCpu - cpu) >= 0.005f || newMemory / (1024 * 1024) != memory / (1024 * 1024))
    {
        cpu = newCpu;
        memory = newMemory;
        repaint();
    }
}

void LoadMeter::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat().withTrimmedLeft (2.0f);
    const auto font = juce::Font (juce::FontOptions (10.0f, juce::Font::bold));
    g.setFont (font);
    // Memory on the right
    const auto memoryText = memory > 0 ? juce::String (juce::roundToInt ((double) memory / (1024.0 * 1024.0))) + " MB" : juce::String();
    auto memoryArea = area.removeFromRight ((float) juce::GlyphArrangement::getStringWidthInt (font, memoryText) + 6.0f);
    g.setColour (ShepherdColours::dimText);
    g.drawText (memoryText, memoryArea, juce::Justification::centredRight, false);
    // CPU: its name, a bar and the percentage
    g.drawText ("CPU", area.removeFromLeft ((float) juce::GlyphArrangement::getStringWidthInt (font, "CPU") + 4.0f), juce::Justification::centredLeft, false);
    const auto colour = cpu >= 0.8f ? ShepherdColours::red : cpu >= 0.5f ? ShepherdColours::orange : ShepherdColours::green;
    const auto percentText = juce::String (juce::roundToInt (cpu * 100.0f)) + "%";
    g.setColour (cpu >= 0.8f ? ShepherdColours::red : ShepherdColours::dimText);
    g.drawText (percentText, area.removeFromRight ((float) juce::GlyphArrangement::getStringWidthInt (font, percentText) + 4.0f), juce::Justification::centredRight, false);
    const auto bar = area.withSizeKeepingCentre (area.getWidth(), 5.0f);
    g.setColour (ShepherdColours::grayLight.withAlpha (0.35f));
    g.fillRoundedRectangle (bar, 2.0f);
    g.setColour (colour);
    g.fillRoundedRectangle (bar.withWidth (juce::jmax (2.0f, bar.getWidth() * cpu)), 2.0f);
}
