#pragma once
#include "Shared.h"
#include "Look.h"
#include "History.h"
#include <functional>
#include <map>
#include <unordered_map>

// Sağ tıkta çıkan animasyonlu baloncuk: kart modu (ikonlu daireler + hap butonlar) ya da çift mod (yalnızca daireler)
struct Pop : juce::Component, private juce::Timer
{
    struct Item { juce::String label; juce::Path icon; juce::Colour c1, c2; int id = 0; bool pill = false, top = false; };   // top: kartın en üstünde hap buton
    std::vector<Item> items;
    std::function<void (int)> onPick, onPickRight;   // onPickRight: öğeye sağ tık (yoksa sağ tık da normal seçimdir)

    void open (std::vector<Item> it, bool pairMode, juce::Point<float> at)
    {
        onPickRight = nullptr;
        items = std::move (it); pair = pairMode; anchor = at; closing = false; hover = -1;
        born = nowMs(); layout();
        setVisible (true); toFront (false); startTimerHz (60); repaint();
    }
    void close() { if (isVisible() && ! closing) { closing = true; closeAt = nowMs(); startTimerHz (60); } }

    bool hitTest (int, int) override { return ! closing; }
    void resized() override { if (isVisible()) layout(); }

    void mouseMove (const juce::MouseEvent& e) override { const int i = itemAt (e.position); if (i != hover) { hover = i; repaintPop(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaintPop(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = itemAt (e.position);
        const int id = i >= 0 ? items[(size_t) i].id : -1;
        auto cb = e.mods.isPopupMenu() && onPickRight ? onPickRight : onPick;
        close();
        if (id >= 0 && cb) cb (id);
    }

    void paint (juce::Graphics& g) override
    {
        const double age = nowMs() - born;
        const float gl = closing ? 1.f - clamp01 ((nowMs() - closeAt) / 130.0) : 1.f;
        if (gl <= 0.f) return;
        int ci = 0;
        if (pair)
        {
            for (size_t i = 0; i < items.size(); ++i)
                drawCircle (g, (int) i, easeBack (clamp01 ((age - 45.0 * (double) i) / 280.0)) * gl, gl);
            return;
        }
        const float s = easeBack (clamp01 (age / 240.0)) * gl;
        if (s < 0.02f) return;
        juce::Graphics::ScopedSaveState ss (g);
        g.addTransform (juce::AffineTransform::scale (s, s, origin.x, origin.y));
        const float a = juce::jlimit (0.f, 1.f, s * 1.4f);
        juce::Path cp; cp.addRoundedRectangle (cardR, 24.f);
        g.setOpacity (a);   // gölge önbellekten: her karede bulanıklaştırma / texture yüklemesi yok
        g.drawImageAt (cardShadow, cardShadowO.x, cardShadowO.y);
        g.setColour (Pal::card.withAlpha (0.97f * a));
        g.fillPath (cp);
        g.setColour (juce::Colours::white.withAlpha (0.09f * a));
        g.strokePath (cp, juce::PathStrokeType (1.f));
        g.setColour (juce::Colours::white.withAlpha (0.08f * a));   // satır / bölüm ayırıcıları
        for (auto sy : seps) g.fillRect (juce::Rectangle<float> (cardR.getX() + 16.f, sy - 0.5f, cardR.getWidth() - 32.f, 1.f));
        for (size_t i = 0; i < items.size(); ++i)
        {
            if (items[i].pill) { drawPill (g, (int) i, a); continue; }
            const float si = easeBack (clamp01 ((age - 70.0 - 45.0 * (double) ci++) / 260.0)) * gl;
            drawCircle (g, (int) i, si, a);
        }
    }

private:
    juce::Point<float> anchor, origin;
    juce::Rectangle<float> cardR;
    std::vector<juce::Rectangle<float>> rects;
    std::vector<float> seps;   // ayırıcı çizgilerin y'leri
    bool pair = false, closing = false;
    int hover = -1;
    double born = 0.0, closeAt = 0.0;
    juce::Image cardShadow, face;   // face: knob gövdesi (gölge + yuva + disk), tüm daireler için tek görüntü
    juce::Point<int> cardShadowO;
    float faceD = 0.f;
    static constexpr float kFaceM = 14.f;   // görüntünün dairenin çevresinde gölge payı

    static juce::Image makeShadow (const juce::Path& p, float alpha, int radius, juce::Point<int> off, juce::Point<int>& origin)
    {
        const int m = radius + juce::jmax (std::abs (off.x), std::abs (off.y)) + 2;
        const auto b = p.getBounds().getSmallestIntegerContainer().expanded (m);
        juce::Image im (juce::Image::ARGB, b.getWidth(), b.getHeight(), true);
        {
            juce::Graphics ig (im);
            juce::Path q (p); q.applyTransform (juce::AffineTransform::translation ((float) -b.getX(), (float) -b.getY()));
            juce::DropShadow (juce::Colours::black.withAlpha (alpha), radius, off).drawForPath (ig, q);
        }
        origin = b.getPosition();
        return im;
    }

    void repaintPop()   // yalnızca baloncuğun bölgesi (+ gölge / taşma payı): altındaki timeline'ın tamamı her karede yeniden çizilmesin
    {
        juce::Rectangle<float> r;
        if (pair) { for (auto& q : rects) r = r.isEmpty() ? q : r.getUnion (q); } else r = cardR;
        if (r.isEmpty()) { repaint(); return; }
        repaint (r.expanded (juce::jmax (r.getWidth(), r.getHeight()) * 0.15f + 40.f).getSmallestIntegerContainer());
    }

    static double nowMs() { return juce::Time::getMillisecondCounterHiRes(); }
    static float clamp01 (double v) { return (float) juce::jlimit (0.0, 1.0, v); }
    static float easeBack (float t) { const float c1 = 1.70158f, c3 = c1 + 1.f, u = t - 1.f; return 1.f + c3 * u * u * u + c1 * u * u; }

    int itemAt (juce::Point<float> p) const
    {
        for (size_t i = 0; i < rects.size(); ++i) if (rects[i].contains (p)) return (int) i;
        return -1;
    }

    void layout()
    {
        const float W = (float) getWidth(), H = (float) getHeight();
        rects.assign (items.size(), {});
        seps.clear();
        if (pair)
        {
            const float d = 66.f, gap = 10.f, total = (float) items.size() * d + ((float) items.size() - 1.f) * gap;
            const float x = juce::jlimit (6.f, juce::jmax (6.f, W - total - 6.f), anchor.x + 18.f);
            const float y = juce::jlimit (6.f, juce::jmax (6.f, H - d - 6.f), anchor.y - d * 0.5f);
            for (size_t i = 0; i < items.size(); ++i) rects[i] = { x + (float) i * (d + gap), y, d, d };
            makeFace (d);
            return;
        }
        int nc = 0, np = 0;
        int nt = 0;
        for (auto& it : items) (it.top ? nt : it.pill ? np : nc)++;
        constexpr int kCols = 3;   // daireler üçerli, alt alta
        const int cols = juce::jmax (1, juce::jmin (kCols, nc)), crows = juce::jmax (1, (nc + kCols - 1) / kCols);
        const float pad = 16.f, cw = 90.f, d = 50.f, rowH = d + 22.f, rowGap = 10.f;
        const float cwid = (float) cols * cw + 2.f * pad, ph = 30.f;
        const float circH = (float) crows * rowH + (float) (crows - 1) * rowGap;
        const float topH = nt > 0 ? (float) nt * (ph + 6.f) : 0.f;
        const float ch = pad + topH + circH + (np > 0 ? 12.f + (float) np * (ph + 6.f) : 0.f) + pad - 6.f;
        const float x = juce::jlimit (6.f, juce::jmax (6.f, W - cwid - 6.f), anchor.x + 14.f);
        const float y = juce::jlimit (6.f, juce::jmax (6.f, H - ch - 6.f), anchor.y - 12.f);
        cardR = { x, y, cwid, ch };
        origin = { x, juce::jlimit (y + 10.f, y + ch - 10.f, anchor.y) };
        { juce::Path cp; cp.addRoundedRectangle (cardR, 24.f); cardShadow = makeShadow (cp, 0.55f, 26, { 0, 10 }, cardShadowO); }
        makeFace (50.f);
        const float circY = y + pad + topH;
        for (int r = 1; r < crows; ++r) seps.push_back (circY + (float) r * (rowH + rowGap) - rowGap * 0.5f);
        if (np > 0 && nc > 0) seps.push_back (circY + circH + 6.f);
        const int lastN = nc % kCols;   // eksik son satır: 1 öğe ortada, 2 öğe sol + sağ
        int ci = 0, pi = 0, ti = 0;
        for (size_t i = 0; i < items.size(); ++i)
        {
            if (items[i].top) rects[i] = { x + pad, y + pad + (float) ti++ * (ph + 6.f), cwid - 2.f * pad, ph };
            else if (items[i].pill) rects[i] = { x + pad, circY + circH + 12.f + (float) pi++ * (ph + 6.f), cwid - 2.f * pad, ph };
            else
            {
                int col = ci % kCols; const int row = ci / kCols; ++ci;
                if (nc > kCols && row == crows - 1) col = lastN == 1 ? 1 : lastN == 2 ? col * 2 : col;
                rects[i] = { x + pad + (float) col * cw, circY + (float) row * (rowH + rowGap), cw, rowH };
            }
        }
    }

    // Efekt kartındaki knob'ların gövdesi (renksiz kısmı): çap değişmedikçe bir kez, 2x çözünürlükte çizilir; her dairede yalnızca renkli halka + ikon eklenir
    void makeFace (float d)
    {
        if (face.isValid() && faceD == d) return;
        faceD = d;
        const float S = d + 2.f * kFaceM;
        face = juce::Image (juce::Image::ARGB, (int) (S * 2.f), (int) (S * 2.f), true);
        juce::Graphics g (face);
        g.addTransform (juce::AffineTransform::scale (2.f));
        const juce::Rectangle<float> k (kFaceM, kFaceM, d, d);
        const float R = d * 0.5f - 3.f;
        juce::Path track; track.addEllipse (k.reduced (3.f));
        juce::DropShadow (juce::Colours::black.withAlpha (0.45f), 9, { 0, 3 }).drawForPath (g, track);
        g.setColour (juce::Colours::black.withAlpha (0.38f));   // halka yuvası
        g.strokePath (track, juce::PathStrokeType (5.f));
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.strokePath (track, juce::PathStrokeType (3.f));
        const auto fc = k.reduced (d * 0.5f - R + 6.f);   // gövde: gölgeli, üstten ışık alan yüzey
        juce::Path fp; fp.addEllipse (fc);
        juce::DropShadow (juce::Colours::black.withAlpha (0.6f), 8, { 0, 3 }).drawForPath (g, fp);
        g.setGradientFill (juce::ColourGradient (Pal::field.brighter (0.36f), fc.getCentreX(), fc.getY(), Pal::card.darker (0.5f), fc.getCentreX(), fc.getBottom(), false));
        g.fillEllipse (fc);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.32f), 0.f, fc.getY(), juce::Colours::white.withAlpha (0.03f), 0.f, fc.getBottom(), false));
        g.drawEllipse (fc.reduced (0.5f), 1.f);
        const auto dish = fc.reduced (3.f);   // içe çökük disk
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.30f), 0.f, dish.getY(), juce::Colours::white.withAlpha (0.05f), 0.f, dish.getBottom(), false));
        g.fillEllipse (dish);
    }

    void drawCircle (juce::Graphics& g, int i, float s, float a)
    {
        if (s < 0.02f) return;
        const auto& it = items[(size_t) i];
        const bool hov = hover == i;
        auto cell = rects[(size_t) i];
        const auto rc = pair ? cell : cell.withHeight (50.f).withSizeKeepingCentre (50.f, 50.f).withY (cell.getY());
        const auto c = rc.getCentre();
        juce::Graphics::ScopedSaveState ss (g);
        const float k = s * (hov ? 1.07f : 1.f);
        g.addTransform (juce::AffineTransform::scale (k, k, c.x, c.y));
        g.setOpacity (a);
        g.drawImage (face, rc.expanded (kFaceM));   // ortak gövde görüntüsü
        juce::Path ring; ring.addEllipse (rc.reduced (3.f));   // efekt renginde halka (knob'un değer yayı gibi)
        if (hov) { g.setColour (it.c1.withAlpha (0.35f * a)); g.strokePath (ring, juce::PathStrokeType (8.f)); }
        g.setGradientFill (juce::ColourGradient (it.c1.brighter (hov ? 0.6f : 0.4f).withAlpha (a), rc.getX(), rc.getBottom(),
                                                 it.c2.brighter (0.2f).withAlpha (a), rc.getRight(), rc.getY(), false));
        g.strokePath (ring, juce::PathStrokeType (3.f));
        const auto dish = rc.reduced (12.f);   // diske hafif efekt rengi (gövdedeki diskle aynı yer)
        g.setGradientFill (juce::ColourGradient (it.c1.withAlpha (0.30f * a), 0.f, dish.getY(), it.c2.withAlpha (0.12f * a), 0.f, dish.getBottom(), false));
        g.fillEllipse (dish);
        g.setColour ((hov ? juce::Colours::white : Pal::text.withAlpha (0.85f)).withAlpha (a));
        if (pair)
        {
            g.setFont (uiFont (10.5f, true));
            g.drawFittedText (it.label, rc.reduced (5.f).toNearestInt(), juce::Justification::centred, 2, 0.85f);
        }
        else
        {
            g.fillPath (it.icon, it.icon.getTransformToScaleToFit (rc.reduced (rc.getWidth() * 0.33f), true));
            g.setColour (Pal::text.withAlpha (0.92f * a));
            g.setFont (uiFont (11.f));
            g.drawText (it.label, cell.withTop (rc.getBottom() + 4.f).toNearestInt(), juce::Justification::centredTop, true);
        }
    }

    void drawPill (juce::Graphics& g, int i, float a)
    {
        const auto& it = items[(size_t) i];
        const auto r = rects[(size_t) i];
        const bool hov = hover == i;
        g.setGradientFill (juce::ColourGradient (it.c1.brighter (hov ? 0.15f : 0.f).withAlpha (a), r.getX(), r.getY(),
                                                 it.c2.brighter (hov ? 0.1f : 0.f).withAlpha (a), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (juce::Colours::white.withAlpha (a));
        g.setFont (uiFont (10.5f, true).withExtraKerningFactor (0.04f));
        g.drawText (it.label, r.toNearestInt(), juce::Justification::centred, false);
    }

    void timerCallback() override
    {
        repaintPop();
        if (closing && nowMs() - closeAt >= 130.0) { stopTimer(); closing = false; setVisible (false); repaint(); }
        else if (! closing && nowMs() - born > 700.0) stopTimer();
    }
};

// İsim kutusu (preset kaydet / yeniden adlandır): karartılmış arka plan, ortada gölgeli kart. Enter onaylar, Esc / dışarı tık kapatır.
struct NameBox : juce::Component
{
    NameBox()
    {
        ed.setFont (uiFont (15.f));
        ed.setIndents (14, 11);
        ed.setColour (juce::TextEditor::backgroundColourId, Pal::bg);
        ed.setColour (juce::TextEditor::outlineColourId, juce::Colours::white.withAlpha (0.08f));
        ed.onReturnKey = [this] { commit(); };
        ed.onEscapeKey = [this] { setVisible (false); };
        ok.getProperties().set ("primary", true);
        ok.onClick = [this] { commit(); };
        cancel.setButtonText (TR ("İPTAL"));
        cancel.onClick = [this] { setVisible (false); };
        addAndMakeVisible (ed); addAndMakeVisible (ok); addAndMakeVisible (cancel);
    }

    void open (const juce::String& t, const juce::String& text, std::function<void (const juce::String&)> cb)
    {
        title = t; onOk = std::move (cb); ok.setButtonText (TR ("KAYDET")); ed.setText (text, false);
        setVisible (true); toFront (false); resized();
        ed.grabKeyboardFocus(); ed.selectAll();
    }

    void resized() override
    {
        card = getLocalBounds().toFloat().withSizeKeepingCentre (340.f, 166.f);
        auto r = card.reduced (22.f).withTrimmedTop (30.f);
        ed.setBounds (r.removeFromTop (42.f).toNearestInt());
        auto b = r.withTrimmedTop (16.f).removeFromTop (34.f);
        ok.setBounds (b.removeFromRight (110.f).toNearestInt());
        cancel.setBounds (b.withTrimmedRight (10.f).removeFromRight (90.f).toNearestInt());
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.45f));
        juce::Path cp; cp.addRoundedRectangle (card, 20.f);
        juce::DropShadow (juce::Colours::black.withAlpha (0.6f), 32, { 0, 12 }).drawForPath (g, cp);
        g.setGradientFill (juce::ColourGradient (Pal::card.brighter (0.06f), 0.f, card.getY(), Pal::card.darker (0.15f), 0.f, card.getBottom(), false));
        g.fillPath (cp);
        g.setColour (juce::Colours::white.withAlpha (0.09f));
        g.strokePath (cp, juce::PathStrokeType (1.f));
        g.setColour (Pal::text);
        g.setFont (uiFont (14.f, true).withExtraKerningFactor (0.04f));
        g.drawText (title, card.reduced (22.f).removeFromTop (20.f), juce::Justification::centredLeft, true);
    }

    void mouseDown (const juce::MouseEvent& e) override { if (! card.contains (e.position)) setVisible (false); }

private:
    juce::String title;
    juce::Rectangle<float> card;
    juce::TextEditor ed;
    juce::TextButton ok, cancel;
    std::function<void (const juce::String&)> onOk;

    void commit()
    {
        const auto n = ed.getText().trim();
        if (n.isEmpty()) return;
        setVisible (false);
        if (onOk) onOk (n);
    }
};

