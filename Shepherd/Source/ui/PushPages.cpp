/*
  ==============================================================================

    PushPages.cpp

  ==============================================================================
*/

#include "../MidiEffects.h"
#include "../Modulators.h"
#include "PushPages.h"
#include "ShepherdUI.h"
#include "TrackControllers.h"
#include "FxVisualizations.h"
#include "BundledInstrumentEditor.h"
#include "MixerPanel.h"
#include "SetupPanel.h"

#if SHEPHERD_CA72
#include "LadderSynth.h"
#endif

#include <limits>

using namespace PushDrawing;

namespace
{
    const juce::Colour tapeAccent (0xffe6ad76), fireAccent (0xfff49276), stoneAccent (0xff8acbd7);

    juce::Rectangle<float> effectPanel (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour accent,
                                       const juce::String& title)
    {
        g.setColour (ShepherdColours::black.interpolatedWith (accent, 0.1f));
        g.fillRoundedRectangle (area, 5.0f);
        g.setColour (accent.withAlpha (0.32f));
        g.drawRoundedRectangle (area, 5.0f, 1.0f);
        auto content = area.reduced (10.0f, 4.0f);
        text (g, title, content.removeFromTop (19.0f), 13.0f, accent, juce::Justification::centredLeft);
        return content;
    }

    void drawTape (juce::Graphics& g, float slam, float bump, float inputDb, juce::Colour accent)
    {
        auto body = effectPanel (g, { 244.0f, 22.0f, 712.0f, 114.0f }, accent, "AIRWINDOWS TAPE");
        auto transport = body.removeFromLeft (240.0f);
        auto meters = body.removeFromRight (190.0f);
        body = body.reduced (10.0f, 4.0f);

        const float y = transport.getCentreY() - 3.0f;
        const float left = transport.getX() + 55.0f, right = transport.getRight() - 55.0f;
        g.setColour (accent.withAlpha (0.5f));
        g.drawLine (left, y + 29.0f, right, y + 29.0f, 2.0f);
        for (const float x : { left, right })
        {
            const juce::Rectangle<float> reel (x - 30.0f, y - 30.0f, 60.0f, 60.0f);
            g.setColour (accent.withAlpha (0.16f));
            g.fillEllipse (reel);
            g.setColour (accent.withAlpha (0.85f));
            g.drawEllipse (reel, 1.5f);
            g.drawEllipse (reel.reduced (10.0f), 1.0f);
            for (int spoke = 0; spoke < 3; ++spoke)
            {
                const float angle = (float) spoke * juce::MathConstants<float>::twoPi / 3.0f;
                const auto centre = reel.getCentre();
                g.drawLine ({ centre.getPointOnCircumference (7.0f, angle),
                              centre.getPointOnCircumference (19.0f, angle) }, 2.0f);
            }
            g.fillEllipse (reel.reduced (26.0f));
        }

        text (g, "SATURATION", body.removeFromTop (12.0f), 11.0f, accent, juce::Justification::centredLeft);
        const auto chart = body.reduced (3.0f, 5.0f);
        const auto centre = chart.getCentre();
        g.setColour (accent.withAlpha (0.25f));
        g.drawHorizontalLine (juce::roundToInt (centre.y), chart.getX(), chart.getRight());
        g.drawVerticalLine (juce::roundToInt (centre.x), chart.getY(), chart.getBottom());
        juce::Path curve;
        for (int i = 0; i <= 56; ++i)
        {
            const float p = (float) i / 56.0f;
            const auto response = std::tanh ((p * 2.0f - 1.0f) * (0.75f + slam * 2.9f));
            const juce::Point<float> point (chart.getX() + p * chart.getWidth(), centre.y - response * chart.getHeight() * 0.47f);
            if (i == 0) curve.startNewSubPath (point);
            else        curve.lineTo (point);
        }
        g.setColour (accent);
        g.strokePath (curve, juce::PathStrokeType (1.7f));

        meters.removeFromTop (3.0f);
        auto bar = [&] (const juce::String& name, float value)
        {
            text (g, name, meters.removeFromTop (14.0f), 11.0f, accent, juce::Justification::centredLeft);
            const auto lane = meters.removeFromTop (5.0f).withTrimmedRight (6.0f);
            g.setColour (accent.withAlpha (0.17f));
            g.fillRect (lane);
            g.setColour (accent);
            g.fillRect (lane.withWidth (lane.getWidth() * juce::jlimit (0.0f, 1.0f, value)));
            meters.removeFromTop (12.0f);
        };
        bar ("INPUT RMS", (inputDb + 60.0f) / 60.0f);
        bar ("HEAD BUMP", bump);
    }

    struct AirwindowsView
    {
        const char* type;
        const char* label;
        uint32_t colour;
    };

    const AirwindowsView* airwindowsView (const juce::String& type)
    {
        static constexpr AirwindowsView views[] = {
            { "baxandall", "SHELF EQ", 0xff7acfd0 },
            { "capacitor2", "DUAL FILTER", 0xff86d7a4 },
            { "channel9", "CONSOLE DRIVE", 0xffdea16d },
            { "debess", "SIBILANCE CONTROL", 0xffe6aece },
            { "galactic", "MODULATED SPACE", 0xffa99bea },
            { "pressure5", "VARIABLE-MU", 0xfff0a277 },
            { "srsly2", "STEREO FIELD", 0xff77c4ed },
            { "verbity", "REVERB TAIL", 0xffbbc981 },
        };
        for (const auto& view : views)
            if (type == view.type)
                return &view;
        return nullptr;
    }

    template <typename GetParameter>
    void drawAirwindowsEffect (juce::Graphics& g, const AirwindowsView& view, const juce::String& name, int numKnobs,
                               const GetParameter& get, float inputDb, bool bypassed)
    {
        const auto accent = bypassed ? ShepherdColours::grayLight : juce::Colour (view.colour);
        const float left = (float) numKnobs * partWidth + 4.0f;
        const auto title = name.toUpperCase() + "   /   " + view.label;
        auto body = effectPanel (g, { left, 22.0f, displayWidth - left - 4.0f, 114.0f }, accent, title);
        auto meter = body.removeFromBottom (12.0f);
        const auto chart = body.reduced (0.0f, 6.0f);
        const juce::String type (view.type);

        // These curves illustrate the controls. The meter below reads the signal at the effect input.
        const auto percent = [&] (const char* id, float fallback)
        {
            return juce::jlimit (0.0f, 1.0f, get (id, fallback) * 0.01f);
        };
        juce::Path response;
        auto plot = [&] (auto shape)
        {
            for (int i = 0; i <= 96; ++i)
            {
                const float x = (float) i / 96.0f;
                const auto point = juce::Point<float> { chart.getX() + x * chart.getWidth(),
                    chart.getBottom() - juce::jlimit (0.0f, 1.0f, shape (x)) * chart.getHeight() };
                if (i == 0) response.startNewSubPath (point);
                else        response.lineTo (point);
            }
        };
        if (type == "baxandall")
        {
            const float bass = get ("bass", 0.0f) / 40.0f, treble = get ("treble", 0.0f) / 40.0f;
            plot ([&] (float x) { return 0.5f + bass / (1.0f + std::exp ((x - 0.25f) * 17.0f))
                                               + treble / (1.0f + std::exp ((0.75f - x) * 17.0f)); });
        }
        else if (type == "capacitor2")
        {
            const float low = percent ("highpass", 0.0f), high = percent ("lowpass", 100.0f);
            plot ([&] (float x) { return 0.12f + 0.76f / ((1.0f + std::exp ((low - x) * 18.0f))
                                                       * (1.0f + std::exp ((x - high) * 18.0f))); });
        }
        else if (type == "channel9")
        {
            const float drive = percent ("drive", 0.0f);
            plot ([&] (float x) { return 0.5f + 0.46f * std::tanh ((x * 2.0f - 1.0f) * (1.0f + 3.2f * drive)); });
        }
        else if (type == "debess")
        {
            const float centre = 0.55f + percent ("sharpness", 50.0f) * 0.28f;
            const float depth = 0.75f * percent ("depth", 50.0f) * percent ("intensity", 0.0f);
            plot ([&] (float x) { const float distance = (x - centre) * 9.0f;
                                  return 0.76f - depth * std::exp (-distance * distance); });
        }
        else if (type == "pressure5")
        {
            const float pressure = percent ("pressure", 0.0f);
            plot ([&] (float x) { const float knee = 0.78f - 0.62f * pressure;
                                  return 0.06f + 0.88f * (x - pressure * juce::jmax (0.0f, x - knee) * 0.8f); });
        }
        else if (type == "srsly2")
        {
            const float space = percent ("space", 50.0f), centre = percent ("center", 50.0f);
            g.setColour (accent.withAlpha (0.13f));
            g.fillEllipse (chart.withSizeKeepingCentre (chart.getWidth() * (0.14f + space * 0.8f), chart.getHeight() * 0.85f));
            g.setColour (accent);
            g.drawEllipse (chart.withSizeKeepingCentre (chart.getWidth() * (0.14f + space * 0.8f), chart.getHeight() * 0.85f), 1.4f);
            g.drawVerticalLine (juce::roundToInt (chart.getCentreX()), chart.getCentreY() - chart.getHeight() * centre * 0.45f,
                                chart.getCentreY() + chart.getHeight() * centre * 0.45f);
        }
        else
        {
            const float size = percent ("bigness", 25.0f);
            const float decay = type == "galactic" ? 1.0f - percent ("replace", 50.0f) : percent ("longness", 0.0f);
            const float cycles = type == "galactic" ? 9.0f + percent ("detune", 50.0f) * 7.0f : 5.0f;
            plot ([&] (float x) { return 0.11f + 0.82f * std::exp (-x * (7.2f - 2.8f * size - 2.5f * decay))
                                               * (0.72f + 0.28f * std::cos (x * cycles * juce::MathConstants<float>::twoPi)); });
        }
        if (! response.isEmpty())
        {
            auto fill = response;
            fill.lineTo (chart.getBottomRight());
            fill.lineTo (chart.getBottomLeft());
            fill.closeSubPath();
            g.setGradientFill (juce::ColourGradient (accent.withAlpha (0.37f), 0.0f, chart.getY(),
                                                    accent.withAlpha (0.04f), 0.0f, chart.getBottom(), false));
            g.fillPath (fill);
            g.setColour (accent);
            g.strokePath (response, juce::PathStrokeType (1.65f));
        }

        text (g, "INPUT RMS", meter.removeFromLeft (68.0f), 10.0f, accent, juce::Justification::centredLeft);
        const auto lane = meter.withSizeKeepingCentre (meter.getWidth(), 4.0f);
        g.setColour (accent.withAlpha (0.19f));
        g.fillRect (lane);
        g.setColour (accent);
        g.fillRect (lane.withWidth (lane.getWidth() * juce::jlimit (0.0f, 1.0f, (inputDb + 60.0f) / 60.0f)));
    }

    /** A button's label, shortened to fit the upper row. */
    juce::String shortLabel (const juce::String& label)
    {
        auto text = label.replace ("\n", " ").replace ("...", "").trim();
        return text.length() > 16 ? text.substring (0, 15) + "." : text;
    }

    /** The notes of a clip, small (for the pages that show several clips). */
    void drawNotes (juce::Graphics& g, const std::vector<NoteInfo>& notes, double length, juce::Rectangle<float> area, juce::Colour colour)
    {
        if (notes.empty() || length <= 0.0)
            return;
        int lowest = 127, highest = 0;
        for (const auto& note : notes)
        {
            lowest = juce::jmin (lowest, note.midiNote);
            highest = juce::jmax (highest, note.midiNote);
        }
        const int rows = juce::jmax (4, highest - lowest + 1);
        const float rowHeight = area.getHeight() / (float) rows;
        g.setColour (colour);
        for (const auto& note : notes)
        {
            const float w = juce::jmax (1.5f, (float) ((note.end > note.start ? note.end - note.start : length - note.start) / length) * area.getWidth());
            const float y = area.getBottom() - (float) (note.midiNote - lowest + 1) * rowHeight;
            // Polymeter: all its repeats in the clip (at most one per pixel)
            const double stride = note.loopLength > 0.0 ? note.loopLength * juce::jmax (1.0, std::ceil (length / ((double) area.getWidth() * note.loopLength))) : length;
            for (double start = note.start; start < length && (note.loopLength <= 0.0 || note.start < note.loopLength); start += stride)
                g.fillRect (area.getX() + (float) (start / length) * area.getWidth(), y, w, juce::jmax (1.0f, rowHeight - 1.0f));
        }
    }
}

//==============================================================================
// MenuPage

MenuPage::MenuPage (const MenuModel& menu, const juce::String& messageToShow) : message (messageToShow)
{
    Level level { menu.getTitle(), {} };
    for (const auto& item : menu.items)
        if (item.kind == MenuModel::Item::Kind::item)
            level.items.push_back (item);
    levels.push_back (std::move (level));
}

int MenuPage::numPages() const
{
    return juce::jmax (1, ((int) levels.back().items.size() + perPage() - 1) / perPage());
}

std::vector<const MenuModel::Item*> MenuPage::shownItems() const
{
    std::vector<const MenuModel::Item*> shown;
    const auto& level = levels.back();
    shown.push_back (nullptr);  // Back (closes the menu, or goes back to the menu above a submenu)
    for (int i = level.page * perPage(); i < juce::jmin ((int) level.items.size(), (level.page + 1) * perPage()); ++i)
        shown.push_back (&level.items[(size_t) i]);
    return shown;
}

std::array<PushButtonInfo, 8> MenuPage::getUpperRow()
{
    std::array<PushButtonInfo, 8> row;
    const auto shown = shownItems();
    for (size_t i = 0; i < shown.size() && i < 8; ++i)
    {
        if (shown[i] == nullptr)
        {
            row[i] = { "< Back", ShepherdColours::grayLight };
            continue;
        }
        const auto& item = *shown[i];
        row[i].label = shortLabel (item.label) + (item.hasSubmenu ? " >" : "");
        row[i].colour = ! item.enabled ? ShepherdColours::grayDark : item.checked ? ShepherdColours::green : ShepherdColours::white;
        row[i].highlighted = item.checked;
    }
    return row;
}

void MenuPage::upperRowPressed (int index)
{
    const auto shown = shownItems();
    if (! juce::isPositiveAndBelow (index, (int) shown.size()))
        return;
    if (shown[(size_t) index] == nullptr)
    {
        goBack();
        return;
    }
    const auto item = *shown[(size_t) index];
    if (! item.enabled)
        return;
    if (item.hasSubmenu)
    {
        Level level { item.label, {} };
        for (const auto& subitem : item.submenu)
            if (subitem.kind == MenuModel::Item::Kind::item)
                level.items.push_back (subitem);
        levels.push_back (std::move (level));
        return;
    }
    if (! item.keepOpen && close)
        close();
    if (item.action)
        item.action();
}

bool MenuPage::goBack()
{
    if (levels.size() > 1)
        levels.pop_back();
    else if (close)
        close();
    return true;
}

bool MenuPage::jogIncrement (int increment)
{
    // Through the items, from page to page
    auto& level = levels.back();
    const int shown = (int) shownItems().size();
    if (level.jogCursor < 0)
    {
        level.jogCursor = increment > 0 ? 0 : shown - 1;
        return true;
    }
    level.jogCursor += increment > 0 ? 1 : -1;
    if (level.jogCursor >= shown && level.page < numPages() - 1)
    {
        level.page++;
        level.jogCursor = 1;  // (after Back)
    }
    else if (level.jogCursor < 1 && level.page > 0)
    {
        level.page--;
        level.jogCursor = (int) shownItems().size() - 1;
    }
    level.jogCursor = juce::jlimit (0, juce::jmax (0, (int) shownItems().size() - 1), level.jogCursor);
    return true;
}

bool MenuPage::buttonPressed (int cc, bool)
{
    if (cc == Push2::jogPress)
    {
        if (levels.back().jogCursor >= 0)
            upperRowPressed (levels.back().jogCursor);
        return true;
    }
    if (cc == Push2::pageLeft || cc == Push2::pageRight)
    {
        auto& level = levels.back();
        level.page = juce::jlimit (0, numPages() - 1, level.page + (cc == Push2::pageRight ? 1 : -1));
        level.jogCursor = -1;
        return true;
    }
    return false;
}

bool MenuPage::getButtonColour (int cc, juce::Colour& colour)
{
    if (cc == Push2::pageLeft)
        colour = levels.back().page > 0 ? ShepherdColours::white : ShepherdColours::black;
    else if (cc == Push2::pageRight)
        colour = levels.back().page < numPages() - 1 ? ShepherdColours::white : ShepherdColours::black;
    else
        return false;
    return true;
}

void MenuPage::draw (juce::Graphics& g)
{
    // The full names of the items, under their buttons; then the title, the message and the pages
    const auto shown = shownItems();
    for (size_t i = 0; i < shown.size() && i < 8; ++i)
    {
        const auto area = juce::Rectangle<float> (partWidth * (float) i + 4.0f, 22.0f, partWidth - 8.0f, 50.0f);
        if ((int) i == levels.back().jogCursor)
        {
            // The item the jog wheel points at
            g.setColour (ShepherdColours::orange);
            g.drawRect (area.expanded (2.0f, 2.0f), 2.0f);
        }
        if (shown[i] == nullptr)
        {
            text (g, levels.size() > 1 ? "Back to " + levels[levels.size() - 2].title : juce::String ("Back"), area, 13.0f, ShepherdColours::grayLight, juce::Justification::topLeft);
            continue;
        }
        const auto& item = *shown[i];
        g.setColour (! item.enabled ? ShepherdColours::grayDark : item.checked ? ShepherdColours::green : ShepherdColours::white);
        g.setFont (juce::Font (juce::FontOptions (13.0f)));
        g.drawFittedText ((item.checked ? "* " : "") + item.label.replace ("\n", " ") + (item.hasSubmenu ? " >" : ""), area.toNearestInt(),
                          juce::Justification::topLeft, 3, 0.9f);
    }
    auto title = levels.size() > 1 ? levels.front().title + " > " + levels.back().title : levels.front().title;
    text (g, title, { 6.0f, 76.0f, 700.0f, 26.0f }, 20.0f, ShepherdColours::white, juce::Justification::centredLeft, true);
    if (message.isNotEmpty())
    {
        g.setColour (ShepherdColours::grayLight);
        g.setFont (juce::Font (juce::FontOptions (14.0f)));
        g.drawFittedText (message, juce::Rectangle<int> (6, 102, 948, 36), juce::Justification::topLeft, 2, 0.9f);
    }
    const auto hint = numPages() > 1 ? "Page " + juce::String (levels.back().page + 1) + " of " + juce::String (numPages()) : juce::String();
    text (g, hint, { 600.0f, 76.0f, 354.0f, 26.0f }, 13.0f, ShepherdColours::grayLight, juce::Justification::centredRight);
}

namespace
{
    constexpr int selectorRowsPerColumn = 5;
    constexpr float selectorFontSize = 14.0f;
    constexpr float selectorCellInset = 2.0f, selectorTextInset = 5.0f;

    juce::String selectorLabel (const MenuModel::Item& item)
    {
        return item.label + (item.hasSubmenu ? "  >" : "");
    }

    int selectorColumnSlots (const std::vector<MenuModel::Item>& items)
    {
        const juce::Font font { juce::FontOptions (selectorFontSize) };
        const float singleColumnTextWidth = partWidth - 2.0f * (selectorCellInset + selectorTextInset);
        const bool needsWideColumns = std::any_of (items.begin(), items.end(), [&] (const auto& item)
        {
            return juce::GlyphArrangement::getStringWidth (font, selectorLabel (item)) > singleColumnTextWidth;
        });
        return needsWideColumns ? 2 : 1;
    }
}

PushListPage::PushListPage (MenuModel menu, std::function<void()> onCancel)
    : title (menu.getTitle()), cancel (std::move (onCancel))
{
    // The items, and the headers after the first (the title) as dividers that the cursor skips
    bool titleSeen = false;
    for (auto& item : menu.items)
    {
        const bool header = item.kind == MenuModel::Item::Kind::header;
        if (header && ! std::exchange (titleSeen, true))
            continue;
        if (item.kind == MenuModel::Item::Kind::item || header)
        {
            if (header)
                item.enabled = false;
            entries.push_back (std::move (item));
        }
    }
    primaryColumnSlots = selectorColumnSlots (entries);
    const auto selected = std::find_if (entries.begin(), entries.end(), [] (const auto& item) { return item.checked; });
    if (selected != entries.end())
        row = (int) std::distance (entries.begin(), selected);
    row = nextRow (row, 0);
}

std::array<PushButtonInfo, 8> PushListPage::getUpperRow()
{
    const bool enabled = ! entries.empty() && (choosingChild ? entries[(size_t) row].submenu[(size_t) choice].enabled
                                                            : entries[(size_t) row].enabled);
    return {{ { "< Back", ShepherdColours::grayLight }, { "Select", enabled ? ShepherdColours::green : ShepherdColours::grayDark } }};
}

void PushListPage::upperRowPressed (int index)
{
    if (index == 0)
    {
        goBack();
        return;
    }
    if (index != 1 || entries.empty())
        return;

    const auto& parent = entries[(size_t) row];
    const auto& item = choosingChild ? parent.submenu[(size_t) choice] : parent;
    if (! item.enabled)
        return;
    if (item.hasSubmenu)
    {
        if (item.submenu.empty())
            return;
        const auto current = std::find_if (item.submenu.begin(), item.submenu.end(), [] (const auto& entry) { return entry.checked; });
        choice = current == item.submenu.end() ? 0 : (int) std::distance (item.submenu.begin(), current);
        childColumnSlots = selectorColumnSlots (item.submenu);
        choosingChild = true;
        return;
    }

    auto action = item.action;
    if (close)
        close();
    if (action)
        action();
}

bool PushListPage::goBack()
{
    if (choosingChild)
        choosingChild = false;
    else
    {
        if (close)
            close();
        if (cancel)
            cancel();
    }
    return true;
}

void PushListPage::knobIncrement (int, int increment)
{
    jogIncrement (increment);
}

bool PushListPage::jogIncrement (int increment)
{
    if (entries.empty())
        return true;
    if (choosingChild)
        choice = juce::jlimit (0, (int) entries[(size_t) row].submenu.size() - 1, choice + increment);
    else
        row = nextRow (row, increment);
    return true;
}

