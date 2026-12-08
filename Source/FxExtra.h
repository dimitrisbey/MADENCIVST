#pragma once
// Wider / Burn DSP. PluginProcessor.h, Biquad ve PhoneChain'den sonra include eder.
// İkisi de kanal çifti (L / R) alır, sadece audio thread'de çalışır, ayırma yapmaz.

// WIDER: mid / side genişletme. Ortanın (250 Hz üstü) all-pass zinciri ile ilişkisizleştirilmiş kopyası ve hafif modüleli kısa gecikmesi yan kanala eklenir.
// L+R toplamı = 2*mid (yan bileşen toplamda sıfırlanır): mono uyumlu. Yan kanalın 150 Hz altı dokunulmaz, bas ortada kalır.
// All-pass genlik tepkisini bozmadığı için stereoda tarak filtresi rengi oluşmaz; gecikme yolu sadece hafif karıştırılır.
struct WideChain
{
    static constexpr int kN = 2048, kM = kN - 1, kAP = 4;
    float buf[kN] = {}, ap[kAP][kN] = {};
    int w = 0;
    float hpl = 0.f, sl = 0.f, lfo = 0.f, hpc = 0.02f, sc = 0.02f, dly = 500.f, depth = 20.f, lfoInc = 1e-4f;
    int apD[kAP] = { 80, 140, 205, 290 };
    float apG[kAP] = { 0.62f, -0.58f, 0.54f, -0.5f };
    void prepare (double sr)
    {
        hpc = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * 250.0 / sr));
        sc = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * 150.0 / sr));
        dly = (float) juce::jmin (0.011 * sr, (double) kN - 64.0);
        depth = (float) juce::jmin (0.0005 * sr, 40.0);
        lfoInc = (float) (0.3 / sr);
        const double ms[kAP] = { 1.7, 2.9, 4.3, 6.1 };
        for (int i = 0; i < kAP; ++i) apD[i] = juce::jlimit (8, kN - 8, (int) std::lround (ms[i] * 0.001 * sr));
        reset();
    }
    void reset() { std::fill (std::begin (buf), std::end (buf), 0.f); for (auto& a : ap) std::fill (std::begin (a), std::end (a), 0.f); w = 0; hpl = sl = lfo = 0.f; }
    // a: 0..1 genişlik. l, r yerinde değişir.
    void process (float& l, float& r, float a)
    {
        const float m = 0.5f * (l + r), s = 0.5f * (l - r);
        hpl += hpc * (m - hpl);
        const float mh = m - hpl;                             // 250 Hz üstü orta
        float d = mh;
        for (int i = 0; i < kAP; ++i)                         // all-pass zinciri: aynı genlik, farklı faz
        {
            const float z = ap[i][(w - apD[i]) & kM], v = d - apG[i] * z;
            ap[i][w & kM] = v; d = z + apG[i] * v;
        }
        buf[w] = mh;
        lfo += lfoInc; lfo -= std::floor (lfo);
        const float rp = (float) w - (dly + depth * std::sin (juce::MathConstants<float>::twoPi * lfo));
        const int i0 = (int) std::floor (rp);
        const float fr = rp - (float) i0;
        const float h = buf[i0 & kM] + (buf[(i0 + 1) & kM] - buf[i0 & kM]) * fr;
        w = (w + 1) & kM;
        sl += sc * (s - sl);                                  // yan kanalın bası (korunur)
        const float sh = s - sl, a2 = a * a;
        const float side = sl + sh * (1.f + 1.6f * a) + a * (0.92f * d + 0.5f * a2 * h);
        const float mk = 1.f / (1.f + 0.32f * a);            // genişledikçe toplam seviye şişmesin
        l = (m + side) * mk; r = (m - side) * mk;
    }
};

