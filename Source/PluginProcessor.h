#pragma once
#include "Shared.h"
#include "License.h"

struct PitchShifter
{
    std::vector<float> buf;
    int w = 0;
    float phase = 0.f;
    float off[2] = { 0.f, 0.f };   // Kalın Ses: her tap'in dalga şekli hizalama kayması (örnek), tap başa sardığında seçilir

    void reset() { std::fill (buf.begin(), buf.end(), 0.f); w = 0; phase = 0.f; off[0] = off[1] = 0.f; }

    // iki tap'li, çapraz geçişli delay-line pitch shifter
    float process (float x, float ratio, float win)
    {
        const int m = (int) buf.size() - 1;
        buf[(size_t) w] = x;
        phase += (1.f - ratio) / win;
        phase -= std::floor (phase);
        float out = 0.f;
        for (int k = 0; k < 2; ++k)
        {
            float ph = phase + 0.5f * (float) k;
            if (ph >= 1.f) ph -= 1.f;
            const float rp = (float) w - ph * win;
            const int i0 = (int) std::floor (rp);
            const float fr = rp - (float) i0;
            const float a = buf[(size_t) (i0 & m)], b = buf[(size_t) ((i0 + 1) & m)];
            out += (a + (b - a) * fr) * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * ph));
        }
        w = (w + 1) & m;
        return out;
    }
};

// Kalın Ses perde kaydırıcısı: iki tap'li, çapraz geçişli delay-line. İki tap'in dalga şekli UYUMSUZ olursa çapraz geçişte birbirini iptal eder (flanj / titreme / "boğuk" ses).
// Çözüm: bir tap başa sardığında (kazancı 0 iken, tık yok) okuma konumu 0..~10 ms geriye, çalmakta olan diğer tap'le normalize çapraz ilinti en yüksek olacak şekilde kaydırılır (WSOLA gibi).
// Böylece iki tap aynı fazda toplanır: seviye düşmez, faz iptali olmaz. Okuma Hermite (4 nokta): doğrusal aradeğerlemenin tizi yutması / katlanması yok.
inline float herm4 (const float* b, int m, int i0, float f)
{
    const float a = b[(i0 - 1) & m], c0 = b[i0 & m], c1 = b[(i0 + 1) & m], d = b[(i0 + 2) & m];
    return c0 + 0.5f * f * (c1 - a + f * (2.f * a - 5.f * c0 + 4.f * c1 - d + f * (3.f * (c0 - c1) + d - a)));
}

inline void pitchShift2 (PitchShifter& a, PitchShifter& b, float x0, float x1, float inc, float win, float& y0, float& y1)
{
    const int m = (int) a.buf.size() - 1;
    a.buf[(size_t) a.w] = x0; b.buf[(size_t) a.w] = x1;
    const float pp = a.phase;
    a.phase += inc;
    a.phase -= std::floor (a.phase);
    for (int k = 0; k < 2; ++k)
    {
        const float fa = pp + 0.5f * (float) k, fb = a.phase + 0.5f * (float) k;
        if (std::abs ((fb - std::floor (fb)) - (fa - std::floor (fa))) <= 0.5f) continue;   // bu tap başa sarmadı
        const int o = 1 - k, L = juce::jmax (8, (int) (win * 0.12f)), S = juce::jmax (8, (int) (win * 0.2f));
        const float phO = a.phase + 0.5f * (float) o;
        const int iO = (int) std::floor ((float) a.w - 2.f - (phO - std::floor (phO)) * win - a.off[o]);
        float best = -1e30f; int bd = 0;
        for (int d = 0; d <= S; d += 2)
        {
            float sxy = 0.f, syy = 1e-9f;
            for (int j = 0; j < L; j += 2)
            {
                const int ir = (iO - j) & m, ic = (a.w - 2 - d - j) & m;
                const float r = a.buf[(size_t) ir] + b.buf[(size_t) ir], c = a.buf[(size_t) ic] + b.buf[(size_t) ic];
                sxy += r * c; syy += c * c;
            }
            const float sc = sxy / std::sqrt (syy);
            if (sc > best) { best = sc; bd = d; }
        }
        a.off[k] = (float) bd;
    }
    const float c = std::cos (juce::MathConstants<float>::twoPi * a.phase);
    y0 = y1 = 0.f;
    for (int k = 0; k < 2; ++k)
    {
        float ph = a.phase + 0.5f * (float) k;
        if (ph >= 1.f) ph -= 1.f;
        const float rp = (float) a.w - 2.f - ph * win - a.off[k];
        const int i0 = (int) std::floor (rp);
        const float fr = rp - (float) i0, g = k == 0 ? 0.5f - 0.5f * c : 0.5f + 0.5f * c;
        y0 += herm4 (a.buf.data(), m, i0, fr) * g;
        y1 += herm4 (b.buf.data(), m, i0, fr) * g;
    }
    a.w = (a.w + 1) & m;
    b.w = a.w; b.phase = a.phase;
}

