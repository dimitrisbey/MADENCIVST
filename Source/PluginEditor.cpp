#include "PluginEditor.h"
#include <BinaryData.h>
#include <algorithm>

#if JUCE_WINDOWS
void spaceHookAdd (MadenciEditor&);
void spaceHookRemove (MadenciEditor&);
#else
inline void spaceHookAdd (MadenciEditor&) {}
inline void spaceHookRemove (MadenciEditor&) {}
void MadenciEditor::applyNativeFullscreen() {}
#endif

// Otomasyon: efekt sesinin başından sonuna 64 noktalı eğri, her kontrol için (ki = FxCard::k indeksi, bkz. curveOf). Fareyle çiz, çift tık = sıfırla.
// Orta çizgi = kontrolün ayarlı değeri, yukarı = üst sınır, aşağı = alt sınır (Pan'da yukarı = sol).
struct AutoEditor : juce::Component, private juce::Timer
{
    std::shared_ptr<TrackState> st;
    int id;
    int ki;     // kontrol indeksi
    int sub;    // -1 ana efekt, >= 0 alt efekt
    bool isPan;
    juce::Colour col;
    juce::String title, topTxt, botTxt;
    float v[kPanN] = {};
    int last = -1;
    bool big = false, notchHot = false;
    double lastU = -2.0;
    std::function<double()> playU;                  // efekt penceresinde oynatma konumu 0..1 (pencere dışında < 0)
    std::function<void (double, bool)> onScrub;     // büyük panelde çizgi tutamacı: (0..1 konum, false) sürüklerken, (_, true) bırakınca
    std::function<void()> onSpace;                  // Boşluk: oynat / durdur
    std::function<void (bool)> onBig;               // panel büyüdü / küçüldü / kapandı: büyükken çizgi otomasyonun sonunda başa döner
    bool scrubbing = false;
    std::function<juce::String (float)> valueText;  // eğri değeri (-1..1) -> knob'daki gerçek değer yazısı (fare yanındaki baloncuk)
    float mBase = 0.f, mMn = 0.f, mMx = 1.f; bool absMap = false;   // mutlak eşleme: en alt = knob alt sınırı, en üst = üst sınır (knob ayarından bağımsız); eğri yine ayara göreli saklanır
    bool bubbleOn = false; juce::Point<float> bubblePos; juce::String bubbleTxt;
    static constexpr int kHdr = 28;                 // başlık şeridi yüksekliği: çizginin (kHdr) üstü tıklamaları yok sayar
    static constexpr int kW = 380, kH = 236;        // küçük panel boyutu

    // çentik: aynı pencerede küçük <-> büyük, ~180 ms yumuşak geçiş (CallOutBox sınırları ile içerik boyutu birlikte kayar)
    juce::Component::SafePointer<juce::Component> ed;
    juce::Rectangle<int> target, m0, m1;            // target: knob (ekran), m0 / m1: geçiş başı / sonu pencere sınırları (ekran)
    int mBw = 0, mBh = 0;                           // pencere - içerik boyut farkı (kenar boşlukları)
    juce::uint32 mT0 = 0; bool morphing = false;

    ~AutoEditor() override { if (onBig) onBig (false); }

    AutoEditor (std::shared_ptr<TrackState> s, const Effect& e, int k, int sb, juce::String ttl, juce::String top, juce::String bot)
        : st (std::move (s)), id (e.id), ki (k), sub (sb), isPan (k == 4), col (fxInfo ((sb >= 0 ? e.subs[(size_t) sb] : e).type).colour),
          title (std::move (ttl)), topTxt (std::move (top)), botTxt (std::move (bot))
    {
        std::copy (curveOf (sb >= 0 ? e.subs[(size_t) sb] : e, k), curveOf (sb >= 0 ? e.subs[(size_t) sb] : e, k) + kPanN, v);
        setSize (kW, kH);
        setWantsKeyboardFocus (true);
        getProperties().set ("accent", (juce::int64) col.getARGB());   // callout çerçevesi efekt rengiyle ışır (Look.h)
        startTimerHz (30);
    }

    juce::Rectangle<int> fitArea() const
    {
        const auto& ds = juce::Desktop::getInstance().getDisplays();
        const auto* d = ds.getDisplayForRect (target);
        return d != nullptr ? d->userArea : ds.getPrimaryDisplay()->userArea;
    }

    void startMorph()
    {
        auto* box = findParentComponentOfClass<juce::CallOutBox>();
        if (box == nullptr || ed == nullptr || morphing) return;
        mBw = box->getWidth() - getWidth(); mBh = box->getHeight() - getHeight();
        m0 = box->getBounds();
        big = ! big;
        if (onBig) onBig (big);
        if (big)
        {
            const int w = juce::jlimit (520, 1000, (int) (ed->getWidth() * 0.7f)), h = juce::jlimit (300, 520, (int) (ed->getHeight() * 0.65f));
            m1 = juce::Rectangle<int> (w + mBw, h + mBh).withCentre (ed->getScreenBounds().getCentre());
        }
        else   // küçük pencerenin konumunu CallOutBox'a hesaplat, sonra başlangıca geri koy
        {
            setSize (kW, kH);
            box->setArrowSize (16.f);
            box->updatePosition (target, fitArea());
            m1 = box->getBounds();
            setSize (m0.getWidth() - mBw, m0.getHeight() - mBh);
            box->setBounds (m0);
        }
        box->setArrowSize (0.f);   // geçiş boyunca ok yok
        morphing = true; mT0 = juce::Time::getMillisecondCounter(); startTimerHz (60);
    }

    void stepMorph()
    {
        auto* box = findParentComponentOfClass<juce::CallOutBox>();
        if (box == nullptr) { morphing = false; startTimerHz (30); return; }
        const float t = juce::jmin (1.f, (float) (juce::Time::getMillisecondCounter() - mT0) / 180.f), k = 1.f - std::pow (1.f - t, 3.f);
        const auto L = [k] (int a, int b) { return a + juce::roundToInt ((float) (b - a) * k); };
        const juce::Rectangle<int> r (L (m0.getX(), m1.getX()), L (m0.getY(), m1.getY()), L (m0.getWidth(), m1.getWidth()), L (m0.getHeight(), m1.getHeight()));
        setSize (r.getWidth() - mBw, r.getHeight() - mBh);   // önce içerik: pencere yeniden yerleşirken yeni boyutu kullanır
        box->setBounds (r);
        if (t < 1.f) return;
        morphing = false; startTimerHz (30);
        if (! big) { box->setArrowSize (16.f); box->updatePosition (target, fitArea()); }
    }

    juce::Rectangle<float> notch() const { return { getWidth() * 0.5f - 17.f, 0.f, 34.f, 10.f }; }
    void timerCallback() override { if (morphing) stepMorph(); const double u = playU ? playU() : -1.0; if (u != lastU) { lastU = u; repaint(); } tick(); }

    // alt sınıf (EqEditor) kancaları: eksen zaman mı, başlık ipucu, çizim alanı içeriği, fare olayları
    virtual void tick() {}
    virtual bool plainHeader() const { return false; }   // true: alt sınıf başlığın solunu kendi kontrolleriyle doldurur (nokta + başlık yazısı çizilmez)
    virtual bool timeAxis() const { return true; }
    virtual juce::String hint() const { return TR ("Çiz · çift tık = sıfırla"); }
    virtual void plotDown (const juce::MouseEvent& e) { FxHistory::get().beginGesture(); last = -1; draw (e.position, e.mods.isShiftDown()); showBubble (e.position); }   // çizim = tek Undo işlemi
    virtual void plotDrag (const juce::MouseEvent& e) { if (last >= 0) { draw (e.position, e.mods.isShiftDown()); showBubble (e.position); } }
    virtual void plotUp() { if (last < 0) return; if (auto* h = FxHistory::peek()) h->endGesture(); last = -1; }
    virtual void plotDouble (const juce::MouseEvent&) { std::fill (std::begin (v), std::end (v), 0.f); push(); }

    // büyük panelde çizginin tepesindeki tutamaç (timeline'daki gibi): sürükle = konumu oynat
    bool nearHandle (juce::Point<float> p) const
    {
        if (! big || lastU < 0.0 || ! timeAxis()) return false;
        const auto r = plot();
        const float x = r.getX() + r.getWidth() * (float) juce::jlimit (0.0, 1.0, lastU);
        return std::abs (p.x - x) <= 9.f && p.y >= r.getY() - 8.f && p.y <= r.getY() + 14.f;
    }
    void scrubTo (float x)
    {
        const auto r = plot();
        lastU = juce::jlimit (0.f, 1.f, (x - r.getX()) / r.getWidth());
        if (onScrub) onScrub (lastU, false);
        repaint();
    }
    bool keyPressed (const juce::KeyPress& k) override { if (k == juce::KeyPress::spaceKey && onSpace) { onSpace(); return true; } return false; }

    void mouseMove (const juce::MouseEvent& e) override
    {
        setMouseCursor (nearHandle (e.position) ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
        const bool h = notch().expanded (6.f, 4.f).contains (e.position); if (h != notchHot) { notchHot = h; repaint(); }
    }
    void mouseExit (const juce::MouseEvent&) override { if (notchHot) { notchHot = false; repaint(); } }

    float sgn() const { return isPan ? -1.f : 1.f; }
    float cToPos (float c) const   // saklanan eğri değeri -> dikey konum (-1 alt .. +1 üst)
    {
        if (! absMap) return c;
        const float t = c < 0.f ? mBase + (mBase - mMn) * c : mBase + (mMx - mBase) * c;
        return mMx > mMn ? juce::jlimit (-1.f, 1.f, (t - mMn) / (mMx - mMn) * 2.f - 1.f) : 0.f;
    }
    float posToC (float p) const
    {
        if (! absMap) return p;
        const float t = mMn + (p + 1.f) * 0.5f * (mMx - mMn);
        return t < mBase ? (mBase - mMn > 1e-6f ? (t - mBase) / (mBase - mMn) : 0.f) : (mMx - mBase > 1e-6f ? (t - mBase) / (mMx - mBase) : 0.f);
    }   // pan'da yukarı = sol (-1)
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().withTrimmedTop ((float) kHdr).reduced (14.f, 10.f); }
    float yOf (float val) const { const auto r = plot(); return r.getCentreY() - sgn() * cToPos (val) * r.getHeight() * 0.5f; }

    virtual void paintPlot (juce::Graphics& g, juce::Rectangle<float> r)   // çizim alanı içeriği (alan kırpılmış gelir)
    {
        const auto stroke = [] (float w) { return juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded); };
        g.setColour (juce::Colours::white.withAlpha (0.04f));   // ızgara
        for (int i = 1; i < 8; ++i) g.fillRect (r.getX() + r.getWidth() * (float) i / 8.f - 0.5f, r.getY(), 1.f, r.getHeight());
        for (float f : { 0.25f, 0.75f }) g.fillRect (r.getX(), r.getY() + r.getHeight() * f - 0.5f, r.getWidth(), 1.f);
        g.setColour (juce::Colours::white.withAlpha (0.18f));   // orta çizgi = knob'un ayarı
        { const float dash[] = { 3.f, 4.f }, y0 = yOf (0.f); g.drawDashedLine (juce::Line<float> (r.getX(), y0, r.getRight(), y0), dash, 2, 1.f); }

        juce::Path line, fill;
        for (int i = 0; i < kPanN; ++i)
        {
            const float x = r.getX() + r.getWidth() * (float) i / (float) (kPanN - 1), y = yOf (v[i]);
            if (i == 0) { line.startNewSubPath (x, y); fill.startNewSubPath (x, yOf (0.f)); fill.lineTo (x, y); }
            else { line.lineTo (x, y); fill.lineTo (x, y); }
        }
        fill.lineTo (r.getRight(), yOf (0.f));
        fill.closeSubPath();
        juce::ColourGradient fg (col.withAlpha (0.42f), 0.f, r.getY(), col.withAlpha (0.42f), 0.f, r.getBottom(), false);
        fg.addColour (juce::jlimit (0.01, 0.99, (double) ((yOf (0.f) - r.getY()) / r.getHeight())), col.withAlpha (0.02f));
        g.setGradientFill (fg);
        g.fillPath (fill);
        g.setColour (col.withAlpha (0.20f));   // ışıma + çizgi
        g.strokePath (line, stroke (7.f));
        g.setColour (col.brighter (0.3f));
        g.strokePath (line, stroke (2.4f));