// GEÇİCİ tanı günlüğü: Masaüstü/MadenciClock.txt. Yazma başarısı döner. Sorun çözülünce kClkDebug = false.
static constexpr bool kClkDebug = true;
inline bool clkLog (const juce::String& m)
{
    if (! kClkDebug) return false;
    const auto f = juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getChildFile ("MadenciClock.txt");
    return f.appendText (juce::String (juce::Time::getMillisecondCounter()) + " " + m + "\n");
}

class TimelineComponent : public juce::Component, private juce::Timer
{
public:
    explicit TimelineComponent (std::shared_ptr<TrackState> own) : ownTrack (std::move (own))
    {
        setWantsKeyboardFocus (true);
        setOpaque (true);   // paint() tüm alanı doldurur: altındaki editörün gereksiz yeniden çizilmesi kalkar
        if (selId >= 0) selIds.push_back (selId);
        addChildComponent (pop);
        renameBox.setFont (uiFont (13.f));
        renameBox.setIndents (6, 4);
        renameBox.onReturnKey = renameBox.onFocusLost = [this] { commitRename(); };
        renameBox.onEscapeKey = [this] { renaming = nullptr; renameBox.setVisible (false); };
        addChildComponent (renameBox);
        addChildComponent (nameBox);
        startTimerHz (60);
    }
    ~TimelineComponent() override { cancelJob(); ownTrack->calib = false; stopTimer(); }


    std::function<void()> onSelectionChanged;
    std::function<void()> onNoSeekOutput;   // atlama / transport için MIDI çıkışı seçili değil
    bool loopOn = false;                    // seçili efektin etrafını döngüye al (MMC Locate ile)

    //==============================================================
    // Transport (hepsi MMC üzerinden host'a gider)

    bool isPlayingNow() const { return ownTrack->isPlaying(); }

    // İmlecin gösterdiği (DUYULAN) konum: host'un işlediği konum değil, ses cihazı gecikmesi kadar geride
    double shownTime() const
    {
        return phDrag ? phT : shownT;   // isPlaying() ses thread'inde timer'dan önce true olabilir: clock'a değil, timer'ın yayınladığı kareye bakılır
    }

    // host konumunu değiştir (MMC Locate); host durmuşsa çizgi hemen yeni yere gider
    void seekTo (double t) { cancelJob(); aud = false; rawSeek (t); }

    // Dışarıdan (otomasyon paneli) çizgi sürükleme: çizgi sürüklerken gider, scrubEnd'de host'a atlanır (cetveldeki tutamaçla aynı)
    void scrubTime (double t) { phDrag = true; phT = juce::jmax (0.0, t); }
    void scrubEnd() { if (phDrag) { phDrag = false; seekTo (phT); } }

    // Büyük otomasyon paneli açıkken: çalan çizgi otomasyon penceresinin sonuna gelince başa döner. win boşsa kapalı.
    void setAutoLoop (std::function<bool (double&, double&)> win) { autoWin = std::move (win); }

    // Tarama sadece "Tara" butonuyla başlar; Play / Dinle / editör açılışı kendiliğinden taramaz.
    void togglePlay()
    {
        if (! HostSeek::get().isOpen()) { noSeek(); return; }
        if (playArmed) { playArmed = false; return; }   // Play seek'i beklerken tekrar basıldı: iptal (ikinci Play değil)
        cancelJob(); aud = false;
        if (ownTrack->isPlaying()) { HostSeek::get().stop(); return; }
        if (loopOn && hasRange && (shownTime() < selRange.a || shownTime() >= selRange.b)) rawSeek (selRange.a);   // loop alanının dışından başlarsa alanın başına git
        startPlay();
    }

    // Boşluk (editörün neresinde odak olursa olsun, ya da Windows host kancasından). Tuş tekrarı ve kısa sürede ikinci tetik tek Play/Stop sayılır.
    bool handleSpace()
    {
        const auto now = juce::Time::getMillisecondCounter();
        const bool fresh = ! spaceDown && now - lastSpaceMs >= 150;
        spaceDown = true; lastSpaceMs = now;   // tuş basılı kaldıkça tekrarlar da süreyi uzatır
        if (fresh) togglePlay();
        return true;
    }

    // Seçili efektin etrafını (efektten önceki kısım dahil) çalar; döngü açıksa durmadan tekrarlar
    void audition()
    {
        Range r;
        if (! auditionRange (r)) return;
        if (! HostSeek::get().isOpen()) { noSeek(); return; }
        cancelJob();
        startAudition();
    }

    //==============================================================
    // Kaynak taraması: reverse reverb / stutter, efektten ÖNCE çaldığı için kaynağın (efektten sonraki ses) önceden duyulmuş olmasını ister.
    // Eksik aralıklar host MMC ile oynatılarak (vokal susturulmuş) yakalanır, bitince eski konuma dönülür.

    bool busy() const { return jobOn; }
    juce::String jobText() const
    {
        return jobOn ? TR ("Kaynak taranıyor ") + juce::String (job.i + 1) + "/" + juce::String ((int) job.q.size()) : juce::String();
    }
    void cancelJob()
    {
        if (! jobOn) return;
        jobOn = false;
        gSilentUntil = 0;
        HostSeek::get().stop();
    }

    void scanView()        // hızlı tara: bilinen tüm waveform aralığı + görünen aralık. Duyulan yer baştan yazılır (silinen / kesilen sesin eski waveform'u gider)
    {
        auto q = knownRanges();
        q.push_back ({ juce::jmax (0.0, viewStart), viewStart + (getWidth() - headerW) / pps });
        runJob (mergeRanges (std::move (q)));
    }


    //==============================================================
    bool getSelected (std::shared_ptr<TrackState>& t, Effect& out) const
    {
        t = selTrack.lock();
        if (t == nullptr) return false;
        auto fx = t->getEffects();
        for (const auto& e : *fx)
            if (e.id == selId) { out = e; return true; }
        return false;
    }

    void modify (const std::shared_ptr<TrackState>& t, int id, const std::function<void (Effect&)>& fn)
    {
        editEffect (t, id, fn);
        touch();
    }

    // ---- CROSS TRACK: aynı xg'li efektler (her track'te bir kopya) tek kutu olarak çizilir, konum / uzunluk birlikte değişir
    struct XGroup { int xg = 0, type = 0, top = 0, bottom = 0; double start = 0.0, length = 0.0; bool muted = false; std::vector<std::pair<int, int>> m; };   // m: (lane, efekt id)

    static std::vector<XGroup> crossGroups (const std::vector<std::shared_ptr<TrackState>>& tr)
    {
        std::vector<XGroup> out;
        for (size_t i = 0; i < tr.size(); ++i)
            for (const auto& e : *tr[i]->getEffects())
            {
                if (e.xg == 0) continue;
                auto it = std::find_if (out.begin(), out.end(), [&e] (const XGroup& G) { return G.xg == e.xg; });
                if (it == out.end()) { out.push_back ({ e.xg, e.type, (int) i, (int) i, e.start, e.length, e.muted, {} }); it = out.end() - 1; }
                it->bottom = (int) i;
                it->m.push_back ({ (int) i, e.id });
            }
        return out;
    }

    // Efektin kendisi ile (varsa) gruptaki tüm kopyaları aynı işlemle değiştirir. Konum / uzunluk gibi grup düzeyindeki işlemler için
    void modifyX (const std::shared_ptr<TrackState>& t, int id, const std::function<void (Effect&)>& fn)
    {
        int xg = 0;
        for (const auto& e : *t->getEffects()) if (e.id == id) xg = e.xg;
        if (xg == 0) { modify (t, id, fn); return; }
        std::vector<std::pair<std::shared_ptr<TrackState>, int>> all;
        for (auto& tr : visibleTracks())
            for (const auto& e : *tr->getEffects())
                if (e.xg == xg) all.emplace_back (tr, e.id);
        for (auto& it : all) editEffect (it.first, it.second, fn);
        touch();
    }

    // Kontrol kartından gelen değişiklik: grup tümüyle seçiliyse (genel kontroller) hepsine, tek track'in efekti seçiliyse yalnız ona
    void modifyKnob (const std::shared_ptr<TrackState>& t, int id, const std::function<void (Effect&)>& fn)
    {
        if (selectedGroup() != 0) modifyX (t, id, fn); else modify (t, id, fn);
    }

    // Seçimin tamamı tek bir cross track grubunun tüm kopyalarıysa grubun xg'si (n: kopya sayısı), yoksa 0
    int selectedGroup (int* n = nullptr)
    {
        if (selIds.size() < 2) return 0;
        int xg = 0, cnt = 0, total = 0;
        for (auto& t : visibleTracks())
            for (const auto& e : *t->getEffects())
                if (isSel (e.id)) { if (e.xg == 0 || (xg != 0 && e.xg != xg)) return 0; xg = e.xg; ++cnt; }
        if (xg == 0 || cnt != (int) selIds.size()) return 0;
        for (auto& t : visibleTracks()) for (const auto& e : *t->getEffects()) if (e.xg == xg) ++total;
        if (total != cnt) return 0;
        if (n != nullptr) *n = cnt;
        return xg;
    }

    int xgOf (int id)
    {
        for (auto& t : visibleTracks()) for (const auto& e : *t->getEffects()) if (e.id == id) return e.xg;
        return 0;
    }

    void selectGroup (int xg, const std::shared_ptr<TrackState>& t, int id)   // grubun tüm kopyaları seçilir; kontrol kartı (t, id) kopyasını gösterir
    {
        selIds.clear();
        for (auto& tr : visibleTracks()) for (const auto& e : *tr->getEffects()) if (e.xg == xg) selIds.push_back (e.id);
        selTrack = t; selId = id;
        if (onSelectionChanged) onSelectionChanged();
        repaint();
    }

    void normalizeGroups()   // tek kopyası kalan grup, normal efekte döner
    {
        auto tr = visibleTracks();
        for (const auto& G : crossGroups (tr))
            if (G.m.size() == 1) editEffect (tr[(size_t) G.m[0].first], G.m[0].second, [] (Effect& f) { f.xg = 0; });
        touch();
    }

    // Undo / Redo sonrası: silinen efektler seçimden düşer, kontrol kartı ve çizim yenilenir
    void historyApplied()
    {
        std::vector<int> alive;
        for (auto& it : selectedItems()) alive.push_back (it.second);
        selIds = alive;
        if (alive.empty()) { selTrack.reset(); selId = -1; }
        else if (! isSel (selId)) { selId = alive.back(); selTrack = selectedItems().back().first; }
        if (onSelectionChanged) onSelectionChanged();
        touch();
    }

    void select (std::shared_ptr<TrackState> t, int id)   // tek seçim
    {
        selTrack = t; selId = id;
        selIds.clear();
        if (id >= 0) selIds.push_back (id);
        if (onSelectionChanged) onSelectionChanged();
        repaint();
    }

    int selectionCount() const { return (int) selIds.size(); }
    bool isSel (int id) const { return id >= 0 && std::find (selIds.begin(), selIds.end(), id) != selIds.end(); }

    // Seçili tüm efektler (hangi kanalda olursa olsun)
    std::vector<std::pair<std::shared_ptr<TrackState>, int>> selectedItems()
    {
        std::vector<std::pair<std::shared_ptr<TrackState>, int>> out;
        for (auto& t : visibleTracks())
            for (const auto& e : *t->getEffects())
                if (isSel (e.id)) out.emplace_back (t, e.id);
        return out;
    }

    void deleteSelected()
    {
        FxHistory::Group grp;
        for (auto& t : visibleTracks())
        {
            auto v = *t->getEffects();
            const auto n = v.size();
            v.erase (std::remove_if (v.begin(), v.end(), [this] (const Effect& e) { return isSel (e.id); }), v.end());
            if (v.size() != n) t->setEffects (std::move (v));
        }
        select (nullptr, -1);
        normalizeGroups();
    }

    void selectAll()
    {
        selIds.clear();
        std::shared_ptr<TrackState> last; int lastId = -1;
        for (auto& t : visibleTracks())
            for (const auto& e : *t->getEffects()) { selIds.push_back (e.id); last = t; lastId = e.id; }
        selTrack = last; selId = lastId;
        if (onSelectionChanged) onSelectionChanged();
        repaint();
    }

    void toggleMute (const std::shared_ptr<TrackState>& t, int id)
    {
        modify (t, id, [] (Effect& f) { f.muted = ! f.muted; });
    }

    void toggleFan (const std::shared_ptr<TrackState>& t, int id)
    {
        modify (t, id, [] (Effect& f) { f.fan = ! f.fan; });
        select (t, id);   // kontrol paneli yenilensin
    }

    void toggleDark (const std::shared_ptr<TrackState>& t, int id)
    {
        modify (t, id, [] (Effect& f) { f.dark = ! f.dark; });
    }

    // Efektin göründüğü yere kaydır (kaynak / tekrar bölgesi dahil)
    void goTo (const std::shared_ptr<TrackState>& t, int id)
    {
        for (const auto& e : *t->getEffects())
            if (e.id == id)
            {
                const double a = e.start - leadSeconds (e, effBpm (t->hostBpm)), vis = (getWidth() - headerW) / pps;
                if (a < viewStart || e.start + e.length > viewStart + vis) viewStart = juce::jmax (0.0, a - vis * 0.15);
            }
        repaint();
    }

    bool allMuted() const
    {
        bool any = false;
        for (auto& t : Registry::get().list())
            for (auto& e : *t->getEffects()) { any = true; if (! e.muted) return false; }
        return any;
    }
    bool anyEffects() const
    {
        for (auto& t : Registry::get().list()) if (! t->getEffects()->empty()) return true;
        return false;
    }
    void muteAll()
    {
        FxHistory::Group grp;
        const bool target = ! allMuted();
        for (auto& t : Registry::get().list())
        {
            auto v = *t->getEffects();
            for (auto& e : v) e.muted = target;
            t->setEffects (std::move (v));
        }
        touch();
    }

    void moveEffect (const std::shared_ptr<TrackState>& from, const std::shared_ptr<TrackState>& to, int id)
    {
        auto src = *from->getEffects();
        auto it = std::find_if (src.begin(), src.end(), [id] (const Effect& e) { return e.id == id; });
        if (it == src.end()) return;
        const Effect e = *it;
        src.erase (it);
        from->setEffects (std::move (src));
        auto dst = *to->getEffects();
        dst.push_back (e);
        to->setEffects (std::move (dst));
        touch();
    }

    void addEffect (const std::shared_ptr<TrackState>& t, int type, double start)
    {
        auto v = *t->getEffects();
        auto e = makeEffect (type, juce::jmax (0.0, start));
        v.push_back (e);
        t->setEffects (std::move (v));
        select (t, e.id);
        touch();
    }

