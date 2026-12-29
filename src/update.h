// Yeni sürüm kontrolü. Ağ kütüphanesi bağlanmaz: kısa ömürlü bir curl süreci
// GitHub'daki CMakeLists.txt dosyasından sürüm numarasını okur.
#pragma once

#include <QObject>
#include <QString>

#include <functional>

namespace update {
QString rawUrl();                              // deponun ham dosya adresi (FASTDOC_RAW ile değişir)
QString parseVersion(const QByteArray &cmake);  // bulunamazsa boş
bool newer(const QString &remote, const QString &local);

// Yeni sürüm varsa found() çağrılır. Ağa günde en fazla bir kez, arka planda
// çıkılır; son bilinen sürüm stateFile'da tutulur. Hatalar (internet ya da
// curl yok) sessizce geçilir, sonraki açılışta yeniden denenir.
void check(QObject *parent, const QString &stateFile, const std::function<void(const QString &version)> &found);
}  // namespace update
