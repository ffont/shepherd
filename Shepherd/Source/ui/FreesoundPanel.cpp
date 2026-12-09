/*
  ==============================================================================

    FreesoundPanel.cpp

  ==============================================================================
*/

#include "FreesoundPanel.h"
#include "FreesoundFilters.h"
#include "TrackAudioEngine.h"
#include "BinaryData.h"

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
        editor.setIndents (8, 6);
    }

    /** A filter's name as shown: "ac_loudness" is "Ac loudness". */
    juce::String filterDisplayName (const juce::String& name)
    {
        const auto words = name.replaceCharacter ('_', ' ');
        return words.substring (0, 1).toUpperCase() + words.substring (1);
    }

    /** The values of the text filters that take one of a few (in sections; Freesound writes keys and notes with
        sharps), or nothing for the others. */
    std::vector<std::pair<juce::String, juce::StringArray>> fixedFilterValues (const juce::String& name)
    {
        static const juce::StringArray notes { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        if (name == "type")
            return { { {}, { "wav", "aif", "aiff", "flac", "ogg", "mp3", "m4a" } } };
        if (name == "tonality")
        {
            std::vector<std::pair<juce::String, juce::StringArray>> keys { { "Major", {} }, { "Minor", {} } };
            for (const auto& note : notes)
            {
                keys[0].second.add (note + " major");
                keys[1].second.add (note + " minor");
            }
            return keys;
        }
        if (name == "note_name")
        {
            std::vector<std::pair<juce::String, juce::StringArray>> octaves;
            for (int octave = 0; octave <= 8; ++octave)
            {
                octaves.push_back ({ "Octave " + juce::String (octave), {} });
                for (const auto& note : notes)
                    octaves.back().second.add (note + juce::String (octave));
            }
            return octaves;
        }
        return {};
    }

    juce::String durationText (double seconds)
    {
        if (seconds < 60.0)
            return juce::String (seconds, seconds < 10.0 ? 2 : 1) + " s";
        const int total = juce::roundToInt (seconds);
        return juce::String (total / 60) + ":" + juce::String (total % 60).paddedLeft ('0', 2) + " min";
    }
}

//==============================================================================
/** A filter on any Freesound field: the field (with its description in the list), Range or Value for numeric fields,
    and min/max or a value (a list for the fields with a few values: yes/no for booleans, the Broad Sound Taxonomy for
    the categories, the file types, keys and notes). "?": its description. */
class FreesoundPanel::FilterRow : public juce::Component
{
public:
    FilterRow()
    {
        fieldBox.setTextWhenNothingSelected ("Choose a field...");
        juce::String lastGroup;
        const auto& definitions = getFreesoundFilterDefinitions();
        for (size_t i = 0; i < definitions.size(); ++i)
        {
            if (lastGroup != definitions[i].group)
            {
                lastGroup = definitions[i].group;
                fieldBox.addSectionHeading (lastGroup);
            }
            fieldBox.addItem (filterDisplayName (definitions[i].name), (int) i + 1);
        }
        // Each field's description next to its name in the list
        if (auto* menu = fieldBox.getRootMenu())
            for (juce::PopupMenu::MenuItemIterator it (*menu); it.next();)
            {
                auto& item = it.getItem();
                if (item.itemID > 0 && item.itemID <= (int) definitions.size())
                {
                    const juce::String description (definitions[(size_t) item.itemID - 1].description);
                    item.shortcutKeyDescription = description.length() > 64 ? description.substring (0, 62).trimEnd() + "..." : description;
                }
            }
        fieldBox.onChange = [this] { fieldChanged(); };
        addAndMakeVisible (fieldBox);
        modeBox.addItem ("Range", 1);
        modeBox.addItem ("Value", 2);
        modeBox.setSelectedId (1, juce::dontSendNotification);
        modeBox.onChange = [this] { updateVisibility(); };
        addChildComponent (modeBox);
        for (auto* editor : { &valueEditor, &minEditor, &maxEditor })
        {
            styleEditor (*editor, {});
            editor->onReturnKey = [this] { if (onReturnKey) onReturnKey(); };
            addChildComponent (*editor);
        }
        addChildComponent (choiceBox);
        helpButton.onTap = [this] { showHelp(); };
        addChildComponent (helpButton);
        removeButton.onTap = [this] { if (onRemove) onRemove(); };
        addAndMakeVisible (removeButton);
        fieldChanged();
    }

