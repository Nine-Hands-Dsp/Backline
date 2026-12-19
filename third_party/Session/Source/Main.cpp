#include "SessionView.h"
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
        return new nhs::SessionView (f, true, std::move (logo));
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
    bool moreThanOneInstanceAllowed() override { return false; }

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
        window = std::make_unique<MainWindow>();
        if (auto f = fileArgument (cmd); f.existsAsFile()) view()->openPath (f);
    }
    void shutdown() override { window = nullptr; snapshot = nullptr; }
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
    std::unique_ptr<MainWindow> window;
    std::unique_ptr<juce::Component> snapshot;
    nhs::SessionView* view() { return window != nullptr ? dynamic_cast<nhs::SessionView*> (window->getContentComponent()) : nullptr; }
};

START_JUCE_APPLICATION (SessionApp)
