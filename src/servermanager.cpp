#include "servermanager.h"
#include "corecatalog.h"
#include "jarinspection.h"
#include "portinspector.h"
#include <QImageReader>

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSaveFile>
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#include "javadiscovery.h"
#include "modscanner.h"
#include <QStandardPaths>
#include <QTimer>
#include <QSettings>
#include <QElapsedTimer>
#include <QUuid>
#include <QVersionNumber>
#include <QXmlStreamReader>
#include <QtConcurrent/QtConcurrentRun>
#include <archive.h>
#include <archive_entry.h>
#include <algorithm>
#include <memory>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {
const QUrl manifestUrl("https://piston-meta.mojang.com/mc/game/version_manifest_v2.json");
const QString forgePromos("https://files.minecraftforge.net/net/minecraftforge/forge/promotions_slim.json");
const QString forgeMetadata("https://files.minecraftforge.net/net/minecraftforge/forge/maven-metadata.json");
const QString neoMetadata("https://maven.neoforged.net/releases/net/neoforged/neoforge/maven-metadata.xml");
const QString leafReleases("https://api.github.com/repos/Winds-Studio/Leaf/releases?per_page=100");

QNetworkRequest request(const QUrl &url) {
    QNetworkRequest r(url);
    r.setHeader(QNetworkRequest::UserAgentHeader, "LetsPlayMC/" LETSPLAYMC_VERSION " (shenshui6; open-source Minecraft server manager)");
    r.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    r.setTransferTimeout(45000);
    return r;
}
void hideConsole(QProcess *process) {
#ifdef Q_OS_WIN
    process->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) {
        args->flags |= CREATE_NO_WINDOW;
    });
#else
    Q_UNUSED(process);
#endif
}
QStringList sortedVersions(QStringList values) {
    values.removeDuplicates();
    std::stable_sort(values.begin(), values.end(), [](const QString &a, const QString &b) {
        return QVersionNumber::compare(QVersionNumber::fromString(a), QVersionNumber::fromString(b)) > 0;
    });
    return values;
}
QStringList xmlVersions(const QByteArray &data) {
    QXmlStreamReader xml(data);
    QStringList result;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement() && xml.name() == QLatin1String("version")) result << xml.readElementText();
    }
    return result;
}
QString propertyValue(QString text) {
    QString result;
    for (QChar c : text) {
        if (c == '\n' || c == '\r') result += ' ';
        else if (c == '\\') result += "\\\\";
        else if (c.unicode() > 126 || c.unicode() < 32)
            result += QString("\\u%1").arg(static_cast<unsigned int>(c.unicode()), 4, 16, QLatin1Char('0'));
        else result += c;
    }
    return result;
}
bool writeJson(const QString &path, const QJsonDocument &doc) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    const auto bytes = doc.toJson(QJsonDocument::Indented);
    return file.write(bytes) == bytes.size() && file.commit();
}
QString launchArgumentsPath(const QString &directory) {
#ifdef Q_OS_WIN
    const QString suffix = "win_args.txt";
#else
    const QString suffix = "unix_args.txt";
#endif
    QDirIterator files(directory + "/libraries", {suffix}, QDir::Files, QDirIterator::Subdirectories);
    QString found;
    while (files.hasNext()) {
        QString path = files.next();
        if (!files.fileInfo().isSymLink()) found = QDir(directory).relativeFilePath(path);
    }
    return found;
}
QString legacyForgeJar(const QString &directory) {
    const auto files = QDir(directory).entryList({"forge-*.jar", "minecraftforge-*.jar", "neoforge-*.jar"}, QDir::Files);
    for (const auto &file : files)
        if (!file.contains("installer") && !file.contains("sources") && !file.contains("universal")) return file;
    for (const auto &file : files)
        if (file.contains("universal")) return file;
    return {};
}
JavaRuntime automaticJava(ServerProfile profile,int minimum){
    const QDir mods(QDir(profile.directory).filePath("mods"));
    QStringList jars;
    for(const auto &entry:mods.entryInfoList({"*.jar"},QDir::Files|QDir::NoSymLinks))jars<<entry.absoluteFilePath();
    minimum=qMax(minimum,ModScanner::minimumJava(ModScanner::scanFiles(jars)));
    const auto loader=profile.modLoader.isEmpty()?profile.core:profile.modLoader;
    const auto current=JavaDiscovery::inspect(profile.javaPath);
    auto runtimes=QList<JavaRuntime>{current};
    const auto chosen=JavaDiscovery::recommend(runtimes,profile.gameVersion,loader,minimum);
    if(!chosen.path.isEmpty()&&chosen.major==qMax(JavaDiscovery::requiredMajor(profile.gameVersion),minimum)&&chosen.is64Bit)return chosen;
    runtimes+=JavaDiscovery::discover({profile.directory});
    return JavaDiscovery::recommend(runtimes,profile.gameVersion,loader,minimum);
}
}

ServerManager::ServerManager(QObject *parent) : QObject(parent), m_network(this) { load(); }
QList<ServerProfile> ServerManager::profiles() const { return m_profiles; }
bool ServerManager::isRunning(const QString &id) const {
    auto *p = m_processes.value(id, nullptr);
    return p && p->state() != QProcess::NotRunning;
}
bool ServerManager::busy() const { return m_busy; }
QString ServerManager::dataDirectory() const {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}
void ServerManager::setBusy(bool value) {
    if (m_busy == value) return;
    m_busy = value;
    emit busyChanged(value);
}
ServerProfile *ServerManager::find(const QString &id) {
    for (auto &p : m_profiles) if (p.id == id) return &p;
    return nullptr;
}
void ServerManager::load() {
    QFile file(dataDirectory() + "/servers.json");
    if (!file.open(QIODevice::ReadOnly)) return;
    const auto doc = QJsonDocument::fromJson(file.readAll());
    for (const auto &value : doc.array()) {
        const auto o = value.toObject();
        ServerProfile p;
        p.id = o["id"].toString(); p.name = o["name"].toString();
        p.gameVersion = o["gameVersion"].toString(); p.core = o["core"].toString();
        p.createdAt = o["createdAt"].toString();
        if (p.createdAt.isEmpty()) p.createdAt = QFileInfo(o["directory"].toString()).birthTime().toUTC().toString(Qt::ISODate);
        p.directory = o["directory"].toString(); p.javaPath = o["javaPath"].toString("java");
        p.javaAutomatic = o["javaAutomatic"].toBool();
        p.motd = o["motd"].toString("A Minecraft server");
        p.memoryMb = qBound(512, o["memoryMb"].toInt(4096), 131072);
        p.port = qBound(1, o["port"].toInt(25565), 65535);
        p.maxPlayers = qBound(1, o["maxPlayers"].toInt(20), 10000);
        p.installed = o["installed"].toBool(); p.onlineMode = o["onlineMode"].toBool(true);
        const auto known=JarInspection::knownCore(p.core);
        p.pluginApi=o["pluginApi"].toString(known.pluginApi);p.modLoader=o["modLoader"].toString(known.modLoader);p.coreEvidence=o["coreEvidence"].toString();
        p.iconPath=o["iconPath"].toString();p.viewDistance=qBound(2,o["viewDistance"].toInt(8),32);p.simulationDistance=qBound(2,o["simulationDistance"].toInt(6),32);
        if (p.id.isEmpty() || p.directory.isEmpty() || !QDir::isAbsolutePath(p.directory)) continue;
        m_profiles << p;
        QFile launch(p.directory + "/letsplaymc-launch.json");
        if (launch.open(QIODevice::ReadOnly)) m_launch[p.id] = QJsonDocument::fromJson(launch.readAll()).object();
    }
}
bool ServerManager::save() {
    if (!QDir().mkpath(dataDirectory())) { emit errorOccurred("无法创建应用数据目录。"); return false; }
    QJsonArray list;
    for (const auto &p : m_profiles) {
        list << QJsonObject{{"id",p.id},{"name",p.name},{"gameVersion",p.gameVersion},{"core",p.core},{"createdAt",p.createdAt},
            {"directory",p.directory},{"javaPath",p.javaPath},{"javaAutomatic",p.javaAutomatic},{"memoryMb",p.memoryMb}, {"port",p.port},
            {"maxPlayers",p.maxPlayers},{"motd",p.motd},{"installed",p.installed},{"onlineMode",p.onlineMode},
            {"pluginApi",p.pluginApi},{"modLoader",p.modLoader},{"coreEvidence",p.coreEvidence},{"iconPath",p.iconPath},
            {"viewDistance",p.viewDistance},{"simulationDistance",p.simulationDistance}};
    }
    if (!writeJson(dataDirectory()+"/servers.json", QJsonDocument(list))) {
        emit errorOccurred("保存服务端配置失败，请检查目录权限与磁盘空间。"); return false;
    }
    return true;
}

