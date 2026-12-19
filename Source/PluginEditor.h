#pragma once
#include "PluginProcessor.h"
#include "Timeline.h"

// Nota seçici (stutter / fan hızı): solda küçük etiket, yanında çipler
struct ChipBar : juce::Component
{
    juce::StringArray items;
    juce::String label;
    int sel = 0;
    juce::Colour col { Pal::accent };
    std::function<void (int)> onPick;

    juce::Rectangle<float> chips() const { return getLocalBounds().toFloat().withTrimmedLeft (label.isEmpty() ? 0.f : 46.f); }

    void paint (juce::Graphics& g) override
    {
        static const juce::Font labelFont = uiFont (11.f, true).withExtraKerningFactor (0.06f), chipFont = uiFont (12.f, true);
        if (label.isNotEmpty())
        {
            g.setColour (Pal::dim);
            g.setFont (labelFont);
            g.drawText (label, getLocalBounds().withWidth (44), juce::Justification::centredLeft, false);
        }
        const auto c = chips();
        const float w = c.getWidth() / (float) juce::jmax (1, items.size());
        for (int i = 0; i < items.size(); ++i)
        {
            const auto r = juce::Rectangle<float> (c.getX() + w * (float) i, 0.f, w, (float) getHeight()).reduced (2.f);
            const bool on = i == sel;
            if (on) g.setGradientFill (juce::ColourGradient (col.brighter (0.2f), 0.f, r.getY(), col.darker (0.1f), 0.f, r.getBottom(), false));
            else g.setColour (juce::Colours::white.withAlpha (0.06f));
            g.fillRoundedRectangle (r, 9.f);
            g.setColour (on ? Pal::bg : Pal::dim);
            g.setFont (chipFont);
            g.drawText (items[i], r.toNearestInt(), juce::Justification::centred);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto c = chips();
        const int i = juce::jlimit (0, items.size() - 1, (int) (((float) e.x - c.getX()) / (c.getWidth() / (float) items.size())));
        if (i != sel) { sel = i; repaint(); if (onPick) onPick (i); }
    }
};

// Kartın sağ üstündeki çarpı
struct CloseBtn : juce::Component, juce::SettableTooltipClient
{
    std::function<void()> onClick;
    CloseBtn() { setMouseCursor (juce::MouseCursor::PointingHandCursor); setTooltip (TR ("Kaldır")); }
    void paint (juce::Graphics& g) override
    {
        if (isMouseOver()) { g.setColour (juce::Colours::white.withAlpha (0.09f)); g.fillEllipse (getLocalBounds().toFloat().reduced (1.f)); }
        const auto r = getLocalBounds().toFloat().reduced (8.f);
        g.setColour (isMouseOver() ? Pal::text : Pal::dim);
        g.drawLine (r.getX(), r.getY(), r.getRight(), r.getBottom(), 1.6f);
        g.drawLine (r.getRight(), r.getY(), r.getX(), r.getBottom(), 1.6f);
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() && contains (e.getPosition()) && onClick) onClick(); }
};

// Track renkleri düğmesi: sol tık = aç / kapat, sağ tık = Kapalı / Tam / Kısmi menüsü
struct ColourBtn : juce::Component, juce::SettableTooltipClient
{
    juce::Path icon = Icon::palette();
    bool on = false;
    std::function<void()> onLeft, onRight;
    ColourBtn() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.f);
        if (on || isMouseOver())
        {
            g.setColour (on ? Pal::accent.withAlpha (0.22f) : Pal::text.withAlpha (0.07f));
            g.fillRoundedRectangle (r, 9.f);
        }
        g.setColour (on ? Pal::accent.brighter (0.45f) : Pal::text.withAlpha (isMouseOver() ? 1.f : 0.8f));
        g.fillPath (icon, icon.getTransformToScaleToFit (r.reduced (r.getWidth() * 0.22f), true));
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! contains (e.getPosition())) return;
        if (e.mods.isPopupMenu()) { if (onRight) onRight(); }
        else if (onLeft) onLeft();
    }
};

// Kartlar arası geçiş çentiği (dir: -1 sol, +1 sağ)
struct Notch : juce::Component
{
    int dir = 1;
    juce::Colour col { Pal::faint };
    std::function<void()> onClick;
    Notch() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour (isMouseOver() ? col.withAlpha (0.9f) : Pal::card);
        g.fillRoundedRectangle (r, 8.f);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawRoundedRectangle (r.reduced (0.5f), 8.f, 1.f);
        const auto c = r.getCentre();
        const float d = (float) dir * 3.5f;
        juce::Path p;
        p.startNewSubPath (c.x - d, c.y - 7.f); p.lineTo (c.x + d, c.y); p.lineTo (c.x - d, c.y + 7.f);
        g.setColour (isMouseOver() ? Pal::bg : Pal::dim);
        g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() && contains (e.getPosition()) && onClick) onClick(); }
};

// EQ düğmesi (kart içi EQ / Reverb görünümünde): tık = EQ penceresi (otomasyon modu pencerenin sol üstünde: Off / Write / Read)
struct EqPill : juce::Component, juce::SettableTooltipClient
{
    juce::Colour col { Pal::accent };
    bool on = false, hasAuto = false;
    std::function<void()> onOpen;
    EqPill() { setMouseCursor (juce::MouseCursor::PointingHandCursor); setTooltip (TR ("EQ · sol üstten Off / Write / Read")); }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (1.f);
        const bool hot = isMouseOver();
        if (on) g.setGradientFill (juce::ColourGradient (col.brighter (hot ? 0.35f : 0.2f), 0.f, r.getY(), col.darker (0.1f), 0.f, r.getBottom(), false));
        else g.setColour (juce::Colours::white.withAlpha (hot ? 0.12f : 0.06f));
        g.fillRoundedRectangle (r, 10.f);
        const auto fg = on ? Pal::bg : hot ? Pal::text : Pal::dim;
        g.setColour (fg);
        const auto ic = Icon::eq();
        const auto ir = juce::Rectangle<float> (r.getCentreX() - 30.f, r.getCentreY() - 9.f, 18.f, 18.f);
        g.fillPath (ic, ic.getTransformToScaleToFit (ir, true));
        g.setFont (uiFont (13.f, true).withExtraKerningFactor (0.06f));
        g.drawText ("EQ", juce::Rectangle<float> (ir.getRight() + 6.f, r.getY(), 40.f, r.getHeight()).toNearestInt(), juce::Justification::centredLeft, false);
        if (hasAuto) { g.setColour (on ? Pal::bg : col); g.fillEllipse (r.getRight() - 14.f, r.getY() + 7.f, 6.f, 6.f); }
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu() && e.mouseWasClicked() && contains (e.getPosition()) && onOpen) onOpen(); }
};