    //==============================================================
    void paint (juce::Graphics& g) override
    {
        ++paintGen;
        curScale = juce::jmax (1.f, g.getInternalContext().getPhysicalPixelScaleFactor());
        const auto clip = g.getClipBounds();
        g.fillAll (Pal::bg);
        auto tracks = visibleTracks();
        clampScroll (tracks);
        const bool fullPaint = clip.contains (getLocalBounds());
        if (fullPaint) ++glassGen;

        int ly = rulerH - scrollY;
        for (size_t i = 0; i < tracks.size(); ++i)
        {
            const int lh = laneHOf (tracks[i], tracks.size());
            if (ly + lh > rulerH && ly < getHeight()) drawLane (g, tracks[i], juce::Rectangle<int> (0, ly, getWidth(), lh), (int) i);
            ly += lh;
        }
        drawCrossGroups (g, tracks);   // normal efektlerin ÜSTÜNE, daha saydam
        if (const int ms = maxScroll (tracks); ms > 0)   // kaydırma çubuğu
        {
            const int vh = getHeight() - rulerH, th = juce::jmax (28, vh * vh / (vh + ms)), ty = rulerH + (int) ((long long) (vh - th) * scrollY / ms);
            g.setColour (juce::Colours::white.withAlpha (sbDrag ? 0.32f : 0.16f));
            g.fillRoundedRectangle ((float) getWidth() - 8.f, (float) ty, 4.f, (float) th, 2.f);
        }

        if (clip.getY() < rulerH) drawRuler (g);
        if (fullPaint) sweepGlass();

        if (hasRange)   // cetvelin üst yarısından sürüklenerek seçilen alan: loop açıkken döngüye girer, çift tık siler
        {
            const float x1 = (float) timeToX (selRange.a), x2 = (float) timeToX (selRange.b);
            const float cx1 = juce::jmax ((float) headerW, x1), cx2 = juce::jmin ((float) getWidth(), x2);
            if (cx2 > cx1)
            {
                g.setColour (Pal::accent.withAlpha (0.10f));
                g.fillRect (cx1, (float) rulerH, cx2 - cx1, (float) (getHeight() - rulerH));
                g.setColour (Pal::accent.withAlpha (0.45f));
                g.fillRect (cx1, 0.f, cx2 - cx1, (float) (rulerH / 2));
                g.setColour (Pal::accent.withAlpha (0.9f));
                if (x1 >= (float) headerW) g.fillRect (x1 - 0.5f, 0.f, 1.f, (float) getHeight());
                if (x2 <= (float) getWidth()) g.fillRect (x2 - 0.5f, 0.f, 1.f, (float) getHeight());
            }
        }

        if (marquee)
        {
            const auto r = juce::Rectangle<float> (mqA.toFloat(), mqB.toFloat());
            g.setColour (Pal::accent.withAlpha (0.14f));
            g.fillRect (r);
            g.setColour (Pal::accent.withAlpha (0.85f));
            g.drawRect (r, 1.f);
        }

        const double t = shownTime();
        const float px = (float) timeToX (t);
        if (px >= (float) headerW && px <= (float) getWidth())
        {
            if (ownTrack->calib)   // kalibrasyon: her tam saniyede parlama; ses tıkıyla aynı anda görünmeli
            {
                const double ph = t - std::floor (t);
                if (ph < 0.12)
                {
                    g.setColour (Pal::warn.withAlpha ((float) (0.55 * (1.0 - ph / 0.12))));
                    g.fillRect (px - 14.f, 0.f, 28.f, (float) getHeight());
                }
            }
            const juce::Colour playhead (0xfff2f2f6);
            g.setColour (playhead.withAlpha (0.95f));
            g.fillRect (px - 0.5f, 12.f, 1.f, (float) (getHeight() - 12));
            juce::Path flag;   // bayrak: yuvarlak gövde + aşağı bakan uç
            flag.addRoundedRectangle (px - 6.f, 2.f, 12.f, 10.f, 3.f);
            flag.startNewSubPath (px - 4.f, 10.f); flag.lineTo (px + 4.f, 10.f); flag.lineTo (px, 16.f); flag.closeSubPath();
            g.fillPath (flag);
        }

    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        FxHistory::get().beginGesture();   // mouseUp'a kadar (Alt+kopya, taşıma, boyut, fade) tek Undo işlemi
        grabKeyboardFocus();
        auto h = hitTest (e.getPosition());
        dragMode = 0; panning = false; scrubbing = false; rangeDrag = false; emptyClick = false; marquee = false; mqPending = false; collapseOnUp = false; phDrag = false; dragItems.clear(); dragHasX = false; crossXg = 0; expandXg = 0;
        const bool addMod = e.mods.isShiftDown() || e.mods.isCtrlDown() || e.mods.isCommandDown();

        {
            auto tr0 = visibleTracks();
            if (! e.mods.isPopupMenu() && maxScroll (tr0) > 0 && e.x >= getWidth() - kSbW && e.y >= rulerH) { sbDrag = true; sbY0 = e.y; sbS0 = scrollY; return; }
            if (! e.mods.isPopupMenu() && e.x < headerW && e.y >= rulerH)   // başlığın alt kenarı: basılı tut + sürükle = track yüksekliği
            {
                const int ei = edgeAt (tr0, e.y);
                if (ei >= 0) { rsTrack = tr0[(size_t) ei]; rsY0 = e.y; rsH0 = laneHOf (rsTrack, tr0.size()); return; }
            }
        }

        if (! e.mods.isPopupMenu() && e.y < 15)   // çizginin tepesindeki tutamaç: sürükle = konumu oynat (cetvel sürüklemelerinden önce yakalanır)
        {
            const float px = (float) timeToX (shownTime());
            if (px >= (float) headerW && px <= (float) getWidth() && std::abs ((float) e.x - px) <= 8.f)
            {
                phDrag = true; phT = juce::jmax (0.0, xToTime (e.x));
                repaint();
                return;
            }
        }

        if (e.x < headerW && e.y >= rulerH)   // sol başlık: efekt ikonu (tık = git, sağ tık = menü) ya da track'i sürükleyip sırala
        {
            const auto hh = headerHit (e.getPosition());
            if (hh.id >= 0)
            {
                select (hh.track, hh.id);
                if (e.mods.isPopupMenu()) showPop (hh, e.getPosition(), 0.0); else goTo (hh.track, hh.id);
                return;
            }
            select (nullptr, -1);
            if (hh.track != nullptr && ! e.mods.isPopupMenu()) { dragTrack = hh.track; dragMode = 4; repaint(); }
            return;
        }
        if (e.y < rulerH && e.x >= headerW && ! e.mods.isPopupMenu())
        {
            // cetvelin üst yarısı: sürükle = alan seç (tık = atla). Alt yarısı: tık = atla; basılı sürükle = sağa/sola kaydır, aşağı/yukarı zoom (Studio One gibi)
            if (e.y < rulerH / 2) { rangeDrag = true; rulerMoved = false; panX0 = e.x; rangeA0 = juce::jmax (0.0, xToTime (e.x)); return; }
            scrubbing = true; rulerMoved = false;
            panX0 = e.x; panY0 = e.y; panPps0 = pps; rulerAnchor = xToTime (e.x);
            return;
        }
        if (e.mods.isPopupMenu())
        {
            if (h.id >= 0 && ! isSel (h.id)) { if (h.xg != 0) selectGroup (h.xg, h.track, h.id); else select (h.track, h.id); }   // seçili grubun üstüne sağ tık: menü tüm gruba uygulanır
            if (h.track != nullptr) showPop (h, e.getPosition(), xToTime (e.x));
            return;
        }
        if (h.id >= 0)
        {
            if (addMod && ! e.mods.isAltDown())   // Shift / Ctrl + tık: seçime ekle / çıkar
            {
                if (h.xg != 0)   // cross track kutusu: tüm kopyalar birlikte
                {
                    const bool on = isSel (h.id);
                    for (auto& G : crossGroups (visibleTracks()))
                        if (G.xg == h.xg) for (auto& m : G.m) { const auto it = std::find (selIds.begin(), selIds.end(), m.second); if (on && it != selIds.end()) selIds.erase (it); else if (! on && it == selIds.end()) selIds.push_back (m.second); }
                    if (! on) { selTrack = h.track; selId = h.id; }
                    else if (! selIds.empty()) { const auto items = selectedItems(); selTrack = items.back().first; selId = items.back().second; } else { selTrack.reset(); selId = -1; }
                    if (onSelectionChanged) onSelectionChanged();
                    repaint();
                }
                else toggleSel (h.track, h.id);
                return;
            }
            expandXg = 0;
            if (h.xg != 0 && ! e.mods.isAltDown()) groupClick (h);
            else if (! isSel (h.id)) select (h.track, h.id);
            else { selTrack = h.track; selId = h.id; collapseOnUp = ! e.mods.isAltDown() && selIds.size() > 1; }   // grup içinde tık: sürüklemezse tek seçime iner

            if (e.mods.isAltDown())   // Alt + sürükle: seçili TÜM efektlerin kopyaları farenin ucunda taşınır, bırakılan yere yerleşir
            {
                std::vector<int> copies; int primary = -1;
                const int sgx = selectedGroup();
                int newX = 0;   // tümüyle seçili grubun kopyası yeni bir grup olur; kısmi seçimde kopyalar normal efekt
                for (auto& t : visibleTracks())
                {
                    auto v = *t->getEffects();
                    const auto n = v.size();
                    for (size_t i = 0; i < n; ++i)
                        if (isSel (v[i].id))
                        {
                            Effect f = v[i];
                            const bool prim = f.id == h.id;
                            f.id = nextEffectId();
                            if (f.xg != 0) { if (f.xg == sgx) { if (newX == 0) newX = newGroupId(); f.xg = newX; } else f.xg = 0; }
                            if (prim) primary = f.id;
                            copies.push_back (f.id);
                            v.push_back (f);
                        }
                    if (v.size() != n) t->setEffects (std::move (v));
                }
                if (primary >= 0)
                {
                    h.id = primary; selIds = copies; selTrack = h.track; selId = primary;
                    if (onSelectionChanged) onSelectionChanged();
                    touch();
                }
            }
            dragTrack = h.track; dragId = h.id; dragMode = h.part;
            dragT0 = xToTime (e.x); dragY0 = e.y; fadeCurving = false;
            crossXg = 0;
            if (h.part == 7 || h.part == 8)
                for (const auto& f : *h.track->getEffects()) if (f.id == h.id) { crossTpl = f; crossXg = f.xg; }
            auto fx = h.track->getEffects();
            for (const auto& f : *fx)
                if (f.id == h.id) { origStart = f.start; origLen = f.length; origFadeC = h.part == 5 ? f.fadeInC : f.fadeOutC; }
            for (auto& it : selectedItems())
                for (const auto& f : *it.first->getEffects())
                    if (f.id == it.second) dragItems.push_back ({ it.first, it.second, f.start, f.xg });
            dragHasX = std::any_of (dragItems.begin(), dragItems.end(), [] (const DragItem& d) { return d.xg != 0; });
        }
        else if (e.mods.isMiddleButtonDown())   // orta tuş + sürükle: görünümü kaydır
        {
            panning = true; panX0 = e.x; panY0 = e.y; panView0 = viewStart; panScroll0 = scrollY;
        }
        else if (e.x >= headerW && e.y >= rulerH)   // boş alanda basılı tut + sürükle: seçim kutusu; sadece tık: atla
        {
            mqBase = addMod ? selIds : std::vector<int>();
            if (! addMod) select (nullptr, -1);
            mqPending = true; emptyClick = true; mqA = e.getPosition();
        }
        else select (nullptr, -1);
    }

    struct Hit { std::shared_ptr<TrackState> track; int id = -1, part = 0, xg = 0; };   // xg != 0: cross track kutusuna isabet (track / id: imlecin altındaki track'in kopyası)

    // Cross track kutusuna tık: ilk tık = tüm kopyalar (genel kontroller); sonraki tık = tıklanan track'in kopyası; o kopyaya tekrar tık = genele dön
    void groupClick (const Hit& h)
    {
        const int sg = selectedGroup();
        if (sg == h.xg) { selTrack = h.track; selId = h.id; collapseOnUp = h.part == 1; }
        else if (selIds.size() == 1 && isSel (h.id)) { selTrack = h.track; selId = h.id; expandXg = h.part == 1 ? h.xg : 0; }
        else if (selIds.size() == 1 && xgOf (selId) == h.xg) select (h.track, h.id);
        else selectGroup (h.xg, h.track, h.id);
    }

    // Üst / alt kenar sürükleme: efekt, imlecin geldiği track'e kadar kopyalanarak uzar (aynı anda hepsine uygulanır); geri çekince kopyalar silinir
    void crossResize (int y)
    {
        auto tr = visibleTracks();
        int l = laneIndexAt (tr, y);
        if (l < 0) l = y < rulerH ? 0 : (int) tr.size() - 1;
        const auto isMember = [this] (const Effect& f) { return f.id == crossTpl.id || (crossXg != 0 && f.xg == crossXg); };
        int top = -1, bottom = -1;
        for (size_t i = 0; i < tr.size(); ++i)
            for (const auto& f : *tr[i]->getEffects())
                if (isMember (f)) { if (top < 0) top = (int) i; bottom = (int) i; }
        if (top < 0) return;
        int nt = top, nb = bottom;
        if (dragMode == 8) nb = juce::jmax (top, l); else nt = juce::jmin (bottom, l);
        if (nt == top && nb == bottom) return;
        if (crossXg == 0) crossXg = newGroupId();

        for (size_t i = 0; i < tr.size(); ++i)
        {
            const bool inside = (int) i >= nt && (int) i <= nb;
            auto v = *tr[i]->getEffects();
            bool ch = false, found = false;
            for (auto it = v.begin(); it != v.end();)
            {
                if (! isMember (*it)) { ++it; continue; }
                if (! inside) { it = v.erase (it); ch = true; continue; }
                found = true;
                if (it->xg != crossXg) { it->xg = crossXg; ch = true; }
                ++it;
            }
            if (inside && ! found)
            {
                Effect c = crossTpl;
                renewIds (c);
                c.xg = crossXg;
                v.push_back (std::move (c));
                ch = true;
            }
            if (ch) tr[i]->setEffects (std::move (v));
        }
        std::shared_ptr<TrackState> st; int sid = -1;
        for (auto& t : tr)
            for (const auto& f : *t->getEffects())
                if (f.xg == crossXg && (sid < 0 || f.id == crossTpl.id)) { st = t; sid = f.id; }
        if (sid >= 0) selectGroup (crossXg, st, sid);
        touch();
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (e.x < headerW && e.y >= rulerH)   // başlığın alt kenarına çift tık: yüksekliği otomatiğe döndür
        {
            auto tr0 = visibleTracks();
            const int ei = edgeAt (tr0, e.y);
            if (ei >= 0) { laneHs.erase (tr0[(size_t) ei].get()); clampScroll (tr0); repaint(); return; }
        }
        if (hasRange && e.x >= headerW && xToTime (e.x) >= selRange.a && xToTime (e.x) <= selRange.b && (e.y < rulerH || hitTest (e.getPosition()).id < 0))
        {
            hasRange = false; repaint();   // seçili alanın üstünde çift tık: alanı sil
            return;
        }
        if (e.x < headerW && e.y >= rulerH)   // kanal adına çift tık: yeniden adlandır
        {
            if (headerHit (e.getPosition()).id >= 0) return;
            const int l = laneAt (e.y);
            auto tr = visibleTracks();
            if (l >= 0)
            {
                renaming = tr[(size_t) l];
                renameBox.setText (renaming->name, false);
                renameBox.setBounds (4, laneTop (tr, (size_t) l) + 8, headerW - 8, 24);
                renameBox.setVisible (true);
                renameBox.grabKeyboardFocus();
                renameBox.selectAll();
            }
            return;
        }
        const auto h = hitTest (e.getPosition());
        if (h.id < 0) return;
        if (h.part == 5 || h.part == 6) { modify (h.track, h.id, [p = h.part] (Effect& f) { (p == 5 ? f.fadeInC : f.fadeOutC) = 0.f; }); return; }   // fade tutamacına çift tık: eğriyi doğrusala döndür
        select (h.track, h.id);
        audition();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (phDrag) { phT = juce::jmax (0.0, xToTime (juce::jlimit (headerW, getWidth(), e.x))); return; }   // dar şerit çizimini 60 Hz timer yapar
        if (sbDrag)
        {
            auto tr = visibleTracks();
            const int vh = juce::jmax (1, getHeight() - rulerH);
            scrollY = sbS0 + (int) ((long long) (e.y - sbY0) * (vh + maxScroll (tr)) / vh);
            clampScroll (tr); repaint(); return;
        }
        if (rsTrack != nullptr)
        {
            laneHs[rsTrack.get()] = juce::jlimit (kMinLane, kMaxLane, rsH0 + e.y - rsY0);
            clampScroll (visibleTracks()); repaint(); return;
        }
        if (rangeDrag)
        {
            if (! rulerMoved && std::abs (e.x - panX0) < 4) return;
            rulerMoved = true;
            const double t = juce::jmax (0.0, xToTime (e.x));
            selRange = { juce::jmin (rangeA0, t), juce::jmax (rangeA0, t) };
            hasRange = selRange.b - selRange.a >= 0.05;
            repaint();
            return;
        }
        if (scrubbing)
        {
            if (! rulerMoved && std::abs (e.x - panX0) < 4 && std::abs (e.y - panY0) < 4) return;
            rulerMoved = true;
            pps = juce::jlimit (2.0, 1500.0, panPps0 * std::exp ((e.y - panY0) * 0.01));   // aşağı = yakınlaş
            viewStart = juce::jmax (0.0, rulerAnchor - (e.x - headerW) / pps);             // başlangıç noktası imlecin altında kalır
            repaint();
            return;
        }
        if (panning)
        {
            viewStart = juce::jmax (0.0, panView0 - (e.x - panX0) / pps);
            scrollY = panScroll0 - (e.y - panY0); clampScroll (visibleTracks());   // dikey: kanallar arasında gezin
            repaint();
            return;
        }
        if (mqPending)
        {
            if (! marquee && e.getPosition().getDistanceFrom (mqA) < 4) return;
            marquee = true;
            mqB = { juce::jlimit (headerW, getWidth(), e.x), juce::jlimit (rulerH, getHeight(), e.y) };
            const auto r = juce::Rectangle<float> (mqA.toFloat(), mqB.toFloat());
            auto ids = mqBase;
            for (int id : effectsInRect (r)) if (std::find (ids.begin(), ids.end(), id) == ids.end()) ids.push_back (id);
            if (ids != selIds)
            {
                selIds = ids;
                const auto items = selectedItems();
                if (! items.empty()) { selTrack = items.back().first; selId = items.back().second; } else { selTrack.reset(); selId = -1; }
                if (onSelectionChanged) onSelectionChanged();
            }
            repaint();
            return;
        }
        if (dragMode == 0 || dragTrack == nullptr) return;
        collapseOnUp = false;

        if (dragMode == 4)   // track sırası: sürüklenen kanal farenin geldiği sıraya geçer
        {
            auto tr = visibleTracks();
            int l = laneIndexAt (tr, e.y);
            if (l < 0) l = e.y < rulerH ? 0 : (int) tr.size() - 1;
            const auto it = std::find (tr.begin(), tr.end(), dragTrack);
            if (it != tr.end() && tr[(size_t) l] != dragTrack)
            {
                tr.erase (it);
                tr.insert (tr.begin() + l, dragTrack);
                Registry::get().reorder (tr);
                repaint();
            }
            return;
        }
        if (dragMode == 7 || dragMode == 8) { crossResize (e.y); return; }
        if (dragMode == 1 && ! dragHasX)   // dikey sürükleme: seçili efektler (hepsi birlikte, aynı kanal farkıyla) başka vokal kanallarına taşınır (cross track kopyaları kanal değiştirmez)
        {
            const int l = laneAt (e.y);
            auto tr = visibleTracks();
            const auto idxOf = [&tr] (const std::shared_ptr<TrackState>& t) { return (int) (std::find (tr.begin(), tr.end(), t) - tr.begin()); };
            if (l >= 0 && tr[(size_t) l] != dragTrack)
            {
                const int dl = l - idxOf (dragTrack);
                bool ok = true;
                for (auto& it : dragItems) { const int k = idxOf (it.track) + dl; if (k < 0 || k >= (int) tr.size()) ok = false; }
                if (ok)
                {
                    for (auto& it : dragItems)
                    {
                        auto dst = tr[(size_t) (idxOf (it.track) + dl)];
                        if (dst != it.track) { moveEffect (it.track, dst, it.id); it.track = dst; }
                    }
                    dragTrack = tr[(size_t) l];
                    selTrack = dragTrack;
                }
            }
        }
        const double xt = xToTime (e.x), dt = xt - dragT0, os = origStart, ol = origLen;
        const int mode = dragMode;
        if (mode >= 5 && std::abs (e.y - dragY0) > 6) fadeCurving = true;   // fade tutamacı: yatay = süre, dikey (6 px ölü bölgeden sonra) = eğri; aşağı = daha erken duyulur
        const float nc = fadeCurving ? juce::jlimit (-1.f, 1.f, origFadeC + (float) (e.y - dragY0) / 70.f) : origFadeC;
        if (mode == 1)   // yatay: seçili hepsi aynı miktarda kayar
        {
            const int sg = selectedGroup();
            for (auto& it : dragItems)
            {
                const double s0 = it.start0;
                const auto mv = [s0, dt] (Effect& f) { f.start = s0 + dt; };
                if (it.xg != 0 && it.xg != sg) modifyX (it.track, it.id, mv);   // grubun yalnız bir kopyası seçili: hepsi birlikte kayar
                else modify (it.track, it.id, mv);
            }
            return;
        }
        modifyX (dragTrack, dragId, [mode, os, ol, dt, xt, nc] (Effect& f)
        {
            if (mode == 2) { const double ns = juce::jlimit (0.0, os + ol - 0.05, os + dt); f.start = ns; f.length = os + ol - ns; }
            else if (mode == 3) f.length = ol + dt;
            else if (mode == 5) { f.fadeIn = juce::jlimit (0.0, juce::jmax (0.0, f.length - f.fadeOut), xt - f.start); if (f.fadeIn < 0.02) f.fadeIn = 0.0; f.fadeInC = nc; }          // sol üst köşe: fade-in
            else if (mode == 6) { f.fadeOut = juce::jlimit (0.0, juce::jmax (0.0, f.length - f.fadeIn), f.start + f.length - xt); if (f.fadeOut < 0.02) f.fadeOut = 0.0; f.fadeOutC = nc; }   // sağ üst köşe: fade-out
        });
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (sbDrag || rsTrack != nullptr) { sbDrag = false; rsTrack = nullptr; }
        else if (phDrag) { phDrag = false; seekTo (phT); }
        else if (rangeDrag) { if (! rulerMoved) seekTo (xToTime (e.x)); }
        else if (scrubbing) { if (! rulerMoved) seekTo (xToTime (e.x)); }
        else if (mqPending && ! marquee && emptyClick && ! e.mouseWasDraggedSinceMouseDown()) seekTo (xToTime (e.x));   // boş alana tık = atla
        else if (collapseOnUp && dragMode != 0 && ! e.mouseWasDraggedSinceMouseDown()) select (dragTrack, dragId);       // grup içinde sürüklemeden tık: tek seçim
        else if (expandXg != 0 && dragMode != 0 && dragTrack != nullptr && ! e.mouseWasDraggedSinceMouseDown()) selectGroup (expandXg, dragTrack, dragId);   // tek track'in efekti seçiliyken tekrar tık: genel seçim
        dragMode = 0; panning = false; scrubbing = false; rangeDrag = false; emptyClick = false; dragTrack = nullptr;
        marquee = false; mqPending = false; collapseOnUp = false; dragItems.clear(); expandXg = 0; dragHasX = false;
        if (crossXg != 0) { crossXg = 0; normalizeGroups(); }
        FxHistory::get().endGesture();
        repaint();
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto h = hitTest (e.getPosition());
        const bool ruler = e.y < rulerH && e.x >= headerW;
        const bool grip = e.y < 15 && std::abs ((float) e.x - (float) timeToX (shownTime())) <= 8.f && e.x >= headerW;
        const bool head = e.x < headerW && e.y >= rulerH;
        const bool edge = head && edgeAt (visibleTracks(), e.y) >= 0;
        setMouseCursor (grip ? juce::MouseCursor::DraggingHandCursor : h.part >= 7 ? juce::MouseCursor::UpDownResizeCursor : h.part >= 2 ? juce::MouseCursor::LeftRightResizeCursor
                        : edge ? juce::MouseCursor::UpDownResizeCursor
                        : head ? (headerHit (e.getPosition()).id >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::DraggingHandCursor)
                        : ruler ? (e.y < rulerH / 2 ? juce::MouseCursor::IBeamCursor : juce::MouseCursor::PointingHandCursor) : juce::MouseCursor::NormalCursor);
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        {
            auto tr = visibleTracks();
            if (maxScroll (tr) > 0 && (e.x < headerW || e.mods.isAltDown()))   // başlık üstünde ya da Alt + tekerlek: track listesini dikey kaydır
            {
                scrollY -= (int) (w.deltaY * 400.f);
                clampScroll (tr); repaint(); return;
            }
        }
        if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
        {
            const float d = std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY;
            viewStart = juce::jmax (0.0, viewStart - d * 400.0 / pps);
        }
        else
        {
            const double tm = xToTime (e.x);
            pps = juce::jlimit (2.0, 1500.0, pps * std::exp ((double) w.deltaY * 1.5));
            viewStart = juce::jmax (0.0, tm - (e.x - headerW) / pps);
        }
        repaint();
    }

    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::escapeKey) { if (! pop.isVisible()) return false; pop.close(); return true; }
        if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) { deleteSelected(); return true; }
        if (k == juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0)) { selectAll(); return true; }
        if (k == juce::KeyPress::spaceKey) return handleSpace();
        if (k == juce::KeyPress::homeKey) { seekTo (0.0); return true; }
        return false;
    }

    bool popVisible() const { return pop.isVisible(); }
    void resized() override { pop.setBounds (getLocalBounds()); nameBox.setBounds (getLocalBounds()); }

