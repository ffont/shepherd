/*
  ==============================================================================

    SetupPanel.h

    The setup panel (Setup button), sliding up from the bottom like the other
    panels:

    - Sessions: the sessions saved in the data location (<name>.xml, the
      Python controller's slots are named with their number), the most
      recent first. New (an empty session), Save (the current session, over
      its file), Save as (a new name), Load and Delete (to the trash) the
      selected one (double tap a session to load it). The title shows the
      current session.
    - Settings: tempo, meter, fixed length, fixed velocity and metronome, with
      -/+ buttons (the same settings as the setup page's knobs, which keep
      working while the panel is open, also on a Push 2).
    - Audio settings: the audio device, its inputs and outputs.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "ShepherdWidgets.h"


class SetupPanel : public BottomSheet,
                   private juce::ListBoxModel
{
public:
    struct Callbacks
    {
        std::function<juce::File()> getFolder;                          // Where the sessions are
        std::function<juce::String()> getCurrentSession;                // Empty: not saved yet
        std::function<void (const juce::String&)> saveSession, loadSession;
        std::function<void()> newSession;
        std::function<std::array<PushDisplay::KnobInfo, 8>()> getSettings;  // The setup knobs (0..4: the settings)
        std::function<void (int setting, int increment)> changeSetting;
        std::function<void()> showAudioSettings;
    };

    explicit SetupPanel (Callbacks callbacksToUse);
    ~SetupPanel() override;

    void update() override;
    void paint (juce::Graphics& g) override;
    void resized() override;

    /** Reads the saved sessions again. */
    void refreshSessions();

private:
    struct SessionFile { juce::String name; juce::Time modified; };

    int getNumRows() override { return (int) sessions.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void selectedRowsChanged (int) override { updateButtons(); }

    juce::String selectedSession() const;
    void updateButtons();
    void saveAs();
    void loadSelected();
    void deleteSelected();

    static constexpr int numSettings = 5;
    Callbacks callbacks;
    std::vector<SessionFile> sessions;
    juce::String shownCurrent;
    juce::ListBox list { "Sessions", this };
    LedButton closeButton { "Close" }, audioSettingsButton { "Audio settings" }, newButton { "New" }, saveButton { "Save" }, saveAsButton { "Save as..." },
              loadButton { "Load" }, deleteButton { "Delete" };
    struct SettingRow
    {
        juce::Label title, value;
        LedButton down { "-" }, up { "+" };
    };
    std::array<SettingRow, numSettings> settings;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SetupPanel)
};