// Geri tuşu (kart içi EQ / Reverb görünümünden çıkış)
struct BackBtn : juce::Component
{
    std::function<void()> onClick;
    BackBtn() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (1.f);
        if (isMouseOver()) { g.setColour (juce::Colours::white.withAlpha (0.12f)); g.fillEllipse (r); }
        const auto c = r.getCentre();
        juce::Path p;
        p.startNewSubPath (c.x + 2.5f, c.y - 6.f); p.lineTo (c.x - 3.5f, c.y); p.lineTo (c.x + 2.5f, c.y + 6.f);
        g.setColour (isMouseOver() ? Pal::text : Pal::dim);
        g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() && contains (e.getPosition()) && onClick) onClick(); }
};

// "EQ + Reverb": knob boyutunda ama düğme (halka / yüzde yok). Tık = kart içinde EQ / Reverb görünümüne geçer
struct EqRvBtn : Knob
{
    bool eqOn = false;   // EQ'da açık bant ya da otomasyon var
    EqRvBtn() { setScrollWheelEnabled (false); }
    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        const float d = juce::jmin (b.getWidth(), b.getHeight() - 32.f);
        const juce::Rectangle<float> k (b.getCentreX() - d * 0.5f, b.getY() + 2.f, d, d);
        const auto face = k.reduced (9.f);
        const bool hot = isMouseOver(), lit = eqOn || getValue() > 0.0;
        g.setGradientFill (juce::ColourGradient (Pal::field.brighter (hot ? 0.5f : 0.36f), face.getCentreX(), face.getY(), Pal::card.darker (0.5f), face.getCentreX(), face.getBottom(), false));
        g.fillEllipse (face);
        g.setColour (lit ? col.withAlpha (hot ? 0.95f : 0.75f) : juce::Colours::white.withAlpha (hot ? 0.4f : 0.22f));
        g.drawEllipse (face.reduced (0.5f), lit ? 2.f : 1.f);
        g.setColour (hot ? juce::Colours::white : Pal::text.withAlpha (0.82f));
        g.fillPath (icon, icon.getTransformToScaleToFit (face.reduced (face.getWidth() * 0.28f), true));
        if (hasAuto) { g.setColour (autoLive ? juce::Colours::white : col.withAlpha (0.8f)); g.fillEllipse (k.getRight() - 4.f, k.getY() + 2.f, 6.f, 6.f); }
        g.setColour (Pal::dim);
        g.setFont (uiFont (11.5f).withExtraKerningFactor (0.02f));
        g.drawText (name, b.withTop (k.getBottom() + 1.f).toNearestInt().withTrimmedTop (7), juce::Justification::centredTop, false);
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override {}
    void mouseDrag (const juce::MouseEvent&) override {}
    void mouseDoubleClick (const juce::MouseEvent&) override {}
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override {}
    void mouseUp (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu() && e.mouseWasClicked() && contains (e.getPosition()) && onClick) onClick(); }
};

struct AutoEditor;   // PluginEditor.cpp

// Tek efektin kontrol kartı (ana efekt, FAN katmanı ya da EKLE ile eklenen efekt)
class FxCard : public juce::Component, private juce::Timer
{
public:
    static constexpr int kPad = 18, kS = 24;   // kS: gölge payı (kartın görünen gövdesi bunun içinde)
    juce::Colour accent { Pal::faint };
    int levelIdx = -1;               // k[] içinde Seviye'nin indeksi (efekte göre 0..2), yoksa -1
    juce::Label title;
    static constexpr int kRvK = 14;  // k[14..16] ve k[9] (Reverb): yalnızca EQ / Reverb görünümünde görünür; normal görünümde yerlerinde eq düğmesi var
    Knob k[kNumKnobs];               // 0..2 efektin kendi kontrolleri (sonuncusu Seviye), 3 FAN derinliği, 4 Pan, 5 Mod (reverb / telefon), 6 Dry/Wet, 7 Ping Pong, 8 FAN yumuşatma, 9 Reverb (her efekt), 10 Karanlık, 11 Kuyruk, 12 Humanize (Harmony), 13 Scale, 14 Decay, 15 Pre-Delay, 16 Size
    EqRvBtn eq;                      // EQ + Reverb düğmesi (Seviye ile Pan arasında): tık = EQ / Reverb görünümü
    EqPill eqPill;                   // EQ / Reverb görünümünün sol bölümü: EQ düğmesi
    BackBtn back;                    // EQ / Reverb görünümünden çıkış (sol üst)
    std::function<void()> onResize;  // görünüm değişince kart boyutu değişir: panel yeniden yerleşir
    bool rvMode = false;             // EQ / Reverb görünümü açık
    ChipBar notes, fanNotes;         // Stutter / Delay hızı, FAN hızı
    CloseBtn close;
    bool fmtFirst = false;           // Kalın Ses: Formant (11) Pitch'in (0) soluna
    juce::Rectangle<int> sep;        // sağ grubu ayıran çizgi
    juce::Image shadow;              // paint(): gölge önbelleği (kart boyutuyla birlikte yenilenir)

