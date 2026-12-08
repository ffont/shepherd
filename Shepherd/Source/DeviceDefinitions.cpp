/*
  ==============================================================================

    DeviceDefinitions.cpp

  ==============================================================================
*/

#include "DeviceDefinitions.h"

//==============================================================================
// DeviceDefinition

std::vector<const DeviceDefinition::Control*> DeviceDefinition::controlsInSection (const juce::String& section) const
{
    std::vector<const Control*> found;
    for (const auto& control : controls)
        if (control.section == section)
            found.push_back (&control);
    return found;
}

DeviceDefinition DeviceDefinition::generic()
{
    // CC 0..127 in sections of 16 (as the Python controller's default MIDI CC mappings)
    DeviceDefinition definition;
    for (int cc = 0; cc < 128; ++cc)
    {
        const int start = (cc / 16) * 16;
        const auto section = juce::String (start) + " to " + juce::String (start + 15);
        definition.sections.addIfNotAlreadyThere (section);
        definition.controls.push_back ({ "CC " + juce::String (cc), section, cc, {} });
    }
    return definition;
}

std::optional<DeviceDefinition> DeviceDefinition::fromFile (const juce::File& file)
{
    const auto json = juce::JSON::parse (file);
    if (! json.isObject())
        return std::nullopt;
    DeviceDefinition definition;
    definition.name = file.getFileNameWithoutExtension();
    definition.file = file;
    definition.json = json;
    definition.defaultLayout = json.getProperty ("default_layout", "").toString();
    if (const auto* sections = json.getProperty ("midi_cc", {}).getArray())
    {
        for (const auto& section : *sections)
        {
            const auto sectionName = section.getProperty ("section", "").toString();
            const auto labelMaps = section.getProperty ("control_value_label_maps", {});
            if (const auto* controls = section.getProperty ("controls", {}).getArray())
            {
                for (const auto& control : *controls)
                {
                    if (! control.isArray() || control.size() < 2)
                        continue;
                    Control c { control[0].toString(), sectionName, juce::jlimit (0, 127, (int) control[1]), {} };
                    if (auto* labels = labelMaps.getProperty (c.name, {}).getDynamicObject())
                        for (const auto& property : labels->getProperties())
                            c.valueLabels[property.name.toString().getIntValue()] = property.value.toString();
                    definition.sections.addIfNotAlreadyThere (sectionName);
                    definition.controls.push_back (std::move (c));
                }
            }
        }
    }
    return definition;
}

//==============================================================================
// DeviceDefinitions

DeviceDefinitions::DeviceDefinitions (Sequencer& sequencerToUse) : sequencer (sequencerToUse)
{
    reload();
}

juce::File DeviceDefinitions::getFolder() const
{
    return sequencer.getDataLocation().getChildFile ("device_definitions");
}

juce::File DeviceDefinitions::getAssignmentsFile() const
{
    // Next to the folder (the Python controller loads all the .json files in it)
    return sequencer.getDataLocation().getChildFile ("deviceDefinitionAssignments.json");
}

void DeviceDefinitions::reload()
{
    definitions.clear();
    auto files = getFolder().findChildFiles (juce::File::findFiles, false, "*.json");
    files.sort();
    for (const auto& file : files)
        if (auto definition = DeviceDefinition::fromFile (file))
            definitions.push_back (std::move (*definition));
    loadAssignments();
}

void DeviceDefinitions::loadAssignments()
{
    assignments.clear();
    const auto json = juce::JSON::parse (getAssignmentsFile());
    if (auto* object = json.getDynamicObject())
        for (const auto& property : object->getProperties())
            assignments[property.name.toString()] = property.value.toString();
    updateStateNode();
}

void DeviceDefinitions::updateStateNode()
{
    // The DEVICE_DEFINITIONS node of the state, for API clients: the definitions' names and the ones chosen
    juce::Array<juce::var> names;
    for (const auto& definition : definitions)
        names.add (definition.name);
    auto* chosen = new juce::DynamicObject();
    for (const auto& [device, definition] : assignments)
        chosen->setProperty (device, definition);
    sequencer.setInfoNodeProperty (ShepherdIDs::DEVICE_DEFINITIONS, "names", names);
    sequencer.setInfoNodeProperty (ShepherdIDs::DEVICE_DEFINITIONS, "assignments", juce::var (chosen));
}

