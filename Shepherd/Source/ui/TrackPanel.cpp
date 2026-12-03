/*
  ==============================================================================

    TrackPanel.cpp

  ==============================================================================
*/

#include "TrackPanel.h"
#include "FxVisualizations.h"

//==============================================================================
// FloatingPanel

/** The bottom-right corner of a floating panel: drag it to resize the panel (mouse or touch). */
class FloatingPanel::ResizeCorner : public juce::Component
{
public:
    explicit ResizeCorner (FloatingPanel& ownerToUse) : owner (ownerToUse) { setMouseCursor (juce::MouseCursor::BottomRightCornerResizeCursor); }

    void paint (juce::Graphics& g) override
    {
        g.setColour (ShepherdColours::grayLight.withAlpha (0.8f));
        const auto b = getLocalBounds().toFloat().reduced (4.0f);
        for (float i = 0.0f; i < 3.0f; i += 1.0f)
        {
            const float offset = i * b.getWidth() / 3.0f;
            g.drawLine (b.getX() + offset, b.getBottom(), b.getRight(), b.getY() + offset, 1.5f);
        }
    }
    void mouseDown (const juce::MouseEvent&) override { startSize = owner.getBounds().getBottomRight() - owner.getPosition(); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        owner.resizeByUser (startSize.x + e.getDistanceFromDragStartX(), startSize.y + e.getDistanceFromDragStartY());
    }

private:
    FloatingPanel& owner;
    juce::Point<int> startSize;
};

FloatingPanel::FloatingPanel (const juce::String& titleToUse, std::unique_ptr<juce::Component> contentToUse, std::shared_ptr<PluginSlot> slotToKeep)
    : title (titleToUse), slot (std::move (slotToKeep)), content (std::move (contentToUse))
{
    viewport.setViewedComponent (content.get(), false);
    viewport.setScrollBarsShown (true, true);
    content->addComponentListener (this);
    addAndMakeVisible (viewport);
    closeButton.onTap = [this] { if (onClose) onClose(); };
    addAndMakeVisible (closeButton);
    resizeCorner = std::make_unique<ResizeCorner> (*this);
    addAndMakeVisible (*resizeCorner);
}

FloatingPanel::~FloatingPanel()
{
    // The content (a plugin's editor) goes before the plugin
    content->removeComponentListener (this);
    viewport.setViewedComponent (nullptr, false);
    content.reset();
}

void FloatingPanel::fitToContent (bool centre)
{
    auto* parent = getParentComponent();
    if (parent == nullptr || content == nullptr)
        return;
    fitting = true;
    const auto limits = parent->getLocalBounds().reduced (10);
    // Opened at most at 80% of the window; resized by the user, up to all of it
    const auto maximum = sizedByUser ? limits.withZeroOrigin()
                                     : parent->getLocalBounds().toFloat().getProportion (juce::Rectangle<float> (0.0f, 0.0f, 0.8f, 0.8f)).toNearestInt();
    if (auto* editor = dynamic_cast<juce::AudioProcessorEditor*> (content.get()))
        // Plugin UIs are native views that a viewport does not clip: make them fit (AUv3 views adapt to their size)
        if (editor->getWidth() > maximum.getWidth() - 12 || editor->getHeight() > maximum.getHeight() - titleHeight - 12)
            editor->setSize (juce::jmin (editor->getWidth(), maximum.getWidth() - 12), juce::jmin (editor->getHeight(), maximum.getHeight() - titleHeight - 12));
    const int width = juce::jlimit (200, maximum.getWidth(), content->getWidth() + 12);
    const int height = juce::jlimit (120, maximum.getHeight(), content->getHeight() + titleHeight + 12);
    if (centre)
        setBounds (juce::Rectangle<int> (width, height).withCentre (limits.getCentre()));
    else
        setBounds (getBounds().withSize (width, height).constrainedWithin (limits));
    fitting = false;
}

void FloatingPanel::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.fillRoundedRectangle (bounds, 8.0f);
    g.setColour (ShepherdColours::panel.brighter (0.05f));
    g.fillRoundedRectangle (bounds.reduced (1.0f), 8.0f);
    g.setColour (ShepherdColours::control.brighter (0.3f));
    g.drawRoundedRectangle (bounds.reduced (1.0f), 8.0f, 1.0f);
    g.setColour (ShepherdColours::white);
    g.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
    g.drawText (title, getLocalBounds().removeFromTop (titleHeight).reduced (12, 0), juce::Justification::centredLeft, true);
}

void FloatingPanel::resized()
{
    auto b = getLocalBounds().reduced (6);
    auto top = b.removeFromTop (titleHeight - 6);
    closeButton.setBounds (top.removeFromRight (70).reduced (0, 1));
    b.removeFromTop (6);
    viewport.setBounds (b.withTrimmedBottom (16));  // Not under the corner (native plugin views would cover it)
    resizeCorner->setBounds (getLocalBounds().removeFromBottom (22).removeFromRight (22));
    resizeCorner->toFront (false);
}

void FloatingPanel::resizeByUser (int width, int height)
{
    auto* parent = getParentComponent();
    if (parent == nullptr || content == nullptr)
        return;
    sizedByUser = true;
    const auto limits = parent->getLocalBounds().reduced (10);
    width = juce::jlimit (200, juce::jmax (200, limits.getRight() - getX()), width);
    height = juce::jlimit (120, juce::jmax (120, limits.getBottom() - getY()), height);
    int contentWidth = width - 12, contentHeight = height - titleHeight - 12;
    if (auto* editor = dynamic_cast<juce::AudioProcessorEditor*> (content.get()))
    {
        if (auto* constrainer = editor->getConstrainer())
        {
            contentWidth = juce::jlimit (constrainer->getMinimumWidth(), juce::jmax (constrainer->getMinimumWidth(), constrainer->getMaximumWidth()), contentWidth);
            contentHeight = juce::jlimit (constrainer->getMinimumHeight(), juce::jmax (constrainer->getMinimumHeight(), constrainer->getMaximumHeight()), contentHeight);
        }
    }
    // Plugin UIs (native views) take the new size, or keep theirs if they can't change it: the panel fits what they take
    content->setSize (juce::jmax (40, contentWidth), juce::jmax (40, contentHeight));
    fitToContent (false);
}

void FloatingPanel::mouseDown (const juce::MouseEvent& e)
{
    toFront (false);
    dragger.startDraggingComponent (this, e);
}

void FloatingPanel::mouseDrag (const juce::MouseEvent& e)
{
    dragger.dragComponent (this, e, nullptr);
    if (auto* parent = getParentComponent())
        setBounds (getBounds().constrainedWithin (parent->getLocalBounds()));
}

void FloatingPanel::componentMovedOrResized (juce::Component&, bool, bool wasResized)
{
    if (wasResized && ! fitting)
        fitToContent (false);
}

//==============================================================================
// TrackPanel parts

/** A card of the track panel's row (source, effect, add effect): a title and its controls. */
class TrackPanel::Card : public juce::Component
{
public:
    Card (const juce::String& titleToUse, juce::Colour colourToUse, int widthToUse) : title (titleToUse), colour (colourToUse), width (widthToUse) {}

    template <typename ComponentType>
    ComponentType* add (std::unique_ptr<ComponentType> component)
    {
        auto* raw = component.get();
        addAndMakeVisible (*raw);
        items.add (component.release());
        return raw;
    }

    std::function<void (juce::Rectangle<int> body, juce::Rectangle<int> header)> layout;
    std::function<void()> refresh;  // Called at 30 Hz (values changed elsewhere, levels)
    int width = 200;
    bool dimmed = false;

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat().reduced (2.0f);
        g.setColour (ShepherdColours::panel);
        g.fillRoundedRectangle (bounds, 6.0f);
        g.setColour (colour.withAlpha (dimmed ? 0.3f : 0.9f));
        g.fillRoundedRectangle (bounds.withHeight (4.0f), 2.0f);
        g.setColour (dimmed ? ShepherdColours::dimText : ShepherdColours::white);
        g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
        // The title, left of the header's buttons (cut short if it doesn't fit)
        auto titleArea = getLocalBounds().reduced (10, 0).withTrimmedTop (8).withHeight (22);
        for (auto* child : getChildren())
            if (child->isVisible() && child->getY() < titleArea.getBottom() && child->getX() > titleArea.getX() + 20)
                titleArea.setRight (juce::jmin (titleArea.getRight(), child->getX() - 6));
        g.drawText (title, titleArea, juce::Justification::centredLeft, true);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (8, 6);
        auto header = b.removeFromTop (26).withTrimmedTop (2);
        b.removeFromTop (4);
        if (layout)
            layout (b, header);
    }

