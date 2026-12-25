#include "SessionView.h"
#include "AppUpdate.h"
#include <thread>
#include "BinaryData.h"

// Session (NINE HANDS | DSP) : application autonome Windows / macOS
namespace
{
    const char* resource (const juce::String& fileName, int& size)
    {
        for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
            if (fileName == BinaryData::originalFilenames[i])
                return BinaryData::getNamedResource (BinaryData::namedResourceList[i], size);
        size = 0;
        return nullptr;
    }

    nhs::SessionView* makeView()
    {
        nhs::Fonts f;
        int n = 0;
        if (auto* d = resource ("Poppins-Regular.ttf", n)) f.reg = juce::Typeface::createSystemTypefaceFor (d, (size_t) n);
        if (auto* d = resource ("Poppins-Medium.ttf", n)) f.med = juce::Typeface::createSystemTypefaceFor (d, (size_t) n);
        if (auto* d = resource ("Poppins-Bold.ttf", n)) f.bold = juce::Typeface::createSystemTypefaceFor (d, (size_t) n);
        std::unique_ptr<juce::Drawable> logo;
        if (auto* d = resource ("NineHands_LogoPP_v003_FullWhite.svg", n)) logo = juce::Drawable::createFromImageData (d, (size_t) n);
        auto* v = new nhs::SessionView (f, true, std::move (logo));
        v->appVersion = APP_VERSION;
        return v;
    }

    juce::File fileArgument (const juce::String& cmd)
    {
        for (auto& a : juce::StringArray::fromTokens (cmd, true))
        {
            const juce::File f (a.unquoted());
            if (juce::File::isAbsolutePath (a.unquoted()) && f.existsAsFile()) return f;
        }
        return {};
    }
}

class SessionApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "Session"; }
    const juce::String getApplicationVersion() override { return APP_VERSION; }
    // juste apres une mise a jour, l'ancienne version est encore en train de se fermer
    bool moreThanOneInstanceAllowed() override { return getCommandLineParameters().contains ("--after-update"); }

    void initialise (const juce::String& cmd) override
    {
       #if JUCE_LINUX
        // tests sous Linux : --snapshot image.png [--project x.rpp] [--package y.nhsession]
        if (cmd.contains ("--snapshot"))
        {
            auto args = juce::StringArray::fromTokens (cmd, true);
            const juce::File out (args[args.indexOf ("--snapshot") + 1].unquoted());
            auto* v = makeView();
            v->setSize (1180, 760);
            if (args.contains ("--project")) v->openPath (juce::File (args[args.indexOf ("--project") + 1].unquoted()));
            if (args.contains ("--package")) v->openPath (juce::File (args[args.indexOf ("--package") + 1].unquoted()));
            snapshot.reset (v);
            juce::Timer::callAfterDelay (800, [this, out]
            {
                juce::PNGImageFormat png; juce::FileOutputStream os (out); os.setPosition (0); os.truncate();
                png.writeImageToStream (snapshot->createComponentSnapshot (snapshot->getLocalBounds(), true, 2.0f), os);
                os.flush(); quit();
            });
            return;
        }
       #endif
        nhs::update::cleanAfterUpdate();
        window = std::make_unique<MainWindow>();
        if (auto f = fileArgument (cmd); f.existsAsFile()) view()->openPath (f);
        if (cmd.contains ("--after-update"))
        {
            view()->setUpdateChip ("Updated to v" + juce::String (APP_VERSION), false);
            juce::Timer::callAfterDelay (8000, [this] { if (view() != nullptr && view()->updateChipText().startsWith ("Updated")) view()->setUpdateChip ({}, false); });
        }
        checkForUpdate();
    }
    void shutdown() override
    {
        stopUpdate = true;
        if (updater.joinable()) updater.join();
        window = nullptr; snapshot = nullptr;
    }
    void systemRequestedQuit() override { quit(); }
    void anotherInstanceStarted (const juce::String& cmd) override
    {
        if (window == nullptr) return;
        window->toFront (true);
        if (auto f = fileArgument (cmd); f.existsAsFile()) view()->openPath (f);
    }

    struct MainWindow : public juce::DocumentWindow
    {
        MainWindow() : DocumentWindow ("Session", juce::Colour (0xff13171d), DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            auto* v = makeView();
            v->onClose = [] { juce::JUCEApplication::getInstance()->systemRequestedQuit(); };
            setContentOwned (v, true);
            setResizable (true, true);
            setResizeLimits (1080, 720, 10000, 10000);
            centreWithSize (1180, 780);
            setVisible (true);
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };

private:
    //------------------------------------------------------------------ mise a jour de l'application
    std::thread updater;
    std::atomic<bool> stopUpdate { false };
    nhs::update::Latest available;

    void checkForUpdate()
    {
        updater = std::thread ([this]
        {
            const auto l = nhs::update::latest();
            if (stopUpdate || l.version.isEmpty() || nhs::compareVersions (l.version, APP_VERSION) <= 0) return;
            juce::MessageManager::callAsync ([this, l]
            {
                if (view() == nullptr) return;
                available = l;
                view()->onUpdate = [this] { startUpdate(); };
                view()->setUpdateChip ("Update to v" + l.version, true);
            });
        });
    }

    void startUpdate()
    {
        if (available.url.isEmpty() || view() == nullptr) return;
        if (updater.joinable()) updater.join();
        view()->setUpdateChip ("Updating...", false);
        const auto url = available.url;
        updater = std::thread ([this, url]
        {
            juce::String err; juce::File target;
            const bool ok = nhs::update::install (url, [this] (float f)
            {
                juce::MessageManager::callAsync ([this, f] { if (view() != nullptr) view()->setUpdateChip ("Updating...  " + juce::String (juce::roundToInt (f * 100.0f)) + " %", false, f); });
            }, stopUpdate, err, target);
            juce::MessageManager::callAsync ([this, ok, err, target]
            {
                if (ok && nhs::update::relaunchApp (target)) { quit(); return; }
                if (view() == nullptr) return;
                view()->setUpdateChip ("Update failed - retry", true);
                if (err.isNotEmpty())
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Session", err);
            });
        });
    }

    std::unique_ptr<MainWindow> window;
    std::unique_ptr<juce::Component> snapshot;
    nhs::SessionView* view() { return window != nullptr ? dynamic_cast<nhs::SessionView*> (window->getContentComponent()) : nullptr; }
};

START_JUCE_APPLICATION (SessionApp)
