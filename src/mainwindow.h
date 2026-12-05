#pragma once

#include "renderer.h"

#include <QMainWindow>
#include <QTimer>

class QAction;
class QLabel;
class QLineEdit;
class PageView;
class ThumbView;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    MainWindow();

    void openFile(const QString &path);
    PageView *view() const { return view_; }
    Renderer *renderer() const { return renderer_; }

protected:
    void keyPressEvent(QKeyEvent *e) override;

private:
    void openDialog();
    void onOpened(int id, const QVector<QSizeF> &sizes);
    void onPage(int n);
    void scheduleRequests();
    void sendRequests();
    void zoomBy(double f);

    Renderer *renderer_;
    PageView *view_;
    ThumbView *thumbs_;
    QAction *sideAct_, *prevAct_, *nextAct_;
    QLineEdit *pageEntry_;
    QLabel *totalLabel_, *zoomLabel_;
    QTimer reqTimer_;
    QString pendingPath_;
    int pendingId_ = 0, shownId_ = 0, nextId_ = 0;
};
