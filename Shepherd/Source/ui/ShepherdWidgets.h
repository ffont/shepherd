/*
  ==============================================================================

    ShepherdWidgets.h

    Controls shared by the native UI: endless knobs, buttons with a "LED"
    colour (like the Push2 buttons), the track buttons, small value controls,
    and the base class of the panels that slide up from the bottom (clip
    editor, track panel).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "ShepherdModel.h"
#include "PushDisplay.h"

namespace ShepherdUIHelpers
{
    inline double nowSeconds() { return juce::Time::getMillisecondCounterHiRes() * 0.001; }

    /** Pulsing brightness (0..1) for a phase in beats: fades out during each beat (like the Push2 pulsing animation). */
    inline float pulseAmount (float phase) { return 0.35f + 0.65f * (1.0f - (phase - std::floor (phase))); }
}


/** An endless rotary encoder: dragging up/down (or the mouse wheel) sends increments, tapping it calls onTap, a long
    press (without turning it) or a right click onLongPress. */
class EncoderKnob : public juce::Component,
                    private juce::Timer
{
public:
    EncoderKnob();

    std::function<void (int increment)> onIncrement;
    std::function<void()> onTap;
    std::function<void()> onLongPress;

    /** What it shows: the value's position (0..1, or -1 for none: only the turning thumb), its colour, and whether
        it does something now. */
    void setDisplay (float newPosition, juce::Colour newColour, bool isActive);

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    static constexpr float pixelsPerStep = 8.0f;

private:
    void step (int increment);
    void timerCallback() override;
    float lastY = 0.0f, accumulated = 0.0f;
    bool dragged = false, longPressed = false;
    float turned = 0.5f;  // Visual feedback of the rotation when there is no position (0..1, from the middle)
    float position = -1.0f;
    juce::Colour colour = ShepherdColours::white;
    bool active = true;
    juce::Slider style;  // Not shown: its colours for the look and feel's rotary slider drawing
};


/** The look of the app's popups (menus, combo box lists, callouts, alerts): black, with white text and light
    section titles, and menu items big enough for fingers. The app's default look and feel; panels with their own
    (e.g. for their sliders) start from it too. */
/** Menus whose submenus open with a click or a tap on their item, as a menu of their own in the same place (with
    "Back" to the menu before), not by hovering on it: JUCE's open while the pointer rests on their item, which on a
    touch screen needs the finger held there. A click or a tap outside closes it, as other menus. Use show() for the
    app's menus instead of PopupMenu::showMenuAsync. */
namespace ShepherdMenus
{
    namespace Detail
    {
        constexpr int firstOwnId = 0x7ff00000;  // The ids of the items that open submenus (not passed to callbacks)

        inline juce::PopupMenu withTappableSubMenus (const juce::PopupMenu& source, const juce::PopupMenu::Options& options,
                                                     std::function<void (int)> callback, std::function<void()> back,
                                                     const juce::String& title)
        {
            // An empty copy of the source keeps its look and feel
            auto result = source;
            result.clear();
            if (back != nullptr)
            {
                result.addItem (juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xb9 Back")), back);
                if (title.isNotEmpty())
                    result.addSectionHeader (title);
                else
                    result.addSeparator();
            }
            int ownId = firstOwnId;
            for (juce::PopupMenu::MenuItemIterator it (source); it.next();)
            {
                juce::PopupMenu::Item item (it.getItem());
                if (item.subMenu != nullptr)
                {
                    // Opens its submenu (after this menu closes), whose Back opens this one again
                    auto subMenu = std::make_shared<juce::PopupMenu> (*item.subMenu);
                    const auto label = item.text;
                    std::function<void()> reopen = [source, options, callback, back, title]
                    {
                        auto again = withTappableSubMenus (source, options, callback, back, title);
                        again.showMenuAsync (options, [callback] (int id) { if (callback != nullptr && id > 0 && id < firstOwnId) callback (id); });
                    };
                    item.subMenu.reset();
                    item.itemID = ownId++;
                    item.text = label + juce::String (juce::CharPointer_UTF8 ("  \xe2\x80\xba"));
                    item.action = [subMenu, options, callback, reopen, label]
                    {
                        juce::MessageManager::callAsync ([subMenu, options, callback, reopen, label]
                        {
                            auto menu = withTappableSubMenus (*subMenu, options, callback, reopen, label);
                            menu.showMenuAsync (options, [callback] (int id) { if (callback != nullptr && id > 0 && id < firstOwnId) callback (id); });
                        });
                    };
                }
                result.addItem (std::move (item));
            }
            return result;
        }
    }