    FxCard()
    {
        title.setFont (uiFont (15.f, true));
        title.setInterceptsMouseClicks (false, false);
        for (auto* c : std::initializer_list<juce::Component*> { &title, &notes, &fanNotes, &close })
            addAndMakeVisible (c);
        for (int i = 0; i < kRvK; ++i) if (i != 9) addChildComponent (k[i]);
        addChildComponent (eq);
        for (int i : { 9, 14, 15, 16 }) addChildComponent (k[i]);
        addChildComponent (eqPill); addChildComponent (back);
        back.onClick = [this] { setRvMode (false); };
    }

    // EQ / Reverb görünümü: normal kontroller sola kayıp solar, EQ + Reverb kontrolleri sağdan gelir (~180 ms)
    void setRvMode (bool on, bool instant = false)
    {
        if (on == rvMode && ! instant) return;
        const bool changed = on != rvMode;
        rvMode = on;
        for (auto* c : normalComps()) c->setInterceptsMouseClicks (! on, ! on);
        if (instant) { rvT = on ? 1.f : 0.f; stopTimer(); applyAnim(); }
        else startTimerHz (60);
        if (changed && onResize) onResize();
    }

    // Seviye, EQ + Reverb, Pan, Dry/Wet kartın en sağında, diğer kontrollerden dikey çizgiyle ayrılır
    bool isRight (int i) const { return i == levelIdx || i == 4 || i == 6; }

    int wantedW() const
    {
        int nl = 0, nr = eq.isVisible() ? 1 : 0; for (int i = 0; i < kRvK; ++i) if (i != 9 && k[i].isVisible()) (isRight (i) ? nr : nl)++;
        const int chips = notes.isVisible() || fanNotes.isVisible() ? 470 : 0;
        return juce::jmax (chips, 2 * kPad + (nl + nr) * 94 - 10 + (nl > 0 && nr > 0 ? 18 : 0), 250, rvMode ? 2 * kPad + kRvW : 0);
    }
    juce::Rectangle<int> body() const { return getLocalBounds().reduced (kS); }
    bool hitTest (int x, int y) override { return body().contains (x, y); }   // gölge payı tıklamayı timeline'a bırakır
    int wantedH() const { return juce::jmax (14 + 24 + 6 + 112 + (notes.isVisible() ? 36 : 0) + (fanNotes.isVisible() ? 36 : 0) + 14, rvMode ? 14 + 24 + 6 + 16 + 112 + 14 : 0); }

    void paint (juce::Graphics& g) override
    {
        const auto c = body().toFloat();
        constexpr float R = 22.f;
        juce::Path p; p.addRoundedRectangle (c, R);
        // derinlik: geniş ortam gölgesi + sıkı temas gölgesi. Bulanıklaştırma pahalı (her knob / kayma karesinde yeniden çizilirdi): boyut değişince bir kez üretilir
        if (shadow.isNull() || shadow.getWidth() != getWidth() || shadow.getHeight() != getHeight())
        {
            shadow = juce::Image (juce::Image::ARGB, getWidth(), getHeight(), true);
            juce::Graphics sg (shadow);
            juce::DropShadow (juce::Colours::black.withAlpha (0.50f), 22, { 0, 12 }).drawForPath (sg, p);
            juce::DropShadow (juce::Colours::black.withAlpha (0.32f), 5, { 0, 2 }).drawForPath (sg, p);
        }
        g.drawImageAt (shadow, 0, 0);

        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (p, {});
        g.setGradientFill (juce::ColourGradient (Pal::card.brighter (0.02f), 0.f, c.getY(), Pal::card.darker (0.45f), 0.f, c.getBottom(), false));
        g.fillRect (c);
        // efekt renginde çok hafif ışıma (sol üstten)
        g.setGradientFill (juce::ColourGradient (accent.withAlpha (0.16f), c.getX() + 36.f, c.getY() + 10.f, accent.withAlpha (0.f), c.getX() + c.getWidth() * 0.75f, c.getY() + 10.f, true));
        g.fillRect (c);
        // üst parlama
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.07f), 0.f, c.getY(), juce::Colours::white.withAlpha (0.f), 0.f, c.getY() + 46.f, false));
        g.fillRect (c);
        g.setColour (juce::Colours::white.withAlpha (0.06f));   // başlık altı ince çizgi
        g.fillRect (c.getX() + (float) kPad, c.getY() + 14.f + 24.f + 3.f, c.getWidth() - 2.f * (float) kPad, 1.f);
        if (! sep.isEmpty())
        {
            juce::ColourGradient gr (juce::Colours::white.withAlpha (0.f), 0.f, (float) sep.getY(), juce::Colours::white.withAlpha (0.f), 0.f, (float) sep.getBottom(), false);
            gr.addColour (0.5, juce::Colours::white.withAlpha (0.14f));
            g.setGradientFill (gr);
            g.fillRect (sep);
        }
        const float de = 1.f - ease();   // başlık noktası + ışıma (EQ / Reverb görünümünde yerini geri tuşu alır)
        if (de > 0.01f)
        {
            g.setColour (accent.withAlpha (0.28f * de));
            g.fillEllipse (c.getX() + 17.f, c.getY() + 23.f, 14.f, 14.f);
            g.setColour (accent.withAlpha (de));
            g.fillEllipse (c.getX() + 20.f, c.getY() + 26.f, 8.f, 8.f);
        }
        if (const float e = ease(); e > 0.01f)   // EQ / Reverb bölüm başlıkları + aralarındaki çizgi
        {
            g.setColour (Pal::dim.withAlpha (e));
            g.setFont (uiFont (12.f, true).withExtraKerningFactor (0.06f));
            const int dx = juce::roundToInt ((1.f - e) * 14.f);
            g.drawText ("EQ", lblEq.translated (dx, 0), juce::Justification::centred, false);
            g.drawText ("Reverb", lblRv.translated (dx, 0), juce::Justification::centred, false);
            juce::ColourGradient gr (juce::Colours::white.withAlpha (0.f), 0.f, (float) rvSep.getY(), juce::Colours::white.withAlpha (0.f), 0.f, (float) rvSep.getBottom(), false);
            gr.addColour (0.5, juce::Colours::white.withAlpha (0.14f * e));
            g.setGradientFill (gr);
            g.fillRect (rvSep.translated (dx, 0));
        }

    }

    void paintOverChildren (juce::Graphics& g) override
    {
        const auto c = body().toFloat().reduced (0.5f);   // cam kenar: üstte parlak, altta sönük
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.22f), 0.f, c.getY(), juce::Colours::white.withAlpha (0.04f), 0.f, c.getBottom(), false));
        g.drawRoundedRectangle (c, 22.f, 1.f);
    }

    void resized() override
    {
        auto in = body().reduced (kPad, 14);
        auto row0 = in.removeFromTop (24);
        if (close.isVisible()) close.setBounds (row0.removeFromRight (24).translated (4, 0));
        row0.removeFromLeft (20);
        title.setBounds (row0);
        in.removeFromTop (6);
        auto kr = in.removeFromTop (112);
        std::vector<int> right, left;
        for (int i : { levelIdx, 9, 4, 6 }) if (i == 9 ? eq.isVisible() : i >= 0 && k[i].isVisible()) right.push_back (i);   // 9: eq düğmesi (Seviye ile Pan arasında)
        std::vector<int> order { 0, 1, 2, 12, 5, 11, 13, 7, 10, 3, 8 };
        if (fmtFirst) std::swap (order[0], order[5]);   // Formant (11) en sola, Pitch (0) yerine; 0 sonra gelir
        for (int i : order) if (i != levelIdx && k[i].isVisible()) left.push_back (i);
        auto rr = kr.removeFromRight (right.empty() ? 0 : (int) right.size() * 94 - 10);
        sep = left.empty() || right.empty() ? juce::Rectangle<int>() : juce::Rectangle<int> (rr.getX() - 9, kr.getY() + 12, 1, kr.getHeight() - 24);
        for (int i : right) { (i == 9 ? static_cast<juce::Component&> (eq) : static_cast<juce::Component&> (k[i])).setBounds (rr.removeFromLeft (84)); rr.removeFromLeft (10); }
        for (int i : left) { k[i].setBounds (kr.removeFromLeft (84)); kr.removeFromLeft (10); }
        if (notes.isVisible())    notes.setBounds (in.removeFromTop (36).withTrimmedTop (4));
        if (fanNotes.isVisible()) fanNotes.setBounds (in.removeFromTop (36).withTrimmedTop (4));

        // EQ / Reverb görünümü: sol EQ bölümü | çizgi | sağ Reverb bölümü (başlık satırı üstte, kontroller altında)
        const auto bd = body();
        const int x0 = bd.getX() + kPad, y0 = bd.getY() + 14 + 24 + 6, ky = y0 + 16;
        back.setBounds (bd.getX() + 10, bd.getY() + 16, 28, 28);
        lblEq = { x0, y0, 84, 16 };
        eqPill.setBounds (x0, ky + (112 - 44) / 2, 84, 44);
        rvSep = { x0 + 84 + 9, y0 + 4, 1, 16 + 112 - 8 };
        int rx = x0 + 84 + 18;
        lblRv = { rx, y0, 4 * 84 + 3 * 10, 16 };
        for (int i : { 9, 14, 15, 16 }) { k[i].setBounds (rx, ky, 84, 112); rx += 94; }
    }

