#include "mainwindow.h"
#include "widgets.h"
#include "downloadsources.h"
#include "brandlogo.h"
#include "corecatalog.h"
#include "portinspector.h"
#include "autoconfig.h"
#include "jarinspection.h"
#include "extensioncheck.h"
#include "marketplace.h"
#include "desktopsettings.h"
#include "frptunnel.h"
#include "systemusage.h"
#include <QtWidgets>
#include <QtConcurrent/QtConcurrentRun>
#include <QFutureWatcher>
#include <QDesktopServices>
#include <QSaveFile>
#include <QScopeGuard>
#include <QCryptographicHash>
#include <QUuid>
#include <QStandardPaths>
#include <QWindow>
#include <QNetworkReply>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace {
void setJavaChoice(QComboBox *combo,const QString &path){
    const auto value=path=="java"?QString():path;
    int index=combo->findData(value);
    if(index<0){combo->addItem(QFileInfo(value).fileName()+" · "+value,value);index=combo->count()-1;}
    combo->setCurrentIndex(index);
}
void populateJavaChoices(QComboBox *combo,const QList<JavaRuntime> &runtimes){
    const auto current=combo->currentData().toString();
    const QSignalBlocker blocker(combo);
    combo->clear();combo->addItem("自动选择合适 Java",QString());
    for(const auto &r:runtimes){
        combo->addItem(QString("Java %1 · %2 · %3").arg(r.version,r.vendor,r.path),r.path);
        combo->setItemData(combo->count()-1,r.path,Qt::ToolTipRole);
    }
    setJavaChoice(combo,current);
}
QString marketplacePlatform(const ServerProfile &profile,bool plugin){
    const auto known=JarInspection::knownCore(profile.core);
    const auto detected=plugin?profile.pluginApi:profile.modLoader;
    return (detected.isEmpty()?(plugin?known.pluginApi:known.modLoader):detected).toLower();
}
QString buildOriginLabel(){
    return LETSPLAYMC_OFFICIAL_BUILD?QStringLiteral("官方构建"):QStringLiteral("非官方构建");
}
QLabel *label(const QString &text, const char *name=nullptr, bool muted=false) {
    auto *l=new QLabel(text);if(name)l->setObjectName(QString::fromLatin1(name));
    l->setProperty("muted",muted);l->setWordWrap(!name||QString::fromLatin1(name)=="notice");return l;
}
QPushButton *button(const QString &text, Ui::Symbol symbol, bool primary=false) {
    auto *b=new QPushButton(text);b->setIcon(Ui::icon(symbol,primary?QColor("#202124"):QColor("#7a91b1"),17));
    b->setCursor(Qt::PointingHandCursor);b->setProperty("primary",primary);return b;
}
QWidget *scrollPage(QWidget *body) {
    auto *s=new QScrollArea;s->setWidgetResizable(true);s->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    s->setWidget(body);s->setFrameShape(QFrame::NoFrame);return s;
}
QVBoxLayout *pageLayout(QWidget *w) {auto *l=new QVBoxLayout(w);l->setContentsMargins(30,18,30,28);l->setSpacing(18);return l;}
void heading(QVBoxLayout *layout,const QString &title,const QString &description) {
    auto *l=new QVBoxLayout;l->setSpacing(6);l->addWidget(label(title,"heading"));l->addWidget(label(description,nullptr,true));layout->addLayout(l);
}
QVBoxLayout *cardLayout(QFrame *card) {auto *l=new QVBoxLayout(card);l->setContentsMargins(22,20,22,20);l->setSpacing(14);return l;}
QComboBox *addDownloadSources(QVBoxLayout *layout, const QString &key, const QString &name,
                              QPlainTextEdit **editor = nullptr) {
    auto *row=new QHBoxLayout;
    auto *choice=new QComboBox;
    choice->setObjectName(name+"SourcePreference");
    row->addWidget(label("下载源优先级"));row->addWidget(choice,1);layout->addLayout(row);

    auto *field=new QFrame;
    field->setObjectName("mirrorField");
    auto *fieldLayout=new QVBoxLayout(field);
    fieldLayout->setContentsMargins(0,0,0,0);fieldLayout->setSpacing(0);
    auto *official=label("官方源","fixedOfficialSource",true);
    official->setAccessibleDescription("官方源固定保留，下面的镜像地址可编辑");
    fieldLayout->addWidget(official);
    auto *mirrors=new Ui::MultilineEdit;
    mirrors->setObjectName(name+"MirrorList");
    mirrors->setMaximumHeight(94);
    mirrors->setPlaceholderText("每行一个 HTTPS 镜像地址，例如 https://ghproxy.net");
    fieldLayout->addWidget(mirrors);
    layout->addWidget(field);
    if(editor)*editor=mirrors;

    QSettings settings;
    const auto bases=DownloadSources::mirrorBases(settings.value(key+"/mirrors",DownloadSources::defaults).toStringList());
    const auto fillChoices=[choice](const QStringList &items,const QString &selected){
        QSignalBlocker blocker(choice);
        choice->clear();
        choice->addItems({DownloadSources::fastest,DownloadSources::official});
        for(const auto &item:items)choice->addItem(DownloadSources::mirrorPrefix+item);
        choice->setCurrentText(DownloadSources::preference(selected,items));
    };
    auto *invalidAddress=label("已忽略无效的镜像地址，请填写完整的 HTTPS 地址。","notice",true);
    invalidAddress->hide();
    layout->addWidget(invalidAddress);
    mirrors->setPlainText(bases.join('\n'));
    fillChoices(bases,settings.value(key+"/sourcePreference").toString());
    QObject::connect(choice,&QComboBox::currentTextChanged,choice,[key](const QString &text){
        QSettings().setValue(key+"/sourcePreference",text);
    });
    // Leave the editor and its caret alone while typing.
    QObject::connect(mirrors,&QPlainTextEdit::textChanged,choice,[key,choice,mirrors,invalidAddress,fillChoices]{
        const auto lines=mirrors->toPlainText().split('\n');
        const auto items=DownloadSources::mirrorBases(lines);
        invalidAddress->setVisible(std::any_of(lines.cbegin(),lines.cend(),[](const QString &line){
            return !line.trimmed().isEmpty()&&DownloadSources::mirrorBase(line).isEmpty();
        }));
        QSettings settings;
        fillChoices(items,settings.value(key+"/sourcePreference",choice->currentText()).toString());
        settings.setValue(key+"/mirrors",items);
    });
    return choice;
}
class ComponentMotion final : public QGraphicsEffect {
public:
    ComponentMotion(int delay,QWidget *parent):QGraphicsEffect(parent),m_delay(delay) {}
    void setTime(int elapsed) {
        m_time=qBound(0,elapsed-m_delay,320);
        update();
    }
protected:
    QRectF boundingRectFor(const QRectF &rect) const override { return rect.adjusted(0,-5,0,13); }
    void draw(QPainter *painter) override {
        const auto ease=[](qreal from,qreal to,qreal fraction){
            return from+(to-from)*QEasingCurve(QEasingCurve::InOutSine).valueForProgress(fraction);
        };
        qreal offset;
        if(m_time<95)offset=ease(-3,10,m_time/95.0);
        else if(m_time<220)offset=ease(10,-2.5,(m_time-95)/125.0);
        else offset=ease(-2.5,0,(m_time-220)/100.0);
        painter->save();
        painter->translate(0,offset);
        painter->setOpacity(painter->opacity()*qMin(1.0,0.68+m_time/420.0));
        drawSource(painter);
        painter->restore();
    }
private:
    int m_delay;
    int m_time=0;
};

void collectComponents(QLayout *layout,QWidget *clip,QList<QWidget *> &components) {
    if(!layout)return;
    layout->activate();
    for(int i=0;i<layout->count();++i){
        auto *item=layout->itemAt(i);
        if(auto *group=item->layout())collectComponents(group,clip,components);
        else if(auto *widget=item->widget();widget&&widget->isVisibleTo(clip)&&!widget->graphicsEffect()){
            const QRect bounds(widget->mapTo(clip,QPoint()),widget->size());
            if(bounds.intersects(clip->rect()))components<<widget;
        }
    }
}
void clearLayout(QLayout *layout) {
    while(auto *item=layout->takeAt(0)){if(item->layout()){clearLayout(item->layout());delete item->layout();}if(item->widget())delete item->widget();delete item;}
}
QString coreName(const QString &id){for(const auto &c:coreCatalog())if(c.id==id)return c.name;return id;}
QString versionCacheKey(const QString &core,bool snapshots){return "versions/"+core+(snapshots?"/all":"/releases");}
QMap<QString,QString> frpWebsiteUrls(){return {{"ChmlFrp","https://panel.chmlfrp.net/"},{"SakuraFRP","https://www.natfrp.com/"},{"LoCyanFrp","https://locyanfrp.cn/"},{"ME Frp","https://www.mefrp.com/"},{"OpenFRP","https://openfrp.net/"},{"PassNAT","https://www.passnat.com/"}};}
QMap<QString,QString> frpLoginUrls(){return {{"ChmlFrp","https://panel.chmlfrp.net/login"},{"SakuraFRP","https://www.natfrp.com/user/login"},{"LoCyanFrp","https://locyanfrp.cn/login"},{"ME Frp","https://www.mefrp.com/login"},{"OpenFRP","https://console.openfrp.net/login"},{"PassNAT","https://dashboard.passnat.com/login"}};}
void populateFrpProviders(QComboBox *combo){const auto websites=frpWebsiteUrls(),logins=frpLoginUrls();for(auto it=websites.cbegin();it!=websites.cend();++it){combo->addItem(it.key());const int index=combo->count()-1;combo->setItemData(index,it.value(),Qt::UserRole);combo->setItemData(index,logins.value(it.key()),Qt::UserRole+1);}}
bool hasFrpApi(const QString &provider){return provider=="OpenFRP"||provider=="SakuraFRP"||provider=="ChmlFrp";}
Frp::OpenNode frpNodeRules(const QString &provider,const QJsonObject &node,const QJsonObject &account){
    if(provider=="SakuraFRP")return {1,65535,Frp::sakuraGameNode(node,account),false};
    if(provider=="ChmlFrp")return {1,65535,!node.value("name").toString().isEmpty(),false};
    return Frp::openNode(node,account);
}
QString rateText(double bytes){
    if(bytes<1024)return QString::number(bytes,'f',0)+" B/s";
    if(bytes<1048576)return QString::number(bytes/1024,'f',1)+" KiB/s";
    return QString::number(bytes/1048576,'f',1)+" MiB/s";
}

class UsagePlot final : public QWidget {
public:
    UsagePlot(bool percent, QColor first, QColor second = {}) : m_percent(percent), m_first(first), m_second(second) {
        setMinimumHeight(152);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
    }
    QSize sizeHint() const override { return {190,160}; }
    void append(std::optional<SystemUsage::Rates> values){
        m_history.append({QDateTime::currentDateTime(),values});
        while(m_history.size()>60)m_history.removeFirst();
        update();
    }
    void setDark(bool value){m_dark=value;update();}
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        QFont text=font();text.setPixelSize(10);p.setFont(text);
        const QColor grid=m_dark?QColor("#353b43"):QColor("#e6eaf0");
        const QColor ink=m_dark?QColor("#aeb7c5"):QColor("#647182");
        const QRectF area(63,8,qMax(1,width()-69),height()-31);
        double peak=1024;
        if(!m_percent)for(const auto &entry:m_history)if(entry.values)peak=qMax(peak,qMax(entry.values->first,entry.values->second)*1.10);
        if(m_percent)peak=100;
        else {
            const double exponent=std::pow(10.0,std::floor(std::log10(peak)));
            peak=std::ceil(peak/exponent)*exponent;
        }
        for(int i=0;i<=4;++i){
            const qreal y=area.top()+area.height()*i/4;
            const double value=peak*(4-i)/4;
            p.setPen(grid);p.drawLine(QPointF(area.left(),y),QPointF(area.right(),y));
            p.setPen(ink);p.drawText(QRectF(0,y-7,57,14),Qt::AlignRight|Qt::AlignVCenter,m_percent?QString::number(value,'f',0)+"%":rateText(value));
        }
        if(m_history.isEmpty())return;
        const auto right=m_history.back().time;const auto left=right.addSecs(-59);
        p.setPen(ink);
        p.drawText(QRectF(area.left(),area.bottom()+5,area.width(),16),Qt::AlignLeft,left.toString("HH:mm:ss"));
        p.drawText(QRectF(area.left(),area.bottom()+5,area.width(),16),Qt::AlignRight,right.toString("HH:mm:ss"));
        auto draw=[&](QColor color,bool second){
            QPainterPath line;QPointF from,to;int points=0;
            auto flush=[&]{
                if(points==1){p.setPen(QPen(color,4,Qt::SolidLine,Qt::RoundCap));p.drawPoint(from);}
                if(points>1){
                    auto fill=line;fill.lineTo(to.x(),area.bottom());fill.lineTo(from.x(),area.bottom());fill.closeSubpath();
                    QLinearGradient fade(0,area.top(),0,area.bottom());auto transparent=color;color.setAlpha(69);transparent.setAlpha(7);fade.setColorAt(0,color);fade.setColorAt(1,transparent);
                    p.fillPath(fill,fade);color.setAlpha(255);p.setPen(QPen(color,1.5));p.setBrush(Qt::NoBrush);p.drawPath(line);
                }
                points=0;line=QPainterPath();
            };
            p.save();p.setClipRect(area.adjusted(-1,-1,1,1));
            for(const auto &entry:m_history){
                if(entry.time<left||entry.time>right)continue;
                if(!entry.values){flush();continue;}
                const qreal x=area.left()+area.width()*left.msecsTo(entry.time)/59000.0;
                const double fraction=qBound(0.0,(second?entry.values->second:entry.values->first)/peak,1.0);
                to={x,area.bottom()-fraction*area.height()};if(points++==0){from=to;line.moveTo(to);}else line.lineTo(to);
            }
            flush();p.restore();
        };
        draw(m_first,false);if(m_second.isValid())draw(m_second,true);
    }
private:
    struct Entry { QDateTime time;std::optional<SystemUsage::Rates> values; };
    QList<Entry> m_history;
    bool m_percent,m_dark=false;
    QColor m_first,m_second;
};
QString bundledFrpcPath(){
    auto path=QDir(QCoreApplication::applicationDirPath()).filePath("frpc");
#ifdef Q_OS_WIN
    path+=".exe";
#elif defined(Q_OS_LINUX)
    if(!QFileInfo(path).isFile()&&QFileInfo("/usr/lib/letsplaymc/frpc").isFile())path="/usr/lib/letsplaymc/frpc";
#endif
    return path;
}
}

MainWindow::MainWindow(bool offline,QWidget *parent):QMainWindow(parent),m_manager(this),m_offline(offline) {
    setWindowTitle("LetsPlayMC · Minecraft 开服助手");
    setWindowFlags(Qt::Window|Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);setAcceptDrops(true);
    setMinimumSize(1000,740);resize(1220,840);
    setWindowIcon(Ui::brandIcon());
    m_updater=new Updater(this);
    auto *outer=new QWidget;auto *outerLayout=new QVBoxLayout(outer);outerLayout->setContentsMargins(12,12,12,12);
    m_surface=new Ui::Surface;outerLayout->addWidget(m_surface);setCentralWidget(outer);
    auto *shadow=new QGraphicsDropShadowEffect;shadow->setBlurRadius(24);shadow->setOffset(0,4);shadow->setColor(QColor(18,37,64,36));m_surface->setGraphicsEffect(shadow);
    applyFont();
    auto *frame=new QVBoxLayout(m_surface);frame->setContentsMargins(0,0,0,0);frame->setSpacing(0);
    auto *body=new QWidget;auto *shell=new QHBoxLayout(body);shell->setContentsMargins(0,0,0,0);shell->setSpacing(0);
    m_sidebar=new QWidget;m_sidebar->setObjectName("sidebar");m_sidebar->setFixedWidth(198);
    auto *side=new QVBoxLayout(m_sidebar);side->setContentsMargins(8,13,8,10);side->setSpacing(4);
    m_navContainer=new QWidget;m_navLayout=new QVBoxLayout(m_navContainer);m_navLayout->setContentsMargins(0,0,0,0);m_navLayout->setSpacing(6);side->addWidget(m_navContainer,1);
    m_nav=new QButtonGroup(this);m_nav->setExclusive(true);connect(m_nav,&QButtonGroup::idClicked,this,[this](int id){if(id==105)showPage(8);else showPage(id);});
    auto *versionLabel=label(QString("v%1  ·  by shenshui6").arg(QStringLiteral(LETSPLAYMC_VERSION)),nullptr,true);versionLabel->setObjectName("appVersion");side->addWidget(versionLabel);
    rebuildNavigation();
    shell->addWidget(m_sidebar);
    auto *content=new QWidget;auto *right=new QVBoxLayout(content);right->setContentsMargins(0,0,0,0);right->setSpacing(0);
    m_titlebar=new QWidget;m_titlebar->setObjectName("titlebar");m_titlebar->setFixedHeight(48);m_titlebar->installEventFilter(this);
    auto *top=new QHBoxLayout(m_titlebar);top->setContentsMargins(12,4,8,4);
    m_navigationBack=button("",Ui::Symbol::Back);
    m_navigationBack->setObjectName("navigationBack");
    m_navigationBack->setFixedSize(34,32);
    top->addWidget(m_navigationBack);
    connect(m_navigationBack,&QPushButton::clicked,this,&MainWindow::navigateBack);
    m_toast=new QLabel(m_surface);
    m_toast->setObjectName("navigationToast");
    m_toast->setAlignment(Qt::AlignCenter);
    m_toast->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_toast->hide();
    m_toastTimer=new QTimer(this);
    m_toastTimer->setSingleShot(true);
    connect(m_toastTimer,&QTimer::timeout,m_toast,&QWidget::hide);
    auto *logo=new QLabel;logo->setPixmap(Ui::brandIcon().pixmap(24,24));top->addWidget(logo);
    auto *brand=label("LetsPlayMC","appBrand");brand->setAttribute(Qt::WA_TransparentForMouseEvents);top->addWidget(brand);
    m_pageCaption=label("工作台",nullptr,true);m_pageCaption->setAttribute(Qt::WA_TransparentForMouseEvents);top->addWidget(m_pageCaption);top->addStretch();
    auto *buildOrigin=label(buildOriginLabel(),"buildOrigin",true);buildOrigin->setAttribute(Qt::WA_TransparentForMouseEvents);top->addWidget(buildOrigin);
    for(int i=0;i<3;++i){auto *b=button("",i==0?Ui::Symbol::Minimize:i==1?Ui::Symbol::Maximize:Ui::Symbol::Close);b->setFixedSize(32,30);b->setObjectName(i==2?"closeButton":"windowButton");b->setToolTip(i==0?"最小化":i==1?"最大化 / 还原":"关闭");top->addWidget(b);if(i==0)connect(b,&QPushButton::clicked,this,[this]{if(!minimizeToTray())showMinimized();});else if(i==1)connect(b,&QPushButton::clicked,this,[this]{isMaximized()?showNormal():showMaximized();});else connect(b,&QPushButton::clicked,this,&QWidget::close);}
    frame->addWidget(m_titlebar);frame->addWidget(body,1);m_pages=new QStackedWidget;right->addWidget(m_pages,1);
    m_pages->addWidget(homePage());m_pages->addWidget(createPage());m_pages->addWidget(modsPage());m_pages->addWidget(consolePage());m_pages->addWidget(settingsPage());m_pages->addWidget(aboutPage());m_pages->addWidget(serverListPage());m_pages->addWidget(serverPropertiesPage());m_pages->addWidget(tunnelPage());m_pages->addWidget(downloadPage());
    auto *statusRow=new QHBoxLayout;statusRow->setContentsMargins(30,5,24,13);m_globalStatus=label("●  准备就绪 · 文件与配置保存在本机",nullptr,true);m_globalStatus->setWordWrap(false);m_globalStatus->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);statusRow->addWidget(m_globalStatus,1);auto *statusEnd=label("Minecraft Server Assistant",nullptr,true);statusEnd->setWordWrap(false);statusEnd->setStyleSheet("font-size:11px;");statusRow->addWidget(statusEnd);right->addLayout(statusRow);
    shell->addWidget(content,1);
    connect(&m_manager,&ServerManager::versionsReady,this,[this](const QString &core,const QStringList &versions){
        if(core!=m_core||m_core=="custom"||!m_editId.isEmpty())return;
        m_refresh->setEnabled(true);
        if(versions.isEmpty()){m_versionHint->setText(m_versions->count()?"上游暂未返回版本，正在显示上次缓存的列表。":"上游暂未提供匹配版本，请切换核心或重试。");return;}
        QSettings().setValue(versionCacheKey(core,m_snapshots->isChecked()),versions);
        const QString prev=m_versions->currentText();m_versions->clear();m_versions->addItems(versions);
        const int ix=m_versions->findText(prev);if(ix>=0)m_versions->setCurrentIndex(ix);
        m_versionHint->setText(QString("已从上游获取 %1 个版本 · 点击下拉选择").arg(versions.size()));
    });
    connect(&m_manager,&ServerManager::installationProgress,this,[this](int value,const QString &text){m_progress->setRange(0,value<0?0:100);if(value>=0)m_progress->setValue(value);m_progressLabel->setText(text);m_globalStatus->setText(text);});
    connect(&m_manager,&ServerManager::busyChanged,this,[this](bool busy){m_install->setEnabled(!busy&&(m_core!="custom"||!m_customGameVersion.isEmpty()));m_install->setText(busy?"正在处理…":"同意协议并创建服务端");m_progress->setVisible(busy);});
    connect(&m_manager,&ServerManager::installFinished,this,[this](const QString &id,bool ok,const QString &text){m_progressLabel->setText(text);if(ok){updateProfiles();m_consoleTarget->setCurrentIndex(m_consoleTarget->findData(id));m_selectedServerId=id;showPage(7);message(text);}else if(text.contains("获取官方元数据失败")){message(text);m_versionHint->setText(text+" 可稍后重试；已缓存的版本列表仍可继续使用。");}else message(text,true);if(ok)resetEditor();});
    connect(&m_manager,&ServerManager::versionFetchFailed,this,[this](const QString &core,const QString &detail){
        if(core!=m_core||m_core=="custom"||!m_editId.isEmpty())return;
        m_refresh->setEnabled(true);
        const QString source=core=="leaf"?"Leaf GitHub Releases":"上游版本接口";
        const QString reason=detail.contains("HTTP 403")?"上游暂时限制了请求（HTTP 403）":detail;
        m_versionHint->setText(QString("%1暂时不可用（%2）。%3").arg(source,reason,m_versions->count()?"继续使用已缓存的版本列表，可稍后刷新。":"当前没有缓存版本，请稍后刷新。"));
    });
    connect(&m_manager,&ServerManager::errorOccurred,this,[this](const QString &text){
        m_refresh->setEnabled(true);
        if(text.contains("获取官方元数据失败")){message(text);if(m_versionHint)m_versionHint->setText(text+"；可稍后刷新版本列表。");return;}
        message(text,true);
    });
    connect(&m_manager,&ServerManager::profilesChanged,this,&MainWindow::updateProfiles);
    connect(&m_manager,&ServerManager::runningChanged,this,[this](const QString &id,bool){
        m_serverCommands.remove(id);
        if(id==selectedConsoleId()){m_commandMatches.clear();m_pendingCommandServer.clear();}
        rebuildServers();
    });
    connect(&m_manager,&ServerManager::commandsListed,this,[this](const QString &id,const QStringList &commands){
        m_serverCommands[id]=commands;
        if(id!=m_pendingCommandServer)return;
        m_pendingCommandServer.clear();
        if(id==selectedConsoleId()&&m_command->hasFocus()&&m_command->text()==m_pendingCommandText){
            if(completeCommand(false))m_globalStatus->setText("已读取当前服务端的指令。");
            else m_globalStatus->setText(commands.isEmpty()?"服务端未返回可识别的指令列表。":"没有匹配的服务端指令。");
        }
    });
    connect(&m_manager,&ServerManager::logLine,this,[this](const QString &id,const QString &line){auto &logs=m_logs[id];logs.append(line);while(logs.size()>3000)logs.removeFirst();if(selectedConsoleId()==id)m_console->appendPlainText(line);if(line.startsWith("[LetsPlayMC] 备份完成：")){m_globalStatus->setText(line);m_globalStatus->setToolTip(line);}});
    QSettings settings;const QString savedMode=settings.value("ui/themeMode",settings.contains("ui/dark")?(settings.value("ui/dark").toBool()?"dark":"light"):"system").toString();m_accentValue=settings.value("ui/accent","#1677ff").toString();setThemeMode(savedMode,false);updateProfiles();showPage(0);
    connect(m_updater,&Updater::statusChanged,this,[this](const QString &text){if(m_updateStatus)m_updateStatus->setText(text);if(m_updateDialogStatus)m_updateDialogStatus->setText(text);});
    connect(m_updater,&Updater::downloadProgress,this,[this](qint64 received,qint64 total){if(!m_updateDownloadProgress)return;if(total>0){m_updateDownloadProgress->setRange(0,100);m_updateDownloadProgress->setValue(int(qBound(qint64(0),received*100/total,qint64(100))));m_updateDialogStatus->setText(QString("正在下载更新… %1 / %2 MB").arg(received/(1024*1024)).arg(total/(1024*1024)));}else{m_updateDownloadProgress->setRange(0,0);m_updateDialogStatus->setText("正在接收更新数据…");}});
    connect(m_updater,&Updater::failed,this,[this](const QString &text){if(m_updateStatus)m_updateStatus->setText(text);if(m_downloadUpdate)m_downloadUpdate->setEnabled(m_updater->hasUpdate());if(m_updateDialogStatus)m_updateDialogStatus->setText("更新失败："+text);if(m_updateDownloadProgress)m_updateDownloadProgress->setRange(0,100);if(m_updateDialogClose){m_updateDialogClose->setEnabled(true);m_updateDialogClose->setText("关闭");}if(!m_offline)message(text,true);});
    connect(m_updater,&Updater::noUpdate,this,[]{});
    connect(m_updater,&Updater::updateAvailable,this,[this](const QString &version,const QString &notes){if(m_downloadUpdate)m_downloadUpdate->setEnabled(true);if(m_updateStatus)m_updateStatus->setText("发现新版本 v"+version);if(m_offline)return;QMessageBox box(QMessageBox::Information,"发现新版本",QString("检测到新版本 v%1\n\n更新内容：\n%2").arg(version,notes.trimmed().isEmpty()?"此版本未提供更新说明。":notes.left(1200)),QMessageBox::NoButton,this);auto *later=box.addButton("稍后再说",QMessageBox::RejectRole);auto *now=box.addButton("立即更新",QMessageBox::AcceptRole);now->setProperty("primary",true);now->style()->unpolish(now);now->style()->polish(now);box.setDefaultButton(now);box.setEscapeButton(later);box.exec();if(box.clickedButton()==now)startUpdateDownload();});
    connect(m_updater,&Updater::updateReady,this,[this](const QString &path,const QString &version){
        m_updateApplying=true;
        if(m_downloadUpdate)m_downloadUpdate->setEnabled(false);
        if(m_updateStatus)m_updateStatus->setText("更新包已校验，准备重启…");
        if(m_updateDialogStatus)m_updateDialogStatus->setText(QString("v%1 更新包已校验完成，正在准备重启…").arg(version));
        if(m_updateDownloadProgress){m_updateDownloadProgress->setRange(0,100);m_updateDownloadProgress->setValue(100);}
        if(m_updateDialogClose)m_updateDialogClose->setEnabled(false);
        QTimer::singleShot(900,this,[this,path]{
            QString error;
            if(m_manager.busy()||m_importing)error="请等待安装、导入或备份任务完成后重试。";
            for(const auto &p:m_manager.profiles())if(m_manager.isRunning(p.id))error="请先安全停止服务端后重试。";
            if(error.isEmpty()&&m_updater->launchVerifiedUpdate(path,QCoreApplication::applicationPid(),&error)){
                if(m_frpcProcess&&m_frpcProcess->state()!=QProcess::NotRunning){m_frpcProcess->terminate();if(!m_frpcProcess->waitForFinished(2500)){m_frpcProcess->kill();m_frpcProcess->waitForFinished(1000);}}
                QApplication::quit();return;
            }
            m_updateApplying=false;
            if(m_downloadUpdate)m_downloadUpdate->setEnabled(true);
            if(m_updateDialogStatus)m_updateDialogStatus->setText("暂不能应用更新："+error);
            if(m_updateDialogClose){m_updateDialogClose->setText("关闭");m_updateDialogClose->setEnabled(true);}
            message(error,true);
        });
    });
    if(!m_offline){
        const auto log=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/updates/last-error.txt";
        if(QFileInfo(log).size()>0){
            QTimer::singleShot(1200,this,[this,log]{
                QFile::remove(log);
                message("上次更新未完成，当前仍在使用原版本。可在设置中重新检查更新。",true);
            });
        }else if(settings.value("updates/autoCheck",true).toBool())QTimer::singleShot(2500,this,[this]{QSettings s;m_updater->checkForUpdates(false,s.value("updates/devEnabled",false).toBool());});
    }
    connect(qApp,&QApplication::paletteChanged,this,[this](const QPalette &){if(m_themeModeValue=="system")setThemeMode("system",false);});
    qApp->installEventFilter(this);
    m_frpcProcess=new QProcess(this);
    connect(m_frpcProcess,&QProcess::readyReadStandardOutput,this,[this]{appendFrpcLog(QString::fromUtf8(m_frpcProcess->readAllStandardOutput()));});
    connect(m_frpcProcess,&QProcess::readyReadStandardError,this,[this]{appendFrpcLog(QString::fromUtf8(m_frpcProcess->readAllStandardError()));});
    connect(m_frpcProcess,&QProcess::errorOccurred,this,[this](QProcess::ProcessError error){if(error==QProcess::FailedToStart)appendFrpcLog("[LetsPlayMC] 内置 FRPC 无法启动："+m_frpcProcess->errorString());refreshFrpcControls();});
    connect(m_frpcProcess,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,[this](int code,QProcess::ExitStatus status){appendFrpcLog(QString("[LetsPlayMC] FRPC 已退出，退出码 %1%2").arg(code).arg(status==QProcess::CrashExit?"（异常退出）":""));refreshFrpcControls();});
    m_portTimer=new QTimer(this);m_portTimer->setInterval(3000);connect(m_portTimer,&QTimer::timeout,this,&MainWindow::checkPort);m_portTimer->start();
    m_pollTimer=new QTimer(this);m_pollTimer->setInterval(5000);connect(m_pollTimer,&QTimer::timeout,this,&MainWindow::pollServer);m_pollTimer->start();
    m_serverQuery=new ServerQuery(this);connect(m_serverQuery,&ServerQuery::finished,this,[this](const ServerStatus &status){if(!m_listProbeId.isEmpty()){const auto id=m_listProbeId;m_listProbeId.clear();m_playerCounts[id]=status.online?status.onlinePlayers:-1;if(m_serverTable)updateProfiles();probeNextServer();return;}if(m_queryId==selectedConsoleId())displayStatus(status);});
    connect(&m_manager,&ServerManager::playersListed,this,[this](const QString &id,const QStringList &players){m_playerCounts[id]=players.size();if(m_serverTable)updateProfiles();if(id!=selectedConsoleId())return;m_onlinePlayers->clear();m_onlinePlayers->addItems(players);m_onlinePlayers->setProperty("authoritative",true);m_playerSource->setText(QString("服务端 list 指令 · %1 人在线").arg(players.size()));});
    QTimer::singleShot(100,this,&MainWindow::checkPort);
    refreshVersions();
    if(!m_offline)QTimer::singleShot(400,this,[this]{discoverJava();});
}

