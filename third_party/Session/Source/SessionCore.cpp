#include "SessionCore.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_cryptography/juce_cryptography.h>
#include <algorithm>
#include <array>
#include <map>
#include <set>
#include <thread>
#include <cstring>

namespace nhs
{
    using namespace juce;

    //==============================================================================
    namespace
    {
        // dossiers de reglages possibles des plugins NINE HANDS | DSP (selon le plugin et le systeme)
        Array<File> brandDirs()
        {
            const auto uad = File::getSpecialLocation (File::userApplicationDataDirectory);
            Array<File> out;
            for (auto base : { uad, uad.getChildFile ("Application Support") })
                for (auto brand : { "Nine Hands DSP", "NINE HANDS DSP" })
                {
                    const auto d = base.getChildFile (brand);
                    bool dup = false;
                    for (auto& o : out) dup = dup || o.getFullPathName().equalsIgnoreCase (d.getFullPathName());
                    if (! dup) out.add (d);
                }
            return out;
        }

        File pluginDir (const String& plugin, bool mustExist = true)
        {
            for (auto& b : brandDirs())
                if (b.getChildFile (plugin).isDirectory()) return b.getChildFile (plugin);
            return mustExist ? File() : File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("Nine Hands DSP").getChildFile (plugin);
        }

        String md5 (const File& f) { return MD5 (f).toHexString(); }

        String uniqueName (const String& wanted, std::set<String>& used)
        {
            auto name = File::createLegalFileName (wanted.isNotEmpty() ? wanted : String ("file"));
            const auto base = File::createFileWithoutCheckingPath (name).getFileNameWithoutExtension();
            const auto ext = File::createFileWithoutCheckingPath (name).getFileExtension();
            for (int n = 2; used.count (name.toLowerCase()) > 0; ++n) name = base + " (" + String (n) + ")" + ext;
            used.insert (name.toLowerCase());
            return name;
        }

        File uniqueFile (const File& wanted)
        {
            if (! wanted.exists()) return wanted;
            for (int n = 2;; ++n)
            {
                auto f = wanted.getSiblingFile (wanted.getFileNameWithoutExtension() + " (" + String (n) + ")" + wanted.getFileExtension());
                if (! f.exists()) return f;
            }
        }

        //------------------------------------------------------------------ jetons d'une ligne RPP
        // REAPER entoure un texte de "..." , '...' ou `...` quand il contient des espaces
        struct Token { String text; int end = 0; };
        Token readToken (const String& s, int pos)
        {
            while (pos < s.length() && CharacterFunctions::isWhitespace (s[pos])) ++pos;
            if (pos >= s.length()) return { {}, pos };
            const auto q = s[pos];
            if (q == '"' || q == '\'' || q == '`')
            {
                const int close = s.indexOfChar (pos + 1, q);
                if (close < 0) return { s.substring (pos + 1), s.length() };
                return { s.substring (pos + 1, close), close + 1 };
            }
            int e = pos;
            while (e < s.length() && ! CharacterFunctions::isWhitespace (s[e])) ++e;
            return { s.substring (pos, e), e };
        }
        String quote (const String& s)
        {
            if (! s.containsChar ('"')) return "\"" + s + "\"";
            if (! s.containsChar ('\'')) return "'" + s + "'";
            return "`" + s + "`";
        }

        bool isBase64Line (const String& t)
        {
            if (t.isEmpty()) return false;
            for (auto c : t)
                if (! (CharacterFunctions::isLetterOrDigit (c) || c == '+' || c == '/' || c == '=')) return false;
            return true;
        }

        MemoryBlock decodeBase64Lines (const StringArray& lines)
        {
            MemoryOutputStream out;
            for (auto& l : lines) Base64::convertFromBase64 (out, l.trim());
            return out.getMemoryBlock();
        }

        PluginUse parseFxName (const String& fx)
        {
            PluginUse p; p.fxName = fx;
            auto rest = fx;
            if (rest.containsChar (':')) { p.format = rest.upToFirstOccurrenceOf (":", false, false).trim(); rest = rest.fromFirstOccurrenceOf (":", false, false).trim(); }
            if (rest.endsWithChar (')') && rest.containsChar ('('))
            {
                p.vendor = rest.fromLastOccurrenceOf ("(", false, false).dropLastCharacters (1).trim();
                rest = rest.upToLastOccurrenceOf ("(", false, false).trim();
            }
            p.name = rest;
            return p;
        }

        //------------------------------------------------------------------ captures / IR trouvees dans les etats
        struct Capture
        {
            bool ir = false;
            String name, path, data;     // data : copie enregistree (base64 JUCE)
            juce::int64 size = -1;
            double rate = 0; int channels = 0, samples = 0;
            String key() const { return String (ir ? "ir|" : "nam|") + path + "|" + name + "|" + String (size); }
        };

        struct Scanner
        {
            std::vector<Capture> captures;
            std::map<String, String> versions;      // nom du plugin -> version lue dans son etat
            String currentPlugin;

            void xml (const XmlElement& x)
            {
                const auto tag = x.getTagName();
                if (tag == "AMPIRE" || tag == "IMPULSE")
                {
                    auto& v = versions[tag == "AMPIRE" ? "Ampire" : "Impulse"];
                    if (v.isEmpty()) v = x.getStringAttribute ("version");
                    for (auto* s : x.getChildWithTagNameIterator ("SLOT"))
                    {
                        Capture c;
                        c.ir = tag == "IMPULSE";
                        c.name = s->getStringAttribute ("name");
                        c.path = s->getStringAttribute ("path");
                        c.size = s->getStringAttribute ("size", "-1").getLargeIntValue();
                        c.data = s->getStringAttribute ("data");
                        c.rate = s->getDoubleAttribute ("rate");
                        c.channels = s->getIntAttribute ("channels");
                        c.samples = s->getIntAttribute ("samples");
                        if (c.name.isEmpty()) c.name = File::createFileWithoutCheckingPath (c.path).getFileName();
                        if (c.name.isEmpty() && c.path.isEmpty()) continue;
                        bool dup = false;
                        for (auto& o : captures)
                            if (o.key() == c.key()) { dup = true; if (o.data.isEmpty()) o.data = c.data; }
                        if (! dup) captures.push_back (c);
                    }
                }
                for (auto* c : x.getChildIterator()) xml (*c);
            }

            void bytes (const void* d, size_t n, int depth)
            {
                if (depth > 6 || n < 8) return;
                const auto* b = static_cast<const uint8*> (d);
                for (size_t i = 0; i + 8 <= n; ++i)
                {
                    // etat JUCE (copyXmlToBinary) : « VC2! », taille, texte XML
                    if (b[i] == 'V' && b[i + 1] == 'C' && b[i + 2] == '2' && b[i + 3] == '!')
                    {
                        const auto len = (size_t) ByteOrder::littleEndianInt (b + i + 4);
                        if (len > 1 && i + 8 + len <= n)
                        {
                            const auto text = String::fromUTF8 (reinterpret_cast<const char*> (b + i + 8), (int) (len - 1));
                            if (auto x = XmlDocument::parse (text))
                            {
                                auto& v = versions[currentPlugin];
                                if (currentPlugin.isNotEmpty() && v.isEmpty() && x->getStringAttribute ("version").containsChar ('.'))
                                    v = x->getStringAttribute ("version");
                                xml (*x);
                            }
                            i += 7 + len;
                            continue;
                        }
                    }
                    // etat d'Octopus : « OCT1 » + ValueTree compresse (chaines d'effets avec l'etat de chaque plugin)
                    if (b[i] == 'O' && b[i + 1] == 'C' && b[i + 2] == 'T' && b[i + 3] == '1')
                    {
                        MemoryInputStream mi (b + i + 4, n - i - 4, false);
                        GZIPDecompressorInputStream gz (mi);
                        const auto vt = ValueTree::readFromStream (gz);
                        if (vt.isValid()) tree (vt, depth + 1);
                    }
                }
            }