struct Biquad   // 2. derece alçak / yüksek geçiren (Butterworth)
{
    float b0 = 1.f, b1 = 0.f, b2 = 0.f, a1 = 0.f, a2 = 0.f, z1 = 0.f, z2 = 0.f;
    void reset() { z1 = z2 = 0.f; }
    void flat() { b0 = 1.f; b1 = b2 = a1 = a2 = 0.f; }
    void set (bool hp, double fc, double sr, double q = 0.7071)
    {
        const double w = juce::MathConstants<double>::twoPi * fc / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
        const double n0 = hp ? (1.0 + c) * 0.5 : (1.0 - c) * 0.5, n1 = hp ? -(1.0 + c) : 1.0 - c;
        b0 = (float) (n0 / a0); b1 = (float) (n1 / a0); b2 = b0; a1 = (float) (-2.0 * c / a0); a2 = (float) ((1.0 - al) / a0);
    }
    void setPeak (double fc, double q, double gainDb, double sr)   // RBJ peaking EQ
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = juce::MathConstants<double>::twoPi * fc / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q), a0 = 1.0 + al / A;
        b0 = (float) ((1.0 + al * A) / a0); b1 = (float) (-2.0 * c / a0); b2 = (float) ((1.0 - al * A) / a0); a1 = b1; a2 = (float) ((1.0 - al / A) / a0);
    }
    float process (float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
};

// Kalın Ses çıkış EQ'su: 60 Hz altı gürültü / DC kesilir. Perde aşağı indikçe formantlar da iner (mağara / canavar sesi), bunu 2.8 kHz'de perdeyle orantılı (0 .. +3.5 dB) bir tepeyle geri veririz: söz anlaşılır kalır
struct ThickEq
{
    Biquad hp[2], pres[2]; float r = -1.f;
    void reset() { for (int c = 0; c < 2; ++c) { hp[c].reset(); pres[c].reset(); } r = -1.f; }
    void setup (float ratio, double sr)
    {
        if (std::abs (ratio - r) < 0.002f) return;   // otomasyonda her örnekte katsayı hesaplanmaz
        r = ratio;
        const double u = juce::jlimit (0.0, 1.0, -12.0 * std::log2 ((double) ratio) / 12.0);
        for (int c = 0; c < 2; ++c) { hp[c].set (true, 60.0, sr); pres[c].setPeak (2800.0, 0.8, 3.5 * u, sr); }
    }
    void process (float& l, float& rr) { l = pres[0].process (hp[0].process (l)); rr = pres[1].process (hp[1].process (rr)); }
};

// Delay KARANLIK SES: her yankı kendi alçak geçirenine girer ve yankı sırası arttıkça kesim iner (analog / bant delay gibi her tekrar bir öncekinden daha karanlık, 8. yankıdan sonrası aynı süzgeci paylaşır: doğrusal, toplam aynı).
// Toplam: 90 Hz yüksek geçiren (çamur birikmesin) + 230 Hz'de hafif sıcaklık + yumuşak doyum. mix: karanlığın açılıp kapanması 8 ms'de yumuşar (otomasyonda tık yok)
struct DarkBank
{
    static constexpr int N = 8;
    Biquad lp[N][2], hp[2], warm[2];
    float mix = 0.f, mixA = 0.01f;
    void prepare (double sr)
    {
        for (int k = 0; k < N; ++k)
        {
            const double fc = juce::jmax (500.0, 2400.0 / (1.0 + 0.55 * (double) k));
            for (int c = 0; c < 2; ++c) lp[k][c].set (false, fc, sr);
        }
        for (int c = 0; c < 2; ++c) { hp[c].set (true, 90.0, sr); warm[c].setPeak (230.0, 0.8, 2.0, sr); }
        mixA = (float) (1.0 - std::exp (-1.0 / (0.008 * sr)));
    }
    void reset() { for (auto& r : lp) for (auto& b : r) b.reset(); for (int c = 0; c < 2; ++c) { hp[c].reset(); warm[c].reset(); } mix = 0.f; }
    float post (int c, float x)
    {
        x = warm[c].process (hp[c].process (x)) * 1.2f;   // alçak geçirenin yediği seviyeyi geri verir
        return x / (1.f + 0.15f * std::abs (x));          // yumuşak doyum: küçük seviyede doğrusal
    }
};

