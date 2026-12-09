/*
  ==============================================================================

    SetupPanel.cpp

  ==============================================================================
*/

#include "SetupPanel.h"
#include "FreesoundClient.h"

SetupPanel::SetupPanel (Callbacks callbacksToUse) : callbacks (std::move (callbacksToUse))
{
    list.setRowHeight (54);
    list.setColour (juce::ListBox::backgroundColourId, ShepherdColours::panel.darker (0.5f));
    list.setColour (juce::ListBox::outlineColourId, ShepherdColours::control);
    list.setOutlineThickness (1);
    addAndMakeVisible (list);

    closeButton.onTap = [this] { if (onClose) onClose(); };
    freesoundLoginButton.onTap = [this] { logInToFreesound(); };
    freesoundQualityButton.onTap = [this]
    {
        if (auto* freesound = callbacks.getFreesound ? callbacks.getFreesound() : nullptr)
        {
            freesound->setPreferFullQuality (! freesound->getPreferFullQuality());
            updateFreesound();
        }
    };
    addAndMakeVisible (freesoundLoginButton);
    addAndMakeVisible (freesoundQualityButton);
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<SetupPanel> (this)] { if (safe != nullptr) safe->updateFreesound(); });
    newButton.onTap = [this]
    {
        if (callbacks.newSession)
            callbacks.newSession();
        refreshSessions();
    };
    saveButton.onTap = [this]
    {
        const auto current = callbacks.getCurrentSession ? callbacks.getCurrentSession() : juce::File();
        if (current == juce::File())
            return saveAs();
        callbacks.saveSession (current);
        refreshSessions();
    };
    saveAsButton.onTap = [this] { saveAs(); };
    openButton.onTap = [this] { open(); };
    addOutputButton.onTap = [this] { editDevice (-1, true); };
    addInputButton.onTap = [this] { editDevice (-2, true); };
    // Bluetooth MIDI devices are only connected while an app shows the system's pairing view (on iOS there is no other
    // place to connect them; on macOS it is also in Audio MIDI Setup). Once connected they are MIDI ports like the others.
    bluetoothButton.onTap = [this]
    {
        juce::BluetoothMidiDevicePairingDialogue::open (juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<SetupPanel> (this)] (int)
        {
            if (safe != nullptr)
                safe->refreshDevices();
        }));
    };
    for (auto* button : { &closeButton, &newButton, &saveButton, &saveAsButton, &addOutputButton, &addInputButton })
        addAndMakeVisible (button);
   #if ! JUCE_IOS
    addAndMakeVisible (openButton);  // On iPad, sessions are only in the sessions folder (the list has them all)
   #endif
    if (juce::BluetoothMidiDevicePairingDialogue::isAvailable())
        addAndMakeVisible (bluetoothButton);
    midiDeviceListConnection = juce::MidiDeviceListConnection::make ([this] { refreshDevices(); refreshPush(); });

    pushEnableButton.onTap = [this]
    {
        if (callbacks.setPushEnabled && callbacks.getPushStatus)
            callbacks.setPushEnabled (! callbacks.getPushStatus().enabled);
        refreshPush();
    };
    addAndMakeVisible (pushEnableButton);

    deviceList.setRowHeight (58);
    deviceList.setColour (juce::ListBox::backgroundColourId, ShepherdColours::panel.darker (0.5f));
    deviceList.setColour (juce::ListBox::outlineColourId, ShepherdColours::control);
    deviceList.setOutlineThickness (1);
    addAndMakeVisible (deviceList);

    audioDeviceNode = callbacks.getAudioDeviceNode ? callbacks.getAudioDeviceNode() : juce::ValueTree();
    if (audioDeviceNode.isValid())
    {
        const char* names[] = { "Type", "Output", "Input", "Sample rate", "Buffer size", "Outputs", "Inputs" };
        juce::ComboBox* boxes[] = { &audioType, &audioOutput, &audioInput, &audioRate, &audioBuffer, &audioOutputs, &audioInputs };
        for (int i = 0; i < 7; ++i)
        {
            auto* label = audioLabels.add (new juce::Label ({}, names[i]));
            label->setColour (juce::Label::textColourId, ShepherdColours::white);
            label->setFont (juce::Font (juce::FontOptions (14.0f)));
            addAndMakeVisible (label);
            addAndMakeVisible (boxes[i]);
        }
        audioType.onChange = [this] { setAudio ("type", audioType.getText()); };
        audioOutput.onChange = [this] { setAudio ("outputDevice", audioOutput.getText()); };
        audioInput.onChange = [this] { setAudio ("inputDevice", audioInput.getSelectedId() == 1 ? juce::String() : audioInput.getText()); };
        audioRate.onChange = [this] { setAudio ("sampleRate", audioRate.getText().getDoubleValue()); };
        audioBuffer.onChange = [this] { setAudio ("bufferSize", audioBuffer.getText().getIntValue()); };
        audioOutputs.onChange = [this] { setAudio ("outputChannels", audioOutputChoices[(size_t) juce::jmax (0, audioOutputs.getSelectedId() - 1)]); };
        audioInputs.onChange = [this] { setAudio ("inputChannels", audioInputChoices[(size_t) juce::jmax (0, audioInputs.getSelectedId() - 1)]); };
        audioDeviceNode.addListener (this);
        refreshAudio();
    }
    refreshSessions();
    refreshDevices();
    refreshPush();
    update();
}

SetupPanel::~SetupPanel()
{
    list.setModel (nullptr);
    deviceList.setModel (nullptr);
    audioDeviceNode.removeListener (this);
}

