// Ölçüm aracı (yalnızca -DFASTDOC_BENCH=ON ile derlenir; uygulamaya dahil değildir).
// tools/bench_python.py ile aynı senaryoları uygular:
//   fastdoc-bench dosya.pdf [--shot cikti.png]
// FASTDOC_T0 ortam değişkeni (epoch ms) verilirse ilk sayfa süresi süreç
// başlatılmasından itibaren de raporlanır.
#include "common.h"
#include "mainwindow.h"
#include "pageview.h"

#include <QApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QTimer>

#include <algorithm>
#include <cstdio>
#include <functional>
#include <vector>

namespace {

QString procStatus(const char *key)
{
    QFile f(QStringLiteral("/proc/self/status"));
    if (!f.open(QIODevice::ReadOnly))
        return {};
    for (const QByteArray &line : f.readAll().split('\n'))
        if (line.startsWith(key))
            return QString::fromLatin1(line.mid(int(qstrlen(key)))).simplified();
    return {};
}

// RSS, anonim (özel) bellek ve PSS (paylaşılan sayfalar bölüştürülmüş), kB.
QString mem()
{
    QString pss;
    QFile f(QStringLiteral("/proc/self/smaps_rollup"));
    if (f.open(QIODevice::ReadOnly))
        for (const QByteArray &line : f.readAll().split('\n'))
            if (line.startsWith("Pss:"))
                pss = QString::fromLatin1(line.mid(4)).simplified().remove(QStringLiteral(" kB"));
    return QStringLiteral("rss=%1 anon=%2 pss=%3 hwm=%4")
        .arg(procStatus("VmRSS:").remove(QStringLiteral(" kB")), procStatus("RssAnon:").remove(QStringLiteral(" kB")), pss,
             procStatus("VmHWM:").remove(QStringLiteral(" kB")));
}

class Bench : public QObject
{
public:
    Bench(MainWindow *w, QString shot) : w_(w), v_(w->view()), shot_(std::move(shot))
    {
        v_->viewport()->installEventFilter(this);
        probe_.setInterval(1);
        connect(&probe_, &QTimer::timeout, this, [this] {
            const qint64 now = clock_.nsecsElapsed();
            stall_ = std::max(stall_, now - lastTick_);
            lastTick_ = now;
            if (waiting_ && painted_ && v_->settled()) {
                waiting_ = false;
                const auto next = std::move(onSettled_);
                next();
            }
        });
        clock_.start();
        lastTick_ = 0;
        probe_.start();
    }

    void start(const QString &path)
    {
        tOpen_ = ms();
        w_->openFile(path);
        waitSettled([this] { afterOpen(); });
    }

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() == QEvent::Paint && v_->pageCount() > 0)
            painted_ = true;
        return QObject::eventFilter(o, e);
    }

