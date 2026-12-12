#include "mainwindow.h"
#include "startupanimation.h"
#include "brandlogo.h"
#include "widgets.h"
#include "desktopsettings.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QTimer>
#include <QSettings>
#include <QTextStream>
#include <QStandardPaths>
#include <QLockFile>
#include <QMessageBox>
#include <memory>
#include <QFontDatabase>
#include <QScrollArea>
#include <QScrollBar>
#include <QScreen>
#include <QPainter>

int main(int argc,char **argv){
    QApplication app(argc,argv);
    QFontDatabase::addApplicationFont(":/assets/fonts/NotoSans.ttf");
    QFontDatabase::addApplicationFont(":/assets/fonts/NotoSansSC-VF.ttf");
    QFontDatabase::addApplicationFont(":/assets/fonts/SourceHanSansCN-VF.ttf");
    QFont font;font.setFamilies({"Noto Sans","Noto Sans SC"});font.setPixelSize(13);app.setFont(font);
    app.setOrganizationName("shenshui6");app.setOrganizationDomain("shenshui6.io");app.setApplicationName("LetsPlayMC");app.setApplicationVersion(QStringLiteral(LETSPLAYMC_VERSION));
    QCommandLineParser parser;parser.setApplicationDescription("LetsPlayMC · Minecraft 开服助手 by shenshui6");parser.addHelpOption();parser.addVersionOption();
    parser.addOption({"offline","不自动查询网络版本"});parser.addOption({"screenshot","渲染指定页面后保存 PNG 并退出（用于 UI 验证）","path"});parser.addOption({"page","初始页面：home/create/mods/console/settings/about/servers/downloads","page","home"});parser.addOption({"dark","使用深色主题"});
    parser.addOption({"background","登录时从后台启动"});
    parser.addOption({"scroll-bottom","截图时滚动到当前页面底部"});
    parser.addOption({"scroll-to","截图时滚动到指定控件","objectName"});
    parser.addOption({"no-animation","跳过启动动画"});
    parser.addOption({"splash-frame","配合 --screenshot 渲染启动动画指定时间帧","milliseconds"});
    parser.addOption({"export-logo","导出透明背景的 LPMC Logo PNG","path"});
    parser.addOption({"record-startup","渲染实际启动动画的逐帧预览并退出","directory"});
    parser.process(app);
    if(parser.isSet("export-logo")){const auto path=QFileInfo(parser.value("export-logo")).absoluteFilePath();QDir().mkpath(QFileInfo(path).absolutePath());return Ui::brandIcon().pixmap(512,512).save(path)?0:1;}
    const bool recording=parser.isSet("record-startup");
    const bool capture=parser.isSet("screenshot")||recording;if(capture){QStandardPaths::setTestModeEnabled(true);app.setApplicationName("LetsPlayMC-Preview");}
    std::unique_ptr<QLockFile> instanceLock;
    if(!capture){
        const QString data=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        if(!QDir().mkpath(data)){QMessageBox::critical(nullptr,"LetsPlayMC","无法创建本地数据目录，请检查写入权限。");return 1;}
        instanceLock=std::make_unique<QLockFile>(data+"/instance.lock");
        if(!instanceLock->tryLock(0)){QMessageBox::information(nullptr,"LetsPlayMC","另一个开服助手已在运行，请切换至已有窗口。");return 0;}
    }
    app.setStyle(new Ui::LauncherStyle);
    if(capture&&parser.isSet("splash-frame")){
        StartupAnimation preview(parser.isSet("dark"));preview.setPreviewTime(parser.value("splash-frame").toInt());preview.show();
        QTimer::singleShot(80,&app,[&]{const auto path=QFileInfo(parser.value("screenshot")).absoluteFilePath();QDir().mkpath(QFileInfo(path).absolutePath());app.exit(preview.grab().save(path)?0:1);});return app.exec();
    }
    MainWindow window(parser.isSet("offline")||capture);
    const QStringList pages={"home","create","mods","console","settings","about","servers","properties","tunnel","downloads"};const int index=pages.indexOf(parser.value("page"));if(index>=0)window.showPage(index);
    if(parser.isSet("dark"))window.setDarkTheme(true);else if(capture)window.setDarkTheme(false);
    StartupAnimation startup(QSettings().value("ui/dark",false).toBool()||parser.isSet("dark"));
    if(!capture&&parser.isSet("background")){
        if(!window.minimizeToTray())window.showMinimized();
    }else if(recording||(!capture&&!parser.isSet("no-animation")&&QSettings().value("ui/startupAnimation",true).toBool())){
        const auto *screen=QGuiApplication::screenAt(QCursor::pos());if(!screen)screen=QGuiApplication::primaryScreen();if(screen)window.move(screen->availableGeometry().center()-window.rect().center());
        QObject::connect(&startup,&StartupAnimation::revealRequested,&window,[&](const QPoint &origin){StartupAnimation::revealWindow(&window,origin);});startup.start();
    }else window.show();
    if(recording){
        const QString directory=QFileInfo(parser.value("record-startup")).absoluteFilePath();if(!QDir().mkpath(directory))return 1;
        const QRect stage=window.geometry().adjusted(-30,-30,30,30);auto *frames=new QTimer(&app);frames->setInterval(40);frames->setTimerType(Qt::PreciseTimer);
        QObject::connect(frames,&QTimer::timeout,&app,[&,stage,directory,frame=0]()mutable{
            QImage canvas(stage.size(),QImage::Format_ARGB32_Premultiplied);canvas.fill(parser.isSet("dark")?QColor("#101a2a"):QColor("#e5edf8"));QPainter painter(&canvas);
            if(window.isVisible()){painter.save();painter.translate(window.pos()-stage.topLeft());painter.setOpacity(window.windowOpacity());if(!window.mask().isEmpty())painter.setClipRegion(window.mask());painter.drawPixmap(0,0,window.grab());painter.restore();}
            if(startup.isVisible())painter.drawPixmap(startup.pos()-stage.topLeft(),startup.grab());
            painter.end();
            const auto path=QDir(directory).filePath(QString("%1.png").arg(frame++,3,10,QChar('0')));if(!canvas.scaledToWidth(960,Qt::SmoothTransformation).save(path)){app.exit(1);return;}if(frame>=72)app.exit(0);
        });frames->start();
    }
    if(capture&&!recording)QTimer::singleShot(600,&app,[&]{for(auto *area:window.findChildren<QScrollArea *>())if(area->isVisible()){if(parser.isSet("scroll-bottom"))area->verticalScrollBar()->setValue(area->verticalScrollBar()->maximum());if(parser.isSet("scroll-to"))if(auto *target=window.findChild<QWidget *>(parser.value("scroll-to")))area->ensureWidgetVisible(target,20,90);}const QString path=QFileInfo(parser.value("screenshot")).absoluteFilePath();QDir().mkpath(QFileInfo(path).absolutePath());const bool ok=window.grab().save(path);QTextStream(stdout)<<(ok?"Screenshot saved: ":"Screenshot failed: ")<<path<<Qt::endl;app.exit(ok?0:1);});
    return app.exec();
}
