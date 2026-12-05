#include "thumbview.h"

#include "common.h"

#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QScrollBar>
#include <QScroller>
#include <QStyle>

#include <algorithm>
#include <cmath>

using namespace fd;

ThumbView::ThumbView(QWidget *parent) : QAbstractScrollArea(parent)
{
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::NoFocus);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setFixedWidth(ThumbW + 2 * Pad + style()->pixelMetric(QStyle::PM_ScrollBarExtent));
    viewport()->setAttribute(Qt::WA_OpaquePaintEvent);
    QScroller::grabGesture(viewport(), QScroller::TouchGesture);
    verticalScrollBar()->setSingleStep(40);
    cache_.setMaxCost(int(ThumbCache / 1024));
}

void ThumbView::setDocument(const QVector<QSizeF> &sizes)
{
    sizes_ = sizes;
    cache_.clear();
    cur_ = 0;
    tops_.resize(sizes.size());
    heights_.resize(sizes.size());
    int y = Pad;
    for (int i = 0; i < sizes.size(); ++i) {
        const int th = std::max(1, int(std::lround(sizes[i].height() * ThumbW / sizes[i].width())));
        tops_[i] = y;
        heights_[i] = th;
        y += th + ThumbLabel + Pad;
    }
    total_ = y;
    updateScrollBars();
    verticalScrollBar()->setValue(0);
    viewport()->update();
}

void ThumbView::updateScrollBars()
{
    const int vh = viewport()->height();
    verticalScrollBar()->setRange(0, std::max(0, total_ - vh));
    verticalScrollBar()->setPageStep(vh);
}

void ThumbView::setCurrent(int n)
{
    cur_ = n;
    if (n >= 0 && n < tops_.size()) {
        QScrollBar *vb = verticalScrollBar();
        const int v = vb->value(), vh = viewport()->height();
        const int top = tops_[n] - Pad, bottom = tops_[n] + heights_[n] + ThumbLabel + Pad;
        if (top < v || bottom > v + vh)
            vb->setValue(top - (vh - (bottom - top)) / 2);
    }
    viewport()->update();
}

int ThumbView::firstVisible() const
{
    const auto it = std::upper_bound(tops_.begin(), tops_.end(), verticalScrollBar()->value());
    return std::max(0, int(it - tops_.begin()) - 1);
}

double ThumbView::scaleFor(int i) const { return ThumbW * viewport()->devicePixelRatioF() / sizes_[i].width(); }

void ThumbView::collect(QVector<RenderReq> &out) const
{
    if (!isVisible())
        return;
    const int v = verticalScrollBar()->value(), vh = viewport()->height(), n = int(tops_.size());
    for (int i = firstVisible(); i < n && tops_[i] < v + vh; ++i) {
        const QImage *img = cache_.object(i);
        const double s = scaleFor(i);
        if (!img || std::fabs(img->width() - sizes_[i].width() * s) > 1.5)
            out.append({i, RenderReq::Thumb, RenderReq::Side, s, {}});
    }
}

void ThumbView::addImage(const RenderReq &req, const QImage &img)
{
    if (req.page >= sizes_.size())
        return;
    QImage im = img;
    im.setDevicePixelRatio(viewport()->devicePixelRatioF());
    cache_.insert(req.page, new QImage(im), int(std::max<qint64>(1, im.sizeInBytes() / 1024)));
    viewport()->update();
}

void ThumbView::paintEvent(QPaintEvent *e)
{
    QPainter p(viewport());
    p.fillRect(e->rect(), sideBg());
    if (sizes_.isEmpty())
        return;
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    QFont font = p.font();
    font.setPixelSize(11);
    p.setFont(font);
    const int v = verticalScrollBar()->value(), vh = viewport()->height(), n = int(tops_.size());
    const int x = std::max(Pad, (viewport()->width() - ThumbW) / 2);
    for (int i = firstVisible(); i < n && tops_[i] < v + vh; ++i) {
        const int th = heights_[i], y = tops_[i] - v;
        if (i == cur_)
            p.fillRect(x - 4, y - 4, ThumbW + 8, th + ThumbLabel + 8, accent());
        const QRect r(x, y, ThumbW, th);
        if (const QImage *img = cache_.object(i))
            p.drawImage(r, *img);
        else
            p.fillRect(r, Qt::white);
        p.setPen(i == cur_ ? QColor(Qt::white) : QColor(51, 51, 64));
        p.drawText(QRect(x, y + th, ThumbW, ThumbLabel), Qt::AlignCenter, QString::number(i + 1));
    }
}

void ThumbView::resizeEvent(QResizeEvent *e)
{
    QAbstractScrollArea::resizeEvent(e);
    updateScrollBars();
    emit needsChanged();
}

void ThumbView::scrollContentsBy(int dx, int dy)
{
    viewport()->scroll(dx, dy);
    emit needsChanged();
}

void ThumbView::mousePressEvent(QMouseEvent *e) { pressPos_ = e->pos(); }

void ThumbView::mouseReleaseEvent(QMouseEvent *e)
{
    // Kaydırma sürüklemesi sonunda sayfa seçme.
    if (sizes_.isEmpty() || (e->pos() - pressPos_).manhattanLength() > 12)
        return;
    const int y = verticalScrollBar()->value() + e->pos().y();
    const int i = int(std::upper_bound(tops_.begin(), tops_.end(), y) - tops_.begin()) - 1;
    if (i >= 0 && i < tops_.size())
        emit picked(i);
}