void MainWindow::ensureUpdateProgressDialog(){
    if(m_updateDialog)return;
    m_updateDialog=new QDialog(this);m_updateDialog->setObjectName("updateProgressDialog");m_updateDialog->setWindowTitle("LetsPlayMC 更新");m_updateDialog->setWindowModality(Qt::WindowModal);m_updateDialog->setFixedSize(470,225);m_updateDialog->setWindowIcon(Ui::brandIcon());
    auto *layout=new QVBoxLayout(m_updateDialog);layout->setContentsMargins(26,22,26,22);layout->setSpacing(14);
    auto *title=label("正在为你准备更新","section");title->setObjectName("updateProgressTitle");layout->addWidget(title);
    m_updateDialogStatus=label("正在连接下载源并检查更新文件…",nullptr,true);m_updateDialogStatus->setObjectName("updateProgressStatus");layout->addWidget(m_updateDialogStatus);
    m_updateDownloadProgress=new QProgressBar;m_updateDownloadProgress->setObjectName("updateProgressBar");m_updateDownloadProgress->setRange(0,100);m_updateDownloadProgress->setValue(0);m_updateDownloadProgress->setTextVisible(false);layout->addWidget(m_updateDownloadProgress);
    auto *foot=label("下载完成后会校验文件，再自动重启以应用更新。","",true);foot->setWordWrap(true);layout->addWidget(foot);
    auto *buttons=new QHBoxLayout;buttons->addStretch();m_updateDialogClose=button("隐藏窗口",Ui::Symbol::Arrow);m_updateDialogClose->setObjectName("hideUpdateProgress");buttons->addWidget(m_updateDialogClose);layout->addLayout(buttons);
    connect(m_updateDialogClose,&QPushButton::clicked,m_updateDialog,&QDialog::hide);
}
void MainWindow::startUpdateDownload(){
    if(!m_updater||!m_updater->hasUpdate()){message("请先检查更新并确认发现了新版本。",true);return;}
    if(!m_updater->canApplyUpdate()){
        if(!QDesktopServices::openUrl(QUrl("https://github.com/shenui6/LetsPlayMC/releases")))message("无法打开官方发布页。",true);
        return;
    }
    if(m_updateApplying||m_updater->inProgress())return;
    if(m_manager.busy()||m_importing){message("安装或导入任务仍在运行，请完成后再更新。",true);return;}
    for(const auto &p:m_manager.profiles())if(m_manager.isRunning(p.id)){message("请先安全停止所有运行中的服务端，再开始更新。",true);return;}
    ensureUpdateProgressDialog();m_updateDialogStatus->setText("正在连接下载源、检查校验文件并准备下载…");m_updateDownloadProgress->setRange(0,0);m_updateDialogClose->setEnabled(true);m_updateDialogClose->setText("隐藏窗口");m_updateDialog->show();m_updateDialog->raise();
    QStringList mirrors;for(const auto &line:m_mirrorList->toPlainText().split('\n'))if(!line.trimmed().isEmpty())mirrors<<line.trimmed();m_updater->downloadAndInstall(m_updateSource->currentText(),mirrors);
}

QWidget *MainWindow::homePage() {
    auto *page=new QWidget;auto *layout=pageLayout(page);
    auto *banner=new QFrame;banner->setObjectName("dashboardBanner");auto *b=cardLayout(banner);auto *toolbar=new QHBoxLayout;
    auto *title=new QVBoxLayout;title->setSpacing(4);title->addWidget(label("首页 / 实时监控","eyebrow"));title->addWidget(label("本机资源概览","heading"));title->addWidget(label("系统总用量 · 每秒更新 · 最近 60 秒",nullptr,true));toolbar->addLayout(title,1);
    auto *all=button("服务器列表",Ui::Symbol::Mods);auto *create=button("新建服务器",Ui::Symbol::Plus,true);toolbar->addWidget(all);toolbar->addWidget(create);b->addLayout(toolbar);layout->addWidget(banner);
    connect(create,&QPushButton::clicked,this,[this]{resetEditor();showPage(1);});connect(all,&QPushButton::clicked,this,[this]{showPage(6);});
    auto *grid=new QHBoxLayout;grid->setSpacing(12);
    struct Card { QLabel *value;QLabel *detail;UsagePlot *plot; };
    const auto metric=[grid](const QString &title,const char *id,bool percent,QColor first,QColor second={}){
        auto *card=Ui::card();card->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);auto *box=cardLayout(card);box->setContentsMargins(14,13,14,13);box->setSpacing(5);
        box->addWidget(label(title,"section"));auto *value=label("正在采样","metricValue");value->setTextInteractionFlags(Qt::TextSelectableByMouse);box->addWidget(value);
        auto *detail=label("—",nullptr,true);detail->setMinimumHeight(21);box->addWidget(detail);
        auto *plot=new UsagePlot(percent,first,second);plot->setObjectName(id);plot->setAccessibleName(title+"最近 60 秒区域图");box->addWidget(plot);
        grid->addWidget(card,1);return Card{value,detail,plot};
    };
    const auto cpu=metric("CPU 占用","cpuUsagePlot",true,"#1677ff");
    const auto ram=metric("内存占用","memoryUsagePlot",true,"#8548f5");
    const auto disk=metric("磁盘读写","diskUsagePlot",false,"#e38b18","#ec3d92");
    const auto net=metric("网络流量","networkUsagePlot",false,"#0297bb","#05a875");
    layout->addLayout(grid);
    auto *timer=new QTimer(page);timer->setInterval(1000);auto sampler=std::make_shared<SystemUsageSampler>();
    auto tick=[this,cpu,ram,disk,net,sampler]{
        const auto usage=sampler->sample();
        for(auto *plot:{cpu.plot,ram.plot,disk.plot,net.plot})plot->setDark(m_dark);
        const auto percent=[](double n){return QString::number(n,'f',1)+"%";};
        if(usage.cpuPercent){
            cpu.value->setText(percent(*usage.cpuPercent));cpu.detail->setText(QString("等效 %1 / %2 逻辑核").arg(*usage.cpuPercent*usage.logicalCores/100.0,0,'f',1).arg(usage.logicalCores));
            cpu.plot->append(SystemUsage::Rates{*usage.cpuPercent,0});
        }else{cpu.value->setText("—");cpu.detail->setText(QString("%1 个逻辑核心").arg(usage.logicalCores));cpu.plot->append(std::nullopt);}
        if(usage.memory){
            const auto mem=*usage.memory;const double used=100.0*mem.used/mem.total;
            ram.value->setText(percent(used));ram.detail->setText(QString("%1 / %2 MiB").arg(mem.used/1048576).arg(mem.total/1048576));ram.plot->append(SystemUsage::Rates{used,0});
        }else{ram.value->setText("—");ram.detail->setText("系统未提供数据");ram.plot->append(std::nullopt);}
        auto rates=[](const Card &card,const auto &data,const char *first,const char *second){
            card.value->setText(data?rateText(data->first):QString("—"));
            card.detail->setText(data?QString("%1 · %2 %3").arg(QString::fromUtf8(first),QString::fromUtf8(second),rateText(data->second)):QString("暂无有效采样"));
            card.plot->append(data);
        };
        rates(disk,usage.disk,"读取","写入");rates(net,usage.network,"上传","下载");
    };
    connect(timer,&QTimer::timeout,page,tick);tick();timer->start();
    auto *servers=new QHBoxLayout;servers->addWidget(label("服务器","section"));m_instanceCount=label("0 个服务端","badge");servers->addWidget(m_instanceCount);servers->addStretch();layout->addLayout(servers);
    m_serverContainer=new QWidget;m_serverLayout=new QVBoxLayout(m_serverContainer);m_serverLayout->setContentsMargins(0,0,0,0);m_serverLayout->setSpacing(12);layout->addWidget(m_serverContainer);
    layout->addStretch();return scrollPage(page);
}

QWidget *MainWindow::serverListPage() {
    auto *page=new QWidget;auto *root=pageLayout(page);root->setContentsMargins(24,14,24,20);root->setSpacing(12);
    auto *toolbar=new QHBoxLayout;auto *title=label("服务器列表","heading");toolbar->addWidget(title);toolbar->addStretch();
    m_serverSearch=new QLineEdit;m_serverSearch->setObjectName("serverSearch");m_serverSearch->setPlaceholderText("搜索服务器名称或核心");m_serverSearch->setClearButtonEnabled(true);m_serverSearch->setMinimumWidth(250);toolbar->addWidget(m_serverSearch);
    auto *refresh=button("刷新",Ui::Symbol::Refresh);toolbar->addWidget(refresh);
    auto *create=button("新建服务器",Ui::Symbol::Plus,true);create->setObjectName("newServerButton");toolbar->addWidget(create);root->addLayout(toolbar);
    auto *hint=label("管理本机的 Minecraft 服务端 · 点击任意行查看属性、扩展与控制台。","notice");root->addWidget(hint);
    auto *body=new QHBoxLayout;body->setSpacing(14);
    auto *filterCard=Ui::card();filterCard->setFixedWidth(184);auto *fl=cardLayout(filterCard);fl->setContentsMargins(12,16,12,16);fl->setSpacing(5);fl->addWidget(label("核心类型","eyebrow"));m_coreFilters=new QListWidget;m_coreFilters->setObjectName("serverCoreFilters");m_coreFilters->addItems({"全部","Fabric 核心","Forge 核心","NeoForge 核心","其他核心"});m_coreFilters->setCurrentRow(0);fl->addWidget(m_coreFilters);body->addWidget(filterCard);
    auto *listCard=Ui::card();auto *ll=cardLayout(listCard);ll->setContentsMargins(0,0,0,0);ll->setSpacing(0);
    m_serverTable=new QTableWidget;m_serverTable->setObjectName("serverTable");m_serverTable->setColumnCount(5);m_serverTable->setHorizontalHeaderLabels({"服务器","核心","创建时间","当前人数","状态"});m_serverTable->setSelectionBehavior(QAbstractItemView::SelectRows);m_serverTable->setSelectionMode(QAbstractItemView::SingleSelection);m_serverTable->setEditTriggers(QAbstractItemView::NoEditTriggers);m_serverTable->setShowGrid(false);m_serverTable->verticalHeader()->hide();m_serverTable->horizontalHeader()->setStretchLastSection(false);m_serverTable->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);m_serverTable->horizontalHeader()->setSectionResizeMode(1,QHeaderView::ResizeToContents);m_serverTable->horizontalHeader()->setSectionResizeMode(2,QHeaderView::ResizeToContents);m_serverTable->horizontalHeader()->setSectionResizeMode(3,QHeaderView::ResizeToContents);m_serverTable->horizontalHeader()->setSectionResizeMode(4,QHeaderView::ResizeToContents);m_serverTable->verticalHeader()->setDefaultSectionSize(68);ll->addWidget(m_serverTable);body->addWidget(listCard,1);root->addLayout(body,1);
    connect(m_serverSearch,&QLineEdit::textChanged,this,[this]{filterServerList();});connect(m_coreFilters,&QListWidget::currentRowChanged,this,[this](int row){static const QStringList filters={"all","fabric","forge","neoforge","other"};m_serverCoreFilter=filters.value(row,"all");filterServerList();});
    connect(m_serverTable,&QTableWidget::cellClicked,this,[this](int row,int){if(auto *item=m_serverTable->item(row,0))openServerDetail(item->data(Qt::UserRole).toString());});
    connect(create,&QPushButton::clicked,this,[this]{resetEditor();showPage(1);});connect(refresh,&QPushButton::clicked,this,[this]{updateProfiles();});
    return page;
}

QWidget *MainWindow::serverPropertiesPage() {
    auto *page=new QWidget;auto *layout=pageLayout(page);layout->setContentsMargins(26,16,26,24);layout->setSpacing(16);
    auto *headingRow=new QHBoxLayout;auto *text=new QVBoxLayout;text->setSpacing(4);m_detailName=label("服务器","heading");m_detailCore=label("核心 · 版本",nullptr,true);text->addWidget(m_detailName);text->addWidget(m_detailCore);headingRow->addLayout(text,1);m_detailStatus=label("已停止","badge");headingRow->addWidget(m_detailStatus,0,Qt::AlignTop);layout->addLayout(headingRow);
    auto *card=Ui::card();auto *form=cardLayout(card);form->addWidget(label("属性","section"));auto *grid=new QFormLayout;grid->setLabelAlignment(Qt::AlignLeft);auto add=[&](const QString &name,const QString &value){auto *v=label(value,nullptr,true);v->setTextFormat(Qt::PlainText);v->setObjectName("property_"+name);grid->addRow(label(name),v);};
    add("服务器地址","localhost");add("创建时间","—");add("当前人数","—");add("游戏版本","—");add("Java","—");add("内存","—");add("端口","—");add("最大人数","—");add("正版验证","—");add("世界目录","—");form->addLayout(grid);
    auto *buttons=new QHBoxLayout;auto *start=button("启动服务器",Ui::Symbol::Play,true);start->setObjectName("detailStart");auto *stop=button("安全停止",Ui::Symbol::Stop);stop->setObjectName("detailStop");auto *edit=button("编辑属性",Ui::Symbol::Settings);edit->setObjectName("detailEdit");buttons->addWidget(start);buttons->addWidget(stop);buttons->addWidget(edit);buttons->addStretch();form->addLayout(buttons);layout->addWidget(card);layout->addStretch();
    connect(start,&QPushButton::clicked,this,[this]{const auto p=profile(m_selectedServerId);if(p.id.isEmpty()||!p.installed){message("服务端尚未安装完成。",true);return;}m_consoleTarget->setCurrentIndex(m_consoleTarget->findData(p.id));m_manager.start(p.id);showPage(3);});connect(stop,&QPushButton::clicked,this,[this]{m_manager.stop(m_selectedServerId);});connect(edit,&QPushButton::clicked,this,[this]{editServer(m_selectedServerId);});return page;
}

QWidget *MainWindow::tunnelPage(){
    auto *page=new QWidget;auto *layout=pageLayout(page);heading(layout,"隧道","选择当前 Minecraft 服务端使用的公网隧道。");
    m_tunnelWarning=label("");m_tunnelWarning->setObjectName("tunnelMismatchWarning");m_tunnelWarning->setTextFormat(Qt::PlainText);m_tunnelWarning->hide();layout->addWidget(m_tunnelWarning);
    auto *provider=Ui::card();auto *pl=cardLayout(provider);
    m_tunnelProvider=new QComboBox;m_tunnelProvider->setObjectName("tunnelProvider");populateFrpProviders(m_tunnelProvider);
    auto *row=new QHBoxLayout;row->addWidget(m_tunnelProvider,1);auto *site=button("访问官网",Ui::Symbol::External);site->setObjectName("tunnelVisitProvider");row->addWidget(site);
    m_tunnelLogin=button("登录",Ui::Symbol::Arrow);row->addWidget(m_tunnelLogin);pl->addLayout(row);
    auto *choices=new QHBoxLayout;m_tunnelChoice=new QComboBox;m_tunnelChoice->setObjectName("remoteTunnels");choices->addWidget(m_tunnelChoice,1);
    m_tunnelRefresh=button("刷新",Ui::Symbol::Refresh);choices->addWidget(m_tunnelRefresh);pl->addLayout(choices);
    m_tunnelStatus=label("",nullptr,true);m_tunnelStatus->setObjectName("tunnelStatus");pl->addWidget(m_tunnelStatus);
    m_tunnelDetails=label("",nullptr,true);m_tunnelDetails->setTextFormat(Qt::PlainText);pl->addWidget(m_tunnelDetails);
    auto *cfg=new QHBoxLayout;m_frpcConfig=new QLineEdit;m_frpcConfig->setObjectName("frpcConfigPath");m_frpcConfig->setReadOnly(true);m_frpcConfig->setPlaceholderText("服务商导出的 FRPC 配置");m_tunnelImport=button("导入配置",Ui::Symbol::Folder);cfg->addWidget(m_frpcConfig,1);cfg->addWidget(m_tunnelImport);pl->addLayout(cfg);layout->addWidget(provider);
    connect(m_tunnelImport,&QPushButton::clicked,this,&MainWindow::importTunnelConfig);
    m_tunnelCreate=Ui::card();auto *creation=cardLayout(static_cast<QFrame *>(m_tunnelCreate));creation->addWidget(label("创建新隧道","section"));
    auto *form=new QFormLayout;m_tunnelName=new QLineEdit;m_tunnelName->setMaxLength(22);form->addRow("名称",m_tunnelName);
    m_tunnelNode=new QComboBox;form->addRow("节点",m_tunnelNode);
    m_tunnelLocalPort=new QSpinBox;m_tunnelLocalPort->setObjectName("tunnelLocalPort");m_tunnelLocalPort->setRange(1,65535);form->addRow("本地端口（TCP）",m_tunnelLocalPort);
    m_tunnelRemotePort=new QSpinBox;m_tunnelRemotePort->setObjectName("tunnelPublicPort");m_tunnelRemotePort->setRange(1,65535);form->addRow("远程端口",m_tunnelRemotePort);creation->addLayout(form);
    m_tunnelAdvanced=new QGroupBox("高级配置");auto *advancedLayout=new QVBoxLayout(m_tunnelAdvanced);m_tunnelEncrypt=new QCheckBox("传输加密");m_tunnelCompress=new QCheckBox("传输压缩");advancedLayout->addWidget(m_tunnelEncrypt);advancedLayout->addWidget(m_tunnelCompress);creation->addWidget(m_tunnelAdvanced);
    auto *actions=new QHBoxLayout;auto *autoConfig=button("自动配置",Ui::Symbol::Check);autoConfig->setObjectName("autoConfigureTunnel");m_tunnelCreateButton=button("创建隧道",Ui::Symbol::Plus,true);actions->addWidget(autoConfig);actions->addStretch();actions->addWidget(m_tunnelCreateButton);creation->addLayout(actions);
    layout->addWidget(m_tunnelCreate);m_tunnelCreate->hide();layout->addStretch();
    connect(m_tunnelProvider,&QComboBox::currentTextChanged,this,[this]{if(!m_loadingTunnel)refreshRemoteTunnels();});
    connect(m_tunnelChoice,&QComboBox::activated,this,[this]{selectTunnel();});
    connect(m_tunnelRefresh,&QPushButton::clicked,this,&MainWindow::refreshRemoteTunnels);
    connect(site,&QPushButton::clicked,this,[this]{openFrpPortal(false);});connect(m_tunnelLogin,&QPushButton::clicked,this,&MainWindow::connectFrpAccount);
    connect(autoConfig,&QPushButton::clicked,this,[this]{
        const auto p=profile(m_selectedServerId);
        if(p.id.isEmpty()||m_tunnelNode->currentIndex()<0)return;
        m_tunnelLocalPort->setValue(p.port);
        m_tunnelRemotePort->setValue(m_tunnelProvider->currentText()=="SakuraFRP"?0:qBound(m_tunnelRemotePort->minimum(),p.port,m_tunnelRemotePort->maximum()));
        if(m_tunnelName->text().isEmpty())m_tunnelName->setText("mc_"+p.id.left(8));
    });
    connect(m_tunnelCreateButton,&QPushButton::clicked,this,&MainWindow::createRemoteTunnel);
    connect(m_tunnelNode,&QComboBox::currentIndexChanged,this,[this,autoConfig]{
        const auto provider=m_tunnelProvider->currentText();const auto node=m_tunnelNode->currentData().toJsonObject();
        const bool sakura=provider=="SakuraFRP";const auto account=m_frpAccount.value(provider);
        const auto rules=frpNodeRules(provider,node,account);const bool usable=rules.usable;
        m_tunnelRemotePort->setRange(sakura?0:rules.usable?rules.firstPort:1,rules.usable?rules.lastPort:65535);
        m_tunnelRemotePort->setSpecialValueText(sakura?"由服务商分配":QString());
        m_tunnelRemotePort->setToolTip(rules.restricted&&rules.usable?QString("节点允许的公网端口：%1–%2").arg(rules.firstPort).arg(rules.lastPort):QString());
        m_tunnelRemotePort->setEnabled(usable);m_tunnelCreateButton->setEnabled(usable);autoConfig->setEnabled(usable);
    });
    autoConfig->setEnabled(false);
    m_tunnelImport->setEnabled(false);
    return scrollPage(page);
}

