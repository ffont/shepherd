/*
  ==============================================================================

    PushPages.h

    The pages of the Push (see push/PushPage.h) and the menus they share with
    the screen:

    - MenuModel: a menu built once (items, checked, disabled, submenus,
      separators and headers), shown on the screen as a juce::PopupMenu or on
      the Push as a MenuPage. The clip, scene and track menus use it.
    - MenuPage: a menu on the Push. Its items are the upper row (a page of 8;
      Page left/right for the others; in a submenu the first one is Back),
      their full names on the display below them, the title and a message
      (a confirmation: Cancel and the action). The first item is Back.

    On a Push 3 the jog wheel picks from the lists: its turn moves through
    them (a menu's items, the scenes, the devices, the setup's sessions and
    devices, the Freesound results, the audio files) and its press
    chooses (as the item's button; Shift + press in the browsers: Load).
    - ScenePage (Shift + scene button): the scene settings.
    - DevicePage (Track view), DeviceUIPage (a device's page), MixerPage (Mix), TextPage (a name to type),
      SetupPage (Setup), FreesoundPage and BrowsePage (an audio clip's file):
      see their comments.

    ShepherdUI keeps them in a stack (openPushPage, closePushPage): the top
    one gets the Push's encoders, rows and the buttons it uses, and draws on
    the display over the clips. A menu, confirmation or text asked while
    acting on the Push (ShepherdUI::actingFromPush) opens here; asked from the
    window, it opens on the screen.

  ==============================================================================
*/

#pragma once

#include "BundledInstruments.h"
#include <JuceHeader.h>
#include "push/PushPage.h"
#include "push/pushui/PushUIConnection.h"
#include "push/pushui/PushUIDisplayList.h"
#include "FreesoundClient.h"

class ShepherdUI;
struct PluginSlot;


/** A menu for the screen (PopupMenu) or the Push (MenuPage), built with the same calls as a juce::PopupMenu. */
class MenuModel
{
public:
    struct Item
    {
        enum class Kind { item, separator, header };
        Kind kind = Kind::item;
        juce::String label;
        bool enabled = true, checked = false;
        std::function<void()> action;
        std::vector<Item> submenu;
        bool hasSubmenu = false;
        bool keepOpen = false;
        juce::Colour colour;  // Its text's (on the screen; none: the usual)
    };

    void addSectionHeader (const juce::String& title) { items.push_back ({ Item::Kind::header, title }); }
    void addSeparator() { items.push_back ({ Item::Kind::separator }); }
    void addItem (const juce::String& label, std::function<void()> action) { addItem (label, true, false, std::move (action)); }
    void addItem (const juce::String& label, bool enabled, bool checked, std::function<void()> action)
    {
        Item item;
        item.label = label;
        item.enabled = enabled && action != nullptr;
        item.checked = checked;
        item.action = std::move (action);
        items.push_back (std::move (item));
    }
    void addSubMenu (const juce::String& label, const MenuModel& submenu, bool enabled = true, juce::Colour colour = {})
    {
        Item item;
        item.label = label;
        item.enabled = enabled;
        item.colour = colour;
        item.submenu = submenu.items;
        item.hasSubmenu = true;
        items.push_back (std::move (item));
    }

    /** The title: the first header (if any). */
    juce::String getTitle() const
    {
        for (const auto& item : items)
            if (item.kind == Item::Kind::header)
                return item.label;
        return {};
    }

    juce::PopupMenu toPopupMenu() const { return toPopupMenu (items); }
    static juce::PopupMenu toPopupMenu (const std::vector<Item>& itemsToShow)
    {
        juce::PopupMenu menu;
        for (const auto& item : itemsToShow)
        {
            if (item.kind == Item::Kind::header)
                menu.addSectionHeader (item.label);
            else if (item.kind == Item::Kind::separator)
                menu.addSeparator();
            else
            {
                juce::PopupMenu::Item entry (item.label);
                entry.isEnabled = item.enabled;
                entry.isTicked = item.checked;
                entry.colour = item.colour;
                if (item.hasSubmenu)
                {
                    entry.itemID = 0;  // Not an item to choose (it opens its submenu)
                    entry.subMenu = std::make_unique<juce::PopupMenu> (toPopupMenu (item.submenu));
                }
                else
                    entry.action = item.action;
                menu.addItem (std::move (entry));
            }
        }
        return menu;
    }