private:
    double ms() const { return clock_.nsecsElapsed() / 1e6; }
    void resetStall()
    {
        stall_ = 0;
        lastTick_ = clock_.nsecsElapsed();
    }
    void waitSettled(std::function<void()> next)
    {
        painted_ = false;
        v_->viewport()->update();
        onSettled_ = std::move(next);
        waiting_ = true;
    }
    void after(int msDelay, std::function<void()> f) { QTimer::singleShot(msDelay, this, std::move(f)); }

    void afterOpen()
    {
        const double t = ms();
        std::printf("open_to_first_page_ms %.1f\n", t - tOpen_);
        const QByteArray t0 = qgetenv("FASTDOC_T0");
        if (!t0.isEmpty())
            std::printf("exec_to_first_page_ms %lld\n", QDateTime::currentMSecsSinceEpoch() - t0.toLongLong());
        std::printf("pages %d\n", v_->pageCount());
        if (!shot_.isEmpty())
            w_->grab().save(shot_);
        after(500, [this] {
            std::printf("mem_after_open_kb %s\n", qPrintable(mem()));
            flip(1);
        });
    }

    // B) Sıralı sayfa geçişi: her geçişten sonra 300 ms okuma süresi.
    void flip(int k)
    {
        const int last = std::min(20, v_->pageCount() - 1);
        if (k > last) {
            report("flip", lat_);
            lat_.clear();
            after(300, [this] { rapid(0); });
            return;
        }
        resetStall();
        const double t = ms();
        v_->gotoPage(k);
        waitSettled([this, k, t] {
            lat_.push_back(ms() - t);
            stalls_.push_back(stall_ / 1e6);
            after(300, [this, k] { flip(k + 1); });
        });
    }

    // C) Hızlı geçiş: 10 kez, 40 ms arayla (PgDn basılı tutulmuş gibi).
    void rapid(int i)
    {
        if (i == 0) {
            resetStall();
            v_->gotoPage(30);
        }
        if (i < 10) {
            v_->gotoPage(v_->current() + 1);
            after(40, [this, i] { rapid(i + 1); });
            return;
        }
        const double t = ms();
        waitSettled([this, t] {
            std::printf("rapid_last_settle_ms %.1f rapid_max_stall_ms %.1f\n", ms() - t, stall_ / 1e6);
            after(300, [this] { zoom(0); });
        });
    }

    // D) Yakınlaştırma: 4 adım, 50 ms arayla (Ctrl+tekerlek gibi), sonra genişliğe sığdır.
    void zoom(int i)
    {
        if (i == 0)
            resetStall();
        if (i < 4) {
            w_->view()->setZoom(v_->zoom() * 1.25);
            after(50, [this, i] { zoom(i + 1); });
            return;
        }
        const double t = ms();
        waitSettled([this, t] {
            std::printf("zoom_settle_ms %.1f zoom_max_stall_ms %.1f\n", ms() - t, stall_ / 1e6);
            if (!shot_.isEmpty())
                w_->grab().save(QString(shot_).replace(QStringLiteral(".png"), QStringLiteral("-zoom.png")));
            v_->fitWidth();
            waitSettled([this] { after(300, [this] { traverse(0); }); });
        });
    }

    // E) Bütün belgeyi baştan sona gezme; tepe bellek.
    void traverse(int k)
    {
        if (k == 0)
            resetStall();
        if (k >= v_->pageCount()) {
            std::printf("traverse_max_stall_ms %.1f\n", stall_ / 1e6);
            std::printf("mem_end_kb %s\n", qPrintable(mem()));
            std::fflush(stdout);
            QApplication::quit();
            return;
        }
        v_->gotoPage(k);
        waitSettled([this, k] { traverse(k + 1); });
    }

    void report(const char *name, std::vector<double> v)
    {
        std::sort(v.begin(), v.end());
        const double med = v.empty() ? 0 : v[v.size() / 2], mx = v.empty() ? 0 : v.back();
        std::sort(stalls_.begin(), stalls_.end());
        std::printf("%s_n %zu %s_median_ms %.1f %s_max_ms %.1f %s_max_stall_ms %.1f\n", name, v.size(), name, med, name,
                    mx, name, stalls_.empty() ? 0 : stalls_.back());
        stalls_.clear();
    }

    MainWindow *w_;
    PageView *v_;
    QString shot_;
    QTimer probe_;
    QElapsedTimer clock_;
    qint64 lastTick_ = 0, stall_ = 0;
    double tOpen_ = 0;
    bool waiting_ = false, painted_ = false;
    std::function<void()> onSettled_;
    std::vector<double> lat_, stalls_;
};

}  // namespace

int main(int argc, char **argv)
{
    if (qEnvironmentVariableIsEmpty("FASTDOC_NO_TUNE"))  // karşılaştırma için kapatılabilir
        fd::tuneMalloc();
    QApplication app(argc, argv);
    const QStringList args = QApplication::arguments();
    if (args.size() < 2) {
        std::fprintf(stderr, "kullanım: fastdoc-bench dosya.pdf [--shot cikti.png]\n");
        return 2;
    }
    const int shotIdx = int(args.indexOf(QStringLiteral("--shot")));
    MainWindow w;
    w.show();
    Bench b(&w, shotIdx > 0 ? args.value(shotIdx + 1) : QString());
    b.start(args.at(1));
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    return app.exec();
}
