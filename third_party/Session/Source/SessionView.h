#pragma once
// Session (NINE HANDS | DSP) : fenetre d'export / import, utilisee par l'application Session et par l'onglet
// Session de Backline. Style de Backline : fond graphite, cartes, accent bleu d'Octopus, police Poppins.
#include <juce_gui_basics/juce_gui_basics.h>
#include "SessionCore.h"
#include <algorithm>
#include <cmath>
#include <thread>
#include <mutex>
#include <map>

namespace nhs
{
    using namespace juce;

    namespace ui
    {
        const Colour bg (0xff13171d), card (0xff181d24), field (0xff1c222b), border (0xff262c36), sep (0xff20252e),
                     text (0xffeef1f5), dim (0xff8d96a4), faint (0xff3a414d), accent (0xff4fc3f7), ink (0xff0b1520),
                     orange (0xffffa726), red (0xffff5a52), green (0xff4ccf78);

        inline Path svg (const char* d) { auto p = Drawable::parseSVGPath (d); return p; }
        inline void icon (Graphics& g, const char* d, Rectangle<float> r, Colour c, float stroke = 1.8f)
        {
            auto p = svg (d);
            p.applyTransform (AffineTransform::scale (r.getWidth() / 24.0f, r.getHeight() / 24.0f).translated (r.getX(), r.getY()));
            g.setColour (c);
            g.strokePath (p, PathStrokeType (stroke * r.getWidth() / 24.0f, PathStrokeType::curved, PathStrokeType::rounded));
        }
        // icones (24 x 24, trait)
        constexpr const char* icoFolder  = "M2.5 6.5A2 2 0 0 1 4.5 4.5h4.3l2.2 2.4h8.5a2 2 0 0 1 2 2v9.1a2 2 0 0 1-2 2H4.5a2 2 0 0 1-2-2z";
        constexpr const char* icoExport  = "M12 15V3.5M7.5 8L12 3.5L16.5 8M4 13.5v5a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2v-5";
        constexpr const char* icoImport  = "M12 3.5V15M7.5 10.5L12 15L16.5 10.5M4 13.5v5a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2v-5";
        constexpr const char* icoPlug    = "M9 3v4M15 3v4M6.5 7h11v3.5a5.5 5.5 0 0 1-11 0zM12 16v5";
        constexpr const char* icoAudio   = "M3 12h2M7 8v8M11 5v14M15 9v6M19 7v10M21.5 12h-.5";
        constexpr const char* icoAmp     = "M3.5 6.5h17v12h-17zM3.5 10.5h17M7 8.5h.01M10 8.5h.01M7 14.5h10";
        constexpr const char* icoCab     = "M5 3.5h14v17H5zM12 9a3.5 3.5 0 1 0 .01 0zM12 15.5a2 2 0 1 0 .01 0M12 5.5h.01";
        constexpr const char* icoPreset  = "M6 4v16M12 4v16M18 4v16M3.5 14h5M9.5 8h5M15.5 12h5";
        constexpr const char* icoSize    = "M4 7c0-1.7 3.6-3 8-3s8 1.3 8 3-3.6 3-8 3-8-1.3-8-3zM4 7v10c0 1.7 3.6 3 8 3s8-1.3 8-3V7M4 12c0 1.7 3.6 3 8 3s8-1.3 8-3";
        constexpr const char* icoWarn    = "M12 4L21 19.5H3zM12 10v4.5M12 17h.01";
        constexpr const char* icoProject = "M5 3.5h9.5L19 8v12.5H5zM14.5 3.5V8H19M8.5 13h7M8.5 16.5h5";
        constexpr const char* icoDrop    = "M12 4v10M8 10l4 4 4-4M5 17.5h14";
    }

    struct Fonts { Typeface::Ptr reg, med, bold; };

    class SessionView : public Component, public FileDragAndDropTarget, private Timer
    {
    public:
        // versionOf : version installee d'un plugin (vide = absent) ; par defaut, recherche dans les dossiers VST3
        SessionView (Fonts f, bool standaloneHeader, std::unique_ptr<Drawable> logo = {})
            : fo (f), header (standaloneHeader), logoDrawable (std::move (logo))
        {
            versionOf = [] (const String& n) { return installedPluginVersion (n); };
            namFolder = File (prefs().getValue ("namFolder", defaultNamFolder().getFullPathName()));
            irFolder = File (prefs().getValue ("irFolder", defaultIrFolder().getFullPathName()));
            projFolder = File (prefs().getValue ("projectFolder", defaultProjectFolder().getFullPathName()));
            openReaper = prefs().getBoolValue ("openReaper", true);
            addPresets = prefs().getBoolValue ("presets", true);
            includeMedia = prefs().getBoolValue ("includeMedia", true);
            recent = recentReaperProjects (6);
            setSize (1180, 760);
            setWantsKeyboardFocus (true);
            startTimerHz (20);
        }

        ~SessionView() override { stop = true; if (worker.joinable()) worker.join(); }

        std::function<String (const String&)> versionOf;      // fourni par Backline (catalogue)
        std::function<void()> onClose;                        // bouton Close (vide : pas de bouton)
        std::function<void()> onOpenPlugins;                  // Backline : aller a l'onglet Plugins

        void refreshPluginStatus() { readVersions(); repaint(); }

        // application seule : pastille de mise a jour dans l'en-tete (texte vide : pas de mise a jour)
        std::function<void()> onUpdate;
        String appVersion;
        const String& updateChipText() const { return updateText; }
        void setUpdateChip (const String& text, bool clickable, float progress = 0.0f)
        {
            if (text == updateText && clickable == updateClickable && std::abs (progress - updateProgress) < 0.01f) return;
            updateText = text; updateClickable = clickable; updateProgress = progress;
            repaint (0, 0, getWidth(), headerH);
        }
        void openPath (const File& f)
        {
            if (f.hasFileExtension ("rpp")) chooseProject (f);
            else if (f.getFileExtension().equalsIgnoreCase (kExtension)) choosePackage (f);
        }

        //------------------------------------------------------------------ dessin
        void paint (Graphics& g) override
        {
            zones.clear();                      // zones cliquables recalculees a chaque dessin
            g.fillAll (ui::bg);
            if (header) paintHeader (g);
            paintExport (g, exportCard());
            paintImport (g, importCard());
            paintFooter (g);
            if (dragOver)
            {
                g.setColour (ui::accent.withAlpha (0.10f)); g.fillRect (getLocalBounds());
            }
        }