            void tree (const ValueTree& t, int depth)
            {
                for (int i = 0; i < t.getNumProperties(); ++i)
                {
                    const auto& v = t.getProperty (t.getPropertyName (i));
                    if (auto* mb = v.getBinaryData()) { bytes (mb->getData(), mb->getSize(), depth + 1); continue; }
                    if (! v.isString()) continue;
                    const auto s = v.toString();
                    if (s.contains ("<VST") || s.contains ("<CLAP")) text (s, depth + 1, nullptr);
                    else if (s.length() > 64 && isBase64Line (s.removeCharacters ("\r\n")))
                    {
                        const auto m = decodeBase64Lines (StringArray::fromLines (s));
                        bytes (m.getData(), m.getSize(), depth + 1);
                    }
                }
                for (int i = 0; i < t.getNumChildren(); ++i) tree (t.getChild (i), depth);
            }

            // texte au format RPP (projet ou chaine d'effets) : blocs <VST ...> et leur etat en base64
            void text (const String& s, int depth, std::vector<PluginUse>* plugins)
            {
                StringArray lines; lines.addLines (s);
                for (int i = 0; i < lines.size(); ++i)
                {
                    const auto t = lines[i].trim();
                    const bool vst = t.startsWith ("<VST "), clap = t.startsWith ("<CLAP "), au = t.startsWith ("<AU ");
                    if (! (vst || clap || au)) continue;
                    const auto fxTok = readToken (t, t.indexOfChar (' '));
                    const auto fx = fxTok.text;
                    auto use = parseFxName (fx);
                    use.file = readToken (t, fxTok.end).text;
                    if (plugins != nullptr)
                    {
                        bool found = false;
                        for (auto& p : *plugins) if (p.fxName == fx) { ++p.instances; found = true; }
                        if (! found) { use.instances = 1; plugins->push_back (use); }
                    }
                    StringArray b64;
                    int j = i + 1;
                    for (; j < lines.size(); ++j)
                    {
                        const auto l = lines[j].trim();
                        if (l == ">") break;
                        if (isBase64Line (l)) b64.add (l);
                    }
                    const auto saved = currentPlugin;
                    currentPlugin = use.name;
                    const auto m = decodeBase64Lines (b64);
                    bytes (m.getData(), m.getSize(), depth + 1);
                    currentPlugin = saved;
                    i = j;
                }
            }
        };

        //------------------------------------------------------------------ medias du projet (lignes FILE des blocs <SOURCE)
        struct MediaRef { int line; String original; File file; String zipName; };

        File resolveMedia (const String& path, const File& projectDir)
        {
            if (path.isEmpty()) return {};
            if (File::isAbsolutePath (path)) return File (path);
           #if ! JUCE_WINDOWS
            if (path.containsChar ('\\') && path.length() > 2 && path[1] == ':') return {};    // chemin Windows ouvert sur Mac
           #endif
            return projectDir.getChildFile (path.replaceCharacter (File::getSeparatorChar() == '/' ? '\\' : '/', File::getSeparatorChar()));
        }

        // fichiers du dossier du projet par nom (pour retrouver un media deplace), construit a la premiere absence
        struct NameIndex
        {
            File root; bool built = false;
            std::multimap<String, File> byName;
            File find (const String& fileName)
            {
                if (! built)
                {
                    built = true;
                    int seen = 0;
                    if (root.isDirectory())
                        for (const auto& e : RangedDirectoryIterator (root, true, "*", File::findFiles))
                        {
                            if (++seen > 40000) break;
                            const auto f = e.getFile();
                            if (f.hasFileExtension ("reapeaks;rpp-bak;rpp-undo")) continue;
                            byName.emplace (f.getFileName().toLowerCase(), f);
                        }
                }
                const auto key = fileName.toLowerCase();
                if (byName.count (key) != 1) return {};       // absent, ou plusieurs fichiers du meme nom : on ne devine pas
                return byName.find (key)->second;
            }
        };

        String fileNameOf (const String& path)
        {
            return path.fromLastOccurrenceOf ("/", false, false).fromLastOccurrenceOf ("\\", false, false);
        }

        std::vector<MediaRef> findMedia (const StringArray& lines, const File& projectDir, StringArray& warnings, int* missing = nullptr, int* relocated = nullptr)
        {
            std::vector<MediaRef> out;
            NameIndex index;
            index.root = projectDir;
            int depth = 0;
            std::vector<int> sourceAt;
            for (int i = 0; i < lines.size(); ++i)
            {
                const auto t = lines[i].trim();
                if (t.startsWithChar ('<'))
                {
                    ++depth;
                    if (t.startsWith ("<SOURCE")) sourceAt.push_back (depth);
                    continue;
                }
                if (t == ">")
                {
                    if (! sourceAt.empty() && sourceAt.back() == depth) sourceAt.pop_back();
                    depth = jmax (0, depth - 1);
                    continue;
                }
                if (sourceAt.empty() || ! t.startsWith ("FILE ")) continue;
                const auto tok = readToken (t, 4);
                const auto f = resolveMedia (tok.text, projectDir);
                if (f.existsAsFile()) { out.push_back ({ i, tok.text, f, {} }); continue; }
                if (tok.text.isEmpty()) continue;
                // deplace dans le dossier du projet ? on le retrouve par son nom
                if (const auto moved = index.find (fileNameOf (tok.text)); moved.existsAsFile())
                {
                    out.push_back ({ i, tok.text, moved, {} });
                    if (relocated != nullptr) ++*relocated;
                    warnings.addIfNotAlreadyThere ("Media found in another folder of the project: " + moved.getFileName());
                    continue;
                }
                if (missing != nullptr) ++*missing;
                warnings.addIfNotAlreadyThere ("Media not found: " + tok.text);
            }
            return out;
        }

        //------------------------------------------------------------------ presets
        struct PresetFile { File file; String rel; };       // rel : <Plugin>/Presets/... (ou Octopus/Plugin presets/...)

        void findPresets (const std::vector<PluginUse>& plugins, std::vector<PresetFile>& out)
        {
            std::set<String> done;
            for (auto& p : plugins)
            {
                if (! p.nineHands() || done.count (p.name) > 0) continue;
                done.insert (p.name);
                const auto dir = pluginDir (p.name);
                const auto pre = dir.getChildFile ("Presets");
                if (! pre.isDirectory()) continue;
                for (const auto& e : RangedDirectoryIterator (pre, true, "*", File::findFiles))
                {
                    const auto f = e.getFile();
                    if (f.getFileName().startsWithChar ('.')) continue;
                    out.push_back ({ f, p.name + "/Presets/" + f.getRelativePathFrom (pre).replaceCharacter ('\\', '/') });
                }
            }
            // presets de plugins enregistres par Octopus : un fichier par plugin, pour les plugins du projet
            const auto oct = pluginDir ("Octopus").getChildFile ("Plugin presets");
            if (oct.isDirectory())
                for (const auto& f : oct.findChildFiles (File::findFiles, false, "*.xml"))
                    if (auto x = XmlDocument::parse (f))
                    {
                        const auto who = x->getStringAttribute ("plugin");
                        bool used = false;
                        for (auto& p : plugins) used = used || who == p.fxName || (p.name.isNotEmpty() && who.containsIgnoreCase (p.name));
                        if (used) out.push_back ({ f, "Octopus/Plugin presets/" + f.getFileName() });
                    }
        }

        bool writeWavFloat (const File& dest, const AudioBuffer<float>& buf, double rate)
        {
            dest.deleteFile();
            std::unique_ptr<OutputStream> os (dest.createOutputStream());
            if (os == nullptr) return false;
            WavAudioFormat wav;
            const auto opts = AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (buf.getNumChannels())
                                  .withBitsPerSample (32).withSampleFormat (AudioFormatWriterOptions::SampleFormat::floatingPoint);
            auto w = wav.createWriterFor (os, opts);
            if (w == nullptr) return false;
            return w->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples());
        }

