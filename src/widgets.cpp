#include "widgets.h"
#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QStyleOption>
#include <QColor>
#include <QWheelEvent>
#include <cmath>

namespace Ui {
void MultilineEdit::wheelEvent(QWheelEvent *event) {
    QPlainTextEdit::wheelEvent(event);
    event->accept(); // The surrounding page stays put even at the document edges.
}

LauncherStyle::LauncherStyle():QProxyStyle("Fusion") { setObjectName("LauncherStyle"); }
int LauncherStyle::pixelMetric(PixelMetric metric,const QStyleOption *option,const QWidget *widget) const {
    switch(metric){
    case PM_ButtonMargin:return 10;
    case PM_DefaultFrameWidth:return 1;
    case PM_ScrollBarExtent:return 12;
    case PM_SmallIconSize:return 16;
    default:return QProxyStyle::pixelMetric(metric,option,widget);
    }
}
QIcon icon(Symbol s, const QColor &color, int size) {
    QPixmap pm(size * 2, size * 2); pm.fill(Qt::transparent); pm.setDevicePixelRatio(2);
    QPainter p(&pm); p.setRenderHint(QPainter::Antialiasing);
    p.scale(size / 24.0, size / 24.0);
    p.setPen(QPen(color, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    auto line = [&p](qreal x, qreal y, qreal a, qreal b) { p.drawLine(QPointF(x,y), QPointF(a,b)); };
    switch(s) {
    case Symbol::Cube:
        p.drawPolygon(QPolygonF{{12,2.8},{21,7.5},{21,17},{12,22},{3,17},{3,7.5}});
        line(3,7.5,12,12.5); line(21,7.5,12,12.5); line(12,12.5,12,22); break;
    case Symbol::Home:
        p.drawPolyline(QPolygonF{{3,10},{12,3},{21,10}});
        p.drawPolyline(QPolygonF{{5,9},{5,21},{10,21},{10,14},{14,14},{14,21},{19,21},{19,9}}); break;
    case Symbol::Plus: line(12,5,12,19); line(5,12,19,12); break;
    case Symbol::SidebarCollapse:
    case Symbol::SidebarExpand:
        line(3,6,11,6);line(3,12,11,12);line(3,18,11,18);
        if(s==Symbol::SidebarCollapse)p.drawPolyline(QPolygonF{{20,7},{15,12},{20,17}});
        else p.drawPolyline(QPolygonF{{15,7},{20,12},{15,17}});
        break;
    case Symbol::Mods:
        p.drawRoundedRect(QRectF(3,3,7,7),1.5,1.5);p.drawRoundedRect(QRectF(14,3,7,7),1.5,1.5);
        p.drawRoundedRect(QRectF(3,14,7,7),1.5,1.5);p.drawRoundedRect(QRectF(14,14,7,7),1.5,1.5); break;
    case Symbol::Console:
        p.drawRoundedRect(QRectF(2.5,4,19,16),3,3);p.drawPolyline(QPolygonF{{7,9},{10,12},{7,15}});line(13,15,17,15);break;
    case Symbol::Settings:
        p.drawEllipse(QPointF(12,12),4,4);
        for(int i=0;i<8;++i){p.save();p.translate(12,12);p.rotate(i*45);p.drawRoundedRect(QRectF(-2,-10,4,3.5),1,1);p.restore();}break;
    case Symbol::Info: p.drawEllipse(QRectF(3,3,18,18));line(12,11,12,17);p.drawPoint(QPointF(12,7));break;
    case Symbol::Sun:
        p.drawEllipse(QRectF(7,7,10,10));for(int i=0;i<8;++i){p.save();p.translate(12,12);p.rotate(i*45);line(0,-9,0,-11);p.restore();}break;
    case Symbol::Moon: {
        QPainterPath path;path.moveTo(15,3);path.cubicTo(0,0,0,23,16,21);path.cubicTo(20,20,22,17,22,14);path.cubicTo(12,19,7,9,15,3);p.drawPath(path);break;}
    case Symbol::Arrow: line(4,12,20,12);p.drawPolyline(QPolygonF{{14,6},{20,12},{14,18}});break;
    case Symbol::Back: line(20,12,4,12);p.drawPolyline(QPolygonF{{10,6},{4,12},{10,18}});break;
    case Symbol::Folder: p.drawPolygon(QPolygonF{{3,6},{10,6},{12,9},{21,9},{21,20},{3,20},{3,6}});break;
    case Symbol::Play: p.drawPolygon(QPolygonF{{8,4},{20,12},{8,20}});break;
    case Symbol::Stop: p.drawRoundedRect(QRectF(6,6,12,12),2,2);break;
    case Symbol::Refresh: p.drawArc(QRectF(4,4,16,16),45*16,285*16);p.drawPolyline(QPolygonF{{16,3},{20,6},{21,2}});break;
    case Symbol::Check: p.drawPolyline(QPolygonF{{5,12},{10,17},{20,6}});break;
    case Symbol::Close: line(6,6,18,18);line(18,6,6,18);break;
    case Symbol::Minimize: line(5,15,19,15);break;
    case Symbol::Maximize: p.drawRoundedRect(QRectF(5,5,14,14),1,1);break;
    case Symbol::Download: line(12,3,12,16);p.drawPolyline(QPolygonF{{7,11},{12,16},{17,11}});p.drawPolyline(QPolygonF{{4,16},{4,21},{20,21},{20,16}});break;
    case Symbol::External: p.drawPolyline(QPolygonF{{13,3},{21,3},{21,11}});line(21,3,11,13);p.drawPolyline(QPolygonF{{9,5},{4,5},{4,20},{19,20},{19,15}});break;
    case Symbol::Backup: p.drawRoundedRect(QRectF(4,5,16,16),2,2);line(4,10,20,10);line(9,15,15,15);break;
    case Symbol::Search: p.drawEllipse(QRectF(3,3,13,13));line(15,15,21,21);break;
    }
    return QIcon(pm);
}

QFrame *card(QWidget *parent) { auto *f=new QFrame(parent);f->setObjectName("card");return f; }
Surface::Surface(QWidget *parent):QWidget(parent) {setAttribute(Qt::WA_StyledBackground,false);}
void Surface::paintEvent(QPaintEvent *) {
    QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(dark?QColor("#373a40"):QColor("#e4e7eb"),1));
    p.setBrush(dark?QColor("#17191c"):QColor("#f5f6f8"));
    p.drawRoundedRect(rect().adjusted(0,0,-1,-1),14,14);
}
Hero::Hero(QWidget *parent):QWidget(parent) {setFixedHeight(214);setMinimumWidth(400);}
void Hero::setDark(bool dark){m_dark=dark;update();}
void Hero::paintEvent(QPaintEvent *) {
    QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
    QPainterPath clip;clip.addRoundedRect(QRectF(rect()),12,12);p.setClipPath(clip);
    QLinearGradient sky(0,0,width(),height());sky.setColorAt(0,m_dark?QColor("#193250"):QColor("#edf5ff"));sky.setColorAt(1,m_dark?QColor("#24527a"):QColor("#c8e6fb"));p.fillRect(rect(),sky);
    const qreal w=width(),h=height();p.setPen(Qt::NoPen);
    p.setBrush(m_dark?QColor("#78a6c5"):QColor("#ffffff"));p.setOpacity(.65);
    p.drawRoundedRect(QRectF(w*.68,33,83,9),4,4);p.drawRoundedRect(QRectF(w*.78,67,105,9),4,4);p.drawRoundedRect(QRectF(w*.89,39,45,7),3,3);p.setOpacity(1);
    p.setBrush(m_dark?QColor("#658ec2"):QColor("#fef9d7"));p.drawEllipse(QPointF(w*.86,62),23,23);
    p.setBrush(m_dark?QColor("#2b5474"):QColor("#aacde4"));
    p.drawPolygon(QPolygonF{{w*.48,h},{w*.48,h*.83},{w*.59,h*.83},{w*.59,h*.60},{w*.65,h*.60},{w*.65,h*.48},{w*.72,h*.48},{w*.72,h*.66},{w*.8,h*.66},{w*.8,h*.78},{w*.94,h*.78},{w*.94,h*.54},{w,h*.54},{w,h}});
    const qreal x=w*.70,y=132;
    // Isometric grass blocks, drawn locally rather than relying on downloaded assets.
    auto block=[&](qreal bx,qreal by,qreal s,QColor top,QColor left,QColor right){
        p.setBrush(top);p.drawPolygon(QPolygonF{{bx,by},{bx+s,by-s*.5},{bx+2*s,by},{bx+s,by+s*.5}});
        p.setBrush(left);p.drawPolygon(QPolygonF{{bx,by},{bx+s,by+s*.5},{bx+s,by+s*1.5},{bx,by+s}});
        p.setBrush(right);p.drawPolygon(QPolygonF{{bx+s,by+s*.5},{bx+2*s,by},{bx+2*s,by+s},{bx+s,by+s*1.5}});
    };
    block(x-48,y+45,34,QColor("#74baaa"),QColor("#629e96"),QColor("#477e7b"));
    block(x+18,y+45,34,QColor("#9bd2bd"),QColor("#648e85"),QColor("#4c7b77"));
    block(x-15,y-5,34,QColor("#9cd5b9"),QColor("#68a28c"),QColor("#528c80"));
    p.setBrush(QColor("#75675a"));p.drawRect(QRectF(x+14,y-47,10,29));
    p.setBrush(QColor("#5c9d8d"));p.drawRect(QRectF(x-3,y-81,44,34));p.setBrush(QColor("#83bd9f"));p.drawRect(QRectF(x+6,y-94,26,29));
    QLinearGradient fade(0,0,w*.64,0);fade.setColorAt(0,m_dark?QColor("#193250"):QColor("#edf5ff"));fade.setColorAt(.72,m_dark?QColor("#193250"):QColor("#edf5ff"));fade.setColorAt(1,QColor(0,0,0,0));p.fillRect(rect(),fade);
}

QString styleSheet(bool dark, const QString &accentColor) {
    const QString bg=dark?"#191b1f":"#f5f6f8", panel=dark?"#23262b":"#ffffff", text=dark?"#eff1f5":"#202329",
        sub=dark?"#aeb7c5":"#596575", border=dark?"#383d45":"#e8ebf0", input=dark?"#1c1f24":"#ffffff",
        hover=dark?"#2e343d":"#f4f6f9";
    const QColor blue(accentColor);
    const QColor darkInk("#202124"), lightInk("#ffffff");
    auto luminance=[](QColor c){auto channel=[](double v){v/=255.0;return v<=0.04045?v/12.92:std::pow((v+0.055)/1.055,2.4);};return 0.2126*channel(c.red())+0.7152*channel(c.green())+0.0722*channel(c.blue());};
    auto contrast=[&](const QColor &a,const QColor &b){const double x=luminance(a),y=luminance(b);return (qMax(x,y)+0.05)/(qMin(x,y)+0.05);};
    auto readableInk=[&](const QColor &background){return contrast(background,darkInk)>=contrast(background,lightInk)?darkInk:lightInk;};
    const QColor softColor=dark?blue.darker(260):QColor::fromRgbF(0.87+blue.redF()*0.13,0.87+blue.greenF()*0.13,0.87+blue.blueF()*0.13);
    const QColor surface(panel);
    const QString primaryText=readableInk(blue).name();
    const QString softText=readableInk(softColor).name();
    const QString accentSurfaceText=contrast(blue,surface)>=4.5?blue.name():(dark?text:QString("#333639"));
    const QString accentHover=dark?blue.lighter(115).name():blue.darker(108).name();
    const QString accentSoft=softColor.name();
    const QString accent=blue.name();
    return QString(R"(
        QWidget { color:%1; }
        QMainWindow { background:transparent; }
        QWidget#sidebar { background:%2; border-bottom-left-radius:8px; border-right:1px solid %4; }
        QWidget#titlebar { background:%2; border-top-left-radius:8px; border-top-right-radius:8px; border-bottom:1px solid %4; }
        QStackedWidget, QScrollArea, QScrollArea>QWidget>QWidget { background:transparent; border:none; }
        QLabel#appBrand { font-weight:700; font-size:15px; }
        QFrame#card { background:%2; border:1px solid %4; border-radius:7px; }
        QFrame#dashboardBanner { background:%15; border:1px solid %4; border-radius:8px; }
        QLabel#metricValue { font-size:23px; font-weight:700; }
        QLabel#marketSearchTitle { font-size:15px; font-weight:600; }
        QTableWidget { background:%2; alternate-background-color:%7; border:1px solid %4; border-radius:9px; outline:none; selection-background-color:%11; gridline-color:transparent; }
        QTableWidget::item { padding:11px 10px; border:none; border-bottom:1px solid %4; }
        QTableWidget::item:selected { background:%11; color:%1; }
        QTableWidget#serverTable::item:hover { background:%5; }
        QTableWidget#serverTable QHeaderView::section { background:%7; color:%3; border:none; border-bottom:1px solid %4; padding:13px 10px; font-weight:600; }
        QListWidget#serverCoreFilters { background:transparent; border:none; outline:none; padding:3px; }
        QListWidget#serverCoreFilters::item { min-height:22px; padding:10px 11px; margin:3px 0; border-radius:7px; color:%3; }
        QListWidget#serverCoreFilters::item:hover { background:%5; color:%1; }
        QListWidget#serverCoreFilters::item:selected { background:%11; color:%13; font-weight:600; }
        QLabel { background:transparent; border:none; }
        QLabel[muted="true"] { color:%3; }
        QLabel#heading { font-size:22px; font-weight:600; }
        QLabel#section { font-size:15px; font-weight:600; }
        QLabel#eyebrow { color:%12; font-size:11px; font-weight:600; }
        QLabel#accentIntroMark { color:%12; font-size:38px; }
        QLabel#eulaLink, QLabel#eulaLink a { color:%12; }
        QLabel#badge { background:%11; color:%13; border-radius:5px; padding:4px 8px; font-size:11px; }
        QLabel#notice { background:%5; color:%3; border:1px solid %4; border-radius:8px; padding:12px; }
        QLabel#tunnelMismatchWarning { color:%14; font-weight:600; }
        QPushButton { background:%2; border:1px solid %4; border-radius:6px; padding:9px 14px; font-weight:500; }
        QPushButton:hover { background:%5; border-color:%6; }
        QPushButton:pressed { background:%4; }
        QPushButton:disabled { color:%3; background:%7; border-color:%4; }
        QPushButton[primary="true"] { background:%6; color:%9; border:1px solid %6; }
        QPushButton[primary="true"]:hover { background:%11; border-color:%10; color:%13; }
        QPushButton[primary="true"]:disabled { background:%4; border-color:%4; color:%3; }
        QPushButton[danger="true"] { color:#df727b; }
        QPushButton#nav { background:transparent; border:none; text-align:left; padding:9px 11px; border-radius:5px; font-size:14px; }
        QPushButton#nav:hover { background:%5; }
        QPushButton#nav:checked { background:%11; color:%12; font-weight:600; }
        QPushButton#windowButton,QPushButton#navigationBack { background:transparent; border:none; border-radius:5px; padding:4px; }
        QPushButton#windowButton:hover,QPushButton#navigationBack:hover { background:%4; }
        QPushButton#closeButton { background:transparent; border:none; border-radius:5px; padding:4px; }
        QPushButton#closeButton:hover { background:#e66d77; }
        QPushButton#core { text-align:left; padding:14px; border:1px solid %4; border-radius:6px; background:%2; }
        QPushButton#core:checked { border:2px solid %6; background:%11; padding:13px; }
        QPushButton#core:hover { border-color:%6; }
        QLineEdit,QComboBox,QSpinBox { background:%7; border:1px solid %4; border-radius:6px; padding:9px 11px; min-height:18px; selection-background-color:%6; selection-color:%9; }
        QLineEdit:focus,QComboBox:focus,QSpinBox:focus { border-color:%6; }
        QLineEdit:disabled,QComboBox:disabled,QSpinBox:disabled { color:%3; background:%16; }
        QComboBox QAbstractItemView::item:disabled { color:%3; background:%16; }
        QComboBox::drop-down { border:none; width:25px; }
        QComboBox::down-arrow { image:url(:/assets/chevron-down.xpm); width:10px; height:6px; }
        QComboBox QAbstractItemView { background:%2; color:%1; selection-background-color:%5; border:1px solid %4; padding:4px; }
        QComboBox QAbstractItemView::item { min-height:30px; }
        QSpinBox::up-button,QSpinBox::down-button { width:18px; border:none; background:%5; }
        QCheckBox { spacing:8px; background:transparent; }
        QCheckBox::indicator { width:16px; height:16px; border:1px solid %4; background:%7; border-radius:4px; }
        QCheckBox::indicator:checked { background:%6; border-color:%6; image:url(:/assets/check-dark.xpm); }
        QCheckBox::indicator:checked:hover { background:%6; }
        QScrollBar:vertical { background:transparent; width:7px; margin:4px 0; }
        QScrollBar::handle:vertical { background:%4; border-radius:3px; min-height:32px; }
        QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical { height:0px; }
        QScrollBar::add-page:vertical,QScrollBar::sub-page:vertical { background:none; }
        QFrame#mirrorField { background:%7; border:1px solid %4; border-radius:8px; }
        QLabel#fixedOfficialSource { background:%5; border:0; border-bottom:1px solid %4; border-top-left-radius:7px; border-top-right-radius:7px; padding:7px 12px; font-weight:600; }
        QFrame#mirrorField QPlainTextEdit { border:0; border-top-left-radius:0; border-top-right-radius:0; padding:8px 11px; }
        QPlainTextEdit { background:%7; border:1px solid %4; border-radius:8px; padding:12px; selection-background-color:%6; selection-color:%9; }
        QTreeWidget { background:%2; alternate-background-color:%7; border:1px solid %4; border-radius:8px; outline:none; }
        QTreeWidget::item { padding:10px 6px; border-bottom:1px solid %4; }
        QTreeWidget::item:selected { background:%5; color:%1; }
        QHeaderView::section { background:%7; color:%3; border:none; border-bottom:1px solid %4; padding:11px 8px; text-align:left; }
        QProgressBar { background:%7; border:none; height:6px; border-radius:3px; text-align:center; }
        QProgressBar::chunk { background:%6; border-radius:3px; }
        QSlider::groove:horizontal { background:%4; height:5px; border-radius:2px; }
        QSlider::sub-page:horizontal { background:%6; border-radius:2px; }
        QSlider::handle:horizontal { background:%2; border:3px solid %6; width:12px; height:12px; margin:-6px 0; border-radius:8px; }
        QLabel#navigationToast { background:%2; color:%1; border:1px solid %4; border-radius:12px; padding:9px 19px; font-weight:600; }
        QToolTip { background:%2; color:%1; border:1px solid %4; padding:8px; }
        QMenu { background:%2; color:%1; border:1px solid %4; padding:5px; }
        QMenu::item { padding:8px 20px; }
        QMenu::item:selected { background:%5; }
        QMessageBox,QDialog { background:%8; }
    )").arg(text,panel,sub,border,hover,accent,input,bg).arg(primaryText,accentHover,accentSoft,accentSurfaceText,softText,dark?"#ffbf78":"#984400",dark?"#233e54":"#dff1ff").arg(dark?"#30343a":"#e5e8ed");
}
}