void DeviceDefinitions::saveAssignments()
{
    auto* object = new juce::DynamicObject();
    for (const auto& [device, definition] : assignments)
        object->setProperty (device, definition);
    getAssignmentsFile().replaceWithText (juce::JSON::toString (juce::var (object)));
    updateStateNode();
}

juce::ValueTree DeviceDefinitions::getDeviceState (const juce::String& deviceName) const
{
    for (const auto& device : sequencer.getState().getChildWithName (ShepherdIDs::HARDWARE_DEVICES))
        if ((int) device.getProperty (ShepherdIDs::type, -1) == HardwareDeviceType::output
            && (device.getProperty (ShepherdIDs::shortName).toString() == deviceName || device.getProperty (ShepherdIDs::name).toString() == deviceName))
            return device;
    return {};
}

juce::String DeviceDefinitions::canonicalName (const juce::String& deviceName) const
{
    const auto device = getDeviceState (deviceName);
    return device.isValid() ? device.getProperty (ShepherdIDs::name).toString() : deviceName;
}

juce::String DeviceDefinitions::getAssignedName (const juce::String& deviceName) const
{
    const auto it = assignments.find (canonicalName (deviceName));
    return it != assignments.end() ? it->second : juce::String();
}

const DeviceDefinition& DeviceDefinitions::forDevice (const juce::String& deviceName)
{
    const auto name = canonicalName (deviceName);
    juce::String definitionName;
    if (const auto it = assignments.find (name); it != assignments.end())
    {
        definitionName = it->second;
        if (definitionName.isEmpty() || definitionName == "-")
            return genericDefinition;  // Chosen: the generic controls
    }
    else
    {
        definitionName = getDeviceState (deviceName).getProperty (ShepherdIDs::shortName).toString();  // As the Python controller
    }
    for (const auto& definition : definitions)
        if (definition.name == definitionName)
            return definition;
    return genericDefinition;
}

void DeviceDefinitions::assign (const juce::String& deviceName, const juce::String& definitionName)
{
    const auto name = canonicalName (deviceName);
    assignments[name] = definitionName.isEmpty() ? juce::String ("-") : definitionName;
    views[name] = {};
    saveAssignments();
}

void DeviceDefinitions::clearAssignment (const juce::String& deviceName)
{
    const auto name = canonicalName (deviceName);
    assignments.erase (name);
    views[name] = {};
    saveAssignments();
}

void DeviceDefinitions::deviceRenamed (const juce::String& oldName, const juce::String& newName)
{
    if (oldName == newName)
        return;
    if (const auto it = assignments.find (oldName); it != assignments.end())
    {
        assignments[newName] = it->second;
        assignments.erase (oldName);
        saveAssignments();
    }
}

juce::String DeviceDefinitions::createFor (const juce::String& deviceName, const juce::String& requestedName)
{
    auto base = juce::File::createLegalFileName (requestedName.trim());
    if (base.isEmpty())
        base = "Device";
    auto file = getFolder().getChildFile (base + ".json");
    for (int i = 2; file.exists(); ++i)
        file = getFolder().getChildFile (base + " " + juce::String (i) + ".json");

    // A copy of the device's definition, or the generic controls (to rename in the file)
    const auto& current = forDevice (deviceName);
    juce::var json;
    if (! current.isGeneric())
    {
        json = juce::JSON::parse (juce::JSON::toString (current.json));  // Deep copy
    }
    else
    {
        auto* object = new juce::DynamicObject();
        object->setProperty ("default_layout", "lmelodic");
        juce::Array<juce::var> sections;
        for (const auto& section : current.sections)
        {
            auto* sectionObject = new juce::DynamicObject();
            sectionObject->setProperty ("section", section);
            juce::Array<juce::var> controls;
            for (const auto* control : current.controlsInSection (section))
                controls.add (juce::Array<juce::var> { control->name, control->cc });
            sectionObject->setProperty ("controls", controls);
            sections.add (juce::var (sectionObject));
        }
        object->setProperty ("midi_cc", sections);
        json = juce::var (object);
    }
    getFolder().createDirectory();
    if (! file.replaceWithText (juce::JSON::toString (json)))
        return {};
    reload();
    assign (deviceName, file.getFileNameWithoutExtension());
    return file.getFileNameWithoutExtension();
}