private:
    juce::String title;
    juce::Colour colour;
    juce::OwnedArray<juce::Component> items;
};

namespace
{
    constexpr int outputWidth = 150;  // The output section, on the right

    juce::String pluginLabel (const juce::PluginDescription& description)
    {
        return description.manufacturerName.isNotEmpty() ? description.manufacturerName + " - " + description.name : description.name;
    }

    std::unique_ptr<juce::Label> makeLabel (const juce::String& text, float size = 13.0f, juce::Colour colour = ShepherdColours::dimText)
    {
        auto label = std::make_unique<juce::Label> (juce::String(), text);
        label->setFont (juce::Font (juce::FontOptions (size)));
        label->setColour (juce::Label::textColourId, colour);
        label->setJustificationType (juce::Justification::centredLeft);
        label->setMinimumHorizontalScale (0.7f);
        label->setInterceptsMouseClicks (false, false);
        return label;
    }

    /** A menu item with a tick box that toggles without closing the menu. onToggle returns whether it changed. */
    class ParameterToggleItem : public juce::PopupMenu::CustomComponent
    {
    public:
        ParameterToggleItem (const juce::String& nameToUse, bool isOn, std::function<bool (bool)> onToggleToUse)
            : juce::PopupMenu::CustomComponent (false), name (nameToUse), on (isOn), onToggle (std::move (onToggleToUse)) {}

        void getIdealSize (int& idealWidth, int& idealHeight) override { idealWidth = 260; idealHeight = 30; }

        void paint (juce::Graphics& g) override
        {
            if (isItemHighlighted())
            {
                g.setColour (ShepherdColours::control);
                g.fillRect (getLocalBounds());
            }
            auto b = getLocalBounds().reduced (10, 0);
            const auto box = b.removeFromLeft (16).withSizeKeepingCentre (16, 16).toFloat();
            g.setColour (on ? ShepherdColours::white : ShepherdColours::dimText);
            g.drawRoundedRectangle (box, 3.0f, 1.5f);
            if (on)
                g.fillRoundedRectangle (box.reduced (4.0f), 1.5f);
            b.removeFromLeft (10);
            g.setColour (ShepherdColours::white);
            g.setFont (juce::Font (juce::FontOptions (14.0f)));
            g.drawText (name, b, juce::Justification::centredLeft, true);
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (getLocalBounds().contains (e.getPosition()) && onToggle && onToggle (! on))
            {
                on = ! on;
                repaint();
            }
        }

    private:
        juce::String name;
        bool on = false;
        std::function<bool (bool)> onToggle;
    };

    std::unique_ptr<LedButton> makeButton (const juce::String& text, std::function<void()> onTap)
    {
        auto button = std::make_unique<LedButton> (text);
        button->onTap = std::move (onTap);
        return button;
    }
}

//==============================================================================
// TrackPanel

TrackPanel::TrackPanel (Sequencer& sequencerToUse, TrackAudioEngine& engineToUse, int trackIndex, DeviceDefinitions* deviceDefinitionsToUse)
    : sequencer (sequencerToUse), engine (engineToUse), deviceDefinitions (deviceDefinitionsToUse), track (trackIndex)
{
    const auto colour = ShepherdColours::trackColour (track);
    lookAndFeel = std::make_unique<ShepherdLookAndFeel> (juce::LookAndFeel_V4::getMidnightColourScheme());
    lookAndFeel->setColour (juce::Slider::rotarySliderFillColourId, colour);
    lookAndFeel->setColour (juce::Slider::rotarySliderOutlineColourId, ShepherdColours::control);
    lookAndFeel->setColour (juce::Slider::thumbColourId, ShepherdColours::white);
    lookAndFeel->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    lookAndFeel->setColour (juce::Slider::textBoxTextColourId, ShepherdColours::white);
    lookAndFeel->setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    lookAndFeel->setColour (juce::Slider::textBoxHighlightColourId, colour.withAlpha (0.4f));
    lookAndFeel->setColour (juce::ComboBox::backgroundColourId, ShepherdColours::control);
    lookAndFeel->setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    lookAndFeel->setColour (juce::PopupMenu::highlightedBackgroundColourId, colour.darker (0.3f));
    lookAndFeel->setColour (juce::PopupMenu::textColourId, ShepherdColours::white);
    lookAndFeel->setColour (juce::PopupMenu::highlightedTextColourId, ShepherdColours::white);
    lookAndFeel->setColour (juce::ComboBox::textColourId, ShepherdColours::white);
    lookAndFeel->setColour (juce::ComboBox::arrowColourId, ShepherdColours::white);
    setLookAndFeel (lookAndFeel.get());

    closeButton.onTap = [this] { if (onClose) onClose(); };
    addAndMakeVisible (closeButton);

    viewport.setViewedComponent (&cardsHolder, false);
    viewport.setScrollBarsShown (false, true, false, true);
    viewport.setScrollBarThickness (6);
    addAndMakeVisible (viewport);

    gainSlider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    gainSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    gainSlider.setRange (-60.0, 12.0, 0.1);
    gainSlider.setSkewFactorFromMidPoint (-12.0);
    gainSlider.setDoubleClickReturnValue (true, 0.0);
    gainSlider.setValue ((float) engine.getTrackAudioState (track, false).getProperty (TrackAudioIDs::gain, 0.0f), juce::dontSendNotification);
    gainSlider.addListener (this);
    addAndMakeVisible (gainSlider);
    panSlider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    panSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    panSlider.setRange (-1.0, 1.0, 0.02);
    panSlider.setDoubleClickReturnValue (true, 0.0);
    panSlider.getProperties().set ("bipolar", true);  // Filled from the centre
    panSlider.setValue ((float) engine.getTrackAudioState (track, false).getProperty (TrackAudioIDs::pan, 0.0f), juce::dontSendNotification);
    panSlider.addListener (this);
    addAndMakeVisible (panSlider);
    for (auto* label : { &gainLabel, &panLabel })
    {
        label->setJustificationType (juce::Justification::centred);
        label->setColour (juce::Label::textColourId, ShepherdColours::white);
        label->setFont (juce::Font (juce::FontOptions (13.0f)));
        label->setInterceptsMouseClicks (false, false);
        addAndMakeVisible (*label);
    }
    muteButton.onTap = [this] { engine.setMute (track, ! (bool) engine.getTrackAudioState (track, false).getProperty (TrackAudioIDs::mute, false)); };
    soloButton.onTap = [this] { engine.setSolo (track, ! (bool) engine.getTrackAudioState (track, false).getProperty (TrackAudioIDs::solo, false)); };
    addAndMakeVisible (muteButton);
    addAndMakeVisible (soloButton);
    meter = std::make_unique<LevelMeter>();
    addAndMakeVisible (*meter);

    rebuildCards();
}

TrackPanel::~TrackPanel()
{
    cards.clear();
    retiredCards.clear();
    setLookAndFeel (nullptr);
}

juce::String TrackPanel::getStructureSignature() const
{
    // What makes the cards change (rebuilt when it changes)
    const auto trackState = ShepherdModel::getTracks (sequencer.getState())[(size_t) juce::jmax (0, track)];
    const auto audio = trackState.getChildWithName (TrackAudioIDs::TRACK_AUDIO);
    juce::String signature = audio.getProperty (TrackAudioIDs::source, "device").toString() + "|"
                           + juce::String (audio.getProperty (TrackAudioIDs::pluginDescription).toString().hashCode64()) + "|"
                           + audio.getProperty (TrackAudioIDs::audioInput).toString() + "|"
                           + trackState.getProperty (ShepherdIDs::outputHardwareDeviceName).toString() + "|"
                           + engine.getInputChannelNames().joinIntoString (",") + "|";
    if (auto slot = engine.getInstrumentSlot (track))
        signature << (slot->instance != nullptr ? "ok" : slot->loading ? "loading" : "error");
    if (deviceDefinitions != nullptr)
    {
        const auto device = trackState.getProperty (ShepherdIDs::outputHardwareDeviceName).toString();
        const auto view = deviceDefinitions->getView (device);
        signature << "|" << deviceDefinitions->forDevice (device).name << "/" << view.section << "/" << view.page << "/" << (int) deviceDefinitions->getAll().size();
    }
    for (const auto& effect : audio)
    {
        const auto uuid = effect.getProperty (TrackAudioIDs::uuid).toString();
        signature << "|" << uuid << ((bool) effect.getProperty (TrackAudioIDs::bypassed, false) ? "b" : "");
        if (auto slot = engine.getEffectPluginSlot (track, uuid))
            signature << (slot->instance != nullptr ? "ok" : slot->loading ? "loading" : "error");
    }
    return signature;
}