    /** Shows the menu (callback: the id of the item chosen, if it has one; items with actions run them). */
    inline void show (const juce::PopupMenu& menu, const juce::PopupMenu::Options& options, std::function<void (int)> callback = {})
    {
        auto shown = Detail::withTappableSubMenus (menu, options, callback, nullptr, {});
        shown.showMenuAsync (options, [callback] (int id) { if (callback != nullptr && id > 0 && id < Detail::firstOwnId) callback (id); });
    }
}

class ShepherdLookAndFeel : public juce::LookAndFeel_V4
{
public:
    explicit ShepherdLookAndFeel (juce::LookAndFeel_V4::ColourScheme scheme = juce::LookAndFeel_V4::getDarkColourScheme())
        : juce::LookAndFeel_V4 (scheme)
    {
        const juce::Colour popup { 0xff050505 };
        setColour (juce::PopupMenu::backgroundColourId, popup);
        setColour (juce::PopupMenu::textColourId, ShepherdColours::white);
        setColour (juce::PopupMenu::headerTextColourId, ShepherdColours::grayLight);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, ShepherdColours::control.brighter (0.2f));
        setColour (juce::PopupMenu::highlightedTextColourId, ShepherdColours::white);
        setColour (juce::AlertWindow::backgroundColourId, popup);
        setColour (juce::AlertWindow::textColourId, ShepherdColours::white);
        setColour (juce::AlertWindow::outlineColourId, ShepherdColours::control);
        setColour (juce::TextEditor::backgroundColourId, ShepherdColours::panel);
        setColour (juce::TextEditor::textColourId, ShepherdColours::white);
        setColour (juce::TextEditor::outlineColourId, ShepherdColours::control);
        setColour (juce::TextButton::buttonColourId, ShepherdColours::control);
        setColour (juce::TextButton::textColourOffId, ShepherdColours::white);
        setColour (juce::ComboBox::backgroundColourId, ShepherdColours::control);
        setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
        setColour (juce::ComboBox::textColourId, ShepherdColours::white);
        setColour (juce::ComboBox::arrowColourId, ShepherdColours::white);
        setColour (juce::ListBox::backgroundColourId, popup);
        setColour (juce::ListBox::textColourId, ShepherdColours::white);
    }

    juce::Font getPopupMenuFont() override { return juce::Font (juce::FontOptions (17.0f)); }

