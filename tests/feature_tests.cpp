#include "portinspector.h"
#include "javadiscovery.h"
#include "autoconfig.h"
#include "jarinspection.h"
#include "extensioncheck.h"
#include "serverquery.h"
#include "frptunnel.h"
#include "updater.h"
#include <QtTest>
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUdpSocket>
#include <QNetworkDatagram>
#include <QJsonArray>
#include <QBuffer>
#include <QtEndian>
#include <archive.h>
#include <archive_entry.h>
#include <iostream>

static bool jar(const QString &path,const QMap<QString,QByteArray> &entries){archive *a=archive_write_new();archive_write_set_format_zip(a);if(archive_write_open_filename_w(a,path.toStdWString().c_str())!=ARCHIVE_OK){archive_write_free(a);return false;}bool ok=true;for(auto it=entries.begin();it!=entries.end();++it){auto *e=archive_entry_new();archive_entry_set_pathname_utf8(e,it.key().toUtf8().constData());archive_entry_set_filetype(e,AE_IFREG);archive_entry_set_perm(e,0644);archive_entry_set_size(e,it.value().size());ok&=archive_write_header(a,e)==ARCHIVE_OK;ok&=archive_write_data(a,it.value().constData(),it.value().size())==it.value().size();archive_entry_free(e);}ok&=archive_write_close(a)==ARCHIVE_OK;archive_write_free(a);return ok;}

