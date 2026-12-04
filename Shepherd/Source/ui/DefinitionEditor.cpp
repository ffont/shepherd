/*
  ==============================================================================

    DefinitionEditor.cpp

  ==============================================================================
*/

#include "DefinitionEditor.h"

namespace
{
    void styleEditor (juce::TextEditor& editor, const juce::String& hint)
    {
        editor.setFont (juce::Font (juce::FontOptions (15.0f)));
        editor.setColour (juce::TextEditor::backgroundColourId, ShepherdColours::black);
        editor.setColour (juce::TextEditor::outlineColourId, ShepherdColours::control);
        editor.setColour (juce::TextEditor::focusedOutlineColourId, ShepherdColours::white.withAlpha (0.6f));
        editor.setColour (juce::TextEditor::textColourId, ShepherdColours::white);
        editor.setTextToShowWhenEmpty (hint, ShepherdColours::dimText);
        editor.setIndents (8, 0);
        editor.setJustification (juce::Justification::centredLeft);
    }

    // Columns of the table: section, name, CC, then the row's buttons
    constexpr int sectionWidth = 220, ccWidth = 80, buttonsWidth = 3 * 44 + 8;
}

//==============================================================================
class DefinitionEditor::RowComponent : public juce::Component
{
public:
    explicit RowComponent (DefinitionEditor& ownerToUse) : owner (ownerToUse)
    {
        styleEditor (section, "Section");
        styleEditor (name, "Name");
        styleEditor (cc, "CC");
        cc.setInputRestrictions (3, "0123456789");
        cc.setJustification (juce::Justification::centred);
        section.onTextChange = [this] { if (valid()) owner.rows[(size_t) index].section = section.getText(); };
        name.onTextChange = [this] { if (valid()) owner.rows[(size_t) index].name = name.getText(); };
        cc.onTextChange = [this] { if (valid()) owner.rows[(size_t) index].cc = cc.getText(); };
        upButton.onTap = [this] { owner.moveRow (index, -1); };
        downButton.onTap = [this] { owner.moveRow (index, 1); };
        removeButton.onTap = [this] { owner.removeRow (index); };
        for (auto* component : std::initializer_list<juce::Component*> { &section, &name, &cc, &upButton, &downButton, &removeButton })
            addAndMakeVisible (component);
    }

    void set (int newIndex)
    {
        index = newIndex;
        if (! valid())
            return;
        const auto& row = owner.rows[(size_t) index];
        // Not while typing in it (the list refreshes when rows are added or removed)
        if (! section.hasKeyboardFocus (false)) section.setText (row.section, false);
        if (! name.hasKeyboardFocus (false)) name.setText (row.name, false);
        if (! cc.hasKeyboardFocus (false)) cc.setText (row.cc, false);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (0, 3);
        section.setBounds (b.removeFromLeft (sectionWidth));
        b.removeFromLeft (8);
        removeButton.setBounds (b.removeFromRight (44));
        b.removeFromRight (4);
        downButton.setBounds (b.removeFromRight (44));
        b.removeFromRight (4);
        upButton.setBounds (b.removeFromRight (44));
        b.removeFromRight (8);
        cc.setBounds (b.removeFromRight (ccWidth));
        b.removeFromRight (8);
        name.setBounds (b);
    }

private:
    bool valid() const { return juce::isPositiveAndBelow (index, (int) owner.rows.size()); }

    DefinitionEditor& owner;
    int index = -1;
    juce::TextEditor section, name, cc;
    LedButton upButton { "Up" }, downButton { "Down" }, removeButton { "X" };
};

//==============================================================================
DefinitionEditor::DefinitionEditor (const juce::String& deviceNameToUse, const DeviceDefinition& definition)
    : deviceName (deviceNameToUse), originalName (definition.name)
{
    styleEditor (nameEditor, "Definition name");
    nameEditor.setText (definition.isGeneric() ? deviceName : definition.name, false);
    addAndMakeVisible (nameEditor);
    if (! definition.isGeneric())
        for (const auto& control : definition.controls)
            rows.push_back ({ control.section, control.name, juce::String (control.cc) });
    saveButton.onTap = [this] { save(); };
    closeButton.onTap = [this] { if (onClose) onClose(); };
    addControlButton.onTap = [this] { addRow (false); };
    addSectionButton.onTap = [this] { addRow (true); };
    for (auto* button : { &saveButton, &closeButton, &addControlButton, &addSectionButton })
        addAndMakeVisible (button);
    saveButton.setLed (ShepherdColours::green.darker (0.3f));
    list.setRowHeight (44);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    addAndMakeVisible (list);
    list.updateContent();
}

DefinitionEditor::~DefinitionEditor() = default;

juce::Component* DefinitionEditor::refreshComponentForRow (int row, bool, juce::Component* existing)
{
    auto* rowComponent = dynamic_cast<RowComponent*> (existing);
    if (! juce::isPositiveAndBelow (row, (int) rows.size()))
    {
        delete existing;
        return nullptr;
    }
    if (rowComponent == nullptr)
    {
        delete existing;
        rowComponent = new RowComponent (*this);
    }
    rowComponent->set (row);
    return rowComponent;
}

void DefinitionEditor::refreshList()
{
    list.updateContent();
    list.repaint();
}

