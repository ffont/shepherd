/*
  ==============================================================================

    ShepherdWidgets.cpp

  ==============================================================================
*/

#include "ShepherdWidgets.h"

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
    float drawnPosition = position;
    if (drawnPosition < 0.0f)
    {
        // Endless: the thumb turns with the increments
        drawnPosition = std::fmod (angle / (endAngle - startAngle), 1.0f);
        if (drawnPosition < 0.0f)
            drawnPosition += 1.0f;
    }
    getLookAndFeel().drawRotarySlider (g, bounds.getX(), bounds.getY(), bounds.getWidth(), bounds.getHeight(),
                                       juce::jlimit (0.0f, 1.0f, drawnPosition), startAngle, endAngle, style);
}

void EncoderKnob::mouseDown (const juce::MouseEvent& e)
{
    lastY = e.position.y;
    accumulated = 0.0f;
    dragged = false;
}

void EncoderKnob::mouseDrag (const juce::MouseEvent& e)
{
    // Up increases, down decreases
    accumulated += (lastY - e.position.y);
    lastY = e.position.y;
    if (e.getDistanceFromDragStart() > 4)
        dragged = true;
    while (std::abs (accumulated) >= pixelsPerStep)
    {
        const int increment = accumulated > 0.0f ? 1 : -1;
        accumulated -= (float) increment * pixelsPerStep;
        step (increment);
    }
}

void EncoderKnob::mouseUp (const juce::MouseEvent&)
{
    if (! dragged && onTap)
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
    angle += (float) increment * 0.15f;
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
    g.setColour (enabledLook ? labelColour : labelColour.withAlpha (0.35f));
    g.setFont (juce::Font (juce::FontOptions (juce::jlimit (11.0f, 16.0f, bounds.getHeight() * 0.32f), juce::Font::bold)));
    g.drawFittedText (label, bounds.reduced (4.0f).toNearestInt(), juce::Justification::centred, 2);
}

void LedButton::mouseDown (const juce::MouseEvent&) { press(); pressedByTouch = true; }
void LedButton::mouseUp (const juce::MouseEvent&) { release(); }

void LedButton::press()
{
    if (pressed)
        return;
    pressed = true;
    pressedByTouch = false;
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
}

void TrackButton::mouseDown (const juce::MouseEvent&) { press(); pressedByTouch = true; }
void TrackButton::mouseUp (const juce::MouseEvent& e) { release (getLocalBounds().contains (e.getPosition())); }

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