    void getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int standardMenuItemHeight, int& idealWidth, int& idealHeight) override
    {
        juce::LookAndFeel_V4::getIdealPopupMenuItemSize (text, isSeparator, standardMenuItemHeight, idealWidth, idealHeight);
        if (! isSeparator)
            idealHeight = juce::jmax (idealHeight, 40);
        idealWidth = juce::jmax (idealWidth, 200);
    }

    void drawPopupMenuBackground (juce::Graphics& g, int width, int height) override
    {
        g.fillAll (findColour (juce::PopupMenu::backgroundColourId));
        g.setColour (ShepherdColours::control);
        g.drawRect (0, 0, width, height);
    }

    void drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& sectionName) override
    {
        g.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
        g.setColour (findColour (juce::PopupMenu::headerTextColourId));
        g.drawFittedText (sectionName, area.reduced (12, 0), juce::Justification::centredLeft, 1);
    }

    /** Rotary sliders with the "bipolar" property (e.g. pan) fill their arc from the centre (the middle of the range).
        Modulated ones (properties "modMin", "modMax" and "modCurrent", 0..1, and "modColour") have a thin arc outside
        with the range the modulators move them in, and a dot where they are now. */
    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos, float rotaryStartAngle,
                           float rotaryEndAngle, juce::Slider& slider) override
    {
        drawRotarySliderOnly (g, x, y, width, height, sliderPos, rotaryStartAngle, rotaryEndAngle, slider);
        const auto& properties = slider.getProperties();
        if (! properties.contains ("modMin"))
            return;
        const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (juce::jmin (10.0f, (float) juce::jmin (width, height) * 0.08f));
        const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) / 2.0f + 3.5f;
        auto angle = [&] (float value) { return rotaryStartAngle + juce::jlimit (0.0f, 1.0f, value) * (rotaryEndAngle - rotaryStartAngle); };
        const auto colour = juce::Colour ((juce::uint32) (juce::int64) properties["modColour"]);
        juce::Path range;
        range.addCentredArc (bounds.getCentreX(), bounds.getCentreY(), radius, radius, 0.0f,
                             angle ((float) properties["modMin"]), juce::jmax (angle ((float) properties["modMin"]) + 0.05f, angle ((float) properties["modMax"])), true);
        g.setColour (colour.withAlpha (0.85f));
        g.strokePath (range, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const float current = properties["modCurrent"];
        if (current >= 0.0f)
        {
            g.setColour (juce::Colours::white);
            g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (bounds.getCentre().getPointOnCircumference (radius, angle (current))));
        }
    }

    /** Horizontal sliders with the "bipolar" property (a modulation's depth) fill from the centre. */
    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos, float minSliderPos,
                           float maxSliderPos, juce::Slider::SliderStyle style, juce::Slider& slider) override
    {
        if (! (bool) slider.getProperties()["bipolar"] || style != juce::Slider::LinearHorizontal)
        {
            juce::LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, minSliderPos, maxSliderPos, style, slider);
            return;
        }
        const float trackWidth = 4.0f, centreY = (float) y + (float) height * 0.5f;
        const float centreX = (float) x + (float) width * 0.5f;
        g.setColour (slider.findColour (juce::Slider::backgroundColourId));
        g.fillRoundedRectangle (juce::Rectangle<float> ((float) x, centreY - trackWidth * 0.5f, (float) width, trackWidth), 2.0f);
        g.setColour (slider.findColour (juce::Slider::trackColourId));
        g.fillRoundedRectangle (juce::Rectangle<float> (juce::jmin (centreX, sliderPos), centreY - trackWidth * 0.5f, std::abs (sliderPos - centreX), trackWidth), 2.0f);
        g.setColour (slider.findColour (juce::Slider::backgroundColourId).brighter (0.5f));
        g.fillRect (juce::Rectangle<float> (centreX - 0.5f, centreY - 5.0f, 1.0f, 10.0f));
        g.setColour (slider.findColour (juce::Slider::thumbColourId));
        g.fillEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre ({ sliderPos, centreY }));
    }

    void drawRotarySliderOnly (juce::Graphics& g, int x, int y, int width, int height, float sliderPos, float rotaryStartAngle,
                               float rotaryEndAngle, juce::Slider& slider)
    {
        // The arc's line is thinner on smaller knobs (8 px on the big ones, down to 3)
        const bool bipolar = slider.getProperties()["bipolar"];
        const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat()
                                .reduced (bipolar ? juce::jmin (10.0f, (float) juce::jmin (width, height) * 0.08f) : 10.0f);
        const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) / 2.0f;
        const float toAngle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);
        const float centreAngle = (rotaryStartAngle + rotaryEndAngle) * 0.5f;
        const float lineW = juce::jlimit (3.0f, 8.0f, radius * 0.24f);
        const float arcRadius = radius - lineW * 0.5f;
        juce::Path background;
        background.addCentredArc (bounds.getCentreX(), bounds.getCentreY(), arcRadius, arcRadius, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour (slider.findColour (juce::Slider::rotarySliderOutlineColourId));
        g.strokePath (background, juce::PathStrokeType (lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        // The value: from the start, or from the centre if bipolar
        const float from = bipolar ? centreAngle : rotaryStartAngle;
        if (slider.isEnabled() && std::abs (toAngle - from) > 0.01f)
        {
            juce::Path value;
            value.addCentredArc (bounds.getCentreX(), bounds.getCentreY(), arcRadius, arcRadius, 0.0f,
                                 juce::jmin (from, toAngle), juce::jmax (from, toAngle), true);
            g.setColour (slider.findColour (juce::Slider::rotarySliderFillColourId));
            g.strokePath (value, juce::PathStrokeType (lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        if (bipolar)
        {
            // The centre mark
            g.setColour (slider.findColour (juce::Slider::rotarySliderOutlineColourId).brighter (0.5f));
            const auto top = bounds.getCentre().getPointOnCircumference (arcRadius + lineW * 0.5f + 2.0f, centreAngle);
            g.fillEllipse (juce::Rectangle<float> (3.0f, 3.0f).withCentre (top));
        }
        const float thumbSize = lineW * 2.0f + 1.0f;
        const auto thumb = bounds.getCentre().getPointOnCircumference (arcRadius, toAngle);
        g.setColour (slider.findColour (juce::Slider::thumbColourId));
        g.fillEllipse (juce::Rectangle<float> (thumbSize, thumbSize).withCentre (thumb));
    }

    void drawCallOutBoxBackground (juce::CallOutBox& box, juce::Graphics& g, const juce::Path& path, juce::Image&) override
    {
        juce::ignoreUnused (box);
        g.setColour (juce::Colour (0xff050505));
        g.fillPath (path);
        g.setColour (ShepherdColours::control);
        g.strokePath (path, juce::PathStrokeType (1.5f));
    }
};


/** A button with a "LED" colour (off: dark), like the Push2 buttons. It can pulse (cued states). */
class LedButton : public juce::Component,
                  private juce::Timer
{
public:
    /** Icons drawn instead of the label (which is still its name, e.g. for the Push 2 display). If the label has a
        second line (e.g. "Quantize\n16th note"), it is drawn small below the icon. */
    enum class Icon { none, play, stop, record, metronome, setup, keys, undo, redo, doubleClip, deleteClip, quantize, duplicate, expand, collapse,
                      mixer, save, freeze, plugin, previous, next };

    explicit LedButton (const juce::String& text = {}, Icon iconToUse = Icon::none) : label (text), icon (iconToUse) {}

    std::function<void()> onTap;        // Quick press (released before the long press time)
    std::function<void()> onLongPress;  // Held for longPressSeconds
    std::function<void()> onTouchLongPress;  // Held on the screen (not pressed by a Push 2); if none, onLongPress
    std::function<void()> onRightClick;      // A right click (or control-click) with the mouse: as a long press on the screen
    std::function<void (bool)> onPressedChanged;
    /** Dragged (vertically, more than a few pixels): no tap or long press then. The distance from where it was pressed,
        and whether the drag ends (e.g. to scroll what the button is part of). */
    std::function<void (float deltaY, bool ended)> onDragged;

    /** A small text at the bottom right (e.g. a scene's length), and a bar at the bottom (0..1, -1: none). */
    void setBadge (const juce::String& text) { if (text != badge) { badge = text; repaint(); } }
    void setProgress (float newProgress) { if (std::abs (newProgress - progress) > 0.002f) { progress = newProgress; repaint(); } }

    void setLabel (const juce::String& newLabel) { if (newLabel != label) { label = newLabel; repaint(); } }
    const juce::String& getLabel() const { return label; }
    void setLed (juce::Colour newColour, bool shouldPulse = false);
    void setLabelColour (juce::Colour colour) { if (colour != labelColour) { labelColour = colour; repaint(); } }
    void setIcon (Icon newIcon) { if (newIcon != icon) { icon = newIcon; repaint(); } }
    static void drawIcon (juce::Graphics& g, Icon icon, juce::Rectangle<float> area, juce::Colour colour);
    void setEnabledLook (bool enabled) { if (enabled != enabledLook) { enabledLook = enabled; repaint(); } }
    bool isPressed() const { return pressed; }

    /** Presses and releases it as a touch would (e.g. the same button of a Push 2). */
    void press (bool byTouch = false);
    void release();
    /** Releases it without a tap or long press (e.g. the touch became a scroll). */
    void cancelPress();
    /** Pressed (or last pressed) on the screen, not by a Push 2. */
    bool isPressedByTouch() const { return pressedByTouch; }
    /** Its LED (what a Push 2 button mirrors). */
    juce::Colour getLed() const { return led.value_or (ShepherdColours::control); }
    bool isPulsing() const { return pulse; }

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

    static constexpr double longPressSeconds = 0.5;

private:
    void timerCallback() override;
    juce::String label;
    Icon icon = Icon::none;
    std::optional<juce::Colour> led;
    juce::Colour labelColour = ShepherdColours::white;
    bool pulse = false, pressed = false, longPressTriggered = false, enabledLook = true, pressedByTouch = false, rightClicked = false;
    bool dragging = false;
    double pressTime = 0.0;
    juce::String badge;
    float progress = -1.0f;
};


/** A track's button: its name and output, all in the track colour except the selected one (black, with the
    track colour for the text and the frame). A dot shows that the track monitors its input. */
class TrackButton : public juce::Component,
                    private juce::Timer
{
public:
    std::function<void()> onTap, onLongPress;
    std::function<void()> onTouchLongPress;  // Held on the screen (not pressed by a Push 2); if none, onLongPress
    std::function<void()> onRightClick;      // A right click (or control-click) with the mouse

    void setTrack (const juce::String& newName, const juce::String& newOutput, juce::Colour newColour, bool isSelected, bool isMonitoring);
    /** Recording in one of its clips: a red frame (glowing while cued to record, or freezing a clip: blue), and the
        progress of the recording (0..1, -1: none, if it has no end) as a bar at the bottom. The bar starts at
        progressStart (0..1) and wraps at the end (a freeze that started in the middle of the clip). */
    enum class Recording { none, cued, recording, freezing };
    void setRecording (Recording newRecording, float newProgress, float newProgressStart = 0.0f);

    /** Presses and releases it as a touch would (e.g. the same button of a Push 2). */
    void press();
    void release (bool tap = true);
    void cancelPress() { longPressTriggered = true; release (false); }
    juce::Colour getColour() const { return colour; }
    bool isSelected() const { return selected; }

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    juce::String name, output;
    juce::Colour colour = ShepherdColours::orange;
    Recording recording = Recording::none;
    float progress = -1.0f, progressStart = 0.0f;
    bool selected = false, monitoring = false, pressed = false, longPressTriggered = false, pressedByTouch = false, rightClicked = false;
    double pressTime = 0.0;
};


/** Cancels the press of a button when the touch scrolls what it is in: if the button moves on the screen while it is
    pressed (a viewport or a list scrolled by dragging), it is released without a tap. One global mouse listener for
    all buttons (juce::Button, LedButton, TrackButton); install one for the window. */
/** A viewport that scrolls as the clip editor does with a wheel or a trackpad: wheelPixels per unit of the delta (a
    juce::Viewport scrolls 14 single steps per unit, too fast on a trackpad). With only one direction to scroll, both
    of the wheel's move it. */
class SmoothViewport : public juce::Viewport
{
public:
    static constexpr float wheelPixels = 200.0f;

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        const bool horizontal = canScrollHorizontally(), vertical = canScrollVertically();
        if (! horizontal && ! vertical)
        {
            juce::Component::mouseWheelMove (e, wheel);  // To the parent
            return;
        }
        auto delta = next (wheel);
        if (! vertical)
            delta = { delta.x != 0.0f ? delta.x : delta.y, 0.0f };
        else if (! horizontal)
            delta = { 0.0f, delta.y != 0.0f ? delta.y : delta.x };
        remainder += delta * wheelPixels;
        const juce::Point<int> pixels ((int) remainder.x, (int) remainder.y);  // Towards zero; the rest adds up
        remainder -= pixels.toFloat();
        if (! pixels.isOrigin())
            setViewPosition (getViewPosition() - pixels);
    }

private:
    juce::Point<float> next (const juce::MouseWheelDetails& wheel)
    {
       #if JUCE_IOS
        // iPad trackpads give the gesture's total so far: a new gesture (after a pause, near zero again) or the same one
        const juce::Point<float> newTotal { wheel.deltaX, wheel.deltaY };
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (now - lastTime > 150.0 && newTotal.getDistanceFrom (total) > newTotal.getDistanceFromOrigin())
            total = {};
        lastTime = now;
        const auto delta = newTotal - total;
        total = newTotal;
        return delta;
       #else
        return { wheel.deltaX, wheel.deltaY };
       #endif
    }

    juce::Point<float> remainder, total;
    double lastTime = 0.0;
};

/** A list that scrolls as SmoothViewport does (a juce::ListBox scrolls 14 rows per unit of a wheel's delta): its
    viewport's step, which the list sets to a row when it is resized, is set again. */
class SmoothListBox : public juce::ListBox
{
public:
    using juce::ListBox::ListBox;
    void resized() override
    {
        juce::ListBox::resized();
        getViewport()->setSingleStepSizes (20, juce::roundToInt (SmoothViewport::wheelPixels / 14.0f));  // (14 steps per unit)
    }
};

class ScrollTapGuard : private juce::MouseListener
{
public:
    ScrollTapGuard() { juce::Desktop::getInstance().addGlobalMouseListener (this); }
    ~ScrollTapGuard() override { juce::Desktop::getInstance().removeGlobalMouseListener (this); }

private:
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    struct Press { juce::Component::SafePointer<juce::Component> component; juce::Point<int> screenPosition; bool cancelled = false; };
    std::map<int, Press> presses;  // By touch (mouse source index)
};


/** A panel that slides up from the bottom of the window (clip editor, track panel). While it is open it can take
    over the knobs and the display. */
class BottomSheet : public juce::Component
{
public:
    std::function<void()> onClose;
    std::function<void (const juce::String&)> notify;

    /** Called at 30 Hz while the sheet is open. */
    virtual void update() = 0;

    /** What the knobs do while the sheet is open (nothing: they keep their function). */
    virtual bool usesKnobs() const { return false; }
    virtual std::array<PushDisplay::KnobInfo, 8> getKnobs() { return {}; }
    virtual void knobIncrement (int /*knob*/, int /*increment*/) {}
    virtual void knobTapped (int /*knob*/) {}

    /** The buttons of the sheet that a Push 2's upper row presses (below the encoders; nullptr: none). */
    virtual std::array<LedButton*, 8> getUpperRowButtons() { return {}; }

    /** A sheet can use a Push 2's pads (e.g. the clip editor's step editor). Rows from the top. */
    struct PadLed { juce::Colour colour = ShepherdColours::black; bool pulse = false; };
    virtual bool usesPads() const { return false; }
    virtual std::array<std::array<PadLed, 8>, 8> getPads() { return {}; }  // [row][column]
    virtual void padPressed (int /*column*/, int /*row*/, int /*velocity*/, bool /*longPress*/) {}
    /** Up/Down/Left/Right (dx, dy: -1, 0 or 1). Returns false if the sheet doesn't use them. */
    virtual bool arrowPressed (int /*dx*/, int /*dy*/, bool /*shift*/) { return false; }
    /** Page left/right (-1 or 1), a Push 3's jog wheel turned (increment) and pressed: false if the sheet doesn't
        use them. */
    virtual bool pagePressed (int /*direction*/) { return false; }
    virtual bool usesPageButtons() const { return false; }
    virtual bool jogIncrement (int /*increment*/) { return false; }
    virtual bool jogPressed() { return false; }
    /** A sheet's button for one of a Push 2's buttons ("double", "quantize", "delete", "record", "clip"), if any. */
    virtual LedButton* getPushActionButton (const juce::String& /*name*/) { return nullptr; }

    /** Expanded: the sheet goes up to right below the track buttons (as tall as the keyboard's Grid). Call
        onLayoutChanged when it changes. */
    virtual bool isExpanded() const { return false; }
    std::function<void()> onLayoutChanged;

    /** Draws on the Push display, after the knobs (e.g. an audio clip's waveform), and whether it moves by itself. */
    virtual void drawPushDisplay (juce::Graphics& /*g*/) {}
    virtual bool isPushDisplayAnimating() const { return false; }

    /** Whether a Push 2 is connected (e.g. to show what its pads show). */
    void setPushConnected (bool connected) { if (connected != pushConnected) { pushConnected = connected; repaint(); } }

    void paint (juce::Graphics& g) override
    {
        g.setColour (ShepherdColours::panel.darker (0.3f));
        g.fillRoundedRectangle (getLocalBounds().toFloat().withTrimmedBottom (-8.0f), 10.0f);
        g.setColour (ShepherdColours::control);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f).withTrimmedBottom (-8.0f), 10.0f, 1.0f);
    }

protected:
    bool pushConnected = false;
};


/** A label that can be tapped. */
/** The session's title: its number (bold, with a dot if modified) followed by its name (dimmer), wrapped on up to
    two lines (smaller if it doesn't fit). Tap: onTap. */
/** The app's name ("Shepherd" in Futura, as wide as the component) above the Rita & Aurora hens. Tap: onTap. */
class ShepherdLogo : public juce::Component
{
public:
    explicit ShepherdLogo (juce::Image hensToUse) : hens (hensToUse) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    std::function<void()> onTap;
    /** The height of the name for a width. */
    static float nameHeight (float width) { return width * 0.19f; }
    static constexpr float gap = 5.0f;  // Between the name and the hens

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();
        const float alpha = isMouseButtonDown() ? 0.6f : 1.0f;
        auto nameArea = area.removeFromTop (nameHeight (area.getWidth()));
        // The font size that makes the name 72% as wide as the component
        auto font = juce::Font (juce::FontOptions ("Futura", 20.0f, juce::Font::plain));
        const float width = juce::GlyphArrangement::getStringWidth (font, "Shepherd");
        if (width > 0.0f)
            font = font.withHeight (20.0f * nameArea.getWidth() * 0.72f / width);
        g.setFont (font);
        g.setColour (ShepherdColours::white.withAlpha (alpha));
        g.drawText ("Shepherd", nameArea, juce::Justification::centred, false);
        area.removeFromTop (gap);
        if (hens.isValid())
        {
            g.setOpacity (0.85f * alpha);
            g.drawImage (hens, area.reduced (0.0f, 2.0f), juce::RectanglePlacement::centred);
        }
    }
    void mouseDown (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        repaint();
        if (getLocalBounds().contains (e.getPosition()) && onTap)
            onTap();
    }

private:
    juce::Image hens;
};