    std::vector<Item> items;
};


/** A menu on the Push (or a confirmation: a message and its choices). */
class MenuPage : public PushPage
{
public:
    MenuPage (const MenuModel& menu, const juce::String& messageToShow = {});

    std::array<PushButtonInfo, 8> getUpperRow() override;
    void upperRowPressed (int index) override;
    bool jogIncrement (int increment) override;
    bool buttonPressed (int cc, bool shift) override;
    bool getButtonColour (int cc, juce::Colour& colour) override;
    void draw (juce::Graphics& g) override;
    bool goBack() override;

private:
    struct Level
    {
        juce::String title;
        std::vector<MenuModel::Item> items;  // Without separators and headers
        int page = 0;
        int jogCursor = -1;  // The item a Push 3's jog wheel points at, on the page shown (-1: none)
    };
    std::vector<Level> levels;  // The menu, then the submenus opened
    juce::String message;
    /** The items of the page shown (in a submenu, the first is Back: nullptr). */
    std::vector<const MenuModel::Item*> shownItems() const;
    int numPages() const;
    int perPage() const { return 7; }  // (Back first)
};


/** A list whose highlighted choice is applied by Select. Categories open a second column. */
class PushListPage : public PushPage
{
public:
    explicit PushListPage (MenuModel menu, std::function<void()> onCancel = {});
    std::array<PushButtonInfo, 8> getUpperRow() override;
    void upperRowPressed (int index) override;
    void knobIncrement (int knob, int increment) override;
    bool jogIncrement (int increment) override;
    bool buttonPressed (int cc, bool shift) override;
    bool goBack() override;
    void draw (juce::Graphics& g) override;

private:
    juce::String title;
    std::vector<MenuModel::Item> entries;  // Headers after the first: dividers
    int row = 0, choice = 0;
    int nextRow (int from, int increment) const;
    int primaryColumnSlots = 1, childColumnSlots = 1;
    bool choosingChild = false;
    std::function<void()> cancel;
};

/** The scene settings (Shift + scene button, a panel of Session view): the scene, its length and position on the
    encoders; Back, Copy clips, Paste clips, Rename and Remove in the upper row; its clips below. The jog wheel's
    press plays it. */
class ScenePage : public PushPage
{
public:
    ScenePage (ShepherdUI& uiToUse, int sceneToShow) : ui (uiToUse), scene (sceneToShow) {}

    std::array<PushDisplay::KnobInfo, 8> getKnobs() override;
    void knobIncrement (int knob, int increment) override;
    bool jogIncrement (int increment) override;
    std::array<PushButtonInfo, 8> getUpperRow() override;
    void upperRowPressed (int index) override;
    bool buttonPressed (int cc, bool shift) override;
    void draw (juce::Graphics& g) override;
    void update() override;

private:
    ShepherdUI& ui;
    int scene;
};


/** Track view (a track button): the selected track's macro knobs on the encoders (an audio track: what it records
    and how), its chain in the upper row ("Mod", the MIDI effects, the source (marked with a keyboard), the audio
    effects, then "+ Add effect"). A device's button opens its controls (a plugin: its DeviceUIPage), with Back
    first: its parameters on the encoders (Page left/right: more; a device's definition: its pages, then the next
    section's) and the effect's visualization below. Mod: the 4 modulator slots on the lower row (an empty one: choose
    its type; the one shown again: change its type or clear it), the slot's parameters, steps and targets (Page
    left/right) on the encoders. Add Device (a Push 3's swap button, Browse): the source (None, Device, Audio);
    Delete + effect: remove it; Mute + effect: bypass it; Shift + effect: assign its on/off to a macro knob or modulate
    it; Shift + Left/Right: move it; Shift + touch a knob: assign that parameter to a macro knob or modulate it. */
class DevicePage : public PushPage
{
public:
    DevicePage (ShepherdUI& uiToUse, int trackToShow) : ui (uiToUse), track (trackToShow) {}

