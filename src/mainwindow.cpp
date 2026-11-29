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
    auto *b=new QPushButton(text);b->setIcon(Ui::icon(symbol,primary?QColor("white"):QColor("#7a91b1"),17));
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
QString versionCacheKey(const QString &core,bool snapshots){return "versions/"+(core=="custom"?QString("vanilla"):core)+(snapshots?"/all":"/releases");}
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
    m_nav=new QButtonGroup(this);m_nav->setExclusive(true);
    QStringList titles={"首页","创建服务端","模组与插件","控制台","设置","关于"};
    QList<Ui::Symbol> icons={Ui::Symbol::Home,Ui::Symbol::Plus,Ui::Symbol::Mods,Ui::Symbol::Console,Ui::Symbol::Settings,Ui::Symbol::Info};
    for(int i=0;i<titles.size();++i){if(i==4){side->addStretch();side->addWidget(label("偏好与信息","eyebrow"));side->addSpacing(5);}auto *b=button("  "+titles[i],icons[i]);b->setObjectName("nav");b->setCheckable(true);b->setIconSize(QSize(19,19));m_nav->addButton(b,i);side->addWidget(b);}
    side->addSpacing(21);auto *versionLabel=label(QString("v%1  ·  by shenshui6").arg(QStringLiteral(LETSPLAYMC_VERSION)),nullptr,true);versionLabel->setObjectName("appVersion");side->addWidget(versionLabel);
    shell->addWidget(m_sidebar);
    auto *content=new QWidget;auto *right=new QVBoxLayout(content);right->setContentsMargins(0,0,0,0);right->setSpacing(0);
    m_titlebar=new QWidget;m_titlebar->setObjectName("titlebar");m_titlebar->setFixedHeight(55);m_titlebar->installEventFilter(this);
    auto *top=new QHBoxLayout(m_titlebar);top->setContentsMargins(30,8,15,6);
    m_pageCaption=label("工作台",nullptr,true);m_pageCaption->setAttribute(Qt::WA_TransparentForMouseEvents);top->addWidget(m_pageCaption);top->addStretch();
    for(int i=0;i<3;++i){auto *b=button("",i==0?Ui::Symbol::Minimize:i==1?Ui::Symbol::Maximize:Ui::Symbol::Close);b->setFixedSize(32,30);b->setObjectName(i==2?"closeButton":"windowButton");b->setToolTip(i==0?"最小化":i==1?"最大化 / 还原":"关闭");top->addWidget(b);if(i==0)connect(b,&QPushButton::clicked,this,&QWidget::showMinimized);else if(i==1)connect(b,&QPushButton::clicked,this,[this]{isMaximized()?showNormal():showMaximized();});else connect(b,&QPushButton::clicked,this,&QWidget::close);}
    right->addWidget(m_titlebar);m_pages=new QStackedWidget;right->addWidget(m_pages,1);
    m_pages->addWidget(homePage());m_pages->addWidget(createPage());m_pages->addWidget(modsPage());m_pages->addWidget(consolePage());m_pages->addWidget(settingsPage());m_pages->addWidget(aboutPage());
    auto *statusRow=new QHBoxLayout;statusRow->setContentsMargins(30,5,24,13);m_globalStatus=label("●  准备就绪 · 文件与配置保存在本机",nullptr,true);m_globalStatus->setWordWrap(false);m_globalStatus->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);statusRow->addWidget(m_globalStatus,1);auto *statusEnd=label("Minecraft Server Assistant",nullptr,true);statusEnd->setWordWrap(false);statusEnd->setStyleSheet("font-size:11px;");statusRow->addWidget(statusEnd);right->addLayout(statusRow);
    shell->addWidget(content,1);
    connect(m_nav,&QButtonGroup::idClicked,this,&MainWindow::showPage);
    connect(&m_manager,&ServerManager::versionsReady,this,[this](const QString &core,const QStringList &versions){
        if(core!=(m_core=="custom"?QString("vanilla"):m_core)||!m_editId.isEmpty())return;
        m_refresh->setEnabled(true);
        if(versions.isEmpty()){m_versionHint->setText(m_versions->count()?"上游暂未返回版本，正在显示上次缓存的列表。":"上游暂未提供匹配版本，请切换核心或重试。");return;}
        QSettings().setValue(versionCacheKey(core,m_snapshots->isChecked()),versions);
        const QString prev=m_versions->currentText();m_versions->clear();m_versions->addItems(versions);
        const int ix=m_versions->findText(prev);if(ix>=0)m_versions->setCurrentIndex(ix);
        m_versionHint->setText(QString("已从上游获取 %1 个版本 · 点击下拉选择").arg(versions.size()));
    });
    connect(&m_manager,&ServerManager::installationProgress,this,[this](int value,const QString &text){m_progress->setRange(0,value<0?0:100);if(value>=0)m_progress->setValue(value);m_progressLabel->setText(text);m_globalStatus->setText(text);});
    connect(&m_manager,&ServerManager::busyChanged,this,[this](bool busy){m_install->setEnabled(!busy);m_install->setText(busy?"正在处理…":"同意协议并创建服务端");m_progress->setVisible(busy);});
    connect(&m_manager,&ServerManager::installFinished,this,[this](const QString &id,bool ok,const QString &text){m_progressLabel->setText(text);if(ok){updateProfiles();m_consoleTarget->setCurrentIndex(m_consoleTarget->findData(id));showPage(0);message(text);}else message(text,true);if(ok)resetEditor();});
    connect(&m_manager,&ServerManager::errorOccurred,this,[this](const QString &text){m_refresh->setEnabled(true);message(text,true);});
    connect(&m_manager,&ServerManager::profilesChanged,this,&MainWindow::updateProfiles);
    connect(&m_manager,&ServerManager::runningChanged,this,[this](const QString &,bool){rebuildServers();});
    connect(&m_manager,&ServerManager::logLine,this,[this](const QString &id,const QString &line){auto &logs=m_logs[id];logs.append(line);while(logs.size()>3000)logs.removeFirst();if(selectedConsoleId()==id)m_console->appendPlainText(line);if(line.startsWith("[LetsPlayMC] 备份完成：")){m_globalStatus->setText(line);m_globalStatus->setToolTip(line);}});
    QSettings settings;setDarkTheme(settings.value("ui/dark",false).toBool());updateProfiles();showPage(0);
    m_portTimer=new QTimer(this);m_portTimer->setInterval(3000);connect(m_portTimer,&QTimer::timeout,this,&MainWindow::checkPort);m_portTimer->start();
    m_pollTimer=new QTimer(this);m_pollTimer->setInterval(5000);connect(m_pollTimer,&QTimer::timeout,this,&MainWindow::pollServer);m_pollTimer->start();
    m_serverQuery=new ServerQuery(this);connect(m_serverQuery,&ServerQuery::finished,this,[this](const ServerStatus &status){if(m_queryId==selectedConsoleId())displayStatus(status);});
    connect(&m_manager,&ServerManager::playersListed,this,[this](const QString &id,const QStringList &players){if(id!=selectedConsoleId())return;m_onlinePlayers->clear();m_onlinePlayers->addItems(players);m_onlinePlayers->setProperty("authoritative",true);m_playerSource->setText(QString("服务端 list 指令 · %1 人在线").arg(players.size()));});
    QTimer::singleShot(100,this,&MainWindow::checkPort);
    refreshVersions();
    if(!m_offline)QTimer::singleShot(400,this,[this]{discoverJava(nullptr);});
}