    std::function<void()> onRemove, onReturnKey;

    FreesoundCustomFilter getFilter() const
    {
        FreesoundCustomFilter filter;
        const auto* definition = getDefinition();
        if (definition == nullptr)
            return filter;
        filter.name = definition->name;
        filter.isRange = definition->allowsRange() && modeBox.getSelectedId() == 1;
        filter.value = usesChoices (*definition) ? choiceBox.getText() : valueEditor.getText().trim();
        filter.min = minEditor.getText().trim();
        filter.max = maxEditor.getText().trim();
        return filter;
    }

    void paint (juce::Graphics& g) override
    {
        if (modeBox.isVisible() && modeBox.getSelectedId() == 1)
        {
            g.setColour (ShepherdColours::dimText);
            g.setFont (juce::Font (juce::FontOptions (13.0f)));
            g.drawText ("to", toArea, juce::Justification::centred);
        }
    }

    void resized() override
    {
        auto b = getLocalBounds();
        removeButton.setBounds (b.removeFromRight (34).reduced (1, 0));
        b.removeFromRight (4);
        helpButton.setBounds (b.removeFromRight (34).reduced (1, 0));
        b.removeFromRight (8);
        fieldBox.setBounds (b.removeFromLeft (juce::jmin (220, b.getWidth() * 2 / 5)));
        b.removeFromLeft (6);
        if (modeBox.isVisible())
        {
            modeBox.setBounds (b.removeFromLeft (90));
            b.removeFromLeft (6);
        }
        choiceBox.setBounds (b);
        valueEditor.setBounds (b);
        const int half = (b.getWidth() - 26) / 2;
        minEditor.setBounds (b.removeFromLeft (half));
        toArea = b.removeFromLeft (26);
        maxEditor.setBounds (b);
    }

private:
    const FreesoundFilterDefinition* getDefinition() const
    {
        const int index = fieldBox.getSelectedId() - 1;
        const auto& definitions = getFreesoundFilterDefinitions();
        return index >= 0 && index < (int) definitions.size() ? &definitions[(size_t) index] : nullptr;
    }

    static bool usesChoices (const FreesoundFilterDefinition& definition)
    {
        using Type = FreesoundFilterDefinition::Type;
        return definition.type == Type::boolean || definition.type == Type::category || definition.type == Type::subcategory
            || ! fixedFilterValues (definition.name).empty();
    }

    void fieldChanged()
    {
        choiceBox.clear (juce::dontSendNotification);
        if (const auto* definition = getDefinition())
        {
            using Type = FreesoundFilterDefinition::Type;
            if (definition->type == Type::boolean)
            {
                choiceBox.addItem ("yes", 1);
                choiceBox.addItem ("no", 2);
            }
            else if (definition->type == Type::category)
            {
                juce::StringArray categories;
                for (const auto& entry : getFreesoundTaxonomy())
                    categories.addIfNotAlreadyThere (entry.category);
                choiceBox.addItemList (categories, 1);
            }
            else if (definition->type == Type::subcategory)
            {
                juce::String lastCategory;
                int id = 1;
                for (const auto& entry : getFreesoundTaxonomy())
                {
                    if (lastCategory != entry.category)
                    {
                        lastCategory = entry.category;
                        choiceBox.addSectionHeading (lastCategory);
                    }
                    choiceBox.addItem (entry.subcategory, id++);
                }
            }
            else
            {
                const auto sections = fixedFilterValues (definition->name);
                int id = 1;
                for (const auto& [heading, values] : sections)
                {
                    if (heading.isNotEmpty())
                        choiceBox.addSectionHeading (heading);
                    for (const auto& value : values)
                        choiceBox.addItem (value, id++);
                }
            }
            choiceBox.setSelectedId (definition->name == "note_name" ? 4 * 12 + 10 : 1, juce::dontSendNotification);  // A4
            const bool hasRange = ! std::isnan (definition->min) && ! std::isnan (definition->max);
            minEditor.setTextToShowWhenEmpty (hasRange ? juce::String (definition->min) : juce::String ("min"), ShepherdColours::dimText);
            maxEditor.setTextToShowWhenEmpty (hasRange ? juce::String (definition->max) : juce::String ("max"), ShepherdColours::dimText);
            valueEditor.setTextToShowWhenEmpty (definition->type == Type::string ? "text" : "value", ShepherdColours::dimText);
        }
        updateVisibility();
    }