    std::array<PushDisplay::KnobInfo, 8> getKnobs() override;
    void knobIncrement (int knob, int increment) override;
    void knobTouched (int knob, bool touched) override;
    std::array<PushButtonInfo, 8> getUpperRow() override;
    void upperRowPressed (int index) override;
    bool buttonPressed (int cc, bool shift) override;
    bool getButtonColour (int cc, juce::Colour& colour) override;
    void draw (juce::Graphics& g) override;
    bool isAnimating() const override { return true; }  // Levels in the visualizations
    void update() override;
    bool goBack() override;
    // The modulators selected: their 4 slots on the lower row
    bool usesLowerRow() const override;
    std::array<PushButtonInfo, 8> getLowerRow() override;
    void lowerRowPressed (int index) override;

    void showAddMenu();
    static void showSourceMenu (ShepherdUI& ui, int track);
    juce::String recordSourceName (const juce::String& input) const;
    /** Selects the instrument (empty) or an effect. */
    void selectSlot (const juce::String& effectUuid);

    /** A knob turned on a parameter (a controller, see TrackControllers): a step at a time if it has steps, otherwise
        1% (Shift: 0.1%). */
    static void incrementController (ShepherdUI& ui, int track, const juce::String& controller, int increment);
    /** Select + touch a knob: a menu to assign its parameter to a master knob (and to rename that one). */
    static void showAssignMenu (ShepherdUI& ui, int track, const juce::String& controller);

private:
    struct Slot
    {
        juce::String name, effectUuid, type;  // No uuid: the instrument
        bool bypassed = false;
    };
    std::vector<Slot> getSlots() const;
    int chainOffset (const std::vector<Slot>& slots) const;  // Buttons before the chain on the upper row
    void showEffectPresets (const Slot& slot);
    juce::StringArray getControllers();  // Of the selected slot, its page shown
    int numPages();
    juce::String sourceName() const;
    std::array<PushDisplay::KnobInfo, 8> getMacroKnobs();
    juce::StringArray getMacroControllers() const;
    int numMacroPages() const;
    juce::StringArray getAudioInputs() const;  // What an audio track can record
    juce::String getAudioInput() const;

    ShepherdUI& ui;
    int track;
    int macroPage = 0;
    int selected = -1;  // The device whose controls are shown (-1: the macro knobs)
    std::array<bool, 8> touchedWithShift {};  // Touched with Shift held, not turned yet (released: assign it)
    std::map<juce::String, int> builtInPages;  // The page shown of the built-in effects with more than 8 parameters
    // The modulators (the first slot, "Mod"): the slot shown (lower row), and its pages: its parameters, its steps'
    // values (8 a page) and its targets (their depths)
    int modulatorSlot = 0, modulatorPage = 0;
    int numModulatorPages();
    juce::String modulatorPageName (int page);  // "parameters", "steps", "targets"
    juce::StringArray getModulatorControllers();
    void showModulatorTypeMenu (int slot);
    std::unique_ptr<juce::Component> modulatorView;  // A ModulatorVisualization, drawn on the display
};


/** A device's page (pressing the selected device again in DevicePage, or the track menu's Show plugin UI on the Push):
    the page of a plugin, the instrument or an effect. Upper row button 1 is Back (to the chain); the others and the
    lower row are the plugin's. Plugins without a page of their own get the generic page: their parameter groups (or
    pages of 8 parameters) after Presets on the upper row and on the lower row (Page left/right: more), the parameters
    of the selected one on the encoders. It closes if the plugin is removed or replaced, or the track changes. */
class DeviceUIPage : public PushPage
{
public:
    DeviceUIPage (ShepherdUI& uiToUse, int trackToShow, const juce::String& effectUuidToShow);
    ~DeviceUIPage() override;