        //------------------------------------------------------------------ glisser-deposer
        bool isInterestedInFileDrag (const StringArray& files) override
        {
            for (auto& f : files) if (f.endsWithIgnoreCase (".rpp") || f.endsWithIgnoreCase (kExtension)) return true;
            return false;
        }
        void fileDragEnter (const StringArray&, int, int) override { dragOver = true; repaint(); }
        void fileDragExit (const StringArray&) override { dragOver = false; repaint(); }
        void filesDropped (const StringArray& files, int, int) override
        {
            dragOver = false;
            for (auto& f : files) openPath (File (f));
            repaint();
        }

    private:
        Fonts fo;
        bool header;
        std::unique_ptr<Drawable> logoDrawable;

        // export
        File project; Summary expSum; bool expOk = false; String expError;
        Array<File> recent;
        // import
        File package; Summary impSum; bool impOk = false; String impError;
        File namFolder, irFolder, projFolder;
        bool openReaper = true, addPresets = true, includeMedia = true;
        std::map<String, String> versions;     // version installee des plugins du fichier ouvert (lue une fois)
        int missingPlugins = 0, missingOther = 0;     // NINE HANDS | DSP absents ou trop anciens, autres marques absentes
        String updateText; bool updateClickable = false; float updateProgress = 0.0f;
        Time analysedAt;                     // date du .rpp analyse (nouvelle analyse s'il est enregistre de nouveau)
        int tick = 0;
        String footerKey;                    // dernier etat dessine du pied (pas de redessin inutile)

        // travail en cours
        std::thread worker;
        std::atomic<bool> stop { false }, busy { false };
        std::atomic<float> prog { 0.0f };
        std::mutex lock;
        String stepText, status;            // status : commence par ! = erreur
        File lastPackage, lastProject;      // resultats (bouton Show / Open)
        int busyKind = 0;                   // 1 export, 2 import
        std::unique_ptr<FileChooser> chooser;
        String hot;
        bool dragOver = false;

        static PropertiesFile& prefs()
        {
            static PropertiesFile p (relinkTable().getSiblingFile ("settings.xml"), PropertiesFile::Options());
            return p;
        }

        Font pf (const Typeface::Ptr& tf, float h) const { return tf != nullptr ? Font (FontOptions (tf).withPointHeight (h)) : Font (FontOptions().withPointHeight (h)); }
        float sw (const Font& f, const String& s) const { return GlyphArrangement::getStringWidth (f, s); }

        //------------------------------------------------------------------ geometrie
        static constexpr int margin = 18, headerH = 70, footerH = 62;
        Rectangle<float> body() const
        {
            return getLocalBounds().toFloat().withTrimmedTop (header ? (float) headerH : 4.0f).withTrimmedBottom ((float) footerH + 14.0f).reduced ((float) margin, 0);
        }
        Rectangle<float> exportCard() const { auto b = body(); return b.removeFromLeft ((b.getWidth() - 18.0f) * 0.5f); }
        Rectangle<float> importCard() const { auto b = body(); return b.removeFromRight ((b.getWidth() - 18.0f) * 0.5f); }

        struct Zone { String id; Rectangle<float> r; };
        std::vector<Zone> zones;            // reconstruites a chaque dessin
        void zone (const String& id, Rectangle<float> r)
        {
            // pendant un export / import, seuls Cancel et Close restent actifs
            if (busy && id != "cancel" && id != "close") return;
            zones.push_back ({ id, r });
        }
        String hit (Point<float> p) const { for (auto it = zones.rbegin(); it != zones.rend(); ++it) if (it->r.contains (p)) return it->id; return {}; }

        //------------------------------------------------------------------ elements communs
        void cardFrame (Graphics& g, Rectangle<float> r, const char* ico, const String& title, const String& sub)
        {
            g.setColour (ui::card); g.fillRoundedRectangle (r, 12.0f);
            auto t = r.reduced (22.0f, 18.0f);
            auto head = t.removeFromTop (30.0f);
            const auto ib = Rectangle<float> (30.0f, 30.0f).withPosition (head.getX(), head.getY());
            g.setColour (ui::accent.withAlpha (0.14f)); g.fillRoundedRectangle (ib, 8.0f);
            ui::icon (g, ico, ib.reduced (6.0f), ui::accent, 2.0f);
            g.setColour (ui::text); g.setFont (pf (fo.bold, 17.0f));
            g.drawText (title, head.withTrimmedLeft (42.0f), Justification::centredLeft, true);
            g.setColour (ui::dim); g.setFont (pf (fo.reg, 12.0f));
            g.drawText (sub, t.removeFromTop (26.0f).withTrimmedTop (6.0f), Justification::centredLeft, true);
        }

