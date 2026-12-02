/*
  ==============================================================================

    SetupPanel.cpp

  ==============================================================================
*/

#include "SetupPanel.h"

SetupPanel::SetupPanel (Callbacks callbacksToUse) : callbacks (std::move (callbacksToUse))
{
    list.setRowHeight (46);
    list.setColour (juce::ListBox::backgroundColourId, ShepherdColours::panel.darker (0.5f));
    list.setColour (juce::ListBox::outlineColourId, ShepherdColours::control);
    list.setOutlineThickness (1);
    addAndMakeVisible (list);

    closeButton.onTap = [this] { if (onClose) onClose(); };
    audioSettingsButton.onTap = [this] { if (callbacks.showAudioSettings) callbacks.showAudioSettings(); };
    newButton.onTap = [this]
    {
        if (callbacks.newSession)
            callbacks.newSession();
        refreshSessions();
    };
    saveButton.onTap = [this]
    {
        const auto current = callbacks.getCurrentSession ? callbacks.getCurrentSession() : juce::String();
        if (current.isEmpty())
            return saveAs();
        callbacks.saveSession (current);
        refreshSessions();
    };
    saveAsButton.onTap = [this] { saveAs(); };
    loadButton.onTap = [this] { loadSelected(); };
    deleteButton.onTap = [this] { deleteSelected(); };
    for (auto* button : { &closeButton, &audioSettingsButton, &newButton, &saveButton, &saveAsButton, &loadButton, &deleteButton })
        addAndMakeVisible (button);

    for (int i = 0; i < numSettings; ++i)
    {
        auto& row = settings[(size_t) i];
        row.title.setFont (juce::Font (juce::FontOptions (13.0f)));
        row.title.setColour (juce::Label::textColourId, ShepherdColours::dimText);
        row.value.setFont (juce::Font (juce::FontOptions (20.0f, juce::Font::bold)));
        row.value.setJustificationType (juce::Justification::centred);
        for (auto* label : { &row.title, &row.value })
        {
            label->setInterceptsMouseClicks (false, false);
            addAndMakeVisible (label);
        }
        row.down.onTap = [this, i] { callbacks.changeSetting (i, -1); update(); };
        row.up.onTap = [this, i] { callbacks.changeSetting (i, 1); update(); };
        if (i == 0)
        {
            // Tempo: hold for steps of 10
            row.down.onLongPress = [this] { callbacks.changeSetting (0, -10); update(); };
            row.up.onLongPress = [this] { callbacks.changeSetting (0, 10); update(); };
        }
        if (i == 4)
        {
            row.down.setLabel ("Off");
            row.up.setLabel ("On");
        }
        addAndMakeVisible (row.down);
        addAndMakeVisible (row.up);
    }
    refreshSessions();
    update();
}

SetupPanel::~SetupPanel()
{
    list.setModel (nullptr);
}

void SetupPanel::refreshSessions()
{
    const auto previouslySelected = selectedSession();
    sessions.clear();
    if (callbacks.getFolder)
        for (const auto& file : callbacks.getFolder().findChildFiles (juce::File::findFiles, false, "*.xml"))
            sessions.push_back ({ file.getFileNameWithoutExtension(), file.getLastModificationTime() });
    std::sort (sessions.begin(), sessions.end(), [] (const auto& a, const auto& b) { return a.modified > b.modified; });
    list.updateContent();
    // Keep the selection, or select the current session
    const auto toSelect = previouslySelected.isNotEmpty() ? previouslySelected : (callbacks.getCurrentSession ? callbacks.getCurrentSession() : juce::String());
    list.deselectAllRows();
    for (size_t i = 0; i < sessions.size(); ++i)
        if (sessions[i].name == toSelect)
            list.selectRow ((int) i);
    list.repaint();
    updateButtons();
}

juce::String SetupPanel::selectedSession() const
{
    const int row = list.getSelectedRow();
    return juce::isPositiveAndBelow (row, (int) sessions.size()) ? sessions[(size_t) row].name : juce::String();
}

void SetupPanel::updateButtons()
{
    const bool hasSelection = selectedSession().isNotEmpty();
    loadButton.setEnabledLook (hasSelection);
    deleteButton.setEnabledLook (hasSelection);
}

void SetupPanel::update()
{
    const auto current = callbacks.getCurrentSession ? callbacks.getCurrentSession() : juce::String();
    if (current != shownCurrent)
    {
        shownCurrent = current;
        list.repaint();
        repaint();
    }
    if (! callbacks.getSettings)
        return;
    const auto knobs = callbacks.getSettings();
    for (int i = 0; i < numSettings; ++i)
    {
        auto& row = settings[(size_t) i];
        row.title.setText (knobs[(size_t) i].title, juce::dontSendNotification);
        row.value.setText (knobs[(size_t) i].value, juce::dontSendNotification);
        row.value.setColour (juce::Label::textColourId, knobs[(size_t) i].colour);
    }
    const bool metronomeOn = knobs[4].value == "On";
    settings[4].up.setLed (metronomeOn ? ShepherdColours::green : ShepherdColours::control);
    settings[4].down.setLed (metronomeOn ? ShepherdColours::control : ShepherdColours::grayLight.darker (0.4f));
}