void MainWindow::openFrpPortal(bool login){
    const auto *provider=m_pages->currentIndex()==8?m_tunnelProvider:m_frpProvider;
    const QUrl url(provider->currentData(login?Qt::UserRole+1:Qt::UserRole).toString());
    if(url.isEmpty()||!QDesktopServices::openUrl(url))message("无法打开服务商页面。",true);
}

void MainWindow::checkFrpProvider(){
    const auto provider=m_frpProvider->currentText();const bool connected=m_frpAccount.contains(provider);
    const auto info=m_frpAccount.value(provider);
    m_frpConnect->setText(hasFrpApi(provider)?(connected?"切换账户":"连接账户"):"打开登录页面");
    m_frpConnect->setEnabled(!m_frpConnecting.contains(provider));
    m_frpDisconnect->setVisible(connected);
    m_frpStatus->setTextFormat(Qt::PlainText);
    auto contact=info.value("email").toString();if(contact.isEmpty())contact=info.value("phone").toString();
    const auto name=info.value("username").toString(info.value("name").toString());
    m_frpStatus->setText(m_frpConnecting.contains(provider)?provider+" · 正在验证账户…":hasFrpApi(provider)?(connected?QString("%1 · 账户可用：%2%3").arg(provider,name,contact.isEmpty()?QString():" · "+contact):provider+" · 未连接"):"此服务商当前通过官方面板管理隧道。");
}

void MainWindow::connectFrpAccount(){
    const auto provider=(m_pages->currentIndex()==8?m_tunnelProvider:m_frpProvider)->currentText();
    if(!hasFrpApi(provider)){openFrpPortal(true);return;}
    if(m_offline||m_frpConnecting.contains(provider))return;
    QDialog dialog(this);
    dialog.setObjectName("frpAccountDialog");
    dialog.setWindowTitle("连接 "+provider);
    auto *layout=new QVBoxLayout(&dialog);
    auto *instructions=label(provider=="OpenFRP"?"在 OpenFRP 面板的个人中心复制「第三方客户端安全登录」授权，再粘贴到这里。授权仅保留在内存中。":QString("在 %1 面板复制访问令牌，再粘贴到这里。令牌仅保留在内存中。").arg(provider));
    instructions->setMinimumWidth(360);
    layout->addWidget(instructions);
    auto *credential=new QLineEdit;
    credential->setObjectName("frpAccountCredential");
    credential->setAccessibleName("账户授权");
    credential->setEchoMode(QLineEdit::Password);
    layout->addWidget(credential);
    auto *buttons=new QDialogButtonBox;
    auto *portal=buttons->addButton("打开登录页面",QDialogButtonBox::ActionRole);
    portal->setObjectName("frpAccountOpenLogin");
    buttons->addButton("取消",QDialogButtonBox::RejectRole);
    auto *confirm=buttons->addButton("连接",QDialogButtonBox::AcceptRole);
    confirm->setProperty("primary",true);
    confirm->setDefault(true);
    confirm->setEnabled(false);
    layout->addWidget(buttons);
    connect(credential,&QLineEdit::textChanged,&dialog,[confirm](const QString &text){confirm->setEnabled(!text.trimmed().isEmpty());});
    connect(portal,&QPushButton::clicked,&dialog,[this]{openFrpPortal(true);});
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    credential->setFocus();
    if(dialog.exec()!=QDialog::Accepted)return;
    const auto auth=credential->text().trimmed().toUtf8();if(auth.isEmpty()||auth.contains('\r')||auth.contains('\n'))return;
    const auto previous=m_frpAuth.value(provider);
    const auto previousAccount=m_frpAccount.take(provider);
    m_frpAuth[provider]=auth;++m_frpSessions[provider];m_frpConnecting.insert(provider);checkFrpProvider();
    if(m_pages->currentIndex()==8)refreshRemoteTunnels();
    frpRequest(provider,"getUserInfo",{},[this,provider,previous,previousAccount](QJsonObject data,const QString &error){
        m_frpConnecting.remove(provider);
        auto account=data.value("data").toObject();
        if(!error.isEmpty()||account.isEmpty()||account.value("ban").toBool()||account.value("ban").isObject()){
            if(previousAccount.isEmpty())m_frpAuth.remove(provider);
            else {m_frpAuth[provider]=previous;m_frpAccount[provider]=previousAccount;}
            checkFrpProvider();
            if(m_pages->currentIndex()==8&&m_tunnelProvider->currentText()==provider)refreshRemoteTunnels();
            message(error.isEmpty()?"服务商未返回可用的账户信息。":error,true);return;
        }
        m_frpAccount[provider]=QJsonObject{{"name",account.value("name")},{"username",account.value("username")},
            {"email",account.value("email")},{"phone",account.value("phone")},{"group",account.value("group")},
            {"usergroup",account.value("usergroup")},{"realname",account.value("realname")}};
        checkFrpProvider();
        if(m_pages->currentIndex()==8&&m_tunnelProvider->currentText()==provider)refreshRemoteTunnels();
    });
}

void MainWindow::frpRequest(const QString &provider,const QString &operation,const QJsonObject &payload,std::function<void(QJsonObject,QString)> done,int attempt){
    if(!m_frpNet)m_frpNet=new QNetworkAccessManager(this);
    const bool sakura=provider=="SakuraFRP";
    const bool chml=provider=="ChmlFrp";
    const bool creating=operation=="newProxy";
    static const QHash<QString,QString> sakuraPaths{{"getUserInfo","user/info"},{"getUserProxies","tunnels"},{"getNodeList","nodes"},{"newProxy","tunnels"}};
    static const QHash<QString,QString> chmlPaths{{"getUserInfo","userinfo"},{"getUserProxies","tunnel"},{"getNodeList","node"},{"newProxy","create_tunnel"}};
    QNetworkRequest request(QUrl(sakura?"https://api.natfrp.com/v4/"+sakuraPaths.value(operation):chml?"https://cf-v2.uapis.cn/"+chmlPaths.value(operation):"https://api.openfrp.net/frp/api/"+operation));
    request.setHeader(QNetworkRequest::ContentTypeHeader,"application/json");request.setHeader(QNetworkRequest::UserAgentHeader,"LetsPlayMC/" LETSPLAYMC_VERSION);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);request.setTransferTimeout(10000);
    auto body=QJsonDocument(payload).toJson(QJsonDocument::Compact);
    if(chml){
        if(creating){auto args=payload;args["token"]=QString::fromUtf8(m_frpAuth.value(provider));body=QJsonDocument(args).toJson(QJsonDocument::Compact);}
        else {request.setHeader(QNetworkRequest::ContentTypeHeader,"application/x-www-form-urlencoded");body="token="+QUrl::toPercentEncoding(QString::fromUtf8(m_frpAuth.value(provider)));}
    }else request.setRawHeader("Authorization",(sakura?QByteArray("Bearer "):QByteArray())+m_frpAuth.value(provider));
    const int session=m_frpSessions.value(provider);auto *reply=!creating&&(sakura||(chml&&operation=="getNodeList"))?m_frpNet->get(request):m_frpNet->post(request,body);
    connect(reply,&QNetworkReply::finished,this,[this,reply,session,provider,sakura,chml,creating,operation,payload,attempt,done=std::move(done)]{
        const int http=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();const auto doc=QJsonDocument::fromJson(reply->readAll());auto json=doc.object();
        const auto renewed=reply->rawHeader("Authorization");const bool shape=sakura?(operation=="getUserProxies"?doc.isArray():doc.isObject()):chml?json.value("state").toString()=="success":json.value("flag").toBool();
        const bool ok=reply->error()==QNetworkReply::NoError&&http>=200&&http<300&&shape;reply->deleteLater();
        if(session!=m_frpSessions.value(provider))return;
        if(!ok){
            if(!creating&&attempt<3&&(http==0||http==429||http>=500)){
                QTimer::singleShot(attempt*500,this,[this,session,provider,operation,payload,attempt,done]{if(session==m_frpSessions.value(provider))frpRequest(provider,operation,payload,done,attempt+1);});return;
            }
            const int code=chml?json.value("code").toInt(http):http;
            done({},code==401||code==403?"授权无效或权限不足，请检查账户或重新连接 "+provider:QString("%1 请求失败（%2），请稍后刷新或从面板检查权限。").arg(provider,code?QString::number(code):"网络或 TLS 错误"));return;
        }
        if(provider=="OpenFRP"&&!renewed.isEmpty()&&!renewed.contains('\r')&&!renewed.contains('\n'))m_frpAuth[provider]=renewed;
        if(chml&&(operation=="getUserProxies"||operation=="getNodeList")){
            const auto data=json.value("data");if(!data.isArray()){done({},"ChmlFrp 返回了无法识别的列表。");return;}
            QJsonArray list;
            for(const auto &value:data.toArray()){
                const auto item=value.toObject();if(item.value("id").isUndefined())continue;
                if(operation=="getNodeList"){list.append(item);continue;}
                const auto port=item.value("dorp").toVariant().toInt();const auto host=item.value("ip").toString();
                list.append(QJsonObject{{"id",item.value("id")},{"proxyName",item.value("name")},{"proxyType",item.value("type")},
                    {"localIp",item.value("localip")},{"localPort",item.value("nport")},{"remotePort",port},
                    {"status",item.value("nodestate").toString()=="online"},{"online",item.value("state").toString()=="online"},
                    {"connectAddress",port>0&&!host.isEmpty()?QString("%1:%2").arg(host).arg(port):item.value("dorp").toString()}});
            }
            json=QJsonObject{{"data",QJsonObject{{"list",list}}}};
        }
        if(sakura){
            if(operation=="getUserProxies"){
                QJsonArray list;
                for(const auto &value:doc.array()){
                    const auto p=value.toObject();if(p.isEmpty())continue;
                    list.append(QJsonObject{{"id",p.value("id")},{"proxyName",p.value("name")},{"proxyType",p.value("type")},
                        {"localIp",p.value("local_ip")},{"localPort",p.value("local_port")},{"remotePort",p.value("remote").toVariant().toInt()},
                        {"status",p.value("status").toInt(-1)==0},{"online",p.value("online")},{"connectAddress",p.value("remote")}});
                }
                json=QJsonObject{{"data",QJsonObject{{"list",list}}}};
            }else if(operation=="getNodeList"){
                QJsonArray list;
                for(auto i=json.constBegin();i!=json.constEnd();++i){bool valid=false;const auto id=i.key().toInt(&valid);auto n=i.value().toObject();if(!valid||n.isEmpty())continue;n["id"]=id;list.append(n);}
                json=QJsonObject{{"data",QJsonObject{{"list",list}}}};
            }else json=QJsonObject{{"data",json}};
        }
        done(json,{});
    });
}

void MainWindow::loadTunnelPage(){
    const auto p=profile(m_selectedServerId);if(p.id.isEmpty())return;
    const QString key="tunnels/"+p.id+"/";QSettings st;
    m_loadingTunnel=true;m_tunnelProvider->setCurrentText(st.value(key+"provider","OpenFRP").toString());m_loadingTunnel=false;
    m_tunnelLocalPort->setValue(p.port);m_tunnelDetails->clear();m_frpcConfig->clear();
    refreshTunnelWarning();refreshRemoteTunnels();
}

void MainWindow::refreshTunnelWarning(){
    const auto p=profile(m_selectedServerId);const QString key="tunnels/"+p.id+"/";QSettings st;
    const Frp::Mapping target{{},st.value(key+"type","tcp").toString().toLower(),st.value(key+"localHost","127.0.0.1").toString(),{},st.value(key+"localPort",p.port).toInt()};
    const bool mismatch=!p.id.isEmpty()&&st.value(key+"enabled",false).toBool()&&!target.matches(p.port);
    m_tunnelWarning->setText(mismatch?QString("隧道不匹配：当前使用 %1 %2:%3，服务器要求本机 TCP %4。").arg(target.type.toUpper(),target.localHost).arg(target.localPort).arg(p.port):QString());m_tunnelWarning->setVisible(mismatch);
}

bool MainWindow::confirmTunnelTarget(const QString &type, int port, const QString &host){
    const auto p=profile(m_selectedServerId);
    if(Frp::Mapping{{},type,host,{},port}.matches(p.port))return true;
    QMessageBox box(QMessageBox::Warning,"隧道不匹配",QString("所选隧道指向 %1 %2:%3，当前服务器需要本机 TCP %4。").arg(type.toUpper(),host).arg(port).arg(p.port),QMessageBox::NoButton,this);
    box.setTextFormat(Qt::PlainText);
    auto *other=box.addButton("使用其他隧道",QMessageBox::AcceptRole);other->setProperty("primary",true);
    auto *force=box.addButton("强制使用此隧道",QMessageBox::RejectRole);box.setDefaultButton(other);box.setEscapeButton(other);box.exec();
    return box.clickedButton()==force;
}

void MainWindow::restoreTunnelChoice(){
    QSettings st;const QString key="tunnels/"+m_selectedServerId+"/";
    if(st.value(key+"provider").toString()!=m_tunnelProvider->currentText()){m_tunnelChoice->setCurrentIndex(0);return;}
    const auto saved=st.value(key+"remoteId").toString();
    if(!saved.isEmpty())for(int i=1;i<m_tunnelChoice->count();++i){
        if(m_tunnelChoice->itemData(i).toJsonObject().value("id").toVariant().toString()==saved){m_tunnelChoice->setCurrentIndex(i);return;}
    }
    m_tunnelChoice->setCurrentIndex(0);
}

void MainWindow::importTunnelConfig(){
    const auto p=profile(m_selectedServerId);if(p.id.isEmpty())return;
    const auto provider=m_tunnelProvider->currentText();
    const auto remote=hasFrpApi(provider)?m_tunnelChoice->currentData().toJsonObject():QJsonObject{};
    if(hasFrpApi(provider)&&remote.isEmpty())return;
    const auto path=QFileDialog::getOpenFileName(this,"导入服务商的单隧道 FRPC 配置",{},"FRP 配置 (*.toml *.ini *.yaml *.yml *.json)");
    if(path.isEmpty())return;
    QByteArray fingerprint;
    const auto config=Frp::loadConfig(path,&fingerprint);
    if(!config.valid()||config.publicHost.isEmpty()){message("无法读取此配置。请选择含节点地址和单个隧道的 FRPC 配置文件。",true);return;}
    if(!remote.isEmpty()&&(config.type!=remote.value("proxyType").toString().toLower()||config.localPort!=remote.value("localPort").toVariant().toInt()||config.publicPort!=remote.value("remotePort").toVariant().toInt())){
        message("此配置的协议或端口与选中的远程隧道不同。请从面板重新导出该隧道的配置。",true);return;
    }
    if(!confirmTunnelTarget(config.type,config.localPort,config.localHost))return;
    QSettings st;const QString key="tunnels/"+p.id+"/";
    if(remote.isEmpty())st.remove(key+"remoteId");
    st.setValue(key+"provider",provider);st.setValue(key+"frpcConfig",path);st.setValue(key+"frpcFingerprint",fingerprint);st.setValue(key+"enabled",true);
    st.setValue(key+"host",config.publicHost);
    st.setValue(key+"localHost",config.localHost);st.setValue(key+"localPort",config.localPort);st.setValue(key+"remotePort",config.publicPort);st.setValue(key+"type",config.type);
    m_frpcConfig->setText(path);
    m_tunnelDetails->setText(QString("%1 · %2 → %3:%4").arg(config.name,config.type.toUpper(),config.localHost).arg(config.localPort));
    refreshTunnelWarning();refreshFrpcControls();
}

void MainWindow::refreshRemoteTunnels(){
    const int serial=++m_tunnelRequest;const auto provider=m_tunnelProvider->currentText();const bool supported=hasFrpApi(provider);
    m_tunnelCreate->hide();m_tunnelChoice->clear();m_tunnelChoice->addItem("选择已有隧道");m_tunnelChoice->setEnabled(false);
    m_tunnelDetails->clear();m_frpcConfig->clear();m_tunnelNode->clear();m_tunnelRefresh->setEnabled(supported&&m_frpAccount.contains(provider));
    m_tunnelImport->setEnabled(!supported&&!m_selectedServerId.isEmpty());
    m_tunnelLogin->setText(supported?"连接账户":"打开登录页面");
    m_tunnelLogin->setEnabled(!m_frpConnecting.contains(provider));
    const QString key="tunnels/"+m_selectedServerId+"/";
    if(!supported){
        m_tunnelStatus->setText("此服务商通过面板导出的 FRPC 文件配置隧道。");
        QSettings st;
        if(st.value(key+"provider").toString()==m_tunnelProvider->currentText()){
            const auto path=st.value(key+"frpcConfig").toString();m_frpcConfig->setText(path);
            const auto config=Frp::loadConfig(path);
            if(config.valid())m_tunnelDetails->setText(QString("%1 · %2 → %3:%4").arg(config.name,config.type.toUpper(),config.localHost).arg(config.localPort));
        }
        return;
    }
    if(m_offline||!m_frpAccount.contains(provider)){m_tunnelStatus->setText(provider+(m_frpConnecting.contains(provider)?" · 正在验证账户…":" · 连接账户后读取远程隧道。"));return;}
    m_tunnelStatus->setText("正在读取远程隧道…");m_tunnelRefresh->setEnabled(false);
    frpRequest(provider,"getUserProxies",{},[this,serial,key,provider](QJsonObject response,const QString &error){
        if(serial!=m_tunnelRequest)return;
        m_tunnelRefresh->setEnabled(true);if(!error.isEmpty()){m_tunnelStatus->setText(error);return;}
        QSettings st;
        const QString saved=st.value(key+"provider").toString()==provider?st.value(key+"remoteId").toString():QString();int selected=0;
        QString savedHint;
        for(const auto &value:response.value("data").toObject().value("list").toArray()){
            const auto item=value.toObject();if(item.isEmpty())continue;
            const auto id=item.value("id").toVariant().toString();const bool online=item.value("online").toBool();const bool available=item.value("status").toBool(true)&&!online;
            m_tunnelChoice->addItem(QString("%1 · %2 · %3%4").arg(item.value("proxyName").toString(),item.value("proxyType").toString().toUpper(),item.value("localPort").toVariant().toString(),online?" · 已被占用":available?"":" · 不可用"),QVariant::fromValue(item));
            const int index=m_tunnelChoice->count()-1;
            if(!available)if(auto *model=qobject_cast<QStandardItemModel *>(m_tunnelChoice->model()))model->item(index)->setEnabled(false);
            if(!id.isEmpty()&&id==saved){
                selected=index;m_tunnelDetails->setText(item.value("connectAddress").toString());
                const auto localPort=item.value("localPort").toVariant().toInt();
                const auto remotePort=item.value("remotePort").toVariant().toInt();
                const auto host=item.value("localIp").toString("127.0.0.1").trimmed().toLower();
                const auto type=item.value("proxyType").toString().toLower();
                if(st.value(key+"localPort").toInt()!=localPort||st.value(key+"remotePort").toInt()!=remotePort||
                   st.value(key+"localHost","127.0.0.1").toString()!=host||st.value(key+"type").toString()!=type){
                    st.setValue(key+"enabled",false);st.remove(key+"frpcConfig");st.remove(key+"frpcFingerprint");
                    selected=0;savedHint="原隧道在远端已变更，请重新选择并关联配置。";
                }
                m_frpcConfig->setText(st.value(key+"frpcConfig").toString());
                m_tunnelImport->setEnabled(available&&selected>0);
            }
        }
        m_tunnelChoice->addItem("创建新隧道","new");m_tunnelChoice->setEnabled(true);m_tunnelChoice->setCurrentIndex(selected);
        m_tunnelStatus->setText(savedHint.isEmpty()?QString("%1 · %2 条远程隧道").arg(provider).arg(m_tunnelChoice->count()-2):savedHint);
        refreshTunnelWarning();refreshFrpcControls();
    });
}

void MainWindow::selectTunnel(){
    const auto p=profile(m_selectedServerId);if(p.id.isEmpty())return;
    const auto provider=m_tunnelProvider->currentText();
    const auto choice=m_tunnelChoice->currentData();m_tunnelCreate->setVisible(choice.toString()=="new");
    if(choice.toString()=="new"){
        m_tunnelImport->setEnabled(false);
        m_tunnelNode->clear();m_tunnelCreateButton->setEnabled(false);m_tunnelLocalPort->setValue(p.port);
        m_tunnelAdvanced->setVisible(provider!="SakuraFRP");m_tunnelName->setMaxLength(provider=="OpenFRP"?22:32767);
        const auto serial=m_tunnelRequest;frpRequest(provider,"getNodeList",{},[this,serial,provider](QJsonObject result,const QString &error){
            if(serial!=m_tunnelRequest||m_tunnelChoice->currentData().toString()!="new")return;
            if(!error.isEmpty()){m_tunnelStatus->setText(error);return;}
            for(const auto &v:result.value("data").toObject().value("list").toArray()){
                const auto n=v.toObject();const auto account=m_frpAccount.value(provider);
                if(!frpNodeRules(provider,n,account).usable)continue;
                m_tunnelNode->addItem(n.value("name").toString(),QVariant::fromValue(n));
            }
            if(!m_tunnelNode->count())m_tunnelStatus->setText("没有支持 TCP 且可创建的节点。");
        });return;
    }
    const QJsonObject tunnel=choice.toJsonObject();if(tunnel.isEmpty()){restoreTunnelChoice();return;}
    const int port=tunnel.value("localPort").toVariant().toInt();const auto type=tunnel.value("proxyType").toString().toLower();
    const auto host=tunnel.value("localIp").toString("127.0.0.1").trimmed().toLower();
    const auto id=tunnel.value("id").toVariant().toString();const QString key="tunnels/"+p.id+"/";QSettings st;
    if(id.isEmpty()||!confirmTunnelTarget(type,port,host)){
        restoreTunnelChoice();m_tunnelImport->setEnabled(!m_tunnelChoice->currentData().toJsonObject().isEmpty());return;
    }
    const auto remotePort=tunnel.value("remotePort").toVariant().toInt();
    if(st.value(key+"provider").toString()!=provider||st.value(key+"remoteId").toString()!=id||
       st.value(key+"localPort").toInt()!=port||st.value(key+"remotePort").toInt()!=remotePort||
       st.value(key+"localHost","127.0.0.1").toString()!=host||st.value(key+"type").toString()!=type)st.remove(key+"frpcConfig");
    st.setValue(key+"remoteId",id);st.setValue(key+"provider",provider);st.setValue(key+"host",tunnel.value("connectAddress").toString());
    st.setValue(key+"remotePort",remotePort);st.setValue(key+"localPort",port);st.setValue(key+"localHost",host);st.setValue(key+"type",type);st.setValue(key+"enabled",true);
    m_tunnelDetails->setText(QString("%1 → %2 %3").arg(tunnel.value("connectAddress").toString(),type.toUpper()).arg(port));
    m_frpcConfig->setText(st.value(key+"frpcConfig").toString());m_tunnelImport->setEnabled(true);refreshTunnelWarning();refreshFrpcControls();
}