// Telefon efekti, 4 karakter (Effect::mode): 0 PHONE, 1 RADIO, 2 WALKIE-TALKIE, 3 AMPLIFIER. Kanal başına bir zincir, gürültü / bit azaltma / örnek tut-bırak YOK:
// 4. derece yüksek geçiren -> ön tepe EQ -> dinamik (AGC / limiter / kapı) -> aşırı örneklenmiş doyum + alçak geçiren (harmonikler katlanıp cızırtı yapmaz) -> çıkış tepe EQ'leri.
//   PHONE:  sadece EQ (FabFilter Pro-Q 4 "Phone" kaydına göre ölçülüp ayarlandı): 550 Hz yüksek geçiren + 5.5 kHz alçak geçiren (24 dB/okt), 950 Hz / 1.6 kHz / 2.7 kHz tepeler, kazanç sabit (otomatik kazanç / pompalama YOK)
//   RADIO:  küçük AM radyo hoparlörü, 150 Hz - 4.5 kHz, 260 Hz kabin gövdesi, 1.7 kHz orta tepe, yayın limiter'i
//   WALKIE: telsiz, 420 Hz - 2.9 kHz, sert limiter + simetrik kırpma (temiz, gürültüsüz)
//   AMP:    vokal -> gitar amfisi: kapı, 90 Hz sıkı giriş + 900 Hz orta itme, 3 kat lamba doyumu (asimetrik), 4x12 kabin (120 Hz gövde, 2.8 kHz presence, 5.2 kHz 6. derece kesim)
struct PhoneChain
{
    Biquad hp1, hp2, plp, pk, pk2, pk3, lp1, lp2, lp3, post;   // hp / plp / pk: giriş; lp: aşırı örneklenmiş alan; pk2 / pk3 / post: çıkış
    float env = 0.f, thr = 0.2f, ck = 0.5f, atk = 0.f, rel = 0.f, gateThr = 0.f;
    float drive = 1.3f, inv = 1.f, bias = 0.1f, tb = 0.f, g2 = 0.f, b2 = 0.f, tb2 = 0.f, make = 1.f, dc = 0.f, prev = 0.f;
    float hA = 0.f, lA = 0.f, h1 = 0.f, l1 = 0.f, h2 = 0.f;   // AMP: tek kutuplu bağlantı kondansatörü / ara kat süzgeçleri
    int mode = -1, os = 4;
    double sr = 44100.0;
    void prepare (double s)
    {
        sr = s; mode = -1;
        os = s <= 50000.0 ? 4 : s <= 100000.0 ? 2 : 1;
        setMode (0);
    }
    void setMode (int m)
    {
        m = juce::jlimit (0, 3, m);
        if (m == mode) return;
        mode = m;
        const double s4 = sr * os;
        auto tc = [this] (double ms) { return (float) (1.0 - std::exp (-1.0 / (0.001 * ms * sr))); };
        plp.flat(); pk3.flat(); lp3.flat(); g2 = 0.f; gateThr = 0.f; ck = 1.f; b2 = tb2 = 0.f;
        switch (m)
        {
            case 1:   // radio
                hp1.set (true, 150.0, sr); hp2.set (true, 150.0, sr); pk.setPeak (1700.0, 0.8, 3.5, sr);
                lp1.set (false, 4500.0, s4); lp2.set (false, 4500.0, s4); pk2.setPeak (260.0, 1.4, 3.5, sr); pk3.setPeak (3200.0, 1.0, 1.5, sr); post.set (false, 5500.0, sr);
                thr = 0.16f; ck = 0.85f; atk = tc (2.0); rel = tc (110.0); drive = 2.2f; bias = 0.05f; make = 1.6f;
                break;
            case 2:   // walkie-talkie
                hp1.set (true, 420.0, sr); hp2.set (true, 420.0, sr); pk.setPeak (1500.0, 1.2, 5.0, sr);
                lp1.set (false, 2900.0, s4); lp2.set (false, 2900.0, s4); pk2.setPeak (2300.0, 1.5, 3.0, sr); post.set (false, 3100.0, sr);
                thr = 0.1f; atk = tc (1.0); rel = tc (80.0); drive = 4.0f; bias = 0.f; make = 3.0f;
                break;
            case 3:   // amplifier (gitar amfisi + 4x12 kabin)
                hp1.set (true, 90.0, sr); hp2.flat(); plp.set (false, 5500.0, sr); pk.setPeak (900.0, 0.8, 5.0, sr);
                lp1.set (false, 5200.0, s4); lp2.set (false, 5200.0, s4); lp3.set (false, 5200.0, s4);
                pk2.setPeak (120.0, 1.1, 3.5, sr); pk3.setPeak (2800.0, 1.1, 4.0, sr); post.set (false, 7000.0, sr);
                gateThr = 0.004f; atk = tc (1.0); rel = tc (100.0);
                drive = 10.f; bias = 0.25f; g2 = 4.f; b2 = 0.15f; make = 0.3f;
                hA = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * 90.0 / s4)); lA = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * 5000.0 / s4));
                break;
            default:  // phone
                hp1.set (true, 550.0, sr, 0.5412); hp2.set (true, 550.0, sr, 1.3066);      // 4. derece Butterworth = 24 dB/okt
                lp1.set (false, 5500.0, sr, 0.5412); lp2.set (false, 5500.0, sr, 1.3066);
                pk.setPeak (950.0, 3.0, 2.4, sr); pk2.setPeak (1610.0, 2.809, 9.4, sr); pk3.setPeak (2700.0, 4.0, 6.0, sr);
                break;
        }
        inv = m == 3 ? 1.f : 1.f / drive;   // AMP dışında küçük sinyal kazancı 1: doyum sadece tepeleri yumuşatır
        tb = std::tanh (bias); tb2 = std::tanh (b2);
    }
    void reset()
    {
        for (auto* b : { &hp1, &hp2, &plp, &pk, &pk2, &pk3, &lp1, &lp2, &lp3, &post }) b->reset();
        env = dc = prev = h1 = l1 = h2 = 0.f;
    }
    float shape (float u)
    {
        float v = (std::tanh (drive * u + bias) - tb) * inv;
        if (g2 > 0.f)   // AMP: 2. kat + güç katı
        {
            h1 += hA * (v - h1); v -= h1;                 // bağlantı kondansatörü (bias DC'si)
            l1 += lA * (v - l1); v = l1;                  // ara kat alçak geçiren
            v = std::tanh (g2 * v + b2) - tb2;
            h2 += hA * (v - h2); v -= h2;
            v = std::tanh (1.4f * v);
        }
        return v;
    }
    float process (float x)
    {
        if (mode == 0)   // PHONE: sadece EQ, sabit kazanç
            return pk3.process (pk2.process (pk.process (lp2.process (lp1.process (hp2.process (hp1.process (x)))))));
        float y = pk.process (plp.process (hp2.process (hp1.process (x))));
        const float a = std::fabs (y);
        env += (a > env ? atk : rel) * (a - env);
        if (gateThr > 0.f) { if (env < gateThr) { const float g = (env / gateThr) * (env / gateThr); y *= g * g; } }   // AMP: kapı, yüksek kazançta nefes / oda sesi büyümesin
        else if (env > thr) y *= std::pow (thr / env, ck);                                  // AGC / limiter
        float o = 0.f;
        for (int k = 1; k <= os; ++k)   // doğrusal aradeğer, doyum, alçak geçiren; son örnek alınır
            o = lp3.process (lp2.process (lp1.process (shape (prev + (y - prev) * ((float) k / (float) os)))));
        prev = y;
        o = post.process (pk3.process (pk2.process (o)));
        dc += 0.002f * (o - dc);   // bias'ın oluşturduğu DC kayması atılır
        return (o - dc) * make;
    }
};

