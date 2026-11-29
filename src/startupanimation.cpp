#include "startupanimation.h"
#include "brandlogo.h"
#include <QApplication>
#include <QScreen>
#include <QPainter>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QEasingCurve>
#include <QVariantAnimation>
#include <QPointer>
#include <QRegion>
#include <cmath>
#include <algorithm>

namespace {
qreal progress(int time,int start,int end){return std::clamp(qreal(time-start)/(end-start),qreal(0),qreal(1));}
qreal eased(qreal value,QEasingCurve::Type type){return QEasingCurve(type).valueForProgress(value);}
}
StartupAnimation::StartupAnimation(bool dark):m_dark(dark){
    setWindowFlags(Qt::SplashScreen|Qt::FramelessWindowHint|Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_TranslucentBackground);setAttribute(Qt::WA_NoSystemBackground);
    setWindowTitle("LetsPlayMC · 正在启动");setWindowIcon(Ui::brandIcon());setFixedSize(540,420);
    connect(&m_tick,&QTimer::timeout,this,&StartupAnimation::advance);m_tick.setInterval(16);
}
void StartupAnimation::start(){
    const auto *screen=QGuiApplication::screenAt(QCursor::pos());if(!screen)screen=QGuiApplication::primaryScreen();
    if(screen)move(screen->availableGeometry().center()-rect().center());
    m_time=0;m_revealed=m_finished=false;show();raise();m_clock.start();m_tick.start();
}
void StartupAnimation::setPreviewTime(int milliseconds){m_tick.stop();m_time=qBound(0,milliseconds,duration);update();}
void StartupAnimation::reveal(){if(m_revealed)return;m_revealed=true;emit revealRequested(mapToGlobal(QPoint(width()/2,310)));}
void StartupAnimation::advance(){
    m_time=int(m_clock.elapsed());if(m_time>=1700)reveal();update();
    if(m_time>=duration&&!m_finished){m_finished=true;m_tick.stop();hide();emit completed();}
}
void StartupAnimation::mousePressEvent(QMouseEvent *event){if(event->button()==Qt::LeftButton){m_tick.stop();reveal();hide();if(!m_finished){m_finished=true;emit completed();}}}
void StartupAnimation::keyPressEvent(QKeyEvent *event){if(event->key()==Qt::Key_Escape||event->key()==Qt::Key_Space){m_tick.stop();reveal();hide();if(!m_finished){m_finished=true;emit completed();}}else QWidget::keyPressEvent(event);}
void StartupAnimation::paintEvent(QPaintEvent *){
    QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
    const qreal appear=eased(progress(m_time,0,500),QEasingCurve::OutCubic);
    const qreal morph=eased(progress(m_time,620,1120),QEasingCurve::InOutCubic);
    const qreal fall=eased(progress(m_time,1160,1640),QEasingCurve::InQuad);
    const qreal impact=progress(m_time,1640,2000);
    const qreal fade=1-progress(m_time,1880,2200);
    const qreal ground=310,cx=width()/2.0;
    // A restrained halo keeps the transparent splash legible on either desktop theme.
    QRadialGradient halo(QPointF(cx,167),150);halo.setColorAt(0,QColor(63,143,242,int(22*appear*(1-fall))));halo.setColorAt(1,Qt::transparent);p.fillRect(rect(),halo);
    p.setOpacity(appear*(.18+.4*fall)*(1-impact));p.setPen(Qt::NoPen);p.setBrush(QColor(47,104,174,75));p.drawEllipse(QPointF(cx,ground+2),24+19*fall,3+2*fall);p.setOpacity(1);
    if(m_time<2000){
        qreal scale=1.7*(.85+.15*eased(progress(m_time,0,520),QEasingCurve::OutBack));
        const qreal squash=std::sin(impact*3.141592653589793);
        const qreal sx=scale*(1-.12*fall+.65*squash),sy=scale*(1+.12*fall-.77*squash);
        const qreal centerY=impact>0?ground-28*sy:155+(ground-155-28*scale*1.12)*fall;
        p.setOpacity(appear*fade*(1-impact));p.save();p.translate(cx,centerY);p.scale(sx,sy);
        Ui::paintLogo(p,QRectF(-32,-32,64,64),progress(m_time,0,470),morph);p.restore();p.setOpacity(1);
    }
    if(m_time>=1640){
        for(int ring=0;ring<2;++ring){const qreal t=progress(m_time,1640+ring*80,2120+ring*60);if(t<=0||t>=1)continue;
            const qreal radius=20+170*eased(t,QEasingCurve::OutCubic);p.setPen(QPen(QColor(58,144,241,int(180*(1-t)*fade)),1.8));p.setBrush(Qt::NoBrush);p.drawEllipse(QPointF(cx,ground),radius,4+radius*.10);
        }
        for(int i=0;i<6;++i){const qreal t=progress(m_time,1640,2000),angle=(i-2.5)*.42;const qreal x=cx+std::sin(angle)*110*t,y=ground-std::cos(angle)*75*t+90*t*t;p.setPen(Qt::NoPen);p.setBrush(QColor(72,160,248,int(190*(1-t)*fade)));p.drawEllipse(QPointF(x,y),2.1*(1-t),3.7*(1-t));}
    }
    const qreal caption=appear*(1-progress(m_time,580,980));p.setOpacity(caption);
    QFont name=font();name.setPixelSize(23);name.setWeight(QFont::DemiBold);p.setFont(name);p.setPen(m_dark?QColor("#e4edfa"):QColor("#203958"));p.drawText(QRectF(0,225,width(),35),Qt::AlignCenter,"LetsPlayMC");
    QFont sub=font();sub.setPixelSize(12);p.setFont(sub);p.setPen(QColor("#8399b6"));p.drawText(QRectF(0,267,width(),22),Qt::AlignCenter,QStringLiteral("让开服，简单一点"));
    p.setOpacity(.7*appear*(1-progress(m_time,1120,1640)));sub.setPixelSize(10);p.setFont(sub);p.drawText(QRectF(0,380,width(),20),Qt::AlignCenter,QStringLiteral("点击或按 Esc 跳过"));
}
void StartupAnimation::revealWindow(QWidget *window,const QPoint &origin,bool animated){
    if(!animated){window->show();return;}
    QPointer<QWidget> target(window);const QPoint finalPosition=window->pos();const QPoint startPosition=finalPosition+QPoint(0,28);
    window->move(startPosition);window->setWindowOpacity(0);const QPoint local=window->mapFromGlobal(origin);
    auto *animation=new QVariantAnimation(window);animation->setDuration(470);animation->setStartValue(0.0);animation->setEndValue(1.0);
    auto frame=[target,local,startPosition,finalPosition](const QVariant &value){if(!target)return;const qreal t=value.toReal(),open=eased(t,QEasingCurve::OutCubic),lift=eased(t,QEasingCurve::OutBack);
        target->setWindowOpacity(qMin(qreal(1),t*2));target->move(startPosition+(finalPosition-startPosition)*lift);
        const QRectF full=target->rect();const QRectF seed(QPointF(local)-QPointF(25,18),QSizeF(50,36));
        const QRectF bounds(seed.topLeft()+(full.topLeft()-seed.topLeft())*open,seed.size()+(full.size()-seed.size())*open);
        QPainterPath mask;mask.addRoundedRect(bounds,18,18);target->setMask(QRegion(mask.toFillPolygon().toPolygon()));
    };
    QObject::connect(animation,&QVariantAnimation::valueChanged,window,frame);frame(0.0);window->show();
    QObject::connect(animation,&QVariantAnimation::finished,window,[target,finalPosition]{if(target){target->clearMask();target->move(finalPosition);target->setWindowOpacity(1);target->raise();target->activateWindow();}});
    animation->start(QAbstractAnimation::DeleteWhenStopped);
}
