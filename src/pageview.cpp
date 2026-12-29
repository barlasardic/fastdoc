#include "pageview.h"

#include "common.h"
#include "thumbview.h"

#include <QCursor>
#include <QGestureEvent>
#include <QLineF>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPinchGesture>
#include <QPolygonF>
#include <QScrollBar>
#include <QScroller>
#include <QStyle>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

using namespace fd;

namespace {
bool near(double a, double b) { return std::fabs(a - b) <= 1e-3 * b; }

// Çizginin, c merkezli r yarıçaplı dairenin dışında kalan parçaları.
QVector<QVector<QPointF>> cutCircle(const QVector<QPointF> &pts, QPointF c, double r)
{
    const auto inside = [&](QPointF p) { return QLineF(p, c).length() <= r; };
    QVector<QVector<QPointF>> out;
    QVector<QPointF> cur;
    if (!inside(pts.first()))
        cur.append(pts.first());
    for (int i = 1; i < pts.size(); ++i) {
        const QPointF a = pts[i - 1], d = pts[i] - a, m = a - c;
        // |m + t*d| = r denkleminin kökleri: parçanın daireye girdiği ve çıktığı yer
        const double A = QPointF::dotProduct(d, d), B = QPointF::dotProduct(m, d);
        const double disc = B * B - A * (QPointF::dotProduct(m, m) - r * r);
        if (A <= 0)
            continue;
        const double q = disc > 0 ? std::sqrt(disc) : 0, t0 = (-B - q) / A, t1 = (-B + q) / A;
        if (disc <= 0 || t1 <= 0 || t0 >= 1) {
            if (cur.isEmpty())
                cur.append(a);
            cur.append(pts[i]);
            continue;
        }
        if (t0 > 0 && !cur.isEmpty())
            cur.append(a + t0 * d);
        if (!cur.isEmpty())
            out.append(cur);
        cur.clear();
        if (t1 < 1)
            cur = {a + t1 * d, pts[i]};
    }
    if (!cur.isEmpty())
        out.append(cur);
    return out;
}

double pathLength(const QVector<QPointF> &pts)
{
    double len = 0;
    for (int i = 1; i < pts.size(); ++i)
        len += QLineF(pts[i - 1], pts[i]).length();
    return len;
}

// Silginin sildiği alanı gösteren daire imleç
QCursor eraserCursor(double dpr)
{
    const int size = 2 * EraserRadius + 3;
    QPixmap pm(QSize(size, size) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor(90, 90, 90), 1.2));
    p.setBrush(QColor(255, 255, 255, 150));
    p.drawEllipse(QPointF(size / 2.0, size / 2.0), EraserRadius, EraserRadius);
    p.end();
    return QCursor(pm, size / 2, size / 2);
}
}  // namespace

PageView::PageView(QWidget *parent) : QAbstractScrollArea(parent)
{
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::StrongFocus);
    viewport()->setAttribute(Qt::WA_OpaquePaintEvent);
    viewport()->grabGesture(Qt::PinchGesture);
    viewport()->setMouseTracking(true);  // bağlantı üstünde el imleci

    setupTouchScroll(viewport());

    verticalScrollBar()->setSingleStep(40);
    horizontalScrollBar()->setSingleStep(40);

    settle_.setSingleShot(true);
    settle_.setInterval(ZoomSettleMs);
    connect(&settle_, &QTimer::timeout, this, [this] {
        viewport()->update();
        emit needsChanged();
    });
    updateBudget();
}

void PageView::setDocument(const QVector<QSizeF> &sizes)
{
    sizes_ = sizes;
    cache_.clear();
    links_.clear();
    ink_.clear();
    inkPage_ = -1;
    pressed_ = false;
    zoom_ = 1.0;
    layout();
    jump_ = true;
    updateScrollBars();
    horizontalScrollBar()->setValue(0);
    verticalScrollBar()->setValue(0);
    jump_ = false;
    setCurrent(0);
    emit zoomChanged(zoom_);
    viewport()->update();
}

void PageView::layout()
{
    tops_.resize(sizes_.size());
    double y = Pad, maxPts = 0;
    for (int i = 0; i < sizes_.size(); ++i) {
        tops_[i] = y;
        y += sizes_[i].height() * zoom_ + Pad;
        maxPts = std::max(maxPts, sizes_[i].width());
    }
    totalH_ = y;
    maxw_ = maxPts * zoom_;
}

