/*
  ==============================================================================

    SetupPanel.h

    The setup panel (Setup button), sliding up from the bottom like the other
    panels:

    - Sessions: the sessions saved in the data location (<name>.xml, the
      Python controller's slots are named with their number), the most
      recent first, the current one marked. New (an empty session), Save (the
      current session, over its file) and Save as (a new name) on top; each
      session has its Load and Delete (to the trash) buttons; double tap a
      session to load it, long press it to rename it. The title shows the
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
        std::function<void (const juce::String&)> setCurrentSession;    // After renaming the current session's file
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

    class SessionRow;
    int getNumRows() override { return (int) sessions.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override {}
    juce::Component* refreshComponentForRow (int row, bool selected, juce::Component* existing) override;

    juce::String selectedSession() const;
    void saveAs();
    void loadSession (const juce::String& name);
    void deleteSession (const juce::String& name);
    void renameSession (const juce::String& name);
    juce::File sessionFile (const juce::String& name) const;

    static constexpr int numSettings = 5;
    Callbacks callbacks;
    std::vector<SessionFile> sessions;
    juce::String shownCurrent;
    juce::ListBox list { "Sessions", this };
    LedButton closeButton { "Close" }, audioSettingsButton { "Audio settings" }, newButton { "New" }, saveButton { "Save" }, saveAsButton { "Save as..." };
    struct SettingRow
    {
        juce::Label title, value;
        LedButton down { "-" }, up { "+" };
    };
    std::array<SettingRow, numSettings> settings;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SetupPanel)
};
