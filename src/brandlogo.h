#pragma once
#include <QIcon>
#include <QPainterPath>
#include <QRectF>
#include <QList>

class QPainter;
namespace Ui {
QList<QPainterPath> logoStrokes();
QPainterPath waterDrop();
void paintLogo(QPainter &painter,const QRectF &bounds,qreal reveal=1,qreal morph=0);
QIcon brandIcon();
}
