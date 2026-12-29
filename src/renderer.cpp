#include "renderer.h"

#include <QMutexLocker>
#include <QVariant>

#include <memory>
#include <vector>

#include <poppler-qt6.h>

namespace {

std::unique_ptr<Poppler::Document> loadDocument(const QString &path) { return Poppler::Document::load(path); }

std::unique_ptr<Poppler::Page> pageAt(Poppler::Document *doc, int i) { return doc->page(i); }

bool shouldAbort(const QVariant &payload)
{
    return static_cast<const std::atomic<bool> *>(payload.value<void *>())->load(std::memory_order_relaxed);
}

QImage renderPage(Poppler::Document *doc, const RenderReq &req, std::atomic<bool> *abort)
{
    const auto page = pageAt(doc, req.page);
    if (!page)
        return {};
    const double dpi = 72.0 * req.scale;
    int x = -1, y = -1, w = -1, h = -1;
    if (req.kind == RenderReq::Region) {
        x = req.rect.x();
        y = req.rect.y();
        w = req.rect.width();
        h = req.rect.height();
    }
    QImage img = page->renderToImage(dpi, dpi, x, y, w, h, Poppler::Page::Rotate0, nullptr, nullptr, shouldAbort,
                                     QVariant::fromValue(static_cast<void *>(abort)));
    if (img.isNull())
        return img;
    // Kağıt rengi beyaz olduğundan görüntü opak; RGB32 olarak işaretlemek
    // (kopyasız) çizimde alfa karıştırmasını atlatır.
    if (img.format() == QImage::Format_ARGB32 || img.format() == QImage::Format_ARGB32_Premultiplied)
        img.reinterpretAsFormat(QImage::Format_RGB32);
    else if (img.format() != QImage::Format_RGB32)
        img = img.convertToFormat(QImage::Format_RGB32);
    return img;
}

// Yalnızca bu belgenin içindeki bir sayfaya giden bağlantılar; web adresleri vb. atlanır.
QVector<PageLink> pageLinks(Poppler::Document *doc, int i)
{
    QVector<PageLink> out;
    const auto page = pageAt(doc, i);
    if (!page)
        return out;
    const auto links = page->links();
    for (const auto &link : links) {
        if (link->linkType() != Poppler::Link::Goto)
            continue;
        const auto *go = static_cast<const Poppler::LinkGoto *>(link.get());
        const Poppler::LinkDestination dest = go->destination();
        if (go->isExternal() || dest.pageNumber() < 1 || dest.pageNumber() > doc->numPages())
            continue;
        const double top = dest.isChangeTop() ? qBound(0.0, dest.top(), 1.0) : 0.0;
        out.append({link->linkArea().normalized(), dest.pageNumber() - 1, top});
    }
    return out;
}

}  // namespace

Renderer::Renderer(QObject *parent) : QObject(parent), thread_([this] { run(); }) {}

Renderer::~Renderer()
{
    {
        QMutexLocker lock(&mutex_);
        quit_ = true;
        abort_ = true;
        wake_.wakeAll();
    }
    // QObject yıkıcısından önce beklenir: iş parçacığı artık bu nesneye
    // olay gönderemez; kuyrukta kalanları ~QObject temizler.
    thread_.join();
}

void Renderer::open(const QString &path, int docId)
{
    QMutexLocker lock(&mutex_);
    openPath_ = path;
    openId_ = docId;
    openPending_ = true;
    abort_ = true;
    wake_.wakeOne();
}

void Renderer::request(int docId, const QVector<RenderReq> &reqs)
{
    QMutexLocker lock(&mutex_);
    queue_ = reqs;
    queueId_ = docId;
    if (busy_) {
        int idx = -1;
        if (currentId_ == docId) {
            for (int i = 0; i < queue_.size(); ++i) {
                if (queue_[i].same(current_)) {
                    idx = i;
                    break;
                }
            }
        }
        bool urgentAhead = false;
        for (int i = 0; i < idx; ++i)
            urgentAhead = urgentAhead || queue_[i].prio < current_.prio;
        if (idx < 0 || urgentAhead)
            abort_ = true;      // artık gereksiz ya da önünde daha acil iş var
        else
            queue_.remove(idx);  // zaten hazırlanıyor
    }
    wake_.wakeOne();
}

void Renderer::run()
{
    std::unique_ptr<Poppler::Document> doc;
    int docId = 0;
    std::vector<bool> linksRead;  // sayfanın bağlantıları okundu mu

    for (;;) {
        QMutexLocker lock(&mutex_);
        while (!quit_ && !openPending_ && (queue_.isEmpty() || queueId_ != docId || !doc))
            wake_.wait(&mutex_);
        if (quit_)
            return;

        if (openPending_) {
            const QString path = openPath_;
            const int id = openId_;
            openPending_ = false;
            abort_ = false;
            lock.unlock();

            auto next = loadDocument(path);
            QString error;
            if (!next)
                error = QStringLiteral("Dosya açılamadı ya da geçerli bir PDF değil.");
            else if (next->isLocked())
                error = QStringLiteral("Parola korumalı PDF'ler desteklenmiyor.");
            if (!error.isEmpty()) {
                QMetaObject::invokeMethod(this, [this, id, error] { emit failed(id, error); }, Qt::QueuedConnection);
                continue;
            }
            next->setRenderBackend(Poppler::Document::SplashBackend);
            next->setRenderHint(Poppler::Document::Antialiasing);
            next->setRenderHint(Poppler::Document::TextAntialiasing);

            QVector<QSizeF> sizes(next->numPages(), QSizeF(612.0, 792.0));
            for (int i = 0; i < sizes.size(); ++i) {
                if (const auto page = pageAt(next.get(), i)) {
                    const QSizeF s = page->pageSizeF();  // nokta, sayfa dönüşü dahil
                    if (s.width() > 0 && s.height() > 0)
                        sizes[i] = s;
                }
            }
            doc = std::move(next);  // eski belge burada kapanır
            docId = id;
            linksRead.assign(size_t(sizes.size()), false);
            QMetaObject::invokeMethod(this, [this, id, sizes] { emit opened(id, sizes); }, Qt::QueuedConnection);
            continue;
        }

        const RenderReq req = queue_.takeFirst();
        current_ = req;
        currentId_ = docId;
        busy_ = true;
        abort_ = false;
        lock.unlock();

        const QImage img = renderPage(doc.get(), req, &abort_);

        lock.relock();
        busy_ = false;
        const bool aborted = abort_;
        lock.unlock();
        if (aborted || img.isNull())
            continue;
        QMetaObject::invokeMethod(this, [this, id = docId, req, img] { emit rendered(id, req, img); },
                                  Qt::QueuedConnection);
        // Görüntü gönderildikten sonra: bağlantılar sayfanın gelmesini geciktirmez.
        if (req.kind != RenderReq::Thumb && !linksRead[size_t(req.page)]) {
            linksRead[size_t(req.page)] = true;
            const QVector<PageLink> links = pageLinks(doc.get(), req.page);
            if (!links.isEmpty())
                QMetaObject::invokeMethod(this, [this, id = docId, n = req.page, links] { emit linksFound(id, n, links); },
                                          Qt::QueuedConnection);
        }
    }
}