void TrackPanel::rebuildCards()
{
    structureSignature = getStructureSignature();
    const auto scroll = viewport.getViewPosition();
    retiredCards.clear();
    for (auto* card : cards)
        card->setVisible (false);
    retiredCards.swapWith (cards);
    const auto colour = ShepherdColours::trackColour (track);
    const auto trackState = ShepherdModel::getTracks (sequencer.getState())[(size_t) juce::jmax (0, track)];
    const auto trackUuid = trackState.getProperty (ShepherdIDs::uuid).toString();
    const auto audio = trackState.getChildWithName (TrackAudioIDs::TRACK_AUDIO);
    const auto source = audio.getProperty (TrackAudioIDs::source, "device").toString();
    const bool usePlugin = source == "plugin", useTestSynth = source == "synth";
    juce::Component::SafePointer<TrackPanel> safe (this);

    // Source ------------------------------------------------------------------------------------------------------
    {
        auto* card = cards.add (new Card ("SOURCE", colour, 310));
        std::vector<std::pair<juce::Slider*, juce::Label*>> parameterKnobs;  // Instrument plugin parameters or device CCs
        LedButton* parametersButton = nullptr;
        std::vector<juce::Component*> definitionRow;  // External device: its definition (above its CC knobs)
        juce::Component* sectionBox = nullptr;
        bool knobsBelow = false;  // Test Synth: its knobs below the rows (the card isn't wider)
        std::vector<std::pair<juce::Component*, juce::Component*>> rowButtons;  // A button at the right of a row (MPE)
        auto makeMpeButton = [&] (bool on, std::function<void()> toggle)
        {
            auto* button = card->add (makeButton ("MPE", std::move (toggle)));
            button->setLed (on ? colour.darker (0.2f) : ShepherdColours::control);
            button->setLabelColour (on ? ShepherdColours::black : ShepherdColours::white);
            return button;
        };
        auto* deviceButton = card->add (makeButton ("External device", [this] { engine.setSource (track, "device"); }));
        auto* pluginButton = card->add (makeButton ("Instrument plugin", [this] { engine.setSource (track, "plugin"); }));
        auto* synthButton = card->add (makeButton ("Test Synth", [this] { engine.setSource (track, "synth"); }));
        deviceButton->setLed (! usePlugin && ! useTestSynth ? colour.darker (0.2f) : ShepherdColours::control);
        pluginButton->setLed (usePlugin ? colour.darker (0.2f) : ShepherdColours::control);
        synthButton->setLed (useTestSynth ? colour.darker (0.2f) : ShepherdColours::control);
        std::vector<juce::Component*> rows;
        if (useTestSynth)
        {
            // Oscillator, filter and envelope: its parameters (MPE: a button, as for devices and plugins)
            auto* description = card->add (makeLabel ("Oscillator, low-pass filter (pressure opens it), envelope", 12.0f));
            rows.push_back (description);
            {
                const bool mpe = engine.getTestSynthParameter (track, "mpe") > 0.5f;
                rowButtons.push_back ({ description, makeMpeButton (mpe, [this, mpe]
                {
                    engine.setTestSynthParameter (track, "mpe", mpe ? 0.0f : 1.0f);
                    if (notify)
                        notify (juce::String ("Test Synth: ") + (mpe ? "standard MIDI" : "MPE"));
                    rebuildCards();
                }) });
            }
            for (const auto& spec : TestSynthSpec::getParameters())
            {
                if (spec.id == "mpe")
                    continue;
                auto* slider = card->add (std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow));
                slider->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
                slider->setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
                slider->setColour (juce::Slider::textBoxTextColourId, ShepherdColours::white);
                slider->setColour (juce::Slider::rotarySliderFillColourId, colour);
                slider->setColour (juce::Slider::rotarySliderOutlineColourId, ShepherdColours::control);
                slider->setTextBoxStyle (juce::Slider::TextBoxBelow, true, 76, 16);
                slider->setRange (spec.minimum, spec.maximum, spec.choices.isEmpty() ? 0.0 : 1.0);
                if (spec.isSkewed())
                    slider->setSkewFactorFromMidPoint (spec.centre);
                slider->textFromValueFunction = [spec] (double value) { return TestSynthSpec::valueText (spec, (float) value); };
                slider->setDoubleClickReturnValue (true, spec.defaultValue);
                slider->setValue (engine.getTestSynthParameter (track, spec.id), juce::dontSendNotification);
                slider->updateText();
                const auto id = spec.id;
                slider->onValueChange = [this, slider, id] { engine.setTestSynthParameter (track, id, (float) slider->getValue()); };
                auto* label = card->add (makeLabel (spec.name, 11.0f));
                label->setJustificationType (juce::Justification::centred);
                parameterKnobs.push_back ({ slider, label });
            }
            knobsBelow = true;
        }
        else if (! usePlugin)
        {
            // Output device (MIDI) and its audio inputs
            rows.push_back (card->add (makeLabel ("MIDI output device")));
            auto* devices = card->add (std::make_unique<juce::ComboBox>());
            juce::StringArray names;
            int midiChannel = -1;
            const auto current = trackState.getProperty (ShepherdIDs::outputHardwareDeviceName).toString();
            for (const auto& device : sequencer.getState().getChildWithName (ShepherdIDs::HARDWARE_DEVICES))
            {
                if ((int) device.getProperty (ShepherdIDs::type, -1) != HardwareDeviceType::output)
                    continue;
                const auto name = device.getProperty (ShepherdIDs::name).toString();
                names.add (name);
                devices->addItem (name, names.size());
                if (device.getProperty (ShepherdIDs::shortName).toString() == current || name == current)
                {
                    devices->setSelectedId (names.size(), juce::dontSendNotification);
                    midiChannel = device.getProperty (ShepherdIDs::midiChannel, -1);
                }
            }
            devices->onChange = [this, devices, names, trackUuid]
            {
                const auto name = names[devices->getSelectedId() - 1];
                juce::MessageManager::callAsync ([this, safe = juce::Component::SafePointer<TrackPanel> (this), name, trackUuid]
                {
                    if (safe != nullptr)
                        sequencer.performAction (ACTION_ADDRESS_TRACK_SET_HARDWARE_DEVICE, { trackUuid, name });
                });
            };
            rows.push_back (devices);
            // MPE or standard MIDI (a setting of the device, for all the tracks that play it; kept in hardwareDevices.json)
            if (current.isNotEmpty())
            {
                const bool mpe = sequencer.isOutputDeviceMpe (current);
                rowButtons.push_back ({ devices, makeMpeButton (mpe, [this, current, mpe]
                {
                    const bool saved = sequencer.setOutputDeviceMpe (current, ! mpe);
                    if (notify)
                        notify (current + ": " + (mpe ? "standard MIDI" : "MPE") + (saved ? juce::String() : juce::String (" (not saved in hardwareDevices.json)")));
                    rebuildCards();
                }) });
            }
            juce::String channelText;
            if (midiChannel > 0)
                channelText = sequencer.isOutputDeviceMpe (current)
                    ? (midiChannel == 16 ? "MPE upper zone (master channel 16, notes in 15 to 1)" : "MPE lower zone (master channel 1, notes in 2 to 16)")
                    : "MIDI channel " + juce::String (midiChannel);
            rows.push_back (card->add (makeLabel (channelText)));
            rows.push_back (card->add (makeLabel ("Audio input")));
            auto* inputs = card->add (std::make_unique<juce::ComboBox>());
            juce::StringArray values;
            const auto own = audio.getProperty (TrackAudioIDs::audioInput).toString();
            const auto deviceDefault = engine.getEffectiveAudioInput (track);
            values.add ("");
            inputs->addItem ("Device's (" + (own.isEmpty() && deviceDefault.isNotEmpty() ? deviceDefault : juce::String ("none")) + ")", 1);
            values.add ("none");
            inputs->addItem ("None", 2);
            const auto channelNames = engine.getInputChannelNames();
            for (int i = 0; i + 1 < channelNames.size(); i += 2)
            {
                values.add (juce::String (i + 1) + "-" + juce::String (i + 2));
                inputs->addItem ("Inputs " + values[values.size() - 1] + " (stereo)", values.size());
            }
            for (int i = 0; i < channelNames.size(); ++i)
            {
                values.add (juce::String (i + 1));
                inputs->addItem ("Input " + juce::String (i + 1) + " (" + channelNames[i] + ")", values.size());
            }
            inputs->setSelectedId (juce::jmax (1, values.indexOf (own) + 1), juce::dontSendNotification);
            inputs->onChange = [this, inputs, values]
            {
                const auto value = values[inputs->getSelectedId() - 1];
                juce::MessageManager::callAsync ([this, safe = juce::Component::SafePointer<TrackPanel> (this), value]
                {
                    if (safe != nullptr)
                        engine.setAudioInput (track, value);
                });
            };
            rows.push_back (inputs);
            if (channelNames.isEmpty())
                rows.push_back (card->add (makeLabel ("No audio inputs (see Setup > Audio settings)", 12.0f)));

            // The device's definition and the MIDI CCs of the page shown of its sections
            if (deviceDefinitions != nullptr && current.isNotEmpty() && midiChannel > 0)
            {
                const auto deviceName = current;
                const auto& definition = deviceDefinitions->forDevice (deviceName);
                auto* definitionBox = card->add (std::make_unique<juce::ComboBox>());
                definitionBox->addItem ("Generic (CC 0-127)", 1);
                juce::StringArray names;
                for (const auto& d : deviceDefinitions->getAll())
                {
                    names.add (d.name);
                    definitionBox->addItem (d.name + (d.controls.empty() ? " (no CCs)" : ""), names.size() + 1);
                }
                definitionBox->setSelectedId (definition.isGeneric() ? 1 : names.indexOf (definition.name) + 2, juce::dontSendNotification);
                definitionBox->setTooltip ("Device definition (" + deviceDefinitions->getFolder().getFullPathName() + ")");
                definitionBox->onChange = [this, definitionBox, names, deviceName]
                {
                    const int id = definitionBox->getSelectedId();
                    juce::MessageManager::callAsync ([this, safe = juce::Component::SafePointer<TrackPanel> (this), id, names, deviceName]
                    {
                        if (safe == nullptr)
                            return;
                        deviceDefinitions->assign (deviceName, id <= 1 ? juce::String() : names[id - 2]);
                        rebuildCards();
                    });
                };
                definitionRow.push_back (definitionBox);
                definitionRow.push_back (card->add (makeButton ("New", [this, deviceName] { createDeviceDefinition (deviceName); })));
               #if JUCE_MAC
                if (! definition.isGeneric())
                    definitionRow.push_back (card->add (makeButton ("Show", [file = definition.file] { file.revealToUser(); })));
               #endif

                // Sections and pages (8 controls each)
                if (! definition.sections.isEmpty())
                {
                    auto* sections = card->add (std::make_unique<juce::ComboBox>());
                    const auto view = deviceDefinitions->getView (deviceName);
                    for (int s = 0; s < definition.sections.size(); ++s)
                    {
                        const int pages = juce::jmax (1, ((int) definition.controlsInSection (definition.sections[s]).size() + 7) / 8);
                        for (int p = 0; p < pages; ++p)
                        {
                            sections->addItem (definition.sections[s] + (pages > 1 ? " (" + juce::String (p + 1) + "/" + juce::String (pages) + ")" : juce::String()), s * 100 + p + 1);
                            if (s == view.section && p == view.page)
                                sections->setSelectedId (s * 100 + p + 1, juce::dontSendNotification);
                        }
                    }
                    sections->onChange = [this, sections, deviceName]
                    {
                        const int id = sections->getSelectedId() - 1;
                        juce::MessageManager::callAsync ([this, safe = juce::Component::SafePointer<TrackPanel> (this), id, deviceName]
                        {
                            if (safe == nullptr)
                                return;
                            deviceDefinitions->setSection (deviceName, id / 100);
                            deviceDefinitions->changePage (deviceName, id % 100);
                            rebuildCards();
                        });
                    };
                    sectionBox = sections;
                }
                for (const auto* control : deviceDefinitions->getPageControls (deviceName))
                {
                    auto* slider = card->add (std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow));
                    slider->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
                    slider->setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
                    slider->setColour (juce::Slider::textBoxTextColourId, ShepherdColours::white);
                    slider->setColour (juce::Slider::rotarySliderFillColourId, colour);
                    slider->setColour (juce::Slider::rotarySliderOutlineColourId, ShepherdColours::control);
                    slider->setTextBoxStyle (juce::Slider::TextBoxBelow, true, 76, 16);
                    slider->setRange (0.0, 127.0, 1.0);
                    slider->getProperties().set ("cc", control->cc);
                    slider->textFromValueFunction = [labels = control->valueLabels] (double value)
                    {
                        const auto it = labels.find (juce::roundToInt (value));
                        return it != labels.end() ? it->second : juce::String (juce::roundToInt (value));
                    };
                    slider->setValue (deviceDefinitions->getValue (deviceName, control->cc), juce::dontSendNotification);
                    slider->updateText();
                    slider->onValueChange = [this, slider, deviceName, cc = control->cc] { deviceDefinitions->sendValue (deviceName, cc, juce::roundToInt (slider->getValue())); };
                    // Tap the name to rename the control (in the definition's file)
                    auto* label = card->add (std::make_unique<TappableLabel>());
                    label->setText (control->name + " (" + juce::String (control->cc) + ")", juce::dontSendNotification);
                    label->setFont (juce::Font (juce::FontOptions (11.0f)));
                    label->setColour (juce::Label::textColourId, ShepherdColours::dimText);
                    label->setMinimumHorizontalScale (0.7f);
                    label->setJustificationType (juce::Justification::centred);
                    label->setTooltip ("Tap to rename");
                    label->onTap = [this, deviceName, section = control->section, cc = control->cc, name = control->name, generic = definition.isGeneric()]
                    {
                        if (generic)
                        {
                            if (notify)
                                notify ("Create a device definition (New) to name its controls");
                            return;
                        }
                        renameControl (deviceName, section, cc, name);
                    };
                    parameterKnobs.push_back ({ slider, label });
                }
                card->width = 310 + 4 * 84 + 6;
                card->refresh = [this, parameterKnobs, deviceName]
                {
                    // Values sent elsewhere (the Push 2 encoders)
                    for (const auto& [slider, label] : parameterKnobs)
                    {
                        juce::ignoreUnused (label);
                        const int value = deviceDefinitions->getValue (deviceName, (int) slider->getProperties()["cc"]);
                        if (! slider->isMouseButtonDown() && juce::roundToInt (slider->getValue()) != value)
                            slider->setValue (value, juce::dontSendNotification);
                    }
                };
            }
        }
        else
        {
            // Instrument plugin
            rows.push_back (card->add (makeLabel ("Instrument (Audio Unit / AUv3)")));
            auto* plugins = card->add (std::make_unique<juce::ComboBox>());
            const auto& available = engine.getInstrumentPlugins();
            plugins->setTextWhenNothingSelected ("Choose an instrument");
            plugins->setTextWhenNoChoicesAvailable ("No instrument plugins found");
            const auto description = audio.getProperty (TrackAudioIDs::pluginDescription).toString();
            for (int i = 0; i < (int) available.size(); ++i)
            {
                plugins->addItem (pluginLabel (available[(size_t) i]), i + 1);
                if (description.contains (available[(size_t) i].fileOrIdentifier))
                    plugins->setSelectedId (i + 1, juce::dontSendNotification);
            }
            plugins->onChange = [this, plugins]
            {
                const int index = plugins->getSelectedId() - 1;
                juce::MessageManager::callAsync ([this, safe = juce::Component::SafePointer<TrackPanel> (this), index]
                {
                    if (safe != nullptr && juce::isPositiveAndBelow (index, (int) engine.getInstrumentPlugins().size()))
                        engine.setInstrument (track, engine.getInstrumentPlugins()[(size_t) index]);
                });
            };
            rows.push_back (plugins);
            {
                // MPE or standard MIDI for the plugin
                const bool mpe = engine.getInstrumentMpe (track);
                rowButtons.push_back ({ plugins, makeMpeButton (mpe, [this, mpe]
                {
                    engine.setInstrumentMpe (track, ! mpe);
                    if (notify)
                        notify (juce::String ("Instrument: ") + (mpe ? "standard MIDI" : "MPE"));
                    rebuildCards();
                }) });
            }
            const auto slot = engine.getInstrumentSlot (track);
            const auto status = slot == nullptr ? juce::String ("No instrument") : slot->instance != nullptr ? juce::String ("Loaded")
                              : slot->loading ? juce::String ("Loading...") : "Error: " + slot->error;
            rows.push_back (card->add (makeLabel (status, 13.0f, slot != nullptr && slot->instance != nullptr ? ShepherdColours::green : ShepherdColours::dimText)));
            if (slot != nullptr && slot->instance != nullptr)
            {
                rows.push_back (card->add (makeButton ("Show plugin UI", [this, slot] { if (showPluginEditor) showPluginEditor (slot, "Track " + juce::String (track + 1) + ": " + slot->description.name); })));

                // Up to 8 of its parameters (chosen with the "Parameters" menu; by default the first 8)
                const auto& parameters = slot->instance->getParameters();
                for (const auto& knob : addPluginParameterKnobs (*card, slot, {}, colour))
                    parameterKnobs.push_back (knob);
                if (! parameters.isEmpty())
                {
                    parametersButton = card->add (makeButton ("Parameters", {}));
                    parametersButton->onTap = [this, slot, parametersButton] { showParametersMenu (slot, parametersButton); };
                }
                card->width = 310 + (parameterKnobs.empty() ? 0 : 84 * juce::jmin (4, (int) parameterKnobs.size()) + 6);
                card->refresh = [parameterKnobs, slot] { refreshPluginParameterKnobs (parameterKnobs, *slot); };
            }
        }
        card->layout = [deviceButton, pluginButton, synthButton, rows, parameterKnobs, parametersButton, definitionRow, sectionBox, knobsBelow, rowButtons] (juce::Rectangle<int> body, juce::Rectangle<int> header)
        {
            if (parametersButton != nullptr)
                parametersButton->setBounds (header.removeFromRight (100));
            if (! definitionRow.empty())
            {
                // External device: its definition and the section shown above its CC knobs (on the right)
                auto area = body.removeFromRight (84 * 4);
                body.removeFromRight (6);
                auto row = area.removeFromTop (34);
                for (int i = (int) definitionRow.size() - 1; i > 0; --i)
                {
                    definitionRow[(size_t) i]->setBounds (row.removeFromRight (56).reduced (2, 0));
                    row.removeFromRight (2);
                }
                definitionRow.front()->setBounds (row.reduced (2, 0));
                area.removeFromTop (6);
                if (sectionBox != nullptr)
                    sectionBox->setBounds (area.removeFromTop (30).reduced (2, 0));
                area.removeFromTop (6);
                const int rowHeight = juce::jmin (120, area.getHeight() / 2);
                for (int i = 0; i < (int) parameterKnobs.size(); ++i)
                {
                    auto cell = juce::Rectangle<int> (area.getX() + 84 * (i % 4), area.getY() + rowHeight * (i / 4), 84, rowHeight).reduced (2, 2);
                    parameterKnobs[(size_t) i].second->setBounds (cell.removeFromTop (16));
                    parameterKnobs[(size_t) i].first->setBounds (cell.removeFromTop (juce::jmin (cell.getHeight(), 90)));
                }
            }
            else if (! parameterKnobs.empty() && ! knobsBelow)
            {
                // The parameters on the right, in up to 4 columns and 2 rows
                const int columns = juce::jmin (4, (int) parameterKnobs.size()), numRows = parameterKnobs.size() > 4 ? 2 : 1;
                auto area = body.removeFromRight (84 * columns);
                body.removeFromRight (6);
                const int rowHeight = juce::jmin (130, area.getHeight() / numRows);
                for (int i = 0; i < (int) parameterKnobs.size(); ++i)
                {
                    auto cell = juce::Rectangle<int> (area.getX() + 84 * (i % columns), area.getY() + rowHeight * (i / columns), 84, rowHeight).reduced (2, 2);
                    parameterKnobs[(size_t) i].second->setBounds (cell.removeFromTop (16));
                    parameterKnobs[(size_t) i].first->setBounds (cell.removeFromTop (juce::jmin (cell.getHeight(), 100)));
                }
            }
            auto toggles = body.removeFromTop (38);
            const int toggleWidth = toggles.getWidth() / 3;
            deviceButton->setBounds (toggles.removeFromLeft (toggleWidth).reduced (2, 0));
            pluginButton->setBounds (toggles.removeFromLeft (toggleWidth).reduced (2, 0));
            synthButton->setBounds (toggles.reduced (2, 0));
            body.removeFromTop (8);
            for (auto* row : rows)
            {
                const bool hasButton = std::any_of (rowButtons.begin(), rowButtons.end(), [row] (const auto& pair) { return pair.first == row; });
                const bool isLabel = dynamic_cast<juce::Label*> (row) != nullptr && ! hasButton;
                auto r = body.removeFromTop (isLabel ? 20 : 34);
                for (const auto& [rowComponent, button] : rowButtons)
                    if (rowComponent == row)
                        button->setBounds (r.removeFromRight (64).reduced (2, 0));
                row->setBounds (r.reduced (2, 0));
                body.removeFromTop (isLabel ? 0 : 6);
            }
            if (knobsBelow && ! parameterKnobs.empty())
            {
                // Rows of up to 4 knobs below the rows
                body.removeFromTop (4);
                const int columns = juce::jmin (4, (int) parameterKnobs.size());
                const int numRows = ((int) parameterKnobs.size() + columns - 1) / columns;
                const int rowHeight = juce::jmin (110, body.getHeight() / numRows);
                const int cellWidth = body.getWidth() / columns;
                for (int i = 0; i < (int) parameterKnobs.size(); ++i)
                {
                    auto cell = juce::Rectangle<int> (body.getX() + cellWidth * (i % columns), body.getY() + rowHeight * (i / columns), cellWidth, rowHeight).reduced (2, 1);
                    parameterKnobs[(size_t) i].second->setBounds (cell.removeFromTop (14));
                    parameterKnobs[(size_t) i].first->setBounds (cell.removeFromTop (juce::jmin (cell.getHeight(), 96)));
                }
            }
        };
    }

    // Effects --------------------------------------------------------------------------------------------------------
    for (const auto& effect : audio)
    {
        if (! effect.hasType (TrackAudioIDs::AUDIO_EFFECT))
            continue;
        const auto uuid = effect.getProperty (TrackAudioIDs::uuid).toString();
        const auto type = effect.getProperty (TrackAudioIDs::effectType).toString();
        const bool bypassed = effect.getProperty (TrackAudioIDs::bypassed, false);
        const auto specs = BuiltInEffects::getParameters (type);
        juce::String name = BuiltInEffects::getName (type);
        std::shared_ptr<PluginSlot> slot;
        if (type == "plugin")
        {
            slot = engine.getEffectPluginSlot (track, uuid);
            name = slot != nullptr ? slot->description.name : juce::String ("Plugin");
        }
        int width = type == "plugin" ? 230 : type == "eq" ? 400 : juce::jmax (270, 20 + 84 * (int) specs.size());
        auto* card = cards.add (new Card (name.toUpperCase(), colour, width));
        card->dimmed = bypassed;
        auto* left = card->add (makeButton ("<", [this, uuid] { engine.moveEffect (track, uuid, -1); }));
        auto* right = card->add (makeButton (">", [this, uuid] { engine.moveEffect (track, uuid, 1); }));
        auto* bypass = card->add (makeButton (bypassed ? "Off" : "On", [this, uuid, bypassed] { engine.setEffectBypassed (track, uuid, ! bypassed); }));
        bypass->setLed (bypassed ? ShepherdColours::control : colour.darker (0.2f));
        auto* remove = card->add (makeButton ("X", [this, uuid, slot]
        {
            if (slot != nullptr && closePluginEditor)
                closePluginEditor (slot.get());
            juce::MessageManager::callAsync ([this, safe = juce::Component::SafePointer<TrackPanel> (this), uuid]
            {
                if (safe != nullptr)
                    engine.removeEffect (track, uuid);
            });
        }));
        std::vector<std::pair<juce::Component*, juce::Label*>> controls;
        std::vector<juce::Component*> rows;
        std::vector<std::pair<juce::Slider*, juce::Label*>> pluginKnobs;  // Effect plugins: their parameters
        std::vector<juce::Slider*> sliders;  // Synchronised with the state (changed elsewhere: visualization, knobs)
        FxVisualization* visualization = nullptr;
        std::function<void()> refreshVisualization;
        auto get = [effect] (const char* id, float defaultValue) { return (float) effect.getProperty (id, defaultValue); };

        auto configureSlider = [colour] (juce::Slider& slider, const EffectParameterSpec& spec)
        {
            slider.setSkewFactor (1.0);
            slider.setRange (spec.minimum, spec.maximum);
            if (spec.isSkewed())
                slider.setSkewFactorFromMidPoint (spec.centre);
            slider.setDoubleClickReturnValue (true, spec.defaultValue);
            slider.setNumDecimalPlacesToDisplay (spec.maximum - spec.minimum > 50.0f ? 0 : 2);
            slider.setTextValueSuffix (spec.suffix);
            slider.getProperties().set ("parameter", spec.id);
            juce::ignoreUnused (colour);
        };
        auto makeSlider = [&] (const EffectParameterSpec& spec, const juce::String& label)
        {
            auto* slider = card->add (std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow));
            // The text box is created before the slider is in the panel (with its look and feel)
            slider->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            slider->setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
            slider->setColour (juce::Slider::textBoxTextColourId, ShepherdColours::white);
            slider->setColour (juce::Slider::rotarySliderFillColourId, colour);
            slider->setColour (juce::Slider::rotarySliderOutlineColourId, ShepherdColours::control);
            slider->setTextBoxStyle (juce::Slider::TextBoxBelow, true, 76, 16);
            configureSlider (*slider, spec);
            slider->setValue (effect.getProperty (spec.id, spec.defaultValue), juce::dontSendNotification);
            slider->getProperties().set ("effect", uuid);
            slider->addListener (this);
            sliders.push_back (slider);
            controls.push_back ({ slider, card->add (makeLabel (label, 12.0f)) });
            controls.back().second->setJustificationType (juce::Justification::centred);
            return slider;
        };

        if (type == "plugin")
        {
            const auto status = slot == nullptr ? juce::String ("Not found") : slot->instance != nullptr ? juce::String ("Loaded")
                              : slot->loading ? juce::String ("Loading...") : "Error: " + slot->error;
            rows.push_back (card->add (makeLabel (slot != nullptr ? pluginLabel (slot->description) : juce::String(), 13.0f, ShepherdColours::white)));
            rows.push_back (card->add (makeLabel (status, 13.0f, slot != nullptr && slot->instance != nullptr ? ShepherdColours::green : ShepherdColours::dimText)));
            if (slot != nullptr && slot->instance != nullptr)
            {
                rows.push_back (card->add (makeButton ("Show plugin UI", [this, slot] { if (showPluginEditor) showPluginEditor (slot, "Track " + juce::String (track + 1) + ": " + slot->description.name); })));
                // Up to 8 of its parameters, on the right (chosen with the "Parameters" button)
                pluginKnobs = addPluginParameterKnobs (*card, slot, uuid, colour);
                if (! slot->instance->getParameters().isEmpty())
                {
                    auto* parametersButton = card->add (makeButton ("Parameters", {}));
                    parametersButton->onTap = [this, slot, parametersButton, uuid] { showParametersMenu (slot, parametersButton, uuid); };
                    rows.push_back (parametersButton);
                }
                card->width = width = 230 + (pluginKnobs.empty() ? 0 : 84 * juce::jmin (4, (int) pluginKnobs.size()) + 6);
            }
        }
        else if (type == "eq")
        {
            // The response with a handle per band, a band selector and the selected band's frequency, gain and Q
            auto* bandBox = card->add (std::make_unique<juce::ComboBox>());
            for (int b = 0; b < BuiltInEffects::numEqBands; ++b)
                bandBox->addItem (juce::String (b + 1) + " " + BuiltInEffects::getEqBandName (b), b + 1);
            controls.push_back ({ bandBox, card->add (makeLabel ("Band", 12.0f)) });
            controls.back().second->setJustificationType (juce::Justification::centred);
            const int band = juce::jlimit (0, BuiltInEffects::numEqBands - 1, eqSelectedBands[uuid]);
            std::array<juce::Slider*, 3> bandSliders {};
            const char* labels[] = { "Freq", "Gain", "Q" };
            for (int k = 0; k < 3; ++k)
                bandSliders[(size_t) k] = makeSlider (specs[(size_t) (band * 3 + k)], labels[k]);
            auto* eq = card->add (std::make_unique<EqVisualization> (colour));
            visualization = eq;
            auto selectBand = [this, uuid, bandBox, bandSliders, eq, specs, effect, configureSlider] (int b)
            {
                b = juce::jlimit (0, BuiltInEffects::numEqBands - 1, b);
                eqSelectedBands[uuid] = b;
                bandBox->setSelectedId (b + 1, juce::dontSendNotification);
                eq->setSelectedBand (b);
                for (int k = 0; k < 3; ++k)
                {
                    const auto& spec = specs[(size_t) (b * 3 + k)];
                    configureSlider (*bandSliders[(size_t) k], spec);
                    bandSliders[(size_t) k]->setValue (effect.getProperty (spec.id, spec.defaultValue), juce::dontSendNotification);
                }
            };
            selectBand (band);
            bandBox->onChange = [selectBand, bandBox] { selectBand (bandBox->getSelectedId() - 1); };
            eq->onBandSelected = selectBand;
            eq->onBandChanged = [this, uuid, specs] (int b, EqVisualization::Band values)
            {
                engine.setEffectParameter (track, uuid, specs[(size_t) (b * 3)].id, values.frequency);
                engine.setEffectParameter (track, uuid, specs[(size_t) (b * 3 + 1)].id, values.gain);
                engine.setEffectParameter (track, uuid, specs[(size_t) (b * 3 + 2)].id, values.q);
            };
            refreshVisualization = [eq, effect, specs]
            {
                EqVisualization::Bands bands;
                for (int b = 0; b < BuiltInEffects::numEqBands; ++b)
                {
                    auto value = [&] (int k) { const auto& spec = specs[(size_t) (b * 3 + k)]; return (float) effect.getProperty (spec.id, spec.defaultValue); };
                    bands[(size_t) b] = { value (0), value (1), value (2) };
                }
                eq->setBands (bands);
            };
        }
        else
        {
            for (const auto& spec : specs)
            {
                const float value = effect.getProperty (spec.id, spec.defaultValue);
                if (! spec.choices.isEmpty())
                {
                    auto* box = card->add (std::make_unique<juce::ComboBox>());
                    box->addItemList (spec.choices, 1);
                    box->setSelectedId (juce::roundToInt (value) + 1, juce::dontSendNotification);
                    box->onChange = [this, box, uuid, id = spec.id] { engine.setEffectParameter (track, uuid, id, (float) (box->getSelectedId() - 1)); };
                    controls.push_back ({ box, card->add (makeLabel (spec.name, 12.0f)) });
                    controls.back().second->setJustificationType (juce::Justification::centred);
                }
                else
                {
                    makeSlider (spec, spec.name);
                }
            }
            // The visualization of the effect
            if (type == "filter")
            {
                auto* v = card->add (std::make_unique<FilterVisualization> (colour));
                refreshVisualization = [v, get] { v->setValues (juce::roundToInt (get ("mode", 0.0f)), get ("cutoff", 2000.0f), get ("resonance", 0.707f)); };
                visualization = v;
            }
            else if (type == "delay")
            {
                auto* v = card->add (std::make_unique<DelayVisualization> (colour));
                refreshVisualization = [v, get] { v->setValues (get ("time", 375.0f), get ("feedback", 35.0f) * 0.01f, get ("mix", 30.0f) * 0.01f); };
                visualization = v;
            }
            else if (type == "reverb")
            {
                auto* v = card->add (std::make_unique<ReverbVisualization> (colour));
                refreshVisualization = [v, get] { v->setValues (get ("size", 50.0f) * 0.01f, get ("damping", 50.0f) * 0.01f, get ("width", 100.0f) * 0.01f, get ("mix", 25.0f) * 0.01f); };
                visualization = v;
            }
            else if (type == "drive")
            {
                auto* v = card->add (std::make_unique<DriveVisualization> (colour));
                refreshVisualization = [this, v, get, uuid]
                {
                    v->setValues (get ("drive", 12.0f), get ("tone", 8000.0f), get ("mix", 100.0f) * 0.01f);
                    v->setInputLevel (engine.getEffectInputLevel (uuid));
                };
                visualization = v;
            }
            else if (type == "compressor")
            {
                auto* v = card->add (std::make_unique<CompressorVisualization> (colour));
                refreshVisualization = [this, v, get, uuid]
                {
                    v->setValues (get ("threshold", -18.0f), get ("ratio", 4.0f), get ("makeup", 0.0f));
                    v->setInputLevel (engine.getEffectInputLevel (uuid));
                };
                visualization = v;
            }
        }
        if (visualization != nullptr)
            visualization->setEffectOn (! bypassed);
        card->refresh = [sliders, effect, refreshVisualization, slot, pluginKnobs]
        {
            // Values changed elsewhere (the visualization, the stress test...): the sliders follow, unless being dragged
            for (auto* slider : sliders)
            {
                const auto id = slider->getProperties()["parameter"].toString();
                const double value = (double) effect.getProperty (id, slider->getValue());
                if (! slider->isMouseButtonDown() && std::abs (value - slider->getValue()) > 1.0e-6)
                    slider->setValue (value, juce::dontSendNotification);
            }
            if (refreshVisualization)
                refreshVisualization();
            if (slot != nullptr && slot->instance != nullptr)
                refreshPluginParameterKnobs (pluginKnobs, *slot);
        };
        card->refresh();
        card->layout = [left, right, bypass, remove, controls, rows, visualization, pluginKnobs] (juce::Rectangle<int> body, juce::Rectangle<int> header)
        {
            remove->setBounds (header.removeFromRight (30));
            header.removeFromRight (4);
            bypass->setBounds (header.removeFromRight (44));
            header.removeFromRight (4);
            right->setBounds (header.removeFromRight (28));
            header.removeFromRight (2);
            left->setBounds (header.removeFromRight (28));
            body.removeFromTop (6);
            if (! pluginKnobs.empty())
            {
                // The parameters on the right, in up to 4 columns and 2 rows
                const int columns = juce::jmin (4, (int) pluginKnobs.size()), numRows = pluginKnobs.size() > 4 ? 2 : 1;
                auto area = body.removeFromRight (84 * columns);
                body.removeFromRight (6);
                const int rowHeight = juce::jmin (130, area.getHeight() / numRows);
                for (int i = 0; i < (int) pluginKnobs.size(); ++i)
                {
                    auto cell = juce::Rectangle<int> (area.getX() + 84 * (i % columns), area.getY() + rowHeight * (i / columns), 84, rowHeight).reduced (2, 2);
                    pluginKnobs[(size_t) i].second->setBounds (cell.removeFromTop (16));
                    pluginKnobs[(size_t) i].first->setBounds (cell.removeFromTop (juce::jmin (cell.getHeight(), 100)));
                }
            }
            for (auto* row : rows)
            {
                const bool isLabel = dynamic_cast<juce::Label*> (row) != nullptr;
                row->setBounds (body.removeFromTop (isLabel ? 22 : 36).reduced (2, 0));
                body.removeFromTop (isLabel ? 0 : 6);
            }
            if (visualization != nullptr)
            {
                // The visualization on top, the controls below (the visualization is hidden when there is no room)
                const int controlsHeight = juce::jlimit (70, 118, body.getHeight() * 45 / 100);
                const auto area = body.removeFromTop (body.getHeight() - controlsHeight).reduced (2, 0).withTrimmedBottom (6);
                visualization->setVisible (area.getHeight() >= 40);
                visualization->setBounds (area);
            }
            if (controls.empty())
                return;
            const int controlWidth = body.getWidth() / (int) controls.size();
            for (const auto& [control, label] : controls)
            {
                auto column = body.removeFromLeft (controlWidth).reduced (2, 0);
                label->setBounds (column.removeFromTop (18));
                if (dynamic_cast<juce::ComboBox*> (control) != nullptr)
                    control->setBounds (column.removeFromTop (32));
                else
                    control->setBounds (column.removeFromTop (juce::jmin (column.getHeight(), 100)));
            }
        };
    }

    // Add effects ----------------------------------------------------------------------------------------------------
    {
        auto* card = cards.add (new Card ("ADD EFFECT", ShepherdColours::grayDark, 170));
        std::vector<LedButton*> buttons;
        for (const auto& type : BuiltInEffects::getTypes())
            buttons.push_back (card->add (makeButton (BuiltInEffects::getName (type), [this, type]
            {
                juce::MessageManager::callAsync ([this, safe = juce::Component::SafePointer<TrackPanel> (this), type]
                {
                    if (safe != nullptr)
                        engine.addEffect (track, type);
                });
            })));
        auto* pluginButton = card->add (makeButton ("Plugin...", {}));
        pluginButton->onTap = [this, pluginButton]
        {
            juce::PopupMenu menu;
            menu.setLookAndFeel (lookAndFeel.get());
            const auto& plugins = engine.getEffectPlugins();
            if (plugins.empty())
                menu.addItem ("No effect plugins found", false, false, nullptr);
            for (const auto& description : plugins)
            {
                menu.addItem (pluginLabel (description), [this, safe = juce::Component::SafePointer<TrackPanel> (this), description]
                {
                    if (safe != nullptr)
                        engine.addEffect (track, "plugin", &description);
                });
            }
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (pluginButton).withParentComponent (getTopLevelComponent()));
        };
        buttons.push_back (pluginButton);
        card->layout = [buttons] (juce::Rectangle<int> body, juce::Rectangle<int>)
        {
            const int height = juce::jmin (36, (body.getHeight() - 4 * ((int) buttons.size() - 1)) / (int) buttons.size());
            for (auto* button : buttons)
            {
                button->setBounds (body.removeFromTop (height));
                body.removeFromTop (4);
            }
        };
    }

    for (auto* card : cards)
        cardsHolder.addAndMakeVisible (card);
    layoutCards();
    viewport.setViewPosition (scroll);
}

