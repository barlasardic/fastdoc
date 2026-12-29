#include "update.h"

#include <QDate>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QStringList>

#include <algorithm>

namespace update {

QString rawUrl()
{
    return qEnvironmentVariable("FASTDOC_RAW",
                                QStringLiteral("https://raw.githubusercontent.com/barlasardic/fastdoc/main"));
}

QString parseVersion(const QByteArray &cmake)
{
    return QRegularExpression(QStringLiteral(R"(project\s*\(\s*fastdoc\s+VERSION\s+([0-9.]+))"))
        .match(QString::fromUtf8(cmake))
        .captured(1);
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

void check(QObject *parent, const QString &stateFile, const std::function<void(const QString &)> &found)
{
    const QString checkedKey = QStringLiteral("update/checked"), latestKey = QStringLiteral("update/latest");
    const QString today = QDate::currentDate().toString(Qt::ISODate);
    const auto report = [found](const QString &version) {
        if (newer(version, QStringLiteral(FASTDOC_VERSION)))
            found(version);
    };
    {
        const QSettings s(stateFile, QSettings::IniFormat);
        if (s.value(checkedKey).toString() == today) {
            report(s.value(latestKey).toString());
            return;
        }
    }
    auto *p = new QProcess(parent);
    QObject::connect(p, &QProcess::errorOccurred, p, &QObject::deleteLater);  // curl yok
    QObject::connect(p, &QProcess::finished, p, [=](int code, QProcess::ExitStatus status) {
        p->deleteLater();
        const QString version = parseVersion(p->readAllStandardOutput());
        if (status != QProcess::NormalExit || code != 0 || version.isEmpty())
            return;
        QSettings s(stateFile, QSettings::IniFormat);
        s.setValue(checkedKey, today);
        s.setValue(latestKey, version);
        report(version);
    });
    p->start(QStringLiteral("curl"), {QStringLiteral("-fsSL"), QStringLiteral("--max-time"), QStringLiteral("10"),
                                      rawUrl() + QStringLiteral("/CMakeLists.txt")});
}

}  // namespace update