/** The app's load, small and on one line: the CPU of the audio processing (a bar and its percentage, red when high) and
    the memory the app uses. Updated twice a second. */
class LoadMeter : public juce::Component,
                  private juce::Timer
{
public:
    LoadMeter() { setInterceptsMouseClicks (false, false); startTimerHz (2); }
    std::function<double()> getCpu;  // 0..1
    /** The memory the app uses (as the system counts it), in bytes (0 if unknown). */
    static juce::int64 getMemoryUsage();
    void paint (juce::Graphics& g) override;

private:
    void timerCallback() override;
    float cpu = 0.0f;
    juce::int64 memory = 0;
};

class SessionTitle : public juce::Component
{
public:
    std::function<void()> onTap;
    void setTitle (const juce::String& newNumber, const juce::String& newName)
    {
        if (newNumber == number && newName == name)
            return;
        number = newNumber;
        name = newName;
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat().withTrimmedLeft (2.0f);
        for (float size = 13.0f; size >= 8.0f; size -= 1.0f)
        {
            juce::AttributedString text;
            text.setWordWrap (juce::AttributedString::byWord);
            text.setJustification (juce::Justification::centredLeft);
            text.append (number, juce::Font (juce::FontOptions (size, juce::Font::bold)), ShepherdColours::white);
            if (name.isNotEmpty())
                text.append (" " + name, juce::Font (juce::FontOptions (size)), ShepherdColours::dimText);
            juce::TextLayout layout;
            layout.createLayout (text, area.getWidth());
            if ((layout.getNumLines() <= 2 && layout.getHeight() <= area.getHeight()) || size <= 8.0f)
            {
                layout.draw (g, area.withSizeKeepingCentre (area.getWidth(), juce::jmin (area.getHeight(), layout.getHeight())));
                return;
            }
        }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (onTap && getLocalBounds().contains (e.getPosition()))
            onTap();
    }

private:
    juce::String number, name;
};