QWidget *MainWindow::homePage() {
    auto *page=new QWidget;auto *layout=pageLayout(page);
    auto *headingRow=new QHBoxLayout;auto *titles=new QVBoxLayout;titles->setSpacing(5);titles->addWidget(label("欢迎回来，服主","heading"));titles->addWidget(label("从一个方块开始，创造属于你们的世界。",nullptr,true));headingRow->addLayout(titles,1);m_instanceCount=label("0 个服务端","badge");m_instanceCount->setMaximumHeight(30);headingRow->addWidget(m_instanceCount);layout->addLayout(headingRow);
    m_hero=new Ui::Hero;auto *heroLayout=new QVBoxLayout(m_hero);heroLayout->setContentsMargins(26,23,26,23);heroLayout->setSpacing(8);
    heroLayout->addWidget(label("A WORLD OF POSSIBILITIES","eyebrow"));auto *heroTitle=label("下一段冒险，由你开启。");heroTitle->setStyleSheet("font-size:26px;font-weight:600;");heroLayout->addWidget(heroTitle);
    heroLayout->addWidget(label("选版本、挑核心、筛模组。\n把复杂的准备，交给 LetsPlayMC。",nullptr,true));heroLayout->addStretch();
    auto *heroButtons=new QHBoxLayout;auto *create=button("创建我的服务端",Ui::Symbol::Plus,true);heroButtons->addWidget(create);auto *guide=button("了解服务端核心",Ui::Symbol::Arrow);heroButtons->addWidget(guide);heroButtons->addStretch();heroLayout->addLayout(heroButtons);connect(create,&QPushButton::clicked,this,[this]{showPage(1);});connect(guide,&QPushButton::clicked,this,[this]{showPage(1);});layout->addWidget(m_hero);
    auto *section=new QHBoxLayout;section->addWidget(label("我的服务端","section"));section->addStretch();auto *newButton=button("新建",Ui::Symbol::Plus);connect(newButton,&QPushButton::clicked,this,[this]{showPage(1);});section->addWidget(newButton);layout->addLayout(section);
    m_serverContainer=new QWidget;m_serverLayout=new QVBoxLayout(m_serverContainer);m_serverLayout->setContentsMargins(0,0,0,0);m_serverLayout->setSpacing(12);layout->addWidget(m_serverContainer);
    auto *quick=new QHBoxLayout;quick->setSpacing(14);
    const QList<QPair<QString,QString>> tips={{"本地智能筛选","读取 Mod 元数据，隔离客户端模组"},{"选择合适的核心","模组服与插件服，各有合适的选择"},{"安心管理世界","实时日志、控制台指令与停服备份"}};
    for(int i=0;i<tips.size();++i){auto *c=Ui::card();auto *l=cardLayout(c);auto *n=label(QString("0%1").arg(i+1),"eyebrow");l->addWidget(n);l->addWidget(label(tips[i].first,"section"));l->addWidget(label(tips[i].second,nullptr,true));quick->addWidget(c,1);}layout->addLayout(quick);layout->addStretch();return scrollPage(page);
}