// BURN: yüksek sıcaklıklı satürasyon. Sıcaklık = ön kazanç (1..~50x) + sıcaklıkla artan parlak ön vurgu + sıkılaşan bas (çamurlaşma yok).
// İki kademe de asimetrik (çift harmonik) tanh, ADAA ile aliasing azaltılmış. Oversampling yok: sıfır gecikme. Sıcaklık 0 = neredeyse şeffaf (alçak geçiren ~18 kHz).
// Beast: kazanç x2.5, ikinci ve daha sert bir kademe, daha açık üst bant. Çıkış seviyesi, referans seviyede (-18 dBFS RMS) giriş = çıkış olacak şekilde eşitlenir.
struct BurnChain
{
    Biquad pre, hp, lp, lp2;
    float x1 = 0.f, f1 = 0.f, x2 = 0.f, f2 = 0.f, dcx = 0.f, dcy = 0.f, dcR = 0.9985f;
    float heatC = -1.f, drive = 1.f, comp = 1.f, b1 = 0.12f, b2 = 0.2f, g2 = 2.4f, tb1 = 0.1194f, tb2 = 0.1974f;
    bool beastC = false;
    double sr = 44100.0;
    static float lncosh (float x) { x = std::abs (x); return x + std::log1p (std::exp (-2.f * x)) - 0.69314718f; }
    static float adaa (float x, float& xp, float& fp)   // tanh'ın ADAA'sı (birinci derece)
    {
        const float f = lncosh (x), dx = x - xp;
        const float y = std::abs (dx) > 1e-4f ? (f - fp) / dx : std::tanh (0.5f * (x + xp));
        xp = x; fp = f;
        return y;
    }
    void prepare (double s)
    {
        sr = s; beastC = false; heatC = -1.f; dcR = (float) std::exp (-juce::MathConstants<double>::twoPi * 10.0 / sr); setup (0.5f, false); reset();
    }
    void reset() { pre.reset(); hp.reset(); lp.reset(); lp2.reset(); x1 = f1 = x2 = f2 = dcx = dcy = 0.f; }
    float shape (float u) const   // statik eğri (ADAA'sız), seviye eşitleme için
    {
        float y = std::tanh (u * drive + b1) - tb1;
        if (beastC) y = std::tanh (y * g2 - b2) + tb2;
        return y;
    }
    void setup (float heat, bool beast)   // heat 0..1
    {
        if (heat == heatC && beast == beastC) return;
        heatC = heat; beastC = beast;
        const float h = juce::jlimit (0.f, 1.f, heat);
        drive = (1.f + 49.f * std::pow (h, 1.5f)) * (beast ? 2.5f : 1.f);
        b1 = 0.06f + 0.16f * h; b2 = 0.12f + 0.16f * h; g2 = beast ? 2.4f + 1.2f * h : 1.f;
        tb1 = std::tanh (b1); tb2 = std::tanh (b2);
        hp.set (true, 30.0 + (beast ? 150.0 : 110.0) * h * h, sr);                       // sıcaklıkla bas sıkılaşır
        pre.setPeak (2600.0, 0.8, (beast ? 8.0 : 6.0) * h, sr);                           // parlak ön vurgu
        const double lpF = juce::jmin (0.45 * sr, (beast ? 17000.0 : 18000.0 - 9500.0 * h) );   // burn: 18k -> 8.5k, beast: açık
        lp.set (false, lpF, sr); lp2.set (false, lpF, sr);
        // seviye eşitleme: referans sinüs (0.18 tepe, ~ -18 dBFS RMS) statik eğriden geçirilir, RMS oranı kazanç olur
        const float ref = 0.18f; double ei = 0.0, eo = 0.0;
        for (int i = 0; i < 32; ++i) { const float u = ref * std::sin (juce::MathConstants<float>::twoPi * ((float) i + 0.5f) / 32.f), y = shape (u); ei += (double) u * u; eo += (double) y * y; }
        comp = eo > 1e-9 ? (float) std::sqrt (ei / eo) * (float) std::pow (10.0, -0.5 * (beast ? 8.0 : 6.0) * h / 20.0) : 1.f;   // ön vurgunun seviye payı düşülür
    }
    float process (float x)
    {
        float y = pre.process (hp.process (x)) * drive;
        y = adaa (y + b1, x1, f1) - tb1;                    // asimetri: çift harmonikler
        if (beastC) y = adaa (y * g2 - b2, x2, f2) + tb2;   // 2. kademe: daha sert, ters asimetri
        y = lp2.process (lp.process (y)) * comp;            // 4. derece: üst bandı kes
        dcy = y - dcx + dcR * dcy; dcx = y;                 // DC bloklama (~10 Hz)
        return dcy;
    }
};