        // fichier de la capture : l'original s'il existe, sinon la copie du projet ecrite dans tmp
        File materialise (const Capture& c, const File& tmp, String& why)
        {
            if (c.path.isNotEmpty() && File::isAbsolutePath (c.path) && File (c.path).existsAsFile()) return File (c.path);
            if (c.data.isEmpty()) { why = "not found and not saved in the project"; return {}; }
            MemoryBlock gzData;
            if (! gzData.fromBase64Encoding (c.data)) { why = "unreadable copy"; return {}; }
            MemoryInputStream mi (gzData, false);
            GZIPDecompressorInputStream gz (mi);
            MemoryOutputStream raw;
            raw.writeFromInputStream (gz, -1);
            if (raw.getDataSize() == 0) { why = "empty copy"; return {}; }
            tmp.createDirectory();
            if (! c.ir)
            {
                auto f = uniqueFile (tmp.getChildFile (File::createLegalFileName (c.name.isNotEmpty() ? c.name : String ("capture.nam"))));
                if (! f.hasFileExtension ("nam")) f = f.withFileExtension ("nam");
                return f.replaceWithData (raw.getData(), raw.getDataSize()) ? f : File();
            }
            // Impulse garde les echantillons (float) : on refait un .wav 32 bits flottants
            const int ch = c.channels, ns = c.samples;
            if (ch <= 0 || ch > 2 || ns <= 0 || c.rate <= 0 || raw.getDataSize() < sizeof (float) * (size_t) ch * (size_t) ns) { why = "unreadable copy"; return {}; }
            AudioBuffer<float> buf (ch, ns);
            const auto* src = static_cast<const float*> (raw.getData());
            for (int k = 0; k < ch; ++k) FloatVectorOperations::copy (buf.getWritePointer (k), src + (size_t) k * (size_t) ns, ns);
            const auto base = File::createFileWithoutCheckingPath (c.name.isNotEmpty() ? c.name : String ("IR.wav")).getFileNameWithoutExtension();
            const auto f = uniqueFile (tmp.getChildFile (File::createLegalFileName (base) + ".wav"));
            return writeWavFloat (f, buf, c.rate) ? f : File();
        }

        // sous-projet (media .rpp) : son texte, ses medias et son rendu (.rpp-PROX)
        struct SubProject
        {
            File rpp, proxy;
            StringArray lines;
            std::vector<MediaRef> media;
        };

        struct Plan
        {
            File rpp;
            StringArray lines;
            std::vector<PluginUse> plugins;
            std::vector<Capture> captures;
            std::vector<MediaRef> media;
            std::map<String, SubProject> subs;       // chemin complet du .rpp -> sous-projet
            std::vector<PresetFile> presets;
            StringArray warnings;
            int missingMedia = 0, relocatedMedia = 0;
        };

        bool isAbsolutePathText (const String& p)
        {
            return p.startsWithChar ('/') || p.startsWithChar ('\\') || (p.length() > 2 && p[1] == ':');
        }

        // chemins absolus propres a l'ordinateur d'origine : dossier d'enregistrement et fichier de rendu
        void neutralisePaths (StringArray& lines)
        {
            for (int i = 0; i < lines.size(); ++i)
            {
                const auto raw = lines[i];
                const auto t = raw.trimStart();
                const auto indent = raw.substring (0, raw.length() - t.length());
                if (t.startsWith ("RECORD_PATH "))
                {
                    const auto a = readToken (t, 11), b = readToken (t, a.end);
                    if (isAbsolutePathText (a.text) || isAbsolutePathText (b.text))
                        lines.set (i, indent + "RECORD_PATH " + quote (isAbsolutePathText (a.text) ? String ("Media") : a.text)
                                         + " " + quote (isAbsolutePathText (b.text) ? String() : b.text));
                }
                else if (t.startsWith ("RENDER_FILE "))
                {
                    if (isAbsolutePathText (readToken (t, 11).text)) lines.set (i, indent + "RENDER_FILE \"\"");
                }
            }
        }

        void mergePlugins (std::vector<PluginUse>& into, const std::vector<PluginUse>& from)
        {
            for (auto& p : from)
            {
                bool found = false;
                for (auto& q : into) if (q.fxName == p.fxName) { q.instances += p.instances; found = true; }
                if (! found) into.push_back (p);
            }
        }

        bool buildPlan (const File& rpp, Plan& plan, String& error)
        {
            if (! rpp.existsAsFile()) { error = "Project file not found."; return false; }
            const auto text = rpp.loadFileAsString();
            if (! text.trimStart().startsWith ("<REAPER_PROJECT")) { error = "This file is not a REAPER project (.rpp)."; return false; }
            plan.rpp = rpp;
            plan.lines.addLines (text);
            Scanner sc;
            sc.text (text, 0, &plan.plugins);
            plan.media = findMedia (plan.lines, rpp.getParentDirectory(), plan.warnings, &plan.missingMedia, &plan.relocatedMedia);
            // sous-projets : leurs medias, leurs plugins, leurs captures et leur rendu partent avec eux
            for (auto& m : plan.media)
            {
                if (! m.file.hasFileExtension ("rpp")) continue;
                const auto key = m.file.getFullPathName();
                if (plan.subs.count (key) > 0) continue;
                const auto subText = m.file.loadFileAsString();
                if (! subText.trimStart().startsWith ("<REAPER_PROJECT")) continue;
                SubProject sp;
                sp.rpp = m.file;
                sp.lines.addLines (subText);
                sp.media = findMedia (sp.lines, m.file.getParentDirectory(), plan.warnings, &plan.missingMedia, &plan.relocatedMedia);
                for (auto& sm : sp.media)
                    if (sm.file.hasFileExtension ("rpp"))
                        plan.warnings.addIfNotAlreadyThere ("Subproject inside a subproject (not packed): " + sm.file.getFileName());
                sp.media.erase (std::remove_if (sp.media.begin(), sp.media.end(), [] (const MediaRef& r) { return r.file.hasFileExtension ("rpp"); }), sp.media.end());
                const File proxy (m.file.getFullPathName() + "-PROX");
                if (proxy.existsAsFile()) sp.proxy = proxy;
                std::vector<PluginUse> subPlugins;
                sc.text (subText, 0, &subPlugins);
                mergePlugins (plan.plugins, subPlugins);
                plan.subs.emplace (key, std::move (sp));
            }
            for (auto& p : plan.plugins)
                if (auto it = sc.versions.find (p.name); it != sc.versions.end()) p.version = it->second;
            plan.captures = sc.captures;
            findPresets (plan.plugins, plan.presets);
            for (auto& p : plan.plugins)
                if (p.name.containsIgnoreCase ("ReaSamplOmatic"))
                    plan.warnings.addIfNotAlreadyThere ("ReaSamplOmatic5000: its samples are not included.");
            for (auto& p : plan.plugins)
                if (! p.nineHands() && p.format.isNotEmpty() && ! p.vendor.equalsIgnoreCase ("Cockos"))
                    plan.warnings.addIfNotAlreadyThere ("Other brand: " + p.name + (p.vendor.isNotEmpty() ? " (" + p.vendor + ")" : String())
                                                        + ": files it loads are not included.");
            return true;
        }

        void fillSummary (const Plan& plan, Summary& s)
        {
            s.project = plan.rpp.getFileNameWithoutExtension();
            s.plugins = plan.plugins;
            s.media = (int) plan.media.size();
            s.presets = (int) plan.presets.size();
            s.nam = s.ir = 0; s.bytes = 0;
            s.namNames.clear(); s.irNames.clear(); s.mediaNames.clear();
            for (auto& c : plan.captures)
            {
                const bool avail = (File::isAbsolutePath (c.path) && File (c.path).existsAsFile()) || c.data.isNotEmpty();
                if (! avail) { s.warnings.addIfNotAlreadyThere (String (c.ir ? "IR" : "NAM capture") + " not found: " + c.name); continue; }
                (c.ir ? s.ir : s.nam)++;
                (c.ir ? s.irNames : s.namNames).addIfNotAlreadyThere (c.name);
                if (File::isAbsolutePath (c.path) && File (c.path).existsAsFile()) s.bytes += File (c.path).getSize();
                else s.bytes += (juce::int64) c.data.length() * 3 / 4;     // copie du projet (approximation)
            }
            std::set<String> counted;
            auto addMedia = [&] (const File& f)
            {
                if (! counted.insert (f.getFullPathName()).second) return;
                s.bytes += f.getSize(); s.mediaNames.add (f.getFileName()); ++s.media;
            };
            s.media = 0;
            for (auto& m : plan.media) addMedia (m.file);
            for (auto& [key, sp] : plan.subs)
            {
                for (auto& m : sp.media) addMedia (m.file);
                if (sp.proxy.existsAsFile()) s.bytes += sp.proxy.getSize();
            }
            s.subprojects = (int) plan.subs.size();
            s.missingMedia = plan.missingMedia;
            s.relocatedMedia = plan.relocatedMedia;
            for (auto& p : plan.presets) s.bytes += p.file.getSize();
            for (auto& w : plan.warnings) s.warnings.addIfNotAlreadyThere (w);
        }

