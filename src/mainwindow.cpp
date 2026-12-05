#include "mainwindow.h"

#include "common.h"
#include "pageview.h"
#include "thumbview.h"

#include <QAction>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QStyle>
#include <QToolBar>
#include <QToolButton>

#include <initializer_list>

using namespace fd;

namespace {

// Simge temada yoksa Qt'nin yerleşik simgesine, o da yoksa metne düşülür.
QIcon themed(std::initializer_list<const char *> names, QStyle *style,
             QStyle::StandardPixmap fallback = QStyle::SP_CustomBase)
{
    for (const char *n : names) {
        const QIcon icon = QIcon::fromTheme(QLatin1String(n));
        if (!icon.isNull())
            return icon;
    }
    return fallback == QStyle::SP_CustomBase ? QIcon() : style->standardIcon(fallback);
}

QAction *addButton(QToolBar *bar, const QIcon &icon, const QString &text, const QString &tip)
{
    QAction *a = bar->addAction(icon, text);
    a->setToolTip(tip);
    auto *b = qobject_cast<QToolButton *>(bar->widgetForAction(a));
    if (b) {
        b->setFocusPolicy(Qt::NoFocus);
        if (icon.isNull())
            b->setToolButtonStyle(Qt::ToolButtonTextOnly);
    }
    return a;
}

}  // namespace

MainWindow::MainWindow()
    : renderer_(new Renderer(this)), view_(new PageView), thumbs_(new ThumbView)
{
    setWindowTitle(QStringLiteral("FastDoc"));
    resize(1000, 700);
    setContextMenuPolicy(Qt::NoContextMenu);

    // --- araç çubuğu ---
    QToolBar *bar = addToolBar(QStringLiteral("FastDoc"));
    bar->setMovable(false);
    bar->setFloatable(false);
    bar->setIconSize(QSize(24, 24));
    QStyle *st = style();

    sideAct_ = addButton(bar, themed({"view-list-symbolic", "view-sidetree", "view-list-details", "view-list"}, st),
                         QStringLiteral("☰"), QStringLiteral("Sayfa listesi (F9)"));
    sideAct_->setCheckable(true);
    sideAct_->setChecked(true);
    QAction *openAct = addButton(bar, themed({"document-open-symbolic", "document-open"}, st, QStyle::SP_DialogOpenButton),
                                 QStringLiteral("Aç"), QStringLiteral("PDF aç (Ctrl+O)"));

    prevAct_ = addButton(bar, themed({"go-previous-symbolic", "go-previous"}, st, QStyle::SP_ArrowBack),
                         QStringLiteral("◀"), QStringLiteral("Önceki sayfa"));
    pageEntry_ = new QLineEdit;
    pageEntry_->setAlignment(Qt::AlignCenter);
    pageEntry_->setMaxLength(6);
    pageEntry_->setFixedWidth(pageEntry_->fontMetrics().horizontalAdvance(QStringLiteral("00000")) + 16);
    bar->addWidget(pageEntry_);
    totalLabel_ = new QLabel(QStringLiteral("/ 0"));
    totalLabel_->setContentsMargins(4, 0, 4, 0);
    bar->addWidget(totalLabel_);
    nextAct_ = addButton(bar, themed({"go-next-symbolic", "go-next"}, st, QStyle::SP_ArrowForward),
                         QStringLiteral("▶"), QStringLiteral("Sonraki sayfa"));

    auto *spacer = new QWidget;
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    bar->addWidget(spacer);

    QAction *zoomOut = addButton(bar, themed({"zoom-out-symbolic", "zoom-out"}, st), QStringLiteral("−"),
                                 QStringLiteral("Uzaklaştır (-)"));
    zoomLabel_ = new QLabel(QStringLiteral("100%"));
    zoomLabel_->setAlignment(Qt::AlignCenter);
    zoomLabel_->setMinimumWidth(zoomLabel_->fontMetrics().horizontalAdvance(QStringLiteral("0000%")));
    bar->addWidget(zoomLabel_);
    QAction *zoomIn = addButton(bar, themed({"zoom-in-symbolic", "zoom-in"}, st), QStringLiteral("+"),
                                QStringLiteral("Yakınlaştır (+)"));
    QAction *fit = addButton(bar, themed({"zoom-fit-best-symbolic", "zoom-fit-best", "zoom-fit-width"}, st),
                             QStringLiteral("↔"), QStringLiteral("Genişliğe sığdır (0)"));

    // --- gövde: sol sayfa listesi + sayfa alanı ---
    auto *central = new QWidget;
    auto *lay = new QHBoxLayout(central);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);
    auto *sep = new QFrame;
    sep->setFrameShape(QFrame::VLine);
    sep->setFrameShadow(QFrame::Plain);
    sep->setStyleSheet(QStringLiteral("color: #c8c8cc"));
    lay->addWidget(thumbs_);
    lay->addWidget(sep);
    lay->addWidget(view_, 1);
    setCentralWidget(central);
    view_->setThumbSource(thumbs_);
    view_->setFocus();

    reqTimer_.setSingleShot(true);
    reqTimer_.setInterval(0);
    connect(&reqTimer_, &QTimer::timeout, this, &MainWindow::sendRequests);

    connect(sideAct_, &QAction::toggled, this, [this, sep](bool on) {
        thumbs_->setVisible(on);
        sep->setVisible(on);
        scheduleRequests();
    });
    connect(openAct, &QAction::triggered, this, &MainWindow::openDialog);
    connect(prevAct_, &QAction::triggered, this, [this] { view_->gotoPage(view_->current() - 1); });
    connect(nextAct_, &QAction::triggered, this, [this] { view_->gotoPage(view_->current() + 1); });
    connect(zoomOut, &QAction::triggered, this, [this] { zoomBy(1 / ZoomStep); });
    connect(zoomIn, &QAction::triggered, this, [this] { zoomBy(ZoomStep); });
    connect(fit, &QAction::triggered, view_, &PageView::fitWidth);
    connect(pageEntry_, &QLineEdit::returnPressed, this, [this] {
        bool ok = false;
        const int n = pageEntry_->text().trimmed().toInt(&ok);
        if (ok)
            view_->gotoPage(n - 1);
        else
            onPage(view_->current());
        view_->setFocus();
    });

    connect(view_, &PageView::pageChanged, this, &MainWindow::onPage);
    connect(view_, &PageView::zoomChanged, this,
            [this](double z) { zoomLabel_->setText(QStringLiteral("%1%").arg(qRound(z * 100))); });
    connect(view_, &PageView::needsChanged, this, &MainWindow::scheduleRequests);
    connect(thumbs_, &ThumbView::picked, view_, &PageView::gotoPage);
    connect(thumbs_, &ThumbView::needsChanged, this, &MainWindow::scheduleRequests);

    connect(renderer_, &Renderer::opened, this, &MainWindow::onOpened);
    connect(renderer_, &Renderer::failed, this, [this](int id, const QString &msg) {
        if (id != pendingId_)
            return;
        pendingId_ = 0;
        QMessageBox::critical(this, QStringLiteral("PDF açılamadı"), msg);
    });
    connect(renderer_, &Renderer::rendered, this, [this](int id, const RenderReq &req, const QImage &img) {
        if (id != shownId_)
            return;  // başka bir belgeye ait eski sonuç
        if (req.kind == RenderReq::Thumb)
            thumbs_->addImage(req, img);
        else
            view_->addResult(req, img);
    });

    onPage(0);
}

