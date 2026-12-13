#include "mainwindow.h"
#include "startupanimation.h"
#include "brandlogo.h"
#include "widgets.h"
#include "downloadsources.h"
#include "fixture_port.h"
#include <QApplication>
#include <QFontDatabase>
#include <QTimer>
#include <QButtonGroup>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QVariantAnimation>
#include <QWheelEvent>
#include <QScopeGuard>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardItemModel>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTreeWidget>
#include <QtTest>
#include <archive.h>
#include <archive_entry.h>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QFontDatabase>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QSpinBox>
#include <QWheelEvent>
#include <QListWidget>
#include <QTableWidget>
#include <QTcpServer>
#include <iostream>

static bool fixtureJar(const QString &path,const QMap<QString,QByteArray> &entries){
    archive *a=archive_write_new();archive_write_set_format_zip(a);
    bool ok=archive_write_open_filename_w(a,path.toStdWString().c_str())==ARCHIVE_OK;
    if(ok)for(auto it=entries.begin();it!=entries.end();++it){auto *e=archive_entry_new();archive_entry_set_pathname_utf8(e,it.key().toUtf8().constData());archive_entry_set_filetype(e,AE_IFREG);archive_entry_set_perm(e,0644);archive_entry_set_size(e,it.value().size());ok&=archive_write_header(a,e)==ARCHIVE_OK;ok&=archive_write_data(a,it.value().constData(),it.value().size())==it.value().size();archive_entry_free(e);}
    archive_write_close(a);archive_write_free(a);return ok;
}
static void dropFiles(MainWindow &window,const QStringList &paths){
    QMimeData data;QList<QUrl> urls;for(const auto &path:paths)urls<<QUrl::fromLocalFile(path);data.setUrls(urls);
    QDragEnterEvent enter(QPoint(300,300),Qt::CopyAction,&data,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&window,&enter);
    QDropEvent drop(QPointF(300,300),Qt::CopyAction,&data,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&window,&drop);
}

class UiTests : public QObject {
    Q_OBJECT
private slots:
    void frpcConsoleCanExpandAndShowsTunnelToggle() {
        MainWindow window(true);
        window.show();window.showPage(3);
        auto *tunnel=window.findChild<QPushButton *>("toggleFrpcTunnel");
        auto *logToggle=window.findChild<QPushButton *>("toggleFrpcLog");
        auto *logPanel=window.findChild<QWidget *>("frpcLogPanel");
        auto *frpcOutput=window.findChild<QPlainTextEdit *>("frpcConsoleOutput");
        auto *serverOutput=window.findChild<QPlainTextEdit *>("consoleOutput");
        QVERIFY(serverOutput);
        QVERIFY(tunnel);QVERIFY(logToggle);QVERIFY(logPanel);QVERIFY(frpcOutput);
        QCOMPARE(tunnel->text(),QString("开启隧道"));QVERIFY(!tunnel->isEnabled());
        QCOMPARE(logToggle->text(),QString("展开 FRPC 日志"));QVERIFY(logPanel->isHidden());
        QCoreApplication::processEvents();
        const int fullWidth=serverOutput->width();
        QTest::mouseClick(logToggle,Qt::LeftButton);
        QTRY_VERIFY_WITH_TIMEOUT(frpcOutput->width()>100 && serverOutput->width()<fullWidth-100,1500);
        QCOMPARE(logToggle->text(),QString("收起 FRPC 日志"));
        QTest::mouseClick(logToggle,Qt::LeftButton);
        QTRY_VERIFY_WITH_TIMEOUT(logPanel->isHidden(),1500);
        QCOMPARE(serverOutput->width(),fullWidth);
    }

    void customCoreUsesItsOwnMinecraftVersion(){
        QTemporaryDir temp;QVERIFY(temp.isValid());
        const auto path=temp.filePath("server.jar");
        QVERIFY(fixtureJar(path,{{"META-INF/MANIFEST.MF","Main-Class: example.Main\n"},
                                 {"META-INF/versions.list","hash\t1.21.4\t1.21.4/server.jar\n"}}));
        const auto unknown=temp.filePath("unknown.jar");
        QVERIFY(fixtureJar(unknown,{{"META-INF/MANIFEST.MF","Main-Class: example.Main\n"}}));
        MainWindow window(true);window.showPage(1);window.show();
        auto *upload=window.findChild<QPushButton *>("uploadCoreButton");
        auto *input=window.findChild<QLineEdit *>("customCorePath");
        auto *versions=window.findChild<QComboBox *>("versionCombo");
        auto *install=window.findChild<QPushButton *>("installButton");
        QVERIFY(upload&&input&&versions&&install);
        QVERIFY(!upload->isEnabled());QVERIFY(!input->isEnabled());
        auto selectCore=[&](const QString &id){for(auto *button:window.findChildren<QPushButton *>("core"))if(button->property("coreId")==id){button->click();return true;}return false;};
        QVERIFY(selectCore("custom"));QVERIFY(upload->isEnabled());QVERIFY(input->isEnabled());
        QVERIFY(!versions->isEnabled());QVERIFY(!install->isEnabled());
        input->setText(path);
        QTRY_COMPARE(versions->currentText(),QString("1.21.4"));
        QCOMPARE(versions->count(),1);QVERIFY(install->isEnabled());
        input->setText(unknown);
        auto *hint=window.findChild<QLabel *>("versionHint");QVERIFY(hint);
        QTRY_VERIFY(hint->text().contains("未声明"));
        QCOMPARE(versions->count(),0);QVERIFY(!install->isEnabled());
        QVERIFY(selectCore("fabric"));QVERIFY(!upload->isEnabled());QVERIFY(versions->isEnabled());
    }

