/*
  ==============================================================================

    SetupPanel.h

    The setup panel (Setup button), sliding up from the bottom like the other
    panels:

    - Sessions: on macOS (and Windows, Linux) the sessions opened or saved
      last, the last one first; on iPad the sessions in the sessions folder
      (in Shepherd's folder of the app's documents, also in the Files app),
      the most recent first. The current one is marked. New (an empty
      session), Open... (a session anywhere, with the system's dialog; not on
      iPad), Save (the current session, in its folder) and Save as (with the
      system's dialog, or a name on iPad) on top; each session has its Load
      and Delete (its folder to the trash) buttons; double tap a session to
      load it. A session is a folder with its name (see Sequencer.h).
    - Hardware devices: the MIDI devices of hardwareDevices.json, outputs
      (what tracks play: a MIDI port and channel, standard MIDI or MPE, and
      the audio inputs where its sound comes back, and its device definition:
      the names and MIDI CCs of its controls, edited with "Edit controls..."
      in its dialog, see DefinitionEditor) and inputs (controllers: a
      MIDI port, standard MIDI or MPE, absolute or relative CCs). + Output and
      + Input add one (Bluetooth pairs Bluetooth MIDI controllers: once paired
      their ports are listed with the others); tap a device to select it, double tap it (or Edit) to
      edit it, Delete removes it (the tracks that played it keep its name, and
      play it again if a device with that short name is added). The devices
      are created again when they change. The dot is green when the device's
      MIDI port is connected.
    - Push (below the hardware devices): "Use Push as controller", and
      whether its MIDI (the Push's User port, found by its name) and its
      display are connected. See ShepherdUI::setPushEnabled and Push2Hardware.
    - Audio: the audio device, its inputs and outputs, sample rate and buffer
      size: read from the state's AUDIO_DEVICE node and changed with the
      /audio/setDevice action (as API clients do).

    It is expanded (from below the track buttons). The setup page's knobs
    (tempo, meter, fixed length, fixed velocity, metronome) keep working while
    it is open, also on a Push 2.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "ShepherdWidgets.h"


class SetupPanel : public BottomSheet,
                   private juce::ListBoxModel,
                   private juce::ValueTree::Listener
{
public:
    /** A real Push as controller (ShepherdUI::getPushStatus). */
    struct PushStatus
    {
        bool enabled = false;
        juce::String midiIn, midiOut;          // The ports used (empty: none)
        bool midiInOpen = false, midiOutOpen = false;
        juce::String display, displayError;    // "Push 2" or "Push 3" when connected; why it isn't
        bool displaySupported = false;         // Whether this platform can send frames to the display
    };

    struct Callbacks
    {
        std::function<juce::Array<juce::File>()> getSessions;          // The sessions' files to list
        std::function<juce::File()> getSessionsFolder;                  // Where sessions are saved by name
        std::function<juce::File()> getCurrentSession;                  // Its file (invalid: not saved yet)
        std::function<juce::File (const juce::String& nameOrPath)> sessionFileFor;  // See Sequencer::sessionFileFor
        std::function<void (const juce::File&)> saveSession, loadSession;
        std::function<void (const juce::File&)> forgetSession;          // Deleted: not in the recent sessions
        std::function<void()> newSession;
        std::function<juce::var()> getHardwareDevices;                  // The array of hardwareDevices.json
        std::function<bool (const juce::var&, const std::map<juce::String, juce::String>& renamedShortNames)> setHardwareDevices;
        std::function<juce::ValueTree()> getAudioDeviceNode;            // The AUDIO_DEVICE node (invalid: no audio)
        std::function<juce::String (const juce::var& setup)> setAudioDevice;  // /audio/setDevice; returns the error
        std::function<class FreesoundClient*()> getFreesound;              // nullptr: no Freesound
        // Device definitions (the controls of output devices, see DeviceDefinitions.h): their names, the one chosen for
        // a device ("": automatic, by its short name; "-": the generic CCs), choosing one, and the one it uses
        std::function<juce::StringArray()> getDefinitionNames;
        std::function<juce::String (const juce::String& deviceName)> getDefinitionChoice;
        std::function<void (const juce::String& oldDeviceName, const juce::String& deviceName, const juce::String& choice)> setDefinitionChoice;
        std::function<juce::String (const juce::String& deviceName)> getDefinitionInUse;
        std::function<void (const juce::String& deviceName)> editDefinition;  // Its definition's controls (or a new one)
        std::function<PushStatus()> getPushStatus;
        std::function<void (bool)> setPushEnabled;
    };

    explicit SetupPanel (Callbacks callbacksToUse);
    ~SetupPanel() override;

    void update() override;
    bool isExpanded() const override { return true; }
    void paint (juce::Graphics& g) override;
    void resized() override;

    /** Reads the saved sessions again. */
    void refreshSessions();
    /** Saves the current session with another name (asks where). */
    void saveAs();
    /** Reads the hardware devices again. */
    void refreshDevices();
    /** Shows the Push's settings and status again. */
    void refreshPush();