        File tempDir()
        {
            auto d = File::getSpecialLocation (File::tempDirectory).getChildFile ("NineHandsSession_" + String::toHexString (Random::getSystemRandom().nextInt64()));
            d.createDirectory();
            return d;
        }

        //------------------------------------------------------------------ table de Session lue par Ampire et Impulse
        void addRelink (XmlElement& table, const String& orig, const String& name, const File& installed)
        {
            XmlElement* e = nullptr;
            for (auto* f : table.getChildWithTagNameIterator ("F"))
                if ((orig.isNotEmpty() && f->getStringAttribute ("orig") == orig)
                    || (orig.isEmpty() && f->getStringAttribute ("orig").isEmpty() && f->getStringAttribute ("name").equalsIgnoreCase (name)))
                    e = f;
            if (e == nullptr) e = table.createNewChildElement ("F");
            e->setAttribute ("orig", orig);
            e->setAttribute ("name", name);
            e->setAttribute ("size", String (installed.getSize()));
            e->setAttribute ("path", installed.getFullPathName());
        }

        // fichier identique deja present dans le dossier (meme taille, meme contenu, quel que soit son nom)
        File findSame (const File& folder, const File& candidate, const String& candidateMd5)
        {
            if (! folder.isDirectory()) return {};
            int seen = 0;
            for (const auto& e : RangedDirectoryIterator (folder, true, "*", File::findFiles))
            {
                if (++seen > 50000) break;
                const auto f = e.getFile();
                if (f.getSize() == candidate.getSize() && f.getFileExtension().equalsIgnoreCase (candidate.getFileExtension()) && md5 (f) == candidateMd5)
                    return f;
            }
            return {};
        }

        //------------------------------------------------------------------ archive .nhsession
        // Format 2 (Session 1.1) : flux continu, sans limite de taille (pas de zip : le zip de JUCE garde chaque fichier
        // en memoire et s'arrete a 4 Go).
        //   "NHSESS02" | donnees des fichiers les unes apres les autres | index | position de l'index (int64) | "NHSEND02"
        //   index : nombre (int32), puis pour chaque fichier : nom (int32 + UTF-8), position, taille stockee,
        //           taille d'origine (int64), compresse (uint8 : 1 = zlib)
        // Format 1 (Session 1.0) : zip, toujours lu.
        // CRC-32 (zlib) de chaque fichier, note dans session.xml et verifie a l'import
        uint32 crcUpdate (uint32 crc, const void* data, size_t n)
        {
            static const auto table = []
            {
                std::array<uint32, 256> t {};
                for (uint32 i = 0; i < 256; ++i)
                {
                    uint32 c = i;
                    for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
                    t[i] = c;
                }
                return t;
            }();
            crc = ~crc;
            const auto* b = static_cast<const uint8*> (data);
            for (size_t i = 0; i < n; ++i) crc = table[(crc ^ b[i]) & 0xffu] ^ (crc >> 8);
            return ~crc;
        }
        String crcText (uint32 c) { return String::toHexString ((int64) c).paddedLeft ('0', 8); }

        constexpr const char* kMagic = "NHSESS02";
        constexpr const char* kEndMagic = "NHSEND02";

        bool copyStream (InputStream& in, OutputStream& out, const std::atomic<bool>& stop, const std::function<void (juce::int64)>& onBytes, uint32* crc = nullptr)
        {
            HeapBlock<char> buf (1 << 20);
            for (;;)
            {
                if (stop) return false;
                const int n = in.read (buf, 1 << 20);
                if (n < 0) return false;
                if (n == 0) return true;
                if (! out.write (buf, (size_t) n)) return false;
                if (crc != nullptr) *crc = crcUpdate (*crc, buf, (size_t) n);
                if (onBytes) onBytes (n);
            }
        }

        bool compressible (const String& name)
        {
            return File::createFileWithoutCheckingPath (name).hasFileExtension ("nam;rpp;xml;json;mid;midi;txt;ampire;impulse;wav;aif;aiff")
                   && ! name.startsWith ("Project/Media/");      // l'audio des medias se compresse mal : stocke tel quel
        }

        class ArchiveWriter
        {
        public:
            explicit ArchiveWriter (FileOutputStream& o) : out (o) { out.write (kMagic, 8); }

            bool addStream (InputStream& in, const String& name, bool compress, const std::atomic<bool>& stop, const std::function<void (juce::int64)>& onBytes)
            {
                Entry e; e.name = name; e.offset = out.getPosition(); e.compressed = compress;
                juce::int64 orig = 0;
                auto count = [&] (juce::int64 n) { orig += n; if (onBytes) onBytes (n); };
                if (compress)
                {
                    GZIPCompressorOutputStream gz (out, 6);
                    if (! copyStream (in, gz, stop, count, &e.crc)) return false;
                    gz.flush();
                }
                else if (! copyStream (in, out, stop, count, &e.crc)) return false;
                e.stored = out.getPosition() - e.offset;
                e.original = orig;
                entries.push_back (e);
                return ! out.getStatus().failed();
            }
            bool addFile (const File& f, const String& name, const std::atomic<bool>& stop, const std::function<void (juce::int64)>& onBytes)
            {
                FileInputStream in (f);
                return in.openedOk() && addStream (in, name, compressible (name), stop, onBytes);
            }
            bool addText (const String& text, const String& name)
            {
                MemoryInputStream in (text.toRawUTF8(), text.getNumBytesAsUTF8(), false);
                std::atomic<bool> no { false };
                return addStream (in, name, true, no, {});
            }
            bool finish()
            {
                const auto indexAt = out.getPosition();
                out.writeInt ((int) entries.size());
                for (auto& e : entries)
                {
                    const auto u = e.name.toUTF8();
                    out.writeInt ((int) u.sizeInBytes() - 1); out.write (u.getAddress(), u.sizeInBytes() - 1);
                    out.writeInt64 (e.offset); out.writeInt64 (e.stored); out.writeInt64 (e.original);
                    out.writeByte (e.compressed ? 1 : 0);
                }
                out.writeInt64 (indexAt);
                out.write (kEndMagic, 8);
                out.flush();
                return ! out.getStatus().failed();
            }
            bool has (const String& name) const { for (auto& e : entries) if (e.name == name) return true; return false; }
            String crcOf (const String& name) const { for (auto& e : entries) if (e.name == name) return crcText (e.crc); return {}; }

        private:
            struct Entry { String name; juce::int64 offset = 0, stored = 0, original = 0; bool compressed = false; uint32 crc = 0; };
            FileOutputStream& out;
            std::vector<Entry> entries;
        };

        class ArchiveReader
        {
        public:
            bool open (const File& f, String& error)
            {
                file = f;
                FileInputStream in (f);
                if (! in.openedOk()) { error = "Cannot open " + f.getFileName(); return false; }
                char head[8] = {};
                in.read (head, 8);
                if (head[0] == 'P' && head[1] == 'K')           // Session 1.0
                {
                    zip = std::make_unique<ZipFile> (f);
                    for (int i = 0; i < zip->getNumEntries(); ++i)
                        if (auto* z = zip->getEntry (i)) entries.push_back ({ z->filename, 0, 0, z->uncompressedSize, false });
                    return true;
                }
                if (std::memcmp (head, kMagic, 8) != 0) { error = "This file is not a Session file (.nhsession)."; return false; }
                const auto total = in.getTotalLength();
                char tail[8] = {};
                if (total < 32 || ! in.setPosition (total - 8) || in.read (tail, 8) != 8 || std::memcmp (tail, kEndMagic, 8) != 0)
                { error = "Incomplete Session file (the copy or the download may have been interrupted)."; return false; }
                in.setPosition (total - 16);
                const auto indexAt = in.readInt64();
                if (indexAt < 8 || indexAt >= total - 16 || ! in.setPosition (indexAt)) { error = "Damaged Session file."; return false; }
                const int n = in.readInt();
                if (n < 0 || n > 1000000) { error = "Damaged Session file."; return false; }
                for (int i = 0; i < n; ++i)
                {
                    const int len = in.readInt();
                    if (len < 0 || len > 4096) { error = "Damaged Session file."; return false; }
                    MemoryBlock nm ((size_t) len);
                    in.read (nm.getData(), len);
                    Entry e;
                    e.name = String::fromUTF8 (static_cast<const char*> (nm.getData()), len);
                    e.offset = in.readInt64(); e.stored = in.readInt64(); e.original = in.readInt64();
                    e.compressed = in.readByte() != 0;
                    if (e.offset < 8 || e.stored < 0 || e.offset + e.stored > indexAt) { error = "Damaged Session file."; return false; }
                    entries.push_back (e);
                }
                return true;
            }
            int indexOf (const String& name) const
            {
                for (int i = 0; i < (int) entries.size(); ++i) if (entries[(size_t) i].name == name) return i;
                return -1;
            }
            int size() const { return (int) entries.size(); }
            const String& name (int i) const { return entries[(size_t) i].name; }
            juce::int64 originalSize (int i) const { return entries[(size_t) i].original; }
            std::unique_ptr<InputStream> openEntry (int i) const
            {
                if (! isPositiveAndBelow (i, size())) return {};
                if (zip != nullptr) return std::unique_ptr<InputStream> (zip->createStreamForEntry (i));
                const auto& e = entries[(size_t) i];
                auto* fin = new FileInputStream (file);
                if (! fin->openedOk()) { delete fin; return {}; }
                auto* sub = new SubregionStream (fin, e.offset, e.stored, true);
                if (! e.compressed) return std::unique_ptr<InputStream> (sub);
                return std::make_unique<GZIPDecompressorInputStream> (sub, true);
            }
            String readText (const String& n) const
            {
                if (auto in = openEntry (indexOf (n))) return in->readEntireStreamAsString();
                return {};
            }

