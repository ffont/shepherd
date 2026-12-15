/*
  ==============================================================================

    This file contains the basic startup code for a JUCE application.

  ==============================================================================
*/

#include <JuceHeader.h>
#include "MainComponent.h"
#if JUCE_LINUX
 #include <csignal>
#endif

// Headless (Linux): with --headless, SHEPHERD_HEADLESS=1 or a build with -DSHEPHERD_HEADLESS=ON, there is no
// window: the UI runs without being shown and the Push (always on) is the only way to use it. SIGINT and SIGTERM
// quit (e.g. systemctl stop).
#ifndef SHEPHERD_HEADLESS_DEFAULT
 #define SHEPHERD_HEADLESS_DEFAULT 0
#endif
namespace { std::atomic<bool> quitRequested { false }; }

//==============================================================================
class ShepherdApplication  : public juce::JUCEApplication
{
public:
    //==============================================================================
    ShepherdApplication() {}

    const juce::String getApplicationName() override       { return ProjectInfo::projectName; }
    const juce::String getApplicationVersion() override    { return ProjectInfo::versionString; }
    bool moreThanOneInstanceAllowed() override             { return true; }

    //==============================================================================
    void initialise (const juce::String& commandLine) override
    {
       #if JUCE_LINUX
        const auto variable = juce::SystemStats::getEnvironmentVariable ("SHEPHERD_HEADLESS", {});
        ShepherdHelpers::headless() = commandLine.contains ("--headless")
                                      || (variable.isNotEmpty() ? variable != "0" : SHEPHERD_HEADLESS_DEFAULT);
        if (ShepherdHelpers::headless())
        {
            juce::Logger::writeToLog ("Shepherd: headless (the Push is the UI)");
            headlessComponent = std::make_unique<MainComponent>();
            headlessComponent->setSize (1180, 820);  // Laid out as in the window (never shown)
            std::signal (SIGINT, [] (int) { quitRequested = true; });
            std::signal (SIGTERM, [] (int) { quitRequested = true; });
            quitTimer.startTimer (200);
            return;
        }
       #endif
        mainWindow.reset (new MainWindow (getApplicationName()));
    }

    void shutdown() override
    {
        // Add your application's shutdown code here..

        quitTimer.stopTimer();
        mainWindow = nullptr; // (deletes our window)
        headlessComponent = nullptr;
    }

    //==============================================================================
    void systemRequestedQuit() override
    {
        // This is called when the app is being asked to quit: you can ignore this
        // request and let the app carry on running, or call quit() to allow the app to close.
        quit();
    }

    void anotherInstanceStarted (const juce::String& commandLine) override
    {
        // When another instance of the app is launched while this one is running,
        // this method is invoked, and the commandLine parameter tells you what
        // the other instance's command-line arguments were.
    }

    //==============================================================================
    /*
        This class implements the desktop window that contains an instance of
        our MainComponent class.
    */
    class MainWindow    : public juce::DocumentWindow
    {
    public:
        MainWindow (juce::String name)
            : DocumentWindow (name,
                              juce::Desktop::getInstance().getDefaultLookAndFeel()
                                                          .findColour (juce::ResizableWindow::backgroundColourId),
                              DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new MainComponent(), true);

           #if JUCE_IOS || JUCE_ANDROID
            // Landscape only (also set in the app's Info.plist)
            juce::Desktop::getInstance().setOrientationsEnabled (juce::Desktop::rotatedClockwise | juce::Desktop::rotatedAntiClockwise);
            setFullScreen (true);
            juce::Desktop::getInstance().setKioskModeComponent (this, false);  // Hides the status bar
           #else
            setResizable (true, true);
            centreWithSize (getWidth(), getHeight());
           #endif

            setVisible (true);
        }

        void closeButtonPressed() override
        {
            // This is called when the user tries to close this window. Here, we'll just
            // ask the app to quit when this happens, but you can change this to do
            // whatever you need.
            JUCEApplication::getInstance()->systemRequestedQuit();
        }

        /* Note: Be careful if you override any DocumentWindow methods - the base
           class uses a lot of them, so by overriding you might break its functionality.
           It's best to do all your work in your content component instead, but if
           you really have to override any DocumentWindow methods, make sure your
           subclass also calls the superclass's method.
        */

    private:
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
    };

private:
    std::unique_ptr<MainWindow> mainWindow;
    std::unique_ptr<MainComponent> headlessComponent;  // Headless: the UI, without a window
    struct QuitTimer : juce::Timer
    {
        void timerCallback() override { if (quitRequested) { stopTimer(); juce::JUCEApplication::getInstance()->systemRequestedQuit(); } }
    } quitTimer;
};

//==============================================================================
// This macro generates the main() routine that launches the app.
START_JUCE_APPLICATION (ShepherdApplication)