        if (lastU >= 0.0)   // dinlerken efektin neresinde olduğumuz: çizgi + eğri üstünde nokta
        {
            const float u = (float) juce::jlimit (0.0, 1.0, lastU), x = r.getX() + r.getWidth() * u, fi = u * (float) (kPanN - 1);
            const int i0 = (int) fi, i1 = juce::jmin (kPanN - 1, i0 + 1);
            const float y = yOf (v[i0] + (v[i1] - v[i0]) * (fi - (float) i0));
            g.setColour (juce::Colours::white.withAlpha (0.10f));
            g.fillRect (x - 3.f, r.getY(), 6.f, r.getHeight());
            g.setColour (juce::Colours::white.withAlpha (0.85f));
            g.fillRect (x - 0.75f, r.getY(), 1.5f, r.getHeight());
            g.setColour (col.withAlpha (0.40f));
            g.fillEllipse (x - 6.f, y - 6.f, 12.f, 12.f);
            g.setColour (juce::Colours::white);
            g.fillEllipse (x - 3.5f, y - 3.5f, 7.f, 7.f);
        }

        g.setColour (Pal::dim.withAlpha (0.9f));
        g.setFont (uiFont (10.f, true).withExtraKerningFactor (0.06f));
        g.drawText (topTxt, r.reduced (10.f, 6.f).toNearestInt(), juce::Justification::topLeft, false);
        g.drawText (botTxt, r.reduced (10.f, 6.f).toNearestInt(), juce::Justification::bottomLeft, false);
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = plot();
        const float W = (float) getWidth();
        const auto stroke = [] (float w) { return juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded); };

        // çentik: tıkla = büyüt / küçült
        g.setColour (juce::Colours::white.withAlpha (notchHot ? 0.28f : 0.10f));
        g.fillRoundedRectangle (notch(), 5.f);
        g.setColour (notchHot ? Pal::text : Pal::dim);
        { const auto n = notch(); const float cx = n.getCentreX(), cy = n.getCentreY() + (big ? -1.f : 1.f), d = big ? 2.5f : -2.5f;
          juce::Path ch; ch.startNewSubPath (cx - 5.f, cy + d); ch.lineTo (cx, cy - d); ch.lineTo (cx + 5.f, cy + d);
          g.strokePath (ch, stroke (1.6f)); }

        // başlık: FxCard'daki gibi renkli nokta + ince ayırıcı
        if (! plainHeader())
        {
            g.setColour (col.withAlpha (0.28f));
            g.fillEllipse (14.f, 7.f, 14.f, 14.f);
            g.setColour (col);
            g.fillEllipse (17.f, 10.f, 8.f, 8.f);
            g.setColour (Pal::text);
            g.setFont (uiFont (14.f, true).withExtraKerningFactor (0.04f));
            g.drawText (title, 36, 3, 170, 22, juce::Justification::centredLeft, false);
        }
        g.setColour (Pal::dim);
        g.setFont (uiFont (10.5f));
        g.drawText (hint(), getLocalBounds().withTrimmedRight (14).withHeight (kHdr - 2), juce::Justification::centredRight, false);
        { juce::ColourGradient lg (col.withAlpha (0.0f), 14.f, 0.f, col.withAlpha (0.0f), W - 14.f, 0.f, false);
          lg.addColour (0.5, col.withAlpha (0.45f)); g.setGradientFill (lg); g.fillRect (14.f, (float) kHdr, W - 28.f, 1.f); }   // ayırıcı: kenarlarda sönen, ortada efekt renginde

        // çizim alanı: çukur yuva
        juce::Path rp; rp.addRoundedRectangle (r, 12.f);
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.42f), 0.f, r.getY(), juce::Colours::black.withAlpha (0.24f), 0.f, r.getBottom(), false));
        g.fillPath (rp);
        {
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (rp, {});

            paintPlot (g, r);
        }
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawRoundedRectangle (r.reduced (0.5f), 12.f, 1.f);
        if (big && lastU >= 0.0 && timeAxis())   // sürükleme tutamacı
        {
            const float x = r.getX() + r.getWidth() * (float) juce::jlimit (0.0, 1.0, lastU);
            g.setColour (juce::Colours::white.withAlpha (scrubbing ? 1.f : 0.9f));
            g.fillRoundedRectangle (x - 6.f, r.getY() - 5.f, 12.f, 10.f, 4.f);
        }
        if (bubbleOn && bubbleTxt.isNotEmpty())   // çizerken farenin sağında anlık değer baloncuğu (sığmazsa sola geçer)
        {
            const auto f = uiFont (12.f, true);
            juce::GlyphArrangement ga; ga.addLineOfText (f, bubbleTxt, 0.f, 0.f);
            const float bw = ga.getBoundingBox (0, -1, true).getWidth() + 18.f, bh = 22.f;
            float bx = bubblePos.x + 16.f;
            if (bx + bw > W - 4.f) bx = bubblePos.x - 16.f - bw;
            const float by = juce::jlimit ((float) kHdr + 2.f, (float) getHeight() - bh - 2.f, bubblePos.y - bh * 0.5f);
            const juce::Rectangle<float> b (bx, by, bw, bh);
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.fillRoundedRectangle (b.translated (0.f, 2.f), 8.f);
            g.setColour (Pal::card.darker (0.6f).withAlpha (0.96f));
            g.fillRoundedRectangle (b, 8.f);
            g.setColour (col.withAlpha (0.75f));
            g.drawRoundedRectangle (b.reduced (0.5f), 8.f, 1.f);
            g.setColour (Pal::text);
            g.setFont (f);
            g.drawText (bubbleTxt, b, juce::Justification::centred, false);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (notch().expanded (6.f, 4.f).contains (e.position)) { last = -1; startMorph(); return; }
        if (morphing) return;
        if (nearHandle (e.position)) { scrubbing = true; last = -1; scrubTo (e.position.x); return; }
        if (e.position.y <= (float) kHdr) { last = -1; return; }   // başlık çizgisinin üstü: otomasyon yazma
        plotDown (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (scrubbing) { scrubTo (e.position.x); return; } plotDrag (e); }
    void mouseUp (const juce::MouseEvent&) override { bubbleOn = false; repaint(); if (scrubbing) { scrubbing = false; if (onScrub) onScrub (0.0, true); return; } plotUp(); }
    void mouseDoubleClick (const juce::MouseEvent& e) override { if (e.position.y <= (float) kHdr) return; plotDouble (e); }

    void showBubble (juce::Point<float> p)
    {
        const auto r = plot();
        const int i = juce::jlimit (0, kPanN - 1, juce::roundToInt ((p.x - r.getX()) / r.getWidth() * (float) (kPanN - 1)));
        bubbleTxt = valueText ? valueText (v[i]) : juce::String (v[i], 2);
        bubblePos = p; bubbleOn = true; repaint();
    }

    void draw (juce::Point<float> p, bool smooth = false)
    {
        const auto r = plot();
        const int i = juce::jlimit (0, kPanN - 1, juce::roundToInt ((p.x - r.getX()) / r.getWidth() * (float) (kPanN - 1)));
        if (smooth)   // Shift + sol tık sürükle: fırçanın geçtiği yerde çizgiyi yumuşat (ağırlıklı ortalama; üstünden tekrar geçtikçe artar)
        {
            const int a = last < 0 ? i : last, lo = juce::jmax (0, juce::jmin (a, i) - 3), hi = juce::jmin (kPanN - 1, juce::jmax (a, i) + 3);
            float src[kPanN]; std::copy (std::begin (v), std::end (v), src);
            for (int k = lo; k <= hi; ++k)
            {
                float sum = 0.f, wsum = 0.f;
                for (int j = juce::jmax (0, k - 3); j <= juce::jmin (kPanN - 1, k + 3); ++j) { const float w = (float) (4 - std::abs (j - k)); sum += src[j] * w; wsum += w; }
                v[k] = sum / wsum;
            }
            last = i;
            push();
            return;
        }
        const float pos = juce::jlimit (-1.f, 1.f, sgn() * (r.getCentreY() - p.y) / (r.getHeight() * 0.5f));
        float val = std::abs (pos - cToPos (0.f)) < 0.05f ? 0.f : posToC (pos);   // knob ayarına yapış
        const int from = last < 0 ? i : last;     // hızlı sürüklemede boşluk kalmasın: son noktadan doğrusal doldur
        const float v0 = last < 0 ? val : v[from];
        for (int k = juce::jmin (from, i); k <= juce::jmax (from, i); ++k)
            v[k] = from == i ? val : v0 + (val - v0) * (float) (k - from) / (float) (i - from);
        last = i;
        push();
    }

    void push()
    {
        editEffect (st, id, [this] (Effect& f)
        {
            if (sub >= (int) f.subs.size()) return;
            std::copy (std::begin (v), std::end (v), curveOf (sub >= 0 ? f.subs[(size_t) sub] : f, ki));
        });
        repaint();
    }
};

MadenciEditor::MadenciEditor (MadenciProcessor& p)
    : AudioProcessorEditor (&p), proc (p), timeline (p.state)
{
    setLookAndFeel (&look);
    setOpaque (true);   // paint() tüm alanı doldurur: pencere altındaki yüzeyle birleştirme / gereksiz çizim yok
    {   // loopMIDI > Windows MIDI Services loopback otomatik seçilir; bulunamazsa son kullanılan çıkış
        auto& hs = HostSeek::get();
        hs.autoOpen();
        hs.restoreLast();
    }
    addAndMakeVisible (timeline);

    // transport
    prevBtn.icon = Icon::prev();  prevBtn.setTooltip (TR ("Başa dön (Home)"));
    playBtn.icon = Icon::play();  playBtn.setTooltip (TR ("Oynat / durdur (Boşluk)"));
    playBtn.accentFill = true;
    loopBtn.icon = Icon::loop();  loopBtn.setTooltip (TR ("Seçili alanı (yoksa seçili efekti) döngüye al"));
    loopBtn.setClickingTogglesState (true);
    prevBtn.onClick = [this] { timeline.seekTo (0.0); };
    playBtn.onClick = [this] { timeline.togglePlay(); };
    loopBtn.onClick = [this] { timeline.loopOn = loopBtn.getToggleState(); };
    undoBtn.icon = Icon::undo();  undoBtn.setTooltip (TR ("Geri al (Ctrl+Z)"));
    redoBtn.icon = Icon::redo();  redoBtn.setTooltip (TR ("İleri al (Ctrl+Y / Ctrl+Shift+Z)"));
    undoBtn.onClick = [this] { stepHistory (false); };
    redoBtn.onClick = [this] { stepHistory (true); };
    fullBtn.icon = Icon::fullscreen (false);
    fullBtn.setTooltip (TR ("Tam ekran (F11 / F). Çıkış: Esc. Sağ tık: Tam / Kısmi"));
    fullBtn.onClick = [this] { toggleFullscreen(); };
    fullBtn.onRight = [this, safeThis = juce::Component::SafePointer<MadenciEditor> (this)]
    {
        juce::PopupMenu m;
        m.addItem (1, TR ("Tam"), true, fullscreen && ! fsPartial);
        m.addItem (2, TR ("Kısmi"), true, fullscreen && fsPartial);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&fullBtn), [safeThis] (int r)
        {
            if (safeThis != nullptr && r > 0) safeThis->setFullscreen (true, r == 2);
        });
    };
    settingsBtn.icon = Icon::gear();
    settingsBtn.setTooltip (TR ("Ayarlar"));
    settingsBtn.onClick = [this] { settingsPanel.toggle(); };
    for (auto* b : { &prevBtn, &playBtn, &loopBtn, &undoBtn, &redoBtn, &fullBtn, &settingsBtn }) addAndMakeVisible (b);

    // Boşluk her zaman transport'a gitsin: düğmeler odağı (ve Boşluk'la "tıklanmayı") kapmasın, odak editörde / timeline'da kalsın
    setWantsKeyboardFocus (true);
    for (auto* b : std::initializer_list<juce::Button*> { &prevBtn, &playBtn, &loopBtn, &undoBtn, &redoBtn, &fullBtn, &settingsBtn, &scanBtn }) b->setWantsKeyboardFocus (false);
    spaceHookAdd (*this);

    timeLabel.setFont (monoFont (16.f));
    timeLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (timeLabel);

    colourBtn.setTooltip (TR ("Track renkleri (DAW'daki renkler). Sol tık: aç / kapat, sağ tık: Kapalı / Tam / Kısmi"));
    colourBtn.on = Settings::get().colourMode.load() != 0;
    colourBtn.onLeft = [this] { setColourMode (Settings::get().colourMode.load() != 0 ? 0 : lastColourOn); };
    colourBtn.onRight = [this, safeThis = juce::Component::SafePointer<MadenciEditor> (this)]
    {
        juce::PopupMenu m;
        const int cur = Settings::get().colourMode.load();
        m.addItem (1, TR ("Kapalı"), true, cur == 0);
        m.addItem (2, TR ("Tam"), true, cur == 1);
        m.addItem (3, TR ("Kısmi"), true, cur == 2);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&colourBtn), [safeThis] (int r)
        {
            if (safeThis != nullptr && r > 0) safeThis->setColourMode (r - 1);
        });
    };
    addAndMakeVisible (colourBtn);


    scanBtn.setButtonText (TR ("Tara"));
    scanBtn.setTooltip (TR ("Bilinen tüm aralığı + görünen aralığı vokal duyulmadan baştan tarar; değişen / silinen yerlerin waveform'u güncellenir"));
    scanBtn.getProperties().set ("primary", true);
    scanBtn.onClick = [this] { if (timeline.busy()) timeline.cancelJob(); else timeline.scanView(); };
    addAndMakeVisible (scanBtn);

    // efekt kontrolleri (sağdan kayan kartlar)
    timeline.addChildComponent (panel);   // timeline'ın içinde: sağ tık menüsü (Pop) açılırken en öne gelir, panelin üstüne binmez
    panel.onClose = [self = juce::Component::SafePointer<MadenciEditor> (this)] (int ci)   // MSVC: iç lambda'da 'this' dış lambda sayılıyordu
    {
        juce::MessageManager::callAsync ([self, ci] { if (self != nullptr) self->removeCard (ci); });   // kart kendi tıklamasında silinmesin
    };

    for (auto* l : { &status, &timeLabel }) addAndMakeVisible (l);
    status.setJustificationType (juce::Justification::centredRight);
    status.setFont (uiFont (12.f));

    timeline.onSelectionChanged = [this] { refreshPanel(); };
    timeline.onNoSeekOutput = [this] { showToast (TR ("MIDI portu bulunamadı. loopMIDI'yi başlat veya Windows MIDI Services'te \"MADENCI\" loopback'i oluştur, sonra pencereyi yeniden aç.")); };
    seenRev = FxHistory::get().revision();
    refreshPanel();
    timerCallback();
    startTimerHz (30);   // otomasyon çalarken knob'larda akıcı yürüsün

    addChildComponent (settingsPanel);
    addChildComponent (license);   // en üstte: lisans yokken tüm arayüzü kaplar
    setSize (1120, 680);
    setResizable (true, true);
    setResizeLimits (980, 520, 7680, 4320);   // üst sınır tam ekran (8K'ya kadar) için geniş

}