private:
    static constexpr int kRvW = 84 + 18 + 4 * 84 + 3 * 10;   // EQ bölümü + çizgi + 4 reverb knob'u
    float rvT = 0.f;                                          // 0: normal görünüm, 1: EQ / Reverb görünümü
    juce::Rectangle<int> lblEq, lblRv, rvSep;

    float ease() const { return rvT * rvT * (3.f - 2.f * rvT); }
    std::vector<juce::Component*> normalComps() { std::vector<juce::Component*> v { &eq, &notes, &fanNotes }; for (int i = 0; i < kRvK; ++i) if (i != 9) v.push_back (&k[i]); return v; }
    std::vector<juce::Component*> rvComps() { return { &k[9], &k[14], &k[15], &k[16], &eqPill, &back }; }
    void applyAnim()
    {
        const float e = ease();
        for (auto* c : normalComps()) { c->setAlpha (1.f - e); c->setTransform (juce::AffineTransform::translation (-14.f * e, 0.f)); }
        const bool show = rvMode || e > 0.001f;
        for (auto* c : rvComps()) { c->setVisible (show); c->setAlpha (e); c->setTransform (juce::AffineTransform::translation (14.f * (1.f - e), 0.f)); }
        repaint();
    }
    void timerCallback() override
    {
        const float step = 1.f / 11.f, tgt = rvMode ? 1.f : 0.f;   // ~180 ms
        rvT = rvT < tgt ? juce::jmin (tgt, rvT + step) : juce::jmax (tgt, rvT - step);
        applyAnim();
        if (rvT == tgt) stopTimer();
    }
};

// Efekt kontrolleri: timeline'ın sağ alt köşesinde. Ana efektin kartı + EKLE ile eklenenler yan yana dizilir; çentiklerle sağa / sola geçilir,
// aynı anda en çok 3 kart görünür (sığdığı kadar). Giriş, çıkış ve kartlar arası geçişin hepsi aynı yumuşak kayma + solma hareketini kullanır.
class FxPanel : public juce::Component, private juce::Timer
{
public:
    std::vector<std::unique_ptr<FxCard>> cards;
    std::function<void (int)> onClose;   // kartın çarpısı: kart indeksi
    int last = 0;                        // en sağda görünen kart

    FxPanel()
    {
        setInterceptsMouseClicks (false, true);   // panelin boş yeri tıklamayı timeline'a bırakır
        for (auto* n : { &leftN, &rightN }) addChildComponent (*n);
        leftN.dir = -1; rightN.dir = 1;
        leftN.onClick = [this] { go (last - 1); };
        rightN.onClick = [this] { go (last + 1); };
        setVisible (false);
    }