int PushListPage::nextRow (int from, int increment) const
{
    // Moved by an increment, past the dividers (headers)
    auto isHeader = [this] (int i) { return entries[(size_t) i].kind == MenuModel::Item::Kind::header; };
    const int direction = increment < 0 ? -1 : 1;
    int target = juce::jlimit (0, (int) entries.size() - 1, from + increment);
    while (juce::isPositiveAndBelow (target, (int) entries.size()) && isHeader (target))
        target += direction;
    if (! juce::isPositiveAndBelow (target, (int) entries.size()))
        for (target = from; juce::isPositiveAndBelow (target, (int) entries.size()) && isHeader (target); target -= direction) {}
    return juce::jlimit (0, juce::jmax (0, (int) entries.size() - 1), target);
}

bool PushListPage::buttonPressed (int cc, bool)
{
    if (cc != Push2::jogPress)
        return false;
    upperRowPressed (1);
    return true;
}

void PushListPage::draw (juce::Graphics& g)
{
    constexpr int displaySlots = (int) (displayWidth / partWidth);
    const auto drawList = [&g] (const std::vector<MenuModel::Item>& items, int cursor, int firstSlot, int slots, int columnSlots, bool active)
    {
        const int visibleColumns = slots / columnSlots;
        const int firstColumn = (cursor / selectorRowsPerColumn / visibleColumns) * visibleColumns;
        const int firstItem = firstColumn * selectorRowsPerColumn;
        const int endItem = juce::jmin (firstItem + visibleColumns * selectorRowsPerColumn, (int) items.size());
        for (int i = firstItem; i < endItem; ++i)
        {
            const auto& item = items[(size_t) i];
            const int column = (i - firstItem) / selectorRowsPerColumn;
            const int row = (i - firstItem) % selectorRowsPerColumn;
            const auto area = juce::Rectangle<float> (partWidth * (float) (firstSlot + column * columnSlots),
                                                      43.0f + 18.0f * (float) row, partWidth * (float) columnSlots, 17.0f)
                                  .reduced (selectorCellInset, 0.0f);
            if (i == cursor)
            {
                g.setColour (active ? juce::Colour (0xff333333) : juce::Colour (0xff181818));
                g.fillRect (area);
            }
            if (item.kind == MenuModel::Item::Kind::header)
            {
                // A divider: its title, dim, over a line
                g.setColour (ShepherdColours::grayDark);
                g.fillRect (area.withTop (area.getBottom() - 1.0f));
                text (g, item.label.toUpperCase(), area.reduced (selectorTextInset, 0.0f), selectorFontSize - 2.0f, ShepherdColours::grayLight,
                      juce::Justification::centredLeft);
                continue;
            }
            text (g, selectorLabel (item), area.reduced (selectorTextInset, 0.0f), selectorFontSize,
                  ! item.enabled ? ShepherdColours::grayDark : item.checked ? ShepherdColours::green : ShepherdColours::white,
                  juce::Justification::centredLeft);
        }
    };
    text (g, title, { 8.0f, 22.0f, 944.0f, 18.0f }, 15.0f, ShepherdColours::grayLight, juce::Justification::centredLeft);

    const int primaryColumns = ((int) entries.size() + selectorRowsPerColumn - 1) / selectorRowsPerColumn;
    const int primarySlots = choosingChild ? juce::jmin (primaryColumns, (displaySlots - childColumnSlots) / primaryColumnSlots) * primaryColumnSlots
                                          : displaySlots;
    drawList (entries, row, 0, primarySlots, primaryColumnSlots, ! choosingChild);
    if (choosingChild)
        drawList (entries[(size_t) row].submenu, choice, primarySlots, displaySlots - primarySlots, childColumnSlots, true);
}

//==============================================================================
// ScenePage

void ScenePage::update()
{
    if (scene >= ui.numScenes())
        if (close)
            close();
}

std::array<PushDisplay::KnobInfo, 8> ScenePage::getKnobs()
{
    const int meter = juce::jmax (1, (int) ui.session().getProperty (ShepherdIDs::meter, 4));
    const double length = ui.sequencer.getSceneLength (scene);
    const int count = ui.numScenes();
    return {{
        { "SCENE", juce::String (scene + 1) + "  " + ui.sceneName (scene), ShepherdColours::white },
        { "LENGTH", length > 0.0 ? ClipInfo::barsAndBeatsLabel (length, meter) : juce::String ("None"), ShepherdColours::orange,
          (float) juce::jmin (1.0, length / (32.0 * meter)) },
        { "POSITION", juce::String (scene + 1) + " of " + juce::String (count), ShepherdColours::white,
          count > 1 ? (float) scene / (float) (count - 1) : 0.0f },
    }};
}

void ScenePage::knobIncrement (int knob, int increment)
{
    const int meter = juce::jmax (1, (int) ui.session().getProperty (ShepherdIDs::meter, 4));
    if (knob == 0)
    {
        scene = juce::jlimit (0, ui.numScenes() - 1, scene + (increment > 0 ? 1 : -1));
        ui.selectedScene = scene;
        ui.showScene (scene);
    }
    else if (knob == 1)
    {
        // In bars (none: 0)
        const double length = ui.sequencer.getSceneLength (scene);
        const int bars = juce::jlimit (0, 256, (int) std::round (length / meter) + (increment > 0 ? 1 : -1));
        ui.setSceneLength (scene, bars * meter);
    }
    else if (knob == 2)
    {
        const int position = juce::jlimit (0, ui.numScenes() - 1, scene + (increment > 0 ? 1 : -1));
        if (position != scene)
        {
            ui.moveScene (scene, position);
            scene = position;
        }
    }
}

bool ScenePage::jogIncrement (int increment)
{
    knobIncrement (0, increment);  // The scene
    return true;
}

std::array<PushButtonInfo, 8> ScenePage::getUpperRow()
{
    // (Playing, stopping, duplicating and clearing are the scene button, Stop, Duplicate and Delete + the scene button)
    const auto white = ShepherdColours::white;
    return {{ { "< Back", ShepherdColours::grayLight }, { "Copy clips", white },
              { "Paste clips", ui.sequencer.hasCopiedSceneClips() ? white : ShepherdColours::grayDark },
              { "Rename", white }, { "Remove", ui.numScenes() > 1 ? ShepherdColours::red : ShepherdColours::grayDark } }};
}

void ScenePage::upperRowPressed (int index)
{
    const auto label = ui.sequencer.getSceneName (scene).isNotEmpty() ? ui.sequencer.getSceneName (scene) : "scene " + juce::String (scene + 1);
    switch (index)
    {
        case 0: if (close) close(); break;
        case 1: if (ui.action (ACTION_ADDRESS_SCENE_COPY, { juce::String (scene) }).isOk()) ui.notify ("Copied the clips of " + label); break;
        case 2: if (ui.action (ACTION_ADDRESS_SCENE_PASTE, { juce::String (scene) }).isOk()) ui.notify ("Pasted clips in " + label); break;
        case 3: ui.renameScene (scene); break;
        case 4: if (ui.numScenes() > 1) ui.removeScene (scene); break;
        default: break;
    }
}

bool ScenePage::buttonPressed (int cc, bool)
{
    if (cc == Push2::jogPress)
    {
        ui.sceneTapped (scene);  // Plays it
        return true;
    }
    return false;
}

void ScenePage::draw (juce::Graphics& g)
{
    // The scene's clips, below the knobs
    const auto tracks = ShepherdModel::getTracks (ui.state());
    for (int t = 0; t < juce::jmin (8, (int) tracks.size()); ++t)
    {
        const auto clipState = ShepherdModel::getClip (ui.state(), t, scene);
        const auto clip = ClipInfo::fromState (clipState);
        const auto area = juce::Rectangle<float> (partWidth * (float) t + 6.0f, 94.0f, partWidth - 12.0f, 40.0f);
        const auto colour = ShepherdColours::trackColour (t);
        if (clip.isEmpty())
        {
            text (g, "-", area, 14.0f, ShepherdColours::grayDark);
            continue;
        }
        if (ClipInfo::getNotes (clipState).empty())
            text (g, clip.frozen ? "Frozen" : "Audio", area, 14.0f, colour);
        else
            drawNotes (g, ClipInfo::getNotes (clipState), clip.playLength > 0.0 ? clip.playLength : clip.length, area, colour);
    }
}

//==============================================================================
// DevicePage

juce::String DevicePage::sourceName() const
{
    auto& engine = *ui.audioEngine;
    const auto source = TrackControllers::sourceOf (engine, track);
    if (source == "plugin")
    {
        const auto slot = engine.getInstrumentSlot (track);
        return slot == nullptr ? juce::String ("Plugin") : slot->loading ? juce::String ("Loading...") : slot->instance != nullptr ? slot->instance->getName() : juce::String ("Plugin");
    }
    if (source == "none") return "No instrument";
    const auto device = ui.deviceDefinitions != nullptr ? ui.deviceDefinitions->getTrackDeviceName (track) : juce::String();
    return device.isNotEmpty() ? device : juce::String ("No device");
}

std::vector<DevicePage::Slot> DevicePage::getSlots() const
{
    std::vector<Slot> slots;
    if (! ui.audioEngine->isAudioTrack (track))
        slots.push_back ({ sourceName() });
    for (const auto& effect : ui.audioEngine->getTrackAudioState (track, false))
    {
        if (! effect.hasType (TrackAudioIDs::AUDIO_EFFECT))
            continue;
        Slot slot;
        slot.effectUuid = effect.getProperty (TrackAudioIDs::uuid).toString();
        slot.type = effect.getProperty (TrackAudioIDs::effectType).toString();
        slot.bypassed = effect.getProperty (TrackAudioIDs::bypassed, false);
        if (slot.type == "plugin")
        {
            const auto plugin = ui.audioEngine->getEffectPluginSlot (track, slot.effectUuid);
            slot.name = plugin != nullptr && plugin->instance != nullptr ? plugin->instance->getName() : juce::String ("Plugin");
        }
        else
            slot.name = BuiltInEffects::getName (slot.type);
        slots.push_back (slot);
    }
    // The MIDI effects first: they play before the source
    std::stable_partition (slots.begin(), slots.end(), [] (const Slot& slot) { return MidiEffects::isMidiType (slot.type); });
    // Before them, the modulators (with how many are used)
    int used = 0;
    for (int slot = 0; slot < Modulators::numSlots; ++slot)
        used += ui.audioEngine->getModulatorType (track, slot) != Modulators::none ? 1 : 0;
    slots.insert (slots.begin(), { used > 0 ? "Mod (" + juce::String (used) + ")" : juce::String ("Mod"), {}, "modulators" });
    return slots;
}

void DevicePage::update()
{
    if (ui.audioEngine == nullptr || track >= (int) ShepherdModel::getTracks (ui.state()).size())
    {
        if (close)
            close();
        return;
    }
    // Follows the selected track (its macro knobs first)
    if (ui.selectedTrack != track)
    {
        track = ui.selectedTrack;
        macroPage = 0;
        selected = -1;
        touchedWithShift.fill (false);
    }
    selected = juce::jlimit (-1, (int) getSlots().size() - 1, selected);
    macroPage = juce::jlimit (0, numMacroPages() - 1, macroPage);
}

void DevicePage::selectSlot (const juce::String& effectUuid)
{
    const auto slots = getSlots();
    for (size_t i = 0; i < slots.size(); ++i)
        if (slots[i].effectUuid == effectUuid)
            selected = (int) i;
}

int DevicePage::numPages()
{
    if (selected < 0)
        return numMacroPages();
    auto& engine = *ui.audioEngine;
    const auto slots = getSlots();
    const auto& slot = slots[(size_t) selected];
    if (slot.type == "modulators")
        return numModulatorPages();
    if (slot.effectUuid.isEmpty())
    {
        const auto source = TrackControllers::sourceOf (engine, track);
        if (source == "plugin")
            return engine.getNumPluginParameterPages (track, {});
        if (source == "device" && ui.deviceDefinitions != nullptr)
        {
            const auto device = ui.deviceDefinitions->getTrackDeviceName (track);
            return device.isEmpty() ? 1 : ui.deviceDefinitions->getNumPages (device);  // In the section shown
        }
        return 1;
    }
    if (slot.type == "plugin")
        return engine.getNumPluginParameterPages (track, slot.effectUuid);
    return juce::jmax (1, ((int) BuiltInEffects::getParameters (slot.type).size() + 7) / 8);
}

juce::StringArray DevicePage::getControllers()
{
    auto& engine = *ui.audioEngine;
    juce::StringArray controllers;
    if (selected < 0)
        return controllers;  // (the macro knobs: see getMacroKnobs)
    const auto slots = getSlots();
    const auto& slot = slots[(size_t) selected];
    if (slot.type == "modulators")
        return getModulatorControllers();
    if (slot.effectUuid.isEmpty())
    {
        const auto source = TrackControllers::sourceOf (engine, track);
        if (source == "plugin")
            for (auto index : engine.getShownInstrumentParameters (track))
                controllers.add ("param:" + juce::String (index));
        else if (source == "device" && ui.deviceDefinitions != nullptr)
            for (const auto* control : ui.deviceDefinitions->getPageControls (ui.deviceDefinitions->getTrackDeviceName (track)))
                controllers.add ("cc:" + juce::String (control->cc));
    }
    else if (slot.type == "plugin")
    {
        for (auto index : engine.getShownPluginParameters (track, slot.effectUuid))
            controllers.add ("fx:" + slot.effectUuid + ":" + juce::String (index));
    }
    else
    {
        const auto specs = BuiltInEffects::getParameters (slot.type);
        const int page = juce::jlimit (0, numPages() - 1, builtInPages[slot.effectUuid]);
        for (int i = page * 8; i < juce::jmin ((int) specs.size(), page * 8 + 8); ++i)
            controllers.add ("fx:" + slot.effectUuid + ":" + specs[(size_t) i].id);
    }
    controllers.removeRange (8, controllers.size());
    return controllers;
}

int DevicePage::numModulatorPages()
{
    // Its parameters, its steps' values and chances (8 a page) and its targets
    const int type = ui.audioEngine->getModulatorType (track, modulatorSlot);
    if (type == Modulators::none)
        return 1;
    const int steps = juce::roundToInt (ui.audioEngine->getModulatorParameter (track, modulatorSlot, "steps"));
    return 2 + (type == Modulators::steps ? 2 * ((steps + 7) / 8) : 0);
}

juce::String DevicePage::modulatorPageName (int page)
{
    const int pages = numModulatorPages();
    if (page == 0) return "parameters";
    if (page == pages - 1) return "targets (depth)";
    const int stepPages = (pages - 2) / 2, n = (page - 1) % stepPages;
    return juce::String (page - 1 < stepPages ? "steps" : "chances") + (stepPages > 1 ? " " + juce::String (n * 8 + 1) + "-" + juce::String (n * 8 + 8) : juce::String());
}

juce::StringArray DevicePage::getModulatorControllers()
{
    // The slot's parameters (an LFO: its rate or Hz, by Sync), its steps' values, or its targets' depths
    juce::StringArray controllers;
    const int type = ui.audioEngine->getModulatorType (track, modulatorSlot);
    if (type == Modulators::none)
        return controllers;
    const int pages = numModulatorPages();
    modulatorPage = juce::jlimit (0, pages - 1, modulatorPage);
    const auto prefix = "mod:" + juce::String (modulatorSlot + 1) + ":";
    if (modulatorPage == pages - 1)
    {
        const int count = (int) ui.audioEngine->getModulations (track, modulatorSlot).size();
        for (int n = 0; n < count; ++n)
            controllers.add (prefix + "target:" + juce::String (n));
        return controllers;
    }
    if (modulatorPage > 0)
    {
        // The steps' values, then their chances
        const int steps = juce::roundToInt (ui.audioEngine->getModulatorParameter (track, modulatorSlot, "steps"));
        const int stepPages = (pages - 2) / 2, n = (modulatorPage - 1) % stepPages;
        const juce::String name = modulatorPage - 1 < stepPages ? "step" : "chance";
        for (int i = n * 8; i < juce::jmin (steps, n * 8 + 8); ++i)
            controllers.add (prefix + name + juce::String (i + 1));
        return controllers;
    }
    const bool tempo = ui.audioEngine->getModulatorParameter (track, modulatorSlot, "sync") > 0.5f;
    for (const auto& spec : Modulators::getParameters (type))
    {
        if (Modulators::isShownAsControl (type, spec.id, tempo))
            controllers.add (prefix + spec.id);
    }
    return controllers;
}

bool DevicePage::usesLowerRow() const
{
    const auto slots = getSlots();
    return juce::isPositiveAndBelow (selected, (int) slots.size()) && slots[(size_t) selected].type == "modulators";
}

std::array<PushButtonInfo, 8> DevicePage::getLowerRow()
{
    // The 4 slots (each in its colour, the one shown highlighted), then Type and Clear
    std::array<PushButtonInfo, 8> row;
    for (int slot = 0; slot < Modulators::numSlots; ++slot)
    {
        const int type = ui.audioEngine->getModulatorType (track, slot);
        const auto colour = TrackAudioEngine::modulatorColour (slot);
        row[(size_t) slot] = { type == Modulators::none ? "+ " + juce::String (slot + 1) : Modulators::getName (slot, type, type == Modulators::audio),
                               type == Modulators::none ? ShepherdColours::grayDark : colour, false, slot == modulatorSlot };
        if (type == Modulators::none && slot == modulatorSlot)
            row[(size_t) slot].colour = ShepherdColours::grayLight;
    }
    if (ui.audioEngine->getModulatorType (track, modulatorSlot) != Modulators::none)
    {
        row[6] = { "Type", ShepherdColours::white };
        row[7] = { "Clear", ShepherdColours::grayLight };
    }
    return row;
}

void DevicePage::lowerRowPressed (int index)
{
    if (juce::isPositiveAndBelow (index, Modulators::numSlots))
    {
        // Another slot: shown (an empty one: its type first); the one shown: its type
        const bool empty = ui.audioEngine->getModulatorType (track, index) == Modulators::none;
        if (index != modulatorSlot)
        {
            modulatorSlot = index;
            modulatorPage = 0;
        }
        else if (! empty)
        {
            showModulatorTypeMenu (index);
            return;
        }
        if (empty)
            showModulatorTypeMenu (index);
        return;
    }
    if (ui.audioEngine->getModulatorType (track, modulatorSlot) == Modulators::none)
        return;
    if (index == 6)
        showModulatorTypeMenu (modulatorSlot);
    else if (index == 7)
    {
        ui.audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_MODULATOR_TYPE, track, { juce::String (modulatorSlot + 1), "none" });
        ui.notify ("Cleared modulator " + juce::String (modulatorSlot + 1));
    }
}

void DevicePage::showModulatorTypeMenu (int slot)
{
    const int current = ui.audioEngine->getModulatorType (track, slot);
    MenuModel menu;
    menu.addSectionHeader ("Modulator " + juce::String (slot + 1) + " of track " + juce::String (track + 1));
    for (int type = 0; type < Modulators::types().size(); ++type)
        menu.addItem (Modulators::typeName (type), true, type == current, [this, slot, type]
        {
            ui.audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_MODULATOR_TYPE, track, { juce::String (slot + 1), Modulators::types()[type] });
            modulatorPage = 0;
        });
    if (current != Modulators::none)
        menu.addItem ("Clear", [this, slot]
        {
            ui.audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_MODULATOR_TYPE, track, { juce::String (slot + 1), "none" });
        });
    ui.openPushPage (std::make_unique<PushListPage> (std::move (menu)));
}

juce::StringArray DevicePage::getAudioInputs() const
{
    // What an audio track can record: input pairs, single inputs, then the other tracks (after their effects)
    juce::StringArray values;
    const auto channelNames = ui.audioEngine->getInputChannelNames();
    for (int i = 0; i + 1 < channelNames.size(); i += 2)
        values.add (juce::String (i + 1) + "-" + juce::String (i + 2));
    for (int i = 0; i < channelNames.size(); ++i)
        values.add (juce::String (i + 1));
    const auto tracks = ShepherdModel::getTracks (ui.state());
    for (int t = 0; t < (int) tracks.size(); ++t)
        if (t != track)
            values.add ("track:" + tracks[(size_t) t].getProperty (ShepherdIDs::uuid).toString());
    return values;
}

juce::String DevicePage::getAudioInput() const
{
    const auto own = ui.audioEngine->getTrackAudioState (track, false).getProperty (TrackAudioIDs::audioInput).toString();
    return own.isNotEmpty() ? own : juce::String ("1-2");
}

juce::StringArray DevicePage::getMacroControllers() const
{
    auto& engine = *ui.audioEngine;
    juce::StringArray controllers;
    for (int i = 0; i < 8; ++i)
        controllers.add (engine.getMasterKnob (track, i));
    const auto assigned = controllers;
    for (const auto& controller : TrackControllers::getDefaults (engine, ui.deviceDefinitions, track, std::numeric_limits<int>::max()))
        if (! assigned.contains (controller))
            controllers.add (controller);
    return controllers;
}

int DevicePage::numMacroPages() const
{
    const auto controllers = getMacroControllers();
    const int pages = (controllers.size() + 7) / 8;
    if (! ui.audioEngine->isAudioTrack (track))
        return pages;
    const bool hasMacros = std::any_of (controllers.begin(), controllers.end(), [] (const auto& id) { return id.isNotEmpty(); });
    return hasMacros ? pages + 1 : 1;
}

std::array<PushDisplay::KnobInfo, 8> DevicePage::getMacroKnobs()
{
    // The track's macro knobs (its master knobs); an audio track: what it records and how
    std::array<PushDisplay::KnobInfo, 8> knobs {};
    auto& engine = *ui.audioEngine;
    const auto colour = ShepherdColours::trackColour (track);
    if (engine.isAudioTrack (track) && macroPage == 0)
    {
        const auto inputs = getAudioInputs();
        const auto input = getAudioInput();
        const int index = inputs.indexOf (input);
        knobs[0] = { "RECORD INPUT", recordSourceName (input), colour, inputs.size() > 1 && index >= 0 ? (float) index / (float) (inputs.size() - 1) : -1.0f };
        const bool overdub = engine.getAudioRecordMode (track) == "overdub";
        knobs[1] = { "RECORDING", overdub ? "Overdub" : "Replace", colour, overdub ? 1.0f : 0.0f };
        return knobs;
    }
    const auto controllers = getMacroControllers();
    const int first = 8 * (macroPage - (engine.isAudioTrack (track) ? 1 : 0));
    for (int m = first; m < juce::jmin (first + 8, controllers.size()); ++m)
    {
        const size_t knob = (size_t) (m - first);
        const auto& controller = controllers[m];
        const auto info = TrackControllers::getInfo (engine, ui.deviceDefinitions, track, controller);
        if (controller.isEmpty() || ! info.valid)
        {
            knobs[knob] = { "KNOB " + juce::String (m + 1), "-", ShepherdColours::grayDark };
            continue;
        }
        const auto name = m < 8 ? engine.getMasterKnobName (track, m) : juce::String();
        knobs[knob] = { (name.isNotEmpty() ? name : info.name).toUpperCase().substring (0, 16), info.valueText, colour, info.value, true };
        if (const auto modulation = engine.getModulationInfo (track, controller); modulation.modulated && modulation.current >= 0.0f)
            knobs[knob].modulation = { modulation.current };
    }
    return knobs;
}