        private:
            struct Entry { String name; juce::int64 offset = 0, stored = 0, original = 0; bool compressed = false; };
            File file;
            std::vector<Entry> entries;
            std::unique_ptr<ZipFile> zip;
        };

        // expectedCrc : vide = pas de verification (fichiers de Session 1.0 / 1.1) ; damaged : contenu different de l'original
        bool extractEntry (const ArchiveReader& ar, int index, const File& dest, const std::atomic<bool>& stop, const std::function<void (juce::int64)>& onBytes = {},
                           const String& expectedCrc = {}, bool* damaged = nullptr)
        {
            auto in = ar.openEntry (index);
            if (in == nullptr) return false;
            dest.getParentDirectory().createDirectory();
            dest.deleteFile();
            bool ok;
            {
                FileOutputStream out (dest);
                if (! out.openedOk()) return false;
                uint32 crc = 0;
                ok = copyStream (*in, out, stop, onBytes, &crc);
                out.flush();
                ok = ok && ! out.getStatus().failed();
                if (ok && expectedCrc.isNotEmpty() && ! crcText (crc).equalsIgnoreCase (expectedCrc))
                {
                    ok = false;
                    if (damaged != nullptr) *damaged = true;
                }
            }
            if (! ok) dest.deleteFile();
            return ok;
        }

        // nom d'entree sur : relatif, sans « .. »
        bool safeRelative (const String& p)
        {
            if (p.isEmpty() || p.startsWithChar ('/') || p.startsWithChar ('\\') || p.containsChar (':')) return false;
            for (auto& part : StringArray::fromTokens (p, "/\\", ""))
                if (part == ".." || part == ".") return false;
            return true;
        }

        String diskSpaceError (const File& where, juce::int64 needed)
        {
            auto dir = where;
            while (dir != File() && ! dir.exists()) dir = dir.getParentDirectory();
            const auto freeBytes = dir.getBytesFreeOnVolume();
            if (freeBytes > 0 && freeBytes < needed + 50 * 1024 * 1024)
                return "Not enough disk space on " + dir.getFullPathName() + ": " + readableSize (needed) + " needed, " + readableSize (freeBytes) + " free.";
            return {};
        }

