/*
  ==============================================================================

    PushDisplay.cpp

  ==============================================================================
*/

#include "PushDisplay.h"

namespace
{
    constexpr float partWidth = (float) PushDisplay::width / 8.0f;

    /** Text in one of the 8 parts of the display (utils.show_text): optional background (which can cover only a
        percentage of the part's width), centred vertically, and horizontally if requested. Lines separated by "\n". */
    void showText (juce::Graphics& g, int part, float top, const juce::String& text, float height, juce::Colour fontColour,
                   std::optional<juce::Colour> background = {}, float fontSizePercentage = 0.8f, bool centreHorizontally = false,
                   bool centreVertically = true, float rectangleWidthPercentage = 1.0f, float marginLeft = 4.0f)
    {
        const float x = partWidth * (float) part;
        if (background.has_value())
        {
            g.setColour (*background);
            g.fillRect (x, top, partWidth * rectangleWidthPercentage, height);
        }
        const auto lines = juce::StringArray::fromLines (text);
        const float fontSize = std::round (height * fontSizePercentage);
        g.setFont (juce::Font (juce::FontOptions (fontSize)));
        g.setColour (fontColour);
        const float marginTop = centreVertically ? (height - fontSize * (float) lines.size()) * 0.5f : 4.0f;
        for (int i = 0; i < lines.size(); ++i)
        {
            const juce::Rectangle<float> line (x + (centreHorizontally ? 0.0f : marginLeft), top + marginTop + fontSize * (float) i,
                                               partWidth - (centreHorizontally ? 0.0f : marginLeft), fontSize);
            g.drawText (lines[i], line, centreHorizontally ? juce::Justification::centred : juce::Justification::centredLeft, false);
        }
    }

    /** The notes of a clip in a frame of the display (utils.draw_clip): one row per note between the lowest and
        highest notes, notes under the playhead highlighted, notes that wrap around the clip's end drawn in two parts. */
    void drawClip (juce::Graphics& g, const ClipInfo& clip, const std::vector<NoteInfo>& notes, juce::Rectangle<float> frame,
                   juce::Colour eventColour, juce::Colour highlightColour)
    {
        if (notes.empty() || clip.length <= 0.0)
            return;
        int lowest = 127, highest = 0;
        for (const auto& note : notes)
        {
            lowest = juce::jmin (lowest, note.midiNote);
            highest = juce::jmax (highest, note.midiNote);
        }
        highest += 1;  // So that the highest note is inside the frame
        const float noteHeight = frame.getHeight() / (float) (highest - lowest);
        const double playheadPercentage = clip.playhead / clip.length;
        auto xFor = [&] (double beats) { return frame.getX() + (float) (beats / clip.length) * frame.getWidth(); };
        for (const auto& note : notes)
        {
            const float y = frame.getBottom() - (float) (note.midiNote - lowest + 1) * noteHeight;
            const double startPercentage = note.start / clip.length, endPercentage = note.end / clip.length;
            const bool wraps = startPercentage > endPercentage;
            const bool underPlayhead = clip.playhead != 0.0
                && (wraps ? (startPercentage <= playheadPercentage || (playheadPercentage <= endPercentage + 0.05 && endPercentage != 0.0))
                          : (startPercentage <= playheadPercentage && playheadPercentage <= endPercentage + 0.05));
            g.setColour (underPlayhead ? highlightColour : eventColour.withMultipliedAlpha (note.chance));
            if (! wraps)
            {
                g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xFor (note.start), y, juce::jmax (xFor (note.start) + 1.0f, xFor (note.end)), y + noteHeight));
            }
            else
            {
                g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xFor (note.start), y, xFor (clip.length), y + noteHeight));
                g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xFor (0.0), y, xFor (note.end), y + noteHeight));
            }
        }
    }
}

void PushDisplay::update (const juce::ValueTree& newState, Page newPage, int newSelectedTrack, std::array<KnobInfo, 8> newKnobs)
{
    state = newState;
    page = newPage;
    selectedTrack = newSelectedTrack;
    knobs = std::move (newKnobs);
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
    // The 960x160 display scaled to the component (keeping its proportions), with a frame around it
    auto bounds = getLocalBounds().toFloat();
    g.setColour (ShepherdColours::panel);
    g.fillRoundedRectangle (bounds, 6.0f);
    const auto area = bounds.reduced (6.0f);
    const float scale = juce::jmin (area.getWidth() / (float) width, area.getHeight() / (float) height);
    const auto displayArea = juce::Rectangle<float> ((float) width * scale, (float) height * scale).withCentre (area.getCentre());
    juce::Graphics::ScopedSaveState saved (g);
    g.reduceClipRegion (displayArea.toNearestInt());
    g.addTransform (juce::AffineTransform::scale (scale).translated (displayArea.getX(), displayArea.getY()));
    drawDisplay (g);
}