    void resizeCards (int n)
    {
        while ((int) cards.size() < n)
        {
            const int idx = (int) cards.size();
            cards.push_back (std::make_unique<FxCard>());
            cards.back()->close.onClick = [this, idx] { if (onClose) onClose (idx); };
            addChildComponent (*cards.back());
            if (isTimerRunning()) cards.back()->setBufferedToImage (true);
            cx.push_back (1e6f); al.push_back (0.f); tx.push_back (0.f);   // 1e6: henüz yerleşmedi, sağdan kayarak gelir
        }
        while ((int) cards.size() > n) { cards.pop_back(); cx.pop_back(); al.pop_back(); tx.pop_back(); }
    }

    void setArea (juce::Rectangle<int> a) { setBounds (a); arrange(); if (! isTimerRunning()) { cx = tx; place(); } }
    void slideIn()  { go (true); }
    void slideOut() { go (false); }

    // içerik değişince (kontroller açılıp kapanınca, kart eklenince / çıkınca) boyut / yerleşim yenilenir
    void relayout()
    {
        for (auto& c : cards) c->setSize (c->wantedW() + 2 * FxCard::kS, c->wantedH() + 2 * FxCard::kS);
        for (auto& c : cards) c->resized();
        arrange(); if (isVisible()) { buffer (true); startTimerHz (60); } repaint();
    }

private:
    void buffer (bool on) { for (auto& c : cards) c->setBufferedToImage (on); }   // kayarken kart bir kez çizilip her karede yalnızca basılır
    static constexpr int kMargin = 14, kGap = 10, kNotch = 18, kOff = 40;
    Notch leftN, rightN;
    std::vector<float> cx, al, tx;   // kartın şimdiki x'i / opaklığı / hedef x'i (panel koordinatı, görünen gövdenin sol kenarı)
    bool open = false;
    double lastTick = 0.0;
    int first = 0;

    static double nowMs() { return juce::Time::getMillisecondCounterHiRes(); }

    // pencere: en sağdaki karttan sola doğru en çok 3 kart, sığdığı kadar
    void arrange()
    {
        const int n = (int) cards.size();
        if (n == 0) return;
        last = juce::jlimit (0, n - 1, last);
        const int sideN = n > 1 ? kNotch : 0, maxW = juce::jmax (200, getWidth() - 2 * kMargin - 2 * sideN);
        int count = 0, w = 0;
        for (int i = last; i >= 0 && count < 3; --i)
        {
            const int wi = cards[(size_t) i]->wantedW();
            if (count > 0 && w + kGap + wi > maxW) break;
            w += (count > 0 ? kGap : 0) + wi; ++count;
        }
        first = last - count + 1;
        const float R = (float) (getWidth() - kMargin - sideN);
        float x = R;
        for (int i = last; i >= first; --i) { x -= (float) cards[(size_t) i]->wantedW(); tx[(size_t) i] = x; x -= (float) kGap; }
        for (int i = 0; i < first; ++i) tx[(size_t) i] = tx[(size_t) first] - (float) cards[(size_t) i]->wantedW() - (float) kOff;   // sola kayıp solar
        for (int i = last + 1; i < n; ++i) tx[(size_t) i] = R + (float) kOff;                                                           // sağdan gelir
        if (! open) for (int i = 0; i < n; ++i) tx[(size_t) i] = R + (float) kOff;                                                      // kapanış: hepsi sağa kayıp solar
        for (int i = 0; i < n; ++i) if (cx[(size_t) i] > 1e5f) cx[(size_t) i] = R + (float) kOff;
    }

    void go (int newLast)
    {
        newLast = juce::jlimit (0, juce::jmax (0, (int) cards.size() - 1), newLast);
        if (newLast == last) return;
        last = newLast; arrange(); lastTick = nowMs(); buffer (true); startTimerHz (60);
    }

    void go (bool in)
    {
        if (in == open && isVisible()) return;
        if (! in && ! isVisible()) return;
        const bool wasHidden = ! isVisible();
        open = in;
        if (wasHidden)   // sıfırdan açılış: kartlar sağ kenarın dışında şeffaf başlar, kart değişimiyle aynı hareketle gelir
        {
            setVisible (true);
            arrange();
            for (size_t i = 0; i < cx.size(); ++i) { cx[i] = (float) (getWidth() - kMargin) + (float) kOff; al[i] = 0.f; }
        }
        else arrange();
        lastTick = nowMs(); buffer (true); startTimerHz (60);
    }

    void place()
    {
        const int n = (int) cards.size();
        for (int i = 0; i < n; ++i)
        {
            auto& c = *cards[(size_t) i];
            const bool show = al[(size_t) i] > 0.02f;
            c.setVisible (show);
            if (! show) continue;
            c.setAlpha (al[(size_t) i]);
            c.setBounds ((int) std::lround (cx[(size_t) i]) - FxCard::kS, getHeight() - c.wantedH() - kMargin - FxCard::kS, c.wantedW() + 2 * FxCard::kS, c.wantedH() + 2 * FxCard::kS);
        }
        const bool multi = n > 1 && open;
        auto tab = [&] (Notch& nt, int i, bool on, bool leftSide)
        {
            nt.setVisible (multi && on);
            if (! (multi && on)) return;
            auto& c = *cards[(size_t) i];
            nt.col = c.accent;
            const int h = 56, bx = c.getX() + FxCard::kS, bw = c.wantedW();
            nt.setBounds (leftSide ? bx - kNotch : bx + bw, c.getY() + FxCard::kS + (c.wantedH() - h) / 2, kNotch, h);
        };
        tab (leftN, first, last > 0 && n > 0, true);
        tab (rightN, last, last < n - 1, false);
    }