std::vector<std::pair<juce::Slider*, juce::Label*>> TrackPanel::addPluginParameterKnobs (Card& card, std::shared_ptr<PluginSlot> slot, const juce::String& effectUuid, juce::Colour colour)
{
    std::vector<std::pair<juce::Slider*, juce::Label*>> knobs;
    if (slot == nullptr || slot->instance == nullptr)
        return knobs;
    const auto& parameters = slot->instance->getParameters();
    for (auto index : engine.getShownPluginParameters (track, effectUuid))
    {
        if (! juce::isPositiveAndBelow (index, parameters.size()) || knobs.size() >= 8)
            continue;
        auto* parameter = parameters[index];
        auto* slider = card.add (std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow));
        slider->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        slider->setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        slider->setColour (juce::Slider::textBoxTextColourId, ShepherdColours::white);
        slider->setColour (juce::Slider::rotarySliderFillColourId, colour);
        slider->setColour (juce::Slider::rotarySliderOutlineColourId, ShepherdColours::control);
        slider->setTextBoxStyle (juce::Slider::TextBoxBelow, true, 76, 16);
        slider->setRange (0.0, 1.0);
        slider->getProperties().set ("index", index);
        slider->textFromValueFunction = [parameter] (double value)
        {
            const auto label = parameter->getLabel();
            return parameter->getText ((float) value, 10) + (label.isNotEmpty() ? " " + label : juce::String());
        };
        slider->valueFromTextFunction = [parameter] (const juce::String& text) { return (double) parameter->getValueForText (text); };
        slider->setValue (parameter->getValue(), juce::dontSendNotification);
        slider->updateText();
        slider->setDoubleClickReturnValue (true, parameter->getDefaultValue());
        slider->onDragStart = [parameter] { parameter->beginChangeGesture(); };
        slider->onDragEnd = [parameter] { parameter->endChangeGesture(); };
        const auto controller = effectUuid.isEmpty() ? "param:" + juce::String (index) : "fx:" + effectUuid + ":" + juce::String (index);
        slider->onValueChange = [this, parameter, slider, controller]
        {
            parameter->setValueNotifyingHost ((float) slider->getValue());
            engine.parameterChangedByUser (track, controller, (float) slider->getValue());
        };
        auto* label = card.add (makeLabel (parameter->getName (20), 11.0f));
        label->setJustificationType (juce::Justification::centred);
        knobs.push_back ({ slider, label });
    }
    return knobs;
}

