#include "widgets.h"
#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>

namespace Ui {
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
    p.setPen(QPen(dark?QColor("#343d50"):QColor("#dce5f2"),1));
    p.setBrush(dark?QColor("#151c29"):QColor("#f5f7fb"));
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

QString styleSheet(bool dark) {
    const QString bg=dark?"#151c29":"#f5f7fb", panel=dark?"#202a3a":"#ffffff", text=dark?"#e6edf7":"#25344b",
        sub=dark?"#92a3ba":"#7b8ba3", border=dark?"#344155":"#e5ebf3", input=dark?"#182232":"#fafbfd",
        hover=dark?"#293b55":"#edf4fe", blue=dark?"#75b4ff":"#3e86e8";
    return QString(R"(
        QWidget { color:%1; font-family:"Noto Sans","Noto Sans SC",sans-serif; font-size:13px; }
        QMainWindow { background:transparent; }
        QWidget#sidebar { background:%2; border-top-left-radius:14px; border-bottom-left-radius:14px; border-right:1px solid %4; }
        QWidget#titlebar, QStackedWidget, QScrollArea, QScrollArea>QWidget>QWidget { background:transparent; border:none; }
        QFrame#card { background:%2; border:1px solid %4; border-radius:10px; }
        QLabel { background:transparent; border:none; }
        QLabel[muted="true"] { color:%3; }
        QLabel#heading { font-size:25px; font-weight:600; }
        QLabel#section { font-size:15px; font-weight:600; }
        QLabel#eyebrow { color:%6; font-size:11px; font-weight:600; letter-spacing:2px; }
        QLabel#badge { background:%5; color:%6; border-radius:5px; padding:4px 8px; font-size:11px; }
        QLabel#notice { background:%5; color:%3; border:1px solid %4; border-radius:8px; padding:12px; }
        QPushButton { background:%2; border:1px solid %4; border-radius:6px; padding:9px 14px; font-weight:500; }
        QPushButton:hover { background:%5; border-color:%6; }
        QPushButton:pressed { background:%4; }
        QPushButton:disabled { color:%3; background:%7; border-color:%4; }
        QPushButton[primary="true"] { background:#3e86e8; color:white; border:1px solid #3e86e8; }
        QPushButton[primary="true"]:hover { background:#5599f1; border-color:#5599f1; }
        QPushButton[primary="true"]:disabled { background:%4; border-color:%4; color:%3; }
        QPushButton[danger="true"] { color:#df727b; }
        QPushButton#nav { background:transparent; border:none; text-align:left; padding:13px 17px; border-radius:7px; font-size:14px; }
        QPushButton#nav:checked { background:%5; color:%6; font-weight:600; }
        QPushButton#nav:hover { background:%5; }
        QPushButton#windowButton { background:transparent; border:none; border-radius:5px; padding:4px; }
        QPushButton#windowButton:hover { background:%4; }
        QPushButton#closeButton { background:transparent; border:none; border-radius:5px; padding:4px; }
        QPushButton#closeButton:hover { background:#e66d77; }
        QPushButton#core { text-align:left; padding:17px; border:1px solid %4; border-radius:9px; background:%2; }
        QPushButton#core:checked { border:2px solid %6; background:%5; padding:16px; }
        QPushButton#core:hover { border-color:%6; }
        QLineEdit,QComboBox,QSpinBox { background:%7; border:1px solid %4; border-radius:6px; padding:9px 11px; min-height:18px; selection-background-color:#3e86e8; }
        QLineEdit:focus,QComboBox:focus,QSpinBox:focus { border-color:%6; }
        QLineEdit:disabled,QComboBox:disabled { color:%3; }
        QComboBox::drop-down { border:none; width:25px; }
        QComboBox::down-arrow { image:url(:/assets/chevron-down.xpm); width:10px; height:6px; }
        QComboBox QAbstractItemView { background:%2; color:%1; selection-background-color:%5; border:1px solid %4; padding:4px; }
        QComboBox QAbstractItemView::item { min-height:30px; }
        QSpinBox::up-button,QSpinBox::down-button { width:18px; border:none; background:%5; }
        QCheckBox { spacing:8px; background:transparent; }
        QCheckBox::indicator { width:16px; height:16px; border:1px solid %4; background:%7; border-radius:4px; }
        QCheckBox::indicator:checked { background:#3e86e8; border-color:#3e86e8; image:url(:/assets/check.xpm); }
        QCheckBox::indicator:checked:hover { background:#76aef3; }
        QScrollBar:vertical { background:transparent; width:7px; margin:4px 0; }
        QScrollBar::handle:vertical { background:%4; border-radius:3px; min-height:32px; }
        QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical { height:0px; }
        QScrollBar::add-page:vertical,QScrollBar::sub-page:vertical { background:none; }
        QPlainTextEdit { background:%7; border:1px solid %4; border-radius:8px; padding:12px; selection-background-color:#3e86e8; }
        QTreeWidget { background:%2; alternate-background-color:%7; border:1px solid %4; border-radius:8px; outline:none; }
        QTreeWidget::item { padding:10px 6px; border-bottom:1px solid %4; }
        QTreeWidget::item:selected { background:%5; color:%1; }
        QHeaderView::section { background:%7; color:%3; border:none; border-bottom:1px solid %4; padding:11px 8px; text-align:left; }
        QProgressBar { background:%7; border:none; height:6px; border-radius:3px; text-align:center; }
        QProgressBar::chunk { background:#3e86e8; border-radius:3px; }
        QSlider::groove:horizontal { background:%4; height:5px; border-radius:2px; }
        QSlider::sub-page:horizontal { background:#3e86e8; border-radius:2px; }
        QSlider::handle:horizontal { background:%2; border:3px solid #3e86e8; width:12px; height:12px; margin:-6px 0; border-radius:8px; }
        QToolTip { background:%2; color:%1; border:1px solid %4; padding:8px; }
        QMenu { background:%2; color:%1; border:1px solid %4; padding:5px; }
        QMenu::item { padding:8px 20px; }
        QMenu::item:selected { background:%5; }
        QMessageBox,QDialog { background:%8; }
    )").arg(text,panel,sub,border,hover,blue,input,bg);
}
}
