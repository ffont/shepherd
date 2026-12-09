/*
  ==============================================================================

    Track.h
    Created: 12 May 2021 4:14:25pm
    Author:  Frederic Font Corbera

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "helpers_shepherd.h"
#include "Clip.h"
#include "MusicalContext.h"
#include "HardwareDevice.h"


class Track
{
public:
    Track(const juce::ValueTree& state,
          std::function<juce::Range<double>()> playheadParentSliceGetter,
          std::function<GlobalSettingsStruct()> globalSettingsGetter,
          std::function<MusicalContext*()> musicalContextGetter,
          std::function<HardwareDevice*(juce::String deviceName, HardwareDeviceType type)> hardwareDeviceGetter,
          std::function<MidiOutputDeviceData*(juce::String deviceName)> midiOutputDeviceDataGetter
          );
    void bindState();
    juce::ValueTree state;
    
    juce::String getUUID() { return uuid.get(); };
    juce::String getName() { return name.get(); };
    
    void setOutputHardwareDeviceByName(juce::String deviceName);
    HardwareDevice* getOutputHardwareDevice();
    /** No output device (before the devices are created again; the track keeps the name of the one it had). */
    void clearOutputHardwareDevice() { outputHwDevice = nullptr; }
    /** The short name of the track's output device (also when there is no such device). */
    juce::String getOutputHardwareDeviceName() { return hardwareDeviceName.get(); }
    
    juce::String getMidiOutputDeviceName();
    int getMidiOutputChannel();
    
    void prepareClips();
    int getNumberOfClips();
    
    void processInputMessagesFromInputHardwareDevice(HardwareDevice* inputDevice,
                                                     double sliceLengthInBeats,
                                                     int sliceNumSamples,
                                                     double countInPlayheadPositionInBeats,
                                                     double playheadPositionInBeats,
                                                     int meter,
                                                     bool playheadIsDoingCountIn);
    
    void clipsProcessSlice();
    void clipsPrepareSlice();
    void clipsRenderRemainingNoteOffsIntoMidiBuffer();
    void clipsResetPlayheadPosition();
    
    Clip* getClipAt(int clipN);
    Clip* getClipWithUUID(juce::String clipUUID);
    void stopAllPlayingClips(bool now, bool deCue, bool reCue);
    void stopAllPlayingClipsExceptFor(int clipN, bool now, bool deCue, bool reCue);
    void stopAllPlayingClipsExceptFor(juce::String clipUUID, bool now, bool deCue, bool reCue);
    std::vector<int> getCurrentlyPlayingClipsIndex();
    void duplicateClipAt(int clipN);
    /** Scenes (message thread, holding the engine lock): a clip inserted at a position (its state, a new one if it
        is not valid), removed (its notes playing are stopped in the next slice), or moved to another position. */
    void insertClipAt(int clipN, juce::ValueTree clipState = {});
    void removeClipAt(int clipN);
    void moveClip(int fromClipN, int toClipN);
    
    bool hasClipsCuedToRecord();
    bool hasClipsCuedToRecordOrRecording();
    bool inputMonitoringEnabled();
    
    void setInputMonitoring(bool enabled);
    
    /** Whether the track's MIDI goes to its output hardware device (off when it plays a hosted instrument). */
    void setSendMidiToOutputDevice (bool shouldSend) { sendMidiToOutputDevice = shouldSend; }
    /** Audio tracks: their clips record audio, not the MIDI input. */
    void setAudioTrack (bool isAudio) { audioTrack = isAudio; }
    bool isAudioTrack() const { return audioTrack; }  // Message thread (it is set there)

    void clearMidiBuffers();
    juce::MidiBuffer* getLastSliceMidiBuffer();
    /** Audio thread: the clip that played in the last slice (nullptr if none). */
    Clip* getPlayingClip();
    void writeLastSliceMidiBufferToHardwareDeviceMidiBuffer();