private:
    struct SessionFile { juce::File file; juce::String name; juce::Time modified; };

    class SessionRow;
    int getNumRows() override { return (int) sessions.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override {}
    juce::Component* refreshComponentForRow (int row, bool selected, juce::Component* existing) override;

    juce::File selectedSession() const;
    void open();
    void loadSession (const juce::File& file);
    void deleteSession (const juce::File& file);
    std::unique_ptr<juce::FileChooser> fileChooser;

    // Hardware devices
    class DeviceRow;
    struct DeviceList : public juce::ListBoxModel
    {
        explicit DeviceList (SetupPanel& ownerToUse) : owner (ownerToUse) {}
        int getNumRows() override { return owner.devices.size(); }
        void paintListBoxItem (int, juce::Graphics&, int, int, bool) override {}
        juce::Component* refreshComponentForRow (int row, bool selected, juce::Component* existing) override;
        SetupPanel& owner;
    };
    void editDevice (int index, bool isNew);
    void deleteDevice (int index);
    void saveDevices (const juce::Array<juce::var>& newDevices, const std::map<juce::String, juce::String>& renamed, const juce::String& message);

    Callbacks callbacks;
    std::vector<SessionFile> sessions;
    juce::File shownCurrent;
    juce::ListBox list { "Sessions", this };
    juce::Array<juce::var> devices;  // The definitions (objects)
    DeviceList deviceListModel { *this };
    juce::ListBox deviceList { "Hardware devices", &deviceListModel };
    LedButton closeButton { "Close" }, newButton { "New" }, openButton { "Open..." }, saveButton { "Save" }, saveAsButton { "Save as..." },
              addOutputButton { "+ Output" }, addInputButton { "+ Input" }, bluetoothButton { "Bluetooth" };
    juce::MidiDeviceListConnection midiDeviceListConnection;  // The devices' dots follow the ports connected
    // Audio: the device's settings (see refreshAudio)
    juce::ValueTree audioDeviceNode;
    juce::ComboBox audioType, audioOutput, audioInput, audioRate, audioBuffer, audioOutputs, audioInputs;
    juce::OwnedArray<juce::Label> audioLabels;
    std::vector<juce::var> audioOutputChoices, audioInputChoices;  // The channels of each item of audioOutputs/audioInputs
    void refreshAudio();
    void setAudio (const juce::String& property, const juce::var& value);
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override { refreshAudio(); }
    juce::Rectangle<int> sessionsTitle, devicesTitle, audioTitle;

    // Push (below the hardware devices)
    LedButton pushEnableButton { "Use Push as controller" };
    juce::Rectangle<int> pushTitle, pushStatusArea;
    juce::String pushStatusText;
    juce::Colour pushStatusColour;

    // Freesound (below the audio): logging in (to download the original files) and preferring them
    LedButton freesoundLoginButton { "Log in" }, freesoundQualityButton { "Prefer full quality" };
    juce::Rectangle<int> freesoundTitle, freesoundStatusArea;
    void logInToFreesound();
    void updateFreesound();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SetupPanel)
};