juce::String DeviceDefinitions::saveDefinition (const juce::String& originalName, const juce::String& requestedName,
                                               const std::vector<DeviceDefinition::Control>& controls)
{
    auto base = juce::File::createLegalFileName (requestedName.trim());
    if (base.isEmpty())
        base = "Device";
    const DeviceDefinition* original = nullptr;
    for (const auto& definition : definitions)
        if (originalName.isNotEmpty() && definition.name == originalName)
            original = &definition;

    juce::File file;
    if (original != nullptr && base == originalName)
    {
        file = original->file;
    }
    else
    {
        file = getFolder().getChildFile (base + ".json");
        for (int i = 2; file.exists(); ++i)
            file = getFolder().getChildFile (base + " " + juce::String (i) + ".json");
    }
    // The original's other keys and value labels are kept (a deep copy)
    juce::var json = original != nullptr ? juce::JSON::parse (juce::JSON::toString (original->json)) : juce::var (new juce::DynamicObject());
    auto* object = json.getDynamicObject();
    if (! object->hasProperty ("default_layout"))
        object->setProperty ("default_layout", "lmelodic");
    std::map<juce::String, juce::var> labelMaps;  // By control name
    if (original != nullptr)
        if (const auto* sections = original->json.getProperty ("midi_cc", {}).getArray())
            for (const auto& section : *sections)
                if (auto* maps = section.getProperty ("control_value_label_maps", {}).getDynamicObject())
                    for (const auto& property : maps->getProperties())
                        labelMaps[property.name.toString()] = property.value;

    juce::StringArray sectionNames;
    for (const auto& control : controls)
        sectionNames.addIfNotAlreadyThere (control.section);
    juce::Array<juce::var> sections;
    for (const auto& sectionName : sectionNames)
    {
        auto* section = new juce::DynamicObject();
        section->setProperty ("section", sectionName);
        juce::Array<juce::var> sectionControls;
        auto* maps = new juce::DynamicObject();
        for (const auto& control : controls)
        {
            if (control.section != sectionName)
                continue;
            sectionControls.add (juce::Array<juce::var> { control.name, juce::jlimit (0, 127, control.cc) });
            if (const auto it = labelMaps.find (control.name); it != labelMaps.end())
                maps->setProperty (control.name, it->second);
        }
        section->setProperty ("controls", sectionControls);
        if (! maps->getProperties().isEmpty())
            section->setProperty ("control_value_label_maps", juce::var (maps));
        else
            delete maps;
        sections.add (juce::var (section));
    }
    object->setProperty ("midi_cc", sections);
    getFolder().createDirectory();
    if (! file.replaceWithText (juce::JSON::toString (json)))
        return {};
    reload();
    return file.getFileNameWithoutExtension();
}

bool DeviceDefinitions::renameControl (const juce::String& deviceName, const juce::String& section, int cc, const juce::String& oldName, const juce::String& newName)
{
    const auto& current = forDevice (deviceName);
    if (current.isGeneric() || newName.isEmpty() || newName == oldName)
        return false;
    const auto file = current.file;
    auto json = juce::JSON::parse (file);
    bool renamed = false;
    if (auto* sections = json.getProperty ("midi_cc", {}).getArray())
    {
        for (auto& sectionVar : *sections)
        {
            if (sectionVar.getProperty ("section", "").toString() != section)
                continue;
            if (auto* controls = sectionVar.getProperty ("controls", {}).getArray())
            {
                for (auto& control : *controls)
                {
                    auto* pair = control.getArray();
                    if (pair == nullptr || pair->size() < 2 || (int) (*pair)[1] != cc || (*pair)[0].toString() != oldName)
                        continue;
                    pair->set (0, newName);
                    renamed = true;
                }
            }
            // Its value labels go with it
            if (auto* labelMaps = sectionVar.getProperty ("control_value_label_maps", {}).getDynamicObject())
            {
                if (labelMaps->hasProperty (oldName))
                {
                    labelMaps->setProperty (newName, labelMaps->getProperty (oldName));
                    labelMaps->removeProperty (oldName);
                }
            }
        }
    }
    if (! renamed || ! file.replaceWithText (juce::JSON::toString (json)))
        return false;
    const auto view = getView (deviceName);
    reload();
    views[canonicalName (deviceName)] = view;
    return true;
}

DeviceDefinitions::View DeviceDefinitions::getView (const juce::String& deviceName)
{
    auto& view = views[canonicalName (deviceName)];
    const auto& definition = forDevice (deviceName);
    view.section = juce::jlimit (0, juce::jmax (0, definition.sections.size() - 1), view.section);
    const int pages = juce::jmax (1, ((int) definition.controlsInSection (definition.sections[view.section]).size() + 7) / 8);
    view.page = juce::jlimit (0, pages - 1, view.page);
    return view;
}