void MainWindow::createRemoteTunnel(){
    const auto node=m_tunnelNode->currentData().toJsonObject();const auto p=profile(m_selectedServerId);const auto name=m_tunnelName->text().trimmed();
    const auto provider=m_tunnelProvider->currentText();const auto account=m_frpAccount.value(provider);const bool sakura=provider=="SakuraFRP";
    if(p.id.isEmpty()||!m_frpAccount.contains(provider)||!frpNodeRules(provider,node,account).usable)return;
    if(name.isEmpty()||(provider=="OpenFRP"&&!QRegularExpression("^[A-Za-z0-9_.-]{3,22}$").match(name).hasMatch())){m_tunnelStatus->setText(provider=="OpenFRP"?"名称须为 3–22 位字母、数字、点、连字符或下划线。":"请填写隧道名称。");return;}
    QJsonObject payload{{"name",name},{"type","tcp"}};
    if(sakura){
        payload["node"]=node.value("id");payload["local_ip"]="127.0.0.1";payload["local_port"]=m_tunnelLocalPort->value();
        if(m_tunnelRemotePort->value())payload["remote"]=QString::number(m_tunnelRemotePort->value());
    }else if(provider=="ChmlFrp"){
        payload=QJsonObject{{"tunnelname",name},{"node",node.value("name")},{"porttype","tcp"},{"localip","127.0.0.1"},
            {"localport",m_tunnelLocalPort->value()},{"remoteport",m_tunnelRemotePort->value()},
            {"encryption",m_tunnelEncrypt->isChecked()},{"compression",m_tunnelCompress->isChecked()},{"extraparams",""}};
    }else{
        payload=QJsonObject{{"name",name},{"node_id",node.value("id")},{"type","tcp"},{"local_addr","127.0.0.1"},{"local_port",QString::number(m_tunnelLocalPort->value())},{"remote_port",m_tunnelRemotePort->value()},{"dataEncrypt",m_tunnelEncrypt->isChecked()},{"dataGzip",m_tunnelCompress->isChecked()},{"proxyProtocolVersion",false},{"forceHttps",false},{"autoTls","false"},{"domain_bind",""},{"custom",""}};
    }
    const int serial=m_tunnelRequest;m_tunnelCreateButton->setEnabled(false);
    frpRequest(provider,"newProxy",payload,[this,serial](QJsonObject,const QString &error){if(serial!=m_tunnelRequest)return;if(!error.isEmpty()){m_tunnelCreateButton->setEnabled(true);m_tunnelStatus->setText(error);return;}refreshRemoteTunnels();message("隧道已创建，请在列表中选用。");});
}

QWidget *MainWindow::createPage() {
    auto *page=new QWidget;auto *layout=pageLayout(page);heading(layout,"创建 / 编辑服务器","选择官方核心或上传自己的核心，自动检查环境与兼容性。");
    m_editBanner=label("","notice");m_editBanner->hide();layout->addWidget(m_editBanner);
    auto *coreCard=Ui::card();auto *coreLayout=cardLayout(coreCard);coreLayout->addWidget(label("服务端核心","section"));
    auto *grid=new QGridLayout;grid->setSpacing(10);m_cores=new QButtonGroup(this);m_cores->setExclusive(true);
    auto cores=coreCatalog();cores<<CoreInfo{"custom","自定义核心","本地 JAR","上传玩家自己的核心。读取启动入口及 Paper / Spigot / Bukkit、Mod 加载器特征。","自定义",""};
    int i=0;for(const auto &core:cores){auto *b=new QPushButton;b->setObjectName("core");b->setCheckable(true);b->setCursor(Qt::PointingHandCursor);b->setMinimumHeight(122);b->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);b->setProperty("coreId",core.id);auto *bl=new QVBoxLayout(b);bl->setContentsMargins(16,13,16,13);bl->setSpacing(8);auto *bt=label(core.name+" · "+core.tag,"section");bt->setAttribute(Qt::WA_TransparentForMouseEvents);bl->addWidget(bt);auto *bd=label(core.description,nullptr,true);bd->setAlignment(Qt::AlignTop);bd->setAttribute(Qt::WA_TransparentForMouseEvents);bd->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);bl->addWidget(bd,1);m_cores->addButton(b,i);grid->addWidget(b,i/2,i%2);if(core.id==m_core)b->setChecked(true);++i;}
    coreLayout->addLayout(grid);
    auto *uploadRow=new QHBoxLayout;m_customJar=new QLineEdit;m_customJar->setObjectName("customCorePath");m_customJar->setReadOnly(true);m_customJar->setPlaceholderText("本地核心 JAR 路径");m_uploadCore=button("选择 JAR",Ui::Symbol::Folder);m_uploadCore->setObjectName("uploadCoreButton");uploadRow->addWidget(m_customJar,1);uploadRow->addWidget(m_uploadCore);coreLayout->addLayout(uploadRow);
    m_customCoreInfo=label("可导入可直接启动的核心；Forge / NeoForge 安装器请通过官方安装流程安装。",nullptr,true);m_customCoreInfo->setObjectName("coreDetection");coreLayout->addWidget(m_customCoreInfo);
    connect(m_uploadCore,&QPushButton::clicked,this,[this]{
        const auto jar=QFileDialog::getOpenFileName(this,"选择服务端核心",m_customJar->text(),"Java archive (*.jar)");
        if(!jar.isEmpty())m_customJar->setText(jar);
    });
    connect(m_customJar,&QLineEdit::textChanged,this,[this](const QString &jar){
        const int serial=++m_coreScanSerial;
        m_customGameVersion.clear();
        m_customVersionHint=jar.isEmpty()?QString():QString("正在读取 JAR 内的 Minecraft 版本…");
        m_customCoreInfo->setText(jar.isEmpty()?"请选择可独立启动的服务端 JAR。":"正在分析核心 JAR…");
        if(m_core=="custom")refreshVersions();
        if(jar.isEmpty())return;
        auto *watcher=new QFutureWatcher<CoreCapabilities>(this);
        connect(watcher,&QFutureWatcher<CoreCapabilities>::finished,this,[this,watcher,serial]{
            const auto info=watcher->result();
            watcher->deleteLater();
            if(serial!=m_coreScanSerial)return;
            m_customGameVersion=info.gameVersion;
            m_customCoreInfo->setText(info.evidence);
            m_customVersionHint=!info.valid?info.evidence:info.gameVersion.isEmpty()?QString("JAR 未声明可确认的 Minecraft 版本，请选择另一个核心 JAR。"):QString("已从核心识别 Minecraft %1。").arg(info.gameVersion);
            if(m_core=="custom")refreshVersions();
        });
        watcher->setFuture(QtConcurrent::run([jar]{return JarInspection::core(jar);}));
    });
    m_coreDescription=label("","notice");coreLayout->addWidget(m_coreDescription);layout->addWidget(coreCard);
    connect(m_cores,&QButtonGroup::idClicked,this,[this](int id){m_core=m_cores->button(id)->property("coreId").toString();updateCore();refreshVersions();});
    auto *configCard=Ui::card();auto *config=cardLayout(configCard);config->addWidget(label("游戏版本与服务器配置","section"));auto *form=new QGridLayout;form->setHorizontalSpacing(16);form->setVerticalSpacing(11);
    m_versions=new QComboBox;m_versions->setEditable(false);m_versions->setMaxVisibleItems(12);m_versions->setInsertPolicy(QComboBox::NoInsert);m_versions->setObjectName("versionCombo");m_versions->setPlaceholderText("请选择 Minecraft 版本");m_refresh=button("刷新",Ui::Symbol::Refresh);m_snapshots=new QCheckBox("显示测试版");connect(m_refresh,&QPushButton::clicked,this,&MainWindow::refreshVersions);connect(m_snapshots,&QCheckBox::toggled,this,&MainWindow::refreshVersions);
    auto *versionRow=new QHBoxLayout;versionRow->addWidget(m_versions,1);versionRow->addWidget(m_refresh);versionRow->addWidget(m_snapshots);form->addWidget(label("游戏版本"),0,0);form->addLayout(versionRow,0,1,1,3);m_versionHint=label("从上游查询版本；本地核心请选择其实际支持的版本。",nullptr,true);m_versionHint->setObjectName("versionHint");form->addWidget(m_versionHint,1,1,1,3);
    m_name=new QLineEdit("服务器1");m_name->setMaxLength(80);m_name->setObjectName("serverName");form->addWidget(label("服务器名称"),2,0);form->addWidget(m_name,2,1,1,3);
    m_directory=new QLineEdit(QDir(m_manager.dataDirectory()).filePath("servers"));auto *dirButton=button("浏览",Ui::Symbol::Folder);auto *dirRow=new QHBoxLayout;dirRow->addWidget(m_directory,1);dirRow->addWidget(dirButton);form->addWidget(label("保存位置"),3,0);form->addLayout(dirRow,3,1,1,3);connect(dirButton,&QPushButton::clicked,this,[this]{if(!m_editId.isEmpty())return;const auto dir=QFileDialog::getExistingDirectory(this,"选择保存父目录",m_directory->text());if(!dir.isEmpty())m_directory->setText(dir);});
    QSettings settings;
    m_java=new QComboBox;m_java->setObjectName("javaPath");m_java->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);m_java->setMinimumContentsLength(12);populateJavaChoices(m_java,m_runtimes);setJavaChoice(m_java,settings.value("java/path").toString());
    auto *javaButton=button("选择文件",Ui::Symbol::Folder);auto *scanJava=button("自动检测 Java",Ui::Symbol::Search);scanJava->setObjectName("detectJavaButton");
    auto *javaLayout=new QVBoxLayout;auto *javaRow=new QHBoxLayout;javaRow->addWidget(m_java,1);javaRow->addWidget(javaButton);javaRow->addWidget(scanJava);javaLayout->addLayout(javaRow);
    m_javaScanHint=label("",nullptr,true);m_javaScanHint->setObjectName("javaScanHint");javaLayout->addWidget(m_javaScanHint);
    form->addWidget(label("Java 环境"),4,0);form->addLayout(javaLayout,4,1,1,3);
    connect(javaButton,&QPushButton::clicked,this,[this]{chooseJava(m_java);});connect(scanJava,&QPushButton::clicked,this,&MainWindow::discoverJava);
    m_memory=new QSpinBox;m_memory->setRange(512,65536);m_memory->setSingleStep(256);m_memory->setValue(4096);m_memory->setSuffix(" MB");m_memory->setObjectName("memoryMb");form->addWidget(label("内存上限"),5,0);form->addWidget(m_memory,5,1);m_port=new QSpinBox;m_port->setRange(1,65535);m_port->setValue(25565);m_port->setObjectName("serverPort");form->addWidget(label("游戏端口"),5,2);form->addWidget(m_port,5,3);connect(m_port,&QSpinBox::valueChanged,this,[this]{checkPort();});m_portStatus=label("正在检测端口…");m_portStatus->setObjectName("portStatus");m_portStatus->setTextFormat(Qt::PlainText);form->addWidget(m_portStatus,6,2,1,2);
    m_players=new QSpinBox;m_players->setRange(1,1000);m_players->setValue(20);m_players->setObjectName("maxPlayers");form->addWidget(label("人数上限"),7,0);form->addWidget(m_players,7,1);m_motd=new QLineEdit("A Minecraft server · LetsPlayMC");m_motd->setMaxLength(120);m_motd->setObjectName("serverMotd");form->addWidget(label("MOTD"),7,2);form->addWidget(m_motd,7,3);
    m_viewDistance=new QSpinBox;m_viewDistance->setRange(2,32);m_viewDistance->setValue(8);m_viewDistance->setObjectName("viewDistance");m_simulationDistance=new QSpinBox;m_simulationDistance->setRange(2,32);m_simulationDistance->setValue(6);form->addWidget(label("视距"),8,0);form->addWidget(m_viewDistance,8,1);form->addWidget(label("模拟距离"),8,2);form->addWidget(m_simulationDistance,8,3);
    m_onlineMode=new QCheckBox("启用正版验证（online-mode）");m_onlineMode->setChecked(true);m_onlineMode->setObjectName("onlineMode");form->addWidget(m_onlineMode,9,1,1,3);
    auto *iconRow=new QHBoxLayout;m_logoPreview=label("");m_logoPreview->setObjectName("iconPreview");m_logoPreview->setFixedSize(64,64);m_logoPreview->setPixmap(Ui::icon(Ui::Symbol::Cube,QColor("#7a9bc5"),48).pixmap(48,48));auto *chooseLogo=button("选择服务器 Logo",Ui::Symbol::Folder);iconRow->addWidget(m_logoPreview);iconRow->addWidget(chooseLogo);iconRow->addWidget(label("自动居中裁剪并压缩为 64 × 64 PNG",nullptr,true),1);form->addWidget(label("服务器图标"),10,0);form->addLayout(iconRow,10,1,1,3);connect(chooseLogo,&QPushButton::clicked,this,&MainWindow::chooseIcon);
    form->setColumnStretch(1,1);form->setColumnStretch(3,1);config->addLayout(form);
    auto *autoButton=button("检测性能并自动配置",Ui::Symbol::Settings,true);autoButton->setObjectName("autoConfigButton");config->addWidget(autoButton,0,Qt::AlignLeft);connect(autoButton,&QPushButton::clicked,this,&MainWindow::autoConfigure);m_autoAdvice=label("根据物理 / 可用内存、CPU 线程、核心、游戏版本与已装 Mod 数量推荐配置；应用前可查看说明。","notice");m_autoAdvice->setObjectName("autoAdvice");config->addWidget(m_autoAdvice);config->addWidget(label("启用 UDP Query 用于读取完整在线名单，端口与游戏 TCP 端口相同。关闭正版验证会按你的选择写入 online-mode=false。",nullptr,true));layout->addWidget(configCard);
    auto *finish=Ui::card();auto *end=cardLayout(finish);m_eula=new QCheckBox("我已阅读并同意 Minecraft EULA，同意运行所选核心或其安装器。");m_eula->setObjectName("acceptEula");end->addWidget(m_eula);auto *eulaLink=label("<a href=\"https://aka.ms/MinecraftEULA\">阅读 Minecraft EULA ↗</a>");eulaLink->setObjectName("eulaLink");eulaLink->setOpenExternalLinks(true);end->addWidget(eulaLink);m_progress=new QProgressBar;m_progress->setTextVisible(false);m_progress->hide();end->addWidget(m_progress);m_progressLabel=label("创建独立实例目录，保留上传的源文件。",nullptr,true);end->addWidget(m_progressLabel);
    auto *actions=new QHBoxLayout;actions->addStretch();m_cancelEdit=button("取消编辑",Ui::Symbol::Back);m_cancelEdit->hide();m_saveEdit=button("保存修改",Ui::Symbol::Check,true);m_saveEdit->setObjectName("saveServerButton");m_saveEdit->hide();m_install=button("同意协议并创建服务端",Ui::Symbol::Plus,true);m_install->setObjectName("installButton");actions->addWidget(m_cancelEdit);actions->addWidget(m_saveEdit);actions->addWidget(m_install);end->addLayout(actions);layout->addWidget(finish);connect(m_install,&QPushButton::clicked,this,&MainWindow::installServer);connect(m_cancelEdit,&QPushButton::clicked,this,[this]{const bool detail=m_editId==m_selectedServerId&&!m_selectedServerId.isEmpty();resetEditor();showPage(detail?7:6);});connect(m_saveEdit,&QPushButton::clicked,this,[this]{if(m_importing){message("请等待模组 / 插件导入完成。",true);return;}if(m_manager.updateProfile(formProfile())){const QString returnPage=m_selectedServerId==m_editId?QStringLiteral("detail"):QStringLiteral("list");resetEditor();showPage(returnPage=="detail"?7:6);message("服务器配置已保存，下一次启动生效。");}});updateCore();return scrollPage(page);
}

void MainWindow::updateCore(){
    if(!m_coreDescription)return;
    const bool canUpload=m_core=="custom"&&m_editId.isEmpty();
    m_uploadCore->setEnabled(canUpload);
    m_customJar->setEnabled(canUpload);
    m_customCoreInfo->setVisible(canUpload);
    if(m_core=="custom")m_coreDescription->setText("自定义核心：读取 JAR 的入口与 API 特征；混合核心或二次封装可能无法完全识别，导入扩展时可查看原因并选择强制使用。");
    else if(m_core=="fabric")m_coreDescription->setText("仅运行匹配版本的 Fabric 模组，普通 Fabric 核心不支持 Bukkit 插件。");
    else if(m_core=="forge"||m_core=="neoforge")m_coreDescription->setText("Forge 与 NeoForge 不能默认混用。只凭元数据无法确定大部分模组的运行端，需要人工确认。");
    else if(m_core=="vanilla")m_coreDescription->setText("官方原版核心，不支持 Mod 或 Bukkit 插件。");
    else m_coreDescription->setText("插件服：支持 Paper / Spigot / Bukkit 生态，导入时检查所需 API、声明的版本与前置插件。");
}
void MainWindow::refreshVersions(){
    if(!m_editId.isEmpty())return;
    const bool custom=m_core=="custom";
    m_versions->setEnabled(!custom);
    m_snapshots->setEnabled(!custom);
    m_install->setEnabled(!m_manager.busy()&&(!custom||!m_customGameVersion.isEmpty()));
    if(custom){
        m_refresh->setEnabled(false);
        m_versions->clear();
        if(!m_customGameVersion.isEmpty()){m_versions->addItem(m_customGameVersion);m_versions->setCurrentIndex(0);}
        m_versionHint->setText(m_customVersionHint.isEmpty()?QString("选择本地 JAR 后自动识别 Minecraft 版本。"):m_customVersionHint);
        return;
    }
    m_refresh->setEnabled(true);
    const QString previous=m_versions->currentText();
    const auto cached=QSettings().value(versionCacheKey(m_core,m_snapshots->isChecked())).toStringList();
    m_versions->clear();m_versions->addItems(cached);
    const int index=m_versions->findText(previous);if(index>=0)m_versions->setCurrentIndex(index);
    if(m_offline){m_versionHint->setText(cached.isEmpty()?"离线模式 · 暂无缓存版本，请联网后重新打开助手。":"离线模式 · 从已缓存的版本列表选择。");return;}
    m_refresh->setEnabled(false);m_versionHint->setText(cached.isEmpty()?"正在查询上游版本…":"正在更新版本列表，当前显示已缓存的版本…");
    m_manager.fetchVersions(m_core,m_snapshots->isChecked());
}
ServerProfile MainWindow::formProfile()const{ServerProfile p=profile(m_editId);p.name=m_name->text().trimmed();p.gameVersion=m_versions->currentText().trimmed();p.core=m_core;p.directory=m_directory->text().trimmed();p.javaPath=selectedJava();p.javaAutomatic=m_java->currentData().toString().isEmpty();p.memoryMb=m_memory->value();p.port=m_port->value();p.maxPlayers=m_players->value();p.motd=m_motd->text();p.onlineMode=m_onlineMode->isChecked();p.viewDistance=m_viewDistance->value();p.simulationDistance=m_simulationDistance->value();p.iconPath=m_iconSource;return p;}
void MainWindow::installServer(){
    if(m_importing){message("请等待模组 / 插件导入完成。",true);return;}
    if(m_name->text().trimmed().isEmpty()||m_versions->currentText().trimmed().isEmpty()){message("请填写名称、游戏版本与 Java 环境。",true);return;}
    if(!m_eula->isChecked()){message("请先阅读并勾选 Minecraft EULA 和运行核心授权。",true);return;}
    const auto status=PortInspector::check(quint16(m_port->value()));if(status.state!=PortStatus::Available){message(status.message,true);return;}
    const auto p=formProfile();if(m_core=="custom"){if(m_customJar->text().isEmpty()){message("请先上传自己的核心 JAR。",true);return;}m_manager.importServer(p,m_customJar->text(),true);}else m_manager.install(p,true);
}

QWidget *MainWindow::modsPage(){
    auto *page=new QWidget;auto *layout=pageLayout(page);heading(layout,"模组与插件","本地检测运行端、加载器与插件 API，按目标服务器检查兼容性。");
    auto *intro=Ui::card();auto *introLayout=cardLayout(intro);auto *introRow=new QHBoxLayout;
    auto *icon=label("＋");icon->setObjectName("accentIntroMark");icon->setFixedWidth(50);introRow->addWidget(icon);
    auto *introText=new QVBoxLayout;introText->addWidget(label("拖入模组，或选择文件夹","section"));introText->addWidget(label("在本机解析 Fabric / Quilt / Forge / NeoForge 元数据，不上传文件。",nullptr,true));introRow->addLayout(introText,1);
    m_modAdd=button("添加 JAR",Ui::Symbol::Plus,true);auto *folder=button("扫描文件夹",Ui::Symbol::Folder);introRow->addWidget(m_modAdd);introRow->addWidget(folder);introLayout->addLayout(introRow);layout->addWidget(intro);
    connect(m_modAdd,&QPushButton::clicked,this,[this]{const auto files=QFileDialog::getOpenFileNames(this,"选择模组或插件 JAR",{},"Java archive (*.jar)");scanMods(files);});
    connect(folder,&QPushButton::clicked,this,[this]{const auto dir=QFileDialog::getExistingDirectory(this,"扫描文件夹内的 JAR（不递归）");if(dir.isEmpty())return;QStringList files;for(const auto &f:QDir(dir).entryInfoList({"*.jar"},QDir::Files|QDir::NoSymLinks))files<<f.absoluteFilePath();scanMods(files);});
    auto *toolbar=new QHBoxLayout;m_searchMods=new QLineEdit;m_searchMods->setPlaceholderText("搜索模组名称、文件名或 ID");m_searchMods->setClearButtonEnabled(true);toolbar->addWidget(m_searchMods,1);
    m_modFilter=new QComboBox;m_modFilter->addItems({"全部类型","仅客户端","仅服务端","通用模组","待确认","插件","无效文件"});toolbar->addWidget(m_modFilter);
    auto *clear=button("清空列表",Ui::Symbol::Close);toolbar->addWidget(clear);layout->addLayout(toolbar);
    m_modSummary=label("还没有添加模组。明确标注为服务端或通用的模组会默认勾选。",nullptr,true);layout->addWidget(m_modSummary);
    m_modTable=new QTreeWidget;m_modTable->setObjectName("modTable");m_modTable->setColumnCount(5);m_modTable->setHeaderLabels({"名称","类型","版本号","文件名","简介"});m_modTable->setRootIsDecorated(false);m_modTable->setAlternatingRowColors(false);m_modTable->setUniformRowHeights(true);m_modTable->setMinimumHeight(245);m_modTable->setSelectionMode(QAbstractItemView::ExtendedSelection);m_modTable->setWordWrap(false);m_modTable->header()->setSectionResizeMode(0,QHeaderView::ResizeToContents);m_modTable->header()->setSectionResizeMode(4,QHeaderView::Stretch);m_modTable->setColumnWidth(1,120);m_modTable->setColumnWidth(2,100);m_modTable->setColumnWidth(3,190);layout->addWidget(m_modTable,1);
    connect(m_searchMods,&QLineEdit::textChanged,this,&MainWindow::renderMods);connect(m_modFilter,&QComboBox::currentIndexChanged,this,&MainWindow::renderMods);
    connect(clear,&QPushButton::clicked,this,[this]{if(m_scanning||m_importing)return;m_mods.clear();renderMods();});
    connect(m_modTable,&QTreeWidget::itemChanged,this,[this](QTreeWidgetItem *item,int column){if(column==0){const int i=item->data(0,Qt::UserRole).toInt();if(i>=0&&i<m_mods.size())m_mods[i].selected=item->checkState(0)==Qt::Checked;}});
    auto *foot=Ui::card();auto *footLayout=cardLayout(foot);footLayout->addWidget(label("元数据不能完全证明运行兼容性。Forge / NeoForge 默认待确认；导入前仍需检查游戏版本及前置依赖。","notice"));
    auto *importRow=new QHBoxLayout;importRow->addWidget(label("导入到"));m_modTarget=new QComboBox;m_modTarget->setMinimumWidth(220);importRow->addWidget(m_modTarget,1);m_modImport=button("导入已勾选的文件",Ui::Symbol::Download,true);importRow->addWidget(m_modImport);footLayout->addLayout(importRow);layout->addWidget(foot);connect(m_modImport,&QPushButton::clicked,this,&MainWindow::importMods);return page;
}