    void updateVisibility()
    {
        const auto* definition = getDefinition();
        const bool choices = definition != nullptr && usesChoices (*definition);
        const bool rangeAllowed = definition != nullptr && definition->allowsRange();
        const bool range = rangeAllowed && modeBox.getSelectedId() == 1;
        modeBox.setVisible (rangeAllowed);
        choiceBox.setVisible (choices);
        valueEditor.setVisible (definition != nullptr && ! choices && ! range);
        minEditor.setVisible (range);
        maxEditor.setVisible (range);
        helpButton.setVisible (definition != nullptr);
        resized();
        repaint();
    }

    void showHelp()
    {
        const auto* definition = getDefinition();
        if (definition == nullptr)
            return;
        auto text = std::make_unique<juce::Label>();
        juce::String help = filterDisplayName (definition->name) + " (" + definition->name + ")\n" + definition->description;
        if (! std::isnan (definition->min) && ! std::isnan (definition->max))
            help << "\nRange: " << juce::String (definition->min) << " to " << juce::String (definition->max);
        text->setText (help, juce::dontSendNotification);
        text->setColour (juce::Label::textColourId, ShepherdColours::white);
        text->setFont (juce::Font (juce::FontOptions (14.0f)));
        text->setJustificationType (juce::Justification::topLeft);
        text->setSize (320, 80);
        if (auto* top = getTopLevelComponent())
            juce::CallOutBox::launchAsynchronously (std::move (text), top->getLocalArea (&helpButton, helpButton.getLocalBounds()), top);
    }

    TypeAheadComboBox fieldBox, choiceBox;
    juce::ComboBox modeBox;
    juce::TextEditor valueEditor, minEditor, maxEditor;
    LedButton helpButton { "?" }, removeButton { "x" };
    juce::Rectangle<int> toArea;
};

//==============================================================================
/** A sound found: its waveform image, name and details, Preview and Select sound. */
class FreesoundPanel::ResultRow : public juce::Component
{
public:
    explicit ResultRow (FreesoundPanel& ownerToUse) : owner (ownerToUse)
    {
        previewButton.onTap = [this] { owner.togglePreview (index); };
        selectButton.onTap = [this] { owner.selectSound (index); };
        addAndMakeVisible (previewButton);
        addAndMakeVisible (selectButton);
    }

    void setIndex (int newIndex)
    {
        index = newIndex;
        image = {};
        if (juce::isPositiveAndBelow (index, (int) owner.sounds.size()))
        {
            const auto url = owner.sounds[(size_t) index].imageURL;
            owner.client.loadImage (url, [safe = juce::Component::SafePointer<ResultRow> (this), url] (juce::Image loaded)
            {
                if (safe != nullptr && juce::isPositiveAndBelow (safe->index, (int) safe->owner.sounds.size())
                    && safe->owner.sounds[(size_t) safe->index].imageURL == url)
                {
                    safe->image = loaded;
                    safe->repaint();
                }
            });
        }
        refresh();
    }

