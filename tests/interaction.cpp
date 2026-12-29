// Kalem, silgi ve belge içi bağlantılar: gerçek pencereye fare/dokunma olayı
// gönderip sonucu çizilen piksellerden ve geçerli sayfadan kontrol eder.
#include "common.h"
#include "mainwindow.h"
#include "pageview.h"
#include "update.h"

#include <QAction>
#include <QApplication>
#include <QFile>
#include <QProcess>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QTest>

class Interaction : public QObject
{
    Q_OBJECT
    MainWindow *w_ = nullptr;
    PageView *v_ = nullptr;
    QPointingDevice *touch_ = nullptr;

    static QPoint at(double x, double y, double zoom, QPoint origin)  // PDF noktası (sol üstten)
    {
        return origin + QPoint(qRound(x * zoom), qRound(y * zoom));
    }
    QPoint pt(double x, double y) const  // ilk sayfada; yatay kaydırma yokken
    {
        const double pw = 595 * v_->zoom();
        const int x0 = std::max(0, (v_->viewport()->width() - int(pw) - 2 * fd::Pad) / 2) + fd::Pad;
        return at(x, y, v_->zoom(), QPoint(x0, fd::Pad - v_->verticalScrollBar()->value()));
    }
    // Belirtilen alandaki koyu piksel sayısı
    int dark(QRect r) const
    {
        const QImage im = v_->viewport()->grab(r).toImage();
        int n = 0;
        for (int y = 0; y < im.height(); ++y)
            for (int x = 0; x < im.width(); ++x)
                n += qGray(im.pixel(x, y)) < 100;
        return n;
    }
    QRect box() const { return QRect(pt(90, 380), pt(310, 430)); }
    void drag(QPoint a, QPoint b)
    {
        QTest::mousePress(v_->viewport(), Qt::LeftButton, {}, a);
        for (int i = 1; i <= 10; ++i)
            QTest::mouseMove(v_->viewport(), a + (b - a) * i / 10);
        QTest::mouseRelease(v_->viewport(), Qt::LeftButton, {}, b);
    }
    void touchDrag(QPoint a, QPoint b)
    {
        QTest::touchEvent(v_->viewport(), touch_).press(0, a);
        for (int i = 1; i <= 10; ++i) {
            QTest::qWait(10);
            QTest::touchEvent(v_->viewport(), touch_).move(0, a + (b - a) * i / 10);
        }
        QTest::touchEvent(v_->viewport(), touch_).release(0, b);
        QTest::qWait(30);
    }

private slots:
    void initTestCase() { touch_ = QTest::createTouchDevice(); }
    void init()
    {
        w_ = new MainWindow;
        w_->show();
        QVERIFY(QTest::qWaitForWindowExposed(w_));
        v_ = w_->view();
        w_->openFile(QStringLiteral(TEST_DIR "/links.pdf"));
        QTRY_COMPARE(v_->pageCount(), 6);
        QTRY_VERIFY(v_->settled());
        QTest::qWait(50);  // bağlantılar görüntüden hemen sonra gelir
    }
    void cleanup() { delete w_; }