void SetupPanel::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected)
{
    if (! juce::isPositiveAndBelow (row, (int) sessions.size()))
        return;
    const auto& session = sessions[(size_t) row];
    auto b = juce::Rectangle<int> (width, height);
    if (selected)
    {
        g.setColour (ShepherdColours::control.brighter (0.15f));
        g.fillRect (b);
    }
    g.setColour (ShepherdColours::control);
    g.drawHorizontalLine (height - 1, 0.0f, (float) width);
    b = b.reduced (12, 0);
    const bool isCurrent = session.name == shownCurrent;
    if (isCurrent)
    {
        g.setColour (ShepherdColours::orange);
        g.fillEllipse (b.removeFromLeft (8).withSizeKeepingCentre (8, 8).toFloat());
        b.removeFromLeft (8);
    }
    g.setColour (ShepherdColours::dimText);
    g.setFont (juce::Font (juce::FontOptions (13.0f)));
    g.drawText (session.modified.formatted ("%d %b %Y %H:%M"), b.removeFromRight (140), juce::Justification::centredRight, false);
    g.setColour (ShepherdColours::white);
    g.setFont (juce::Font (juce::FontOptions (17.0f, isCurrent ? juce::Font::bold : juce::Font::plain)));
    g.drawText (session.name, b, juce::Justification::centredLeft, true);
}

void SetupPanel::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    list.selectRow (row);
    loadSelected();
}

void SetupPanel::saveAs()
{
    // A name not used yet, as a suggestion
    juce::String suggestion;
    for (int i = 1;; ++i)
    {
        suggestion = "Session " + juce::String (i);
        if (std::none_of (sessions.begin(), sessions.end(), [&] (const auto& s) { return s.name == suggestion; }))
            break;
    }
    auto* window = new juce::AlertWindow ("Save session as", "The session's name:", juce::MessageBoxIconType::NoIcon);
    window->addTextEditor ("name", suggestion, "Name");
    window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<SetupPanel> (this), window] (int result)
    {
        if (safe == nullptr || result != 1)
            return;
        const auto name = juce::File::createLegalFileName (window->getTextEditorContents ("name").trim());
        if (name.isEmpty())
            return;
        const bool exists = std::any_of (safe->sessions.begin(), safe->sessions.end(), [&] (const auto& s) { return s.name == name; });
        auto save = [safe, name]
        {
            if (safe == nullptr)
                return;
            safe->callbacks.saveSession (name);
            safe->list.deselectAllRows();
            safe->refreshSessions();
        };
        if (! exists)
            return save();
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::NoIcon).withTitle ("Replace session")
                                          .withMessage ("A session named \"" + name + "\" already exists. Replace it?")
                                          .withButton ("Replace", 1).withButton ("Cancel", 0),
                                      [save] (int replace) { if (replace == 1) save(); });
    }), true);
}

void SetupPanel::loadSelected()
{
    const auto name = selectedSession();
    if (name.isEmpty())
        return;
    callbacks.loadSession (name);
    refreshSessions();
}

void SetupPanel::deleteSelected()
{
    const auto name = selectedSession();
    if (name.isEmpty() || ! callbacks.getFolder)
        return;
    juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::NoIcon).withTitle ("Delete session")
                                          .withMessage ("Delete the session \"" + name + "\"? Its file goes to the trash.")
                                          .withButton ("Delete", 1).withButton ("Cancel", 0),
                                  [safe = juce::Component::SafePointer<SetupPanel> (this), name] (int result)
    {
        if (safe == nullptr || result != 1)
            return;
        auto file = safe->callbacks.getFolder().getChildFile (name + ".xml");
        if (! file.moveToTrash())
            file.deleteFile();  // No trash (iOS)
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
    const auto title = "Setup  -  " + (shownCurrent.isNotEmpty() ? "session " + shownCurrent : juce::String ("new session (not saved)"));
    g.drawText (title, top, juce::Justification::centredLeft, true);

    // Section titles
    b.removeFromTop (6);
    auto sessionsArea = b.removeFromLeft (b.getWidth() * 6 / 10);
    b.removeFromLeft (16);
    g.setColour (ShepherdColours::dimText);
    g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
    g.drawText ("SESSIONS", sessionsArea.removeFromTop (20), juce::Justification::centredLeft, false);
    g.drawText ("SETTINGS", b.removeFromTop (20), juce::Justification::centredLeft, false);
}

void SetupPanel::resized()
{
    auto b = getLocalBounds().reduced (12, 8);
    auto top = b.removeFromTop (34);
    closeButton.setBounds (top.removeFromRight (90));
    top.removeFromRight (8);
    audioSettingsButton.setBounds (top.removeFromRight (140));
    b.removeFromTop (6);

    // Sessions: buttons on top, then the list
    auto sessionsArea = b.removeFromLeft (b.getWidth() * 6 / 10);
    b.removeFromLeft (16);
    sessionsArea.removeFromTop (24);
    auto buttons = sessionsArea.removeFromTop (44);
    const int buttonWidth = (buttons.getWidth() - 4 * 6) / 5;
    for (auto* button : { &newButton, &saveButton, &saveAsButton, &loadButton, &deleteButton })
    {
        button->setBounds (buttons.removeFromLeft (buttonWidth));
        buttons.removeFromLeft (6);
    }
    sessionsArea.removeFromTop (8);
    list.setBounds (sessionsArea);

    // Settings: a row each (title, -, value, +)
    b.removeFromTop (24);
    const int rowHeight = juce::jmin (56, b.getHeight() / numSettings);
    for (auto& row : settings)
    {
        auto r = b.removeFromTop (rowHeight).reduced (0, 4);
        row.title.setBounds (r.removeFromLeft (juce::jmin (130, r.getWidth() / 3)));
        const int button = juce::jmin (64, r.getWidth() / 4);
        row.down.setBounds (r.removeFromLeft (button));
        row.up.setBounds (r.removeFromRight (button));
        row.value.setBounds (r);
    }
}