void SetupPanel::refreshSessions()
{
    const auto previouslySelected = selectedSession();
    sessions.clear();
    if (callbacks.getSessions)
        for (const auto& file : callbacks.getSessions())
            sessions.push_back ({ file, file.getFileNameWithoutExtension(), file.getLastModificationTime() });
   #if JUCE_IOS
    std::sort (sessions.begin(), sessions.end(), [] (const auto& a, const auto& b) { return a.modified > b.modified; });
   #endif
    list.updateContent();
    // Keep the selection, or select the current session
    const auto toSelect = previouslySelected != juce::File() ? previouslySelected : (callbacks.getCurrentSession ? callbacks.getCurrentSession() : juce::File());
    list.deselectAllRows();
    for (size_t i = 0; i < sessions.size(); ++i)
        if (sessions[i].file == toSelect)
            list.selectRow ((int) i);
    list.repaint();
}

juce::File SetupPanel::selectedSession() const
{
    const int row = list.getSelectedRow();
    return juce::isPositiveAndBelow (row, (int) sessions.size()) ? sessions[(size_t) row].file : juce::File();
}

void SetupPanel::updateFreesound()
{
    auto* freesound = callbacks.getFreesound ? callbacks.getFreesound() : nullptr;
    const bool loggedIn = freesound != nullptr && freesound->isLoggedIn();
    freesoundLoginButton.setLabel (loggedIn ? "Log out" : "Log in");
    freesoundLoginButton.setEnabledLook (FreesoundClient::canLogIn() || loggedIn);
    const bool prefer = freesound != nullptr && freesound->getPreferFullQuality();
    freesoundQualityButton.setLed (prefer ? ShepherdColours::green.darker (0.2f) : ShepherdColours::control);
    freesoundQualityButton.setLabel (juce::String ("Prefer full quality: ") + (prefer ? "on" : "off"));
    repaint();
}

void SetupPanel::logInToFreesound()
{
    auto* freesound = callbacks.getFreesound ? callbacks.getFreesound() : nullptr;
    if (freesound == nullptr)
        return;
    if (freesound->isLoggedIn())
    {
        freesound->logOut();
        if (notify) notify ("Logged out of Freesound");
        updateFreesound();
        return;
    }
    if (! FreesoundClient::canLogIn())
    {
        if (notify) notify ("Logging in to Freesound is not available in this build (no client ID in FreesoundApiKey.h)");
        return;
    }
    // Freesound's page to allow Shepherd (in the browser), which then shows a code to paste here
    juce::URL (freesound->startLogIn()).launchInDefaultBrowser();
    auto* window = new juce::AlertWindow ("Log in to Freesound",
                                          "Allow Shepherd in the Freesound page opened in your browser, then paste here the code that Freesound shows.",
                                          juce::MessageBoxIconType::NoIcon);
    window->addTextEditor ("code", {}, "Code");
    window->addButton ("Log in", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<SetupPanel> (this), window] (int result)
    {
        if (safe == nullptr || result != 1)
            return;
        auto* client = safe->callbacks.getFreesound ? safe->callbacks.getFreesound() : nullptr;
        if (client == nullptr)
            return;
        if (safe->notify) safe->notify ("Logging in to Freesound...");
        client->logIn (window->getTextEditorContents ("code"), [safe, client] (juce::String error)
        {
            if (safe == nullptr)
                return;
            if (safe->notify)
                safe->notify (error.isEmpty() ? "Logged in to Freesound as " + client->getUsername() : "Could not log in to Freesound: " + error);
            safe->updateFreesound();
        });
    }), true);
}

void SetupPanel::update()
{
    const auto current = callbacks.getCurrentSession ? callbacks.getCurrentSession() : juce::File();
    if (current != shownCurrent)
    {
        shownCurrent = current;
        refreshSessions();
        repaint();
    }
}

/** A session in the list: its name and date (and where it is, if not in the sessions folder), Load and Delete. Tap:
    select it, double tap: load it. */
class SetupPanel::SessionRow : public juce::Component
{
public:
    explicit SessionRow (SetupPanel& ownerToUse) : owner (ownerToUse)
    {
        loadButton.onTap = [this] { owner.loadSession (file); };
        deleteButton.onTap = [this] { owner.deleteSession (file); };
        addAndMakeVisible (loadButton);
        addAndMakeVisible (deleteButton);
    }

    void set (int newRow, const SessionFile& session, bool isCurrent, bool isSelected)
    {
        row = newRow;
        name = session.name;
        file = session.file;
        modified = session.modified;
        // Where it is, if not in the sessions folder
        const auto sessionsFolder = owner.callbacks.getSessionsFolder ? owner.callbacks.getSessionsFolder() : juce::File();
        const auto parent = file.getParentDirectory().getParentDirectory();
        location = parent == sessionsFolder ? juce::String() : parent.getFullPathName().replace (juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName(), "~");
        current = isCurrent;
        selected = isSelected;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds();
        if (selected)
        {
            g.setColour (ShepherdColours::control.brighter (0.15f));
            g.fillRect (b);
        }
        g.setColour (ShepherdColours::control);
        g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
        b = b.withTrimmedRight (getWidth() - textRight).reduced (12, 0);
        if (current)
        {
            g.setColour (ShepherdColours::orange);
            g.fillEllipse (b.removeFromLeft (8).withSizeKeepingCentre (8, 8).toFloat());
            b.removeFromLeft (8);
        }
        // The name, and below it the date
        b = b.reduced (0, 6);
        g.setColour (ShepherdColours::white);
        g.setFont (juce::Font (juce::FontOptions (17.0f, current ? juce::Font::bold : juce::Font::plain)));
        g.drawText (name, b.removeFromTop (b.getHeight() / 2 + 2), juce::Justification::centredLeft, true);
        g.setColour (ShepherdColours::dimText);
        g.setFont (juce::Font (juce::FontOptions (13.0f)));
        g.drawText (modified.formatted ("%d %b %Y %H:%M") + (location.isNotEmpty() ? "   " + location : juce::String()), b, juce::Justification::centredLeft, true);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (6, 6);
        deleteButton.setBounds (b.removeFromRight (juce::jmin (48, b.getHeight() + 10)));
        b.removeFromRight (6);
        loadButton.setBounds (b.removeFromRight (70));
        textRight = b.getRight();
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.getDistanceFromDragStart() <= 8)  // (not scrolling the list)
            owner.list.selectRow (row);
    }

    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        owner.loadSession (file);
    }