#include "FxExtra.h"

// Efektin kendi sesine uygulanan FAN (kesik kesik tremolo), SEVİYE ve PAN otomasyonu. a / len: sesin başlangıcı / uzunluğu (örnek)
struct Mod
{
    const Effect* e = nullptr;
    double a = 0.0, len = 1.0, cyc = 1.0, edge = 0.0;   // cyc: FAN döngüsü (örnek), edge: kenar yumuşatma (döngü oranı)
    bool fan = false, pan = false, lvl = false;
    double fiN = 0.0, foN = 0.0;   // fade-in / fade-out (örnek)
    double repLen = 0.0, repN = 0.0, repEnd = 0.0;   // Stutter: tekrar aralığı / tekrardaki ses uzunluğu / son tekrarın sonu (örnek). >0: fade her tekrara ayrı uygulanır
    double invCyc = 1.0, invEdge = 0.0, invLen = 1.0, invFi = 0.0, invFo = 0.0;   // bölme yerine çarpma
    bool panCurve = false;         // pan eğrisi yoksa kazanç sabit: make() içinde bir kez hesaplanır
    float pgl = 1.f, pgr = 1.f;
    float wetBase = 1.f, fanComp = 1.f;   // DRY/WET, FAN otomatik kazancı
    bool wetCurve = false;
    bool autoDepth = false, autoSmooth = false;   // FAN derinliği / yumuşatma otomasyonlu: örnek başına hesaplanır
    double sr = 44100.0;

