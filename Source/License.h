#pragma once
#include <juce_cryptography/juce_cryptography.h>
#include "Shared.h"

// Lisans: maadenci.com/api/license/activate RSA-2048 (SHA-256, PKCS#1 v1.5) imzalı bir payload döner; eklenti gömülü genel anahtarla doğrular.
// Payload: k = anahtar özeti, m = makine, n = bu isteğin nonce'u (eski yanıt tekrar oynatılamaz), now = sunucu saati, exp = 0 kalıcı / bitiş (unix sn), grace = çevrimdışı sn.
// Çevrimdışı çalışma: payload.now + grace'e (süreli lisansta en fazla exp'e) kadar. Sonra kilit, internet gelince otomatik doğrular.
// Saat geri alma: görülen en yüksek zaman (seen) diske yazılır; sistem saati ondan 5 dk'dan fazla gerideyse kilit, sunucudan doğrulanınca açılır.
// shortcut: yerel dosya (seen) gömülü tuzla korunur, eklentiyi tersine mühendislikle aşabilen biri saat kontrolünü atlatır; sunucu doğrulaması yine de zorunlu kalır.
class LicenseManager : private juce::Thread
{
public:
    LicenseManager() : juce::Thread ("MadenciLicense")
    {
        auto id = juce::SystemStats::getUniqueDeviceID();
        if (id.isEmpty()) id = juce::SystemStats::getComputerName();
        machine = juce::SHA256 (("madenci-machine|" + id).toUTF8()).toHexString();
        // Deneme tekrarını zorlaştırmak için bağımsız donanım parçaları: sunucu bunlardan herhangi biri daha önce görüldüyse denemeyi reddeder
        using F = juce::SystemStats::MachineIdFlags;
        for (auto f : { F::uniqueId, F::legacyUniqueId, F::fileSystemId })
            for (const auto& s : juce::SystemStats::getMachineIdentifiers (f))
                if (s.isNotEmpty()) parts.addIfNotAlreadyThere (juce::SHA256 ((juce::String ("madenci-part|") + s).toUTF8()).toHexString());
        file = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Madenci/license.dat");
        load();
        evaluate (nowSec());
        startThread();
    }
    ~LicenseManager() override { stopThread (9000); }

    bool allowed() const noexcept { return ok.load (std::memory_order_relaxed); }   // audio thread'den güvenli
    juce::String machineId() const { return machine; }
    juce::String message() const { const juce::ScopedLock l (lock); return msg; }
    // Ayarlar paneli için: -1 = ömür boyu, >= 0 = bitişe kalan saniye
    juce::int64 remainingSec() const noexcept
    {
        const auto e = expPub.load();
        return e <= 0 ? -1 : juce::jmax<juce::int64> (0, e - (nowSec() - skewPub.load()));
    }
    void activate (const juce::String& key) { { const juce::ScopedLock l (lock); pending = key.trim(); } notify(); }

private:
    // PRIVATE_KEY'in karşılığı genel anahtar (n, e = 65537). Değiştirirsen Worker'daki LICENSE_SIGN_KEY de değişmeli.
    static constexpr const char* kN = "c874a840cba5160168e65e35af2015020e123a000132c19db0b19b08f78002db881aecb7b78141838a8f1bd4b0760d81e89b0557fb58a6cb6af092b731271beecabc1418956259005dda790044eaa4c889a0075ef43f08c566fea17a89ba56a7030b8adbe0113535efcf3d184e69fe4f956341397e12358b1c3f9221958227a6e1b9b06ef0e25f95820fb611dea9dcf6832c4299605ee816b68577ccdc0ed3ae8f958202220e50a0ec25bbd7ca0b6e94ad6a37bc707134d4220df439a296a2bb061b102d8aba7a4111b537783cb1ec2db5719f52ff30b47cef5f36376a80c78325239ff3b0b599fe7fe2f4712b28fe8d072e3e1b2cd1fc336855a2a135819029";
    static constexpr const char* kUrl = "https://maadenci.com/api/license/activate";
    static constexpr juce::int64 kTol = 300, kRefresh = 6 * 3600;