        Rectangle<float> pathField (Graphics& g, Rectangle<float> r, const char* ico, const String& label, const File& f,
                                    const String& placeholder, const String& id, const String& button, bool folderField = false, const String& clearId = {})
        {
            // libelle au-dessus, champ arrondi avec bouton a droite
            g.setColour (ui::dim); g.setFont (pf (fo.med, 11.0f));
            g.drawText (label.toUpperCase(), r.removeFromTop (18.0f), Justification::centredLeft, false);
            auto fr = r.removeFromTop (36.0f);
            const bool h = hot == id;
            g.setColour (h ? ui::field.brighter (0.07f) : ui::field); g.fillRoundedRectangle (fr, 7.0f);
            ui::icon (g, ico, Rectangle<float> (17.0f, 17.0f).withPosition (fr.getX() + 11.0f, fr.getCentreY() - 8.5f), ui::accent);
            const auto bf = pf (fo.reg, 11.5f);
            const float bw = sw (bf, button) + 26.0f;
            const auto br = Rectangle<float> (bw, 24.0f).withPosition (fr.getRight() - bw - 6.0f, fr.getCentreY() - 12.0f);
            g.setColour (h ? ui::accent.withAlpha (0.22f) : Colour (0xff262d38)); g.fillRoundedRectangle (br, 12.0f);
            g.setColour (h ? ui::accent : ui::text); g.setFont (bf); g.drawText (button, br, Justification::centred);
            auto tr = Rectangle<float> (fr.getX() + 36.0f, fr.getY(), br.getX() - fr.getX() - 44.0f, fr.getHeight());
            if (clearId.isNotEmpty() && f != File())
            {
                // petite croix : vider le champ
                const auto cr = Rectangle<float> (22.0f, 22.0f).withPosition (br.getX() - 28.0f, fr.getCentreY() - 11.0f);
                const auto cc = hot == clearId ? ui::text : ui::dim;
                if (hot == clearId) { g.setColour (ui::faint.withAlpha (0.6f)); g.fillEllipse (cr); }
                Path x; const auto c = cr.getCentre();
                x.startNewSubPath (c.x - 4.0f, c.y - 4.0f); x.lineTo (c.x + 4.0f, c.y + 4.0f);
                x.startNewSubPath (c.x + 4.0f, c.y - 4.0f); x.lineTo (c.x - 4.0f, c.y + 4.0f);
                g.setColour (cc); g.strokePath (x, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
                tr.setRight (cr.getX() - 6.0f);
                zone (id, fr);
                zone (clearId, cr);
            }
            if (f == File()) { g.setColour (ui::faint.brighter (0.4f)); g.setFont (pf (fo.reg, 12.5f)); g.drawText (placeholder, tr, Justification::centredLeft, true); }
            else
            {
                // dossier attenue puis nom en clair, sur une ligne
                const auto nm = f.getFileName(), dir = f.getParentDirectory().getFullPathName() + File::getSeparatorString();
                const auto fn = pf (fo.med, 12.5f), fd = pf (fo.reg, 12.0f);
                const float wn = jmin (tr.getWidth(), sw (fn, nm) + 4.0f);
                const float wd = jmin (jmax (0.0f, tr.getWidth() - wn), sw (fd, dir) + 2.0f);
                g.setColour (ui::dim); g.setFont (fd);
                g.drawText (dir, tr.withWidth (wd), Justification::centredLeft, true);
                g.setColour (f.existsAsFile() || f.isDirectory() || folderField ? ui::text : ui::orange); g.setFont (fn);
                g.drawText (nm, Rectangle<float> (tr.getX() + wd, tr.getY(), wn, tr.getHeight()), Justification::centredLeft, true);
            }
            if (clearId.isEmpty() || f == File()) zone (id, fr);
            return r;
        }

        void stat (Graphics& g, Rectangle<float> r, const char* ico, const String& value, const String& label, Colour c = ui::text)
        {
            g.setColour (ui::field); g.fillRoundedRectangle (r, 8.0f);
            ui::icon (g, ico, Rectangle<float> (18.0f, 18.0f).withPosition (r.getX() + 12.0f, r.getCentreY() - 9.0f), ui::dim);
            g.setColour (c); g.setFont (pf (fo.bold, 15.0f));
            const auto vr = Rectangle<float> (r.getX() + 38.0f, r.getY() + 7.0f, r.getWidth() - 44.0f, 20.0f);
            g.drawText (value, vr, Justification::centredLeft, true);
            g.setColour (ui::dim); g.setFont (pf (fo.reg, 11.0f));
            g.drawText (label, vr.translated (0, 19.0f), Justification::centredLeft, true);
        }

        void statGrid (Graphics& g, Rectangle<float>& r, const Summary& s, bool withSize)
        {
            struct S { const char* ico; String v, l; };
            std::vector<S> items {
                { ui::icoPlug, String ((int) s.plugins.size()), String ("plugins") },
                { ui::icoAudio, String (s.media), s.subprojects > 0 ? "audio + " + String (s.subprojects) + (s.subprojects == 1 ? " subproject" : " subprojects")
                                                                    : String (s.media == 1 ? "audio file" : "audio files") },
                { ui::icoAmp, String (s.nam), s.nam == 1 ? "NAM capture" : "NAM captures" },
                { ui::icoCab, String (s.ir), s.ir == 1 ? "IR" : "IRs" },
                { ui::icoPreset, String (s.presets), s.presets == 1 ? "preset" : "presets" },
                { ui::icoSize, readableSize (s.bytes), withSize ? "to pack" : "in the file" } };
            const float gap = 10.0f, cw = (r.getWidth() - 2 * gap) / 3.0f, ch = 50.0f;
            for (int i = 0; i < (int) items.size(); ++i)
            {
                const auto cell = Rectangle<float> (r.getX() + (float) (i % 3) * (cw + gap), r.getY() + (float) (i / 3) * (ch + gap), cw, ch);
                // medias introuvables : la case passe en orange
                if (i == 1 && s.missingMedia > 0)
                    stat (g, cell, items[1].ico, String (s.media) + "  (" + String (s.missingMedia) + " missing)", items[1].l, ui::orange);
                else
                    stat (g, cell, items[(size_t) i].ico, items[(size_t) i].v, items[(size_t) i].l);
            }
            r.removeFromTop (2 * ch + gap + 14.0f);
        }

        void warnings (Graphics& g, Rectangle<float> r, const StringArray& w, const String& key)
        {
            if (w.isEmpty() || r.getHeight() < 22.0f) return;
            const float lh = 20.0f;
            const int fit = jmax (1, (int) (r.getHeight() / lh));
            const int shown = w.size() <= fit ? w.size() : fit - 1;
            for (int i = 0; i < shown; ++i)
            {
                auto l = r.removeFromTop (lh);
                ui::icon (g, ui::icoWarn, Rectangle<float> (14.0f, 14.0f).withPosition (l.getX(), l.getCentreY() - 7.0f), ui::orange);
                g.setColour (ui::dim); g.setFont (pf (fo.reg, 11.5f));
                g.drawText (w[i], l.withTrimmedLeft (22.0f), Justification::centredLeft, true);
            }
            if (shown < w.size())
            {
                const auto mr = r.removeFromTop (lh).withTrimmedLeft (22.0f).withWidth (140.0f);
                g.setColour (hot == "allWarnings" + key ? ui::accent : ui::dim); g.setFont (pf (fo.med, 11.5f));
                g.drawText ("+ " + String (w.size() - shown) + " more  -  show all", mr, Justification::centredLeft, false);
                zone ("allWarnings" + key, mr);
            }
        }

        void bigButton (Graphics& g, Rectangle<float> r, const String& label, const char* ico, const String& id, bool enabled)
        {
            const bool h = hot == id && enabled;
            g.setColour (enabled ? (h ? ui::accent.brighter (0.12f) : ui::accent) : ui::field); g.fillRoundedRectangle (r, 8.0f);
            const auto f = pf (fo.med, 14.0f);
            const float w = sw (f, label) + 28.0f;
            const auto c = enabled ? ui::ink : ui::faint.brighter (0.3f);
            ui::icon (g, ico, Rectangle<float> (18.0f, 18.0f).withPosition (r.getCentreX() - w * 0.5f, r.getCentreY() - 9.0f), c, 2.2f);
            g.setColour (c); g.setFont (f);
            g.drawText (label, Rectangle<float> (r.getCentreX() - w * 0.5f + 28.0f, r.getY(), w, r.getHeight()), Justification::centredLeft, false);
            if (enabled) zone (id, r);
        }

        void checkbox (Graphics& g, Rectangle<float> r, bool on, const String& label, const String& id)
        {
            const auto b = Rectangle<float> (18.0f, 18.0f).withPosition (r.getX(), r.getCentreY() - 9.0f);
            g.setColour (on ? ui::accent : (hot == id ? ui::faint.brighter (0.25f) : ui::faint)); g.fillRoundedRectangle (b, 4.0f);
            if (on)
            {
                Path p; p.startNewSubPath (b.getX() + 4.5f, b.getCentreY() + 0.3f); p.lineTo (b.getX() + 7.6f, b.getCentreY() + 3.3f); p.lineTo (b.getRight() - 4.3f, b.getY() + 5.2f);
                g.setColour (ui::ink); g.strokePath (p, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
            }
            g.setColour (ui::text); g.setFont (pf (fo.reg, 12.5f));
            const float w = sw (pf (fo.reg, 12.5f), label);
            g.drawText (label, Rectangle<float> (b.getRight() + 9.0f, r.getY(), w + 4.0f, r.getHeight()), Justification::centredLeft, false);
            zone (id, Rectangle<float> (r.getX(), r.getY(), w + 32.0f, r.getHeight()));
        }

        //------------------------------------------------------------------ en-tete (application seule)
        void paintHeader (Graphics& g)
        {
            auto hr = Rectangle<float> ((float) margin, 0.0f, (float) getWidth() - 2.0f * margin, (float) headerH);
            float x = hr.getX() + 2.0f;
            if (logoDrawable != nullptr)
            {
                const auto vb = logoDrawable->getDrawableBounds();
                const float h = 26.0f, w = vb.getHeight() > 0 ? h * vb.getWidth() / vb.getHeight() : 200.0f;
                logoDrawable->drawWithin (g, Rectangle<float> (x, hr.getCentreY() - h * 0.5f, w, h), RectanglePlacement::xLeft | RectanglePlacement::yMid, 1.0f);
                x += w + 18.0f;
                g.setColour (ui::faint); g.fillRect (Rectangle<float> (x, hr.getCentreY() - 13.0f, 1.0f, 26.0f));
                x += 18.0f;
            }
            g.setColour (ui::text); g.setFont (pf (fo.bold, 21.0f));
            g.drawText ("SESSION", Rectangle<float> (x, hr.getY(), 200.0f, hr.getHeight()), Justification::centredLeft, false);
            // a droite : mise a jour disponible (application seule), sinon systeme et version
            g.setFont (pf (fo.med, 11.5f));
            if (updateText.isNotEmpty())
            {
                const float w = sw (pf (fo.med, 11.5f), updateText) + 30.0f;
                const auto chip = Rectangle<float> (w, 26.0f).withPosition (hr.getRight() - w, hr.getCentreY() - 13.0f);
                const bool h = hot == "appUpdate" && updateClickable;
                g.setColour (updateClickable ? (h ? ui::accent.brighter (0.12f) : ui::accent) : ui::accent.withAlpha (0.16f)); g.fillRoundedRectangle (chip, 13.0f);
                if (! updateClickable && updateProgress > 0.0f)
                { g.setColour (ui::accent.withAlpha (0.45f)); g.fillRoundedRectangle (chip.withWidth (jmax (26.0f, chip.getWidth() * updateProgress)), 13.0f); }
                g.setColour (updateClickable ? ui::ink : ui::text); g.drawText (updateText, chip, Justification::centred);
                if (updateClickable) zone ("appUpdate", chip);
            }
            else
            {
               #if JUCE_MAC
                const String sys = "macOS";
               #else
                const String sys = "Windows";
               #endif
                const String t = sys + "  -  REAPER  -  v" + appVersion;
                const float w = sw (pf (fo.med, 11.5f), t) + 30.0f;
                const auto chip = Rectangle<float> (w, 26.0f).withPosition (hr.getRight() - w, hr.getCentreY() - 13.0f);
                g.setColour (ui::field); g.fillRoundedRectangle (chip, 13.0f);
                g.setColour (ui::dim); g.drawText (t, chip, Justification::centred);
            }
        }

        //------------------------------------------------------------------ carte export
        void paintExport (Graphics& g, Rectangle<float> card)
        {
            cardFrame (g, card, ui::icoExport, "Export a project",
                       "Pack a REAPER project with its audio, NAM captures, IRs and presets in one file.");
            auto r = card.reduced (22.0f, 18.0f).withTrimmedTop (64.0f);
            r = pathField (g, r, ui::icoProject, "REAPER project", project, "Choose a saved project (.rpp) or drop it here", "pickProject", "Browse...", false, "clearProject");
            r.removeFromTop (16.0f);

            const auto bottom = r.removeFromBottom (44.0f);
            const auto expOpts = r.removeFromBottom (34.0f);
            if (project == File() || ! expOk)
            {
                // projets recents de REAPER
                if (expError.isNotEmpty())
                {
                    g.setColour (ui::red); g.setFont (pf (fo.reg, 12.5f));
                    g.drawText (expError, r.removeFromTop (24.0f), Justification::centredLeft, true);
                    r.removeFromTop (8.0f);
                }
                g.setColour (ui::dim); g.setFont (pf (fo.med, 11.0f));
                g.drawText ("RECENT PROJECTS", r.removeFromTop (18.0f), Justification::centredLeft, false);
                r.removeFromTop (4.0f);
                if (recent.isEmpty())
                {
                    g.setColour (ui::faint.brighter (0.5f)); g.setFont (pf (fo.reg, 12.5f));
                    g.drawText ("No recent REAPER project found.", r.removeFromTop (30.0f), Justification::centredLeft, false);
                }
                for (int i = 0; i < recent.size() && r.getHeight() >= 46.0f; ++i)
                {
                    auto row = r.removeFromTop (46.0f);
                    r.removeFromTop (6.0f);
                    const String id = "recent" + String (i);
                    g.setColour (hot == id ? ui::field.brighter (0.09f) : ui::field); g.fillRoundedRectangle (row, 8.0f);
                    ui::icon (g, ui::icoProject, Rectangle<float> (18.0f, 18.0f).withPosition (row.getX() + 13.0f, row.getCentreY() - 9.0f), ui::accent);
                    g.setColour (ui::text); g.setFont (pf (fo.med, 13.0f));
                    g.drawText (recent[i].getFileNameWithoutExtension(), row.withTrimmedLeft (42.0f).withTrimmedRight (110.0f).withHeight (26.0f).translated (0, 3.0f), Justification::centredLeft, true);
                    g.setColour (ui::dim); g.setFont (pf (fo.reg, 11.0f));
                    g.drawText (recent[i].getParentDirectory().getFullPathName(), row.withTrimmedLeft (42.0f).withTrimmedRight (110.0f).withTrimmedTop (24.0f).withHeight (18.0f), Justification::centredLeft, true);
                    g.drawText (recent[i].getLastModificationTime().formatted ("%d/%m/%Y  %H:%M"), row.withTrimmedRight (14.0f), Justification::centredRight, false);
                    zone (id, row);
                }
            }
            else
            {
                statGrid (g, r, expSum, true);
                pluginList (g, r, expSum, false);
                warnings (g, r, expSum.warnings, "Exp");
            }
            checkbox (g, expOpts, includeMedia, "Include the audio files", "includeMedia");
            const bool can = expOk && ! busy;
            bigButton (g, bottom, busy && busyKind == 1 ? "Exporting..." : "Export session...", ui::icoExport, "export", can);
        }

        // une ligne de chiffres (carte import)
        void compactStats (Graphics& g, Rectangle<float>& r, const Summary& s)
        {
            auto row = r.removeFromTop (40.0f);
            g.setColour (ui::field); g.fillRoundedRectangle (row, 8.0f);
            struct S { const char* ico; String v; };
            const std::vector<S> items { { ui::icoAudio, String (s.media) + " audio" }, { ui::icoAmp, String (s.nam) + " NAM" },
                                         { ui::icoCab, String (s.ir) + " IR" }, { ui::icoPreset, String (s.presets) + " presets" },
                                         { ui::icoSize, readableSize (s.bytes) } };
            const float cw = row.getWidth() / (float) items.size();
            for (int i = 0; i < (int) items.size(); ++i)
            {
                const auto c = Rectangle<float> (row.getX() + cw * (float) i, row.getY(), cw, row.getHeight());
                if (i > 0) { g.setColour (ui::border); g.fillRect (Rectangle<float> (c.getX(), c.getY() + 10.0f, 1.0f, c.getHeight() - 20.0f)); }
                const auto f = pf (fo.med, 12.5f);
                const float w = sw (f, items[(size_t) i].v) + 24.0f;
                ui::icon (g, items[(size_t) i].ico, Rectangle<float> (16.0f, 16.0f).withPosition (c.getCentreX() - w * 0.5f, c.getCentreY() - 8.0f), ui::dim);
                g.setColour (ui::text); g.setFont (f);
                g.drawText (items[(size_t) i].v, Rectangle<float> (c.getCentreX() - w * 0.5f + 24.0f, c.getY(), w, c.getHeight()), Justification::centredLeft, false);
            }
            r.removeFromTop (16.0f);
        }

        //------------------------------------------------------------------ liste des plugins (avec etat a l'import)
        void pluginList (Graphics& g, Rectangle<float>& r, const Summary& s, bool withStatus)
        {
            std::vector<const PluginUse*> nh, other;
            for (auto& p : s.plugins) (p.nineHands() ? nh : other).push_back (&p);
            // plugins absents de REAPER en premier
            std::stable_sort (other.begin(), other.end(), [] (const PluginUse* a, const PluginUse* b) { return (a->installed == 0) > (b->installed == 0); });
            if (nh.empty() && other.empty()) return;
            g.setColour (ui::dim); g.setFont (pf (fo.med, 11.0f));
            auto head = r.removeFromTop (18.0f);
            g.drawText (withStatus ? "PLUGINS NEEDED" : "PLUGINS", head, Justification::centredLeft, false);
            if (withStatus && missingPlugins > 0)
            {
                // plugins absents ou anciens : lien vers Backline, a droite du titre
                const auto f = pf (fo.med, 11.5f);
                const String act = String (missingPlugins) + (missingPlugins == 1 ? " to install or update  -  " : " to install or update  -  ")
                                 + (onOpenPlugins ? "Plugins tab" : "Get Backline");
                const float w = sw (f, act) + 24.0f;
                const auto lr = Rectangle<float> (head.getRight() - w, head.getCentreY() - 11.0f, w, 22.0f);
                g.setColour (hot == "getPlugins" ? ui::orange.withAlpha (0.30f) : ui::orange.withAlpha (0.16f)); g.fillRoundedRectangle (lr, 11.0f);
                g.setColour (ui::orange); g.setFont (f); g.drawText (act, lr, Justification::centred);
                zone ("getPlugins", lr);
            }
            else if (withStatus && missingOther > 0)
            {
                g.setColour (ui::orange); g.setFont (pf (fo.med, 11.5f));
                g.drawText (String (missingOther) + (missingOther == 1 ? " plugin is" : " plugins are") + " not installed in REAPER", head, Justification::centredRight, false);
            }
            r.removeFromTop (8.0f);
            // pastilles sur plusieurs lignes
            float x = r.getX(), y = r.getY();
            const float h = 26.0f, maxY = jmin (r.getBottom(), r.getY() + 2 * (h + 6.0f));
            int drawn = 0;
            auto chip = [&] (const PluginUse& p) -> bool
            {
                String tag; Colour tc = ui::dim;
                if (withStatus && p.nineHands())
                {
                    const auto it = versions.find (p.name);
                    const auto v = it != versions.end() ? it->second : String();
                    if (v.isEmpty()) { tag = "missing"; tc = ui::red; }
                    else if (needsUpdate (p, v)) { tag = "v" + v + " - update"; tc = ui::orange; }
                    else { tag = v != "?" ? "v" + v : String ("installed"); tc = ui::green; }
                }
                else if (withStatus && p.installed == 0) { tag = "not in REAPER"; tc = ui::red; }
                else if (p.nineHands()) { if (p.version.isNotEmpty()) tag = "v" + p.version; }
                else tag = p.vendor.isNotEmpty() ? p.vendor : p.format;
                const auto fn = pf (fo.med, 12.0f), ft = pf (fo.reg, 11.0f);
                const float w = sw (fn, p.name) + (tag.isNotEmpty() ? sw (ft, tag) + 12.0f : 0.0f) + 26.0f + (p.nineHands() || (withStatus && p.installed == 0) ? 12.0f : 0.0f);
                const float px = x, py = y;
                if (x + w > r.getRight()) { x = r.getX(); y += h + 6.0f; }
                if (y + h > maxY) { x = px; y = py; return false; }
                const auto c = Rectangle<float> (x, y, w, h);
                g.setColour (p.nineHands() ? ui::accent.withAlpha (0.10f) : ui::field); g.fillRoundedRectangle (c, h * 0.5f);
                float tx = c.getX() + 13.0f;
                const bool dot = p.nineHands() || (withStatus && p.installed == 0);
                if (dot) { g.setColour (withStatus ? tc : ui::accent); g.fillEllipse (tx, c.getCentreY() - 3.0f, 6.0f, 6.0f); tx += 12.0f; }
                g.setColour (p.nineHands() ? ui::text : ui::dim); g.setFont (fn);
                g.drawText (p.name, Rectangle<float> (tx, c.getY(), sw (fn, p.name) + 2.0f, h), Justification::centredLeft, false);
                if (tag.isNotEmpty())
                {
                    g.setColour (withStatus && (p.nineHands() || p.installed == 0) ? tc : ui::faint.brighter (0.5f)); g.setFont (ft);
                    g.drawText (tag, Rectangle<float> (tx + sw (fn, p.name) + 8.0f, c.getY(), sw (ft, tag) + 4.0f, h), Justification::centredLeft, false);
                }
                x += w + 6.0f;
                ++drawn;
                return true;
            };
            const int total = (int) (nh.size() + other.size());
            if (r.getHeight() < h) return;
            for (auto* p : nh) if (! chip (*p)) break;
            if (drawn == (int) nh.size()) for (auto* p : other) if (! chip (*p)) break;
            if (drawn < total)
            {
                const auto more = "+" + String (total - drawn);
                const auto f = pf (fo.reg, 11.5f);
                if (x + sw (f, more) + 10.0f <= r.getRight()) { g.setColour (ui::dim); g.setFont (f); g.drawText (more, Rectangle<float> (x + 2.0f, y, 60.0f, h), Justification::centredLeft, false); }
            }
            r.removeFromTop (jmin (r.getHeight(), y + h - r.getY() + 14.0f));
        }

        //------------------------------------------------------------------ carte import
        void paintImport (Graphics& g, Rectangle<float> card)
        {
            cardFrame (g, card, ui::icoImport, "Import a session",
                       "Open a .nhsession file: the project, its captures, IRs and presets are installed for you.");
            auto r = card.reduced (22.0f, 18.0f).withTrimmedTop (64.0f);
            r = pathField (g, r, ui::icoDrop, "Session file", package, "Choose a .nhsession file or drop it here", "pickPackage", "Browse...", false, "clearPackage");
            r.removeFromTop (16.0f);
            const auto bottom = r.removeFromBottom (44.0f);
            auto opts = r.removeFromBottom (34.0f);
            // dossiers d'installation (toujours en bas de la carte)
            auto dests = r.removeFromBottom (3 * 54.0f + 2 * 8.0f + 6.0f);
            r.removeFromBottom (10.0f);
            dests = pathField (g, dests, ui::icoFolder, "Project goes to", projFolder, "Choose a folder", "pickProjFolder", "Change...", true);
            dests.removeFromTop (8.0f);
            dests = pathField (g, dests, ui::icoAmp, "NAM captures folder (Ampire)", namFolder, "Choose a folder", "pickNam", "Change...", true);
            dests.removeFromTop (8.0f);
            dests = pathField (g, dests, ui::icoCab, "IR folder (Impulse)", irFolder, "Choose a folder", "pickIr", "Change...", true);

            if (! impOk)
            {
                if (impError.isNotEmpty())
                {
                    g.setColour (ui::red); g.setFont (pf (fo.reg, 12.5f));
                    g.drawText (impError, r.removeFromTop (24.0f), Justification::centredLeft, true);
                    r.removeFromTop (8.0f);
                }
                // zone de depot
                auto dz = r;
                if (dz.getHeight() > 60.0f)
                {
                    g.setColour (dragOver ? ui::accent.withAlpha (0.12f) : ui::field.withAlpha (0.6f)); g.fillRoundedRectangle (dz, 10.0f);
                    ui::icon (g, ui::icoDrop, Rectangle<float> (30.0f, 30.0f).withCentre ({ dz.getCentreX(), dz.getCentreY() - 14.0f }), ui::accent, 1.8f);
                    g.setColour (ui::dim); g.setFont (pf (fo.reg, 12.5f));
                    g.drawText ("Drop a .nhsession file here", dz.withTrimmedTop (dz.getHeight() * 0.5f + 6.0f).withHeight (22.0f), Justification::centred, false);
                }
            }
            else
            {
                // origine du fichier
                g.setColour (ui::text); g.setFont (pf (fo.bold, 15.0f));
                g.drawText (impSum.project, r.removeFromTop (22.0f), Justification::centredLeft, true);
                g.setColour (ui::dim); g.setFont (pf (fo.reg, 11.5f));
                const auto when = Time::fromISO8601 (impSum.createdOn);
                String from = "Shared";
                if (impSum.createdBy.isNotEmpty()) from << " by " << impSum.createdBy;
                if (when.toMilliseconds() > 0) from << ", " << when.formatted ("%d/%m/%Y %H:%M");
                if (impSum.platform.isNotEmpty()) from << "  -  " << impSum.platform;
                g.drawText (from, r.removeFromTop (18.0f), Justification::centredLeft, true);
                r.removeFromTop (12.0f);
                compactStats (g, r, impSum);
                pluginList (g, r, impSum, true);
                if (r.getHeight() > 20.0f) warnings (g, r, impSum.warnings, "Imp");
            }

            checkbox (g, opts.removeFromLeft (150.0f), addPresets, "Add the presets", "presets");
            checkbox (g, opts, openReaper, "Open in REAPER when done", "openReaper");
            bigButton (g, bottom, busy && busyKind == 2 ? "Importing..." : "Import session", ui::icoImport, "import", impOk && ! busy);
        }

        //------------------------------------------------------------------ pied : etat, progression, boutons
        void paintFooter (Graphics& g)
        {
            const auto fr = Rectangle<float> (0, (float) getHeight() - footerH, (float) getWidth(), (float) footerH);
            g.setColour (ui::sep); g.fillRect (fr.withHeight (1.0f));
            float right = fr.getRight() - margin;
            auto button = [&] (const String& label, const String& id, bool primary)
            {
                const auto f = pf (fo.med, 13.5f);
                const float w = sw (f, label) + 34.0f;
                right -= w;
                const auto b = Rectangle<float> (right, fr.getY() + 14.0f, w, 34.0f);
                right -= 10.0f;
                const bool h = hot == id;
                g.setColour (primary ? (h ? ui::accent.brighter (0.1f) : ui::accent) : (h ? ui::field.brighter (0.12f) : ui::field)); g.fillRoundedRectangle (b, 7.0f);
                g.setColour (primary ? ui::ink : ui::text); g.setFont (f); g.drawText (label, b, Justification::centred);
                zone (id, b);
            };
            if (onClose) button ("Close", "close", false);
            if (busy) button ("Cancel", "cancel", false);
            else
            {
                if (lastProject.existsAsFile()) { button ("Show project", "showProject", false); button ("Open in REAPER", "openProject", true); }
                if (lastPackage.existsAsFile()) button ("Show file", "showPackage", false);
            }

            String s, step; float p;
            { std::lock_guard<std::mutex> l (lock); s = status; step = stepText; }
            p = prog.load();
            const auto sr = Rectangle<float> ((float) margin, fr.getY(), right - margin - 10.0f, fr.getHeight());
            if (busy)
            {
                const auto bar = Rectangle<float> (sr.getX(), sr.getCentreY() + 6.0f, jmin (360.0f, sr.getWidth()), 4.0f);
                g.setColour (ui::faint); g.fillRoundedRectangle (bar, 2.0f);
                g.setColour (ui::accent); g.fillRoundedRectangle (bar.withWidth (jmax (4.0f, bar.getWidth() * p)), 2.0f);
                g.setColour (ui::text); g.setFont (pf (fo.reg, 12.5f));
                g.drawText (step + "   " + String (roundToInt (p * 100.0f)) + " %", sr.withTrimmedBottom (sr.getHeight() * 0.5f - 2.0f).withTrimmedTop (8.0f), Justification::bottomLeft, true);
            }
            else if (s.isNotEmpty())
            {
                const bool err = s.startsWithChar ('!');
                g.setColour (err ? ui::red : ui::green); g.setFont (pf (fo.reg, 12.5f));
                g.drawText (err ? s.substring (1) : s, sr, Justification::centredLeft, true);
            }
            else
            {
                g.setColour (ui::dim); g.setFont (pf (fo.reg, 12.5f));
                g.drawText ("Save your project in REAPER before exporting it.", sr, Justification::centredLeft, true);
            }
        }

        //------------------------------------------------------------------ actions
        void chooseProject (const File& f)
        {
            if (busy) return;
            project = f; expOk = false; expError = {}; expSum = {};
            analysedAt = f.getLastModificationTime();
            String err;
            if (analyseProject (f, expSum, err)) expOk = true;
            else expError = err;
            repaint();
        }
        void choosePackage (const File& f)
        {
            if (busy) return;
            package = f; impOk = false; impError = {}; impSum = {};
            String err;
            if (readPackage (f, impSum, err)) { impOk = true; readVersions(); }
            else impError = err;
            repaint();
        }

        // plus ancien que la version du projet, ou trop ancien pour retrouver les captures / IR installees par Session
        static bool needsUpdate (const PluginUse& p, const String& v)
        {
            if (v.isEmpty() || v == "?") return false;
            if (p.version.isNotEmpty() && compareVersions (v, p.version) < 0) return true;
            const auto minV = minimumVersionFor (p.name);
            return minV.isNotEmpty() && compareVersions (v, minV) < 0;
        }

        void readVersions()
        {
            versions.clear(); missingPlugins = 0; missingOther = 0;
            checkInstalledPlugins (impSum.plugins);
            for (auto& p : impSum.plugins)
            {
                if (! p.nineHands()) { if (p.installed == 0) ++missingOther; continue; }
                if (versions.count (p.name) > 0) continue;
                const auto v = versionOf ? versionOf (p.name) : String();
                versions[p.name] = v;
                if (v.isEmpty() || needsUpdate (p, v)) ++missingPlugins;
            }
        }

        void browse (const String& title, const String& patterns, bool folder, const File& start, std::function<void (const File&)> done, bool save = false)
        {
            chooser = std::make_unique<FileChooser> (title, start, patterns);
            const int mode = folder ? (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories)
                               : save ? (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting)
                                      : (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles);
            chooser->launchAsync (mode, [done] (const FileChooser& fc) { const auto r = fc.getResult(); if (r != File()) done (r); });
        }

        void runExport (const File& out)
        {
            auto dest = out.getFileExtension().equalsIgnoreCase (kExtension) ? out : out.withFileExtension (String (kExtension).substring (1));
            prefs().setValue ("exportFolder", dest.getParentDirectory().getFullPathName());
            SafePointer<SessionView> self (this);
            start (1, [this, self, dest, rpp = project, media = includeMedia] (String& err) -> String
            {
                Summary s;
                ExportOptions eo; eo.includeMedia = media;
                if (! exportProject (rpp, dest, eo, s, [this] (float f, const String& t) { prog = f; std::lock_guard<std::mutex> l (lock); stepText = t; }, stop, err)) return {};
                MessageManager::callAsync ([sp = self, dest] { if (sp != nullptr) { sp->lastPackage = dest; sp->lastProject = File(); sp->repaint(); } });
                return "Session saved: " + dest.getFileName() + "  (" + readableSize (dest.getSize()) + ")";
            });
        }

        void runImport()
        {
            ImportOptions o; o.projectParent = projFolder; o.namFolder = namFolder; o.irFolder = irFolder; o.installPresets = addPresets;
            const bool open = openReaper;
            SafePointer<SessionView> self (this);
            start (2, [this, self, o, open, pkg = package] (String& err) -> String
            {
                ImportResult r;
                if (! importPackage (pkg, o, r, [this] (float f, const String& t) { prog = f; std::lock_guard<std::mutex> l (lock); stepText = t; }, stop, err)) return {};
                const auto proj = r.projectFile;
                MessageManager::callAsync ([sp = self, proj, open]
                {
                    if (sp == nullptr) return;
                    sp->lastProject = proj; sp->lastPackage = File();
                    if (open) proj.startAsProcess();
                    sp->repaint();
                });
                String s = "Imported \"" + proj.getFileNameWithoutExtension() + "\"";
                const int nam = r.namInstalled + r.namReused, ir = r.irInstalled + r.irReused;
                if (nam > 0) s << "  -  " << nam << " NAM" << (r.namReused > 0 ? " (" + String (r.namReused) + " already there)" : String());
                if (ir > 0) s << "  -  " << ir << " IR" << (r.irReused > 0 ? " (" + String (r.irReused) + " already there)" : String());
                if (r.presetsAdded > 0) s << "  -  " << r.presetsAdded << " presets";
                return s;
            });
        }

        void start (int kind, std::function<String (String&)> job)
        {
            if (busy) return;
            if (worker.joinable()) worker.join();
            busy = true; busyKind = kind; stop = false; prog = 0.0f;
            grabKeyboardFocus();
            { std::lock_guard<std::mutex> l (lock); status = {}; stepText = kind == 1 ? "Exporting" : "Importing"; }
            SafePointer<SessionView> self (this);
            worker = std::thread ([this, self, job]
            {
                String err;
                const auto msg = job (err);
                { std::lock_guard<std::mutex> l (lock); status = msg.isNotEmpty() ? msg : "!" + (err.isNotEmpty() ? err : String ("Failed.")); }
                busy = false;
                MessageManager::callAsync ([sp = self] { if (sp != nullptr) sp->repaint(); });
            });
            repaint();
        }

        void click (const String& id)
        {
            if (id == "pickProject")
                browse ("REAPER project", "*.rpp", false, project.existsAsFile() ? project.getParentDirectory() : defaultProjectFolder(), [this] (const File& f) { chooseProject (f); });
            else if (id.startsWith ("recent")) { const int i = id.substring (6).getIntValue(); if (isPositiveAndBelow (i, recent.size())) chooseProject (recent[i]); }
            else if (id == "export")
            {
                const File dir (prefs().getValue ("exportFolder", File::getSpecialLocation (File::userDesktopDirectory).getFullPathName()));
                browse ("Save the session", String ("*") + kExtension, false, dir.getChildFile (project.getFileNameWithoutExtension() + kExtension), [this] (const File& f) { runExport (f); }, true);
            }
            else if (id == "pickPackage")
                browse ("Session file", String ("*") + kExtension, false, package.existsAsFile() ? package.getParentDirectory() : File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Downloads"), [this] (const File& f) { choosePackage (f); });
            else if (id == "pickProjFolder") browse ("Folder for the project", {}, true, projFolder, [this] (const File& f) { projFolder = f; prefs().setValue ("projectFolder", f.getFullPathName()); repaint(); });
            else if (id == "pickNam") browse ("NAM captures folder", {}, true, namFolder, [this] (const File& f) { namFolder = f; prefs().setValue ("namFolder", f.getFullPathName()); repaint(); });
            else if (id == "pickIr") browse ("IR folder", {}, true, irFolder, [this] (const File& f) { irFolder = f; prefs().setValue ("irFolder", f.getFullPathName()); repaint(); });
            else if (id == "clearProject") { project = File(); expOk = false; expError = {}; expSum = {}; recent = recentReaperProjects (6); }
            else if (id == "clearPackage") { package = File(); impOk = false; impError = {}; impSum = {}; versions.clear(); missingPlugins = 0; }
            else if (id == "includeMedia") { includeMedia = ! includeMedia; prefs().setValue ("includeMedia", includeMedia); }
            else if (id.startsWith ("allWarnings"))
                AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Session",
                                                  (id.endsWith ("Exp") ? expSum.warnings : impSum.warnings).joinIntoString ("\n"));
            else if (id == "getPlugins")
            {
                if (onOpenPlugins) onOpenPlugins();
                else URL ("https://github.com/Nine-Hands-Dsp/Backline/releases/latest").launchInDefaultBrowser();
                return;
            }
            else if (id == "presets") { addPresets = ! addPresets; prefs().setValue ("presets", addPresets); }
            else if (id == "openReaper") { openReaper = ! openReaper; prefs().setValue ("openReaper", openReaper); }
            else if (id == "import") runImport();
            else if (id == "appUpdate") { if (onUpdate) onUpdate(); return; }
            else if (id == "cancel") stop = true;
            else if (id == "close") { if (onClose) onClose(); return; }
            else if (id == "showProject") lastProject.revealToUser();
            else if (id == "openProject") lastProject.startAsProcess();
            else if (id == "showPackage") lastPackage.revealToUser();
            prefs().saveIfNeeded();
            repaint();
        }

        bool keyPressed (const KeyPress& k) override
        {
            if (k == KeyPress::escapeKey && busy) { stop = true; return true; }
            return false;
        }

        //------------------------------------------------------------------ souris
        void mouseMove (const MouseEvent& e) override
        {
            const auto h = hit (e.position);
            if (h != hot) { hot = h; repaint(); }
            setMouseCursor (h.isNotEmpty() ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
        }
        void mouseExit (const MouseEvent&) override { if (hot.isNotEmpty()) { hot = {}; repaint(); } }
        void mouseUp (const MouseEvent& e) override { const auto h = hit (e.position); if (h.isNotEmpty() && h == hit (e.mouseDownPosition)) click (h); }

        void timerCallback() override
        {
            // pied redessine seulement quand son contenu change (pas de scintillement)
            String key;
            {
                std::lock_guard<std::mutex> l (lock);
                key << (busy ? "1" : "0") << stepText << "|" << status << "|" << roundToInt (prog.load() * 200.0f);
            }
            if (key != footerKey) { footerKey = key; repaint (0, getHeight() - footerH, getWidth(), footerH); }
            // projet enregistre de nouveau dans REAPER : nouvelle analyse (toutes les secondes)
            if (++tick % 20 == 0 && ! busy && project.existsAsFile() && project.getLastModificationTime() != analysedAt)
                chooseProject (project);
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SessionView)
    };
}