    // tek hareket: her kare hedefe %30 yaklaşır (kare hızından bağımsız), kart aynı anda solar / belirir
    void timerCallback() override
    {
        const double now = nowMs();
        const float k = 1.f - std::pow (0.7f, (float) juce::jlimit (0.0, 100.0, now - lastTick) * 0.06f);   // 16.7 ms'de ≈ 0.30
        lastTick = now;
        bool moving = false;
        for (size_t i = 0; i < cx.size(); ++i)
        {
            const float a = open && (int) i >= first && (int) i <= last ? 1.f : 0.f;
            cx[i] += (tx[i] - cx[i]) * k; al[i] += (a - al[i]) * k;
            if (std::abs (tx[i] - cx[i]) < 0.5f && std::abs (a - al[i]) < 0.02f) { cx[i] = tx[i]; al[i] = a; }
            else moving = true;
        }
        place();
        if (! moving) { stopTimer(); buffer (false); if (! open) setVisible (false); }
    }
};

// Lisans yokken / süresi dolmuşken editörün üstünü kaplar: anahtar girişi + durum mesajı
struct LicenseOverlay : juce::Component
{
    explicit LicenseOverlay (LicenseManager& m) : lm (m)
    {
        title.setText (TR ("Lisans gerekli"), juce::dontSendNotification);
        title.setFont (uiFont (22.f, true));
        info.setFont (uiFont (13.f));
        info.setColour (juce::Label::textColourId, Pal::warn);
        id.setText (TR ("Cihaz ID: ") + lm.machineId().substring (0, 16), juce::dontSendNotification);
        id.setFont (uiFont (11.f));
        id.setColour (juce::Label::textColourId, Pal::faint);
        for (auto* l : { &title, &info, &id }) { l->setJustificationType (juce::Justification::centred); addAndMakeVisible (l); }
        key.setTextToShowWhenEmpty ("XXXX-XXXX-XXXX-XXXX", Pal::faint);
        key.setJustification (juce::Justification::centred);
        key.setFont (uiFont (15.f));
        key.onReturnKey = [this] { go(); };
        btn.setButtonText (TR ("Etkinleştir"));
        btn.onClick = [this] { go(); };
        addAndMakeVisible (key); addAndMakeVisible (btn);
        setVisible (false);
    }
    void setMessage (const juce::String& s) { info.setText (s, juce::dontSendNotification); }
    void paint (juce::Graphics& g) override { g.fillAll (Pal::bg.withAlpha (0.97f)); }   // altındaki arayüze tıklanmasın diye opak; Component tıklamayı zaten yutar
    void resized() override
    {
        auto r = getLocalBounds().withSizeKeepingCentre (440, 250);
        title.setBounds (r.removeFromTop (40));
        info.setBounds (r.removeFromTop (56));
        key.setBounds (r.removeFromTop (36).reduced (30, 0));
        r.removeFromTop (12);
        btn.setBounds (r.removeFromTop (34).withSizeKeepingCentre (140, 34));
        r.removeFromTop (14);
        id.setBounds (r.removeFromTop (20));
    }
private:
    void go() { lm.activate (key.getText()); }
    LicenseManager& lm;
    juce::Label title, info, id;
    juce::TextEditor key;
    juce::TextButton btn;
};

// Tıklanabilir vurgu "çipi" (ayar değeri)
struct ClickText : juce::Component, juce::SettableTooltipClient
{
    juce::String text;
    std::function<void()> onClick;
    ClickText() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics& g) override
    {
        const auto c = isMouseOver() ? Pal::accentHi : Pal::accent;
        g.setColour (c.withAlpha (isMouseOver() ? 0.26f : 0.16f));
        g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (1.f), 8.f);
        g.setColour (c);
        g.setFont (uiFont (15.f, true));
        g.drawText (text, getLocalBounds(), juce::Justification::centred, false);
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() && contains (e.getPosition()) && onClick) onClick(); }
};

// Ayarlar: lisans durumu + önbellek yönetimi (editörün üstünü kaplar, dışına tıklayınca / Esc ile kapanır)
struct SettingsPanel : juce::Component, private juce::Timer
{
    SettingsPanel (LicenseManager& m, std::function<juce::File()> keep) : lm (m), keepFile (std::move (keep))
    {
        setVisible (false);
        closeBtn.onClick = [this] { closePanel(); };
        limitBtn.setTooltip (TR ("Tıkla: 100 MB, 300 MB, 500 MB, 1 GB arasında değişir"));
        limitBtn.onClick = [this]
        {
            static const int steps[] = { 100, 300, 500, 1000 };
            auto& s = Settings::get();
            int i = 0;
            for (int k = 0; k < 4; ++k) if (steps[k] == s.cacheMB.load()) i = k;
            s.cacheMB = steps[(i + 1) % 4];
            apply();
        };
        clearBtn.setButtonText (clearText());
        clearBtn.setWantsKeyboardFocus (false);
        clearBtn.onClick = [this]
        {
            if (! armed) { armed = true; armUntil = juce::Time::getMillisecondCounter() + 3000; clearBtn.setButtonText (TR ("Emin misin? Tekrar tıkla")); return; }
            disarm();
            cacheClear();
            refresh();
        };
        daysLabel.setEditable (true, false, false);
        daysLabel.setJustificationType (juce::Justification::centred);
        daysLabel.setFont (uiFont (15.f, true));
        daysLabel.setColour (juce::Label::textColourId, Pal::accent);
        daysLabel.setColour (juce::Label::backgroundColourId, Pal::field);
        daysLabel.setColour (juce::Label::outlineColourId, Pal::line);
        daysLabel.setMouseCursor (juce::MouseCursor::PointingHandCursor);
        daysLabel.onEditorShow = [this] { if (auto* ed = daysLabel.getCurrentTextEditor()) ed->setInputRestrictions (2, "0123456789"); };
        daysLabel.onTextChange = [this]
        {
            const auto txt = daysLabel.getText().trim();
            auto& s = Settings::get();
            if (txt.isNotEmpty()) s.cacheDays = juce::jlimit (1, 90, txt.getIntValue());
            apply();
        };
        daysText.setText (TR ("günlüğüne açılmayan proje önbelleği temizlenir"), juce::dontSendNotification);
        daysText.setFont (uiFont (13.f));
        daysText.setColour (juce::Label::textColourId, Pal::text);
        daysText.setInterceptsMouseClicks (false, false);
        for (auto* c : std::initializer_list<juce::Component*> { &closeBtn, &limitBtn, &clearBtn, &daysLabel, &daysText }) addAndMakeVisible (c);
    }

