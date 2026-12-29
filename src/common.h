#pragma once

#include <QColor>
#include <QScroller>
#include <QWidget>

#ifdef __GLIBC__
#include <malloc.h>
#endif

namespace fd {
constexpr double ZoomMin = 0.2, ZoomMax = 6.0, ZoomStep = 1.25;
constexpr int Pad = 8;            // sayfalar arası boşluk (mantıksal px)
constexpr int ThumbW = 120;       // küçük resim genişliği
constexpr int ThumbLabel = 20;    // küçük resim altındaki numara alanı
constexpr int ZoomSettleMs = 150; // yakınlaştırma durduktan sonra keskin render
constexpr int SaveDelayMs = 3000;  // sayfa değişince kalınan yeri kaydetme gecikmesi (elektrik kesilirse diye)
constexpr int RecentMax = 50;      // kalınan yeri hatırlanan belge sayısı
constexpr double PenWidth = 1.6;    // kalem kalınlığı (PDF noktası; sayfayla birlikte büyür)
constexpr int EraserRadius = 10;    // silgi yarıçapı (mantıksal px)
constexpr int LinkSlop = 8;         // bağlantının bu kadar yakınına dokunmak da sayılır (mantıksal px)
constexpr int TapSlop = 12;         // bundan fazla oynayan dokunuş tıklama değil, kaydırmadır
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

// Dokunmatik ekranda parmakla sürükleyerek kaydırma. Parmak kalkınca kaydırma
// durur: Qt'nin kinetik "fırlatma"sı kapalı (akıllı tahtada bırakırken oluşan
// küçük titreme bile fırlatma sayılıp sayfa kaymaya devam ediyordu).
// Fare sürüklemesi kaydırmaz. Kenarda esneme yok.
inline void setupTouchScroll(QWidget *viewport)
{
    QScroller::grabGesture(viewport, QScroller::TouchGesture);
    QScroller *sc = QScroller::scroller(viewport);
    QScrollerProperties sp = sc->scrollerProperties();
    const QVariant off = QVariant::fromValue(QScrollerProperties::OvershootAlwaysOff);
    sp.setScrollMetric(QScrollerProperties::HorizontalOvershootPolicy, off);
    sp.setScrollMetric(QScrollerProperties::VerticalOvershootPolicy, off);
    sp.setScrollMetric(QScrollerProperties::MaximumVelocity, 0.0);
    sp.setScrollMetric(QScrollerProperties::MinimumVelocity, 1000.0);  // hiçbir bırakış fırlatma sayılmaz
    sc->setScrollerProperties(sp);
}

inline QColor pageBg() { return QColor(209, 209, 214); }
inline QColor sideBg() { return QColor(237, 237, 240); }
inline QColor accent() { return QColor(51, 128, 230); }
}  // namespace fd