std::array<PushDisplay::KnobInfo, 8> DevicePage::getKnobs()
{
    if (selected >= 0)
        selected = juce::jmin (selected, (int) getSlots().size() - 1);
    if (selected < 0)
        return getMacroKnobs();
    std::array<PushDisplay::KnobInfo, 8> knobs {};
    const auto controllers = getControllers();
    const auto slot = getSlots()[(size_t) selected];
    const auto effectPrefix = slot.type == "modulators" ? Modulators::getName (modulatorSlot, ui.audioEngine->getModulatorType (track, modulatorSlot)) + " "
                            : slot.effectUuid.isNotEmpty() && slot.type != "plugin" ? slot.name + " " : juce::String();
    const bool stoneFireBands = slot.type == "stonefirecomp" && controllers.size() == 8;
    const auto* airwindows = airwindowsView (slot.type);
    const auto colour = slot.type == "tape" ? tapeAccent
                      : slot.type == "modulators" ? TrackAudioEngine::modulatorColour (modulatorSlot)
                      : airwindows != nullptr ? juce::Colour (airwindows->colour) : ShepherdColours::trackColour (track);
    for (int k = 0; k < controllers.size(); ++k)
    {
        const auto info = TrackControllers::getInfo (*ui.audioEngine, ui.deviceDefinitions, track, controllers[k]);
        if (! info.valid)
            continue;
        const int master = ui.audioEngine->getMasterKnobOf (track, controllers[k]);
        auto label = info.name.startsWith (effectPrefix) ? info.name.substring (effectPrefix.length()) : info.name;
        if (stoneFireBands)
            label = label.fromFirstOccurrenceOf (" ", false, false);
        const auto knobColour = stoneFireBands ? (k < 4 ? fireAccent : stoneAccent) : colour;
        knobs[(size_t) k] = { label.toUpperCase().substring (0, 14) + (master >= 0 ? " [" + juce::String (master + 1) + "]" : juce::String()),
                              info.valueText, knobColour, info.value, ! stoneFireBands };
        // A modulation's depth: lit from the middle; a modulated parameter: a dot where it is now
        knobs[(size_t) k].bipolar = controllers[k].contains (":target:");
        if (const auto modulation = ui.audioEngine->getModulationInfo (track, controllers[k]); modulation.modulated && modulation.current >= 0.0f)
            knobs[(size_t) k].modulation = { modulation.current };
    }
    return knobs;
}

void DevicePage::knobIncrement (int knob, int increment)
{
    if (juce::isPositiveAndBelow (knob, 8))
        touchedWithShift[(size_t) knob] = false;  // Turned: not an assignment
    if (selected < 0)
    {
        auto& engine = *ui.audioEngine;
        if (engine.isAudioTrack (track) && macroPage == 0)
        {
            if (knob == 0)
            {
                const auto inputs = getAudioInputs();
                const int index = juce::jlimit (0, inputs.size() - 1, inputs.indexOf (getAudioInput()) + (increment > 0 ? 1 : -1));
                if (inputs[index] != getAudioInput())
                    engine.performTrackAction (ACTION_ADDRESS_TRACK_SET_AUDIO_INPUT, track, { inputs[index] });
            }
            else if (knob == 1)
                engine.performTrackAction (ACTION_ADDRESS_TRACK_SET_AUDIO_RECORD_MODE, track, { increment > 0 ? "overdub" : "replace" });
            return;
        }
        const auto controllers = getMacroControllers();
        const int index = 8 * (macroPage - (engine.isAudioTrack (track) ? 1 : 0)) + knob;
        const auto controller = controllers[index];
        if (controller.isNotEmpty())
            incrementController (ui, track, controller, increment);
        return;
    }
    const auto controllers = getControllers();
    if (juce::isPositiveAndBelow (knob, controllers.size()))
        incrementController (ui, track, controllers[knob], increment);
}

void DevicePage::incrementController (ShepherdUI& ui, int track, const juce::String& controller, int increment)
{
    const auto info = TrackControllers::getInfo (*ui.audioEngine, ui.deviceDefinitions, track, controller);
    if (! info.valid)
        return;
    // Discrete parameters a step at a time; the others in steps of 1% (Shift: 0.1%)
    const float step = info.numSteps > 1 ? 1.0f / (float) (info.numSteps - 1) : ui.push.isButtonPressed (Push2::shift) ? 0.001f : 0.01f;
    TrackControllers::setValue (*ui.audioEngine, ui.deviceDefinitions, track, controller, juce::jlimit (0.0f, 1.0f, info.value + step * (float) increment));
}


void DevicePage::knobTouched (int knob, bool touched)
{
    // Shift + touch (released without turning it: Shift + turn is a fine step): assign the parameter to a macro knob
    if (! juce::isPositiveAndBelow (knob, 8))
        return;
    if (touched)
    {
        touchedWithShift[(size_t) knob] = ui.push.isButtonPressed (Push2::shift);
        return;
    }
    if (! std::exchange (touchedWithShift[(size_t) knob], false) || selected < 0)
        return;
    const auto controllers = getControllers();
    if (juce::isPositiveAndBelow (knob, controllers.size()))
        showAssignMenu (ui, track, controllers[knob]);
}

bool DevicePage::goBack()
{
    // A device's controls: back to the chain and the macro knobs
    if (selected < 0)
        return false;
    selected = -1;
    return true;
}

void DevicePage::showAssignMenu (ShepherdUI& ui, int track, const juce::String& controller)
{
    const auto info = TrackControllers::getInfo (*ui.audioEngine, ui.deviceDefinitions, track, controller);
    MenuModel menu;
    menu.addSectionHeader ("Assign " + info.name + " to a macro knob");
    for (int m = 0; m < 8; ++m)
    {
        const auto current = ui.audioEngine->getMasterKnob (track, m);
        const auto currentName = current.isEmpty() ? juce::String ("(none)") : TrackControllers::getInfo (*ui.audioEngine, ui.deviceDefinitions, track, current).name;
        menu.addItem ("Knob " + juce::String (m + 1) + ": " + currentName, true, current == controller, [&ui, track, m, controller, name = info.name]
        {
            ui.audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_MASTER_KNOB, track, { juce::String (m), controller });
            ui.notify ("Macro knob " + juce::String (m + 1) + ": " + name);
        });
    }
    // Modulate with a modulator (a quarter of the range at first: an effect's on/off, all of it), or stop it, or with a
    // new one (in the first empty slot); a target's depth: remove it
    if (TrackAudioEngine::canBeModulated (controller))
    {
        menu.addSectionHeader ("Modulate " + info.name);
        const juce::String depth = controller.endsWith (":on") ? "-1" : "0.25";
        for (int slot = 0; slot < Modulators::numSlots; ++slot)
        {
            const int type = ui.audioEngine->getModulatorType (track, slot);
            if (type == Modulators::none)
                continue;
            const auto name = Modulators::getName (slot, type);
            const auto targets = ui.audioEngine->getModulations (track, slot);
            const bool modulates = std::any_of (targets.begin(), targets.end(), [&controller] (const auto& t) { return t.first == controller; });
            if (modulates)
                menu.addItem ("Remove " + name + " modulation", [&ui, track, slot, controller]
                {
                    ui.audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_REMOVE_MODULATION, track, { juce::String (slot + 1), controller });
                });
            else
                menu.addItem ("Modulate with " + name, (int) targets.size() < Modulators::maxTargets, false, [&ui, track, slot, name, controller, depth, target = info.name]
                {
                    ui.audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_MODULATION, track, { juce::String (slot + 1), controller, depth });
                    ui.notify (name + " modulates " + target);
                });
        }
        const int empty = ui.audioEngine->getFirstEmptyModulatorSlot (track);
        for (int type = 0; type < Modulators::types().size() && empty >= 0; ++type)
            menu.addItem ("Modulate with a new " + Modulators::typeName (type), [&ui, track, empty, type, controller, depth, target = info.name]
            {
                ui.audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_MODULATOR_TYPE, track, { juce::String (empty + 1), Modulators::types()[type] });
                ui.audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_MODULATION, track, { juce::String (empty + 1), controller, depth });
                ui.notify (Modulators::getName (empty, type) + " modulates " + target);
            });
        // The modulators of the other tracks (a submenu each)
        const auto tracks = ShepherdModel::getTracks (ui.state());
        for (int t = 0; t < (int) tracks.size(); ++t)
        {
            if (t == track)
                continue;
            MenuModel other;
            const auto key = ui.audioEngine->modulationTargetKey (t, track, controller);
            for (int slot = 0; slot < Modulators::numSlots; ++slot)
            {
                const int type = ui.audioEngine->getModulatorType (t, slot);
                if (type == Modulators::none)
                    continue;
                const auto name = Modulators::getName (slot, type);
                const auto targets = ui.audioEngine->getModulations (t, slot);
                if (std::any_of (targets.begin(), targets.end(), [&key] (const auto& target) { return target.first == key; }))
                    other.addItem ("Remove " + name + " modulation", [&ui, t, slot, key]
                    {
                        ui.audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_REMOVE_MODULATION, t, { juce::String (slot + 1), key });
                    });
                else
                    other.addItem ("Modulate with " + name, (int) targets.size() < Modulators::maxTargets, false, [&ui, t, slot, name, key, depth, target = info.name]
                    {
                        ui.audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_MODULATION, t, { juce::String (slot + 1), key, depth });
                        ui.notify ("Track " + juce::String (t + 1) + " " + name + " modulates " + target);
                    });
            }
            if (! other.items.empty())
                menu.addSubMenu ("Track " + juce::String (t + 1) + ": " + tracks[(size_t) t].getProperty (ShepherdIDs::name).toString(), other);
        }
    }
    else if (controller.startsWith ("mod:") && controller.contains (":target:"))
    {
        const int slot = Modulators::slotIndex (controller.fromFirstOccurrenceOf ("mod:", false, false).upToFirstOccurrenceOf (":", false, false));
        const auto targets = ui.audioEngine->getModulations (track, slot);
        const int n = controller.fromLastOccurrenceOf (":", false, false).getIntValue();
        if (juce::isPositiveAndBelow (n, (int) targets.size()))
        {
            const auto name = Modulators::getName (slot, ui.audioEngine->getModulatorType (track, slot));
            menu.addSectionHeader (name);
            menu.addItem ("Remove " + info.name + " from " + name, [&ui, track, slot, target = targets[(size_t) n].first]
            {
                ui.audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_REMOVE_MODULATION, track, { juce::String (slot + 1), target });
            });
        }
    }
    const int assigned = ui.audioEngine->getMasterKnobOf (track, controller);
    if (assigned >= 0)
    {
        menu.addSeparator();
        menu.addItem ("Rename macro knob " + juce::String (assigned + 1), [&ui, track, assigned, name = info.name]
        {
            const auto current = ui.audioEngine->getMasterKnobName (track, assigned);
            ui.askText ("Name of macro knob " + juce::String (assigned + 1), current.isNotEmpty() ? current : name, { name },
                        [&ui, track, assigned] (const juce::String& newName)
            {
                ui.audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_MASTER_KNOB_NAME, track, { juce::String (assigned), newName });
            });
        });
    }
    ui.openPushPage (std::make_unique<MenuPage> (menu));
}

std::array<PushButtonInfo, 8> DevicePage::getUpperRow()
{
    // The chain (the instrument first, in the track's colour), then "+ Add effect"; a device's controls: Back first
    std::array<PushButtonInfo, 8> row;
    const auto slots = getSlots();
    const auto colour = ShepherdColours::trackColour (track);
    const size_t offset = (size_t) chainOffset (slots);
    if (offset > 0)
        row[0] = { "< Back", ShepherdColours::grayLight };
    if (offset > 1)
        row[1] = { "Presets", ShepherdColours::white };
    for (size_t i = 0; i < slots.size() && i + offset < 8; ++i)
    {
        row[i + offset] = { shortLabel (slots[i].name), slots[i].bypassed ? ShepherdColours::grayDark : slots[i].type == "modulators" ? ShepherdColours::grayLight
                                                        : slots[i].effectUuid.isEmpty() ? colour : ShepherdColours::white,
                            false, (int) i == selected };
        row[i + offset].icon = slots[i].type == "modulators" ? PushButtonInfo::Icon::modulators
                             : slots[i].effectUuid.isEmpty() ? PushButtonInfo::Icon::source : PushButtonInfo::Icon::none;
    }
    if (offset == 0 && slots.size() < 8)
        row[slots.size()] = { "+ Add effect", ShepherdColours::grayLight };
    return row;
}

void DevicePage::upperRowPressed (int index)
{
    const auto slots = getSlots();
    const int offset = chainOffset (slots);
    if (offset > 0 && index == 0)
    {
        goBack();
        return;
    }
    if (offset > 1 && index == 1)
    {
        showEffectPresets (slots[(size_t) selected]);
        return;
    }
    index -= offset;
    if (offset == 0 && index == (int) slots.size())
    {
        showAddMenu();
        return;
    }
    if (! juce::isPositiveAndBelow (index, (int) slots.size()))
        return;
    const auto& slot = slots[(size_t) index];
    if (slot.effectUuid.isNotEmpty() && ui.push.isButtonPressed (Push2::shift))
    {
        // Its on/off: assign it to a macro knob or modulate it
        showAssignMenu (ui, track, "fx:" + slot.effectUuid + ":on");
        return;
    }
    if (slot.effectUuid.isNotEmpty() && ui.push.isButtonPressed (Push2::deleteButton))
    {
        ui.audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_REMOVE_EFFECT, track, { slot.effectUuid });
        ui.notify ("Removed " + slot.name);
        return;
    }
    if (slot.effectUuid.isNotEmpty() && ui.push.isButtonPressed (Push2::mute))
    {
        ui.audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_EFFECT_BYPASSED, track, { slot.effectUuid, slot.bypassed ? "0" : "1" });
        ui.notify (slot.name + (slot.bypassed ? ": on" : ": off"));
        return;
    }
    if (slot.type == "modulators")
    {
        selected = index;  // Its pages (Back: the chain)
        return;
    }
    if (DeviceUIPage::hasPage (ui, track, slot.effectUuid))
    {
        // A plugin: its page (a panel, Back to the chain)
        selected = -1;
        ui.openPushPage (std::make_unique<DeviceUIPage> (ui, track, slot.effectUuid));
        return;
    }
    selected = index;  // Its controls (Back: the chain)
}

int DevicePage::chainOffset (const std::vector<Slot>& slots) const
{
    // A device's controls: Back first, and Presets (built-in effects)
    if (selected < 0)
        return 0;
    const bool builtInEffect = juce::isPositiveAndBelow (selected, (int) slots.size()) && slots[(size_t) selected].effectUuid.isNotEmpty()
                            && slots[(size_t) selected].type != "plugin";
    return builtInEffect ? 2 : 1;
}

void DevicePage::showEffectPresets (const Slot& slot)
{
    ui.openPushPage (std::make_unique<PushListPage> (ui.makePresetMenu (track, slot.effectUuid)));
}

bool DevicePage::buttonPressed (int cc, bool shift)
{
    const auto slots = getSlots();
    switch (cc)
    {
        case Push2::device:
            selected = -1;  // The chain and the macro knobs
            return true;
        case Push2::addDevice:
        case Push2::browse:
            showSourceMenu (ui, track);  // Add Device (a Push 3's swap button): what the track plays
            return true;
        case Push2::mute:
        case Push2::deleteButton:
            return true;  // Held with an effect's button
        case Push2::left:
        case Push2::right:
        {
            const int delta = cc == Push2::right ? 1 : -1;
            if (shift && selected >= 0 && slots[(size_t) selected].effectUuid.isNotEmpty())
            {
                // Moves the effect
                const int target = selected + delta;
                if (juce::isPositiveAndBelow (target, (int) slots.size()) && slots[(size_t) target].effectUuid.isNotEmpty())
                {
                    ui.audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_MOVE_EFFECT, track, { slots[(size_t) selected].effectUuid, juce::String (delta) });
                    selected = target;
                }
                return true;
            }
            if (delta < 0)
                return false;  // Left: Back (goBack)
            selected = juce::jlimit (-1, (int) slots.size() - 1, selected + delta);
            return true;
        }
        case Push2::pageLeft:
        case Push2::pageRight:
        {
            const int delta = cc == Push2::pageRight ? 1 : -1;
            if (selected < 0)
            {
                const int pages = numMacroPages();
                macroPage = (macroPage + delta + pages) % pages;
                return true;
            }
            const auto& slot = slots[(size_t) selected];
            auto& engine = *ui.audioEngine;
            if (slot.type == "modulators")
                modulatorPage = juce::jlimit (0, numModulatorPages() - 1, modulatorPage + delta);
            else if (slot.effectUuid.isEmpty())
            {
                const auto source = TrackControllers::sourceOf (engine, track);
                if (source == "plugin")
                    engine.performTrackAction (ACTION_ADDRESS_TRACK_SET_PARAMETER_PAGE, track, { "", juce::String (engine.getPluginParameterPage (track, {}) + delta) });
                else if (source == "device" && ui.deviceDefinitions != nullptr)
                {
                    // A device's definition: its pages, then the next section's (the sections aren't in the upper row here)
                    auto& definitions = *ui.deviceDefinitions;
                    const auto device = definitions.getTrackDeviceName (track);
                    const auto view = definitions.getView (device);
                    const int sections = definitions.forDevice (device).sections.size();
                    if (view.page + delta >= 0 && view.page + delta < definitions.getNumPages (device))
                        definitions.changePage (device, delta);
                    else if (juce::isPositiveAndBelow (view.section + delta, sections))
                    {
                        definitions.setSection (device, view.section + delta);
                        if (delta < 0)
                            definitions.changePage (device, definitions.getNumPages (device) - 1);  // Its last page
                    }
                }
            }
            else if (slot.type == "plugin")
                engine.performTrackAction (ACTION_ADDRESS_TRACK_SET_PARAMETER_PAGE, track, { slot.effectUuid, juce::String (engine.getPluginParameterPage (track, slot.effectUuid) + delta) });
            else
                builtInPages[slot.effectUuid] = juce::jlimit (0, numPages() - 1, builtInPages[slot.effectUuid] + delta);
            return true;
        }
        default: break;
    }
    return false;
}

bool DevicePage::getButtonColour (int cc, juce::Colour& colour)
{
    switch (cc)
    {
        case Push2::device: colour = ShepherdColours::white; return true;
        case Push2::addDevice: case Push2::browse: colour = ShepherdColours::grayLight; return true;
        case Push2::left: colour = selected >= 0 ? ShepherdColours::white : ShepherdColours::black; return true;
        case Push2::right: colour = selected < (int) getSlots().size() - 1 ? ShepherdColours::white : ShepherdColours::black; return true;
        case Push2::pageLeft: case Push2::pageRight: colour = numPages() > 1 ? ShepherdColours::white : ShepherdColours::black; return true;
        default: break;
    }
    return false;
}

void DevicePage::showAddMenu()
{
    MenuModel menu;
    menu.addSectionHeader ("Add an effect to track " + juce::String (track + 1));
    menu.addSectionHeader ("MIDI effects");
    for (const auto& type : MidiEffects::getTypes())
        menu.addItem (BuiltInEffects::getName (type), [this, type]
        {
            const auto uuid = ui.audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_ADD_EFFECT, track, { type }).result.getProperty ("effect", "").toString();
            const auto slots = getSlots();
            for (int i = 0; i < (int) slots.size(); ++i)
                if (slots[(size_t) i].effectUuid == uuid)
                    selected = i;
        });
    menu.addSectionHeader ("Audio effects");
    for (const auto& type : BuiltInEffects::getTypes())
        menu.addItem (BuiltInEffects::getName (type), [this, type]
        {
            ui.audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_ADD_EFFECT, track, { type });
            selected = (int) getSlots().size() - 1;
        });
    for (const auto& plugin : ui.audioEngine->getEffectPlugins())
        menu.addItem (plugin.name, [this, identifier = plugin.createIdentifierString()]
        {
            ui.audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_ADD_EFFECT, track, { "plugin", identifier });
            selected = (int) getSlots().size() - 1;
        });
    ui.openPushPage (std::make_unique<PushListPage> (std::move (menu)));
}

juce::String DevicePage::recordSourceName (const juce::String& input) const
{
    if (! input.startsWith ("track:"))
        return (input.containsChar ('-') ? "inputs " : "input ") + input;
    const auto uuid = input.fromFirstOccurrenceOf ("track:", false, false);
    const auto tracks = ShepherdModel::getTracks (ui.state());
    for (size_t t = 0; t < tracks.size(); ++t)
        if (tracks[t].getProperty (ShepherdIDs::uuid).toString() == uuid)
            return "track " + juce::String ((int) t + 1) + " (" + tracks[t].getProperty (ShepherdIDs::name).toString() + ")";
    return "a removed track";
}