QSize PageView::contentSize() const
{
    if (sizes_.isEmpty())
        return {0, 0};
    return {int(maxw_) + 2 * Pad, int(std::ceil(totalH_))};
}

void PageView::updateScrollBars()
{
    const QSize c = contentSize(), v = viewport()->size();
    horizontalScrollBar()->setRange(0, std::max(0, c.width() - v.width()));
    horizontalScrollBar()->setPageStep(v.width());
    verticalScrollBar()->setRange(0, std::max(0, c.height() - v.height()));
    verticalScrollBar()->setPageStep(v.height());
}

void PageView::updateBudget()
{
    // Önbellek, ekranı birkaç kez dolduracak kadar; tek bir tam sayfa en
    // fazla bunun üçte biri. Daha büyük sayfalarda yalnızca görünen alan
    // (ve kenar payı) hazırlanır; dev bitmap üretilmez.
    const double d = dpr();
    const qint64 vp = qint64(viewport()->width() * d) * qint64(viewport()->height() * d) * 4;
    const qint64 budget = std::max(PageCacheMin, 4 * vp);
    fullMax_ = std::max<qint64>(16 * MiB, budget / 3);
    cache_.setMaxCost(int(budget / 1024));
}

double PageView::dpr() const { return viewport()->devicePixelRatioF(); }

QRectF PageView::pageRect(int i) const
{
    const int vw = viewport()->width();
    const double xoff = std::max(0, (vw - int(maxw_) - 2 * Pad) / 2) - horizontalScrollBar()->value();
    const double w = sizes_[i].width() * zoom_, h = sizes_[i].height() * zoom_;
    return {std::round(xoff + Pad + (maxw_ - w) / 2), std::round(tops_[i] - verticalScrollBar()->value()), w, h};
}

int PageView::firstVisible() const
{
    const auto it = std::upper_bound(tops_.begin(), tops_.end(), double(verticalScrollBar()->value()));
    return std::max(0, int(it - tops_.begin()) - 1);
}

void PageView::gotoPage(int n)
{
    if (sizes_.isEmpty())
        return;
    n = std::max(0, std::min(n, int(sizes_.size()) - 1));
    jump_ = true;
    verticalScrollBar()->setValue(qRound(tops_[n] - Pad));
    jump_ = false;
    setCurrent(n);
}

int PageView::pageOffset() const
{
    if (sizes_.isEmpty())
        return 0;
    return qRound((verticalScrollBar()->value() - (tops_[cur_] - Pad)) * 10000 / (sizes_[cur_].height() * zoom_));
}

void PageView::restore(int page, int offset)
{
    gotoPage(page);  // dosya kısaldıysa son sayfaya sınırlar
    if (sizes_.isEmpty() || cur_ != page)
        return;
    jump_ = true;
    verticalScrollBar()->setValue(qRound(tops_[cur_] - Pad + offset / 10000.0 * sizes_[cur_].height() * zoom_));
    jump_ = false;
}

void PageView::setCurrent(int n)
{
    cur_ = n;
    emit pageChanged(n);
}

void PageView::updateCurrent()
{
    if (sizes_.isEmpty())
        return;
    const QScrollBar *vb = verticalScrollBar();
    const int v = vb->value(), vh = viewport()->height();
    int n;
    if (v <= 0)
        n = 0;
    else if (v >= vb->maximum() - 1)
        n = int(sizes_.size()) - 1;
    else
        n = std::max(0, int(std::upper_bound(tops_.begin(), tops_.end(), v + vh / 2.0) - tops_.begin()) - 1);
    if (n != cur_)
        setCurrent(n);
}

void PageView::setZoom(double z, QPointF anchor)
{
    z = std::max(ZoomMin, std::min(ZoomMax, z));
    if (sizes_.isEmpty() || std::fabs(z - zoom_) < 1e-6)
        return;
    const QSize vp = viewport()->size();
    const double ax = anchor.x() < 0 ? vp.width() / 2.0 : anchor.x();
    const double ay = anchor.y() < 0 ? vp.height() / 2.0 : anchor.y();
    QSize c = contentSize();
    const double fx = (horizontalScrollBar()->value() + ax - std::max(0, (vp.width() - c.width()) / 2)) / std::max(c.width(), 1);
    const double fy = (verticalScrollBar()->value() + ay) / std::max(c.height(), 1);

    zoom_ = z;
    layout();  // önbellek silinmez: eski görüntüler ölçeklenip geçici olarak çizilir
    c = contentSize();
    jump_ = true;
    updateScrollBars();
    horizontalScrollBar()->setValue(qRound(fx * c.width() + std::max(0, (vp.width() - c.width()) / 2) - ax));
    verticalScrollBar()->setValue(qRound(fy * c.height() - ay));
    jump_ = false;

    settle_.start();  // hareket durunca uygun çözünürlükte yeniden hazırla
    viewport()->update();
    emit zoomChanged(zoom_);
    updateCurrent();
    emit needsChanged();
}