QWidget *MainWindow::createPage() {
    auto *page=new QWidget;auto *layout=pageLayout(page);heading(layout,"创建 / 编辑服务器","选择官方核心或上传自己的核心，自动检查环境与兼容性。");
    m_editBanner=label("","notice");m_editBanner->hide();layout->addWidget(m_editBanner);
    auto *coreCard=Ui::card();auto *coreLayout=cardLayout(coreCard);coreLayout->addWidget(label("服务端核心","section"));
    auto *grid=new QGridLayout;grid->setSpacing(10);m_cores=new QButtonGroup(this);m_cores->setExclusive(true);
    auto cores=coreCatalog();cores<<CoreInfo{"custom","自定义核心","本地 JAR","上传玩家自己的核心。读取启动入口及 Paper / Spigot / Bukkit、Mod 加载器特征。","自定义",""};
    int i=0;for(const auto &core:cores){auto *b=new QPushButton;b->setObjectName("core");b->setCheckable(true);b->setCursor(Qt::PointingHandCursor);b->setMinimumHeight(122);b->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);b->setProperty("coreId",core.id);auto *bl=new QVBoxLayout(b);bl->setContentsMargins(16,13,16,13);bl->setSpacing(8);auto *bt=label(core.name+" · "+core.tag,"section");bt->setAttribute(Qt::WA_TransparentForMouseEvents);bl->addWidget(bt);auto *bd=label(core.description,nullptr,true);bd->setAlignment(Qt::AlignTop);bd->setAttribute(Qt::WA_TransparentForMouseEvents);bd->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);bl->addWidget(bd,1);m_cores->addButton(b,i);grid->addWidget(b,i/2,i%2);if(core.id==m_core)b->setChecked(true);++i;}
    coreLayout->addLayout(grid);
    auto *uploadRow=new QHBoxLayout;m_customJar=new QLineEdit;m_customJar->setObjectName("customCorePath");m_customJar->setReadOnly(true);m_customJar->setPlaceholderText("本地核心 JAR 路径（不执行文件来识别）");auto *upload=button("上传自己的核心",Ui::Symbol::Folder);upload->setObjectName("uploadCoreButton");uploadRow->addWidget(m_customJar,1);uploadRow->addWidget(upload);coreLayout->addLayout(uploadRow);
    m_customCoreInfo=label("可导入可直接启动的核心；Forge / NeoForge 安装器请通过官方安装流程安装。",nullptr,true);m_customCoreInfo->setObjectName("coreDetection");coreLayout->addWidget(m_customCoreInfo);
    connect(upload,&QPushButton::clicked,this,[this]{if(!m_editId.isEmpty()){message("如需更换核心，请新增独立服务器，保留原世界与配置。",true);return;}const auto jar=QFileDialog::getOpenFileName(this,"上传自己的服务端核心",{},"Java archive (*.jar)");if(jar.isEmpty())return;m_customJar->setText(jar);m_core="custom";for(auto *b:m_cores->buttons())if(b->property("coreId")=="custom")b->setChecked(true);updateCore();m_customCoreInfo->setText("正在分析核心 JAR…");auto *watcher=new QFutureWatcher<CoreCapabilities>(this);connect(watcher,&QFutureWatcher<CoreCapabilities>::finished,this,[this,watcher]{const auto info=watcher->result();m_customCoreInfo->setText(info.evidence);watcher->deleteLater();});watcher->setFuture(QtConcurrent::run([jar]{return JarInspection::core(jar);}));refreshVersions();});
    m_coreDescription=label("","notice");coreLayout->addWidget(m_coreDescription);layout->addWidget(coreCard);
    connect(m_cores,&QButtonGroup::idClicked,this,[this](int id){m_core=m_cores->button(id)->property("coreId").toString();updateCore();refreshVersions();});
    auto *configCard=Ui::card();auto *config=cardLayout(configCard);config->addWidget(label("游戏版本与服务器配置","section"));auto *form=new QGridLayout;form->setHorizontalSpacing(16);form->setVerticalSpacing(11);
    m_versions=new QComboBox;m_versions->setEditable(false);m_versions->setMaxVisibleItems(12);m_versions->setInsertPolicy(QComboBox::NoInsert);m_versions->setObjectName("versionCombo");m_versions->setPlaceholderText("请选择 Minecraft 版本");m_refresh=button("刷新",Ui::Symbol::Refresh);m_snapshots=new QCheckBox("显示测试版");connect(m_refresh,&QPushButton::clicked,this,&MainWindow::refreshVersions);connect(m_snapshots,&QCheckBox::toggled,this,&MainWindow::refreshVersions);
    auto *versionRow=new QHBoxLayout;versionRow->addWidget(m_versions,1);versionRow->addWidget(m_refresh);versionRow->addWidget(m_snapshots);form->addWidget(label("游戏版本"),0,0);form->addLayout(versionRow,0,1,1,3);m_versionHint=label("从上游查询版本；本地核心请选择其实际支持的版本。",nullptr,true);form->addWidget(m_versionHint,1,1,1,3);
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
    auto *finish=Ui::card();auto *end=cardLayout(finish);m_eula=new QCheckBox("我已阅读并同意 Minecraft EULA，同意运行所选核心或其安装器。");m_eula->setObjectName("acceptEula");end->addWidget(m_eula);auto *eulaLink=label("<a href=\"https://aka.ms/MinecraftEULA\" style=\"color:#3e86e8\">阅读 Minecraft EULA ↗</a>");eulaLink->setOpenExternalLinks(true);end->addWidget(eulaLink);m_progress=new QProgressBar;m_progress->setTextVisible(false);m_progress->hide();end->addWidget(m_progress);m_progressLabel=label("创建独立实例目录，保留上传的源文件。",nullptr,true);end->addWidget(m_progressLabel);
    auto *actions=new QHBoxLayout;actions->addStretch();m_cancelEdit=button("取消编辑",Ui::Symbol::Back);m_cancelEdit->hide();m_saveEdit=button("保存修改",Ui::Symbol::Check,true);m_saveEdit->setObjectName("saveServerButton");m_saveEdit->hide();m_install=button("同意协议并创建服务端",Ui::Symbol::Plus,true);m_install->setObjectName("installButton");actions->addWidget(m_cancelEdit);actions->addWidget(m_saveEdit);actions->addWidget(m_install);end->addLayout(actions);layout->addWidget(finish);connect(m_install,&QPushButton::clicked,this,&MainWindow::installServer);connect(m_cancelEdit,&QPushButton::clicked,this,&MainWindow::resetEditor);connect(m_saveEdit,&QPushButton::clicked,this,[this]{if(m_importing){message("请等待模组 / 插件导入完成。",true);return;}if(m_manager.updateProfile(formProfile())){resetEditor();showPage(0);message("服务器配置已保存，下一次启动生效。");}});updateCore();return scrollPage(page);
}