void DevicePage::showSourceMenu (ShepherdUI& ui, int track)
{
    auto& engine = *ui.audioEngine;
    const auto source = TrackControllers::sourceOf (engine, track);
    const auto trackUuid = ShepherdModel::getTracks (ui.state())[(size_t) track].getProperty (ShepherdIDs::uuid).toString();
    auto setSource = [&ui, track] (const juce::String& value)
    {
        return [&ui, track, value] { ui.audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_SOURCE, track, { value }); };
    };
    MenuModel menu;
    menu.addSectionHeader ("Source of track " + juce::String (track + 1));
    menu.addItem ("None", true, source == "none", setSource ("none"));
    MenuModel midi;
    midi.addSectionHeader ("MIDI output devices");
    const auto current = ShepherdModel::getTracks (ui.state())[(size_t) track].getProperty (ShepherdIDs::outputHardwareDeviceName).toString();
    for (const auto& device : ui.state().getChildWithName (ShepherdIDs::HARDWARE_DEVICES))
    {
        if ((int) device.getProperty (ShepherdIDs::type, -1) != HardwareDeviceType::output)
            continue;
        const auto name = device.getProperty (ShepherdIDs::name).toString();
        const bool isCurrent = source == "device" && (name == current || device.getProperty (ShepherdIDs::shortName).toString() == current);
        midi.addItem (name, true, isCurrent, [&ui, track, name, trackUuid]
        {
            ui.audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_SOURCE, track, { "device" });
            ui.sequencer.performAction (ACTION_ADDRESS_TRACK_SET_HARDWARE_DEVICE, { trackUuid, name });
        });
    }
    if (midi.items.empty())
        midi.addItem ("No output devices configured", false, false, {});
    menu.addSubMenu ("Ext Device", midi);
    menu.items.back().checked = source == "device";

    MenuModel plugins;
    const auto description = engine.getTrackAudioState (track, false).getProperty (TrackAudioIDs::pluginDescription).toString();
    for (const auto& plugin : engine.getInstrumentPlugins())
        plugins.addItem (plugin.name, true, source == "plugin" && description.contains (plugin.fileOrIdentifier), [&ui, track, identifier = plugin.createIdentifierString()]
        {
            ui.audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_INSTRUMENT, track, { identifier });
        });
    menu.addSubMenu ("Plugin", plugins);
    menu.items.back().checked = source == "plugin";
    menu.addItem ("Audio", true, source == "audio", setSource ("audio"));
    ui.openPushPage (std::make_unique<PushListPage> (std::move (menu)));
}

void DevicePage::draw (juce::Graphics& g)
{
    // (The chain is the upper row.) The macro knobs, or the page of parameters shown, then the selected effect's
    // visualization
    const auto slots = getSlots();
    const auto colour = ShepherdColours::trackColour (track);
    if (! juce::isPositiveAndBelow (selected, (int) slots.size()))
    {
        const int pages = numMacroPages();
        if (pages > 1)
            text (g, juce::String (macroPage + 1) + " / " + juce::String (pages), { 6.0f, 118.0f, 948.0f, 16.0f },
                  12.0f, ShepherdColours::grayLight, juce::Justification::centredRight);
        return;
    }
    const auto& selectedDevice = slots[(size_t) selected];
    if (selectedDevice.type == "modulators")
    {
        // The slot's page, and its shape and value (or how to add targets); an empty slot: how to choose its type
        const int m = modulatorSlot;
        const int type = ui.audioEngine->getModulatorType (track, m);
        if (type == Modulators::none)
        {
            text (g, "Modulator " + juce::String (m + 1) + " is empty: press its button below to choose its type",
                  { 8.0f, 40.0f, 944.0f, 40.0f }, 16.0f, ShepherdColours::grayLight, juce::Justification::centred);
            return;
        }
        const auto name = Modulators::getName (m, type);
        const int pages = numModulatorPages();
        const bool targetsPage = modulatorPage == pages - 1;
        const auto targets = ui.audioEngine->getModulations (track, m);
        text (g, name + ": " + modulatorPageName (modulatorPage) + "   (page " + juce::String (modulatorPage + 1) + " of " + juce::String (pages) + ")",
              { 6.0f, 112.0f, 400.0f, 14.0f }, 12.0f, ShepherdColours::grayLight, juce::Justification::centredLeft);
        if (targetsPage && targets.empty())
        {
            text (g, "No targets: hold Shift and touch a knob of the instrument or an effect, then Modulate with " + name,
                  { 8.0f, 40.0f, 944.0f, 40.0f }, 16.0f, ShepherdColours::grayLight, juce::Justification::centred);
            return;
        }
        if (modulatorView == nullptr)
            modulatorView = std::make_unique<ModulatorVisualization> (TrackAudioEngine::modulatorColour (m));
        auto* view = static_cast<ModulatorVisualization*> (modulatorView.get());
        view->setAccent (TrackAudioEngine::modulatorColour (m));
        std::array<float, Modulators::maxParameters> values {};
        const auto specs = Modulators::getParameters (type);
        for (int i = 0; i < (int) specs.size() && i < Modulators::maxParameters; ++i)
            values[(size_t) i] = ui.audioEngine->getModulatorParameter (track, m, specs[(size_t) i].id);
        view->setModulator (type, values, type == Modulators::steps ? ui.audioEngine->getModulatorStep (track, m) : -1);
        view->pushValue (ui.audioEngine->getModulatorOutput (track, m));
        if (modulatorPage == 0 && getModulatorControllers().size() <= 7)
        {
            view->setBounds (846, 34, 108, 72);  // Where the 8th knob would be
            juce::Graphics::ScopedSaveState state (g);
            g.setOrigin (view->getPosition());
            view->paint (g);
        }
        return;
    }
    const auto plugin = selectedDevice.effectUuid.isEmpty() ? ui.audioEngine->getInstrumentSlot (track)
                                                    : selectedDevice.type == "plugin" ? ui.audioEngine->getEffectPluginSlot (track, selectedDevice.effectUuid) : nullptr;
    if (plugin != nullptr && plugin->instance == nullptr && ! plugin->loading)
    {
        text (g, TrackControllers::unavailablePluginText (*plugin), { 8.0f, 22.0f, 944.0f, 114.0f }, 16.0f,
              ShepherdColours::grayLight, juce::Justification::centred);
        return;
    }
    if (slots[(size_t) selected].effectUuid.isEmpty() && TrackControllers::sourceOf (*ui.audioEngine, track) == "device" && ui.deviceDefinitions != nullptr)
    {
        // A device's definition: the section and its page (Page left/right go on to the next section)
        const auto device = ui.deviceDefinitions->getTrackDeviceName (track);
        const auto& definition = ui.deviceDefinitions->forDevice (device);
        const auto view = ui.deviceDefinitions->getView (device);
        if (juce::isPositiveAndBelow (view.section, definition.sections.size()))
            text (g, definition.sections[view.section] + (numPages() > 1 ? ", page " + juce::String (view.page + 1) + " of " + juce::String (numPages()) : juce::String())
                      + (definition.sections.size() > 1 ? "  (section " + juce::String (view.section + 1) + " of " + juce::String (definition.sections.size()) + ")" : juce::String()),
                  { 6.0f, 118.0f, 400.0f, 16.0f }, 12.0f, ShepherdColours::grayLight, juce::Justification::centredLeft);
    }
    else if (numPages() > 1 && selectedDevice.type != "stonefirecomp")
        text (g, "Page " + juce::String (juce::jlimit (0, numPages() - 1, slots[(size_t) selected].effectUuid.isEmpty() || slots[(size_t) selected].type == "plugin"
                                                                     ? ui.audioEngine->getPluginParameterPage (track, slots[(size_t) selected].effectUuid)
                                                                     : builtInPages[slots[(size_t) selected].effectUuid]) + 1)
                  + " of " + juce::String (numPages()), { 6.0f, 118.0f, 100.0f, 16.0f }, 12.0f, ShepherdColours::grayLight, juce::Justification::centredLeft);

    // The selected effect's visualization (built-in effects)
    const auto& slot = slots[(size_t) selected];
    if (slot.effectUuid.isEmpty() || slot.type == "plugin")
        return;
    juce::ValueTree effect;
    for (const auto& e : ui.audioEngine->getTrackAudioState (track, false))
        if (e.getProperty (TrackAudioIDs::uuid).toString() == slot.effectUuid)
            effect = e;
    auto get = [&effect, &slot] (const juce::String& id, float fallback)
    {
        for (const auto& spec : BuiltInEffects::getParameters (slot.type))
            if (spec.id == id)
                return (float) effect.getProperty (spec.id, spec.defaultValue);
        return fallback;
    };
    const auto value = [&get] (const juce::String& id, float fallback)
    {
        return juce::jlimit (0.0f, 1.0f, get (id, fallback) * 0.01f);
    };
    if (slot.type == "tape")
    {
        drawTape (g, value ("slam", 50.0f), value ("bump", 50.0f), ui.audioEngine->getEffectInputLevel (slot.effectUuid),
                  slot.bypassed ? ShepherdColours::grayLight : tapeAccent);
        return;
    }
    if (slot.type == "stonefirecomp")
    {
        const auto fire = slot.bypassed ? ShepherdColours::grayLight : fireAccent;
        const auto stone = slot.bypassed ? ShepherdColours::grayLight : stoneAccent;
        if (builtInPages[slot.effectUuid] == 0)
        {
            auto band = [&] (float x, juce::Colour accent, const juce::String& title, const juce::String& id)
            {
                auto chart = effectPanel (g, { x, 91.0f, 472.0f, 45.0f }, accent, title);
                const auto threshold = value (id + "Threshold", 100.0f);
                const auto attack = value (id + "Attack", 50.0f);
                const auto release = value (id + "Release", 50.0f);
                const float thresholdY = chart.getBottom() - (1.0f + threshold * (chart.getHeight() - 2.0f));
                g.setColour (accent.withAlpha (0.38f));
                g.drawHorizontalLine (juce::roundToInt (thresholdY), chart.getX(), chart.getRight());
                const float attackEnd = chart.getX() + chart.getWidth() * (0.12f + attack * 0.3f);
                const float releaseEnd = chart.getRight() - chart.getWidth() * (0.06f + release * 0.28f);
                juce::Path envelope;
                envelope.startNewSubPath (chart.getX(), chart.getBottom());
                envelope.quadraticTo (attackEnd, chart.getBottom(), attackEnd, chart.getY());
                envelope.lineTo (releaseEnd, chart.getY());
                envelope.quadraticTo (releaseEnd, chart.getBottom(), chart.getRight(), chart.getBottom());
                g.setColour (accent);
                g.strokePath (envelope, juce::PathStrokeType (1.5f));
            };
            band (4.0f, fire, "FIRE   /   1 OF 2", "fire");
            band (484.0f, stone, "STONE", "stone");
        }
        else
        {
            auto body = effectPanel (g, { 244.0f, 22.0f, 712.0f, 114.0f }, stone, "STONEFIRE COMP   /   2 OF 2");
            auto legend = body.removeFromBottom (18.0f);
            const auto chart = body.reduced (0.0f, 9.0f);
            const float crossover = chart.getX() + chart.getWidth() * (0.12f + 0.76f * value ("range", 50.0f));
            const float blend = chart.getWidth() * 0.09f;
            const float intensity = 0.18f + 0.42f * value ("ratio", 100.0f);
            const float low = chart.getBottom(), high = chart.getY();
            auto band = [&] (juce::Colour accent, float start, float end)
            {
                juce::Path response;
                response.startNewSubPath (chart.getX(), start);
                response.lineTo (crossover - blend, start);
                response.cubicTo (crossover, start, crossover, end, crossover + blend, end);
                response.lineTo (chart.getRight(), end);
                auto fill = response;
                fill.lineTo (chart.getRight(), low);
                fill.lineTo (chart.getX(), low);
                fill.closeSubPath();
                g.setGradientFill (juce::ColourGradient (accent.withAlpha (intensity), 0.0f, high,
                                                        accent.withAlpha (0.08f), 0.0f, low, false));
                g.fillPath (fill);
                g.setColour (accent);
                g.strokePath (response, juce::PathStrokeType (1.6f));
            };
            band (stone, high, low);
            band (fire, low, high);
            g.setColour (ShepherdColours::grayLight.withAlpha (0.45f));
            g.drawVerticalLine (juce::roundToInt (crossover), high - 4.0f, low);
            text (g, "STONE", legend.removeFromLeft (90.0f), 12.0f, stone, juce::Justification::centredLeft);
            text (g, "FIRE", legend.removeFromRight (90.0f), 12.0f, fire, juce::Justification::centredRight);
            text (g, "ADAPTIVE SPLIT", legend, 12.0f, ShepherdColours::grayLight, juce::Justification::centred);
        }
        return;
    }
    if (const auto* airwindows = airwindowsView (slot.type))
    {
        const int numKnobs = (int) BuiltInEffects::getParameters (slot.type).size();
        drawAirwindowsEffect (g, *airwindows, slot.name, numKnobs, get, ui.audioEngine->getEffectInputLevel (slot.effectUuid), slot.bypassed);
        return;
    }
    std::unique_ptr<FxVisualization> visualization;
    if (slot.type == "filter")
    {
        auto v = std::make_unique<FilterVisualization> (colour);
        v->setValues (juce::roundToInt (get ("mode", 0.0f)), get ("cutoff", 2000.0f), get ("resonance", 0.707f));
        visualization = std::move (v);
    }
    else if (slot.type == "delay")
    {
        auto v = std::make_unique<DelayVisualization> (colour);
        v->setValues (get ("time", 375.0f), get ("feedback", 35.0f) * 0.01f, get ("mix", 30.0f) * 0.01f);
        visualization = std::move (v);
    }
    else if (slot.type == "reverb")
    {
        auto v = std::make_unique<ReverbVisualization> (colour);
        v->setValues (get ("size", 50.0f) * 0.01f, get ("damping", 50.0f) * 0.01f, get ("width", 100.0f) * 0.01f, get ("mix", 25.0f) * 0.01f);
        visualization = std::move (v);
    }
    else if (slot.type == "drive")
    {
        auto v = std::make_unique<DriveVisualization> (colour);
        v->setValues (get ("drive", 12.0f), get ("tone", 8000.0f), get ("mix", 100.0f) * 0.01f);
        v->setInputLevel (ui.audioEngine->getEffectInputLevel (slot.effectUuid));
        visualization = std::move (v);
    }
    else if (slot.type == "compressor")
    {
        auto v = std::make_unique<CompressorVisualization> (colour);
        v->setValues (get ("threshold", -18.0f), get ("ratio", 4.0f), get ("makeup", 0.0f));
        v->setInputLevel (ui.audioEngine->getEffectInputLevel (slot.effectUuid));
        visualization = std::move (v);
    }
    else if (slot.type == "eq")
    {
        auto v = std::make_unique<EqVisualization> (colour);
        const auto specs = BuiltInEffects::getParameters ("eq");
        EqVisualization::Bands bands;
        for (int b = 0; b < BuiltInEffects::numEqBands; ++b)
        {
            auto value = [&] (int k) { const auto& spec = specs[(size_t) (b * 3 + k)]; return (float) effect.getProperty (spec.id, spec.defaultValue); };
            bands[(size_t) b] = { value (0), value (1), value (2) };
        }
        v->setBands (bands);
        visualization = std::move (v);
    }
    if (visualization == nullptr)
        return;
    // Right of the last knob used (from the top, the upper row's labels aside), or under the knobs if they are many
    // (a strip, right of the page number)
    const auto knobs = getKnobs();
    int knobsUsed = 0;
    for (int k = 0; k < 8; ++k)
        if (knobs[(size_t) k].title.isNotEmpty())
            knobsUsed = k + 1;
    const auto area = knobsUsed <= 5 ? juce::Rectangle<int> (knobsUsed * 120 + 8, 22, 960 - knobsUsed * 120 - 14, 114)
                                     : juce::Rectangle<int> (110, 114, 844, 24);
    visualization->setEffectOn (! slot.bypassed);
    visualization->setSize (area.getWidth(), area.getHeight());
    const juce::Graphics::ScopedSaveState saved (g);
    g.setOrigin (area.getPosition());
    visualization->paintEntireComponent (g, false);
}

//==============================================================================
// DeviceUIPage

namespace pu = shepherd::pushui;

bool DeviceUIPage::hasPage (ShepherdUI& ui, int track, const juce::String& effectUuid)
{
    if (ui.audioEngine == nullptr)
        return false;
    if (effectUuid.isEmpty())
    {
        if (TrackControllers::sourceOf (*ui.audioEngine, track) != "plugin")
            return false;
        const auto slot = ui.audioEngine->getInstrumentSlot (track);
        return slot != nullptr && slot->instance != nullptr;
    }
    const auto slot = ui.audioEngine->getEffectPluginSlot (track, effectUuid);
    return slot != nullptr && slot->instance != nullptr;
}

DeviceUIPage::DeviceUIPage (ShepherdUI& uiToUse, int trackToShow, const juce::String& effectUuidToShow)
    : ui (uiToUse), track (trackToShow), effectUuid (effectUuidToShow)
{
    if (ui.audioEngine != nullptr)
    {
        const auto pluginSlot = effectUuid.isEmpty() ? ui.audioEngine->getInstrumentSlot (track) : ui.audioEngine->getEffectPluginSlot (track, effectUuid);
        slot = pluginSlot;
        instance = pluginSlot != nullptr ? pluginSlot->instance.get() : nullptr;
       #if SHEPHERD_CA72
        ladderSynth = effectUuid.isEmpty() && instance != nullptr && pluginSlot->description.fileOrIdentifier == LadderSynth::identifier;
       #endif
        if (instance != nullptr && ! ladderSynth)
            bundled = BundledInstruments::kindOf (pluginSlot->description);
        if (hasBuiltInPage())
        {
            instrumentPages = BundledInstruments::getControlPages (pluginSlot->description);
            return;
        }
        // The plugin's own page, if it has one: opened when the plugin can be reached (now or in update()), its frames
        // asked in update(); until then (or if it has none), the generic page
        const auto tracks = ShepherdModel::getTracks (ui.state());
        auto trackName = juce::isPositiveAndBelow (track, (int) tracks.size()) ? tracks[(size_t) track].getProperty (ShepherdIDs::name).toString() : juce::String();
        if (trackName.isEmpty())
            trackName = "Track " + juce::String (track + 1);
        connection = PushUIConnection::connect (pluginSlot, trackName, ShepherdColours::trackColour (track));
        if (connection != nullptr && connection->isReady())
            sendOpen();
    }
    buildSections();
}

DeviceUIPage::~DeviceUIPage()
{
    if (connection != nullptr && opened)
    {
        connection->cancelCallbacks();
        connection->send (pu::makeMessage (pu::MessageType::close), nullptr);
    }
}

void DeviceUIPage::sendOpen()
{
    openSent = true;
    send (pu::MessageType::open, pu::Object().set (pu::fVersion, (int) pu::protocolVersion).set (pu::fWidth, pu::displayWidth).set (pu::fHeight, pu::displayHeight)
                                             .set (pu::fStyle, PushUIDisplayList::makeStyle (ShepherdColours::trackColour (track)).toObject())
                                             .set (pu::fHostName, "Shepherd"));
}

void DeviceUIPage::stopPage()
{
    if (connection != nullptr)
        connection->cancelCallbacks();
    connection.reset();
    opened = false;
}

void DeviceUIPage::buildSections()
{
    // The plugin's parameter groups (their parameters, from all levels), in pages of 8; the parameters outside groups
    // first. Without groups: pages of 8 parameters.
    sections.clear();
    if (instance == nullptr)
        return;
    const auto& parameters = instance->getParameters();
    auto indexOf = [&parameters] (const juce::AudioProcessorParameter* parameter) { return parameters.indexOf (const_cast<juce::AudioProcessorParameter*> (parameter)); };
    auto addSections = [this] (const juce::String& name, const juce::Array<int>& indices)
    {
        for (int first = 0; first < indices.size(); first += 8)
        {
            Section section;
            section.name = indices.size() <= 8 || first == 0 ? name : name + " " + juce::String (first / 8 + 1);
            for (int i = first; i < juce::jmin (indices.size(), first + 8); ++i)
                section.parameters.add (indices[i]);
            sections.push_back (section);
        }
    };
    juce::Array<int> ungrouped;
    std::vector<std::pair<juce::String, juce::Array<int>>> groups;
    for (const auto* node : instance->getParameterTree())
    {
        if (const auto* parameter = node->getParameter())
        {
            if (const int index = indexOf (parameter); index >= 0)
                ungrouped.add (index);
        }
        else if (const auto* group = node->getGroup())
        {
            juce::Array<int> indices;
            for (const auto* parameter : group->getParameters (true))
                if (const int index = indexOf (parameter); index >= 0)
                    indices.add (index);
            if (! indices.isEmpty())
                groups.emplace_back (group->getName().isNotEmpty() ? group->getName() : "Group " + juce::String (groups.size() + 1), indices);
        }
    }
    if (groups.empty())
    {
        // No groups (or no tree): pages of 8 parameters, named by their range
        juce::Array<int> all;
        for (int i = 0; i < parameters.size(); ++i)
            all.add (i);
        for (int first = 0; first < all.size(); first += 8)
        {
            Section section;
            section.name = juce::String (first + 1) + "-" + juce::String (juce::jmin (all.size(), first + 8));
            for (int i = first; i < juce::jmin (all.size(), first + 8); ++i)
                section.parameters.add (i);
            sections.push_back (section);
        }
        return;
    }
    if (! ungrouped.isEmpty())
        addSections ("Main", ungrouped);
    for (const auto& [name, indices] : groups)
        addSections (name, indices);
}

void DeviceUIPage::update()
{
    // Closes if the plugin is gone or replaced, or another track is selected
    const auto pluginSlot = slot.lock();
    const auto current = ui.audioEngine == nullptr ? nullptr
                       : effectUuid.isEmpty() ? ui.audioEngine->getInstrumentSlot (track) : ui.audioEngine->getEffectPluginSlot (track, effectUuid);
    const bool stillThere = pluginSlot != nullptr && current == pluginSlot && pluginSlot->instance.get() == instance && instance != nullptr
                            && (! effectUuid.isEmpty() || TrackControllers::sourceOf (*ui.audioEngine, track) == "plugin")
                            && track < (int) ShepherdModel::getTracks (ui.state()).size() && ui.selectedTrack == track;
    if (! stillThere)
    {
        stopPage();
        if (close)
            close();
        return;
    }
    // The plugin's page: opened once the plugin can be reached (none if it doesn't answer), then a frame (if it
    // changed) at its frame rate
    if (connection != nullptr && connection->hasFailed())
        stopPage();
    if (connection != nullptr && ! openSent && connection->isReady())
        sendOpen();
    if (connection != nullptr && openSent && ! opened && ! connection->isWaiting())
        stopPage();  // Answered without Hello: no page
    if (connection != nullptr && opened && ! connection->isWaiting())
    {
        const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
        const int frameRate = displayList.hasFrame() ? displayList.getLayout().frameRate : 30;
        if (now - lastFrameRequest >= 1.0 / (double) frameRate - 0.005)
        {
            lastFrameRequest = now;
            send (pu::MessageType::requestFrame, pu::Object().set (pu::fRevision, (int64_t) displayList.getRevision()));
        }
    }
}

void DeviceUIPage::send (pu::MessageType type, pu::Object object)
{
    if (connection == nullptr)
        return;
    if (! connection->send (pu::makeMessage (type, std::move (object)), [this] (const pu::Message& answer) { handleAnswer (answer); }))
        stopPage();  // (the plugin doesn't answer any more)
}

