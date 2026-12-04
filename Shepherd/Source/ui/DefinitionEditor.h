/*
  ==============================================================================

    DefinitionEditor.h

    Editing a device definition (the controls of an external device, see
    DeviceDefinitions.h) in a panel over the UI: its name and a table of its
    controls, a row each: the section it is in (sections group the controls,
    8 knobs a page), its name and its MIDI CC. Rows can be added (+ Control,
    in the last row's section; + Section, in a new one), removed and moved.
    Opened from Setup > Hardware devices > Edit (an output) > Edit controls:
    the device's definition, or a new one if it has none. Saving with another
    name saves a copy.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "DeviceDefinitions.h"
#include "ShepherdWidgets.h"

class DefinitionEditor : public juce::Component,
                         private juce::ListBoxModel
{
public:
    /** The definition to edit (a generic one: a new definition, named as the device). */
    DefinitionEditor (const juce::String& deviceName, const DeviceDefinition& definition);
    ~DefinitionEditor() override;

    /** Save: the name the definition had ("" if new), its name and its controls. Returns whether it was saved. */
    std::function<bool (const juce::String& originalName, const juce::String& name, const std::vector<DeviceDefinition::Control>& controls)> onSave;
    std::function<void()> onClose;
    std::function<void (const juce::String&)> notify;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    class RowComponent;
    struct Row { juce::String section, name, cc; };

    int getNumRows() override { return (int) rows.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override {}
    juce::Component* refreshComponentForRow (int row, bool selected, juce::Component* existing) override;

    void addRow (bool newSection);
    void removeRow (int index);
    void moveRow (int index, int delta);
    void save();
    void refreshList();

    juce::String deviceName, originalName;
    std::vector<Row> rows;
    juce::TextEditor nameEditor;
    LedButton saveButton { "Save" }, closeButton { "Cancel" }, addControlButton { "+ Control" }, addSectionButton { "+ Section" };
    juce::ListBox list { "Controls", this };
    juce::Rectangle<int> titleArea, nameLabelArea, headerArea, hintArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DefinitionEditor)
};