void PageView::fitWidth()
{
    if (sizes_.isEmpty())
        return;
    // Dikey çubuğun payını her zaman ayır (genişliğe sığdırınca çubuk çıkacak).
    const QScrollBar *vb = verticalScrollBar();
    const int bar = vb->isVisibleTo(this) ? 0 : style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, vb);
    double maxPts = 0;
    for (const QSizeF &s : sizes_)
        maxPts = std::max(maxPts, s.width());
    setZoom((viewport()->width() - bar - 2 * Pad) / maxPts);
}

void PageView::scrollLines(int dy) { verticalScrollBar()->setValue(verticalScrollBar()->value() + dy); }

void PageView::scrollScreen() { scrollLines(int(viewport()->height() * 0.9)); }

PageView::Need PageView::need(int i, double s) const
{
    const QSize fs(int(std::ceil(sizes_[i].width() * s)), int(std::ceil(sizes_[i].height() * s)));
    const qint64 bytes = 4LL * fs.width() * fs.height();
    return {bytes <= fullMax_, bytes, fs};
}

QRect PageView::visibleDeviceRect(int i, double s) const
{
    const QRectF r = pageRect(i);
    QRectF vis = r.intersected(QRectF(viewport()->rect()));
    if (vis.isEmpty())
        return {};
    vis.translate(-r.topLeft());
    const double f = s / zoom_;
    const QRect d = QRectF(vis.x() * f, vis.y() * f, vis.width() * f, vis.height() * f).toAlignedRect();
    return d & QRect(QPoint(0, 0), need(i, s).fullSize);
}

QRect PageView::topDeviceRect(int i, double s) const
{
    // Henüz görünmeyen sayfanın, ona geçildiğinde görünecek üst kısmı.
    const QRectF r = pageRect(i);
    double x0 = std::max(r.left(), 0.0), x1 = std::min(r.right(), double(viewport()->width()));
    if (x1 <= x0) {
        x0 = r.left();
        x1 = r.right();
    }
    const double f = s / zoom_;
    const QRectF vis(x0 - r.left(), 0, x1 - x0, std::min(double(viewport()->height()), r.height()));
    const QRect d = QRectF(vis.x() * f, vis.y() * f, vis.width() * f, vis.height() * f).toAlignedRect();
    return d & QRect(QPoint(0, 0), need(i, s).fullSize);
}

void PageView::want(int i, bool visible, QVector<RenderReq> &now, QVector<RenderReq> &ahead)
{
    const double s = targetScale();
    const Need nd = need(i, s);
    const Tile *f = tile(i, RenderReq::Full);
    const Tile *g = tile(i, RenderReq::Region);
    // Yakınlaştırma sürerken eldeki görüntü (ölçeklenmiş) yeterli.
    if (visible && settle_.isActive() && (f || g))
        return;
    const bool fExact = f && near(f->scale, s);
    QVector<RenderReq> &list = visible ? now : ahead;
    const RenderReq::Prio prio = visible ? RenderReq::Visible : RenderReq::Ahead;

    if (nd.full) {
        if (!fExact)
            list.append({i, RenderReq::Full, prio, s, {}});
        return;
    }
    if (fExact)
        return;
    const QRect vis = visible ? visibleDeviceRect(i, s) : topDeviceRect(i, s);
    if (vis.isEmpty())
        return;
    if (!(g && near(g->scale, s) && g->rect.contains(vis))) {
        const double d = dpr();
        const int mx = int(viewport()->width() * d / 8), my = int(viewport()->height() * d / 4);
        const QRect r = vis.adjusted(-mx, -my, mx, my) & QRect(QPoint(0, 0), nd.fullSize);
        list.append({i, RenderReq::Region, prio, s, r});
    }
    // Kaydırırken boş görünmesin diye bütün sayfanın düşük çözünürlüklü hâli.
    if (!f)
        ahead.append({i, RenderReq::Full, RenderReq::Ahead, s * std::sqrt(double(fullMax_) / nd.bytes), {}});
}