void DeviceUIPage::handleAnswer (const pu::Message& answer)
{
    switch (answer.type)
    {
        case pu::MessageType::hello:
            opened = true;
            break;
        case pu::MessageType::frame:
            displayList.applyFrame (answer.object);
            lastFrameChange = juce::Time::getMillisecondCounterHiRes() * 0.001;
            updateLists();
            break;
        default:
            break;
    }
    if (const auto requests = answer.object.getList (pu::fRequests); ! requests.empty())
    {
        // Later (not while a message is being answered), as if asked from the Push
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ShepherdUI> (&ui), page = this, requests]
        {
            if (safe == nullptr)
                return;
            for (const auto& p : safe->pushPages())
                if (p.get() == page)
                    return page->handleRequests (requests);
        });
    }
}

void DeviceUIPage::handleRequests (const pu::List& requests)
{
    const juce::ScopedValueSetter<bool> fromPush (ui.actingFromPush, true);
    for (const auto& item : requests)
    {
        const auto& r = item.getObject();
        const int requestId = (int) r.getInt (pu::fRequestId);
        switch ((pu::Request) r.getInt (pu::fCommand))
        {
            case pu::Request::notify:
                ui.notify (juce::String (r.getString (pu::fText)));
                break;
            case pu::Request::confirm:
                ui.askConfirmation (instance != nullptr ? instance->getName() : juce::String(),
                                    juce::String (r.getString (pu::fText)), juce::String (r.getString (pu::fLabel)),
                                    [this, requestId, uiPointer = &ui]
                                    {
                                        for (const auto& p : uiPointer->pushPages())
                                            if (p.get() == this)
                                                return sendResult (requestId, false, 0, {});
                                    },
                                    [this, requestId, uiPointer = &ui]
                                    {
                                        for (const auto& p : uiPointer->pushPages())
                                            if (p.get() == this)
                                                return sendResult (requestId, true, 0, {});
                                    });
                break;
            case pu::Request::textEntry:
            {
                juce::StringArray suggestions;
                for (const auto& suggestion : r.getList (pu::fLists))
                    suggestions.add (juce::String (suggestion.getString()));
                ui.askText (juce::String (r.getString (pu::fTitle)), juce::String (r.getString (pu::fText)), suggestions,
                            [this, requestId, uiPointer = &ui] (const juce::String& text)
                            {
                                for (const auto& p : uiPointer->pushPages())
                                    if (p.get() == this)
                                        return sendResult (requestId, false, 0, text);
                            },
                            false,
                            [this, requestId, uiPointer = &ui]
                            {
                                for (const auto& p : uiPointer->pushPages())
                                    if (p.get() == this)
                                        return sendResult (requestId, true, 0, {});
                            });
                break;
            }
            case pu::Request::menu:
            {
                const auto respond = [this, requestId, uiPointer = &ui] (bool cancelled, int id)
                {
                    for (const auto& page : uiPointer->pushPages())
                        if (page.get() == this)
                            return sendResult (requestId, cancelled, id, {});
                };
                std::function<MenuModel (const pu::List&)> makeMenu = [&] (const pu::List& items)
                {
                    MenuModel menu;
                    for (const auto& entry : items)
                    {
                        const auto& o = entry.getObject();
                        const auto label = juce::String (o.getString (pu::fLabel));
                        const auto submenu = o.getList (pu::fLists);
                        if (o.getBool (pu::fHeader))
                            menu.addSectionHeader (label);
                        else if (! submenu.empty())
                            menu.addSubMenu (label, makeMenu (submenu));
                        else
                            menu.addItem (label, true, o.getBool (pu::fChecked), [respond, id = (int) o.getInt (pu::fId)]
                            {
                                respond (false, id);
                            });
                    }
                    return menu;
                };
                auto menu = makeMenu (r.getList (pu::fLists));
                if (const auto title = juce::String (r.getString (pu::fTitle)); title.isNotEmpty())
                {
                    MenuModel titled;
                    titled.addSectionHeader (title);
                    for (const auto& i : menu.items)
                        titled.items.push_back (i);
                    menu = titled;
                }
                const bool hasSubmenus = std::any_of (menu.items.begin(), menu.items.end(), [] (const auto& item) { return item.hasSubmenu; });
                if (hasSubmenus)
                    ui.openPushPage (std::make_unique<MenuPage> (menu));
                else
                    ui.openPushPage (std::make_unique<PushListPage> (std::move (menu), [respond] { respond (true, 0); }));
                break;
            }
        }
    }
}

void DeviceUIPage::sendResult (int requestId, bool cancelled, int index, const juce::String& text)
{
    send (pu::MessageType::result, pu::Object().set (pu::fRequestId, requestId).set (pu::fCancelled, cancelled).set (pu::fIndex, index).set (pu::fText, text.toStdString()));
}

uint32_t DeviceUIPage::modifiers() const
{
    // (Select is not used: modSelect is never set)
    return (ui.push.isButtonPressed (Push2::shift) ? pu::modShift : 0u)
           | (ui.push.isButtonPressed (Push2::deleteButton) ? pu::modDelete : 0u);
}

juce::String DeviceUIPage::controllerFor (int parameter) const
{
    return effectUuid.isEmpty() ? "param:" + juce::String (parameter) : "fx:" + effectUuid + ":" + juce::String (parameter);
}

juce::StringArray DeviceUIPage::getControllers()
{
    // The controller of each knob ("" for the plugin page's knobs without a parameter)
    juce::StringArray controllers;
    if (hasBuiltInPage())
    {
        if (const auto* page = currentInstrumentPage())
            for (const int parameter : page->parameters())
                controllers.add (controllerFor (parameter));
        return controllers;
    }
    if (isCustom())
    {
        // A bound knob's parameter: the one with its name (or at its index)
        const auto parameters = instance != nullptr ? instance->getParameters() : juce::Array<juce::AudioProcessorParameter*>();
        for (const auto& knob : displayList.getLayout().knobs)
        {
            int parameter = knob.parameter;
            if (! knob.parameterName.empty())
                for (int i = 0; i < parameters.size(); ++i)
                    if (parameters[i]->getName (100) == juce::String (knob.parameterName))
                    {
                        parameter = i;
                        break;
                    }
            controllers.add (juce::isPositiveAndBelow (parameter, parameters.size()) ? controllerFor (parameter) : juce::String());
        }
        return controllers;
    }
    if (juce::isPositiveAndBelow (selected, (int) sections.size()))
        for (int parameter : sections[(size_t) selected].parameters)
            controllers.add (controllerFor (parameter));
    return controllers;
}

std::array<PushDisplay::KnobInfo, 8> DeviceUIPage::getKnobs()
{
    std::array<PushDisplay::KnobInfo, 8> knobs {};
    if (ui.audioEngine == nullptr)
        return knobs;
    const auto controllers = getControllers();
    const auto colour = ShepherdColours::trackColour (track);
    for (int k = 0; k < juce::jmin (8, controllers.size()); ++k)
    {
        const pu::Knob* declared = isCustom() ? &displayList.getLayout().knobs[k] : nullptr;
        if (controllers[k].isEmpty())
        {
            // A knob of the plugin's page
            if (declared != nullptr && ! declared->title.empty())
                knobs[(size_t) k] = { juce::String (declared->title), juce::String (declared->valueText),
                                      PushUIDisplayList::resolve (declared->colour, colour, colour), declared->value, declared->round,
                                      declared->bipolar, declared->modulation };
            continue;
        }
        const auto info = TrackControllers::getInfo (*ui.audioEngine, ui.deviceDefinitions, track, controllers[k]);
        if (! info.valid)
            continue;
        const int master = ui.audioEngine->getMasterKnobOf (track, controllers[k]);
        auto name = info.name;
        if (const auto* page = hasBuiltInPage() ? currentInstrumentPage() : nullptr)  // ("Pad 3 Timbre" on pad 3's page...)
            name = BundledInstrumentEditor::withoutNumberedPrefix (name, page->name);
        const auto title = declared != nullptr && ! declared->title.empty() ? juce::String (declared->title) : name.toUpperCase().substring (0, 14);
        knobs[(size_t) k] = { title + (master >= 0 ? " [" + juce::String (master + 1) + "]" : juce::String()), info.valueText,
                              declared != nullptr ? PushUIDisplayList::resolve (declared->colour, colour, colour) : colour, info.value,
                              declared == nullptr || declared->round, declared != nullptr && declared->bipolar,
                              declared != nullptr ? declared->modulation : std::vector<float>() };
    }
    if (const auto* page = hasBuiltInPage() ? currentInstrumentPage() : nullptr)
    {
        // The group's colour; percentages for the plain controls (the others show their text)
        size_t k = 0;
        for (const auto& group : page->groups)
            for (size_t i = 0; i < group.parameters.size() && k < knobs.size(); ++i, ++k)
            {
                auto& knob = knobs[k];
                knob.colour = juce::Colour (group.colour);
                knob.round = false;
                const auto info = TrackControllers::getInfo (*ui.audioEngine, ui.deviceDefinitions, track, controllers[(int) k]);
                if (info.valid && info.numSteps < 2 && knob.position >= 0.0f
                    && BundledInstrumentEditor::isPlain (*instance->getParameters()[group.parameters[i]]))
                    knob.value = juce::String (juce::roundToInt (100.0f * knob.position)) + "%";
            }
    }
    if (bundled == BundledInstruments::Kind::macroOscillator)
    {
        if (knobs[0].value == "Virtual Analog") knobs[0].value = "Analog";
        if (knobs[0].value == "Waveshaping") knobs[0].value = "Waveshape";
    }
    return knobs;
}

void DeviceUIPage::knobIncrement (int knob, int increment)
{
    if (juce::isPositiveAndBelow (knob, 8))
        touchedWithShift[(size_t) knob] = false;
    const auto controllers = getControllers();
    if (ui.audioEngine == nullptr || ! juce::isPositiveAndBelow (knob, controllers.size()))
        return;
    if (const auto* list = isCustom() ? findList (knob) : nullptr)
        scrollList (*list, increment);
    else if (controllers[knob].isNotEmpty())
        DevicePage::incrementController (ui, track, controllers[knob], increment);
    else if (isCustom())
        send (pu::MessageType::knob, pu::Object().set (pu::fIndex, knob).set (pu::fIncrement, increment).set (pu::fModifiers, modifiers()));
}

void DeviceUIPage::knobTouched (int knob, bool touched)
{
    if (isCustom())
        send (pu::MessageType::knobTouch, pu::Object().set (pu::fIndex, knob).set (pu::fTouched, touched));
    // Shift + touch (released without turning it: Shift + turn is a fine step): assign the parameter to a macro knob
    if (! juce::isPositiveAndBelow (knob, 8))
        return;
    if (touched)
    {
        touchedWithShift[(size_t) knob] = ui.push.isButtonPressed (Push2::shift);
        return;
    }
    if (! std::exchange (touchedWithShift[(size_t) knob], false) || ui.audioEngine == nullptr)
        return;
    const auto controllers = getControllers();
    if (juce::isPositiveAndBelow (knob, controllers.size()) && controllers[knob].isNotEmpty())
        DevicePage::showAssignMenu (ui, track, controllers[knob]);
}

bool DeviceUIPage::jogIncrement (int increment)
{
    if (const auto* list = isCustom() ? findList (-1) : nullptr)
    {
        scrollList (*list, increment);
        return true;
    }
    if (! isCustom() || ! displayList.getLayout().usesJog)
        return false;
    send (pu::MessageType::jog, pu::Object().set (pu::fIncrement, increment));
    return true;
}

namespace
{
    PushButtonInfo buttonInfo (const pu::Button& b, juce::Colour trackColour)
    {
        return { juce::String (b.label), PushUIDisplayList::resolve (b.colour, trackColour, ShepherdColours::black), b.pulse, b.highlighted };
    }
}

std::array<PushButtonInfo, 8> DeviceUIPage::getUpperRow()
{
    std::array<PushButtonInfo, 8> row;
    row[0] = { "< Back", ShepherdColours::white };
    const auto colour = ShepherdColours::trackColour (track);
    if (hasBuiltInPage())
    {
        // Back, Presets, then its pages (if it has more than one), or Open SF2
        row[1] = { "Presets", ShepherdColours::white };
        if (bundled == BundledInstruments::Kind::soundFont)
            row[2] = { "Open SF2", juce::Colour (0xffa7d588) };
        else if (instrumentPages.size() > 1)
            for (int i = 0; i < 6 && firstPageShown() + i < (int) instrumentPages.size(); ++i)
            {
                const auto& page = instrumentPages[(size_t) (firstPageShown() + i)];
                row[(size_t) i + 2] = { page.name, juce::Colour (page.groups.front().colour), false, firstPageShown() + i == instrumentPage };
            }
        return row;
    }
    row[1] = { "Presets", ShepherdColours::white };
    if (isCustom())
    {
        for (int i = 1; i < 7; ++i)
            row[(size_t) i + 1] = buttonInfo (displayList.getLayout().upperRow[i], colour);
        return row;
    }
    for (int i = 0; i < upperSections; ++i)
    {
        const int section = firstShown + i;
        if (juce::isPositiveAndBelow (section, (int) sections.size()))
            row[(size_t) i + 2] = { shortLabel (sections[(size_t) section].name), colour, false, section == selected };
    }
    return row;
}

void DeviceUIPage::upperRowPressed (int index)
{
    if (index == 0)
    {
        if (close)
            close();
        return;
    }
    if (hasBuiltInPage())
    {
        if (index == 1)
            showPresets();
        else if (bundled == BundledInstruments::Kind::soundFont)
        {
            if (index == 2)
                if (auto plugin = slot.lock())
                    ui.showPluginEditor (plugin, "SoundFont Player");
        }
        else if (juce::isPositiveAndBelow (firstPageShown() + index - 2, (int) instrumentPages.size()))
            instrumentPage = firstPageShown() + index - 2;
        return;
    }
    if (index == 1)
    {
        showPresets();
        return;
    }
    if (isCustom())
    {
        send (pu::MessageType::button, pu::Object().set (pu::fRow, (int) pu::rowUpper).set (pu::fIndex, index - 1).set (pu::fPressed, true).set (pu::fModifiers, modifiers()));
        return;
    }
    if (juce::isPositiveAndBelow (firstShown + index - 2, (int) sections.size()))
        selected = firstShown + index - 2;
}

int DeviceUIPage::firstPageShown() const
{
    // With more than 6 pages, the upper row shows the 6 around the current one
    return juce::jlimit (0, juce::jmax (0, (int) instrumentPages.size() - 6), instrumentPage - 2);
}

const BundledInstruments::ControlPage* DeviceUIPage::currentInstrumentPage() const
{
    if (instrumentPages.empty())
        return nullptr;
    return &instrumentPages[(size_t) juce::jlimit (0, (int) instrumentPages.size() - 1, instrumentPage)];
}

void DeviceUIPage::showPresets()
{
    const auto plugin = slot.lock();
    if (plugin == nullptr || plugin->instance == nullptr)
        return;
    const auto unusedName = isCustom() ? juce::String (displayList.getLayout().unusedProgramName) : juce::String();
    ui.openPushPage (std::make_unique<PushListPage> (ui.makePresetMenu (track, effectUuid, unusedName)));
}

std::array<PushButtonInfo, 8> DeviceUIPage::getLowerRow()
{
    std::array<PushButtonInfo, 8> row;
    const auto colour = ShepherdColours::trackColour (track);
    if (isCustom())
    {
        for (int i = 0; i < 8; ++i)
            row[(size_t) i] = buttonInfo (displayList.getLayout().lowerRow[i], colour);
        return row;
    }
    for (int i = 0; i < 8; ++i)
    {
        const int section = firstShown + upperSections + i;
        if (juce::isPositiveAndBelow (section, (int) sections.size()))
            row[(size_t) i] = { shortLabel (sections[(size_t) section].name), colour, false, section == selected };
    }
    return row;
}

void DeviceUIPage::lowerRowPressed (int index)
{
    if (isCustom())
    {
        send (pu::MessageType::button, pu::Object().set (pu::fRow, (int) pu::rowLower).set (pu::fIndex, index).set (pu::fPressed, true).set (pu::fModifiers, modifiers()));
        return;
    }
    if (juce::isPositiveAndBelow (firstShown + upperSections + index, (int) sections.size()))
        selected = firstShown + upperSections + index;
}

std::array<std::array<BottomSheet::PadLed, 8>, 8> DeviceUIPage::getPads()
{
    std::array<std::array<BottomSheet::PadLed, 8>, 8> pads {};
    const auto colour = ShepherdColours::trackColour (track);
    for (int row = 0; row < 8; ++row)
        for (int column = 0; column < 8; ++column)
            pads[(size_t) row][(size_t) column].colour = PushUIDisplayList::resolve (displayList.getLayout().pads[row * 8 + column], colour, ShepherdColours::black);
    return pads;
}

void DeviceUIPage::padDown (int column, int row, int velocity)
{
    send (pu::MessageType::pad, pu::Object().set (pu::fColumn, column).set (pu::fRow, row).set (pu::fVelocity, velocity).set (pu::fPressed, true));
}

void DeviceUIPage::padUp (int column, int row)
{
    send (pu::MessageType::pad, pu::Object().set (pu::fColumn, column).set (pu::fRow, row).set (pu::fVelocity, 0).set (pu::fPressed, false));
}

void DeviceUIPage::buttonReleased (int cc)
{
    // The release of the plugin's buttons (the presses went to it)
    if (! isCustom())
        return;
    const auto& layout = displayList.getLayout();
    int row = -1, index = 0;
    if (cc >= Push2::upperRow1 + 2 && cc < Push2::upperRow1 + 8)
        row = pu::rowUpper, index = cc - Push2::upperRow1 - 1;
    else if (cc >= Push2::lowerRow1 && cc < Push2::lowerRow1 + 8 && layout.usesLowerRow)
        row = pu::rowLower, index = cc - Push2::lowerRow1;
    else if ((cc == Push2::pageLeft || cc == Push2::pageRight) && layout.usesPageButtons)
        row = cc == Push2::pageLeft ? pu::rowPageLeft : pu::rowPageRight;
    else if (cc == Push2::jogPress && layout.usesJog && findList (-1) == nullptr)
        row = pu::rowJogPress;
    if (row >= 0)
        send (pu::MessageType::button, pu::Object().set (pu::fRow, row).set (pu::fIndex, index).set (pu::fPressed, false).set (pu::fModifiers, modifiers()));
}

void DeviceUIPage::selectSection (int section)
{
    selected = juce::jlimit (0, juce::jmax (0, (int) sections.size() - 1), section);
    firstShown = (selected / sectionsShown) * sectionsShown;
}

bool DeviceUIPage::buttonPressed (int cc, bool /*shift*/)
{
    switch (cc)
    {
        case Push2::device:
            // Back to the chain
            if (close)
                close();
            return true;
        case Push2::pageLeft:
        case Push2::pageRight:
            if (hasBuiltInPage())
            {
                // The previous or next page of the instrument (the upper row shows 6 of them)
                if (instrumentPages.size() > 1)
                    instrumentPage = juce::jlimit (0, (int) instrumentPages.size() - 1, instrumentPage + (cc == Push2::pageRight ? 1 : -1));
                return true;
            }
            if (isCustom())
            {
                if (! displayList.getLayout().usesPageButtons)
                    return false;
                send (pu::MessageType::button, pu::Object().set (pu::fRow, (int) (cc == Push2::pageLeft ? pu::rowPageLeft : pu::rowPageRight)).set (pu::fIndex, 0)
                                                   .set (pu::fPressed, true).set (pu::fModifiers, modifiers()));
                return true;
            }
            // More parameter sections
            selectSection (cc == Push2::pageRight ? juce::jmin ((int) sections.size() - 1, firstShown + sectionsShown) : juce::jmax (0, firstShown - sectionsShown));
            return true;
        case Push2::jogPress:
            if (const auto* list = isCustom() ? findList (-1) : nullptr)
            {
                // Pressing the list's item
                send (pu::MessageType::listEvent, pu::Object().set (pu::fListId, list->id).set (pu::fIndex, lists[list->id].selected).set (pu::fPressed, true));
                return true;
            }
            if (! isCustom() || ! displayList.getLayout().usesJog)
                return false;
            send (pu::MessageType::button, pu::Object().set (pu::fRow, (int) pu::rowJogPress).set (pu::fIndex, 0).set (pu::fPressed, true).set (pu::fModifiers, modifiers()));
            return true;
        default:
            return false;
    }
}

bool DeviceUIPage::getButtonColour (int cc, juce::Colour& colour)
{
    if (cc == Push2::pageLeft || cc == Push2::pageRight)
    {
        const bool more = hasBuiltInPage() ? (cc == Push2::pageRight ? instrumentPage < (int) instrumentPages.size() - 1 : instrumentPage > 0)
                        : isCustom() ? displayList.getLayout().usesPageButtons
                        : cc == Push2::pageRight ? firstShown + sectionsShown < (int) sections.size() : firstShown > 0;
        colour = more ? ShepherdColours::white : ShepherdColours::black;
        return true;
    }
    if (cc == Push2::device)
    {
        colour = ShepherdColours::white;
        return true;
    }
    return false;
}

const pu::ListDeclaration* DeviceUIPage::findList (int encoder) const
{
    for (const auto& list : displayList.getLayout().lists)
        if (list.encoder == encoder)
            return &list;
    return nullptr;
}

void DeviceUIPage::updateLists()
{
    // The page's selection when it changes (or the list is new); lists gone are forgotten
    std::map<int, ListState> updated;
    for (const auto& list : displayList.getLayout().lists)
    {
        auto state = lists.count (list.id) > 0 ? lists[list.id] : ListState();
        if (list.selected != state.declared)
        {
            state.declared = list.selected;
            state.selected = list.selected;
        }
        state.selected = juce::jlimit (0, juce::jmax (0, (int) list.items.size() - 1), state.selected);
        updated[list.id] = state;
    }
    lists = updated;
}