void MainWindow::scanMods(const QStringList &files){
    if(files.isEmpty()||m_scanning||m_importing)return;
    QStringList jars;for(const auto &f:files){const QFileInfo fi(f);if(fi.isFile()&&!fi.isSymLink()&&fi.suffix().compare("jar",Qt::CaseInsensitive)==0)jars<<fi.canonicalFilePath();}
    jars.removeDuplicates();if(jars.isEmpty()){message("没有找到可读取的 JAR 文件。",true);return;}
    if(jars.size()>1000){message("一次最多分析 1000 个文件，请分批添加。",true);return;}
    m_scanning=true;m_modAdd->setEnabled(false);m_modImport->setEnabled(false);m_modSummary->setText(QString("正在本地分析 %1 个文件…").arg(jars.size()));
    struct ScanResult { QList<ModInfo> mods; QHash<QString,QString> hashes; };
    auto *watcher=new QFutureWatcher<ScanResult>(this);
    connect(watcher,&QFutureWatcher<ScanResult>::finished,this,[this,watcher]{
        auto result=watcher->result();watcher->deleteLater();
        if(!result.hashes.isEmpty())m_modSummary->setText("正在按文件摘要查找 Modrinth 发布信息…");
        m_marketplace.resolveModSides(result.hashes,[this,results=std::move(result.mods)](const QHash<QString,ModSide> &sides) mutable {
            QStringList pending;
            for(auto &mod:results){
                const auto known=sides.value(mod.path,ModSide::Unknown);
                if(known!=ModSide::Unknown){mod.side=known;mod.reason="Modrinth 匹配此文件的发布记录："+ModScanner::sideName(known);mod.selected=known!=ModSide::Client&&!mod.loader.isEmpty();}
                if(mod.side==ModSide::Unknown)pending<<mod.fileName;
                auto it=std::find_if(m_mods.begin(),m_mods.end(),[&](const ModInfo &m){return m.path==mod.path;});
                if(it==m_mods.end())m_mods<<mod;else *it=mod;
            }
            m_scanning=false;m_modAdd->setEnabled(true);m_modImport->setEnabled(true);renderMods();
            message(QString("分析完成：%1 个文件，%2 个待确认。").arg(results.size()).arg(pending.size()));
            if(!pending.isEmpty()&&!m_offline){
                QMessageBox box(QMessageBox::Information,"待确认的 Mod",QString("有 %1 个文件的运行端仍需确认。它们不会被默认勾选。").arg(pending.size()),QMessageBox::Ok,this);
                box.setDetailedText(pending.join('\n'));box.exec();
            }
        });
    });
    watcher->setFuture(QtConcurrent::run([jars,online=!m_offline]{
        ScanResult result;result.mods=ModScanner::scanFiles(jars);
        if(online)for(const auto &mod:result.mods){
            if(mod.side!=ModSide::Unknown||mod.reason.contains("嵌套")||mod.reason.contains("冲突"))continue;
            QFile file(mod.path);QCryptographicHash hash(QCryptographicHash::Sha512);
            if(file.open(QIODevice::ReadOnly)&&file.size()<=512LL*1024*1024&&hash.addData(&file))result.hashes.insert(mod.path,QString::fromLatin1(hash.result().toHex()));
        }
        return result;
    }));
}

void MainWindow::renderMods(){
    QSignalBlocker block(m_modTable);m_modTable->clear();int client=0,server=0,universal=0,unknown=0,invalid=0,plugin=0,visible=0;
    for(int i=0;i<m_mods.size();++i){const auto &m=m_mods[i];int type=0;switch(m.side){case ModSide::Client:++client;type=1;break;case ModSide::Server:++server;type=2;break;case ModSide::Universal:++universal;type=3;break;case ModSide::Unknown:++unknown;type=4;break;case ModSide::Plugin:++plugin;type=5;break;case ModSide::Invalid:++invalid;type=6;break;}
        if(m_modFilter->currentIndex()>0&&type!=m_modFilter->currentIndex())continue;if(m_detailSection=="mods"&&m.side==ModSide::Plugin)continue;if(m_detailSection=="plugins"&&m.side!=ModSide::Plugin)continue;
        const auto query=m_searchMods->text().trimmed();if(!query.isEmpty()&&!(m.name+" "+m.fileName+" "+m.id+" "+m.description).contains(query,Qt::CaseInsensitive))continue;
        if(!m_offline&&!m.id.isEmpty()&&!m_localTranslatedNames.contains(m.id.toLower()))m_marketplace.resolveMcmodName(m.id);
        const auto displayName=m_localTranslatedNames.value(m.id.toLower(),m.name.isEmpty()?m.fileName:m.name);const auto typeName=ModScanner::sideName(m.side)+(m.loader.isEmpty()?QString():" · "+m.loader);
        auto *item=new QTreeWidgetItem(m_modTable,{displayName,typeName,m.version,m.fileName,m.description.left(160)});item->setData(0,Qt::UserRole,i);item->setFlags(item->flags()|Qt::ItemIsUserCheckable);if(m.side==ModSide::Invalid)item->setFlags(item->flags()&~Qt::ItemIsUserCheckable);else item->setCheckState(0,m.selected?Qt::Checked:Qt::Unchecked);
        item->setToolTip(0,m.name+"\n"+m.id+"\n"+m.path);item->setToolTip(1,m.reason+"\nAPI："+m.pluginApi+" "+m.apiVersion);item->setToolTip(3,m.fileName);item->setToolTip(4,m.description+"\n\n判断说明："+m.reason+"\n前置依赖："+m.dependencies.join(", "));
        item->setForeground(1,QColor(m.side==ModSide::Client?"#d98967":m.side==ModSide::Server||m.side==ModSide::Universal?"#4ba58e":m.side==ModSide::Invalid?"#da6d7c":"#8198b7"));item->setSizeHint(0,QSize(180,43));++visible;
    }
    m_modSummary->setText(QString("共 %1 个 · 服务端 %2 · 通用 %3 · 客户端 %4 · 待确认 %5 · 插件 %6 · 无效 %7    /    当前显示 %8").arg(m_mods.size()).arg(server).arg(universal).arg(client).arg(unknown).arg(plugin).arg(invalid).arg(visible));
}

bool MainWindow::confirmCompatibility(const QString &file,const QString &warning,bool plugin){
    QDialog dialog(this);dialog.setObjectName("compatibilityDialog");dialog.setWindowTitle(plugin?"插件兼容性提示":"Mod 兼容性提示");dialog.setMinimumWidth(470);auto *layout=new QVBoxLayout(&dialog);layout->setContentsMargins(24,22,24,20);layout->setSpacing(16);auto *title=label(plugin?"您的核心貌似不支持使用此插件":"您的核心貌似不支持使用此 Mod","section");layout->addWidget(title);auto *name=label(file);name->setTextFormat(Qt::PlainText);layout->addWidget(name);auto *detail=label(warning+"\n\n强制使用只会复制文件，不保证能够加载；可查看控制台获取实际加载结果。", "notice");detail->setTextFormat(Qt::PlainText);detail->setMinimumWidth(420);layout->addWidget(detail);auto *row=new QHBoxLayout;row->addStretch();auto *force=button("强制使用",Ui::Symbol::Download);force->setObjectName("forceExtension");force->setStyleSheet("QPushButton {background:#e1e4e9;color:#687386;border:1px solid #cdd3dd;} QPushButton:hover {background:#d4dae4;}");auto *skip=button("跳过",Ui::Symbol::Arrow,true);skip->setObjectName("skipExtension");skip->setDefault(true);row->addWidget(force);row->addWidget(skip);layout->addLayout(row);connect(force,&QPushButton::clicked,&dialog,&QDialog::accept);connect(skip,&QPushButton::clicked,&dialog,&QDialog::reject);return dialog.exec()==QDialog::Accepted;
}
void MainWindow::importMods(){
    const auto p=profile(m_modTarget->currentData().toString());if(p.id.isEmpty()||!p.installed){message("请先创建并选择服务器。",true);return;}if(m_importing||m_scanning)return;if(m_manager.isRunning(p.id)||m_manager.busy()){message("请先停止服务器并等待其他任务完成。",true);return;}
    QStringList paths;for(const auto &m:m_mods)if(m.selected)paths<<m.path;if(paths.isEmpty()){message("请勾选要导入的 Mod 或插件。",true);return;}
    m_importing=true;m_modImport->setEnabled(false);m_modSummary->setText("正在读取目标插件与重新检查选中文件…");
    using CheckResult=QPair<QList<ModInfo>,QStringList>;auto *watcher=new QFutureWatcher<CheckResult>(this);
    connect(watcher,&QFutureWatcher<CheckResult>::finished,this,[this,watcher,p]{
        auto result=watcher->result();watcher->deleteLater();
        QList<ModInfo> accepted;QHash<QString,QString> confirmed;
        QStringList available=result.second;
        for(const auto &m:result.first)if(m.side==ModSide::Plugin)available<<m.name;
        for(const auto &m:result.first){
            const auto check=ExtensionCheck::check(m,p,available);
            if(!check.forceAllowed){message(m.fileName+"："+check.warning,true);continue;}
            if(!check.compatible){if(!confirmCompatibility(m.fileName,check.warning,m.side==ModSide::Plugin))continue;confirmed[m.path]=check.warning;}
            accepted<<m;
        }
        // Re-evaluate after skips: a skipped dependency must not count as installed.
        bool removed;
        do{
            removed=false;available=result.second;
            for(const auto &m:accepted)if(m.side==ModSide::Plugin)available<<m.name;
            for(qsizetype i=accepted.size();i-->0;){const auto &m=accepted[i];const auto check=ExtensionCheck::check(m,p,available);
                if(!check.compatible&&confirmed.value(m.path)!=check.warning){
                    if(confirmCompatibility(m.fileName,check.warning,m.side==ModSide::Plugin))confirmed[m.path]=check.warning;
                    else{accepted.removeAt(i);removed=true;}
                }
            }
        }while(removed);
        if(accepted.isEmpty()){m_importing=false;m_modImport->setEnabled(true);renderMods();return;}
        if(m_manager.isRunning(p.id)){m_importing=false;m_modImport->setEnabled(true);message("服务器已启动，导入取消。",true);return;}
        auto *copy=new QFutureWatcher<QString>(this);connect(copy,&QFutureWatcher<QString>::finished,this,[this,copy]{const auto text=copy->result();copy->deleteLater();m_importing=false;m_modImport->setEnabled(true);renderMods();message(text);});
        copy->setFuture(QtConcurrent::run([accepted,p]{int count=0;QStringList failures;for(const auto &m:accepted){QFileInfo sourceInfo(m.path);if(sourceInfo.isSymLink()||!sourceInfo.isFile()){failures<<m.fileName+"：源文件不存在或是链接";continue;}QDir root(p.directory);const QString sub=m.side==ModSide::Plugin?"plugins":"mods";if(QFileInfo(root.filePath(sub)).isSymLink()||!root.mkpath(sub)){failures<<m.fileName+"：目标目录不可写或是链接";continue;}const QString target=root.filePath(sub+"/"+sourceInfo.fileName());if(QFileInfo::exists(target)){failures<<m.fileName+"：同名文件已存在";continue;}QFile source(m.path);QSaveFile out(target);if(!source.open(QIODevice::ReadOnly)||source.size()>512LL*1024*1024||!out.open(QIODevice::WriteOnly)){failures<<m.fileName+"：读取或写入失败，单个文件上限 512 MiB";continue;}bool ok=true;while(!source.atEnd()){const auto bytes=source.read(256*1024);if((bytes.isEmpty()&&source.error()!=QFile::NoError)||out.write(bytes)!=bytes.size()){ok=false;break;}}if(ok&&out.commit())++count;else{out.cancelWriting();failures<<m.fileName+"：写入失败";}}return QString("已导入 %1 个文件，保留所有源文件。%2").arg(count).arg(failures.isEmpty()?QString():"\n"+failures.join("\n"));}));
    });
    watcher->setFuture(QtConcurrent::run([paths,p]{const auto mods=ModScanner::scanFiles(paths);QStringList available;for(const auto &file:QDir(p.directory+"/plugins").entryInfoList({"*.jar"},QDir::Files|QDir::NoSymLinks)){const auto plugin=JarInspection::plugin(file.absoluteFilePath());if(plugin.error.isEmpty())available<<plugin.name;}return CheckResult{mods,available};}));
}


QWidget *MainWindow::downloadPage(){
    auto *page=new QWidget;auto *layout=pageLayout(page);heading(layout,"下载资源","搜索 Modrinth 与 CurseForge 资源，按 Minecraft 版本 / 服务端加载器筛选，并可直接安装到所选服务器。没有选择服务器时会保存到下载目录。");
    auto *toolbar=Ui::card();auto *form=cardLayout(toolbar);
    auto *searchTitle=label("搜索 Mod","section");searchTitle->setObjectName("marketSearchTitle");form->addWidget(searchTitle);
    auto *filters=new QGridLayout;filters->setHorizontalSpacing(12);filters->setVerticalSpacing(8);filters->setColumnStretch(1,5);filters->setColumnStretch(3,2);
    auto addFilter=[filters](int row,int col,const QString &caption,QWidget *field){auto *name=label(caption);name->setBuddy(field);filters->addWidget(name,row,col);filters->addWidget(field,row,col+1);};
    m_marketQuery=new QLineEdit;m_marketQuery->setObjectName("marketSearchQuery");m_marketQuery->setPlaceholderText("资源名称或关键词");m_marketQuery->setClearButtonEnabled(true);addFilter(0,0,"名称",m_marketQuery);
    m_marketSource=new QComboBox;m_marketSource->setObjectName("marketSource");m_marketSource->addItems({"全部","Modrinth","CurseForge"});addFilter(0,2,"来源",m_marketSource);
    m_marketCategory=new QComboBox;m_marketCategory->setObjectName("marketCategory");addFilter(1,2,"类型",m_marketCategory);
    m_marketSort=new QComboBox;m_marketSort->setObjectName("marketSort");m_marketSort->addItem("下载量","downloads");m_marketSort->addItem("相关度","relevance");m_marketSort->addItem("最近上传","newest");m_marketSort->addItem("最近更新","updated");addFilter(2,2,"排序",m_marketSort);
    auto *versionFields=new QWidget;auto *versions=new QGridLayout(versionFields);versions->setContentsMargins(0,0,0,0);versions->setSpacing(8);versions->setColumnStretch(0,1);versions->setColumnStretch(1,1);versions->setColumnMinimumWidth(0,105);versions->setColumnMinimumWidth(1,105);
    m_marketVersion=new QComboBox;m_marketVersion->setObjectName("marketVersion");m_marketVersion->setEditable(true);m_marketVersion->setInsertPolicy(QComboBox::NoInsert);m_marketVersion->addItem("全部版本");m_marketVersion->addItems({"1.21.11","1.21.10","1.21.9","1.21.8","1.21.7","1.21.6","1.21.5","1.21.4","1.21.1","1.20.6","1.20.4","1.20.1","1.19.4","1.18.2","1.16.5"});m_marketVersion->setToolTip("可从列表选择或输入 Minecraft 版本");m_marketVersion->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);versions->addWidget(m_marketVersion,0,0);
    m_marketServer=new QComboBox;m_marketServer->setObjectName("marketServer");m_marketServer->setAccessibleName("服务器");m_marketServer->setToolTip("选择服务器后使用其 Minecraft 版本");m_marketServer->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);m_marketServer->addItem("不选择服务器",QString());versions->addWidget(m_marketServer,0,1);
    addFilter(1,0,"版本",versionFields);m_marketVersion->setAccessibleName("Minecraft 版本");
    m_marketLoader=new QComboBox;m_marketLoader->setObjectName("marketLoader");
    auto *loaderCaption=label("加载器");loaderCaption->setObjectName("marketLoaderCaption");loaderCaption->setBuddy(m_marketLoader);filters->addWidget(loaderCaption,2,0);filters->addWidget(m_marketLoader,2,1);form->addLayout(filters);
    updateMarketplacePlatforms();
    auto *actions=new QHBoxLayout;auto *search=button("搜索",Ui::Symbol::Search,true);search->setObjectName("marketSearchButton");auto *reset=button("重置条件",Ui::Symbol::Refresh);reset->setObjectName("marketResetFilters");search->setMinimumWidth(120);reset->setMinimumWidth(120);actions->addWidget(search);actions->addWidget(reset);actions->addStretch();form->addLayout(actions);
    connect(reset,&QPushButton::clicked,this,[this]{m_marketQuery->clear();m_marketServer->setCurrentIndex(0);m_marketVersion->setCurrentIndex(0);m_marketCategory->setCurrentIndex(0);m_marketSort->setCurrentIndex(0);m_marketLoader->setCurrentIndex(0);m_marketSource->setCurrentText("Modrinth");m_marketPage=0;if(!m_offline)searchMarketplace();});
    updateMarketplaceSources();
    layout->addWidget(toolbar);
    auto *statusRow=new QHBoxLayout;m_marketStatus=label("选择来源、类型与版本后搜索。选择服务器时会锁定其 Minecraft 版本。",nullptr,true);m_marketStatus->setObjectName("marketStatus");statusRow->addWidget(m_marketStatus,1);m_marketPrev=button("上一页",Ui::Symbol::Back);m_marketPrev->setObjectName("marketPreviousPage");m_marketPrev->setEnabled(false);statusRow->addWidget(m_marketPrev);m_marketNext=button("下一页",Ui::Symbol::Arrow);m_marketNext->setObjectName("marketNextPage");statusRow->addWidget(m_marketNext);m_marketProgress=new QProgressBar;m_marketProgress->setObjectName("marketProgress");m_marketProgress->setRange(0,100);m_marketProgress->setMaximumWidth(170);m_marketProgress->hide();statusRow->addWidget(m_marketProgress);m_marketDownload=button("下载并安装",Ui::Symbol::Download,true);m_marketDownload->setObjectName("marketDownloadButton");m_marketDownload->setEnabled(false);statusRow->addWidget(m_marketDownload);layout->addLayout(statusRow);
    m_marketResults=new QTreeWidget;m_marketResults->setObjectName("marketResults");m_marketResults->setColumnCount(6);m_marketResults->setHeaderLabels({"资源名称","版本 / 支持版本","简介","下载量","最近上传","来源"});m_marketResults->setRootIsDecorated(false);m_marketResults->setAlternatingRowColors(false);m_marketResults->setSelectionMode(QAbstractItemView::SingleSelection);m_marketResults->setUniformRowHeights(true);m_marketResults->header()->setSectionResizeMode(0,QHeaderView::ResizeToContents);m_marketResults->header()->setSectionResizeMode(2,QHeaderView::Stretch);m_marketResults->setColumnWidth(1,150);m_marketResults->setColumnWidth(3,100);m_marketResults->setColumnWidth(4,145);m_marketResults->setColumnWidth(5,100);layout->addWidget(m_marketResults,1);
    auto categories=[this]{m_marketCategory->clear();m_marketCategory->addItem("全部类型",QString());if(m_downloadType=="mod")for(const auto &p:QList<QPair<QString,QString>>{{"冒险","adventure"},{"装饰","decoration"},{"工具","utility"},{"技术","technology"},{"魔法","magic"},{"世界生成","worldgen"},{"前置库","library"},{"优化","optimization"},{"存储","storage"},{"食物","food"}})m_marketCategory->addItem(p.first,p.second);else for(const auto &p:QList<QPair<QString,QString>>{{"管理工具","admin-tools"},{"经济","economy"},{"游戏机制","game-mechanics"},{"小游戏","minigame"},{"保护","protection"}})m_marketCategory->addItem(p.first,p.second);};categories();
    connect(search,&QPushButton::clicked,this,[this]{m_marketPage=0;searchMarketplace();});connect(m_marketQuery,&QLineEdit::returnPressed,this,[this]{m_marketPage=0;searchMarketplace();});connect(m_marketSort,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{m_marketPage=0;});connect(m_marketCategory,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{m_marketPage=0;});connect(m_marketPrev,&QPushButton::clicked,this,[this]{if(m_marketPage>0){--m_marketPage;searchMarketplace();}});connect(m_marketNext,&QPushButton::clicked,this,[this]{++m_marketPage;searchMarketplace();});connect(m_marketServer,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{updateDownloadTarget();m_marketPage=0;if(!m_offline)searchMarketplace();});connect(m_marketSource,&QComboBox::currentTextChanged,this,[this]{m_marketPage=0;});connect(m_marketDownload,&QPushButton::clicked,this,&MainWindow::downloadMarketplaceItem);connect(m_marketResults,&QTreeWidget::itemSelectionChanged,this,[this]{m_marketDownload->setEnabled(!m_marketBusy&&m_marketResults->currentItem()!=nullptr);});connect(m_marketResults,&QTreeWidget::itemDoubleClicked,this,[this]{downloadMarketplaceItem();});
    m_marketIcons=new QNetworkAccessManager(this);
    connect(&m_marketplace,&Marketplace::searchFinished,this,[this](const QVector<MarketplaceItem> &items,const QString &msg){m_downloadItems=items;m_marketResults->clear();m_marketPrev->setEnabled(m_marketPage>0);m_marketNext->setEnabled(items.size()>=50);for(int i=0;i<items.size();++i){const auto &resource=items[i];const auto game=marketplaceGameVersion();const auto server=game.isEmpty()?QString("全部版本"):game;const QString versions=resource.gameVersions.mid(0,4).join(", ");const QString version=resource.latestVersion.isEmpty()?(versions.isEmpty()?server:versions):resource.latestVersion;const auto uploaded=QDateTime::fromString(resource.modified,Qt::ISODate).toLocalTime();auto *entry=new QTreeWidgetItem(m_marketResults,{resource.title,version,resource.description.left(180),QLocale().toString(resource.downloads),uploaded.isValid()?uploaded.toString("yyyy-MM-dd HH:mm"):resource.modified,resource.source});entry->setData(0,Qt::UserRole,i);entry->setData(0,Qt::UserRole+1,resource.slug.isEmpty()?resource.title:resource.slug);entry->setToolTip(0,resource.title+"\n"+resource.slug);entry->setToolTip(2,resource.description);entry->setSizeHint(0,QSize(0,48));if(!resource.iconUrl.isEmpty()&&i<30){const QString projectId=resource.id;QNetworkRequest iconRequest(QUrl(resource.iconUrl));iconRequest.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::NoLessSafeRedirectPolicy);auto *iconReply=m_marketIcons->get(iconRequest);connect(iconReply,&QNetworkReply::finished,this,[this,iconReply,i,projectId]{const auto image=QPixmap::fromImage(QImage::fromData(iconReply->readAll()));if(image.isNull()==false&&i<m_marketResults->topLevelItemCount()&&i<m_downloadItems.size()&&m_downloadItems[i].id==projectId)m_marketResults->topLevelItem(i)->setIcon(0,QIcon(image.scaled(32,32,Qt::KeepAspectRatio,Qt::SmoothTransformation)));iconReply->deleteLater();});}m_marketplace.resolveMcmodName(resource.slug.isEmpty()?resource.title:resource.slug);}m_marketStatus->setText((items.isEmpty()?"没有找到资源。":QString("找到 %1 个资源，选择一项查看并下载。 ").arg(items.size()))+msg);m_marketProgress->hide();});
    connect(&m_marketplace,&Marketplace::translatedName,this,[this](const QString &key,const QString &name){if(name.isEmpty())return;for(int i=0;i<m_marketResults->topLevelItemCount();++i){auto *item=m_marketResults->topLevelItem(i);if(item->data(0,Qt::UserRole+1).toString().compare(key,Qt::CaseInsensitive)==0)item->setText(0,name+"  ·  "+m_downloadItems.value(item->data(0,Qt::UserRole).toInt()).title);}for(auto &mod:m_mods)if(mod.id.compare(key,Qt::CaseInsensitive)==0){m_localTranslatedNames.insert(mod.id.toLower(),name);renderMods();break;}});
    connect(&m_marketplace,&Marketplace::filesReady,this,[this](const MarketplaceItem &item,const QVector<MarketplaceFile> &files,const QString &error){m_marketProgress->hide();auto reset=qScopeGuard([this]{setMarketplaceBusy(false);});if(!error.isEmpty()){m_marketStatus->setText(error);return;}if(files.isEmpty()){m_marketStatus->setText("没有可下载的兼容文件。");return;}QDialog dialog(this);dialog.setObjectName("marketplaceFilesDialog");dialog.setWindowTitle(m_marketJobServer.isEmpty()?QStringLiteral("选择资源版本 · 下载目录"):QStringLiteral("选择资源版本 · %1").arg(profile(m_marketJobServer).name));dialog.resize(720,420);auto *layout=new QVBoxLayout(&dialog);layout->addWidget(label(item.title+" · "+QString::number(files.size())+" 个兼容文件","section"));auto *table=new QTreeWidget;table->setObjectName("marketplaceFiles");table->setColumnCount(4);table->setHeaderLabels({"版本","文件名","最近上传","下载量"});table->setRootIsDecorated(false);table->setSelectionMode(QAbstractItemView::SingleSelection);table->header()->setSectionResizeMode(1,QHeaderView::Stretch);for(int i=0;i<files.size();++i){const auto &file=files[i];const auto date=QDateTime::fromString(file.modified,Qt::ISODate).toLocalTime();auto *row=new QTreeWidgetItem(table,{file.version,file.name,date.isValid()?date.toString("yyyy-MM-dd HH:mm"):file.modified,QLocale().toString(file.downloads)});row->setData(0,Qt::UserRole,i);row->setToolTip(1,file.name);}layout->addWidget(table,1);auto *actions=new QHBoxLayout;actions->addStretch();auto *cancel=button("取消",Ui::Symbol::Close);auto *choose=button("下载所选版本",Ui::Symbol::Download,true);choose->setObjectName("chooseMarketplaceFile");actions->addWidget(cancel);actions->addWidget(choose);layout->addLayout(actions);connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);connect(choose,&QPushButton::clicked,&dialog,&QDialog::accept);connect(table,&QTreeWidget::itemDoubleClicked,&dialog,&QDialog::accept);if(!files.isEmpty())table->setCurrentItem(table->topLevelItem(0));if(dialog.exec()!=QDialog::Accepted)return;const auto *selected=table->currentItem();if(!selected)return;const int index=selected->data(0,Qt::UserRole).toInt();if(index>=0&&index<files.size())if(installMarketplaceFile(files[index]))reset.dismiss();});
    connect(&m_marketplace,&Marketplace::downloadProgress,this,[this](qint64 got,qint64 total){if(total>0){m_marketProgress->setRange(0,100);m_marketProgress->setValue(int(got*100/total));}else m_marketProgress->setRange(0,0);});connect(&m_marketplace,&Marketplace::downloadFinished,this,[this](const QString &path,const QString &error){setMarketplaceBusy(false);m_marketProgress->hide();if(!error.isEmpty()){m_marketStatus->setText(error);return;}m_marketStatus->setText("下载完成："+path);if(!m_marketJobServer.isEmpty()){QMessageBox::information(this,"安装完成",QString("资源已保存到服务器的 %1 目录：\n%2").arg(m_marketJobType=="plugin"?"plugins":"mods",path));}});
    return scrollPage(page);
}
void MainWindow::setMarketplaceBusy(bool busy){
    m_marketBusy=busy;
    m_marketDownload->setEnabled(!busy&&m_marketResults->currentItem());
}
bool MainWindow::installMarketplaceFile(const MarketplaceFile &file){
    QString destination;
    const auto subdir=m_marketJobType=="plugin"?QStringLiteral("plugins"):QStringLiteral("mods");
    if(!m_marketJobServer.isEmpty()){
        const auto p=profile(m_marketJobServer);
        if(!p.installed||m_manager.isRunning(p.id)||p.gameVersion!=m_marketJobVersion||marketplacePlatform(p,m_marketJobType=="plugin").isEmpty()){
            m_marketStatus->setText("目标服务器已变更、未安装或正在运行，请重新选择版本。");return false;
        }
        destination=QDir(p.directory).filePath(subdir);
    }else{
        const auto downloads=QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        if(downloads.isEmpty()){m_marketStatus->setText("无法找到下载目录。");return false;}
        destination=QDir(downloads).filePath("LetsPlayMC/"+subdir);
    }
    const QString name=QFileInfo(file.name).fileName();
    if(name.isEmpty()||name=="."||name==".."||QFileInfo(destination).isSymLink()||!QDir().mkpath(destination)){
        m_marketStatus->setText("下载文件名或目标目录无效。");return false;
    }
    QString path=QDir(destination).filePath(name);
    if(QFileInfo::exists(path)||QFileInfo(path).isSymLink()){
        const QFileInfo info(path);
        path=QDir(destination).filePath(info.completeBaseName()+"-"+QUuid::createUuid().toString(QUuid::WithoutBraces)+"."+info.suffix());
    }
    m_marketStatus->setText("正在下载 "+file.version+" …");m_marketProgress->setRange(0,100);m_marketProgress->show();
    m_marketplace.download(file.url,path);return true;
}