void ServerManager::json(const QUrl &url, JsonCallback callback) {
    if (url.scheme() != "https" || url.host().isEmpty()) { callback({}, "拒绝非 HTTPS 元数据地址。"); return; }
    auto *reply = m_network.get(request(url));
    auto data = std::make_shared<QByteArray>();
    connect(reply, &QIODevice::readyRead, this, [reply, data] {
        data->append(reply->readAll());
        if (data->size() > 16 * 1024 * 1024) reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [reply, data, callback] {
        data->append(reply->readAll());
        const auto error = reply->error();
        const auto statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto description = reply->errorString();
        reply->deleteLater();
        if (error != QNetworkReply::NoError) {
            QString detail = description;
            if (statusCode == 403) detail = "HTTP 403：上游暂时拒绝请求，可能触发了 GitHub API 限流";
            else if (statusCode == 429) detail = "HTTP 429：请求过于频繁，请稍后重试";
            else if (statusCode > 0) detail = QString("HTTP %1：%2").arg(statusCode).arg(description);
            callback({}, "获取官方元数据失败：" + detail);
            return;
        }
        QJsonParseError parse;
        const auto doc = QJsonDocument::fromJson(*data, &parse);
        if (parse.error != QJsonParseError::NoError) { callback({}, "官方接口返回了无效的 JSON。"); return; }
        callback(doc, {});
    });
}
void ServerManager::ensureManifest(JsonCallback callback) {
    if (!m_manifest.isEmpty()) { callback(QJsonDocument(m_manifest), {}); return; }
    json(manifestUrl, [this, callback](const QJsonDocument &doc, const QString &error) {
        if (error.isEmpty()) m_manifest = doc.object();
        callback(doc, error);
    });
}

void ServerManager::fetchVersions(const QString &core, bool snapshots) {
    const int serial = ++m_fetchSerial;
    auto done = [this, core, serial](QStringList versions, const QString &error = {}) {
        if (serial != m_fetchSerial) return;
        emit versionsReady(core, versions);
        if (!error.isEmpty()) emit versionFetchFailed(core, error);
    };
    if (core == "vanilla") {
        ensureManifest([done, snapshots](const QJsonDocument &doc, const QString &error) {
            QStringList list;
            for (const auto &v : doc.object()["versions"].toArray()) {
                auto o = v.toObject();
                if (o["type"] == "release" || (snapshots && o["type"] == "snapshot")) list << o["id"].toString();
            }
            done(list, error);
        });
    } else if (core == "fabric") {
        json(QUrl("https://meta.fabricmc.net/v2/versions/game"), [done,snapshots](const QJsonDocument &doc, const QString &error) {
            QStringList list;
            for (const auto &v : doc.array()) {
                auto o = v.toObject();
                if (o["stable"].toBool() || snapshots) list << o["version"].toString();
            }
            done(list,error);
        });
    } else if (core == "forge") {
        json(QUrl(forgePromos), [done](const QJsonDocument &doc, const QString &error) {
            QStringList list;
            const auto promos = doc.object()["promos"].toObject();
            for (auto it = promos.begin(); it != promos.end(); ++it) {
                if (!it.key().endsWith("-latest")) continue;
                const auto game = it.key().chopped(7);
                // Older Forge releases predate its server installer workflow.
                if (QVersionNumber::compare(QVersionNumber::fromString(game),QVersionNumber(1,6,1)) >= 0) list << game;
            }
            done(sortedVersions(list),error);
        });
    } else if (core == "neoforge") {
        auto *reply = m_network.get(request(QUrl(neoMetadata)));
        connect(reply, &QNetworkReply::finished, this, [reply,done] {
            QStringList list;
            if (reply->error() == QNetworkReply::NoError) {
                for (const auto &v : xmlVersions(reply->readAll())) {
                    const auto game = neoForgeGameVersion(v);
                    if (!game.isEmpty()) list << game;
                }
                done(sortedVersions(list));
            } else done({}, "无法获取 NeoForge 版本：" + reply->errorString());
            reply->deleteLater();
        });
    } else if (core == "paper") {
        json(QUrl("https://fill.papermc.io/v3/projects/paper"), [done,snapshots](const QJsonDocument &doc,const QString &error) {
            QStringList list;
            const auto groups = doc.object()["versions"].toObject();
            for (const auto &group : groups) for (const auto &v : group.toArray()) {
                const QString s = v.toString();
                if (snapshots || QRegularExpression("^\\d+(?:\\.\\d+)+$").match(s).hasMatch()) list << s;
            }
            done(sortedVersions(list),error);
        });
    } else if (core == "purpur") {
        json(QUrl("https://api.purpurmc.org/v2/purpur"),[done](const QJsonDocument &doc,const QString &error) {
            QStringList list;
            for (const auto &v : doc.object()["versions"].toArray()) list << v.toString();
            done(sortedVersions(list),error);
        });
    } else if (core == "leaf") {
        json(QUrl(leafReleases),[done](const QJsonDocument &doc,const QString &error) {
            QStringList list;
            for (const auto &value : doc.array()) {
                const auto o = value.toObject();
                if (o["draft"].toBool() || o["prerelease"].toBool()) continue;
                const QString tag = o["tag_name"].toString();
                if (!tag.startsWith("ver-")) continue;
                bool hasJar = false;
                for (const auto &a : o["assets"].toArray()) if (a.toObject()["name"].toString().endsWith(".jar")) hasJar = true;
                if (hasJar) list << tag.mid(4);
            }
            done(sortedVersions(list),error);
        });
    } else done({}, "未知服务端核心。");
}

void ServerManager::download(const QUrl &url, const QString &path, const QByteArray &expectedHash,
                             const QString &algorithm, Done callback) {
    if (url.scheme() != "https" || url.host().isEmpty()) { callback("拒绝非 HTTPS 下载地址。"); return; }
    QSettings settings; const int preference=settings.value("core/sourcePreference",0).toInt();
    auto candidates=std::make_shared<QStringList>(); const QString original=url.toString(QUrl::FullyEncoded);
    if(preference!=1){for(const auto &line:settings.value("core/mirrors").toStringList()){const auto templ=line.trimmed();if(templ.isEmpty()||!templ.contains("{url}"))continue;QString target=templ;target.replace("{url}",QString::fromLatin1(QUrl::toPercentEncoding(original)));QUrl parsed(target);if(parsed.scheme()=="https"&&!parsed.host().isEmpty())candidates->append(target);}}
    candidates->append(original);candidates->removeDuplicates();
    auto beginDownload=std::make_shared<std::function<void(int)>>();
    *beginDownload=[this,candidates,path,expectedHash,algorithm,callback,beginDownload](int index){
        if(index>=candidates->size()){callback("所有核心下载源均失败或未通过官方摘要校验。");return;}
        const QUrl source((*candidates)[index]);
        auto file=std::make_shared<QSaveFile>(path);if(!file->open(QIODevice::WriteOnly)){callback("无法写入下载目录："+file->errorString());return;}
        const auto method=algorithm=="sha1"?QCryptographicHash::Sha1:algorithm=="md5"?QCryptographicHash::Md5:QCryptographicHash::Sha256;
        auto hash=std::make_shared<QCryptographicHash>(method);auto size=std::make_shared<qint64>(0);auto failed=std::make_shared<QString>();auto prefix=std::make_shared<QByteArray>();
        auto *reply=m_network.get(request(source));
        auto consume=[reply,file,hash,size,failed,prefix]{const auto bytes=reply->readAll();*size+=bytes.size();if(prefix->size()<4)prefix->append(bytes.left(4-prefix->size()));if(*size>2LL*1024*1024*1024){*failed="文件超过 2 GiB 下载限制。";reply->abort();return;}if(file->write(bytes)!=bytes.size()){*failed="磁盘写入失败。";reply->abort();return;}hash->addData(bytes);};
        connect(reply,&QIODevice::readyRead,this,consume);
        connect(reply,&QNetworkReply::downloadProgress,this,[this,index,total=candidates->size()](qint64 received,qint64 totalBytes){const int percent=totalBytes>0?int(qMin<qint64>(90,received*80/totalBytes+10)):-1;emit installationProgress(percent,totalBytes>0?QString("正在下载（来源 %1/%2）· %3 / %4 MiB").arg(index+1).arg(total).arg(received/1048576).arg(totalBytes/1048576):QString("正在尝试下载源 %1/%2…").arg(index+1).arg(total));});
        connect(reply,&QNetworkReply::finished,this,[this,reply,file,hash,size,failed,prefix,expectedHash,consume,callback,index,beginDownload]{
            consume();QString error=*failed;if(error.isEmpty()&&reply->error()!=QNetworkReply::NoError)error="下载失败："+reply->errorString();if(error.isEmpty()&&(*size<4||!prefix->startsWith("PK")))error="下载内容不是有效的 JAR / ZIP 文件。";if(error.isEmpty()&&!expectedHash.isEmpty()&&hash->result().toHex().toLower()!=expectedHash.toLower())error="文件校验失败，下载内容与官方摘要不符。";if(error.isEmpty()&&!file->commit())error="无法保存下载文件："+file->errorString();if(!error.isEmpty())file->cancelWriting();reply->deleteLater();
            if(error.isEmpty()){callback({});return;}if(error.contains("磁盘写入")||error.contains("无法保存")){callback(error);return;}emit installationProgress(-1,error+" 正在尝试下一个下载源…");(*beginDownload)(index+1);
        });
    };
    if(preference!=0||candidates->size()<2){(*beginDownload)(0);return;}
    auto ranked=std::make_shared<QList<QPair<qint64,QString>>>();auto remaining=std::make_shared<int>(candidates->size());
    for(const auto &candidate:*candidates){QNetworkRequest probeRequest{QUrl(candidate)};probeRequest.setTransferTimeout(12000);auto *probe=m_network.head(probeRequest);probe->setProperty("probeStarted",QDateTime::currentMSecsSinceEpoch());connect(probe,&QNetworkReply::finished,this,[probe,ranked,remaining,candidates,beginDownload]{const int code=probe->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();const qint64 elapsed=QDateTime::currentMSecsSinceEpoch()-probe->property("probeStarted").toLongLong();const QString source=probe->request().url().toString(QUrl::FullyEncoded);ranked->append({code>=200&&code<500?elapsed:1000000+elapsed,source});probe->deleteLater();if(--(*remaining)==0){std::sort(ranked->begin(),ranked->end(),[](const auto&a,const auto&b){return a.first<b.first;});QStringList ordered;for(const auto &entry:*ranked)ordered<<entry.second;for(const auto &entry:*candidates)if(!ordered.contains(entry))ordered<<entry;*candidates=ordered;(*beginDownload)(0);}});}
}

QString ServerManager::prepareProfile(ServerProfile &p, bool acceptEula) {
    if (m_busy) return "已有任务正在进行，请稍后再试。";
    if (!acceptEula) return "请先阅读并同意 Minecraft EULA。";
    if (p.name.trimmed().isEmpty() || p.gameVersion.isEmpty()) return "请填写服务端名称并选择游戏版本。";
    if (p.createdAt.isEmpty()) p.createdAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    bool known = p.core=="custom";
    for (const auto &core : coreCatalog()) if (core.id == p.core) known = true;
    if (!known) return "请选择有效的服务端核心。";
    if (p.memoryMb < 512 || p.memoryMb > 131072 || p.port < 1 || p.port > 65535 || p.maxPlayers < 1 || p.maxPlayers > 10000)
        return "内存、端口或人数超出有效范围。";
    for (const auto &other : m_profiles)
        if (other.port == p.port && isRunning(other.id)) return "该端口已被另一个运行中的服务端使用。";
    p.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    p.name = p.name.trimmed().left(80);
    if (p.javaPath.trimmed().isEmpty()) p.javaPath = "java";
    QString parentDir = p.directory.isEmpty() ? dataDirectory()+"/servers" : p.directory;
    if (!QDir::isAbsolutePath(parentDir)) return "请选择绝对路径作为服务端存放目录。";
    if (!QDir().mkpath(parentDir)) return "无法创建服务端父目录。";
    QString safeName = p.name;
    safeName.replace(QRegularExpression("[^a-zA-Z0-9_-]"), "_");
    if (safeName.trimmed().isEmpty()) safeName = "server";
    p.directory = QDir(parentDir).absoluteFilePath(safeName.left(32)+"-"+p.id.left(8));
    if (QFileInfo::exists(p.directory) || !QDir().mkdir(p.directory)) return "无法创建独立服务端目录。";
    const auto capabilities=JarInspection::knownCore(p.core);if(p.core!="custom"){p.pluginApi=capabilities.pluginApi;p.modLoader=capabilities.modLoader;p.coreEvidence=capabilities.evidence;}
    QString error;
    if (!writeConfiguration(p,&error)) return error;
    if(!p.iconPath.isEmpty())p.iconPath=p.directory+"/server-icon.png";
    p.installed = false;
    m_profiles << p;
    if (!save()) { m_profiles.removeLast(); return "无法保存配置，安装尚未开始。"; }
    m_installId = p.id;
    setBusy(true);
    emit profilesChanged();
    return {};
}
bool ServerManager::writeConfiguration(const ServerProfile &p, QString *error) {
    if(!p.iconPath.isEmpty()){
        const auto image=normalizedIcon(p.iconPath,error);if(image.isNull())return false;QSaveFile icon(p.directory+"/server-icon.png");if(!icon.open(QIODevice::WriteOnly)||!image.save(&icon,"PNG")||!icon.commit()){*error="无法保存服务器图标";return false;}
    }
    QSaveFile eula(p.directory+"/eula.txt");
    const QByteArray eulaBytes = "# Accepted explicitly by the user in LetsPlayMC\n# https://aka.ms/MinecraftEULA\neula=true\n";
    if (!eula.open(QIODevice::WriteOnly) || eula.write(eulaBytes) != eulaBytes.size() || !eula.commit()) {
        *error = "无法写入 EULA 文件。"; return false;
    }
    QSaveFile properties(p.directory+"/server.properties");
    QMap<QString,QString> values{{"server-port",QString::number(p.port)},{"max-players",QString::number(p.maxPlayers)},
        {"motd",propertyValue(p.motd)},{"online-mode",p.onlineMode?"true":"false"},{"enable-query","true"},{"query.port",QString::number(p.port)},
        {"view-distance",QString::number(p.viewDistance)},{"simulation-distance",QString::number(p.simulationDistance)}};
    QString text;QFile existing(p.directory+"/server.properties");if(existing.open(QIODevice::ReadOnly))text=QString::fromUtf8(existing.readAll());existing.close();
    QStringList lines=text.split('\n');for(auto it=values.begin();it!=values.end();++it){const QRegularExpression pattern("^\\s*"+QRegularExpression::escape(it.key())+"\\s*[:=]");bool found=false;for(auto &line:lines)if(pattern.match(line).hasMatch()){line=it.key()+"="+it.value();found=true;}if(!found)lines<<it.key()+"="+it.value();}
    const QByteArray bytes=(lines.join('\n')+"\n").toUtf8();
    if (!properties.open(QIODevice::WriteOnly) || properties.write(bytes) != bytes.size() || !properties.commit()) {
        *error = "无法写入服务端配置。"; return false;
    }
    return true;
}
QString ServerManager::install(ServerProfile p, bool acceptEula) {
    const QString error = prepareProfile(p,acceptEula);
    if (!error.isEmpty()) { emit errorOccurred(error); return {}; }
    emit installationProgress(0,"正在解析官方版本信息…");
    if(p.javaAutomatic){
        auto *watcher=new QFutureWatcher<JavaRuntime>(this);
        connect(watcher,&QFutureWatcher<JavaRuntime>::finished,this,[this,watcher,id=p.id]{
            const auto runtime=watcher->result();watcher->deleteLater();
            auto *saved=find(id);if(!saved)return;
            if(runtime.path.isEmpty()){finishInstall(id,false,"未找到与该游戏版本兼容的 Java，请安装后重新创建服务端。");return;}
            saved->javaPath=runtime.path;resolveInstall(id);
        });
        watcher->setFuture(QtConcurrent::run([p]{return automaticJava(p,0);}));
    }else QTimer::singleShot(0,this,[this,id=p.id] { resolveInstall(id); });
    return p.id;
}
void ServerManager::finishInstall(const QString &id, bool ok, const QString &message) {
    QString resultMessage = message;
    auto *p = find(id);
    if (p) {
        p->installed = ok;
        if (ok && !writeJson(p->directory+"/letsplaymc-launch.json",QJsonDocument(m_launch.value(id)))) {
            p->installed = false; ok = false;
            resultMessage = "下载已完成，但无法保存启动配置，请检查目录权限。";
        }
    }
    save();
    m_installId.clear();
    setBusy(false);
    emit profilesChanged();
    emit installationProgress(ok?100:0, ok?"安装完成，可以启动服务端了。":resultMessage);
    emit installFinished(id,ok,ok?"安装完成，可以启动服务端了。":resultMessage);
}
void ServerManager::resolveInstall(const QString &id) {
    ensureManifest([this,id](const QJsonDocument &doc,const QString &error) {
        if (!error.isEmpty()) { finishInstall(id,false,error); return; }
        const auto *p = find(id);
        if (!p) return;
        QString url;
        for (const auto &v : doc.object()["versions"].toArray())
            if (v.toObject()["id"].toString() == p->gameVersion) url = v.toObject()["url"].toString();
        if (url.isEmpty()) { finishInstall(id,false,"Mojang 未列出该游戏版本，无法确认服务端与 Java 要求。"); return; }
        json(QUrl(url),[this,id](const QJsonDocument &versionDoc,const QString &err) {
            if (!err.isEmpty()) { finishInstall(id,false,err); return; }
            const auto *profile = find(id);
            if (!profile) return;
            const auto version = versionDoc.object();
            int required = version["javaVersion"].toObject()["majorVersion"].toInt(8);
            m_launch[id] = QJsonObject{{"javaMajor",required}};
            auto *java = new QProcess(this);
            hideConsole(java);
            java->setProcessChannelMode(QProcess::MergedChannels);
            auto completed = std::make_shared<bool>(false);
            auto check = [this,id,java,required,version,completed](bool started) {
                if (*completed) return;
                *completed = true;
                const QString output = QString::fromUtf8(java->readAll());
                const auto match = QRegularExpression("(?:version\\s+\"|openjdk\\s+)([0-9]+)(?:\\.([0-9]+))?").match(output);
                int major = match.hasMatch() ? match.captured(1).toInt() : 0;
                if (major == 1) major = match.captured(2).toInt();
                java->deleteLater();
                if (!started || major < required) {
                    finishInstall(id,false,QString("此版本至少需要 Java %1；检测到 %2。请安装合适的 Java 并在创建页面选择 java 可执行文件。").arg(required).arg(major?QString::number(major):"不可用"));
                    return;
                }
                emit installationProgress(5,QString("Java %1 检查通过，正在准备核心…").arg(major));
                resolveCore(id,version);
            };
            connect(java,&QProcess::finished,this,[check](int exitCode,QProcess::ExitStatus status) { check(exitCode == 0 && status == QProcess::NormalExit); });
            connect(java,&QProcess::errorOccurred,this,[check](QProcess::ProcessError error) { if (error == QProcess::FailedToStart) check(false); });
            auto *timeout = new QTimer(java); timeout->setSingleShot(true);
            connect(timeout,&QTimer::timeout,java,[java,check] { java->kill(); check(false); });
            java->start(profile->javaPath,{"-version"}); timeout->start(10000);
        });
    });
}

void ServerManager::resolveCore(const QString &id, const QJsonObject &versionData) {
    const auto *p = find(id);
    if (!p) return;
    const QString core = p->core, game = p->gameVersion, dir = p->directory;
    auto ready = [this,id,dir](const QUrl &url,const QByteArray &hash = QByteArray(),const QString &algorithm = QString("sha256"),bool installer = false) {
        download(url,dir+(installer?"/installer.jar":"/server.jar"),hash,algorithm,[this,id,installer](const QString &error) {
            if (!error.isEmpty()) { finishInstall(id,false,error); return; }
            if (installer) runInstaller(id);
            else {
                m_launch[id]["jar"] = "server.jar";
                finishInstall(id,true,{});
            }
        });
    };
    if (core == "vanilla") {
        const auto server = versionData["downloads"].toObject()["server"].toObject();
        if (server["url"].toString().isEmpty()) { finishInstall(id,false,"该版本没有可下载的独立服务端。"); return; }
        ready(QUrl(server["url"].toString()),server["sha1"].toString().toLatin1(),"sha1");
    } else if (core == "fabric") {
        json(QUrl("https://meta.fabricmc.net/v2/versions/loader/"+game),[this,id,game,ready](const QJsonDocument &doc,const QString &error) {
            if (!error.isEmpty()) { finishInstall(id,false,error); return; }
            QString loader;
            for (const auto &value : doc.array()) {
                auto o = value.toObject()["loader"].toObject();
                if (o["stable"].toBool()) { loader = o["version"].toString(); break; }
            }
            if (loader.isEmpty()) { finishInstall(id,false,"Fabric 尚未提供该游戏版本的稳定加载器。"); return; }
            json(QUrl("https://meta.fabricmc.net/v2/versions/installer"),[this,id,game,loader,ready](const QJsonDocument &installerDoc,const QString &err) {
                if (!err.isEmpty()) { finishInstall(id,false,err); return; }
                QString installer;
                for (const auto &value : installerDoc.array()) {
                    const auto o = value.toObject();
                    if (o["stable"].toBool()) { installer = o["version"].toString(); break; }
                }
                if (installer.isEmpty()) { finishInstall(id,false,"Fabric 尚未提供稳定安装器。"); return; }
                ready(QUrl("https://meta.fabricmc.net/v2/versions/loader/"+game+"/"+loader+"/"+installer+"/server/jar"));
            });
        });
    } else if (core == "forge") {
        json(QUrl(forgePromos),[this,id,game,ready](const QJsonDocument &doc,const QString &error) {
            if (!error.isEmpty()) { finishInstall(id,false,error); return; }
            const auto promos = doc.object()["promos"].toObject();
            QString build = promos[game+"-recommended"].toString();
            if (build.isEmpty()) build = promos[game+"-latest"].toString();
            if (build.isEmpty()) { finishInstall(id,false,"Forge 不支持该游戏版本。"); return; }
            json(QUrl(forgeMetadata),[this,id,game,build,ready](const QJsonDocument &metadata,const QString &metadataError) {
                if (!metadataError.isEmpty()) { finishInstall(id,false,metadataError); return; }
                QStringList available;
                for (const auto &value : metadata.object()[game].toArray()) available << value.toString();
                const QString artifact = forgeArtifactCoordinate(game,build,available);
                if (artifact.isEmpty()) { finishInstall(id,false,"Forge 元数据没有列出推荐构建的完整下载坐标，请稍后重试。"); return; }
                const QString url = "https://maven.minecraftforge.net/net/minecraftforge/forge/"+artifact+"/forge-"+artifact+"-installer.jar";
                ready(QUrl(url),{},"sha256",true);
            });
        });
    } else if (core == "neoforge") {
        auto *reply = m_network.get(request(QUrl(neoMetadata)));
        connect(reply,&QNetworkReply::finished,this,[this,id,game,reply,ready] {
            if (reply->error() != QNetworkReply::NoError) {
                finishInstall(id,false,"无法获取 NeoForge："+reply->errorString()); reply->deleteLater(); return;
            }
            QStringList builds;
            for (const auto &v : xmlVersions(reply->readAll())) if (neoForgeGameVersion(v) == game) builds << v;
            reply->deleteLater();
            builds = sortedVersions(builds);
            if (builds.isEmpty()) { finishInstall(id,false,"NeoForge 尚未提供该游戏版本的稳定构建。"); return; }
            const QString version = builds.first();
            ready(QUrl("https://maven.neoforged.net/releases/net/neoforged/neoforge/"+version+"/neoforge-"+version+"-installer.jar"),{},"sha256",true);
        });
    } else if (core == "paper") {
        json(QUrl("https://fill.papermc.io/v3/projects/paper/versions/"+game+"/builds"),[this,id,ready](const QJsonDocument &doc,const QString &error) {
            if (!error.isEmpty()) { finishInstall(id,false,error); return; }
            QJsonObject build;
            for (const auto &value : doc.array()) {
                const auto o = value.toObject();
                if (o["channel"].toString() == "STABLE") { build = o; break; }
            }
            if (build.isEmpty()) { finishInstall(id,false,"该 Paper 版本尚无稳定构建，请选择其他版本或导入经过测试的 JAR。"); return; }
            const auto artifact = build["downloads"].toObject()["server:default"].toObject();
            if (artifact["url"].toString().isEmpty()) { finishInstall(id,false,"Paper 未返回可下载的服务端。"); return; }
            ready(QUrl(artifact["url"].toString()),artifact["checksums"].toObject()["sha256"].toString().toLatin1());
        });
    } else if (core == "purpur") {
        json(QUrl("https://api.purpurmc.org/v2/purpur/"+game+"/latest"),[this,id,game,ready](const QJsonDocument &doc,const QString &error) {
            if (!error.isEmpty()) { finishInstall(id,false,error); return; }
            const auto o = doc.object();
            if (o["build"].toString().isEmpty() && o["build"].toInt(0) == 0) { finishInstall(id,false,"Purpur 未返回可用构建。"); return; }
            const QString build = o["build"].isString()?o["build"].toString():QString::number(o["build"].toInt());
            ready(QUrl("https://api.purpurmc.org/v2/purpur/"+game+"/"+build+"/download"),o["md5"].toString().toLatin1(),"md5");
        });
    } else if (core == "leaf") {
        json(QUrl("https://api.github.com/repos/Winds-Studio/Leaf/releases/tags/ver-"+game),[this,id,ready](const QJsonDocument &doc,const QString &error) {
            if (!error.isEmpty()) { finishInstall(id,false,error); return; }
            const auto release = doc.object();
            if (release["draft"].toBool() || release["prerelease"].toBool()) { finishInstall(id,false,"此 Leaf 发行版被上游标记为预发布，请选择稳定发行版。"); return; }
            for (const auto &value : release["assets"].toArray()) {
                const auto a = value.toObject();
                const auto name = a["name"].toString();
                if (!name.startsWith("leaf-") || !name.endsWith(".jar") || name.contains("sources")) continue;
                QString hash = a["digest"].toString();
                if (hash.startsWith("sha256:")) hash = hash.mid(7); else hash.clear();
                ready(QUrl(a["browser_download_url"].toString()),hash.toLatin1());
                return;
            }
            finishInstall(id,false,"该 Leaf 发行版没有可下载的服务端 JAR。");
        });
    } else finishInstall(id,false,"不支持的服务端核心。");
}
void ServerManager::runInstaller(const QString &id) {
    const auto *p = find(id);
    if (!p) return;
    emit installationProgress(-1,"正在运行官方安装器，首次安装可能需要数分钟…");
    emit logLine(id,"[LetsPlayMC] 运行官方安装器：java -jar installer.jar --installServer");
    auto *installer = new QProcess(this);
    hideConsole(installer);
    installer->setWorkingDirectory(p->directory);
    installer->setProcessChannelMode(QProcess::MergedChannels);
    connect(installer,&QIODevice::readyRead,this,[this,id,installer] { consumeOutput(id,installer); });
    auto done = std::make_shared<bool>(false);
    auto complete = [this,id,installer,done](bool ok) {
        if (*done) return;
        *done = true;
        consumeOutput(id,installer,true);
        installer->deleteLater();
        const auto *profile = find(id);
        if (!profile) return;
        if (!ok) { finishInstall(id,false,"官方安装器执行失败，请查看控制台日志、Java 版本及网络连接。"); return; }
        const QString args = launchArgumentsPath(profile->directory);
        if (!args.isEmpty()) {
            m_launch[id]["argfile"] = QDir::fromNativeSeparators(args);
        } else {
            const QString launchJar = legacyForgeJar(profile->directory);
            if (launchJar.isEmpty()) { finishInstall(id,false,"安装器结束，但没有找到服务端启动参数或 JAR。"); return; }
            m_launch[id]["jar"] = launchJar;
        }
        finishInstall(id,true,{});
    };
    connect(installer,&QProcess::finished,this,[complete](int code,QProcess::ExitStatus status) { complete(code == 0 && status == QProcess::NormalExit); });
    connect(installer,&QProcess::errorOccurred,this,[complete](QProcess::ProcessError error) { if (error == QProcess::FailedToStart) complete(false); });
    auto *timeout = new QTimer(installer);
    timeout->setSingleShot(true);
    connect(timeout,&QTimer::timeout,installer,[this,id,installer] {
        emit logLine(id,"[LetsPlayMC] 安装器超过 20 分钟未结束，已停止安装器。请检查网络后重试。");
        installer->kill();
    });
    installer->start(p->javaPath,{"-jar","installer.jar","--installServer"});
    timeout->start(20*60*1000);
}

void ServerManager::consumeOutput(const QString &id,QProcess *process,bool flush) {
    auto &pending = m_logBuffers[id];
    pending.append(process->readAll());
    // Keep pathological single-line output bounded as well as the UI's log history.
    if (pending.size() > 256*1024) {
        emit logLine(id,QString::fromUtf8(pending.left(256*1024)) + " [输出已截断]");
        pending.clear();
    }
    qsizetype end;
    while ((end = pending.indexOf('\n')) >= 0) {
        QByteArray line = pending.left(end); pending.remove(0,end+1);
        if (line.endsWith('\r')) line.chop(1);
        const QString decoded=QString::fromUtf8(line);emit logLine(id,decoded);
        collectCommand(id,decoded);
        const auto list=QRegularExpression("(?:There are|共有|当前有)\\s*(\\d+).*?(?:online|在线)[^:：]*[:：]\\s*(.*)$",QRegularExpression::CaseInsensitiveOption).match(decoded);
        if(list.hasMatch()){QStringList names;if(list.captured(1).toInt()>0)names=list.captured(2).split(QRegularExpression("[,，]\\s*"),Qt::SkipEmptyParts);emit playersListed(id,names);}
    }
    if (flush && !pending.isEmpty()) { emit logLine(id,QString::fromUtf8(pending)); pending.clear(); }
}

void ServerManager::start(const QString &id) {
    const auto *p=find(id);
    if(!p||!p->installed||m_busy||isRunning(id)||!p->javaAutomatic){startWithJava(id,{});return;}
    if(m_pendingJavaStarts.contains(id))return;
    m_pendingJavaStarts.insert(id);
    emit logLine(id,"[LetsPlayMC] 正在检查 Minecraft 和已安装 Mod 所需的 Java…");
    auto *watcher=new QFutureWatcher<JavaRuntime>(this);
    const auto snapshot=*p;
    const int minimum=m_launch.value(id).value("javaMajor").toInt();
    connect(watcher,&QFutureWatcher<JavaRuntime>::finished,this,[this,watcher,snapshot]{
        const auto runtime=watcher->result();watcher->deleteLater();m_pendingJavaStarts.remove(snapshot.id);
        const auto *current=find(snapshot.id);if(!current)return;
        if(!current->javaAutomatic||current->gameVersion!=snapshot.gameVersion||current->javaPath!=snapshot.javaPath){emit errorOccurred("Java 或 Minecraft 设置已更改，请重新启动服务器。");return;}
        if(runtime.path.isEmpty()){emit errorOccurred("未找到同时满足游戏及已安装 Mod 最低要求的 Java，请安装或明确选择一个 Java 环境。");return;}
        emit logLine(snapshot.id,QString("[LetsPlayMC] 自动选择 Java %1：%2").arg(runtime.version,runtime.path));
        startWithJava(snapshot.id,runtime.path);
    });
    watcher->setFuture(QtConcurrent::run([snapshot,minimum]{return automaticJava(snapshot,minimum);}));
}
void ServerManager::startWithJava(const QString &id,const QString &javaPath) {
    const auto *p = find(id);
    if (!p || !p->installed) { emit errorOccurred("请先完成服务端安装。"); return; }
    if (m_busy) { emit errorOccurred("请等待当前安装或备份任务结束。"); return; }
    if (isRunning(id)) { emit errorOccurred("该服务端已在运行。"); return; }
    const auto port=PortInspector::check(quint16(p->port));if(port.state!=PortStatus::Available){emit errorOccurred(port.message);return;}
    for (const auto &other : m_profiles) if (other.id != id && other.port == p->port && isRunning(other.id)) {
        emit errorOccurred("此端口已被另一个运行中的服务端使用。"); return;
    }
    QFile eula(p->directory+"/eula.txt");
    if (!eula.open(QIODevice::ReadOnly) || !QRegularExpression("(?m)^\\s*eula\\s*=\\s*true\\s*$").match(QString::fromUtf8(eula.readAll())).hasMatch()) {
        emit errorOccurred("未找到有效的 EULA 同意记录，请在服务端目录中确认 eula.txt。"); return;
    }
    const auto launch = m_launch.value(id);
    QStringList arguments{"-Xms512M","-Xmx"+QString::number(p->memoryMb)+"M","-Dfile.encoding=UTF-8"};
    const QString argfile = launch["argfile"].toString(), jar = launch["jar"].toString();
    const auto safeRelative = [&p](const QString &path) {
        const QString normalized = QDir::cleanPath(path);
        return !path.isEmpty() && !QDir::isAbsolutePath(path) && normalized != ".." && !normalized.startsWith("../") && QFileInfo::exists(p->directory+"/"+path);
    };
    if (!argfile.isEmpty() && safeRelative(argfile)) arguments << "@"+argfile;
    else if (safeRelative(jar)) arguments << "-jar" << jar;
    else { emit errorOccurred("服务端启动文件丢失或路径不安全，请重新安装。"); return; }
    arguments << "nogui";
    auto *process = new QProcess(this);
    hideConsole(process);
    process->setWorkingDirectory(p->directory);
    process->setProcessChannelMode(QProcess::MergedChannels);
    m_processes[id] = process;
    connect(process,&QIODevice::readyRead,this,[this,id,process] { consumeOutput(id,process); });
    connect(process,&QProcess::started,this,[this,id] { emit runningChanged(id,true); });
    connect(process,&QProcess::errorOccurred,this,[this,id,process](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            emit logLine(id,"[LetsPlayMC] Java 无法启动："+process->errorString());
            emit errorOccurred("Java 无法启动，请检查 Java 路径与执行权限。");
            m_processes.remove(id); process->deleteLater(); emit runningChanged(id,false);
        }
    });
    connect(process,&QProcess::finished,this,[this,id,process](int code,QProcess::ExitStatus status) {
        consumeOutput(id,process,true);
        emit logLine(id,QString("[LetsPlayMC] 服务端已退出，退出码 %1%2").arg(code).arg(status == QProcess::CrashExit?"（异常退出）":""));
        m_processes.remove(id); m_logBuffers.remove(id); process->deleteLater();
        if(m_commandQueries.contains(id)){m_commandQueries.take(id).quiet->deleteLater();}
        emit runningChanged(id,false);
    });
    emit logLine(id,QString("[LetsPlayMC] 正在启动 %1 · %2 %3 · 最大内存 %4 MiB").arg(p->name,p->core,p->gameVersion).arg(p->memoryMb));
    process->start(javaPath.isEmpty()?p->javaPath:javaPath,arguments);
}
void ServerManager::stop(const QString &id) {
    auto *p = m_processes.value(id,nullptr);
    if (!p || p->state() == QProcess::NotRunning) return;
    p->write("stop\n");
    emit logLine(id,"[LetsPlayMC] 已发送 stop，正在等待服务端保存世界并退出…");
}
void ServerManager::sendCommand(const QString &id,const QString &command) {
    auto *p = m_processes.value(id,nullptr);
    if (!p || p->state() != QProcess::Running) { emit errorOccurred("请先启动服务端再发送命令。"); return; }
    if (command.size() > 65536 || command.contains('\n') || command.contains('\r') || command.contains(QChar::Null)) {
        emit errorOccurred("一次只能发送一条控制台命令。"); return;
    }
    QString value = command.trimmed();
    if (value.startsWith('/')) value.remove(0,1);
    if (value.isEmpty()) return;
    p->write(value.toUtf8()+"\n");
    emit logLine(id,"> "+value);
}