void DeviceUIPage::scrollList (const pu::ListDeclaration& list, int increment)
{
    // An item every 2 ticks of an encoder (Shift: every tick), every tick of the jog wheel; headers are skipped
    auto& state = lists[list.id];
    const bool jog = list.encoder < 0;
    state.accumulated += increment;
    const int ticksPerItem = jog || ui.push.isButtonPressed (Push2::shift) ? 1 : 2;
    int steps = state.accumulated / ticksPerItem;
    state.accumulated -= steps * ticksPerItem;
    if (steps == 0 || list.items.empty())
        return;
    int index = state.selected;
    const int direction = steps > 0 ? 1 : -1;
    for (int s = 0; s < std::abs (steps); ++s)
    {
        int next = index + direction;
        while (juce::isPositiveAndBelow (next, (int) list.items.size()) && list.items[(size_t) next].header)
            next += direction;
        if (! juce::isPositiveAndBelow (next, (int) list.items.size()))
            break;
        index = next;
    }
    if (index == state.selected)
        return;
    state.selected = index;
    send (pu::MessageType::listEvent, pu::Object().set (pu::fListId, list.id).set (pu::fIndex, index).set (pu::fPressed, false));
}

void DeviceUIPage::drawList (juce::Graphics& g, int id)
{
    const pu::ListDeclaration* list = nullptr;
    for (const auto& l : displayList.getLayout().lists)
        if (l.id == id)
            list = &l;
    if (list == nullptr)
        return;
    auto& state = lists[id];
    const juce::Rectangle<float> area (list->x, list->y, list->width, list->height);
    g.reduceClipRegion (area.getSmallestIntegerContainer());
    const auto colour = ShepherdColours::trackColour (track);
    const float rowHeight = juce::jmax (8.0f, list->rowHeight);
    const int columns = juce::jmax (1, list->columns);
    const int visibleRows = juce::jmax (1, (int) (area.getHeight() / rowHeight));
    // Scrolled so that the selection is visible (a row of margin when there is more)
    const int selectedRow = state.selected / columns;
    if (selectedRow < state.first + (state.first > 0 ? 1 : 0))
        state.first = juce::jmax (0, selectedRow - 1);
    const int numRows = ((int) list->items.size() + columns - 1) / columns;
    if (selectedRow >= state.first + visibleRows - (selectedRow < numRows - 1 ? 1 : 0))
        state.first = juce::jmin (juce::jmax (0, numRows - visibleRows), selectedRow - visibleRows + (selectedRow < numRows - 1 ? 2 : 1));
    state.first = juce::jlimit (0, juce::jmax (0, numRows - visibleRows), state.first);
    for (int row = 0; row < visibleRows + 1; ++row)
        for (int column = 0; column < columns; ++column)
        {
            const int index = (state.first + row) * columns + column;
            if (! juce::isPositiveAndBelow (index, (int) list->items.size()))
                continue;
            const auto& item = list->items[(size_t) index];
            const bool isSelected = index == state.selected;
            if (list->columns == 0)
            {
                listRow (g, { area.getX(), area.getY() + rowHeight * (float) row, area.getWidth(), rowHeight }, juce::String (item.label), isSelected, item.checked, item.header);
                continue;
            }
            // A tile: its colour (or picture), its label, the selected one framed
            const float tileWidth = area.getWidth() / (float) columns;
            const auto tile = juce::Rectangle<float> (area.getX() + tileWidth * (float) column, area.getY() + rowHeight * (float) row, tileWidth, rowHeight).reduced (2.0f);
            const auto tileColour = PushUIDisplayList::resolve (item.colour, colour, colour);
            if (const auto image = item.image > 0 ? displayList.getImage (item.image) : juce::Image(); image.isValid())
                g.drawImage (image, tile, juce::RectanglePlacement::centred | juce::RectanglePlacement::fillDestination);
            else
            {
                g.setColour (ShepherdColours::darker1 (tileColour));
                g.fillRect (tile);
            }
            if (item.label.size() > 0)
                text (g, juce::String (item.label), tile.reduced (3.0f, 0.0f), juce::jmin (12.0f, tile.getHeight() * 0.6f),
                      ShepherdColours::white, juce::Justification::centredLeft);
            if (isSelected)
            {
                g.setColour (ShepherdColours::white);
                g.drawRect (tile.expanded (1.0f), 2.0f);
            }
        }
}

bool DeviceUIPage::isAnimating() const
{
    // While the plugin's page sends new frames
    return isCustom() && juce::Time::getMillisecondCounterHiRes() * 0.001 - lastFrameChange < 0.25;
}

void DeviceUIPage::drawBundledInstrument (juce::Graphics& g)
{
    const auto knobs = getKnobs();
    const auto* page = currentInstrumentPage();
    if (instance == nullptr || page == nullptr)
        return;
    // The instrument's name (and the page's) on the right of the upper row, clear of its buttons
    // (only if the upper row has room: Back, Presets, the pages, and Open SF2)
    const auto buttons = 2 + (instrumentPages.size() > 1 ? juce::jmin (6, (int) instrumentPages.size()) : 0) + (bundled == BundledInstruments::Kind::soundFont ? 1 : 0);
    if (buttons <= 6)
        text (g, instance->getName().toUpperCase() + (instrumentPages.size() > 1 ? " / " + page->name.toUpperCase() : juce::String()),
              { 720.0f, 0.0f, 236.0f, upperRowHeight }, 13.0f, ShepherdColours::white, juce::Justification::centredRight);

    if (bundled == BundledInstruments::Kind::soundFont)
    {
        auto body = juce::Rectangle<float> { 124.0f, 23.0f, 832.0f, 113.0f }.reduced (10.0f, 4.0f);
        text (g, "SOUNDFONT BANK", body.removeFromTop (19.0f), 13.0f, knobs[0].colour, juce::Justification::centredLeft);
        const auto count = instance->getNumPrograms();
        const auto current = instance->getCurrentProgram();
        const auto patch = juce::isPositiveAndBelow (current, count) ? instance->getProgramName (current) : juce::String ("No bank loaded");
        text (g, patch, body.removeFromTop (43.0f), 27.0f, ShepherdColours::white, juce::Justification::centredLeft);
        text (g, count > 0 ? juce::String (current + 1) + " / " + juce::String (count) + " presets"
                          : juce::String ("Open SF2 to choose a bank on the host"),
              body, 15.0f, knobs[0].colour, juce::Justification::centredLeft);
        PushDrawing::knob (g, part (0, 28.0f, lowerRowTop), knobs[0]);
        return;
    }

    // Each group of knobs in its colour, with its name and graph under them (no panel around it)
    int first = 0;
    for (const auto& group : page->groups)
    {
        const int count = (int) group.parameters.size();
        const auto colour = juce::Colour (group.colour);
        const auto area = juce::Rectangle<float> (partWidth * (float) first + 2.0f, 21.0f, partWidth * (float) count - 4.0f, 116.0f);
        for (int i = first; i < first + count; ++i)
            PushDrawing::knob (g, part (i, 25.0f, lowerRowTop), knobs[(size_t) i]);
        auto bottom = area.withTrimmedTop (76.0f).reduced (9.0f, 4.0f);
        const bool hasGraph = group.graph != BundledInstruments::ControlGroup::Graph::none;
        text (g, group.name, hasGraph ? bottom.removeFromLeft (juce::jmin (96.0f, bottom.getWidth() * 0.45f)) : bottom, 12.0f, colour,
              juce::Justification::centredLeft);
        if (hasGraph)
            BundledInstrumentEditor::drawControlGraph (g, bottom, colour, group,
                                                       [this] (int index) { return instance->getParameters()[index]->getValue(); }, 1.5f);
        first += count;
    }
}

void DeviceUIPage::draw (juce::Graphics& g)
{
    if (hasBuiltInPage())
    {
        drawBundledInstrument (g);
        return;
    }
    if (isCustom())
    {
        // The plugin's drawing, then Shepherd's reserved buttons over it.
        displayList.draw (g, ShepherdColours::trackColour (track), [this] (juce::Graphics& listGraphics, int id) { drawList (listGraphics, id); });
        if ((displayList.getLayout().regions & pu::regionUpperLabels) != 0)
        {
            const auto row = getUpperRow();
            for (int i = 0; i < 2; ++i)
            {
                const auto area = upperLabelArea (i);
                g.setColour (ShepherdColours::black);
                g.fillRect (area);
                upperLabel (g, area, row[(size_t) i]);
            }
        }
        return;
    }
    // The plugin's name and the section shown, under the knobs
    const auto name = instance != nullptr ? instance->getName() : juce::String ("Plugin");
    juce::String line = name;
    if (juce::isPositiveAndBelow (selected, (int) sections.size()))
        line << "  |  " << sections[(size_t) selected].name << "  (" << (selected + 1) << " of " << (int) sections.size() << ")";
    else
        line << "  |  no parameters";
    text (g, line, { 6.0f, 118.0f, displayWidth - 12.0f, 16.0f }, 12.0f, ShepherdColours::grayLight, juce::Justification::centredLeft);
}


//==============================================================================
// MixerPage

int MixerPage::numTracks() const
{
    return juce::jmin (8, (int) ShepherdModel::getTracks (ui.state()).size());
}

void MixerPage::update()
{
    if (ui.audioEngine == nullptr)
        return;
    // Use the peaks already read by the window's mixer while it is open.
    const auto* mixer = dynamic_cast<const MixerPanel*> (ui.sheet.get());
    for (int t = 0; t < 9; ++t)
    {
        const int trackIndex = t < 8 ? t : -1;
        const auto peaks = mixer != nullptr ? mixer->getPeakLevels (trackIndex)
                         : trackIndex < 0 ? ui.audioEngine->getAndResetMasterPeakLevels()
                         : trackIndex < numTracks() ? ui.audioEngine->getAndResetPeakLevels (trackIndex) : std::pair<float, float> {};
        auto& level = levels[(size_t) t];
        level = { juce::jmax (peaks.first, level.first * 0.85f), juce::jmax (peaks.second, level.second * 0.85f) };
    }
}

std::array<PushDisplay::KnobInfo, 8> MixerPage::getKnobs()
{
    std::array<PushDisplay::KnobInfo, 8> knobs {};
    for (int t = 0; t < numTracks(); ++t)
    {
        const auto audio = ui.audioEngine->getTrackAudioState (t, false);
        if (panMode())
        {
            const float pan = audio.getProperty (TrackAudioIDs::pan, 0.0f);
            const int percent = juce::roundToInt (std::abs (pan) * 100.0f);
            knobs[(size_t) t] = { "PAN " + juce::String (t + 1), percent == 0 ? juce::String ("C") : juce::String (percent) + (pan < 0.0f ? " L" : " R"),
                                  ShepherdColours::trackColour (t), (pan + 1.0f) * 0.5f };
        }
        else
        {
            const float db = audio.getProperty (TrackAudioIDs::gain, 0.0f);
            knobs[(size_t) t] = { "VOLUME " + juce::String (t + 1), MixerPanel::dbText (db) + " dB", ShepherdColours::trackColour (t), MixerPanel::positionForDb (db) };
        }
    }
    return knobs;
}

void MixerPage::knobIncrement (int knob, int increment)
{
    if (! juce::isPositiveAndBelow (knob, numTracks()))
        return;
    pendingReset[(size_t) knob] = Reset::none;
    const auto audio = ui.audioEngine->getTrackAudioState (knob, false);
    if (panMode())
    {
        const float pan = juce::jlimit (-1.0f, 1.0f, (float) audio.getProperty (TrackAudioIDs::pan, 0.0f) + 0.01f * (float) increment);
        ui.audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_PAN, knob, { juce::String (std::round (pan * 100.0f) / 100.0f) });
        return;
    }
    const float db = juce::jmax (MixerPanel::minimumDb, (float) audio.getProperty (TrackAudioIDs::gain, 0.0f));
    const float newDb = MixerPanel::dbForPosition (MixerPanel::positionForDb (db) + 0.01f * (float) increment);
    ui.audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_GAIN, knob, { juce::String (newDb <= MixerPanel::minimumDb + 0.05f ? -100.0f : std::round (newDb * 10.0f) / 10.0f) });
}

void MixerPage::knobTouched (int knob, bool touched)
{
    if (! juce::isPositiveAndBelow (knob, numTracks()))
        return;
    auto& reset = pendingReset[(size_t) knob];
    if (touched)
    {
        reset = panMode() ? Reset::pan : ui.push.isButtonPressed (Push2::deleteButton) ? Reset::gain : Reset::none;
        return;
    }
    const auto target = std::exchange (reset, Reset::none);
    if (target != Reset::none)
        ui.audioEngine->performTrackAction (target == Reset::pan ? ACTION_ADDRESS_TRACK_SET_PAN : ACTION_ADDRESS_TRACK_SET_GAIN, knob, { "0" });
}

std::array<PushButtonInfo, 8> MixerPage::getUpperRow()
{
    std::array<PushButtonInfo, 8> row;
    for (int t = 0; t < numTracks(); ++t)
    {
        const auto audio = ui.audioEngine->getTrackAudioState (t, false);
        const bool muted = audio.getProperty (TrackAudioIDs::mute, false), soloed = audio.getProperty (TrackAudioIDs::solo, false);
        row[(size_t) t] = { soloed ? "Solo" : muted ? "Muted" : "Mute", soloed ? ShepherdColours::cyan : muted ? ShepherdColours::orange : ShepherdColours::grayLight,
                            false, muted || soloed };
    }
    return row;
}

void MixerPage::upperRowPressed (int index)
{
    if (! juce::isPositiveAndBelow (index, numTracks()))
        return;
    const auto audio = ui.audioEngine->getTrackAudioState (index, false);
    // Solo held: solo it; otherwise mute it
    if (ui.push.isButtonPressed (Push2::solo))
        ui.audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_SOLO, index, { (bool) audio.getProperty (TrackAudioIDs::solo, false) ? "0" : "1" });
    else
        ui.audioEngine->performTrackAction (ACTION_ADDRESS_TRACK_SET_MUTE, index, { (bool) audio.getProperty (TrackAudioIDs::mute, false) ? "0" : "1" });
}

bool MixerPage::panMode() const
{
    return ui.push.isButtonPressed (Push2::shift);
}

bool MixerPage::buttonPressed (int cc, bool)
{
    return cc == Push2::solo || cc == Push2::deleteButton;  // Held with a mute button, or touching a knob
}

bool MixerPage::getButtonColour (int cc, juce::Colour& colour)
{
    if (cc == Push2::mix)
    {
        colour = ShepherdColours::white;
        return true;
    }
    return false;
}

void MixerPage::draw (juce::Graphics& g)
{
    const auto drawStereo = [&g] (float x, float y, float width, std::pair<float, float> peak, juce::Colour colour)
    {
        const auto drawChannel = [&] (float level, float top)
        {
            const juce::Rectangle<float> area (x, top, width, 5.0f);
            const float db = juce::Decibels::gainToDecibels (level, -60.0f);
            g.setColour (ShepherdColours::control);
            g.fillRect (area);
            g.setColour (level >= 1.0f ? ShepherdColours::red : colour);
            g.fillRect (area.withWidth (width * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f)));
        };
        drawChannel (peak.first, y);
        drawChannel (peak.second, y + 7.0f);
    };
    for (int t = 0; t < numTracks(); ++t)
        drawStereo (partWidth * (float) t + 8.0f, 92.0f, partWidth - 16.0f, levels[(size_t) t], ShepherdColours::trackColour (t));
    drawStereo (8.0f, 117.0f, displayWidth - 16.0f, levels.back(), ShepherdColours::green);
}

//==============================================================================
// TextPage

const juce::StringArray& TextPage::allCharacterRows()
{
    static const juce::StringArray rows { "abcdefghijklmnopqrstuvwxyz", "ABCDEFGHIJKLMNOPQRSTUVWXYZ", "0123456789-_.,()&+#'!?/: " };
    return rows;
}

const juce::StringArray& TextPage::plainCharacterRows()
{
    static const juce::StringArray rows { "abcdefghijklmnopqrstuvwxyz", "ABCDEFGHIJKLMNOPQRSTUVWXYZ", "0123456789 " };
    return rows;
}

TextPage::TextPage (const juce::String& titleToShow, const juce::String& initialText, const juce::StringArray& suggestionsToShow,
                    std::function<void (const juce::String&)> onDoneToCall, bool plainCharacters)
    : title (titleToShow), text (initialText.substring (0, maximumLength)), suggestions (suggestionsToShow), onDone (std::move (onDoneToCall)),
      rows (plainCharacters ? plainCharacterRows() : allCharacterRows())
{
    if (plainCharacters)
    {
        // Only the characters that can be typed (the initial text and the suggestions too)
        const auto allowed = rows.joinIntoString ({});
        text = text.retainCharacters (allowed);
        for (auto& suggestion : suggestions)
            suggestion = suggestion.retainCharacters (allowed);
    }
    suggestions.removeEmptyStrings();
    suggestions.removeDuplicates (false);
    cursor = text.length();
}

juce::String TextPage::selectedCharacter() const
{
    return rows[row].substring (column, column + 1);
}

void TextPage::moveSelection (int increment, bool byRow)
{
    if (byRow)
    {
        // The same column in the next (or previous) row, or its last character
        row = (row + (increment > 0 ? 1 : -1) + rows.size()) % rows.size();
        column = juce::jmin (column, rows[row].length() - 1);
        return;
    }
    // Through all the characters, row after row (and back to the first one)
    int total = 0, index = 0;
    for (int r = 0; r < rows.size(); ++r)
    {
        if (r == row)
            index = total + column;
        total += rows[r].length();
    }
    index = ((index + increment) % total + total) % total;
    for (row = 0; index >= rows[row].length(); ++row)
        index -= rows[row].length();
    column = index;
}

void TextPage::add (const juce::String& character)
{
    if (text.length() >= maximumLength)
        return;
    text = text.substring (0, cursor) + character + text.substring (cursor);
    ++cursor;
}

void TextPage::deleteBackwards()
{
    if (cursor == 0)
        return;
    text = text.substring (0, cursor - 1) + text.substring (cursor);
    --cursor;
}

void TextPage::knobIncrement (int knob, int increment)
{
    // The 8th encoder: the cursor; the others: the character (a step every 2, so that it can be stopped on one)
    knobRemainder += increment;
    const int steps = knobRemainder / 2;
    knobRemainder -= steps * 2;
    if (steps == 0)
        return;
    if (knob == 7)
        cursor = juce::jlimit (0, text.length(), cursor + steps);
    else
        moveSelection (steps, isShiftHeld && isShiftHeld());
}

bool TextPage::jogIncrement (int increment)
{
    // The jog wheel has detents: a character each
    moveSelection (increment > 0 ? 1 : -1, isShiftHeld && isShiftHeld());
    return true;
}

std::array<PushButtonInfo, 8> TextPage::getUpperRow()
{
    // Back (as Cancel), then the suggestions
    std::array<PushButtonInfo, 8> upper;
    upper[0] = { "< Back", ShepherdColours::grayLight };
    for (int i = 0; i < juce::jmin (7, suggestions.size()); ++i)
        upper[(size_t) i + 1] = { shortLabel (suggestions[i]), ShepherdColours::grayLight };
    return upper;
}

void TextPage::upperRowPressed (int index)
{
    if (index == 0)
    {
        goBack();
        return;
    }
    if (! juce::isPositiveAndBelow (index - 1, juce::jmin (7, suggestions.size())))
        return;
    text = suggestions[index - 1].substring (0, maximumLength);
    cursor = text.length();
}

std::array<PushButtonInfo, 8> TextPage::getLowerRow()
{
    const auto character = selectedCharacter();
    return {{ { "Cancel", ShepherdColours::red }, { "Add " + (character == " " ? juce::String ("space") : character), ShepherdColours::orange },
              { "Space", ShepherdColours::white }, { "Delete", ShepherdColours::white }, { "Clear", ShepherdColours::white },
              {}, {}, { "Done", ShepherdColours::green } }};
}

void TextPage::lowerRowPressed (int index)
{
    switch (index)
    {
        case 0: goBack(); break;
        case 1: add (selectedCharacter()); break;
        case 2: add (" "); break;
        case 3: deleteBackwards(); break;
        case 4:
            text = {};
            cursor = 0;
            break;
        case 7:
        {
            // Closed first: the action can open another page
            auto callback = onDone;
            const auto result = text.trim();
            if (close)
                close();
            if (callback)
                callback (result);
            break;
        }
        default: break;
    }
}

bool TextPage::goBack()
{
    // Cancelled
    auto callback = onCancel;
    if (close)
        close();
    if (callback)
        callback();
    return true;
}

bool TextPage::buttonPressed (int cc, bool shift)
{
    juce::ignoreUnused (shift);
    switch (cc)
    {
        case Push2::left:
        case Push2::right:
            cursor = juce::jlimit (0, text.length(), cursor + (cc == Push2::right ? 1 : -1));
            return true;
        case Push2::pageLeft:  cursor = 0; return true;
        case Push2::pageRight: cursor = text.length(); return true;
        case Push2::up:
        case Push2::down:
            moveSelection (cc == Push2::down ? 1 : -1, true);
            return true;
        case Push2::jogPress:     add (selectedCharacter()); return true;
        case Push2::deleteButton: deleteBackwards(); return true;
        default: return false;
    }
}

bool TextPage::getButtonColour (int cc, juce::Colour& colour)
{
    switch (cc)
    {
        case Push2::left: case Push2::pageLeft:   colour = cursor > 0 ? ShepherdColours::white : ShepherdColours::black; return true;
        case Push2::right: case Push2::pageRight: colour = cursor < text.length() ? ShepherdColours::white : ShepherdColours::black; return true;
        case Push2::up: case Push2::down:         colour = ShepherdColours::white; return true;
        case Push2::deleteButton:                 colour = cursor > 0 ? ShepherdColours::white : ShepherdColours::black; return true;
        default: return false;
    }
}