    void open() { disarm(); refresh(); setVisible (true); toFront (true); startTimerHz (4); }
    void closePanel() { disarm(); stopTimer(); setVisible (false); }
    void toggle() { if (isVisible()) closePanel(); else open(); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.6f));
        const auto cr = cardR.toFloat();
        g.setColour (Pal::card);
        g.fillRoundedRectangle (cr, 16.f);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.drawRoundedRectangle (cr.reduced (0.5f), 16.f, 1.f);

        // lisans durumu: yeşil tik + metin
        const auto lr = licR.toFloat();
        const auto d = juce::Rectangle<float> (lr.getX(), lr.getY() + 1.f, 26.f, 26.f);
        const auto col = licOk ? Pal::ok : Pal::warn;
        g.setColour (col.withAlpha (0.2f));
        g.fillEllipse (d);
        g.setColour (col);
        juce::Path t;
        if (licOk)
        {
            t.startNewSubPath (d.getX() + d.getWidth() * .27f, d.getY() + d.getHeight() * .53f);
            t.lineTo (d.getX() + d.getWidth() * .43f, d.getY() + d.getHeight() * .69f);
            t.lineTo (d.getX() + d.getWidth() * .74f, d.getY() + d.getHeight() * .34f);
        }
        else
        {
            t.startNewSubPath (d.getCentreX(), d.getY() + d.getHeight() * .27f);
            t.lineTo (d.getCentreX(), d.getY() + d.getHeight() * .58f);
            t.startNewSubPath (d.getCentreX(), d.getY() + d.getHeight() * .74f);
            t.lineTo (d.getCentreX(), d.getY() + d.getHeight() * .75f);
        }
        g.strokePath (t, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        juce::AttributedString a;
        a.setJustification (juce::Justification::centredLeft);
        if (licHead.isNotEmpty()) a.append (licHead + " ", uiFont (16.f, true), Pal::ok);
        a.append (licTail, uiFont (16.f, true), Pal::text);
        a.draw (g, lr.withTrimmedLeft (36.f));

        // Cache Management kutusu
        g.setColour (Pal::lane);
        g.fillRoundedRectangle (boxR.toFloat(), 12.f);
        g.setColour (Pal::line);
        g.drawRoundedRectangle (boxR.toFloat().reduced (0.5f), 12.f, 1.f);
        g.setColour (Pal::text);
        g.setFont (uiFont (14.f, true));
        g.drawText ("Cache Management", titleR, juce::Justification::centredLeft, false);
        g.setFont (uiFont (15.f, true));
        g.drawText (usedText, usedR, juce::Justification::centredRight, false);
        const auto track = barR.toFloat();
        g.setColour (Pal::field);
        g.fillRoundedRectangle (track, track.getHeight() * 0.5f);
        g.setColour (frac >= 1.f ? Pal::head : frac > 0.85f ? Pal::warn : Pal::accent);
        g.fillRoundedRectangle (track.withWidth (juce::jmax (track.getHeight(), track.getWidth() * frac)), track.getHeight() * 0.5f);
        g.setColour (Pal::faint);
        g.setFont (uiFont (11.f));
        g.drawText (TR ("Sayıya tıkla: 100 MB, 300 MB, 500 MB, 1 GB arasında değişir"), hint1R, juce::Justification::centredLeft, false);
        g.drawText (TR ("Sayıya tıkla: 1-90 arası gün gir"), hint2R, juce::Justification::centredLeft, false);
    }

    void resized() override
    {
        cardR = getLocalBounds().withSizeKeepingCentre (440, 320);
        closeBtn.setBounds (cardR.getRight() - 12 - 26, cardR.getY() + 12, 26, 26);
        licR = { cardR.getX() + 20, cardR.getY() + 20, cardR.getWidth() - 40 - 30, 28 };
        boxR = { cardR.getX() + 20, cardR.getY() + 62, cardR.getWidth() - 40, 238 };
        const int x = boxR.getX() + 16, w = boxR.getWidth() - 32, y = boxR.getY();
        titleR = { x, y + 14, w, 20 };
        usedR = { x, y + 42, w / 2 - 6, 26 };
        limitBtn.setBounds (x + w / 2 + 2, y + 42, 80, 26);
        barR = { x, y + 78, w, 8 };
        hint1R = { x, y + 92, w, 16 };
        clearBtn.setBounds (x, y + 120, w, 34);
        daysLabel.setBounds (x, y + 170, 44, 26);
        daysText.setBounds (x + 52, y + 170, w - 52, 26);
        hint2R = { x, y + 202, w, 16 };
    }

    void mouseDown (const juce::MouseEvent& e) override { if (! cardR.contains (e.getPosition())) closePanel(); }