    void refresh()
    {
        const bool playing = owner.previewIndex == index && owner.engine != nullptr && owner.engine->isPreviewPlaying();
        const bool loading = owner.loadingPreview == index;
        previewButton.setLabel (loading ? "Loading" : playing ? "Stop" : "Preview");
        previewButton.setIcon (playing ? LedButton::Icon::stop : LedButton::Icon::play);
        previewButton.setLed (playing || loading ? ShepherdColours::green : ShepherdColours::control, loading);
        selectButton.setLabel ("Select sound");
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        if (! juce::isPositiveAndBelow (index, (int) owner.sounds.size()))
            return;
        const auto& sound = owner.sounds[(size_t) index];
        auto b = getLocalBounds().reduced (4, 3);
        g.setColour (index % 2 == 0 ? ShepherdColours::panel : ShepherdColours::panel.brighter (0.04f));
        g.fillRoundedRectangle (b.toFloat(), 4.0f);
        auto imageArea = b.removeFromLeft (150).reduced (4);
        g.setColour (ShepherdColours::black);
        g.fillRect (imageArea);
        if (image.isValid())
            g.drawImageWithin (image, imageArea.getX(), imageArea.getY(), imageArea.getWidth(), imageArea.getHeight(), juce::RectanglePlacement::stretchToFit);
        b.removeFromLeft (8);
        b.removeFromRight (2 * 124 + 8);
        auto top = b.removeFromTop (b.getHeight() / 2);
        g.setColour (ShepherdColours::white);
        g.setFont (juce::Font (juce::FontOptions (16.0f, juce::Font::bold)));
        g.drawText (sound.name, top, juce::Justification::bottomLeft, true);
        g.setColour (ShepherdColours::dimText);
        g.setFont (juce::Font (juce::FontOptions (13.0f)));
        g.drawText (owner.detailsOf (sound), b, juce::Justification::topLeft, true);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (8, 10);
        selectButton.setBounds (b.removeFromRight (120));
        b.removeFromRight (6);
        previewButton.setBounds (b.removeFromRight (100));
    }

    int index = -1;

private:
    FreesoundPanel& owner;
    juce::Image image;
    LedButton previewButton { "Preview", LedButton::Icon::play }, selectButton { "Select sound" };
};

//==============================================================================
FreesoundPanel::FreesoundPanel (FreesoundClient& clientToUse, TrackAudioEngine* engineToUse)
    : client (clientToUse), engine (engineToUse)
{
    logo = juce::Drawable::createFromImageData (BinaryData::freesound_logo_svg, BinaryData::freesound_logo_svgSize);
    styleEditor (queryEditor, "Search sounds (e.g. kick, rain, piano loop)");
    queryEditor.onReturnKey = [this] { runSearch (1); };
    addAndMakeVisible (queryEditor);
    styleEditor (minDurationEditor, "min");
    styleEditor (maxDurationEditor, "max");
    for (auto* editor : { &minDurationEditor, &maxDurationEditor })
    {
        editor->setInputRestrictions (8, "0123456789.");
        editor->onReturnKey = [this] { runSearch (1); };
        addAndMakeVisible (*editor);
    }
    licenseBox.addItem ("Any license", 1);
    licenseBox.addItem ("CC0 only", 2);
    licenseBox.addItem ("Allow commercial use", 3);
    licenseBox.setSelectedId (1, juce::dontSendNotification);
    addAndMakeVisible (licenseBox);
    sortBox.addItem ("Relevance", 1);
    sortBox.addItem ("Most downloaded", 2);
    sortBox.addItem ("Best rated", 3);
    sortBox.addItem ("Newest", 4);
    sortBox.addItem ("Shortest", 5);
    sortBox.addItem ("Longest", 6);
    sortBox.setSelectedId (1, juce::dontSendNotification);
    sortBox.onChange = [this] { if (! sounds.empty()) runSearch (1); };
    addAndMakeVisible (sortBox);
    searchButton.onTap = [this] { runSearch (1); };
    luckyButton.onTap = [this] { pickRandomSound(); };
    addFilterButton.onTap = [this] { addFilter(); };
    closeButton.onTap = [this] { if (engine != nullptr) engine->stopPreview(); if (onClose) onClose(); };
    previousButton.onTap = [this] { if (page > 1) runSearch (page - 1); };
    nextButton.onTap = [this] { if (page * FreesoundSearchOptions::defaultPageSize < numMatching) runSearch (page + 1); };
    for (auto* button : { &searchButton, &luckyButton, &addFilterButton, &closeButton, &previousButton, &nextButton })
        addAndMakeVisible (button);
    list.setRowHeight (68);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    addAndMakeVisible (list);
    status = FreesoundClient::hasApiKey() ? juce::String ("Search Freesound for a sound to play in the clip")
                                          : juce::String ("No Freesound API key in this build: see Source/freesound/FreesoundApiKey.example.h");
    setWantsKeyboardFocus (true);
    startTimerHz (10);
}

