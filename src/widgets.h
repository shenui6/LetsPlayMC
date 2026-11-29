#pragma once
#include <QFrame>
#include <QIcon>
#include <QWidget>

namespace Ui {
enum class Symbol { Cube, Home, Plus, Mods, Console, Settings, Info, Sun, Moon, Arrow,
                    Folder, Play, Stop, Refresh, Check, Close, Minimize, Maximize,
                    Download, External, Back, Backup, Search };
QIcon icon(Symbol symbol, const QColor &color, int size = 20);
QString styleSheet(bool dark);
QFrame *card(QWidget *parent = nullptr);
class Hero final : public QWidget {
public:
    explicit Hero(QWidget *parent = nullptr);
    void setDark(bool dark);
protected:
    void paintEvent(QPaintEvent *) override;
private:
    bool m_dark = false;
};
class Surface final : public QWidget {
public:
    explicit Surface(QWidget *parent = nullptr);
    bool dark = false;
protected:
    void paintEvent(QPaintEvent *) override;
};
}