void TrackPanel::refreshPluginParameterKnobs (const std::vector<std::pair<juce::Slider*, juce::Label*>>& knobs, PluginSlot& slot)
{
    if (slot.instance == nullptr)
        return;
    const auto& all = slot.instance->getParameters();
    for (const auto& knob : knobs)
    {
        auto* slider = knob.first;
        auto* parameter = all[(int) slider->getProperties().getWithDefault ("index", -1)];
        if (parameter == nullptr || slider->isMouseButtonDown())
            continue;
        const double value = parameter->getValue();
        if (std::abs (value - slider->getValue()) > 1.0e-5)
            slider->setValue (value, juce::dontSendNotification);
    }
}

void TrackPanel::showParametersMenu (std::shared_ptr<PluginSlot> slot, juce::Component* target, const juce::String& effectUuid)
{
    if (slot == nullptr || slot->instance == nullptr)
        return;
    // A tick box per parameter: the menu stays open while ticking them (at most 8), the cards are rebuilt when it closes
    juce::PopupMenu menu;
    menu.setLookAndFeel (lookAndFeel.get());
    auto selection = std::make_shared<juce::Array<int>> (engine.getShownPluginParameters (track, effectUuid));
    selection->removeIf ([numParameters = slot->instance->getParameters().size()] (int index) { return ! juce::isPositiveAndBelow (index, numParameters); });
    menu.addSectionHeader ("Parameters shown (up to 8)");
    const auto& parameters = slot->instance->getParameters();
    for (int i = 0; i < parameters.size(); ++i)
    {
        const auto name = parameters[i]->getName (60);
        menu.addCustomItem (i + 1, std::make_unique<ParameterToggleItem> (name.isNotEmpty() ? name : "Parameter " + juce::String (i + 1), selection->contains (i),
            [this, safe = juce::Component::SafePointer<TrackPanel> (this), selection, i, effectUuid] (bool on)
            {
                if (safe == nullptr)
                    return false;
                if (on && selection->size() >= 8)
                {
                    if (notify)
                        notify ("Up to 8 parameters: untick one first");
                    return false;
                }
                if (on)
                    selection->add (i);
                else
                    selection->removeFirstMatchingValue (i);
                juce::Array<int> sorted (*selection);
                sorted.sort();
                engine.setShownPluginParameters (track, effectUuid, sorted);
                return true;
            }), nullptr);
    }
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target).withParentComponent (getTopLevelComponent()).withMaximumNumColumns (3),
                        [safe = juce::Component::SafePointer<TrackPanel> (this)] (int)
                        {
                            if (safe != nullptr)
                                safe->rebuildCards();
                        });
}

