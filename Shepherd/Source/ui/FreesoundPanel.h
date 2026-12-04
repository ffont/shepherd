/*
  ==============================================================================

    FreesoundPanel.h

    "Import from Freesound" (audio clips): searches Freesound (a query, the
    license, the duration, the order and filters on any field, each with its
    description), lists the sounds found (their waveform image, name, author,
    duration, license and format; a page at a time), plays their previews,
    and downloads the sound selected (see FreesoundClient::download).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "FreesoundClient.h"
#include "ShepherdWidgets.h"

class TrackAudioEngine;

class FreesoundPanel : public juce::Component,
                       private juce::ListBoxModel,
                       private juce::Timer
{
public:
    FreesoundPanel (FreesoundClient& clientToUse, TrackAudioEngine* engineToUse, juce::File downloadFolderToUse);
    ~FreesoundPanel() override;

    /** The sound selected, downloaded (the panel stays open: close it from here). */
    std::function<void (const juce::File& file, const FreesoundSound& sound)> onSoundSelected;
    std::function<void()> onClose;
    std::function<void (const juce::String&)> notify;

    void paint (juce::Graphics& g) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress& key) override;

    /** Debug: searches for a query. */
    void searchFor (const juce::String& query) { queryEditor.setText (query, false); runSearch (1); }
    /** Debug: plays the preview of a result / selects it. */
    void debugPreview (int index) { togglePreview (index); }
    void debugSelect (int index) { selectSound (index); }

private:
    class FilterRow;
    class ResultRow;

    // ListBoxModel
    int getNumRows() override { return (int) sounds.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override {}
    juce::Component* refreshComponentForRow (int row, bool selected, juce::Component* existing) override;
    void timerCallback() override;

    void runSearch (int page);
    void addFilter();
    void togglePreview (int index);
    void selectSound (int index);
    juce::String detailsOf (const FreesoundSound& sound) const;

    FreesoundClient& client;
    TrackAudioEngine* engine;
    juce::File downloadFolder;
    std::vector<FreesoundSound> sounds;
    int numMatching = 0, page = 1;
    bool searching = false;
    juce::String status;
    int previewIndex = -1, loadingPreview = -1, downloading = -1;
    int searchGeneration = 0;

    std::unique_ptr<juce::Drawable> logo;
    juce::TextEditor queryEditor, minDurationEditor, maxDurationEditor;
    juce::ComboBox licenseBox, sortBox;
    LedButton searchButton { "Search" }, addFilterButton { "+ Filter" }, closeButton { "Close" },
              previousButton { "<" }, nextButton { ">" };
    juce::OwnedArray<FilterRow> filters;
    juce::ListBox list { "Sounds", this };
    juce::Rectangle<int> logoArea, titleArea, statusArea, optionsLabels[3];

    std::shared_ptr<bool> alive = std::make_shared<bool> (true);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FreesoundPanel)
};