    static Mod make (const Effect& e, double a, double len, double bpm, double sr)
    {
        Mod m;
        m.e = &e; m.a = a; m.len = juce::jmax (1.0, len);
        m.fan = e.fan; m.pan = hasPan (e) || e.panPos != 0.f; m.lvl = hasLvl (e);
        m.fiN = e.fadeIn * sr; m.foN = e.fadeOut * sr;
        m.panCurve = hasPan (e);
        if (e.type == Stutter)   // fade pencerenin başına / sonuna değil, stutter'ın ürettiği her tekrara
        {
            m.repLen = juce::jmax (1.0, stutterSlice (e.div, bpm) * sr);
            m.repN = juce::jmax (1.0, juce::jmin (e.length, stutterSlice (e.div, bpm)) * sr);
            m.repEnd = m.repLen * stutterReps (e, bpm);
            m.fiN = juce::jmin (m.fiN, m.repN); m.foN = juce::jmin (m.foN, m.repN - m.fiN);
        }
        if (e.type == Delay) m.fiN = m.foN = 0.0;   // Delay: fade tüm yankı penceresine değil, her yankının kaynak bölgesine ayrı uygulanır (processBlock, yankı döngüsü)
        m.invFi = m.fiN > 0.0 ? 1.0 / m.fiN : 0.0; m.invFo = m.foN > 0.0 ? 1.0 / m.foN : 0.0; m.invLen = 1.0 / m.len;
        if (m.pan && ! m.panCurve) panGains (e.pan, 0.0, e.panPos, m.pgl, m.pgr);
        m.cyc = juce::jmax (1.0, stutterSlice (e.fanDiv, bpm) * sr);   // 1 döngü = bir nota süresi
        m.edge = juce::jlimit (1e-6, 0.5, juce::jmax (0.001, (double) e.fanSmooth * 0.001) * sr / m.cyc);   // Yumuşat (ms), en az 1 ms (tıkırtı olmasın), en çok yarım döngü
        m.sr = sr; m.autoDepth = e.fan && hasCurve (e, 3); m.autoSmooth = e.fan && hasCurve (e, 8);
        m.wetBase = e.wet; m.wetCurve = hasWet (e);
        m.fanComp = e.fan ? fanAutoGain (e.fanDepth, m.edge) : 1.f;
        m.invCyc = 1.0 / m.cyc; m.invEdge = 1.0 / juce::jmax (1e-9, m.edge);
        return m;
    }
    float wet (juce::int64 t) const { return wetCurve ? wetGain (e->wc, wetBase, ((double) t - a) * invLen) : wetBase; }
    void apply (juce::int64 t, float* s) const
    {
        if (fiN > 0.0 || foN > 0.0)
        {
            double x = (double) t - a, L = len;
            bool on = true;
            if (repLen > 0.0)   // Stutter: tekrar içindeki konum; boşluk / reverb kuyruğu fade'e girmez
            {
                on = x >= 0.0 && x < repEnd;
                x = std::fmod (x, repLen); L = repN;
            }
            if (on)
            {
                float g = 1.f;
                if (fiN > 0.0) g *= fadeShape ((float) juce::jlimit (0.0, 1.0, x * invFi), e->fadeInC);
                if (foN > 0.0) g *= fadeShape ((float) juce::jlimit (0.0, 1.0, (L - x) * invFo), e->fadeOutC);
                s[0] *= g; s[1] *= g;
            }
        }
        if (fan)
        {
            const double c = ((double) t - a) * invCyc, ph = c - (c >= 0.0 ? (double) (juce::int64) c : std::floor (c));   // ph = fanGain ile aynı
            float depth = e->fanDepth, comp = fanComp;
            double ie = invEdge;
            if (autoDepth || autoSmooth)   // otomasyon: derinlik / yumuşatma o anki değerle, otomatik kazanç yeniden hesaplanır
            {
                const double x = ((double) t - a) * invLen;
                double ed = edge;
                if (autoDepth) depth = juce::jlimit (0.f, 1.f, autoKnob (*e, 3, x));
                if (autoSmooth) { ed = juce::jlimit (1e-6, 0.5, juce::jmax (0.001, (double) autoKnob (*e, 8, x) * 0.001) * sr / cyc); ie = 1.0 / ed; }
                comp = fanAutoGain (depth, ed);
            }
            const float open = ph < 0.5 ? (float) juce::jmin (1.0, ph * ie) : (float) juce::jmax (0.0, 1.0 - (ph - 0.5) * ie);   // fanGain ile aynı
            const float g = (1.f - depth * (1.f - open)) * comp;   // otomatik kazanç: ortalama seviye korunur
            s[0] *= g; s[1] *= g;
        }
        if (lvl) { const float g = lvlGain (e->lvl, ((double) t - a) * invLen); s[0] *= g; s[1] *= g; }
        if (pan)
        {
            if (! panCurve) { s[0] *= pgl; s[1] *= pgr; }
            else { float gl, gr; panGains (e->pan, ((double) t - a) * invLen, e->panPos, gl, gr); s[0] *= gl; s[1] *= gr; }
        }
    }
};

