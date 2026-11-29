#include "brandlogo.h"
#include <QPainter>
#include <QLinearGradient>
#include <QPixmap>
#include <algorithm>

QList<QPainterPath> Ui::logoStrokes(){
    QList<QPainterPath> paths(4);
    paths[0].moveTo(12,10);paths[0].lineTo(12,30);paths[0].lineTo(28,30);
    paths[1].moveTo(37,30);paths[1].lineTo(37,10);paths[1].lineTo(48,10);
    paths[1].cubicTo(57,10,57,24,48,24);paths[1].lineTo(37,24);
    paths[2].moveTo(12,55);paths[2].lineTo(12,39);paths[2].lineTo(20,47);
    paths[2].lineTo(28,39);paths[2].lineTo(28,55);
    paths[3].moveTo(54,41);paths[3].cubicTo(51,38,48,37,45,38);
    paths[3].cubicTo(34,38,34,56,45,56);paths[3].cubicTo(49,57,52,55,54,53);
    return paths;
}
QPainterPath Ui::waterDrop(){
    QPainterPath path;path.moveTo(32,5);
    path.cubicTo(36,18,53,31,53,41);
    path.cubicTo(53,53,44,60,32,60);
    path.cubicTo(20,60,11,53,11,41);
    path.cubicTo(11,31,28,18,32,5);path.closeSubpath();return path;
}
void Ui::paintLogo(QPainter &p,const QRectF &bounds,qreal reveal,qreal morph){
    reveal=std::clamp(reveal,qreal(0),qreal(1));morph=std::clamp(morph,qreal(0),qreal(1));
    p.save();p.setRenderHint(QPainter::Antialiasing);p.translate(bounds.topLeft());p.scale(bounds.width()/64,bounds.height()/64);
    QLinearGradient blue(9,8,56,57);blue.setColorAt(0,QColor("#62b5ff"));blue.setColorAt(.48,QColor("#3987ef"));blue.setColorAt(1,QColor("#2365d8"));
    const auto paths=logoStrokes();const auto drop=waterDrop();
    if(morph>.72){p.save();p.setOpacity(p.opacity()*(morph-.72)/.28);p.fillPath(drop,blue);p.restore();}
    p.setBrush(Qt::NoBrush);p.setPen(QPen(QBrush(blue),3.2,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    for(int stroke=0;stroke<paths.size();++stroke){
        const qreal visible=std::clamp(reveal*1.35-stroke*.11,qreal(0),qreal(1));if(visible<=0)continue;
        QPainterPath line;
        for(int i=0;i<=72;++i){const qreal t=visible*i/72;const auto a=paths[stroke].pointAtPercent(t);const auto b=drop.pointAtPercent((stroke+t)/4);
            const auto point=a*(1-morph)+b*morph;if(i==0)line.moveTo(point);else line.lineTo(point);
        }
        p.drawPath(line);
    }
    if(morph>.9){p.setOpacity(p.opacity()*(morph-.9)*6);p.setPen(QPen(QColor(230,247,255),1.7,Qt::SolidLine,Qt::RoundCap));QPainterPath shine;shine.moveTo(20,36);shine.cubicTo(16,42,18,49,23,51);p.drawPath(shine);}
    p.restore();
}
QIcon Ui::brandIcon(){
    QIcon result;for(int size:{16,24,32,48,64,128,256,512}){QPixmap pm(size,size);pm.fill(Qt::transparent);QPainter painter(&pm);paintLogo(painter,QRectF(0,0,size,size));painter.end();result.addPixmap(pm);}return result;
}