void PageView::collect(QVector<RenderReq> &now, QVector<RenderReq> &ahead)
{
    if (sizes_.isEmpty())
        return;
    const int v = verticalScrollBar()->value(), vh = viewport()->height(), n = int(sizes_.size());
    int last = -1;
    for (int i = firstVisible(); i < n && tops_[i] < v + vh; ++i) {
        want(i, true, now, ahead);
        last = i;
    }
    // Sonraki sayfa, düşük öncelikle.
    if (!settle_.isActive() && last + 1 < n)
        want(last + 1, false, now, ahead);
}

bool PageView::settled()
{
    if (sizes_.isEmpty())
        return true;
    if (settle_.isActive())
        return false;
    QVector<RenderReq> now, ahead;
    const int v = verticalScrollBar()->value(), vh = viewport()->height(), n = int(sizes_.size());
    for (int i = firstVisible(); i < n && tops_[i] < v + vh; ++i)
        want(i, true, now, ahead);
    return now.isEmpty();
}

void PageView::addResult(const RenderReq &req, const QImage &img)
{
    if (req.page >= sizes_.size())
        return;
    const double s = targetScale();
    if (const Tile *old = tile(req.page, req.kind)) {
        // Arada zoom değiştiyse, hedefe daha yakın olan görüntüyü tut.
        if (std::fabs(std::log(old->scale / s)) + 1e-9 < std::fabs(std::log(req.scale / s)))
            return;
    }
    QImage im = img;
    im.setDevicePixelRatio(dpr());
    const int cost = int(std::max<qint64>(1, im.sizeInBytes() / 1024));
    cache_.insert(key(req.page, req.kind), new Tile{im, req.scale, req.rect}, cost);
    viewport()->update();
}

void PageView::paintEvent(QPaintEvent *e)
{
    QPainter p(viewport());
    p.fillRect(e->rect(), pageBg());
    if (sizes_.isEmpty())
        return;
    const double s = targetScale(), d = dpr();
    // Yakınlaştırma hareketi sürerken hızlı (yumuşatmasız) ölçekleme.
    p.setRenderHint(QPainter::SmoothPixmapTransform, !settle_.isActive());

    const auto draw = [&](const QRectF &page, const Tile &t) {
        const double f = zoom_ / t.scale;  // cihaz pikseli (t.scale) -> mantıksal
        const QRectF dst = t.rect.isNull()
                               ? page
                               : QRectF(page.x() + t.rect.x() * f, page.y() + t.rect.y() * f, t.rect.width() * f,
                                        t.rect.height() * f);
        if (near(t.scale, s) && t.img.devicePixelRatio() == d)
            p.drawImage(dst.topLeft(), t.img);  // birebir: doğrudan kopyalama
        else
            p.drawImage(dst, t.img);
    };

    const QRectF clip(e->rect());
    const int v = verticalScrollBar()->value(), vh = viewport()->height(), n = int(sizes_.size());
    for (int i = firstVisible(); i < n && tops_[i] < v + vh; ++i) {
        const QRectF r = pageRect(i);
        if (!r.intersects(clip))
            continue;
        const Tile *f = tile(i, RenderReq::Full);
        const Tile *g = tile(i, RenderReq::Region);
        const bool gCovers = g && near(g->scale, s) && g->rect.contains(visibleDeviceRect(i, s));
        if (f && !gCovers) {
            draw(r, *f);
        } else if (!gCovers) {
            p.fillRect(r, Qt::white);
            if (const QImage *t = thumbs_ ? thumbs_->cached(i) : nullptr)
                p.drawImage(r, *t);  // hazırlanırken bulanık önizleme
        }
        if (g) {
            p.save();
            p.setClipRect(r);
            draw(r, *g);
            p.restore();
        }
        paintInk(p, i, r, clip);
    }
}