bool ServerManager::requestCommands(const QString &id){
    auto *process=m_processes.value(id);
    if(!process||process->state()!=QProcess::Running)return false;
    if(m_commandQueries.contains(id))return true;
    auto *quiet=new QTimer(this);
    quiet->setSingleShot(true);
    quiet->setInterval(300);
    if(process->write("help\n")<0){quiet->deleteLater();return false;}
    m_commandQueries.insert(id,{quiet,{}});
    connect(quiet,&QTimer::timeout,this,[this,id]{finishCommandQuery(id);});
    QTimer::singleShot(4500,quiet,[this,id]{finishCommandQuery(id);});
    return true;
}

void ServerManager::collectCommand(const QString &id,const QString &line){
    auto query=m_commandQueries.find(id);
    if(query==m_commandQueries.end())return;
    static const QRegularExpression colors(QStringLiteral(R"(\x1b\[[0-9;]*m|\x{00a7}[0-9a-fk-orx])"),QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression prefix(R"(^\s*(?:\[[^\]\r\n]+\]\s*)+:[ \t]*)");
    static const QRegularExpression usage(R"(^/([a-zA-Z0-9_.-]+(?::[a-zA-Z0-9_./-]+)?)(?:[ \t:]|$))");
    QString message=line;
    message.remove(colors);
    message.remove(prefix);
    const auto match=usage.match(message.trimmed());
    if(!match.hasMatch())return;
    if(query->names.size()<2048)query->names.insert(match.captured(1));
    query->quiet->start();
}

void ServerManager::finishCommandQuery(const QString &id){
    if(!m_commandQueries.contains(id))return;
    const auto query=m_commandQueries.take(id);
    query.quiet->stop();
    query.quiet->deleteLater();
    auto commands=query.names.values();
    commands.sort(Qt::CaseInsensitive);
    emit commandsListed(id,commands);
}

void ServerManager::importServer(ServerProfile p,const QString &jarPath,bool acceptEula) {
    if(p.core=="custom"){const auto info=JarInspection::core(jarPath);if(!info.valid){emit errorOccurred(info.evidence);return;}if(!info.gameVersion.isEmpty())p.gameVersion=info.gameVersion;p.pluginApi=info.pluginApi;p.modLoader=info.modLoader;p.coreEvidence=info.evidence;}
    QFile source(jarPath);
    if (!source.open(QIODevice::ReadOnly) || !source.read(4).startsWith("PK")) { emit errorOccurred("请选择有效的服务端 JAR 文件。"); return; }
    if (source.size() > 2LL*1024*1024*1024) { emit errorOccurred("导入文件超过 2 GiB 限制。"); return; }
    source.close();
    const QString error = prepareProfile(p,acceptEula);
    if (!error.isEmpty()) { emit errorOccurred(error); return; }
    if (!QFile::copy(jarPath,p.directory+"/server.jar")) { finishInstall(p.id,false,"无法复制导入的 JAR，请检查文件权限。"); return; }
    m_launch[p.id] = QJsonObject{{"jar","server.jar"},{"imported",true}};
    emit logLine(p.id,"[LetsPlayMC] 已导入本地 JAR。请确保它是可独立运行的服务端，而不是 Forge / NeoForge 安装器。");
    finishInstall(p.id,true,{});
}

QImage ServerManager::normalizedIcon(const QString &path,QString *error){QImageReader reader(path);reader.setAutoTransform(true);const QSize size=reader.size();if(!size.isValid()||qint64(size.width())*size.height()>32LL*1024*1024){if(error)*error="图标无效或分辨率过大（最多 3200 万像素）";return {};}const QImage image=reader.read();if(image.isNull()){if(error)*error="图标读取失败："+reader.errorString();return {};}const auto scaled=image.scaled(64,64,Qt::KeepAspectRatioByExpanding,Qt::SmoothTransformation);return scaled.copy((scaled.width()-64)/2,(scaled.height()-64)/2,64,64);}
bool ServerManager::updateProfile(ServerProfile p){auto *current=find(p.id);if(!current){emit errorOccurred("服务器不存在");return false;}if(m_busy||isRunning(p.id)){emit errorOccurred("请停止服务器并等待当前任务完成后编辑");return false;}if(p.name.trimmed().isEmpty()||p.memoryMb<512||p.memoryMb>65536||p.port<1||p.port>65535||p.maxPlayers<1||p.viewDistance<2||p.viewDistance>32||p.simulationDistance<2||p.simulationDistance>32){emit errorOccurred("服务器配置不完整或超出有效范围");return false;}p.directory=current->directory;p.createdAt=current->createdAt;p.installed=current->installed;p.core=current->core;p.pluginApi=current->pluginApi;p.modLoader=current->modLoader;p.coreEvidence=current->coreEvidence;
    QString error;if(!writeConfiguration(p,&error)){emit errorOccurred(error);return false;}if(!p.iconPath.isEmpty())p.iconPath=p.directory+"/server-icon.png";const auto previous=*current;*current=p;if(!save()){*current=previous;return false;}emit profilesChanged();return true;}
bool ServerManager::removeProfile(const QString &id){if(m_busy||isRunning(id)){emit errorOccurred("请先停止服务器再从列表删除");return false;}const auto previous=m_profiles;for(qsizetype i=0;i<m_profiles.size();++i)if(m_profiles[i].id==id){m_profiles.removeAt(i);if(!save()){m_profiles=previous;return false;}m_launch.remove(id);emit profilesChanged();return true;}return false;}
void ServerManager::backup(const QString &id) {
    const auto *p = find(id);
    if (!p || !p->installed) { emit errorOccurred("请先选择已安装的服务端。"); return; }
    if (m_busy) { emit errorOccurred("已有任务正在进行。"); return; }
    if (isRunning(id)) { emit errorOccurred("请先停止服务端，确保世界完整保存后再备份。"); return; }
    const QString root = p->directory;
    const QString backups = dataDirectory()+"/backups";
    if (!QDir().mkpath(backups)) { emit errorOccurred("无法创建备份目录。"); return; }
    const QString target = backups+"/"+id.left(8)+"-"+QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmsszzz")+".tar.gz";
    setBusy(true);
    emit installationProgress(-1,"正在备份完整服务端目录…");
    auto *watcher = new QFutureWatcher<QString>(this);
    connect(watcher,&QFutureWatcher<QString>::finished,this,[this,watcher,id,target] {
        const QString error = watcher->result(); watcher->deleteLater(); setBusy(false);
        emit installationProgress(error.isEmpty()?100:0,error.isEmpty()?"备份完成。":error);
        if (error.isEmpty()) emit logLine(id,"[LetsPlayMC] 备份完成："+target);
        else emit errorOccurred(error);
    });
    watcher->setFuture(QtConcurrent::run([root,target]() -> QString {
        if (!QFileInfo(root).isDir() || QFileInfo(root).isSymLink()) return "服务端目录不存在或是符号链接，备份已取消。";
        QSaveFile output(target);
        if (!output.open(QIODevice::WriteOnly)) return "无法写入备份文件。";
        archive *a = archive_write_new();
        archive_write_add_filter_gzip(a);
        archive_write_set_format_pax_restricted(a);
        const auto writer = [](archive *,void *client,const void *buffer,size_t length) -> la_ssize_t {
            return static_cast<QSaveFile *>(client)->write(static_cast<const char *>(buffer),qint64(length));
        };
        if (archive_write_open(a,&output,nullptr,writer,nullptr) != ARCHIVE_OK) { archive_write_free(a); return "无法初始化备份压缩流。"; }
        QString error;
        QDirIterator it(root,QDir::Files | QDir::Dirs | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot,QDirIterator::Subdirectories);
        while (it.hasNext() && error.isEmpty()) {
            it.next(); const auto info = it.fileInfo();
            if (info.isSymLink() || (!info.isFile() && !info.isDir())) continue;
            const QByteArray relative = QDir::fromNativeSeparators(QDir(root).relativeFilePath(info.filePath())).toUtf8();
            archive_entry *entry = archive_entry_new();
            archive_entry_set_pathname_utf8(entry,relative.constData());
            archive_entry_set_filetype(entry,info.isDir()?AE_IFDIR:AE_IFREG);
            archive_entry_set_perm(entry,info.isDir()?0755:0644);
            archive_entry_set_size(entry,info.isFile()?info.size():0);
            archive_entry_set_mtime(entry,info.lastModified().toSecsSinceEpoch(),0);
            if (archive_write_header(a,entry) != ARCHIVE_OK) error = "写入备份条目失败。";
            if (error.isEmpty() && info.isFile()) {
                QFile input(info.filePath());
                if (!input.open(QIODevice::ReadOnly)) error = "无法读取备份文件："+relative;
                while (error.isEmpty() && !input.atEnd()) {
                    const auto bytes = input.read(1024*1024);
                    if ((bytes.isEmpty() && input.error() != QFile::NoError) || archive_write_data(a,bytes.constData(),bytes.size()) != bytes.size())
                        error = "读写备份文件失败。";
                }
            }
            archive_entry_free(entry);
        }
        if (archive_write_close(a) != ARCHIVE_OK && error.isEmpty()) error = "完成备份压缩失败。";
        archive_write_free(a);
        if (error.isEmpty() && !output.commit()) error = "保存备份失败。";
        if (!error.isEmpty()) output.cancelWriting();
        return error;
    }));
}