    std::array<PushDisplay::KnobInfo, 8> getKnobs() override;
    void knobIncrement (int knob, int increment) override;
    void knobTouched (int knob, bool touched) override;
    bool jogIncrement (int increment) override;
    std::array<PushButtonInfo, 8> getUpperRow() override;
    void upperRowPressed (int index) override;
    bool usesLowerRow() const override { return ! hasBuiltInPage() && (! isCustom() || displayList.getLayout().usesLowerRow); }
    std::array<PushButtonInfo, 8> getLowerRow() override;
    void lowerRowPressed (int index) override;
    bool usesPads() const override { return isCustom() && displayList.getLayout().usesPads; }
    std::array<std::array<BottomSheet::PadLed, 8>, 8> getPads() override;
    bool wantsPadPressesAndReleases() const override { return isCustom(); }
    void padDown (int column, int row, int velocity) override;
    void padUp (int column, int row) override;
    void buttonReleased (int cc) override;
    bool buttonPressed (int cc, bool shift) override;
    bool getButtonColour (int cc, juce::Colour& colour) override;
    int getRegionsDrawnByPage() override { return hasBuiltInPage() ? bodyRegion : isCustom() ? (int) displayList.getLayout().regions : 0; }
    void draw (juce::Graphics& g) override;
    bool isAnimating() const override;
    void update() override;

    /** Whether a slot of the chain is a plugin (it has a device page). */
    static bool hasPage (ShepherdUI& ui, int track, const juce::String& effectUuid);
    /** Whether it shows the plugin's own page (otherwise the generic one). */
    bool isCustom() const { return connection != nullptr && displayList.hasFrame(); }

private:
    struct Section
    {
        juce::String name;
        juce::Array<int> parameters;  // Indices of the plugin's parameters
    };
    void buildSections();
    juce::String controllerFor (int parameter) const;
    juce::StringArray getControllers();
    void selectSection (int section);  // Of all, scrolling the rows to show it

    // The plugin's own page (PushUIProtocol.h)
    void send (shepherd::pushui::MessageType type, shepherd::pushui::Object object = {});
    void handleAnswer (const shepherd::pushui::Message& answer);
    void handleRequests (const shepherd::pushui::List& requests);
    void sendResult (int requestId, bool cancelled, int index, const juce::String& text);
    uint32_t modifiers() const;
    void stopPage();  // The plugin is gone: no more messages
    void sendOpen();
    // Its lists and tile grids (Shepherd scrolls them and keeps their selection)
    struct ListState { int selected = 0, declared = -1, first = 0, accumulated = 0; };
    const shepherd::pushui::ListDeclaration* findList (int encoder) const;  // Scrolled by an encoder (-1: the jog wheel)
    void scrollList (const shepherd::pushui::ListDeclaration& list, int increment);
    void updateLists();  // After a frame: the page's selections, the lists gone
    void drawList (juce::Graphics& g, int id);
    std::map<int, ListState> lists;

    void showPresets();
    void drawBundledInstrument (juce::Graphics& g);
    const BundledInstruments::ControlPage* currentInstrumentPage() const;
    int firstPageShown() const;  // The first of the instrument's pages on the upper row
    bool hasBuiltInPage() const { return ladderSynth || bundled != BundledInstruments::Kind::none; }
    static constexpr int upperSections = 6;  // Back and Presets take the first two buttons.
    static constexpr int sectionsShown = upperSections + 8;
    ShepherdUI& ui;
    int track;
    juce::String effectUuid;  // Empty: the instrument
    std::weak_ptr<PluginSlot> slot;
    juce::AudioPluginInstance* instance = nullptr;  // (to know if the slot's plugin changed)
    std::vector<Section> sections;
    int selected = 0, firstShown = 0;
    std::array<bool, 8> touchedWithShift {};  // Touched with Shift held, not turned yet (released: assign it)

    std::shared_ptr<PushUIConnection> connection;
    PushUIDisplayList displayList;
    BundledInstruments::Kind bundled = BundledInstruments::Kind::none;
    bool ladderSynth = false;
    std::vector<BundledInstruments::ControlPage> instrumentPages;  // Of the bundled instruments (pages of knobs)
    int instrumentPage = 0;
    bool opened = false, openSent = false;
    double lastFrameRequest = 0.0, lastFrameChange = 0.0;
};


/** Volume on the encoders, pan while Shift is held, and mute or solo in the upper row. */
class MixerPage : public PushPage
{
public:
    explicit MixerPage (ShepherdUI& uiToUse) : ui (uiToUse) {}