void TextPage::draw (juce::Graphics& g)
{
    // The title and the text with its cursor, then the characters with the selected one
    const bool hasUpperRow = suggestions.size() > 0;
    const float top = hasUpperRow ? 20.0f : 4.0f;
    PushDrawing::text (g, title, { 8.0f, top, 360.0f, 18.0f }, 13.0f, ShepherdColours::grayLight);
    PushDrawing::text (g, "Turn: a character (Shift: a row)  |  8th encoder, Left/Right: cursor  |  Delete: back",
                       { 360.0f, top, 592.0f, 18.0f }, 11.0f, ShepherdColours::grayDark, juce::Justification::centredRight);

    const juce::Font font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 20.0f, juce::Font::plain));
    g.setFont (font);
    const float charWidth = juce::GlyphArrangement::getStringWidth (font, "M");
    const float textY = top + 20.0f, textHeight = 26.0f;
    // Scrolled so that the cursor is shown
    const int fits = (int) ((PushDrawing::displayWidth - 16.0f) / charWidth) - 1;
    const int first = juce::jmax (0, cursor - fits);
    g.setColour (ShepherdColours::control);
    g.fillRect (8.0f, textY, PushDrawing::displayWidth - 16.0f, textHeight);
    for (int i = first; i < text.length(); ++i)
    {
        g.setColour (ShepherdColours::white);
        g.drawText (text.substring (i, i + 1), juce::Rectangle<float> (12.0f + charWidth * (float) (i - first), textY, charWidth, textHeight), juce::Justification::centred);
    }
    const float cursorX = 12.0f + charWidth * (float) (cursor - first);
    g.setColour (ShepherdColours::orange);
    g.fillRect (cursorX - 1.0f, textY + 2.0f, 3.0f, textHeight - 4.0f);
    if (text.isEmpty())
        PushDrawing::text (g, "(empty)", { cursorX + 8.0f, textY, 200.0f, textHeight }, 13.0f, ShepherdColours::grayDark);

    // The characters: rows of cells, from under the text to the lower row's labels
    const float gridTop = textY + textHeight + 4.0f, gridBottom = PushDrawing::lowerRowTop - 2.0f;
    const float cellHeight = (gridBottom - gridTop) / (float) rows.size(), cellWidth = (PushDrawing::displayWidth - 16.0f) / 26.0f;
    g.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), juce::jmin (16.0f, cellHeight - 2.0f), juce::Font::plain)));
    for (int r = 0; r < rows.size(); ++r)
        for (int c = 0; c < rows[r].length(); ++c)
        {
            const juce::Rectangle<float> cell (8.0f + cellWidth * (float) c, gridTop + cellHeight * (float) r, cellWidth, cellHeight);
            const bool selected = r == row && c == column;
            if (selected)
            {
                g.setColour (ShepherdColours::orange);
                g.fillRect (cell.reduced (1.0f, 0.0f));
            }
            const auto character = rows[r].substring (c, c + 1);
            g.setColour (selected ? ShepherdColours::black : ShepherdColours::white);
            if (character == " ")
                PushDrawing::text (g, "SP", cell, 11.0f, selected ? ShepherdColours::black : ShepherdColours::grayLight, juce::Justification::centred);
            else
                g.drawText (character, cell, juce::Justification::centred);
        }
}

//==============================================================================
// SetupPage

namespace
{
    double nowSeconds() { return juce::Time::getMillisecondCounterHiRes() * 0.001; }

    /** A copy of a JSON object (to change it). */
    juce::var copyOf (const juce::var& value) { return juce::JSON::parse (juce::JSON::toString (value, true)); }

    juce::StringArray namesOf (const juce::var& list, const juce::String& property = "name")
    {
        juce::StringArray names;
        if (auto* array = list.getArray())
            for (const auto& item : *array)
                names.add (item.isObject() ? item[juce::Identifier (property)].toString() : item.toString());
        return names;
    }

    /** The value after the current one in a list (wrapping at neither end). */
    juce::var step (const juce::Array<juce::var>& values, const juce::var& current, int increment)
    {
        if (values.isEmpty())
            return current;
        int index = values.indexOf (current);
        index = index < 0 ? 0 : juce::jlimit (0, values.size() - 1, index + (increment > 0 ? 1 : -1));
        return values[index];
    }

    const char* curveNames[] = { "Linear", "Soft", "Hard" };
}

SetupPage::SetupPage (ShepherdUI& uiToUse, int tabToShow) : ui (uiToUse), tab (tabToShow)
{
    refresh();
}

void SetupPage::refresh()
{
    const auto callbacks = ui.makeSetupCallbacks();
    sessionFiles.clear();
    for (const auto& file : callbacks.getSessions())
        sessionFiles.push_back (file);
    const auto current = callbacks.getCurrentSession();
    for (size_t i = 0; i < sessionFiles.size(); ++i)
        if (sessionFiles[i] == current && sessionIndex == 0)
            sessionIndex = (int) i;
    sessionIndex = juce::jlimit (0, juce::jmax (0, (int) sessionFiles.size() - 1), sessionIndex);
    deviceList.clear();
    if (auto* array = callbacks.getHardwareDevices().getArray())
        for (const auto& device : *array)
            deviceList.add (copyOf (device));
    deviceIndex = juce::jlimit (0, juce::jmax (0, deviceList.size() - 1), deviceIndex);
}

juce::var SetupPage::info (const juce::Identifier& node, const juce::String& property) const
{
    const auto value = ui.state().getChildWithName (node).getProperty (juce::Identifier (property));
    return value.isString() ? juce::JSON::parse (value.toString()) : value;
}

juce::var SetupPage::audioValue (const juce::String& property) const
{
    if (const auto* changed = audioChanges.getVarPointer (juce::Identifier (property)))
        return *changed;
    return info (ShepherdIDs::AUDIO_DEVICE, "current")[juce::Identifier (property)];
}

void SetupPage::update()
{
    // Changes applied a moment after the last turn (the devices are created again; the audio device restarts)
    if (devicesChangedTime > 0.0 && nowSeconds() - devicesChangedTime > 0.8)
    {
        devicesChangedTime = 0.0;
        saveDevices ("Saved the devices");
    }
    if (audioChangedTime > 0.0 && nowSeconds() - audioChangedTime > 1.0)
    {
        audioChangedTime = 0.0;
        auto* setup = new juce::DynamicObject();
        for (const auto& change : audioChanges)
            setup->setProperty (change.name, change.value);
        audioChanges.clear();
        const auto error = ui.makeSetupCallbacks().setAudioDevice (juce::var (setup));
        ui.notify (error.isNotEmpty() ? error : juce::String ("Audio device changed"));
    }
}

void SetupPage::saveDevices (const juce::String& message)
{
    juce::Array<juce::var> list = deviceList;
    if (ui.makeSetupCallbacks().setHardwareDevices (juce::var (list), {}))
        ui.notify (message);
    refresh();
}

void SetupPage::addDevice (bool output)
{
    // A new device: the first MIDI port, channel 1; then named on the Push
    auto* device = new juce::DynamicObject();
    const auto ports = namesOf (info (ShepherdIDs::MIDI_PORTS, output ? "outputs" : "inputs"));
    int number = 1;
    for (const auto& d : deviceList)
        if (d["type"].toString() == (output ? "output" : "input"))
            number++;
    const auto name = juce::String (output ? "Output " : "Input ") + juce::String (number);
    device->setProperty ("type", output ? "output" : "input");
    device->setProperty ("name", name);
    device->setProperty ("shortName", juce::String (output ? "O" : "I") + juce::String (number));
    device->setProperty (output ? "midiOutputDeviceName" : "midiInputDeviceName", ports.isEmpty() ? juce::String() : ports[0]);
    device->setProperty ("midiChannel", 1);
    deviceList.add (juce::var (device));
    deviceIndex = deviceList.size() - 1;
    saveDevices ("Added " + name + " (turn the knobs to set its port and channel)");
    deviceIndex = deviceList.size() - 1;
}

std::array<PushDisplay::KnobInfo, 8> SetupPage::getKnobs()
{
    const auto white = ShepherdColours::white, orange = ShepherdColours::orange;
    switch (tab)
    {
        case general:
        {
            auto knobs = ui.getSetupKnobs();
            knobs[4] = knobs[5] = knobs[6] = knobs[7] = {};  // The metronome and the sessions: their tabs
            return knobs;
        }
        case metronome:
        {
            const auto knobs = ui.getSetupKnobs();
            return {{ knobs[4], knobs[5] }};  // On or off, its volume
        }
        case sessions:
        {
            if (sessionFiles.empty())
                return {{ { "SESSION", "None saved", white } }};
            const auto file = sessionFiles[(size_t) sessionIndex];
            return {{ { "SESSION", file.getFileNameWithoutExtension(), orange, sessionFiles.size() > 1 ? (float) sessionIndex / (float) (sessionFiles.size() - 1) : 0.0f },
                      {}, { "MODIFIED", file.getLastModificationTime().formatted ("%d %b %H:%M"), white } }};
        }
        case devices:
        {
            if (deviceList.isEmpty())
                return {{ { "DEVICE", "None", white } }};
            const auto device = deviceList[deviceIndex];
            const bool output = device["type"].toString() == "output";
            const auto choice = ui.makeSetupCallbacks().getDefinitionChoice (device["name"].toString());
            std::array<PushDisplay::KnobInfo, 8> knobs {{
                { "DEVICE", device["name"].toString(), orange, deviceList.size() > 1 ? (float) deviceIndex / (float) (deviceList.size() - 1) : 0.0f },
                { "TYPE", output ? "Output" : "Input", white },
                { "MIDI PORT", device[output ? "midiOutputDeviceName" : "midiInputDeviceName"].toString(), white },
                { "CHANNEL", device.hasProperty ("midiChannel") && (int) device["midiChannel"] > 0 ? device["midiChannel"].toString() : juce::String ("All"), white,
                  (float) (int) device["midiChannel"] / 16.0f },
                { "MIDI", (bool) device["mpe"] ? "MPE" : "Standard", white, (bool) device["mpe"] ? 1.0f : 0.0f },
                { "SHORT NAME", device["shortName"].toString(), white } }};
            if (output)
                knobs[6] = { "CONTROLS", choice.isEmpty() ? juce::String ("Automatic") : choice == "-" ? juce::String ("Generic CCs") : choice, white };
            else
                knobs[6] = { "CCs", (bool) device["controlChangeMessagesAreRelative"] ? "Relative" : "Absolute", white };
            return knobs;
        }
        case audio:
        {
            if (ui.audioEngine == nullptr)
                return {};
            const auto rate = (double) audioValue ("sampleRate");
            return {{ { "TYPE", audioValue ("type").toString(), white }, { "OUTPUT", audioValue ("outputDevice").toString(), white },
                      { "INPUT", audioValue ("inputDevice").toString().isEmpty() ? juce::String ("None") : audioValue ("inputDevice").toString(), white },
                      { "SAMPLE RATE", juce::String (juce::roundToInt (rate)) + " Hz", white },
                      { "BUFFER", audioValue ("bufferSize").toString() + " samples", white,
                        0.0f } }};
        }
        case pushTab:
        {
            const int expression = (int) ui.pushPadExpression;
            const char* expressionNames[] = { "Off", "Pressure", "MPE" };
            return {{ { "PAD EXPRESSION", expressionNames[expression], orange, (float) expression / 2.0f },
                      { "VELOCITY CURVE", curveNames[ui.pushVelocityCurve], white, (float) ui.pushVelocityCurve / 2.0f },
                      { "PRESSURE CURVE", curveNames[ui.pushPressureCurve], white, (float) ui.pushPressureCurve / 2.0f } }};
        }
        default: break;
    }
    return {};
}

bool SetupPage::jogIncrement (int increment)
{
    // The sessions or the devices, in their tabs (the tabs are the upper row's)
    if (tab != sessions && tab != devices)
        return false;
    knobIncrement (0, increment);
    return true;
}

void SetupPage::knobIncrement (int knob, int increment)
{
    if (knob == 0)
        sessionKnobTapped = false;
    switch (tab)
    {
        case general:
            if (knob < 4)
                ui.setupKnobIncrement (knob, increment);
            break;
        case metronome:
            if (knob < 2)
                ui.setupKnobIncrement (knob + 4, increment);
            break;
        case sessions:
            if (knob == 0)
                sessionIndex = juce::jlimit (0, juce::jmax (0, (int) sessionFiles.size() - 1), sessionIndex + (increment > 0 ? 1 : -1));
            break;
        case devices:
        {
            if (deviceList.isEmpty())
                break;
            if (knob == 0)
            {
                deviceIndex = juce::jlimit (0, deviceList.size() - 1, deviceIndex + (increment > 0 ? 1 : -1));
                break;
            }
            auto* device = deviceList.getReference (deviceIndex).getDynamicObject();
            if (device == nullptr)
                break;
            const bool output = device->getProperty ("type").toString() == "output";
            if (knob == 2)
            {
                const juce::Identifier property (output ? "midiOutputDeviceName" : "midiInputDeviceName");
                juce::Array<juce::var> ports;
                for (const auto& port : namesOf (info (ShepherdIDs::MIDI_PORTS, output ? "outputs" : "inputs")))
                    ports.add (port);
                device->setProperty (property, step (ports, device->getProperty (property), increment));
            }
            else if (knob == 3)
                device->setProperty ("midiChannel", juce::jlimit (output ? 1 : 0, 16, (int) device->getProperty ("midiChannel") + (increment > 0 ? 1 : -1)));
            else if (knob == 4)
                device->setProperty ("mpe", increment > 0);
            else if (knob == 6 && ! output)
                device->setProperty ("controlChangeMessagesAreRelative", increment > 0);
            else if (knob == 6)
            {
                // The definition: automatic, generic, or one of them
                const auto callbacks = ui.makeSetupCallbacks();
                juce::Array<juce::var> choices { "", "-" };
                for (const auto& name : callbacks.getDefinitionNames())
                    choices.add (name);
                const auto name = device->getProperty ("name").toString();
                callbacks.setDefinitionChoice (name, name, step (choices, callbacks.getDefinitionChoice (name), increment).toString());
                break;
            }
            else
                break;
            devicesChangedTime = nowSeconds();
            break;
        }
        case audio:
        {
            if (ui.audioEngine == nullptr)
                break;
            const auto types = info (ShepherdIDs::AUDIO_DEVICE, "types");
            juce::var typeInfo;
            if (auto* array = types.getArray())
                for (const auto& t : *array)
                    if (t["name"].toString() == audioValue ("type").toString())
                        typeInfo = t;
            auto toArray = [] (const juce::var& list) { juce::Array<juce::var> values; if (auto* a = list.getArray()) values.addArray (*a); return values; };
            juce::String property;
            juce::var value;
            if (knob == 0) { property = "type"; juce::Array<juce::var> names; for (const auto& n : namesOf (types)) names.add (n); value = step (names, audioValue (property), increment); }
            else if (knob == 1) { property = "outputDevice"; value = step (toArray (typeInfo["outputs"]), audioValue (property), increment); }
            else if (knob == 2) { property = "inputDevice"; auto inputs = toArray (typeInfo["inputs"]); inputs.insert (0, ""); value = step (inputs, audioValue (property), increment); }
            else if (knob == 3) { property = "sampleRate"; value = step (toArray (info (ShepherdIDs::AUDIO_DEVICE, "sampleRates")), audioValue (property), increment); }
            else if (knob == 4) { property = "bufferSize"; value = step (toArray (info (ShepherdIDs::AUDIO_DEVICE, "bufferSizes")), audioValue (property), increment); }
            if (property.isEmpty())
                break;
            audioChanges.set (juce::Identifier (property), value);
            audioChangedTime = nowSeconds();
            break;
        }
        case pushTab:
        {
            auto expression = (int) ui.pushPadExpression;
            int velocity = ui.pushVelocityCurve, pressure = ui.pushPressureCurve;
            const int delta = increment > 0 ? 1 : -1;
            if (knob == 0) expression = juce::jlimit (0, 2, expression + delta);
            else if (knob == 1) velocity = juce::jlimit (0, 2, velocity + delta);
            else if (knob == 2) pressure = juce::jlimit (0, 2, pressure + delta);
            ui.setPushPadSettings ((ShepherdUI::PadExpression) expression, velocity, pressure);
            break;
        }
        default: break;
    }
}

std::array<PushButtonInfo, 8> SetupPage::getUpperRow()
{
    std::array<PushButtonInfo, 8> row;
    for (int i = 0; i < numTabs; ++i)
        row[(size_t) i] = { tabNames()[i], i == tab ? ShepherdColours::white : ShepherdColours::grayDark, false, i == tab };
    return row;
}

void SetupPage::upperRowPressed (int index)
{
    if (juce::isPositiveAndBelow (index, (int) numTabs))
    {
        tab = index;
        refresh();
    }
}

std::array<PushButtonInfo, 8> SetupPage::getLowerRow()
{
    const auto white = ShepherdColours::white;
    switch (tab)
    {
        case sessions:
            return {{ { "New", white }, { "Save", white }, { "Save as", white }, { "Load", sessionFiles.empty() ? ShepherdColours::grayDark : ShepherdColours::green },
                      { "Delete", sessionFiles.empty() ? ShepherdColours::grayDark : ShepherdColours::red } }};
        case recording:
        {
            if (ui.audioEngine == nullptr)
                return {};
            const bool armed = ui.audioEngine->getSessionRecorder().isArmed();
            const bool multitrack = (bool) ui.state().getChildWithName (ShepherdIDs::RECORDING).getProperty ("multitrack", false);
            return {{ { armed ? "Disarm" : "Arm", ShepherdColours::red, false, armed }, { "Multitrack", white, false, multitrack }, { "Default folder", white } }};
        }
        case devices:
            return {{ { "+ Output", white }, { "+ Input", white }, { "Rename", deviceList.isEmpty() ? ShepherdColours::grayDark : white },
                      { "Delete", deviceList.isEmpty() ? ShepherdColours::grayDark : ShepherdColours::red } }};
        case about:
        {
            const bool allowed = ui.sequencer.getWebSocketsAllowOtherDevices();
            return {{ { allowed ? "External devices: on" : "External devices: off", white, false, allowed } }};
        }
        default: break;
    }
    return {};
}

void SetupPage::lowerRowPressed (int index)
{
    auto callbacks = ui.makeSetupCallbacks();
    if (tab == sessions)
    {
        const auto selected = sessionFiles.empty() ? juce::File() : sessionFiles[(size_t) sessionIndex];
        const auto currentName = ShepherdModel::getSession (ui.state()).getProperty (ShepherdIDs::name).toString();
        if (index == 0)
            ui.askConfirmation ("New session", "Start a new session? (Save the current one first if you want to keep its changes.)", "New",
                                [this, callbacks] { callbacks.newSession(); refresh(); });
        else if (index == 1)
        {
            const auto current = callbacks.getCurrentSession();
            if (current == juce::File())
                lowerRowPressed (2);  // Not saved yet: a name
            else
            {
                callbacks.saveSession (current);
                refresh();
            }
        }
        else if (index == 2)
            ui.askText ("Save the session as", currentName, { currentName, juce::Time::getCurrentTime().formatted ("%Y%m%d %H%M") },
                        [safe = juce::Component::SafePointer<ShepherdUI> (&ui)] (const juce::String& name)
            {
                if (safe != nullptr && name.isNotEmpty())
                    safe->saveSession (safe->sequencer.sessionFileFor (name));
            }, true);  // Letters, digits and spaces (the session's folder is named after it)
        else if (index == 3 && selected != juce::File())
            ui.askConfirmation ("Load session", "Load " + selected.getFileNameWithoutExtension() + "? (Save the current session first if you want to keep its changes.)",
                                "Load", [callbacks, selected] { callbacks.loadSession (selected); });
        else if (index == 4 && selected != juce::File())
            ui.askConfirmation ("Delete session", "Delete the session \"" + selected.getFileNameWithoutExtension() + "\"? Its folder (with its audio files and recordings) goes to the trash.",
                                "Delete", [this, callbacks, selected, safe = juce::Component::SafePointer<ShepherdUI> (&ui)]
            {
                const auto name = selected.getFileNameWithoutExtension();
                auto toDelete = selected.getParentDirectory().getFileName() == name ? selected.getParentDirectory() : selected;
                if (! toDelete.moveToTrash())
                    toDelete.deleteRecursively();  // No trash (iOS)
                callbacks.forgetSession (selected);
                if (safe != nullptr)
                    safe->notify ("Deleted session " + name);
                refresh();
            });
    }
    else if (tab == recording && ui.audioEngine != nullptr)
    {
        if (index == 0)
            ui.sequencer.performAction (ACTION_ADDRESS_RECORDING_ARM, { ui.audioEngine->getSessionRecorder().isArmed() ? "0" : "1" });
        else if (index == 1)
            ui.sequencer.performAction (ACTION_ADDRESS_RECORDING_SET_MULTITRACK,
                                        { (bool) ui.state().getChildWithName (ShepherdIDs::RECORDING).getProperty ("multitrack", false) ? "0" : "1" });
        else if (index == 2)
            ui.sequencer.performAction (ACTION_ADDRESS_RECORDING_SET_FOLDER, { "" });
    }
    else if (tab == devices)
    {
        if (index == 0 || index == 1)
            addDevice (index == 0);
        else if (index == 2 && ! deviceList.isEmpty())
        {
            const auto device = deviceList[deviceIndex];
            ui.askText ("Name of the device", device["name"].toString(), {}, [this, oldName = device["name"].toString(), i = deviceIndex] (const juce::String& name)
            {
                if (name.isEmpty() || ! juce::isPositiveAndBelow (i, deviceList.size()))
                    return;
                if (auto* object = deviceList.getReference (i).getDynamicObject())
                    object->setProperty ("name", name);
                saveDevices ("Renamed " + oldName + " to " + name);
            });
        }
        else if (index == 3 && ! deviceList.isEmpty())
        {
            const auto name = deviceList[deviceIndex]["name"].toString();
            ui.askConfirmation ("Delete device", "Delete " + name + "? (The tracks that play it keep its name.)", "Delete", [this, i = deviceIndex, name]
            {
                if (! juce::isPositiveAndBelow (i, deviceList.size()))
                    return;
                deviceList.remove (i);
                saveDevices ("Deleted " + name);
            });
        }
    }
    else if (tab == about && index == 0)
    {
        ui.sequencer.setWebSocketsAllowOtherDevices (! ui.sequencer.getWebSocketsAllowOtherDevices());
    }
}

void SetupPage::knobTouched (int knob, bool touched)
{
    if (knob != 0)
        return;
    if (touched)
        sessionKnobTapped = tab == sessions && ui.push.isButtonPressed (Push2::shift);
    else if (std::exchange (sessionKnobTapped, false) && tab == sessions)
        lowerRowPressed (3);
}

bool SetupPage::buttonPressed (int cc, bool)
{
    if (cc == Push2::jogPress)
    {
        if (tab == sessions)
            lowerRowPressed (3);  // Load the selected session (asks first)
        return true;
    }
    if (cc == Push2::pageLeft || cc == Push2::pageRight)
    {
        tab = juce::jlimit (0, numTabs - 1, tab + (cc == Push2::pageRight ? 1 : -1));
        refresh();
        return true;
    }
    return false;
}

bool SetupPage::getButtonColour (int cc, juce::Colour& colour)
{
    if (cc == Push2::setup)
    {
        colour = ShepherdColours::white;
        return true;
    }
    return false;
}

