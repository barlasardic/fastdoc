#pragma once

#include <QColor>

#ifdef __GLIBC__
#include <malloc.h>
#endif

namespace fd {
constexpr double ZoomMin = 0.2, ZoomMax = 6.0, ZoomStep = 1.25;
constexpr int Pad = 8;            // sayfalar arası boşluk (mantıksal px)
constexpr int ThumbW = 120;       // küçük resim genişliği
constexpr int ThumbLabel = 20;    // küçük resim altındaki numara alanı
constexpr int ZoomSettleMs = 150; // yakınlaştırma durduktan sonra keskin render
constexpr qint64 MiB = 1024 * 1024;
constexpr qint64 PageCacheMin = 64 * MiB;  // en küçük sayfa önbelleği
constexpr qint64 ThumbCache = 8 * MiB;

// Büyük bitmap'ler her zaman mmap ile ayrılsın ve serbest bırakılınca
// hemen sisteme dönsün (glibc'nin dinamik eşiği onları yığında tutup
// belleği geri vermeyebiliyor). İş parçacığı başına arena sayısını da sınırla.
inline void tuneMalloc()
{
#ifdef __GLIBC__
    mallopt(M_MMAP_THRESHOLD, 512 * 1024);
    mallopt(M_ARENA_MAX, 2);
#endif
}

inline QColor pageBg() { return QColor(209, 209, 214); }
inline QColor sideBg() { return QColor(237, 237, 240); }
inline QColor accent() { return QColor(51, 128, 230); }
}  // namespace fd
