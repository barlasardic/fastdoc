// Sol taraftaki sayfa listesi; yalnızca görünen küçük resimleri ister/çizer.
#pragma once

#include "renderer.h"

#include <QAbstractScrollArea>
#include <QCache>

class ThumbView : public QAbstractScrollArea
{
    Q_OBJECT
public:
    explicit ThumbView(QWidget *parent = nullptr);

    void setDocument(const QVector<QSizeF> &sizes);
    void setCurrent(int n);
    void collect(QVector<RenderReq> &out) const;
    void addImage(const RenderReq &req, const QImage &img);
    const QImage *cached(int page) const { return cache_.object(page); }

signals:
    void picked(int page);
    void needsChanged();

protected:
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void scrollContentsBy(int dx, int dy) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;

private:
    void updateScrollBars();
    int firstVisible() const;
    double scaleFor(int i) const;

    QVector<QSizeF> sizes_;
    QVector<int> tops_, heights_;
    int total_ = 0, cur_ = 0;
    QPoint pressPos_;
    QCache<int, QImage> cache_;  // maliyet: KiB
};
