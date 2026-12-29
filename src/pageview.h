// Sayfaları alt alta, kesintisiz gösteren görünüm. Kendisi hiç render
// etmez: hangi görüntülere ihtiyaç olduğunu collect() ile bildirir, gelen
// sonuçları addResult() ile bayt sınırlı LRU önbelleğe koyar.
#pragma once

#include "renderer.h"

#include <QAbstractScrollArea>
#include <QCache>
#include <QHash>
#include <QTimer>

class ThumbView;

class PageView : public QAbstractScrollArea
{
    Q_OBJECT
public:
    enum Tool { NoTool, Pen, Eraser };

    explicit PageView(QWidget *parent = nullptr);

    void setDocument(const QVector<QSizeF> &sizes);
    void setThumbSource(const ThumbView *thumbs) { thumbs_ = thumbs; }
    int pageCount() const { return int(sizes_.size()); }
    int current() const { return cur_; }
    double zoom() const { return zoom_; }

    void gotoPage(int n);
    // Ekranın üst kenarının geçerli sayfanın başına uzaklığı, sayfa yüksekliğinin
    // on binde biri olarak: zoom ve pencere boyutundan bağımsız (eksi olabilir).
    int pageOffset() const;
    void restore(int page, int offset);
    void setZoom(double z, QPointF anchor = QPointF(-1, -1));
    void fitWidth();
    void scrollLines(int dy);
    void scrollScreen();
    // Kalem/silgi seçiliyken tek parmak kaydırmaz, çizer ya da siler.
    // Çizimler yalnızca bellektedir; PDF dosyası değişmez.
    void setTool(Tool t);

    // Görünen sayfalar için gerekenler 'now'a, önceden hazırlanacaklar 'ahead'e eklenir.
    void collect(QVector<RenderReq> &now, QVector<RenderReq> &ahead);
    void addResult(const RenderReq &req, const QImage &img);
    void addLinks(int page, const QVector<PageLink> &links) { links_.insert(page, links); }
    // Görünen bütün sayfalar doğru çözünürlükte hazır mı? (ölçüm için)
    bool settled();

signals:
    void pageChanged(int n);
    void zoomChanged(double z);
    void needsChanged();

protected:
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void scrollContentsBy(int dx, int dy) override;
    void wheelEvent(QWheelEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    bool viewportEvent(QEvent *e) override;

private:
    struct Tile {
        QImage img;
        double scale;
        QRect rect;  // Region: cihaz pikseli (scale ölçeğinde)
    };
    struct Need {
        bool full;       // tam sayfa mı, alan mı
        qint64 bytes;    // tam sayfa bitmap boyutu
        QSize fullSize;  // tam sayfa cihaz pikseli
    };

    struct Stroke {
        QVector<QPointF> pts;  // PDF noktası: zoom'dan bağımsız
        QRectF box;            // kalem kalınlığı dahil
    };

    void layout();
    void updateScrollBars();
    void updateCurrent();
    void setCurrent(int n);
    void updateBudget();
    QSize contentSize() const;
    QRectF pageRect(int i) const;  // viewport koordinatı (mantıksal)
    int firstVisible() const;
    int pageAt(QPointF pos) const;  // viewport konumundaki sayfa; yoksa -1
    const PageLink *linkAt(QPointF pos) const;
    void addInk(QPointF pos);
    void eraseTo(QPointF pos);
    void dropStroke(int page, int index);
    void paintInk(QPainter &p, int i, const QRectF &page, const QRectF &clip) const;
    double dpr() const;
    double targetScale() const { return zoom_ * dpr(); }
    Need need(int i, double s) const;
    QRect visibleDeviceRect(int i, double s) const;
    QRect topDeviceRect(int i, double s) const;
    void want(int i, bool visible, QVector<RenderReq> &now, QVector<RenderReq> &ahead);
    Tile *tile(int i, RenderReq::Kind k) { return cache_.object(key(i, k)); }
    static quint64 key(int i, RenderReq::Kind k) { return quint64(i) * 2 + (k == RenderReq::Region); }

    QVector<QSizeF> sizes_;
    QVector<double> tops_;
    double zoom_ = 1.0, maxw_ = 0, totalH_ = 0;
    int cur_ = 0;
    bool jump_ = false;
    qint64 fullMax_ = 0;
    QCache<quint64, Tile> cache_;  // maliyet: KiB
    QTimer settle_;
    double pinchBase_ = 1.0;
    int wheelAcc_ = 0;
    const ThumbView *thumbs_ = nullptr;
    QHash<int, QVector<PageLink>> links_;
    QHash<int, QVector<Stroke>> ink_;
    Tool tool_ = NoTool;
    int inkPage_ = -1;      // süren çizginin sayfası
    bool pressed_ = false;  // tıklama ya da silme sürüyor
    QPointF pressPos_;      // tıklamanın başı; silgide son konum
};
