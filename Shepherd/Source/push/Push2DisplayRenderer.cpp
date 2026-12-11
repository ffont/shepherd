/*
  ==============================================================================

    Push2DisplayRenderer.cpp

  ==============================================================================
*/

#include "Push2DisplayRenderer.h"

namespace
{
    constexpr float partWidth = (float) Push2DisplayRenderer::width / 8.0f;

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

void Push2DisplayRenderer::update (const juce::ValueTree& newState, bool newShowClips, int newSelectedTrack, const std::array<PushDisplay::KnobInfo, 8>& newKnobs,
                                   const std::array<PushButtonInfo, 8>& newUpperRow, const juce::String& newPadModeText,
                                   std::optional<std::array<PushButtonInfo, 8>> newLowerRow)
{
    upperRow = newUpperRow;
    lowerRow = std::move (newLowerRow);
    padModeText = newPadModeText;
    state = newState;
    showClips = newShowClips;
    selectedTrack = newSelectedTrack;
    knobs = newKnobs;
}

void Push2DisplayRenderer::showNotification (const juce::String& text)
{
    notificationText = text;
    notificationTime = juce::Time::getMillisecondCounterHiRes() * 0.001;
}

const juce::Image& Push2DisplayRenderer::render()
{
    juce::Graphics g (image);
    draw (g);
    return image;
}

void Push2DisplayRenderer::draw (juce::Graphics& g)
{
    g.setColour (ShepherdColours::black);
    g.fillRect (0, 0, width, height);
    if (showClips)
        drawSessionPage (g);
    else
        drawKnobs (g);
    if (drawExtra != nullptr)
    {
        juce::Graphics::ScopedSaveState saved (g);
        drawExtra (g);
    }
    if (padModeText.isNotEmpty())
    {
        // The note mode of the pads, above the track labels
        g.setColour (ShepherdColours::grayLight);
        g.setFont (juce::Font (juce::FontOptions (13.0f)));
        g.drawText (padModeText, juce::Rectangle<float> (6.0f, (float) height - 38.0f, (float) width - 12.0f, 16.0f), juce::Justification::centredRight, true);
    }
    if (lowerRow.has_value())
        drawLowerRow (g);
    else
        drawTrackLabels (g);
    drawNotification (g);
}

void Push2DisplayRenderer::drawSessionGrid (juce::Graphics& g)
{
    // 8 scenes from gridFirstScene, a row each; a clip: a rectangle in the track's colour (dark if it doesn't play),
    // lit up to its position if it plays, blinking if cued; recording: a red frame. The selected scene is framed.
    const auto tracks = ShepherdModel::getTracks (state);
    const float top = 2.0f, rowHeight = 17.0f;
    const bool blinkOn = std::fmod (juce::Time::getMillisecondCounterHiRes() * 0.001, 0.5) < 0.25;
    for (int row = 0; row < 8; ++row)
    {
        const int scene = gridFirstScene + row;
        const float y = top + rowHeight * (float) row;
        for (int t = 0; t < juce::jmin (8, (int) tracks.size()); ++t)
        {
            const auto clips = ShepherdModel::getClips (tracks[(size_t) t]);
            if (! juce::isPositiveAndBelow (scene, (int) clips.size()))
                continue;
            const juce::Rectangle<float> cell (partWidth * (float) t + 4.0f, y + 2.0f, partWidth - 8.0f, rowHeight - 4.0f);
            auto clip = ClipInfo::fromState (clips[(size_t) scene]);
            const auto colour = ShepherdColours::trackColour (t);
            if (clip.isEmpty() && ! clip.isRecordingOrCued())
            {
                g.setColour (ShepherdColours::control);
                g.drawRect (cell, 1.0f);
                continue;
            }
            const bool cued = clip.cuedToPlay || clip.cuedToStop || clip.cuedToRecord || clip.cuedToStopRecording;
            g.setColour (cued && blinkOn ? colour : colour.interpolatedWith (ShepherdColours::black, 0.55f));
            g.fillRect (cell);
            if (clip.playing)
            {
                clip.playhead = movingPlayhead (t, clip);
                const double loop = clip.playLength > 0.0 ? clip.playLength : clip.length;
                const float position = loop > 0.0 ? (float) juce::jlimit (0.0, 1.0, std::fmod (clip.playhead, loop) / loop) : 0.0f;
                g.setColour (colour);
                g.fillRect (cell.withWidth (cell.getWidth() * position));
            }
            if (clip.isRecordingOrCued())
            {
                g.setColour (ShepherdColours::red);
                g.drawRect (cell, 2.0f);
            }
        }
        if (scene == gridSelectedScene)
        {
            g.setColour (ShepherdColours::white);
            g.drawRect (juce::Rectangle<float> (1.0f, y, (float) width - 2.0f, rowHeight), 1.5f);
        }
    }
}

void Push2DisplayRenderer::drawSessionPage (juce::Graphics& g)
{
    if (sessionGrid)
    {
        drawSessionGrid (g);
        return;
    }
    // For each track, the clip that is playing (or cued to stop) or, if none, the one cued to play: its number, its
    // notes or its waveform, the playhead, and a progress bar with the position and the length
    const auto tracks = ShepherdModel::getTracks (state);
    for (int t = 0; t < juce::jmin (8, (int) tracks.size()); ++t)
    {
        const float x = partWidth * (float) t;
        const auto trackColour = ShepherdColours::trackColour (t);
        const int clipIndex = ShepherdModel::getPlayingOrCuedClipIndex (tracks[(size_t) t]);
        if (clipIndex < 0)
        {
            PushDrawing::text (g, juce::String (t + 1) + "-", { x + 6.0f, 2.0f, partWidth - 12.0f, 16.0f }, 13.0f, ShepherdColours::grayDark);
            continue;
        }
        const auto clipState = ShepherdModel::getClips (tracks[(size_t) t])[(size_t) clipIndex];
        auto clip = ClipInfo::fromState (clipState);
        clip.playhead = movingPlayhead (t, clip);
        const double loop = clip.playLength > 0.0 ? clip.playLength : clip.length;
        const float position = loop > 0.0 ? (float) juce::jlimit (0.0, 1.0, std::fmod (clip.playhead, loop) / loop) : 0.0f;
        const bool active = clip.playing || clip.cuedToPlay;
        PushDrawing::text (g, juce::String (t + 1) + "-" + juce::String (clipIndex + 1) + (clip.frozen ? "  frozen" : ""),
                           { x + 6.0f, 2.0f, partWidth - 12.0f, 16.0f }, 13.0f, active ? trackColour : ShepherdColours::darker1 (trackColour),
                           juce::Justification::centredLeft, true);
        const juce::Rectangle<float> frame (x + 6.0f, 22.0f, partWidth - 12.0f, 92.0f);
        const auto contentColour = active ? trackColour : ShepherdColours::darker1 (trackColour);
        if (! sessionWaveforms[(size_t) t].empty())
            PushDrawing::waveform (g, sessionWaveforms[(size_t) t], frame, contentColour);
        else if (loop > 0.0)
        {
            auto notesClip = clip;
            notesClip.length = loop;
            drawClip (g, notesClip, ClipInfo::getNotes (clipState), frame, contentColour, ShepherdColours::white);
        }
        if (clip.playing && loop > 0.0)
        {
            g.setColour (ShepherdColours::white);
            g.fillRect (frame.getX() + frame.getWidth() * position - 1.0f, frame.getY(), 2.0f, frame.getHeight());
        }
        // Progress bar, position and length
        const juce::Rectangle<float> bar (x + 6.0f, 119.0f, partWidth - 12.0f, 4.0f);
        g.setColour (ShepherdColours::control);
        g.fillRect (bar);
        g.setColour (contentColour);
        g.fillRect (bar.withWidth (bar.getWidth() * position));
        const auto text = loop > 0.0 ? juce::String (std::fmod (clip.playhead, loop), 1) + " / " + juce::String (loop, 1)
                                     : juce::String (clip.playhead, 1);
        PushDrawing::text (g, text, { x + 6.0f, 124.0f, partWidth - 12.0f, 14.0f }, 12.0f, ShepherdColours::grayLight, juce::Justification::centredRight);
    }
}

bool Push2DisplayRenderer::isAnimating() const
{
    if (notificationText.isNotEmpty())
        return true;
    if (isExtraAnimating != nullptr && isExtraAnimating())
        return true;
    if (! showClips)
        return false;
    for (const auto& track : ShepherdModel::getTracks (state))
    {
        const int clipIndex = ShepherdModel::getPlayingOrCuedClipIndex (track);
        if (clipIndex >= 0 && ClipInfo::fromState (ShepherdModel::getClips (track)[(size_t) clipIndex]).playing)
            return true;
    }
    return false;
}

double Push2DisplayRenderer::movingPlayhead (int track, const ClipInfo& clip)
{
    auto& playhead = playheads[(size_t) track];
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    if (clip.playhead != playhead.value)
    {
        playhead.value = clip.playhead;
        playhead.time = now;
    }
    const double loop = clip.playLength > 0.0 ? clip.playLength : clip.length;
    if (! clip.playing || loop <= 0.0)
        return clip.playhead;
    // At most 100 ms ahead (the state changes every 50 ms while it plays)
    const double bpm = ShepherdModel::getSession (state).getProperty (ShepherdIDs::bpm, 120.0);
    return std::fmod (clip.playhead + juce::jmin (0.1, now - playhead.time) * bpm / 60.0, loop);
}

void Push2DisplayRenderer::drawKnobs (juce::Graphics& g)
{
    // What the upper row buttons do (they are above the display), then a title (utils.show_title) and a value
    // (utils.show_value) for each encoder, and a bar with its position
    const bool hasUpperRow = std::any_of (upperRow.begin(), upperRow.end(), [] (const auto& button) { return button.label.isNotEmpty(); });
    const float top = hasUpperRow ? 18.0f : 0.0f;
    for (int i = 0; i < 8 && hasUpperRow; ++i)
    {
        const auto& button = upperRow[(size_t) i];
        if (button.label.isEmpty())
            continue;
        const auto area = juce::Rectangle<float> (partWidth * (float) i + 2.0f, 0.0f, partWidth - 4.0f, 15.0f);
        const bool coloured = button.colour.getSaturation() > 0.1f && button.colour.getBrightness() > 0.3f;
        g.setColour (button.highlighted ? (coloured ? button.colour : ShepherdColours::white) : juce::Colour (0xff262626));
        g.fillRect (area);
        g.setColour (button.highlighted ? ShepherdColours::black : ShepherdColours::white);
        g.setFont (juce::Font (juce::FontOptions (12.0f)));
        g.drawText (button.label, area, juce::Justification::centred, true);
    }
    for (int i = 0; i < 8; ++i)
    {
        const auto& knob = knobs[(size_t) i];
        if (knob.title.isEmpty())
            continue;
        const float x = partWidth * (float) i;
        juce::Graphics::ScopedSaveState saved (g);
        g.addTransform (juce::AffineTransform::translation (0.0f, top));
        g.setColour (ShepherdColours::white);
        g.setFont (juce::Font (juce::FontOptions ((float) height / 12.0f)));
        if (knob.round)
        {
            // The title, a round knob (an arc from 7 to 5 o'clock, lit up to the value) and the value under it
            g.drawText (knob.title, juce::Rectangle<float> (x + 3.0f, 4.0f, partWidth - 6.0f, 18.0f), juce::Justification::centred, true);
            // (the arc's gap is at the bottom: its centre a little lower than the middle, so it looks centred)
            const juce::Point<float> centre (x + partWidth * 0.5f, 52.0f);
            const float radius = 24.0f, start = -2.36f, end = 2.36f;
            juce::Path track, lit;
            track.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, start, end, true);
            g.setColour (ShepherdColours::control);
            g.strokePath (track, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            if (knob.position >= 0.0f)
            {
                const float angle = start + (end - start) * juce::jlimit (0.0f, 1.0f, knob.position);
                lit.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, start, angle, true);
                g.setColour (knob.colour);
                g.strokePath (lit, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.drawLine (juce::Line<float> (centre, centre.getPointOnCircumference (radius - 8.0f, angle)), 2.5f);
            }
            g.setColour (knob.colour);
            g.setFont (juce::Font (juce::FontOptions (15.0f)));
            g.drawText (knob.value, juce::Rectangle<float> (x + 3.0f, 76.0f, partWidth - 6.0f, 18.0f), juce::Justification::centred, true);
            continue;
        }
        g.drawText (knob.title, juce::Rectangle<float> (x + 3.0f, 6.0f, partWidth - 6.0f, 18.0f), juce::Justification::centredLeft, true);
        g.setColour (knob.colour);
        g.setFont (juce::Font (juce::FontOptions ((float) height / 8.0f)));
        g.drawText (knob.value, juce::Rectangle<float> (x + 3.0f, 26.0f, partWidth - 6.0f, 24.0f), juce::Justification::centredLeft, true);
        if (knob.position >= 0.0f)
        {
            const juce::Rectangle<float> bar (x + 4.0f, 60.0f, partWidth - 8.0f, 6.0f);
            g.setColour (ShepherdColours::control);
            g.fillRect (bar);
            g.setColour (knob.colour);
            g.fillRect (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, knob.position)));
        }
    }
}