void MainWindow::setDownloadType(const QString &type){
    if(m_downloadType==type)return;
    if(m_marketLoader->isEnabled())m_manualMarketPlatform[m_downloadType]=m_marketLoader->currentData().toString();
    m_downloadType=type;
    const bool plugin=type=="plugin";
    if(auto *title=findChild<QLabel *>("marketSearchTitle"))title->setText(plugin?"搜索插件":"搜索 Mod");
    if(m_marketCategory){
        m_marketCategory->clear();m_marketCategory->addItem("全部类型",QString());
        const QList<QPair<QString,QString>> mods{{"冒险","adventure"},{"装饰","decoration"},{"工具","utility"},{"技术","technology"},{"魔法","magic"},{"世界生成","worldgen"},{"前置库","library"},{"优化","optimization"},{"存储","storage"},{"食物","food"}};
        const QList<QPair<QString,QString>> plugins{{"管理工具","admin-tools"},{"经济","economy"},{"游戏机制","game-mechanics"},{"小游戏","minigame"},{"保护","protection"}};
        for(const auto &c:(plugin?plugins:mods))m_marketCategory->addItem(c.first,c.second);
    }
    updateMarketplacePlatforms();
    refreshMarketplaceServers();
    if(m_marketResults)m_marketResults->clear();
    m_downloadItems.clear();
    if(m_marketQuery)m_marketQuery->setPlaceholderText(plugin?"搜索插件名称或关键词":"搜索 MOD 名称或关键词");
}
void MainWindow::updateMarketplacePlatforms(){
    const bool plugin=m_downloadType=="plugin";
    const QSignalBlocker block(m_marketLoader);
    m_marketLoader->clear();m_marketLoader->addItem(plugin?"全部插件平台":"全部加载器",QString());
    const QStringList choices=plugin?QStringList{"Paper","Spigot","Bukkit"}:QStringList{"Fabric","Forge","NeoForge","Quilt"};
    for(const auto &choice:choices)m_marketLoader->addItem(choice,choice.toLower());
    m_marketLoader->setCurrentIndex(qMax(0,m_marketLoader->findData(m_manualMarketPlatform.value(m_downloadType))));
    if(auto *caption=findChild<QLabel *>("marketLoaderCaption"))caption->setText(plugin?"插件平台":"加载器");
}
void MainWindow::refreshMarketplaceServers(){
    if(!m_marketServer)return;
    const QSignalBlocker block(m_marketServer);
    const auto old=m_marketServer->currentData().toString();
    const bool plugin=m_downloadType=="plugin";
    auto *model=qobject_cast<QStandardItemModel *>(m_marketServer->model());
    m_marketServer->clear();m_marketServer->addItem("不选择服务器",QString());
    int selected=0;
    for(const auto &p:m_manager.profiles()){
        const bool compatible=!marketplacePlatform(p,plugin).isEmpty();
        QString reason;
        if(!compatible)reason=plugin?"不支持插件":"不支持 MOD";
        else if(!p.installed)reason="尚未安装";
        const int row=m_marketServer->count();
        m_marketServer->addItem(p.name+" · "+p.gameVersion+(reason.isEmpty()?QString():"（"+reason+"）"),p.id);
        if(!reason.isEmpty()&&model){model->item(row)->setEnabled(false);model->item(row)->setToolTip(reason);}
        if(reason.isEmpty()&&p.id==old)selected=row;
    }
    m_marketServer->setCurrentIndex(selected);
    updateDownloadTarget();
}
void MainWindow::updateDownloadTarget(){
    if(!m_marketVersion||!m_marketServer)return;
    const auto p=profile(m_marketServer->currentData().toString());
    const bool locked=!p.id.isEmpty();
    const bool wasLocked=!m_marketVersion->isEnabled();
    const bool plugin=m_downloadType=="plugin";
    if(locked){
        if(!wasLocked){
            m_manualMarketVersion=m_marketVersion->currentText();
            m_manualMarketPlatform[m_downloadType]=m_marketLoader->currentData().toString();
        }
        const QString text=p.gameVersion+"（此服务器的版本已锁定）";
        m_marketVersion->setEditText(text);
        m_marketVersion->setToolTip(text);
        m_marketVersion->setMinimumWidth(m_marketVersion->fontMetrics().horizontalAdvance(text)+44);
        const QString platform=marketplacePlatform(p,plugin);
        const int index=m_marketLoader->findData(platform);
        if(index>=0)m_marketLoader->setCurrentIndex(index);
        m_marketLoader->setToolTip(plugin?"此服务器的插件平台已锁定":"此服务器的加载器已锁定");
    }else if(wasLocked){
        m_marketVersion->setEditText(m_manualMarketVersion);
        m_marketVersion->setToolTip("可从列表选择或输入 Minecraft 版本");
        m_marketVersion->setMinimumWidth(0);
        m_marketLoader->setCurrentIndex(qMax(0,m_marketLoader->findData(m_manualMarketPlatform.value(m_downloadType))));
        m_marketLoader->setToolTip({});
    }
    m_marketVersion->setEnabled(!locked);
    m_marketLoader->setEnabled(!locked);
}
QString MainWindow::marketplaceGameVersion() const{
    const auto p=profile(m_marketServer->currentData().toString());
    if(!p.id.isEmpty())return p.gameVersion;
    const QString selected=m_marketVersion->currentText().trimmed();
    return selected=="全部版本"?QString():selected;
}
QStringList MainWindow::marketplaceLoaders() const{
    const auto p=profile(m_marketServer->currentData().toString());
    const QString loader=p.id.isEmpty()?m_marketLoader->currentData().toString():marketplacePlatform(p,m_downloadType=="plugin");
    return loader.isEmpty()?QStringList():QStringList{loader};
}
void MainWindow::searchMarketplace(){
    if(m_marketBusy)return;
    if(m_offline){m_marketStatus->setText("离线模式下不能搜索在线资源。");return;}
    m_marketStatus->setText("正在查询资源目录…");
    m_marketProgress->setRange(0,0);m_marketProgress->show();
    m_marketPrev->setEnabled(m_marketPage>0);m_marketNext->setEnabled(false);
    m_marketResults->clear();m_downloadItems.clear();m_marketDownload->setEnabled(false);
    m_marketplace.search(m_marketSource->currentText(),m_downloadType,m_marketQuery->text().trimmed(),marketplaceGameVersion(),
                         m_marketCategory->currentData().toString(),marketplaceLoaders(),m_curseForgeKey->text().trimmed(),
                         m_marketSort->currentData().toString(),m_marketPage*50);
}
void MainWindow::downloadMarketplaceItem(){
    if(m_offline||m_marketBusy)return;
    auto *row=m_marketResults?m_marketResults->currentItem():nullptr;if(!row)return;
    const int index=row->data(0,Qt::UserRole).toInt();if(index<0||index>=m_downloadItems.size())return;
    const auto item=m_downloadItems[index];
    const QString serverId=m_marketServer->currentData().toString();
    const auto p=profile(serverId);
    if(!serverId.isEmpty()&&(!p.installed||marketplacePlatform(p,m_downloadType=="plugin").isEmpty())){
        m_marketStatus->setText("目标服务器不支持当前资源类型，或尚未安装。");return;
    }
    if(!serverId.isEmpty()&&m_manager.isRunning(serverId)){
        m_marketStatus->setText("请先停止目标服务器，再安装资源。");return;
    }
    m_marketJobServer=serverId;m_marketJobVersion=marketplaceGameVersion();m_marketJobType=m_downloadType;
    setMarketplaceBusy(true);m_marketStatus->setText("正在查询与当前版本兼容的文件…");
    m_marketProgress->setRange(0,0);m_marketProgress->show();
    m_marketplace.prepareDownload(item,m_marketJobVersion,marketplaceLoaders(),m_curseForgeKey->text().trimmed());
}

QWidget *MainWindow::consolePage(){
    auto *page=new QWidget;auto *layout=pageLayout(page);heading(layout,"服务端控制台","真实状态查询、在线玩家与实时服务端日志。");
    auto *row=new QHBoxLayout;m_consoleTarget=new QComboBox;m_consoleTarget->setObjectName("consoleServer");row->addWidget(m_consoleTarget,1);
    auto *start=button("启动",Ui::Symbol::Play,true);auto *stop=button("安全停止",Ui::Symbol::Stop);auto *refresh=button("查询状态",Ui::Symbol::Refresh);
    m_frpcToggle=button("开启隧道",Ui::Symbol::Play,true);m_frpcToggle->setObjectName("toggleFrpcTunnel");m_frpcToggle->setEnabled(false);m_frpcToggle->setToolTip("请先在隧道页面保存并启用隧道映射，配置 frpc 程序和配置文件。");
    row->addWidget(start);row->addWidget(stop);row->addWidget(refresh);row->addWidget(m_frpcToggle);layout->addLayout(row);
    auto *status=Ui::card();auto *sl=cardLayout(status);auto *preview=new QHBoxLayout;m_liveIcon=label("");m_liveIcon->setFixedSize(64,64);m_liveIcon->setObjectName("liveServerIcon");preview->addWidget(m_liveIcon);preview->addSpacing(12);auto *texts=new QVBoxLayout;m_liveState=label("未查询","section");m_liveState->setObjectName("liveState");m_liveMotd=label("启动服务器后显示实际 MOTD",nullptr,true);m_liveMotd->setTextFormat(Qt::PlainText);m_liveMotd->setObjectName("liveMotd");texts->addWidget(m_liveState);texts->addWidget(m_liveMotd);preview->addLayout(texts,1);sl->addLayout(preview);layout->addWidget(status);
    auto *middle=new QHBoxLayout;middle->setSpacing(12);
    auto *logs=m_consoleLogArea=new QWidget;auto *logLayout=new QVBoxLayout(logs);logLayout->setContentsMargins(0,0,0,0);logLayout->setSpacing(8);
    auto *logHeader=new QHBoxLayout;logHeader->addWidget(label("服务器日志","section"));logHeader->addStretch();
    m_frpcLogToggle=button("展开 FRPC 日志",Ui::Symbol::Arrow);m_frpcLogToggle->setObjectName("toggleFrpcLog");logHeader->addWidget(m_frpcLogToggle);logLayout->addLayout(logHeader);
    auto *columns=new QHBoxLayout;columns->setSpacing(0);logLayout->addLayout(columns,1);middle->addWidget(logs,1);
    m_console=new Ui::MultilineEdit;m_console->setReadOnly(true);m_console->setMaximumBlockCount(3000);m_console->setObjectName("consoleOutput");m_console->setPlaceholderText("启动服务端后显示实时日志。");columns->addWidget(m_console,1);
    m_frpcLogPanel=new QWidget;m_frpcLogPanel->setObjectName("frpcLogPanel");m_frpcLogPanel->setFixedWidth(0);m_frpcLogPanel->hide();
    auto *frpcLayout=new QVBoxLayout(m_frpcLogPanel);frpcLayout->setContentsMargins(12,0,0,0);
    m_frpcConsole=new Ui::MultilineEdit;m_frpcConsole->setReadOnly(true);m_frpcConsole->setMaximumBlockCount(3000);m_frpcConsole->setObjectName("frpcConsoleOutput");m_frpcConsole->setAccessibleName("FRPC 日志");m_frpcConsole->setPlaceholderText("启动隧道后显示 FRPC 输出。");frpcLayout->addWidget(m_frpcConsole);columns->addWidget(m_frpcLogPanel);
    auto *playersCard=Ui::card();playersCard->setFixedWidth(208);auto *pl=cardLayout(playersCard);pl->addWidget(label("在线玩家","section"));m_onlinePlayers=new QListWidget;m_onlinePlayers->setObjectName("onlinePlayers");m_onlinePlayers->setStyleSheet("QListWidget {background:transparent;border:none;}");m_onlinePlayers->setSelectionMode(QAbstractItemView::NoSelection);pl->addWidget(m_onlinePlayers,1);m_playerSource=label("尚未从服务器获取名单",nullptr,true);m_playerSource->setObjectName("playerListSource");pl->addWidget(m_playerSource);middle->addWidget(playersCard);layout->addLayout(middle,1);
    m_frpcLogAnimation=new QVariantAnimation(logs);m_frpcLogAnimation->setDuration(280);m_frpcLogAnimation->setEasingCurve(QEasingCurve::InOutCubic);
    connect(m_frpcLogAnimation,&QVariantAnimation::valueChanged,this,[this,logs](const QVariant &value){
        m_frpcLogPanel->setFixedWidth(qRound(logs->width()*value.toReal()));
    });
    connect(m_frpcLogAnimation,&QVariantAnimation::finished,this,[this]{if(!m_frpcLogExpanded)m_frpcLogPanel->hide();});
    auto *commandRow=new QHBoxLayout;m_command=new QLineEdit;m_command->setPlaceholderText("输入服务端指令，例如 help、list、say 你好");auto *send=button("发送指令",Ui::Symbol::Arrow,true);auto *clear=button("清空",Ui::Symbol::Close);commandRow->addWidget(m_command,1);commandRow->addWidget(send);commandRow->addWidget(clear);layout->addLayout(commandRow);layout->addWidget(label("每 5 秒向实际服务端查询。完整名单优先来自 UDP Query；无法查询时尝试 list，SLP 样本会明确标注。",nullptr,true));
    connect(start,&QPushButton::clicked,this,[this]{if(m_importing){message("请等待模组 / 插件导入完成。",true);return;}m_manager.start(selectedConsoleId());});connect(stop,&QPushButton::clicked,this,[this]{m_manager.stop(selectedConsoleId());});connect(refresh,&QPushButton::clicked,this,&MainWindow::pollServer);connect(clear,&QPushButton::clicked,m_console,&QPlainTextEdit::clear);connect(m_frpcToggle,&QPushButton::clicked,this,&MainWindow::toggleFrpc);
    connect(m_frpcLogToggle,&QPushButton::clicked,this,[this,logs]{
        m_frpcLogExpanded=!m_frpcLogExpanded;
        m_frpcLogToggle->setText(m_frpcLogExpanded?"收起 FRPC 日志":"展开 FRPC 日志");
        m_frpcLogAnimation->stop();
        m_frpcLogPanel->show();
        m_frpcLogAnimation->setStartValue(double(m_frpcLogPanel->width())/qMax(1,logs->width()));
        m_frpcLogAnimation->setEndValue(m_frpcLogExpanded?0.42:0.0);
        m_frpcLogAnimation->start();
    });
    m_command->setObjectName("consoleCommand");
    m_command->setToolTip("Tab 补全指令名称，连续按 Tab 切换候选");
    connect(m_command,&QLineEdit::textEdited,this,[this]{m_commandMatches.clear();m_pendingCommandServer.clear();});
    connect(m_consoleTarget,&QComboBox::currentIndexChanged,this,[this]{m_commandMatches.clear();m_pendingCommandServer.clear();});
    auto submit=[this]{if(m_command->text().trimmed().isEmpty())return;m_commandMatches.clear();m_pendingCommandServer.clear();m_manager.sendCommand(selectedConsoleId(),m_command->text());m_command->clear();};connect(send,&QPushButton::clicked,this,submit);connect(m_command,&QLineEdit::returnPressed,this,submit);
    connect(m_consoleTarget,&QComboBox::currentIndexChanged,this,[this]{const QString id=selectedConsoleId();m_console->setPlainText(m_logs.value(id).join("\n"));m_frpcConsole->setPlainText(m_frpcLogs.value(id).join("\n"));auto cursor=m_console->textCursor();cursor.movePosition(QTextCursor::End);m_console->setTextCursor(cursor);m_onlinePlayers->clear();m_onlinePlayers->setProperty("authoritative",false);m_onlinePlayers->setProperty("queryComplete",false);m_liveMotd->setText("正在查询实际服务器…");m_liveIcon->clear();m_liveState->setText("等待实际状态");m_playerSource->setText("正在等待服务器响应");refreshFrpcControls();QTimer::singleShot(0,this,&MainWindow::pollServer);});return page;
}

bool MainWindow::completeCommand(bool request){
    const QString id=selectedConsoleId();
    const QString current=m_command->text();
    static const QRegularExpression whitespace(QStringLiteral("[[:space:]]"));
    if(id.isEmpty()||current.contains(whitespace))return false;
    if(m_commandMatches.isEmpty()){
        const bool slash=current.startsWith('/');
        const QString prefix=slash?current.mid(1):current;
        for(const auto &name:m_serverCommands.value(id))
            if(name.startsWith(prefix,Qt::CaseInsensitive))m_commandMatches<<(slash?"/"+name:name);
        m_commandMatchIndex=0;
    }
    if(!m_commandMatches.isEmpty()){
        m_command->setText(m_commandMatches.at(m_commandMatchIndex));
        m_commandMatchIndex=(m_commandMatchIndex+1)%m_commandMatches.size();
        return true;
    }
    if(!request||!m_manager.requestCommands(id))return false;
    m_pendingCommandServer=id;
    m_pendingCommandText=current;
    m_globalStatus->setText("正在读取当前服务端的指令…");
    return true;
}

void MainWindow::appendFrpcLog(const QString &raw){
    QString text=raw;static const QRegularExpression secret(R"((?i)(token|auth[_-]?token|password|secret)(\s*[:=]\s*)[^\s,;]+)");text.replace(secret,"\\1\\2[已隐藏]");
    const auto lines=text.split(QRegularExpression("\\r?\\n"),Qt::SkipEmptyParts);auto &logs=m_frpcLogs[m_frpcServerId];for(const auto &line:lines){logs.append(line);if(logs.size()>3000)logs.removeFirst();if(selectedConsoleId()==m_frpcServerId&&m_frpcConsole)m_frpcConsole->appendPlainText(line);}
}
void MainWindow::refreshFrpcControls(){
    if(!m_frpcToggle||!m_consoleTarget)return;const QString id=selectedConsoleId();QSettings st;const QString key="tunnels/"+id+"/";const QString config=st.value(key+"frpcConfig").toString();const auto embedded=bundledFrpcPath();
    const bool mapped=st.value(key+"enabled",false).toBool()&&!st.value(key+"host").toString().trimmed().isEmpty()&&QFileInfo(embedded).isFile()&&!config.isEmpty()&&QFileInfo(config).isFile();const bool running=m_frpcProcess&&m_frpcProcess->state()!=QProcess::NotRunning&&m_frpcServerId==id;const bool busy=m_frpcProcess&&m_frpcProcess->state()!=QProcess::NotRunning&&!running;
    m_frpcToggle->setText(running?"关闭隧道":"开启隧道");m_frpcToggle->setEnabled(running||(mapped&&!busy));m_frpcToggle->setToolTip(!mapped?"请先在隧道页面保存并启用有效映射。":busy?"另一个服务器的 FRPC 隧道正在运行。":"启动或关闭当前服务器的 FRPC 隧道。");
}
void MainWindow::toggleFrpc(){
    if(!m_frpcProcess)return;
    const QString id=selectedConsoleId();
    if(m_frpcProcess->state()!=QProcess::NotRunning){
        if(m_frpcServerId!=id){message("当前 FRPC 正在为另一台服务器运行，请先切换到该服务器关闭隧道。",true);return;}
        const auto run=m_frpcRun;
        appendFrpcLog("[LetsPlayMC] 正在关闭 FRPC…");m_frpcProcess->terminate();
        QTimer::singleShot(2500,m_frpcProcess,[this,run]{
            if(m_frpcRun==run&&m_frpcProcess->state()!=QProcess::NotRunning){appendFrpcLog("[LetsPlayMC] FRPC 未及时退出，正在强制结束进程。");m_frpcProcess->kill();}
        });
        refreshFrpcControls();return;
    }
    QSettings st;const QString key="tunnels/"+id+"/";if(!st.value(key+"enabled",false).toBool()||st.value(key+"host").toString().trimmed().isEmpty()){message("当前服务器没有已启用的隧道映射，请先在隧道页面保存映射。",true);return;}
    const QString config=st.value(key+"frpcConfig").toString();const auto executable=bundledFrpcPath();
    if(!QFileInfo(executable).isFile()||config.isEmpty()||!QFileInfo(config).isFile()){message("FRPC 内置程序或配置文件不可用。请重新解压完整便携包，并在隧道页面选择配置文件。",true);return;}
    QByteArray fingerprint;const auto mapping=Frp::loadConfig(config,&fingerprint);
    if(!mapping.valid()||fingerprint!=st.value(key+"frpcFingerprint").toByteArray()){
        message("FRPC 配置已变更或尚未校验，请在隧道页面重新导入后启动。",true);return;
    }
    ++m_frpcRun;m_frpcServerId=id;appendFrpcLog(QString("[LetsPlayMC] 启动内置 FRPC：%1 -c %2").arg(QFileInfo(executable).fileName(),QFileInfo(config).fileName()));m_frpcProcess->setProgram(executable);m_frpcProcess->setArguments({"-c",config});m_frpcProcess->setWorkingDirectory(QFileInfo(config).absolutePath());m_frpcProcess->start();refreshFrpcControls();
}

void MainWindow::updateMarketplaceSources(){
    if(!m_marketSource)return;
    const bool configured=m_curseForgeKey&&!m_curseForgeKey->text().trimmed().isEmpty();
    auto *model=qobject_cast<QStandardItemModel *>(m_marketSource->model());
    if(model)for(const auto &name:{QString("全部"),QString("CurseForge")}){
        auto *item=model->item(m_marketSource->findText(name));item->setEnabled(configured);
        item->setToolTip(configured?QString():QString("请先到设置 → 资源下载配置 CurseForge API Key"));
    }
    if(!configured)m_marketSource->setCurrentText("Modrinth");
    m_marketSource->setToolTip(configured?QString():QString("请先到设置 → 资源下载配置 CurseForge API Key"));
}