void MainWindow::openFile(const QString &path)
{
    pendingPath_ = QFileInfo(path).absoluteFilePath();
    pendingId_ = ++nextId_;
    renderer_->open(pendingPath_, pendingId_);
}

void MainWindow::openDialog()
{
    const QString dir = pendingPath_.isEmpty() ? QDir::homePath() : QFileInfo(pendingPath_).absolutePath();
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("PDF aç"), dir,
                                                      QStringLiteral("PDF (*.pdf *.PDF)"));
    if (!path.isEmpty())
        openFile(path);
}

void MainWindow::onOpened(int id, const QVector<QSizeF> &sizes)
{
    if (id != pendingId_)
        return;  // bu arada başka bir dosya istendi
    pendingId_ = 0;
    shownId_ = id;
    setWindowTitle(QFileInfo(pendingPath_).fileName());
    view_->setDocument(sizes);
    thumbs_->setDocument(sizes);
    totalLabel_->setText(QStringLiteral("/ %1").arg(sizes.size()));
    view_->fitWidth();
    view_->gotoPage(0);
    sendRequests();  // ilk sayfayı beklemeden iste
}

void MainWindow::onPage(int n)
{
    const int total = view_->pageCount();
    if (!pageEntry_->hasFocus())
        pageEntry_->setText(total ? QString::number(n + 1) : QString());
    prevAct_->setEnabled(total > 0 && n > 0);
    nextAct_->setEnabled(total > 0 && n < total - 1);
    thumbs_->setCurrent(n);
}

void MainWindow::scheduleRequests()
{
    if (!reqTimer_.isActive())
        reqTimer_.start();
}

void MainWindow::sendRequests()
{
    reqTimer_.stop();
    if (!shownId_)
        return;
    // Sıra = öncelik: görünen sayfalar, görünen küçük resimler, sonra önden hazırlık.
    QVector<RenderReq> now, ahead;
    view_->collect(now, ahead);
    thumbs_->collect(now);
    now += ahead;
    renderer_->request(shownId_, now);
}

void MainWindow::zoomBy(double f) { view_->setZoom(view_->zoom() * f); }

void MainWindow::keyPressEvent(QKeyEvent *e)
{
    if (pageEntry_->hasFocus()) {
        QMainWindow::keyPressEvent(e);
        return;
    }
    const int k = e->key();
    const int cur = view_->current();
    if ((e->modifiers() & Qt::ControlModifier) && k == Qt::Key_O)
        openDialog();
    else if (k == Qt::Key_F9)
        sideAct_->toggle();
    else if (k == Qt::Key_Plus || k == Qt::Key_Equal)
        zoomBy(ZoomStep);
    else if (k == Qt::Key_Minus)
        zoomBy(1 / ZoomStep);
    else if (k == Qt::Key_0)
        view_->fitWidth();
    else if (k == Qt::Key_PageDown || k == Qt::Key_Right)
        view_->gotoPage(cur + 1);
    else if (k == Qt::Key_PageUp || k == Qt::Key_Left)
        view_->gotoPage(cur - 1);
    else if (k == Qt::Key_Home)
        view_->gotoPage(0);
    else if (k == Qt::Key_End)
        view_->gotoPage(view_->pageCount() - 1);
    else if (k == Qt::Key_Down)
        view_->scrollLines(60);
    else if (k == Qt::Key_Up)
        view_->scrollLines(-60);
    else if (k == Qt::Key_Space)
        view_->scrollScreen();
    else
        QMainWindow::keyPressEvent(e);
}