void Push2DisplayRenderer::drawTrackLabels (juce::Graphics& g)
{
    // The name of each track ("+" if it monitors its input), the selected track with the colours inverted
    const float labelHeight = 20.0f;
    const auto tracks = ShepherdModel::getTracks (state);
    for (int t = 0; t < juce::jmin (8, (int) tracks.size()); ++t)
    {
        const auto trackColour = ShepherdColours::trackColour (t);
        const bool selected = t == selectedTrack;
        auto name = tracks[(size_t) t].getProperty (ShepherdIDs::name).toString();
        if (name.isEmpty())
            name = "Track " + juce::String (t + 1);
        if ((bool) tracks[(size_t) t].getProperty (ShepherdIDs::inputMonitoring, false))
            name = "+" + name;
        showText (g, t, (float) height - labelHeight, name, labelHeight, selected ? ShepherdColours::black : trackColour,
                  selected ? std::optional<juce::Colour> (trackColour) : std::optional<juce::Colour> (ShepherdColours::black));
    }
}

void Push2DisplayRenderer::drawLowerRow (juce::Graphics& g)
{
    // The page's lower row buttons: their labels, highlighted ones inverted
    const float labelHeight = 20.0f;
    for (int i = 0; i < 8; ++i)
    {
        const auto& button = (*lowerRow)[(size_t) i];
        if (button.label.isEmpty())
            continue;
        const auto colour = button.colour == ShepherdColours::black ? ShepherdColours::white : button.colour;
        showText (g, i, (float) height - labelHeight, button.label, labelHeight, button.highlighted ? ShepherdColours::black : colour,
                  button.highlighted ? std::optional<juce::Colour> (colour) : std::optional<juce::Colour> (ShepherdColours::black));
    }
}

void Push2DisplayRenderer::drawNotification (juce::Graphics& g)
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