FreesoundPanel::~FreesoundPanel()
{
    *alive = false;
    if (engine != nullptr)
        engine->stopPreview();
}

juce::String FreesoundPanel::detailsOf (const FreesoundSound& sound) const
{
    juce::StringArray parts { "by " + sound.username, durationText (sound.duration), sound.licenseName() };
    if (sound.type.isNotEmpty())
        parts.add (sound.type.toUpperCase() + (sound.samplerate > 0 ? " " + juce::String (sound.samplerate / 1000.0, 1) + " kHz" : juce::String())
                   + (sound.channels == 1 ? " mono" : sound.channels == 2 ? " stereo" : ""));
    if (sound.filesize > 0)
        parts.add (juce::File::descriptionOfSizeInBytes (sound.filesize));
    return parts.joinIntoString ("  ·  ");
}

FreesoundSearchOptions FreesoundPanel::currentOptions() const
{
    FreesoundSearchOptions options;
    options.query = queryEditor.getText().trim();
    options.license = licenseBox.getSelectedId() == 2 ? FreesoundSearchOptions::License::cc0
                    : licenseBox.getSelectedId() == 3 ? FreesoundSearchOptions::License::commercial : FreesoundSearchOptions::License::any;
    options.minDuration = minDurationEditor.getText().getFloatValue();
    options.maxDuration = maxDurationEditor.getText().getFloatValue();
    static const juce::StringArray sorts { "score", "downloads_desc", "rating_desc", "created_desc", "duration_asc", "duration_desc" };
    options.sort = sorts[juce::jlimit (0, sorts.size() - 1, sortBox.getSelectedId() - 1)];
    for (auto* filter : filters)
        options.filters.push_back (filter->getFilter());
    return options;
}

void FreesoundPanel::runSearch (int newPage)
{
    auto options = currentOptions();
    options.page = newPage;
    searching = true;
    status = "Searching...";
    const int generation = ++searchGeneration;
    repaint();
    client.search (options, [this, safe = std::weak_ptr<bool> (alive), generation, newPage] (std::vector<FreesoundSound> found, int count, juce::String error)
    {
        if (safe.expired() || generation != searchGeneration)
            return;
        searching = false;
        if (error.isNotEmpty())
        {
            status = error;
            repaint();
            return;
        }
        sounds = std::move (found);
        numMatching = count;
        page = newPage;
        previewIndex = loadingPreview = -1;
        if (engine != nullptr)
            engine->stopPreview();
        const int pages = juce::jmax (1, (numMatching + FreesoundSearchOptions::defaultPageSize - 1) / FreesoundSearchOptions::defaultPageSize);
        status = numMatching == 0 ? juce::String ("No sounds found")
                                  : juce::String (numMatching) + (numMatching == 1 ? " sound" : " sounds") + "  ·  page " + juce::String (page) + " of " + juce::String (pages);
        list.updateContent();
        list.scrollToEnsureRowIsOnscreen (0);
        list.repaint();
        repaint();
    });
}