void DeviceDefinitions::setSection (const juce::String& deviceName, int section)
{
    views[canonicalName (deviceName)] = { section, 0 };
}

void DeviceDefinitions::changePage (const juce::String& deviceName, int delta)
{
    const auto view = getView (deviceName);
    views[canonicalName (deviceName)] = { view.section, juce::jlimit (0, getNumPages (deviceName) - 1, view.page + delta) };
}

int DeviceDefinitions::getNumPages (const juce::String& deviceName)
{
    const auto& definition = forDevice (deviceName);
    const auto view = getView (deviceName);
    return juce::jmax (1, ((int) definition.controlsInSection (definition.sections[view.section]).size() + 7) / 8);
}

std::vector<const DeviceDefinition::Control*> DeviceDefinitions::getPageControls (const juce::String& deviceName)
{
    const auto& definition = forDevice (deviceName);
    if (definition.sections.isEmpty())
        return {};
    const auto view = getView (deviceName);
    const auto all = definition.controlsInSection (definition.sections[view.section]);
    std::vector<const DeviceDefinition::Control*> page;
    for (int i = view.page * 8; i < juce::jmin ((int) all.size(), view.page * 8 + 8); ++i)
        page.push_back (all[(size_t) i]);
    return page;
}

juce::String DeviceDefinitions::getTrackDeviceName (int trackIndex) const
{
    juce::Array<juce::ValueTree> tracks;
    for (const auto& child : sequencer.getState().getChildWithName (ShepherdIDs::SESSION))
        if (child.hasType (ShepherdIDs::TRACK))
            tracks.add (child);
    if (! juce::isPositiveAndBelow (trackIndex, tracks.size()))
        return {};
    return tracks[trackIndex].getProperty (ShepherdIDs::outputHardwareDeviceName).toString();
}

int DeviceDefinitions::getValue (const juce::String& deviceName, int cc) const
{
    // The values the sequencer keeps (128 values separated by commas)
    const auto values = juce::StringArray::fromTokens (getDeviceState (deviceName).getProperty (ShepherdIDs::midiCCParameterValuesList).toString(), ",", "");
    return juce::isPositiveAndBelow (cc, values.size()) ? values[cc].getIntValue() : 64;
}

void DeviceDefinitions::sendValue (const juce::String& deviceName, int cc, int value)
{
    const auto device = getDeviceState (deviceName);
    if (! device.isValid())
        return;
    const int channel = juce::jlimit (1, 16, (int) device.getProperty (ShepherdIDs::midiChannel, 1));
    sequencer.performAction (ACTION_ADDRESS_DEVICE_SEND_MIDI, { device.getProperty (ShepherdIDs::name).toString(),
                                                                juce::String (0xB0 + channel - 1), juce::String (cc), juce::String (juce::jlimit (0, 127, value)) });
}

juce::String DeviceDefinitions::saveDefinitionJson (const juce::String& name, const juce::var& json)
{
    if (const auto* controlsArray = json.getProperty ("controls", {}).getArray())
    {
        // The definition editor's: its controls, over the definition it edits (originalName)
        std::vector<DeviceDefinition::Control> controls;
        for (const auto& item : *controlsArray)
        {
            DeviceDefinition::Control control;
            control.name = item.getProperty ("name", "").toString();
            control.section = item.getProperty ("section", "").toString();
            control.cc = juce::jlimit (0, 127, (int) item.getProperty ("cc", 0));
            controls.push_back (control);
        }
        return saveDefinition (json.getProperty ("originalName", "").toString(), name, controls);
    }
    // The file's format: written as it is (over the other keys of the file of that name, if there is one)
    if (! json.getProperty ("midi_cc", {}).isArray())
        return {};
    const auto base = juce::File::createLegalFileName (name.trim());
    if (base.isEmpty())
        return {};
    getFolder().createDirectory();
    auto file = getFolder().getChildFile (base + ".json");
    auto merged = file.existsAsFile() ? juce::JSON::parse (file) : juce::var();
    if (! merged.isObject())
        merged = juce::var (new juce::DynamicObject());
    for (const auto& property : json.getDynamicObject()->getProperties())
        merged.getDynamicObject()->setProperty (property.name, property.value);
    if (! merged.hasProperty ("default_layout"))
        merged.getDynamicObject()->setProperty ("default_layout", "lmelodic");
    if (! file.replaceWithText (juce::JSON::toString (merged)) || ! DeviceDefinition::fromFile (file))
        return {};
    reload();
    return base;
}
