#include "common.h"
#include "mainwindow.h"

#include <QApplication>
#include <QDir>
#include <QIcon>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStringList>
#include <QTemporaryFile>

#include <cstdio>

namespace {

const char *const RawUrl = "https://raw.githubusercontent.com/barlasardic/fastdoc/main";

void usage(FILE *out)
{
    std::fprintf(out,
                 "FastDoc %s - hafif PDF görüntüleyici\n\n"
                 "Kullanım:\n"
                 "  fastdoc [dosya.pdf]     PDF'i aç\n"
                 "  fastdoc --update        Yeni sürüm varsa güncelle\n"
                 "  fastdoc --set-default   Varsayılan PDF uygulaması yap\n"
                 "  fastdoc --version       Sürümü göster\n"
                 "  fastdoc --help          Bu yardımı göster\n",
                 FASTDOC_VERSION);
}

bool fetch(const QString &url, QByteArray *out)
{
    QProcess p;
    p.start(QStringLiteral("curl"), {QStringLiteral("-fsSL"), QStringLiteral("--max-time"), QStringLiteral("20"), url});
    if (!p.waitForStarted()) {
        std::fprintf(stderr, "Güncelleme kontrolü başarısız: curl bulunamadı.\n");
        return false;
    }
    p.waitForFinished(30000);
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        std::fprintf(stderr, "Güncelleme kontrolü başarısız: %s\n", p.readAllStandardError().trimmed().constData());
        return false;
    }
    *out = p.readAllStandardOutput();
    return true;
}

bool newer(const QString &remote, const QString &local)
{
    const QStringList a = remote.split('.'), b = local.split('.');
    for (int i = 0; i < std::max(a.size(), b.size()); ++i) {
        const int x = a.value(i).toInt(), y = b.value(i).toInt();
        if (x != y)
            return x > y;
    }
    return false;
}

// GitHub'daki sürüme bakar; yenisi varsa kurulum betiğini çalıştırır.
// Ağ yalnızca bu komutta kullanılır, normal açılışta hiçbir şey indirilmez.
int selfUpdate()
{
    const QString raw = qEnvironmentVariable("FASTDOC_RAW", QString::fromLatin1(RawUrl));
    QByteArray cmake;
    if (!fetch(raw + QStringLiteral("/CMakeLists.txt"), &cmake))
        return 1;
    const auto m = QRegularExpression(QStringLiteral(R"(project\s*\(\s*fastdoc\s+VERSION\s+([0-9.]+))"))
                       .match(QString::fromUtf8(cmake));
    if (!m.hasMatch()) {
        std::fprintf(stderr, "Uzaktaki sürüm okunamadı.\n");
        return 1;
    }
    const QString remote = m.captured(1), local = QStringLiteral(FASTDOC_VERSION);
    if (!newer(remote, local)) {
        std::printf("FastDoc güncel (%s).\n", FASTDOC_VERSION);
        return 0;
    }
    const QString self = QCoreApplication::applicationFilePath();
    if (!self.startsWith(QDir::homePath() + QLatin1Char('/'))) {
        std::printf("Yeni sürüm var: %s -> %s\nFastDoc sistem paketi olarak kurulu (%s);\n"
                    "paket yöneticisiyle ya da yeni .deb paketiyle güncelleyin.\n",
                    FASTDOC_VERSION, qPrintable(remote), qPrintable(self));
        return 1;
    }
    QByteArray installer;
    if (!fetch(raw + QStringLiteral("/install.sh"), &installer))
        return 1;
    QTemporaryFile script;
    if (!script.open() || script.write(installer) != installer.size() || !script.flush()) {
        std::fprintf(stderr, "Geçici dosya yazılamadı.\n");
        return 1;
    }
    std::printf("Güncelleniyor: %s -> %s\n", FASTDOC_VERSION, qPrintable(remote));
    std::fflush(stdout);
    // Betik bir dosyadan çalışır; stdin terminale bağlı kalır (sudo/apt için).
    QProcess sh;
    sh.setProcessChannelMode(QProcess::ForwardedChannels);
    sh.setInputChannelMode(QProcess::ForwardedInputChannel);
    sh.start(QStringLiteral("sh"), {script.fileName()});
    if (!sh.waitForStarted() || !sh.waitForFinished(-1))
        return 1;
    return sh.exitStatus() == QProcess::NormalExit ? sh.exitCode() : 1;
}

int setDefault()
{
    const int rc = QProcess::execute(QStringLiteral("xdg-mime"),
                                     {QStringLiteral("default"), QStringLiteral("fastdoc.desktop"),
                                      QStringLiteral("application/pdf")});
    std::printf(rc == 0 ? "FastDoc varsayılan PDF uygulaması yapıldı.\n" : "xdg-mime başarısız oldu.\n");
    return rc == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char **argv)
{
    if (argc > 1 && argv[1][0] == '-') {
        QCoreApplication app(argc, argv);
        const QString a = QString::fromLocal8Bit(argv[1]);
        if (a == QLatin1String("-v") || a == QLatin1String("--version")) {
            std::printf("FastDoc %s\n", FASTDOC_VERSION);
            return 0;
        }
        if (a == QLatin1String("--update"))
            return selfUpdate();
        if (a == QLatin1String("--set-default"))
            return setDefault();
        if (a == QLatin1String("-h") || a == QLatin1String("--help")) {
            usage(stdout);
            return 0;
        }
        std::fprintf(stderr, "Bilinmeyen seçenek: %s\n\n", argv[1]);
        usage(stderr);
        return 2;
    }

    fd::tuneMalloc();
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("FastDoc"));
    QApplication::setApplicationVersion(QStringLiteral(FASTDOC_VERSION));
    QApplication::setDesktopFileName(QStringLiteral("fastdoc"));
    QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("fastdoc")));

    MainWindow win(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                   + QStringLiteral("/fastdoc/recent.ini"));
    const QStringList args = QApplication::arguments();
    if (args.size() > 1)
        win.openFile(args.at(1));  // pencere açılırken belge arka planda yüklenir
    else
        win.showRecent();
    win.show();
    return app.exec();
}
