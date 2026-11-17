#include <JuceHeader.h>

#include "AppSettings.h"
#include "MainComponent.h"
#include "PluginScanner.h"
#include "SelfTest.h"
#include "Theme.h"

//==============================================================================
class VSTRunnerApplication final : public juce::JUCEApplication
{
public:
    VSTRunnerApplication() = default;

    //==============================================================================
    const juce::String getApplicationName() override    { return "VST Runner"; }
    const juce::String getApplicationVersion() override { return "0.1.0"; }

    // The plugin scanner runs as a second process from this same executable.
    bool moreThanOneInstanceAllowed() override { return true; }

    //==============================================================================
    void initialise (const juce::String& commandLine) override
    {
        // When launched by the coordinator this process is a scanner worker only.
        if (scanServer.initialiseFromCommandLine (commandLine, PluginScanServer::processUID))
            return;

        if (commandLine.contains ("--selftest"))
        {
            const auto reportFile = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                        .getChildFile ("vst-runner-selftest.txt");
            reportFile.replaceWithText (runPluginSelfTest());

            quit();
            return;
        }

        Theme::initialise();

        settings = std::make_unique<AppSettings>();
        mainWindow = std::make_unique<MainWindow> (getApplicationName(), *settings);
    }

    void shutdown() override
    {
        mainWindow.reset();
        settings.reset();

        Theme::shutdown();
    }

    void systemRequestedQuit() override
    {
        quit();
    }

    void anotherInstanceStarted (const juce::String&) override {}

    //==============================================================================
    class MainWindow final : public juce::DocumentWindow
    {
    public:
        MainWindow (const juce::String& name, AppSettings& appSettings)
            : juce::DocumentWindow (name, Theme::background, juce::DocumentWindow::allButtons),
              settings (appSettings)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new MainComponent (settings), true);
            setResizable (true, false);
            setResizeLimits (1000, 660, 6000, 4000);

            const auto savedState = settings.getWindowState();

            if (savedState.isNotEmpty())
                restoreWindowStateFromString (savedState);

            if (! savedState.isNotEmpty())
                centreWithSize (1120, 740);

            setVisible (true);
        }

        ~MainWindow() override
        {
            settings.setWindowState (getWindowStateAsString());
            settings.save();
        }

        void closeButtonPressed() override
        {
            if (auto* app = juce::JUCEApplication::getInstance())
                app->systemRequestedQuit();
        }

    private:
        AppSettings& settings;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
    };

private:
    PluginScanServer scanServer;
    std::unique_ptr<AppSettings> settings;
    std::unique_ptr<MainWindow> mainWindow;
};

//==============================================================================
START_JUCE_APPLICATION (VSTRunnerApplication)