    std::array<PushDisplay::KnobInfo, 8> getKnobs() override;
    void knobIncrement (int knob, int increment) override;
    void knobTouched (int knob, bool touched) override;
    std::array<PushButtonInfo, 8> getUpperRow() override;
    void upperRowPressed (int index) override;
    bool buttonPressed (int cc, bool shift) override;
    bool getButtonColour (int cc, juce::Colour& colour) override;
    void draw (juce::Graphics& g) override;
    bool isAnimating() const override { return true; }
    void update() override;

private:
    int numTracks() const;
    bool panMode() const;  // While Shift is held: the knobs are the pans
    ShepherdUI& ui;
    enum class Reset { none, gain, pan };
    std::array<Reset, 8> pendingReset {};
    std::array<std::pair<float, float>, 9> levels {};  // Stereo peaks, the master last
};


/** Text on the Push (a name to type). The display shows the text, with the cursor, and all the characters (a-z,
    A-Z, digits, symbols and a space; for some texts only letters, digits and the space): turning any of the first 7 encoders (or a Push 3's jog wheel) moves through
    them (Shift: a row at a time), Add (the lower row, a Push 3's jog wheel press) types the one selected at the
    cursor. The 8th encoder (and Left/Right, a Push 3's jog wheel tilted) moves the cursor; Delete (the lower row,
    the Push's Delete) removes the character before it. The upper row has suggestions; the lower row also has
    Cancel, Space, Clear and Done. */
class TextPage : public PushPage
{
public:
    /** plainCharacters: only letters, digits and the space (e.g. a session's name, which is a folder's). */
    TextPage (const juce::String& titleToShow, const juce::String& initialText, const juce::StringArray& suggestionsToShow,
              std::function<void (const juce::String&)> onDoneToCall, bool plainCharacters = false);

    void knobIncrement (int knob, int increment) override;
    bool jogIncrement (int increment) override;
    std::array<PushButtonInfo, 8> getUpperRow() override;
    void upperRowPressed (int index) override;
    bool usesLowerRow() const override { return true; }
    std::array<PushButtonInfo, 8> getLowerRow() override;
    void lowerRowPressed (int index) override;
    bool buttonPressed (int cc, bool shift) override;
    bool getButtonColour (int cc, juce::Colour& colour) override;
    void draw (juce::Graphics& g) override;
    bool goBack() override;  // Cancelled
    bool backWithLeft() const override { return false; }  // (Left moves the cursor)

    /** The characters, in the rows shown (the space is the last one): all of them, or only letters, digits and the space. */
    static const juce::StringArray& allCharacterRows();
    static const juce::StringArray& plainCharacterRows();
    std::function<bool()> isShiftHeld;
    std::function<void()> onCancel;  // Cancel pressed

    static constexpr int maximumLength = 64;

private:
    void moveSelection (int increment, bool byRow);
    void add (const juce::String& character);
    void deleteBackwards();
    juce::String selectedCharacter() const;

    juce::String title, text;
    juce::StringArray suggestions;
    std::function<void (const juce::String&)> onDone;
    const juce::StringArray& rows;  // The characters shown
    int cursor = 0;                 // Where the next character goes (0..text.length())
    int row = 0, column = 0;        // The character selected
    int knobRemainder = 0;          // The encoders move a character every 2 steps (they are fine)
};


/** Settings view (Setup): its tabs in the upper row (General, Metronome, Sessions, Recording, Devices, Audio, Push,
    About: with the network address), their settings on the encoders and their actions in the lower row. */
class SetupPage : public PushPage
{
public:
    SetupPage (ShepherdUI& uiToUse, int tabToShow = 0);

    enum Tab { general, metronome, sessions, recording, devices, audio, pushTab, about, numTabs };
    static juce::StringArray tabNames() { return { "General", "Metronome", "Sessions", "Recording", "Devices", "Audio", "Push", "About" }; }
    int getTab() const { return tab; }