    struct Lic { juce::String key, payload, sig; juce::int64 seen = 0, skew = 0; };

    juce::CriticalSection lock;
    juce::String machine, msg, pending, note;
    juce::StringArray parts;
    juce::File file;
    std::atomic<bool> ok { false };
    std::atomic<juce::int64> expPub { 0 }, skewPub { 0 };   // remainingSec() için (evaluate yayınlar)
    Lic lic;
    juce::int64 exp = 0, at = 0, grace = 0, savedSeen = -1;
    juce::int64 lastTry = -1000000000, lastSaved = -1000000000;   // ms, monoton: saat geri alınsa da bekleme süreleri şaşmaz
    bool needOnline = false;

    static juce::int64 nowSec() { return juce::Time::currentTimeMillis() / 1000; }
    static juce::int64 mono() { return (juce::int64) juce::Time::getMillisecondCounterHiRes(); }
    static juce::String norm (const juce::String& k) { return k.length() <= 19 ? k.toUpperCase() : k; }   // Worker ile aynı
    static juce::String tag (const juce::String& k) { return juce::SHA256 (k.toUTF8()).toHexString().substring (0, 16); }

    static bool verify (const juce::String& text, const juce::String& sigHex)
    {
        juce::BigInteger n, s;
        n.parseString (kN, 16);
        s.parseString (sigHex, 16);
        if (sigHex.length() != 512 || s >= n) return false;
        s.exponentModulo (juce::BigInteger (65537), n);
        // EMSA-PKCS1-v1_5: 0001 FF.. 00 DigestInfo(SHA-256) hash  (256 bayt, tam eşleşme)
        const auto want = "0001" + juce::String::repeatedString ("ff", 202) + "003031300d060960864801650304020105000420"
                          + juce::SHA256 (text.toUTF8()).toHexString();
        return s.toString (16, 512) == want;
    }

    juce::String mac (const juce::String& body) const { return juce::SHA256 (("madenci-lic-v1|" + machine + "|" + body).toUTF8()).toHexString(); }

    // lic.payload imzalı, bu makine ve anahtar için mi? Alanları okur.
    bool adopt()
    {
        const auto p = juce::JSON::parse (lic.payload);
        if (! verify (lic.payload, lic.sig) || p["m"].toString() != machine || p["k"].toString() != tag (lic.key)) return false;
        at = (juce::int64) p["now"]; exp = (juce::int64) p["exp"]; grace = (juce::int64) p["grace"];
        return at > 0 && grace > 0;
    }

    void load()
    {
        juce::StringArray f;
        f.addLines (file.loadFileAsString());
        if (f.size() < 6 || mac (f.joinIntoString ("\n", 0, 5)) != f[5]) return;
        lic = { f[0], f[1], f[2], f[3].getLargeIntValue(), f[4].getLargeIntValue() };
        if (! adopt()) lic = {};
        savedSeen = lic.seen;
    }

    void save()
    {
        lastSaved = mono(); savedSeen = lic.seen;
        if (lic.payload.isEmpty()) { file.deleteFile(); return; }
        const auto body = lic.key + "\n" + lic.payload + "\n" + lic.sig + "\n" + juce::String (lic.seen) + "\n" + juce::String (lic.skew);
        file.getParentDirectory().createDirectory();
        file.replaceWithText (body + "\n" + mac (body));
    }

