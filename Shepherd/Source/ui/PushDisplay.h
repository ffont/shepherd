/*
  ==============================================================================

    PushDisplay.h

    A slim display in the style of the Push2 display, above the knobs' row: for
    each of the 8 knobs, a title and a value (Push2Controller's show_title and
    show_value), and notifications (e.g. "Tempo: 120 bpm") fading out in 3 s.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "ShepherdModel.h"


class PushDisplay : public juce::Component
{
public:
    struct KnobInfo
    {
        juce::String title, value;
        juce::Colour colour = ShepherdColours::white;
        float position = -1.0f;  // 0..1: the value's position on the knob (-1: endless, no position)
        bool round = false;      // On the Push's display: a round knob (an instrument's or an effect's parameter), not a bar
        bool bipolar = false;    // Lit from the middle
        std::vector<float> modulation;  // Values (0..1) modulation gives it now (e.g. one per voice): dots
    };

    /** What to show for each knob (call it periodically, it repaints if something changed). */
    void update (const std::array<KnobInfo, 8>& newKnobs);

    void showNotification (const juce::String& text);

    void paint (juce::Graphics& g) override;

private:
    std::array<KnobInfo, 8> knobs;
    juce::String notificationText;
    double notificationTime = 0.0;
    static constexpr double notificationSeconds = 3.0;
};
