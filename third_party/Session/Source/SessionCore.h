#pragma once
// Session (NINE HANDS | DSP) : export et import d'un projet REAPER complet.
// Export : le .rpp, ses fichiers audio / MIDI / video, les captures NAM d'Ampire, les IR d'Impulse
// (fichier d'origine s'il existe, sinon la copie enregistree dans le projet), les presets utilisateur des
// plugins NINE HANDS | DSP utilises et les presets de plugins enregistres par Octopus, dans une archive .nhsession.
// Import : le projet est recopie dans le dossier choisi, les captures et IR sont installees dans les dossiers
// choisis (sans doublon), les presets sont ajoutes, et la table de Session (relink.xml) indique a Ampire et
// Impulse (1.3.1 / 1.7.1 et suivants) ou retrouver chaque fichier.
// Format de l'archive : voir ArchiveWriter dans SessionCore.cpp (format 2, flux sans limite de taille ;
// le format 1 de Session 1.0, un zip, est toujours lu). Contenu :
//   session.xml                  sommaire
//   Project/<nom>.rpp            projet, chemins des medias relatifs (Media/...)
//   Project/Media/...            medias
//   NAM/...  IR/...              captures et IR
//   Presets/<Plugin>/...         presets (meme arborescence que le dossier de reglages NINE HANDS | DSP)
#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>
#include <atomic>
#include <functional>

namespace nhs
{
    using juce::File;
    using juce::String;
    using juce::StringArray;

    constexpr const char* kExtension = ".nhsession";

    struct PluginUse
    {
        String fxName;         // nom complet dans REAPER : « VST3: Ampire (NINE HANDS | DSP) »
        String name;           // Ampire
        String vendor;         // NINE HANDS | DSP
        String format;         // VST3, VST, CLAP...
        String version;        // version enregistree dans l'etat du plugin (si connue)
        String file;           // module dans REAPER : « Ampire.vst3 », « reaeq.dll »...
        int instances = 0;
        int installed = -1;    // a l'import : 1 present dans REAPER, 0 absent, -1 inconnu
        bool nineHands() const { return vendor.containsIgnoreCase ("NINE HANDS"); }
    };

    struct Summary
    {
        String project;                  // nom du projet (sans extension)
        String createdBy, createdOn, platform;
        std::vector<PluginUse> plugins;
        int media = 0, nam = 0, ir = 0, presets = 0, subprojects = 0;
        int missingMedia = 0;            // medias introuvables (export)
        int relocatedMedia = 0;          // medias retrouves ailleurs, par leur nom (export)
        juce::int64 bytes = 0;           // taille des fichiers a recopier
        StringArray warnings;            // fichiers introuvables, plugins d'autres marques...
        StringArray namNames, irNames, mediaNames;
    };

    // progression : 0..1 et texte de l'etape ; stop : annulation
    using Progress = std::function<void (float, const String&)>;

    //------------------------------------------------------------------ export
    // analyse sans rien ecrire (apercu avant l'export)
    bool analyseProject (const File& rpp, Summary& out, String& error);
    struct ExportOptions
    {
        bool includeMedia = true;        // false : seulement le projet, les captures, les IR et les presets
    };
    bool exportProject (const File& rpp, const File& package, const ExportOptions& options, Summary& out, Progress progress,
                        const std::atomic<bool>& stop, String& error);

    //------------------------------------------------------------------ import
    bool readPackage (const File& package, Summary& out, String& error);

    struct ImportOptions
    {
        File projectParent;              // le projet va dans projectParent/<nom du projet>/
        File namFolder, irFolder;        // dossiers d'installation des captures et des IR
        bool installPresets = true;
    };
    struct ImportResult
    {
        File projectFile;
        int namInstalled = 0, namReused = 0, irInstalled = 0, irReused = 0, presetsAdded = 0, media = 0;
        StringArray warnings;
    };
    bool importPackage (const File& package, const ImportOptions& options, ImportResult& out, Progress progress,
                        const std::atomic<bool>& stop, String& error);

    //------------------------------------------------------------------ dossiers
    File defaultNamFolder();             // dossier de la bibliotheque d'Ampire, sinon Documents/NAM captures
    File defaultIrFolder();              // dossier des IR d'Impulse, sinon Documents/Impulse IR
    File defaultProjectFolder();         // Documents/REAPER Media (comme REAPER), sinon Documents
    File relinkTable();                  // %APPDATA%/Nine Hands DSP/Session/relink.xml (lu par Ampire et Impulse)
    juce::Array<File> recentReaperProjects (int max = 8);
    String readableSize (juce::int64 bytes);

    // plugins connus de REAPER sur cet ordinateur (fichiers reaper-vstplugins*.ini, reaper-clap-*.ini, reaper-auplugins*.ini) :
    // renseigne PluginUse::installed (reste -1 si REAPER n'a pas encore scanne ses plugins)
    void checkInstalledPlugins (std::vector<PluginUse>& plugins);
    // version minimale qui retrouve les captures / IR installees par Session (Ampire 1.3.1, Impulse 1.7.1)
    String minimumVersionFor (const String& pluginName);

    // version installee d'un plugin VST3 (vide : introuvable) dans les dossiers VST3 habituels ou extraFolder
    String installedPluginVersion (const String& pluginName, const File& extraFolder = {});
    int compareVersions (const String& a, const String& b);
}