class FeatureTests:public QObject {
    Q_OBJECT
private slots:
    void initTestCase(){QStandardPaths::setTestModeEnabled(true);qRegisterMetaType<ServerStatus>();}
    void updateVersionsFollowReleasePrecedence(){
        QVERIFY(Updater::compareVersions("v1.2.3", "v1.2.3-dev.20261212")>0);
        QVERIFY(Updater::compareVersions("v1.2.4-dev.2", "v1.2.3")>0);
        QVERIFY(Updater::compareVersions("v1.2.4-dev.10", "v1.2.4-dev.2")>0);
        QCOMPARE(Updater::compareVersions("v1.2.3+local", "1.2.3+official"),0);
    }
    void frpUsesRemoteNodeRules(){
        QJsonObject node{{"id",42},{"status",200},{"group","normal;vip"},{"needRealname",true},
                         {"allowPort","(50000, 60000)"},{"protocolSupport",QJsonObject{{"tcp",true}}}};
        QJsonObject account{{"group","normal"},{"realname",true}};
        const auto rules=Frp::openNode(node,account);
        QVERIFY(rules.usable);QVERIFY(rules.restricted);QCOMPARE(rules.firstPort,50000);QCOMPARE(rules.lastPort,60000);
        account["realname"]=false;QVERIFY(!Frp::openNode(node,account).usable);
        account["realname"]=true;account["group"]="unlisted";QVERIFY(!Frp::openNode(node,account).usable);
        account["group"]="vip";node["allowPort"]="(0, 65536)";QVERIFY(!Frp::openNode(node,account).usable);
        QJsonObject sakura{{"id",8},{"name","game"},{"vip",1},{"flag",(1<<2)|(1<<11)}};
        QJsonObject user{{"group",QJsonObject{{"level",1}}}};
        QVERIFY(Frp::sakuraGameNode(sakura,user));sakura["vip"]=2;QVERIFY(!Frp::sakuraGameNode(sakura,user));
        sakura["vip"]=1;sakura["flag"]=(1<<2);QVERIFY(!Frp::sakuraGameNode(sakura,user));
        sakura["name"]="多线游戏";QVERIFY(Frp::sakuraGameNode(sakura,user));
    }
    void frpReadsServiceProviderExports(){
        QTemporaryDir directory;QVERIFY(directory.isValid());
        const QList<QPair<QString,QByteArray>> samples{
            {"legacy.ini","[common]\nserver_addr = node.test\n[mc]\ntype = tcp\nlocal_port = 25565\nremote_port = 50000\n"},
            {"modern.toml","serverAddr = 'node.test'\n[[proxies]]\nname = 'mc'\ntype = 'tcp'\nlocalPort = 25565\nremotePort = 50000\n"},
            {"modern.yaml","serverAddr: node.test\nproxies:\n  - {name: mc, type: tcp, localPort: 25565, remotePort: 50000}\n"},
            {"modern.json",R"({"serverAddr":"node.test","proxies":[{"name":"mc","type":"tcp","localPort":25565,"remotePort":50000}]})"}};
        for(const auto &[name,text]:samples){
            QFile file(directory.filePath(name));QVERIFY(file.open(QIODevice::WriteOnly));QCOMPARE(file.write(text),text.size());file.close();
            QByteArray fingerprint;const auto result=Frp::loadConfig(file.fileName(),&fingerprint);
            QVERIFY2(result.valid(),qPrintable(name));QVERIFY(result.matches(25565));QVERIFY(!result.matches(25566));
            QCOMPARE(result.publicPort,50000);QCOMPARE(result.publicHost,QString("node.test"));QCOMPARE(fingerprint.size(),32);
        }
        QFile invalid(directory.filePath("multiple.ini"));QVERIFY(invalid.open(QIODevice::WriteOnly));invalid.write(samples.front().second+"[second]\ntype = udp\nlocal_port = 25566\n");invalid.close();
        QVERIFY(!Frp::loadConfig(invalid.fileName()).valid());
    }
    void realPortOccupancyIdentifiesTheProcess(){QTcpServer listener;QVERIFY(listener.listen(QHostAddress::AnyIPv4,0));const auto port=listener.serverPort();const auto busy=PortInspector::check(port);QCOMPARE(busy.state,PortStatus::Occupied);QVERIFY(busy.message.contains("端口已被"));QVERIFY2(busy.owner.contains(QString::number(QCoreApplication::applicationPid())),qPrintable(busy.owner));listener.close();const auto free=PortInspector::check(port);QCOMPARE(free.state,PortStatus::Available);QCOMPARE(free.message,QString("端口可被使用"));}
    void javaIsExecutedAndArchitectureValidated(){const auto runtime=JavaDiscovery::inspect(QCoreApplication::applicationFilePath(),"fixture");QCOMPARE(runtime.major,21);QCOMPARE(runtime.version,QString("21.0.5"));QVERIFY(runtime.is64Bit);QCOMPARE(runtime.architecture,QString("amd64"));QCOMPARE(runtime.vendor,QString("Fixture Vendor"));QVERIFY(!runtime.path.isEmpty());QVERIFY(JavaDiscovery::inspect("/this/runtime/does/not/exist").path.isEmpty());}
    void queryUdpPortMustAlsoBeAvailable(){QUdpSocket listener;QVERIFY(listener.bind(QHostAddress::AnyIPv4,0,QUdpSocket::DontShareAddress));const auto port=listener.localPort();const auto busy=PortInspector::check(port);QCOMPARE(busy.state,PortStatus::Occupied);QVERIFY(busy.owner.contains(QString::number(QCoreApplication::applicationPid())));listener.close();QCOMPARE(PortInspector::check(port).state,PortStatus::Available);}
    void javaRecommendationsRespectLegacyForge(){JavaRuntime eight;eight.major=8;eight.path="java8";eight.is64Bit=true;JavaRuntime j17=eight;j17.major=17;j17.path="java17";JavaRuntime j21=eight;j21.major=21;j21.path="java21";QCOMPARE(JavaDiscovery::recommend({j21,j17,eight},"1.12.2","forge").path,QString("java8"));QCOMPARE(JavaDiscovery::recommend({j21,j17,eight},"1.20.1","fabric").path,QString("java17"));QCOMPARE(JavaDiscovery::recommend({j21,j17,eight},"1.21.4","paper").path,QString("java21"));QCOMPARE(JavaDiscovery::requiredMajor("26.3"),25);}
    void automaticConfigurationReservesSystemMemory(){HardwareInfo h{16384,12000,8};const auto normal=AutoConfig::recommend(h,"paper","1.21.4");const auto modded=AutoConfig::recommend(h,"forge","1.20.1",100);QVERIFY(modded.memoryMb>normal.memoryMb);QVERIFY(modded.memoryMb<=h.availableMb-4096);QVERIFY(modded.memoryMb<=h.totalMb*60/100);const auto small=AutoConfig::recommend({4096,1800,2},"forge","1.20.1",100);QVERIFY(small.constrained);QVERIFY(small.memoryMb<=1024);QVERIFY(small.maxPlayers<=normal.maxPlayers);QVERIFY(!normal.explanation.isEmpty());const auto actual=AutoConfig::hardware();QVERIFY(actual.threads>0);QVERIFY(actual.totalMb>0);QVERIFY(actual.availableMb>0);}
    void uploadedCoresAndPluginApiHierarchy(){QTemporaryDir temp;const auto core=temp.filePath("自定义核心.jar");QVERIFY(jar(core,{{"META-INF/MANIFEST.MF","Manifest-Version: 1.0\nMain-Class: io.papermc.paperclip.Main\n"}}));const auto caps=JarInspection::core(core);QVERIFY(caps.valid);QCOMPARE(caps.pluginApi,QString("paper"));const auto installer=temp.filePath("installer.jar");QVERIFY(jar(installer,{{"META-INF/MANIFEST.MF","Main-Class: Installer\n"},{"install_profile.json","{}"}}));QVERIFY(!JarInspection::core(installer).valid);
        const auto plugin=temp.filePath("plugin.jar");QVERIFY(jar(plugin,{{"plugin.yml","name: TestPlugin\nversion: '1.0'\nmain: example.Main\napi-version: '1.21'\ndepend: [Vault]\n"},{"example/Main.class","constant pool io/papermc/paper/event/Test"}}));const auto m=ModScanner::scan(plugin);QCOMPARE(m.side,ModSide::Plugin);QCOMPARE(m.pluginApi,QString("paper"));QVERIFY(m.dependencies.contains("Vault"));ServerProfile p;p.core="custom";p.pluginApi="spigot";p.gameVersion="1.21.4";QVERIFY(!ExtensionCheck::check(m,p,{"Vault"}).compatible);p.pluginApi="paper";QVERIFY(ExtensionCheck::check(m,p,{"Vault"}).compatible);QVERIFY(!ExtensionCheck::check(m,p).compatible);p.pluginApi.clear();QVERIFY(ExtensionCheck::check(m,p).warning.contains("貌似不支持使用插件"));
    }
    void metadataVersionAndModMismatchesProduceForceableWarnings(){ModInfo m;m.side=ModSide::Client;m.loader="Fabric";ServerProfile p;p.core="vanilla";auto result=ExtensionCheck::check(m,p);QVERIFY(!result.compatible);QVERIFY(result.forceAllowed);QVERIFY(result.warning.contains("貌似不支持使用 Mod"));m.side=ModSide::Invalid;QVERIFY(!ExtensionCheck::check(m,p).forceAllowed);m.side=ModSide::Plugin;m.pluginApi="bukkit";m.apiVersion="1.21.4";p.pluginApi="paper";p.gameVersion="1.20.1";QVERIFY(ExtensionCheck::check(m,p).warning.contains("api-version"));}
    void editDeleteAndLogoUseActualPersistedFiles(){QTemporaryDir temp;const auto input=temp.filePath("core.jar");QVERIFY(jar(input,{{"META-INF/MANIFEST.MF","Main-Class: example.Main\n"}}));QImage image(300,180,QImage::Format_ARGB32);image.fill(Qt::red);const auto logo=temp.filePath("logo.png");QVERIFY(image.save(logo));ServerManager manager;QSignalSpy errors(&manager,&ServerManager::errorOccurred);ServerProfile p;p.name="服务器1";p.core="custom";p.gameVersion="1.21.4";p.directory=temp.path();p.iconPath=logo;p.onlineMode=false;p.viewDistance=7;p.simulationDistance=4;QSignalSpy installed(&manager,&ServerManager::installFinished);manager.importServer(p,input,true);QCOMPARE(installed.size(),1);QVERIFY(installed[0][1].toBool());p=manager.profiles().last();QImage saved(p.directory+"/server-icon.png");QCOMPARE(saved.size(),QSize(64,64));QFile properties(p.directory+"/server.properties");QVERIFY(properties.open(QIODevice::ReadOnly));auto bytes=properties.readAll();QVERIFY(bytes.contains("online-mode=false"));QVERIFY(bytes.contains("enable-query=true"));properties.close();QVERIFY(properties.open(QIODevice::Append));properties.write("\nlevel-name=keep-this-world\n");properties.close();p.name="服务器2";p.memoryMb=3072;p.onlineMode=true;p.viewDistance=9;QVERIFY2(manager.updateProfile(p),errors.isEmpty()?"no backend error":qPrintable(errors.last()[0].toString()));QVERIFY(properties.open(QIODevice::ReadOnly));bytes=properties.readAll();QVERIFY(bytes.contains("online-mode=true"));QVERIFY(bytes.contains("view-distance=9"));QVERIFY(bytes.contains("level-name=keep-this-world"));properties.close();{ServerManager reloaded;const auto savedProfile=reloaded.profiles().last();QCOMPARE(savedProfile.name,QString("服务器2"));QVERIFY(savedProfile.onlineMode);QCOMPARE(savedProfile.memoryMb,3072);}QVERIFY(manager.removeProfile(p.id));QVERIFY(QFileInfo::exists(p.directory+"/server.jar"));}
    void realTcpStatusAndUdpFullPlayerProtocol(){QTcpServer tcp;QVERIFY(tcp.listen(QHostAddress::LocalHost,0));QUdpSocket udp;QVERIFY(udp.bind(QHostAddress::LocalHost,tcp.serverPort()));QImage icon(64,64,QImage::Format_ARGB32);icon.fill(Qt::green);QByteArray png;QBuffer buffer(&png);buffer.open(QIODevice::WriteOnly);QVERIFY(icon.save(&buffer,"PNG"));
        const QJsonObject status{{"description",QJsonObject{{"text","Real "},{"extra",QJsonArray{QJsonObject{{"text","MOTD"}}}}}},{"version",QJsonObject{{"name","Fixture Paper"}}},{"players",QJsonObject{{"online",2},{"max",20},{"sample",QJsonArray{QJsonObject{{"name","SampleOnly"}}}}}},{"favicon","data:image/png;base64,"+QString::fromLatin1(png.toBase64())}};
        connect(&tcp,&QTcpServer::newConnection,this,[&]{auto *client=tcp.nextPendingConnection();connect(client,&QTcpSocket::readyRead,client,[client,status]{client->readAll();const auto json=QJsonDocument(status).toJson(QJsonDocument::Compact);const QByteArray body=ServerQuery::varInt(0)+ServerQuery::varInt(json.size())+json;const auto reply=ServerQuery::varInt(body.size())+body;client->write(reply.left(3));QTimer::singleShot(25,client,[client,reply]{client->write(reply.mid(3));});});connect(client,&QTcpSocket::disconnected,client,&QObject::deleteLater);});
        connect(&udp,&QUdpSocket::readyRead,this,[&]{while(udp.hasPendingDatagrams()){const auto d=udp.receiveDatagram();const auto b=d.data();if(b.size()<7)continue;const auto session=b.mid(3,4);if(quint8(b[2])==9)udp.writeDatagram(QByteArray("\x09",1)+session+QByteArray("12345\0",6),d.senderAddress(),d.senderPort());else {QByteArray reply(1,'\0');reply+=session;reply+=QByteArray("splitnum\0\x80\0",11);reply+=QByteArrayLiteral("hostname\0Real MOTD\0plugins\0Paper: Vault\0\0");reply+=QByteArray("\x01player_\0\0Alice\0Bob\0\0",21);udp.writeDatagram(reply,d.senderAddress(),d.senderPort());}}});
        ServerQuery query;QSignalSpy completed(&query,&ServerQuery::finished);query.query("127.0.0.1",tcp.serverPort());QTRY_COMPARE_WITH_TIMEOUT(completed.size(),1,5000);const auto result=qvariant_cast<ServerStatus>(completed[0][0]);QVERIFY(result.online);QCOMPARE(result.motd,QString("Real MOTD"));QVERIFY(result.completePlayers);QCOMPARE(result.players,QStringList({"Alice","Bob"}));QCOMPARE(result.iconPng,png);QCOMPARE(result.playerSource,QString("UDP Query 完整名单"));
    }
    void cleanupTestCase(){const auto path=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);QVERIFY(path.contains("feature-tests-"));QDir(path).removeRecursively();}
};
int main(int argc,char **argv){if(argc>1&&QByteArray(argv[1])=="-XshowSettings:properties"){std::cout<<"    java.version = 21.0.5\n    java.vendor = Fixture Vendor\n    os.arch = amd64\n    sun.arch.data.model = 64\nopenjdk version \"21.0.5\"\n";return 0;}QCoreApplication app(argc,argv);app.setOrganizationName("LetsPlayMC-tests");app.setApplicationName("feature-tests-"+QString::number(app.applicationPid()));FeatureTests tests;return QTest::qExec(&tests,argc,argv);}
#include "feature_tests.moc"