void MainWindow::updateCore(){
    if(!m_coreDescription)return;
    if(m_core=="custom")m_coreDescription->setText("自定义核心：读取 JAR 的入口与 API 特征；混合核心或二次封装可能无法完全识别，导入扩展时可查看原因并选择强制使用。");
    else if(m_core=="fabric")m_coreDescription->setText("仅运行匹配版本的 Fabric 模组，普通 Fabric 核心不支持 Bukkit 插件。");
    else if(m_core=="forge"||m_core=="neoforge")m_coreDescription->setText("Forge 与 NeoForge 不能默认混用。只凭元数据无法确定大部分模组的运行端，需要人工确认。");
    else if(m_core=="vanilla")m_coreDescription->setText("官方原版核心，不支持 Mod 或 Bukkit 插件。");
    else m_coreDescription->setText("插件服：支持 Paper / Spigot / Bukkit 生态，导入时检查所需 API、声明的版本与前置插件。");
}
void MainWindow::refreshVersions(){
    if(!m_editId.isEmpty())return;
    const QString previous=m_versions->currentText();
    const auto cached=QSettings().value(versionCacheKey(m_core,m_snapshots->isChecked())).toStringList();
    m_versions->clear();m_versions->addItems(cached);
    const int index=m_versions->findText(previous);if(index>=0)m_versions->setCurrentIndex(index);
    if(m_offline){m_versionHint->setText(cached.isEmpty()?"离线模式 · 暂无缓存版本，请联网后重新打开助手。":"离线模式 · 从已缓存的版本列表选择。");return;}
    m_refresh->setEnabled(false);m_versionHint->setText(cached.isEmpty()?"正在查询上游版本…":"正在更新版本列表，当前显示已缓存的版本…");
    m_manager.fetchVersions(m_core=="custom"?"vanilla":m_core,m_snapshots->isChecked());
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
    auto *icon=label("＋");icon->setStyleSheet("font-size:38px;color:#3e86e8;");icon->setFixedWidth(50);introRow->addWidget(icon);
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
        if(m_modFilter->currentIndex()>0&&type!=m_modFilter->currentIndex())continue;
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
    auto *page=new QWidget;auto *layout=pageLayout(page);heading(layout,"服务端控制台","真实状态查询、在线玩家与实时服务端日志。");auto *row=new QHBoxLayout;m_consoleTarget=new QComboBox;m_consoleTarget->setObjectName("consoleServer");row->addWidget(m_consoleTarget,1);auto *start=button("启动",Ui::Symbol::Play,true);auto *stop=button("安全停止",Ui::Symbol::Stop);auto *refresh=button("查询状态",Ui::Symbol::Refresh);row->addWidget(start);row->addWidget(stop);row->addWidget(refresh);layout->addLayout(row);
    auto *status=Ui::card();auto *sl=cardLayout(status);auto *preview=new QHBoxLayout;m_liveIcon=label("");m_liveIcon->setFixedSize(64,64);m_liveIcon->setObjectName("liveServerIcon");preview->addWidget(m_liveIcon);preview->addSpacing(12);auto *texts=new QVBoxLayout;m_liveState=label("未查询","section");m_liveState->setObjectName("liveState");m_liveMotd=label("启动服务器后显示实际 MOTD",nullptr,true);m_liveMotd->setTextFormat(Qt::PlainText);m_liveMotd->setObjectName("liveMotd");texts->addWidget(m_liveState);texts->addWidget(m_liveMotd);preview->addLayout(texts,1);sl->addLayout(preview);layout->addWidget(status);
    auto *middle=new QHBoxLayout;middle->setSpacing(14);m_console=new QPlainTextEdit;m_console->setReadOnly(true);m_console->setMaximumBlockCount(3000);m_console->setObjectName("consoleOutput");m_console->setPlaceholderText("启动服务端后显示实时日志。输入 help 查看指令，使用安全停止保存世界。");m_console->setStyleSheet("QPlainTextEdit {background:#142030;color:#c4d1e4;border:1px solid #2e3f57;border-radius:9px;padding:14px;font-size:12px;selection-background-color:#3e86e8;}");middle->addWidget(m_console,1);
    auto *playersCard=Ui::card();playersCard->setFixedWidth(222);auto *pl=cardLayout(playersCard);pl->addWidget(label("在线玩家","section"));m_onlinePlayers=new QListWidget;m_onlinePlayers->setObjectName("onlinePlayers");m_onlinePlayers->setStyleSheet("QListWidget {background:transparent;border:none;}");m_onlinePlayers->setSelectionMode(QAbstractItemView::NoSelection);pl->addWidget(m_onlinePlayers,1);m_playerSource=label("尚未从服务器获取名单",nullptr,true);m_playerSource->setObjectName("playerListSource");pl->addWidget(m_playerSource);middle->addWidget(playersCard);layout->addLayout(middle,1);
    auto *commandRow=new QHBoxLayout;m_command=new QLineEdit;m_command->setPlaceholderText("输入服务端指令，例如 help、list、say 你好");auto *send=button("发送指令",Ui::Symbol::Arrow,true);auto *clear=button("清空",Ui::Symbol::Close);commandRow->addWidget(m_command,1);commandRow->addWidget(send);commandRow->addWidget(clear);layout->addLayout(commandRow);layout->addWidget(label("每 5 秒向实际服务端查询。完整名单优先来自 UDP Query；无法查询时尝试 list，SLP 样本会明确标注。",nullptr,true));connect(start,&QPushButton::clicked,this,[this]{if(m_importing){message("请等待模组 / 插件导入完成。",true);return;}m_manager.start(selectedConsoleId());});connect(stop,&QPushButton::clicked,this,[this]{m_manager.stop(selectedConsoleId());});connect(refresh,&QPushButton::clicked,this,&MainWindow::pollServer);connect(clear,&QPushButton::clicked,m_console,&QPlainTextEdit::clear);auto submit=[this]{if(m_command->text().trimmed().isEmpty())return;m_manager.sendCommand(selectedConsoleId(),m_command->text());m_command->clear();};connect(send,&QPushButton::clicked,this,submit);connect(m_command,&QLineEdit::returnPressed,this,submit);connect(m_consoleTarget,&QComboBox::currentIndexChanged,this,[this]{m_console->setPlainText(m_logs.value(selectedConsoleId()).join("\n"));auto cursor=m_console->textCursor();cursor.movePosition(QTextCursor::End);m_console->setTextCursor(cursor);m_onlinePlayers->clear();m_onlinePlayers->setProperty("authoritative",false);m_onlinePlayers->setProperty("queryComplete",false);m_liveMotd->setText("正在查询实际服务器…");m_liveIcon->clear();m_liveState->setText("等待实际状态");m_playerSource->setText("正在等待服务器响应");QTimer::singleShot(0,this,&MainWindow::pollServer);});return page;
}