void PageView::paintInk(QPainter &p, int i, const QRectF &page, const QRectF &clip) const
{
    const auto it = ink_.constFind(i);
    if (it == ink_.constEnd())
        return;
    p.save();
    p.setClipRect(page);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(Qt::black, PenWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.translate(page.topLeft());
    p.scale(zoom_, zoom_);
    const QRectF visible((clip.topLeft() - page.topLeft()) / zoom_, clip.size() / zoom_);
    for (const Stroke &s : *it) {
        if (!s.box.intersects(visible))
            continue;
        if (s.pts.size() == 1)
            p.drawPoint(s.pts.first());
        else
            p.drawPolyline(s.pts.constData(), int(s.pts.size()));
    }
    p.restore();
}

int PageView::pageAt(QPointF pos) const
{
    const int vh = viewport()->height(), v = verticalScrollBar()->value(), n = int(sizes_.size());
    for (int i = firstVisible(); i < n && tops_[i] < v + vh; ++i)
        if (pageRect(i).contains(pos))
            return i;
    return -1;
}

const PageLink *PageView::linkAt(QPointF pos) const
{
    const int i = pageAt(pos);
    const auto it = links_.constFind(i);
    if (i < 0 || it == links_.constEnd())
        return nullptr;
    // Parmak küçük bir numarayı tam tutturamayabilir: en yakın bağlantı.
    const QRectF r = pageRect(i);
    const PageLink *best = nullptr;
    double bestDist = LinkSlop;
    for (const PageLink &l : *it) {
        const QRectF a(r.x() + l.area.x() * r.width(), r.y() + l.area.y() * r.height(), l.area.width() * r.width(),
                       l.area.height() * r.height());
        const QPointF q(qBound(a.left(), pos.x(), a.right()), qBound(a.top(), pos.y(), a.bottom()));
        const double d = QLineF(pos, q).length();
        if (d < bestDist) {
            bestDist = d;
            best = &l;
        }
    }
    return best;
}

void PageView::setTool(Tool t)
{
    if (t == tool_)
        return;
    if (t == NoTool)
        setupTouchScroll(viewport());
    else if (tool_ == NoTool)
        QScroller::ungrabGesture(viewport());
    tool_ = t;
    inkPage_ = -1;
    pressed_ = false;
    if (t == Eraser)
        viewport()->setCursor(eraserCursor(dpr()));
    else
        viewport()->setCursor(t == Pen ? Qt::CrossCursor : Qt::ArrowCursor);
}

void PageView::addInk(QPointF pos)
{
    const QRectF r = pageRect(inkPage_);
    Stroke &s = ink_[inkPage_].last();
    const QPointF pt = (pos - r.topLeft()) / zoom_;
    const QPointF from = s.pts.isEmpty() ? pt : s.pts.last();
    if (!s.pts.isEmpty() && QLineF(from, pt).length() * zoom_ < 1)
        return;
    s.pts.append(pt);
    const QRectF seg = QRectF(from, pt).normalized().adjusted(-PenWidth, -PenWidth, PenWidth, PenWidth);
    s.box |= seg;
    // Yalnızca yeni parçanın çevresini çiz.
    viewport()->update(QRectF(r.topLeft() + seg.topLeft() * zoom_, seg.size() * zoom_).toAlignedRect().adjusted(-1, -1, 1, 1));
}

void PageView::dropStroke(int page, int index)
{
    const QRectF r = pageRect(page);
    QVector<Stroke> &list = ink_[page];
    const QRectF box = list[index].box;
    list.removeAt(index);
    if (list.isEmpty())
        ink_.remove(page);
    viewport()->update(QRectF(r.topLeft() + box.topLeft() * zoom_, box.size() * zoom_).toAlignedRect().adjusted(-1, -1, 1, 1));
}

void PageView::eraseTo(QPointF pos)
{
    // Hızlı harekette arada silinmemiş yer kalmasın diye yol boyunca sık adımlarla ilerle.
    const QLineF path(pressPos_, pos);
    const int steps = std::max(1, int(std::ceil(path.length() * 3 / EraserRadius)));
    const double reach = EraserRadius / zoom_ + PenWidth / 2;
    for (int k = 1; k <= steps; ++k) {
        const QPointF at = path.pointAt(double(k) / steps);
        const int page = pageAt(at);
        const auto it = ink_.find(page);
        if (it == ink_.end())
            continue;
        const QPointF c = (at - pageRect(page).topLeft()) / zoom_;
        const QRectF area(c - QPointF(reach, reach), QSizeF(2 * reach, 2 * reach));
        QVector<Stroke> pieces;
        bool changed = false;
        for (int i = int(it->size()) - 1; i >= 0; --i) {
            if (!it->at(i).box.intersects(area))
                continue;
            const QVector<QPointF> pts = it->at(i).pts;
            const auto rest = cutCircle(pts, c, reach);
            if (rest.size() == 1 && rest.first() == pts)
                continue;  // yakınından geçti
            changed = true;
            it->removeAt(i);
            for (const QVector<QPointF> &r : rest) {
                if (pathLength(r) < PenWidth)
                    continue;  // silgi tozu gibi noktalar kalmasın
                const QRectF b = QPolygonF(r).boundingRect();
                pieces.append({r, b.adjusted(-PenWidth, -PenWidth, PenWidth, PenWidth)});
            }
        }
        if (!changed)
            continue;
        *it += pieces;
        if (it->isEmpty())
            ink_.erase(it);
        const double m = reach + 2 * PenWidth;  // atılan kısa parçalar dahil
        viewport()->update(QRectF(at - QPointF(m, m) * zoom_, QSizeF(2 * m, 2 * m) * zoom_).toAlignedRect());
    }
    pressPos_ = pos;
}

void PageView::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton || sizes_.isEmpty())
        return;
    const QPointF pos = e->position();
    pressPos_ = pos;
    if (tool_ == Pen) {
        inkPage_ = pageAt(pos);
        if (inkPage_ >= 0) {
            ink_[inkPage_].append(Stroke());
            addInk(pos);
        }
        return;
    }
    pressed_ = true;
    if (tool_ == Eraser)
        eraseTo(pos);
}