/** A combo box whose open list jumps to the first item that starts with what is typed (a pause of a second starts
    again; "_" is a space). With a keyboard: the iPad without one just scrolls the list. */
class TypeAheadComboBox : public juce::ComboBox,
                          private juce::KeyListener
{
public:
    ~TypeAheadComboBox() override
    {
        if (menuWindow != nullptr)
            menuWindow->removeKeyListener (this);
    }

    void showPopup() override
    {
        juce::ComboBox::showPopup();
        typed.clear();
        // The list's window (a pop-up menu shown now), which gets the keys while it is open
        auto& desktop = juce::Desktop::getInstance();
        for (int i = desktop.getNumComponents(); --i >= 0;)
            if (auto* window = desktop.getComponent (i))
                if (auto* handler = window->getAccessibilityHandler(); handler != nullptr && window->isShowing()
                    && handler->getRole() == juce::AccessibilityRole::popupMenu && window != menuWindow.getComponent())
                {
                    if (menuWindow != nullptr)
                        menuWindow->removeKeyListener (this);
                    menuWindow = window;
                    window->addKeyListener (this);
                    break;
                }
    }

private:
    bool keyPressed (const juce::KeyPress& key, juce::Component* window) override
    {
        auto c = key.getTextCharacter();
        const auto modifiers = key.getModifiers();
        if (c < ' ' || modifiers.isCommandDown() || modifiers.isCtrlDown() || modifiers.isAltDown())
            return false;
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (now - lastKeyTime > 1000.0)
            typed.clear();
        lastKeyTime = now;
        if (c == ' ' && typed.isEmpty())
            return false;  // Space picks the highlighted item
        typed << juce::String::charToString (c == '_' ? (juce::juce_wchar) ' ' : c);
        // The first item starting with it (else containing it)
        juce::Component* starts = nullptr;
        juce::Component* contains = nullptr;
        std::function<void (juce::Component&)> search = [&] (juce::Component& parent)
        {
            for (auto* child : parent.getChildren())
            {
                if (auto* handler = child->getAccessibilityHandler(); handler != nullptr
                    && handler->getRole() == juce::AccessibilityRole::menuItem)
                {
                    const auto title = handler->getTitle();
                    if (starts == nullptr && title.startsWithIgnoreCase (typed))
                        starts = child;
                    if (contains == nullptr && title.containsIgnoreCase (typed))
                        contains = child;
                }
                search (*child);
            }
        };
        search (*window);
        if (auto* item = starts != nullptr ? starts : contains)
        {
            if (auto* handler = item->getAccessibilityHandler())
                handler->getActions().invoke (juce::AccessibilityActionType::focus);  // Highlights it
            // Scrolls the list (as the mouse wheel does) to show it a third of the way down, if it is out of view
            const auto area = window->getLocalArea (item, item->getLocalBounds());
            const int margin = 32;
            if (area.getY() < margin || area.getBottom() > window->getHeight() - margin)
            {
                const int delta = area.getY() - window->getHeight() / 3;
                juce::MouseWheelDetails wheel { 0.0f, (float) -delta / 240.0f, false, false, false };  // A menu scrolls 240 px per unit
                const auto now = juce::Time::getCurrentTime();
                window->mouseWheelMove (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), {}, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                                          window, window, now, {}, now, 0, false), wheel);
            }
        }
        return true;
    }

    juce::Component::SafePointer<juce::Component> menuWindow;
    juce::String typed;
    double lastKeyTime = 0.0;
};