void DefinitionEditor::addRow (bool newSection)
{
    // In the last row's section (or a new one), with the CC after the last row's
    juce::StringArray sections;
    for (const auto& row : rows)
        sections.addIfNotAlreadyThere (row.section.trim());
    juce::String section = rows.empty() ? juce::String ("Main") : rows.back().section;
    if (newSection || section.trim().isEmpty())
    {
        int n = sections.size() + 1;
        while (sections.contains ("Section " + juce::String (n)))
            ++n;
        section = rows.empty() ? juce::String ("Main") : "Section " + juce::String (n);
    }
    const int lastCc = rows.empty() ? 0 : rows.back().cc.getIntValue();
    rows.push_back ({ section, {}, juce::String (juce::jlimit (0, 127, lastCc + 1)) });
    refreshList();
    list.scrollToEnsureRowIsOnscreen ((int) rows.size() - 1);
}

void DefinitionEditor::removeRow (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) rows.size()))
        return;
    // Later (the row's button is being tapped)
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<DefinitionEditor> (this), index]
    {
        if (safe == nullptr || ! juce::isPositiveAndBelow (index, (int) safe->rows.size()))
            return;
        safe->rows.erase (safe->rows.begin() + index);
        safe->refreshList();
    });
}

void DefinitionEditor::moveRow (int index, int delta)
{
    const int other = index + delta;
    if (! juce::isPositiveAndBelow (index, (int) rows.size()) || ! juce::isPositiveAndBelow (other, (int) rows.size()))
        return;
    std::swap (rows[(size_t) index], rows[(size_t) other]);
    refreshList();
}

void DefinitionEditor::save()
{
    std::vector<DeviceDefinition::Control> controls;
    for (const auto& row : rows)
    {
        const auto name = row.name.trim();
        if (name.isEmpty())
            continue;  // Empty rows are left out
        const auto ccText = row.cc.trim();
        const int cc = ccText.getIntValue();
        if (ccText.isEmpty() || cc < 0 || cc > 127)
        {
            if (notify)
                notify ("The CC of " + name + " must be 0 to 127");
            return;
        }
        controls.push_back ({ name, row.section.trim().isNotEmpty() ? row.section.trim() : juce::String ("Main"), cc, {} });
    }
    if (controls.empty())
    {
        if (notify)
            notify ("Add a control (a name and its MIDI CC) first");
        return;
    }
    const auto name = nameEditor.getText().trim();
    if (name.isEmpty())
    {
        if (notify)
            notify ("The definition needs a name");
        return;
    }
    if (onSave && onSave (originalName, name, controls) && onClose)
        onClose();
}

void DefinitionEditor::paint (juce::Graphics& g)
{
    g.setColour (ShepherdColours::black.withAlpha (0.97f));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
    g.setColour (ShepherdColours::control);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 10.0f, 1.0f);
    g.setColour (ShepherdColours::white);
    g.setFont (juce::Font (juce::FontOptions (18.0f, juce::Font::bold)));
    g.drawText ((originalName.isEmpty() ? "New device definition" : "Device definition") + juce::String (" for ") + deviceName, titleArea, juce::Justification::centredLeft);
    g.setColour (ShepherdColours::dimText);
    g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
    g.drawText ("NAME", nameLabelArea, juce::Justification::centredLeft);
    auto header = headerArea;
    g.drawText ("SECTION", header.removeFromLeft (sectionWidth), juce::Justification::centredLeft);
    header.removeFromLeft (8);
    header.removeFromRight (buttonsWidth);
    g.drawText ("CC", header.removeFromRight (ccWidth), juce::Justification::centred);
    g.drawText ("CONTROL NAME", header, juce::Justification::centredLeft);
    g.setFont (juce::Font (juce::FontOptions (13.0f)));
    g.drawText (rows.empty() ? juce::String ("No controls yet: + Control adds one (its name and the MIDI CC it sends)")
                             : juce::String ("Sections group the controls (8 knobs a page). Rows without a name are left out.")
                                 + (originalName.isNotEmpty() ? "  Another name saves a copy." : ""),
                hintArea, juce::Justification::centredLeft);
}

void DefinitionEditor::resized()
{
    auto b = getLocalBounds().reduced (14, 10);
    auto top = b.removeFromTop (40);
    closeButton.setBounds (top.removeFromRight (90).reduced (0, 2));
    top.removeFromRight (8);
    saveButton.setBounds (top.removeFromRight (90).reduced (0, 2));
    titleArea = top;
    b.removeFromTop (8);
    auto nameRow = b.removeFromTop (38);
    nameLabelArea = nameRow.removeFromLeft (60);
    addSectionButton.setBounds (nameRow.removeFromRight (110));
    nameRow.removeFromRight (8);
    addControlButton.setBounds (nameRow.removeFromRight (110));
    nameRow.removeFromRight (16);
    nameEditor.setBounds (nameRow.removeFromLeft (juce::jmin (360, nameRow.getWidth())));
    b.removeFromTop (6);
    hintArea = b.removeFromTop (22);
    headerArea = b.removeFromTop (22).withTrimmedRight (list.getVerticalScrollBar().getWidth());
    list.setBounds (b);
}