void FreesoundPanel::addFilter()
{
    auto* row = filters.add (new FilterRow());
    row->onRemove = [this, row]
    {
        juce::MessageManager::callAsync ([this, safe = std::weak_ptr<bool> (alive), row]
        {
            if (safe.expired())
                return;
            filters.removeObject (row);
            resized();
            repaint();
        });
    };
    row->onReturnKey = [this] { runSearch (1); };
    addAndMakeVisible (row);
    resized();
    repaint();
}

void FreesoundPanel::togglePreview (int index)
{
    if (engine == nullptr || ! juce::isPositiveAndBelow (index, (int) sounds.size()))
        return;
    if (previewIndex == index && engine->isPreviewPlaying())
    {
        engine->stopPreview();
        previewIndex = -1;
        list.repaint();
        return;
    }
    engine->stopPreview();
    loadingPreview = index;
    previewIndex = -1;
    const int id = sounds[(size_t) index].id;
    client.loadPreview (sounds[(size_t) index], [this, safe = std::weak_ptr<bool> (alive), index, id] (std::shared_ptr<const juce::AudioBuffer<float>> audio, double rate, juce::String error)
    {
        if (safe.expired() || loadingPreview != index || ! juce::isPositiveAndBelow (index, (int) sounds.size()) || sounds[(size_t) index].id != id)
            return;
        loadingPreview = -1;
        if (audio == nullptr)
        {
            if (notify) notify (error.isNotEmpty() ? error : juce::String ("Could not play the preview"));
            return;
        }
        engine->playPreview (audio, rate);
        previewIndex = index;
    });
}

void FreesoundPanel::selectSound (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) sounds.size()))
        return;
    if (engine != nullptr)
        engine->stopPreview();
    if (onSoundSelected)
        onSoundSelected (sounds[(size_t) index]);  // Downloaded by the clip (the panel closes)
}

void FreesoundPanel::pickRandomSound()
{
    if (picking)
        return;
    picking = true;
    status = "Picking a random sound...";
    ++searchGeneration;  // A search in progress no longer shows its results
    repaint();
    client.pickRandom (currentOptions(), [this, safe = std::weak_ptr<bool> (alive)] (FreesoundSound sound, juce::String error)
    {
        if (safe.expired())
            return;
        picking = false;
        if (sound.id < 0)
        {
            status = error.isNotEmpty() ? error : juce::String ("No sounds match");
            repaint();
            return;
        }
        if (engine != nullptr)
            engine->stopPreview();
        if (onSoundSelected)
            onSoundSelected (sound);
    });
}

juce::Component* FreesoundPanel::refreshComponentForRow (int row, bool, juce::Component* existing)
{
    auto* resultRow = dynamic_cast<ResultRow*> (existing);
    if (row < 0 || row >= (int) sounds.size())
    {
        delete existing;
        return nullptr;
    }
    if (resultRow == nullptr)
    {
        delete existing;
        resultRow = new ResultRow (*this);
    }
    if (resultRow->index != row)
        resultRow->setIndex (row);
    else
        resultRow->refresh();
    return resultRow;
}

void FreesoundPanel::timerCallback()
{
    // The rows' buttons (the preview ends by itself)
    if (previewIndex >= 0 && engine != nullptr && ! engine->isPreviewPlaying())
        previewIndex = -1;
    for (int i = 0; i < list.getNumRowsOnScreen() + 2; ++i)
        if (auto* row = dynamic_cast<ResultRow*> (list.getComponentForRowNumber (list.getRowContainingPosition (0, 0) + i)))
            row->refresh();
    previousButton.setEnabledLook (page > 1);
    nextButton.setEnabledLook (page * FreesoundSearchOptions::defaultPageSize < numMatching);
}

