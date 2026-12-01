/*
  ==============================================================================

    TrackPanel.cpp

  ==============================================================================
*/

#include "TrackPanel.h"

//==============================================================================
// FloatingPanel

FloatingPanel::FloatingPanel (const juce::String& titleToUse, std::unique_ptr<juce::Component> contentToUse, std::shared_ptr<PluginSlot> slotToKeep)
    : title (titleToUse), slot (std::move (slotToKeep)), content (std::move (contentToUse))
{
    viewport.setViewedComponent (content.get(), false);
    viewport.setScrollBarsShown (true, true);
    content->addComponentListener (this);
    addAndMakeVisible (viewport);
    closeButton.onTap = [this] { if (onClose) onClose(); };
    addAndMakeVisible (closeButton);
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
    const auto maximum = parent->getLocalBounds().toFloat().getProportion (juce::Rectangle<float> (0.0f, 0.0f, 0.8f, 0.8f)).toNearestInt();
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
    viewport.setBounds (b);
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
        g.drawText (title, getLocalBounds().reduced (10, 0).withTrimmedTop (8).withHeight (22), juce::Justification::centredLeft, true);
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

/** A stereo level meter (dB scale, -60 to +6 dB). */
class TrackPanel::Meter : public juce::Component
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

namespace
{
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

    std::unique_ptr<LedButton> makeButton (const juce::String& text, std::function<void()> onTap)
    {
        auto button = std::make_unique<LedButton> (text);
        button->onTap = std::move (onTap);
        return button;
    }
}

//==============================================================================
// TrackPanel

TrackPanel::TrackPanel (Sequencer& sequencerToUse, TrackAudioEngine& engineToUse, int trackIndex)
    : sequencer (sequencerToUse), engine (engineToUse), track (trackIndex)
{
    const auto colour = ShepherdColours::trackColour (track);
    lookAndFeel = std::make_unique<juce::LookAndFeel_V4> (juce::LookAndFeel_V4::getMidnightColourScheme());
    lookAndFeel->setColour (juce::Slider::rotarySliderFillColourId, colour);
    lookAndFeel->setColour (juce::Slider::rotarySliderOutlineColourId, ShepherdColours::control);
    lookAndFeel->setColour (juce::Slider::thumbColourId, ShepherdColours::white);
    lookAndFeel->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    lookAndFeel->setColour (juce::Slider::textBoxTextColourId, ShepherdColours::white);
    lookAndFeel->setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    lookAndFeel->setColour (juce::Slider::textBoxHighlightColourId, colour.withAlpha (0.4f));
    lookAndFeel->setColour (juce::ComboBox::backgroundColourId, ShepherdColours::control);
    lookAndFeel->setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    lookAndFeel->setColour (juce::PopupMenu::backgroundColourId, ShepherdColours::panel);
    lookAndFeel->setColour (juce::PopupMenu::highlightedBackgroundColourId, colour.darker (0.3f));
    lookAndFeel->setColour (juce::PopupMenu::textColourId, ShepherdColours::white);
    lookAndFeel->setColour (juce::PopupMenu::highlightedTextColourId, ShepherdColours::white);
    lookAndFeel->setColour (juce::ComboBox::textColourId, ShepherdColours::white);
    lookAndFeel->setColour (juce::ComboBox::arrowColourId, ShepherdColours::white);
    setLookAndFeel (lookAndFeel.get());

    audioSettingsButton.onTap = [this] { if (showAudioSettings) showAudioSettings(); };
    closeButton.onTap = [this] { if (onClose) onClose(); };
    addAndMakeVisible (audioSettingsButton);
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
    gainLabel.setJustificationType (juce::Justification::centred);
    gainLabel.setColour (juce::Label::textColourId, ShepherdColours::white);
    gainLabel.setFont (juce::Font (juce::FontOptions (13.0f)));
    addAndMakeVisible (gainLabel);
    meter = std::make_unique<Meter>();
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
    const bool usePlugin = audio.getProperty (TrackAudioIDs::source, "device").toString() == "plugin";
    juce::Component::SafePointer<TrackPanel> safe (this);

    // Source ------------------------------------------------------------------------------------------------------
    {
        auto* card = cards.add (new Card ("SOURCE", colour, 310));
        auto* deviceButton = card->add (makeButton ("External device", [this] { engine.setSource (track, "device"); }));
        auto* pluginButton = card->add (makeButton ("Instrument plugin", [this] { engine.setSource (track, "plugin"); }));
        deviceButton->setLed (usePlugin ? ShepherdColours::control : colour.darker (0.2f));
        pluginButton->setLed (usePlugin ? colour.darker (0.2f) : ShepherdColours::control);
        std::vector<juce::Component*> rows;
        if (! usePlugin)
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
            rows.push_back (card->add (makeLabel (midiChannel > 0 ? "MIDI channel " + juce::String (midiChannel) : juce::String())));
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
                rows.push_back (card->add (makeLabel ("No audio inputs (see Audio settings)", 12.0f)));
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
            const auto slot = engine.getInstrumentSlot (track);
            const auto status = slot == nullptr ? juce::String ("No instrument") : slot->instance != nullptr ? juce::String ("Loaded")
                              : slot->loading ? juce::String ("Loading...") : "Error: " + slot->error;
            rows.push_back (card->add (makeLabel (status, 13.0f, slot != nullptr && slot->instance != nullptr ? ShepherdColours::green : ShepherdColours::dimText)));
            if (slot != nullptr && slot->instance != nullptr)
                rows.push_back (card->add (makeButton ("Show plugin UI", [this, slot] { if (showPluginEditor) showPluginEditor (slot, "Track " + juce::String (track + 1) + ": " + slot->description.name); })));
        }
        card->layout = [deviceButton, pluginButton, rows] (juce::Rectangle<int> body, juce::Rectangle<int>)
        {
            auto toggles = body.removeFromTop (38);
            deviceButton->setBounds (toggles.removeFromLeft (toggles.getWidth() / 2).reduced (2, 0));
            pluginButton->setBounds (toggles.reduced (2, 0));
            body.removeFromTop (8);
            for (auto* row : rows)
            {
                const bool isLabel = dynamic_cast<juce::Label*> (row) != nullptr;
                row->setBounds (body.removeFromTop (isLabel ? 20 : 34).reduced (2, 0));
                body.removeFromTop (isLabel ? 0 : 6);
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
        const int width = type == "plugin" ? 230 : juce::jmax (230, 20 + 80 * (int) specs.size());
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
        if (type == "plugin")
        {
            const auto status = slot == nullptr ? juce::String ("Not found") : slot->instance != nullptr ? juce::String ("Loaded")
                              : slot->loading ? juce::String ("Loading...") : "Error: " + slot->error;
            rows.push_back (card->add (makeLabel (slot != nullptr ? pluginLabel (slot->description) : juce::String(), 13.0f, ShepherdColours::white)));
            rows.push_back (card->add (makeLabel (status, 13.0f, slot != nullptr && slot->instance != nullptr ? ShepherdColours::green : ShepherdColours::dimText)));
            if (slot != nullptr && slot->instance != nullptr)
                rows.push_back (card->add (makeButton ("Show plugin UI", [this, slot] { if (showPluginEditor) showPluginEditor (slot, "Track " + juce::String (track + 1) + ": " + slot->description.name); })));
        }
        else
        {
            for (const auto& spec : specs)
            {
                const float value = effect.getProperty (spec.id, spec.defaultValue);
                juce::Component* control = nullptr;
                if (! spec.choices.isEmpty())
                {
                    auto* box = card->add (std::make_unique<juce::ComboBox>());
                    box->addItemList (spec.choices, 1);
                    box->setSelectedId (juce::roundToInt (value) + 1, juce::dontSendNotification);
                    box->onChange = [this, box, uuid, id = spec.id] { engine.setEffectParameter (track, uuid, id, (float) (box->getSelectedId() - 1)); };
                    control = box;
                }
                else
                {
                    auto* slider = card->add (std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow));
                    slider->setRange (spec.minimum, spec.maximum);
                    if (spec.centre > spec.minimum)
                        slider->setSkewFactorFromMidPoint (spec.centre);
                    slider->setValue (value, juce::dontSendNotification);
                    slider->setDoubleClickReturnValue (true, spec.defaultValue);
                    // The text box is created before the slider is in the panel (with its look and feel)
                    slider->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
                    slider->setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
                    slider->setColour (juce::Slider::textBoxTextColourId, ShepherdColours::white);
                    slider->setColour (juce::Slider::rotarySliderFillColourId, colour);
                    slider->setColour (juce::Slider::rotarySliderOutlineColourId, ShepherdColours::control);
                    slider->setTextBoxStyle (juce::Slider::TextBoxBelow, true, 76, 16);
                    slider->setNumDecimalPlacesToDisplay (spec.maximum - spec.minimum > 50.0f ? 0 : 2);
                    slider->setTextValueSuffix (spec.suffix);
                    slider->getProperties().set ("effect", uuid);
                    slider->getProperties().set ("parameter", spec.id);
                    slider->addListener (this);
                    control = slider;
                }
                controls.push_back ({ control, card->add (makeLabel (spec.name, 12.0f)) });
                controls.back().second->setJustificationType (juce::Justification::centred);
            }
        }
        card->layout = [left, right, bypass, remove, controls, rows] (juce::Rectangle<int> body, juce::Rectangle<int> header)
        {
            remove->setBounds (header.removeFromRight (30));
            header.removeFromRight (4);
            bypass->setBounds (header.removeFromRight (44));
            header.removeFromRight (4);
            right->setBounds (header.removeFromRight (28));
            header.removeFromRight (2);
            left->setBounds (header.removeFromRight (28));
            body.removeFromTop (6);
            for (auto* row : rows)
            {
                const bool isLabel = dynamic_cast<juce::Label*> (row) != nullptr;
                row->setBounds (body.removeFromTop (isLabel ? 22 : 36).reduced (2, 0));
                body.removeFromTop (isLabel ? 0 : 6);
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
    const auto [left, right] = engine.getAndResetPeakLevels (track);
    meter->setLevels (left, right);
    const auto db = gainSlider.getValue();
    gainLabel.setText (db <= -59.9 ? juce::String ("-inf dB") : juce::String (db, 1) + " dB", juce::dontSendNotification);
}

void TrackPanel::sliderValueChanged (juce::Slider* slider)
{
    if (slider == &gainSlider)
    {
        engine.setGain (track, gainSlider.getValue() <= -59.9 ? -100.0f : (float) gainSlider.getValue());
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
    auto output = getLocalBounds().reduced (10, 6).withTrimmedTop (44).removeFromRight (140);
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
    header.removeFromRight (8);
    audioSettingsButton.setBounds (header.removeFromRight (130));

    // Output (gain and meter), always visible on the right
    auto output = b.removeFromRight (140).reduced (10, 8);
    b.removeFromRight (6);
    output.removeFromTop (28);
    auto meterArea = output.removeFromRight (30);
    meter->setBounds (meterArea.reduced (0, 4));
    output.removeFromRight (6);
    gainLabel.setBounds (output.removeFromBottom (20));
    gainSlider.setBounds (output.withSizeKeepingCentre (output.getWidth(), juce::jmin (output.getHeight(), output.getWidth() + 10)));

    viewport.setBounds (b);
    layoutCards();
}