        // fusion des presets de plugins d'Octopus (un fichier XML par plugin)
        int mergeOctopusPresets (const File& incoming, const File& dest)
        {
            auto in = XmlDocument::parse (incoming);
            if (in == nullptr) return 0;
            if (! dest.existsAsFile()) { dest.getParentDirectory().createDirectory(); return incoming.copyFileTo (dest) ? in->getNumChildElements() : 0; }
            auto cur = XmlDocument::parse (dest);
            if (cur == nullptr) return 0;
            int added = 0;
            for (auto* p : in->getChildWithTagNameIterator ("Preset"))
            {
                const auto name = p->getStringAttribute ("name"), data = p->getAllSubText().trim();
                bool same = false, clash = false;
                for (auto* q : cur->getChildWithTagNameIterator ("Preset"))
                {
                    const auto qn = q->getStringAttribute ("name");
                    const bool sameData = q->getAllSubText().trim() == data;
                    if ((qn == name || qn == name + " (Session)") && sameData) same = true;
                    else if (qn == name) clash = true;
                }
                if (same) continue;
                auto* copy = new XmlElement (*p);
                if (clash) copy->setAttribute ("name", name + " (Session)");
                cur->addChildElement (copy);
                ++added;
            }
            if (added > 0) cur->writeTo (dest);
            return added;
        }
    }

    //==============================================================================
    bool analyseProject (const File& rpp, Summary& out, String& error)
    {
        Plan plan;
        if (! buildPlan (rpp, plan, error)) return false;
        out = {};
        fillSummary (plan, out);
        return true;
    }

    bool exportProject (const File& rpp, const File& package, const ExportOptions& opt, Summary& out, Progress progress,
                        const std::atomic<bool>& stop, String& error)
    {
        auto report = [&] (float f, const String& s) { if (progress) progress (jlimit (0.0f, 1.0f, f), s); };
        Plan plan;
        if (! buildPlan (rpp, plan, error)) return false;
        if (! opt.includeMedia) plan.media.clear();
        out = {};
        fillSummary (plan, out);
        if (! opt.includeMedia) out.warnings.insert (0, "Audio files not included: your friend needs them in the same place.");

        if (auto e = diskSpaceError (package.getParentDirectory(), out.bytes); e.isNotEmpty()) { error = e; return false; }

        const auto tmp = tempDir();
        struct Cleanup { File d; ~Cleanup() { d.deleteRecursively(); } } cleanup { tmp };

        auto manifest = std::make_unique<XmlElement> ("NineHandsSession");
        manifest->setAttribute ("version", 2);
        manifest->setAttribute ("project", plan.rpp.getFileNameWithoutExtension());
        manifest->setAttribute ("createdBy", SystemStats::getFullUserName().isNotEmpty() ? SystemStats::getFullUserName() : SystemStats::getLogonName());
        manifest->setAttribute ("createdOn", Time::getCurrentTime().toISO8601 (true));
        manifest->setAttribute ("platform", SystemStats::getOperatingSystemName());
        manifest->setAttribute ("media", opt.includeMedia ? 1 : 0);
        for (auto& p : plan.plugins)
        {
            auto* e = manifest->createNewChildElement ("Plugin");
            e->setAttribute ("fx", p.fxName); e->setAttribute ("name", p.name); e->setAttribute ("vendor", p.vendor);
            e->setAttribute ("format", p.format); e->setAttribute ("version", p.version); e->setAttribute ("instances", p.instances);
            e->setAttribute ("file", p.file);
        }
        manifest->setAttribute ("subprojects", (int) plan.subs.size());

        // captures et IR : fichiers a mettre dans l'archive
        report (0.0f, "Reading the project");
        struct Item { File file; String zip; };
        std::vector<Item> items;
        std::set<String> usedNam, usedIr, usedMedia;
        std::map<String, String> doneByHash;
        for (auto& c : plan.captures)
        {
            if (stop) { error = "Cancelled."; return false; }
            String why;
            const auto f = materialise (c, tmp.getChildFile (c.ir ? "IR" : "NAM"), why);
            if (! f.existsAsFile()) { out.warnings.addIfNotAlreadyThere (String (c.ir ? "IR" : "NAM capture") + " skipped (" + why + "): " + c.name); continue; }
            const auto h = md5 (f);
            String zn;
            if (auto it = doneByHash.find (h); it != doneByHash.end()) zn = it->second;
            else
            {
                zn = String (c.ir ? "IR/" : "NAM/") + uniqueName (f.getFileName(), c.ir ? usedIr : usedNam);
                items.push_back ({ f, zn });
                doneByHash[h] = zn;
            }
            auto* e = manifest->createNewChildElement ("File");
            e->setAttribute ("kind", c.ir ? "ir" : "nam");
            e->setAttribute ("zip", zn);
            e->setAttribute ("name", c.name);
            e->setAttribute ("orig", c.path);
            e->setAttribute ("size", String (f.getSize()));
            e->setAttribute ("md5", h);
        }

        // medias : copies dans Project/Media, chemins du projet reecrits
        std::map<String, String> mediaByFile;
        struct TextItem { String text, zip; };
        std::vector<TextItem> texts;                 // sous-projets reecrits
        auto addMediaItem = [&] (const File& f, const String& orig) -> String
        {
            const auto key = f.getFullPathName();
            if (auto it = mediaByFile.find (key); it != mediaByFile.end()) return it->second;
            const auto zn = uniqueName (f.getFileName(), usedMedia);
            mediaByFile.emplace (key, zn);
            auto* e = manifest->createNewChildElement ("File");
            e->setAttribute ("kind", "media"); e->setAttribute ("zip", "Project/Media/" + zn);
            e->setAttribute ("orig", orig); e->setAttribute ("size", String (f.getSize()));
            if (! f.hasFileExtension ("rpp")) items.push_back ({ f, "Project/Media/" + zn });
            return zn;
        };
        auto rewrite = [] (StringArray& ls, int line, const String& path)
        {
            // la ligne FILE garde son indentation et ce qui suit le chemin
            const auto raw = ls[line];
            const int indent = raw.length() - raw.trimStart().length();
            const auto t = raw.trim();
            const auto tok = readToken (t, 4);
            ls.set (line, raw.substring (0, indent) + "FILE " + quote (path) + t.substring (tok.end));
        };
        auto lines = plan.lines;
        for (auto& m : plan.media)
        {
            const bool isSub = plan.subs.count (m.file.getFullPathName()) > 0;
            const auto zn = addMediaItem (m.file, m.original);
            rewrite (lines, m.line, "Media/" + zn);
            if (! isSub || texts.end() != std::find_if (texts.begin(), texts.end(), [&] (const TextItem& t) { return t.zip == "Project/Media/" + zn; }))
                continue;
            // sous-projet : ses medias vont a cote de lui (dans Media), son rendu .rpp-PROX aussi
            auto& sp = plan.subs.at (m.file.getFullPathName());
            auto subLines = sp.lines;
            for (auto& sm : sp.media) rewrite (subLines, sm.line, addMediaItem (sm.file, sm.original));
            neutralisePaths (subLines);
            texts.push_back ({ subLines.joinIntoString ("\n") + "\n", "Project/Media/" + zn });
            if (sp.proxy.existsAsFile())
            {
                usedMedia.insert ((zn + "-PROX").toLowerCase());
                items.push_back ({ sp.proxy, "Project/Media/" + zn + "-PROX" });
            }
        }
        if (opt.includeMedia) neutralisePaths (lines);
        for (auto& p : plan.presets)
        {
            items.push_back ({ p.file, "Presets/" + p.rel });
            auto* e = manifest->createNewChildElement ("File");
            e->setAttribute ("kind", "preset"); e->setAttribute ("zip", "Presets/" + p.rel); e->setAttribute ("rel", p.rel);
        }
        const auto projectName = File::createLegalFileName (plan.rpp.getFileName());
        manifest->setAttribute ("rpp", "Project/" + projectName);
        for (auto& w : out.warnings) manifest->createNewChildElement ("Warning")->setAttribute ("text", w);

        // ecriture (fichier .part, remplace a la fin : jamais de fichier a moitie ecrit sous le vrai nom)
        juce::int64 total = 1, done = 0;
        for (auto& i : items) total += i.file.getSize();
        const auto part = package.getSiblingFile (package.getFileName() + ".part");
        part.deleteFile();
        bool ok = true;
        {
            FileOutputStream os (part);
            if (! os.openedOk()) { error = "Cannot write " + package.getFullPathName(); return false; }
            ArchiveWriter w (os);
            const auto rppZip = "Project/" + projectName;
            ok = w.addText (lines.joinIntoString ("\n") + "\n", rppZip);
            for (auto& t : texts) ok = ok && w.addText (t.text, t.zip);
            for (auto& i : items)
            {
                if (! ok) break;
                if (w.has (i.zip)) continue;
                const auto label = i.zip.fromLastOccurrenceOf ("/", false, false);
                ok = w.addFile (i.file, i.zip, stop, [&] (juce::int64 n) { done += n; report ((float) ((double) done / (double) total), "Packing " + label); });
            }
            // sommaire en dernier : il porte le controle (CRC-32) de chaque fichier
            if (ok)
            {
                manifest->setAttribute ("rppCrc", w.crcOf (rppZip));
                for (auto* f : manifest->getChildWithTagNameIterator ("File"))
                    if (const auto c = w.crcOf (f->getStringAttribute ("zip")); c.isNotEmpty()) f->setAttribute ("crc", c);
                for (auto& i : items)
                    if (i.zip.endsWith ("-PROX"))
                    {
                        auto* c = manifest->createNewChildElement ("Check");
                        c->setAttribute ("zip", i.zip);
                        c->setAttribute ("crc", w.crcOf (i.zip));
                    }
                ok = w.addText (manifest->toString(), "session.xml");
            }
            ok = ok && w.finish();
        }
        if (stop) { part.deleteFile(); error = "Cancelled."; return false; }
        if (! ok) { part.deleteFile(); error = "Writing failed (disk full or file in use?)."; return false; }
        package.deleteFile();
        if (! part.moveFileTo (package)) { part.deleteFile(); error = "Cannot write " + package.getFullPathName(); return false; }
        report (1.0f, "Done");
        return true;
    }

    //==============================================================================
    bool readPackage (const File& package, Summary& out, String& error)
    {
        out = {};
        ArchiveReader ar;
        if (! ar.open (package, error)) return false;
        auto x = XmlDocument::parse (ar.readText ("session.xml"));
        if (x == nullptr || ! x->hasTagName ("NineHandsSession")) { error = "This file is not a Session file (.nhsession)."; return false; }
        out.project = x->getStringAttribute ("project");
        out.createdBy = x->getStringAttribute ("createdBy");
        out.createdOn = x->getStringAttribute ("createdOn");
        out.platform = x->getStringAttribute ("platform");
        for (auto* p : x->getChildWithTagNameIterator ("Plugin"))
        {
            PluginUse u;
            u.fxName = p->getStringAttribute ("fx"); u.name = p->getStringAttribute ("name"); u.vendor = p->getStringAttribute ("vendor");
            u.format = p->getStringAttribute ("format"); u.version = p->getStringAttribute ("version"); u.instances = p->getIntAttribute ("instances");
            u.file = p->getStringAttribute ("file");
            out.plugins.push_back (u);
        }
        std::set<String> zipsNam, zipsIr;
        for (auto* f : x->getChildWithTagNameIterator ("File"))
        {
            const auto kind = f->getStringAttribute ("kind"), zn = f->getStringAttribute ("zip");
            if (kind == "media") { ++out.media; out.mediaNames.add (zn.fromLastOccurrenceOf ("/", false, false)); }
            else if (kind == "nam" && zipsNam.insert (zn).second) { ++out.nam; out.namNames.add (zn.fromFirstOccurrenceOf ("/", false, false)); }
            else if (kind == "ir" && zipsIr.insert (zn).second) { ++out.ir; out.irNames.add (zn.fromFirstOccurrenceOf ("/", false, false)); }
            else if (kind == "preset") ++out.presets;
        }
        for (int i = 0; i < ar.size(); ++i) out.bytes += ar.originalSize (i);
        out.subprojects = x->getIntAttribute ("subprojects");
        for (auto* w : x->getChildWithTagNameIterator ("Warning")) out.warnings.add (w->getStringAttribute ("text"));
        return true;
    }

    bool importPackage (const File& package, const ImportOptions& opt, ImportResult& out, Progress progress, const std::atomic<bool>& stop, String& error)
    {
        auto report = [&] (float f, const String& s) { if (progress) progress (jlimit (0.0f, 1.0f, f), s); };
        out = {};
        ArchiveReader ar;
        if (! ar.open (package, error)) return false;
        auto x = XmlDocument::parse (ar.readText ("session.xml"));
        if (x == nullptr || ! x->hasTagName ("NineHandsSession")) { error = "This file is not a Session file (.nhsession)."; return false; }

        juce::int64 total = 1, done = 0;
        for (int i = 0; i < ar.size(); ++i) total += ar.originalSize (i);
        if (auto e = diskSpaceError (opt.projectParent, total); e.isNotEmpty()) { error = e; return false; }

        // controles CRC-32 (Session 1.2 et suivants)
        std::map<String, String> crcs;
        if (x->hasAttribute ("rppCrc")) crcs[x->getStringAttribute ("rpp")] = x->getStringAttribute ("rppCrc");
        for (auto* f : x->getChildIterator())
            if ((f->hasTagName ("File") || f->hasTagName ("Check")) && f->hasAttribute ("crc"))
                crcs[f->getStringAttribute ("zip")] = f->getStringAttribute ("crc");
        auto crcFor = [&] (const String& zn) { auto it = crcs.find (zn); return it != crcs.end() ? it->second : String(); };
        auto failRead = [&] (bool damaged, const String& what, const File& dest)
        {
            error = stop ? String ("Cancelled.")
                  : damaged ? "Damaged file in the session: " + what + " (download it again)."
                            : "Cannot write " + dest.getFullPathName();
            return false;
        };
        auto onBytes = [&] (const String& label) { return [&, label] (juce::int64 n) { done += n; report ((float) ((double) done / (double) total), label); }; };

        // dossier du projet (supprime si l'import echoue)
        auto projName = File::createLegalFileName (x->getStringAttribute ("project", "Session"));
        if (projName.isEmpty()) projName = "Session";
        if (! opt.projectParent.createDirectory()) { error = "Cannot create " + opt.projectParent.getFullPathName(); return false; }
        const auto projDir = uniqueFile (opt.projectParent.getChildFile (projName));
        if (! projDir.createDirectory()) { error = "Cannot create " + projDir.getFullPathName(); return false; }
        bool success = false;
        struct Undo { File d; bool& ok; ~Undo() { if (! ok) d.deleteRecursively(); } } undo { projDir, success };

        for (int i = 0; i < ar.size(); ++i)
        {
            const auto& n = ar.name (i);
            if (! n.startsWith ("Project/") || n.endsWithChar ('/')) continue;
            const auto rel = n.fromFirstOccurrenceOf ("Project/", false, false);
            if (! safeRelative (rel)) continue;
            const auto dest = projDir.getChildFile (rel);
            bool damaged = false;
            if (! extractEntry (ar, i, dest, stop, onBytes ("Copying " + rel), crcFor (n), &damaged))
                return failRead (damaged, rel, dest);
            if (rel.endsWithIgnoreCase (".rpp") && ! rel.containsChar ('/')) out.projectFile = dest;
            else ++out.media;
        }
        if (! out.projectFile.existsAsFile()) { error = "The Session file does not contain a REAPER project."; return false; }

        // captures et IR
        auto table = XmlDocument::parse (relinkTable());
        if (table == nullptr || ! table->hasTagName ("Relink")) table = std::make_unique<XmlElement> ("Relink");
        const auto tmp = tempDir();
        struct Cleanup { File d; ~Cleanup() { d.deleteRecursively(); } } cleanup { tmp };
        std::map<String, File> installedByZip;
        for (auto* f : x->getChildWithTagNameIterator ("File"))
        {
            const auto kind = f->getStringAttribute ("kind");
            if (kind != "nam" && kind != "ir") continue;
            if (stop) { error = "Cancelled."; return false; }
            const bool ir = kind == "ir";
            const auto zn = f->getStringAttribute ("zip");
            if (! safeRelative (zn)) continue;
            File installed;
            if (auto it = installedByZip.find (zn); it != installedByZip.end()) installed = it->second;
            else
            {
                const int idx = ar.indexOf (zn);
                const auto folder = ir ? opt.irFolder : opt.namFolder;
                if (idx < 0) { out.warnings.add ("Missing in the Session file: " + zn); continue; }
                if (! folder.createDirectory()) { error = "Cannot create " + folder.getFullPathName(); return false; }
                const auto t = tmp.getChildFile (zn);
                bool damaged = false;
                if (! extractEntry (ar, idx, t, stop, onBytes ("Installing " + t.getFileName()), crcFor (zn), &damaged))
                    return failRead (damaged, zn, t);
                installed = findSame (folder, t, md5 (t));
                if (installed.existsAsFile()) (ir ? out.irReused : out.namReused)++;
                else
                {
                    auto dest = folder.getChildFile (t.getFileName());
                    if (dest.existsAsFile()) dest = uniqueFile (dest);
                    if (! t.copyFileTo (dest)) { error = "Cannot write " + dest.getFullPathName(); return false; }
                    installed = dest;
                    (ir ? out.irInstalled : out.namInstalled)++;
                }
                installedByZip[zn] = installed;
            }
            addRelink (*table, f->getStringAttribute ("orig"), f->getStringAttribute ("name"), installed);
        }
        relinkTable().getParentDirectory().createDirectory();
        if (! table->writeTo (relinkTable())) out.warnings.add ("Cannot write " + relinkTable().getFullPathName());

        // presets
        if (opt.installPresets)
        {
            for (auto* f : x->getChildWithTagNameIterator ("File"))
            {
                if (f->getStringAttribute ("kind") != "preset") continue;
                const auto rel = f->getStringAttribute ("rel");
                if (! safeRelative (rel) || ! rel.containsChar ('/')) continue;
                const int idx = ar.indexOf (f->getStringAttribute ("zip"));
                if (idx < 0) continue;
                const auto plugin = rel.upToFirstOccurrenceOf ("/", false, false);
                const auto dest = pluginDir (plugin, false).getChildFile (rel.fromFirstOccurrenceOf ("/", false, false));
                const auto t = tmp.getChildFile ("presets").getChildFile (rel);
                if (! extractEntry (ar, idx, t, stop, onBytes ("Adding presets"), crcFor (f->getStringAttribute ("zip")))) continue;
                if (rel.startsWith ("Octopus/Plugin presets/")) { out.presetsAdded += mergeOctopusPresets (t, dest); continue; }
                if (dest.existsAsFile())
                {
                    if (md5 (dest) == md5 (t)) continue;
                    const auto alt = dest.getSiblingFile (dest.getFileNameWithoutExtension() + " (Session)" + dest.getFileExtension());
                    if (alt.existsAsFile() && md5 (alt) == md5 (t)) continue;
                    if (t.copyFileTo (uniqueFile (alt))) ++out.presetsAdded;
                    continue;
                }
                dest.getParentDirectory().createDirectory();
                if (t.copyFileTo (dest)) ++out.presetsAdded;
            }
        }
        report (1.0f, "Done");
        success = true;
        return true;
    }

    //==============================================================================
    File relinkTable()
    {
        return File::getSpecialLocation (File::userApplicationDataDirectory)
                   .getChildFile ("Nine Hands DSP").getChildFile ("Session").getChildFile ("relink.xml");
    }

    File defaultNamFolder()
    {
        for (auto& b : brandDirs())
            if (auto x = XmlDocument::parse (b.getChildFile ("Ampire").getChildFile ("library.xml")))
            {
                const File r (x->getStringAttribute ("root"));
                if (File::isAbsolutePath (r.getFullPathName()) && r.isDirectory()) return r;
            }
        return File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("NAM captures");
    }

    File defaultIrFolder()
    {
        for (auto& b : brandDirs())
            if (auto x = XmlDocument::parse (b.getChildFile ("Impulse").getChildFile ("settings.xml")))
            {
                const File r (x->getStringAttribute ("irFolder"));
                if (File::isAbsolutePath (r.getFullPathName()) && r.isDirectory()) return r;
            }
        for (auto& b : brandDirs())
            if (auto x = XmlDocument::parse (b.getChildFile ("Impulse").getChildFile ("library.xml")))
            {
                const File r (x->getStringAttribute ("root"));
                if (File::isAbsolutePath (r.getFullPathName()) && r.isDirectory()) return r;
            }
        return File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Impulse IR");
    }

    File defaultProjectFolder()
    {
        const auto docs = File::getSpecialLocation (File::userDocumentsDirectory);
        const auto rm = docs.getChildFile ("REAPER Media");
        return rm.isDirectory() ? rm : docs;
    }

    juce::Array<File> recentReaperProjects (int max)
    {
        const auto uad = File::getSpecialLocation (File::userApplicationDataDirectory);
        juce::Array<File> out;
        for (auto ini : { uad.getChildFile ("REAPER/reaper.ini"), uad.getChildFile ("Application Support/REAPER/reaper.ini"),
                          File::getSpecialLocation (File::userHomeDirectory).getChildFile (".config/REAPER/reaper.ini") })
        {
            if (! ini.existsAsFile()) continue;
            StringArray lines; lines.addLines (ini.loadFileAsString());
            bool inRecent = false;
            std::map<int, File> byIndex;
            for (auto& l : lines)
            {
                const auto t = l.trim();
                if (t.startsWithChar ('[')) { inRecent = t.equalsIgnoreCase ("[Recent]"); continue; }
                if (! inRecent || ! t.startsWithIgnoreCase ("recent")) continue;
                const int n = t.substring (6).upToFirstOccurrenceOf ("=", false, false).getIntValue();
                const File f (t.fromFirstOccurrenceOf ("=", false, false).trim());
                if (n > 0 && File::isAbsolutePath (f.getFullPathName()) && f.existsAsFile()) byIndex[n] = f;
            }
            for (auto& entry : byIndex) if (out.size() < max) out.addIfNotAlreadyThere (entry.second);
            if (! out.isEmpty()) break;
        }
        return out;
    }

    String readableSize (juce::int64 b)
    {
        if (b < 1024) return String (b) + " B";
        if (b < 1024 * 1024) return String (roundToInt ((double) b / 1024.0)) + " KB";
        if (b < (juce::int64) 1024 * 1024 * 1024) return String ((double) b / (1024.0 * 1024.0), 1) + " MB";
        return String ((double) b / (1024.0 * 1024.0 * 1024.0), 2) + " GB";
    }

    int compareVersions (const String& a, const String& b)
    {
        auto clean = [] (String v)
        {
            v = v.trim().trimCharactersAtStart ("vV");
            String o;
            for (auto c : v) { if (CharacterFunctions::isDigit (c) || c == '.') o << String::charToString (c); else break; }
            return StringArray::fromTokens (o.trimCharactersAtEnd ("."), ".", "");
        };
        const auto A = clean (a), B = clean (b);
        for (int i = 0; i < jmax (A.size(), B.size()); ++i)
        {
            const int x = i < A.size() ? A[i].getIntValue() : 0, y = i < B.size() ? B[i].getIntValue() : 0;
            if (x != y) return x < y ? -1 : 1;
        }
        return 0;
    }

    String installedPluginVersion (const String& pluginName, const File& extraFolder)
    {
        auto norm = [] (const String& s) { String o; for (auto c : s.toLowerCase()) if (CharacterFunctions::isLetterOrDigit (c)) o << String::charToString (c); return o; };
        juce::Array<File> roots;
        if (extraFolder.isDirectory()) roots.add (extraFolder);
       #if JUCE_MAC
        roots.add (File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Library/Audio/Plug-Ins/VST3"));
        roots.add (File ("/Library/Audio/Plug-Ins/VST3"));
       #elif JUCE_WINDOWS
        roots.add (File (SystemStats::getEnvironmentVariable ("CommonProgramFiles", "C:\\Program Files\\Common Files")).getChildFile ("VST3"));
       #else
        roots.add (File::getSpecialLocation (File::userHomeDirectory).getChildFile (".vst3"));
       #endif
        const auto want = norm (pluginName);
        for (auto& r : roots)
        {
            if (! r.isDirectory()) continue;
            int seen = 0;
            for (const auto& e : RangedDirectoryIterator (r, true, "*.vst3", File::findFilesAndDirectories))
            {
                if (++seen > 5000) break;
                const auto b = e.getFile();
                if (! b.hasFileExtension ("vst3") || b.getParentDirectory().hasFileExtension ("vst3") || b.getFullPathName().contains (".vst3" + File::getSeparatorString() + "Contents")) continue;
                const auto mi = b.getChildFile ("Contents/Resources/moduleinfo.json");
                String name = b.getFileNameWithoutExtension(), version;
                if (mi.existsAsFile())
                {
                    const auto v = JSON::parse (mi);
                    if (auto* o = v.getDynamicObject())
                    {
                        if (o->hasProperty ("Name")) name = o->getProperty ("Name").toString();
                        version = o->getProperty ("Version").toString();
                    }
                }
                if (version.isEmpty())
                {
                    const auto pl = b.getChildFile ("Contents/Info.plist");
                    if (pl.existsAsFile())
                    {
                        const auto t = pl.loadFileAsString();
                        const int at = t.indexOf ("<key>CFBundleShortVersionString</key>");
                        if (at >= 0) version = t.substring (at).fromFirstOccurrenceOf ("<string>", false, false).upToFirstOccurrenceOf ("</string>", false, false).trim();
                    }
                }
                if (norm (name) == want || norm (b.getFileNameWithoutExtension()) == want) return version.isNotEmpty() ? version : String ("?");
            }
        }
        return {};
    }

    //==============================================================================
    String minimumVersionFor (const String& pluginName)
    {
        if (pluginName.equalsIgnoreCase ("Ampire")) return "1.3.1";
        if (pluginName.equalsIgnoreCase ("Impulse")) return "1.7.1";
        return {};
    }

    void checkInstalledPlugins (std::vector<PluginUse>& plugins)
    {
        auto norm = [] (const String& t) { String o; for (auto c : t.toLowerCase()) if (CharacterFunctions::isLetterOrDigit (c)) o << String::charToString (c); return o; };
        const auto uad = File::getSpecialLocation (File::userApplicationDataDirectory);
        std::set<String> modules, names;
        bool any = false;
        for (auto dir : { uad.getChildFile ("REAPER"), uad.getChildFile ("Application Support/REAPER"),
                          File::getSpecialLocation (File::userHomeDirectory).getChildFile (".config/REAPER") })
        {
            if (! dir.isDirectory()) continue;
            for (auto& ini : dir.findChildFiles (File::findFiles, false, "reaper-*.ini"))
            {
                const auto fn = ini.getFileName().toLowerCase();
                const bool vst = fn.startsWith ("reaper-vstplugins"), clap = fn.startsWith ("reaper-clap-"), au = fn.startsWith ("reaper-auplugins");
                if (! (vst || clap || au)) continue;
                any = true;
                StringArray ls; ls.addLines (ini.loadFileAsString());
                for (auto& l : ls)
                {
                    const auto t = l.trim();
                    if (t.isEmpty()) continue;
                    if (t.startsWithChar ('['))
                    {
                        // CLAP : une section par module
                        if (clap) modules.insert (t.substring (1).upToFirstOccurrenceOf ("]", false, false).toLowerCase());
                        continue;
                    }
                    const auto key = t.upToFirstOccurrenceOf ("=", false, false).trim(), val = t.fromFirstOccurrenceOf ("=", false, false);
                    if (vst)
                    {
                        // module=horodatage,identifiant,Nom (Marque)!!!VSTi
                        modules.insert (key.toLowerCase());
                        const auto nm = val.fromFirstOccurrenceOf (",", false, false).fromFirstOccurrenceOf (",", false, false).upToFirstOccurrenceOf ("!!!", false, false);
                        if (nm.isNotEmpty()) names.insert (norm (nm));
                    }
                    else if (clap) { if (val.containsChar ('|')) names.insert (norm (val.fromFirstOccurrenceOf ("|", false, false))); }
                    else names.insert (norm (key));       // AU : « Marque: Nom »
                }
            }
        }
        if (! any) return;
        for (auto& p : plugins)
        {
            const auto fmt = p.format.toUpperCase();
            if (fmt.startsWith ("JS") || fmt.isEmpty()) continue;          // effets JS : pas de liste fiable
            if (p.vendor.equalsIgnoreCase ("Cockos")) { p.installed = 1; continue; }
            // REAPER range les modules sous leur nom de fichier (les points des VST3 restent, les espaces deviennent « _ »)
            const auto file = p.file.toLowerCase();
            const bool byFile = file.isNotEmpty() && (modules.count (file) > 0 || modules.count (file.replaceCharacter (' ', '_')) > 0);
            const bool byName = names.count (norm (p.name + " (" + p.vendor + ")")) > 0 || names.count (norm (p.vendor + ": " + p.name)) > 0
                             || names.count (norm (p.name)) > 0;
            p.installed = byFile || byName ? 1 : 0;
        }
    }
}
