#pragma once
#include <vector>
#include <algorithm>

// Disk önbelleği yönetimi (Shared.h'ta Settings'ten sonra eklenir): yaş sınırı (cacheDays) + boyut sınırı (cacheMB).
inline juce::Array<juce::File> cacheFiles() { return cacheDir().findChildFiles (juce::File::findFiles, false, "*.mdc"); }

inline juce::int64 cacheBytes()
{
    juce::int64 n = 0;
    for (auto& f : cacheFiles()) n += f.getSize();
    return n;
}

inline void cacheClear() { for (auto& f : cacheFiles()) f.deleteFile(); }

// keep: şu an yazılan / yüklenen dosya hiç silinmez. Önce cacheDays'ten eskiler, sonra toplam cacheMB'yi aşıyorsa en eski dokunulandan başlayarak silinir.
inline void cachePrune (const juce::File& keep)
{
    const auto& s = Settings::get();
    const auto lim = juce::Time::getCurrentTime() - juce::RelativeTime::days (s.cacheDays.load());
    struct E { juce::File f; juce::Time t; juce::int64 n; };
    std::vector<E> v;
    juce::int64 total = 0;
    for (auto& f : cacheFiles())
    {
        const auto t = f.getLastModificationTime();
        if (f != keep && t < lim) { f.deleteFile(); continue; }
        v.push_back ({ f, t, f.getSize() });
        total += v.back().n;
    }
    const juce::int64 cap = (juce::int64) s.cacheMB.load() * 1024 * 1024;
    std::sort (v.begin(), v.end(), [] (const E& a, const E& b) { return a.t < b.t; });
    for (auto& e : v)
    {
        if (total <= cap) break;
        if (e.f != keep && e.f.deleteFile()) total -= e.n;
    }
}