constexpr int kAux = 0;   // bus lane'leri kapalı (çalışmıyordu, instance başına 8 fazladan TrackState + ring ayırıyordu). >0 yapılırsa eski davranış geri gelir

class MadenciProcessor : public juce::AudioProcessor
{
public:
    MadenciProcessor();
    ~MadenciProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    void updateTrackProperties (const TrackProperties&) override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "MADENCI"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 6.0; }   // reverb'li stutter kuyruğu; host (Plugin Nap) plugin'i hemen uyutmasın
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    std::shared_ptr<TrackState> state;
    juce::SharedResourcePointer<LicenseManager> lic;   // tüm instance'lar tek yöneticiyi paylaşır
    static BusesProperties makeBuses();

    // Test / araç: worker'ı beklemeden hazırlıkları şimdi üret (workLock altında)
    void refreshNow() { const juce::ScopedLock l (workLock); for (auto& L : lanes) refreshPreps (*L); }

private:
    // Reverse reverb swell'i ve stutter tekrarları arka plan thread'inde, track'in önbelleğindeki (diske de yazılan) kaynak sesten
    // ÖNCEDEN üretilir; çalma sırasında audio thread sadece okur. Kaynak yakalandıysa (tarama / önceki oynatma) ilk dinlemede de doğru çalar.
    // Efektin konumu / uzunluğu / ayarı değiştiyse eski hazırlık ASLA çalınmaz (Key eşleşmezse susar), ~25 ms içinde yenisi gelir.
    struct Key
    {
        int type = -1;
        juce::int64 s = 0, n = 0;   // kaynak başlangıcı / uzunluğu (örnek)
        float a = 0.f;              // reverse reverb: oda, stutter: tekrar sayısı, harmony: ses sayısı
        int div = 0;
        double bpm = 0.0;
        float rv = 0.f;             // stutter: reverb miktarı. reverse reverb: kuyruk (0..1). harmony: width (0..1)
        float b = 0.f;              // harmony: humanize (0..1)
        float rd = 0.f, rp = 0.f, rs = 0.f;   // stutter: reverb DECAY / PRE-DELAY / SIZE
        bool pp = false;            // stutter: ping pong (tekrarlar sırayla sol / sağ)
        juce::uint64 ch = 0;        // kalın ses: pitch / formant otomasyon eğrilerinin özeti (render eğriyi izler). a: pitch, b: formant, div: scale
        bool operator== (const Key& o) const { return type == o.type && s == o.s && n == o.n && a == o.a && div == o.div && bpm == o.bpm && rv == o.rv && b == o.b && rd == o.rd && rp == o.rp && rs == o.rs && pp == o.pp && ch == o.ch; }
    };
    struct Prep { int id = -1; Key key; juce::int64 t0 = 0; juce::uint64 srcHash = 0; std::vector<float> d[2]; };
    using PrepSet = std::vector<std::shared_ptr<const Prep>>;

    struct Worker : juce::Thread
    {
        explicit Worker (MadenciProcessor& o) : juce::Thread ("MADENCI worker"), owner (o) {}
        void run() override { owner.work (*this); }
        MadenciProcessor& owner;
    };
    struct Grp { float g[2] = { 0.f, 0.f }; bool wr = false; };   // bir ana efektin o örnekteki ürettiği ses; alt efektler bunu değiştirir. wr: halka tamponuna yazılır (alt Delay / Tape Stop okur)
    struct Play { const Prep* p; float gain; Mod mod; int gi = -1; const Effect* e = nullptr; bool aRv = false; const Effect* eq = nullptr; };   // eq: efektin EQ'su (Stutter dahil hepsi)   // e: reverb knobu için (Stutter'da reverb render'a gömülü: null)   // gi: alt efekt grubu (ana efektin ürettiği ses), -1 = alt efekti yok
    struct Live { const Effect* e; Mod mod; juce::int64 a, b, d = 0, sa = 0, sn = 0; int reps = 0; juce::int64 s0 = 0, s1 = 0; float g[8] = {}; float ratio = 1.f; bool pp = false;
                  bool aPitch = false, aReps = false, aPP = false, aDark = false; float rel = 0.f; int gi = -1; bool sub = false; bool aMode = false; int pm = 0; bool aRv = false; };   // aMode: Telefon modunun otomasyonu var, pm: Telefon modu. sub: alt efekt, kuru ses yerine grubun sesini (Grp::g) işler   // a*: o kontrolün otomasyonu var (örnek başına hesaplanır). rel: Tape Stop geri açılma (ms)   // bu blokta çalabilecek Kalın Ses / Tape Stop / Fan / Delay / Telefon (a..b örnek aralığı). Delay: d aralık, sa / sn kaynak bölge, reps yankı sayısı

    struct FxGroup { size_t first, last; juce::int64 lo, hi; };
    struct FxIndex
    {
        std::shared_ptr<const std::vector<Effect>> fx;   // indeksin kurulduğu liste (adres yeniden kullanımına karşı referans tutulur)
        double bpm = -1.0, sr = 0.0;
        bool ok = false;                                 // false: grup sayısı kapasiteyi aştı, tam tarama
        std::vector<FxGroup> g;
        std::vector<int> byLo;                           // grup numaraları lo'ya göre sıralı
        std::vector<juce::int64> maxHi;                  // byLo sırasında hi'nin kümülatif en büyüğü
    };

    // Bir lane = bir ses kaynağı + kendi efektleri. Lane 0: ana giriş. Lane 1..kAux: bus'a bağlı her kanalın ayrı girişi
    // (sidechain). Ek lane'lerin efektleri ana çıkışa EKLENİR (reverse reverb / stutter / kalın ses zaten toplamsal).
    struct Lane
    {
        std::shared_ptr<TrackState> state;
        std::shared_ptr<const std::vector<Effect>> fx;
        PitchShifter ps[2];
        int thickId = -1;
        std::vector<Play> plays;
        std::vector<Live> live;
        std::vector<float> ring[2];   // Tape Stop: giriş geçmişi (mutlak örnek konumuyla indekslenir)
        juce::int64 ringMask = 0;
        PhoneChain phn[2];
        std::vector<Grp> grp;
        std::vector<float> sring[2];   // ana efektin ürettiği sesin geçmişi (alt Delay / Tape Stop buradan okur)
        PitchShifter sps[2]; PhoneChain sphn[2]; DarkBank sdk;   // alt efektlerin kendi durumu: ana efektinkilerle çakışmasın
        int sthickId = -1;
        bool sphoneOn = false, sdarkOn = false;
        struct XFx { WideChain wid; BurnChain brn[2]; bool on[2] = { false, false }; } xfx[2];   // Wider / Burn durumu: 0 ana efekt, 1 alt efekt
        DarkBank dk;   // Delay karanlık ses
        ThickEq teq, steq;   // Kalın Ses çıkış EQ'su (ana / alt efekt)
        struct RvSlot { RvSpace rv; int id = 0, tail = 0; bool fed = false; float in[2] = { 0.f, 0.f }; } rvs[8];   // efekt başına canlı reverb (knob 9): efekt bitince kuyruk 1.5 sn sürer
        struct EqSlot { EqRun run; int id = 0; bool fed = false; } eqs[8];   // efekt başına canlı EQ: blokta beslenmeyen efektin yuvası boşalır
        bool phoneOn = false, darkOn = false;
        juce::SpinLock swLock;
        std::shared_ptr<const PrepSet> swPub = std::make_shared<PrepSet>(), swCur = swPub;
        std::vector<std::shared_ptr<const PrepSet>> retired;   // eski set'in son referansı audio thread'de düşmesin
        std::atomic<int> refreshTick { 0 };
        std::atomic<juce::int64> head { -1 }, runStartA { 0 };   // ring: son yazılan ham örnek / bu oynatmanın ilk örneği (worker ring'i buna göre okur)
        int lastTick = 0, lastScan = 0;
        std::unordered_map<int, juce::uint64> keyHash;   // detectKeys: efekt id -> son çözümlenen kaynağın özeti (worker)
        // Zaman indeksi: efekt listesi ana efekt + alt efektlerinden oluşan gruplara bölünür, her grubun etkili olabileceği [lo, hi) örnek aralığı tutulur.
        // Blokta yalnızca o bloğun aralığına değen gruplar taranır (liste / bpm / sr değişince yeniden kurulur).
        // İndeks worker'da kurulur (buildFxIndex), swLock'taki hazırlıklar gibi yayınlanır; audio thread yalnızca okur.
        std::vector<int> cand;                  // bu blokta taranacak gruplar (liste sırasıyla), kapasitesi önceden ayrılır
        juce::SpinLock idxLock;
        std::shared_ptr<const FxIndex> idxPub, idxCur;   // idxCur: audio thread'in kullandığı
        std::vector<std::shared_ptr<const FxIndex>> idxRetired;   // worker: audio thread bırakana kadar son referans burada kalır
        juce::SpinLock fxLock;
        std::vector<std::shared_ptr<const std::vector<Effect>>> fxRetired;   // eski efekt listelerinin son referansı audio thread'de düşmesin (worker boşaltır)
        juce::int64 curBucket = -1;
        float curPeak = 0.f;
        bool curPartial = false;   // dilim ortasında başlayan (başı duyulmadı) dilim: sessizlik sayılmaz
        bool heard = false;        // bu oynatmada ses duyuldu mu (baştaki sessizlik = host seek / PDC dolumu, waveform silinmez)
        int silRun = 0;            // üst üste biten sessiz dilim sayısı (waveform silmek için kHyst'e ulaşmalı)
        int firstCh = 0, nCh = 0;
        std::atomic<bool> active { false };
    };
    std::unique_ptr<Lane> lanes[1 + kAux];

    double sr = 44100.0, bpmHost = 0.0;
    juce::int64 srI = 44100, expectedPos = 0, internalPos = 0, runStart = 0;
    juce::int64 Ld = 0;   // bildirilen gecikme (örnek) = kLookSec
    bool hasExpected = false, hostNamed = false;
    std::atomic<bool> ringsReady { false };   // ring / DSP buffer'lar ayrıldı (master'da ayrılmaz)
    void allocDsp();
    std::atomic<int> mainChN { 2 };   // ana bus kanal sayısı (audio thread yazar): mono'da Stutter ping pong kapalı render edilir
    std::atomic<bool> isMaster { false };   // master bus'a atıldı: yok sayılır
    int clickLeft = 0, clickLen = 1;
    std::uint32_t napSeed = 2463534242u;

    juce::CriticalSection workLock;                         // sr / önbellek: worker ile prepareToPlay / setState arasında
    std::atomic<juce::uint32> lastPlayMs { 0 };
    std::atomic<juce::int64> playPos { 0 };
    juce::int64 notifiedChunk = -1;   // audio thread: worker'ı en son uyandırdığı chunk
    Worker worker { *this };

    Key keyOf (const Effect&, double bpm) const;
    struct LiveSpan { juce::int64 a, b, dd = 0, sa = 0, sn = 0; int rr = 0; };
    LiveSpan liveSpan (const Effect&, bool sub, juce::int64 ca, juce::int64 cb, double bpm) const;   // canlı efektin aktif aralığı (processBlock + indeks ortak)
    static constexpr size_t kFxIdxCap = 4096;
    std::shared_ptr<const FxIndex> buildFxIndex (const std::shared_ptr<const std::vector<Effect>>&, double bpm);   // worker
    void queryFx (Lane&, const FxIndex&, juce::int64 qs, juce::int64 qe);   // [qs, qe) aralığına değen grupları L.cand'e (liste sırasıyla) yazar
    bool useFxIndex (const Lane& L, double bpm) const { return L.idxCur != nullptr && L.idxCur->ok && L.idxCur->fx == L.fx && L.idxCur->bpm == bpm && L.idxCur->sr == sr; }   // değilse tam tarama (indeks henüz gelmedi / eski)
    int stutterTail (const Key&) const;
    juce::int64 prepBefore (const Key&) const;   // hazırlığın efekt başlangıcından önce çaldığı süre (örnek)
    juce::int64 prepAfter (const Key&) const;    // başlangıçtan sonra çaldığı süre (örnek)
    void resetDsp();
    void work (juce::Thread&);
    void refreshPreps (Lane&);
    void detectKeys (Lane&);
    void publishFxIndex (Lane&);
    bool readSrc (Lane&, juce::int64 s, juce::int64 n, float* dst);   // ring'den mono kaynak (worker)
    std::shared_ptr<const Prep> renderSwell (Lane&, const Effect&, const Key&, const std::shared_ptr<const Prep>& old);
    std::shared_ptr<const Prep> renderStutter (Lane&, const Effect&, const Key&, const std::shared_ptr<const Prep>& old);
    std::shared_ptr<const Prep> renderHarmony (Lane&, const Effect&, const Key&, const std::shared_ptr<const Prep>& old);
    std::shared_ptr<const Prep> renderThick (Lane&, const Effect&, const Key&, const std::shared_ptr<const Prep>& old);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MadenciProcessor)
};