void TrackPanel::createDeviceDefinition (const juce::String& deviceName)
{
    if (deviceDefinitions == nullptr)
        return;
    // Its name (a copy of the device's definition, or the generic CCs, to edit in the file)
    const auto device = deviceDefinitions->getDeviceState (deviceName);
    auto* window = new juce::AlertWindow ("New device definition",
                                          "A copy of the device's definition (or of the generic CCs) in " + deviceDefinitions->getFolder().getFullPathName()
                                          + ". Edit the file to name its controls.", juce::MessageBoxIconType::NoIcon);
    window->addTextEditor ("name", device.getProperty (ShepherdIDs::shortName, deviceName).toString(), "Name");
    window->addButton ("Create", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true, juce::ModalCallbackFunction::create ([this, safe = juce::Component::SafePointer<TrackPanel> (this), window, deviceName] (int result)
    {
        if (safe == nullptr || result != 1)
            return;
        const auto name = deviceDefinitions->createFor (deviceName, window->getTextEditorContents ("name"));
        if (notify)
            notify (name.isNotEmpty() ? "Created device definition: " + name : juce::String ("Could not create the device definition"));
        rebuildCards();
    }), true);
}

void TrackPanel::renameControl (const juce::String& deviceName, const juce::String& section, int cc, const juce::String& name)
{
    auto* window = new juce::AlertWindow ("Rename control", "CC " + juce::String (cc) + " of the device definition", juce::MessageBoxIconType::NoIcon);
    window->addTextEditor ("name", name, "Name");
    window->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true, juce::ModalCallbackFunction::create ([this, safe = juce::Component::SafePointer<TrackPanel> (this), window, deviceName, section, cc, name] (int result)
    {
        if (safe == nullptr || result != 1)
            return;
        const auto newName = window->getTextEditorContents ("name").trim();
        if (deviceDefinitions->renameControl (deviceName, section, cc, name, newName))
            rebuildCards();
        else if (newName != name && notify)
            notify ("Could not rename the control");
    }), true);
}

