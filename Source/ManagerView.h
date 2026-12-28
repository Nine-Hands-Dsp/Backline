#pragma once
#include "Catalog.h"
#include "NineHandsMenu.h"
#include "SessionView.h"
#include <deque>
#include <thread>

//==============================================================================
// Fenetre de Backline, au style du catalogue de firmwares de FM-9 :
// fiches par famille, filtres (etat + type), installation / mise a jour une par une ou toutes d'un coup.
//==============================================================================
namespace pm
{
    using namespace juce;
    using namespace NineHandsMenu;

    // tailles en points (comme la maquette), police Poppins integree
    inline Font pf (const Typeface::Ptr& tf, float h) { return tf != nullptr ? Font (FontOptions (tf).withPointHeight (h)) : Font (FontOptions().withPointHeight (h)); }

    const Colour kOrange (0xffffa726), kRed (0xffff5a52), kGreen (0xff4ccf78), kInk (0xff0b1520);

    //------------------------------------------------------------------ icones
    namespace Ico
    {
        inline Path svg (const char* d, bool evenOdd = false) { auto p = Drawable::parseSVGPath (d); p.setUsingNonZeroWinding (! evenOdd); return p; }
        inline void place (Graphics& g, const Path& p, Rectangle<float> r, Colour c, float stroke, bool fill = false)
        {
            auto q = p; q.applyTransform (AffineTransform::scale (r.getWidth() / 24.0f, r.getHeight() / 24.0f).translated (r.getX(), r.getY()));
            g.setColour (c);
            if (fill) g.fillPath (q);
            else g.strokePath (q, PathStrokeType (stroke * r.getWidth() / 24.0f, PathStrokeType::curved, PathStrokeType::rounded));
        }
        // guitare, faders (studio), clavier (instrument) : memes icones que la page de telechargement
        inline void type (Graphics& g, const String& t, Rectangle<float> r, Colour c)
        {
            if (t == "studio")
            {
                place (g, svg ("M6 3v18M12 3v18M18 3v18"), r, c, 1.8f);
                const Path caps = svg ("M3.5 13h5v3h-5zM9.5 6h5v3h-5zM15.5 10h5v3h-5z");
                place (g, caps, r, Colours::black, 0, true);
                place (g, caps, r, c, 1.8f);
            }
            else if (t == "instrument")
                place (g, svg ("M4 5h16a1.5 1.5 0 0 1 1.5 1.5v11a1.5 1.5 0 0 1-1.5 1.5H4a1.5 1.5 0 0 1-1.5-1.5v-11A1.5 1.5 0 0 1 4 5zM5.6 5h2.6v9h-2.6zM10.7 5h2.6v9h-2.6zM15.8 5h2.6v9h-2.6zM6.8 14h.9v5h-.9zM11.55 14h.9v5h-.9zM16.3 14h.9v5h-.9z", true), r, c, 0, true);
            else
                place (g, svg ("M9 2.5h6l1 9-1.5 2h-5L8 11.5zM10.5 13.5v8M13.5 13.5v8M8.3 4.5H6.5M8.5 7H6.7M8.8 9.5H7M15.7 4.5h1.8M15.5 7h1.8M15.2 9.5H17"), r, c, 1.8f);
        }
        inline void arrow (Graphics& g, Point<float> c, float r, Colour col, bool filled)
        {
            if (filled) { g.setColour (col); g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r); }
            Path p;
            p.startNewSubPath (c.x, c.y - r * 0.5f); p.lineTo (c.x, c.y + r * 0.41f);
            p.startNewSubPath (c.x - r * 0.38f, c.y + 0.05f * r); p.lineTo (c.x, c.y + 0.43f * r); p.lineTo (c.x + 0.38f * r, c.y + 0.05f * r);
            g.setColour (filled ? kBg : col);
            g.strokePath (p, PathStrokeType (r * 0.18f, PathStrokeType::curved, PathStrokeType::rounded));
        }
        inline void check (Graphics& g, Point<float> c, float r, bool on)
        {
            if (on) { g.setColour (kGreen); g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r); }
            else { g.setColour (kFaint); g.drawEllipse (c.x - r + 0.7f, c.y - r + 0.7f, 2 * r - 1.4f, 2 * r - 1.4f, 1.4f); }
            Path p; p.startNewSubPath (c.x - 0.41f * r, c.y + 0.03f * r); p.lineTo (c.x - 0.14f * r, c.y + 0.3f * r); p.lineTo (c.x + 0.41f * r, c.y - 0.26f * r);
            g.setColour (on ? kBg : kFaint);
            g.strokePath (p, PathStrokeType (r * 0.18f, PathStrokeType::curved, PathStrokeType::rounded));
        }
        inline void trash (Graphics& g, Point<float> c, float r, Colour col)
        {
            place (g, svg ("M5.4 7.2h13.2M9.6 7.2V5.2h4.8v2M7.2 7.2l1 12h7.6l1-12M10.3 10.3v6M13.7 10.3v6"), Rectangle<float> (2 * r, 2 * r).withCentre (c), col, 1.8f);
        }
        inline void ring (Graphics& g, Point<float> c, float r, float f, Colour col)
        {
            g.setColour (kFaint); g.drawEllipse (c.x - r, c.y - r, 2 * r, 2 * r, 2.0f);
            Path a; a.addCentredArc (c.x, c.y, r, r, 0, 0, MathConstants<float>::twoPi * jlimit (0.02f, 1.0f, f), true);
            g.setColour (col); g.strokePath (a, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
        }
        inline void star (Graphics& g, Rectangle<float> r, bool on, bool hot)
        {
            g.setColour (Colours::black.withAlpha (on || hot ? 0.55f : 0.45f)); g.fillEllipse (r);
            Path st; st.addStar (r.getCentre(), 5, r.getWidth() * 0.15f, r.getWidth() * 0.33f, 0.0f);
            const Colour gold (0xffffc83d);
            if (on) { g.setColour (gold); g.fillPath (st); }
            else { g.setColour (hot ? gold : Colours::white.withAlpha (0.85f)); g.strokePath (st, PathStrokeType (1.2f, PathStrokeType::curved, PathStrokeType::rounded)); }
        }
        inline void folder (Graphics& g, Rectangle<float> r, Colour c)
        {
            place (g, svg ("M1.5 3.75A2.25 2.25 0 0 1 3.75 1.5h4.8l2.4 2.7h9.3a2.25 2.25 0 0 1 2.25 2.25v10.8a2.25 2.25 0 0 1-2.25 2.25H3.75a2.25 2.25 0 0 1-2.25-2.25z"), r, c, 2.0f);
        }
        inline void search (Graphics& g, Rectangle<float> r, Colour c)
        {
            place (g, svg ("M10.2 3a7.2 7.2 0 1 1 0 14.4a7.2 7.2 0 1 1 0-14.4zM15.6 15.6l6 6"), r, c, 2.1f);
        }
    }

    //------------------------------------------------------------------ boite de dialogue au style de l'application
    struct Dialog : public Component
    {
        String title, text; StringArray buttons; int primary = -1, danger = -1;
        std::function<void (int)> onChoice;      // index du bouton, -1 = fermee
        Fonts f; int hot = -1;

        Rectangle<float> box() const { return Rectangle<float> (500.0f, 210.0f).withCentre (getLocalBounds().toFloat().getCentre()); }
        Rectangle<float> button (int i) const
        {
            auto b = box().reduced (22.0f).removeFromBottom (36.0f);
            float x = b.getRight();
            for (int k = buttons.size() - 1; k >= 0; --k)
            {
                const float w = GlyphArrangement::getStringWidth (pf (f.med, 13.5f), buttons[k]) + 34.0f;
                x -= w;
                if (k == i) return { x, b.getY(), w, b.getHeight() };
                x -= 10.0f;
            }
            return {};
        }
        void paint (Graphics& g) override
        {
            g.fillAll (Colours::black.withAlpha (0.55f));
            const auto b = box();
            g.setColour (kBg); g.fillRoundedRectangle (b, 12.0f);
            g.setColour (kBorder); g.drawRoundedRectangle (b, 12.0f, 1.0f);
            auto r = b.reduced (24.0f, 20.0f);
            g.setColour (kText); g.setFont (pf (f.bold, 18.0f));
            g.drawText (title, r.removeFromTop (28.0f), Justification::centredLeft, true);
            g.setColour (kDim); g.setFont (pf (f.reg, 13.0f));
            g.drawFittedText (text, r.withTrimmedTop (8.0f).withTrimmedBottom (46.0f).toNearestInt(), Justification::topLeft, 5, 1.0f);
            for (int i = 0; i < buttons.size(); ++i)
            {
                const auto br = button (i);
                const bool pri = i == primary, dg = i == danger;
                const auto fill = dg ? kRed : pri ? kAccent : kHover;
                g.setColour (i == hot ? fill.brighter (0.12f) : fill); g.fillRoundedRectangle (br, 7.0f);
                if (! pri && ! dg) { g.setColour (kBorder); g.drawRoundedRectangle (br.reduced (0.5f), 7.0f, 1.0f); }
                g.setColour (pri || dg ? kInk : kText); g.setFont (pf (f.med, 13.5f));
                g.drawText (buttons[i], br, Justification::centred);
            }
        }
        int hit (Point<float> p) const { for (int i = 0; i < buttons.size(); ++i) if (button (i).contains (p)) return i; return -1; }
        void mouseMove (const MouseEvent& e) override { const int h = hit (e.position); if (h != hot) { hot = h; setMouseCursor (h >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor); repaint(); } }
        void mouseUp (const MouseEvent& e) override
        {
            const int h = hit (e.position);
            if (h < 0 && box().contains (e.position)) return;
            auto cb = onChoice; const int choice = h;
            MessageManager::callAsync ([cb, choice] { if (cb) cb (choice); });
        }
    };

    //------------------------------------------------------------------ liste des serveurs (adresses cochees essayees dans l'ordre)
    struct ServerDialog : public Component
    {
        Array<ServerEntry> list;
        std::function<void (bool)> onClose;      // true = OK (liste a enregistrer)
        Fonts f; TextEditor input;
        String hint;                             // message sous la liste (erreur de saisie)
        int hot = -1;                            // 0..n-1 case, 100+i corbeille, 200 Add, 300 Default, 301 Cancel, 302 OK
        static constexpr float rowH = 40.0f, boxW = 560.0f;

        ServerDialog()
        {
            input.setTextToShowWhenEmpty ("http://... or \\\\NAS\\web\\backline", kFaint);
            input.setIndents (12, 0);
            input.setJustification (Justification::centredLeft);
            input.setColour (TextEditor::backgroundColourId, Colours::transparentBlack);
            input.setColour (TextEditor::outlineColourId, Colours::transparentBlack);
            input.setColour (TextEditor::focusedOutlineColourId, Colours::transparentBlack);
            input.setColour (TextEditor::textColourId, kText);
            input.setColour (TextEditor::highlightColourId, kAccent.withAlpha (0.35f));
            input.setColour (CaretComponent::caretColourId, kAccent);
            input.onReturnKey = [this] { add(); };
            input.onEscapeKey = [this] { close (false); };
            input.onTextChange = [this] { if (hint.isNotEmpty()) { hint = {}; repaint(); } };
            addAndMakeVisible (input);
        }
        void setFonts (const Fonts& fo) { f = fo; input.setFont (pf (f.reg, 13.0f)); }

        Rectangle<float> box() const
        {
            const float h = 150.0f + rowH * (float) jmax (1, list.size()) + 62.0f + 62.0f;
            return Rectangle<float> (boxW, h).withCentre (getLocalBounds().toFloat().getCentre());
        }
        Rectangle<float> listArea() const { return box().reduced (24.0f, 0).withTrimmedTop (104.0f).withHeight (rowH * (float) jmax (1, list.size())); }
        Rectangle<float> row (int i) const { return listArea().withY (listArea().getY() + rowH * (float) i).withHeight (rowH); }
        Rectangle<float> check (int i) const { auto r = row (i); return Rectangle<float> (30.0f, rowH).withPosition (r.getX() + 4.0f, r.getY()); }
        Rectangle<float> trash (int i) const { auto r = row (i); return Rectangle<float> (34.0f, rowH).withPosition (r.getRight() - 36.0f, r.getY()); }
        Rectangle<float> inputArea() const { auto b = listArea(); return Rectangle<float> (b.getWidth() - 96.0f, 34.0f).withPosition (b.getX(), b.getBottom() + 18.0f); }
        Rectangle<float> addBtn() const { auto r = inputArea(); return Rectangle<float> (86.0f, 34.0f).withPosition (r.getRight() + 10.0f, r.getY()); }
        Rectangle<float> footBtn (int k) const      // 0 Default (a gauche), 1 Cancel, 2 OK (a droite)
        {
            auto b = box().reduced (24.0f, 20.0f).removeFromBottom (36.0f);
            if (k == 0) return b.removeFromLeft (96.0f);
            const auto ok = b.removeFromRight (86.0f);
            if (k == 2) return ok;
            b.removeFromRight (10.0f);
            return b.removeFromRight (96.0f);
        }

        static String tagFor (const String& u)
        {
            if (u.contains ("100.") || u.containsIgnoreCase (".ts.net")) return "Tailscale";
            if (u.contains ("192.168.") || u.containsIgnoreCase ("wigastation")) return "Home network";
            if (u.startsWith ("\\\\")) return "Network folder";
            return {};
        }

        void resized() override { input.setBounds (inputArea().reduced (2.0f).toNearestInt()); }

        void paint (Graphics& g) override
        {
            g.fillAll (Colours::black.withAlpha (0.55f));
            const auto b = box();
            g.setColour (kBg); g.fillRoundedRectangle (b, 12.0f);
            g.setColour (kBorder); g.drawRoundedRectangle (b, 12.0f, 1.0f);
            auto r = b.reduced (24.0f, 20.0f);
            g.setColour (kText); g.setFont (pf (f.bold, 18.0f));
            g.drawText ("Backline servers", r.removeFromTop (28.0f), Justification::centredLeft, true);
            g.setColour (kDim); g.setFont (pf (f.reg, 13.0f));
            g.drawFittedText ("Backline tries the checked addresses from top to bottom and uses the first one that answers. "
                              "Web address (http://...) or network folder (\\\\NAS\\web\\backline).",
                              r.withTrimmedTop (6.0f).withHeight (44.0f).toNearestInt(), Justification::topLeft, 3, 1.0f);

            const auto la = listArea();
            g.setColour (Colour (0xff0f1318)); g.fillRoundedRectangle (la.expanded (0, 2.0f), 8.0f);
            g.setColour (kBorder); g.drawRoundedRectangle (la.expanded (0, 2.0f), 8.0f, 1.0f);
            if (list.isEmpty())
            {
                g.setColour (kFaint); g.setFont (pf (f.reg, 13.0f));
                g.drawText ("No address: add one below.", la, Justification::centred);
            }
            for (int i = 0; i < list.size(); ++i)
            {
                const auto rr = row (i);
                if (i > 0) { g.setColour (kSep); g.drawHorizontalLine ((int) rr.getY(), rr.getX() + 12.0f, rr.getRight() - 12.0f); }
                if (hot == i || hot == 100 + i) { g.setColour (kHover); g.fillRect (rr.reduced (1.0f, 1.0f)); }
                const auto& e = list.getReference (i);
                Ico::check (g, check (i).getCentre(), 9.0f, e.on);
                g.setColour (Colour (0xff5d6675)); g.setFont (pf (f.med, 11.0f));
                g.drawText (String (i + 1), Rectangle<float> (16.0f, rowH).withPosition (check (i).getRight() + 2.0f, rr.getY()), Justification::centred);
                const auto tag = tagFor (e.url);
                auto tr = rr.withTrimmedLeft (check (i).getRight() - rr.getX() + 24.0f).withTrimmedRight (44.0f);
                if (tag.isNotEmpty())
                {
                    const float tw = GlyphArrangement::getStringWidth (pf (f.med, 11.0f), tag) + 18.0f;
                    const auto pill = Rectangle<float> (tw, 20.0f).withPosition (tr.getRight() - tw, rr.getCentreY() - 10.0f);
                    g.setColour (kAccent.withAlpha (e.on ? 0.16f : 0.07f)); g.fillRoundedRectangle (pill, 10.0f);
                    g.setColour (e.on ? kAccent : kDim); g.setFont (pf (f.med, 11.0f));
                    g.drawText (tag, pill, Justification::centred);
                    tr.removeFromRight (tw + 8.0f);
                }
                g.setColour (e.on ? kText : kDim); g.setFont (pf (f.reg, 13.5f));
                g.drawText (e.url, tr, Justification::centredLeft, true);
                Ico::trash (g, trash (i).getCentre(), 8.5f, hot == 100 + i ? Colour (0xffff7a73) : kDim);
            }

            const auto ia = inputArea();
            g.setColour (kHover); g.fillRoundedRectangle (ia, 7.0f);
            g.setColour (input.hasKeyboardFocus (true) ? kAccent : kBorder); g.drawRoundedRectangle (ia.reduced (0.5f), 7.0f, 1.0f);
            drawButton (g, addBtn(), "+ Add", hot == 200, false);
            if (hint.isNotEmpty())
            {
                g.setColour (Colour (0xffff8a80)); g.setFont (pf (f.reg, 12.0f));
                g.drawText (hint, ia.translated (0, 38.0f).withHeight (18.0f), Justification::centredLeft, true);
            }
            drawButton (g, footBtn (0), "Default", hot == 300, false);
            drawButton (g, footBtn (1), "Cancel", hot == 301, false);
            drawButton (g, footBtn (2), "OK", hot == 302, true);
        }
        void drawButton (Graphics& g, Rectangle<float> br, const String& t, bool h, bool pri)
        {
            const auto fill = pri ? kAccent : kHover;
            g.setColour (h ? fill.brighter (0.12f) : fill); g.fillRoundedRectangle (br, 7.0f);
            if (! pri) { g.setColour (kBorder); g.drawRoundedRectangle (br.reduced (0.5f), 7.0f, 1.0f); }
            g.setColour (pri ? kInk : kText); g.setFont (pf (f.med, 13.5f));
            g.drawText (t, br, Justification::centred);
        }

        int hit (Point<float> p) const
        {
            for (int i = 0; i < list.size(); ++i)
            {
                if (trash (i).contains (p)) return 100 + i;
                if (row (i).contains (p)) return i;          // toute la ligne coche / decoche
            }
            if (addBtn().contains (p)) return 200;
            for (int k = 0; k < 3; ++k) if (footBtn (k).contains (p)) return 300 + k;
            return -1;
        }
        void mouseMove (const MouseEvent& e) override
        {
            const int h = hit (e.position);
            if (h != hot) { hot = h; setMouseCursor (h >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor); repaint(); }
        }
        void mouseExit (const MouseEvent&) override { if (hot != -1) { hot = -1; repaint(); } }
        void mouseUp (const MouseEvent& e) override
        {
            const int h = hit (e.position);
            if (h < 0) { if (! box().contains (e.position)) close (false); return; }
            if (h < 100) list.getReference (h).on = ! list.getReference (h).on;
            else if (h < 200) list.remove (h - 100);
            else if (h == 200) { add(); return; }
            else if (h == 300) list = defaultServerList();
            else if (h == 301) { close (false); return; }
            else if (h == 302) { close (true); return; }
            hot = -1; resized(); repaint();
        }
        void add()
        {
            auto u = cleanServer (input.getText());
            if (u.isEmpty()) { input.grabKeyboardFocus(); return; }
            if (! u.startsWithIgnoreCase ("http://") && ! u.startsWithIgnoreCase ("https://") && ! u.startsWith ("\\\\"))
                u = "http://" + u;                                   // "192.168.1.142/backline" -> web
            for (auto& e : list) if (e.url.equalsIgnoreCase (u)) { hint = "This address is already in the list."; repaint(); return; }
            list.add ({ u, true });
            input.clear(); hint = {};
            resized(); repaint();
        }
        void close (bool ok)
        {
            if (ok && input.getText().trim().isNotEmpty()) add();   // adresse tapee mais pas encore ajoutee
            auto cb = onClose;
            MessageManager::callAsync ([cb, ok] { if (cb) cb (ok); });
        }
    };

    //==============================================================================
    // defilement a la molette tres fluide : la molette fixe une cible, la vue la rejoint en douceur a chaque image
    class SmoothViewport : public Viewport
    {
    public:
        SmoothViewport() : vblank (this, [this] (double t) { step (t); }) {}

        void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
        {
            if (getViewedComponent() == nullptr) return;
            const double maxY = jmax (0, getViewedComponent()->getHeight() - getViewHeight());
            if (! animating) { target = pos = (double) getViewPositionY(); }
            const float d = std::abs (w.deltaY) > 0.0f ? w.deltaY : w.deltaX;
            if (d == 0.0f) return;
            // pave tactile : deplacement direct (il est deja fluide) ; molette : pas genereux et anime
            const double px = w.isSmooth ? d * 600.0 : d * 340.0 * (w.isReversed ? -1.0 : 1.0);
            target = jlimit (0.0, maxY, target - px);
            if (w.isSmooth) { pos = target; setViewPosition (getViewPositionX(), roundToInt (pos)); return; }
            animating = true; lastT = 0.0;
            ignoreUnused (e);
        }
        void visibleAreaChanged (const Rectangle<int>& r) override
        {
            Viewport::visibleAreaChanged (r);
            if (! animating) target = pos = (double) r.getY();        // barre de defilement, clavier...
        }

    private:
        void step (double t)
        {
            if (! animating) return;
            const double dt = lastT > 0.0 ? jlimit (0.001, 0.05, t - lastT) : 1.0 / 60.0;
            lastT = t;
            const double k = 1.0 - std::exp (-dt * 16.0);           // rattrape ~95 % de l'ecart en 0,19 s, quelle que soit la frequence d'ecran
            pos += (target - pos) * k;
            if (std::abs (target - pos) < 0.5) { pos = target; animating = false; }
            setViewPosition (getViewPositionX(), roundToInt (pos));
        }
        VBlankAttachment vblank;
        double target = 0.0, pos = 0.0, lastT = 0.0;
        bool animating = false;
    };

    class ManagerView : public Component, private Timer
    {
    public:
        ManagerView()
        {
            int n = 0;
            if (auto* d = resource ("Poppins-Regular.ttf", n)) fo.reg = Typeface::createSystemTypefaceFor (d, (size_t) n);
            if (auto* d = resource ("Poppins-Medium.ttf", n)) fo.med = Typeface::createSystemTypefaceFor (d, (size_t) n);
            if (auto* d = resource ("Poppins-Bold.ttf", n)) fo.bold = Typeface::createSystemTypefaceFor (d, (size_t) n);
            if (auto* d = resource ("backline_logo_white.png", n)) logo = ImageFileFormat::loadFrom (d, (size_t) n);
            menuLnf.f = fo; menuLnf.textScale = 13.0f / 15.0f;

            cat.loadLocal();
            loadHistory();
            rebuildUpdates();
            folder = File (settings().getValue ("folder"));
            statusFilter = jlimit (0, 5, settings().getIntValue ("statusFilter", 0));
            typeFilter = jlimit (0, 3, settings().getIntValue ("typeFilter", 0));
            for (auto& s : StringArray::fromLines (dataDir().getChildFile ("Favorites.txt").loadFileAsString())) if (s.isNotEmpty()) favorites.add (s);

            search.setFont (pf (fo.reg, 13.0f));
            search.setTextToShowWhenEmpty ("Search plugins", kFaint);
            search.setIndents (38, 0);
            search.setJustification (Justification::centredLeft);
            search.setColour (TextEditor::backgroundColourId, Colours::transparentBlack);
            search.setColour (TextEditor::outlineColourId, Colours::transparentBlack);
            search.setColour (TextEditor::focusedOutlineColourId, Colours::transparentBlack);
            search.setColour (TextEditor::textColourId, kText);
            search.setColour (TextEditor::highlightColourId, kAccent.withAlpha (0.35f));
            search.setColour (CaretComponent::caretColourId, kAccent);
            search.onTextChange = [this] { layoutList(); viewport.setViewPosition (0, 0); repaint(); };
            search.onEscapeKey = [this] { search.clear(); layoutList(); repaint(); };
            addAndMakeVisible (search);

            addAndMakeVisible (viewport);
            viewport.setViewedComponent (&list, false);
            viewport.setScrollBarsShown (true, false);
            viewport.setScrollBarThickness (8);
            viewport.getVerticalScrollBar().setColour (ScrollBar::thumbColourId, kFaint);
            list.owner = this;

            // onglet Session : export / import de projets REAPER (code partage avec l'application Session)
            sessionView = std::make_unique<nhs::SessionView> (nhs::Fonts { fo.reg, fo.med, fo.bold }, false);
            sessionView->versionOf = [this] (const String& name)
            {
                for (auto& p : cat.plugins)
                    if (normalise (p.name) == normalise (name)) return p.isInstalled() ? (p.installedVersion.isNotEmpty() ? p.installedVersion : String ("?")) : String();
                return nhs::installedPluginVersion (name, folder);
            };
            sessionView->onClose = [] { JUCEApplication::getInstance()->systemRequestedQuit(); };
            sessionView->onOpenPlugins = [this] { setTab (0); };
            addChildComponent (*sessionView);
            tab = jlimit (0, 1, settings().getIntValue ("tab", 0));

            cleanAfterUpdate();
            if (JUCEApplicationBase::getCommandLineParameters().contains ("--after-update"))
                status = "Backline updated to v" APP_VERSION;
            setSize (1440, 900);
            setTab (tab);
            if (folder.getFullPathName().isNotEmpty()) { scan (cat, folder); refresh(); }
            else MessageManager::callAsync ([sp = SafePointer<ManagerView> (this)] { if (sp != nullptr) sp->askFolder (true); });
            startTimerHz (20);
        }

        ~ManagerView() override
        {
            stopFlag = true;
            if (checker.joinable()) checker.join();
            if (installer.joinable()) installer.join();
            if (updater.joinable()) updater.join();
            if (noticer.joinable()) noticer.join();
        }

        //------------------------------------------------------------------ dessin
        void paint (Graphics& g) override
        {
            g.fillAll (kBg);
            // logo NINE HANDS | DSP  BACKLINE (fichier de l'utilisateur)
            if (logo.isValid())
            {
                g.setImageResamplingQuality (Graphics::highResamplingQuality);
                g.drawImage (logo, logoRect(), RectanglePlacement::xLeft | RectanglePlacement::yMid);
            }

            drawTabs (g);
            if (tab == 1) return;           // onglet Session : la vue Session dessine le reste

            // recherche
            const auto sr = searchRect().toFloat();
            g.setColour (kHover); g.fillRoundedRectangle (sr, 7.0f);
            g.setColour (search.hasKeyboardFocus (true) ? kAccent : kBorder); g.drawRoundedRectangle (sr.reduced (0.5f), 7.0f, 1.0f);
            Ico::search (g, Rectangle<float> (17.0f, 17.0f).withPosition (sr.getX() + 12.0f, sr.getCentreY() - 8.5f), search.hasKeyboardFocus (true) ? kAccent : kDim);

            // filtres
            drawSegments (g, statusSegs(), statusFilter, true);
            drawSegments (g, typeSegs(), typeFilter, false);

            // dossier
            const auto fr = folderRect().toFloat();
            g.setColour (kHover); g.fillRoundedRectangle (fr, 7.0f);
            g.setColour (kBorder); g.drawRoundedRectangle (fr.reduced (0.5f), 7.0f, 1.0f);
            Ico::folder (g, Rectangle<float> (16.0f, 16.0f).withPosition (fr.getX() + 11.0f, fr.getCentreY() - 8.0f), kAccent);
            const auto cr = changeRect().toFloat();
            g.setColour (hotHeader == 100 ? kHover.brighter (0.15f) : Colour (0xff232a34)); g.fillRoundedRectangle (cr, 11.0f);
            g.setColour (hotHeader == 100 ? kAccent.withAlpha (0.6f) : kBorder); g.drawRoundedRectangle (cr.reduced (0.5f), 11.0f, 1.0f);
            g.setColour (kText); g.setFont (pf (fo.reg, 11.5f)); g.drawText ("Change folder...", cr, Justification::centred);
            g.setFont (pf (fo.reg, 12.5f)); g.setColour (folder.isDirectory() ? kText : kOrange);
            g.drawText (folder.getFullPathName().isEmpty() ? String ("No folder selected") : folder.getFullPathName(),
                        Rectangle<float> (fr.getX() + 36.0f, fr.getY(), cr.getX() - fr.getX() - 44.0f, fr.getHeight()), Justification::centredLeft, true);

            // resume
            int inst = 0; for (auto& p : cat.plugins) inst += p.isInstalled() ? 1 : 0;
            const auto ts = typeSegs();
            const float sx = ts.back().second.getRight() + 14.0f;
            g.setColour (kDim); g.setFont (pf (fo.reg, 13.0f));
            g.drawText (String (inst) + " installed / " + String ((int) cat.plugins.size()), Rectangle<float> (sx, (float) row2Y, 200.0f, 30.0f), Justification::centredLeft);

            // systeme (masque si la place manque)
            const auto osr = osRect().toFloat();
            if (osr.getX() > sx + GlyphArrangement::getStringWidth (pf (fo.reg, 13.0f), String (inst) + " installed / " + String ((int) cat.plugins.size())) + 16.0f)
            {
            g.setColour (kAccent); g.drawRoundedRectangle (osr.reduced (0.5f), 12.0f, 1.0f);
            g.setFont (pf (fo.reg, 11.5f));
            g.drawText (String (isMac ? "macOS" : "Windows") + "  -  VST3", osr, Justification::centred);
            }

            // pied
            g.setColour (kSep); g.fillRect (0, getHeight() - footerH, getWidth(), 1);
            drawFooter (g);
        }

        void resized() override
        {
            if (sessionView != nullptr) sessionView->setBounds (getLocalBounds().withTrimmedTop (listTop - 6));
            search.setBounds (searchRect().reduced (2));
            viewport.setBounds (getLocalBounds().withTrimmedTop (listTop).withTrimmedBottom (footerH).withTrimmedLeft (margin).withTrimmedRight (6));
            layoutList();
            if (serverDialog != nullptr) serverDialog->setBounds (getLocalBounds());
        }

        void useFolder (const File& f) { dialog.reset(); setFolder (f); }      // tests
        void testNotices() { settings().setValue ("noticesFolder", noticesFolder().getFullPathName()); updateNotices(); }
        void testInstall (const String& repo) { for (int i = 0; i < (int) cat.plugins.size(); ++i) if (cat.plugins[(size_t) i].repo == repo) enqueue ({ i }); }

    private:
        friend struct List;
        static constexpr int margin = 18, row2Y = 76, listTop = 116, footerH = 62;

        Fonts fo; Image logo;
        NineHandsMenu::MenuLnf menuLnf;
        Catalog cat;
        File folder;
        int statusFilter = 0, typeFilter = 0;
        StringArray favorites;
        TextEditor search;
        SmoothViewport viewport;

        //------------------------------------------------------------------ rubrique Updated : historique des mises a jour
        struct UpdEntry { int plugin = -1; bool notice = false; Time when; String from, to; };
        std::vector<UpdEntry> updates;                                       // plus recentes d'abord
        std::map<String, std::vector<Net::GhRelease>> ghHistory;             // Releases GitHub par plugin (flux Atom)

        static File historyFile() { return dataDir().getChildFile ("ReleaseHistory.json"); }
        static File noticeHistoryFile() { return dataDir().getChildFile ("NoticeHistory.json"); }
        void loadHistory()
        {
            ghHistory.clear();
            auto j = JSON::parse (historyFile().loadFileAsString());
            if (auto* o = j.getDynamicObject())
                for (auto& kv : o->getProperties())
                    if (auto* arr = kv.value.getArray())
                    {
                        std::vector<Net::GhRelease> v;
                        for (auto& e : *arr) v.push_back ({ e["tag"].toString(), Time ((int64) e["t"]) });
                        ghHistory[kv.name.toString()] = v;
                    }
        }
        void saveHistory() const
        {
            auto* o = new DynamicObject();
            for (auto& [k, v] : ghHistory)
            {
                Array<var> arr;
                for (auto& r : v) { auto* e = new DynamicObject(); e->setProperty ("tag", r.tag); e->setProperty ("t", r.when.toMilliseconds()); arr.add (var (e)); }
                o->setProperty (k, arr);
            }
            historyFile().replaceWithText (JSON::toString (var (o)));
        }
        // version du plugin a une date donnee (derniere Release GitHub publiee avant), sinon version actuelle
        String versionAt (const Plugin& p, Time t) const
        {
            if (auto it = ghHistory.find (p.repo); it != ghHistory.end())
            {
                String best; Time bt;
                for (auto& r : it->second) if (r.when <= t && (best.isEmpty() || r.when > bt)) { best = cleanVersion (URL::removeEscapeChars (r.tag)); bt = r.when; }
                if (best.isNotEmpty()) return best;
            }
            return p.latestVersion();
        }
        static Time fromStamp (const String& maj)                            // notice_maj : AAAAMMJJhhmmss-taille (heure locale)
        {
            const auto d = maj.upToFirstOccurrenceOf ("-", false, false);
            if (d.length() < 14) return {};
            return Time (d.substring (0, 4).getIntValue(), d.substring (4, 6).getIntValue() - 1, d.substring (6, 8).getIntValue(),
                         d.substring (8, 10).getIntValue(), d.substring (10, 12).getIntValue(), d.substring (12, 14).getIntValue(), 0, true);
        }
        // nouvelle notice vue sur le serveur : on la note avec la version du plugin a cette date
        void recordNotices()
        {
            auto j = JSON::parse (noticeHistoryFile().loadFileAsString());
            if (! j.isObject()) j = var (new DynamicObject());
            bool changed = false;
            for (auto& p : cat.plugins)
            {
                if (p.noticeMaj.isEmpty()) continue;
                auto arr = j[Identifier (p.repo)];
                if (! arr.isArray()) arr = Array<var>();
                auto* a = arr.getArray();
                if (a->size() > 0 && (*a)[a->size() - 1]["maj"].toString() == p.noticeMaj) continue;
                auto* e = new DynamicObject();
                e->setProperty ("maj", p.noticeMaj);
                e->setProperty ("v", versionAt (p, fromStamp (p.noticeMaj)));
                a->add (var (e));
                while (a->size() > 30) a->remove (0);
                j.getDynamicObject()->setProperty (Identifier (p.repo), arr);
                changed = true;
            }
            if (changed) noticeHistoryFile().replaceWithText (JSON::toString (j));
        }
        static String dayKey (Time t) { return t.formatted ("%Y-%m-%d"); }
        void rebuildUpdates()
        {
            updates.clear();
            const auto nj = JSON::parse (noticeHistoryFile().loadFileAsString());
            for (int i = 0; i < (int) cat.plugins.size(); ++i)
            {
                const auto& p = cat.plugins[(size_t) i];
                // VST3 : une ligne par jour (la derniere version du jour), depuis la version d'avant ce jour-la
                std::vector<Net::GhRelease> rel;
                if (auto it = ghHistory.find (p.repo); it != ghHistory.end()) rel = it->second;
                std::sort (rel.begin(), rel.end(), [] (auto& a, auto& b) { return a.when < b.when; });
                if (rel.empty() && p.released.isNotEmpty())
                    rel.push_back ({ p.catalogVersion, Time::fromISO8601 (p.released) });
                for (size_t k = 0; k < rel.size(); ++k)
                {
                    if (k + 1 < rel.size() && dayKey (rel[k + 1].when) == dayKey (rel[k].when)) continue;   // pas la derniere du jour
                    size_t first = k; while (first > 0 && dayKey (rel[first - 1].when) == dayKey (rel[k].when)) --first;
                    UpdEntry e; e.plugin = i; e.when = rel[k].when;
                    e.to = cleanVersion (URL::removeEscapeChars (rel[k].tag));
                    if (first > 0) e.from = cleanVersion (URL::removeEscapeChars (rel[first - 1].tag));
                    updates.push_back (e);
                }
                // notices : idem, d'apres l'historique des notices vues sur le serveur
                if (auto* a = nj[Identifier (p.repo)].getArray())
                    for (int k = 0; k < a->size(); ++k)
                    {
                        const auto t = fromStamp ((*a)[k]["maj"].toString());
                        if (t.toMilliseconds() == 0) continue;
                        if (k + 1 < a->size() && dayKey (fromStamp ((*a)[k + 1]["maj"].toString())) == dayKey (t)) continue;
                        int first = k; while (first > 0 && dayKey (fromStamp ((*a)[first - 1]["maj"].toString())) == dayKey (t)) --first;
                        UpdEntry e; e.plugin = i; e.notice = true; e.when = t;
                        e.to = (*a)[k]["v"].toString();
                        if (first > 0) e.from = (*a)[first - 1]["v"].toString();
                        if (e.from == e.to) e.from = {};
                        updates.push_back (e);
                    }
            }
            std::sort (updates.begin(), updates.end(), [] (auto& a, auto& b) { return a.when > b.when; });
        }
        bool updVisible (const UpdEntry& u) const
        {
            const auto& p = cat.plugins[(size_t) u.plugin];
            return matchesType (p, typeFilter) && matchesSearch (p);
        }

        // verification GitHub
        std::thread checker;
        std::atomic<bool> stopFlag { false }, checking { false };
        Time checkedAt; String appLatest, appUrl;
        bool nasSeen = true;         // un NAS a repondu au dernier controle (sinon : tout vient de GitHub)
        int ghChecked = 0;           // VST3 dont la version GitHub a ete trouvee au dernier controle
        // mise a jour de l'application elle-meme
        std::thread updater;
        std::thread noticer;                                // telechargement de toutes les notices
        std::atomic<bool> noticesBusy { false };
        std::atomic<int> noticesDone { 0 }, noticesTotal { 0 };

        // notices : dossier memorise (modifiable), seules les notices nouvelles ou modifiees sont telechargees
        bool hasNoticesFolder() const { return settings().getValue ("noticesFolder").isNotEmpty(); }
        File noticesFolder() const
        {
            const File saved (settings().getValue ("noticesFolder"));
            if (saved.getFullPathName().isNotEmpty()) return saved;
            return File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("NINE HANDS DSP").getChildFile ("Notices");
        }
        static String noticeFileName (const String& rel)
        {
            auto name = rel.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false);
            name = URL::removeEscapeChars (name.upToFirstOccurrenceOf ("?", false, false));
            if (! name.endsWithIgnoreCase (".pdf")) name << ".pdf";
            return File::createLegalFileName (name);
        }
        // ce qui a deja ete telecharge : notice -> notice_maj
        static File noticesRecordFile() { return dataDir().getChildFile ("Notices.json"); }
        static var noticesRecord()
        {
            auto v = JSON::parse (noticesRecordFile().loadFileAsString());
            return v.isObject() ? v : var (new DynamicObject());
        }
        struct NoticeJob { String rel, maj; };
        std::vector<NoticeJob> pendingNotices() const
        {
            std::vector<NoticeJob> jobs;
            const auto dir = noticesFolder();
            const auto rec = noticesRecord();
            StringArray seen;
            for (auto& p : cat.plugins)
            {
                if (p.notice.isEmpty() || seen.contains (p.notice)) continue;
                seen.add (p.notice);
                const bool missing = ! dir.getChildFile (noticeFileName (p.notice)).existsAsFile();
                const bool changed = p.noticeMaj.isNotEmpty() && rec.getProperty (Identifier (p.notice), var()).toString() != p.noticeMaj;
                if (missing || changed) jobs.push_back ({ p.notice, p.noticeMaj });
            }
            return jobs;
        }

        // nombre de notices a mettre a jour (recalcule au plus toutes les 2 s : le pied est redessine souvent)
        mutable int noticeCount = 0;
        mutable uint32 noticeCountAt = 0;
        int pendingNoticeCount() const
        {
            const auto now = Time::getMillisecondCounter();
            if (noticeCountAt == 0 || now - noticeCountAt > 2000) { noticeCount = (int) pendingNotices().size(); noticeCountAt = now; }
            return noticeCount;
        }

        std::unique_ptr<FileChooser> noticesChooser;
        // choix du dossier des notices ; ensuite : telechargement si demande
        void chooseNoticesFolder (bool thenUpdate)
        {
            if (noticesBusy) return;
            noticesFolder().createDirectory();
            noticesChooser = std::make_unique<FileChooser> ("Choose the folder for the notices", noticesFolder());
            noticesChooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories,
                [sp = SafePointer<ManagerView> (this), thenUpdate] (const FileChooser& fc)
                {
                    if (sp == nullptr) return;
                    const auto dir = fc.getResult();
                    if (dir.getFullPathName().isEmpty()) return;          // annule
                    settings().setValue ("noticesFolder", dir.getFullPathName());
                    settings().saveIfNeeded();
                    sp->status = "Notices folder: " + dir.getFullPathName();
                    sp->noticeCountAt = 0;
                    if (thenUpdate) sp->updateNotices();
                    sp->repaint();
                });
        }

        // bouton Update notices : premiere fois -> choix du dossier, ensuite dossier memorise
        void updateNotices()
        {
            if (noticesBusy) return;
            if (! hasNoticesFolder()) { chooseNoticesFolder (true); return; }
            auto jobs = pendingNotices();
            if (jobs.empty()) { status = "All notices are up to date in " + noticesFolder().getFullPathName(); repaint(); return; }
            if (noticer.joinable()) noticer.join();
            const auto dir = noticesFolder();
            dir.createDirectory();
            noticesBusy = true; noticesDone = 0; noticesTotal = (int) jobs.size();
            status = "Updating the notices in " + dir.getFullPathName() + "...";
            repaint();
            SafePointer<ManagerView> self (this);
            noticer = std::thread ([this, self, jobs, dir]
            {
                int failed = 0;
                StringArray names;
                for (auto& j : jobs)
                {
                    if (stopFlag) return;
                    const auto dest = dir.getChildFile (noticeFileName (j.rel));
                    const auto tmp = dest.getSiblingFile (dest.getFileName() + ".part");
                    if (Net::serverFile (j.rel, tmp, 20000) && tmp.moveFileTo (dest))
                    {
                        names.add (dest.getFileNameWithoutExtension());
                        const String rel = j.rel, maj = j.maj;
                        MessageManager::callAsync ([rel, maj]          // memorise la version telechargee
                        {
                            auto rec = noticesRecord();
                            if (auto* o = rec.getDynamicObject()) o->setProperty (Identifier (rel), maj);
                            noticesRecordFile().replaceWithText (JSON::toString (rec));
                        });
                    }
                    else { tmp.deleteFile(); ++failed; }
                    ++noticesDone;
                    MessageManager::callAsync ([self] { if (self != nullptr) self->repaint(); });
                }
                MessageManager::callAsync ([self, failed, dir, names]
                {
                    if (self == nullptr) return;
                    self->noticesBusy = false;
                    self->noticeCountAt = 0;
                    const int ok = names.size();
                    self->status = (failed > 0 ? "!" : "") + String (ok) + " notice" + (ok > 1 ? "s" : "") + " updated"
                                 + (ok > 0 && ok <= 3 ? " (" + names.joinIntoString (", ") + ")" : String())
                                 + " in " + dir.getFullPathName()
                                 + (failed > 0 ? " - " + String (failed) + " not found on the server" : String());
                    self->repaint();
                });
            });
        }
        std::atomic<bool> appUpdating { false };
        std::atomic<float> appProgress { 0.0f };
        bool appUpdateFailed = false;
        // installation (file d'attente)
        std::thread installer;
        CriticalSection qLock;
        std::deque<Plugin> queue;
        String currentRepo;          // protege par qLock
        String current() const { const ScopedLock sl (qLock); return currentRepo; }
        int queuedCount() const { const ScopedLock sl (qLock); return (int) queue.size(); }
        std::atomic<float> progress { 0.0f };
        std::atomic<bool> installerRunning { false };
        String status;               // commence par ! : erreur
        std::unique_ptr<FileChooser> chooser;
        std::unique_ptr<Dialog> dialog;
        std::unique_ptr<ServerDialog> serverDialog;
        int hotHeader = -1;

        //------------------------------------------------------------------ geometrie de l'en-tete
        Rectangle<float> logoRect() const
        {
            const float w = 470.0f, h = logo.isValid() ? w * (float) logo.getHeight() / (float) logo.getWidth() : 23.0f;
            return { (float) margin + 2.0f, 35.0f - h * 0.5f, w, h };
        }
        using Seg = std::pair<String, Rectangle<float>>;
        std::vector<Seg> makeSegs (const StringArray& names, const Array<int>& counts, float x, float y, float h, bool icons) const
        {
            std::vector<Seg> out;
            const auto f1 = pf (fo.reg, 13.0f);
            x += 3.0f;
            for (int i = 0; i < names.size(); ++i)
            {
                const float w = GlyphArrangement::getStringWidth (f1, names[i]) + GlyphArrangement::getStringWidth (f1, String (counts[i])) + 27.0f
                              + (icons && i > 0 ? 21.0f : 0.0f);
                out.push_back ({ names[i] + "|" + String (counts[i]), { x, y + 3.0f, w, h - 6.0f } });
                x += w;
            }
            return out;
        }
        std::vector<Seg> statusSegs() const
        {
            const StringArray names { "All", "Installed", "Updates", "Not installed", "Updated", "New" };
            Array<int> c; for (int i = 0; i < 6; ++i) c.add (countStatus (i));
            auto s = makeSegs (names, c, 0, 18.0f, 34.0f, false);
            const float w = s.back().second.getRight() + 3.0f, x0 = (float) getWidth() - margin - w;
            for (auto& e : s) e.second.translate (x0, 0);
            return s;
        }
        std::vector<Seg> typeSegs() const
        {
            const StringArray names { "All types", "Guitar", "Studio", "Instrument" };
            Array<int> c; for (int i = 0; i < 4; ++i) c.add (countType (i));
            return makeSegs (names, c, (float) folderRect().getRight() + 14.0f, (float) row2Y, 30.0f, true);
        }
        Rectangle<int> searchRect() const
        {
            const auto s = statusSegs();
            const int right = (int) s.front().second.getX() - 3 - 14;
            return { jmax (margin + 500, right - 300), 18, jmin (300, right - margin - 500), 34 };
        }
        Rectangle<int> folderRect() const
        {
            const auto t = folder.getFullPathName().isEmpty() ? String ("No folder selected") : folder.getFullPathName();
            const int w = jlimit (260, 520, (int) GlyphArrangement::getStringWidth (pf (fo.reg, 12.5f), t) + 36 + 130);
            return { margin, row2Y, w, 30 };
        }
        Rectangle<int> changeRect() const { auto f = folderRect(); return { f.getRight() - 6 - 108, f.getY() + 4, 108, 22 }; }
        Rectangle<int> osRect() const { return { (int) tabsRect().getX() - 14 - 140, row2Y + 3, 140, 24 }; }

        //------------------------------------------------------------------ onglets Plugins / Session
        std::unique_ptr<nhs::SessionView> sessionView;
        int tab = 0;
        Rectangle<float> tabsRect() const { return { (float) getWidth() - margin - 214.0f, (float) row2Y, 214.0f, 30.0f }; }
        Rectangle<float> tabRect (int i) const { auto r = tabsRect().reduced (3.0f); return i == 0 ? r.removeFromLeft (r.getWidth() * 0.5f) : r.removeFromRight (r.getWidth() * 0.5f); }
        void drawTabs (Graphics& g)
        {
            const auto all = tabsRect();
            g.setColour (kHover); g.fillRoundedRectangle (all, 6.0f);
            g.setColour (kBorder); g.drawRoundedRectangle (all.reduced (0.5f), 6.0f, 1.0f);
            const char* names[] = { "Plugins", "Session" };
            for (int i = 0; i < 2; ++i)
            {
                const auto r = tabRect (i);
                const bool on = i == tab, hot = hotHeader == 400 + i;
                if (on) { g.setColour (kAccent); g.fillRoundedRectangle (r, 4.0f); }
                else if (hot) { g.setColour (kHover.brighter (0.12f)); g.fillRoundedRectangle (r, 4.0f); }
                const float iw = 15.0f, tw = GlyphArrangement::getStringWidth (pf (fo.med, 13.0f), names[i]);
                const float x = r.getCentreX() - (iw + 7.0f + tw) * 0.5f;
                const auto ic = on ? kInk : kDim;
                const auto ir = Rectangle<float> (iw, iw).withPosition (x, r.getCentreY() - iw * 0.5f);
                if (i == 0) Ico::type (g, "guitare", ir, ic);
                else nhs::ui::icon (g, nhs::ui::icoExport, ir, ic, 2.0f);
                g.setColour (on ? kInk : kText); g.setFont (pf (fo.med, 13.0f));
                g.drawText (names[i], Rectangle<float> (x + iw + 7.0f, r.getY(), tw + 4.0f, r.getHeight()), Justification::centredLeft, false);
            }
        }
        void setTab (int t)
        {
            tab = jlimit (0, 1, t);
            settings().setValue ("tab", tab); settings().saveIfNeeded();
            const bool s = tab == 1;
            sessionView->setVisible (s);
            search.setVisible (! s);
            viewport.setVisible (! s);
            if (s) sessionView->refreshPluginStatus();
            repaint();
        }

        void drawSegments (Graphics& g, const std::vector<Seg>& segs, int sel, bool updOrange)
        {
            auto all = segs.front().second.getUnion (segs.back().second).expanded (3.0f);
            g.setColour (kHover); g.fillRoundedRectangle (all, 6.0f);
            g.setColour (kBorder); g.drawRoundedRectangle (all.reduced (0.5f), 6.0f, 1.0f);
            const auto f1 = pf (fo.reg, 13.0f);
            for (int i = 0; i < (int) segs.size(); ++i)
            {
                const auto r = segs[(size_t) i].second;
                const bool on = i == sel;
                const auto nm = segs[(size_t) i].first.upToFirstOccurrenceOf ("|", false, false), cnt = segs[(size_t) i].first.fromFirstOccurrenceOf ("|", false, false);
                if (on) { g.setColour (kAccent); g.fillRoundedRectangle (r, 4.0f); }
                float x = r.getX() + 10.0f;
                if (! updOrange && i > 0)
                {
                    static const char* types[] = { "", "guitare", "studio", "instrument" };
                    Ico::type (g, types[i], Rectangle<float> (15.0f, 15.0f).withPosition (x, r.getCentreY() - 7.5f), on ? kInk : kDim);
                    x += 21.0f;
                }
                g.setFont (f1); g.setColour (on ? kInk : kText);
                const float wn = GlyphArrangement::getStringWidth (f1, nm);
                g.drawText (nm, Rectangle<float> (x, r.getY(), wn + 2.0f, r.getHeight()), Justification::centredLeft, false);
                g.setColour (on ? kInk.withAlpha (0.65f) : (updOrange && i == 2 && cnt != "0" ? kOrange : kDim));
                g.drawText (cnt, Rectangle<float> (x + wn + 7.0f, r.getY(), 40.0f, r.getHeight()), Justification::centredLeft, false);
            }
        }

        //------------------------------------------------------------------ pied
        struct Btn { String text; Rectangle<float> r; int id; Colour fill; bool on; };
        std::vector<Btn> footerButtons() const
        {
            const int nInst = (int) visibleWith ([] (const Plugin& p) { return ! p.isInstalled(); }).size();
            const int nUpd = (int) visibleWith ([] (const Plugin& p) { return p.hasUpdate(); }).size();
            const int nNot = pendingNoticeCount();
            std::vector<Btn> b {
                { "Install all  (" + String (nInst) + ")", {}, 1, kAccent.withAlpha (0.9f), nInst > 0 && folder.isDirectory() },
                { "Update all  (" + String (nUpd) + ")", {}, 2, kOrange, nUpd > 0 },
                { noticesBusy ? "Notices  " + String (noticesDone.load()) + " / " + String (noticesTotal.load())
                              : "Update notices  (" + String (nNot) + ")", {}, 5, kHover, ! noticesBusy && (nNot > 0 || ! hasNoticesFolder()) },
                { "Notices folder...", {}, 6, kHover, ! noticesBusy },
                { "Refresh", {}, 3, kHover, ! checking },
                { "Close", {}, 4, kHover, true } };
            float x = (float) getWidth() - margin;
            const float y = (float) getHeight() - footerH + 14.0f;
            for (int i = (int) b.size() - 1; i >= 0; --i)
            {
                const float w = GlyphArrangement::getStringWidth (pf (fo.med, 13.5f), b[(size_t) i].text) + 34.0f;
                x -= w; b[(size_t) i].r = { x, y, w, 34.0f }; x -= 10.0f;
            }
            return b;
        }
        String appChipText() const
        {
            if (appUpdating) return "Updating Backline to v" + appLatest + "  " + String (roundToInt (appProgress.load() * 100.0f)) + " %";
            return "Backline v" + appLatest + (appUpdateFailed ? "  -  retry the update" : "  available");
        }

        // nouvelle version de l'application : telechargement, remplacement, puis fermeture et reouverture automatiques
        void maybeSelfUpdate()
        {
            if (appLatest.isEmpty() || compareVersions (APP_VERSION, appLatest) >= 0 || appUpdating || appUpdateFailed) return;
            if (current().isNotEmpty() || queuedCount() > 0) return;      // attend la fin des installations en cours
            if (updater.joinable()) updater.join();
            appUpdating = true; appProgress = 0.0f; status = {};
            SafePointer<ManagerView> self (this);
            updater = std::thread ([this, self, from = appUrl]
            {
                String err; File target;
                const bool ok = pm::selfUpdate ([this] (float f) { appProgress = f; }, stopFlag, err, target, from);
                if (stopFlag) return;
                MessageManager::callAsync ([self, ok, err, target]
                {
                    if (self == nullptr) return;
                    if (ok && relaunchApp (target)) { JUCEApplication::quit(); return; }
                    self->appUpdating = false;
                    self->appUpdateFailed = true;
                    self->status = "!" + (err.isNotEmpty() ? err : String ("Backline update: cannot restart the application."));
                    self->repaint();
                });
            });
            repaint();
        }

        Rectangle<float> appUpdateRect() const
        {
            if (appLatest.isEmpty() || compareVersions (APP_VERSION, appLatest) >= 0) return {};
            const auto t = appChipText();
            const float w = GlyphArrangement::getStringWidth (pf (fo.med, 12.0f), t) + 28.0f;
            return { footerButtons().front().r.getX() - 14.0f - w, (float) getHeight() - footerH + 18.0f, w, 26.0f };
        }
        Rectangle<float> statusRect() const
        {
            const float right = footerButtons().front().r.getX() - 16.0f - (appUpdateRect().isEmpty() ? 0.0f : appUpdateRect().getWidth() + 14.0f);
            return { (float) margin, (float) getHeight() - footerH + 14.0f, jmax (60.0f, right - (float) margin), 34.0f };
        }

        // liste des serveurs : adresses cochees essayees de haut en bas, ajout / suppression
        void askServer()
        {
            serverDialog = std::make_unique<ServerDialog>();
            serverDialog->setFonts (fo);
            serverDialog->list = serverList();
            serverDialog->onClose = [sp = SafePointer<ManagerView> (this)] (bool ok)
            {
                if (sp == nullptr || sp->serverDialog == nullptr) return;
                const auto l = sp->serverDialog->list;
                sp->serverDialog.reset();
                if (! ok) return;
                saveServerList (l);
                setServerFallback ({});
                sp->status = {};
                sp->refresh();
            };
            addAndMakeVisible (*serverDialog);
            serverDialog->setBounds (getLocalBounds());
            serverDialog->input.grabKeyboardFocus();
        }

        void drawFooter (Graphics& g)
        {
            for (auto& b : footerButtons())
            {
                const bool pri = b.id <= 2, hot = hotHeader == 200 + b.id && b.on;
                auto fill = pri && b.on ? b.fill : kHover;
                g.setColour (hot ? fill.brighter (0.1f) : fill); g.fillRoundedRectangle (b.r, 7.0f);
                if (! (pri && b.on)) { g.setColour (kBorder); g.drawRoundedRectangle (b.r.reduced (0.5f), 7.0f, 1.0f); }
                g.setColour (pri && b.on ? (b.id == 2 ? Colour (0xff1a1206) : kInk) : (b.on ? kText : kFaint));
                g.setFont (pf (fo.med, 13.5f)); g.drawText (b.text, b.r, Justification::centred);
            }
            if (auto ar = appUpdateRect(); ! ar.isEmpty())
            {
                g.setColour (kOrange.withAlpha (hotHeader == 300 ? 0.25f : 0.12f)); g.fillRoundedRectangle (ar, 13.0f);
                g.setColour (kOrange); g.drawRoundedRectangle (ar.reduced (0.5f), 13.0f, 1.0f);
                g.setFont (pf (fo.med, 12.0f)); g.drawText (appChipText(), ar, Justification::centred);
            }
            // etat
            auto sr = Rectangle<float> ((float) margin, (float) getHeight() - footerH, 640.0f, (float) footerH);
            String s = status; bool err = s.startsWith ("!");
            if (err) s = s.substring (1);
            if (s.isEmpty())
            {
                if (current().isNotEmpty()) s = "Installing " + nameOf (current()) + "  " + String (roundToInt (progress.load() * 100.0f)) + " %"
                                                  + (queuedCount() == 0 ? String() : "  -  " + String (queuedCount()) + " queued");
                else if (checking) s = "Checking " + server() + "...";
                else if (checkedAt.toMilliseconds() > 0) s = "Checked " + checkedAt.formatted ("%d/%m/%Y %H:%M") + "  -  "
                                                                + (nasSeen ? server() + (ghChecked > 0 ? "  +  GitHub" : "") : String ("GitHub  (no NAS: notices unavailable)"));
            }
            const auto dot = Rectangle<float> (14.0f, 14.0f).withPosition (sr.getX(), sr.getCentreY() - 7.0f);
            if (err) { g.setColour (kRed); g.fillEllipse (dot); }
            else if (checking || current().isNotEmpty()) Ico::ring (g, dot.getCentre(), 6.0f, (float) std::fmod (Time::getMillisecondCounterHiRes() / 900.0, 1.0), kAccent);
            else if (checkedAt.toMilliseconds() > 0) Ico::check (g, dot.getCentre(), 7.0f, true);
            g.setColour (err ? Colour (0xffff8a80) : (hotHeader == 500 ? kText : kDim)); g.setFont (pf (fo.reg, 13.0f));
            g.drawText (s, sr.withTrimmedLeft (22.0f), Justification::centredLeft, true);
            // version de l'application, en petit tout en bas
            g.setColour (kDim.withAlpha (0.75f)); g.setFont (pf (fo.reg, 10.5f));
            g.drawText ("Backline v" APP_VERSION, Rectangle<float> ((float) margin, (float) getHeight() - 16.0f, 300.0f, 13.0f), Justification::centredLeft, false);
        }

        //------------------------------------------------------------------ filtres
        bool matchesType (const Plugin& p, int t) const
        {
            static const char* types[] = { "", "guitare", "studio", "instrument" };
            return t == 0 || p.type == types[t];
        }
        bool matchesStatus (const Plugin& p, int s) const
        {
            switch (s)
            {
                case 1: return p.isInstalled();
                case 2: return p.hasUpdate();
                case 3: return ! p.isInstalled();
                case 4: return false;      // rubrique Updated : liste chronologique (voir layoutUpdates)
                case 5: return p.isNew();
                default: return true;
            }
        }
        bool matchesSearch (const Plugin& p) const
        {
            const auto q = search.getText().trim().toLowerCase();
            return q.isEmpty() || p.name.toLowerCase().contains (q) || p.desc.toLowerCase().contains (q);
        }
        int countStatus (int s) const
        {
            int n = 0;
            if (s == 4)          // rubrique Updated : seulement les mises a jour du jour
            {
                const auto today = dayKey (Time::getCurrentTime());
                for (auto& u : updates) n += (dayKey (u.when) == today && matchesType (cat.plugins[(size_t) u.plugin], typeFilter)) ? 1 : 0;
                return n;
            }
            for (auto& p : cat.plugins) n += (matchesStatus (p, s) && matchesType (p, typeFilter)) ? 1 : 0;
            return n;
        }
        int countType (int t) const { int n = 0; for (auto& p : cat.plugins) n += matchesType (p, t) ? 1 : 0; return n; }
        bool visible (const Plugin& p) const { return matchesStatus (p, statusFilter) && matchesType (p, typeFilter) && matchesSearch (p); }
        template <typename F> std::vector<int> visibleWith (F f) const
        {
            std::vector<int> v;
            for (int i = 0; i < (int) cat.plugins.size(); ++i) if (visible (cat.plugins[(size_t) i]) && f (cat.plugins[(size_t) i])) v.push_back (i);
            return v;
        }
        String nameOf (const String& repo) const { for (auto& p : cat.plugins) if (p.repo == repo) return p.name; return repo; }
        bool isQueued (const String& repo) const { const ScopedLock sl (qLock); for (auto& q : queue) if (q.repo == repo) return true; return false; }

        //------------------------------------------------------------------ liste des fiches
        struct Item { Rectangle<int> r; int plugin = -1; String family; int upd = -1; String title; };
        static constexpr int rowH = 68;
        std::vector<Item> items;
        static constexpr int gap = 10, minCard = 240, pad = 7;   // 240 : place pour Notice + Changelog
        static int cardH (int cw) { return (cw - 2 * pad) + pad + 106; }
        static Rectangle<int> screenRect (Rectangle<int> c) { const int s = c.getWidth() - 2 * pad; return { c.getX() + pad, c.getY() + pad, s, s }; }
        static Point<float> btnCentre (Rectangle<int> c, int k) { return { c.getX() + pad + 13.0f + k * 30.0f, c.getBottom() - 21.0f }; }
        static Rectangle<float> pillRect (Rectangle<int> c) { const auto b = btnCentre (c, 2); return { b.x + 16.0f, b.y - 11.0f, (float) c.getRight() - pad - 2.0f - (b.x + 16.0f), 22.0f }; }
        static constexpr float noticeW = 52.0f, pillGap = 5.0f;
        static Rectangle<float> noticeRect (Rectangle<int> c) { return pillRect (c).withWidth (noticeW); }
        static Rectangle<float> changelogRect (Rectangle<int> c) { return pillRect (c).withTrimmedLeft (noticeW + pillGap); }
        static Rectangle<float> starRect (Rectangle<int> c) { auto s = screenRect (c).toFloat(); return { s.getX() + 5.0f, s.getY() + 5.0f, 20.0f, 20.0f }; }

        void layoutUpdates()
        {
            const int w = jmax (300, viewport.getWidth() - 14);
            int y = 0;
            String day;
            for (int k = 0; k < (int) updates.size(); ++k)
            {
                const auto& u = updates[(size_t) k];
                if (! updVisible (u)) continue;
                if (dayKey (u.when) != day)
                {
                    day = dayKey (u.when);
                    Item h; h.r = { 0, y, w, 38 }; h.title = u.when.formatted ("%A %d %B %Y"); items.push_back (h);
                    y += 38;
                }
                Item it; it.r = { 0, y, w, rowH }; it.plugin = u.plugin; it.upd = k; items.push_back (it);
                y += rowH + 6;
            }
            list.setSize (w, jmax (y + 16, 10));
            list.repaint();
        }

        void layoutList()
        {
            items.clear();
            if (statusFilter == 4) { layoutUpdates(); return; }
            const int w = jmax (300, viewport.getWidth() - 14);
            const int cols = jmax (1, (w + gap) / (minCard + gap));
            const int cw = (w - (cols - 1) * gap) / cols, ch = cardH (cw);
            int y = 0;
            StringArray order { "out" };
            for (auto& f : cat.families) order.addIfNotAlreadyThere (f.id);
            for (auto& p : cat.plugins) order.addIfNotAlreadyThere (p.family);
            for (auto& fid : order)
            {
                std::vector<int> idx;
                for (int i = 0; i < (int) cat.plugins.size(); ++i) if (cat.plugins[(size_t) i].family == fid && visible (cat.plugins[(size_t) i])) idx.push_back (i);
                if (idx.empty()) continue;
                items.push_back ({ { 0, y, w, 38 }, -1, fid });
                y += 38;
                for (size_t k = 0; k < idx.size(); ++k)
                {
                    const int c = (int) k % cols;
                    if (c == 0 && k > 0) y += ch + gap;
                    items.push_back ({ { c * (cw + gap), y, cw, ch }, idx[k], fid });
                }
                y += ch + 4;
            }
            list.setSize (w, jmax (y + 16, 10));
            list.repaint();
        }

        // vignettes mises a l'echelle une seule fois (et non a chaque image) : defilement fluide
        mutable std::map<String, Image> thumbCache;
        void drawThumb (Graphics& g, const Plugin& p, Rectangle<float> box) const
        {
            if (! p.image.isValid()) return;
            const float sc = Desktop::getInstance().getGlobalScaleFactor() * (float) Desktop::getInstance().getDisplays().getPrimaryDisplay()->scale;
            const auto fit = RectanglePlacement (RectanglePlacement::centred).appliedTo (Rectangle<float> (0, 0, (float) p.image.getWidth(), (float) p.image.getHeight()), box);
            const int w = jmax (1, roundToInt (fit.getWidth() * sc)), h = jmax (1, roundToInt (fit.getHeight() * sc));
            const auto key = p.repo + "@" + String (w) + "x" + String (h) + "#" + String ((pointer_sized_int) p.image.getPixelData().get());
            auto it = thumbCache.find (key);
            if (it == thumbCache.end())
            {
                for (auto i = thumbCache.begin(); i != thumbCache.end();)               // anciennes tailles de ce plugin
                    i = i->first.startsWith (p.repo + "@") ? thumbCache.erase (i) : std::next (i);
                it = thumbCache.emplace (key, p.image.rescaled (w, h, Graphics::highResamplingQuality)).first;
            }
            g.setImageResamplingQuality (Graphics::mediumResamplingQuality);
            g.drawImage (it->second, fit);
        }

        struct List : public Component
        {
            ManagerView* owner = nullptr;
            int hover = -1, hotBtn = -1;      // hotBtn : 0 fleche, 1 coche, 2 corbeille, 3 notice, 4 etoile, 5 changelog

            void paint (Graphics& g) override
            {
                auto& o = *owner;
                const auto clip = g.getClipBounds();
                if (o.items.empty())
                {
                    g.setColour (kDim); g.setFont (pf (o.fo.reg, 14.0f));
                    g.drawText (o.cat.plugins.empty() ? "No plugin list." : "No plugin matches these filters.", getLocalBounds().withHeight (120), Justification::centred);
                }
                for (auto& it : o.items)
                {
                    if (! it.r.intersects (clip)) continue;
                    if (it.plugin < 0 && it.title.isNotEmpty())
                    {
                        const float cy = it.r.getY() + 23.0f;
                        g.setColour (kAccent); g.fillEllipse (6.0f, cy - 3.5f, 7.0f, 7.0f);
                        const auto hf = pf (o.fo.bold, 11.5f).withExtraKerningFactor (0.14f);
                        g.setFont (hf); g.setColour (kDim);
                        g.drawText (it.title.toUpperCase(), Rectangle<float> (20.0f, cy - 9.0f, 600.0f, 18.0f), Justification::centredLeft);
                        continue;
                    }
                    if (it.upd >= 0) { paintUpdRow (g, it); continue; }
                    if (it.plugin < 0)
                    {
                        const auto* f = o.cat.family (it.family);
                        const auto title = (f != nullptr ? f->title : it.family).toUpperCase();
                        int n = 0; for (auto& x : o.items) n += (x.plugin >= 0 && x.family == it.family) ? 1 : 0;
                        const float cy = it.r.getY() + 23.0f;
                        g.setColour (f != nullptr ? f->colour : kDim); g.fillEllipse (6.0f, cy - 3.5f, 7.0f, 7.0f);
                        const auto hf = pf (o.fo.bold, 11.5f).withExtraKerningFactor (0.14f);
                        g.setFont (hf); g.setColour (kDim);
                        const float tw = GlyphArrangement::getStringWidth (hf, title);
                        g.drawText (title, Rectangle<float> (20.0f, cy - 9.0f, tw + 4.0f, 18.0f), Justification::centredLeft);
                        g.setFont (pf (o.fo.reg, 11.5f)); g.setColour (kFaint);
                        g.drawText (String (n), Rectangle<float> (26.0f + tw, cy - 9.0f, 40.0f, 18.0f), Justification::centredLeft);
                        continue;
                    }
                    const auto& p = o.cat.plugins[(size_t) it.plugin];
                    const bool inst = p.isInstalled(), upd = p.hasUpdate(), doing = o.current() == p.repo, queued = o.isQueued (p.repo);
                    const bool hot = hover == it.plugin;
                    const auto c = it.r.toFloat();
                    g.setColour (hot ? kHover.brighter (0.06f) : kHover); g.fillRoundedRectangle (c, 10.0f);
                    g.setColour (upd || doing ? kOrange : kBorder); g.drawRoundedRectangle (c.reduced (upd ? 0.9f : 0.5f), 10.0f, upd ? 1.8f : 1.0f);

                    // vignette
                    const auto sr = screenRect (it.r).toFloat();
                    {
                        Graphics::ScopedSaveState ss (g);
                        Path clipP; clipP.addRoundedRectangle (sr, 7.0f); g.reduceClipRegion (clipP);
                        g.setColour (Colour (0xff06080b)); g.fillRect (sr);
                        if (p.image.isValid())
                        {
                            g.setOpacity (inst ? 1.0f : 0.4f);
                            o.drawThumb (g, p, sr.reduced (sr.getWidth() * 0.06f));
                            g.setOpacity (1.0f);
                        }
                    }
                    if (upd)
                    {
                        const auto lab = "UPDATE v" + p.latestVersion();
                        const auto ft = pf (o.fo.bold, 8.0f);
                        const float tw = GlyphArrangement::getStringWidth (ft, lab) + 18.0f;
                        const auto b = Rectangle<float> (sr.getRight() - tw - 6.0f, sr.getY() + 6.0f, tw, 22.0f);
                        g.setColour (kOrange); g.fillRoundedRectangle (b, 11.0f);
                        g.setColour (kBg); g.setFont (ft); g.drawText (lab, b, Justification::centred);
                    }
                    if (p.isNew())
                    {
                        const auto nf = pf (o.fo.bold, 8.0f);
                        const float nw = GlyphArrangement::getStringWidth (nf, "NEW") + 8.0f;
                        const auto nb = Rectangle<float> (sr.getRight() - nw - 3.0f, sr.getBottom() - 17.0f, nw, 14.0f);
                        g.setColour (Colours::black.withAlpha (0.6f)); g.fillRoundedRectangle (nb, 3.0f);
                        g.setColour (Colour (0xff5be08a)); g.setFont (nf); g.drawText ("NEW", nb, Justification::centred);
                    }
                    {   // type : icone + nom
                        static const std::map<String, String> labels { { "guitare", "GUITAR" }, { "studio", "STUDIO" }, { "instrument", "INSTRUMENT" } };
                        const auto lab = labels.count (p.type) ? labels.at (p.type) : String ("GUITAR");
                        const auto kf = pf (o.fo.med, 7.6f).withExtraKerningFactor (0.1f);
                        const float kw = GlyphArrangement::getStringWidth (kf, lab) + 27.0f;
                        const auto kb = Rectangle<float> (sr.getX() + 5.0f, sr.getBottom() - 21.0f, kw, 16.0f);
                        g.setColour (Colours::black.withAlpha (0.62f)); g.fillRoundedRectangle (kb, 4.0f);
                        Ico::type (g, p.type, Rectangle<float> (11.0f, 11.0f).withPosition (kb.getX() + 5.0f, kb.getCentreY() - 5.5f), Colour (0xffc9d0da));
                        g.setColour (Colour (0xffc9d0da)); g.setFont (kf);
                        g.drawText (lab, kb.withTrimmedLeft (20.0f), Justification::centredLeft);
                    }

                    // nom, versions, descriptif
                    float y = sr.getBottom() + 8.0f;
                    const float tx = c.getX() + pad + 3.0f, tw = c.getWidth() - 2.0f * pad - 6.0f;
                    g.setColour (kText); g.setFont (pf (o.fo.med, 11.4f));
                    g.drawText (p.name, Rectangle<float> (tx, y, tw, 18.0f), Justification::centredLeft, true);
                    y += 18.0f;
                    {
                        const auto vf = pf (o.fo.reg, 9.2f);
                        AttributedString as; as.setJustification (Justification::centredLeft); as.setWordWrap (AttributedString::none);
                        if (! inst) { as.append ("Not installed", vf, kFaint); as.append ("  v" + p.latestVersion(), vf, kDim); }
                        else if (upd) { as.append ("v" + p.installedVersion, vf, kDim); as.append (String::fromUTF8 ("  \xe2\x86\x92  v") + p.latestVersion(), vf, kOrange); }
                        else { as.append ("v" + (p.installedVersion.isNotEmpty() ? p.installedVersion : String ("?")), vf, kDim); as.append ("  up to date", vf, kGreen); }
                        as.draw (g, Rectangle<float> (tx, y, tw, 14.0f));
                    }
                    y += 15.0f;
                    g.setColour (kDim); g.setFont (pf (o.fo.reg, 8.6f));
                    g.drawFittedText (p.desc, Rectangle<float> (tx, y, tw, 26.0f).toNearestInt(), Justification::topLeft, 2, 1.0f);

                    // boutons
                    const auto b0 = btnCentre (it.r, 0), b1 = btnCentre (it.r, 1), b2 = btnCentre (it.r, 2);
                    const float r = 11.0f;
                    if (doing) Ico::ring (g, b0, r * 0.82f, o.progress.load(), inst ? kOrange : kAccent);
                    else if (queued) Ico::ring (g, b0, r * 0.82f, 0.02f, kFaint);
                    else if (! inst) Ico::arrow (g, b0, r, (hot && hotBtn == 0) ? kAccent.brighter (0.25f) : kAccent, true);
                    else if (upd) Ico::arrow (g, b0, r, (hot && hotBtn == 0) ? kOrange.brighter (0.2f) : kOrange, true);
                    else Ico::arrow (g, b0, r, kFaint, false);
                    Ico::check (g, b1, r, inst);
                    Ico::trash (g, b2, r * 0.95f, inst && ! doing ? ((hot && hotBtn == 2) ? Colour (0xffff7a73) : kRed) : kFaint);
                    const auto pr = pillRect (it.r);
                    if (doing || queued)
                    {
                        g.setColour (doing ? kOrange : kDim); g.setFont (pf (o.fo.med, 8.6f));
                        g.drawText (doing ? (inst ? "Updating " : "Installing ") + String (roundToInt (o.progress.load() * 100.0f)) + " %" : String ("Queued"),
                                    pr.withTrimmedLeft (-2.0f), Justification::centredLeft, false);
                    }
                    else
                    {
                        // Notice et Changelog : bleu plein (plus clair au survol), grises s'il n'y en a pas
                        const bool on = p.notice.isNotEmpty();
                        const auto nr = noticeRect (it.r);
                        g.setColour (on ? ((hot && hotBtn == 3) ? kAccent.brighter (0.2f) : kAccent) : kHover.brighter (0.05f));
                        g.fillRoundedRectangle (nr, 11.0f);
                        g.setColour (on ? kInk : kFaint); g.setFont (pf (o.fo.med, 8.8f));
                        g.drawText ("Notice", nr, Justification::centred);

                        const bool cl = p.hasChangelog(), clHot = cl && hot && hotBtn == 5;
                        const auto cr = changelogRect (it.r);
                        g.setColour (cl ? (clHot ? kAccent.brighter (0.2f) : kAccent) : kHover.brighter (0.05f));
                        g.fillRoundedRectangle (cr, 11.0f);
                        g.setColour (cl ? kInk : kFaint);
                        g.drawText ("Changelog", cr, Justification::centred);
                    }
                }
            }

            void paintUpdRow (Graphics& g, const Item& it)
            {
                auto& o = *owner;
                const auto& u = o.updates[(size_t) it.upd];
                const auto& p = o.cat.plugins[(size_t) u.plugin];
                const bool hot = hover == it.plugin && hotBtn == 100 + it.upd;
                const auto c = it.r.toFloat();
                g.setColour (hot ? kHover.brighter (0.06f) : kHover); g.fillRoundedRectangle (c, 10.0f);
                // vignette
                const Rectangle<float> th (c.getX() + 8.0f, c.getY() + 6.0f, 96.0f, c.getHeight() - 12.0f);
                g.setColour (Colour (0xff06080b)); g.fillRoundedRectangle (th, 6.0f);
                if (p.image.isValid()) o.drawThumb (g, p, th.reduced (4.0f));
                // nom et type de mise a jour
                const float x = th.getRight() + 16.0f;
                g.setColour (kText); g.setFont (pf (o.fo.med, 15.0f));
                const float nw = GlyphArrangement::getStringWidth (pf (o.fo.med, 15.0f), p.name);
                g.drawText (p.name, Rectangle<float> (x, c.getY() + 12.0f, nw + 4.0f, 22.0f), Justification::centredLeft);
                const String kind = u.notice ? "NOTICE" : "VST3";
                const auto kf = pf (o.fo.bold, 9.5f).withExtraKerningFactor (0.1f);
                const float kw = GlyphArrangement::getStringWidth (kf, kind) + 14.0f;
                const Rectangle<float> kr (x + nw + 12.0f, c.getY() + 15.0f, kw, 17.0f);
                g.setColour ((u.notice ? kOrange : kAccent).withAlpha (0.18f)); g.fillRoundedRectangle (kr, 8.5f);
                g.setColour (u.notice ? kOrange : kAccent); g.setFont (kf); g.drawText (kind, kr, Justification::centred);
                // versions
                g.setFont (pf (o.fo.reg, 13.0f));
                const String v = u.from.isNotEmpty() ? "v" + u.from + "   " + String::charToString ((juce_wchar) 0x2192) + "   v" + u.to : "v" + u.to;
                g.setColour (kDim); g.drawText (v, Rectangle<float> (x, c.getY() + 36.0f, 400.0f, 20.0f), Justification::centredLeft);
                // date et heure a droite
                g.setFont (pf (o.fo.reg, 12.5f)); g.setColour (kDim);
                g.drawText (u.when.formatted ("%d/%m/%Y  %H:%M"), Rectangle<float> (c.getRight() - 220.0f, c.getY(), 200.0f, c.getHeight()), Justification::centredRight);
            }

            std::pair<int, int> hit (Point<int> pos) const
            {
                for (auto& it : owner->items)
                {
                    if (it.plugin < 0 || ! it.r.contains (pos)) continue;
                    if (it.upd >= 0) return { it.plugin, 100 + it.upd };
                    const auto pf = pos.toFloat();
                    for (int k = 0; k < 3; ++k) if (btnCentre (it.r, k).getDistanceFrom (pf) <= 13.0f) return { it.plugin, k };
                    if (noticeRect (it.r).contains (pf)) return { it.plugin, 3 };
                    if (changelogRect (it.r).contains (pf)) return { it.plugin, 5 };
                    return { it.plugin, -1 };
                }
                return { -1, -1 };
            }
            void mouseMove (const MouseEvent& e) override
            {
                const auto h = hit (e.getPosition());
                if (h.first != hover || h.second != hotBtn) { hover = h.first; hotBtn = h.second; repaint(); }
                setMouseCursor (hotBtn >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
            }
            void mouseExit (const MouseEvent&) override { hover = hotBtn = -1; repaint(); }
            void mouseUp (const MouseEvent& e) override
            {
                const auto h = hit (e.getPosition());
                if (h.first < 0) return;
                if (e.mods.isPopupMenu()) { owner->cardMenu (h.first); return; }
                owner->cardAction (h.first, h.second);
            }
        };
        List list;

        //------------------------------------------------------------------ actions
        void cardAction (int i, int btn)
        {
            auto& p = cat.plugins[(size_t) i];
            if (btn == 0 && (! p.isInstalled() || p.hasUpdate()) && current() != p.repo && ! isQueued (p.repo)) enqueue ({ i });
            else if (btn == 2 && p.isInstalled() && current() != p.repo) askUninstall (i);
            else if (btn == 3 && p.notice.isNotEmpty()) openOnServer (p.notice);
            else if (btn == 5 && p.hasChangelog()) showChangelog (i);
            else if (btn >= 100 && btn - 100 < (int) updates.size())             // ligne de la rubrique Updated
            {
                if (updates[(size_t) (btn - 100)].notice) { if (p.notice.isNotEmpty()) openOnServer (p.notice); }
                else if (p.hasChangelog()) showChangelog (i);
            }
            else if (btn == 4)
            {
                if (favorites.contains (p.repo)) favorites.removeString (p.repo); else favorites.add (p.repo);
                dataDir().getChildFile ("Favorites.txt").replaceWithText (favorites.joinIntoString ("\n"));
                if (statusFilter == 4) layoutList();
                repaint(); list.repaint();
            }
        }

        // changelog du plugin : CHANGELOG.md du depot GitHub (sinon NAS), ouvert dans le navigateur (mis en page)
        void showChangelog (int i)
        {
            const auto& p = cat.plugins[(size_t) i];
            if (! p.hasChangelog()) return;
            status = "Opening the changelog of " + p.name + "...";
            repaint();
            openChangelog (p.name, ghTarget (p).repo, p.changelog, [sp = SafePointer<ManagerView> (this), name = p.name] (bool ok)
            {
                if (sp == nullptr) return;
                sp->status = ok ? "Changelog of " + name + " opened in your browser"
                                : "!Changelog of " + name + " unavailable (GitHub and server)";
                sp->repaint();
            });
        }

        void cardMenu (int i)
        {
            const auto& p = cat.plugins[(size_t) i];
            PopupMenu m; m.setLookAndFeel (&menuLnf);
            const auto* f = cat.family (p.family);
            addHeader (m, menuLnf.f, icoPedal, f != nullptr ? f->colour : kAccent, p.name,
                       p.isInstalled() ? "v" + p.installedVersion + " installed" : "Not installed  -  v" + p.latestVersion());
            const bool busyHere = current() == p.repo || isQueued (p.repo);
            if (! p.isInstalled()) addItem (m, 1, "Install v" + p.latestVersion(), icoLoad, ! busyHere);
            else if (p.hasUpdate()) addItem (m, 1, "Update to v" + p.latestVersion(), icoLoad, ! busyHere);
            else addItem (m, 1, "Reinstall v" + p.latestVersion(), icoLoad, ! busyHere);
            addItem (m, 2, "Uninstall", icoClear, p.isInstalled() && ! busyHere);
            m.addSeparator();
            addItem (m, 3, "Open the notice", icoInfo, p.notice.isNotEmpty());
            addItem (m, 5, "Open the changelog", icoInfo, p.hasChangelog());
            addItem (m, 4, "Show in folder", icoLoad, p.isInstalled());
            m.showMenuAsync (PopupMenu::Options().withMousePosition(), [sp = SafePointer<ManagerView> (this), i] (int r)
            {
                if (sp == nullptr || r <= 0) return;
                auto& q = sp->cat.plugins[(size_t) i];
                if (r == 1) sp->enqueue ({ i });
                else if (r == 2) sp->askUninstall (i);
                else if (r == 3) openOnServer (q.notice);
                else if (r == 5) sp->showChangelog (i);
                else if (r == 4) q.bundle.revealToUser();
                else if (r == 6) sp->cardAction (i, 4);
            });
        }

        void showDialog (const String& title, const String& text, const StringArray& buttons, int primary, int danger, std::function<void (int)> cb)
        {
            dialog = std::make_unique<Dialog>();
            dialog->f = fo; dialog->title = title; dialog->text = text; dialog->buttons = buttons; dialog->primary = primary; dialog->danger = danger;
            dialog->onChoice = [sp = SafePointer<ManagerView> (this), cb] (int c) { if (sp == nullptr) return; sp->dialog.reset(); if (cb) cb (c); };
            addAndMakeVisible (*dialog);
            dialog->setBounds (getLocalBounds());
        }

        // le dossier choisi doit etre accessible en ecriture
        bool checkWritable()
        {
            if (! folder.isDirectory()) { askFolder (false); return false; }
            if (canWrite (folder)) return true;
           #if JUCE_WINDOWS
            showDialog ("Administrator rights needed",
                        "Backline cannot write to " + folder.getFullPathName() + ".\nRestart it as administrator to install or remove plugins in this folder.",
                        { "Cancel", "Restart as administrator" }, 1, -1, [] (int c)
            {
                if (c != 1) return;
                const auto exe = File::getSpecialLocation (File::currentExecutableFile).getFullPathName();
                if (pmplat::relaunchAsAdmin (exe.toWideCharPointer())) JUCEApplication::quit();
            });
           #else
            showDialog ("Folder is read-only",
                        "Backline cannot write to " + folder.getFullPathName() + ".\nChoose a folder you can write to, for example ~/Library/Audio/Plug-Ins/VST3.",
                        { "Cancel", "Change folder..." }, 1, -1, [sp = SafePointer<ManagerView> (this)] (int c) { if (sp != nullptr && c == 1) sp->chooseFolder(); });
           #endif
            return false;
        }

        void enqueue (const std::vector<int>& idx)
        {
            if (idx.empty() || ! checkWritable()) return;
            {
                const ScopedLock sl (qLock);
                for (int i : idx)
                {
                    const auto& p = cat.plugins[(size_t) i];
                    bool dup = p.repo == currentRepo;
                    for (auto& q : queue) dup |= q.repo == p.repo;
                    if (! dup) queue.push_back (p);
                }
            }
            status = {};
            if (! installerRunning)
            {
                if (installer.joinable()) installer.join();
                installerRunning = true;
                installer = std::thread ([this] { installLoop(); });
            }
            repaint(); list.repaint();
        }

        void installLoop()
        {
            const auto dest = folder;
            int done = 0; StringArray errors;
            for (;;)
            {
                Plugin p;
                {
                    const ScopedLock sl (qLock);
                    if (queue.empty() || stopFlag) { currentRepo = {}; break; }
                    p = queue.front(); queue.pop_front();
                    currentRepo = p.repo;
                }
                progress = 0.0f;
                String err;
                const bool ok = pm::install (p, dest, [this] (float f) { progress = f; }, stopFlag, err);
                if (stopFlag) break;
                if (ok) ++done; else errors.add (err);
                MessageManager::callAsync ([sp = SafePointer<ManagerView> (this)] { if (sp != nullptr) sp->rescan(); });
            }
            installerRunning = false;
            MessageManager::callAsync ([sp = SafePointer<ManagerView> (this), done, errors]
            {
                if (sp == nullptr) return;
                sp->rescan();
                if (! errors.isEmpty()) sp->status = "!" + errors[0] + (errors.size() > 1 ? "  (+" + String (errors.size() - 1) + " more)" : String());
                else sp->status = String (done) + (done == 1 ? " plugin installed" : " plugins installed") + " in " + sp->folder.getFullPathName();
                sp->repaint();
                sp->maybeSelfUpdate();
            });
        }

        void askUninstall (int i)
        {
            const auto p = cat.plugins[(size_t) i];
            showDialog ("Uninstall " + p.name + "?", p.bundle.getFullPathName() + "\nwill be moved to the " + String (isMac ? "Trash" : "Recycle Bin") + ".",
                        { "Cancel", "Uninstall" }, -1, 1, [sp = SafePointer<ManagerView> (this), i] (int c)
            {
                if (sp == nullptr || c != 1 || ! sp->checkWritable()) return;
                String err;
                if (! uninstall (sp->cat.plugins[(size_t) i], err)) sp->status = "!" + err;
                else sp->status = sp->cat.plugins[(size_t) i].name + " uninstalled";
                sp->rescan();
            });
        }

        void askFolder (bool firstRun)
        {
            const auto def = defaultFolder();
            showDialog (firstRun ? "Choose your VST3 folder" : "Folder not found",
                        "Backline scans this folder for NINE HANDS | DSP plugins, and installs new plugins and updates in it.\n\n" + def.getFullPathName(),
                        { "Choose another...", "Use this folder" }, 1, -1, [sp = SafePointer<ManagerView> (this), def] (int c)
            {
                if (sp == nullptr) return;
                if (c == 1) sp->setFolder (def);
                else if (c == 0) sp->chooseFolder();
            });
        }

        void chooseFolder()
        {
            chooser = std::make_unique<FileChooser> ("Choose the folder of your VST3 plugins", folder.isDirectory() ? folder : defaultFolder());
            chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories,
                                  [sp = SafePointer<ManagerView> (this)] (const FileChooser& fc)
            {
                if (sp == nullptr) return;
                const auto f = fc.getResult();
                if (f.isDirectory()) sp->setFolder (f);
            });
        }

        void setFolder (const File& f)
        {
            folder = f;
            if (! folder.isDirectory()) folder.createDirectory();
            settings().setValue ("folder", folder.getFullPathName());
            settings().saveIfNeeded();
            status = {};
            rescan();
            if (checkedAt.toMilliseconds() == 0 && ! checking) refresh();
        }

        void rescan() { scan (cat, folder); layoutList(); resized(); repaint(); if (sessionView != nullptr) sessionView->refreshPluginStatus(); }

        // liste du serveur (NAS), visuels, versions publiees (en tache de fond)
        void refresh()
        {
            if (checking) return;
            checking = true; status = {};
            if (checker.joinable()) checker.join();
            StringArray repos; for (auto& p : cat.plugins) repos.add (p.repo);
            SafePointer<ManagerView> self (this);
            checker = std::thread ([this, self, repos]
            {
                String json; StringArray names = repos; bool newImages = false, nas = false;
                {
                    // adresse reglee, sinon NAS local, sinon NAS via Tailscale : la premiere qui repond est gardee
                    String t;
                    const auto reglee = configuredServer();
                    for (auto& cand : serverCandidates())
                    {
                        if (stopFlag) break;
                        setServerFallback (cand == reglee ? String() : cand);
                        t = Net::serverText ("plugins.json", cand == reglee ? 10000 : 6000);
                        if (t.isNotEmpty()) break;
                    }
                    nas = t.isNotEmpty();
                    if (! nas) { setServerFallback ({}); if (! stopFlag) t = catalogFromGitHub(); }
                    // vignettes publiees sur GitHub (depot Backline, catalog/img) : prioritaires sur celles du NAS
                    std::map<String, String> ghImg;
                    {
                        auto idx = JSON::parse (Net::getText (Net::noCache (kGhRaw + "catalog/img/index.json"), 10000));
                        if (auto* o = idx.getDynamicObject()) for (auto& kv : o->getProperties()) ghImg[kv.name.toString()] = kv.value.toString();
                    }
                    Catalog c;
                    if (t.isEmpty() || ! c.parse (t)) c.loadLocal();
                    for (auto& p : c.plugins)
                    {
                        const auto stem = p.repo.replaceCharacter (' ', '-');
                        auto it = ghImg.find (stem);
                        if (it == ghImg.end() || stopFlag) continue;
                        const auto img = Catalog::imageCache().getChildFile (p.repo + ".jpg");
                        const auto hashFile = Catalog::imageCache().getChildFile (p.repo + ".hash");
                        if (hashFile.loadFileAsString().trim() != "gh:" + it->second
                            && Net::getFile (kGhRaw + "catalog/img/" + URL::addEscapeChars (stem, false) + ".jpg?v=" + it->second, img))
                        { hashFile.replaceWithText ("gh:" + it->second); newImages = true; }
                    }
                    c = Catalog();
                    if (t.isNotEmpty() && c.parse (t))
                    {
                        json = t; names.clear();
                        for (auto& p : c.plugins)
                        {
                            names.add (p.repo);
                            if (ghImg.count (p.repo.replaceCharacter (' ', '-')) > 0) continue;     // vignette GitHub
                            const auto img = Catalog::imageCache().getChildFile (p.repo + ".jpg");
                            const auto hashFile = Catalog::imageCache().getChildFile (p.repo + ".hash");
                            const auto url = "img/" + p.repo + ".jpg";
                            int n = 0;
                            if (stopFlag) continue;
                            if (p.imgHash.isNotEmpty())
                            {
                                // vignette changee dans la liste en ligne : on la retelecharge
                                if (hashFile.loadFileAsString().trim() != p.imgHash && Net::serverFile (url, img))
                                { hashFile.replaceWithText (p.imgHash); newImages = true; }
                            }
                            else if (! img.existsAsFile() && resource (p.repo + ".jpg", n) == nullptr)
                                newImages |= Net::serverFile (url, img);
                        }
                    }
                }
                // versions : celles du catalogue du serveur (plugins.json du NAS)
                std::map<String, String> tags;
                {
                    Catalog c;
                    if (json.isNotEmpty() && c.parse (json))
                        for (auto& p : c.plugins) tags[p.repo] = p.catalogVersion;
                }
                // versions GitHub : derniere Release qui contient le zip Windows ou macOS de chaque VST3
                std::map<String, std::pair<String, String>> gh;
                std::map<String, std::vector<Net::GhRelease>> hist;
                {
                    Catalog c;
                    if (! (json.isNotEmpty() && c.parse (json))) c.loadLocal();
                    CriticalSection ghLock;
                    ThreadPool pool (8);
                    for (auto& p : c.plugins)
                    {
                        const auto key = p.repo;
                        const auto t = ghTarget (p);
                        pool.addJob ([this, key, t, &gh, &hist, &ghLock]
                        {
                            if (stopFlag) return;
                            std::vector<Net::GhRelease> h;
                            const auto r = Net::ghLatestAsset (t.repo, t.asset, &h);
                            const ScopedLock l (ghLock);
                            if (r.first.isNotEmpty()) gh[key] = r;
                            if (! h.empty()) hist[key] = h;
                        });
                    }
                    while (pool.getNumJobs() > 0 && ! stopFlag) Thread::sleep (50);
                    pool.removeAllJobs (true, 2000);
                }
                // version de Backline : NAS et Releases GitHub du depot Backline, la plus recente gagne
                String app, appUrl;
                if (! stopFlag)
                {
                    if (nas) app = cleanVersion (Net::serverText ("app/version.txt").trim());
                    const auto g = Net::ghLatestAsset ("Backline", String ("Backline-") + (isMac ? "macOS" : "Windows") + ".zip");
                    if (g.first.isNotEmpty() && (app.isEmpty() || compareVersions (g.first, app) > 0)) { app = g.first; appUrl = g.second; }
                }
                MessageManager::callAsync ([sp = self, json, tags, gh, hist, app, appUrl, newImages, nas]
                {
                    if (sp == nullptr) return;
                    if (json.isNotEmpty() && json != Catalog::cacheFile().loadFileAsString())
                    {
                        Catalog::cacheFile().replaceWithText (json);
                        sp->cat.loadLocal();
                    }
                    else if (newImages)
                        for (auto& p : sp->cat.plugins) p.image = Catalog::loadImage (p.repo);
                    int ok = 0, okGh = 0;
                    for (auto& p : sp->cat.plugins)
                    {
                        p.latest = {}; p.ghVersion = {}; p.ghUrl = {};
                        if (auto it = tags.find (p.repo); it != tags.end() && it->second.isNotEmpty()) { p.latest = it->second; ++ok; }
                        if (auto g = gh.find (p.repo); g != gh.end())
                        {
                            ++okGh;
                            p.ghVersion = g->second.first;
                            // GitHub d'abord : version et zip Windows / macOS de la derniere Release GitHub ; le NAS ne sert que si GitHub n'a rien
                            p.latest = p.ghVersion; p.ghUrl = g->second.second;
                        }
                    }
                    sp->ghChecked = okGh; sp->nasSeen = nas;
                    // historique : on fusionne avec celui deja connu (le flux ne donne que les 10 dernieres Releases)
                    for (auto& [k, v] : hist)
                    {
                        auto& known = sp->ghHistory[k];
                        for (auto& r : v)
                            if (std::none_of (known.begin(), known.end(), [&] (auto& x) { return x.tag == r.tag; })) known.push_back (r);
                    }
                    if (! hist.empty()) sp->saveHistory();
                    sp->recordNotices();
                    sp->rebuildUpdates();
                    sp->appLatest = app; sp->appUrl = appUrl;
                    sp->checking = false;
                    sp->checkedAt = Time::getCurrentTime();
                    if (json.isEmpty() && okGh > 0) sp->status = "!NAS not reachable: versions and downloads from GitHub only (click here to edit the server list).";
                    else if (json.isEmpty()) sp->status = "!No server answers (" + String (serverCandidates().size()) + " checked addresses tried): check Tailscale is connected, or click here to edit the server list.";
                    else if (ok == 0) sp->status = "!Server list is empty (" + server() + ").";
                    else if (okGh == 0) sp->status = nas ? "!GitHub cannot be reached: versions and downloads from the NAS for now."
                                                         : "!GitHub versions cannot be read for now.";
                    sp->rescan();
                    sp->maybeSelfUpdate();
                });
            });
        }

        //------------------------------------------------------------------ souris (en-tete et pied)
        int headerHit (Point<float> p) const
        {
            for (int i = 0; i < 2; ++i) if (tabRect (i).contains (p)) return 400 + i;
            if (tab == 1) return -1;
            const auto ss = statusSegs();
            for (int i = 0; i < (int) ss.size(); ++i) if (ss[(size_t) i].second.contains (p)) return i;
            const auto ts = typeSegs();
            for (int i = 0; i < (int) ts.size(); ++i) if (ts[(size_t) i].second.contains (p)) return 10 + i;
            if (folderRect().toFloat().contains (p)) return 100;
            for (auto& b : footerButtons()) if (b.r.contains (p)) return 200 + b.id;
            if (appUpdateRect().contains (p)) return 300;
            if (statusRect().contains (p)) return 500;
            return -1;
        }
        void mouseMove (const MouseEvent& e) override
        {
            const int h = headerHit (e.position);
            if (h != hotHeader) { hotHeader = h; repaint(); }
            setMouseCursor (h >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
        }
        void mouseExit (const MouseEvent&) override { hotHeader = -1; repaint(); }
        void mouseUp (const MouseEvent& e) override
        {
            const int h = headerHit (e.position);
            if (h == 400 || h == 401) { setTab (h - 400); return; }
            if (h >= 0 && h < 10) { statusFilter = h; settings().setValue ("statusFilter", h); }
            else if (h >= 10 && h < 20) { typeFilter = h - 10; settings().setValue ("typeFilter", h - 10); }
            else if (h == 100) chooseFolder();
            else if (h == 201) enqueue (visibleWith ([] (const Plugin& p) { return ! p.isInstalled(); }));
            else if (h == 202) enqueue (visibleWith ([] (const Plugin& p) { return p.hasUpdate(); }));
            else if (h == 203) { if (! checking) { rescan(); refresh(); } }
            else if (h == 204) JUCEApplication::getInstance()->systemRequestedQuit();
            else if (h == 205) updateNotices();
            else if (h == 206) chooseNoticesFolder (false);
            else if (h == 300 && ! appUpdating) { appUpdateFailed = false; maybeSelfUpdate(); }
            else if (h == 500) askServer();
            if (h >= 0 && h < 20) { settings().saveIfNeeded(); layoutList(); viewport.setViewPosition (0, 0); repaint(); }
        }

        void timerCallback() override
        {
            // nouvelle verification du serveur toutes les 10 minutes tant que l'application est ouverte et au repos
            if (! checking && ! appUpdating && current().isEmpty() && queuedCount() == 0 && checkedAt.toMilliseconds() > 0
                && (Time::getCurrentTime() - checkedAt).inMinutes() >= 10.0)
                refresh();
            if (tab == 1) return;
            if (current().isNotEmpty() || checking || appUpdating) { repaint (0, getHeight() - footerH, getWidth(), footerH); list.repaint(); }
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ManagerView)
    };
}