QWidget *MainWindow::settingsPage(){
    auto *page=new QWidget;auto *layout=pageLayout(page);heading(layout,"设置","外观、下载源和应用行为。");
    auto *resources=Ui::card();auto *rc=cardLayout(resources);rc->addWidget(label("资源下载","section"));
    auto *keyRow=new QHBoxLayout;m_curseForgeKey=new QLineEdit;m_curseForgeKey->setObjectName("curseForgeApiKey");m_curseForgeKey->setEchoMode(QLineEdit::Password);m_curseForgeKey->setClearButtonEnabled(true);m_curseForgeKey->setPlaceholderText("CurseForge API Key");keyRow->addWidget(m_curseForgeKey,1);
    auto *portal=button("获取密钥",Ui::Symbol::External);portal->setObjectName("curseForgeApiPortal");keyRow->addWidget(portal);rc->addLayout(keyRow);
    rc->addWidget(label("填写后可选择 CurseForge。密钥仅在本次运行期间有效。",nullptr,true));layout->addWidget(resources);
    connect(portal,&QPushButton::clicked,this,[]{QDesktopServices::openUrl(QUrl("https://console.curseforge.com/"));});
    connect(m_curseForgeKey,&QLineEdit::textChanged,this,&MainWindow::updateMarketplaceSources);
    auto *appearance=Ui::card();auto *a=cardLayout(appearance);a->addWidget(label("外观模式与强调色","section"));a->addWidget(label("可跟随系统主题，或固定使用深色、浅色；强调色会应用到按钮、选择状态与焦点提示。",nullptr,true));
    auto *font=new QComboBox;font->setObjectName("interfaceFont");
    font->addItem("思源黑体（默认）","source");font->addItem("PingFang SC","pingfang");font->addItem("Material","material");font->addItem("系统字体","system");
    font->setCurrentIndex(qMax(0,font->findData(QSettings().value("ui/font","source"))));
    auto *fontRow=new QFormLayout;fontRow->addRow("界面字体",font);a->addLayout(fontRow);
    auto *fontActual=label("",nullptr,true);a->addWidget(fontActual);
    auto showFont=[font,fontActual]{fontActual->setText("当前使用："+DesktopSettings::preferredFont(font->currentData().toString()));};showFont();
    connect(font,&QComboBox::currentIndexChanged,this,[this,font,showFont]{QSettings().setValue("ui/font",font->currentData());applyFont();showFont();});
    auto *tray=new QCheckBox("最小化到系统托盘");tray->setObjectName("minimizeToTrayToggle");tray->setChecked(QSettings().value("ui/minimizeToTray",true).toBool());a->addWidget(tray);
    connect(tray,&QCheckBox::toggled,this,[](bool enabled){QSettings().setValue("ui/minimizeToTray",enabled);});
    auto *login=new QCheckBox("登录系统时自动启动");login->setObjectName("startAtLoginToggle");login->setChecked(!m_offline&&DesktopSettings::startsAtLogin());a->addWidget(login);
    connect(login,&QCheckBox::toggled,this,[this,login](bool enabled){if(!m_offline&&!DesktopSettings::setStartsAtLogin(enabled)){const QSignalBlocker blocker(login);login->setChecked(DesktopSettings::startsAtLogin());message("无法更改系统启动设置，请检查当前账户权限。",true);}});
    auto *themes=new QHBoxLayout;m_systemThemeButton=button("跟随系统",Ui::Symbol::Settings);m_systemThemeButton->setObjectName("systemTheme");m_lightButton=button("浅色",Ui::Symbol::Sun);m_lightButton->setObjectName("lightTheme");m_darkButton=button("深色",Ui::Symbol::Moon);m_darkButton->setObjectName("darkTheme");for(auto *b:{m_systemThemeButton,m_lightButton,m_darkButton}){b->setMinimumHeight(48);themes->addWidget(b);}a->addLayout(themes);
    auto *accentRow=new QHBoxLayout;accentRow->addWidget(label("强调色"));m_accentColor=new QComboBox;m_accentColor->setObjectName("accentColor");const QList<QPair<QString,QString>> accents={{"蔚蓝色","#66b2ff"},{"淡绿色","#ccffcc"},{"玫瑰红","#ff0000"},{"樱花粉","#FFCDF7"},{"富贵金","#ECE03B"}};for(const auto &entry:accents){QPixmap swatch(18,18);swatch.fill(QColor(entry.second));m_accentColor->addItem(QIcon(swatch),entry.first+"  "+entry.second,entry.second);}accentRow->addWidget(m_accentColor,1);a->addLayout(accentRow);connect(m_accentColor,&QComboBox::currentIndexChanged,this,[this]{m_accentValue=m_accentColor->currentData().toString();QSettings().setValue("ui/accent",m_accentValue);setThemeMode(m_themeModeValue);});
    auto *startup=new QCheckBox("启动时播放 LPMC 水滴动画（可点击或按 Esc 跳过）");startup->setObjectName("startupAnimationToggle");startup->setChecked(QSettings().value("ui/startupAnimation",true).toBool());a->addWidget(startup);connect(startup,&QCheckBox::toggled,this,[](bool enabled){QSettings().setValue("ui/startupAnimation",enabled);});layout->addWidget(appearance);connect(m_systemThemeButton,&QPushButton::clicked,this,[this]{setThemeMode("system");});connect(m_lightButton,&QPushButton::clicked,this,[this]{setThemeMode("light");});connect(m_darkButton,&QPushButton::clicked,this,[this]{setThemeMode("dark");});
    auto *java=Ui::card();auto *j=cardLayout(java);j->addWidget(label("默认 Java 环境","section"));
    auto *javaRow=new QHBoxLayout;QSettings settings;
    m_defaultJava=new QComboBox;m_defaultJava->setObjectName("defaultJavaPath");m_defaultJava->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);m_defaultJava->setMinimumContentsLength(12);
    populateJavaChoices(m_defaultJava,m_runtimes);setJavaChoice(m_defaultJava,settings.value("java/path").toString());
    auto *browse=button("浏览",Ui::Symbol::Folder);auto *scan=button("自动检测",Ui::Symbol::Search);auto *save=button("保存",Ui::Symbol::Check,true);
    javaRow->addWidget(m_defaultJava,1);javaRow->addWidget(browse);javaRow->addWidget(scan);javaRow->addWidget(save);j->addLayout(javaRow);
    m_defaultJavaScanHint=label("",nullptr,true);j->addWidget(m_defaultJavaScanHint);layout->addWidget(java);
    connect(scan,&QPushButton::clicked,this,&MainWindow::discoverJava);connect(browse,&QPushButton::clicked,this,[this]{chooseJava(m_defaultJava);});
    connect(save,&QPushButton::clicked,this,[this]{const auto path=m_defaultJava->currentData().toString();QSettings().setValue("java/path",path);if(m_editId.isEmpty())setJavaChoice(m_java,path);message("已保存默认 Java 选择。");});
    auto *frp=Ui::card();auto *frpLayout=cardLayout(frp);frpLayout->addWidget(label("FRP 隧道服务商","section"));frpLayout->addWidget(label("选择服务商时自动检查本应用的服务商会话；未连接时会弹出登录提示，可直接访问官网。系统浏览器的登录状态无法自动共享给桌面程序；隧道创建与选择需在服务商官网完成。此工具不会收集或保存账号密码、Token。",nullptr,true));
    m_frpProvider=new QComboBox;m_frpProvider->setObjectName("frpProvider");populateFrpProviders(m_frpProvider);
    auto *frpRow=new QHBoxLayout;frpRow->addWidget(m_frpProvider,1);auto *frpSite=button("访问官网",Ui::Symbol::Arrow,true);frpSite->setObjectName("visitFrpProvider");frpRow->addWidget(frpSite);frpLayout->addLayout(frpRow);m_frpStatus=label("选择服务商时自动检查本应用会话；未连接时提示登录。",nullptr,true);m_frpStatus->setObjectName("frpProviderStatus");frpLayout->addWidget(m_frpStatus);layout->addWidget(frp);
    m_frpConnect=button("连接账户",Ui::Symbol::Arrow);m_frpConnect->setObjectName("connectFrpAccount");m_frpDisconnect=button("退出登录",Ui::Symbol::Close);frpRow->insertWidget(1,m_frpConnect);frpRow->insertWidget(2,m_frpDisconnect);connect(m_frpConnect,&QPushButton::clicked,this,&MainWindow::connectFrpAccount);connect(m_frpDisconnect,&QPushButton::clicked,this,[this]{const auto provider=m_frpProvider->currentText();m_frpAuth.remove(provider);m_frpAccount.remove(provider);++m_frpSessions[provider];checkFrpProvider();});connect(m_frpProvider,&QComboBox::currentTextChanged,this,&MainWindow::checkFrpProvider);connect(frpSite,&QPushButton::clicked,this,[this]{openFrpPortal(false);});checkFrpProvider();
    auto *coreSources=Ui::card();auto *cs=cardLayout(coreSources);
    cs->addWidget(label("服务端核心下载源","section"));
    cs->addWidget(label("每行一个 HTTPS 镜像地址。镜像仅用于 GitHub 托管且有官方摘要的核心；其他核心使用各自的官方源。",nullptr,true));
    addDownloadSources(cs,"core","core");
    layout->addWidget(coreSources);

    auto *updates=Ui::card();auto *u=cardLayout(updates);
    u->addWidget(label("自动更新","section"));
    u->addWidget(label("每行一个 HTTPS 镜像地址。更新包通过 SHA-256 校验后才会替换程序，保留服务器与偏好设置。",nullptr,true));
    QSettings updateSettings; m_autoUpdates=new QCheckBox("启动时自动检查更新");m_autoUpdates->setObjectName("autoUpdateToggle");m_autoUpdates->setChecked(updateSettings.value("updates/autoCheck",true).toBool());m_devUpdates=new QCheckBox("检查 dev 预发布版本");m_devUpdates->setObjectName("devUpdateToggle");m_devUpdates->setChecked(updateSettings.value("updates/devEnabled",false).toBool());u->addWidget(m_autoUpdates);u->addWidget(m_devUpdates);u->addWidget(label("dev 通道默认关闭；开启后将以最新 dev 版本作为更新目标。","notice"));
    m_updateSource=addDownloadSources(u,"updates","update",&m_mirrorList);
    connect(m_autoUpdates,&QCheckBox::toggled,this,[](bool active){QSettings().setValue("updates/autoCheck",active);});
    connect(m_devUpdates,&QCheckBox::toggled,this,[](bool active){QSettings().setValue("updates/devEnabled",active);});
    m_updateStatus=label("尚未检查更新",nullptr,true);m_updateStatus->setObjectName("updateStatus");u->addWidget(m_updateStatus);auto *updateButtons=new QHBoxLayout;auto *checkUpdate=button("立即检查",Ui::Symbol::Refresh);m_downloadUpdate=button("下载并安装更新",Ui::Symbol::Arrow,true);m_downloadUpdate->setEnabled(false);updateButtons->addWidget(checkUpdate);updateButtons->addWidget(m_downloadUpdate);updateButtons->addStretch();u->addLayout(updateButtons);layout->addWidget(updates);
    if(!m_updater->canApplyUpdate())m_downloadUpdate->setText("查看安装包");
    connect(checkUpdate,&QPushButton::clicked,this,[this]{if(!m_updateApplying)m_updater->checkForUpdates(true,m_devUpdates->isChecked());});connect(m_downloadUpdate,&QPushButton::clicked,this,[this]{startUpdateDownload();});
    auto *storage=Ui::card();auto *s=cardLayout(storage);s->addWidget(label("本地数据与隐私","section"));auto *path=label(m_manager.dataDirectory(),nullptr,true);path->setTextInteractionFlags(Qt::TextSelectableByMouse);s->addWidget(path);s->addWidget(label("配置仅保存在本机；不内置账号、令牌或密码，不采集使用统计。查询版本和下载核心会连接相应的上游服务。",nullptr,true));auto *open=button("打开数据目录",Ui::Symbol::Folder);s->addWidget(open,0,Qt::AlignLeft);connect(open,&QPushButton::clicked,this,[this]{openDirectory(m_manager.dataDirectory());});layout->addWidget(storage);layout->addStretch();return scrollPage(page);
}

QWidget *MainWindow::aboutPage(){
    auto *page=new QWidget;auto *layout=pageLayout(page);layout->addWidget(label("关于","heading"));
    auto *card=Ui::card();auto *c=cardLayout(card);auto *brand=new QHBoxLayout;
    auto *logo=label("");logo->setObjectName("aboutLogo");logo->setPixmap(Ui::brandIcon().pixmap(60,60));brand->addWidget(logo);
    auto *identity=new QVBoxLayout;identity->setSpacing(2);identity->addWidget(label("LetsPlayMC","heading"));
    auto *aboutVersion=label(QString("Minecraft 开服助手 · v%1 · %2").arg(QStringLiteral(LETSPLAYMC_VERSION),buildOriginLabel()),nullptr,true);aboutVersion->setObjectName("aboutVersion");identity->addWidget(aboutVersion);brand->addLayout(identity,1);c->addLayout(brand);
    c->addWidget(label("由 shenshui6 开发 · MIT 开源","section"));
    c->addWidget(label("面向 Minecraft Java 版的桌面开服助手。服务端文件保存在本机，可在同一个工作台管理多个服务器。",nullptr,true));
    c->addWidget(label("本项目与 Mojang、Microsoft 无隶属关系。第三方核心、模组和插件适用各自的许可证。",nullptr,true));
    auto *links=new QHBoxLayout;auto *repo=button("访问 GitHub 仓库",Ui::Symbol::External,true);repo->setObjectName("visitGithubRepository");links->addWidget(repo);
    auto *issues=button("反馈问题",Ui::Symbol::External);links->addWidget(issues);links->addStretch();c->addLayout(links);
    connect(repo,&QPushButton::clicked,this,[]{QDesktopServices::openUrl(QUrl("https://github.com/shenui6/LetsPlayMC"));});
    connect(issues,&QPushButton::clicked,this,[]{QDesktopServices::openUrl(QUrl("https://github.com/shenui6/LetsPlayMC/issues"));});layout->addWidget(card);
    auto *license=Ui::card();auto *l=cardLayout(license);l->addWidget(label("开放源代码 · MIT License","section"));auto *licenseText=label("Copyright © 2026 shenshui6\n\n允许使用、复制、修改、分发及商业使用本项目源码，需保留版权与许可声明。软件按现状提供，不作担保。完整英文许可见源码 LICENSE。\n\nQt、libarchive、toml++ 等第三方库遵循各自许可证；分发时请保留对应许可。Minecraft EULA 和服务端核心许可证独立适用。",nullptr,true);l->addWidget(licenseText);layout->addWidget(license);layout->addStretch();return scrollPage(page);
}

void MainWindow::rebuildServers(){
    clearLayout(m_serverLayout);const auto profiles=m_manager.profiles();m_instanceCount->setText(QString("%1 个服务端").arg(profiles.size()));
    if(profiles.isEmpty()){
        auto *empty=Ui::card();auto *l=cardLayout(empty);auto *row=new QHBoxLayout;auto *icon=label("");icon->setPixmap(Ui::icon(Ui::Symbol::Cube,QColor("#9ab7dc"),44).pixmap(44,44));row->addWidget(icon);row->addSpacing(12);auto *text=new QVBoxLayout;text->setSpacing(6);text->addWidget(label("这里还没有世界，先创建一个吧","section"));text->addWidget(label("原版联机、模组冒险，或是热闹的插件服，都可以从这里开始。",nullptr,true));row->addLayout(text,1);l->addLayout(row);m_serverLayout->addWidget(empty);return;
    }
    if(m_serverTable){m_serverTable->setRowCount(0);for(const auto &p:profiles){const int row=m_serverTable->rowCount();m_serverTable->insertRow(row);auto *name=new QTableWidgetItem(p.name+"\nMinecraft "+p.gameVersion);name->setData(Qt::UserRole,p.id);name->setToolTip(p.directory);m_serverTable->setItem(row,0,name);m_serverTable->setItem(row,1,new QTableWidgetItem(coreName(p.core)));const auto created=QDateTime::fromString(p.createdAt,Qt::ISODate).toLocalTime();m_serverTable->setItem(row,2,new QTableWidgetItem(created.isValid()?created.toString("yyyy-MM-dd HH:mm"):"—"));m_serverTable->setItem(row,3,new QTableWidgetItem(m_playerCounts.value(p.id,-1)<0?"—":QString("%1 / %2").arg(m_playerCounts.value(p.id)).arg(p.maxPlayers)));const bool running=m_manager.isRunning(p.id);auto *state=new QTableWidgetItem(running?"运行中":p.installed?"已停止":"未完成");state->setForeground(QBrush(running?QColor(m_dark?"#6bd69e":"#176b46"):QColor("#8794a8")));m_serverTable->setItem(row,4,state);}filterServerList();}
    for(const auto &p:profiles){
        auto *card=Ui::card();auto *l=cardLayout(card);auto *row=new QHBoxLayout;auto *title=label(p.name,"section");title->setTextFormat(Qt::PlainText);row->addWidget(title,1);auto *badge=label(m_manager.isRunning(p.id)?"●  运行中":p.installed?"●  已停止":"●  安装未完成","badge");row->addWidget(badge);l->addLayout(row);
        auto *detail=label(QString("%1  /  Minecraft %2  /  %3 MB  /  端口 %4").arg(coreName(p.core),p.gameVersion).arg(p.memoryMb).arg(p.port),nullptr,true);detail->setTextFormat(Qt::PlainText);l->addWidget(detail);auto *path=label(p.directory,nullptr,true);path->setTextFormat(Qt::PlainText);path->setTextInteractionFlags(Qt::TextSelectableByMouse);l->addWidget(path);
        auto *buttons=new QHBoxLayout;auto *start=button(m_manager.isRunning(p.id)?"安全停止":"启动服务端",m_manager.isRunning(p.id)?Ui::Symbol::Stop:Ui::Symbol::Play,true);start->setEnabled(p.installed);connect(start,&QPushButton::clicked,this,[this,p]{if(m_manager.isRunning(p.id))m_manager.stop(p.id);else{if(m_importing){message("请等待模组 / 插件导入完成。",true);return;}m_consoleTarget->setCurrentIndex(m_consoleTarget->findData(p.id));showPage(3);m_manager.start(p.id);}});buttons->addWidget(start);
        auto *console=button("控制台",Ui::Symbol::Console);buttons->addWidget(console);connect(console,&QPushButton::clicked,this,[this,p]{m_consoleTarget->setCurrentIndex(m_consoleTarget->findData(p.id));showPage(3);});
        auto *folder=button("文件夹",Ui::Symbol::Folder);buttons->addWidget(folder);connect(folder,&QPushButton::clicked,this,[this,p]{openDirectory(p.directory);});
        auto *backup=button("备份",Ui::Symbol::Backup);backup->setEnabled(p.installed&&!m_manager.isRunning(p.id));buttons->addWidget(backup);connect(backup,&QPushButton::clicked,this,[this,p]{if(m_importing){message("请等待模组 / 插件导入完成。",true);return;}m_manager.backup(p.id);});
        auto *edit=button("编辑",Ui::Symbol::Settings);edit->setObjectName("editServer");edit->setProperty("serverId",p.id);edit->setEnabled(!m_manager.isRunning(p.id));buttons->addWidget(edit);connect(edit,&QPushButton::clicked,this,[this,p]{editServer(p.id);});auto *remove=button("删除",Ui::Symbol::Close);remove->setObjectName("deleteServer");remove->setProperty("serverId",p.id);remove->setProperty("danger",true);remove->setEnabled(!m_manager.isRunning(p.id));buttons->addWidget(remove);connect(remove,&QPushButton::clicked,this,[this,p]{if(m_importing){message("请等待模组 / 插件导入完成。",true);return;}QMessageBox box(QMessageBox::Question,"删除服务器",QString("从列表删除“%1”？\n\n世界、核心和配置文件仍保留在原目录：\n%2").arg(p.name,p.directory),QMessageBox::NoButton,this);auto *yes=box.addButton("删除列表项",QMessageBox::AcceptRole);auto *no=box.addButton("取消",QMessageBox::RejectRole);box.setDefaultButton(no);box.exec();if(box.clickedButton()==yes){m_manager.removeProfile(p.id);if(m_editId==p.id)resetEditor();if(m_selectedServerId==p.id){m_selectedServerId.clear();showPage(6);}}});buttons->addStretch();l->addLayout(buttons);m_serverLayout->addWidget(card);
    }
}

void MainWindow::updateProfiles(){
    const auto consoleId=m_consoleTarget->currentData().toString(),modId=m_modTarget->currentData().toString();
    m_consoleTarget->clear();m_modTarget->clear();if(m_editId.isEmpty())m_name->setText(QString("服务器%1").arg(m_manager.profiles().size()+1));for(const auto &p:m_manager.profiles()){m_consoleTarget->addItem(p.name+" · "+coreName(p.core),p.id);if(p.installed)m_modTarget->addItem(p.name+" · "+coreName(p.core),p.id);}
    int ix=m_consoleTarget->findData(consoleId);if(ix>=0)m_consoleTarget->setCurrentIndex(ix);ix=m_modTarget->findData(modId);if(ix>=0)m_modTarget->setCurrentIndex(ix);
    refreshMarketplaceServers();
    rebuildServers();
}
ServerProfile MainWindow::profile(const QString &id)const{for(const auto &p:m_manager.profiles())if(p.id==id)return p;return {};}
QString MainWindow::selectedConsoleId()const{return m_consoleTarget->currentData().toString();}
bool MainWindow::isServerDetailPage(int page) const {
    return !m_selectedServerId.isEmpty() && (page==7||page==8||page==2||page==3||
        (page==1&&m_editId==m_selectedServerId));
}

void MainWindow::positionToast() {
    if(!m_toast||!m_toast->isVisible())return;
    m_toast->adjustSize();
    m_toast->move((m_surface->width()-m_toast->width())/2,m_titlebar->height()+14);
    m_toast->raise();
}

void MainWindow::navigateBack() {
    const int page=m_pages->currentIndex();
    if(page==0){
        m_toast->setText("您已在首页");
        m_toast->show();
        positionToast();
        m_toastTimer->start(1750);
        return;
    }
    const bool detail=isServerDetailPage(page);
    if(page==1&&!m_editId.isEmpty())resetEditor();
    showPage(detail||page==1?6:0);
}

void MainWindow::stopComponentTransition() {
    if(m_componentAnimation)m_componentAnimation->stop();
    for(const auto &widget:m_animatedWidgets){
        if(widget&&dynamic_cast<ComponentMotion *>(widget->graphicsEffect()))widget->setGraphicsEffect(nullptr);
    }
    m_animatedWidgets.clear();
}