private:
    static juce::String clearText() { return TR ("Önbelleği temizle"); }
    void disarm() { armed = false; clearBtn.setButtonText (clearText()); }
    void apply() { Settings::get().save(); cachePrune (keepFile()); refresh(); }

    void refresh()
    {
        const auto& s = Settings::get();
        const int mb = s.cacheMB.load();
        const auto used = cacheBytes();
        frac = juce::jlimit (0.f, 1.f, (float) ((double) used / ((double) mb * 1048576.0)));
        usedText = juce::String ((double) used / 1048576.0, 1) + " MB /";
        limitBtn.text = mb >= 1000 ? juce::String (mb / 1000) + " GB" : juce::String (mb) + " MB";
        limitBtn.repaint();
        if (! daysLabel.isBeingEdited()) daysLabel.setText (juce::String (s.cacheDays.load()), juce::dontSendNotification);

        licOk = lm.allowed();
        licHead = {};
        if (! licOk) licTail = TR ("Lisans etkin değil");
        else
        {
            licHead = TR ("Aktif!");
            const auto sec = lm.remainingSec();
            if (sec < 0) licTail = TR ("Lisans: Ömür boyu");
            else if (sec < 3600) licTail = TR ("Lisans: ") + juce::String (juce::jmax<juce::int64> (1, (sec + 59) / 60)) + TR (" dakika kaldı");
            else if (sec < 86400) licTail = TR ("Lisans: ") + juce::String ((sec + 3599) / 3600) + TR (" saat kaldı");
            else licTail = TR ("Lisans: ") + juce::String ((sec + 86399) / 86400) + TR (" gün kaldı");
        }
        repaint();
    }

    void timerCallback() override
    {
        if (armed && (juce::int32) (juce::Time::getMillisecondCounter() - armUntil) > 0) disarm();
        if (++tick % 4 == 0) refresh();
    }

    LicenseManager& lm;
    std::function<juce::File()> keepFile;   // şu an açık instance'ın önbellek dosyası: boyut / yaş temizliğinde silinmez
    CloseBtn closeBtn;
    ClickText limitBtn;
    juce::TextButton clearBtn;
    juce::Label daysLabel, daysText;
    juce::Rectangle<int> cardR, licR, boxR, titleR, usedR, barR, hint1R, hint2R;
    juce::String usedText, licHead, licTail;
    float frac = 0.f;
    bool licOk = false, armed = false;
    juce::uint32 armUntil = 0;
    int tick = 0;
};

class MadenciEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MadenciEditor (MadenciProcessor&);
    ~MadenciEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;   // timeline dışında (düğme, panel, boş alan) odak olsa da Boşluk transport'u çalıştırır

    bool stepHistory (bool redo);
    void toggleFullscreen() { setFullscreen (! fullscreen, fsPartial); }
    void setFullscreen (bool on, bool partial);          // partial: görev çubuğu ve başlık çubuğu açık, normal uygulama gibi çalışma alanını kaplar
    //                           // tam ekran: host penceresini monitörün tamamına alır / eski boyutuna döndürür
    bool isFullscreen() const { return fullscreen; }                        // Undo / Redo; yapılacak bir şey yoksa false (tuş DAW'a kalır)

   #if JUCE_WINDOWS
    bool wantsFullscreenKey (int vk) const;              // host klavye kancası: F11 / F her zaman, Esc sadece tam ekrandayken (ve menü açık değilken)
    bool wantsSpace() const;                             // host klavye kancası için: odak bu editör penceresinde mi (ve bir metin kutusu değil mi)
    void spaceFromHook() { timeline.handleSpace(); }
    bool canStepHistory (bool redo) const { auto& h = FxHistory::get(); return redo ? h.canRedo() : h.canUndo(); }
    void historyFromHook (bool redo) { stepHistory (redo); }
   #endif

private:
    MadenciProcessor& proc;
    MadenciLook look;
    LicenseOverlay license { *proc.lic };
    SettingsPanel settingsPanel { *proc.lic, [this] { return cacheDir().getChildFile (proc.state->trackId + ".mdc"); } };
    juce::TooltipWindow tooltip { this, 450 };
    TimelineComponent timeline;
    FxPanel panel;
    juce::TextButton scanBtn { "Tara" };
    ColourBtn colourBtn;
    int lastColourOn = 1;       // sol tıkla açılınca dönülecek mod
    IconButton prevBtn, playBtn, loopBtn, undoBtn, redoBtn, fullBtn, settingsBtn;
    bool fullscreen = false, fsPartial = false;   // fsPartial: son seçilen mod (F11 / F bunu kullanır)
    int savedW = 0, savedH = 0;
    std::unique_ptr<juce::TopLevelWindow> fsWin;       // FL Studio: editör host'un child penceresinden çıkıp bu çerçevesiz pencerede tam ekran olur
    juce::Component::SafePointer<juce::Component> fsHome;   // editörün çıkarıldığı host sarmalayıcısı (geri koymak için)
    void applyNativeFullscreen();   // Windows: host penceresinin çerçevesini kaldırıp monitöre oturtur / geri verir (tekrar çağrılması zararsız)
   #if JUCE_WINDOWS
    void* rootWnd = nullptr;
    juce::int64 savedStyle = 0;
    juce::Rectangle<int> savedRect;
   #endif
    juce::Label timeLabel, status;
    juce::Rectangle<int> barR, capA, capB, capC;   // üst bar: transport / geçmiş / zaman kapsülleri
    juce::String toastText;
    juce::uint32 toastUntil = 0;
    bool wasPlaying = false;
    unsigned seenRev = 0;
    std::vector<int> cardMap;   // kart -> efekt: -1 ana efekt, -2 FAN katmanı, >= 0 alt efekt sırası
    int shownId = -1, shownCount = 0;


    void timerCallback() override;
    void refreshPanel();
    void syncValues();
    void editCard (int ci, const std::function<void (Effect&)>& fn);   // kartın efektini düzenler (ana efekt, FAN katmanı ya da alt efekt)
    void bindCard (int ci);
    void removeCard (int ci);
    void showToast (const juce::String&);
    void setColourMode (int m);
    void openAuto (int ki, juce::Component& src, int sub);   // ki: kontrol indeksi (FxCard::k). sub: -1 ana efekt, >= 0 alt efekt
    void openEq (juce::Component& src, int sub);   // EQ penceresi (Off / Write / Read otomasyon modu pencerede)
    void hookAuto (AutoEditor&, int eid, int sub);            // oynatma konumu / seek / Boşluk / döngü bağlantıları (otomasyon ve EQ penceresi ortak)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MadenciEditor)
};