private:
    SetupPanel& owner;
    LedButton loadButton { "Load" }, deleteButton { "Delete", LedButton::Icon::deleteClip };
    int row = -1, textRight = 0;
    juce::String name, location;
    juce::File file;
    juce::Time modified;
    bool current = false, selected = false;
};

juce::Component* SetupPanel::refreshComponentForRow (int row, bool selected, juce::Component* existing)
{
    auto* sessionRow = dynamic_cast<SessionRow*> (existing);
    if (! juce::isPositiveAndBelow (row, (int) sessions.size()))
    {
        delete existing;
        return nullptr;
    }
    if (sessionRow == nullptr)
    {
        delete existing;
        sessionRow = new SessionRow (*this);
    }
    const auto& session = sessions[(size_t) row];
    sessionRow->set (row, session, session.file == shownCurrent, selected);
    return sessionRow;
}

void SetupPanel::saveAs()
{
    auto save = [safe = juce::Component::SafePointer<SetupPanel> (this)] (const juce::File& file)
    {
        if (safe == nullptr || file == juce::File())
            return;
        safe->callbacks.saveSession (file);
        safe->list.deselectAllRows();
        safe->refreshSessions();
    };
    // A name not used yet, as a suggestion
    const auto folder = callbacks.getSessionsFolder ? callbacks.getSessionsFolder() : juce::File();
    juce::String suggestion;
    for (int i = 1;; ++i)
    {
        suggestion = "Session " + juce::String (i);
        if (! folder.getChildFile (suggestion).exists())
            break;
    }
   #if JUCE_IOS
    // A name: in the sessions folder
    auto* window = new juce::AlertWindow ("Save session as", "The session's name:", juce::MessageBoxIconType::NoIcon);
    window->addTextEditor ("name", suggestion, "Name");
    window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<SetupPanel> (this), window, save] (int result)
    {
        if (safe == nullptr || result != 1)
            return;
        const auto name = juce::File::createLegalFileName (window->getTextEditorContents ("name").trim());
        if (name.isEmpty() || ! safe->callbacks.sessionFileFor)
            return;
        const auto file = safe->callbacks.sessionFileFor (name);
        if (! file.getParentDirectory().exists())
            return save (file);
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::NoIcon).withTitle ("Replace session")
                                          .withMessage ("A session named \"" + name + "\" already exists. Replace it?")
                                          .withButton ("Replace", 1).withButton ("Cancel", 0),
                                      [save, file] (int replace) { if (replace == 1) save (file); });
    }), true);
   #else
    // Where and its name: the system's dialog (the session is a folder with that name)
    folder.createDirectory();
    fileChooser = std::make_unique<juce::FileChooser> ("Save session as", folder.getChildFile (suggestion));
    fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safe = juce::Component::SafePointer<SetupPanel> (this), save] (const juce::FileChooser& chooser)
    {
        const auto result = chooser.getResult();
        if (safe != nullptr && result != juce::File() && safe->callbacks.sessionFileFor)
            save (safe->callbacks.sessionFileFor (result.getFullPathName()));
    });
   #endif
}

void SetupPanel::open()
{
    // A session's file (or its folder)
    const auto folder = callbacks.getSessionsFolder ? callbacks.getSessionsFolder() : juce::File();
    fileChooser = std::make_unique<juce::FileChooser> ("Open session", folder, "*.xml");
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::canSelectDirectories,
                              [safe = juce::Component::SafePointer<SetupPanel> (this)] (const juce::FileChooser& chooser)
    {
        const auto result = chooser.getResult();
        if (safe == nullptr || result == juce::File() || ! safe->callbacks.sessionFileFor)
            return;
        const auto file = safe->callbacks.sessionFileFor (result.getFullPathName());
        if (! file.existsAsFile())
        {
            if (safe->notify)
                safe->notify ("No session in " + result.getFullPathName());
            return;
        }
        safe->loadSession (file);
    });
}

void SetupPanel::loadSession (const juce::File& file)
{
    if (file == juce::File())
        return;
    callbacks.loadSession (file);
    refreshSessions();
    // Back to the session (after the tap that loaded it: closing deletes this panel and the row that was tapped)
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<SetupPanel> (this)]
    {
        if (safe != nullptr && safe->onClose)
            safe->onClose();
    });
}