void MainWindow::animateComponents() {
    stopComponentTransition();
    if(!isVisible()||isMinimized()||!m_pages->currentWidget())return;
    if(!m_componentAnimation){
        m_componentAnimation=new QVariantAnimation(this);
        m_componentAnimation->setObjectName("componentTransition");
        m_componentAnimation->setStartValue(0);
        m_componentAnimation->setEndValue(410);
        m_componentAnimation->setDuration(410);
        connect(m_componentAnimation,&QVariantAnimation::valueChanged,this,[this](const QVariant &value){
            for(const auto &widget:m_animatedWidgets){
                if(widget)if(auto *motion=dynamic_cast<ComponentMotion *>(widget->graphicsEffect()))motion->setTime(value.toInt());
            }
        });
        connect(m_componentAnimation,&QVariantAnimation::finished,this,&MainWindow::stopComponentTransition);
    }
    QList<QWidget *> components;
    collectComponents(m_navLayout,m_navContainer,components);
    components<<m_pageCaption;
    auto *page=m_pages->currentWidget();
    if(auto *scroll=qobject_cast<QScrollArea *>(page)){
        if(auto *body=scroll->widget())collectComponents(body->layout(),scroll->viewport(),components);
    }else collectComponents(page->layout(),page,components);
    for(int i=0;i<components.size();++i){
        auto *widget=components[i];
        widget->setGraphicsEffect(new ComponentMotion(qMin(i*13,90),widget));
        m_animatedWidgets<<widget;
    }
    m_componentAnimation->start();
}
void MainWindow::showPage(int page){
    const auto previousDownloadType=m_downloadType;
    const auto previousDetailSection=m_detailSection;
    const int previousPage=m_pages->currentIndex();
    if(page>=100){const int section=page;switch(section){case 110:page=9;setDownloadType("mod");break;case 111:page=9;setDownloadType("plugin");break;case 100:page=7;m_detailSection="properties";break;case 101:case 102:{const bool plugin=section==102;const auto p=profile(m_selectedServerId);const bool supported=plugin?(p.pluginApi.contains("bukkit",Qt::CaseInsensitive)||p.pluginApi.contains("spigot",Qt::CaseInsensitive)||p.pluginApi.contains("paper",Qt::CaseInsensitive)):(p.core=="fabric"||p.core=="forge"||p.core=="neoforge"||p.modLoader.contains("fabric",Qt::CaseInsensitive)||p.modLoader.contains("forge",Qt::CaseInsensitive));const QString name=plugin?"plugins":"mods";if(!supported&&!m_forcedDetailSections.contains(m_selectedServerId+":"+name)){const QString warning=plugin?"当前核心未检测到 Bukkit / Spigot / Paper 插件 API。":"当前核心未检测到 Fabric / Forge / NeoForge 模组加载器。";if(!confirmCompatibility(p.name,warning,plugin)){rebuildNavigation();return;}m_forcedDetailSections.insert(m_selectedServerId+":"+name);}m_detailSection=name;page=2;if(m_modTarget){const int ix=m_modTarget->findData(m_selectedServerId);if(ix>=0)m_modTarget->setCurrentIndex(ix);}if(m_modFilter)m_modFilter->setCurrentIndex(plugin?5:0);renderMods();break;}case 103:editServer(m_selectedServerId);return;case 104:page=3;if(m_consoleTarget){const int ix=m_consoleTarget->findData(m_selectedServerId);if(ix>=0)m_consoleTarget->setCurrentIndex(ix);}break;default:return;}}
    if(page<0||page>=m_pages->count())return;m_pages->setCurrentIndex(page);static const QStringList names={"工作台 / 首页","服务端 / 创建","工具 / 模组筛选","服务端 / 控制台","偏好 / 设置","信息 / 关于","服务器列表","服务器 / 属性","服务端 / 隧道","资源下载"};m_pageCaption->setText(names.value(page,"LetsPlayMC"));rebuildNavigation();if(page==3)refreshFrpcControls();
    if(page==7){const auto p=profile(m_selectedServerId);if(p.id.isEmpty())return;m_detailName->setText(p.name);m_detailCore->setText(coreName(p.core)+" · Minecraft "+p.gameVersion);m_detailStatus->setText(m_manager.isRunning(p.id)?"● 运行中":p.installed?"● 已停止":"● 安装未完成");const auto set=[&](const QString &key,const QString &value){if(auto *v=findChild<QLabel *>("property_"+key))v->setText(value);};set("服务器地址",QString("localhost:%1").arg(p.port));set("创建时间",QDateTime::fromString(p.createdAt,Qt::ISODate).toLocalTime().toString("yyyy-MM-dd HH:mm"));set("游戏版本",p.gameVersion);set("Java",p.javaPath);set("内存",QString("%1 MB").arg(p.memoryMb));set("端口",QString::number(p.port));set("最大人数",QString::number(p.maxPlayers));set("正版验证",p.onlineMode?"开启":"关闭");set("世界目录",p.directory);if(auto *status=findChild<QLabel *>("property_当前人数"))status->setText(QString("%1 / %2").arg(m_playerCounts.value(p.id,-1)<0?QString("—"):QString::number(m_playerCounts.value(p.id))).arg(p.maxPlayers));}
    if(page==8)loadTunnelPage();
    if(page==9&&!m_offline&&(previousPage!=9||previousDownloadType!=m_downloadType)){m_marketPage=0;searchMarketplace();}
    if(page==6){filterServerList();m_pendingListQueries.clear();for(const auto &p:m_manager.profiles())if(p.installed)m_pendingListQueries<<p.id;probeNextServer();}
    if(page!=previousPage||m_downloadType!=previousDownloadType||m_detailSection!=previousDetailSection){
        m_toast->hide();
        animateComponents();
    }
}
void MainWindow::rebuildNavigation(){
    if(!m_navLayout||!m_nav)return;
    while(auto *item=m_navLayout->takeAt(0)){if(auto *widget=item->widget()){if(auto *navButton=qobject_cast<QAbstractButton *>(widget))m_nav->removeButton(navButton);widget->hide();widget->deleteLater();}delete item;}
    const int current=m_pages?m_pages->currentIndex():0;
    const bool detail=isServerDetailPage(current);
    if(m_navigationBack){
        m_navigationBack->setToolTip(detail||current==1?"返回服务器列表":current==0?"返回":"返回首页");
        m_navigationBack->setAccessibleName(m_navigationBack->toolTip());
    }
    auto add=[&](const QString &text,Ui::Symbol icon,int id,bool checked=false,bool muted=false){auto *b=button(text,icon,false);b->setObjectName("nav");b->setProperty("muted",muted);b->setToolTip(text);b->setAccessibleName(text);b->setCheckable(true);b->setIconSize(QSize(19,19));m_nav->addButton(b,id);m_navLayout->addWidget(b);if(m_navContainer->isVisible())b->show();if(checked)b->setChecked(true);};
    if(detail){const auto p=profile(m_selectedServerId);auto *name=label(p.name,"eyebrow");name->setWordWrap(true);m_navLayout->addWidget(name);m_navLayout->addSpacing(14);
        const bool supportsMods=p.core=="fabric"||p.core=="forge"||p.core=="neoforge"||p.modLoader.contains("fabric",Qt::CaseInsensitive)||p.modLoader.contains("forge",Qt::CaseInsensitive);const bool supportsPlugins=p.pluginApi.contains("bukkit",Qt::CaseInsensitive)||p.pluginApi.contains("spigot",Qt::CaseInsensitive)||p.pluginApi.contains("paper",Qt::CaseInsensitive);
        add("属性",Ui::Symbol::Info,100,current==7);add("MOD",Ui::Symbol::Mods,101,current==2&&m_detailSection=="mods",!supportsMods);add("插件",Ui::Symbol::Mods,102,current==2&&m_detailSection=="plugins",!supportsPlugins);add("隧道",Ui::Symbol::Arrow,105,current==8);add("设置",Ui::Symbol::Settings,103,current==1&&m_editId==m_selectedServerId);add("控制台",Ui::Symbol::Console,104,current==3);m_navLayout->addStretch();return;
    }
    if(current==9){m_navLayout->addWidget(label("资源下载","eyebrow"));m_navLayout->addSpacing(14);add("MOD",Ui::Symbol::Mods,110,m_downloadType=="mod");add("插件",Ui::Symbol::Mods,111,m_downloadType=="plugin");m_navLayout->addStretch();return;}
    add("首页",Ui::Symbol::Home,0,current==0);add("服务器列表",Ui::Symbol::Mods,6,current==6||current==1||current==7||current==8);add("资源下载",Ui::Symbol::Download,9,current==9);add("设置",Ui::Symbol::Settings,4,current==4);add("关于",Ui::Symbol::Info,5,current==5);m_navLayout->addStretch();
}

void MainWindow::filterServerList(){
    if(!m_serverTable)return;const auto query=m_serverSearch?m_serverSearch->text().trimmed():QString();
    for(int row=0;row<m_serverTable->rowCount();++row){auto *name=m_serverTable->item(row,0);auto *core=m_serverTable->item(row,1);const QString id=name?name->data(Qt::UserRole).toString():QString();const auto p=profile(id);bool coreMatch=m_serverCoreFilter=="all"||(m_serverCoreFilter=="fabric"&&p.core=="fabric")||(m_serverCoreFilter=="forge"&&p.core=="forge")||(m_serverCoreFilter=="neoforge"&&p.core=="neoforge")||(m_serverCoreFilter=="other"&&p.core!="fabric"&&p.core!="forge"&&p.core!="neoforge");const bool textMatch=query.isEmpty()||(name&&name->text().contains(query,Qt::CaseInsensitive))||(core&&core->text().contains(query,Qt::CaseInsensitive));m_serverTable->setRowHidden(row,!(coreMatch&&textMatch));}
}

void MainWindow::openServerDetail(const QString &id){if(profile(id).id.isEmpty())return;m_selectedServerId=id;m_detailSection="properties";showPage(7);}
void MainWindow::probeNextServer(){if(m_pages->currentIndex()!=6||!m_serverQuery||m_serverQuery->busy()||m_pendingListQueries.isEmpty())return;m_listProbeId=m_pendingListQueries.takeFirst();const auto p=profile(m_listProbeId);if(p.id.isEmpty()){m_listProbeId.clear();probeNextServer();return;}m_serverQuery->query("127.0.0.1",quint16(p.port));}

void MainWindow::setDarkTheme(bool dark){setThemeMode(dark?"dark":"light");}
void MainWindow::setThemeMode(const QString &mode,bool persist){
    const auto previousMode=m_themeModeValue;
    m_themeModeValue=(mode=="dark"||mode=="light")?mode:"system";
    const bool dark=m_themeModeValue=="dark"||(m_themeModeValue=="system"&&QApplication::palette().color(QPalette::Window).lightness()<128);
    if(m_accentColor){const int index=m_accentColor->findData(m_accentValue);if(index>=0&&m_accentColor->currentIndex()!=index){QSignalBlocker blocker(m_accentColor);m_accentColor->setCurrentIndex(index);}}
    const bool changed=m_appliedAccent!=m_accentValue||m_dark!=dark;
    const bool modeChanged=previousMode!=m_themeModeValue;
    if(changed||modeChanged)stopComponentTransition();
    if(changed){applyTheme(dark);m_appliedAccent=m_accentValue;positionToast();}
    const auto updateButton=[](QPushButton *button,bool selected){
        if(!button)return;
        button->setProperty("primary",selected);
        button->style()->unpolish(button);button->style()->polish(button);
    };
    updateButton(m_systemThemeButton,m_themeModeValue=="system");
    updateButton(m_lightButton,m_themeModeValue=="light");
    updateButton(m_darkButton,m_themeModeValue=="dark");
    if(persist){QSettings settings;settings.setValue("ui/themeMode",m_themeModeValue);settings.setValue("ui/dark",dark);settings.setValue("ui/accent",m_accentValue);}
    if(changed||modeChanged)animateComponents();
}
void MainWindow::applyTheme(bool dark){m_dark=dark;if(m_surface){m_surface->dark=dark;m_surface->update();}setStyleSheet(Ui::styleSheet(dark,m_accentValue));const QString logStyle=QString("QPlainTextEdit {background:#142030;color:#c4d1e4;border:1px solid #2e3f57;border-radius:9px;padding:14px;font-size:12px;selection-background-color:%1;selection-color:#202124;}").arg(m_accentValue);if(m_console)m_console->setStyleSheet(logStyle);if(m_frpcConsole)m_frpcConsole->setStyleSheet(logStyle);if(auto *eula=findChild<QLabel *>("eulaLink")){const QString linkColor=dark?m_accentValue:QString("#333639");eula->setText(QString("<a href=\"https://aka.ms/MinecraftEULA\" style=\"color:%1\">阅读 Minecraft EULA ↗</a>").arg(linkColor));}if(m_hero)m_hero->setDark(dark);}
void MainWindow::chooseJava(QComboBox *target){const auto path=QFileDialog::getOpenFileName(this,"选择 java 可执行文件",QFileInfo(target->currentData().toString()).absolutePath(),
#ifdef Q_OS_WIN
    "Java (java.exe);;所有文件 (*)"
#else
    "所有文件 (*)"
#endif
);if(!path.isEmpty())setJavaChoice(target,path);}
void MainWindow::openDirectory(const QString &path){if(!QFileInfo::exists(path)){message("目录尚不存在。",true);return;}QDesktopServices::openUrl(QUrl::fromLocalFile(path));}
void MainWindow::message(const QString &text,bool error){m_globalStatus->setText(text.section('\n',0,0));m_globalStatus->setToolTip(text);if(error)QMessageBox::warning(this,"LetsPlayMC",text);}
void MainWindow::applyFont(){
    QFont font(DesktopSettings::preferredFont(QSettings().value("ui/font","source").toString()));
    font.setPixelSize(13);QApplication::setFont(font);setFont(font);
}
bool MainWindow::minimizeToTray(){
    if(!QSettings().value("ui/minimizeToTray",true).toBool()||!QSystemTrayIcon::isSystemTrayAvailable())return false;
    if(!m_tray){
        m_tray=new QSystemTrayIcon(windowIcon(),this);m_tray->setToolTip("LetsPlayMC");
        auto *menu=new QMenu(this);m_tray->setContextMenu(menu);
        auto restore=[this]{setWindowState(windowState()&~Qt::WindowMinimized);show();raise();activateWindow();};
        connect(menu->addAction("显示 LetsPlayMC"),&QAction::triggered,this,restore);
        connect(menu->addAction("退出"),&QAction::triggered,this,[this,restore]{restore();close();});
        connect(m_tray,&QSystemTrayIcon::activated,this,[restore](QSystemTrayIcon::ActivationReason reason){if(reason==QSystemTrayIcon::Trigger||reason==QSystemTrayIcon::DoubleClick)restore();});
    }
    m_tray->show();hide();return true;
}
void MainWindow::changeEvent(QEvent *event){
    QMainWindow::changeEvent(event);
    if(event->type()==QEvent::WindowStateChange&&isMinimized())QTimer::singleShot(0,this,[this]{if(isMinimized())minimizeToTray();});
}
bool MainWindow::eventFilter(QObject *obj,QEvent *event){
    if(obj==m_command&&event->type()==QEvent::KeyPress){
        const auto *key=static_cast<QKeyEvent *>(event);
        if(key->key()==Qt::Key_Tab&&key->modifiers()==Qt::NoModifier&&completeCommand())return true;
    }
    if(obj==m_consoleLogArea&&event->type()==QEvent::Resize&&m_frpcLogExpanded&&m_frpcLogAnimation->state()!=QAbstractAnimation::Running)
        m_frpcLogPanel->setFixedWidth(qRound(static_cast<QResizeEvent *>(event)->size().width()*0.42));
    if(obj==m_surface&&event->type()==QEvent::Resize)positionToast();
    if(event->type()==QEvent::Wheel){
        auto *field=qobject_cast<QWidget *>(obj);
        if(field&&isAncestorOf(field)&&(qobject_cast<QLineEdit *>(field)||
           qobject_cast<QComboBox *>(field)||qobject_cast<QAbstractSpinBox *>(field))){
            auto *wheel=static_cast<QWheelEvent *>(event);
            for(auto *parent=field->parentWidget();parent;parent=parent->parentWidget()){
                auto *scroll=qobject_cast<QScrollArea *>(parent);
                if(!scroll)continue;
                auto *target=scroll->viewport();
                const auto global=wheel->globalPosition();
                QWheelEvent forwarded(target->mapFromGlobal(global),global,wheel->pixelDelta(),wheel->angleDelta(),
                                      wheel->buttons(),wheel->modifiers(),wheel->phase(),wheel->inverted(),
                                      wheel->source(),wheel->pointingDevice());
                forwarded.setTimestamp(wheel->timestamp());
                QApplication::sendEvent(target,&forwarded);
                break;
            }
            wheel->accept();
            return true;
        }
    }
    if(obj==m_titlebar){if(event->type()==QEvent::MouseButtonDblClick){isMaximized()?showNormal():showMaximized();return true;}if(event->type()==QEvent::MouseButtonPress){auto *mouse=static_cast<QMouseEvent*>(event);if(mouse->button()==Qt::LeftButton&&windowHandle()){windowHandle()->startSystemMove();return true;}}}
    return QMainWindow::eventFilter(obj,event);
}
void MainWindow::mousePressEvent(QMouseEvent *event){if(event->button()==Qt::LeftButton&&!isMaximized()&&windowHandle()){const auto pos=event->position();Qt::Edges edges;if(pos.x()<16)edges|=Qt::LeftEdge;if(pos.x()>width()-16)edges|=Qt::RightEdge;if(pos.y()<16)edges|=Qt::TopEdge;if(pos.y()>height()-16)edges|=Qt::BottomEdge;if(edges){windowHandle()->startSystemResize(edges);return;}}QMainWindow::mousePressEvent(event);}
void MainWindow::closeEvent(QCloseEvent *event){if(m_manager.busy()||m_importing){message("操作仍在进行，请等待安装或备份完成后退出。",true);event->ignore();return;}for(const auto &p:m_manager.profiles())if(m_manager.isRunning(p.id)){QMessageBox::information(this,"服务端仍在运行","请先在控制台安全停止所有服务端，再关闭助手，以便保存世界。\n\n窗口可以最小化后继续运行。");event->ignore();return;}if(m_frpcProcess&&m_frpcProcess->state()!=QProcess::NotRunning){m_frpcProcess->terminate();if(!m_frpcProcess->waitForFinished(2500)){m_frpcProcess->kill();m_frpcProcess->waitForFinished(1000);}}event->accept();}
void MainWindow::dragEnterEvent(QDragEnterEvent *event){if(event->mimeData()->hasUrls())event->acceptProposedAction();}
void MainWindow::dropEvent(QDropEvent *event){QStringList paths;for(const auto &url:event->mimeData()->urls())if(url.isLocalFile()){const QFileInfo f(url.toLocalFile());if(f.isDir()){for(const auto &entry:QDir(f.absoluteFilePath()).entryInfoList({"*.jar"},QDir::Files|QDir::NoSymLinks))paths<<entry.absoluteFilePath();}else paths<<f.absoluteFilePath();}showPage(2);scanMods(paths);event->acceptProposedAction();}

void MainWindow::checkPort(){if(!m_portStatus||m_portStatus->property("checking").toBool())return;const auto port=quint16(m_port->value());m_portStatus->setProperty("checking",true);auto *watcher=new QFutureWatcher<PortStatus>(this);connect(watcher,&QFutureWatcher<PortStatus>::finished,this,[this,watcher,port]{const auto status=watcher->result();watcher->deleteLater();m_portStatus->setProperty("checking",false);if(port!=m_port->value()){checkPort();return;}m_portStatus->setText(status.message);m_portStatus->setStyleSheet(status.state==PortStatus::Available?(m_dark?"color:#6bd69e;":"color:#176b46;"):(m_dark?"color:#ff8d97;":"color:#b42332;"));m_portStatus->setProperty("available",status.state==PortStatus::Available);});watcher->setFuture(QtConcurrent::run([port]{return PortInspector::check(port);}));}
void MainWindow::chooseIcon(){const auto file=QFileDialog::getOpenFileName(this,"选择服务器 Logo",{},"图片 (*.png *.jpg *.jpeg *.bmp *.webp)");if(file.isEmpty())return;QString error;const auto icon=ServerManager::normalizedIcon(file,&error);if(icon.isNull()){message(error,true);return;}m_iconSource=file;m_logoPreview->setPixmap(QPixmap::fromImage(icon));}
void MainWindow::discoverJava(){
    if(m_javaScanning)return;
    m_javaScanning=true;
    for(auto *hint:{m_javaScanHint,m_defaultJavaScanHint})if(hint)hint->setText("正在检测 Java…");
    const QStringList roots{QCoreApplication::applicationDirPath(),m_directory->text()};
    auto *watcher=new QFutureWatcher<QList<JavaRuntime>>(this);
    connect(watcher,&QFutureWatcher<QList<JavaRuntime>>::finished,this,[this,watcher]{
        const auto scanned=watcher->result();watcher->deleteLater();m_javaScanning=false;
        QSet<QString> previous;for(const auto &r:m_runtimes)previous.insert(r.path);
        int fresh=0;for(const auto &r:scanned)if(!previous.contains(r.path))++fresh;
        m_runtimes=scanned;
        for(auto *field:{m_java,m_defaultJava})if(field)populateJavaChoices(field,m_runtimes);
        for(auto *hint:{m_javaScanHint,m_defaultJavaScanHint})if(hint)hint->setText(QString("检测到 %1 个新 JDK · 共 %2 个 Java 环境").arg(fresh).arg(m_runtimes.size()));
    });
    watcher->setFuture(QtConcurrent::run([roots]{return JavaDiscovery::discover(roots);}));
}
QString MainWindow::selectedJava() const {
    const auto manual=m_java->currentData().toString();if(!manual.isEmpty())return manual;
    const auto profileBeingEdited=profile(m_editId);
    const auto loader=profileBeingEdited.modLoader.isEmpty()?m_core:profileBeingEdited.modLoader;
    const auto recommended=JavaDiscovery::recommend(m_runtimes,m_versions->currentText(),loader);
    return recommended.path.isEmpty()?QStringLiteral("java"):recommended.path;
}
void MainWindow::autoConfigure(){const auto hardware=AutoConfig::hardware();const QString directory=m_editId.isEmpty()?QString():profile(m_editId).directory;const int mods=directory.isEmpty()?int(m_mods.size()):int(QDir(directory+"/mods").entryList({"*.jar"},QDir::Files).size());QString core=m_core;if(core=="custom"&&!m_editId.isEmpty()){const auto p=profile(m_editId);core=p.modLoader.isEmpty()?p.pluginApi:p.modLoader;}if(core=="custom"&&!m_customJar->text().isEmpty()){const auto caps=JarInspection::core(m_customJar->text());core=caps.modLoader.isEmpty()?caps.pluginApi:caps.modLoader;}const auto suggestion=AutoConfig::recommend(hardware,core,m_versions->currentText(),mods);m_autoAdvice->setText(suggestion.explanation);QMessageBox box(QMessageBox::Information,"自动配置建议",suggestion.explanation,QMessageBox::NoButton,this);auto *apply=box.addButton("应用推荐配置",QMessageBox::AcceptRole);box.addButton("保留当前配置",QMessageBox::RejectRole);box.exec();if(box.clickedButton()!=apply)return;m_memory->setValue(suggestion.memoryMb);m_players->setValue(suggestion.maxPlayers);m_viewDistance->setValue(suggestion.viewDistance);m_simulationDistance->setValue(suggestion.simulationDistance);setJavaChoice(m_java,{});if(JavaDiscovery::recommend(m_runtimes,m_versions->currentText(),core,ModScanner::minimumJava(m_mods)).path.isEmpty()) m_autoAdvice->setText(suggestion.explanation+"\n未发现匹配的 Java，请点击自动检测或手动选择。");checkPort();}
void MainWindow::editServer(const QString &id){if(m_importing){message("请等待模组 / 插件导入完成。",true);return;}const auto p=profile(id);if(p.id.isEmpty()||m_manager.isRunning(id))return;m_editId=id;m_core=p.core;m_name->setText(p.name);if(m_versions->findText(p.gameVersion)<0)m_versions->addItem(p.gameVersion);m_versions->setCurrentText(p.gameVersion);m_directory->setText(p.directory);setJavaChoice(m_java,p.javaAutomatic?QString():p.javaPath);m_memory->setValue(p.memoryMb);m_port->setValue(p.port);m_players->setValue(p.maxPlayers);m_motd->setText(p.motd);m_onlineMode->setChecked(p.onlineMode);m_viewDistance->setValue(p.viewDistance);m_simulationDistance->setValue(p.simulationDistance);m_iconSource=p.iconPath.isEmpty()?QDir(p.directory).filePath("server-icon.png"):p.iconPath;if(!QFileInfo::exists(m_iconSource))m_iconSource.clear();if(!m_iconSource.isEmpty())m_logoPreview->setPixmap(QPixmap::fromImage(ServerManager::normalizedIcon(m_iconSource)));else m_logoPreview->clear();for(auto *b:m_cores->buttons()){b->setChecked(b->property("coreId")==p.core);b->setEnabled(false);}m_versions->setEnabled(false);m_directory->setReadOnly(true);m_refresh->setEnabled(false);m_eula->hide();m_install->hide();m_saveEdit->show();m_cancelEdit->show();m_editBanner->setText("正在编辑："+p.name+" · 修改保存后下次启动生效");m_editBanner->show();updateCore();showPage(1);checkPort();}
void MainWindow::resetEditor(){m_editId.clear();setJavaChoice(m_java,QSettings().value("java/path").toString());m_core="fabric";for(auto *b:m_cores->buttons()){b->setEnabled(true);b->setChecked(b->property("coreId")=="fabric");}m_versions->setEnabled(true);m_directory->setReadOnly(false);m_directory->setText(QDir(m_manager.dataDirectory()).filePath("servers"));m_refresh->setEnabled(true);m_name->setText(QString("服务器%1").arg(m_manager.profiles().size()+1));m_editBanner->hide();m_eula->show();m_eula->setChecked(false);m_install->show();m_saveEdit->hide();m_cancelEdit->hide();m_customJar->clear();m_iconSource.clear();m_logoPreview->clear();updateCore();refreshVersions();}
void MainWindow::pollServer(){if(!m_serverQuery||m_serverQuery->busy()||!m_consoleTarget||m_pages->currentIndex()!=3)return;const auto p=profile(selectedConsoleId());if(p.id.isEmpty()){m_liveState->setText("请选择服务器");return;}m_queryId=p.id;m_liveState->setText("正在查询实际服务端…");m_serverQuery->query("127.0.0.1",quint16(p.port));if(m_manager.isRunning(p.id)&&!m_onlinePlayers->property("queryComplete").toBool())m_manager.sendCommand(p.id,"list");}
void MainWindow::displayStatus(const ServerStatus &status){const auto p=profile(selectedConsoleId());m_playerCounts[p.id]=status.online?status.onlinePlayers:-1;if(m_serverTable)updateProfiles();if(!status.online){m_liveState->setText(m_manager.isRunning(p.id)?"进程运行中 · 状态暂不可用":"离线 / 未响应");m_liveMotd->setText(status.error);m_liveIcon->clear();if(!m_manager.isRunning(p.id)||!m_onlinePlayers->property("authoritative").toBool())m_onlinePlayers->clear();m_onlinePlayers->setProperty("queryComplete",false);if(!m_onlinePlayers->property("authoritative").toBool())m_playerSource->setText("未获得实际在线名单");return;}m_liveState->setText(QString("在线 · %1 / %2 位玩家 · %3").arg(status.onlinePlayers).arg(status.maxPlayers).arg(status.version));m_liveMotd->setText(status.motd);QImage icon;if(status.iconPng.size()<512*1024)icon.loadFromData(status.iconPng,"PNG");if(!icon.isNull()&&icon.size()==QSize(64,64))m_liveIcon->setPixmap(QPixmap::fromImage(icon));else m_liveIcon->clear();m_onlinePlayers->setProperty("queryComplete",status.completePlayers);if(status.completePlayers){m_onlinePlayers->clear();m_onlinePlayers->addItems(status.players);m_onlinePlayers->setProperty("authoritative",true);m_playerSource->setText(QString("%1 · %2 人").arg(status.playerSource).arg(status.players.size()));}else if(!m_onlinePlayers->property("authoritative").toBool()){m_onlinePlayers->clear();m_onlinePlayers->addItems(status.players);m_playerSource->setText("SLP 返回的玩家样本，可能不完整；等待 Query / list 响应");}}
