// Arka plan render iş parçacığı.
//
// Poppler belgesi YALNIZCA bu iş parçacığında açılır ve kullanılır; arayüz
// iş parçacığı Poppler'a hiç dokunmaz. Böylece aynı belge nesnesinin
// eşzamanlı kullanımı hiç oluşmaz.
//
// İstek kuyruğu her request() çağrısında baştan değiştirilir: eski
// istekler birikmez. Çalışan render artık istenmiyorsa ya da önünde daha
// öncelikli bir istek varsa Poppler'ın iptal geri çağrısıyla kesilir.
#pragma once

#include <QImage>
#include <QMutex>
#include <QObject>
#include <QRect>
#include <QSizeF>
#include <QString>
#include <QVector>
#include <QWaitCondition>

#include <atomic>
#include <thread>

struct RenderReq {
    enum Kind { Full, Region, Thumb };
    enum Prio { Visible = 0, Side = 1, Ahead = 2 };  // küçük = daha önemli

    int page = 0;
    Kind kind = Full;
    Prio prio = Visible;
    double scale = 1.0;  // PDF noktası başına cihaz pikseli
    QRect rect;          // Region: 'scale' ölçeğinde cihaz pikseli olarak alan

    bool same(const RenderReq &o) const
    {
        return page == o.page && kind == o.kind && rect == o.rect && qAbs(scale - o.scale) < 1e-9;
    }
};

// Belge içi bağlantı (ör. içindekiler satırı). Koordinatlar sayfanın oranı (0..1).
struct PageLink {
    QRectF area;
    int page;    // hedef sayfa (0'dan başlar)
    double top;  // hedefin sayfadaki yüksekliği
};

class Renderer : public QObject
{
    Q_OBJECT
public:
    explicit Renderer(QObject *parent = nullptr);
    ~Renderer() override;

    // Yeni belgeyi açar. Başarısız olursa eski belge kullanılmaya devam eder.
    void open(const QString &path, int docId);
    // Bekleyen isteklerin yerine bu listeyi koyar (sıra = öncelik).
    void request(int docId, const QVector<RenderReq> &reqs);

signals:
    void opened(int docId, const QVector<QSizeF> &sizes);
    void failed(int docId, const QString &message);
    void rendered(int docId, const RenderReq &req, const QImage &image);
    // Sayfa ilk kez hazırlandığında, içinde bağlantı varsa bir kez gönderilir.
    void linksFound(int docId, int page, const QVector<PageLink> &links);

private:
    void run();

    QMutex mutex_;
    QWaitCondition wake_;
    QString openPath_;
    int openId_ = 0;
    bool openPending_ = false;
    QVector<RenderReq> queue_;
    int queueId_ = 0;
    RenderReq current_;
    int currentId_ = 0;
    bool busy_ = false;
    bool quit_ = false;
    std::atomic<bool> abort_{false};
    std::thread thread_;  // en son kurulmalı: run() üyeleri kullanır
};