MadenciEditor::~MadenciEditor()
{
    fsWin.reset();   // editör hâlâ içindeyse Component yıkıcısı çocuğu çıkarır; host sarmalayıcısı kendi editörünü siler
    if (fullscreen) { fullscreen = false; applyNativeFullscreen(); }   // host penceresi çerçevesiyle geri verilsin
    spaceHookRemove (*this); stopTimer();
    for (int i = juce::Desktop::getInstance().getNumComponents(); --i >= 0;)   // açık otomasyon / EQ penceresi editörün look'unu gösteriyordu: sarkan işaretçi çökertirdi
        if (auto* box = dynamic_cast<juce::CallOutBox*> (juce::Desktop::getInstance().getComponent (i)))
            for (int c = 0; c < box->getNumChildComponents(); ++c)
                if (auto* ae = dynamic_cast<AutoEditor*> (box->getChildComponent (c)))
                    if (ae->ed.getComponent() == this) { box->setLookAndFeel (nullptr); ae->ed = nullptr; }
    setLookAndFeel (nullptr);
}

bool MadenciEditor::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::spaceKey) return timeline.handleSpace();

    // Ctrl+Z geri al, Ctrl+Y / Ctrl+Shift+Z ileri al (macOS'ta Cmd). Yapılacak bir şey yoksa tuş tüketilmez, DAW'ın kendi Undo'su çalışır.
    const auto m = k.getModifiers();
    const int c = k.getKeyCode() < 256 ? (int) juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) k.getKeyCode()) : 0;
    if (k == juce::KeyPress::F11Key || (c == 'f' && ! m.isAnyModifierKeyDown())) { toggleFullscreen(); return true; }
    if (k == juce::KeyPress::escapeKey && settingsPanel.isVisible()) { settingsPanel.closePanel(); return true; }
    if (k == juce::KeyPress::escapeKey && fullscreen) { toggleFullscreen(); return true; }
    if (m.isCommandDown() && ! m.isAltDown())
    {
        if (c == 'z') return stepHistory (m.isShiftDown());
        if (c == 'y' && ! m.isShiftDown()) return stepHistory (true);
    }
    return false;
}

void MadenciEditor::setFullscreen (bool on, bool partial)
{
    if (fullscreen && on && partial != fsPartial) setFullscreen (false, fsPartial);   // mod değişimi: önce çık
    if (on == fullscreen) return;
    const auto& ds = juce::Desktop::getInstance().getDisplays();
    const auto* d = ds.getDisplayForRect (getScreenBounds());
    if (d == nullptr) d = ds.getPrimaryDisplay();
    if (d == nullptr) return;

    const bool go = on;
    if (go) fsPartial = partial;
    if (go) { savedW = getWidth(); savedH = getHeight(); }
    fullscreen = go;
    fullBtn.icon = Icon::fullscreen (go);
    fullBtn.setToggleState (go, juce::dontSendNotification);
    fullBtn.repaint();

    // FL Studio eklentiyi ana penceresine child olarak gömer: o pencereyi büyütmek sağa / aşağı taşar, Browser üstte kalır.
    // Orada editörü host'tan çıkarıp kendi çerçevesiz üst pencerenin içine alıyoruz (host'a boyut isteği de gitmez).
    if (go ? (partial || juce::PluginHostType().isFruityLoops()) : fsWin != nullptr)
    {
        if (go)
        {
            // Kısmi: başlık çubuklu normal pencere (görev çubuğu açık kalır), çalışma alanına oturur. Tam: çerçevesiz, monitörün tamamı.
            struct Win : juce::TopLevelWindow
            {
                std::function<void()> onClose;
                explicit Win (bool part) : TopLevelWindow ("MADENCI", false)
                {
                    addToDesktop (part ? juce::ComponentPeer::windowAppearsOnTaskbar | juce::ComponentPeer::windowHasTitleBar | juce::ComponentPeer::windowHasCloseButton : 0);
                }
                void userTriedToCloseWindow() override { if (onClose) onClose(); }
            };
            auto w = std::make_unique<Win> (partial);
            w->onClose = [safe = juce::Component::SafePointer<MadenciEditor> (this)]
            {
                juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->setFullscreen (false, safe->fsPartial); });
            };
            fsWin = std::move (w);
            fsHome = getParentComponent();
            fsWin->setBounds (partial ? d->userArea : d->totalArea);
            if (partial) if (auto* p = fsWin->getPeer()) fsWin->setBounds (p->getFrameSize().subtractedFrom (d->userArea));   // başlık çubuğu dışarıda kalsın
            fsWin->addAndMakeVisible (this);
            setBounds (fsWin->getLocalBounds());
            fsWin->setVisible (true);
            fsWin->toFront (true);
            grabKeyboardFocus();
        }
        else
        {
            setBounds (0, 0, savedW, savedH);   // host sarmalayıcısına dönmeden önce: eski boyuta dönünce host'a gereksiz boyut isteği gitmesin
            if (fsHome != nullptr) fsHome->addAndMakeVisible (this);
            fsWin.reset();
        }
        return;
    }

    applyNativeFullscreen();   // önce pencere (çerçeve + konum), sonra içerik boyutu; host bazen boyutu kendi ayarlar, o yüzden bir kez daha
    if (go) { const auto a = d->totalArea; setSize (a.getWidth(), a.getHeight()); }
    else setSize (savedW, savedH);
    juce::Timer::callAfterDelay (150, [safe = juce::Component::SafePointer<MadenciEditor> (this)] { if (safe != nullptr) safe->applyNativeFullscreen(); });
}

bool MadenciEditor::stepHistory (bool redo)
{
    auto& h = FxHistory::get();
    if (redo ? ! h.canRedo() : ! h.canUndo()) return false;
    if (juce::ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown()) return true;   // sürükleme sürerken geçmişe dokunma (tuşu yine de tüket)
    if (! (redo ? h.redo() : h.undo())) return false;
    seenRev = h.revision();
    timeline.historyApplied();
    return true;
}

void MadenciEditor::setColourMode (int m)
{
    if (m > 0) lastColourOn = m;
    Settings::get().colourMode = m;
    Settings::get().save();
    colourBtn.on = m != 0;
    colourBtn.repaint();
    timeline.repaint();
}

void MadenciEditor::showToast (const juce::String& m)
{
    toastText = m;
    toastUntil = juce::Time::getMillisecondCounter() + 6000;
}

// EQ penceresi: otomasyon penceresiyle aynı çerçeve (başlık, çentikle büyüt / küçült, çukur çizim alanı). X = frekans (20 Hz .. 20 kHz, logaritmik), Y = kazanç (±18 dB).
// Sol üstte mod: Off = bantlar efektin sabit EQ'sunu değiştirir (otomasyon duyulmaz). Write = çalarken bantları hareket ettir, hareket efektin penceresine kaydedilir (EQ otomasyonu). Read = otomasyon çalınır, bantlar izlenir (düzenlenmez);
// altta zaman şeridi: anahtar kareler (elmaslar), oynatma konumu, sürükle = konuma git, çift tık = otomasyonu sil.
// Pro-Q gibi: çift tık = bant ekle / sil, sürükle = frekans + kazanç (Shift = ince), tekerlek = Q, sağ tık (bant) = tür / sil.
// EQ otomasyon modu: Off (anahtarlar duyulmaz) / Write (çalarken kaydeder) / Read (anahtarları çalar)
struct ModeBar : juce::Component
{
    int sel = 0;
    juce::Colour col;
    std::function<void (int)> onPick;
    ModeBar() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    int segAt (float x) const { return juce::jlimit (0, 2, (int) (x / ((float) getWidth() / 3.f))); }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.30f)); g.fillRoundedRectangle (r, 8.f);
        g.setColour (juce::Colours::white.withAlpha (0.07f)); g.drawRoundedRectangle (r.reduced (0.5f), 8.f, 1.f);
        static const char* const names[] = { "Off", "Write", "Read" };
        const float w = r.getWidth() / 3.f;
        const auto hot = getMouseXYRelative();
        for (int i = 0; i < 3; ++i)
        {
            const auto seg = juce::Rectangle<float> (r.getX() + w * (float) i, r.getY(), w, r.getHeight()).reduced (2.f);
            const bool on = i == sel, over = isMouseOver() && segAt ((float) hot.x) == i;
            if (on) { g.setColour (i == 1 ? juce::Colour (0xffff5a52) : i == 2 ? col : juce::Colours::white.withAlpha (0.22f)); g.fillRoundedRectangle (seg, 6.f); }
            else if (over) { g.setColour (juce::Colours::white.withAlpha (0.08f)); g.fillRoundedRectangle (seg, 6.f); }
            g.setColour (on ? (i == 0 ? Pal::text : Pal::bg) : over ? Pal::text : Pal::dim);
            g.setFont (uiFont (11.f, true));
            g.drawText (names[i], seg.toNearestInt(), juce::Justification::centred, false);
        }
    }
    void mouseMove (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! e.mouseWasClicked() || e.mods.isPopupMenu()) return;
        const int i = segAt (e.position.x);
        if (i != sel && onPick) onPick (i);
    }
};

// Yerinde radix-2 FFT (spektrum için)
static void specFft (float* re, float* im, int n)
{
    for (int i = 1, j = 0; i < n; ++i)
    {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); }
    }
    for (int len = 2; len <= n; len <<= 1)
    {
        const float a = -juce::MathConstants<float>::twoPi / (float) len, wr = std::cos (a), wi = std::sin (a);
        for (int i = 0; i < n; i += len)
        {
            float cr = 1.f, ci = 0.f;
            for (int k = 0; k < len / 2; ++k)
            {
                const int u = i + k, v = i + k + len / 2;
                const float tr = re[v] * cr - im[v] * ci, ti = re[v] * ci + im[v] * cr;
                re[v] = re[u] - tr; im[v] = im[u] - ti; re[u] += tr; im[u] += ti;
                const float nr = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = nr;
            }
        }
    }
}