void SetupPanel::deleteSession (const juce::File& file)
{
    if (file == juce::File())
        return;
    const auto name = file.getFileNameWithoutExtension();
    juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::NoIcon).withTitle ("Delete session")
                                          .withMessage ("Delete the session \"" + name + "\"? Its folder (with its audio files and recordings) goes to the trash.")
                                          .withButton ("Delete", 1).withButton ("Cancel", 0),
                                  [safe = juce::Component::SafePointer<SetupPanel> (this), file, name] (int result)
    {
        if (safe == nullptr || result != 1)
            return;
        // Its folder (a session in a folder of its own), else its file
        auto toDelete = file.getParentDirectory().getFileName() == name ? file.getParentDirectory() : file;
        if (! toDelete.moveToTrash())
            toDelete.deleteRecursively();  // No trash (iOS)
        if (safe->callbacks.forgetSession)
            safe->callbacks.forgetSession (file);
        if (safe->notify)
            safe->notify ("Deleted session " + name);
        safe->list.deselectAllRows();
        safe->refreshSessions();
    });
}

void SetupPanel::paint (juce::Graphics& g)
{
    BottomSheet::paint (g);
    auto b = getLocalBounds().reduced (12, 8);
    auto top = b.removeFromTop (34);
    g.setColour (ShepherdColours::white);
    g.setFont (juce::Font (juce::FontOptions (18.0f, juce::Font::bold)));
    const auto title = "Setup  -  " + (shownCurrent != juce::File() ? "session " + shownCurrent.getFileNameWithoutExtension() : juce::String ("new session (not saved)"));
    g.drawText (title, top, juce::Justification::centredLeft, true);

    g.setColour (ShepherdColours::dimText);
    g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
   #if JUCE_IOS
    g.drawText ("SESSIONS", sessionsTitle, juce::Justification::centredLeft, false);
   #else
    g.drawText ("RECENT SESSIONS", sessionsTitle, juce::Justification::centredLeft, false);
   #endif
    g.drawText ("HARDWARE DEVICES", devicesTitle, juce::Justification::centredLeft, false);
    g.drawText ("AUDIO", audioTitle, juce::Justification::centredLeft, false);
    g.drawText ("PUSH", pushTitle, juce::Justification::centredLeft, false);
    g.setColour (pushStatusColour);
    g.setFont (juce::Font (juce::FontOptions (13.0f)));
    g.drawFittedText (pushStatusText, pushStatusArea, juce::Justification::centredLeft, 2);
    g.setColour (ShepherdColours::dimText);
    g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
    g.drawText ("FREESOUND", freesoundTitle, juce::Justification::centredLeft, false);
    {
        auto* freesound = callbacks.getFreesound ? callbacks.getFreesound() : nullptr;
        juce::String text;
        if (! FreesoundClient::hasApiKey())
            text = "Not available in this build (no API key)";
        else if (freesound != nullptr && freesound->isLoggedIn())
            text = "Logged in as " + freesound->getUsername() + (freesound->getPreferFullQuality() ? ": sounds download as their original files"
                                                                                                    : ": sounds download as HQ MP3 previews");
        else
            text = "Not logged in: sounds download as HQ MP3 previews. Log in to download the original files.";
        g.setFont (juce::Font (juce::FontOptions (13.0f)));
        g.drawFittedText (text, freesoundStatusArea, juce::Justification::centredLeft, 2);
    }
    if (! audioDeviceNode.isValid())
    {
        g.setFont (juce::Font (juce::FontOptions (15.0f)));
        g.drawText ("No audio engine", audioTitle.translated (0, 30), juce::Justification::centredLeft, false);
    }
}

void SetupPanel::resized()
{
    auto b = getLocalBounds().reduced (12, 8);
    auto top = b.removeFromTop (34);
    closeButton.setBounds (top.removeFromRight (90));
    b.removeFromTop (6);

    // Three columns: sessions, hardware devices and audio
    constexpr int gap = 16;
    const int width = b.getWidth() - 2 * gap;
    auto sessionsArea = b.removeFromLeft (width * 28 / 100);
    b.removeFromLeft (gap);
    auto devicesArea = b.removeFromLeft (width * 38 / 100);
    b.removeFromLeft (gap);
    auto audioArea = b;
    sessionsTitle = sessionsArea.removeFromTop (24);
    devicesTitle = devicesArea.removeFromTop (24);
    audioTitle = audioArea.removeFromTop (24);

    // Sessions: buttons on top, then the list
    auto buttons = sessionsArea.removeFromTop (44);
    std::vector<LedButton*> sessionButtons { &newButton, &saveButton, &saveAsButton };
    if (openButton.isVisible())
        sessionButtons.insert (sessionButtons.begin() + 1, &openButton);
    const int numSessionButtons = (int) sessionButtons.size();
    const int buttonWidth = juce::jmin (130, (buttons.getWidth() - (numSessionButtons - 1) * 6) / numSessionButtons);
    for (auto* button : sessionButtons)
    {
        button->setBounds (buttons.removeFromLeft (buttonWidth));
        buttons.removeFromLeft (6);
    }
    sessionsArea.removeFromTop (8);
    list.setBounds (sessionsArea);

    // Hardware devices: add buttons, then the list
    buttons = devicesArea.removeFromTop (44);
    const int numAddButtons = bluetoothButton.isVisible() ? 3 : 2;
    const int addWidth = juce::jmin (130, (buttons.getWidth() - 6 * (numAddButtons - 1)) / numAddButtons);
    addOutputButton.setBounds (buttons.removeFromLeft (addWidth));
    buttons.removeFromLeft (6);
    addInputButton.setBounds (buttons.removeFromLeft (addWidth));
    buttons.removeFromLeft (6);
    bluetoothButton.setBounds (buttons.removeFromLeft (addWidth));
    // Push, at the bottom of the devices column: the toggle and its status
    auto pushArea = devicesArea.removeFromBottom (24 + 44);
    devicesArea.removeFromBottom (10);
    pushTitle = pushArea.removeFromTop (24);
    auto pushRow = pushArea.removeFromTop (40);
    pushEnableButton.setBounds (pushRow.removeFromLeft (juce::jmin (200, pushRow.getWidth() / 2)));
    pushRow.removeFromLeft (10);
    pushStatusArea = pushRow.withHeight (44);

    devicesArea.removeFromTop (8);
    deviceList.setBounds (devicesArea);

    // Freesound, at the bottom of the audio column
    auto freesoundArea = audioArea.removeFromBottom (130);
    audioArea.removeFromBottom (10);
    freesoundTitle = freesoundArea.removeFromTop (24);
    freesoundStatusArea = freesoundArea.removeFromTop (40);
    freesoundArea.removeFromTop (6);
    auto freesoundButtons = freesoundArea.removeFromTop (44);
    freesoundLoginButton.setBounds (freesoundButtons.removeFromLeft (110));
    freesoundButtons.removeFromLeft (6);
    freesoundQualityButton.setBounds (freesoundButtons.removeFromLeft (juce::jmin (220, freesoundButtons.getWidth())));

    // Audio: a row for each setting
    juce::ComboBox* boxes[] = { &audioType, &audioOutput, &audioInput, &audioRate, &audioBuffer, &audioOutputs, &audioInputs };
    for (int i = 0; i < audioLabels.size(); ++i)
    {
        auto row = audioArea.removeFromTop (34);
        audioArea.removeFromTop (6);
        audioLabels[i]->setBounds (row.removeFromLeft (100));
        boxes[i]->setBounds (row);
    }
}

