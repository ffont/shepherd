/*
  ==============================================================================

    DeviceDefinitions.h

    Device definitions: "presets" of the external instruments (hardware
    devices), as the Python controller's device definition files
    (<data location>/device_definitions/<name>.json, the same format):

        {
            "default_layout": "lmelodic",           // Pad layout: lmelodic, lrhythmic or lslices (optional)
            "midi_cc": [                            // The MIDI CC controls, by section (optional)
                { "section": "Filter",
                  "controls": [ ["Cutoff", 74], ["Reso", 71] ],
                  "control_value_label_maps": { "Wave": { "0": "Saw", "64": "Square" } } }
            ],
            ...                                     // Other keys (e.g. presets: n_banks, bank_names) are kept
        }

    Each output device uses one definition: the one chosen for it (in the track
    panel; saved in <data location>/deviceDefinitionAssignments.json) or, if
    none was chosen, the one named as the device's short name (as the Python
    controller did). Without a definition, a device has the generic controls:
    CC 0..127 in sections of 16.

    The controls of a device are shown 8 at a time (a page of a section): the
    knobs and the Push 2 encoders change them (MIDI CC messages to the device,
    whose last values the sequencer keeps), the Push 2 upper row chooses the
    section and Page left/right the page. The section and page of each device
    are kept here, shared by the Push 2 and the track panel. The names of the
    controls can be changed in the track panel (tap a knob's name; it changes
    the file).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "Sequencer.h"


struct DeviceDefinition
{
    struct Control
    {
        juce::String name, section;
        int cc = 0;
        std::map<int, juce::String> valueLabels;
        juce::String labelFor (int value) const
        {
            const auto it = valueLabels.find (value);
            return it != valueLabels.end() ? it->second : juce::String (value);
        }
    };

    juce::String name;  // The file name without extension; empty: the generic definition
    juce::File file;
    std::vector<Control> controls;
    juce::StringArray sections;
    juce::String defaultLayout;  // "lmelodic", "lrhythmic", "lslices" or empty
    juce::var json;              // The whole file

    bool isGeneric() const { return name.isEmpty(); }
    std::vector<const Control*> controlsInSection (const juce::String& section) const;

    static DeviceDefinition generic();
    static std::optional<DeviceDefinition> fromFile (const juce::File& file);
};


class DeviceDefinitions
{
public:
    explicit DeviceDefinitions (Sequencer& sequencerToUse);

    /** Reads the definition files again. */
    void reload();
    const std::vector<DeviceDefinition>& getAll() const { return definitions; }
    juce::File getFolder() const;

    /** The definition a device uses (the generic one if none), by the device's name or short name. */
    const DeviceDefinition& forDevice (const juce::String& deviceName);
    /** The name of the definition chosen for a device (empty: none chosen, the one named as its short name, if any). */
    juce::String getAssignedName (const juce::String& deviceName) const;
    /** Chooses a device's definition ("" for the generic controls). */
    void assign (const juce::String& deviceName, const juce::String& definitionName);
    /** No definition chosen for a device: it uses the one named as its short name (if any). */
    void clearAssignment (const juce::String& deviceName);
    /** A device was renamed (its name): its chosen definition follows it. */
    void deviceRenamed (const juce::String& oldName, const juce::String& newName);

    /** Creates a definition file (a copy of the device's current definition, or the generic controls) with a name not
        used yet (based on the one given) and chooses it for the device. Returns its name, or empty if it failed. */
    juce::String createFor (const juce::String& deviceName, const juce::String& requestedName);

    /** Saves a definition (its controls in their order; its sections in the order they first appear) as <name>.json:
        over the file of the definition named originalName if the name is still its name (keeping its other keys, e.g.
        presets, and its controls' value labels), or as a new file (a name not used yet). Returns the name it was saved
        with ("" if it failed). */
    juce::String saveDefinition (const juce::String& originalName, const juce::String& requestedName,
                                 const std::vector<DeviceDefinition::Control>& controls);

    /** Saves a definition from JSON (see ACTION_ADDRESS_DEVICE_SAVE_DEFINITION): the file's format (written as given,
        keeping the other keys of a definition with that name), or the definition editor's controls. Returns the name
        it was saved with ("" if it failed). */
    juce::String saveDefinitionJson (const juce::String& name, const juce::var& json);

    /** Renames a control of the device's definition (in its file; not the generic one). Returns whether it did. */
    bool renameControl (const juce::String& deviceName, const juce::String& section, int cc, const juce::String& oldName, const juce::String& newName);

    // The section and page shown of a device's controls
    struct View { int section = 0, page = 0; };
    View getView (const juce::String& deviceName);
    void setSection (const juce::String& deviceName, int section);
    void changePage (const juce::String& deviceName, int delta);
    int getNumPages (const juce::String& deviceName);
    /** The (up to 8) controls of the page shown. */
    std::vector<const DeviceDefinition::Control*> getPageControls (const juce::String& deviceName);

    /** The output device of a track (its name as the track has it, empty if none), its state and its CC values. */
    juce::String getTrackDeviceName (int trackIndex) const;
    juce::ValueTree getDeviceState (const juce::String& deviceName) const;
    int getValue (const juce::String& deviceName, int cc) const;
    /** Sends a CC to the device (the sequencer keeps its value). */
    void sendValue (const juce::String& deviceName, int cc, int value);

private:
    juce::String canonicalName (const juce::String& deviceName) const;  // The device's name (not its short name)
    void loadAssignments();
    void saveAssignments();
    void updateStateNode();
    juce::File getAssignmentsFile() const;

    Sequencer& sequencer;
    std::vector<DeviceDefinition> definitions;
    DeviceDefinition genericDefinition = DeviceDefinition::generic();
    std::map<juce::String, juce::String> assignments;  // Device name -> definition name
    std::map<juce::String, View> views;                // Device name -> section and page shown
};