class TappableLabel : public juce::Label
{
public:
    std::function<void()> onTap;
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (onTap && getLocalBounds().contains (e.getPosition()))
            onTap();
    }
};


/** A short message over the UI (e.g. "Saved session 3"), fading out after a few seconds. It doesn't take touches. */
class Toast : public juce::Component,
              private juce::Timer
{
public:
    Toast() { setInterceptsMouseClicks (false, false); setVisible (false); }

    /** Shows a text (sticky: until hide or another text is shown). */
    void show (const juce::String& newText, bool sticky = false)
    {
        text = newText;
        isSticky = sticky;
        shownTime = juce::Time::getMillisecondCounterHiRes() * 0.001;
        setAlpha (1.0f);
        setVisible (true);
        toFront (false);
        if (lastArea.isEmpty() && getParentComponent() != nullptr)
            layOut (getParentComponent()->getLocalBounds());
        else
            layOut ({});
        repaint();
        startTimerHz (30);
    }

    /** Hides it now (e.g. when what it said is over). */
    void hide() { stopTimer(); setVisible (false); }
    /** Hides it if it shows this text. */
    void hide (const juce::String& shownText) { if (text == shownText) hide(); }

    /** Places it at the top centre of an area (its width follows the text). */
    void layOut (juce::Rectangle<int> area)
    {
        area = lastArea = area.isEmpty() ? lastArea : area;
        const auto font = juce::Font (juce::FontOptions (17.0f, juce::Font::bold));
        const int width = juce::jmin (area.getWidth() - 20, juce::GlyphArrangement::getStringWidthInt (font, text) + 48);
        setBounds (juce::Rectangle<int> (width, 44).withCentre ({ area.getCentreX(), area.getY() + 34 }));
    }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.85f));
        g.fillRoundedRectangle (bounds, 10.0f);
        g.setColour (ShepherdColours::grayLight.withAlpha (0.6f));
        g.drawRoundedRectangle (bounds, 10.0f, 1.0f);
        g.setColour (ShepherdColours::white);
        g.setFont (juce::Font (juce::FontOptions (17.0f, juce::Font::bold)));
        g.drawText (text, getLocalBounds().reduced (16, 0), juce::Justification::centred, true);
    }

