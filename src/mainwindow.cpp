#include "mainwindow.h"

#include "common.h"
#include "pageview.h"
#include "thumbview.h"

#include <QAction>
#include <QActionGroup>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QScrollBar>
#include <QSettings>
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

// Kalem ve silgi simgeleri burada çizilir: silgi çoğu simge temasında yok.
QIcon toolIcon(bool eraser, const QWidget *w)
{
    const double d = w->devicePixelRatioF();
    QPixmap pm(QSize(24, 24) * d);
    pm.setDevicePixelRatio(d);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor ink = w->palette().color(QPalette::ButtonText);
    p.setPen(QPen(ink, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    if (eraser)
        p.drawLine(QPointF(10, 21), QPointF(21, 21));
    p.translate(12, 12);
    p.rotate(45);
    if (eraser) {
        p.drawRoundedRect(QRectF(-4, -9, 8, 17), 1.5, 1.5);
        p.fillRect(QRectF(-4, 2, 8, 6), ink);
    } else {
        p.drawPolygon(QPolygonF({{-2.5, -10}, {2.5, -10}, {2.5, 5}, {0, 11}, {-2.5, 5}}));
        p.setBrush(ink);
        p.drawPolygon(QPolygonF({{-1.2, 8}, {1.2, 8}, {0, 11}}));
    }
    return QIcon(pm);
}

// Kalınan yerler: en yeni başta, her öğe "sayfa konum yol".
const QString RecentKey = QStringLiteral("recent");

bool isEntryFor(const QString &entry, const QString &path) { return entry.section(QLatin1Char(' '), 2) == path; }

}  // namespace

MainWindow::MainWindow(const QString &stateFile)
    : renderer_(new Renderer(this)), view_(new PageView), thumbs_(new ThumbView), stateFile_(stateFile)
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

    bar->addSeparator();
    penAct_ = addButton(bar, toolIcon(false, this), QStringLiteral("Kalem"), QStringLiteral("Kalem (K)"));
    eraserAct_ = addButton(bar, toolIcon(true, this), QStringLiteral("Silgi"), QStringLiteral("Silgi (S)"));
    auto *tools = new QActionGroup(this);
    tools->setExclusionPolicy(QActionGroup::ExclusionPolicy::ExclusiveOptional);  // yeniden basınca bırakılır
    for (QAction *a : {penAct_, eraserAct_}) {
        a->setCheckable(true);
        tools->addAction(a);
    }
    connect(tools, &QActionGroup::triggered, this, [this] {
        view_->setTool(penAct_->isChecked() ? PageView::Pen : eraserAct_->isChecked() ? PageView::Eraser : PageView::NoTool);
    });

    auto *spacer = new QWidget;
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    bar->addWidget(spacer);

    updateAct_ = addButton(bar, {}, QString(), QStringLiteral("Nasıl güncelleneceğini göster"));
    bar->widgetForAction(updateAct_)->setStyleSheet(
        QStringLiteral("QToolButton { color: white; background: #3380e6; border: none; border-radius: 4px; padding: 4px 8px; }"));
    updateAct_->setVisible(false);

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
    auto *lay = new QGridLayout(central);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);
    auto *sep = new QFrame;
    sep->setFrameShape(QFrame::VLine);
    sep->setFrameShadow(QFrame::Plain);
    sep->setStyleSheet(QStringLiteral("color: #c8c8cc"));
    lay->addWidget(thumbs_, 0, 0);
    lay->addWidget(sep, 0, 1);
    lay->addWidget(view_, 0, 2);
    lay->setColumnStretch(2, 1);
    setCentralWidget(central);
    view_->setThumbSource(thumbs_);
    view_->setFocus();

    reqTimer_.setSingleShot(true);
    reqTimer_.setInterval(0);
    connect(&reqTimer_, &QTimer::timeout, this, &MainWindow::sendRequests);
    saveTimer_.setSingleShot(true);
    saveTimer_.setInterval(SaveDelayMs);
    connect(&saveTimer_, &QTimer::timeout, this, &MainWindow::savePosition);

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
    connect(renderer_, &Renderer::linksFound, this, [this](int id, int page, const QVector<PageLink> &links) {
        if (id == shownId_)
            view_->addLinks(page, links);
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
    savePosition();  // önceki belgede kalınan yer
    pendingId_ = 0;
    shownId_ = id;
    shownPath_ = pendingPath_;
    if (recent_) {
        recent_->hide();
        recent_->deleteLater();
        recent_ = nullptr;
        view_->setFocus();
    }
    setWindowTitle(QFileInfo(pendingPath_).fileName());
    view_->setDocument(sizes);
    thumbs_->setDocument(sizes);
    totalLabel_->setText(QStringLiteral("/ %1").arg(sizes.size()));
    view_->fitWidth();
    restorePosition();
    sendRequests();  // görünen sayfayı beklemeden iste
}

void MainWindow::onPage(int n)
{
    const int total = view_->pageCount();
    if (!pageEntry_->hasFocus())
        pageEntry_->setText(total ? QString::number(n + 1) : QString());
    prevAct_->setEnabled(total > 0 && n > 0);
    nextAct_->setEnabled(total > 0 && n < total - 1);
    thumbs_->setCurrent(n);
    if (!shownPath_.isEmpty())
        saveTimer_.start();
}

void MainWindow::savePosition()
{
    saveTimer_.stop();
    if (stateFile_.isEmpty() || shownPath_.isEmpty())
        return;
    // Dosya yalnızca burada ve açılışta okunur; liste bellekte tutulmaz.
    QSettings s(stateFile_, QSettings::IniFormat);
    const QStringList old = readRecent();
    QStringList list{QStringLiteral("%1 %2 ").arg(view_->current()).arg(view_->pageOffset()) + shownPath_};
    for (const QString &entry : old)
        if (list.size() < RecentMax && !isEntryFor(entry, shownPath_))
            list.append(entry);
    if (list != old)
        s.setValue(RecentKey, list);
}

void MainWindow::restorePosition()
{
    int page = 0, offset = 0;
    const QStringList entries = readRecent();
    for (const QString &entry : entries) {
        if (isEntryFor(entry, shownPath_)) {
            page = entry.section(QLatin1Char(' '), 0, 0).toInt();
            offset = entry.section(QLatin1Char(' '), 1, 1).toInt();
            break;
        }
    }
    view_->restore(page, offset);
}

QStringList MainWindow::readRecent() const
{
    if (stateFile_.isEmpty())
        return {};
    return QSettings(stateFile_, QSettings::IniFormat).value(RecentKey).toStringList();
}

void MainWindow::showRecent()
{
    auto *list = new QListWidget;
    const QStringList entries = readRecent();
    for (const QString &entry : entries) {
        const QString path = entry.section(QLatin1Char(' '), 2);
        const QFileInfo fi(path);
        if (path.isEmpty() || !fi.isFile())
            continue;  // silinmiş ya da takılı olmayan bellekte
        QString dir = fi.absolutePath();
        if (dir == QDir::homePath() || dir.startsWith(QDir::homePath() + QLatin1Char('/')))
            dir.replace(0, QDir::homePath().size(), QLatin1Char('~'));
        auto *item = new QListWidgetItem(fi.fileName() + QLatin1Char('\n') + dir, list);
        item->setData(Qt::UserRole, path);
    }
    if (!list->count()) {
        delete list;
        return;
    }
    auto *title = new QListWidgetItem(QStringLiteral("Son açılanlar"));
    title->setFlags(Qt::NoItemFlags);
    list->insertItem(0, title);

    QFont font = list->font();
    font.setPointSizeF(font.pointSizeF() * 1.2);  // parmakla seçilecek kadar büyük satırlar
    list->setFont(font);
    list->setSpacing(6);
    list->setFrameShape(QFrame::NoFrame);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setupTouchScroll(list->viewport());

    // Sayfa alanının üstüne serilir; alttaki görünüm gerçek boyutunu korur.
    static_cast<QGridLayout *>(centralWidget()->layout())->addWidget(list, 0, 0, 1, 3);
    list->raise();
    list->setFocus();
    recent_ = list;

    // Parmakla kaydırma, bırakıldığı satırı açmasın.
    connect(list, &QListWidget::itemPressed, this,
            [list] { list->setProperty("pressedAt", list->verticalScrollBar()->value()); });
    connect(list, &QListWidget::itemClicked, this, [this, list](const QListWidgetItem *item) {
        if (qAbs(list->verticalScrollBar()->value() - list->property("pressedAt").toInt()) <= 12)
            openRecent(item);
    });
}

void MainWindow::showUpdate(const QString &version)
{
    updateAct_->setText(QStringLiteral("Yeni sürüm: %1").arg(version));
    updateAct_->setVisible(true);
    updateAct_->disconnect(this);
    connect(updateAct_, &QAction::triggered, this, [this, version] {
        // Ev klasörüne kurulu değilse sistem paketidir (.deb).
        const bool user = QCoreApplication::applicationFilePath().startsWith(QDir::homePath() + QLatin1Char('/'));
        QMessageBox box(QMessageBox::Information, QStringLiteral("Yeni sürüm"),
                        QStringLiteral("FastDoc %1 çıktı (sizdeki: %2).").arg(version, QStringLiteral(FASTDOC_VERSION)),
                        QMessageBox::Ok, this);
        box.setInformativeText(user ? QStringLiteral("Güncellemek için uçbirimde şunu çalıştırın:\n\nfastdoc --update")
                                    : QStringLiteral("Güncellemek için yeni .deb paketini kurun:\n\n"
                                                     "github.com/barlasardic/fastdoc/releases"));
        box.setTextInteractionFlags(Qt::TextSelectableByMouse);
        box.exec();
    });
}

void MainWindow::openRecent(const QListWidgetItem *item)
{
    const QString path = item ? item->data(Qt::UserRole).toString() : QString();
    if (!path.isEmpty())
        openFile(path);
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    savePosition();
    QMainWindow::closeEvent(e);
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
    else if (recent_ && (k == Qt::Key_Return || k == Qt::Key_Enter))
        openRecent(recent_->currentItem());
    else if (k == Qt::Key_F9)
        sideAct_->toggle();
    else if (k == Qt::Key_K)
        penAct_->trigger();
    else if (k == Qt::Key_S)
        eraserAct_->trigger();
    else if (k == Qt::Key_Escape && penAct_->isChecked())
        penAct_->trigger();
    else if (k == Qt::Key_Escape && eraserAct_->isChecked())
        eraserAct_->trigger();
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