void PushDisplay::drawDisplay (juce::Graphics& g)
{
    g.setColour (ShepherdColours::black);
    g.fillRect (0, 0, width, height);
    if (page == Page::session)
        drawSessionPage (g);
    else
        drawSetupPage (g);
    drawTrackLabels (g);
    drawNotification (g);
}

void PushDisplay::drawSessionPage (juce::Graphics& g)
{
    // For each track, the clip that is playing (or cued to stop) or, if none, the one cued to play
    const auto tracks = ShepherdModel::getTracks (state);
    for (int t = 0; t < juce::jmin (8, (int) tracks.size()); ++t)
    {
        const int clipIndex = ShepherdModel::getPlayingOrCuedClipIndex (tracks[(size_t) t]);
        if (clipIndex < 0)
            continue;
        const auto clipState = ShepherdModel::getClips (tracks[(size_t) t])[(size_t) clipIndex];
        const auto clip = ClipInfo::fromState (clipState);
        const auto trackColour = ShepherdColours::trackColour (t);
        const auto fontColour = ShepherdColours::darker1 (trackColour);
        const float barHeight = (float) height - 20.0f;
        const float position = clip.length > 0.0 ? (float) juce::jmin (1.0, clip.playhead / clip.length) : 0.0f;
        const auto text = clip.length > 0.0 ? juce::String (clip.playhead, 1) + "\n(" + juce::String (clip.length, 1) + ")"
                                            : juce::String (clip.playhead, 1);
        // Progress bar with the position and the length
        showText (g, t, 0.0f, text, barHeight, fontColour, trackColour, 0.2f, true, true, position);
        // Track number - clip number
        showText (g, t, 0.0f, juce::String (t + 1) + "-" + juce::String (clipIndex + 1), barHeight, fontColour, {}, 0.15f, false, false);
        // The notes of the clip
        if (clip.length > 0.0)
            drawClip (g, clip, ClipInfo::getNotes (clipState),
                      { partWidth * (float) t, 0.0f, partWidth, (float) height * 0.87f }, ShepherdColours::darker1 (trackColour), ShepherdColours::white);
    }
}

void PushDisplay::drawSetupPage (juce::Graphics& g)
{
    // A title (utils.show_title) and a value (utils.show_value) for each knob
    for (int i = 0; i < 8; ++i)
    {
        const auto& knob = knobs[(size_t) i];
        if (knob.title.isEmpty())
            continue;
        const float x = partWidth * (float) i;
        g.setColour (ShepherdColours::white);
        g.setFont (juce::Font (juce::FontOptions ((float) (height / 12))));
        g.drawText (knob.title, juce::Rectangle<float> (x + 3.0f, 6.0f, partWidth - 6.0f, 18.0f), juce::Justification::centredLeft, true);
        g.setColour (knob.colour);
        g.setFont (juce::Font (juce::FontOptions ((float) (height / 8))));
        g.drawText (knob.value, juce::Rectangle<float> (x + 3.0f, 26.0f, partWidth - 6.0f, 24.0f), juce::Justification::centredLeft, true);
    }
}

void PushDisplay::drawTrackLabels (juce::Graphics& g)
{
    // The output device of each track ("+" if it monitors its input), the selected track with the colours inverted
    const float labelHeight = 20.0f;
    const auto tracks = ShepherdModel::getTracks (state);
    for (int t = 0; t < juce::jmin (8, (int) tracks.size()); ++t)
    {
        const auto trackColour = ShepherdColours::trackColour (t);
        const bool selected = t == selectedTrack;
        auto name = tracks[(size_t) t].getProperty (ShepherdIDs::outputHardwareDeviceName).toString();
        if (name.isEmpty())
            name = "-";
        if ((bool) tracks[(size_t) t].getProperty (ShepherdIDs::inputMonitoring, false))
            name = "+" + name;
        showText (g, t, (float) height - labelHeight, name, labelHeight, selected ? ShepherdColours::black : trackColour,
                  selected ? std::optional<juce::Colour> (trackColour) : std::optional<juce::Colour> (ShepherdColours::black));
    }
}

void PushDisplay::drawNotification (juce::Graphics& g)
{
    if (notificationText.isEmpty())
        return;
    const double elapsed = juce::Time::getMillisecondCounterHiRes() * 0.001 - notificationTime;
    if (elapsed >= notificationSeconds)
    {
        notificationText.clear();
        return;
    }
    const float opacity = 1.0f - (float) (elapsed / notificationSeconds);
    g.setColour (juce::Colours::black.withAlpha (0.8f * opacity));
    g.fillRect (0, 0, width, height);
    g.setColour (juce::Colours::white.withAlpha (opacity));
    g.setFont (juce::Font (juce::FontOptions ((float) height / 4.0f)));
    g.drawText (notificationText, juce::Rectangle<float> (8.0f, 0.0f, (float) width - 16.0f, (float) height * 0.75f), juce::Justification::centredLeft, true);
}