//==============================================================================
// Audio

void SetupPanel::refreshAudio()
{
    // The AUDIO_DEVICE node (see TrackAudioEngine::updateAudioDeviceNode): its properties are JSON
    auto json = [this] (const char* name) { return juce::JSON::parse (audioDeviceNode.getProperty (name).toString()); };
    const auto current = json ("current"), types = json ("types");
    auto fill = [] (juce::ComboBox& box, const juce::StringArray& items, const juce::String& selected)
    {
        box.clear (juce::dontSendNotification);
        box.addItemList (items, 1);
        box.setSelectedId (items.indexOf (selected) + 1, juce::dontSendNotification);
    };
    auto strings = [] (const juce::var& list)
    {
        juce::StringArray items;
        if (auto* array = list.getArray())
            for (const auto& item : *array)
                items.add (item.toString());
        return items;
    };
    juce::StringArray typeNames, outputs, inputs { "None" };
    for (const auto& type : types.getArray() != nullptr ? *types.getArray() : juce::Array<juce::var>())
    {
        typeNames.add (type["name"].toString());
        if (type["name"].toString() == current["type"].toString())
        {
            outputs = strings (type["outputs"]);
            inputs.addArray (strings (type["inputs"]));
        }
    }
    fill (audioType, typeNames, current["type"].toString());
    fill (audioOutput, outputs, current["outputDevice"].toString());
    fill (audioInput, inputs, current["inputDevice"].toString().isEmpty() ? "None" : current["inputDevice"].toString());
    juce::StringArray rates;
    for (const auto& rate : strings (json ("sampleRates")))
        rates.add (juce::String (juce::roundToInt (rate.getDoubleValue())));
    fill (audioRate, rates, juce::String (juce::roundToInt ((double) current["sampleRate"])));
    fill (audioBuffer, strings (json ("bufferSizes")), current["bufferSize"].toString());

    // Outputs: a stereo pair (or the last channel alone); inputs: none, the first 1, 2, 4, 8... or all
    auto channelsText = [] (const juce::var& channels)
    {
        auto* array = channels.getArray();
        if (array == nullptr || array->isEmpty())
            return juce::String ("None");
        const int first = (int) array->getFirst() + 1, last = (int) array->getLast() + 1;
        return first == last ? juce::String (first) : juce::String (first) + "-" + juce::String (last);
    };
    auto range = [] (int from, int to)
    {
        juce::Array<juce::var> channels;
        for (int i = from; i < to; ++i)
            channels.add (i);
        return juce::var (channels);
    };
    const auto outputNames = strings (json ("outputChannelNames")), inputNames = strings (json ("inputChannelNames"));
    audioOutputChoices.clear();
    juce::StringArray outputItems;
    for (int i = 0; i < outputNames.size(); i += 2)
    {
        audioOutputChoices.push_back (range (i, juce::jmin (i + 2, outputNames.size())));
        outputItems.add (channelsText (audioOutputChoices.back()));
    }
    audioInputChoices.clear();
    juce::StringArray inputItems;
    audioInputChoices.push_back (range (0, 0));
    inputItems.add ("None");
    for (int n = 1; n < inputNames.size(); n *= 2)
    {
        audioInputChoices.push_back (range (0, n));
        inputItems.add (channelsText (audioInputChoices.back()));
    }
    if (inputNames.size() > 0)
    {
        audioInputChoices.push_back (range (0, inputNames.size()));
        inputItems.add (channelsText (audioInputChoices.back()) + " (all)");
    }
    fill (audioOutputs, outputItems, channelsText (current["outputChannels"]));
    audioInputs.clear (juce::dontSendNotification);
    audioInputs.addItemList (inputItems, 1);
    for (int i = 0; i < (int) audioInputChoices.size(); ++i)
        if (channelsText (audioInputChoices[(size_t) i]) == channelsText (current["inputChannels"]))
            audioInputs.setSelectedId (i + 1, juce::dontSendNotification);
}

