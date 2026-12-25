#pragma once
// Session (NINE HANDS | DSP) : mise a jour de l'application autonome (pas utilisee dans Backline, qui a la sienne).
// Au demarrage : derniere Release de GitHub ; si elle est plus recente, la pastille de l'en-tete propose la mise a jour,
// qui telecharge l'archive, remplace l'application en place, puis la relance.
#include <juce_core/juce_core.h>
#include <atomic>
#include <functional>

namespace nhs::update
{
    using namespace juce;

    constexpr const char* kApi = "https://api.github.com/repos/Nine-Hands-Dsp/Session/releases/latest";

    inline String assetName()
    {
       #if JUCE_MAC
        return "Session-macOS.zip";
       #else
        return "Session-Windows.zip";
       #endif
    }

    inline File workDir()
    {
        return File::getSpecialLocation (File::userApplicationDataDirectory)
                   .getChildFile ("Nine Hands DSP").getChildFile ("Session").getChildFile ("AppUpdate");
    }

    inline std::unique_ptr<InputStream> open (const String& url, int timeoutMs, int* status)
    {
        return URL (url).createInputStream (URL::InputStreamOptions (URL::ParameterHandling::inAddress)
                                                .withExtraHeaders ("User-Agent: NineHandsDSP-Session\r\nAccept: application/vnd.github+json")
                                                .withConnectionTimeoutMs (timeoutMs)
                                                .withNumRedirectsToFollow (8)
                                                .withStatusCode (status));
    }

    struct Latest { String version, url; };

    // derniere version publiee (vide : pas de reseau, ou pas encore d'archive pour ce systeme)
    inline Latest latest()
    {
        int status = 0;
        auto s = open (kApi, 8000, &status);
        if (s == nullptr || status >= 400) return {};
        const auto v = JSON::parse (s->readEntireStreamAsString());
        Latest out;
        out.version = v["tag_name"].toString().trimCharactersAtStart ("vV");
        if (auto* assets = v["assets"].getArray())
            for (auto& a : *assets)
                if (a["name"].toString() == assetName()) out.url = a["browser_download_url"].toString();
        if (out.url.isEmpty()) return {};
        return out;
    }

    // telecharge et installe ; relaunch : application a relancer
    inline bool install (const String& url, std::function<void (float)> progress, const std::atomic<bool>& stop, String& err, File& relaunch)
    {
        const auto tmp = workDir();
        tmp.deleteRecursively(); tmp.createDirectory();
        const auto zip = tmp.getChildFile ("update.zip");
        {
            int status = 0;
            auto s = open (url, 30000, &status);
            if (s == nullptr || status >= 400) { err = "Update: download failed" + (status > 0 ? " (HTTP " + String (status) + ")" : String()) + "."; return false; }
            FileOutputStream out (zip);
            if (! out.openedOk()) { err = "Update: cannot write the temporary file."; return false; }
            const auto total = s->getTotalLength();
            HeapBlock<char> buf (65536);
            int64 got = 0;
            while (! s->isExhausted())
            {
                if (stop) return false;
                const int n = s->read (buf, 65536);
                if (n <= 0) break;
                out.write (buf, (size_t) n); got += n;
                if (total > 0) progress (0.9f * (float) got / (float) total);
            }
            out.flush();
            if (got == 0 || out.getStatus().failed()) { err = "Update: empty download."; return false; }
        }
        const auto stage = tmp.getChildFile ("unzip");
        stage.createDirectory();
       #if JUCE_MAC
        auto run = [] (const StringArray& args) { ChildProcess cp; return cp.start (args) && cp.waitForProcessToFinish (180000) && cp.getExitCode() == 0; };
        if (! run ({ "/usr/bin/ditto", "-x", "-k", zip.getFullPathName(), stage.getFullPathName() })) { err = "Update: cannot unzip."; return false; }
        File fresh;
        for (auto& c : stage.findChildFiles (File::findDirectories, false, "*.app")) { fresh = c; break; }
        const auto app = File::getSpecialLocation (File::currentApplicationFile);
        if (! fresh.isDirectory() || ! app.hasFileExtension ("app")) { err = "Update: no application in the download."; return false; }
        const auto backup = tmp.getChildFile ("previous.app");
        if (! run ({ "/bin/mv", app.getFullPathName(), backup.getFullPathName() })) { err = "Update: cannot replace " + app.getFullPathName() + "."; return false; }
        if (! run ({ "/bin/mv", fresh.getFullPathName(), app.getFullPathName() }))
        {
            run ({ "/bin/mv", backup.getFullPathName(), app.getFullPathName() });
            err = "Update: cannot install the new version."; return false;
        }
        run ({ "/usr/bin/xattr", "-cr", app.getFullPathName() });
        relaunch = app;
       #elif JUCE_WINDOWS
        {
            ZipFile z (zip);
            if (z.getNumEntries() == 0 || z.uncompressTo (stage, true).failed()) { err = "Update: cannot unzip."; return false; }
        }
        File fresh;
        for (auto& c : stage.findChildFiles (File::findFiles, true, "*.exe")) { fresh = c; break; }
        const auto exe = File::getSpecialLocation (File::currentExecutableFile);
        if (! fresh.existsAsFile()) { err = "Update: no application in the download."; return false; }
        // un .exe en cours d'execution ne peut pas etre ecrase, mais il peut etre renomme
        const auto old = exe.getSiblingFile (exe.getFileName() + ".old");
        old.deleteFile();
        if (! exe.moveFileTo (old)) { err = "Update: cannot replace " + exe.getFullPathName() + "."; return false; }
        if (! fresh.copyFileTo (exe)) { old.moveFileTo (exe); err = "Update: cannot install the new version."; return false; }
        relaunch = exe;
       #else
        ignoreUnused (relaunch, stage);
        err = "Update: not available on this system."; return false;
       #endif
        progress (1.0f);
        return true;
    }

    inline bool relaunchApp (const File& target)
    {
       #if JUCE_MAC
        ChildProcess cp;
        return cp.start (StringArray { "/usr/bin/open", "-n", target.getFullPathName(), "--args", "--after-update" }) && cp.waitForProcessToFinish (20000);
       #else
        return target.startAsProcess ("--after-update");
       #endif
    }

    // au demarrage : restes de la mise a jour precedente
    inline void cleanAfterUpdate()
    {
       #if JUCE_WINDOWS
        const auto exe = File::getSpecialLocation (File::currentExecutableFile);
        exe.getSiblingFile (exe.getFileName() + ".old").deleteFile();
       #endif
        workDir().deleteRecursively();
    }
}
