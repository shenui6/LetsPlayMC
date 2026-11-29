#include "mainwindow.h"
#include "startupanimation.h"
#include "brandlogo.h"
#include <QApplication>
#include <QFontDatabase>
#include <QRawFont>
#include <QTimer>
#include <QButtonGroup>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QPushButton>
#include <QSettings>
#include <QSignalSpy>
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
#include <QTcpServer>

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
    void navigationAndThemes() {
        MainWindow window(true);
        window.show();
        auto *dark=window.findChild<QPushButton *>("darkTheme");
        auto *light=window.findChild<QPushButton *>("lightTheme");
        QVERIFY(dark); QVERIFY(light);
        window.showPage(4);
        QTest::mouseClick(dark,Qt::LeftButton);
        QVERIFY(dark->property("primary").toBool());
        QVERIFY(!light->property("primary").toBool());
        QCOMPARE(QSettings().value("ui/dark").toBool(),true);
        QTest::mouseClick(light,Qt::LeftButton);
        QVERIFY(!QSettings().value("ui/dark").toBool());
        QVERIFY(window.windowFlags().testFlag(Qt::FramelessWindowHint));
        QVERIFY(window.testAttribute(Qt::WA_TranslucentBackground));
        for(auto *label:window.findChildren<QLabel *>())QVERIFY(!label->text().contains("NATIVE"));
        QCOMPARE(window.findChild<QLabel *>("appVersion")->text(),QString("v%1  ·  by shenshui6").arg(QStringLiteral(LETSPLAYMC_VERSION)));
        QVERIFY(window.findChild<QLabel *>("aboutVersion")->text().endsWith(QStringLiteral(LETSPLAYMC_VERSION)));
        const auto font=QRawFont::fromFont(window.findChild<QLabel *>("heading")->font(),QFontDatabase::SimplifiedChinese);
        QCOMPARE(font.familyName(),QString("Noto Sans SC"));
        for(int page=0;page<6;++page)window.showPage(page);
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
        for(int i=0;i<table->topLevelItemCount();++i){auto *item=table->topLevelItem(i);if(item->text(1)=="仅客户端"){++clients;QVERIFY(item->flags().testFlag(Qt::ItemIsUserCheckable));QCOMPARE(item->checkState(0),Qt::Unchecked);}else if(item->checkState(0)==Qt::Checked)++checked;}
        QCOMPARE(clients,1);QCOMPARE(checked,2);
    }
    void portStatusUsesRealOccupancyAndAutomaticConfigurationApplies(){
        MainWindow window(true);window.showPage(1);window.show();
        QTcpServer listener;QVERIFY(listener.listen(QHostAddress::AnyIPv4,0));
        window.findChild<QSpinBox *>("serverPort")->setValue(listener.serverPort());
        auto *status=window.findChild<QLabel *>("portStatus");
        QTRY_VERIFY_WITH_TIMEOUT(status->text().contains("端口已被"),5000);
        QVERIFY(status->styleSheet().contains("#e06b76"));
        listener.close();QTRY_COMPARE_WITH_TIMEOUT(status->text(),QString("端口可被使用"),5000);
        QVERIFY(status->styleSheet().contains("#35a376"));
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
    QApplication app(argc,argv);QStandardPaths::setTestModeEnabled(true);
    QFontDatabase::addApplicationFont(":/assets/fonts/NotoSans.ttf");QFontDatabase::addApplicationFont(":/assets/fonts/NotoSansSC-VF.ttf");
    app.setOrganizationName("LetsPlayMC-ui-tests");app.setApplicationName("ui-"+QString::number(app.applicationPid()));
    QTemporaryDir settings;QSettings::setDefaultFormat(QSettings::IniFormat);QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,settings.path());
    app.setStyle("Fusion");UiTests tests;return QTest::qExec(&tests,argc,argv);
}
#include "ui_tests.moc"