private:
    
    juce::CachedValue<juce::String> uuid;
    juce::CachedValue<juce::String> name;
    
    juce::CachedValue<juce::String> hardwareDeviceName;
    juce::CachedValue<bool> inputMonitoring;
    juce::CachedValue<bool> fixedVelocity;  // Every note on of the track (its input and its clips) with velocity 127
    juce::MidiBuffer fixedVelocityScratch;
    void applyFixedVelocity(juce::MidiBuffer& buffer);
    
    HardwareDevice* outputHwDevice = nullptr;
    std::atomic<bool> sendMidiToOutputDevice { true };
    std::atomic<bool> audioTrack { false };
    juce::MidiBuffer noMidi;                          // What an audio track's clips record
    juce::Array<juce::MidiMessage> noNoteOnMessages;
    void setOutputHardwareDevice(HardwareDevice* device);
    
    juce::MidiBuffer lastSliceMidiBuffer;
    juce::MidiBuffer incomingMidiBuffer;
    juce::MidiBuffer removedClipsNoteOffs;  // The note offs of the clips removed, sent in the next slice
    
    // Used to keep track of last notes that could be potentially recorded in clip
    int lastMidiNoteOnMessagesToStore = 20;
    juce::Array<juce::MidiMessage> lastMidiNoteOnMessages;
    
    std::function<juce::Range<double>()> getPlayheadParentSlice;
    std::function<GlobalSettingsStruct()> getGlobalSettings;
    std::function<MusicalContext*()> getMusicalContext;
    std::function<HardwareDevice*(juce::String deviceName, HardwareDeviceType type)> getHardwareDeviceByName;
    std::function<MidiOutputDeviceData*(juce::String deviceName)> getMidiOutputDeviceData;
    juce::MidiBuffer* getMidiOutputDeviceBufferIfDevice();
    
    std::unique_ptr<ClipList> clips;
    
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Track)
};

struct TrackList: public drow::ValueTreeObjectList<Track>
{
    TrackList (const juce::ValueTree& v,
               std::function<juce::Range<double>()> playheadParentSliceGetter,
               std::function<GlobalSettingsStruct()> globalSettingsGetter,
               std::function<MusicalContext*()> musicalContextGetter,
               std::function<HardwareDevice*(juce::String deviceName, HardwareDeviceType type)> hardwareDeviceGetter,
               std::function<MidiOutputDeviceData*(juce::String deviceName)> midiOutputDeviceDataGetter)
    : drow::ValueTreeObjectList<Track> (v)
    {
        getPlayheadParentSlice = playheadParentSliceGetter;
        getGlobalSettings = globalSettingsGetter;
        getMusicalContext = musicalContextGetter;
        getHardwareDeviceByName = hardwareDeviceGetter;
        getMidiOutputDeviceData = midiOutputDeviceDataGetter;
        rebuildObjects();
    }

    ~TrackList()
    {
        freeObjects();
    }

    bool isSuitableType (const juce::ValueTree& v) const override
    {
        return v.hasType (ShepherdIDs::TRACK);
    }

    Track* createNewObject (const juce::ValueTree& v) override
    {
        return new Track (v,
                          getPlayheadParentSlice,
                          getGlobalSettings,
                          getMusicalContext,
                          getHardwareDeviceByName,
                          getMidiOutputDeviceData);
    }

    void deleteObject (Track* c) override
    {
        delete c;
    }

    void newObjectAdded (Track*) override    {}
    void objectRemoved (Track*) override     {}
    void objectOrderChanged() override       {}
    
    Track* getObjectWithUUID(const juce::String& uuid) {
        for (auto* object: objects){
            if (object->getUUID() == uuid){
                return object;
            }
        }
        return nullptr;
    }
    
    std::function<juce::Range<double>()> getPlayheadParentSlice;
    std::function<GlobalSettingsStruct()> getGlobalSettings;
    std::function<MusicalContext*()> getMusicalContext;
    std::function<HardwareDevice*(juce::String deviceName, HardwareDeviceType type)> getHardwareDeviceByName;
    std::function<MidiOutputDeviceData*(juce::String deviceName)> getMidiOutputDeviceData;
};