void PageView::mouseMoveEvent(QMouseEvent *e)
{
    const QPointF pos = e->position();
    if (tool_ == Pen) {
        if (inkPage_ >= 0)
            addInk(pos);
    } else if (tool_ == Eraser) {
        if (pressed_)
            eraseTo(pos);
    } else {
        if (pressed_ && (pos - pressPos_).manhattanLength() > TapSlop)
            pressed_ = false;  // kaydırma ya da sürükleme
        viewport()->setCursor(linkAt(pos) ? Qt::PointingHandCursor : Qt::ArrowCursor);
    }
}

void PageView::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton)
        return;
    const bool tap = pressed_ && tool_ == NoTool && (e->position() - pressPos_).manhattanLength() <= TapSlop;
    pressed_ = false;
    inkPage_ = -1;
    if (!tap)
        return;
    if (const PageLink *l = linkAt(e->position())) {
        viewport()->setCursor(Qt::ArrowCursor);
        restore(l->page, qRound(l->top * 10000));
    }
}

void PageView::resizeEvent(QResizeEvent *e)
{
    QAbstractScrollArea::resizeEvent(e);
    updateBudget();
    updateScrollBars();
    updateCurrent();
    emit needsChanged();
}

void PageView::scrollContentsBy(int dx, int dy)
{
    viewport()->scroll(dx, dy);  // mevcut pikselleri kaydır, yalnızca açılan şeridi çiz
    if (!jump_)
        updateCurrent();
    emit needsChanged();
}

void PageView::wheelEvent(QWheelEvent *e)
{
    if (!(e->modifiers() & Qt::ControlModifier)) {
        QAbstractScrollArea::wheelEvent(e);
        return;
    }
    const QPointF pos = e->position();
    wheelAcc_ += e->angleDelta().y();
    for (; wheelAcc_ >= 120; wheelAcc_ -= 120)
        setZoom(zoom_ * ZoomStep, pos);
    for (; wheelAcc_ <= -120; wheelAcc_ += 120)
        setZoom(zoom_ / ZoomStep, pos);
    e->accept();
}

void PageView::keyPressEvent(QKeyEvent *e)
{
    e->ignore();  // kısayolları ana pencere işler
}

bool PageView::viewportEvent(QEvent *e)
{
    if (e->type() == QEvent::Gesture) {
        auto *ge = static_cast<QGestureEvent *>(e);
        if (auto *pinch = static_cast<QPinchGesture *>(ge->gesture(Qt::PinchGesture))) {
            if (pinch->state() == Qt::GestureStarted) {
                pinchBase_ = zoom_;
                QScroller::scroller(viewport())->stop();
                // İlk parmak çizmeye başlamış olabilir: iki parmak yakınlaştırmadır.
                pressed_ = false;
                if (inkPage_ >= 0)
                    dropStroke(inkPage_, int(ink_[inkPage_].size()) - 1);
                inkPage_ = -1;
            }
            if (pinch->changeFlags() & QPinchGesture::ScaleFactorChanged) {
                const QPointF c = viewport()->mapFromGlobal(pinch->centerPoint().toPoint());
                setZoom(pinchBase_ * pinch->totalScaleFactor(), c);
            }
            ge->accept(pinch);
            return true;
        }
    }
    return QAbstractScrollArea::viewportEvent(e);
}
