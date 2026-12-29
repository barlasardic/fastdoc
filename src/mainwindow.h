#pragma once

#include "renderer.h"

#include <QMainWindow>
#include <QTimer>

class QAction;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class PageView;
class ThumbView;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    // stateFile: belgelerde kalınan yerin tutulduğu dosya; boşsa hiçbir şey hatırlanmaz.
    explicit MainWindow(const QString &stateFile = {});

    void openFile(const QString &path);
    // Belgesiz açılışta son açılan PDF'lerin listesi; belge açılınca silinir.
    void showRecent();
    // Araç çubuğunda yeni sürüm uyarısı; dersi bölmemek için pencere açmaz.
    void showUpdate(const QString &version);
    PageView *view() const { return view_; }
    Renderer *renderer() const { return renderer_; }

protected:
    void keyPressEvent(QKeyEvent *e) override;
    void closeEvent(QCloseEvent *e) override;

private:
    void openDialog();
    void onOpened(int id, const QVector<QSizeF> &sizes);
    void onPage(int n);
    void scheduleRequests();
    void sendRequests();
    void zoomBy(double f);
    void savePosition();
    void restorePosition();
    QStringList readRecent() const;
    void openRecent(const QListWidgetItem *item);

    Renderer *renderer_;
    PageView *view_;
    ThumbView *thumbs_;
    QListWidget *recent_ = nullptr;
    QAction *sideAct_, *prevAct_, *nextAct_, *penAct_, *eraserAct_, *updateAct_;
    QLineEdit *pageEntry_;
    QLabel *totalLabel_, *zoomLabel_;
    QTimer reqTimer_, saveTimer_;
    QString stateFile_, pendingPath_, shownPath_;
    int pendingId_ = 0, shownId_ = 0, nextId_ = 0;
};