void SetupPage::draw (juce::Graphics& g)
{
    const auto grey = ShepherdColours::grayLight;
    auto line = [&g] (int row, const juce::String& textToShow, juce::Colour colour = ShepherdColours::white)
    {
        text (g, textToShow, { 6.0f, 86.0f + 16.0f * (float) row, 948.0f, 16.0f }, 13.0f, colour, juce::Justification::centredLeft);
    };
    switch (tab)
    {
        case sessions:
        {
            const auto current = ui.makeSetupCallbacks().getCurrentSession();
            const int first = juce::jlimit (0, juce::jmax (0, (int) sessionFiles.size() - 3), sessionIndex - 1);
            for (int r = 0; r < 3 && first + r < (int) sessionFiles.size(); ++r)
            {
                const auto& file = sessionFiles[(size_t) (first + r)];
                line (r, (first + r == sessionIndex ? "> " : "   ") + file.getFileNameWithoutExtension() + (file == current ? "   (open)" : ""),
                      first + r == sessionIndex ? ShepherdColours::orange : grey);
            }
            if (sessionFiles.empty())
                line (0, "No sessions saved yet: Save as gives the current one a name.", grey);
            break;
        }
        case recording:
        {
            const auto node = ui.state().getChildWithName (ShepherdIDs::RECORDING);
            line (-3, "Session recording: " + node.getProperty ("status", "off").toString()
                      + ((bool) node.getProperty ("multitrack", false) ? "  (mix and each track)" : "  (the mix)"));
            line (-2, "Folder: " + node.getProperty ("folder").toString(), grey);
            line (-1, "Records while the transport plays, once armed (Shift + Record arms it too).", grey);
            const auto files = namesOf (info (ShepherdIDs::RECORDING, "lastFiles"));
            for (int i = 0; i < juce::jmin (3, files.size()); ++i)
                line (i, juce::File (files[i]).getFileName(), grey);
            break;
        }
        case devices:
        {
            const auto callbacks = ui.makeSetupCallbacks();
            if (! deviceList.isEmpty())
            {
                const auto name = deviceList[deviceIndex]["name"].toString();
                if (deviceList[deviceIndex]["type"].toString() == "output")
                    line (1, "Uses " + callbacks.getDefinitionInUse (name), grey);
            }
            line (2, juce::String (deviceList.size()) + " devices  |  changes are saved a moment after the last turn", grey);
            break;
        }
        case audio:
        {
            if (ui.audioEngine == nullptr)
                line (0, "No audio engine.", grey);
            else
                line (2, audioChanges.isEmpty() ? juce::String ("The audio device: turn a knob to change it.") : juce::String ("Applying in a moment..."), grey);
            break;
        }
        case metronome:
            line (2, "The metronome clicks while the transport plays (Metronome toggles it; a long press opens this).", grey);
            break;
        case pushTab:
        {
            const auto status = ui.getPushStatus();
            line (0, "Pads: Off sends velocity only; Pressure adds polyphonic aftertouch; MPE adds slide and glide for MPE instruments.", grey);
            line (1, "MIDI: " + (status.midiIn.isNotEmpty() ? status.midiIn : juce::String ("not connected"))
                     + "   |   Display: " + (status.display.isNotEmpty() ? status.display : status.displayError.isNotEmpty() ? status.displayError : juce::String ("not connected")), grey);
            break;
        }
        case about:
        {
            // The version, and the remote control (pyshepherd and other WebSocket clients)
            const bool allowed = ui.sequencer.getWebSocketsAllowOtherDevices();
            const auto host = allowed ? juce::IPAddress::getLocalAddress().toString() : juce::String ("127.0.0.1");
            line (-3, juce::String ("Shepherd ") + ProjectInfo::versionString + "  |  MIT license (the licenses of the code it uses: About, on the screen)", ShepherdColours::white);
            line (-2, "Remote control: ws://" + host + ":" + juce::String (ui.sequencer.getWebSocketsPort()) + "/shepherd_coms/", ShepherdColours::orange);
            line (-1, allowed ? "Other devices on the network can connect." : "Only this computer can connect.", grey);
            break;
        }
        default: break;
    }
}

//==============================================================================
// FreesoundPage

namespace
{
    const char* sortValues[] = { "score", "downloads_desc", "rating_desc", "created_desc", "duration_asc" };
    const char* sortNames[] = { "Relevance", "Downloads", "Rating", "Newest", "Shortest" };
    const float maxDurations[] = { 0.0f, 1.0f, 2.0f, 5.0f, 10.0f, 30.0f, 60.0f };

    juce::String durationText (double seconds)
    {
        return seconds < 60.0 ? juce::String (seconds, 1) + " s" : juce::String ((int) seconds / 60) + ":" + juce::String ((int) seconds % 60).paddedLeft ('0', 2);
    }
}

void FreesoundPage::askQuery()
{
    ui.askText ("Search Freesound", options.query, { "drum loop", "kick", "snare", "hihat", "bass", "pad", "vocal", "field recording" },
                [this, weak = std::weak_ptr<bool> (alive)] (const juce::String& query)
    {
        if (! weak.expired() && query.isNotEmpty())
            search (query);
    });
}

void FreesoundPage::search (const juce::String& newQuery)
{
    options.query = newQuery;
    options.page = 1;
    runSearch();
}

void FreesoundPage::runSearch()
{
    if (ui.freesound == nullptr || ! FreesoundClient::hasApiKey())
    {
        status = "Freesound is not available in this build (no API key).";
        return;
    }
    searching = true;
    status = "Searching \"" + options.query + "\"...";
    ui.freesound->search (options, [this, weak = std::weak_ptr<bool> (alive)] (std::vector<FreesoundSound> sounds, int matching, juce::String error)
    {
        if (weak.expired())
            return;
        searching = false;
        results = std::move (sounds);
        numMatching = matching;
        selected = 0;
        status = error.isNotEmpty() ? error : results.empty() ? "Nothing found for \"" + options.query + "\""
                                                              : juce::String (numMatching) + " sounds for \"" + options.query + "\"";
        ui.update();
    });
}

void FreesoundPage::preview()
{
    if (! juce::isPositiveAndBelow (selected, (int) results.size()) || ui.audioEngine == nullptr)
        return;
    const auto sound = results[(size_t) selected];
    status = "Loading the preview of \"" + sound.name + "\"...";
    ui.freesound->loadPreview (sound, [this, weak = std::weak_ptr<bool> (alive), name = sound.name]
                                      (std::shared_ptr<const juce::AudioBuffer<float>> audio, double sampleRate, juce::String error)
    {
        if (weak.expired())
            return;
        if (audio != nullptr && ui.audioEngine != nullptr)
        {
            ui.audioEngine->playPreview (audio, sampleRate);
            status = "Playing \"" + name + "\"";
        }
        else
            status = error.isNotEmpty() ? error : juce::String ("Could not load the preview");
        ui.update();
    });
}

std::array<PushDisplay::KnobInfo, 8> FreesoundPage::getKnobs()
{
    const auto white = ShepherdColours::white;
    int sort = 0, duration = 0;
    for (int i = 0; i < 5; ++i) if (options.sort == sortValues[i]) sort = i;
    for (int i = 0; i < 7; ++i) if (options.maxDuration == maxDurations[i]) duration = i;
    const char* licenses[] = { "Any", "CC0", "Commercial use" };
    return {{ { "SOUND", results.empty() ? juce::String ("-") : juce::String (selected + 1) + " of " + juce::String (results.size()), ShepherdColours::orange,
                results.size() > 1 ? (float) selected / (float) (results.size() - 1) : 0.0f },
              { "SORT", sortNames[sort], white, (float) sort / 4.0f },
              { "LICENSE", licenses[(int) options.license], white, (float) options.license / 2.0f },
              { "MAX LENGTH", duration == 0 ? juce::String ("Any") : juce::String (maxDurations[duration], 0) + " s", white, (float) duration / 6.0f } }};
}

void FreesoundPage::knobIncrement (int knob, int increment)
{
    const int delta = increment > 0 ? 1 : -1;
    if (knob == 0)
    {
        selected = juce::jlimit (0, juce::jmax (0, (int) results.size() - 1), selected + delta);
        return;
    }
    if (knob == 1)
    {
        int sort = 0;
        for (int i = 0; i < 5; ++i) if (options.sort == sortValues[i]) sort = i;
        options.sort = sortValues[juce::jlimit (0, 4, sort + delta)];
    }
    else if (knob == 2)
        options.license = (FreesoundSearchOptions::License) juce::jlimit (0, 2, (int) options.license + delta);
    else if (knob == 3)
    {
        int duration = 0;
        for (int i = 0; i < 7; ++i) if (options.maxDuration == maxDurations[i]) duration = i;
        options.maxDuration = maxDurations[juce::jlimit (0, 6, duration + delta)];
    }
    else
        return;
    if (options.query.isNotEmpty())
    {
        options.page = 1;
        runSearch();  // Again, with the new options
    }
}

bool FreesoundPage::jogIncrement (int increment)
{
    knobIncrement (0, increment);  // The result selected
    return true;
}

std::array<PushButtonInfo, 8> FreesoundPage::getUpperRow()
{
    // Back, then 7 results at a time
    std::array<PushButtonInfo, 8> row;
    row[0] = { "< Back", ShepherdColours::grayLight };
    const int first = (selected / 7) * 7;
    for (int i = 0; i < 7 && first + i < (int) results.size(); ++i)
        row[(size_t) i + 1] = { shortLabel (results[(size_t) (first + i)].name), first + i == selected ? ShepherdColours::orange : ShepherdColours::grayLight,
                                false, first + i == selected };
    return row;
}

void FreesoundPage::upperRowPressed (int index)
{
    if (index == 0)
    {
        goBack();
        return;
    }
    const int sound = (selected / 7) * 7 + index - 1;
    if (! juce::isPositiveAndBelow (sound, (int) results.size()))
        return;
    selected = sound;
    preview();
}

std::array<PushButtonInfo, 8> FreesoundPage::getLowerRow()
{
    const auto white = ShepherdColours::white;
    const auto some = results.empty() ? ShepherdColours::grayDark : white;
    return {{ { "Search", white }, { "Preview", some }, { "Stop", white }, { "Random", options.query.isNotEmpty() ? white : ShepherdColours::grayDark },
              {}, {}, { "Cancel", ShepherdColours::red }, { "Load", results.empty() ? ShepherdColours::grayDark : ShepherdColours::green } }};
}

void FreesoundPage::lowerRowPressed (int index)
{
    switch (index)
    {
        case 0: askQuery(); break;
        case 1: preview(); break;
        case 2: if (ui.audioEngine != nullptr) ui.audioEngine->stopPreview(); break;
        case 3:
            if (options.query.isNotEmpty() && ui.freesound != nullptr)
            {
                status = "Picking a random sound...";
                ui.freesound->pickRandom (options, [this, weak = std::weak_ptr<bool> (alive)] (FreesoundSound sound, juce::String error)
                {
                    if (weak.expired())
                        return;
                    if (sound.id < 0)
                    {
                        status = error.isNotEmpty() ? error : juce::String ("Nothing found");
                        return;
                    }
                    results.insert (results.begin(), sound);
                    selected = 0;
                    preview();
                });
            }
            break;
        case 6:
            if (ui.audioEngine != nullptr) ui.audioEngine->stopPreview();
            if (close) close();
            break;
        case 7:
            if (juce::isPositiveAndBelow (selected, (int) results.size()))
            {
                if (ui.audioEngine != nullptr) ui.audioEngine->stopPreview();
                const auto sound = results[(size_t) selected];
                auto& owner = ui;
                const int t = track, s = scene;
                if (close) close();
                owner.downloadFreesoundSound (t, s, sound);
            }
            break;
        default: break;
    }
}

bool FreesoundPage::buttonPressed (int cc, bool shift)
{
    if (cc == Push2::jogPress)
    {
        // Previews the result selected (Shift: loads it)
        if (shift)
            lowerRowPressed (7);
        else if (juce::isPositiveAndBelow (selected, (int) results.size()))
            preview();
        return true;
    }
    if (cc == Push2::pageLeft || cc == Push2::pageRight)
    {
        // The next (or previous) page of results
        const int pages = (numMatching + options.pageSize - 1) / juce::jmax (1, options.pageSize);
        const int page = juce::jlimit (1, juce::jmax (1, pages), options.page + (cc == Push2::pageRight ? 1 : -1));
        if (page != options.page && options.query.isNotEmpty())
        {
            options.page = page;
            runSearch();
        }
        return true;
    }
    return false;
}

bool FreesoundPage::goBack()
{
    if (ui.audioEngine != nullptr)
        ui.audioEngine->stopPreview();
    if (close)
        close();
    return true;
}

bool FreesoundPage::getButtonColour (int cc, juce::Colour& colour)
{
    if (cc == Push2::pageLeft) { colour = options.page > 1 ? ShepherdColours::white : ShepherdColours::black; return true; }
    if (cc == Push2::pageRight) { colour = options.page * options.pageSize < numMatching ? ShepherdColours::white : ShepherdColours::black; return true; }
    return false;
}

void FreesoundPage::draw (juce::Graphics& g)
{
    text (g, "Freesound > clip " + juce::String (track + 1) + "-" + juce::String (scene + 1), { 6.0f, 84.0f, 400.0f, 16.0f }, 12.0f, ShepherdColours::grayLight,
          juce::Justification::centredLeft);
    text (g, status, { 400.0f, 84.0f, 554.0f, 16.0f }, 12.0f, ShepherdColours::grayLight, juce::Justification::centredRight);
    if (! juce::isPositiveAndBelow (selected, (int) results.size()))
    {
        if (options.query.isEmpty())
            text (g, "Search: type what to look for.", { 6.0f, 104.0f, 948.0f, 20.0f }, 16.0f, ShepherdColours::white, juce::Justification::centredLeft);
        return;
    }
    const auto& sound = results[(size_t) selected];
    text (g, sound.name, { 6.0f, 102.0f, 948.0f, 20.0f }, 17.0f, ShepherdColours::white, juce::Justification::centredLeft, true);
    text (g, "by " + sound.username + "   |   " + durationText (sound.duration) + "   |   " + sound.licenseName()
             + (sound.bpm > 0.0 ? "   |   " + juce::String (sound.bpm, 0) + " BPM" : juce::String())
             + "   |   page " + juce::String (options.page),
          { 6.0f, 122.0f, 948.0f, 16.0f }, 12.0f, ShepherdColours::grayLight, juce::Justification::centredLeft);
}

//==============================================================================
// BrowsePage

BrowsePage::BrowsePage (ShepherdUI& uiToUse, int trackToUse, int sceneToUse) : ui (uiToUse), track (trackToUse), scene (sceneToUse)
{
    if (ui.audioEngine != nullptr)
        places.push_back ({ "Session audio", ui.audioEngine->getAudioFolder() });
    places.push_back ({ "Recordings", ui.sequencer.getSessionFile().getParentDirectory().getChildFile ("recordings") });
   #if JUCE_IOS
    places.push_back ({ "Documents", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory) });
   #else
    places.push_back ({ "Music", juce::File::getSpecialLocation (juce::File::userMusicDirectory) });
    places.push_back ({ "Downloads", juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads") });
    places.push_back ({ "Desktop", juce::File::getSpecialLocation (juce::File::userDesktopDirectory) });
    places.push_back ({ "Documents", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory) });
   #endif
    places.erase (std::remove_if (places.begin(), places.end(), [] (const auto& place) { return ! place.second.isDirectory(); }), places.end());
    open ({});
}

void BrowsePage::open (const juce::File& newFolder)
{
    folder = newFolder;
    entries.clear();
    selected = 0;
    if (folder == juce::File())
    {
        for (const auto& place : places)
            entries.push_back (place.second);
        return;
    }
    // Folders first, then the audio files, by name
    std::vector<juce::File> folders, files;
    for (const auto& entry : juce::RangedDirectoryIterator (folder, false, "*", juce::File::findFilesAndDirectories))
    {
        const auto file = entry.getFile();
        if (file.getFileName().startsWith ("."))
            continue;
        if (entry.isDirectory())
            folders.push_back (file);
        else if (file.hasFileExtension ("wav;aif;aiff;flac;mp3;ogg;m4a;caf"))
            files.push_back (file);
    }
    auto byName = [] (const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; };
    std::sort (folders.begin(), folders.end(), byName);
    std::sort (files.begin(), files.end(), byName);
    entries = folders;
    entries.insert (entries.end(), files.begin(), files.end());
}

juce::String BrowsePage::nameOf (const juce::File& file) const
{
    if (folder == juce::File())
        for (const auto& place : places)
            if (place.second == file)
                return place.first;
    return file.isDirectory() ? file.getFileName() + "/" : file.getFileName();
}

void BrowsePage::preview()
{
    if (! juce::isPositiveAndBelow (selected, (int) entries.size()) || ui.audioEngine == nullptr)
        return;
    const auto file = entries[(size_t) selected];
    if (! file.existsAsFile())
        return;
    // At most 30 s of it
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr)
    {
        ui.notify ("Can't read " + file.getFileName());
        return;
    }
    const int length = (int) juce::jmin (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 30.0));
    auto audio = std::make_shared<juce::AudioBuffer<float>> ((int) juce::jmax (1u, reader->numChannels), length);
    reader->read (audio.get(), 0, length, 0, true, true);
    ui.audioEngine->playPreview (audio, reader->sampleRate);
}

std::array<PushDisplay::KnobInfo, 8> BrowsePage::getKnobs()
{
    return {{ { folder == juce::File() ? "PLACE" : "FILE", entries.empty() ? juce::String ("Empty") : juce::String (selected + 1) + " of " + juce::String (entries.size()),
                ShepherdColours::orange, entries.size() > 1 ? (float) selected / (float) (entries.size() - 1) : 0.0f } }};
}

void BrowsePage::knobIncrement (int knob, int increment)
{
    if (knob == 0)
        selected = juce::jlimit (0, juce::jmax (0, (int) entries.size() - 1), selected + (increment > 0 ? 1 : -1));
}

bool BrowsePage::jogIncrement (int increment)
{
    knobIncrement (0, increment);  // The folder or file selected
    return true;
}

std::array<PushButtonInfo, 8> BrowsePage::getUpperRow()
{
    // Back, then 7 entries at a time
    std::array<PushButtonInfo, 8> row;
    row[0] = { "< Back", ShepherdColours::grayLight };
    const int first = (selected / 7) * 7;
    for (int i = 0; i < 7 && first + i < (int) entries.size(); ++i)
    {
        const auto& entry = entries[(size_t) (first + i)];
        row[(size_t) i + 1] = { shortLabel (nameOf (entry)), first + i == selected ? ShepherdColours::orange : entry.isDirectory() ? ShepherdColours::white : ShepherdColours::grayLight,
                            false, first + i == selected };
    }
    return row;
}

void BrowsePage::upperRowPressed (int index)
{
    if (index == 0)
    {
        goBack();
        return;
    }
    const int entry = (selected / 7) * 7 + index - 1;
    if (! juce::isPositiveAndBelow (entry, (int) entries.size()))
        return;
    const auto file = entries[(size_t) entry];
    if (file.isDirectory())
    {
        open (file);
        return;
    }
    selected = entry;
    preview();
}

std::array<PushButtonInfo, 8> BrowsePage::getLowerRow()
{
    const bool isFile = juce::isPositiveAndBelow (selected, (int) entries.size()) && entries[(size_t) selected].existsAsFile();
    const auto white = ShepherdColours::white;
    return {{ { "Up", folder == juce::File() ? ShepherdColours::grayDark : white }, { "Preview", isFile ? white : ShepherdColours::grayDark }, { "Stop", white },
              {}, {}, {}, { "Cancel", ShepherdColours::red }, { "Load", isFile ? ShepherdColours::green : ShepherdColours::grayDark } }};
}

void BrowsePage::lowerRowPressed (int index)
{
    switch (index)
    {
        case 0:
        {
            if (folder == juce::File())
                break;
            // The folder above, or the places from a place
            bool isPlace = false;
            for (const auto& place : places)
                isPlace = isPlace || place.second == folder;
            open (isPlace ? juce::File() : folder.getParentDirectory());
            break;
        }
        case 1: preview(); break;
        case 2: if (ui.audioEngine != nullptr) ui.audioEngine->stopPreview(); break;
        case 6:
            if (ui.audioEngine != nullptr) ui.audioEngine->stopPreview();
            if (close) close();
            break;
        case 7:
            if (juce::isPositiveAndBelow (selected, (int) entries.size()) && entries[(size_t) selected].existsAsFile())
            {
                if (ui.audioEngine != nullptr) ui.audioEngine->stopPreview();
                const auto file = entries[(size_t) selected];
                auto& owner = ui;
                const int t = track, s = scene;
                if (close) close();
                owner.loadAudioFileIntoClip (t, s, juce::URL (file));
            }
            break;
        default: break;
    }
}

bool BrowsePage::buttonPressed (int cc, bool shift)
{
    if (cc == Push2::jogPress)
    {
        // As the entry's button: opens the folder or previews the file (Shift: loads it)
        if (shift)
            lowerRowPressed (7);
        else
            upperRowPressed (selected % 7 + 1);
        return true;
    }
    if (cc == Push2::browse)
        return goBack();
    return false;
}

bool BrowsePage::goBack()
{
    if (ui.audioEngine != nullptr)
        ui.audioEngine->stopPreview();
    if (close)
        close();
    return true;
}

void BrowsePage::draw (juce::Graphics& g)
{
    text (g, folder == juce::File() ? juce::String ("Audio files > clip ") + juce::String (track + 1) + "-" + juce::String (scene + 1) : folder.getFullPathName(),
          { 6.0f, 84.0f, 948.0f, 16.0f }, 12.0f, ShepherdColours::grayLight, juce::Justification::centredLeft);
    if (! juce::isPositiveAndBelow (selected, (int) entries.size()))
    {
        text (g, "No folders or audio files here.", { 6.0f, 104.0f, 948.0f, 20.0f }, 15.0f, ShepherdColours::white, juce::Justification::centredLeft);
        return;
    }
    const auto& entry = entries[(size_t) selected];
    text (g, nameOf (entry), { 6.0f, 102.0f, 948.0f, 20.0f }, 17.0f, ShepherdColours::white, juce::Justification::centredLeft, true);
    if (entry.existsAsFile())
        text (g, juce::File::descriptionOfSizeInBytes (entry.getSize()) + "   |   " + entry.getLastModificationTime().formatted ("%d %b %Y"),
              { 6.0f, 122.0f, 948.0f, 16.0f }, 12.0f, ShepherdColours::grayLight, juce::Justification::centredLeft);
}