void TrackPanel::layoutCards()
{
    const int height = viewport.getHeight() - (viewport.getHorizontalScrollBar().isVisible() ? 8 : 0);
    int x = 0;
    for (auto* card : cards)
    {
        card->setBounds (x, 0, card->width, juce::jmax (0, height));
        x += card->width + 6;
    }
    cardsHolder.setSize (juce::jmax (x, 10), juce::jmax (0, height));
}

void TrackPanel::update()
{
    if (getStructureSignature() != structureSignature)
        rebuildCards();
    for (auto* card : cards)
        if (card->refresh)
            card->refresh();
    const auto [left, right] = engine.getAndResetPeakLevels (track);
    meter->setLevels (left, right);
    if (! gainSlider.isMouseButtonDown())
        gainSlider.setValue ((float) engine.getTrackAudioState (track, false).getProperty (TrackAudioIDs::gain, 0.0f), juce::dontSendNotification);
    const auto db = gainSlider.getValue();
    gainLabel.setText (db <= -59.9 ? juce::String ("-inf dB") : juce::String (db, 1) + " dB", juce::dontSendNotification);
    const auto audio = engine.getTrackAudioState (track, false);
    if (! panSlider.isMouseButtonDown())
        panSlider.setValue ((float) audio.getProperty (TrackAudioIDs::pan, 0.0f), juce::dontSendNotification);
    const int panAmount = juce::roundToInt (std::abs (panSlider.getValue()) * 50.0);
    panLabel.setText (panAmount == 0 ? juce::String ("Pan C") : juce::String ("Pan ") + (panSlider.getValue() < 0.0 ? "L" : "R") + juce::String (panAmount),
                      juce::dontSendNotification);
    muteButton.setLed ((bool) audio.getProperty (TrackAudioIDs::mute, false) ? ShepherdColours::orange.darker (0.3f) : ShepherdColours::control);
    soloButton.setLed ((bool) audio.getProperty (TrackAudioIDs::solo, false) ? ShepherdColours::cyan.darker (0.4f) : ShepherdColours::control);
}