    void evaluate (juce::int64 now)
    {
        expPub = lic.payload.isNotEmpty() ? exp : 0; skewPub = lic.skew;
        juce::String m = TR ("Lisans anahtarını gir.");
        bool good = false;
        if (lic.payload.isNotEmpty())
        {
            const auto est = now - lic.skew;   // sunucu saatine göre tahmini şimdi
            needOnline = true;
            if (est < lic.seen - kTol) m = TR ("Sistem saati geri alınmış. Lisansı doğrulamak için internete bağlan.");
            else
            {
                lic.seen = juce::jmax (lic.seen, est);
                if (exp > 0 && est >= exp) m = TR ("Lisans süresi doldu.");
                else if (est >= at + grace) m = TR ("Çevrimdışı süre doldu. Lisansı doğrulamak için internete bağlan.");
                else { good = true; needOnline = false; }
            }
        }
        const juce::ScopedLock l (lock);
        msg = good ? juce::String() : (note.isEmpty() ? m : m + "\n" + note);
        ok = good;
    }

    // Sunucuya sor: yeni anahtar (fresh) ya da kayıtlı anahtarın yenilenmesi
    void contact (juce::String key, bool fresh)
    {
        key = norm (key);
        lastTry = mono();
        note = fresh ? TR ("Doğrulanıyor...") : juce::String();
        if (fresh) evaluate (nowSec());
        note = {};

        const auto nonce = juce::Uuid().toString();
        auto* o = new juce::DynamicObject();
        o->setProperty ("key", key); o->setProperty ("machine", machine); o->setProperty ("nonce", nonce);
        o->setProperty ("parts", juce::var (parts));
        int code = 0;
        std::unique_ptr<juce::InputStream> in (juce::URL (kUrl).withPOSTData (juce::JSON::toString (juce::var (o), true)).createInputStream (
            juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inPostData)
                .withExtraHeaders ("Content-Type: application/json\r\n").withConnectionTimeoutMs (6000).withStatusCode (&code)));
        const auto r = (in != nullptr && code == 200) ? juce::JSON::parse (in->readEntireStreamAsString()) : juce::var();
        const auto st = r["status"].toString();

        if (st == "valid")
        {
            const auto payload = r["payload"].toString();
            const auto p = juce::JSON::parse (payload);
            const auto old = lic;
            lic = { key, payload, r["sig"].toString(), (juce::int64) p["now"], 0 };
            if (p["n"].toString() == nonce && adopt())
            {
                lic.skew = nowSec() - at;
                needOnline = false;
                save();
            }
            else { lic = old; note = TR ("Sunucu yanıtı geçersiz."); }
        }
        else if (st == "invalid" || st == "expired" || st == "limit" || st == "trial_used" || st == "update_required")
        {
            note = st == "invalid" ? TR ("Geçersiz lisans anahtarı.") : st == "expired" ? TR ("Lisans süresi doldu.")
                 : st == "update_required" ? TR ("Eklentiyi güncellemen gerekiyor.")
                 : st == "trial_used" ? TR ("Bu bilgisayarda deneme zaten kullanıldı. Tam lisans satın al.")
                 : TR ("Bu lisans zaten 2 cihazda etkin. Destek ile iletişime geç.");
            if (! fresh) { lic = {}; save(); }   // kayıtlı lisans artık geçerli değil
        }
        else note = TR ("Sunucuya ulaşılamadı.");
        evaluate (nowSec());
    }

    void run() override
    {
        while (! threadShouldExit())
        {
            juce::String key;
            { const juce::ScopedLock l (lock); key = pending; pending = {}; }
            if (key.isNotEmpty()) contact (key, true);
            else
            {
                const auto now = nowSec();
                evaluate (now);
                if (lic.payload.isNotEmpty() && (needOnline || now - lic.skew - at > kRefresh) && mono() - lastTry >= (ok ? 900000 : 30000))
                    contact (lic.key, false);
            }
            if (lic.payload.isNotEmpty() && lic.seen != savedSeen && mono() - lastSaved >= 60000) save();
            wait (10000);
        }
        if (lic.payload.isNotEmpty() && lic.seen != savedSeen) save();
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LicenseManager)
};