QWidget *MainWindow::settingsPage(){
    auto *page=new QWidget;auto *layout=pageLayout(page);heading(layout,"设置","让开服助手，变成你习惯的样子。");
    auto *appearance=Ui::card();auto *a=cardLayout(appearance);a->addWidget(label("外观主题","section"));a->addWidget(label("简洁的卡片与熟悉的蓝色，白天和夜晚都舒适。",nullptr,true));
    auto *themes=new QHBoxLayout;m_lightButton=button("  浅色 · 晴空",Ui::Symbol::Sun);m_lightButton->setObjectName("lightTheme");m_darkButton=button("  深色 · 夜航",Ui::Symbol::Moon);m_darkButton->setObjectName("darkTheme");m_lightButton->setMinimumHeight(84);m_darkButton->setMinimumHeight(84);themes->addWidget(m_lightButton);themes->addWidget(m_darkButton);a->addLayout(themes);auto *startup=new QCheckBox("启动时播放 LPMC 水滴动画（可点击或按 Esc 跳过）");startup->setObjectName("startupAnimationToggle");startup->setChecked(QSettings().value("ui/startupAnimation",true).toBool());a->addWidget(startup);connect(startup,&QCheckBox::toggled,this,[](bool enabled){QSettings().setValue("ui/startupAnimation",enabled);});layout->addWidget(appearance);connect(m_lightButton,&QPushButton::clicked,this,[this]{setDarkTheme(false);});connect(m_darkButton,&QPushButton::clicked,this,[this]{setDarkTheme(true);});
    auto *java=Ui::card();auto *j=cardLayout(java);j->addWidget(label("默认 Java 环境","section"));j->addWidget(label("为新建服务端使用此路径。不同游戏版本可以在创建时单独指定 Java。",nullptr,true));auto *javaRow=new QHBoxLayout;QSettings settings;m_defaultJava=new QLineEdit(settings.value("java/path","java").toString());auto *browse=button("浏览",Ui::Symbol::Folder);auto *scan=button("自动检测",Ui::Symbol::Search);connect(scan,&QPushButton::clicked,this,[this]{discoverJava(m_defaultJava);});auto *save=button("保存",Ui::Symbol::Check,true);javaRow->addWidget(m_defaultJava,1);javaRow->addWidget(browse);javaRow->addWidget(scan);javaRow->addWidget(save);j->addLayout(javaRow);layout->addWidget(java);connect(browse,&QPushButton::clicked,this,[this]{chooseJava(m_defaultJava);});connect(save,&QPushButton::clicked,this,[this]{if(m_defaultJava->text().trimmed().isEmpty()){message("Java 路径不能为空。",true);return;}QSettings s;s.setValue("java/path",m_defaultJava->text().trimmed());m_java->setText(m_defaultJava->text().trimmed());message("已保存默认 Java 路径。");});
    auto *storage=Ui::card();auto *s=cardLayout(storage);s->addWidget(label("本地数据与隐私","section"));auto *path=label(m_manager.dataDirectory(),nullptr,true);path->setTextInteractionFlags(Qt::TextSelectableByMouse);s->addWidget(path);s->addWidget(label("配置仅保存在本机；不内置账号、令牌或密码，不采集使用统计。查询版本和下载核心会连接相应的上游服务。",nullptr,true));auto *open=button("打开数据目录",Ui::Symbol::Folder);s->addWidget(open,0,Qt::AlignLeft);connect(open,&QPushButton::clicked,this,[this]{openDirectory(m_manager.dataDirectory());});layout->addWidget(storage);layout->addStretch();return scrollPage(page);
}

QWidget *MainWindow::aboutPage(){
    auto *page=new QWidget;auto *layout=pageLayout(page);heading(layout,"关于 LetsPlayMC","每一个值得期待的世界，都从一次简单的开始诞生。");
    auto *card=Ui::card();auto *c=cardLayout(card);auto *logo=label("");logo->setPixmap(Ui::icon(Ui::Symbol::Cube,QColor("#3e86e8"),68).pixmap(68,68));c->addWidget(logo);auto *name=label("LetsPlayMC","heading");c->addWidget(name);auto *aboutVersion=label(QString("Minecraft 开服助手 · v%1").arg(QStringLiteral(LETSPLAYMC_VERSION)),nullptr,true);aboutVersion->setObjectName("aboutVersion");c->addWidget(aboutVersion);c->addWidget(label("创作者  shenshui6","section"));c->addWidget(label("C++20 / Qt 6 原生桌面应用\nWindows · macOS · Debian Linux · Arch Linux",nullptr,true));c->addWidget(label("界面参考 PCL 的导航与卡片设计，所有图标与场景均为独立绘制。\n本项目不隶属于 Mojang、Microsoft 或 PCL，服务端核心与模组归各自作者所有。",nullptr,true));layout->addWidget(card);
    auto *license=Ui::card();auto *l=cardLayout(license);l->addWidget(label("开放源代码 · MIT License","section"));auto *licenseText=label("Copyright © 2026 shenshui6\n\n允许使用、复制、修改、分发及商业使用本项目源码，需保留版权与许可声明。软件按现状提供，不作担保。完整英文许可见源码 LICENSE。\n\nQt、libarchive、toml++ 等第三方库遵循各自许可证；分发时请保留对应许可。Minecraft EULA 和服务端核心许可证独立适用。",nullptr,true);l->addWidget(licenseText);layout->addWidget(license);layout->addStretch();return scrollPage(page);
}

