
#pragma once

#include <JuceHeader.h>
#include "Sequencer.h"
#if SHEPHERD_NATIVE_UI
#include "ShepherdUI.h"
#include "TrackAudioEngine.h"
#else
#include "DevelopmentUIComponent.h"
#endif

// With the native UI (SHEPHERD_NATIVE_UI, CMake builds), the UI accesses the sequencer's state directly (instruments
// are bundled or plugins: no sine synth here). Otherwise (Projucer builds), a development UI with the Push2
// simulator is shown in Debug builds.
#if SHEPHERD_NATIVE_UI
 #define SHEPHERD_TEST_SYNTH 0
 #define SHEPHERD_DEV_UI 0
#else
 #define SHEPHERD_TEST_SYNTH JUCE_DEBUG
 #define SHEPHERD_DEV_UI JUCE_DEBUG
#endif


//==============================================================================
/*
    This component lives inside our window, and this is where you should put all
    your controls and content.
*/
class MainComponent: public juce::AudioAppComponent,
                     private juce::ActionListener
                       
{
public:
    #if SHEPHERD_DEV_UI
    MainComponent() : devUiComponent(&sequencer)
    #else
    MainComponent()
    #endif
    {
        internalSynthCombinedBuffer.ensureSize(MIDI_BUFFER_MIN_BYTES * 10);
        samplerCombinedBuffer.ensureSize(MIDI_BUFFER_MIN_BYTES * 10);
        
        #if SHEPHERD_NATIVE_UI
        // The tracks' audio: hosted instruments and effects, external devices' audio inputs, gains and meters
        audioEngine = std::make_unique<TrackAudioEngine> (sequencer, deviceManager);
        int numInputChannels = 2;
        #else
        int numInputChannels = 0;
        #endif
        int numOutputChannels = 2;
        
        // Some platforms require permissions to open input channels so request that here
        if (juce::RuntimePermissions::isRequired (juce::RuntimePermissions::recordAudio)
            && ! juce::RuntimePermissions::isGranted (juce::RuntimePermissions::recordAudio))
        {
            juce::RuntimePermissions::request (juce::RuntimePermissions::recordAudio,
                                               [&] (bool granted) { setAudioChannels (granted ? numInputChannels : 0, numOutputChannels); });
        }
        else
        {
            // Specify the number of input and output channels that we want to open
            #if SHEPHERD_NATIVE_UI
            // The audio device chosen last (in the setup panel, or with /audio/setDevice)
            const auto savedSettings = TrackAudioEngine::getSavedAudioDeviceSettings (sequencer);
            setAudioChannels (numInputChannels, numOutputChannels, savedSettings.get());
            #else
            setAudioChannels (numInputChannels, numOutputChannels);
            #endif
        }
        
        // Init sine synth with nSynthVoices voices (used for testig purposes only)
        #if SHEPHERD_TEST_SYNTH
        for (auto i = 0; i < nSynthVoices; ++i)
            sineSynth.addVoice (new SineWaveVoice());
        sineSynth.addSound (new SineWaveSound());
        #endif
        
        // Add debug UI components
        #if SHEPHERD_NATIVE_UI
        ui = std::make_unique<ShepherdUI> (sequencer, audioEngine.get());
        addAndMakeVisible (*ui);
        setSize (1180, 820);
        #elif SHEPHERD_DEV_UI
        addAndMakeVisible(devUiComponent);
        setSize (devUiComponent.getWidth(), devUiComponent.getHeight());
        #else
        setSize(10, 10); // I think this needs to be called anyway...
        #endif
        
        // Add action listener so sequencer can send messages to MainComponent
        sequencer.addActionListener(this);
    }

    ~MainComponent() override
    {
        shutdownAudio();
        #if SHEPHERD_NATIVE_UI
        ui.reset();
        audioEngine.reset();
        #endif
    }
    
    void actionListenerCallback (const juce::String &message) override
    {
        juce::String actionName = message.substring(0, message.indexOf(":"));
        juce::String actionData = message.substring(message.indexOf(":") + 1);
    
        #if SHEPHERD_DEV_UI
        if (actionName == ACTION_UPDATE_DEVUI_RELOAD_BROWSER) {
            devUiComponent.reloadBrowser();
        }
        #endif
    }

    void prepareToPlay (int samplesPerBlockExpected, double sampleRate) override
    {
        std::cout << "Prepare to play called with samples per block " << samplesPerBlockExpected << " and sample rate " << sampleRate << std::endl;
        const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
        sineSynth.setCurrentPlaybackSampleRate (sampleRate);
        sequencer.prepareSequencer(samplesPerBlockExpected, sampleRate);
        #if SHEPHERD_NATIVE_UI
        numActiveInputChannels = 0;
        if (auto* device = deviceManager.getCurrentAudioDevice())
            numActiveInputChannels = device->getActiveInputChannels().countNumberOfSetBits();
        audioEngine->prepareToPlay (samplesPerBlockExpected, sampleRate);
        #endif
    }
    
    void getNextAudioBlock (const juce::AudioSourceChannelInfo& bufferToFill) override
    {
        int sliceNumSamples = bufferToFill.numSamples;
        // The message thread holds this lock only briefly (actions, timers); see ShepherdHelpers::getEngineLock
        const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
        sequencer.getNextMIDISlice(sliceNumSamples);

        #if SHEPHERD_NATIVE_UI
        // The buffer holds the audio input; the engine renders and mixes the tracks (the internal test devices
        // play a sine synth per track)
        audioEngine->process (*bufferToFill.buffer, bufferToFill.startSample, sliceNumSamples, numActiveInputChannels);
        #else
        bufferToFill.clearActiveBufferRegion();
        #endif

        #if SHEPHERD_TEST_SYNTH && ! SHEPHERD_NATIVE_UI
        // All buffers are combined into a single buffer which is then sent to the synth
        internalSynthCombinedBuffer.clear();
        for (auto deviceData: *sequencer.getMidiOutDevices()){
            if (deviceData != nullptr){
                internalSynthCombinedBuffer.addEvents(deviceData->buffer, 0, sliceNumSamples, 0);
            }
        }
        
        if (sequencer.shouldRenderWithInternalSynth()){
            sineSynth.renderNextBlock (*bufferToFill.buffer, internalSynthCombinedBuffer, bufferToFill.startSample, sliceNumSamples);
        }
        #endif
    }
    
    void releaseResources() override
    {
        #if SHEPHERD_NATIVE_UI
        const juce::ScopedLock engineLock (ShepherdHelpers::getEngineLock());
        audioEngine->releaseResources();
        #endif
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));
    }
    
    void resized() override
    {
        #if SHEPHERD_NATIVE_UI
        if (ui != nullptr)
            ui->setBounds (getLocalBounds());
        #elif SHEPHERD_DEV_UI
        devUiComponent.setBounds(getLocalBounds());
        #else
        setSize(10, 10); // I think this needs to be called anyway...
        #endif
    }

private:
    Sequencer sequencer;
    
    // Internal midi buffers used for debugging purposes or for passing MIDI to the sampler (if sampler mode on)
    juce::MidiBuffer internalSynthCombinedBuffer;
    juce::MidiBuffer samplerCombinedBuffer;
    
    // Internal synth for testing
    juce::Synthesiser sineSynth;
    int nSynthVoices = 32;
    
    #if SHEPHERD_NATIVE_UI
    std::unique_ptr<TrackAudioEngine> audioEngine;
    std::unique_ptr<ShepherdUI> ui;  // Created after the sequencer (and destroyed before it)
    int numActiveInputChannels = 0;
    #elif SHEPHERD_DEV_UI
    // Only for desktop app UI
    DevelopmentUIComponent devUiComponent;
    #endif
    
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