private:
    void timerCallback() override
    {
        if (isSticky)
            return;
        const double elapsed = juce::Time::getMillisecondCounterHiRes() * 0.001 - shownTime;
        if (elapsed >= visibleSeconds)
        {
            stopTimer();
            setVisible (false);
            return;
        }
        // Fades out in the last second
        setAlpha ((float) juce::jlimit (0.0, 1.0, visibleSeconds - elapsed));
    }

    static constexpr double visibleSeconds = 3.0;
    juce::String text;
    double shownTime = 0.0;
    bool isSticky = false;
    juce::Rectangle<int> lastArea;
};


/** A stereo level meter (dB scale, -60 to +6 dB). */
class LevelMeter : public juce::Component
{
public:
    void setLevels (float left, float right)
    {
        levels[0] = juce::jmax (left, levels[0] * 0.8f);
        levels[1] = juce::jmax (right, levels[1] * 0.8f);
        for (int c = 0; c < 2; ++c)
        {
            if (levels[(size_t) c] >= holds[(size_t) c]) { holds[(size_t) c] = levels[(size_t) c]; holdTicks[(size_t) c] = 30; }
            else if (--holdTicks[(size_t) c] <= 0) holds[(size_t) c] *= 0.9f;
        }
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        const float barWidth = (b.getWidth() - 4.0f) / 2.0f;
        auto proportion = [] (float level)
        {
            const float db = juce::Decibels::gainToDecibels (level, -60.0f);
            return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f);
        };
        for (int c = 0; c < 2; ++c)
        {
            const auto bar = juce::Rectangle<float> (b.getX() + (float) c * (barWidth + 4.0f), b.getY(), barWidth, b.getHeight());
            g.setColour (ShepherdColours::black);
            g.fillRoundedRectangle (bar, 2.0f);
            const float h = bar.getHeight() * proportion (levels[(size_t) c]);
            juce::ColourGradient gradient (ShepherdColours::green, bar.getX(), bar.getBottom(), ShepherdColours::red, bar.getX(), bar.getY(), false);
            gradient.addColour (0.75, ShepherdColours::yellow);
            g.setGradientFill (gradient);
            g.fillRect (bar.withTop (bar.getBottom() - h));
            const float holdY = bar.getBottom() - bar.getHeight() * proportion (holds[(size_t) c]);
            g.setColour (holds[(size_t) c] >= 1.0f ? ShepherdColours::red : ShepherdColours::white);
            g.fillRect (bar.getX(), holdY, bar.getWidth(), 2.0f);
        }
        // 0 dB mark
        g.setColour (ShepherdColours::white.withAlpha (0.5f));
        const float zeroY = b.getBottom() - b.getHeight() * (60.0f / 66.0f);
        g.drawHorizontalLine ((int) zeroY, b.getX(), b.getRight());
    }

private:
    std::array<float, 2> levels { 0.0f, 0.0f }, holds { 0.0f, 0.0f };
    std::array<int, 2> holdTicks { 0, 0 };
};