void MainWindow::rebuildServers(){
    clearLayout(m_serverLayout);const auto profiles=m_manager.profiles();m_instanceCount->setText(QString("%1 个服务端").arg(profiles.size()));
    if(profiles.isEmpty()){
        auto *empty=Ui::card();auto *l=cardLayout(empty);auto *row=new QHBoxLayout;auto *icon=label("");icon->setPixmap(Ui::icon(Ui::Symbol::Cube,QColor("#9ab7dc"),44).pixmap(44,44));row->addWidget(icon);row->addSpacing(12);auto *text=new QVBoxLayout;text->setSpacing(6);text->addWidget(label("这里还没有世界，先创建一个吧","section"));text->addWidget(label("原版联机、模组冒险，或是热闹的插件服，都可以从这里开始。",nullptr,true));row->addLayout(text,1);l->addLayout(row);m_serverLayout->addWidget(empty);return;
    }
    for(const auto &p:profiles){
        auto *card=Ui::card();auto *l=cardLayout(card);auto *row=new QHBoxLayout;auto *title=label(p.name,"section");title->setTextFormat(Qt::PlainText);row->addWidget(title,1);auto *badge=label(m_manager.isRunning(p.id)?"●  运行中":p.installed?"●  已停止":"●  安装未完成","badge");row->addWidget(badge);l->addLayout(row);
        auto *detail=label(QString("%1  /  Minecraft %2  /  %3 MB  /  端口 %4").arg(coreName(p.core),p.gameVersion).arg(p.memoryMb).arg(p.port),nullptr,true);detail->setTextFormat(Qt::PlainText);l->addWidget(detail);auto *path=label(p.directory,nullptr,true);path->setTextFormat(Qt::PlainText);path->setTextInteractionFlags(Qt::TextSelectableByMouse);l->addWidget(path);
        auto *buttons=new QHBoxLayout;auto *start=button(m_manager.isRunning(p.id)?"安全停止":"启动服务端",m_manager.isRunning(p.id)?Ui::Symbol::Stop:Ui::Symbol::Play,true);start->setEnabled(p.installed);connect(start,&QPushButton::clicked,this,[this,p]{if(m_manager.isRunning(p.id))m_manager.stop(p.id);else{if(m_importing){message("请等待模组 / 插件导入完成。",true);return;}m_consoleTarget->setCurrentIndex(m_consoleTarget->findData(p.id));showPage(3);m_manager.start(p.id);}});buttons->addWidget(start);
        auto *console=button("控制台",Ui::Symbol::Console);buttons->addWidget(console);connect(console,&QPushButton::clicked,this,[this,p]{m_consoleTarget->setCurrentIndex(m_consoleTarget->findData(p.id));showPage(3);});
        auto *folder=button("文件夹",Ui::Symbol::Folder);buttons->addWidget(folder);connect(folder,&QPushButton::clicked,this,[this,p]{openDirectory(p.directory);});
        auto *backup=button("备份",Ui::Symbol::Backup);backup->setEnabled(p.installed&&!m_manager.isRunning(p.id));buttons->addWidget(backup);connect(backup,&QPushButton::clicked,this,[this,p]{if(m_importing){message("请等待模组 / 插件导入完成。",true);return;}m_manager.backup(p.id);});
        auto *edit=button("编辑",Ui::Symbol::Settings);edit->setObjectName("editServer");edit->setProperty("serverId",p.id);edit->setEnabled(!m_manager.isRunning(p.id));buttons->addWidget(edit);connect(edit,&QPushButton::clicked,this,[this,p]{editServer(p.id);});auto *remove=button("删除",Ui::Symbol::Close);remove->setObjectName("deleteServer");remove->setProperty("serverId",p.id);remove->setProperty("danger",true);remove->setEnabled(!m_manager.isRunning(p.id));buttons->addWidget(remove);connect(remove,&QPushButton::clicked,this,[this,p]{if(m_importing){message("请等待模组 / 插件导入完成。",true);return;}QMessageBox box(QMessageBox::Question,"删除服务器",QString("从列表删除“%1”？\n\n世界、核心和配置文件仍保留在原目录：\n%2").arg(p.name,p.directory),QMessageBox::NoButton,this);auto *yes=box.addButton("删除列表项",QMessageBox::AcceptRole);auto *no=box.addButton("取消",QMessageBox::RejectRole);box.setDefaultButton(no);box.exec();if(box.clickedButton()==yes){m_manager.removeProfile(p.id);if(m_editId==p.id)resetEditor();}});buttons->addStretch();l->addLayout(buttons);m_serverLayout->addWidget(card);
    }
}

void MainWindow::updateProfiles(){
    const auto consoleId=m_consoleTarget->currentData().toString(),modId=m_modTarget->currentData().toString();
    m_consoleTarget->clear();m_modTarget->clear();if(m_editId.isEmpty())m_name->setText(QString("服务器%1").arg(m_manager.profiles().size()+1));for(const auto &p:m_manager.profiles()){m_consoleTarget->addItem(p.name+" · "+coreName(p.core),p.id);if(p.installed)m_modTarget->addItem(p.name+" · "+coreName(p.core),p.id);}
    int ix=m_consoleTarget->findData(consoleId);if(ix>=0)m_consoleTarget->setCurrentIndex(ix);ix=m_modTarget->findData(modId);if(ix>=0)m_modTarget->setCurrentIndex(ix);rebuildServers();
}
ServerProfile MainWindow::profile(const QString &id)const{for(const auto &p:m_manager.profiles())if(p.id==id)return p;return {};}
QString MainWindow::selectedConsoleId()const{return m_consoleTarget->currentData().toString();}
void MainWindow::showPage(int page){if(page<0||page>=m_pages->count())return;m_pages->setCurrentIndex(page);m_nav->button(page)->setChecked(true);static const QStringList names={"工作台 / 首页","服务端 / 创建","工具 / 模组筛选","服务端 / 控制台","偏好 / 设置","信息 / 关于"};m_pageCaption->setText(names[page]);}
void MainWindow::setDarkTheme(bool dark){m_dark=dark;m_surface->dark=dark;m_surface->update();setStyleSheet(Ui::styleSheet(dark));m_hero->setDark(dark);m_lightButton->setProperty("primary",!dark);m_darkButton->setProperty("primary",dark);for(auto *b:{m_lightButton,m_darkButton}){b->style()->unpolish(b);b->style()->polish(b);}QSettings s;s.setValue("ui/dark",dark);}
void MainWindow::chooseJava(QLineEdit *target){const auto path=QFileDialog::getOpenFileName(this,"选择 java 可执行文件",QFileInfo(target->text()).absolutePath(),
#ifdef Q_OS_WIN
    "Java (java.exe);;所有文件 (*)"
#else
    "所有文件 (*)"
#endif
);if(!path.isEmpty())target->setText(path);}
void MainWindow::openDirectory(const QString &path){if(!QFileInfo::exists(path)){message("目录尚不存在。",true);return;}QDesktopServices::openUrl(QUrl::fromLocalFile(path));}
void MainWindow::message(const QString &text,bool error){m_globalStatus->setText(text.section('\n',0,0));m_globalStatus->setToolTip(text);if(error)QMessageBox::warning(this,"LetsPlayMC",text);}
bool MainWindow::eventFilter(QObject *obj,QEvent *event){if(obj==m_titlebar){if(event->type()==QEvent::MouseButtonDblClick){isMaximized()?showNormal():showMaximized();return true;}if(event->type()==QEvent::MouseButtonPress){auto *mouse=static_cast<QMouseEvent*>(event);if(mouse->button()==Qt::LeftButton&&windowHandle()){windowHandle()->startSystemMove();return true;}}}return QMainWindow::eventFilter(obj,event);}
void MainWindow::mousePressEvent(QMouseEvent *event){if(event->button()==Qt::LeftButton&&!isMaximized()&&windowHandle()){const auto pos=event->position();Qt::Edges edges;if(pos.x()<16)edges|=Qt::LeftEdge;if(pos.x()>width()-16)edges|=Qt::RightEdge;if(pos.y()<16)edges|=Qt::TopEdge;if(pos.y()>height()-16)edges|=Qt::BottomEdge;if(edges){windowHandle()->startSystemResize(edges);return;}}QMainWindow::mousePressEvent(event);}
void MainWindow::closeEvent(QCloseEvent *event){if(m_manager.busy()||m_importing){message("操作仍在进行，请等待安装或备份完成后退出。",true);event->ignore();return;}for(const auto &p:m_manager.profiles())if(m_manager.isRunning(p.id)){QMessageBox::information(this,"服务端仍在运行","请先在控制台安全停止所有服务端，再关闭助手，以便保存世界。\n\n窗口可以最小化后继续运行。");event->ignore();return;}event->accept();}
void MainWindow::dragEnterEvent(QDragEnterEvent *event){if(event->mimeData()->hasUrls())event->acceptProposedAction();}
void MainWindow::dropEvent(QDropEvent *event){QStringList paths;for(const auto &url:event->mimeData()->urls())if(url.isLocalFile()){const QFileInfo f(url.toLocalFile());if(f.isDir()){for(const auto &entry:QDir(f.absoluteFilePath()).entryInfoList({"*.jar"},QDir::Files|QDir::NoSymLinks))paths<<entry.absoluteFilePath();}else paths<<f.absoluteFilePath();}showPage(2);scanMods(paths);event->acceptProposedAction();}