    std::array<PushDisplay::KnobInfo, 8> getKnobs() override;
    void knobIncrement (int knob, int increment) override;
    void knobTouched (int knob, bool touched) override;
    bool jogIncrement (int increment) override;
    std::array<PushButtonInfo, 8> getUpperRow() override;
    void upperRowPressed (int index) override;
    bool usesLowerRow() const override { return true; }
    std::array<PushButtonInfo, 8> getLowerRow() override;
    void lowerRowPressed (int index) override;
    bool buttonPressed (int cc, bool shift) override;
    bool getButtonColour (int cc, juce::Colour& colour) override;
    void draw (juce::Graphics& g) override;
    void update() override;

private:
    void refresh();  // Reads the sessions and devices again
    juce::var audioValue (const juce::String& property) const;  // The audio setup, with the changes not applied yet
    juce::var info (const juce::Identifier& node, const juce::String& property) const;  // A read-only info node's JSON
    void saveDevices (const juce::String& message);
    void addDevice (bool output);

    ShepherdUI& ui;
    int tab = general;
    bool sessionKnobTapped = false;
    std::vector<juce::File> sessionFiles;
    int sessionIndex = 0;
    juce::Array<juce::var> deviceList;
    int deviceIndex = 0;
    double devicesChangedTime = 0.0;  // Saved a moment after the last change
    juce::NamedValueSet audioChanges;
    double audioChangedTime = 0.0;    // Applied a moment after the last change
};


/** Freesound on the Push (an audio clip's "Import from Freesound"): the search's results in the upper row (8 at a
    time; the first encoder scrolls them), sort, license and maximum duration on the encoders; the lower row:
    Search (a query to type), Preview, Stop, Random, Load (into the clip). Page left/right: the results' pages. */
class FreesoundPage : public PushPage
{
public:
    FreesoundPage (ShepherdUI& uiToUse, int trackToUse, int sceneToUse) : ui (uiToUse), track (trackToUse), scene (sceneToUse) {}

    void search (const juce::String& newQuery);
    void askQuery();

    std::array<PushDisplay::KnobInfo, 8> getKnobs() override;
    void knobIncrement (int knob, int increment) override;
    bool jogIncrement (int increment) override;
    std::array<PushButtonInfo, 8> getUpperRow() override;
    void upperRowPressed (int index) override;
    bool usesLowerRow() const override { return true; }
    std::array<PushButtonInfo, 8> getLowerRow() override;
    void lowerRowPressed (int index) override;
    bool buttonPressed (int cc, bool shift) override;
    bool getButtonColour (int cc, juce::Colour& colour) override;
    void draw (juce::Graphics& g) override;
    bool isAnimating() const override { return searching; }
    bool goBack() override;

private:
    void runSearch();
    void preview();

    ShepherdUI& ui;
    int track, scene;
    FreesoundSearchOptions options;
    std::vector<FreesoundSound> results;
    int numMatching = 0, selected = 0;
    bool searching = false;
    juce::String status;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);  // For the callbacks after it closed
};


/** Audio files on the Push (an audio clip's "Load audio file"): places (the session's audio, Music, Downloads...),
    then their folders and audio files, in the upper row (8 at a time; the first encoder scrolls); a folder opens,
    a file is selected and previewed. Lower row: Up (the folder above), Preview, Stop, Load (into the clip). */
class BrowsePage : public PushPage
{
public:
    BrowsePage (ShepherdUI& uiToUse, int trackToUse, int sceneToUse);

    std::array<PushDisplay::KnobInfo, 8> getKnobs() override;
    void knobIncrement (int knob, int increment) override;
    bool jogIncrement (int increment) override;
    std::array<PushButtonInfo, 8> getUpperRow() override;
    void upperRowPressed (int index) override;
    bool usesLowerRow() const override { return true; }
    std::array<PushButtonInfo, 8> getLowerRow() override;
    void lowerRowPressed (int index) override;
    bool buttonPressed (int cc, bool shift) override;
    void draw (juce::Graphics& g) override;
    bool goBack() override;

private:
    void open (const juce::File& folder);  // An invalid file: the places
    void preview();
    juce::String nameOf (const juce::File& file) const;

    ShepherdUI& ui;
    int track, scene;
    juce::File folder;
    std::vector<juce::File> entries;
    std::vector<std::pair<juce::String, juce::File>> places;
    int selected = 0;
};