struct EqEditor : AutoEditor
{
    static constexpr float kF0 = 20.f, kF1 = 20000.f, kRng = 18.f;
    static constexpr int kStrip = 18;
    static constexpr double kUiSr = 48000.0;
    int mode = 0;                   // 0 Off, 1 Write, 2 Read (Effect::eqMode)
    bool live = false;              // mode != Off: zaman şeridi görünür, bantlar çalma konumunu izler
    ModeBar bar;
    static constexpr int kSpecN = 4096, kCols = 240;   // FFT boyutu / log frekans sütunu sayısı
    float spec[kCols];                                 // gösterilen spektrum (dB, +4.5 dB/oktav eğimli)
    unsigned specW = 0; int specIdle = 0, tapId = 0;
    EqState base, cur;              // base: efektin sabit EQ'su, cur: ekrandaki (live: çalma konumundaki)
    std::vector<EqKey> keys;        // otomasyon anahtarları (yalnızca live yazar)
    int sel = -1, hover = -1, drag = -1;
    bool gone = false;              // efekt silindi / alt efekt kalktı: düzenleme kapalı
    bool touching = false;          // bant tutuluyor: live'da çalma ilerledikçe kayıt sürer
    float lastW = -1.f, tol = 0.003f;
    juce::Point<float> downNode;
    int newIdx = -1; juce::uint32 newT = 0;   // son basışta oluşan bant: aynı çift tıkın 2. basışı silmesin
    static constexpr float kEdge = 12.f;      // sol / sağ kenar bölgesi (px): burada oluşturulan bant Low Cut / High Cut olur

    EqEditor (std::shared_ptr<TrackState> s, const Effect& e, int sb)
        : AutoEditor (std::move (s), e, 9, sb, "EQ", {}, {})
    {
        const Effect& x = sb >= 0 ? e.subs[(size_t) sb] : e;
        base = cur = x.eq; keys = x.eqa;
        mode = juce::jlimit (0, 2, x.eqMode); live = mode != 0;
        tol = juce::jlimit (1e-5f, 0.003f, (float) (0.02 / juce::jmax (0.05, e.length)));   // anahtar aralığı en az ~20 ms
        if (live && ! keys.empty()) cur = eqAt (base, keys, 0.0);
        std::fill (std::begin (spec), std::end (spec), -120.f);
        tapId = x.id; specTap().id.store (tapId);   // motor bu efektin sesini kaydetmeye başlar
        bar.sel = mode; bar.col = col;
        bar.onPick = [this] (int m) { setMode (m); };
        addAndMakeVisible (bar);
    }

    ~EqEditor() override { int t = tapId; specTap().id.compare_exchange_strong (t, 0); }

    bool plainHeader() const override { return true; }