void SetupPanel::setAudio (const juce::String& property, const juce::var& value)
{
    // After the combo box's change (the device restarts; the node then shows the new setup)
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<SetupPanel> (this), property, value]
    {
        if (safe == nullptr || ! safe->callbacks.setAudioDevice)
            return;
        auto* setup = new juce::DynamicObject();
        setup->setProperty (property, value);
        const auto error = safe->callbacks.setAudioDevice (juce::var (setup));
        if (error.isNotEmpty() && safe->notify)
            safe->notify (error);
        safe->refreshAudio();
    });
}

//==============================================================================
// Hardware devices

namespace
{
    juce::String property (const juce::var& device, const char* name, const juce::String& fallback = {})
    {
        return device.getProperty (name, fallback).toString();
    }

    bool isOutput (const juce::var& device) { return property (device, "type", "output") == "output"; }

    juce::String portName (const juce::var& device)
    {
        return property (device, isOutput (device) ? "midiOutputDeviceName" : "midiInputDeviceName");
    }

    bool isPortConnected (const juce::var& device)
    {
        const auto port = portName (device);
        const auto available = isOutput (device) ? juce::MidiOutput::getAvailableDevices() : juce::MidiInput::getAvailableDevices();
        return std::any_of (available.begin(), available.end(), [&] (const auto& info) { return info.name == port; });
    }

    juce::StringArray availablePorts (bool output)
    {
        juce::StringArray names;
        for (const auto& info : output ? juce::MidiOutput::getAvailableDevices() : juce::MidiInput::getAvailableDevices())
            names.addIfNotAlreadyThere (info.name);
        return names;
    }
}

void SetupPanel::refreshPush()
{
    if (! callbacks.getPushStatus)
        return;
    const auto status = callbacks.getPushStatus();
    pushEnableButton.setLed (status.enabled ? ShepherdColours::green.darker (0.2f) : ShepherdColours::control);
    // MIDI, then the display
    juce::String text;
    bool ok = false;
    if (! status.enabled)
    {
        text = "Off";
    }
    else
    {
        ok = status.midiInOpen && status.midiOutOpen;
        if (ok)
            text = "MIDI: " + status.midiOut;
        else if (status.midiIn.isEmpty() && status.midiOut.isEmpty())
            text = "No Push found: connect it with USB";
        else
            text = "MIDI: can't open " + (status.midiOut.isNotEmpty() ? status.midiOut : status.midiIn);
        if (! status.displaySupported)
            text << "\nDisplay: not available on this platform";
        else if (status.display.isNotEmpty())
            text << "\nDisplay: " << status.display;
        else
            text << "\nDisplay: " << (status.displayError.isNotEmpty() ? status.displayError : juce::String ("not found"));
    }
    pushStatusText = text;
    pushStatusColour = ok ? ShepherdColours::green : ShepherdColours::dimText;
    repaint();
}

void SetupPanel::refreshDevices()
{
    const int selected = deviceList.getSelectedRow();
    devices.clear();
    const auto definitions = callbacks.getHardwareDevices ? callbacks.getHardwareDevices() : juce::var();
    if (auto* array = definitions.getArray())
        for (const auto& device : *array)
            if (device.isObject())
                devices.add (device);
    deviceList.updateContent();
    deviceList.deselectAllRows();
    if (juce::isPositiveAndBelow (selected, devices.size()))
        deviceList.selectRow (selected);
    deviceList.repaint();
}

/** A hardware device in the list: its name, type, port and channel, Edit and Delete. Tap: select it, double tap:
    edit it. */
class SetupPanel::DeviceRow : public juce::Component
{
public:
    explicit DeviceRow (SetupPanel& ownerToUse) : owner (ownerToUse)
    {
        editButton.onTap = [this] { owner.editDevice (row, false); };
        deleteButton.onTap = [this] { owner.deleteDevice (row); };
        addAndMakeVisible (editButton);
        addAndMakeVisible (deleteButton);
    }

    void set (int newRow, const juce::var& newDevice, bool isSelected)
    {
        row = newRow;
        device = newDevice;
        selected = isSelected;
        connected = isPortConnected (device);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds();
        if (selected)
        {
            g.setColour (ShepherdColours::control.brighter (0.15f));
            g.fillRect (b);
        }
        g.setColour (ShepherdColours::control);
        g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
        b = b.withTrimmedRight (getWidth() - textRight).reduced (12, 6);
        g.setColour (connected ? ShepherdColours::green : ShepherdColours::grayLight.darker (0.5f));
        g.fillEllipse (b.removeFromLeft (8).withSizeKeepingCentre (8, 8).toFloat());
        b.removeFromLeft (10);

        const auto name = property (device, "name", "NoName");
        const auto shortName = property (device, "shortName", name);
        auto nameArea = b.removeFromTop (b.getHeight() / 2 + 2);
        g.setColour (ShepherdColours::white);
        g.setFont (juce::Font (juce::FontOptions (17.0f, juce::Font::bold)));
        g.drawText (name + (shortName != name ? "  (" + shortName + ")" : juce::String()), nameArea, juce::Justification::centredLeft, true);

        juce::StringArray details;
        const bool output = isOutput (device);
        details.add (output ? "Output" : "Input");
        if (output && owner.callbacks.getDefinitionInUse)
            details.add (owner.callbacks.getDefinitionInUse (property (device, "name")));  // Its controls (device definition)
        details.add (portName (device).isNotEmpty() ? portName (device) : juce::String ("no MIDI port"));
        if (output)
            details.add ("ch " + property (device, "midiChannel", "1"));
        if ((bool) device.getProperty ("mpe", false))
            details.add ("MPE");
        if (! output && (bool) device.getProperty ("controlChangeMessagesAreRelative", false))
            details.add ("relative CCs");
        if (output && property (device, "audioInputChannels").isNotEmpty())
            details.add ("audio in " + property (device, "audioInputChannels"));

        g.setColour (ShepherdColours::dimText);
        g.setFont (juce::Font (juce::FontOptions (13.0f)));
        g.drawText (details.joinIntoString ("  -  "), b, juce::Justification::centredLeft, true);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (6, 7);
        deleteButton.setBounds (b.removeFromRight (juce::jmin (48, b.getHeight() + 10)));
        b.removeFromRight (6);
        editButton.setBounds (b.removeFromRight (56));
        textRight = b.getRight();
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.getDistanceFromDragStart() <= 8)
            owner.deviceList.selectRow (row);
    }

    void mouseDoubleClick (const juce::MouseEvent&) override { owner.editDevice (row, false); }