private:
    static constexpr int headerW = 148, rulerH = 30;
public:
    static constexpr int kBarH = 56;   // editörün üst barı: cetvelle tek gradient
private:
    Pop pop;
    NameBox nameBox;
    juce::TextEditor renameBox;
    std::shared_ptr<TrackState> renaming;
    void commitRename()
    {
        if (renaming != nullptr && renameBox.getText().trim().isNotEmpty()) renaming->name = renameBox.getText().trim();
        renaming = nullptr;
        renameBox.setVisible (false);
        repaint();
    }
    bool animating = false;

    //==============================================================
    // Render önbellekleri

    // Waveform "tile": kTileBars çubuk (512 px), mutlak çubuk indeksine bağlı. Kaydırmada yeniden çizilmez, yalnızca ofsetle basılır;
    // yalnızca içeriği (peak / animasyon / zoom) değişen tile yeniden üretilir. Bulanık (cam efekti altı) kopya tile başına BİR kez üretilir.
    static constexpr int kTileBars = 128, kTilePx = kTileBars * 4, kTilePad = 8;
    struct WaveTile
    {
        juce::Image src, sharp, blur;
        juce::uint64 hash = 0;
        juce::uint32 gen = 0;
        float scale = 1.f;
        bool valid = false, empty = true, hasBlur = false;
    };
    std::unordered_map<const TrackState*, std::unordered_map<int, WaveTile>> tiles;

    // layoutRows sonucu: efekt listesi (değişmez anlık görüntü) değişene kadar yeniden hesaplanmaz
    struct Layout { std::shared_ptr<const std::vector<Effect>> fx; std::vector<int> rowOf, rowsOf; };
    std::unordered_map<const TrackState*, Layout> layouts;

    // Cam efekt gövdesi (bulanık waveform + renk + parlama) hazır görüntü olarak
    struct Glass { juce::Image comp; juce::uint64 key = 0; juce::uint32 gen = 0; };
    std::unordered_map<int, Glass> glass;
    size_t glassPx = 0;
    juce::uint32 paintGen = 0, glassGen = 0, lastRevealMs = 0;
    int evictTick = 0, sigTick = 0;
    float curScale = 1.f;   // son çizimdeki fiziksel piksel ölçeği (Windows DPI): waveform tile'ları fiziksel çözünürlükte üretilir (vektör keskinliği korunur)
    juce::uint64 lastSig = 0, peakSig = 0;
    float lastPx = -1e9f;
    bool lastCalib = false;

    static void mix (juce::uint64& h, juce::uint64 v) { h = (h ^ v) * 1099511628211ull; }
    static juce::uint64 fbits (float f) { juce::uint32 u; std::memcpy (&u, &f, 4); return u; }
    static juce::uint64 dbits (double d) { juce::uint64 u; std::memcpy (&u, &d, 8); return u; }

    int maxTile() const { return (int) (TrackState::kBuckets * pps / (4.0 * TrackState::kPerSec)) / kTileBars + 1; }

    std::vector<float>& revealOf (const TrackState& tr)
    {
        auto& rv = reveal[&tr];
        if (rv.empty()) rv.assign ((size_t) (TrackState::kBuckets / 4 + 1), 0.f);
        return rv;
    }

    const Layout& layoutFor (const TrackState* t, const std::shared_ptr<const std::vector<Effect>>& fx)
    {
        auto& L = layouts[t];
        if (L.fx != fx) { L.fx = fx; layoutRows (*fx, L.rowOf, L.rowsOf); }
        return L;
    }

    // görünen aralıktaki duyulmuş dilimler için belirme animasyonunu ilerletir (eskiden drawWave içinde, her çizimde)
    void advanceReveal (const TrackState& tr, float step)
    {
        auto& rv = revealOf (tr);
        const double t0 = juce::jmax (0.0, xToTime ((double) headerW)), t1 = xToTime ((double) getWidth());
        const int gA = (int) (t0 * TrackState::kPerSec) / 4, gB = juce::jmin (TrackState::kBuckets / 4 - 1, (int) (t1 * TrackState::kPerSec) / 4);
        for (int gi = gA; gi <= gB; ++gi)
        {
            float& s = rv[(size_t) gi];
            if (s >= 1.f) continue;
            bool heard = false;
            for (int b = gi * 4; b < gi * 4 + 4; ++b) heard |= tr.peaks[(size_t) b].load (std::memory_order_relaxed) >= 0.f;
            if (heard) { s = juce::jmin (1.f, s + step); animating = true; }
        }
    }

    float barPeak (const TrackState& tr, const std::vector<float>& rv, double barT, int k) const
    {
        const int b0 = (int) std::floor ((double) k * barT * TrackState::kPerSec);
        const int b1 = juce::jmax (b0, (int) std::floor ((double) (k + 1) * barT * TrackState::kPerSec) - 1);
        float pk = -1.f;
        for (int b = juce::jmax (0, b0); b <= b1 && b < TrackState::kBuckets; ++b)
        {
            const float v = tr.peaks[(size_t) b].load (std::memory_order_relaxed);
            if (v < 0.f) continue;
            const float s = rv[(size_t) (b >> 2)];
            pk = juce::jmax (pk, v * (s * (2.f - s)));   // ease-out
        }
        return pk;
    }

    // tile'ın çubuk tepe değerleri (iki çubuk sol/sağ dolgu dahil) + parmak izi
    juce::uint64 tilePeaks (const TrackState& tr, const std::vector<float>& rv, double barT, int ti, int laneH, float* pk) const
    {
        juce::uint64 h = 1469598103934665603ull;
        mix (h, (juce::uint64) laneH); mix (h, dbits (pps)); mix (h, fbits (curScale));
        for (int j = 0; j < kTileBars + 4; ++j)
        {
            const int k = ti * kTileBars - 2 + j;
            pk[j] = k < 0 ? -1.f : barPeak (tr, rv, barT, k);
            mix (h, fbits (pk[j]));
        }
        return h;
    }

    WaveTile& tileFor (const TrackState& tr, int ti, int laneH, bool needBlur)
    {
        auto& t = tiles[&tr][ti];
        if (! (t.valid && t.gen == paintGen))   // aynı çizim içinde bir kez doğrula
        {
            t.gen = paintGen;
            float pk[kTileBars + 4];
            const auto h = tilePeaks (tr, revealOf (tr), 4.0 / pps, ti, laneH, pk);
            if (! t.valid || t.hash != h)
            {
                t.valid = true; t.hash = h; t.hasBlur = false; t.src = {}; t.sharp = {}; t.blur = {};
                bool any = false;
                for (float v : pk) any |= v >= 0.002f;   // sessiz yer: çizgi çizme
                t.empty = ! any;
                if (any)
                {
                    const float sc = curScale;
                    const int padP = (int) std::lround (kTilePad * sc), tileP = (int) std::lround (kTilePx * sc), hP = (int) std::lround (laneH * sc);
                    juce::Image im (juce::Image::ARGB, tileP + 2 * padP, hP, true, juce::SoftwareImageType());
                    {
                        juce::Graphics ig (im);
                        ig.addTransform (juce::AffineTransform::scale ((float) (tileP + 2 * padP) / (float) (kTilePx + 2 * kTilePad), (float) hP / (float) laneH));
                        const float mid = (float) (laneH / 2), half = (float) laneH * 0.5f - 14.f, bw = 2.6f;
                        const juce::Colour col = Pal::wave;
                        juce::Path p;
                        for (int j = 0; j < kTileBars + 4; ++j)
                        {
                            if (pk[j] < 0.002f) continue;
                            const float a = juce::jmax (1.3f, juce::jmin (1.f, std::sqrt (pk[j])) * half);
                            p.addRoundedRectangle ((float) (j * 4), mid - a, bw, a * 2.f, bw * 0.5f);
                        }
                        juce::ColourGradient gr (col.brighter (0.35f).withAlpha (0.95f), 0.f, mid - half, col.withRotatedHue (0.05f).darker (0.1f).withAlpha (0.8f), 0.f, mid + half, false);
                        gr.addColour (0.5, col.withAlpha (0.95f));
                        ig.setGradientFill (gr);
                        ig.fillPath (p);
                    }
                    t.src = im;
                    t.sharp = im.getClippedImage ({ padP, 0, tileP, hP });
                    t.scale = sc;
                }
            }
        }
        if (needBlur && ! t.empty && ! t.hasBlur)
        {
            // cam efekti eskisi gibi mantıksal çözünürlükte bulanıklaşır / birleşir
            const auto logical = t.scale == 1.f ? t.src : t.src.rescaled (kTilePx + 2 * kTilePad, laneH, juce::Graphics::highResamplingQuality);
            juce::Image dst;
            juce::ImageEffects::applyGaussianBlurEffect (1.2f, logical, dst);
            t.blur = dst.getClippedImage ({ kTilePad, 0, kTilePx, laneH });
            t.hasBlur = true;
        }
        return t;
    }

    void evictCaches (const std::vector<std::shared_ptr<TrackState>>& tracks, int ti0, int ti1)
    {
        auto alive = [&] (const TrackState* p) { for (auto& t : tracks) if (t.get() == p) return true; return false; };
        for (auto it = tiles.begin(); it != tiles.end();)
        {
            if (! alive (it->first)) { it = tiles.erase (it); continue; }
            for (auto j = it->second.begin(); j != it->second.end();)
                j = (j->first < ti0 - 1 || j->first > ti1 + 1) ? it->second.erase (j) : std::next (j);
            ++it;
        }
        for (auto it = layouts.begin(); it != layouts.end();) it = alive (it->first) ? std::next (it) : layouts.erase (it);
    }

    void sweepGlass()   // tam çizimde 3 kareden uzun süredir kullanılmayan (silinmiş / görünmeyen) cam görüntülerini at
    {
        for (auto it = glass.begin(); it != glass.end();)
            if (glassGen - it->second.gen > 3) { glassPx -= (size_t) (it->second.comp.getWidth() * it->second.comp.getHeight()); it = glass.erase (it); }
            else ++it;
    }

    static const juce::Path& fxPath (int t)
    {
        static std::map<int, juce::Path> m;
        auto it = m.find (t);
        if (it == m.end()) it = m.emplace (t, Icon::fx (t)).first;
        return it->second;
    }
    static const juce::Font& laneFont() { static const juce::Font f = uiFont (13.f, true); return f; }
    static const juce::Font& rulerFont() { static const juce::Font f = monoFont (10.5f); return f; }

    std::unordered_map<const TrackState*, bool> sounding;   // imleç konumunda şu an ses var mı (başlık noktası)
    std::unordered_map<const TrackState*, std::vector<float>> reveal;   // waveform dilimlerinin belirme animasyonu (0..1)
    struct Range { double a = 0.0, b = 0.0; };
    struct Job { std::vector<Range> q; size_t i = 0; double back = 0.0; juce::uint32 startMs = 0, deadline = 0; bool ran = false; };

    std::shared_ptr<TrackState> ownTrack, dragTrack;
    // seçim ve görünüm track'te durur: editör kapanıp açılınca korunur
    std::weak_ptr<TrackState>& selTrack = ownTrack->ui.selTrack;
    int& selId = ownTrack->ui.selId;
    double& viewStart = ownTrack->ui.viewStart;
    double& pps = ownTrack->ui.pps;
    // çoklu seçim: ana seçim (selTrack / selId, kontrol kartı onu gösterir) + seçili tüm id'ler
    std::vector<int> selIds;
    struct DragItem { std::shared_ptr<TrackState> track; int id; double start0; int xg; };
    std::vector<DragItem> dragItems;
    bool marquee = false, mqPending = false, collapseOnUp = false;
    juce::Point<int> mqA, mqB;
    std::vector<int> mqBase;
    int dragId = -1, dragMode = 0, panX0 = 0, panY0 = 0;   // dragMode: 1 gövde, 2 sol, 3 sağ, 4 track sırası, 5 fade-in, 6 fade-out, 7 üst kenar, 8 alt kenar (cross track)
    int crossXg = 0, expandXg = 0;   // crossXg: kenar sürüklemesinde grubun kimliği (0 = henüz tek efekt); expandXg: sürüklemeden tık = tek track seçiminden genel seçime dön
    bool dragHasX = false;           // sürüklenen seçimde cross track kopyası var: dikey kanal taşıma kapalı
    Effect crossTpl;                 // kenar sürüklemesi başlarken tutulan efekt: yeni track'lere bunun kopyası eklenir
    bool panning = false, scrubbing = false, emptyClick = false, pendingValid = false, jobOn = false, stopHold = false, holdRefSet = false, aud = false, clkValid = false, rulerMoved = false, phDrag = false;
    double phT = 0.0, panPps0 = 0, rulerAnchor = 0, pendingT = 0.0, pendingSnap = 0.0, dragT0 = 0, origStart = 0, origLen = 0, panView0 = 0;
    double holdT = 0.0, holdRef = 0.0, clock = 0.0, clkOff = 0.0, clkWall = 0.0, clkPt = 0.0, shownT = 0.0, tickWall = 0.0;   // shownT: kare görüntüsü (updateClock'ta tek yerde hesaplanır, paint dahil herkes aynı değeri görür)
    std::function<bool (double&, double&)> autoWin;   // büyük otomasyon paneli: döngü penceresi (saniye)
    juce::uint32 autoCool = 0;
    juce::uint32 audStart = 0, cool = 0, pendingMs = 0, playDeadline = 0, lastSpaceMs = 0;
    bool playArmed = false, spaceDown = false;   // playArmed: Play, host Locate'i uygulayana kadar bekliyor
    double lastHostT = 0.0;
    Job job;
    Range selRange;                                  // cetvelden seçilen alan (loop açıkken döngü aralığı)
    bool hasRange = false, rangeDrag = false, fadeCurving = false;
    double rangeA0 = 0.0;
    int dragY0 = 0;
    float origFadeC = 0.f;

    void noSeek() { if (onNoSeekOutput) onNoSeekOutput(); }
    void touch() { repaint(); }

    void rawSeek (double t)
    {
        t = juce::jmax (0.0, t);
        stopHold = false; pendingT = t; pendingValid = true; if (! ownTrack->isPlaying()) shownT = t; pendingSnap = ownTrack->playTime.load(); pendingMs = juce::Time::getMillisecondCounter();
        if (! HostSeek::get().locate (t)) noSeek();
    }

    // MMC Locate host'ta asenkron uygulanır: hemen Play yollarsak host eski konumdan başlar. Host durmuşken konum bildiriyorsa
    // (stopMs taze) Play, host hedefe varınca (en çok 200 ms) gider; bildirmiyorsa eskisi gibi hemen. Hepsi message thread'de, bekleme timer ile (bloklamaz).
    // shortcut: host Locate'i hiç uygulamazsa 200 ms sonra yine de Play gider (yeniden Locate denenmez), gerekirse timeout'ta bir kez daha locate (pendingT) at.
    bool atPending() const { return std::abs (ownTrack->playTime.load() - pendingT) < 0.05; }
    void startPlay()
    {
        if (playArmed) return;   // çift tetik
        const auto now = juce::Time::getMillisecondCounter();
        if (! pendingValid || atPending() || now - ownTrack->stopMs.load() >= 300) { HostSeek::get().play(); return; }
        playArmed = true; playDeadline = now + 200;
    }

    std::vector<std::shared_ptr<TrackState>> visibleTracks()
    {
        auto all = Registry::get().list();
        if (all.empty()) all.push_back (ownTrack);
        return all;
    }

    int laneHeight (int n) const { return juce::jlimit (64, 320, (getHeight() - rulerH) / juce::jmax (1, n)); }

    // Track yükseklikleri (başlığın alt kenarından sürüklenerek elle ayarlanır, yoksa otomatik) ve dikey kaydırma
    using TrackList = std::vector<std::shared_ptr<TrackState>>;
    static constexpr int kMinLane = 56, kMaxLane = 400, kSbW = 12;
    std::map<const TrackState*, int> laneHs;
    int scrollY = 0, panScroll0 = 0, sbY0 = 0, sbS0 = 0, rsY0 = 0, rsH0 = 0;
    bool sbDrag = false;
    std::shared_ptr<TrackState> rsTrack;

    int laneHOf (const std::shared_ptr<TrackState>& t, size_t n) const { const auto it = laneHs.find (t.get()); return it != laneHs.end() ? it->second : laneHeight ((int) n); }
    int maxScroll (const TrackList& tr) const { int s = 0; for (auto& t : tr) s += laneHOf (t, tr.size()); return juce::jmax (0, s - (getHeight() - rulerH)); }
    void clampScroll (const TrackList& tr) { scrollY = juce::jlimit (0, maxScroll (tr), scrollY); }
    int laneTop (const TrackList& tr, size_t i) const { int y = rulerH - scrollY; for (size_t k = 0; k < i && k < tr.size(); ++k) y += laneHOf (tr[k], tr.size()); return y; }
    int laneIndexAt (const TrackList& tr, int y) const
    {
        if (y < rulerH) return -1;
        int top = rulerH - scrollY;
        for (size_t i = 0; i < tr.size(); ++i) { const int h = laneHOf (tr[i], tr.size()); if (y < top + h) return y >= top ? (int) i : -1; top += h; }
        return -1;
    }
    int edgeAt (const TrackList& tr, int y) const   // başlıkların alt kenarı (±3 px): yükseklik tutamacı
    {
        int top = rulerH - scrollY;
        for (size_t i = 0; i < tr.size(); ++i) { top += laneHOf (tr[i], tr.size()); if (std::abs (y - top) <= 3 && top > rulerH) return (int) i; }
        return -1;
    }
    double timeToX (double t) const { return headerW + (t - viewStart) * pps; }
    double xToTime (double x) const { return viewStart + (x - headerW) / pps; }

    //==============================================================
    // Kaynak taraması

    static std::vector<Range> mergeRanges (std::vector<Range> v)
    {
        std::sort (v.begin(), v.end(), [] (const Range& x, const Range& y) { return x.a < y.a; });
        std::vector<Range> m;
        for (auto& r : v)
        {
            if (! m.empty() && r.a - m.back().b < 2.0) m.back().b = juce::jmax (m.back().b, r.b);
            else m.push_back (r);
        }
        return m;
    }

    // Tüm track'lerde daha önce duyulmuş waveform'un ilk..son aralığı (+ sondan pay: kısalan parçanın artığı da silinsin)
    std::vector<Range> knownRanges()
    {
        int lo = TrackState::kBuckets, hi = -1;
        for (auto& t : visibleTracks())
        {
            int b = 0, c = TrackState::kBuckets - 1;
            while (b <= c && t->peaks[(size_t) b].load (std::memory_order_relaxed) < 0.f) ++b;
            while (c >= b && t->peaks[(size_t) c].load (std::memory_order_relaxed) < 0.f) --c;
            if (b <= c) { lo = juce::jmin (lo, b); hi = juce::jmax (hi, c); }
        }
        if (hi < 0) return {};
        return { { juce::jmax (0.0, (double) lo / TrackState::kPerSec - 0.25), (double) hi / TrackState::kPerSec + 1.0 } };
    }

    void runJob (std::vector<Range> q)
    {
        if (q.empty() || jobOn) return;
        if (! HostSeek::get().isOpen()) { noSeek(); return; }
        aud = false;
        job = {};
        job.q = std::move (q);
        job.back = ownTrack->isPlaying() ? shownTime() : (pendingValid ? pendingT : ownTrack->playTime.load());
        jobOn = true;
        beginRange();
    }

    void beginRange()
    {
        const auto& r = job.q[job.i];
        const auto now = juce::Time::getMillisecondCounter();
        job.ran = false; job.startMs = now;
        job.deadline = now + (juce::uint32) ((r.b - r.a + 5.0) * 1000.0);
        gSilentUntil = now + 2000;
        rawSeek (r.a);
        startPlay();
    }

    void stepJob (juce::uint32 now)
    {
        gSilentUntil = now + 1500;
        const auto& r = job.q[job.i];
        const double pt = ownTrack->playTime.load();
        const bool pl = ownTrack->isPlaying();
        if (pl && pt >= r.a - 0.1 && pt < r.b) job.ran = true;
        const bool done = job.ran && pt >= r.b, userStop = job.ran && ! pl && now - job.startMs > 800;
        if (! done && ! userStop && now <= job.deadline) return;

        HostSeek::get().stop();
        if (userStop) { jobOn = false; gSilentUntil = 0; return; }   // kullanıcı durdurdu: konumuna dokunma
        if (++job.i < job.q.size()) { beginRange(); return; }
        jobOn = false;
        gSilentUntil = 0;
        rawSeek (job.back);
        for (auto& t : Registry::get().list()) { ++t->rescanTick; if (auto* w = t->wake.load()) w->notify(); }   // taze kaynaktan hazırlıklar hemen üretilsin
        if (auto* w = ownTrack->wake.load()) w->notify();
    }

    // Seçili efektin dinleme / döngü aralığı
    bool auditionRange (Range& r)
    {
        std::shared_ptr<TrackState> t; Effect e;
        if (! getSelected (t, e)) return false;
        r.a = juce::jmax (0.0, e.start - leadSeconds (e, effBpm (t->hostBpm)) - 0.6);
        r.b = e.start + (e.type == ReverseReverb || e.type == Harmony || e.type == Thick ? e.length : juce::jmin (e.length, 1.0)) + 0.8 + (e.type == Delay ? juce::jmin (4.0, delayReps (e, effBpm (t->hostBpm)) * stutterSlice (e.div, effBpm (t->hostBpm))) : 0.0);
        return true;
    }

    void stepLoop (juce::uint32 now)
    {
        double wa = 0.0, wb = 0.0;
        if (autoWin && now >= autoCool && ownTrack->isPlaying() && autoWin (wa, wb) && wb > wa)
        {
            const double pt = ownTrack->playTime.load();
            if (pt >= wb - 0.04 && pt <= wb + 1.0) { autoCool = now + 200; rawSeek (wa); return; }
        }
        if (! loopOn && ! aud) return;
        if (! ownTrack->isPlaying()) { if (aud && now - audStart > 1500) aud = false; return; }
        Range r;
        if (now < cool) return;
        if (loopOn && hasRange) r = selRange;   // seçili alan varsa loop o alanı döndürür
        else if (! auditionRange (r)) return;
        const double pt = ownTrack->playTime.load();
        if (pt < r.b - 0.04 || pt > r.b + 1.0) return;
        cool = now + 500;
        if (loopOn) rawSeek (r.a);
        else { HostSeek::get().stop(); aud = false; }
    }

    // İmleç saati: host'un işlediği konum (blok başı) gerçek zamanda ileri sarılır, jitter alt zarfla bastırılır,
    // sonra ses cihazı gecikmesi (Senkron ayarı) kadar geri çekilir. Böylece çizgi duyulan sesle aynı yerde olur.
    void updateClock()
    {
        const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
        if (ownTrack->isPlaying())
        {
            stopHold = false;
            const double pt = ownTrack->playTime.load(), o = pt - ownTrack->playWall.load();
            const bool fresh = ! clkValid;
            const bool hostBack = ! fresh && pt < clkPt - 1e-3;                                  // host geri atladı: gerçek seek / loop
            const bool gap = ! fresh && std::abs ((pt - clkPt) - (now - clkWall)) > 0.35;       // ileri sıçrama / duraksama
            if (fresh || hostBack || gap) clkOff = o;                                            // yeniden kilitle
            else clkOff = juce::jmin (o, clkOff + 0.03 * (now - clkWall));                      // host önden işlediğinde ileri sıçramayı yutar
            clkValid = true; clkPt = pt; clkWall = now;
            const double raw = juce::jmax (0.0, now + clkOff - 2.0 * ownTrack->blockSec.load() - Settings::get().syncMs.load() * 0.001);   // host bloğu önden işler: duyulana kadar ~2 blok (çıkış tamponu) geçer
            const double prev = clock;
            // Stop→Play: host konumu çizilen konumun yakınındaysa devam sayılır, çizgi ham saat yetişene kadar durur (geri sıçramaz).
            // Gerçek seek / loop (host geri atladı) ya da uzak başlangıç: çizgi anında ham saate gider. Çalarken başka hiçbir şey geri götürmez.
            if (fresh) clock = std::abs (pt - shownT) < 0.35 ? juce::jmax (raw, shownT) : raw;
            else if (hostBack) clock = raw;
            else clock = juce::jmax (clock, raw);
            if (fresh) clkLog ("START pt=" + juce::String (pt, 4) + " drawn=" + juce::String (shownT, 4) + " raw=" + juce::String (raw, 4)
                               + " oldJump=" + juce::String (raw - shownT, 4) + " sinceIdleTick=" + juce::String ((now - tickWall) * 1000.0, 1) + "ms"
                               + " blockSec=" + juce::String (ownTrack->blockSec.load(), 4) + " syncMs=" + juce::String (Settings::get().syncMs.load()));
            else if (hostBack || gap) clkLog (juce::String (hostBack ? "SEEK-BACK" : "GAP") + " pt=" + juce::String (pt, 4) + " prev=" + juce::String (prev, 4) + " raw=" + juce::String (raw, 4));
            else if (raw < prev - 1e-4) clkLog ("HELD raw=" + juce::String (raw, 4) + " clock=" + juce::String (prev, 4));   // ham saat geri düştü, çizgi tutuldu
            shownT = clock;
        }
        else
        {
            // Durma: host durma konumunu ham blok konumundan (ses cihazı gecikmesi kadar ileride/farklı) bildirir.
            // Çizgi duyulan son yerde kalır; host konumu durma raporundan SONRA değişirse (DAW'da elle taşındı) gösterim host'a geçer.
            if (clkValid) { stopHold = ! pendingValid && ! phDrag; holdT = shownT; holdRefSet = false; }
            clkValid = false;
            if (stopHold)
            {
                const double pt = ownTrack->playTime.load();
                if (pendingValid) stopHold = false;
                else if (! holdRefSet) { if ((juce::int32) (ownTrack->stopMs.load() - ownTrack->blockMs.load()) >= 0) { holdRef = pt; holdRefSet = true; } }
                else if (pt != holdRef) stopHold = false;
            }
            shownT = stopHold ? holdT : (pendingValid ? pendingT : ownTrack->playTime.load());
        }
        tickWall = now;
    }

    void timerCallback() override
    {
        const auto now = juce::Time::getMillisecondCounter();
        updateClock();
        if (jobOn) stepJob (now);
        else stepLoop (now);
        // Host Locate'i uyguladı (hedefe vardı) ya da bizden bağımsız başka yere gitti (DAW'da elle taşındı): artık host konumu gösterilir.
        // Bu yön SADECE gösterimi günceller, MIDI göndermez: DAW -> plugin -> DAW döngüsü oluşamaz.
        if (pendingValid && ! scrubbing && ! phDrag)
        {
            const double pt = ownTrack->playTime.load();
            if (atPending() || (pt != pendingSnap && now - pendingMs > 300)) pendingValid = false;
        }
        if (playArmed && (! pendingValid || atPending() || (juce::int32) (now - playDeadline) >= 0)) { playArmed = false; HostSeek::get().play(); }
        if (spaceDown && ! juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::spaceKey)) spaceDown = false;

        const double hp = ownTrack->playTime.load();
        const bool hostMoved = ! pendingValid && ! scrubbing && hp != lastHostT;   // durmuşken DAW'da konum değişti
        lastHostT = hp;
        const bool moving = ownTrack->isPlaying();
        if ((moving || hostMoved) && ! panning && dragMode == 0)
        {
            const double ph = shownTime(), vis = (getWidth() - headerW) / pps;
            if (ph > viewStart + vis * 0.95 || ph < viewStart) viewStart = juce::jmax (0.0, ph - vis * 0.1);
        }
        updateRepaint (now);
    }

    // Yeniden çizim kararı: içerik (görünüm, efektler, waveform, seçim...) değiştiyse tam, yalnızca imleç hareket ettiyse dar şerit.
    // Boşta (oynatma yokken, değişiklik yokken) hiç repaint yok.
    void updateRepaint (juce::uint32 now)
    {
        auto tracks = visibleTracks();
        clampScroll (tracks);
        const double off = headerW - viewStart * pps;
        const int ti0 = juce::jmax (0, (int) std::floor ((headerW - off) / kTilePx)), ti1 = juce::jmin (maxTile(), (int) std::floor ((getWidth() - off) / kTilePx));

        // waveform belirme animasyonu (kare hızından bağımsız: ≈ 0.08 / 33 ms)
        animating = false;
        const float step = 0.08f * juce::jlimit (0.5f, 3.f, (float) (now - lastRevealMs) / 33.3f);
        lastRevealMs = now;
        for (auto& t : tracks) advanceReveal (*t, step);

        juce::uint64 h = 1469598103934665603ull;
        mix (h, (juce::uint64) getWidth()); mix (h, (juce::uint64) getHeight());
        mix (h, dbits (viewStart)); mix (h, dbits (pps));
        mix (h, (juce::uint64) scrollY);
        for (auto& t : tracks) mix (h, (juce::uint64) laneHOf (t, tracks.size()));
        mix (h, (juce::uint64) Settings::get().colourMode.load());
        mix (h, (juce::uint64) dragMode); mix (h, (juce::uint64) (dragTrack != nullptr ? (std::uintptr_t) dragTrack.get() : 0));
        for (int id : selIds) mix (h, (juce::uint64) id);
        mix (h, (juce::uint64) selId);
        if ((++sigTick & 1) == 0)   // waveform parmak izi 30 Hz yeter (kaynak pahalı olan kısım)
        {
            peakSig = 1469598103934665603ull;
            float pk[kTileBars + 4];
            for (auto& t : tracks)
                for (int ti = ti0; ti <= ti1; ++ti)
                    mix (peakSig, tilePeaks (*t, revealOf (*t), 4.0 / pps, ti, laneHOf (t, tracks.size()), pk));
        }
        mix (h, peakSig);
        for (auto& t : tracks)
        {
            auto fx = t->getEffects();
            layoutFor (t.get(), fx);   // önbellek son listeyi tutar: adres yeniden kullanımı olmaz
            mix (h, (juce::uint64) (std::uintptr_t) fx.get());
            mix (h, (juce::uint64) t->hostColour.load());
            if (auto par = t->parent.lock()) mix (h, (juce::uint64) par->hostColour.load());
            mix (h, (juce::uint64) t->displayName().hashCode64());
            for (const auto& e : *fx) if (isPrepType (e.type)) mix (h, t->isReady (e.id) ? 1u : 2u);
        }

        const bool full = h != lastSig;
        lastSig = h;
        {   // çalarken imlecin altında (±30 ms) ses olan track'in başlık noktası yanar; yalnızca değişen noktanın küçük alanı yenilenir
            const bool play = ownTrack->isPlaying();
            const int c = (int) (shownTime() * TrackState::kPerSec);
            for (size_t i = 0; i < tracks.size(); ++i)
            {
                float m = 0.f;
                if (play) for (int k = juce::jmax (0, c - 6); k <= c + 6 && k < TrackState::kBuckets; ++k) m = juce::jmax (m, tracks[i]->peaks[(size_t) k].load());
                const bool on = m > 0.02f;
                auto& cur = sounding[tracks[i].get()];
                if (cur != on) { cur = on; if (! full) repaint (0, laneTop (tracks, i) + 6, headerW, 24); }
            }
        }
        const float px = (float) timeToX (shownTime());
        const float shown = (px >= (float) headerW && px <= (float) getWidth()) ? px : -1e9f;
        const bool calib = ownTrack->calib;
        if (full) { repaint(); lastPx = shown; lastCalib = calib; }
        else if (shown != lastPx || calib || calib != lastCalib)   // yalnızca imleç: eski + yeni konum etrafında dar şerit
        {
            const int hgt = getHeight();
            if (lastPx > -1e8f) repaint ((int) lastPx - 16, 0, 32, hgt);
            if (shown > -1e8f) repaint ((int) shown - 16, 0, 32, hgt);
            lastPx = shown; lastCalib = calib;
        }

        if (++evictTick % 30 == 0)
        {
            evictCaches (tracks, ti0, ti1);
            for (auto it = laneHs.begin(); it != laneHs.end();)   // kaybolan track'lerin yükseklik kaydı silinir
                it = std::any_of (tracks.begin(), tracks.end(), [&] (const auto& t) { return t.get() == it->first; }) ? std::next (it) : laneHs.erase (it);
        }
    }

    //==============================================================
    // Çizim

    void toggleSel (const std::shared_ptr<TrackState>& t, int id)
    {
        const auto it = std::find (selIds.begin(), selIds.end(), id);
        if (it != selIds.end()) selIds.erase (it);
        else { selIds.push_back (id); selTrack = t; selId = id; }
        if (selId >= 0 && ! isSel (selId))   // ana seçim çıkarıldı: kalanlardan biri ana olur
        {
            const auto items = selectedItems();
            if (! items.empty()) { selTrack = items.back().first; selId = items.back().second; } else { selTrack.reset(); selId = -1; }
        }
        if (onSelectionChanged) onSelectionChanged();
        repaint();
    }

    std::vector<int> effectsInRect (juce::Rectangle<float> r)
    {
        std::vector<int> out;
        auto tracks = visibleTracks();
        for (size_t li = 0; li < tracks.size(); ++li)
        {
            const int lh = laneHOf (tracks[li], tracks.size()), ly = laneTop (tracks, li);
            auto fx = tracks[li]->getEffects();
            const auto& lay = layoutFor (tracks[li].get(), fx);
            const auto& rowOf = lay.rowOf; const auto& rowsOf = lay.rowsOf;
            for (size_t i = 0; i < fx->size(); ++i)
                if ((*fx)[i].xg == 0 && bubbleRect ((*fx)[i], ly, lh, rowOf[i], rowsOf[i]).intersects (r)) out.push_back ((*fx)[i].id);
        }
        for (const auto& G : crossGroups (tracks))
            if (groupRect (tracks, G).intersects (r)) for (auto& m : G.m) out.push_back (m.second);
        return out;
    }

    void startAudition()
    {
        Range r;
        if (! auditionRange (r)) return;
        rawSeek (r.a);
        startPlay();
        aud = true; audStart = juce::Time::getMillisecondCounter(); cool = audStart + 600;
    }

    // üst üste binen efektler ayrı satırlara dizilir
    // rowsOf: efektin bulunduğu çakışma kümesinin satır sayısı (tek başına duran efekt = 1, tam yükseklik)
    static void layoutRows (const std::vector<Effect>& v, std::vector<int>& rowOf, std::vector<int>& rowsOf)
    {
        rowOf.assign (v.size(), 0);
        rowsOf.assign (v.size(), 1);
        std::vector<size_t> idx;
        for (size_t i = 0; i < v.size(); ++i) if (v[i].xg == 0) idx.push_back (i);   // cross track kopyaları satır düzenine girmez: ayrı, saydam kutu olarak çizilir
        std::stable_sort (idx.begin(), idx.end(), [&] (size_t a, size_t b) { return v[a].start < v[b].start; });

        std::vector<double> rowEnd;
        std::vector<size_t> cluster;
        double clusterEnd = 0.0;
        auto flush = [&]
        {
            for (auto k : cluster) rowsOf[k] = (int) rowEnd.size();
            cluster.clear(); rowEnd.clear();
        };
        for (auto i : idx)
        {
            if (! cluster.empty() && v[i].start >= clusterEnd) flush();   // önceki kümeyle çakışmıyor: yeni küme
            size_t r = 0;
            while (r < rowEnd.size() && rowEnd[r] > v[i].start) ++r;
            if (r == rowEnd.size()) rowEnd.push_back (0.0);
            const double end = v[i].start + v[i].length;
            rowEnd[r] = end;
            rowOf[i] = (int) r;
            clusterEnd = cluster.empty() ? end : juce::jmax (clusterEnd, end);
            cluster.push_back (i);
        }
        flush();
    }

    juce::Rectangle<float> bubbleRect (const Effect& e, int laneY, int lh, int row, int rows) const
    {
        const float rh = (float) (lh - 14) / (float) juce::jmax (1, rows);
        const float x1 = (float) timeToX (e.start), x2 = (float) timeToX (e.start + e.length);
        return { x1, (float) laneY + 7.f + rh * (float) row, juce::jmax (4.f, x2 - x1), rh - 3.f };
    }

    juce::Rectangle<float> groupRect (const TrackList& tr, const XGroup& G) const
    {
        const float x1 = (float) timeToX (G.start), x2 = (float) timeToX (G.start + G.length);
        const float y1 = (float) laneTop (tr, (size_t) G.top) + 3.f;
        const float y2 = (float) (laneTop (tr, (size_t) G.bottom) + laneHOf (tr[(size_t) G.bottom], tr.size())) - 3.f;
        return { x1, y1, juce::jmax (4.f, x2 - x1), juce::jmax (8.f, y2 - y1) };
    }

    // Cross track kutusu: edgesOnly = sadece kenar tutamakları (sol / sağ / üst / alt), değilse gövde de
    bool hitGroup (juce::Point<int> p, const TrackList& tr, Hit& h, bool edgesOnly)
    {
        const auto pf = p.toFloat();
        const auto gs = crossGroups (tr);
        for (int gi = (int) gs.size() - 1; gi >= 0; --gi)
        {
            const auto& G = gs[(size_t) gi];
            const auto b = groupRect (tr, G);
            if (! b.contains (pf)) continue;
            int part = 1;
            if (p.x <= b.getX() + 7) part = 2;
            else if (p.x >= b.getRight() - 7) part = 3;
            else if (b.getWidth() >= 24.f && p.y <= b.getY() + 6) part = 7;
            else if (b.getWidth() >= 24.f && p.y >= b.getBottom() - 6) part = 8;
            if (edgesOnly && part == 1) continue;
            const int lane = laneIndexAt (tr, p.y);
            auto best = G.m.front();
            for (auto& m : G.m) if (std::abs (m.first - lane) < std::abs (best.first - lane)) best = m;   // imlecin altındaki track'in kopyası
            h.track = tr[(size_t) best.first]; h.id = best.second; h.part = part; h.xg = G.xg;
            return true;
        }
        return false;
    }

    Hit hitTest (juce::Point<int> p)
    {
        auto tr = visibleTracks();
        const bool inArea = p.x >= headerW && p.y >= rulerH;
        Hit g;
        if (inArea && hitGroup (p, tr, g, true)) return g;   // cross track kenar tutamakları normal efektlerden önce
        auto h = hitLane (p);
        if (h.id >= 0 || ! inArea) return h;
        Hit gb;
        if (hitGroup (p, tr, gb, false)) return gb;          // gövde: altındaki normal efekt yoksa
        return h;
    }

    Hit hitLane (juce::Point<int> p)
    {
        Hit h;
        auto tracks = visibleTracks();
        if (p.x < headerW || p.y < rulerH) return h;
        const int lane = laneIndexAt (tracks, p.y);
        if (lane < 0) return h;
        const int lh = laneHOf (tracks[(size_t) lane], tracks.size()), ly = laneTop (tracks, (size_t) lane);

        h.track = tracks[(size_t) lane];
        auto fx = h.track->getEffects();
        const auto& lay = layoutFor (h.track.get(), fx);
        const auto& rowOf = lay.rowOf; const auto& rowsOf = lay.rowsOf;
        const auto pf = p.toFloat();
        for (int i = (int) fx->size() - 1; i >= 0; --i)
        {
            const auto& e = (*fx)[(size_t) i];
            if (e.xg != 0) continue;
            const auto r = bubbleRect (e, ly, lh, rowOf[(size_t) i], rowsOf[(size_t) i]);
            const bool canFade = r.getWidth() >= 30.f && r.getHeight() >= 18.f;
            if (canFade && pf.getDistanceFrom ({ r.getX() + (float) (e.fadeIn * pps), r.getY() }) <= 9.f) { h.id = e.id; h.part = 5; break; }
            if (canFade && pf.getDistanceFrom ({ r.getRight() - (float) (e.fadeOut * pps), r.getY() }) <= 9.f) { h.id = e.id; h.part = 6; break; }
            if (r.contains (pf))
            {
                h.id = e.id; h.part = 1;
                if (p.x <= r.getX() + 7) h.part = 2;
                else if (p.x >= r.getRight() - 7) h.part = 3;
                else if (r.getWidth() >= 24.f && pf.y <= r.getY() + 5.f) h.part = 7;    // üst kenar: yukarıdaki track'lere uzat (cross track)
                else if (r.getWidth() >= 24.f && pf.y >= r.getBottom() - 6.f) h.part = 8;   // alt kenar: aşağıdaki track'lere uzat
                break;
            }
        }
        return h;
    }

    // Başlıktaki efekt ikonları: isim satırının altında, sığmazsa küçülerek dizilir
    static std::vector<juce::Rectangle<int>> iconRects (juce::Rectangle<int> head, int n)
    {
        std::vector<juce::Rectangle<int>> v;
        const auto a = head.withTrimmedTop (36).reduced (10, 2).withTrimmedBottom (4);
        for (int s = 22; s >= 12; --s)
        {
            const int cols = a.getWidth() / (s + 4), rows = a.getHeight() / (s + 4);
            if (cols * rows < n && s > 12) continue;
            for (int i = 0; i < n && i < cols * rows; ++i) v.push_back ({ a.getX() + (i % cols) * (s + 4), a.getY() + (i / cols) * (s + 4), s, s });
            break;
        }
        return v;
    }

    Hit headerHit (juce::Point<int> p)   // id >= 0: efekt ikonu
    {
        Hit h;
        auto tracks = visibleTracks();
        const int lane = laneIndexAt (tracks, p.y);
        if (p.x >= headerW || p.y < rulerH || lane < 0) return h;
        h.track = tracks[(size_t) lane];
        auto fx = h.track->getEffects();
        const auto ir = iconRects ({ 0, laneTop (tracks, (size_t) lane), headerW, laneHOf (h.track, tracks.size()) }, (int) fx->size());
        for (size_t i = 0; i < ir.size(); ++i)
            if (ir[i].contains (p)) { h.id = (*fx)[i].id; break; }
        return h;
    }

    int laneAt (int y)
    {
        return laneIndexAt (visibleTracks(), y);
    }

    // Ekleme penceresi: efektler sabit sırayla, kendi renkleri siyaha doğru koyulaşır; altta KAYDEDİLENLER
    static void addFxItems (std::vector<Pop::Item>& it)
    {
        for (int i : { ReverseReverb, Stutter, Delay, TapeStop, Fan, Wider, Phone, Harmony, Thick, Burn })
        {
            const juce::Colour c (fxInfo (i).colour);
            it.push_back ({ TR (fxInfo (i).name), Icon::fx (i), c.interpolatedWith (juce::Colours::black, 0.2f), c.interpolatedWith (juce::Colours::black, 0.7f), 10 + i });
        }
        it.push_back ({ TR ("KAYDEDİLENLER ") + juce::String ((int) Presets::get().list.size()), {}, juce::Colour (0xff6b4423), juce::Colour (0xff3d2412), 200, true });
    }

    // EKLE: efekt listesi açılır, seçilen efekt (Fan hariç) ana efektin altına katman olarak eklenir. Fan, ana efektin kendi FAN alanlarını açar (arkasından seri uygulanır).
    void showAddMenu (std::vector<std::pair<std::shared_ptr<TrackState>, int>> group, juce::Point<int> p)
    {
        std::vector<Pop::Item> it;
        addFxItems (it);
        pop.onPick = [this, group, p] (int r)
        {
            if (r == 200)
            {
                showPresetMenu ([this, group] (const Effect& fx)
                {
                    for (auto& gi : group)
                        modify (gi.first, gi.second, [fx] (Effect& f)
                        {
                            if (fx.type == Fan) { f.fan = true; return; }
                            auto s = fx; s.start = f.start; s.length = f.length; renewIds (s);
                            auto subs = std::move (s.subs); s.subs.clear();
                            f.subs.push_back (std::move (s));
                            for (auto& x : subs) { x.start = f.start; x.length = f.length; f.subs.push_back (std::move (x)); }
                        });
                    if (onSelectionChanged) onSelectionChanged();
                }, p);
                return;
            }
            FxHistory::Group grp;
            for (auto& gi : group)
                modify (gi.first, gi.second, [type = r - 10] (Effect& f)
                {
                    if (type == Fan) { if (f.type != Fan) f.fan = true; }
                    else { auto s = makeEffect (type, f.start); s.length = f.length; f.subs.push_back (std::move (s)); }
                });
            if (onSelectionChanged) onSelectionChanged();   // kontrol kartları yenilensin (yeni kart öne gelir)
        };
        pop.open (std::move (it), false, p.toFloat());
    }

    // Presetin adı sorulur, efekt kaydedilir
    void askPresetName (const std::shared_ptr<TrackState>& t, int id)
    {
        Effect src; bool found = false;
        for (auto& f : *t->getEffects()) if (f.id == id) { src = f; found = true; }
        if (! found) return;
        nameBox.open (TR ("PRESET KAYDET"), TR (fxInfo (src.type).name), [src] (const juce::String& n) { Presets::get().add (n, src); });
    }

    // Kaydedilenler: presetler efekt olarak açılır, seçileni apply uygular
    void showPresetMenu (std::function<void (const Effect&)> apply, juce::Point<int> p)
    {
        auto& L = Presets::get().list;
        if (L.empty()) return;
        std::vector<Pop::Item> it;
        for (size_t i = 0; i < L.size(); ++i)
            it.push_back ({ L[i].name, Icon::fx (L[i].fx.type), juce::Colour (0xff8e8e93), juce::Colour (0xff58585d), 10 + (int) i });
        pop.onPick = [apply] (int r) { auto& l = Presets::get().list; if (r >= 10 && r - 10 < (int) l.size()) apply (l[(size_t) (r - 10)].fx); };
        pop.open (std::move (it), false, p.toFloat());
        pop.onPickRight = [this, apply, p] (int r) { editPreset (r - 10, apply, p); };   // sağ tık: yeniden adlandır / sil
    }

    void editPreset (int i, std::function<void (const Effect&)> apply, juce::Point<int> p)
    {
        if (i < 0 || i >= (int) Presets::get().list.size()) return;
        juce::PopupMenu m;
        m.addItem (1, TR ("Yeniden adlandır"));
        m.addItem (2, TR ("Sil"));
        juce::Component::SafePointer<TimelineComponent> sp (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (juce::Rectangle<int> (1, 1).withPosition (juce::Desktop::getMousePosition())),
                         [sp, i, apply, p] (int r)
        {
            if (sp == nullptr || r == 0) return;
            if (r == 2) { Presets::get().remove (i); sp->showPresetMenu (apply, p); return; }
            sp->nameBox.open (TR ("YENİDEN ADLANDIR"), Presets::get().list[(size_t) i].name, [sp, i, apply, p] (const juce::String& n)
            {
                Presets::get().rename (i, n);
                if (sp != nullptr) sp->showPresetMenu (apply, p);
            });
        });
    }

    static void renewIds (Effect& e) { e.id = nextEffectId(); e.xg = 0; for (auto& s : e.subs) s.id = nextEffectId(); }

    void showPop (const Hit& h, juce::Point<int> p, double t)
    {
        std::vector<Pop::Item> it;
        auto track = h.track; const int id = h.id;
        const juce::Colour g1 (0xff8e8e93), g2 (0xff58585d);
        if (id >= 0)
        {
            const auto group = selectedItems();   // sağ tık seçili grubun üstündeyse hepsine, değilse sadece buna uygulanır
            bool allMuted = true;
            for (auto& gi : group)
                for (auto& f : *gi.first->getEffects())
                    if (f.id == gi.second && ! f.muted) allMuted = false;
            it.push_back ({ TR ("EKLE"), Icon::plus(), juce::Colour (0xffe0761a), juce::Colour (0xff6e3104), 5 });
            it.push_back ({ TR ("KAYDET"), Icon::save(), juce::Colour (0xffd9a80f), juce::Colour (0xff644c00), 6 });
            it.push_back ({ TR (allMuted ? "SESİ AÇ" : "SUSTUR"), Icon::speaker(), g1, g2, 1 });
            it.push_back ({ TR ("SİL"), Icon::trash(), juce::Colour (0xff9e1f36), juce::Colour (0xff42070f), 2 });
            pop.onPick = [this, group, allMuted, p, track, id] (int r)
            {
                if (r == 5) { showAddMenu (group, p); return; }
                if (r == 6) { askPresetName (track, id); return; }
                FxHistory::Group grp;
                if (r == 1) { for (auto& gi : group) modify (gi.first, gi.second, [allMuted] (Effect& f) { f.muted = ! allMuted; }); }
                else deleteSelected();
            };
            pop.open (std::move (it), false, p.toFloat());
            return;
        }
        addFxItems (it);
        if (anyEffects()) it.push_back ({ TR (allMuted() ? "BÜTÜN EFEKTLERİ AÇ" : "BÜTÜN EFEKTLERİ SUSTUR"), {}, g1, g2, 100, true });
        pop.onPick = [this, track, t, p] (int r)
        {
            FxHistory::Group grp;
            if (r == 200)
            {
                showPresetMenu ([this, track, t] (const Effect& fx)
                {
                    auto v = *track->getEffects();
                    auto e = fx; renewIds (e); e.start = juce::jmax (0.0, t);
                    const int nid = e.id;
                    v.push_back (std::move (e));
                    track->setEffects (std::move (v));
                    select (track, nid);
                    touch();
                }, p);
                return;
            }
            if (r == 100) muteAll(); else addEffect (track, r - 10, t);
        };
        pop.open (std::move (it), false, p.toFloat());
    }

    double rulerStep() const
    {
        static const double steps[] = { 0.05, 0.1, 0.25, 0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600 };
        for (double s : steps) if (s * pps >= 80.0) return s;
        return 600.0;
    }

    void drawRuler (juce::Graphics& g)
    {
        g.setGradientFill (juce::ColourGradient (Pal::panel.brighter (0.08f), 0.f, -(float) kBarH, Pal::panel, 0.f, (float) rulerH, false));   // üst barla aynı gradient (editör paint)
        g.fillRect (0, 0, getWidth(), rulerH);

        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (headerW, 0, getWidth() - headerW, rulerH);

        // imleç şeridi gibi dar çizimlerde yalnızca görünen aralığın tikleri / yazıları çizilir
        const auto clip = g.getClipBounds();
        const double step = rulerStep();
        g.setFont (rulerFont());
        const float base = (float) rulerH - 1.f;
        for (double t = std::floor (xToTime ((double) clip.getX() - 80.0) / step) * step; timeToX (t) < clip.getRight() + 1; t += step)
        {
            const int x = (int) timeToX (t);
            if (x > clip.getRight() + 80) break;
            g.setColour (juce::Colours::white.withAlpha (0.30f));
            g.fillRect ((float) x, base - 9.f, 1.f, 9.f);
            for (int k = 1; k < 4; ++k)
            {
                g.setColour (juce::Colours::white.withAlpha (k == 2 ? 0.16f : 0.09f));
                g.fillRect ((float) (int) timeToX (t + step * k / 4.0), base - (k == 2 ? 6.f : 4.f), 1.f, k == 2 ? 6.f : 4.f);
            }
            if (x >= headerW) { g.setColour (Pal::dim); g.drawText (formatTime (t, step), x + 6, 4, 70, 14, juce::Justification::left, false); }
        }
    }