    void linkJumps()
    {
        QTest::mouseClick(v_->viewport(), Qt::LeftButton, {}, pt(100, 137));
        QCOMPARE(v_->current(), 2);
        QVERIFY(qAbs(v_->pageOffset()) < 30);  // piksele yuvarlanır
    }
    void namedLinkJumpsInsidePage()
    {
        QTest::mouseClick(v_->viewport(), Qt::LeftButton, {}, pt(100, 177));
        QCOMPARE(v_->current(), 4);
        QVERIFY2(qAbs(v_->pageOffset() - 5000) < 30, qPrintable(QString::number(v_->pageOffset())));
    }
    void webLinkAndEmptyAreaDoNothing()
    {
        QTest::mouseClick(v_->viewport(), Qt::LeftButton, {}, pt(100, 217));
        QTest::mouseClick(v_->viewport(), Qt::LeftButton, {}, pt(400, 137));
        QCOMPARE(v_->current(), 0);
        QCOMPARE(v_->verticalScrollBar()->value(), 0);
    }
    void dragOverLinkDoesNotJump()
    {
        drag(pt(100, 137), pt(250, 137));
        QCOMPARE(v_->current(), 0);
    }
    void touchTapsLinkAndScrolls()
    {
        touchDrag(pt(300, 400), pt(300, 300));
        QVERIFY(v_->verticalScrollBar()->value() > 0);
        QCOMPARE(v_->current(), 0);
        v_->gotoPage(0);
        QTest::qWait(50);
        QTest::touchEvent(v_->viewport(), touch_).press(0, pt(100, 137));
        QTest::touchEvent(v_->viewport(), touch_).release(0, pt(100, 137));
        QTRY_COMPARE(v_->current(), 2);
    }
    void penDrawsAndEraserErases()
    {
        QCOMPARE(dark(box()), 0);
        QTest::keyClick(v_, Qt::Key_K);
        drag(pt(100, 400), pt(300, 400));
        drag(pt(100, 420), pt(300, 420));
        const int two = dark(box());
        QVERIFY(two > 300);
        // Kalem açıkken bağlantı üstüne basmak sayfa değiştirmez.
        QTest::mouseClick(v_->viewport(), Qt::LeftButton, {}, pt(100, 137));
        QCOMPARE(v_->current(), 0);
        // Yakınlaşınca çizgi sayfadaki yerinde kalır.
        const double z = v_->zoom();
        v_->setZoom(0.8);
        QVERIFY(dark(box()) > 100);
        v_->setZoom(z);
        v_->verticalScrollBar()->setValue(0);
        // Tek adımlık hızlı hareket de yol boyunca siler.
        QTest::keyClick(v_, Qt::Key_S);
        QTest::mousePress(v_->viewport(), Qt::LeftButton, {}, pt(200, 340));
        QTest::mouseMove(v_->viewport(), pt(200, 404));
        QTest::mouseRelease(v_->viewport(), Qt::LeftButton, {}, pt(200, 404));
        // Gerçek silgi gibi: değdiği yer silinir, aynı çizginin iki yanı ve alttaki çizgi kalır.
        QCOMPARE(dark(QRect(pt(196, 395), pt(204, 405))), 0);
        QVERIFY(dark(QRect(pt(100, 395), pt(180, 405))) > 50);
        QVERIFY(dark(QRect(pt(220, 395), pt(300, 405))) > 50);
        QVERIFY(dark(QRect(pt(196, 415), pt(204, 425))) > 5);
        QVERIFY(dark(box()) < two);
        // Çizgi boyunca ovalayınca geriye nokta bile kalmaz.
        drag(pt(90, 400), pt(310, 400));
        drag(pt(90, 420), pt(310, 420));
        QCOMPARE(dark(box()), 0);
        // Esc bırakır: bağlantılar yeniden çalışır.
        QTest::keyClick(v_, Qt::Key_Escape);
        QTest::mouseClick(v_->viewport(), Qt::LeftButton, {}, pt(100, 137));
        QCOMPARE(v_->current(), 2);
    }
    void touchDrawsInsteadOfScrolling()
    {
        QTest::keyClick(v_, Qt::Key_K);
        touchDrag(pt(100, 400), pt(300, 400));
        touchDrag(pt(150, 425), pt(150, 385));
        QCOMPARE(v_->verticalScrollBar()->value(), 0);
        QVERIFY(dark(box()) > 100);
        QTest::keyClick(v_, Qt::Key_K);  // kapatınca parmak yeniden kaydırır
        touchDrag(pt(300, 400), pt(300, 300));
        QVERIFY(v_->verticalScrollBar()->value() > 0);
    }
    void pinchInPenModeLeavesNoInk()
    {
        QTest::keyClick(v_, Qt::Key_K);
        const double z = v_->zoom();
        const QPoint a = pt(180, 400), b = pt(220, 400);
        QTest::touchEvent(v_->viewport(), touch_).press(0, a);
        QTest::touchEvent(v_->viewport(), touch_).stationary(0).press(1, b);
        for (int i = 1; i <= 10; ++i) {
            QTest::qWait(10);
            QTest::touchEvent(v_->viewport(), touch_).move(0, a - QPoint(6 * i, 0)).move(1, b + QPoint(6 * i, 0));
        }
        QTest::touchEvent(v_->viewport(), touch_).release(0, a - QPoint(60, 0)).release(1, b + QPoint(60, 0));
        QTest::qWait(50);
        QVERIFY(v_->zoom() > z * 1.2);
        v_->setZoom(z);
        v_->verticalScrollBar()->setValue(0);
        QCOMPARE(dark(box()), 0);
    }
    void updateNotice()
    {
        QVERIFY(update::newer("0.10.0", "0.9.9") && !update::newer("0.5.0", "0.5.0") && !update::newer("", "0.5.0"));
        // Uzak depo yerine yerel klasör (curl file:// okuyabilir).
        QTemporaryDir dir;
        const QString state = dir.filePath("state.ini");
        const auto publish = [&](const char *version) {
            QFile f(dir.filePath("CMakeLists.txt"));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QByteArray("project(fastdoc VERSION ") + version + " LANGUAGES CXX)\n");
        };
        QStringList found;
        const auto check = [&] { update::check(w_, state, [&](const QString &v) { found.append(v); }); };
        const auto idle = [&] { return w_->findChildren<QProcess *>().isEmpty(); };

        qputenv("FASTDOC_RAW", "file:///olmayan-klasor");  // ağ yok: uyarı da kayıt da yok
        check();
        QTRY_VERIFY(idle());
        QVERIFY(found.isEmpty() && !QFile::exists(state));

        qputenv("FASTDOC_RAW", "file://" + dir.path().toUtf8());
        publish("99.1.0");
        check();
        QTRY_COMPARE(found, QStringList{"99.1.0"});
        QTRY_VERIFY(idle());
        publish("99.2.0");  // aynı gün yeniden ağa çıkılmaz, bilinen sürüm gösterilir
        check();
        QCOMPARE(found, (QStringList{"99.1.0", "99.1.0"}));
        QVERIFY(idle());
        qunsetenv("FASTDOC_RAW");

        const auto shown = [&] {
            for (const QAction *a : w_->findChildren<QAction *>())
                if (a->isVisible() && a->text().contains("99.1.0"))
                    return true;
            return false;
        };
        QVERIFY(!shown());
        w_->showUpdate("99.1.0");
        QVERIFY(shown());
    }
    void newDocumentClearsInk()
    {
        QTest::keyClick(v_, Qt::Key_K);
        drag(pt(100, 400), pt(300, 400));
        QVERIFY(dark(box()) > 100);
        w_->openFile(QStringLiteral(TEST_DIR "/links.pdf"));
        QTRY_COMPARE(dark(box()), 0);
    }
};

QTEST_MAIN(Interaction)
#include "interaction.moc"
