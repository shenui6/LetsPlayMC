#include "mainwindow.h"
#include "widgets.h"
#include "brandlogo.h"
#include "corecatalog.h"
#include "portinspector.h"
#include "autoconfig.h"
#include "jarinspection.h"
#include "extensioncheck.h"
#include <QtWidgets>
#include <QtConcurrent/QtConcurrentRun>
#include <QFutureWatcher>
#include <QDesktopServices>
#include <QSaveFile>
#include <QStandardPaths>
#include <QWindow>

namespace {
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
void clearLayout(QLayout *layout) {
    while(auto *item=layout->takeAt(0)){if(item->layout()){clearLayout(item->layout());delete item->layout();}if(item->widget())delete item->widget();delete item;}
}
QString coreName(const QString &id){for(const auto &c:coreCatalog())if(c.id==id)return c.name;return id;}
QString versionCacheKey(const QString &core,bool snapshots){return "versions/"+core+(snapshots?"/all":"/releases");}
QMap<QString,QString> frpWebsiteUrls(){return {{"ChmlFrp","https://panel.chmlfrp.net/"},{"SakuraFRP","https://www.natfrp.com/"},{"LoCyanFrp","https://locyanfrp.cn/"},{"ME Frp","https://www.mefrp.com/"},{"OpenFRP","https://openfrp.net/"},{"PassNAT","https://www.passnat.com/"}};}
QMap<QString,QString> frpLoginUrls(){return {{"ChmlFrp","https://panel.chmlfrp.net/login"},{"SakuraFRP","https://www.natfrp.com/user/login"},{"LoCyanFrp","https://locyanfrp.cn/login"},{"ME Frp","https://www.mefrp.com/login"},{"OpenFRP","https://console.openfrp.net/login"},{"PassNAT","https://dashboard.passnat.com/login"}};}
void populateFrpProviders(QComboBox *combo){const auto websites=frpWebsiteUrls(),logins=frpLoginUrls();for(auto it=websites.cbegin();it!=websites.cend();++it){combo->addItem(it.key());const int index=combo->count()-1;combo->setItemData(index,it.value(),Qt::UserRole);combo->setItemData(index,logins.value(it.key()),Qt::UserRole+1);}}
}

MainWindow::MainWindow(bool offline,QWidget *parent):QMainWindow(parent),m_manager(this),m_offline(offline) {
    setWindowTitle("LetsPlayMC · Minecraft 开服助手");
    setWindowFlags(Qt::Window|Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);setAcceptDrops(true);
    setMinimumSize(1000,740);resize(1220,840);
    setWindowIcon(Ui::brandIcon());
    auto *outer=new QWidget;auto *outerLayout=new QVBoxLayout(outer);outerLayout->setContentsMargins(12,12,12,12);
    m_surface=new Ui::Surface;outerLayout->addWidget(m_surface);setCentralWidget(outer);
    auto *shadow=new QGraphicsDropShadowEffect;shadow->setBlurRadius(24);shadow->setOffset(0,4);shadow->setColor(QColor(18,37,64,36));m_surface->setGraphicsEffect(shadow);
    auto *shell=new QHBoxLayout(m_surface);shell->setContentsMargins(0,0,0,0);shell->setSpacing(0);
    m_sidebar=new QWidget;m_sidebar->setObjectName("sidebar");m_sidebar->setFixedWidth(208);
    auto *side=new QVBoxLayout(m_sidebar);side->setContentsMargins(16,27,16,20);side->setSpacing(6);
    auto *brandRow=new QHBoxLayout;brandRow->setSpacing(11);auto *logo=new QLabel;logo->setPixmap(Ui::brandIcon().pixmap(36,36));brandRow->addWidget(logo);
    auto *brandText=new QVBoxLayout;brandText->setSpacing(1);auto *brand=label("LetsPlayMC");brand->setStyleSheet("font-size:19px;font-weight:700;");brandText->addWidget(brand);brandText->addWidget(label("让开服，简单一点",nullptr,true));brandRow->addLayout(brandText);side->addLayout(brandRow);side->addSpacing(32);
    m_navContainer=new QWidget;m_navLayout=new QVBoxLayout(m_navContainer);m_navLayout->setContentsMargins(0,0,0,0);m_navLayout->setSpacing(6);side->addWidget(m_navContainer,1);
    m_nav=new QButtonGroup(this);m_nav->setExclusive(true);connect(m_nav,&QButtonGroup::idClicked,this,[this](int id){showPage(id==105?8:id);});
    auto *versionLabel=label(QString("v%1  ·  by shenshui6").arg(QStringLiteral(LETSPLAYMC_VERSION)),nullptr,true);versionLabel->setObjectName("appVersion");side->addWidget(versionLabel);
    rebuildNavigation();
    shell->addWidget(m_sidebar);
    auto *content=new QWidget;auto *right=new QVBoxLayout(content);right->setContentsMargins(0,0,0,0);right->setSpacing(0);
    m_titlebar=new QWidget;m_titlebar->setObjectName("titlebar");m_titlebar->setFixedHeight(55);m_titlebar->installEventFilter(this);
    auto *top=new QHBoxLayout(m_titlebar);top->setContentsMargins(30,8,15,6);
    m_pageCaption=label("工作台",nullptr,true);m_pageCaption->setAttribute(Qt::WA_TransparentForMouseEvents);top->addWidget(m_pageCaption);top->addStretch();
    for(int i=0;i<3;++i){auto *b=button("",i==0?Ui::Symbol::Minimize:i==1?Ui::Symbol::Maximize:Ui::Symbol::Close);b->setFixedSize(32,30);b->setObjectName(i==2?"closeButton":"windowButton");b->setToolTip(i==0?"最小化":i==1?"最大化 / 还原":"关闭");top->addWidget(b);if(i==0)connect(b,&QPushButton::clicked,this,&QWidget::showMinimized);else if(i==1)connect(b,&QPushButton::clicked,this,[this]{isMaximized()?showNormal():showMaximized();});else connect(b,&QPushButton::clicked,this,&QWidget::close);}
    right->addWidget(m_titlebar);m_pages=new QStackedWidget;right->addWidget(m_pages,1);
    m_pages->addWidget(homePage());m_pages->addWidget(createPage());m_pages->addWidget(modsPage());m_pages->addWidget(consolePage());m_pages->addWidget(settingsPage());m_pages->addWidget(aboutPage());m_pages->addWidget(serverListPage());m_pages->addWidget(serverPropertiesPage());m_pages->addWidget(tunnelPage());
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
    QSettings settings;const QString savedMode=settings.value("ui/themeMode",settings.contains("ui/dark")?(settings.value("ui/dark").toBool()?"dark":"light"):"system").toString();m_accentValue=settings.value("ui/accent","#66b2ff").toString();setThemeMode(savedMode,false);updateProfiles();showPage(0);
    m_updater=new Updater(this);
    connect(m_updater,&Updater::statusChanged,this,[this](const QString &text){if(m_updateStatus)m_updateStatus->setText(text);if(m_updateDialogStatus)m_updateDialogStatus->setText(text);});
    connect(m_updater,&Updater::downloadProgress,this,[this](qint64 received,qint64 total){if(!m_updateDownloadProgress)return;if(total>0){m_updateDownloadProgress->setRange(0,100);m_updateDownloadProgress->setValue(int(qBound(qint64(0),received*100/total,qint64(100))));m_updateDialogStatus->setText(QString("正在下载更新… %1 / %2 MB").arg(received/(1024*1024)).arg(total/(1024*1024)));}else{m_updateDownloadProgress->setRange(0,0);m_updateDialogStatus->setText("正在接收更新数据…");}});
    connect(m_updater,&Updater::failed,this,[this](const QString &text){if(m_updateStatus)m_updateStatus->setText(text);if(m_downloadUpdate)m_downloadUpdate->setEnabled(m_updater->hasUpdate());if(m_updateDialogStatus)m_updateDialogStatus->setText("更新失败："+text);if(m_updateDownloadProgress)m_updateDownloadProgress->setRange(0,100);if(m_updateDialogClose){m_updateDialogClose->setEnabled(true);m_updateDialogClose->setText("关闭");}if(!m_offline)message(text,true);});
    connect(m_updater,&Updater::noUpdate,this,[]{});
    connect(m_updater,&Updater::updateAvailable,this,[this](const QString &version,const QString &notes){if(m_downloadUpdate)m_downloadUpdate->setEnabled(true);if(m_updateStatus)m_updateStatus->setText("发现新版本 v"+version);if(m_offline)return;QMessageBox box(QMessageBox::Information,"发现新版本",QString("检测到新版本 v%1\n\n更新内容：\n%2").arg(version,notes.trimmed().isEmpty()?"此版本未提供更新说明。":notes.left(1200)),QMessageBox::NoButton,this);auto *later=box.addButton("稍后再说",QMessageBox::RejectRole);auto *now=box.addButton("立即更新",QMessageBox::AcceptRole);now->setProperty("primary",true);now->style()->unpolish(now);now->style()->polish(now);box.setDefaultButton(now);box.setEscapeButton(later);box.exec();if(box.clickedButton()==now)startUpdateDownload();});
    connect(m_updater,&Updater::updateReady,this,[this](const QString &path,const QString &version){if(m_updateStatus)m_updateStatus->setText("更新包已校验，准备重启…");if(m_updateDialogStatus)m_updateDialogStatus->setText(QString("v%1 更新包已校验完成，正在启动更新并重启…").arg(version));if(m_updateDownloadProgress){m_updateDownloadProgress->setRange(0,100);m_updateDownloadProgress->setValue(100);}if(m_updateDialogClose)m_updateDialogClose->setEnabled(false);QTimer::singleShot(1400,this,[this,path]{if(m_manager.busy()){if(m_updateDialogStatus)m_updateDialogStatus->setText("安装任务仍在运行，暂不能应用更新。请结束任务后重试。");if(m_updateDialogClose)m_updateDialogClose->setEnabled(true);return;}for(const auto &p:m_manager.profiles())if(m_manager.isRunning(p.id)){if(m_updateDialogStatus)m_updateDialogStatus->setText("服务端仍在运行，暂不能应用更新。请停止服务端后重试。");if(m_updateDialogClose)m_updateDialogClose->setEnabled(true);return;}QString error;if(m_updater->launchVerifiedUpdate(path,QCoreApplication::applicationPid(),&error))QApplication::quit();else{if(m_updateDialogStatus)m_updateDialogStatus->setText("启动更新失败："+error);if(m_updateDialogClose)m_updateDialogClose->setEnabled(true);message(error,true);}});});
    if(!m_offline&&settings.value("updates/autoCheck",true).toBool())QTimer::singleShot(2500,this,[this]{QSettings s;m_updater->checkForUpdates(false,s.value("updates/devEnabled",false).toBool());});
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
    if(!m_offline)QTimer::singleShot(400,this,[this]{discoverJava(nullptr);});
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
    if(m_manager.busy()){message("安装或导入任务仍在运行，请完成后再更新。",true);return;}
    for(const auto &p:m_manager.profiles())if(m_manager.isRunning(p.id)){message("请先安全停止所有运行中的服务端，再开始更新。",true);return;}
    ensureUpdateProgressDialog();m_updateDialogStatus->setText("正在连接下载源、检查校验文件并准备下载…");m_updateDownloadProgress->setRange(0,0);m_updateDialogClose->setEnabled(true);m_updateDialogClose->setText("隐藏窗口");m_updateDialog->show();m_updateDialog->raise();
    QStringList mirrors;for(const auto &line:m_mirrorList->toPlainText().split('\n'))if(!line.trimmed().isEmpty())mirrors<<line.trimmed();m_updater->downloadAndInstall(m_updateSource->currentText(),mirrors);
}