private:
    SetupPanel& owner;
    LedButton editButton { "Edit" }, deleteButton { "Delete", LedButton::Icon::deleteClip };
    int row = -1, textRight = 0;
    juce::var device;
    bool selected = false, connected = false;
};

juce::Component* SetupPanel::DeviceList::refreshComponentForRow (int row, bool selected, juce::Component* existing)
{
    auto* deviceRow = dynamic_cast<DeviceRow*> (existing);
    if (! juce::isPositiveAndBelow (row, owner.devices.size()))
    {
        delete existing;
        return nullptr;
    }
    if (deviceRow == nullptr)
    {
        delete existing;
        deviceRow = new DeviceRow (owner);
    }
    deviceRow->set (row, owner.devices[row], selected);
    return deviceRow;
}

void SetupPanel::saveDevices (const juce::Array<juce::var>& newDevices, const std::map<juce::String, juce::String>& renamed, const juce::String& message)
{
    const bool saved = callbacks.setHardwareDevices && callbacks.setHardwareDevices (juce::var (newDevices), renamed);
    if (notify)
        notify (saved ? message : juce::String ("Could not save hardwareDevices.json"));
    refreshDevices();
}

/** Edits the device at index (or a new one: index -1 an output, -2 an input) in a dialog. */
void SetupPanel::editDevice (int index, bool isNew)
{
    if (! isNew && ! juce::isPositiveAndBelow (index, devices.size()))
        return;
    juce::var device;
    if (isNew)
    {
        auto* object = new juce::DynamicObject();
        const bool output = index == -1;
        object->setProperty ("type", output ? "output" : "input");
        // A name not used yet
        juce::String name;
        for (int i = 1;; ++i)
        {
            name = (output ? "Output " : "Input ") + juce::String (i);
            if (std::none_of (devices.begin(), devices.end(), [&] (const auto& d) { return property (d, "name") == name || property (d, "shortName") == name; }))
                break;
        }
        object->setProperty ("name", name);
        object->setProperty ("shortName", name);
        const auto ports = availablePorts (output);
        object->setProperty (output ? "midiOutputDeviceName" : "midiInputDeviceName", ports.isEmpty() ? juce::String() : ports[0]);
        if (output)
            object->setProperty ("midiChannel", 1);
        device = juce::var (object);
    }
    else
    {
        device = devices[index].clone();
    }
    const bool output = isOutput (device);

    auto* window = new juce::AlertWindow (isNew ? (output ? "New output device" : "New input device") : "Edit " + property (device, "name"),
                                          output ? "A device that tracks play (its MIDI port and channel)" : "A controller (its MIDI port)",
                                          juce::MessageBoxIconType::NoIcon);
    window->addTextEditor ("name", property (device, "name"), "Name");
    window->addTextEditor ("shortName", property (device, "shortName", property (device, "name")), "Short name (what tracks show)");
    auto ports = availablePorts (output);
    const auto port = portName (device);
    if (port.isNotEmpty() && ! ports.contains (port))
        ports.add (port + " (not connected)");
    if (ports.isEmpty())
        ports.add ("(no MIDI ports)");
    window->addComboBox ("port", ports, "MIDI port");
    for (int i = 0; i < ports.size(); ++i)
        if (ports[i] == port || ports[i] == port + " (not connected)")
            window->getComboBoxComponent ("port")->setSelectedItemIndex (i, juce::dontSendNotification);
    if (window->getComboBoxComponent ("port")->getSelectedItemIndex() < 0)
        window->getComboBoxComponent ("port")->setSelectedItemIndex (0, juce::dontSendNotification);
    if (output)
    {
        juce::StringArray channels;
        for (int i = 1; i <= 16; ++i)
            channels.add (juce::String (i));
        window->addComboBox ("channel", channels, "MIDI channel (MPE: the manager channel, 1 or 16)");
        window->getComboBoxComponent ("channel")->setSelectedItemIndex (juce::jlimit (0, 15, (int) device.getProperty ("midiChannel", 1) - 1), juce::dontSendNotification);
    }
    window->addComboBox ("mpe", { "Standard MIDI", "MPE" }, "Expression");
    window->getComboBoxComponent ("mpe")->setSelectedItemIndex ((bool) device.getProperty ("mpe", false) ? 1 : 0, juce::dontSendNotification);
    juce::StringArray definitionNames;
    if (output)
    {
        window->addTextEditor ("audioInputChannels", property (device, "audioInputChannels"), "Audio inputs where its sound comes in (e.g. 1-2 or 3; empty: none)");
        // Its device definition: the names and MIDI CCs of its controls (knobs and Push 2 encoders)
        if (callbacks.getDefinitionNames)
        {
            definitionNames = callbacks.getDefinitionNames();
            juce::StringArray items { "Automatic (the one named as its short name)", "Generic CCs (0-127)" };
            items.addArray (definitionNames);
            window->addComboBox ("definition", items, "Device definition (its controls: names and MIDI CCs)");
            const auto choice = isNew || ! callbacks.getDefinitionChoice ? juce::String() : callbacks.getDefinitionChoice (property (device, "name"));
            const int selected = choice.isEmpty() ? 0 : choice == "-" ? 1 : 2 + definitionNames.indexOf (choice);
            window->getComboBoxComponent ("definition")->setSelectedItemIndex (juce::jmax (0, selected), juce::dontSendNotification);
        }
    }
    else
    {
        window->addComboBox ("relative", { "Absolute", "Relative" }, "Control changes");
        window->getComboBoxComponent ("relative")->setSelectedItemIndex ((bool) device.getProperty ("controlChangeMessagesAreRelative", false) ? 1 : 0, juce::dontSendNotification);
    }
    window->addButton (isNew ? "Add" : "Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    if (output && callbacks.editDefinition)
        window->addButton ("Edit controls...", 2);  // Saves, then edits its definition (names and MIDI CCs)
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<SetupPanel> (this), window, device, index, isNew, output, definitionNames] (int result)
    {
        if (safe == nullptr || (result != 1 && result != 2))
            return;
        const auto name = window->getTextEditorContents ("name").trim();
        auto shortName = window->getTextEditorContents ("shortName").trim();
        if (shortName.isEmpty())
            shortName = name;
        if (name.isEmpty())
        {
            if (safe->notify)
                safe->notify ("A device needs a name");
            return;
        }
        // Tracks find their device by its short name, which can't be repeated
        for (int i = 0; i < safe->devices.size(); ++i)
        {
            if (i != index && property (safe->devices[i], "shortName", property (safe->devices[i], "name")) == shortName)
            {
                if (safe->notify)
                    safe->notify ("There is already a device named " + shortName);
                return;
            }
        }
        auto* object = device.getDynamicObject();
        const auto oldShortName = property (device, "shortName", property (device, "name"));
        const auto oldName = property (device, "name");
        object->setProperty ("name", name);
        object->setProperty ("shortName", shortName);
        auto port = window->getComboBoxComponent ("port")->getText();
        if (port == "(no MIDI ports)")
            port = {};
        object->setProperty (output ? "midiOutputDeviceName" : "midiInputDeviceName", port.upToLastOccurrenceOf (" (not connected)", false, false));
        const bool mpe = window->getComboBoxComponent ("mpe")->getSelectedItemIndex() == 1;
        if (mpe)
            object->setProperty ("mpe", true);
        else
            object->removeProperty ("mpe");
        if (output)
        {
            object->setProperty ("midiChannel", window->getComboBoxComponent ("channel")->getSelectedItemIndex() + 1);
            const auto audioInputs = window->getTextEditorContents ("audioInputChannels").trim();
            if (audioInputs.isNotEmpty())
                object->setProperty ("audioInputChannels", audioInputs);
            else
                object->removeProperty ("audioInputChannels");
        }
        else
        {
            object->setProperty ("controlChangeMessagesAreRelative", window->getComboBoxComponent ("relative")->getSelectedItemIndex() == 1);
        }
        auto newDevices = safe->devices;
        std::map<juce::String, juce::String> renamed;
        if (isNew)
        {
            newDevices.add (device);
        }
        else
        {
            newDevices.set (index, device);
            if (oldShortName != shortName)
                renamed[oldShortName] = shortName;
        }
        safe->saveDevices (newDevices, renamed, (isNew ? "Added " : "Saved ") + name);
        if (auto* definitionBox = window->getComboBoxComponent ("definition"); definitionBox != nullptr && safe->callbacks.setDefinitionChoice)
        {
            // After saving (the device exists with its new name)
            const int selected = definitionBox->getSelectedItemIndex();
            const auto choice = selected <= 0 ? juce::String() : selected == 1 ? juce::String ("-") : definitionNames[selected - 2];
            safe->callbacks.setDefinitionChoice (isNew ? name : oldName, name, choice);
            safe->refreshDevices();
        }
        if (isNew)
            safe->deviceList.selectRow (safe->devices.size() - 1);
        if (result == 2 && safe->callbacks.editDefinition)
            safe->callbacks.editDefinition (name);
    }), true);
}

void SetupPanel::deleteDevice (int index)
{
    if (! juce::isPositiveAndBelow (index, devices.size()))
        return;
    const auto name = property (devices[index], "name");
    juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::NoIcon).withTitle ("Delete device")
                                      .withMessage ("Delete the device \"" + name + "\"? The tracks that play it will play nothing.")
                                      .withButton ("Delete", 1).withButton ("Cancel", 0),
                                  [safe = juce::Component::SafePointer<SetupPanel> (this), index, name] (int result)
    {
        if (safe == nullptr || result != 1 || ! juce::isPositiveAndBelow (index, safe->devices.size()))
            return;
        auto newDevices = safe->devices;
        newDevices.remove (index);
        safe->deviceList.deselectAllRows();
        safe->saveDevices (newDevices, {}, "Deleted " + name);
    });
}