bool FreesoundPanel::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        closeButton.onTap();
        return true;
    }
    return false;
}

void FreesoundPanel::paint (juce::Graphics& g)
{
    g.setColour (ShepherdColours::black.withAlpha (0.97f));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
    g.setColour (ShepherdColours::control);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 10.0f, 1.0f);
    if (logo != nullptr)
        logo->drawWithin (g, logoArea.toFloat(), juce::RectanglePlacement::xLeft | juce::RectanglePlacement::yMid, 1.0f);
    g.setColour (ShepherdColours::white);
    g.setFont (juce::Font (juce::FontOptions (18.0f, juce::Font::bold)));
    g.drawText ("Import a sound", titleArea, juce::Justification::centredLeft);
    g.setColour (ShepherdColours::dimText);
    g.setFont (juce::Font (juce::FontOptions (13.0f)));
    const auto quality = client.isLoggedIn() ? "Logged in as " + client.getUsername() + (client.getPreferFullQuality() ? ": original files" : ": HQ MP3 previews")
                                             : juce::String ("HQ MP3 previews (log in to Freesound in Setup for the original files)");
    g.drawText (quality, titleArea.withTrimmedLeft (150), juce::Justification::centredLeft);
    g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
    const char* labels[] = { "LICENSE", "DURATION (S)", "ORDER" };
    for (int i = 0; i < 3; ++i)
        g.drawText (labels[i], optionsLabels[i], juce::Justification::centredLeft);
    g.drawText ("to", optionsLabels[1].withX (minDurationEditor.getRight()).withWidth (maxDurationEditor.getX() - minDurationEditor.getRight()), juce::Justification::centred);
    g.setFont (juce::Font (juce::FontOptions (14.0f)));
    g.setColour (searching ? ShepherdColours::white : ShepherdColours::dimText);
    g.drawText (status, statusArea, juce::Justification::centredLeft);
}

void FreesoundPanel::resized()
{
    auto b = getLocalBounds().reduced (14, 10);
    auto header = b.removeFromTop (40);
    closeButton.setBounds (header.removeFromRight (90).reduced (0, 2));
    logoArea = header.removeFromLeft (130).reduced (0, 6);
    header.removeFromLeft (14);
    titleArea = header;
    b.removeFromTop (8);

    auto searchRow = b.removeFromTop (40);
    luckyButton.setBounds (searchRow.removeFromRight (180));
    searchRow.removeFromRight (8);
    searchButton.setBounds (searchRow.removeFromRight (110));
    searchRow.removeFromRight (8);
    queryEditor.setBounds (searchRow);
    b.removeFromTop (8);

    // License, duration, order, + filter
    auto options = b.removeFromTop (36);
    addFilterButton.setBounds (options.removeFromRight (110));
    options.removeFromRight (12);
    optionsLabels[0] = options.removeFromLeft (70);
    licenseBox.setBounds (options.removeFromLeft (200).reduced (0, 2));
    options.removeFromLeft (16);
    optionsLabels[1] = options.removeFromLeft (104);
    minDurationEditor.setBounds (options.removeFromLeft (64));
    options.removeFromLeft (26);
    maxDurationEditor.setBounds (options.removeFromLeft (64));
    options.removeFromLeft (16);
    optionsLabels[2] = options.removeFromLeft (60);
    sortBox.setBounds (options.removeFromLeft (juce::jmin (180, options.getWidth())).reduced (0, 2));

    for (auto* filter : filters)
    {
        b.removeFromTop (6);
        filter->setBounds (b.removeFromTop (34));
    }
    b.removeFromTop (6);
    auto statusRow = b.removeFromTop (34);
    nextButton.setBounds (statusRow.removeFromRight (44));
    statusRow.removeFromRight (4);
    previousButton.setBounds (statusRow.removeFromRight (44));
    statusArea = statusRow;
    b.removeFromTop (4);
    list.setBounds (b);
}
