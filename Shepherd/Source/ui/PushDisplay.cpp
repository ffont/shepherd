/*
  ==============================================================================

    PushDisplay.cpp

  ==============================================================================
*/

#include "PushDisplay.h"

void PushDisplay::update (const std::array<KnobInfo, 8>& newKnobs)
{
    bool changed = notificationText.isNotEmpty();
    for (size_t i = 0; i < knobs.size(); ++i)
        changed = changed || knobs[i].title != newKnobs[i].title || knobs[i].value != newKnobs[i].value || knobs[i].colour != newKnobs[i].colour;
    knobs = newKnobs;
    if (changed)
        repaint();
}

void PushDisplay::showNotification (const juce::String& text)
{
    notificationText = text;
    notificationTime = juce::Time::getMillisecondCounterHiRes() * 0.001;
    repaint();
}

void PushDisplay::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour (ShepherdColours::panel);
    g.fillRoundedRectangle (bounds, 6.0f);
    const auto area = bounds.reduced (4.0f);
    g.setColour (ShepherdColours::black);
    g.fillRoundedRectangle (area, 3.0f);

    // A title and a value per knob, aligned with the knobs
    const float partWidth = area.getWidth() / 8.0f;
    const float titleHeight = juce::jlimit (11.0f, 15.0f, area.getHeight() * 0.28f);
    const float valueHeight = juce::jlimit (14.0f, 24.0f, area.getHeight() * 0.42f);
    for (int i = 0; i < 8; ++i)
    {
        const auto& knob = knobs[(size_t) i];
        if (knob.title.isEmpty() && knob.value.isEmpty())
            continue;
        const auto part = juce::Rectangle<float> (area.getX() + partWidth * (float) i, area.getY(), partWidth, area.getHeight()).reduced (6.0f, 4.0f);
        g.setColour (ShepherdColours::white);
        g.setFont (juce::Font (juce::FontOptions (titleHeight)));
        g.drawText (knob.title, part.withHeight (titleHeight + 4.0f), juce::Justification::centredLeft, true);
        g.setColour (knob.colour);
        g.setFont (juce::Font (juce::FontOptions (valueHeight)));
        g.drawText (knob.value, part.withTrimmedTop (titleHeight + 4.0f).withHeight (valueHeight + 4.0f), juce::Justification::centredLeft, true);
    }

    // Notification on top, fading out
    if (notificationText.isEmpty())
        return;
    const double elapsed = juce::Time::getMillisecondCounterHiRes() * 0.001 - notificationTime;
    if (elapsed >= notificationSeconds)
    {
        notificationText.clear();
        return;
    }
    const float opacity = 1.0f - (float) (elapsed / notificationSeconds);
    g.setColour (juce::Colours::black.withAlpha (0.85f * opacity));
    g.fillRoundedRectangle (area, 3.0f);
    g.setColour (juce::Colours::white.withAlpha (opacity));
    g.setFont (juce::Font (juce::FontOptions (valueHeight)));
    g.drawText (notificationText, area.reduced (10.0f, 0.0f), juce::Justification::centredLeft, true);
}