void TrackPanel::sliderValueChanged (juce::Slider* slider)
{
    if (slider == &gainSlider)
    {
        engine.setGain (track, gainSlider.getValue() <= -59.9 ? -100.0f : (float) gainSlider.getValue());
        return;
    }
    if (slider == &panSlider)
    {
        engine.setPan (track, (float) panSlider.getValue());
        return;
    }
    engine.setEffectParameter (track, slider->getProperties()["effect"].toString(), slider->getProperties()["parameter"].toString(), (float) slider->getValue());
}

void TrackPanel::paint (juce::Graphics& g)
{
    BottomSheet::paint (g);
    const auto colour = ShepherdColours::trackColour (track);
    auto header = getLocalBounds().reduced (10, 6).removeFromTop (38);
    g.setColour (colour);
    g.fillRoundedRectangle (header.removeFromLeft (8).toFloat(), 3.0f);
    g.setFont (juce::Font (juce::FontOptions (18.0f, juce::Font::bold)));
    g.drawText ("Track " + juce::String (track + 1), header.withTrimmedLeft (8).withWidth (200), juce::Justification::centredLeft);
    // Output section
    auto output = getLocalBounds().reduced (10, 6).withTrimmedTop (44).removeFromRight (outputWidth);
    g.setColour (ShepherdColours::panel);
    g.fillRoundedRectangle (output.toFloat().reduced (2.0f), 6.0f);
    g.setColour (ShepherdColours::white);
    g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
    g.drawText ("OUTPUT", output.reduced (10, 0).withTrimmedTop (8).withHeight (22), juce::Justification::centredLeft);
}

void TrackPanel::resized()
{
    auto b = getLocalBounds().reduced (10, 6);
    auto header = b.removeFromTop (38);
    b.removeFromTop (6);
    closeButton.setBounds (header.removeFromRight (80));

    // Output (volume, pan, mute, solo and meter), always visible on the right
    auto output = b.removeFromRight (outputWidth).reduced (10, 8);
    b.removeFromRight (6);
    output.removeFromTop (28);
    auto meterArea = output.removeFromRight (24);
    meter->setBounds (meterArea.reduced (0, 4));
    output.removeFromRight (6);
    auto buttons = output.removeFromTop (30);
    muteButton.setBounds (buttons.removeFromLeft (buttons.getWidth() / 2).reduced (1, 0));
    soloButton.setBounds (buttons.reduced (1, 0));
    output.removeFromTop (4);
    auto volumeArea = output.removeFromTop (output.getHeight() / 2);
    gainLabel.setBounds (volumeArea.removeFromBottom (18));
    gainSlider.setBounds (volumeArea);
    panLabel.setBounds (output.removeFromBottom (18));
    panSlider.setBounds (output);

    viewport.setBounds (b);
    layoutCards();
}