    void updateSpec()
    {
        auto& T = specTap();
        const unsigned w = T.wr.load (std::memory_order_acquire);
        const bool fresh = w != specW && w >= (unsigned) kSpecN;
        specIdle = w != specW ? 0 : specIdle + 1; specW = w;
        bool changed = false;
        if (fresh)
        {
            static float re[kSpecN], im[kSpecN], mag[kSpecN / 2];
            for (int i = 0; i < kSpecN; ++i)
            {
                const float win = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) (kSpecN - 1));
                re[i] = T.buf[(w - (unsigned) kSpecN + (unsigned) i) & (unsigned) (SpecTap::N - 1)] * win; im[i] = 0.f;
            }
            specFft (re, im, kSpecN);
            for (int k = 0; k < kSpecN / 2; ++k) mag[k] = 4.f * std::sqrt (re[k] * re[k] + im[k] * im[k]) / (float) kSpecN;   // tam ölçekli sinüs = 0 dB
            const double binHz = T.sr.load() / (double) kSpecN;
            const auto fc = [] (float c) { return kF0 * std::pow (kF1 / kF0, c / (float) (kCols - 1)); };
            for (int c = 0; c < kCols; ++c)
            {
                const double b0 = (double) fc ((float) c - 0.5f) / binHz, b1 = (double) fc ((float) c + 0.5f) / binHz;
                float m = 0.f;
                if (b1 - b0 < 1.0)   // dar sütun: iki bin arasında doğrusal
                {
                    const double b = juce::jlimit (1.0, (double) kSpecN / 2 - 2, 0.5 * (b0 + b1)); const int i = (int) b; const float fr = (float) (b - i);
                    m = mag[i] * (1.f - fr) + mag[i + 1] * fr;
                }
                else for (int i = juce::jmax (1, (int) b0); i <= juce::jmin (kSpecN / 2 - 1, (int) b1); ++i) m = juce::jmax (m, mag[i]);
                const float db = 20.f * std::log10 (juce::jmax (m, 1e-6f)) + 4.5f * std::log2 (fc ((float) c) / 1000.f);
                spec[c] += (db - spec[c]) * (db > spec[c] ? 0.6f : 0.15f);   // hızlı çıkış, yavaş iniş
            }
            changed = true;
        }
        else if (specIdle > 6)   // ses yok: spektrum yavaşça iner
            for (auto& v : spec) if (v > -119.f) { v -= 3.f; changed = true; }
        if (changed) repaint();
    }
    void resized() override { bar.setBounds (12, 3, 138, 22); }

    void setMode (int m)
    {
        if (m == mode) return;
        if ((drag >= 0 || touching)) if (auto* h = FxHistory::peek()) h->endGesture();
        mode = m; live = m != 0; bar.sel = m; bar.repaint();
        touching = false; drag = -1; lastW = -1.f; bubbleOn = false;
        cur = live ? eqAt (base, keys, lastU >= 0.0 ? lastU : 0.0) : base;
        editEffect (st, id, [this, m] (Effect& f)
        {
            if (sub >= (int) f.subs.size()) return;
            (sub >= 0 ? f.subs[(size_t) sub] : f).eqMode = m;
        });
        repaint();
    }

    bool timeAxis() const override { return false; }
    juce::String hint() const override { return {}; }

    juce::Rectangle<float> graph() const { auto r = plot(); r.removeFromBottom ((float) kStrip + 2.f); return r; }
    juce::Rectangle<float> strip() const { auto r = plot(); return r.removeFromBottom ((float) kStrip); }
    float xOf (float f) const { const auto r = graph(); return r.getX() + r.getWidth() * std::log (f / kF0) / std::log (kF1 / kF0); }
    float fOf (float x) const { const auto r = graph(); const float t = r.getWidth() > 1.f ? (x - r.getX()) / r.getWidth() : 0.f; return kF0 * std::pow (kF1 / kF0, juce::jlimit (0.f, 1.f, t)); }
    float yG (float g) const { const auto r = graph(); return r.getCentreY() - g / kRng * r.getHeight() * 0.5f; }
    float gOfY (float y) const { const auto r = graph(); if (r.getHeight() <= 1.f) return 0.f; return juce::jlimit (-kRng, kRng, (r.getCentreY() - y) / (r.getHeight() * 0.5f) * kRng); }
    static bool flat (int t) { return t == EqLowCut || t == EqHighCut || t == EqNotch; }   // kazancı olmayan türler: düğüm 0 dB'de
    juce::Point<float> nodeAt (int i) const { const auto& b = cur.b[i]; return { xOf (b.f), yG (flat (b.type) ? 0.f : b.g) }; }
    juce::Colour bandCol (int i) const { return col.withRotatedHue (0.09f * (float) i).brighter (0.25f); }
    bool canWrite() const { return ! gone && (mode == 0 || (mode == 1 && lastU >= 0.0)); }   // Read: düzenlenmez; Write: oynatma konumu efektin penceresinde olmalı

    int hit (juce::Point<float> p) const
    {
        int best = -1; float bd = 14.f * 14.f;
        for (int i = 0; i < kEqN; ++i)
            if (cur.b[i].on) { const float d = nodeAt (i).getDistanceSquaredFrom (p); if (d <= bd) { bd = d; best = i; } }
        return best;
    }

    static juce::String fText (float f) { return f >= 1000.f ? juce::String (f / 1000.f, f >= 10000.f ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (f)) + " Hz"; }
    juce::String bandText (int i) const
    {
        const auto& b = cur.b[i];
        return fText (b.f) + (flat (b.type) ? juce::String() : "   " + juce::String (b.g >= 0.f ? "+" : "") + juce::String (b.g, 1) + " dB") + "   Q " + juce::String (b.q, 2);
    }
    void showBand (int i, juce::Point<float> p) { bubbleTxt = bandText (i); bubblePos = p; bubbleOn = true; repaint(); }
    void showHint (juce::Point<float> p) { bubbleTxt = mode == 2 ? TR ("Read: düzenlemek için Write / Off seç") : TR ("Efekt penceresinde oynat"); bubblePos = p; bubbleOn = true; repaint(); }

    // ---- yazma ----
    void pushEq()
    {
        editEffect (st, id, [this] (Effect& f)
        {
            if (sub >= (int) f.subs.size()) return;
            auto& x = sub >= 0 ? f.subs[(size_t) sub] : f;
            x.eq = base; x.eqa = keys;
        });
        repaint();
    }
    void writeKey (float u, const EqState& s)
    {
        u = juce::jlimit (0.f, 1.f, u);
        if (keys.empty()) keys.push_back ({ 0.f, base });   // ilk yazımda başlangıç = sabit EQ: değişiklik yalnızca yazılan yerden başlar
        if (touching && lastW >= 0.f && u > lastW)   // basılı tutarken çalma İLERLEDİ: aradaki eski anahtarlar silinir (üzerine yazma). Geri sarma / loop başa dönüşü silmez
        {
            const float lo = lastW, hi = u;
            keys.erase (std::remove_if (keys.begin(), keys.end(), [lo, hi] (const EqKey& k) { return k.u > lo && k.u < hi; }), keys.end());
        }
        const auto it = std::find_if (keys.begin(), keys.end(), [&] (const EqKey& k) { return std::abs (k.u - u) <= tol; });
        if (it != keys.end()) it->s = s;
        else keys.insert (std::upper_bound (keys.begin(), keys.end(), u, [] (float x, const EqKey& k) { return x < k.u; }), EqKey { u, s });
        lastW = u;
    }
    void commit() { if (mode == 1) writeKey ((float) lastU, cur); else base = cur; pushEq(); }

    // Undo / Redo, timeline düzenlemesi ya da başka pencere EQ'yu değiştirdiyse pencere eski kopyasını geri yazıp ezmesin: boştayken modelden yenile
    void syncModel()
    {
        const auto fx = st->getEffects();
        for (const auto& e : *fx)
        {
            if (e.id != id) continue;
            if (sub >= (int) e.subs.size()) break;
            const auto& x = sub >= 0 ? e.subs[(size_t) sub] : e;
            const int m = juce::jlimit (0, 2, x.eqMode);
            gone = false;
            const bool same = x.eq == base && m == mode && x.eqa.size() == keys.size()
                           && std::equal (keys.begin(), keys.end(), x.eqa.begin(), [] (const EqKey& a, const EqKey& b) { return a.u == b.u && a.s == b.s; });
            if (same) return;
            base = x.eq; keys = x.eqa;
            if (m != mode) { mode = m; live = m != 0; bar.sel = m; bar.repaint(); }
            cur = live ? eqAt (base, keys, lastU >= 0.0 ? lastU : 0.0) : base;
            hover = -1; repaint();
            return;
        }
        gone = true;
    }

    void tick() override
    {
        updateSpec();
        if (touching) { if (live && lastU >= 0.0 && (float) lastU != lastW) { writeKey ((float) lastU, cur); pushEq(); } return; }
        syncModel();
        if (! live) return;
        const auto n = eqAt (base, keys, lastU >= 0.0 ? lastU : 0.0);
        if (! (n == cur)) { cur = n; repaint(); }
    }

    // ---- fare ----
    void mouseMove (const juce::MouseEvent& e) override
    {
        AutoEditor::mouseMove (e);
        const int h = hit (e.position);
        if (h != hover) { hover = h; repaint(); }
        if (h >= 0) setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    int newBand (juce::Point<float> p)
    {
        int fr = -1;
        for (int i = 0; i < kEqN && fr < 0; ++i) if (! cur.b[i].on) fr = i;
        if (fr < 0) return -1;
        const auto r = graph();
        auto& b = cur.b[fr];
        b = EqBand(); b.on = true; b.f = fOf (p.x); b.g = gOfY (p.y); if (std::abs (b.g) < 0.2f) b.g = 0.f;
        if (p.x - r.getX() < kEdge) { b.type = EqLowCut; b.q = 0.71f; b.g = 0.f; }
        else if (r.getRight() - p.x < kEdge) { b.type = EqHighCut; b.q = 0.71f; b.g = 0.f; }
        return fr;
    }
    void plotDown (const juce::MouseEvent& e) override
    {
        const auto p = e.position;
        int h = hit (p);
        if (h < 0 && strip().expanded (0.f, 4.f).contains (p)) { scrubbing = true; last = -1; scrubTo (p.x); return; }   // düğüm öncelikli: grafiğin alt kenarındaki (-18 dB) düğüm şeridi kaydırmasın
        if (e.mods.isPopupMenu()) { if (h >= 0) { sel = h; bandMenu (h); } return; }
        if (h < 0)   // boşluğa bas: bant oluşur, basılı tutup sürükleyerek ayarlanır (sol / sağ kenar = Low / High Cut)
        {
            sel = -1; repaint();
            if (! graph().contains (p)) return;
            if (! canWrite()) { showHint (p); return; }
            FxHistory::get().beginGesture();
            h = newBand (p);
            if (h < 0) { if (auto* g = FxHistory::peek()) g->endGesture(); return; }
            newIdx = h; newT = juce::Time::getMillisecondCounter();
            sel = h; commit();
        }
        else
        {
            sel = h; repaint();
            if (! canWrite()) { showHint (p); return; }
            FxHistory::get().beginGesture();
        }
        drag = h; touching = true; lastW = -1.f; downNode = nodeAt (h);
    }
    void plotDrag (const juce::MouseEvent& e) override
    {
        if (drag < 0 || ! canWrite()) return;
        const float k = e.mods.isShiftDown() ? 0.15f : 1.f;
        const auto d = (e.position - e.getMouseDownPosition().toFloat()) * k;
        auto& b = cur.b[drag];
        b.f = juce::jlimit (kF0, kF1, fOf (downNode.x + d.x));
        if (! flat (b.type)) { b.g = gOfY (downNode.y + d.y); if (std::abs (b.g) < 0.2f) b.g = 0.f; }
        commit();
        showBand (drag, e.position);
    }
    void plotUp() override
    {
        if (drag >= 0 || touching) if (auto* h = FxHistory::peek()) h->endGesture();
        drag = -1; touching = false; lastW = -1.f;
    }
    void plotDouble (const juce::MouseEvent& e) override
    {
        const auto p = e.position;
        if (strip().contains (p)) { if (mode != 2 && ! keys.empty()) { FxHistory::Group gg; keys.clear(); pushEq(); } return; }   // zaman şeridi: otomasyonu sil
        if (! graph().contains (p)) return;
        if (! canWrite()) { showHint (p); return; }
        const int h = hit (p);
        if (h < 0 || (h == newIdx && juce::Time::getMillisecondCounter() - newT < 600)) return;   // ekleme artık basınca olur; çift tıkın ilk basışı yeni bandı oluşturduysa silme
        FxHistory::Group gg;
        cur.b[h].on = false; if (sel == h) sel = -1; drag = -1;   // düğüme çift tık: sil
        commit();
    }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const int h = hit (e.position), i = h >= 0 ? h : sel;
        if (i < 0 || ! cur.b[i].on || ! canWrite()) return;
        FxHistory::Group gg;
        cur.b[i].q = juce::jlimit (0.1f, 18.f, cur.b[i].q * std::exp ((w.isReversed ? -w.deltaY : w.deltaY) * 3.f));
        commit();
    }
    struct TypeItem : juce::PopupMenu::CustomComponent
    {
        int type; bool on; juce::Colour c; juce::String name;
        TypeItem (int t, bool isOn, juce::Colour col, juce::String n) : juce::PopupMenu::CustomComponent (true), type (t), on (isOn), c (col), name (std::move (n)) {}
        void getIdealSize (int& w, int& h) override { w = 176; h = 32; }
        juce::Path shape (juce::Rectangle<float> r) const   // türün frekans yanıtı küçük çizimi
        {
            const auto sg = [] (float x) { return 1.f / (1.f + std::exp (-x)); };
            juce::Path p;
            for (int n = 0; n <= 24; ++n)
            {
                const float x = (float) n / 24.f; float y = 0.5f;
                switch (type)
                {
                    case EqLowShelf:  y = 0.68f - 0.42f * (1.f - sg ((x - 0.5f) * 10.f)); break;
                    case EqHighShelf: y = 0.68f - 0.42f * sg ((x - 0.5f) * 10.f); break;
                    case EqLowCut:    y = 0.28f + 0.55f * (1.f - sg ((x - 0.4f) * 12.f)); break;
                    case EqHighCut:   y = 0.28f + 0.55f * sg ((x - 0.6f) * 12.f); break;
                    case EqNotch:     y = 0.28f + 0.55f * std::exp (-std::pow ((x - 0.5f) / 0.08f, 2.f)); break;
                    default:          y = 0.78f - 0.55f * std::exp (-std::pow ((x - 0.5f) / 0.2f, 2.f)); break;
                }
                const float px = r.getX() + r.getWidth() * x, py = r.getY() + r.getHeight() * y;
                if (n == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
            }
            return p;
        }
        void paint (juce::Graphics& g) override
        {
            const auto b = getLocalBounds().toFloat().reduced (3.f, 1.f);
            const bool hot = isItemHighlighted();
            if (hot) { g.setColour (c.withAlpha (0.20f)); g.fillRoundedRectangle (b, 7.f); }
            if (type < 0)   // Sil
            {
                g.setColour (hot ? Pal::head.brighter (0.2f) : Pal::head.withAlpha (0.85f)); g.setFont (uiFont (13.f, true));
                g.drawText (name, b.withTrimmedLeft (12.f).toNearestInt(), juce::Justification::centredLeft, false);
                return;
            }
            const auto ic = juce::Rectangle<float> (b.getX() + 8.f, b.getCentreY() - 8.f, 30.f, 16.f);
            g.setColour (hot || on ? c : Pal::dim);
            g.strokePath (shape (ic), juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (on || hot ? Pal::text : Pal::dim.brighter (0.25f)); g.setFont (uiFont (13.f, on));
            g.drawText (name, b.withTrimmedLeft (48.f).toNearestInt(), juce::Justification::centredLeft, false);
            if (on) { g.setColour (c); g.fillEllipse (b.getRight() - 16.f, b.getCentreY() - 3.f, 6.f, 6.f); }
        }
    };

    void bandMenu (int i)
    {
        static const char* const names[] = { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch" };
        juce::PopupMenu m;
        const auto bc = bandCol (i);
        for (int t = 0; t < kNumEqTypes; ++t) m.addCustomItem (t + 1, std::make_unique<TypeItem> (t, cur.b[i].type == t, bc, names[t]));
        m.addSeparator();
        m.addCustomItem (100, std::make_unique<TypeItem> (-1, false, Pal::head, TR ("Sil")));
        juce::Component::SafePointer<EqEditor> sp (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMinimumWidth (176), [sp, i] (int r)
        {
            if (sp == nullptr || r == 0 || ! sp->canWrite()) return;
            FxHistory::Group gg;
            auto& b = sp->cur.b[i];
            if (r == 100) { b.on = false; if (sp->sel == i) sp->sel = -1; }
            else { b.type = r - 1; b.q = b.type == EqBell || b.type == EqNotch ? 1.f : 0.71f; }
            sp->commit();
        });
    }

    // ---- çizim ----
    void paintPlot (juce::Graphics& g, juce::Rectangle<float> full) override
    {
        const auto r = graph();
        const auto stroke = [] (float w) { return juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded); };
        {
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (r.toNearestInt());
            for (float dec : { 10.f, 100.f, 1000.f, 10000.f })   // ızgara: 1-2-5 dizisi
                for (float m : { 1.f, 2.f, 5.f })
                {
                    const float f = dec * m;
                    if (f < kF0 || f > kF1) continue;
                    g.setColour (juce::Colours::white.withAlpha (m == 1.f ? 0.07f : 0.035f));
                    g.fillRect (xOf (f) - 0.5f, r.getY(), 1.f, r.getHeight());
                }
            g.setColour (juce::Colours::white.withAlpha (0.04f));
            for (float d : { -12.f, -6.f, 6.f, 12.f }) g.fillRect (r.getX(), yG (d) - 0.5f, r.getWidth(), 1.f);
            g.setColour (juce::Colours::white.withAlpha (0.18f));   // 0 dB
            { const float dash[] = { 3.f, 4.f }, y0 = yG (0.f); g.drawDashedLine (juce::Line<float> (r.getX(), y0, r.getRight(), y0), dash, 2, 1.f); }
            g.setColour (Pal::dim.withAlpha (0.75f));
            g.setFont (uiFont (9.f));
            for (const auto& t : { std::pair<float, const char*> { 100.f, "100" }, { 1000.f, "1k" }, { 10000.f, "10k" } })
                g.drawText (t.second, juce::Rectangle<float> (xOf (t.first) + 3.f, r.getBottom() - 13.f, 28.f, 11.f).toNearestInt(), juce::Justification::centredLeft, false);
            g.drawText ("+12", juce::Rectangle<float> (r.getX() + 5.f, yG (12.f) + 1.f, 26.f, 11.f).toNearestInt(), juce::Justification::centredLeft, false);
            g.drawText ("-12", juce::Rectangle<float> (r.getX() + 5.f, yG (-12.f) - 12.f, 26.f, 11.f).toNearestInt(), juce::Justification::centredLeft, false);

            if (spec[0] > -118.f || spec[kCols / 2] > -118.f || spec[kCols - 1] > -118.f)   // spektrum (EQ sonrası ses)
            {
                juce::Path line, fill;
                const auto yS = [&] (float db) { return r.getBottom() - juce::jlimit (0.f, 1.f, (db + 96.f) / 90.f) * r.getHeight(); };
                for (int c = 0; c < kCols; ++c)
                {
                    const float x = r.getX() + r.getWidth() * (float) c / (float) (kCols - 1), y = yS (spec[c]);
                    if (c == 0) { line.startNewSubPath (x, y); fill.startNewSubPath (x, r.getBottom()); fill.lineTo (x, y); }
                    else { line.lineTo (x, y); fill.lineTo (x, y); }
                }
                fill.lineTo (r.getRight(), r.getBottom()); fill.closeSubPath();
                g.setColour (Pal::text.withAlpha (0.09f)); g.fillPath (fill);
                g.setColour (Pal::text.withAlpha (0.28f)); g.strokePath (line, juce::PathStrokeType (1.f));
            }
            const double usr = juce::jmax (8000.0, specTap().sr.load());   // eğri motorun gerçek örnekleme hızıyla çizilir
            EqCoef cf[kEqN];
            for (int i = 0; i < kEqN; ++i) cf[i] = eqDesign (cur.b[i], usr);
            const auto resp = [&] (float f, int only)
            {
                double db = 0.0;
                for (int i = 0; i < kEqN; ++i) if (cur.b[i].on && (only < 0 || only == i)) db += eqMagDb (cf[i], (double) f, usr);
                return juce::jlimit (-kRng, kRng, (float) db);
            };
            const int N = juce::jmax (48, (int) (r.getWidth() * 0.5f));
            const auto build = [&] (int only, juce::Path& line, juce::Path& fill)
            {
                for (int n = 0; n <= N; ++n)
                {
                    const float x = r.getX() + r.getWidth() * (float) n / (float) N, y = yG (resp (kF0 * std::pow (kF1 / kF0, (float) n / (float) N), only));
                    if (n == 0) { line.startNewSubPath (x, y); fill.startNewSubPath (x, yG (0.f)); fill.lineTo (x, y); }
                    else { line.lineTo (x, y); fill.lineTo (x, y); }
                }
                fill.lineTo (r.getRight(), yG (0.f)); fill.closeSubPath();
            };
            if (sel >= 0 && cur.b[sel].on)   // seçili bandın kendi eğrisi
            {
                juce::Path l, f; build (sel, l, f);
                g.setColour (bandCol (sel).withAlpha (0.16f)); g.fillPath (f);
            }
            juce::Path line, fill; build (-1, line, fill);
            juce::ColourGradient fg (col.withAlpha (0.42f), 0.f, r.getY(), col.withAlpha (0.42f), 0.f, r.getBottom(), false);
            fg.addColour (juce::jlimit (0.01, 0.99, (double) ((yG (0.f) - r.getY()) / r.getHeight())), col.withAlpha (0.02f));
            g.setGradientFill (fg); g.fillPath (fill);
            g.setColour (col.withAlpha (0.20f)); g.strokePath (line, stroke (7.f));
            g.setColour (col.brighter (0.3f));   g.strokePath (line, stroke (2.4f));

            for (int i = 0; i < kEqN; ++i)   // düğümler
            {
                if (! cur.b[i].on) continue;
                const auto p = nodeAt (i); const bool s = i == sel, h = i == hover || i == drag; const auto c = bandCol (i);
                g.setColour (c.withAlpha (s || h ? 0.45f : 0.25f)); g.fillEllipse (p.x - 9.f, p.y - 9.f, 18.f, 18.f);
                g.setColour (c); g.fillEllipse (p.x - 5.5f, p.y - 5.5f, 11.f, 11.f);
                g.setColour (Pal::bg); g.setFont (uiFont (8.5f, true));
                g.drawText (juce::String (i + 1), juce::Rectangle<float> (p.x - 6.f, p.y - 6.f, 12.f, 12.f).toNearestInt(), juce::Justification::centred, false);
                if (s) { g.setColour (juce::Colours::white.withAlpha (0.9f)); g.drawEllipse (p.x - 8.f, p.y - 8.f, 16.f, 16.f, 1.3f); }
            }
            g.setColour (Pal::dim.withAlpha (0.95f));
            g.setFont (uiFont (10.f, true).withExtraKerningFactor (0.04f));
            if (sel >= 0 && cur.b[sel].on)
            {
                static const char* const names[] = { "BELL", "LOW SHELF", "HIGH SHELF", "LOW CUT", "HIGH CUT", "NOTCH" };
                g.drawText (juce::String (sel + 1) + "  " + names[cur.b[sel].type] + "   " + bandText (sel), r.reduced (10.f, 6.f).toNearestInt(), juce::Justification::topLeft, false);
            }
        }

        // zaman şeridi (Off / Write / Read hepsinde): anahtar kareler + oynatma konumu (x = otomasyon penceresi boyunca, çizim alanının tam genişliği)
        {
            const auto st = strip();
            g.setColour (juce::Colours::white.withAlpha (0.06f));
            g.fillRect (st.getX(), st.getY() - 1.f, st.getWidth(), 1.f);
            g.fillRect (st.getX(), st.getCentreY() - 0.5f, st.getWidth(), 1.f);
            for (const auto& k : keys)
            {
                const float x = st.getX() + st.getWidth() * k.u, y = st.getCentreY() - 1.f;
                juce::Path d; d.startNewSubPath (x, y - 4.f); d.lineTo (x + 3.5f, y); d.lineTo (x, y + 4.f); d.lineTo (x - 3.5f, y); d.closeSubPath();
                g.setColour (col.brighter (0.3f)); g.fillPath (d);
            }
            if (lastU >= 0.0)
            {
                const float x = st.getX() + st.getWidth() * (float) juce::jlimit (0.0, 1.0, lastU);
                g.setColour (juce::Colours::white.withAlpha (0.9f)); g.fillRect (x - 0.75f, st.getY() + 1.f, 1.5f, st.getHeight() - 2.f);
            }
            else { g.setColour (Pal::dim.withAlpha (0.8f)); g.setFont (uiFont (9.f)); g.drawText (TR ("Oynatma efekt penceresinde değil"), st.toNearestInt(), juce::Justification::centred, false); }
        }
        (void) full;
    }
};

// Otomasyon / EQ penceresi: küçük = düğmenin yanında callout; çentikle aynı pencerede büyür (plugin ekranının ortası) / küçülür
static void launchAuto (std::unique_ptr<AutoEditor> ae, juce::Rectangle<int> target, juce::Component::SafePointer<juce::Component> ed)
{
    ae->ed = ed; ae->target = target;
    juce::Component::SafePointer<AutoEditor> sp (ae.get());
    auto& box = juce::CallOutBox::launchAsynchronously (std::move (ae), target, nullptr);
    if (ed != nullptr) box.setLookAndFeel (&ed->getLookAndFeel());   // masaüstündeki kutu editörün görünümünü almaz: kart çerçevesi (Look.h) için verilir
    juce::MessageManager::callAsync ([sp] { if (sp != nullptr) sp->grabKeyboardFocus(); });   // Boşluk için klavye odağı
}

void MadenciEditor::hookAuto (AutoEditor& ae, int eid, int sub)
{
    juce::Component::SafePointer<MadenciEditor> sp (this);
    auto win = [sp, eid, sub] (double& a, double& b) -> bool   // seçili efektin otomasyon penceresi (saniye)
    {
        if (sp == nullptr) return false;
        std::shared_ptr<TrackState> ts; Effect fx;
        if (! sp->timeline.getSelected (ts, fx) || fx.id != eid || sub >= (int) fx.subs.size()) return false;
        const double bpm = effBpm (ts->hostBpm);
        if (sub >= 0) modWindowSub (fx, sub, bpm, a, b); else modWindow (fx, fx.start, fx.length, bpm, a, b);
        return true;
    };
    ae.playU = [sp, win] () -> double
    {
        double a, b;
        if (! win (a, b)) return -1.0;
        const double now = sp->timeline.shownTime();
        return now < a || now > b ? -1.0 : b > a ? (now - a) / (b - a) : 0.0;
    };
    ae.onScrub = [sp, win] (double u, bool done)
    {
        double a, b;
        if (sp == nullptr) return;
        if (done) sp->timeline.scrubEnd();
        else if (win (a, b)) sp->timeline.scrubTime (a + juce::jlimit (0.0, 1.0, u) * (b - a));
    };
    ae.onSpace = [sp] { if (sp != nullptr) sp->timeline.handleSpace(); };
    ae.onBig = [sp, win] (bool on)
    {
        if (sp == nullptr) return;
        sp->timeline.setAutoLoop (on ? std::function<bool (double&, double&)> (win) : nullptr);
    };
}

void MadenciEditor::openEq (juce::Component& src, int sub)
{
    std::shared_ptr<TrackState> t; Effect e;
    if (! timeline.getSelected (t, e) || sub >= (int) e.subs.size()) return;
    auto ed = std::make_unique<EqEditor> (t, e, sub);
    hookAuto (*ed, e.id, sub);
    launchAuto (std::move (ed), src.getScreenBounds(), this);
}

void MadenciEditor::openAuto (int ki, juce::Component& src, int sub)
{
    std::shared_ptr<TrackState> t; Effect e;
    if (! timeline.getSelected (t, e) || sub >= (int) e.subs.size()) return;
    const auto& x = sub >= 0 ? e.subs[(size_t) sub] : e;
    auto& kn = static_cast<Knob&> (src);
    auto val = [&kn] (double v) { return kn.text (v); };
    juce::String ttl = kn.name.toUpperCase(), top = val (kn.getMaximum()), bot = val (kn.getMinimum());
    if (ki == 4) { ttl = "PAN"; top = TR ("SOL"); bot = TR ("SAĞ"); }
    else if (ki == 6) { ttl = "DRY/WET"; top = "WET"; bot = "DRY"; }
    else if (ki < 3 && ki == fxInfo (x.type).n - 1) { ttl = TR ("SEVİYE"); top = TR ("YÜKSEK"); bot = TR ("SESSİZ"); }
    // fare baloncuğu: eğri değeri -> knob'un gösterdiği gerçek değer (motorla aynı eşleme, bkz. autoShown)
    juce::Component::SafePointer<Knob> ks (&kn);
    const double base = kn.getValue(), mn = kn.getMinimum(), mx = kn.getMaximum();
    const bool lvl = ki < 3 && ki == fxInfo (x.type).n - 1;
    auto valueText = [ks, base, mn, mx, ki, lvl] (float c) -> juce::String
    {
        double out;
        if (ki == 4) out = juce::jlimit (-1.0, 1.0, base / 100.0 + c) * 100.0;
        else if (ki == 6) { const double w = base / 100.0; out = (c < 0.f ? w * (1.0 + c) : w + (1.0 - w) * c) * 100.0; }
        else if (lvl) out = base * (c < 0.f ? 1.0 + c : 1.0 + 0.5 * c);
        else out = c < 0.f ? base + (base - mn) * c : base + (mx - base) * c;
        return ks != nullptr ? ks->text (out) : juce::String (out, 1);
    };
    auto ae = std::make_unique<AutoEditor> (t, e, ki, sub, ttl, top, bot);
    hookAuto (*ae, e.id, sub);
    ae->valueText = std::move (valueText);
    if (ki == 6) { ae->absMap = true; ae->mBase = (float) (base / 100.0); ae->mMn = 0.f; ae->mMx = 1.f; }   // Pan ve Seviye hariç: mutlak eşleme (alt = alt sınır, üst = üst sınır)
    else if (ki != 4 && ! lvl) { ae->absMap = true; ae->mBase = (float) base; ae->mMn = (float) mn; ae->mMx = (float) mx; }
    launchAuto (std::move (ae), src.getScreenBounds(), this);
}

void MadenciEditor::editCard (int ci, const std::function<void (Effect&)>& fn)
{
    std::shared_ptr<TrackState> t; Effect e;
    if (ci < 0 || ci >= (int) cardMap.size() || ! timeline.getSelected (t, e)) return;
    const int kind = cardMap[(size_t) ci];
    timeline.modifyKnob (t, e.id, [kind, fn] (Effect& f)
    {
        if (kind < 0) fn (f);   // ana efekt ya da FAN katmanı (FAN alanları ana efektte durur)
        else if (kind < (int) f.subs.size()) fn (f.subs[(size_t) kind]);
    });
}

void MadenciEditor::removeCard (int ci)
{
    if (ci < 0 || ci >= (int) cardMap.size() || cardMap[(size_t) ci] == -1) return;   // ana efektin çarpısı yok
    const int kind = cardMap[(size_t) ci];
    if (kind == -2) editCard (ci, [] (Effect& f) { f.fan = false; });
    else
    {
        std::shared_ptr<TrackState> t; Effect e;
        if (timeline.getSelected (t, e) && kind < (int) e.subs.size())
            timeline.modifyKnob (t, e.id, [kind] (Effect& f) { if (kind < (int) f.subs.size()) f.subs.erase (f.subs.begin() + kind); });
    }
    refreshPanel();
}

// Kartın knob / çip geri çağrıları: kartın hangi efekte baktığı editCard'da, çağrı anında bulunur (kart sırası değişse de doğru efekt)
void MadenciEditor::bindCard (int ci)
{
    auto& c = *panel.cards[(size_t) ci];
    auto bind = [this, ci, &c] (int ki, std::function<void (Effect&, float)> fn)
    {
        c.k[ki].onValueChange = [this, ci, ki, fn]
        {
            const float v = (float) panel.cards[(size_t) ci]->k[ki].getValue();
            editCard (ci, [fn, v] (Effect& f) { fn (f, v); });
        };
    };
    for (int i = 0; i < 3; ++i) bind (i, [i] (Effect& f, float v) { setParam (f, i, v); });
    bind (3, [] (Effect& f, float v) { f.fanDepth = v; });
    bind (4, [] (Effect& f, float v) { f.panPos = v * 0.01f; });
    bind (5, [] (Effect& f, float v) { f.mode = juce::jlimit (0, 3, juce::roundToInt (v)); });
    bind (6, [] (Effect& f, float v) { f.wet = juce::jlimit (0.f, 1.f, v * 0.01f); });
    bind (7, [] (Effect& f, float v) { f.pingPong = v > 0.5f; });
    bind (8, [] (Effect& f, float v) { f.fanSmooth = v; });
    bind (9, [] (Effect& f, float v) { f.reverb = juce::jlimit (0.f, 1.f, v * 0.01f); });
    bind (10, [] (Effect& f, float v) { f.dark = v > 0.5f; });
    bind (11, [] (Effect& f, float v) { if (f.type == Thick) f.formant = juce::jlimit (-12.f, 12.f, v); else f.tail = juce::jlimit (0.f, 1.f, v * 0.01f); });
    bind (12, [] (Effect& f, float v) { f.rnd = juce::jlimit (0.f, 1.f, v * 0.01f); });
    bind (13, [] (Effect& f, float v) { f.scale = juce::jlimit (0, 24, juce::roundToInt (v)); f.scaleAuto = false; });
    bind (14, [] (Effect& f, float v) { f.rvDecay = juce::jlimit (0.f, 1.f, v * 0.01f); });
    bind (15, [] (Effect& f, float v) { f.rvPre = juce::jlimit (0.f, 250.f, v); });
    bind (16, [] (Effect& f, float v) { f.rvSize = juce::jlimit (0.f, 1.f, v * 0.01f); });
    c.onResize = [this] { panel.relayout(); };
    c.eq.onClick = [&c] { c.setRvMode (true); };   // EQ + Reverb: kartın kontrolleri animasyonla EQ / Reverb görünümüne geçer
    c.eqPill.onOpen = [this, ci]
    {
        if (ci < (int) panel.cards.size() && ci < (int) cardMap.size()) openEq (panel.cards[(size_t) ci]->eqPill, cardMap[(size_t) ci]);
    };
    c.notes.onPick = [this, ci] (int d) { editCard (ci, [d] (Effect& f) { f.div = d; }); };
    c.fanNotes.onPick = [this, ci] (int d) { editCard (ci, [d] (Effect& f) { f.fanDiv = d; }); };
    c.k[4].fmt = [] (double v)
    {
        const int a = juce::roundToInt (std::abs (v));
        return a == 0 ? juce::String ("C") : juce::String (v < 0 ? "L " : "R ") + juce::String (a) + "%";
    };
    c.k[13].fmt = [] (double v) { return scaleName (juce::roundToInt (v)); };
    c.k[7].fmt = [] (double v) { return TR (v > 0.5 ? "AÇIK" : "KAPALI"); };
    c.k[10].fmt = c.k[7].fmt;
    c.k[7].toggle = c.k[10].toggle = true;
    c.k[7].setScrollWheelEnabled (false);
    c.k[10].setScrollWheelEnabled (false);
    for (int i = 0; i < kNumNotes; ++i) { if (i < kNumBasicNotes) c.notes.items.add (noteDef (i).name); c.fanNotes.items.add (noteDef (i).name); }
    c.fanNotes.label = "FAN";
}

// Seçime göre kartlar ve görünen bölümleri; seçim yoksa kartlar (içeriğini koruyarak) çıkar
void MadenciEditor::refreshPanel()
{
    std::shared_ptr<TrackState> t; Effect e;
    int grpN = 0;
    const bool grp = timeline.selectedGroup (&grpN) != 0;   // cross track grubu tümüyle seçili: genel kontroller (kart ana efekti gösterir, değişiklik tüm kopyalara gider)
    if (! timeline.getSelected (t, e) || (timeline.selectionCount() > 1 && ! grp)) { shownId = -1; panel.slideOut(); return; }   // çoklu seçimde kartlar kapalı

    // kartlar: ana efekt, (FAN katmanı), EKLE ile eklenenler
    cardMap.clear();
    cardMap.push_back (-1);
    if (e.fan && e.type != Fan) cardMap.push_back (-2);
    for (int j = 0; j < (int) e.subs.size(); ++j) cardMap.push_back (j);
    const int n = (int) cardMap.size();
    const int before = (int) panel.cards.size();
    panel.resizeCards (n);
    for (int ci = before; ci < n; ++ci) bindCard (ci);
    if (e.id != shownId) panel.last = 0;          // başka efekt: ana efektin kartından başla
    else if (n > shownCount) panel.last = n - 1;  // yeni kart eklendi: öne gelsin
    if (e.id != shownId || n < before) for (auto& cd : panel.cards) cd->setRvMode (false, true);   // başka efekt / kart çıktı: EQ / Reverb görünümü kapanır
    shownId = e.id; shownCount = n;

    auto setup = [] (Knob& k, const ParamDef& d, juce::Colour col)
    {
        k.col = col;
        k.name = TR (d.name);
        k.icon = Icon::forParam (TR (d.name));
        k.setSkewFactor (1.0);
        k.setRange (d.mn, d.mx, d.step);
        k.setDoubleClickReturnValue (true, d.def);
        k.decimals = d.step >= 1.f ? 0 : d.step >= 0.1f ? 1 : 2;
        k.suffix = d.unit != nullptr ? TR (d.unit) : juce::String();
    };
    static const ParamDef panDef { "Pan", -100.f, 100.f, 0.f, 1.f };
    const auto fanCol = juce::Colour (fxInfo (Fan).colour);

    for (int ci = 0; ci < n; ++ci)
    {
        auto& c = *panel.cards[(size_t) ci];
        const int kind = cardMap[(size_t) ci];
        const bool fanCard = kind == -2;
        const Effect& x = kind >= 0 ? e.subs[(size_t) kind] : e;
        const auto& fi = fxInfo (x.type);
        const bool showFan = fanCard || x.type == Fan;   // Fan tipi efektin kendi FAN'ı kendi kartında
        c.accent = fanCard ? fanCol : juce::Colour (fi.colour);
        c.title.setText (fanCard ? juce::String ("FAN") : TR (fi.name) + (kind == -1 ? "   " + (grp ? TR ("ÇAPRAZ · ") + juce::String (grpN) + " TRACK" : t->displayName()) : juce::String()), juce::dontSendNotification);
        c.close.setVisible (kind != -1);
        c.levelIdx = fanCard ? -1 : fi.n - 1;
        for (int i = 0; i < 3; ++i)
        {
            c.k[i].setVisible (! fanCard && i < fi.n);
            if (! fanCard && i < fi.n) setup (c.k[i], fi.p[i], c.accent);
        }
        for (int ki = 0; ki < kNumKnobs; ++ki)   // her kontrole sağ tık = otomasyon
            c.k[ki].onRightClick = [this, ci, ki, kind] { openAuto (ki, panel.cards[(size_t) ci]->k[ki], kind); };
        c.k[3].setVisible (showFan);
        setup (c.k[3], kFanDepth, fanCol);
        c.k[4].setVisible (! fanCard);
        setup (c.k[4], panDef, c.accent);
        const bool harmCard = ! fanCard && x.type == Harmony;
        c.k[5].setVisible (! fanCard && (x.type == ReverseReverb || x.type == Phone || x.type == Burn));
        setup (c.k[5], kRevMode, c.accent);
        if (x.type == Burn) c.k[5].setRange (0.0, 1.0, 1.0);
        c.k[5].fmt = [t = x.type] (double v)
        {
            const int i = juce::roundToInt (v);
            return juce::String (t == Phone ? kPhoneModeNames[juce::jlimit (0, 3, i)] : t == Burn ? kBurnModeNames[juce::jlimit (0, 1, i)] : kRevModeNames[juce::jlimit (0, 3, i)]);
        };
        c.k[11].setVisible (! fanCard && (x.type == ReverseReverb || x.type == Thick));   // Kuyruk / Formant
        setup (c.k[11], x.type == Thick ? kFormant : kTail, c.accent);
        c.k[12].setVisible (harmCard);
        setup (c.k[12], kRandom, c.accent);
        c.k[13].setVisible (harmCard);
        setup (c.k[13], kScale, c.accent);
        c.fmtFirst = x.type == Thick;   // Kalın Ses: Formant solda, Pitch sağda
        c.k[6].setVisible (! fanCard);
        setup (c.k[6], kDryWet, c.accent);
        c.k[7].setVisible (! fanCard && (x.type == Delay || x.type == Stutter));
        setup (c.k[7], kPingPong, c.accent);
        c.k[8].setVisible (showFan);
        setup (c.k[8], kFanSmooth, fanCol);
        c.k[8].setSkewFactorFromMidPoint (40.0);
        c.eq.setVisible (! fanCard);   // EQ + Reverb: her efektte, Seviye ile Pan arasında (Reverb knob'u kartta değil, baloncukta)
        setup (c.eq, kReverb, c.accent);
        c.eq.name = "EQ + Reverb"; c.eq.icon = Icon::eq();
        setup (c.k[9], kReverb, c.accent);
        setup (c.k[14], kRvDecay, c.accent);
        setup (c.k[15], kRvPre, c.accent);
        setup (c.k[16], kRvSize, c.accent);
        c.k[10].setVisible (! fanCard && x.type == Delay);
        setup (c.k[10], kDark, c.accent);
        c.notes.setVisible (! fanCard && (x.type == Stutter || x.type == Delay));
        c.notes.label = x.type == Delay ? TR ("SÜRE") : juce::String ("HIZ");
        c.notes.col = c.accent;
        c.fanNotes.setVisible (showFan);
        c.fanNotes.col = fanCol;
    }
    syncValues();
    panel.relayout();
    panel.slideIn();
}

// Çalarken knob'da gösterilecek otomasyon değeri: motorun kullandığıyla aynı pencere / eğri (bkz. modWindow). false: efekt şu an etkin değil.
// Önceden render edilen / efekt başında okunan kontroller (Oda, Mod, Tekrar, Reverb, Tape Stop) sabit noktadan okunur, motor da öyle.
static bool autoShown (const Effect& x, int ki, double start, double length, double bpm, double now, double& out, const Effect* par = nullptr, int si = -1)
{
    double a, b;
    if (par != nullptr) modWindowSub (*par, si, bpm, a, b);   // alt efekt: ana efektin ürettiği sesin penceresi
    else modWindow (x, start, length, bpm, a, b);
    if (now < a || now > b) return false;
    double u = b > a ? (now - a) / (b - a) : 0.0;
    if ((x.type == ReverseReverb && (ki == 0 || ki == 5 || ki == 11)) || (x.type == Stutter && (ki == 0 || ki == 7 || ki == 9 || ki >= 14)) || (x.type == TapeStop && ki < 2)
        || (x.type == Harmony && (ki == 0 || ki == 1 || ki == 12 || ki == 13)) || (x.type == Thick && ki == 13))
        u = x.type == TapeStop && ki == 1 ? 1.0 : 0.0;
    if (ki == 4) out = juce::jlimit (-1.f, 1.f, curveAt (x.pan, u) + x.panPos) * 100.0;
    else if (ki == 6) out = wetGain (x.wc, x.wet, u) * 100.0;
    else if (ki < 3 && ki == fxInfo (x.type).n - 1) out = x.p[ki] * lvlGain (x.lvl, u);
    else out = autoKnob (x, ki, u) * (ki == 9 || (ki == 11 && x.type != Thick) || ki == 12 || ki == 14 || ki == 16 ? 100.0 : 1.0);
    return true;
}

// Dışarıdan değişen değerler (ör. timeline'da Tape Stop uzunluğunu sürüklemek) kartlarda da görünsün
void MadenciEditor::syncValues()
{
    std::shared_ptr<TrackState> t; Effect e;
    if (! timeline.getSelected (t, e)) return;
    const double now = timeline.shownTime(), bpm = effBpm (t->hostBpm);
    for (size_t ci = 0; ci < cardMap.size() && ci < panel.cards.size(); ++ci)
    {
        auto& c = *panel.cards[ci];
        const int kind = cardMap[ci];
        if (kind >= (int) e.subs.size()) continue;
        const Effect& x = kind >= 0 ? e.subs[(size_t) kind] : e;
        auto set = [&c] (int i, double v) { if (! c.k[(size_t) i].isMouseButtonDown()) c.k[(size_t) i].setValue (v, juce::dontSendNotification); };
        for (int i = 0; i < fxInfo (x.type).n; ++i) set (i, getParam (x, i));
        set (3, x.fanDepth);
        set (4, x.panPos * 100.f);
        set (5, x.mode);
        set (6, x.wet * 100.f);
        set (7, x.pingPong ? 1.0 : 0.0);
        set (8, x.fanSmooth);
        set (9, x.reverb * 100.f);
        c.eq.setValue (x.reverb * 100.f, juce::dontSendNotification);
        { const bool eo = x.eq.any() || ! x.eqa.empty(); if (eo != c.eq.eqOn) { c.eq.eqOn = eo; c.eq.repaint(); } const bool ea = ! x.eqa.empty() && x.eqMode != 0; if (eo != c.eqPill.on || ea != c.eqPill.hasAuto || c.eqPill.col != c.accent) { c.eqPill.on = eo; c.eqPill.hasAuto = ea; c.eqPill.col = c.accent; c.eqPill.repaint(); } }
        set (10, x.dark ? 1.0 : 0.0);
        set (11, x.type == Thick ? x.formant : x.tail * 100.f);
        set (12, x.rnd * 100.f);
        set (13, x.scale);
        set (14, x.rvDecay * 100.f);
        set (15, x.rvPre);
        set (16, x.rvSize * 100.f);
        if (c.notes.sel != x.div) { c.notes.sel = x.div; c.notes.repaint(); }
        if (c.fanNotes.sel != x.fanDiv) { c.fanNotes.sel = x.fanDiv; c.fanNotes.repaint(); }

        // otomasyon: çalarken (duyulan konumda) eğrinin o anki değeri knob'da yürür; eğrisi olan knob'un köşesinde nokta
        for (int ki = 0; ki < kNumKnobs; ++ki)
        {
            double v = 0.0;
            const bool has = hasCurve (x, ki);
            const bool live = has && autoShown (x, ki, e.start, e.length, bpm, now, v, kind >= 0 ? &e : nullptr, kind);   // v önce dolsun: argüman sırası belirsiz
            c.k[(size_t) ki].setAuto (has, live, v);
            if (ki == 9) c.eq.setAuto (has || ! x.eqa.empty(), live, v);
        }
    }
}

void MadenciEditor::timerCallback()
{
    if (fsWin != nullptr && getBounds() != fsWin->getLocalBounds()) setBounds (fsWin->getLocalBounds());   // host sarmalayıcısı boyut değiştirirse editör tam ekranda kalsın
    auto& hist = FxHistory::get();
    hist.flushStale();
    if (hist.revision() != seenRev) { seenRev = hist.revision(); timeline.historyApplied(); }   // başka bir instance'ın penceresinden yapılan undo / redo
    undoBtn.setEnabled (hist.canUndo());
    redoBtn.setEnabled (hist.canRedo());

    syncValues();

    const double t = timeline.shownTime();
    const int ts = (int) t;
    timeLabel.setText (juce::String (ts / 60) + ":" + juce::String::formatted ("%02d", ts % 60), juce::dontSendNotification);

    const bool pl = timeline.isPlayingNow();
    if (pl != wasPlaying)
    {
        wasPlaying = pl; playBtn.icon = pl ? Icon::stop() : Icon::play(); playBtn.repaint();
        timeLabel.setColour (juce::Label::textColourId, pl ? Pal::accent.brighter (0.45f) : Pal::text);   // çalarken süre vurgu renginde
    }

    const auto now = juce::Time::getMillisecondCounter();
    auto s = timeline.jobText();
    const bool busy = timeline.busy();
    if (s.isEmpty() && now < toastUntil) s = toastText;
    status.setColour (juce::Label::textColourId, busy ? Pal::accent.brighter (0.3f) : Pal::warn);
    status.setText (s, juce::dontSendNotification);
    scanBtn.setButtonText (busy ? TR ("Durdur") : TR ("Tara"));

    const bool locked = ! proc.lic->allowed();
    if (locked) license.setMessage (proc.lic->message());
    if (license.isVisible() != locked) { license.setVisible (locked); if (locked) license.toFront (true); }
}

void MadenciEditor::paint (juce::Graphics& g)
{
    g.fillAll (Pal::bg);

    // üst bar: hafif yükseltilmiş yüzey, altta ince ışık çizgisi; kontroller cam kapsüllerin içinde
    g.setGradientFill (juce::ColourGradient (Pal::panel.brighter (0.08f), 0.f, 0.f, Pal::panel, 0.f, (float) (barR.getHeight() + 30), false));   // cetvelle tek gradient (Timeline::drawRuler devam ettirir)
    g.fillRect (barR);

    for (const auto& c : { capA, capB, capC })
    {
        const auto r = c.toFloat();
        g.setColour (c == capC ? juce::Colours::black.withAlpha (0.28f) : juce::Colours::white.withAlpha (0.045f));
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (juce::Colours::white.withAlpha (c == capC ? 0.05f : 0.08f));
        g.drawRoundedRectangle (r.reduced (0.5f), r.getHeight() * 0.5f - 0.5f, 1.f);
    }

    // logo: sadece yazı, gömülü LEVIBRUSH fontu
    static const juce::Typeface::Ptr tf = juce::Typeface::createSystemTypefaceFor (BinaryData::LEVIBRUSH_ttf, BinaryData::LEVIBRUSH_ttfSize);
    g.setFont (juce::Font (juce::FontOptions (tf).withHeight (26.f)).withExtraKerningFactor (0.12f));
    g.setGradientFill (juce::ColourGradient (Pal::accentHi, 18.f, 14.f, juce::Colour (0xffe8420a), 18.f, 42.f, false));
    g.drawText ("MADENCI", 18, 12, 150, 32, juce::Justification::centredLeft, false);
}

void MadenciEditor::resized()
{
    license.setBounds (getLocalBounds());
    settingsPanel.setBounds (getLocalBounds());
    auto a = getLocalBounds();
    barR = a.removeFromTop (56);
    auto top = barR.reduced (16, 11);
    top.removeFromLeft (150 + 24);

    // ortada: başa dön · oynat · döngü; solunda süre, sağında geri al / ileri al
    const int cx = getWidth() / 2, ty = top.getY(), th = top.getHeight();
    const int aw = 34 + 2 + 38 + 2 + 34;
    prevBtn.setBounds (cx - aw / 2, ty, 34, th);
    playBtn.setBounds (cx - aw / 2 + 36, ty, 38, th);
    loopBtn.setBounds (cx - aw / 2 + 76, ty, 34, th);
    capA = juce::Rectangle<int> (cx - aw / 2, ty, aw, th).expanded (4, 2);
    capC = juce::Rectangle<int> (capA.getX() - 14 - 84, ty - 2, 84, th + 4);
    timeLabel.setBounds (capC);
    undoBtn.setBounds (capA.getRight() + 14 + 4, ty, 34, th);
    redoBtn.setBounds (undoBtn.getRight() + 2, ty, 34, th);
    capB = juce::Rectangle<int> (undoBtn.getX(), ty, 70, th).expanded (4, 2);

    scanBtn.setBounds (top.removeFromRight (70));
    top.removeFromRight (6);
    fullBtn.setBounds (top.removeFromRight (34));
    top.removeFromRight (4);
    settingsBtn.setBounds (top.removeFromRight (34));
    top.removeFromRight (4);
    colourBtn.setBounds (top.removeFromRight (34));
    top.removeFromRight (4);

    const int sx = capB.getRight() + 16;
    status.setBounds (sx, 11, juce::jmax (0, top.getRight() - 8 - sx), 34);

    timeline.setBounds (a);
    panel.setArea (timeline.getLocalBounds());
}

#if JUCE_WINDOWS
// FL Studio, wrapper'da "plugin tuşları host'tan önce işlesin" kapalıyken Boşluk'u plugin penceresine hiç iletmeden kendi transport'una çevirir
// (DAW kendi konumundan oynatır). Thread düzeyinde WH_KEYBOARD kancası tuşu host'un mesaj işleyicilerinden ÖNCE görür:
// odak bizim penceredeyken Boşluk'u biz alıp yutarız, başka pencerede odak varsa dokunmayız.
// shortcut: host global (WH_KEYBOARD_LL) kanca kullanıyorsa onu geçemeyiz; o durumda wrapper'daki o seçenek açılmalı.
#ifndef NOMINMAX
 #define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
 #define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace
{
    std::vector<MadenciEditor*> gHooked;   // sadece message thread (kanca da orada çalışır)
    HHOOK gHook = nullptr;
    int gHistKey = 0;   // kancanın yuttuğu Undo / Redo tuşu (bırakılması da yutulur)
    int gFsKey = 0;     // kancanın yuttuğu F11 / F / Esc tuşu (tekrarı ve bırakılması da yutulur)

    LRESULT CALLBACK spaceHookProc (int code, WPARAM wp, LPARAM lp)
    {
        const bool up = (lp & (1u << 31)) != 0, repeat = (lp & (1u << 30)) != 0;
        if (code == HC_ACTION && wp == VK_SPACE)
            for (auto* e : gHooked)
                if (e->wantsSpace())
                {
                    if (! up && ! repeat)   // ilk basış; tekrar ve bırakma sadece yutulur
                        juce::MessageManager::callAsync ([w = juce::Component::SafePointer<MadenciEditor> (e)] { if (w != nullptr) w->spaceFromHook(); });
                    return 1;
                }

        // Ctrl+Z / Ctrl+Y / Ctrl+Shift+Z: sadece odak bizim penceredeyse VE geri alınacak / ileri alınacak bir şey varsa yutulur; yoksa DAW'a gider
        if (code == HC_ACTION && (wp == 'Z' || wp == 'Y'))
        {
            if (up && gHistKey == (int) wp) { gHistKey = 0; return 1; }   // yuttuğumuz tuşun bırakılması da yutulur
            if (! up && (GetKeyState (VK_CONTROL) & 0x8000) && ! (GetKeyState (VK_MENU) & 0x8000))
            {
                const bool redo = wp == 'Y' || (GetKeyState (VK_SHIFT) & 0x8000) != 0;
                for (auto* e : gHooked)
                    if (e->wantsSpace() && e->canStepHistory (redo))
                    {
                        gHistKey = (int) wp;
                        juce::MessageManager::callAsync ([w = juce::Component::SafePointer<MadenciEditor> (e), redo] { if (w != nullptr) w->historyFromHook (redo); });
                        return 1;
                    }
            }
        }
        // F11 / F: tam ekran aç-kapa, Esc: tam ekrandan çık. Sadece odak bizim penceredeyse ve bir metin kutusu değilse; Ctrl / Alt / Shift ile olanlar DAW'a gider
        if (code == HC_ACTION && (wp == VK_F11 || wp == 'F' || wp == VK_ESCAPE))
        {
            if (gFsKey == (int) wp && (up || repeat)) { if (up) gFsKey = 0; return 1; }
            const bool mod = (GetKeyState (VK_CONTROL) & 0x8000) || (GetKeyState (VK_MENU) & 0x8000) || (GetKeyState (VK_SHIFT) & 0x8000);
            if (! up && ! mod)
                for (auto* e : gHooked)
                    if (e->wantsSpace() && e->wantsFullscreenKey ((int) wp))
                    {
                        gFsKey = (int) wp;
                        juce::MessageManager::callAsync ([w = juce::Component::SafePointer<MadenciEditor> (e)] { if (w != nullptr) w->toggleFullscreen(); });
                        return 1;
                    }
        }
        return CallNextHookEx (nullptr, code, wp, lp);
    }
}

bool MadenciEditor::wantsFullscreenKey (int vk) const
{
    return vk != VK_ESCAPE || (fullscreen && ! timeline.popVisible() && ! settingsPanel.isVisible());
}

// Tam ekran (fullscreen true): host'un üst pencerenin başlık / kenarlığı kaldırılıp monitörün tamamına oturtulur; false: eski stil ve konum geri gelir.
// Hem açarken hem 150 ms sonra çağrılır; host kendi boyutlandırmasıyla araya girse bile sonuç aynı kalır.
void MadenciEditor::applyNativeFullscreen()
{
    if (fsWin != nullptr) return;   // gecikmeli çağrı, mod değişiminde overlay'e geçtikten sonra host penceresine dokunmasın
    auto* peer = getPeer();
    HWND root = nullptr;
    if (peer != nullptr)
    {
        auto* me = (HWND) peer->getNativeHandle();
        root = GetAncestor (me, GA_ROOT);
        if (root == nullptr) root = me;
    }
    if (fullscreen)
    {
        if (root == nullptr) return;
        if (rootWnd == nullptr)   // ilk çağrı: eski durumu sakla, çerçeveyi kaldır
        {
            RECT wr; GetWindowRect (root, &wr);
            savedRect = { wr.left, wr.top, wr.right - wr.left, wr.bottom - wr.top };
            savedStyle = (juce::int64) GetWindowLongPtr (root, GWL_STYLE);
            rootWnd = root;
            SetWindowLongPtr (root, GWL_STYLE, (LONG_PTR) savedStyle & ~(LONG_PTR) (WS_CAPTION | WS_THICKFRAME));
        }
        MONITORINFO mi { sizeof (mi) };
        if (GetMonitorInfo (MonitorFromWindow ((HWND) rootWnd, MONITOR_DEFAULTTONEAREST), &mi))
            SetWindowPos ((HWND) rootWnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                          mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED | SWP_NOOWNERZORDER);
    }
    else if (rootWnd != nullptr)
    {
        auto* w = (HWND) rootWnd;
        if (IsWindow (w))
        {
            SetWindowLongPtr (w, GWL_STYLE, (LONG_PTR) savedStyle);
            SetWindowPos (w, nullptr, savedRect.getX(), savedRect.getY(), savedRect.getWidth(), savedRect.getHeight(),
                          SWP_FRAMECHANGED | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        rootWnd = nullptr;
    }
}

bool MadenciEditor::wantsSpace() const
{
    if (dynamic_cast<juce::TextInputTarget*> (juce::Component::getCurrentlyFocusedComponent()) != nullptr) return false;   // yeniden adlandırma kutusu Boşluk'u kullanır
    auto* peer = getPeer();
    if (peer == nullptr) return false;
    auto* me = (HWND) peer->getNativeHandle();
    auto* f = GetFocus();
    return f != nullptr && (f == me || IsChild (me, f));
}

void spaceHookAdd (MadenciEditor& e)
{
    gHooked.push_back (&e);
    if (gHook == nullptr) gHook = SetWindowsHookExW (WH_KEYBOARD, spaceHookProc, nullptr, GetCurrentThreadId());
}

void spaceHookRemove (MadenciEditor& e)
{
    gHooked.erase (std::remove (gHooked.begin(), gHooked.end(), &e), gHooked.end());
    if (gHooked.empty() && gHook != nullptr) { UnhookWindowsHookEx (gHook); gHook = nullptr; }
}
#endif