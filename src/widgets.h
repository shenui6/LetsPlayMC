#pragma once
#include <QFrame>
#include <QIcon>
#include <QWidget>
#include <QProxyStyle>
#include <QPlainTextEdit>

namespace Ui {
class MultilineEdit final : public QPlainTextEdit {
public:
    using QPlainTextEdit::QPlainTextEdit;
protected:
    void wheelEvent(QWheelEvent *event) override;
};

class LauncherStyle final : public QProxyStyle {
public:
    LauncherStyle();
    int pixelMetric(PixelMetric metric, const QStyleOption *option = nullptr, const QWidget *widget = nullptr) const override;
};
enum class Symbol { Cube, Home, Plus, Mods, Console, Settings, Info, Sun, Moon, Arrow, SidebarCollapse, SidebarExpand,
                    Folder, Play, Stop, Refresh, Check, Close, Minimize, Maximize,
                    Download, External, Back, Backup, Search };
QIcon icon(Symbol symbol, const QColor &color, int size = 20);
QString styleSheet(bool dark, const QString &accent = QStringLiteral("#18a058"));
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