void MainWindow::checkPort(){if(!m_portStatus||m_portStatus->property("checking").toBool())return;const auto port=quint16(m_port->value());m_portStatus->setProperty("checking",true);auto *watcher=new QFutureWatcher<PortStatus>(this);connect(watcher,&QFutureWatcher<PortStatus>::finished,this,[this,watcher,port]{const auto status=watcher->result();watcher->deleteLater();m_portStatus->setProperty("checking",false);if(port!=m_port->value()){checkPort();return;}m_portStatus->setText(status.message);m_portStatus->setStyleSheet(status.state==PortStatus::Available?"color:#35a376;":"color:#e06b76;");m_portStatus->setProperty("available",status.state==PortStatus::Available);});watcher->setFuture(QtConcurrent::run([port]{return PortInspector::check(port);}));}
void MainWindow::chooseIcon(){const auto file=QFileDialog::getOpenFileName(this,"选择服务器 Logo",{},"图片 (*.png *.jpg *.jpeg *.bmp *.webp)");if(file.isEmpty())return;QString error;const auto icon=ServerManager::normalizedIcon(file,&error);if(icon.isNull()){message(error,true);return;}m_iconSource=file;m_logoPreview->setPixmap(QPixmap::fromImage(icon));}
void MainWindow::discoverJava(QLineEdit *target){if(m_javaScanning){if(target)message("Java 检测正在进行，请稍候。");return;}m_javaScanning=true;if(m_globalStatus)m_globalStatus->setText("正在检测并验证 Java 运行时…");QStringList roots{QCoreApplication::applicationDirPath(),m_directory->text()};auto *watcher=new QFutureWatcher<QList<JavaRuntime>>(this);connect(watcher,&QFutureWatcher<QList<JavaRuntime>>::finished,this,[this,watcher,target]{m_runtimes=watcher->result();watcher->deleteLater();m_javaScanning=false;const auto recommended=JavaDiscovery::recommend(m_runtimes,m_versions->currentText(),m_core);if(!target){if(!recommended.path.isEmpty()&&(m_java->text()=="java"||m_java->text().isEmpty()))m_java->setText(recommended.path);message(QString("已验证 %1 个 Java 运行时，可点击自动检测查看版本与路径。").arg(m_runtimes.size()));return;}if(m_runtimes.isEmpty()){message("未发现可运行的 Java 8+。可手动选择 Java，或将安装路径加入 JAVA_HOME / PATH。",true);return;}QDialog dialog(this);dialog.setWindowTitle("选择检测到的 Java");dialog.resize(760,380);auto *layout=new QVBoxLayout(&dialog);layout->addWidget(label("已实际运行 Java 并检查版本、架构；优先推荐匹配游戏版本的 64 位 Java。",nullptr,true));auto *list=new QTreeWidget;list->setColumnCount(4);list->setHeaderLabels({"版本 / 架构","发行商","路径","来源"});list->setRootIsDecorated(false);list->header()->setSectionResizeMode(2,QHeaderView::Stretch);for(int i=0;i<m_runtimes.size();++i){const auto &r=m_runtimes[i];auto *item=new QTreeWidgetItem(list,{r.version+" / "+(r.is64Bit?"64 位":"32 位"),r.vendor,r.path,r.source});item->setData(0,Qt::UserRole,i);item->setToolTip(2,r.path);if(r.path==recommended.path)list->setCurrentItem(item);}if(!list->currentItem())list->setCurrentItem(list->topLevelItem(0));layout->addWidget(list);auto *row=new QHBoxLayout;row->addStretch();auto *choose=button("使用此 Java",Ui::Symbol::Check,true);row->addWidget(choose);layout->addLayout(row);connect(choose,&QPushButton::clicked,&dialog,&QDialog::accept);connect(list,&QTreeWidget::itemDoubleClicked,&dialog,&QDialog::accept);if(dialog.exec()==QDialog::Accepted&&list->currentItem())target->setText(m_runtimes[list->currentItem()->data(0,Qt::UserRole).toInt()].path);});watcher->setFuture(QtConcurrent::run([roots]{return JavaDiscovery::discover(roots);}));}
void MainWindow::autoConfigure(){const auto hardware=AutoConfig::hardware();const QString directory=m_editId.isEmpty()?QString():profile(m_editId).directory;const int mods=directory.isEmpty()?int(m_mods.size()):int(QDir(directory+"/mods").entryList({"*.jar"},QDir::Files).size());QString core=m_core;if(core=="custom"&&!m_editId.isEmpty()){const auto p=profile(m_editId);core=p.modLoader.isEmpty()?p.pluginApi:p.modLoader;}if(core=="custom"&&!m_customJar->text().isEmpty()){const auto caps=JarInspection::core(m_customJar->text());core=caps.modLoader.isEmpty()?caps.pluginApi:caps.modLoader;}const auto suggestion=AutoConfig::recommend(hardware,core,m_versions->currentText(),mods);m_autoAdvice->setText(suggestion.explanation);QMessageBox box(QMessageBox::Information,"自动配置建议",suggestion.explanation,QMessageBox::NoButton,this);auto *apply=box.addButton("应用推荐配置",QMessageBox::AcceptRole);box.addButton("保留当前配置",QMessageBox::RejectRole);box.exec();if(box.clickedButton()!=apply)return;m_memory->setValue(suggestion.memoryMb);m_players->setValue(suggestion.maxPlayers);m_viewDistance->setValue(suggestion.viewDistance);m_simulationDistance->setValue(suggestion.simulationDistance);const auto java=JavaDiscovery::recommend(m_runtimes,m_versions->currentText(),core);if(!java.path.isEmpty())m_java->setText(java.path);else m_autoAdvice->setText(suggestion.explanation+"\n未发现匹配的 Java，请点击自动检测或手动选择。");checkPort();}
void MainWindow::editServer(const QString &id){if(m_importing){message("请等待模组 / 插件导入完成。",true);return;}const auto p=profile(id);if(p.id.isEmpty()||m_manager.isRunning(id))return;m_editId=id;m_core=p.core;m_name->setText(p.name);if(m_versions->findText(p.gameVersion)<0)m_versions->addItem(p.gameVersion);m_versions->setCurrentText(p.gameVersion);m_directory->setText(p.directory);m_java->setText(p.javaPath);m_memory->setValue(p.memoryMb);m_port->setValue(p.port);m_players->setValue(p.maxPlayers);m_motd->setText(p.motd);m_onlineMode->setChecked(p.onlineMode);m_viewDistance->setValue(p.viewDistance);m_simulationDistance->setValue(p.simulationDistance);m_iconSource=p.iconPath.isEmpty()?QDir(p.directory).filePath("server-icon.png"):p.iconPath;if(!QFileInfo::exists(m_iconSource))m_iconSource.clear();if(!m_iconSource.isEmpty())m_logoPreview->setPixmap(QPixmap::fromImage(ServerManager::normalizedIcon(m_iconSource)));else m_logoPreview->clear();for(auto *b:m_cores->buttons()){b->setChecked(b->property("coreId")==p.core);b->setEnabled(false);}m_versions->setEnabled(false);m_directory->setReadOnly(true);m_refresh->setEnabled(false);m_eula->hide();m_install->hide();m_saveEdit->show();m_cancelEdit->show();m_editBanner->setText("正在编辑："+p.name+" · 修改保存后下次启动生效");m_editBanner->show();updateCore();showPage(1);checkPort();}
void MainWindow::resetEditor(){m_editId.clear();m_core="fabric";for(auto *b:m_cores->buttons()){b->setEnabled(true);b->setChecked(b->property("coreId")=="fabric");}m_versions->setEnabled(true);m_directory->setReadOnly(false);m_directory->setText(QDir(m_manager.dataDirectory()).filePath("servers"));m_refresh->setEnabled(true);m_name->setText(QString("服务器%1").arg(m_manager.profiles().size()+1));m_editBanner->hide();m_eula->show();m_eula->setChecked(false);m_install->show();m_saveEdit->hide();m_cancelEdit->hide();m_customJar->clear();m_iconSource.clear();m_logoPreview->clear();updateCore();refreshVersions();}
void MainWindow::pollServer(){if(!m_serverQuery||m_serverQuery->busy()||!m_consoleTarget||m_pages->currentIndex()!=3)return;const auto p=profile(selectedConsoleId());if(p.id.isEmpty()){m_liveState->setText("请选择服务器");return;}m_queryId=p.id;m_liveState->setText("正在查询实际服务端…");m_serverQuery->query("127.0.0.1",quint16(p.port));if(m_manager.isRunning(p.id)&&!m_onlinePlayers->property("queryComplete").toBool())m_manager.sendCommand(p.id,"list");}
void MainWindow::displayStatus(const ServerStatus &status){const auto p=profile(selectedConsoleId());if(!status.online){m_liveState->setText(m_manager.isRunning(p.id)?"进程运行中 · 状态暂不可用":"离线 / 未响应");m_liveMotd->setText(status.error);m_liveIcon->clear();if(!m_manager.isRunning(p.id)||!m_onlinePlayers->property("authoritative").toBool())m_onlinePlayers->clear();m_onlinePlayers->setProperty("queryComplete",false);if(!m_onlinePlayers->property("authoritative").toBool())m_playerSource->setText("未获得实际在线名单");return;}m_liveState->setText(QString("在线 · %1 / %2 位玩家 · %3").arg(status.onlinePlayers).arg(status.maxPlayers).arg(status.version));m_liveMotd->setText(status.motd);QImage icon;if(status.iconPng.size()<512*1024)icon.loadFromData(status.iconPng,"PNG");if(!icon.isNull()&&icon.size()==QSize(64,64))m_liveIcon->setPixmap(QPixmap::fromImage(icon));else m_liveIcon->clear();m_onlinePlayers->setProperty("queryComplete",status.completePlayers);if(status.completePlayers){m_onlinePlayers->clear();m_onlinePlayers->addItems(status.players);m_onlinePlayers->setProperty("authoritative",true);m_playerSource->setText(QString("%1 · %2 人").arg(status.playerSource).arg(status.players.size()));}else if(!m_onlinePlayers->property("authoritative").toBool()){m_onlinePlayers->clear();m_onlinePlayers->addItems(status.players);m_playerSource->setText("SLP 返回的玩家样本，可能不完整；等待 Query / list 响应");}}