    void tabCompletesFromRunningServerOutput(){
        QTemporaryDir temp;QVERIFY(temp.isValid());
        const auto jar=temp.filePath("server.jar");
        QVERIFY(fixtureJar(jar,{{"META-INF/MANIFEST.MF","Main-Class: example.Main\n"}}));
        QTcpServer listener;
        QUdpSocket udp;
        QVERIFY(bindFixturePort(listener,udp));
        udp.close();
        ServerProfile p;p.port=listener.serverPort();listener.close();
        p.name="Console fixture";p.core="custom";p.gameVersion="1.21.4";p.directory=temp.path();
        p.javaPath=QCoreApplication::applicationFilePath();
        MainWindow window(true);window.show();window.showPage(3);
        auto *manager=window.findChild<ServerManager *>();QVERIFY(manager);
        manager->importServer(p,jar,true);
        auto *servers=window.findChild<QComboBox *>("consoleServer");QVERIFY(servers);
        auto *command=window.findChild<QLineEdit *>("consoleCommand");QVERIFY(command);
        const auto id=manager->profiles().last().id;
        servers->setCurrentIndex(servers->findData(id));
        QSignalSpy run(manager,&ServerManager::runningChanged);
        QSignalSpy errors(manager,&ServerManager::errorOccurred);
        // A modal startup error must fail the test instead of blocking it.
        QTimer dismissError;
        connect(&dismissError,&QTimer::timeout,&window,[]{
            if(auto *dialog=qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))dialog->reject();
        });
        dismissError.start(10);
        const auto cleanup=qScopeGuard([&]{
            if(manager->isRunning(id)){manager->stop(id);QTest::qWaitFor([&]{return !manager->isRunning(id);},2000);}
            if(!manager->isRunning(id))manager->removeProfile(id);
        });
        manager->start(id);
        QTRY_VERIFY_WITH_TIMEOUT(!run.isEmpty()||!errors.isEmpty(),5000);
        QVERIFY2(errors.isEmpty(),qPrintable(errors.isEmpty()?QString():errors.last().first().toString()));
        QVERIFY(run.last()[1].toBool());
        QApplication::setActiveWindow(&window);command->setFocus();
        QTRY_VERIFY(command->hasFocus());
        QTest::keyClicks(command,"/world");QTest::keyClick(command,Qt::Key_Tab);
        QTRY_COMPARE(command->text(),QString("/world:reset"));
        QTest::keyClick(command,Qt::Key_Tab);QCOMPARE(command->text(),QString("/world:save"));
        manager->stop(id);QTRY_VERIFY(!manager->isRunning(id));
    }

    void navigationAndThemes() {
        QSettings().setValue("ui/themeMode","light");QSettings().setValue("ui/dark",false);
        MainWindow window(true);
        window.show();
        auto *dark=window.findChild<QPushButton *>("darkTheme");
        auto *light=window.findChild<QPushButton *>("lightTheme");
        QVERIFY(dark); QVERIFY(light);
        auto *back=window.findChild<QPushButton *>("navigationBack");QVERIFY(back);
        auto *sidebar=window.findChild<QWidget *>("sidebar");QVERIFY(sidebar);
        const int sidebarWidth=sidebar->width();
        QTest::mouseClick(back,Qt::LeftButton);
        auto *toast=window.findChild<QLabel *>("navigationToast");QVERIFY(toast&&toast->isVisible());
        QCOMPARE(toast->text(),QString("您已在首页"));
        QVERIFY(qAbs(toast->geometry().center().x()-toast->parentWidget()->rect().center().x())<=1);
        QCOMPARE(sidebar->width(),sidebarWidth);
        window.showPage(4);
        QVERIFY(!toast->isVisible());
        auto *transition=window.findChild<QVariantAnimation *>("componentTransition");QVERIFY(transition);
        QCOMPARE(transition->state(),QAbstractAnimation::Running);
        QTest::mouseClick(dark,Qt::LeftButton);
        QCOMPARE(transition->state(),QAbstractAnimation::Running);
        QVERIFY(dark->property("primary").toBool());
        QVERIFY(!light->property("primary").toBool());
        QCOMPARE(QSettings().value("ui/dark").toBool(),true);
        QTest::mouseClick(light,Qt::LeftButton);
        QVERIFY(!QSettings().value("ui/dark").toBool());
        QTest::mouseClick(dark,Qt::LeftButton);QTest::mouseClick(light,Qt::LeftButton);QTest::mouseClick(dark,Qt::LeftButton);
        QCOMPARE(window.findChildren<QVariantAnimation *>("componentTransition").size(),1);
        QVERIFY(QSettings().value("ui/dark").toBool());
        QTRY_COMPARE(transition->state(),QAbstractAnimation::Stopped);
        auto *accent=window.findChild<QComboBox *>("accentColor");QVERIFY(accent);
        accent->setCurrentIndex((accent->currentIndex()+1)%accent->count());
        QCOMPARE(transition->state(),QAbstractAnimation::Running);
        QTest::mouseClick(back,Qt::LeftButton);
        QCOMPARE(transition->state(),QAbstractAnimation::Running);
        QCOMPARE(window.findChild<QStackedWidget *>()->currentIndex(),0);
        QCOMPARE(sidebar->width(),sidebarWidth);
        QVERIFY(window.windowFlags().testFlag(Qt::FramelessWindowHint));
        QVERIFY(window.testAttribute(Qt::WA_TranslucentBackground));
        for(auto *label:window.findChildren<QLabel *>())QVERIFY(!label->text().contains("NATIVE"));
        QCOMPARE(window.findChild<QLabel *>("appVersion")->text(),QString("v%1  ·  by shenshui6").arg(QStringLiteral(LETSPLAYMC_VERSION)));
        const auto origin=LETSPLAYMC_OFFICIAL_BUILD?QStringLiteral("官方构建"):QStringLiteral("非官方构建");
        QCOMPARE(window.findChild<QLabel *>("buildOrigin")->text(),origin);
        QVERIFY(window.findChild<QLabel *>("aboutVersion")->text().endsWith(QStringLiteral("v" LETSPLAYMC_VERSION " · ")+origin));QVERIFY(window.findChild<QLabel *>("aboutLogo"));QVERIFY(window.findChild<QPushButton *>("visitGithubRepository"));
        // Some headless platform plugins cannot register embedded fonts.
        if(QGuiApplication::platformName()!="offscreen")QVERIFY(window.font().family().startsWith("Source Han Sans"));
        QCOMPARE(window.findChild<QLabel *>("heading")->font().family(),window.font().family());
        for(int page=0;page<6;++page)window.showPage(page);
    }
    void wheelSeparatesPageFromInputScrolling(){
        MainWindow window(true);window.show();window.showPage(1);
        const auto wheel=[](QWidget *target,int delta){
            const QPoint position=target->rect().center();
            QWheelEvent event(position,target->mapToGlobal(position),{},QPoint(0,delta),Qt::NoButton,
                              Qt::NoModifier,Qt::NoScrollPhase,false);
            QApplication::sendEvent(target,&event);
        };
        auto *stack=window.findChild<QStackedWidget *>();QVERIFY(stack);
        auto *page=qobject_cast<QScrollArea *>(stack->currentWidget());QVERIFY(page);
        auto *name=window.findChild<QLineEdit *>("serverName");QVERIFY(name);
        auto *port=window.findChild<QSpinBox *>("serverPort");QVERIFY(port);
        auto *version=window.findChild<QComboBox *>("versionCombo");
        QVERIFY(version);
        QTRY_VERIFY(page->verticalScrollBar()->maximum()>0);
        const auto text=name->text();
        const auto value=port->value();
        const auto index=version->currentIndex();
        for(auto *target:{static_cast<QWidget *>(name),static_cast<QWidget *>(port),static_cast<QWidget *>(version)}){
            page->verticalScrollBar()->setValue(0);
            wheel(target,-120);
            QVERIFY2(page->verticalScrollBar()->value()>0,qPrintable(target->objectName()));
        }
        QCOMPARE(name->text(),text);QCOMPARE(port->value(),value);QCOMPARE(version->currentIndex(),index);
        window.showPage(4);
        page=qobject_cast<QScrollArea *>(stack->currentWidget());QVERIFY(page);
        auto *mirrors=window.findChild<QPlainTextEdit *>("coreMirrorList");QVERIFY(mirrors);
        mirrors->setPlainText(QString("https://example.net\n").repeated(40));
        page->ensureWidgetVisible(mirrors);
        auto *pageScroll=page->verticalScrollBar();
        auto *textScroll=mirrors->verticalScrollBar();
        QTRY_VERIFY(textScroll->maximum()>0);
        textScroll->setValue(0);
        const int pagePosition=pageScroll->value();
        wheel(mirrors->viewport(),-120);
        QVERIFY(textScroll->value()>0);
        QCOMPARE(pageScroll->value(),pagePosition);
        textScroll->setValue(textScroll->maximum());
        wheel(mirrors->viewport(),-120);
        QCOMPARE(pageScroll->value(),pagePosition);
    }

    void mirrorsUseTheSamePrefixAndFallback(){
        const QUrl original("https://github.com/example/core/releases/download/v1/core.jar");
        const QStringList mirrors{"https://a.example/{url}","https://b.example/cache/"};
        const QString direct=original.toString();
        const QString a="https://a.example/"+direct,b="https://b.example/cache/"+direct;
        QCOMPARE(DownloadSources::urls(original,DownloadSources::fastest,mirrors),QStringList({a,b,direct}));
        QCOMPARE(DownloadSources::urls(original,DownloadSources::official,mirrors),QStringList({direct,a,b}));
        QCOMPARE(DownloadSources::urls(original,DownloadSources::mirrorPrefix+"https://b.example/cache",mirrors),QStringList({b,a,direct}));
        QCOMPARE(DownloadSources::urls(original,DownloadSources::fastest,mirrors,false),QStringList({direct}));
    }
    void frpAccountDialogsOpenAndCancel(){
        MainWindow window(false);window.show();window.showPage(4);
        auto *provider=window.findChild<QComboBox *>("frpProvider");
        auto *connectAccount=window.findChild<QPushButton *>("connectFrpAccount");
        QVERIFY(provider&&connectAccount);
        for(const auto &name:{QStringLiteral("SakuraFRP"),QStringLiteral("OpenFRP")}){
            provider->setCurrentText(name);
            bool opened=false;
            QTimer::singleShot(0,&window,[&]{
                auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if(!dialog)return;
                const auto *credential=dialog->findChild<QLineEdit *>("frpAccountCredential");
                opened=dialog->objectName()=="frpAccountDialog"&&dialog->windowTitle().contains(name)
                    &&credential&&credential->echoMode()==QLineEdit::Password
                    &&dialog->findChild<QPushButton *>("frpAccountOpenLogin");
                dialog->reject();
            });
            connectAccount->click();
            QVERIFY(opened);
            QVERIFY(window.findChild<QLabel *>("frpProviderStatus")->text().contains("未连接"));
        }
    }
    void frpProvidersAndCoreDownloadSourcesAreConfigured(){
        MainWindow window(true);window.showPage(4);window.show();
        auto *provider=window.findChild<QComboBox *>("frpProvider");QVERIFY(provider);QCOMPARE(provider->count(),6);
        QVERIFY(window.findChild<QPushButton *>("visitFrpProvider"));QVERIFY(!window.findChild<QPushButton *>("checkFrpProvider"));QVERIFY(!window.findChild<QPushButton *>("loginFrpProvider"));
        QCOMPARE(provider->itemData(provider->findText("ChmlFrp"),Qt::UserRole+1).toString(),QString("https://panel.chmlfrp.net/login"));
        QCOMPARE(provider->itemData(provider->findText("SakuraFRP"),Qt::UserRole+1).toString(),QString("https://www.natfrp.com/user/login"));
        QCOMPARE(provider->itemData(provider->findText("OpenFRP"),Qt::UserRole+1).toString(),QString("https://console.openfrp.net/login"));
        QCOMPARE(provider->itemData(provider->findText("PassNAT"),Qt::UserRole+1).toString(),QString("https://dashboard.passnat.com/login"));

        const auto officialRows=window.findChildren<QLabel *>("fixedOfficialSource");
        QCOMPARE(officialRows.size(),2);
        QVERIFY(!window.findChild<QComboBox *>("coreMirrorPreset"));
        for(const auto &name:QStringList{"core","update"}){
            auto *source=window.findChild<QComboBox *>(name+"SourcePreference");QVERIFY(source);
            auto *mirrors=window.findChild<QPlainTextEdit *>(name+"MirrorList");QVERIFY(mirrors);
            auto *official=mirrors->parentWidget()->findChild<QLabel *>("fixedOfficialSource");QVERIFY(official);
            QCOMPARE(official->text(),QString("官方源"));
            mirrors->setPlainText("https://example.net/{url}\nhttps://second.example");
            QCOMPARE(source->itemText(0),DownloadSources::fastest);
            QCOMPARE(source->itemText(1),DownloadSources::official);
            QCOMPARE(source->itemText(2),DownloadSources::mirrorPrefix+"https://example.net");
            const auto group=name=="core"?"core":"updates";
            QCOMPARE(QSettings().value(QString(group)+"/mirrors").toStringList(),QStringList({"https://example.net","https://second.example"}));
            mirrors->clear();
            QCOMPARE(source->count(),2);
            QCOMPARE(official->text(),QString("官方源"));
        }
        auto *filters=window.findChild<QListWidget *>("serverCoreFilters");QVERIFY(filters);QVERIFY(window.findChild<QTableWidget *>("serverTable"));QVERIFY(window.styleSheet().contains("QTableWidget#serverTable"));QVERIFY(window.styleSheet().contains("QListWidget#serverCoreFilters::item:selected"));
        window.showPage(8);QVERIFY(window.findChild<QComboBox *>("tunnelProvider"));QVERIFY(window.findChild<QSpinBox *>("tunnelPublicPort"));QVERIFY(window.findChild<QPushButton *>("autoConfigureTunnel"));
    }
    void marketplaceNavigationAndFilters(){
        MainWindow window(true);window.show();window.showPage(9);
        QVERIFY(window.findChild<QLineEdit *>("marketSearchQuery"));
        auto *source=window.findChild<QComboBox *>("marketSource");QVERIFY(source);QCOMPARE(source->count(),3);
        auto *version=window.findChild<QComboBox *>("marketVersion");QVERIFY(version);QVERIFY(version->isEditable());
        auto *server=window.findChild<QComboBox *>("marketServer");QVERIFY(server);QVERIFY(window.findChild<QTreeWidget *>("marketResults"));
        QCOMPARE(version->parentWidget(),server->parentWidget());QTRY_VERIFY(qAbs(version->width()-server->width())<=1);QVERIFY(server->x()>version->x());
        QTemporaryDir temp;QVERIFY(temp.isValid());
        const auto jar=temp.filePath("server.jar");
        QVERIFY(fixtureJar(jar,{{"META-INF/MANIFEST.MF","Main-Class: example.Main\n"}}));
        auto *manager=window.findChild<ServerManager *>();QVERIFY(manager);
        ServerProfile p;p.name="Marketplace fixture";p.core="fabric";p.gameVersion="1.21.11";p.directory=temp.path();
        manager->importServer(p,jar,true);
        const int target=server->findText(p.name+" · "+p.gameVersion);QVERIFY(target>0);
        const auto id=server->itemData(target).toString();
        const auto cleanup=qScopeGuard([&]{manager->removeProfile(id);});
        version->setCurrentText("1.20.1");server->setCurrentIndex(target);
        QCOMPARE(version->currentText(),p.gameVersion+"（此服务器的版本已锁定）");QVERIFY(!version->isEnabled());
        auto *loader=window.findChild<QComboBox *>("marketLoader");QVERIFY(loader);
        QCOMPARE(loader->currentText(),QString("Fabric"));QVERIFY(!loader->isEnabled());
        server->setCurrentIndex(0);
        QCOMPARE(version->currentText(),QString("1.20.1"));QVERIFY(version->isEnabled());
        auto *key=window.findChild<QLineEdit *>("curseForgeApiKey");QVERIFY(key);QVERIFY(!key->isVisible());QVERIFY(window.findChild<QPushButton *>("marketDownloadButton"));
        QCOMPARE(source->currentText(),QString("Modrinth"));auto *model=qobject_cast<QStandardItemModel *>(source->model());QVERIFY(model);
        auto *curse=model->item(source->findText("CurseForge"));QVERIFY(!curse->isEnabled());
        window.showPage(4);QVERIFY(key->isVisible());key->setText("test-fixture");QVERIFY(curse->isEnabled());
        source->setCurrentText("CurseForge");key->clear();QVERIFY(!curse->isEnabled());QCOMPARE(source->currentText(),QString("Modrinth"));
        ServerProfile paper=p;paper.name="Paper fixture";paper.core="paper";paper.directory=temp.filePath("paper");
        manager->importServer(paper,jar,true);
        window.showPage(111);
        auto *serverModel=qobject_cast<QStandardItemModel *>(server->model());QVERIFY(serverModel);
        const int fabric=server->findData(id);QVERIFY(fabric>0);QVERIFY(!serverModel->item(fabric)->isEnabled());
        const int paperRow=server->findText(paper.name+" · "+paper.gameVersion);QVERIFY(paperRow>0);
        const auto paperId=server->itemData(paperRow).toString();
        const auto cleanupPaper=qScopeGuard([&]{manager->removeProfile(paperId);});
        QVERIFY(loader->findText("Bukkit")>0);QVERIFY(loader->findText("Spigot")>0);
        server->setCurrentIndex(paperRow);QCOMPARE(loader->currentText(),QString("Paper"));QVERIFY(!loader->isEnabled());
        QCOMPARE(window.findChild<QComboBox *>("marketSort")->currentData().toString(),QString("downloads"));
        QCOMPARE(window.findChild<QLabel *>("marketStatus")->text(),QString("选择来源、类型与版本后搜索。选择服务器时会锁定其 Minecraft 版本。"));
        QVERIFY(!window.findChild<QPushButton *>("backFromDownloads"));
        QVERIFY(window.findChild<QPushButton *>("navigationBack"));
        auto *search=window.findChild<QPushButton *>("marketSearchButton");QVERIFY(search);QTest::mouseClick(search,Qt::LeftButton);
        QVERIFY(window.findChild<QLabel *>("marketStatus")->text().contains("离线模式"));
    }
    void accentPaletteHasReadableTextAcrossThemes(){
        const QStringList accents={"#66b2ff","#ccffcc","#ff0000","#FFCDF7","#ECE03B"};
        for(const auto &accent:accents)for(bool dark:{false,true}){
            const QString style=Ui::styleSheet(dark,accent);
            QVERIFY2(!style.contains("%1")&&!style.contains("%9")&&!style.contains("%12")&&!style.contains("%13"),qPrintable(accent+" has unresolved style placeholders"));
            QVERIFY(style.contains("QPushButton[primary=\"true\"] { background:"+QColor(accent).name()+"; color:#202124;"));
            QVERIFY(style.contains("selection-color:#202124"));
        }
    }
    void wheelDoesNotChangeComboOrSpinValues(){
        MainWindow window(true);window.show();window.showPage(4);
        auto *combo=window.findChild<QComboBox *>("accentColor");QVERIFY(combo);const int comboBefore=combo->currentIndex();
        QWheelEvent comboWheel(QPointF(10,10),QPointF(10,10),QPoint(),QPoint(0,-120),Qt::NoButton,Qt::NoModifier,Qt::ScrollUpdate,false);
        QApplication::sendEvent(combo,&comboWheel);QCOMPARE(combo->currentIndex(),comboBefore);
        window.showPage(8);auto *port=window.findChild<QSpinBox *>("tunnelPublicPort");QVERIFY(port);const int portBefore=port->value();
        QWheelEvent spinWheel(QPointF(10,10),QPointF(10,10),QPoint(),QPoint(0,-120),Qt::NoButton,Qt::NoModifier,Qt::ScrollUpdate,false);
        QApplication::sendEvent(port,&spinWheel);QCOMPARE(port->value(),portBefore);
    }
    void startupRevealsTheWindowAndAllowsSkipping(){
        QVERIFY(!Ui::brandIcon().isNull());QWidget target;target.resize(600,400);target.move(120,120);
        StartupAnimation startup;QSignalSpy reveal(&startup,&StartupAnimation::revealRequested),finished(&startup,&StartupAnimation::completed);
        connect(&startup,&StartupAnimation::revealRequested,&target,[&](const QPoint &origin){StartupAnimation::revealWindow(&target,origin);});
        startup.start();QVERIFY(startup.isVisible());QVERIFY(!target.isVisible());
        QTRY_COMPARE_WITH_TIMEOUT(reveal.size(),1,2500);QTRY_COMPARE_WITH_TIMEOUT(finished.size(),1,3000);
        QTRY_VERIFY_WITH_TIMEOUT(target.isVisible()&&target.mask().isEmpty(),1000);QCOMPARE(target.windowOpacity(),1.0);QVERIFY(!startup.isVisible());target.hide();
        StartupAnimation skipped;QSignalSpy skipReveal(&skipped,&StartupAnimation::revealRequested),skipDone(&skipped,&StartupAnimation::completed);
        skipped.start();QTest::keyClick(&skipped,Qt::Key_Escape);QCOMPARE(skipReveal.size(),1);QCOMPARE(skipDone.size(),1);QVERIFY(!skipped.isVisible());
    }
    void coreSelectionIsExclusive() {
        MainWindow window(true);window.showPage(1);window.show();
        QPushButton *fabric=nullptr,*forge=nullptr;
        for(auto *b:window.findChildren<QPushButton *>("core")){
            if(b->property("coreId")=="fabric")fabric=b;
            if(b->property("coreId")=="forge")forge=b;
        }
        QVERIFY(fabric);QVERIFY(forge);QVERIFY(fabric->isChecked());
        forge->click();QVERIFY(forge->isChecked());QVERIFY(!fabric->isChecked());
        fabric->click();QVERIFY(!forge->isChecked());QVERIFY(fabric->isChecked());
    }
    void minecraftVersionsAreDropdownChoicesAndCacheTracksTheCore(){
        QSettings settings;settings.setValue("versions/fabric/releases",QStringList{"1.21.4","1.20.1"});
        MainWindow window(true);window.showPage(1);window.show();
        auto *versions=window.findChild<QComboBox *>("versionCombo");QVERIFY(versions);QVERIFY(!versions->isEditable());QVERIFY(!versions->lineEdit());QCOMPARE(versions->count(),2);
        versions->showPopup();QVERIFY(versions->view()->isVisible());QTest::mouseClick(versions->view()->viewport(),Qt::LeftButton,Qt::NoModifier,versions->view()->visualRect(versions->model()->index(1,0)).center());QCOMPARE(versions->currentText(),QString("1.20.1"));
        QPushButton *paper=nullptr,*fabric=nullptr;for(auto *b:window.findChildren<QPushButton *>("core")){if(b->property("coreId")=="paper")paper=b;if(b->property("coreId")=="fabric")fabric=b;}QVERIFY(paper);QVERIFY(fabric);
        paper->click();QCOMPARE(versions->count(),0);fabric->click();QCOMPARE(versions->count(),2);
        auto *manager=window.findChild<ServerManager *>();QVERIFY(manager);manager->versionsReady("fabric",{"26.1","1.21.4"});
        QCOMPARE(versions->itemText(0),QString("26.1"));QCOMPARE(settings.value("versions/fabric/releases").toStringList(),QStringList({"26.1","1.21.4"}));
        settings.remove("versions");
    }
    void droppedJarsAreClassifiedAndClientRequiresExplicitSelection() {
        QTemporaryDir fixtures;QVERIFY(fixtures.isValid());
        QStringList files;
        for(const QString &side:{QString("client"),QString("server"),QString("*")}){
            const QString path=fixtures.filePath(side=="*"?"common.jar":side+".jar");
            archive *zip=archive_write_new();archive_write_set_format_zip(zip);
            QCOMPARE(archive_write_open_filename(zip,QFile::encodeName(path).constData()),ARCHIVE_OK);
            auto *entry=archive_entry_new();archive_entry_set_pathname(entry,"fabric.mod.json");
            const QByteArray json=QString(R"({"schemaVersion":1,"id":"test_%1","version":"1.0","environment":"%2"})").arg(side=="*"?"common":side,side).toUtf8();
            archive_entry_set_filetype(entry,AE_IFREG);archive_entry_set_perm(entry,0644);archive_entry_set_size(entry,json.size());
            QCOMPARE(archive_write_header(zip,entry),ARCHIVE_OK);
            QCOMPARE(archive_write_data(zip,json.constData(),json.size()),json.size());
            archive_entry_free(entry);archive_write_close(zip);archive_write_free(zip);files<<path;
        }
        MainWindow window(true);window.show();
        QMimeData data;QList<QUrl> urls;for(const auto &path:files)urls<<QUrl::fromLocalFile(path);data.setUrls(urls);
        QDragEnterEvent enter(QPoint(300,300),Qt::CopyAction,&data,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&window,&enter);QVERIFY(enter.isAccepted());
        QDropEvent drop(QPointF(300,300),Qt::CopyAction,&data,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&window,&drop);QVERIFY(drop.isAccepted());
        auto *table=window.findChild<QTreeWidget *>("modTable");QVERIFY(table);
        QTRY_COMPARE_WITH_TIMEOUT(table->topLevelItemCount(),3,10000);
        int checked=0,clients=0;
        for(int i=0;i<table->topLevelItemCount();++i){auto *item=table->topLevelItem(i);if(item->text(1).startsWith("仅客户端")){++clients;QVERIFY(item->flags().testFlag(Qt::ItemIsUserCheckable));QCOMPARE(item->checkState(0),Qt::Unchecked);}else if(item->checkState(0)==Qt::Checked)++checked;}
        QCOMPARE(clients,1);QCOMPARE(checked,2);
    }
    void leafVersionRateLimitStaysInlineAndKeepsCachedVersions(){
        QSettings().setValue("versions/leaf/releases",QStringList{"1.21.4","1.20.6"});
        MainWindow window(true);window.showPage(1);window.show();
        auto *manager=window.findChild<ServerManager *>();QVERIFY(manager);
        bool selectedLeaf=false;
        for(auto *core:window.findChildren<QPushButton *>("core"))if(core->property("coreId").toString()=="leaf"){core->click();selectedLeaf=true;break;}
        QVERIFY(selectedLeaf);
        auto *versions=window.findChild<QComboBox *>("versionCombo");QVERIFY(versions);
        QTRY_VERIFY(versions->findText("1.21.4")>=0);
        QVERIFY(QMetaObject::invokeMethod(manager,"versionFetchFailed",Qt::DirectConnection,
                                          Q_ARG(QString,"leaf"),Q_ARG(QString,"HTTP 403")));
        QCoreApplication::processEvents();
        QVERIFY(!QApplication::activeModalWidget());
        auto *hint=window.findChild<QLabel *>("versionHint");QVERIFY(hint);
        QVERIFY(hint->text().contains("HTTP 403"));
        QVERIFY(hint->text().contains("缓存"));
        QSettings().remove("versions/leaf/releases");
    }

    void portStatusUsesRealOccupancyAndAutomaticConfigurationApplies(){
        MainWindow window(true);window.showPage(1);window.show();
        QTcpServer listener;
        QUdpSocket udp;
        QVERIFY(bindFixturePort(listener,udp));
        udp.close();
        window.findChild<QSpinBox *>("serverPort")->setValue(listener.serverPort());
        auto *status=window.findChild<QLabel *>("portStatus");
        QTRY_VERIFY_WITH_TIMEOUT(status->text().contains("端口已被"),5000);
        QVERIFY(status->styleSheet().contains("#b42332")||status->styleSheet().contains("#ff8d97"));
        listener.close();QTRY_COMPARE_WITH_TIMEOUT(status->text(),QString("端口可被使用"),5000);
        QVERIFY(status->styleSheet().contains("#176b46")||status->styleSheet().contains("#6bd69e"));
        auto *versions=window.findChild<QComboBox *>("versionCombo");versions->addItem("1.20.1");versions->setCurrentText("1.20.1");
        QTimer::singleShot(0,&window,[]{if(auto *box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))for(auto *b:box->buttons())if(b->text()=="应用推荐配置")b->click();});
        window.findChild<QPushButton *>("autoConfigButton")->click();
        QVERIFY(window.findChild<QLabel *>("autoAdvice")->text().contains("CPU"));
        QVERIFY(window.findChild<QSpinBox *>("memoryMb")->value()<=2048);
        QVERIFY(window.findChild<QSpinBox *>("viewDistance")->value()<=10);
    }
    void serverListEditingAndForceSkipImportAreReal(){
        QTemporaryDir temp;const auto core=temp.filePath("core.jar");
        QVERIFY(fixtureJar(core,{{"META-INF/MANIFEST.MF","Main-Class: example.Main\n"}}));
        ServerManager manager;ServerProfile p;p.core="custom";p.gameVersion="1.21.4";p.name="服务器1";p.directory=temp.path();
        manager.importServer(p,core,true);QVERIFY(!manager.profiles().isEmpty());p=manager.profiles().last();
        MainWindow window(true);window.show();
        auto *edit=window.findChild<QPushButton *>("editServer");QVERIFY(edit);edit->click();
        window.findChild<QLineEdit *>("serverName")->setText("服务器2");window.findChild<QCheckBox *>("onlineMode")->setChecked(false);
        window.findChild<QPushButton *>("saveServerButton")->click();
        {ServerManager saved;QCOMPARE(saved.profiles().last().name,QString("服务器2"));QVERIFY(!saved.profiles().last().onlineMode);}
        const auto plugin=temp.filePath("paper.jar"),client=temp.filePath("client.jar");
        QVERIFY(fixtureJar(plugin,{{"paper-plugin.yml","name: PaperOnly\nversion: 1\nmain: example.Main\n"}}));
        QVERIFY(fixtureJar(client,{{"fabric.mod.json",R"({"schemaVersion":1,"id":"client","version":"1","environment":"client"})"}}));
        dropFiles(window,{plugin,client});auto *table=window.findChild<QTreeWidget *>("modTable");
        QTRY_COMPARE_WITH_TIMEOUT(table->topLevelItemCount(),2,5000);
        QPushButton *import=nullptr;for(auto *b:window.findChildren<QPushButton *>())if(b->text()=="导入已勾选的文件")import=b;QVERIFY(import);
        for(int i=0;i<2;++i)table->topLevelItem(i)->setCheckState(0,Qt::Checked);
        int dialogs=0;bool force=false;QTimer respond;
        connect(&respond,&QTimer::timeout,&window,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());if(!dialog||dialog->objectName()!="compatibilityDialog")return;auto *skip=dialog->findChild<QPushButton *>("skipExtension");auto *use=dialog->findChild<QPushButton *>("forceExtension");QVERIFY(skip);QVERIFY(use);QVERIFY(skip->isDefault());QVERIFY(use->styleSheet().contains("background:"));++dialogs;(force?use:skip)->click();});respond.start(10);
        import->click();QTRY_COMPARE_WITH_TIMEOUT(dialogs,2,5000);QTRY_VERIFY_WITH_TIMEOUT(import->isEnabled(),5000);
        QVERIFY(!QFileInfo::exists(p.directory+"/plugins/paper.jar"));QVERIFY(!QFileInfo::exists(p.directory+"/mods/client.jar"));
        force=true;import->click();QTRY_COMPARE_WITH_TIMEOUT(dialogs,4,5000);QTRY_VERIFY_WITH_TIMEOUT(import->isEnabled(),5000);respond.stop();
        QVERIFY(QFileInfo::exists(p.directory+"/plugins/paper.jar"));QVERIFY(QFileInfo::exists(p.directory+"/mods/client.jar"));
        QVERIFY(QFileInfo::exists(plugin));QVERIFY(QFileInfo::exists(client));
        window.showPage(0);auto *remove=window.findChild<QPushButton *>("deleteServer");QVERIFY(remove);
        QTimer::singleShot(0,&window,[]{if(auto *box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))for(auto *b:box->buttons())if(b->text()=="删除列表项")b->click();});remove->click();
        {ServerManager saved;QVERIFY(saved.profiles().isEmpty());}QVERIFY(QFileInfo::exists(p.directory+"/server.jar"));
    }
    void skippingAPluginRechecksItsSelectedDependents(){
        QTemporaryDir temp;const auto core=temp.filePath("core.jar");
        QVERIFY(fixtureJar(core,{{"META-INF/MANIFEST.MF","Main-Class: io.papermc.paperclip.Main\n"}}));
        ServerManager manager;ServerProfile p;p.core="custom";p.gameVersion="1.21.4";p.name="依赖检查";p.directory=temp.path();manager.importServer(p,core,true);p=manager.profiles().last();
        const auto base=temp.filePath("base.jar"),dependent=temp.filePath("dependent.jar");
        QVERIFY(fixtureJar(base,{{"plugin.yml","name: Base\nversion: 1\nmain: example.Base\napi-version: '26.1'\n"}}));
        QVERIFY(fixtureJar(dependent,{{"plugin.yml","name: Dependent\nversion: 1\nmain: example.Dependent\ndepend: [Base]\n"}}));
        MainWindow window(true);window.show();dropFiles(window,{base,dependent});auto *table=window.findChild<QTreeWidget *>("modTable");QTRY_COMPARE_WITH_TIMEOUT(table->topLevelItemCount(),2,5000);
        for(int i=0;i<2;++i)table->topLevelItem(i)->setCheckState(0,Qt::Checked);
        int dialogs=0;bool sawMissing=false;QTimer respond;
        connect(&respond,&QTimer::timeout,&window,[&]{auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());if(!dialog||dialog->objectName()!="compatibilityDialog")return;for(auto *label:dialog->findChildren<QLabel *>())sawMissing|=label->text().contains("缺少前置插件：Base");++dialogs;dialog->findChild<QPushButton *>("skipExtension")->click();});respond.start(10);
        QPushButton *import=nullptr;for(auto *b:window.findChildren<QPushButton *>())if(b->text()=="导入已勾选的文件")import=b;QVERIFY(import);import->click();
        QTRY_COMPARE_WITH_TIMEOUT(dialogs,2,5000);QTRY_VERIFY_WITH_TIMEOUT(import->isEnabled(),5000);respond.stop();QVERIFY(sawMissing);
        QVERIFY(!QFileInfo::exists(p.directory+"/plugins/dependent.jar"));QVERIFY(manager.removeProfile(p.id));
    }
    void cleanupTestCase(){const auto path=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);QVERIFY(path.contains("ui-"));QDir(path).removeRecursively();}
};

int main(int argc,char **argv){
    if(argc>1&&QByteArray(argv[1])=="-Xms512M"){
        for(std::string command;std::getline(std::cin,command);){
            if(command=="help")std::cout<<"[12:00:00 INFO]: /world:save [name]\n[12:00:00] [Server thread/INFO]: /world:reset\n"<<std::flush;
            if(command=="stop")break;
        }
        return 0;
    }
    QApplication app(argc,argv);QStandardPaths::setTestModeEnabled(true);
    QFontDatabase::addApplicationFont(":/assets/fonts/NotoSans.ttf");QFontDatabase::addApplicationFont(":/assets/fonts/NotoSansSC-VF.ttf");
    QFontDatabase::addApplicationFont(":/assets/fonts/SourceHanSansCN-VF.ttf");
    app.setOrganizationName("LetsPlayMC-ui-tests");app.setApplicationName("ui-"+QString::number(app.applicationPid()));
    QTemporaryDir settings;QSettings::setDefaultFormat(QSettings::IniFormat);QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,settings.path());
    app.setStyle("Fusion");UiTests tests;return QTest::qExec(&tests,argc,argv);
}
#include "ui_tests.moc"
#include <QListWidget>
#include <QTableWidget>
