#pragma once
#include <QWidget>
#include <QElapsedTimer>
#include <QTimer>

class StartupAnimation final:public QWidget {
    Q_OBJECT
public:
    explicit StartupAnimation(bool dark=false);
    void start();
    void setPreviewTime(int milliseconds);
    static constexpr int duration=2200;
    static void revealWindow(QWidget *window,const QPoint &origin,bool animated=true);
signals:
    void revealRequested(QPoint origin);
    void completed();
protected:
    void paintEvent(QPaintEvent *)override;
    void mousePressEvent(QMouseEvent *)override;
    void keyPressEvent(QKeyEvent *)override;
private:
    void advance();
    void reveal();
    QTimer m_tick;
    QElapsedTimer m_clock;
    int m_time=0;
    bool m_dark=false,m_revealed=false,m_finished=false;
};