QWidget *MainWindow::homePage() {
    auto *page=new QWidget;auto *layout=pageLayout(page);
    auto *headingRow=new QHBoxLayout;auto *titles=new QVBoxLayout;titles->setSpacing(5);titles->addWidget(label("欢迎回来，服主","heading"));titles->addWidget(label("从一个方块开始，创造属于你们的世界。",nullptr,true));headingRow->addLayout(titles,1);m_instanceCount=label("0 个服务端","badge");m_instanceCount->setMaximumHeight(30);headingRow->addWidget(m_instanceCount);layout->addLayout(headingRow);
    m_hero=new Ui::Hero;auto *heroLayout=new QVBoxLayout(m_hero);heroLayout->setContentsMargins(26,23,26,23);heroLayout->setSpacing(8);
    heroLayout->addWidget(label("A WORLD OF POSSIBILITIES","eyebrow"));auto *heroTitle=label("下一段冒险，由你开启。");heroTitle->setStyleSheet("font-size:26px;font-weight:600;");heroLayout->addWidget(heroTitle);
    heroLayout->addWidget(label("选版本、挑核心、筛模组。\n把复杂的准备，交给 LetsPlayMC。",nullptr,true));heroLayout->addStretch();
    auto *heroButtons=new QHBoxLayout;auto *create=button("创建我的服务端",Ui::Symbol::Plus,true);heroButtons->addWidget(create);auto *guide=button("了解服务端核心",Ui::Symbol::Arrow);heroButtons->addWidget(guide);heroButtons->addStretch();heroLayout->addLayout(heroButtons);connect(create,&QPushButton::clicked,this,[this]{resetEditor();showPage(1);});connect(guide,&QPushButton::clicked,this,[this]{showPage(6);});layout->addWidget(m_hero);
    auto *section=new QHBoxLayout;section->addWidget(label("我的服务端","section"));section->addStretch();auto *newButton=button("新建",Ui::Symbol::Plus);connect(newButton,&QPushButton::clicked,this,[this]{showPage(6);});section->addWidget(newButton);layout->addLayout(section);
    m_serverContainer=new QWidget;m_serverLayout=new QVBoxLayout(m_serverContainer);m_serverLayout->setContentsMargins(0,0,0,0);m_serverLayout->setSpacing(12);layout->addWidget(m_serverContainer);
    auto *quick=new QHBoxLayout;quick->setSpacing(14);
    const QList<QPair<QString,QString>> tips={{"本地智能筛选","读取 Mod 元数据，隔离客户端模组"},{"选择合适的核心","模组服与插件服，各有合适的选择"},{"安心管理世界","实时日志、控制台指令与停服备份"}};
    for(int i=0;i<tips.size();++i){auto *c=Ui::card();auto *l=cardLayout(c);auto *n=label(QString("0%1").arg(i+1),"eyebrow");l->addWidget(n);l->addWidget(label(tips[i].first,"section"));l->addWidget(label(tips[i].second,nullptr,true));quick->addWidget(c,1);}layout->addLayout(quick);layout->addStretch();return scrollPage(page);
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
    auto *page=new QWidget;auto *layout=pageLayout(page);heading(layout,"FRP 隧道","将已在服务商面板创建的公网映射关联到本地 Minecraft 服务端。登录和隧道创建在服务商网站完成，助手不保存凭据。");
    auto *provider=Ui::card();auto *pl=cardLayout(provider);pl->addWidget(label("服务商与隧道","section"));
    m_tunnelProvider=new QComboBox;m_tunnelProvider->setObjectName("tunnelProvider");populateFrpProviders(m_tunnelProvider);
    auto *row=new QHBoxLayout;row->addWidget(label("服务商"));row->addWidget(m_tunnelProvider,1);auto *site=button("访问官网",Ui::Symbol::Arrow,true);site->setObjectName("tunnelVisitProvider");row->addWidget(site);pl->addLayout(row);
    m_tunnelStatus=label("选择服务商时自动检查当前登录状态。",nullptr,true);m_tunnelStatus->setObjectName("tunnelStatus");pl->addWidget(m_tunnelStatus);
    auto *form=new QFormLayout;m_tunnelHost=new QLineEdit;m_tunnelHost->setObjectName("tunnelPublicHost");m_tunnelHost->setPlaceholderText("服务商分配的公网域名或 IP");m_tunnelRemotePort=new QSpinBox;m_tunnelRemotePort->setRange(1,65535);m_tunnelRemotePort->setObjectName("tunnelPublicPort");m_tunnelLocalPort=new QSpinBox;m_tunnelLocalPort->setRange(1,65535);m_tunnelLocalPort->setObjectName("tunnelLocalPort");form->addRow("公网地址",m_tunnelHost);form->addRow("公网端口",m_tunnelRemotePort);form->addRow("本地服务端口",m_tunnelLocalPort);pl->addLayout(form);
    auto *actions=new QHBoxLayout;auto *autoConfig=button("自动配置",Ui::Symbol::Check,true);autoConfig->setObjectName("autoConfigureTunnel");auto *save=button("保存隧道映射",Ui::Symbol::Check);save->setObjectName("saveTunnel");actions->addWidget(autoConfig);actions->addWidget(save);actions->addStretch();pl->addLayout(actions);layout->addWidget(provider);
    auto *frpcCard=Ui::card();auto *fl=cardLayout(frpcCard);fl->addWidget(label("FRPC 客户端配置","section"));fl->addWidget(label("便携版已内置 FRPC（Apache-2.0）。选择本机 FRP 配置文件即可；配置中的服务端凭据由 FRPC 读取，LetsPlayMC 只保存文件路径。",nullptr,true));
    auto *configRow=new QHBoxLayout;m_frpcConfig=new QLineEdit;m_frpcConfig->setObjectName("frpcConfigPath");m_frpcConfig->setReadOnly(true);m_frpcConfig->setPlaceholderText("选择已有的 FRP 配置文件");auto *browseConfig=button("选择配置文件",Ui::Symbol::Folder);browseConfig->setObjectName("browseFrpcConfig");configRow->addWidget(m_frpcConfig,1);configRow->addWidget(browseConfig);fl->addLayout(configRow);layout->addWidget(frpcCard);
    auto *guide=Ui::card();auto *gl=cardLayout(guide);gl->addWidget(label("隧道状态与安全说明","section"));gl->addWidget(label("此版本暂不声称已登录或读取远端隧道占用：六家服务商没有可在未授权状态下通用调用的公开接口。创建/选择隧道请在服务商控制台进行，再将分配地址、端口填入此页。灰色占用状态、账号登录态和远程自动改端口需服务商提供官方 API 后才能可靠实现。",nullptr,true));layout->addWidget(guide);layout->addStretch();
    connect(site,&QPushButton::clicked,this,[this]{openFrpPortal(false);});
    connect(m_tunnelProvider,&QComboBox::currentTextChanged,this,[this]{QSettings st;const QString key="tunnels/"+m_selectedServerId+"/";m_tunnelHost->setText(st.value(key+"host").toString());m_tunnelRemotePort->setValue(st.value(key+"remotePort",25565).toInt());if(m_frpcConfig)m_frpcConfig->setText(st.value(key+"frpcConfig").toString());refreshFrpcControls();if(!m_loadingTunnel&&m_pages->currentIndex()==8)checkFrpProvider();});
    connect(autoConfig,&QPushButton::clicked,this,[this]{const auto p=profile(m_selectedServerId);if(p.id.isEmpty())return;m_tunnelLocalPort->setValue(p.port);m_tunnelStatus->setText(QString("已按本地服务端口 %1 生成映射建议。请在服务商面板同步此端口后保存。 ").arg(p.port));});
    connect(save,&QPushButton::clicked,this,[this]{configureTunnel(false);});
    connect(browseConfig,&QPushButton::clicked,this,[this]{const QString path=QFileDialog::getOpenFileName(this,"选择 FRP 配置文件",QStandardPaths::writableLocation(QStandardPaths::HomeLocation),"FRP 配置 (*.toml *.ini *.yaml *.yml *.json);;所有文件 (*)");if(path.isEmpty())return;m_frpcConfig->setText(path);QSettings().setValue("tunnels/"+m_selectedServerId+"/frpcConfig",path);refreshFrpcControls();});
    return scrollPage(page);
}
void MainWindow::openFrpPortal(bool login){
    const QString name=m_tunnelProvider&&m_pages->currentIndex()==8?m_tunnelProvider->currentText():m_frpProvider->currentText();
    QComboBox *provider=m_tunnelProvider&&m_pages->currentIndex()==8?m_tunnelProvider:m_frpProvider;
    const QString url=provider->currentData(login?Qt::UserRole+1:Qt::UserRole).toString();
    if(url.isEmpty()||!QDesktopServices::openUrl(QUrl(url))){message(login?"无法打开服务商登录页面，请检查系统浏览器设置。":"无法打开服务商官网，请检查系统浏览器设置。",true);return;}
    if(login)message("已打开 "+name+" 登录页面。登录状态无法从外部浏览器自动确认；请登录后返回继续配置。应用不会读取浏览器 Cookie，也不会保存密码或 Token。");
}
void MainWindow::checkFrpProvider(){
    const bool tunnel=m_pages->currentIndex()==8;const QString name=tunnel?m_tunnelProvider->currentText():m_frpProvider->currentText();QLabel *status=tunnel?m_tunnelStatus:m_frpStatus;
    if(status)status->setText(name+"：等待在服务商页面登录");
    QMessageBox box(QMessageBox::Information,"请登录 FRP 服务商",QString("将为 %1 打开登录页面。登录状态无法在外部浏览器间共享，LetsPlayMC 不会读取浏览器 Cookie 或保存密码、Token。登录后请返回应用继续配置隧道。").arg(name),QMessageBox::NoButton,this);
    auto *later=box.addButton("稍后再说",QMessageBox::RejectRole);auto *visit=box.addButton("前往登录",QMessageBox::AcceptRole);visit->setObjectName("loginFrpProvider");visit->setProperty("primary",true);visit->style()->unpolish(visit);visit->style()->polish(visit);box.setDefaultButton(visit);box.exec();
    if(box.clickedButton()==visit){openFrpPortal(true);if(status)status->setText("已打开 "+name+" 登录页面；请在浏览器登录后返回。应用无法读取外部浏览器登录状态。");}
    else if(box.clickedButton()==later&&status)status->setText(name+" 登录状态未验证。选择此服务商时可再次打开登录页面。");
}
void MainWindow::configureTunnel(bool force){
    const auto p=profile(m_selectedServerId);if(p.id.isEmpty()){message("请先从服务器列表中选择一台服务端。",true);return;}
    const QString provider=m_tunnelProvider->currentText(),host=m_tunnelHost->text().trimmed();const int remote=m_tunnelRemotePort->value(),local=m_tunnelLocalPort->value();if(host.isEmpty()){message("请先从服务商控制台创建隧道，并填写公网域名或 IP。",true);return;}
    if(local!=p.port&&!force){QMessageBox box(QMessageBox::Warning,"隧道与本地端口不匹配",QString("当前本地服务端口为 %1，所选隧道映射到本地端口 %2。可先点“自动配置”让映射建议匹配本地端口，或强制保存当前设置。").arg(p.port).arg(local),QMessageBox::NoButton,this);auto *forceButton=box.addButton("强制使用",QMessageBox::RejectRole);auto *decline=box.addButton("不使用此隧道",QMessageBox::AcceptRole);decline->setProperty("primary",true);decline->style()->unpolish(decline);decline->style()->polish(decline);box.setDefaultButton(decline);box.exec();if(box.clickedButton()==decline){QSettings().setValue("tunnels/"+p.id+"/enabled",false);m_tunnelStatus->setText("已选择不使用此隧道；可点击自动配置后重新保存。");return;}if(box.clickedButton()!=forceButton)return;force=true;}
    QSettings st;const QString key="tunnels/"+p.id+"/";st.setValue(key+"provider",provider);st.setValue(key+"host",host);st.setValue(key+"remotePort",remote);st.setValue(key+"localPort",local);st.setValue(key+"enabled",true);m_tunnelStatus->setText(QString("映射已保存在本机：%1:%2 → localhost:%3。请按服务商要求启动 frpc 客户端。").arg(host).arg(remote).arg(local));refreshFrpcControls();message("隧道映射已保存。本机没有保存账号、密码或 Token。");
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
    QSettings settings;m_java=new QLineEdit(settings.value("java/path","java").toString());m_java->setObjectName("javaPath");auto *javaButton=button("选择",Ui::Symbol::Folder);auto *scanJava=button("自动检测 Java",Ui::Symbol::Search);scanJava->setObjectName("detectJavaButton");auto *javaRow=new QHBoxLayout;javaRow->addWidget(m_java,1);javaRow->addWidget(javaButton);javaRow->addWidget(scanJava);form->addWidget(label("Java 环境"),4,0);form->addLayout(javaRow,4,1,1,3);connect(javaButton,&QPushButton::clicked,this,[this]{chooseJava(m_java);});connect(scanJava,&QPushButton::clicked,this,[this]{discoverJava(m_java);});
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
ServerProfile MainWindow::formProfile()const{ServerProfile p=profile(m_editId);p.name=m_name->text().trimmed();p.gameVersion=m_versions->currentText().trimmed();p.core=m_core;p.directory=m_directory->text().trimmed();p.javaPath=m_java->text().trimmed();p.memoryMb=m_memory->value();p.port=m_port->value();p.maxPlayers=m_players->value();p.motd=m_motd->text();p.onlineMode=m_onlineMode->isChecked();p.viewDistance=m_viewDistance->value();p.simulationDistance=m_simulationDistance->value();p.iconPath=m_iconSource;return p;}
void MainWindow::installServer(){
    if(m_importing){message("请等待模组 / 插件导入完成。",true);return;}
    if(m_name->text().trimmed().isEmpty()||m_versions->currentText().trimmed().isEmpty()||m_java->text().trimmed().isEmpty()){message("请填写名称、游戏版本与 Java 环境。",true);return;}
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
    m_modTable=new QTreeWidget;m_modTable->setObjectName("modTable");m_modTable->setColumnCount(5);m_modTable->setHeaderLabels({"模组 / 文件","运行端","加载器","版本","判断依据"});m_modTable->setRootIsDecorated(false);m_modTable->setAlternatingRowColors(false);m_modTable->setUniformRowHeights(true);m_modTable->setMinimumHeight(245);m_modTable->setSelectionMode(QAbstractItemView::ExtendedSelection);m_modTable->setWordWrap(false);m_modTable->header()->setSectionResizeMode(0,QHeaderView::ResizeToContents);m_modTable->header()->setSectionResizeMode(4,QHeaderView::Stretch);m_modTable->setColumnWidth(1,95);m_modTable->setColumnWidth(2,90);m_modTable->setColumnWidth(3,90);layout->addWidget(m_modTable,1);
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
    auto *watcher=new QFutureWatcher<QList<ModInfo>>(this);
    connect(watcher,&QFutureWatcher<QList<ModInfo>>::finished,this,[this,watcher]{const auto results=watcher->result();for(const auto &mod:results){auto it=std::find_if(m_mods.begin(),m_mods.end(),[&](const ModInfo &m){return m.path==mod.path;});if(it==m_mods.end())m_mods<<mod;else *it=mod;}watcher->deleteLater();m_scanning=false;m_modAdd->setEnabled(true);m_modImport->setEnabled(true);renderMods();message(QString("分析完成：%1 个文件，未上传任何模组内容。").arg(results.size()));});
    watcher->setFuture(QtConcurrent::run([jars]{return ModScanner::scanFiles(jars);}));
}

void MainWindow::renderMods(){
    QSignalBlocker block(m_modTable);m_modTable->clear();int client=0,server=0,universal=0,unknown=0,invalid=0,plugin=0,visible=0;
    for(int i=0;i<m_mods.size();++i){const auto &m=m_mods[i];int type=0;switch(m.side){case ModSide::Client:++client;type=1;break;case ModSide::Server:++server;type=2;break;case ModSide::Universal:++universal;type=3;break;case ModSide::Unknown:++unknown;type=4;break;case ModSide::Plugin:++plugin;type=5;break;case ModSide::Invalid:++invalid;type=6;break;}
        if(m_modFilter->currentIndex()>0&&type!=m_modFilter->currentIndex())continue;if(m_detailSection=="mods"&&m.side==ModSide::Plugin)continue;if(m_detailSection=="plugins"&&m.side!=ModSide::Plugin)continue;
        const auto query=m_searchMods->text().trimmed();if(!query.isEmpty()&&!(m.name+" "+m.fileName+" "+m.id).contains(query,Qt::CaseInsensitive))continue;
        auto *item=new QTreeWidgetItem(m_modTable,{m.name.isEmpty()?m.fileName:m.name,ModScanner::sideName(m.side),m.loader,m.version,m.reason});item->setData(0,Qt::UserRole,i);item->setFlags(item->flags()|Qt::ItemIsUserCheckable);if(m.side==ModSide::Invalid)item->setFlags(item->flags()&~Qt::ItemIsUserCheckable);else item->setCheckState(0,m.selected?Qt::Checked:Qt::Unchecked);
        item->setToolTip(0,m.fileName+"\n"+m.id+"\n"+m.path);item->setToolTip(4,m.reason+"\n前置依赖："+m.dependencies.join(", "));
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
    m_console=new QPlainTextEdit;m_console->setReadOnly(true);m_console->setMaximumBlockCount(3000);m_console->setObjectName("consoleOutput");m_console->setPlaceholderText("启动服务端后显示实时日志。");columns->addWidget(m_console,1);
    m_frpcLogPanel=new QWidget;m_frpcLogPanel->setObjectName("frpcLogPanel");m_frpcLogPanel->setFixedWidth(0);m_frpcLogPanel->hide();
    auto *frpcLayout=new QVBoxLayout(m_frpcLogPanel);frpcLayout->setContentsMargins(12,0,0,0);
    m_frpcConsole=new QPlainTextEdit;m_frpcConsole->setReadOnly(true);m_frpcConsole->setMaximumBlockCount(3000);m_frpcConsole->setObjectName("frpcConsoleOutput");m_frpcConsole->setAccessibleName("FRPC 日志");m_frpcConsole->setPlaceholderText("启动隧道后显示 FRPC 输出。");frpcLayout->addWidget(m_frpcConsole);columns->addWidget(m_frpcLogPanel);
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
    if(!m_frpcToggle||!m_consoleTarget)return;const QString id=selectedConsoleId();QSettings st;const QString key="tunnels/"+id+"/";const QString config=st.value(key+"frpcConfig").toString();QString embedded=QDir(QCoreApplication::applicationDirPath()).filePath("frpc");
#ifdef Q_OS_WIN
    embedded+=".exe";
#endif
    const bool mapped=st.value(key+"enabled",false).toBool()&&!st.value(key+"host").toString().trimmed().isEmpty()&&QFileInfo(embedded).isFile()&&!config.isEmpty()&&QFileInfo(config).isFile();const bool running=m_frpcProcess&&m_frpcProcess->state()!=QProcess::NotRunning&&m_frpcServerId==id;const bool busy=m_frpcProcess&&m_frpcProcess->state()!=QProcess::NotRunning&&!running;
    m_frpcToggle->setText(running?"关闭隧道":"开启隧道");m_frpcToggle->setEnabled(running||(mapped&&!busy));m_frpcToggle->setToolTip(!mapped?"请先在隧道页面保存并启用有效映射。":busy?"另一个服务器的 FRPC 隧道正在运行。":"启动或关闭当前服务器的 FRPC 隧道。");
}
void MainWindow::toggleFrpc(){
    if(!m_frpcProcess)return;const QString id=selectedConsoleId();if(m_frpcProcess->state()!=QProcess::NotRunning){if(m_frpcServerId!=id){message("当前 FRPC 正在为另一台服务器运行，请先切换到该服务器关闭隧道。",true);return;}appendFrpcLog("[LetsPlayMC] 正在关闭 FRPC…");m_frpcProcess->terminate();QTimer::singleShot(2500,m_frpcProcess,[this]{if(m_frpcProcess&&m_frpcProcess->state()!=QProcess::NotRunning){appendFrpcLog("[LetsPlayMC] FRPC 未及时退出，正在强制结束进程。");m_frpcProcess->kill();}});refreshFrpcControls();return;}
    QSettings st;const QString key="tunnels/"+id+"/";if(!st.value(key+"enabled",false).toBool()||st.value(key+"host").toString().trimmed().isEmpty()){message("当前服务器没有已启用的隧道映射，请先在隧道页面保存映射。",true);return;}
    const QString config=st.value(key+"frpcConfig").toString();QString executable=QDir(QCoreApplication::applicationDirPath()).filePath("frpc");
#ifdef Q_OS_WIN
    executable+=".exe";
#endif
    if(!QFileInfo(executable).isFile()||config.isEmpty()||!QFileInfo(config).isFile()){message("FRPC 内置程序或配置文件不可用。请重新解压完整便携包，并在隧道页面选择配置文件。",true);return;}
    m_frpcServerId=id;appendFrpcLog(QString("[LetsPlayMC] 启动内置 FRPC：%1 -c %2").arg(QFileInfo(executable).fileName(),QFileInfo(config).fileName()));m_frpcProcess->setProgram(executable);m_frpcProcess->setArguments({"-c",config});m_frpcProcess->setWorkingDirectory(QFileInfo(config).absolutePath());m_frpcProcess->start();refreshFrpcControls();
}

QWidget *MainWindow::settingsPage(){
    auto *page=new QWidget;auto *layout=pageLayout(page);heading(layout,"设置","让开服助手，变成你习惯的样子。");
    auto *appearance=Ui::card();auto *a=cardLayout(appearance);a->addWidget(label("外观模式与强调色","section"));a->addWidget(label("可跟随系统主题，或固定使用深色、浅色；强调色会应用到按钮、选择状态与焦点提示。",nullptr,true));
    auto *themes=new QHBoxLayout;m_systemThemeButton=button("跟随系统",Ui::Symbol::Settings);m_systemThemeButton->setObjectName("systemTheme");m_lightButton=button("浅色",Ui::Symbol::Sun);m_lightButton->setObjectName("lightTheme");m_darkButton=button("深色",Ui::Symbol::Moon);m_darkButton->setObjectName("darkTheme");for(auto *b:{m_systemThemeButton,m_lightButton,m_darkButton}){b->setMinimumHeight(48);themes->addWidget(b);}a->addLayout(themes);
    auto *accentRow=new QHBoxLayout;accentRow->addWidget(label("强调色"));m_accentColor=new QComboBox;m_accentColor->setObjectName("accentColor");const QList<QPair<QString,QString>> accents={{"蔚蓝色","#66b2ff"},{"淡绿色","#ccffcc"},{"玫瑰红","#ff0000"},{"樱花粉","#FFCDF7"},{"富贵金","#ECE03B"}};for(const auto &entry:accents){QPixmap swatch(18,18);swatch.fill(QColor(entry.second));m_accentColor->addItem(QIcon(swatch),entry.first+"  "+entry.second,entry.second);}accentRow->addWidget(m_accentColor,1);a->addLayout(accentRow);connect(m_accentColor,&QComboBox::currentIndexChanged,this,[this]{m_accentValue=m_accentColor->currentData().toString();QSettings().setValue("ui/accent",m_accentValue);setThemeMode(m_themeModeValue);});
    auto *startup=new QCheckBox("启动时播放 LPMC 水滴动画（可点击或按 Esc 跳过）");startup->setObjectName("startupAnimationToggle");startup->setChecked(QSettings().value("ui/startupAnimation",true).toBool());a->addWidget(startup);connect(startup,&QCheckBox::toggled,this,[](bool enabled){QSettings().setValue("ui/startupAnimation",enabled);});layout->addWidget(appearance);connect(m_systemThemeButton,&QPushButton::clicked,this,[this]{setThemeMode("system");});connect(m_lightButton,&QPushButton::clicked,this,[this]{setThemeMode("light");});connect(m_darkButton,&QPushButton::clicked,this,[this]{setThemeMode("dark");});
    auto *java=Ui::card();auto *j=cardLayout(java);j->addWidget(label("默认 Java 环境","section"));j->addWidget(label("为新建服务端使用此路径。不同游戏版本可以在创建时单独指定 Java。",nullptr,true));auto *javaRow=new QHBoxLayout;QSettings settings;m_defaultJava=new QLineEdit(settings.value("java/path","java").toString());auto *browse=button("浏览",Ui::Symbol::Folder);auto *scan=button("自动检测",Ui::Symbol::Search);connect(scan,&QPushButton::clicked,this,[this]{discoverJava(m_defaultJava);});auto *save=button("保存",Ui::Symbol::Check,true);javaRow->addWidget(m_defaultJava,1);javaRow->addWidget(browse);javaRow->addWidget(scan);javaRow->addWidget(save);j->addLayout(javaRow);layout->addWidget(java);connect(browse,&QPushButton::clicked,this,[this]{chooseJava(m_defaultJava);});connect(save,&QPushButton::clicked,this,[this]{if(m_defaultJava->text().trimmed().isEmpty()){message("Java 路径不能为空。",true);return;}QSettings s;s.setValue("java/path",m_defaultJava->text().trimmed());m_java->setText(m_defaultJava->text().trimmed());message("已保存默认 Java 路径。");});
    auto *frp=Ui::card();auto *frpLayout=cardLayout(frp);frpLayout->addWidget(label("FRP 隧道服务商","section"));frpLayout->addWidget(label("选择服务商时自动检查本应用的服务商会话；未连接时会弹出登录提示，可直接访问官网。系统浏览器的登录状态无法自动共享给桌面程序；隧道创建与选择需在服务商官网完成。此工具不会收集或保存账号密码、Token。",nullptr,true));
    m_frpProvider=new QComboBox;m_frpProvider->setObjectName("frpProvider");populateFrpProviders(m_frpProvider);
    auto *frpRow=new QHBoxLayout;frpRow->addWidget(m_frpProvider,1);auto *frpSite=button("访问官网",Ui::Symbol::Arrow,true);frpSite->setObjectName("visitFrpProvider");frpRow->addWidget(frpSite);frpLayout->addLayout(frpRow);m_frpStatus=label("选择服务商时自动检查本应用会话；未连接时提示登录。",nullptr,true);m_frpStatus->setObjectName("frpProviderStatus");frpLayout->addWidget(m_frpStatus);layout->addWidget(frp);
    connect(m_frpProvider,&QComboBox::currentTextChanged,this,[this]{checkFrpProvider();});connect(frpSite,&QPushButton::clicked,this,[this]{openFrpPortal(false);});
    auto *coreSources=Ui::card();auto *cs=cardLayout(coreSources);cs->addWidget(label("服务端核心下载源","section"));cs->addWidget(label("适用于原版、Fabric、Forge、NeoForge 与 Paper 系核心安装包。每行填写一个 HTTPS 镜像模板并包含 {url}；模板会收到完整下载 URL。助手按速度排序尝试，失败或摘要校验不符时回退官方源。",nullptr,true));auto *coreSourceRow=new QHBoxLayout;auto *corePreference=new QComboBox;corePreference->setObjectName("coreSourcePreference");corePreference->addItems({"优先选择最快的下载源","优先选择官方源","优先自定义镜像源"});coreSourceRow->addWidget(label("来源策略"));coreSourceRow->addWidget(corePreference,1);cs->addLayout(coreSourceRow);auto *presetRow=new QHBoxLayout;auto *coreMirrorPreset=new QComboBox;coreMirrorPreset->setObjectName("coreMirrorPreset");coreMirrorPreset->addItem("预设：常用 GitHub 镜像组合", "common");coreMirrorPreset->addItem("预设：仅使用官方源", "official");auto *applyCorePreset=button("应用预设",Ui::Symbol::Check);applyCorePreset->setObjectName("applyCoreMirrorPreset");presetRow->addWidget(coreMirrorPreset,1);presetRow->addWidget(applyCorePreset);cs->addLayout(presetRow);auto *coreMirrorList=new QPlainTextEdit;coreMirrorList->setObjectName("coreMirrorList");coreMirrorList->setMaximumHeight(84);coreMirrorList->setPlaceholderText("每行填写一个 HTTPS 镜像模板，并使用 {url} 占位符。");QSettings coreSettings;corePreference->setCurrentIndex(coreSettings.value("core/sourcePreference",0).toInt());const QStringList defaultMirrors={"https://gh-proxy.com/{url}","https://ghproxy.net/{url}","https://ghfast.top/{url}"};coreMirrorList->setPlainText(coreSettings.value("core/mirrors",defaultMirrors).toStringList().join("\n"));connect(applyCorePreset,&QPushButton::clicked,this,[coreMirrorPreset,coreMirrorList]{coreMirrorList->setPlainText(coreMirrorPreset->currentData().toString()=="official"?QString():QStringList{"https://gh-proxy.com/{url}","https://ghproxy.net/{url}","https://ghfast.top/{url}"}.join("\n"));});cs->addWidget(coreMirrorList);cs->addWidget(label("核心上游源示例：Mojang piston-data · Fabric meta.fabricmc.net · Forge maven.minecraftforge.net · NeoForge maven.neoforged.net · Paper api.papermc.io。GitHub 代理模板只适用于 GitHub 托管的安装包；其他上游源继续使用官方地址。",nullptr,true));auto *saveCoreSources=button("保存核心下载源",Ui::Symbol::Check,true);saveCoreSources->setObjectName("saveCoreSources");cs->addWidget(saveCoreSources);connect(saveCoreSources,&QPushButton::clicked,this,[this,corePreference,coreMirrorList]{QStringList values;for(const auto &line:coreMirrorList->toPlainText().split('\n')){const auto value=line.trimmed();if(value.isEmpty())continue;const QUrl u(value);if(u.scheme()!="https"||u.host().isEmpty()||!value.contains("{url}")){message("每个镜像必须是 HTTPS 地址并包含 {url} 占位符。",true);return;}values<<value;}QSettings s;s.setValue("core/sourcePreference",corePreference->currentIndex());s.setValue("core/mirrors",values);message("核心下载源设置已保存；下载失败或摘要校验不通过时会回退官方源。");});layout->addWidget(coreSources);    auto *updates=Ui::card();auto *u=cardLayout(updates);u->addWidget(label("自动更新","section"));u->addWidget(label("检查 GitHub Releases，下载后先校验 SHA-256，再安全替换程序文件。服务器与偏好设置保存在独立数据目录。",nullptr,true));
    QSettings updateSettings; m_autoUpdates=new QCheckBox("启动时自动检查更新");m_autoUpdates->setObjectName("autoUpdateToggle");m_autoUpdates->setChecked(updateSettings.value("updates/autoCheck",true).toBool());m_devUpdates=new QCheckBox("检查 dev 预发布版本");m_devUpdates->setObjectName("devUpdateToggle");m_devUpdates->setChecked(updateSettings.value("updates/devEnabled",false).toBool());u->addWidget(m_autoUpdates);u->addWidget(m_devUpdates);u->addWidget(label("dev 通道默认关闭；开启后将以最新 dev 版本作为更新目标。","notice"));
    auto *sourceRow=new QHBoxLayout;sourceRow->addWidget(label("下载源优先级","section"));m_updateSource=new QComboBox;m_updateSource->setObjectName("updateSourcePreference");m_updateSource->addItem("优先选择最快的下载源");m_updateSource->addItem("官方源");sourceRow->addWidget(m_updateSource,1);u->addLayout(sourceRow);
    m_mirrorList=new QPlainTextEdit;m_mirrorList->setObjectName("updateMirrorList");m_mirrorList->setMaximumHeight(92);m_mirrorList->setPlaceholderText("每行一个 GitHub 代理前缀，例如 https://ghproxy.net");m_mirrorList->setPlainText(updateSettings.value("updates/mirrors",QStringList{"https://ghproxy.net","https://gh-proxy.com","https://ghfast.top"}).toStringList().join("\n"));u->addWidget(label("镜像源列表（每行一个，可增删）",nullptr,true));u->addWidget(m_mirrorList);
    m_updateStatus=label("尚未检查更新",nullptr,true);m_updateStatus->setObjectName("updateStatus");u->addWidget(m_updateStatus);auto *updateButtons=new QHBoxLayout;auto *checkUpdate=button("立即检查",Ui::Symbol::Refresh);m_downloadUpdate=button("下载并安装更新",Ui::Symbol::Arrow,true);m_downloadUpdate->setEnabled(false);updateButtons->addWidget(checkUpdate);updateButtons->addWidget(m_downloadUpdate);updateButtons->addStretch();u->addLayout(updateButtons);layout->addWidget(updates);
    const QString storedPreference=updateSettings.value("updates/sourcePreference","优先选择最快的下载源").toString();if(m_updateSource->findText(storedPreference)<0&&storedPreference.startsWith("镜像："))m_updateSource->addItem(storedPreference);m_updateSource->setCurrentText(storedPreference);
    auto saveUpdateSettings=[this]{QSettings s;s.setValue("updates/autoCheck",m_autoUpdates->isChecked());s.setValue("updates/devEnabled",m_devUpdates->isChecked());s.setValue("updates/sourcePreference",m_updateSource->currentText());QStringList list;for(const auto &line:m_mirrorList->toPlainText().split('\n'))if(!line.trimmed().isEmpty())list<<line.trimmed().remove(QRegularExpression("/$"));s.setValue("updates/mirrors",list);};
    connect(m_autoUpdates,&QCheckBox::toggled,this,[saveUpdateSettings](bool){saveUpdateSettings();});connect(m_devUpdates,&QCheckBox::toggled,this,[saveUpdateSettings](bool){saveUpdateSettings();});connect(m_updateSource,&QComboBox::currentTextChanged,this,[saveUpdateSettings](const QString &){saveUpdateSettings();});connect(m_mirrorList,&QPlainTextEdit::textChanged,this,[this,saveUpdateSettings]{const QString selected=m_updateSource->currentText();QStringList hosts;for(const auto &line:m_mirrorList->toPlainText().split('\n'))if(!line.trimmed().isEmpty())hosts<<line.trimmed().remove(QRegularExpression("/$"));m_updateSource->blockSignals(true);while(m_updateSource->count()>2)m_updateSource->removeItem(2);for(const auto &host:hosts)m_updateSource->addItem("镜像："+host);m_updateSource->setCurrentText(selected);m_updateSource->blockSignals(false);saveUpdateSettings();});
    connect(checkUpdate,&QPushButton::clicked,this,[this]{m_updater->checkForUpdates(true,m_devUpdates->isChecked());});connect(m_downloadUpdate,&QPushButton::clicked,this,[this]{startUpdateDownload();});
    auto *storage=Ui::card();auto *s=cardLayout(storage);s->addWidget(label("本地数据与隐私","section"));auto *path=label(m_manager.dataDirectory(),nullptr,true);path->setTextInteractionFlags(Qt::TextSelectableByMouse);s->addWidget(path);s->addWidget(label("配置仅保存在本机；不内置账号、令牌或密码，不采集使用统计。查询版本和下载核心会连接相应的上游服务。",nullptr,true));auto *open=button("打开数据目录",Ui::Symbol::Folder);s->addWidget(open,0,Qt::AlignLeft);connect(open,&QPushButton::clicked,this,[this]{openDirectory(m_manager.dataDirectory());});layout->addWidget(storage);layout->addStretch();return scrollPage(page);
}

QWidget *MainWindow::aboutPage(){
    auto *page=new QWidget;auto *layout=pageLayout(page);heading(layout,"关于 LetsPlayMC","每一个值得期待的世界，都从一次简单的开始诞生。");
    auto *card=Ui::card();auto *c=cardLayout(card);auto *logo=label("");logo->setObjectName("aboutLogo");logo->setAlignment(Qt::AlignLeft|Qt::AlignVCenter);logo->setPixmap(Ui::brandIcon().pixmap(72,72));c->addWidget(logo);auto *name=label("LetsPlayMC","heading");c->addWidget(name);auto *aboutVersion=label(QString("Minecraft 开服助手 · v%1").arg(QStringLiteral(LETSPLAYMC_VERSION)),nullptr,true);aboutVersion->setObjectName("aboutVersion");c->addWidget(aboutVersion);c->addWidget(label("创作者  shenshui6","section"));c->addWidget(label("C++20 / Qt 6 原生桌面应用\nWindows · macOS · Debian Linux · Arch Linux",nullptr,true));c->addWidget(label("界面参考 PCL 的导航与卡片设计，所有图标与场景均为独立绘制。\n本项目不隶属于 Mojang、Microsoft 或 PCL，服务端核心与模组归各自作者所有。",nullptr,true));auto *repo=button("访问 GitHub 仓库",Ui::Symbol::Arrow,true);repo->setObjectName("visitGithubRepository");c->addWidget(repo);connect(repo,&QPushButton::clicked,this,[this]{if(!QDesktopServices::openUrl(QUrl("https://github.com/shenui6/LetsPlayMC")))message("无法打开 GitHub 仓库，请检查系统浏览器设置。",true);});layout->addWidget(card);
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
    int ix=m_consoleTarget->findData(consoleId);if(ix>=0)m_consoleTarget->setCurrentIndex(ix);ix=m_modTarget->findData(modId);if(ix>=0)m_modTarget->setCurrentIndex(ix);rebuildServers();
}
ServerProfile MainWindow::profile(const QString &id)const{for(const auto &p:m_manager.profiles())if(p.id==id)return p;return {};}
QString MainWindow::selectedConsoleId()const{return m_consoleTarget->currentData().toString();}
void MainWindow::showPage(int page){
    if(page>=100){const int section=page;switch(section){case 100:page=7;m_detailSection="properties";break;case 101:case 102:{const bool plugin=section==102;const auto p=profile(m_selectedServerId);const bool supported=plugin?(p.pluginApi.contains("bukkit",Qt::CaseInsensitive)||p.pluginApi.contains("spigot",Qt::CaseInsensitive)||p.pluginApi.contains("paper",Qt::CaseInsensitive)):(p.core=="fabric"||p.core=="forge"||p.core=="neoforge"||p.modLoader.contains("fabric",Qt::CaseInsensitive)||p.modLoader.contains("forge",Qt::CaseInsensitive));const QString name=plugin?"plugins":"mods";if(!supported&&!m_forcedDetailSections.contains(m_selectedServerId+":"+name)){const QString warning=plugin?"当前核心未检测到 Bukkit / Spigot / Paper 插件 API。":"当前核心未检测到 Fabric / Forge / NeoForge 模组加载器。";if(!confirmCompatibility(p.name,warning,plugin)){rebuildNavigation();return;}m_forcedDetailSections.insert(m_selectedServerId+":"+name);}m_detailSection=name;page=2;if(m_modTarget){const int ix=m_modTarget->findData(m_selectedServerId);if(ix>=0)m_modTarget->setCurrentIndex(ix);}if(m_modFilter)m_modFilter->setCurrentIndex(plugin?5:0);renderMods();break;}case 103:editServer(m_selectedServerId);return;case 104:page=3;if(m_consoleTarget){const int ix=m_consoleTarget->findData(m_selectedServerId);if(ix>=0)m_consoleTarget->setCurrentIndex(ix);}break;default:return;}}
    if(page<0||page>=m_pages->count())return;m_pages->setCurrentIndex(page);static const QStringList names={"工作台 / 首页","服务端 / 创建","工具 / 模组筛选","服务端 / 控制台","偏好 / 设置","信息 / 关于","服务器列表","服务器 / 属性","服务端 / 隧道"};m_pageCaption->setText(names.value(page,"LetsPlayMC"));rebuildNavigation();if(page==3)refreshFrpcControls();
    if(page==7){const auto p=profile(m_selectedServerId);if(p.id.isEmpty())return;m_detailName->setText(p.name);m_detailCore->setText(coreName(p.core)+" · Minecraft "+p.gameVersion);m_detailStatus->setText(m_manager.isRunning(p.id)?"● 运行中":p.installed?"● 已停止":"● 安装未完成");const auto set=[&](const QString &key,const QString &value){if(auto *v=findChild<QLabel *>("property_"+key))v->setText(value);};set("服务器地址",QString("localhost:%1").arg(p.port));set("创建时间",QDateTime::fromString(p.createdAt,Qt::ISODate).toLocalTime().toString("yyyy-MM-dd HH:mm"));set("游戏版本",p.gameVersion);set("Java",p.javaPath);set("内存",QString("%1 MB").arg(p.memoryMb));set("端口",QString::number(p.port));set("最大人数",QString::number(p.maxPlayers));set("正版验证",p.onlineMode?"开启":"关闭");set("世界目录",p.directory);if(auto *status=findChild<QLabel *>("property_当前人数"))status->setText(QString("%1 / %2").arg(m_playerCounts.value(p.id,-1)<0?QString("—"):QString::number(m_playerCounts.value(p.id))).arg(p.maxPlayers));}
    if(page==8){const auto p=profile(m_selectedServerId);if(p.id.isEmpty())return;QSettings st;const QString key="tunnels/"+p.id+"/";const QString provider=st.value(key+"provider","ChmlFrp").toString();m_loadingTunnel=true;m_tunnelProvider->setCurrentText(provider);m_loadingTunnel=false;m_tunnelHost->setText(st.value(key+"host").toString());m_tunnelRemotePort->setValue(st.value(key+"remotePort",25565).toInt());m_tunnelLocalPort->setValue(st.value(key+"localPort",p.port).toInt());if(m_frpcConfig)m_frpcConfig->setText(st.value(key+"frpcConfig").toString());refreshFrpcControls();if(m_tunnelLocalPort->value()!=p.port){m_tunnelStatus->setText(QString("端口不匹配：服务器 %1，隧道本地端口 %2。").arg(p.port).arg(m_tunnelLocalPort->value()));if(!m_tunnelHost->text().trimmed().isEmpty()&&st.value(key+"enabled",true).toBool()){QMessageBox box(QMessageBox::Warning,"隧道与本地端口不匹配",QString("服务器端口为 %1，隧道指向本地端口 %2。是否继续使用此隧道？").arg(p.port).arg(m_tunnelLocalPort->value()),QMessageBox::NoButton,this);auto *force=box.addButton("强制使用",QMessageBox::RejectRole);auto *decline=box.addButton("不使用此隧道",QMessageBox::AcceptRole);decline->setProperty("primary",true);decline->style()->unpolish(decline);decline->style()->polish(decline);box.setDefaultButton(decline);box.exec();if(box.clickedButton()==decline){st.setValue(key+"enabled",false);m_tunnelStatus->setText("已选择不使用此隧道。");}else if(box.clickedButton()==force){st.setValue(key+"enabled",true);m_tunnelStatus->setText("已强制使用此隧道；请确认本地与远端配置一致。");}}}}
    if(page==6){filterServerList();m_pendingListQueries.clear();for(const auto &p:m_manager.profiles())if(p.installed)m_pendingListQueries<<p.id;probeNextServer();}
}
void MainWindow::rebuildNavigation(){
    if(!m_navLayout||!m_nav)return;
    while(auto *item=m_navLayout->takeAt(0)){if(auto *widget=item->widget()){if(auto *navButton=qobject_cast<QAbstractButton *>(widget))m_nav->removeButton(navButton);widget->deleteLater();}delete item;}
    const int current=m_pages?m_pages->currentIndex():0;
    const bool detail=!m_selectedServerId.isEmpty()&&(current==7||current==8||current==2||current==3||(current==1&&m_editId==m_selectedServerId));
    auto add=[&](const QString &text,Ui::Symbol icon,int id,bool checked=false,bool muted=false){auto *b=button("  "+text,icon,false);b->setObjectName("nav");b->setCheckable(true);b->setIconSize(QSize(19,19));if(muted)b->setStyleSheet("QPushButton{color:#93a0b2;background:transparent;} QPushButton:hover{background:rgba(126,145,170,0.12);}");m_nav->addButton(b,id);m_navLayout->addWidget(b);if(checked)b->setChecked(true);};
    if(detail){const auto p=profile(m_selectedServerId);auto *name=label(p.name,"eyebrow");name->setWordWrap(true);m_navLayout->addWidget(name);m_navLayout->addSpacing(14);
        const bool supportsMods=p.core=="fabric"||p.core=="forge"||p.core=="neoforge"||p.modLoader.contains("fabric",Qt::CaseInsensitive)||p.modLoader.contains("forge",Qt::CaseInsensitive);const bool supportsPlugins=p.pluginApi.contains("bukkit",Qt::CaseInsensitive)||p.pluginApi.contains("spigot",Qt::CaseInsensitive)||p.pluginApi.contains("paper",Qt::CaseInsensitive);
        add("属性",Ui::Symbol::Info,100,current==7);add("MOD",Ui::Symbol::Mods,101,current==2&&m_detailSection=="mods",!supportsMods);add("插件",Ui::Symbol::Mods,102,current==2&&m_detailSection=="plugins",!supportsPlugins);add("隧道",Ui::Symbol::Arrow,105,current==8);add("设置",Ui::Symbol::Settings,103,current==1&&m_editId==m_selectedServerId);add("控制台",Ui::Symbol::Console,104,current==3);m_navLayout->addStretch();auto *back=button("  ‹  返回服务器列表",Ui::Symbol::Back);back->setObjectName("backToServers");connect(back,&QPushButton::clicked,this,[this]{showPage(6);});m_navLayout->addWidget(back);return;
    }
    add("首页",Ui::Symbol::Home,0,current==0);add("服务器列表",Ui::Symbol::Mods,6,current==6||current==1||current==7||current==8);add("设置",Ui::Symbol::Settings,4,current==4);add("关于",Ui::Symbol::Info,5,current==5);m_navLayout->addStretch();
}

void MainWindow::filterServerList(){
    if(!m_serverTable)return;const auto query=m_serverSearch?m_serverSearch->text().trimmed():QString();
    for(int row=0;row<m_serverTable->rowCount();++row){auto *name=m_serverTable->item(row,0);auto *core=m_serverTable->item(row,1);const QString id=name?name->data(Qt::UserRole).toString():QString();const auto p=profile(id);bool coreMatch=m_serverCoreFilter=="all"||(m_serverCoreFilter=="fabric"&&p.core=="fabric")||(m_serverCoreFilter=="forge"&&p.core=="forge")||(m_serverCoreFilter=="neoforge"&&p.core=="neoforge")||(m_serverCoreFilter=="other"&&p.core!="fabric"&&p.core!="forge"&&p.core!="neoforge");const bool textMatch=query.isEmpty()||(name&&name->text().contains(query,Qt::CaseInsensitive))||(core&&core->text().contains(query,Qt::CaseInsensitive));m_serverTable->setRowHidden(row,!(coreMatch&&textMatch));}
}

void MainWindow::openServerDetail(const QString &id){if(profile(id).id.isEmpty())return;m_selectedServerId=id;m_detailSection="properties";showPage(7);}
void MainWindow::probeNextServer(){if(m_pages->currentIndex()!=6||!m_serverQuery||m_serverQuery->busy()||m_pendingListQueries.isEmpty())return;m_listProbeId=m_pendingListQueries.takeFirst();const auto p=profile(m_listProbeId);if(p.id.isEmpty()){m_listProbeId.clear();probeNextServer();return;}m_serverQuery->query("127.0.0.1",quint16(p.port));}

void MainWindow::setDarkTheme(bool dark){setThemeMode(dark?"dark":"light");}
void MainWindow::setThemeMode(const QString &mode,bool persist){
    m_themeModeValue=(mode=="dark"||mode=="light")?mode:"system";
    const bool dark=m_themeModeValue=="dark"||(m_themeModeValue=="system"&&QApplication::palette().color(QPalette::Window).lightness()<128);
    if(m_accentColor){const int index=m_accentColor->findData(m_accentValue);if(index>=0&&m_accentColor->currentIndex()!=index){QSignalBlocker blocker(m_accentColor);m_accentColor->setCurrentIndex(index);}}
    const bool animate=isVisible()&&m_surface&&m_surface->isVisible()&&m_dark!=dark;
    // Stop and remove the previous snapshot before capturing. Otherwise a quick
    // second switch can capture the first transition overlay and leave stale layers.
    if(animate){
        if(m_themeAnimation){m_themeAnimation->stop();delete m_themeAnimation;m_themeAnimation=nullptr;}
        if(m_themeTransition){delete m_themeTransition;m_themeTransition=nullptr;}
    }
    QPixmap previous;if(animate)previous=m_surface->grab();
    applyTheme(dark);
    for(const auto &entry:{qMakePair(m_systemThemeButton,m_themeModeValue=="system"),qMakePair(m_lightButton,m_themeModeValue=="light"),qMakePair(m_darkButton,m_themeModeValue=="dark")})if(entry.first){entry.first->setProperty("primary",entry.second);entry.first->style()->unpolish(entry.first);entry.first->style()->polish(entry.first);}
    if(persist){QSettings settings;settings.setValue("ui/themeMode",m_themeModeValue);settings.setValue("ui/dark",dark);settings.setValue("ui/accent",m_accentValue);}
    if(animate&&!previous.isNull()){
        auto *overlay=new QLabel(m_surface);overlay->setObjectName("themeTransitionOverlay");overlay->setPixmap(previous);overlay->setScaledContents(true);overlay->setGeometry(m_surface->rect());overlay->setAttribute(Qt::WA_TransparentForMouseEvents);overlay->setStyleSheet("background:transparent;border:none;");auto *opacity=new QGraphicsOpacityEffect(overlay);opacity->setOpacity(1.0);overlay->setGraphicsEffect(opacity);overlay->show();overlay->raise();
        auto *group=new QParallelAnimationGroup(this);auto *move=new QPropertyAnimation(overlay,"pos",group);move->setDuration(280);move->setEasingCurve(QEasingCurve::OutQuart);move->setStartValue(QPoint(0,0));move->setEndValue(QPoint(0,20));auto *fade=new QPropertyAnimation(opacity,"opacity",group);fade->setDuration(280);fade->setEasingCurve(QEasingCurve::OutCubic);fade->setStartValue(1.0);fade->setEndValue(0.0);m_themeTransition=overlay;m_themeAnimation=group;connect(group,&QParallelAnimationGroup::finished,this,[this,overlay,group]{if(m_themeTransition==overlay)m_themeTransition=nullptr;if(m_themeAnimation==group)m_themeAnimation=nullptr;overlay->deleteLater();group->deleteLater();});group->start();
    }
}
void MainWindow::applyTheme(bool dark){m_dark=dark;if(m_surface){m_surface->dark=dark;m_surface->update();}setStyleSheet(Ui::styleSheet(dark,m_accentValue));const QString logStyle=QString("QPlainTextEdit {background:#142030;color:#c4d1e4;border:1px solid #2e3f57;border-radius:9px;padding:14px;font-size:12px;selection-background-color:%1;selection-color:#202124;}").arg(m_accentValue);if(m_console)m_console->setStyleSheet(logStyle);if(m_frpcConsole)m_frpcConsole->setStyleSheet(logStyle);if(auto *eula=findChild<QLabel *>("eulaLink")){const QString linkColor=dark?m_accentValue:QString("#333639");eula->setText(QString("<a href=\"https://aka.ms/MinecraftEULA\" style=\"color:%1\">阅读 Minecraft EULA ↗</a>").arg(linkColor));}if(m_hero)m_hero->setDark(dark);}
void MainWindow::chooseJava(QLineEdit *target){const auto path=QFileDialog::getOpenFileName(this,"选择 java 可执行文件",QFileInfo(target->text()).absolutePath(),
#ifdef Q_OS_WIN
    "Java (java.exe);;所有文件 (*)"
#else
    "所有文件 (*)"
#endif
);if(!path.isEmpty())target->setText(path);}
void MainWindow::openDirectory(const QString &path){if(!QFileInfo::exists(path)){message("目录尚不存在。",true);return;}QDesktopServices::openUrl(QUrl::fromLocalFile(path));}
void MainWindow::message(const QString &text,bool error){m_globalStatus->setText(text.section('\n',0,0));m_globalStatus->setToolTip(text);if(error)QMessageBox::warning(this,"LetsPlayMC",text);}
bool MainWindow::eventFilter(QObject *obj,QEvent *event){
    if(obj==m_command&&event->type()==QEvent::KeyPress){
        const auto *key=static_cast<QKeyEvent *>(event);
        if(key->key()==Qt::Key_Tab&&key->modifiers()==Qt::NoModifier&&completeCommand())return true;
    }
    if(obj==m_consoleLogArea&&event->type()==QEvent::Resize&&m_frpcLogExpanded&&m_frpcLogAnimation->state()!=QAbstractAnimation::Running)
        m_frpcLogPanel->setFixedWidth(qRound(static_cast<QResizeEvent *>(event)->size().width()*0.42));
    if(event->type()==QEvent::Wheel&&(qobject_cast<QComboBox *>(obj)||qobject_cast<QSpinBox *>(obj)))return true;
    if(obj==m_titlebar){if(event->type()==QEvent::MouseButtonDblClick){isMaximized()?showNormal():showMaximized();return true;}if(event->type()==QEvent::MouseButtonPress){auto *mouse=static_cast<QMouseEvent*>(event);if(mouse->button()==Qt::LeftButton&&windowHandle()){windowHandle()->startSystemMove();return true;}}}
    return QMainWindow::eventFilter(obj,event);
}
void MainWindow::mousePressEvent(QMouseEvent *event){if(event->button()==Qt::LeftButton&&!isMaximized()&&windowHandle()){const auto pos=event->position();Qt::Edges edges;if(pos.x()<16)edges|=Qt::LeftEdge;if(pos.x()>width()-16)edges|=Qt::RightEdge;if(pos.y()<16)edges|=Qt::TopEdge;if(pos.y()>height()-16)edges|=Qt::BottomEdge;if(edges){windowHandle()->startSystemResize(edges);return;}}QMainWindow::mousePressEvent(event);}
void MainWindow::closeEvent(QCloseEvent *event){if(m_manager.busy()||m_importing){message("操作仍在进行，请等待安装或备份完成后退出。",true);event->ignore();return;}for(const auto &p:m_manager.profiles())if(m_manager.isRunning(p.id)){QMessageBox::information(this,"服务端仍在运行","请先在控制台安全停止所有服务端，再关闭助手，以便保存世界。\n\n窗口可以最小化后继续运行。");event->ignore();return;}if(m_frpcProcess&&m_frpcProcess->state()!=QProcess::NotRunning){m_frpcProcess->terminate();if(!m_frpcProcess->waitForFinished(2500)){m_frpcProcess->kill();m_frpcProcess->waitForFinished(1000);}}event->accept();}
void MainWindow::dragEnterEvent(QDragEnterEvent *event){if(event->mimeData()->hasUrls())event->acceptProposedAction();}
void MainWindow::dropEvent(QDropEvent *event){QStringList paths;for(const auto &url:event->mimeData()->urls())if(url.isLocalFile()){const QFileInfo f(url.toLocalFile());if(f.isDir()){for(const auto &entry:QDir(f.absoluteFilePath()).entryInfoList({"*.jar"},QDir::Files|QDir::NoSymLinks))paths<<entry.absoluteFilePath();}else paths<<f.absoluteFilePath();}showPage(2);scanMods(paths);event->acceptProposedAction();}

void MainWindow::checkPort(){if(!m_portStatus||m_portStatus->property("checking").toBool())return;const auto port=quint16(m_port->value());m_portStatus->setProperty("checking",true);auto *watcher=new QFutureWatcher<PortStatus>(this);connect(watcher,&QFutureWatcher<PortStatus>::finished,this,[this,watcher,port]{const auto status=watcher->result();watcher->deleteLater();m_portStatus->setProperty("checking",false);if(port!=m_port->value()){checkPort();return;}m_portStatus->setText(status.message);m_portStatus->setStyleSheet(status.state==PortStatus::Available?(m_dark?"color:#6bd69e;":"color:#176b46;"):(m_dark?"color:#ff8d97;":"color:#b42332;"));m_portStatus->setProperty("available",status.state==PortStatus::Available);});watcher->setFuture(QtConcurrent::run([port]{return PortInspector::check(port);}));}
void MainWindow::chooseIcon(){const auto file=QFileDialog::getOpenFileName(this,"选择服务器 Logo",{},"图片 (*.png *.jpg *.jpeg *.bmp *.webp)");if(file.isEmpty())return;QString error;const auto icon=ServerManager::normalizedIcon(file,&error);if(icon.isNull()){message(error,true);return;}m_iconSource=file;m_logoPreview->setPixmap(QPixmap::fromImage(icon));}
void MainWindow::discoverJava(QLineEdit *target){if(m_javaScanning){if(target)message("Java 检测正在进行，请稍候。");return;}m_javaScanning=true;if(m_globalStatus)m_globalStatus->setText("正在检测并验证 Java 运行时…");QStringList roots{QCoreApplication::applicationDirPath(),m_directory->text()};auto *watcher=new QFutureWatcher<QList<JavaRuntime>>(this);connect(watcher,&QFutureWatcher<QList<JavaRuntime>>::finished,this,[this,watcher,target]{m_runtimes=watcher->result();watcher->deleteLater();m_javaScanning=false;const auto recommended=JavaDiscovery::recommend(m_runtimes,m_versions->currentText(),m_core);if(!target){if(!recommended.path.isEmpty()&&(m_java->text()=="java"||m_java->text().isEmpty()))m_java->setText(recommended.path);message(QString("已验证 %1 个 Java 运行时，可点击自动检测查看版本与路径。").arg(m_runtimes.size()));return;}if(m_runtimes.isEmpty()){message("未发现可运行的 Java 8+。可手动选择 Java，或将安装路径加入 JAVA_HOME / PATH。",true);return;}QDialog dialog(this);dialog.setWindowTitle("选择检测到的 Java");dialog.resize(760,380);auto *layout=new QVBoxLayout(&dialog);layout->addWidget(label("已实际运行 Java 并检查版本、架构；优先推荐匹配游戏版本的 64 位 Java。",nullptr,true));auto *list=new QTreeWidget;list->setColumnCount(4);list->setHeaderLabels({"版本 / 架构","发行商","路径","来源"});list->setRootIsDecorated(false);list->header()->setSectionResizeMode(2,QHeaderView::Stretch);for(int i=0;i<m_runtimes.size();++i){const auto &r=m_runtimes[i];auto *item=new QTreeWidgetItem(list,{r.version+" / "+(r.is64Bit?"64 位":"32 位"),r.vendor,r.path,r.source});item->setData(0,Qt::UserRole,i);item->setToolTip(2,r.path);if(r.path==recommended.path)list->setCurrentItem(item);}if(!list->currentItem())list->setCurrentItem(list->topLevelItem(0));layout->addWidget(list);auto *row=new QHBoxLayout;row->addStretch();auto *choose=button("使用此 Java",Ui::Symbol::Check,true);row->addWidget(choose);layout->addLayout(row);connect(choose,&QPushButton::clicked,&dialog,&QDialog::accept);connect(list,&QTreeWidget::itemDoubleClicked,&dialog,&QDialog::accept);if(dialog.exec()==QDialog::Accepted&&list->currentItem())target->setText(m_runtimes[list->currentItem()->data(0,Qt::UserRole).toInt()].path);});watcher->setFuture(QtConcurrent::run([roots]{return JavaDiscovery::discover(roots);}));}
void MainWindow::autoConfigure(){const auto hardware=AutoConfig::hardware();const QString directory=m_editId.isEmpty()?QString():profile(m_editId).directory;const int mods=directory.isEmpty()?int(m_mods.size()):int(QDir(directory+"/mods").entryList({"*.jar"},QDir::Files).size());QString core=m_core;if(core=="custom"&&!m_editId.isEmpty()){const auto p=profile(m_editId);core=p.modLoader.isEmpty()?p.pluginApi:p.modLoader;}if(core=="custom"&&!m_customJar->text().isEmpty()){const auto caps=JarInspection::core(m_customJar->text());core=caps.modLoader.isEmpty()?caps.pluginApi:caps.modLoader;}const auto suggestion=AutoConfig::recommend(hardware,core,m_versions->currentText(),mods);m_autoAdvice->setText(suggestion.explanation);QMessageBox box(QMessageBox::Information,"自动配置建议",suggestion.explanation,QMessageBox::NoButton,this);auto *apply=box.addButton("应用推荐配置",QMessageBox::AcceptRole);box.addButton("保留当前配置",QMessageBox::RejectRole);box.exec();if(box.clickedButton()!=apply)return;m_memory->setValue(suggestion.memoryMb);m_players->setValue(suggestion.maxPlayers);m_viewDistance->setValue(suggestion.viewDistance);m_simulationDistance->setValue(suggestion.simulationDistance);const auto java=JavaDiscovery::recommend(m_runtimes,m_versions->currentText(),core);if(!java.path.isEmpty())m_java->setText(java.path);else m_autoAdvice->setText(suggestion.explanation+"\n未发现匹配的 Java，请点击自动检测或手动选择。");checkPort();}
void MainWindow::editServer(const QString &id){if(m_importing){message("请等待模组 / 插件导入完成。",true);return;}const auto p=profile(id);if(p.id.isEmpty()||m_manager.isRunning(id))return;m_editId=id;m_core=p.core;m_name->setText(p.name);if(m_versions->findText(p.gameVersion)<0)m_versions->addItem(p.gameVersion);m_versions->setCurrentText(p.gameVersion);m_directory->setText(p.directory);m_java->setText(p.javaPath);m_memory->setValue(p.memoryMb);m_port->setValue(p.port);m_players->setValue(p.maxPlayers);m_motd->setText(p.motd);m_onlineMode->setChecked(p.onlineMode);m_viewDistance->setValue(p.viewDistance);m_simulationDistance->setValue(p.simulationDistance);m_iconSource=p.iconPath.isEmpty()?QDir(p.directory).filePath("server-icon.png"):p.iconPath;if(!QFileInfo::exists(m_iconSource))m_iconSource.clear();if(!m_iconSource.isEmpty())m_logoPreview->setPixmap(QPixmap::fromImage(ServerManager::normalizedIcon(m_iconSource)));else m_logoPreview->clear();for(auto *b:m_cores->buttons()){b->setChecked(b->property("coreId")==p.core);b->setEnabled(false);}m_versions->setEnabled(false);m_directory->setReadOnly(true);m_refresh->setEnabled(false);m_eula->hide();m_install->hide();m_saveEdit->show();m_cancelEdit->show();m_editBanner->setText("正在编辑："+p.name+" · 修改保存后下次启动生效");m_editBanner->show();updateCore();showPage(1);checkPort();}
void MainWindow::resetEditor(){m_editId.clear();m_core="fabric";for(auto *b:m_cores->buttons()){b->setEnabled(true);b->setChecked(b->property("coreId")=="fabric");}m_versions->setEnabled(true);m_directory->setReadOnly(false);m_directory->setText(QDir(m_manager.dataDirectory()).filePath("servers"));m_refresh->setEnabled(true);m_name->setText(QString("服务器%1").arg(m_manager.profiles().size()+1));m_editBanner->hide();m_eula->show();m_eula->setChecked(false);m_install->show();m_saveEdit->hide();m_cancelEdit->hide();m_customJar->clear();m_iconSource.clear();m_logoPreview->clear();updateCore();refreshVersions();}
void MainWindow::pollServer(){if(!m_serverQuery||m_serverQuery->busy()||!m_consoleTarget||m_pages->currentIndex()!=3)return;const auto p=profile(selectedConsoleId());if(p.id.isEmpty()){m_liveState->setText("请选择服务器");return;}m_queryId=p.id;m_liveState->setText("正在查询实际服务端…");m_serverQuery->query("127.0.0.1",quint16(p.port));if(m_manager.isRunning(p.id)&&!m_onlinePlayers->property("queryComplete").toBool())m_manager.sendCommand(p.id,"list");}
void MainWindow::displayStatus(const ServerStatus &status){const auto p=profile(selectedConsoleId());m_playerCounts[p.id]=status.online?status.onlinePlayers:-1;if(m_serverTable)updateProfiles();if(!status.online){m_liveState->setText(m_manager.isRunning(p.id)?"进程运行中 · 状态暂不可用":"离线 / 未响应");m_liveMotd->setText(status.error);m_liveIcon->clear();if(!m_manager.isRunning(p.id)||!m_onlinePlayers->property("authoritative").toBool())m_onlinePlayers->clear();m_onlinePlayers->setProperty("queryComplete",false);if(!m_onlinePlayers->property("authoritative").toBool())m_playerSource->setText("未获得实际在线名单");return;}m_liveState->setText(QString("在线 · %1 / %2 位玩家 · %3").arg(status.onlinePlayers).arg(status.maxPlayers).arg(status.version));m_liveMotd->setText(status.motd);QImage icon;if(status.iconPng.size()<512*1024)icon.loadFromData(status.iconPng,"PNG");if(!icon.isNull()&&icon.size()==QSize(64,64))m_liveIcon->setPixmap(QPixmap::fromImage(icon));else m_liveIcon->clear();m_onlinePlayers->setProperty("queryComplete",status.completePlayers);if(status.completePlayers){m_onlinePlayers->clear();m_onlinePlayers->addItems(status.players);m_onlinePlayers->setProperty("authoritative",true);m_playerSource->setText(QString("%1 · %2 人").arg(status.playerSource).arg(status.players.size()));}else if(!m_onlinePlayers->property("authoritative").toBool()){m_onlinePlayers->clear();m_onlinePlayers->addItems(status.players);m_playerSource->setText("SLP 返回的玩家样本，可能不完整；等待 Query / list 响应");}}