public:
    static juce::String formatTime (double t, double step = 1.0)
    {
        t = juce::jmax (0.0, t);
        const int dec = step >= 1.0 ? 0 : step >= 0.1 ? 1 : 2;
        const int m = (int) (t / 60.0);
        const double s = t - m * 60.0;
        return juce::String (m) + ":" + juce::String::formatted (dec == 0 ? "%02.0f" : dec == 1 ? "%04.1f" : "%05.2f", s);
    }

private:
    // Cam efekt gövdesi: altındaki waveform hafif bulanık görünür (buzlu cam), üstte renk tonu + parlama.
    // swell (gx < b.x): solda şeffaftan başlayıp gövdeye aynı camla akar, ayrı kutu / kesişim yok.
    // Bulanık waveform tile'lardan gelir (blur tile başına bir kez); bileşik görüntü içerik değişmedikçe önbellekten basılır.
    void drawGlass (juce::Graphics& g, const TrackState& tr, juce::Rectangle<int> lane, juce::Rectangle<float> b, float gx, float rad,
                    juce::Colour c1, juce::Colour c2, float al, int fxId)
    {
        const bool swell = gx < b.getX() - 1.f;
        const juce::Rectangle<float> area (gx, b.getY(), b.getRight() - gx, b.getHeight());
        // Bileşik her zaman efektin görünen tamamı için üretilip önbelleğe alınır: imleç şeridi gibi dar çizimler artık her karede yeniden üretmez, yalnızca önbellekten basar
        const auto vis = area.getSmallestIntegerContainer().getIntersection (lane).getIntersection (getLocalBounds());
        if (vis.isEmpty() || ! vis.intersects (g.getClipBounds())) return;

        const double off = headerW - viewStart * pps;
        const int ti0 = juce::jmax (0, (int) std::floor ((vis.getX() - off) / kTilePx)), ti1 = juce::jmin (maxTile(), (int) std::floor ((vis.getRight() - 1 - off) / kTilePx));

        juce::uint64 key = 1469598103934665603ull;
        for (float f : { b.getX(), b.getY(), b.getWidth(), b.getHeight(), gx, rad }) mix (key, fbits (f));
        for (int v : { vis.getX(), vis.getY(), vis.getWidth(), vis.getHeight(), (int) c1.getARGB(), (int) c2.getARGB(), swell ? 1 : 0, (int) std::lround (off) })
            mix (key, (juce::uint64) (juce::uint32) v);
        for (int ti = ti0; ti <= ti1; ++ti) mix (key, tileFor (tr, ti, lane.getHeight(), false).hash);

        juce::Image comp;
        {
            auto it = glass.find (fxId);
            if (it != glass.end() && it->second.key == key) { it->second.gen = glassGen; comp = it->second.comp; }
        }
        if (comp.isNull())
        {
            juce::Path shape; shape.addRoundedRectangle (b, rad);
            if (swell) shape.addRectangle (gx, b.getY(), b.getX() + rad - gx, b.getHeight());   // birleşim: sol köşeler yuvarlanmaz
            comp = juce::Image (juce::Image::ARGB, vis.getWidth(), vis.getHeight(), true, juce::SoftwareImageType());
            {
                juce::Graphics cg (comp);
                cg.setOrigin (-vis.getPosition());
                cg.reduceClipRegion (shape, {});   // şekil görüntüye pişer: basarken yol kırpması (her karede kenar tablosu) gerekmez
                cg.setColour (Pal::lane.withAlpha (0.55f));   // buz: keskin waveform silikleşir
                cg.fillRect (area);
                cg.setOpacity (1.f);   // bulanık waveform lane dolgusunun alpha'sıyla (0.55) basılmasın
                for (int ti = ti0; ti <= ti1; ++ti)
                {
                    auto& t = tileFor (tr, ti, lane.getHeight(), true);
                    if (! t.empty) cg.drawImageAt (t.blur, (int) std::lround (off + ti * kTilePx), lane.getY());
                }
                cg.setGradientFill (juce::ColourGradient (c1.withAlpha (0.30f), b.getX(), b.getY(), c2.withAlpha (0.20f), b.getRight(), b.getBottom(), false));
                cg.fillRect (area);
                cg.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.17f), 0.f, b.getY(), juce::Colours::white.withAlpha (0.f), 0.f, b.getY() + b.getHeight() * 0.55f, false));
                cg.fillRect (area);
            }
            if (swell)   // sol uç şeffaf, gövdeye doğru yumuşakça belirir
            {
                juce::Image::BitmapData bd (comp, juce::Image::BitmapData::readWrite);
                for (int x = 0; x < bd.width; ++x)
                {
                    const float u = juce::jlimit (0.f, 1.f, ((float) (vis.getX() + x) - gx) / (b.getX() - gx));
                    if (u >= 1.f) break;
                    const float sm = u * u * (3.f - 2.f * u);
                    for (int y = 0; y < bd.height; ++y) ((juce::PixelARGB*) bd.getPixelPointer (x, y))->multiplyAlpha (sm);
                }
            }
            if (glassPx > 6000000) { glass.clear(); glassPx = 0; }   // bellek tavanı (~24 MB)
            auto& ge = glass[fxId];
            glassPx -= (size_t) (ge.comp.getWidth() * ge.comp.getHeight());
            ge.comp = comp; ge.key = key; ge.gen = glassGen;
            glassPx += (size_t) (comp.getWidth() * comp.getHeight());
        }
        juce::Graphics::ScopedSaveState ss (g);
        g.setOpacity (al);
        g.drawImageAt (comp, vis.getX(), vis.getY());
    }

    // Waveform: yalnızca clip ile kesişen tile'lar basılır
    void drawWaveTiles (juce::Graphics& g, const TrackState& tr, juce::Rectangle<int> r)
    {
        const double sc = (double) curScale;
        const auto clip = g.getClipBounds().getIntersection (r);
        if (clip.isEmpty()) return;
        juce::Graphics::ScopedSaveState ss (g);
        g.setOpacity (1.f);   // drawImage mevcut dolgu opaklığını kullanır: önceki setColour (alpha 0.05) waveform'u soluklaştırıyordu
        const double off = headerW - viewStart * pps;
        const int ti0 = juce::jmax (0, (int) std::floor ((clip.getX() - off) / kTilePx)), ti1 = juce::jmin (maxTile(), (int) std::floor ((clip.getRight() - 1 - off) / kTilePx));
        for (int ti = ti0; ti <= ti1; ++ti)
        {
            auto& t = tileFor (tr, ti, r.getHeight(), false);
            if (t.empty) continue;
            if (t.scale == 1.f) g.drawImageAt (t.sharp, (int) std::lround (off + ti * kTilePx), r.getY());
            else   // fiziksel piksel ızgarasına oturt: 1:1 kopya, bulanıklık yok
                g.drawImageTransformed (t.sharp, juce::AffineTransform::scale ((float) (1.0 / sc))
                                                     .translated ((float) (std::round ((off + ti * kTilePx) * sc) / sc), (float) (std::round (r.getY() * sc) / sc)), false);
        }
    }

    bool trackColour (const std::shared_ptr<TrackState>& t, juce::Colour& out) const   // DAW track rengi (ayar kapalıysa / host bildirmediyse false)
    {
        if (Settings::get().colourMode.load() == 0) return false;
        auto c = t->hostColour.load();
        if (c == 0) if (auto p = t->parent.lock()) c = p->hostColour.load();
        if (c == 0) return false;
        out = juce::Colour (c).withAlpha (1.f);
        return true;
    }

    // Cross track kutuları: tüm lane'ler çizildikten sonra, normal efektlerden daha saydam ve kesikli çerçeveli, birden çok track'i kaplar
    void drawCrossGroups (juce::Graphics& g, const TrackList& tr)
    {
        const auto clip = g.getClipBounds();
        const auto groups = crossGroups (tr);
        if (groups.empty()) return;
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (headerW, rulerH, getWidth() - headerW, getHeight() - rulerH);
        const juce::Colour m1 (0xff7c7c82), m2 (0xff4a4a4f);
        for (const auto& G : groups)
        {
            const auto b = groupRect (tr, G);
            // stutter tekrarları / delay yankıları / swell kuyruğu kutunun dışına taşar: kırpma bunlara göre
            float xl = b.getX(), xr = b.getRight();
            for (auto& m : G.m)
            {
                const auto trk = tr[(size_t) m.first];
                for (const auto& e : *trk->getEffects())
                {
                    if (e.id != m.second) continue;
                    const double bpm = effBpm (trk->hostBpm);
                    if (e.type == ReverseReverb) xl = juce::jmin (xl, (float) timeToX (e.start - leadSeconds (e, bpm)));
                    else if (e.type == Stutter) xl = juce::jmin (xl, (float) timeToX (e.start - stutterReps (e, bpm) * stutterSlice (e.div, bpm)));
                    else if (e.type == Delay) xr = juce::jmax (xr, (float) timeToX (e.start + e.length + delayReps (e, bpm) * stutterSlice (e.div, bpm)));
                }
            }
            if (xr + 8.f < (float) clip.getX() || xl - 8.f > (float) clip.getRight() || b.getBottom() < (float) clip.getY() || b.getY() > (float) clip.getBottom()) continue;
            const auto c1 = G.muted ? m1 : fxC1 (G.type), c2 = G.muted ? m2 : fxC2 (G.type);
            int selCount = 0, selLane = -1;
            for (auto& m : G.m) if (isSel (m.second)) { ++selCount; selLane = m.first; }
            const bool whole = selCount > 0 && selCount == (int) G.m.size();             // genel seçim: tüm kutu
            const bool one = selCount == 1 && G.m.size() > 1;                            // tek track'in efekti seçili: o şerit parlar
            const float rad = juce::jmin (12.f, b.getHeight() * 0.5f);
            juce::Path bp; bp.addRoundedRectangle (b, rad);

            if (whole) { g.setColour (c1.withAlpha (0.35f)); g.drawRoundedRectangle (b.expanded (3.f), rad + 3.f, 3.f); }
            g.setGradientFill (juce::ColourGradient (c1.withAlpha (0.30f), b.getX(), b.getY(), c2.withAlpha (0.20f), b.getX(), b.getBottom(), false));
            g.fillPath (bp);

            for (auto& m : G.m)   // görsel tepki: her track şeridinde, normal efektteki gibi (tekrarlar / yankılar / swell)
            {
                const auto trk = tr[(size_t) m.first];
                const int ly = laneTop (tr, (size_t) m.first), lh = laneHOf (trk, tr.size());
                const juce::Rectangle<float> sb (b.getX(), (float) ly + 7.f, b.getWidth(), (float) lh - 17.f);   // normal efektin tam yükseklikteki kutusu
                const float srad = juce::jmin (14.f, sb.getHeight() * 0.5f);
                for (const auto& e : *trk->getEffects())
                {
                    if (e.id != m.second) continue;
                    const double bpm = effBpm (trk->hostBpm);
                    const float al = G.muted ? 0.8f : 1.f;
                    if (e.type == Stutter)
                    {
                        const double slice = stutterSlice (e.div, bpm), seg = srcSeconds (e, bpm);
                        const int reps = stutterReps (e, bpm);
                        g.setColour (c1.withAlpha (0.38f * al));
                        for (int k = 0; k < reps; ++k)
                        {
                            const double t0 = e.start - (reps - k) * slice;
                            const float x1 = (float) timeToX (t0), x2 = (float) timeToX (t0 + seg);
                            g.fillRoundedRectangle (x1, sb.getY(), juce::jmax (2.f, x2 - x1), sb.getHeight(), juce::jmin (6.f, srad));
                        }
                    }
                    else if (e.type == Delay)
                    {
                        const double dsec = stutterSlice (e.div, bpm);
                        const int reps = delayReps (e, bpm);
                        for (int k = 1; k <= reps; ++k)
                        {
                            const float gk = (float) (reps - k + 1) / (float) reps;
                            const float x1 = (float) timeToX (e.start + k * dsec), x2 = (float) timeToX (e.start + e.length + k * dsec);
                            const float hh = sb.getHeight() * (0.3f + 0.7f * gk);
                            g.setColour (c1.withAlpha ((0.14f + 0.28f * gk) * al));
                            g.fillRoundedRectangle (x1, sb.getCentreY() - hh * 0.5f, juce::jmax (2.f, x2 - x1), hh, juce::jmin (srad, hh * 0.5f));
                        }
                    }
                    else if (e.type == ReverseReverb)   // swell: efektten önce soldan belirerek yükselir
                    {
                        const float gx = (float) timeToX (e.start - leadSeconds (e, bpm));
                        if (gx < b.getX() - 1.f)
                        {
                            g.setGradientFill (juce::ColourGradient (c1.withAlpha (0.f), gx, 0.f, c1.withAlpha (0.38f * al), b.getX(), 0.f, false));
                            g.fillRoundedRectangle (gx, sb.getY(), b.getX() - gx + srad, sb.getHeight(), srad);
                        }
                    }
                    break;
                }
            }

            if (one)
            {
                juce::Graphics::ScopedSaveState cs (g);
                g.reduceClipRegion (bp, {});
                const int ly = laneTop (tr, (size_t) selLane), lh = laneHOf (tr[(size_t) selLane], tr.size());
                const float y1 = juce::jmax (b.getY(), (float) ly), y2 = juce::jmin (b.getBottom(), (float) (ly + lh));
                g.setColour (juce::Colours::white.withAlpha (0.16f));
                g.fillRect (b.getX(), y1, b.getWidth(), y2 - y1);
                g.setColour (juce::Colours::white.withAlpha (0.85f));
                g.drawRect (b.getX() + 0.5f, y1 + 0.5f, b.getWidth() - 1.f, y2 - y1 - 1.f, 1.5f);
            }

            g.setColour (juce::Colours::white.withAlpha (0.18f));   // track sınırları
            for (int k = G.top + 1; k <= G.bottom; ++k)
                g.fillRect (b.getX() + 6.f, (float) laneTop (tr, (size_t) k) - 0.5f, juce::jmax (0.f, b.getWidth() - 12.f), 1.f);

            for (auto& m : G.m)   // her track'in şeridinde yarı saydam ikon
            {
                const int lh = laneHOf (tr[(size_t) m.first], tr.size());
                const float isz = juce::jmin (26.f, (float) lh * 0.34f);
                if (isz < 10.f || b.getWidth() < isz + 14.f) continue;
                const float cy = (float) laneTop (tr, (size_t) m.first) + (float) lh * 0.5f;
                const auto& ip = fxPath (G.type);
                g.setColour (juce::Colours::white.withAlpha (G.muted ? 0.26f : 0.45f));
                g.fillPath (ip, ip.getTransformToScaleToFit (juce::Rectangle<float> (isz, isz).withCentre ({ b.getCentreX(), cy }), true));
            }

            juce::Path dashed;
            const float dl[] = { 7.f, 4.f };
            juce::PathStrokeType (whole || one ? 1.8f : 1.4f).createDashedStroke (dashed, bp, dl, 2);
            g.setColour (whole || one ? juce::Colours::white.withAlpha (0.95f) : c1.brighter (0.25f).withAlpha (0.85f));
            g.fillPath (dashed);

            if (whole || one)   // tutamaçlar: sol / sağ = süre, üst / alt = kaç track'e uygulanacağı
            {
                g.setColour (juce::Colours::white.withAlpha (0.9f));
                g.fillRoundedRectangle (b.getX() + 4.f, b.getCentreY() - 8.f, 2.5f, 16.f, 1.2f);
                g.fillRoundedRectangle (b.getRight() - 6.5f, b.getCentreY() - 8.f, 2.5f, 16.f, 1.2f);
                if (b.getWidth() >= 40.f)
                {
                    g.fillRoundedRectangle (b.getCentreX() - 8.f, b.getY() + 2.5f, 16.f, 2.5f, 1.2f);
                    g.fillRoundedRectangle (b.getCentreX() - 8.f, b.getBottom() - 5.f, 16.f, 2.5f, 1.2f);
                }
            }
        }
    }

    void drawLane (juce::Graphics& g, const std::shared_ptr<TrackState>& tr, juce::Rectangle<int> r, int index)
    {
        const auto clip = g.getClipBounds();
        if (! clip.intersects (r)) return;   // viewport culling: görünmeyen / clip dışı lane
        auto head = r.removeFromLeft (headerW);
        const bool own = tr == ownTrack || tr->parent.lock() == ownTrack;
        const bool drawHead = clip.getX() < headerW;   // dar imleç şeridinde başlık / metin yeniden çizilmez
        auto fx = tr->getEffects();

        juce::Colour tc;
        const bool tint = trackColour (tr, tc), fullTint = tint && Settings::get().colourMode.load() == 1;   // 1 tam (başlık + içi), 2 kısmi (sadece başlık)
        const auto ink = tint ? juce::Colours::white : Pal::text;
        if (drawHead)
        {
        const bool dragged = dragMode == 4 && tr == dragTrack;   // sürüklenen kanal belirgin
        g.setColour (Pal::bg);   // başlık zemini: kartların altındaki koyu yüzey
        g.fillRect (head);
        g.setGradientFill (juce::ColourGradient ((dragged ? Pal::card : Pal::panel).brighter (0.06f), 0.f, (float) head.getY(), dragged ? Pal::card : Pal::panel, 0.f, (float) head.getBottom(), false));   // kartın dolgusu (aşağıda)
        const auto hc = head.toFloat().reduced (4.f, 4.f);   // kart: zemin (bg) üzerinde yüzer, çizgi yok
        juce::Path card; card.addRoundedRectangle (hc, 14.f);
        {
            juce::Graphics::ScopedSaveState hs (g);
            g.reduceClipRegion (card, {});
            if (tint)   // track bilgisi: soldan renk, sağa doğru koyulaşan gradient
            {
                const auto c0 = tc.interpolatedWith (juce::Colours::black, dragged ? 0.45f : 0.62f);   // koyu: siyahımsı ton
                g.setGradientFill (juce::ColourGradient (c0, hc.getX(), 0.f, c0.interpolatedWith (juce::Colours::black, 0.8f), hc.getRight(), 0.f, false));
            }
            g.fillRect (hc);
            g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.07f), 0.f, hc.getY(), juce::Colours::white.withAlpha (0.f), 0.f, hc.getY() + 40.f, false));   // üst parlama
            g.fillRect (hc);
        }
        g.setColour (dragged ? Pal::accent.withAlpha (0.8f) : juce::Colours::white.withAlpha (0.07f));
        g.drawRoundedRectangle (hc.reduced (0.5f), 13.5f, 1.f);
        const bool hot = sounding.count (tr.get()) && sounding[tr.get()];   // waveform'u şu an duyulan track
        if (hot) { g.setColour (Pal::wave.withAlpha (0.25f)); g.fillEllipse ((float) head.getX() + 11.f, (float) head.getY() + 13.f, 13.f, 13.f); }
        g.setColour (hot ? Pal::wave : tint ? ink.withAlpha (0.35f) : Pal::faint);
        g.fillEllipse ((float) head.getX() + 14.f, (float) head.getY() + 16.f, 7.f, 7.f);
        g.setColour (tint ? ink : own ? Pal::text : Pal::dim);
        g.setFont (laneFont());
        g.drawText (tr->displayName(), head.getX() + 28, head.getY() + 10, head.getWidth() - 34, 19, juce::Justification::left, true);

        // efekt ikonları
        const auto ir = iconRects (head, (int) fx->size());
        for (size_t i = 0; i < ir.size(); ++i)
        {
            const auto& e = (*fx)[i];
            const auto b = ir[i].toFloat();
            const bool needs = isPrepType (e.type);
            const float al = (e.muted ? 0.55f : 1.f) * (! needs || tr->isReady (e.id) ? 1.f : 0.6f);
            g.setGradientFill (juce::ColourGradient ((e.muted ? juce::Colour (0xff7c7c82) : fxC1 (e.type)).withAlpha (al), b.getX(), b.getY(),
                                                     (e.muted ? juce::Colour (0xff4a4a4f) : fxC2 (e.type)).withAlpha (al), b.getRight(), b.getBottom(), false));
            g.fillRoundedRectangle (b, b.getWidth() * 0.32f);
            g.setColour (juce::Colours::white.withAlpha (al));
            const auto& hip = fxPath (e.type);
            g.fillPath (hip, hip.getTransformToScaleToFit (b.reduced (b.getWidth() * 0.2f), true));
            if (isSel (e.id))
            {
                g.setColour (juce::Colours::white);
                g.drawRoundedRectangle (b.expanded (1.5f), b.getWidth() * 0.32f + 1.5f, 1.6f);
            }
        }

        }   // drawHead

        auto laneCol = index % 2 ? Pal::lane.brighter (0.015f) : Pal::lane;
        if (fullTint)   // track listesi: sol baştan renk, sağa doğru koyu lane rengine sönen gradient
            g.setGradientFill (juce::ColourGradient (laneCol.interpolatedWith (tc, 0.30f), (float) r.getX(), 0.f, laneCol.interpolatedWith (tc, 0.03f), (float) r.getRight(), 0.f, false));
        else g.setColour (laneCol);
        g.fillRect (r);
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.22f), 0.f, (float) r.getY(), juce::Colours::black.withAlpha (0.f), 0.f, (float) r.getY() + 7.f, false));   // içe gömük his
        g.fillRect (r.withHeight (7));
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.fillRect (0, r.getBottom() - 1, getWidth(), 1);

        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (r);

        const double step = rulerStep();
        g.setColour (juce::Colours::white.withAlpha (0.035f));
        for (double t = std::floor (xToTime ((double) juce::jmax (headerW, clip.getX())) / step) * step; timeToX (t) < juce::jmin (getWidth(), clip.getRight() + 1); t += step)
            g.drawVerticalLine ((int) timeToX (t), (float) r.getY(), (float) r.getBottom());
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.drawHorizontalLine (r.getCentreY(), (float) r.getX(), (float) r.getRight());

        drawWaveTiles (g, *tr, r);

        // efektler
        const auto& lay = layoutFor (tr.get(), fx);
        const auto& rowOf = lay.rowOf; const auto& rowsOf = lay.rowsOf;
        const double bpm = effBpm (tr->hostBpm);
        const juce::Colour m1 (0xff7c7c82), m2 (0xff4a4a4f);
        for (size_t i = 0; i < fx->size(); ++i)
        {
            const auto& e = (*fx)[i];
            if (e.xg != 0) continue;   // cross track kopyası: drawCrossGroups çizer
            const auto c1 = e.muted ? m1 : fxC1 (e.type), c2 = e.muted ? m2 : fxC2 (e.type);
            const auto b = bubbleRect (e, r.getY(), r.getHeight(), rowOf[i], rowsOf[i]);
            {   // viewport culling: stutter dilimleri sola, delay yankıları sağa taşar; swell solda başlar
                float xl = b.getX(), xr = b.getRight();
                if (e.type == ReverseReverb) xl = juce::jmin (xl, (float) timeToX (e.start - leadSeconds (e, bpm)));
                else if (e.type == Stutter) xl = juce::jmin (xl, (float) timeToX (e.start - stutterReps (e, bpm) * stutterSlice (e.div, bpm)));
                else if (e.type == Delay) xr = juce::jmax (xr, (float) timeToX (e.start + e.length + delayReps (e, bpm) * stutterSlice (e.div, bpm)));
                if (xr + 8.f < (float) clip.getX() || xl - 8.f > (float) clip.getRight()) continue;
            }
            const bool sel = isSel (e.id);
            const bool needs = isPrepType (e.type);
            const bool ready = ! needs || tr->isReady (e.id);
            const float al = (ready ? 1.f : 0.55f) * (e.muted ? 0.8f : 1.f);
            const float rad = juce::jmin (14.f, b.getHeight() * 0.5f);

            if (e.type == Stutter)   // vokal girmeden önceki tekrarlar: nota ızgarasına oturan dilimler
            {
                const double slice = stutterSlice (e.div, bpm), seg = srcSeconds (e, bpm);
                const int reps = stutterReps (e, bpm);
                g.setColour (c1.withAlpha (0.38f * al));
                for (int k = 0; k < reps; ++k)
                {
                    const double t0 = e.start - (reps - k) * slice;
                    const float x1 = (float) timeToX (t0), x2 = (float) timeToX (t0 + seg);
                    g.fillRoundedRectangle (x1, b.getY(), juce::jmax (2.f, x2 - x1), b.getHeight(), juce::jmin (6.f, rad));
                }
            }
            else if (e.type == Delay)   // yankıların çalacağı yerler: bölgenin kopyaları, her biri bir öncekinden küçük
            {
                const double dsec = stutterSlice (e.div, bpm);
                const int reps = delayReps (e, bpm);
                for (int k = 1; k <= reps; ++k)
                {
                    const float gk = (float) (reps - k + 1) / (float) reps;
                    const float x1 = (float) timeToX (e.start + k * dsec), x2 = (float) timeToX (e.start + e.length + k * dsec);
                    const float hh = b.getHeight() * (0.3f + 0.7f * gk);
                    g.setColour (c1.withAlpha ((0.14f + 0.28f * gk) * al));
                    g.fillRoundedRectangle (x1, b.getCentreY() - hh * 0.5f, juce::jmax (2.f, x2 - x1), hh, juce::jmin (rad, hh * 0.5f));
                }
            }

            if (sel)   // seçili: dolgu değil halka (altındaki waveform kararmasın)
            {
                g.setColour (c1.withAlpha (0.45f));
                g.drawRoundedRectangle (b.expanded (3.f), rad + 3.f, 3.f);
            }
            juce::Path bp; bp.addRoundedRectangle (b, rad);
            const bool rr = e.type == ReverseReverb;
            const float gx = rr ? juce::jmin ((float) timeToX (e.start - leadSeconds (e, bpm)), b.getX() - 2.f) : b.getX();
            drawGlass (g, *tr, r, b, gx, rad, c1, c2, al, e.id);

            // cam kenarı: üstte parlak, altta efekt renginde. Swell'in sol kenarı yok, üst / alt çizgiler şeffaftan belirir
            const auto rim = sel ? juce::Colours::white : c1.withAlpha (0.8f * al);
            if (rr)
            {
                const float hp = juce::MathConstants<float>::halfPi;
                juce::Path edge;
                edge.startNewSubPath (gx, b.getY());
                edge.lineTo (b.getRight() - rad, b.getY());
                edge.addCentredArc (b.getRight() - rad, b.getY() + rad, rad, rad, 0.f, 0.f, hp, false);
                edge.lineTo (b.getRight(), b.getBottom() - rad);
                edge.addCentredArc (b.getRight() - rad, b.getBottom() - rad, rad, rad, 0.f, hp, 2.f * hp, false);
                edge.lineTo (gx, b.getBottom());
                g.setGradientFill (juce::ColourGradient (rim.withAlpha (0.f), gx, 0.f, rim, b.getX(), 0.f, false));
                g.strokePath (edge, juce::PathStrokeType (sel ? 1.8f : 1.2f));
            }
            else
            {
                g.setGradientFill (juce::ColourGradient (sel ? juce::Colours::white : juce::Colours::white.withAlpha (0.5f * al), 0.f, b.getY(), sel ? juce::Colours::white : c1.withAlpha (0.55f * al), 0.f, b.getBottom(), false));
                g.strokePath (bp, juce::PathStrokeType (sel ? 1.8f : 1.2f));
            }

            // ortada yarı saydam ikon(lar): ana efekt, ardından eklenen katmanlar / FAN
            {
                std::vector<int> types { e.type };
                for (const auto& sub : e.subs) types.push_back (sub.type);
                if (e.fan && e.type != Fan) types.push_back (Fan);
                const float gap = 8.f;
                float isz = juce::jmin (b.getHeight() * 0.46f, 30.f);
                const float need = (float) types.size() * isz + (float) (types.size() - 1) * gap;
                if (need > b.getWidth() - 14.f) isz = juce::jmax (0.f, (b.getWidth() - 14.f - (float) (types.size() - 1) * gap) / (float) types.size());
                if (isz >= 10.f)
                {
                    float x = b.getCentreX() - ((float) types.size() * isz + (float) (types.size() - 1) * gap) * 0.5f;
                    g.setColour (juce::Colours::white.withAlpha ((e.muted ? 0.26f : 0.42f) * al));
                    for (int ty : types)
                    {
                        const auto& ip = fxPath (ty);
                        g.fillPath (ip, ip.getTransformToScaleToFit (juce::Rectangle<float> (isz, isz).withPosition (x, b.getCentreY() - isz * 0.5f), true));
                        x += isz + gap;
                    }
                }
            }

            // fade-in / fade-out: köşeden sürüklenir; gölgeli üçgen + çizgi, ucunda tutamaç
            const bool canFade = b.getWidth() >= 30.f && b.getHeight() >= 18.f;
            const float fw1 = (float) (e.fadeIn * pps), fw2 = (float) (e.fadeOut * pps);
            if (fw1 > 0.f || fw2 > 0.f)
            {
                juce::Graphics::ScopedSaveState fs (g);
                g.reduceClipRegion (bp, {});
                auto fadeLine = [&] (bool in, float fw, float c)   // kazanç eğrisi: alt uç sessiz, üst uç tam
                {
                    juce::Path ln;
                    for (int k = 0; k <= 24; ++k)
                    {
                        const float u = (float) k / 24.f, x = in ? b.getX() + fw * u : b.getRight() - fw * u, y = b.getBottom() - b.getHeight() * fadeShape (u, c);
                        if (k == 0) ln.startNewSubPath (x, y); else ln.lineTo (x, y);
                    }
                    return ln;
                };
                for (int side = 0; side < 2; ++side)
                {
                    const float fw = side == 0 ? fw1 : fw2;
                    if (fw <= 0.f) continue;
                    auto ln = fadeLine (side == 0, fw, side == 0 ? e.fadeInC : e.fadeOutC);
                    auto sh = ln;
                    sh.lineTo (side == 0 ? b.getX() : b.getRight(), b.getY());
                    sh.closeSubPath();
                    g.setColour (juce::Colours::black.withAlpha (0.38f * al)); g.fillPath (sh);
                    g.setColour (juce::Colours::white.withAlpha (0.75f * al)); g.strokePath (ln, juce::PathStrokeType (1.3f));
                }
            }
            if (canFade && (sel || fw1 > 0.f || fw2 > 0.f))
            {
                g.setColour (juce::Colours::white.withAlpha (sel ? 0.95f : 0.7f));
                g.fillEllipse (b.getX() + fw1 - 3.5f, b.getY() - 3.5f, 7.f, 7.f);
                g.fillEllipse (b.getRight() - fw2 - 3.5f, b.getY() - 3.5f, 7.f, 7.f);
            }

            if (sel)   // yeniden boyutlandırma tutamaçları
            {
                g.setColour (juce::Colours::white.withAlpha (0.9f));
                g.fillRoundedRectangle (b.getX() + 4.f, b.getCentreY() - 8.f, 2.5f, 16.f, 1.2f);
                g.fillRoundedRectangle (b.getRight() - 6.5f, b.getCentreY() - 8.f, 2.5f, 16.f, 1.2f);
                if (b.getWidth() >= 40.f)   // üst / alt tutamaç: sürükle = yukarıdaki / aşağıdaki track'lere de uygula (cross track)
                {
                    g.fillRoundedRectangle (b.getCentreX() - 8.f, b.getY() + 2.5f, 16.f, 2.5f, 1.2f);
                    g.fillRoundedRectangle (b.getCentreX() - 8.f, b.getBottom() - 5.f, 16.f, 2.5f, 1.2f);
                }
            }
        }
    }
};