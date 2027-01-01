#include "downloadsources.h"
#include "updater.h"
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QCoreApplication>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QDir>
#include <QTimer>
#include <QElapsedTimer>
#include <memory>
#include <algorithm>
#include <QUrl>
#include <QDateTime>
#include <QSysInfo>
#include <functional>

namespace {
QNetworkRequest requestFor(const QString &url) {
    QNetworkRequest r{QUrl(url)};
    r.setTransferTimeout(18000);
    r.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    r.setHeader(QNetworkRequest::UserAgentHeader, "LetsPlayMC-Updater/" LETSPLAYMC_VERSION);
    return r;
}
QString comparable(const QString &version) { return version.startsWith('v') ? version.mid(1) : version; }
}
int Updater::compareVersions(QString a, QString b) {
    a=comparable(a).section('+',0,0);b=comparable(b).section('+',0,0);
    auto compareNumber=[](QString left,QString right){
        while(left.size()>1&&left.startsWith('0'))left.remove(0,1);
        while(right.size()>1&&right.startsWith('0'))right.remove(0,1);
        if(left.size()!=right.size())return left.size()<right.size()?-1:1;
        return QString::compare(left,right,Qt::CaseSensitive);
    };
    const auto aa=a.section('-',0,0).split('.'),bb=b.section('-',0,0).split('.');
    for(int i=0;i<qMax(aa.size(),bb.size());++i){const int result=compareNumber(aa.value(i,"0"),bb.value(i,"0"));if(result)return result;}
    const auto ap=a.section('-',1),bp=b.section('-',1);
    if(ap.isEmpty()||bp.isEmpty())return int(ap.isEmpty())-int(bp.isEmpty());
    const auto pa=ap.split('.'),pb=bp.split('.');
    static const QRegularExpression digits("^[0-9]+$");
    for(int i=0;i<qMin(pa.size(),pb.size());++i){
        const bool na=digits.match(pa[i]).hasMatch(),nb=digits.match(pb[i]).hasMatch();
        const int result=na&&nb?compareNumber(pa[i],pb[i]):na!=nb?(na?-1:1):QString::compare(pa[i],pb[i],Qt::CaseSensitive);
        if(result)return result;
    }
    return (pa.size()>pb.size())-(pa.size()<pb.size());
}
Updater::Updater(QObject *parent):QObject(parent){
    connect(this,&Updater::failed,this,[this]{m_checking=m_downloading=false;});
    connect(this,&Updater::noUpdate,this,[this]{m_checking=false;});
    connect(this,&Updater::updateReady,this,[this]{m_downloading=false;});
}
QString Updater::assetName() const {
#if defined(Q_OS_WIN) && defined(Q_PROCESSOR_X86_64)
    return "Windows-amd64-portable.zip";
#elif defined(Q_OS_WIN) && defined(Q_PROCESSOR_ARM_64)
    return "Windows-arm64-portable.zip";
#elif defined(Q_OS_MACOS) && defined(Q_PROCESSOR_ARM_64)
    return "macOS-arm64-portable.zip";
#elif defined(Q_OS_MACOS) && defined(Q_PROCESSOR_X86_64)
    return "macOS-amd64-portable.zip";
#elif defined(Q_OS_LINUX) && defined(Q_PROCESSOR_X86_64)
    return "Linux-amd64-portable.tar.gz";
#elif defined(Q_OS_LINUX) && defined(Q_PROCESSOR_ARM_64)
    return "Linux-arm64-portable.tar.gz";
#else
    return {};
#endif
}
QStringList Updater::sourceUrls(const QString &url,const QString &preference,const QStringList &mirrors) const {
    return DownloadSources::urls(QUrl(url),preference,mirrors);
}
void Updater::checkForUpdates(bool userInitiated,bool includeDev){if(m_checking||m_downloading)return;m_checking=true;m_hasUpdate=false;m_release={};m_userInitiated=userInitiated;m_includeDev=includeDev;emit statusChanged(includeDev?"正在检查 GitHub 最新版本（含 dev）…":"正在检查 GitHub 最新稳定版…");fetchRelease();}
void Updater::fetchRelease(){
    const QString apiUrl=m_includeDev
        ? "https://api.github.com/repos/shenui6/LetsPlayMC/releases?per_page=50"
        : "https://api.github.com/repos/shenui6/LetsPlayMC/releases/latest";
    auto *reply=m_net.get(requestFor(apiUrl));
    connect(reply,&QNetworkReply::finished,this,[this,reply]{
        const QByteArray data=reply->readAll();
        const int status=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString error=reply->errorString();
        const QByteArray remaining=reply->rawHeader("X-RateLimit-Remaining");
        const QByteArray reset=reply->rawHeader("X-RateLimit-Reset");
        reply->deleteLater();
        if(status==404&&!m_includeDev){m_hasUpdate=false;emit statusChanged("目前还没有可用的正式版 Release；发布后会自动在这里提示。");emit noUpdate();return;}
        if(status==403 && (data.contains("rate limit") || remaining=="0")){
            emit statusChanged("GitHub API 暂时限流，正在通过发布页面检查版本…");
            fetchWebRelease();
            return;
        }
        if(status!=200){
            QJsonParseError bodyError;
            const auto body=QJsonDocument::fromJson(data,&bodyError).object();
            QString message=body.value("message").toString();
            if(message.isEmpty()) message=error;
            if(status==403 && !reset.isEmpty()){
                bool ok=false; const auto epoch=reset.toLongLong(&ok);
                if(ok) message += QString("（GitHub API 将于 %1 后重置额度）").arg(QDateTime::fromSecsSinceEpoch(epoch).toLocalTime().toString("yyyy-MM-dd HH:mm:ss"));
            }
            emit failed(QString("获取 GitHub 最新版本失败（HTTP %1）：%2").arg(status).arg(message));
            return;
        }
        QJsonParseError pe; const auto doc=QJsonDocument::fromJson(data,&pe);
        if(pe.error!=QJsonParseError::NoError||(m_includeDev?!doc.isArray():!doc.isObject())){emit failed("GitHub 返回的版本信息无法解析。");return;}
        if(m_includeDev){for(const auto &entry:doc.array()){const auto candidate=entry.toObject();if(candidate.value("draft").toBool())continue;m_release=candidate;break;}
            if(m_release.isEmpty()){m_hasUpdate=false;emit statusChanged("GitHub 上暂时没有可用的发布版本。");emit noUpdate();return;}}
        else {m_release=doc.object();if(m_release.value("draft").toBool()||m_release.value("prerelease").toBool()){emit failed("GitHub 最新发布不是正式稳定版。");return;}}
        finishReleaseCheck();
    });
}
void Updater::fetchWebRelease(){
    const QString page=m_includeDev
        ? "https://github.com/shenui6/LetsPlayMC/releases"
        : "https://github.com/shenui6/LetsPlayMC/releases/latest";
    auto *reply=m_net.get(requestFor(page));
    connect(reply,&QNetworkReply::finished,this,[this,reply]{
        const QByteArray html=reply->readAll();
        const int status=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString error=reply->errorString(); reply->deleteLater();
        if(status<200||status>=400){emit failed(QString("GitHub API 正在限流，备用发布页面也无法访问（HTTP %1）：%2").arg(status).arg(error));return;}
        const QString text=QString::fromUtf8(html);
        QRegularExpression tagRe("/shenui6/LetsPlayMC/releases/tag/([^\\\"?#&]+)");
        auto match=tagRe.match(text);
        if(!match.hasMatch()){emit failed("GitHub API 正在限流，且无法从发布页面识别版本标签。");return;}
        const QString tag=match.captured(1);
        const QString assetsUrl="https://github.com/shenui6/LetsPlayMC/releases/expanded_assets/"+tag;
        auto *assets=m_net.get(requestFor(assetsUrl));
        connect(assets,&QNetworkReply::finished,this,[this,assets,tag]{
            const QByteArray body=assets->readAll();
            const int code=assets->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const QString error=assets->errorString(); assets->deleteLater();
            if(code<200||code>=400){emit failed(QString("已找到版本 v%1，但读取发布文件清单失败（HTTP %2）：%3").arg(tag).arg(code).arg(error));return;}
            QJsonArray list; const QString html=QString::fromUtf8(body);
            QRegularExpression linkRe("href=\\\"(/shenui6/LetsPlayMC/releases/download/[^\\\"?#]+)\\\"");
            auto it=linkRe.globalMatch(html);
            while(it.hasNext()){
                const auto item=it.next(); const QString path=item.captured(1);
                const QString name=QUrl::fromPercentEncoding(path.section('/',-1).toUtf8());
                QJsonObject asset; asset.insert("name",name); asset.insert("browser_download_url","https://github.com"+path); list.append(asset);
            }
            if(list.isEmpty()){emit failed(QString("已找到版本 v%1，但发布页面没有可用的下载文件。").arg(tag));return;}
            m_release=QJsonObject{{"tag_name",tag},{"name",tag},{"body",QStringLiteral("通过 GitHub 发布页面读取的版本信息（API 暂时限流）。")},{"draft",false},{"prerelease",tag.contains("dev",Qt::CaseInsensitive)||tag.contains("rc",Qt::CaseInsensitive)||tag.contains("beta",Qt::CaseInsensitive)||tag.contains("alpha",Qt::CaseInsensitive)},{"assets",list}};
            if(!m_includeDev&&m_release.value("prerelease").toBool()){emit failed("GitHub 稳定版页面指向预发布版本，请稍后重试。");return;}
            finishReleaseCheck();
        });
    });
}
void Updater::finishReleaseCheck(){
    m_checking=false;
    m_version=m_release.value("tag_name").toString();
    static const QRegularExpression versionPattern(R"(^v?\d+\.\d+\.\d+(?:-[0-9A-Za-z]+(?:[.-][0-9A-Za-z]+)*)?$)");
    if(!versionPattern.match(m_version).hasMatch()){emit failed("GitHub 返回的版本号无效。");return;}
    const QString wanted = "LetsPlayMC-"+comparable(m_version)+"-"+assetName();
    const auto assets = m_release.value("assets").toArray();
    if (assetName().isEmpty() || std::none_of(assets.begin(), assets.end(), [&](const auto &asset) { return asset.toObject().value("name").toString() == wanted; })) {
        m_hasUpdate=false;
        if(m_userInitiated) emit statusChanged("没有可用于当前 Qt 版本和平台的更新包。");
        emit noUpdate();
        return;
    }
    const QString current=QStringLiteral(LETSPLAYMC_VERSION);
    m_hasUpdate=compareVersions(m_version,current)>0;
    if(!m_hasUpdate){emit statusChanged("已是最新版本 v"+current);if(m_userInitiated)emit noUpdate();return;}
    emit statusChanged("发现新版本 v"+comparable(m_version));
    emit updateAvailable(comparable(m_version),m_release.value("body").toString());
}
void Updater::downloadAndInstall(const QString &preference,const QStringList &mirrors){if(m_checking||m_downloading)return;if(!canApplyUpdate()){emit failed("请通过原安装渠道升级当前版本。");return;}if(!m_hasUpdate){emit failed("没有可下载的新版本，请先检查更新。");return;}m_downloading=true;m_assetUrl.clear();m_sha256.clear();m_preference=preference;m_mirrors=mirrors;const QString suffix=assetName();const QString wanted="LetsPlayMC-"+comparable(m_version)+"-"+suffix;if(suffix.isEmpty()){emit failed("当前系统暂不支持自动更新。");return;}for(const auto &v:m_release.value("assets").toArray()){const auto o=v.toObject();if(o.value("name").toString()==wanted)m_assetUrl=o.value("browser_download_url").toString();}if(m_assetUrl.isEmpty()){emit failed("此版本没有适用于当前系统的便携包："+wanted);return;}fetchChecksums();}
void Updater::fetchChecksums(){QString sumsUrl;for(const auto &v:m_release.value("assets").toArray())if(v.toObject().value("name").toString()=="SHA256SUMS.txt")sumsUrl=v.toObject().value("browser_download_url").toString();if(sumsUrl.isEmpty()){emit failed("该 Release 没有 SHA256SUMS.txt，已停止更新以保护现有文件。");return;}fetch(QStringList{sumsUrl},0,[this](QByteArray bytes){const auto lines=QString::fromUtf8(bytes).split('\n');const auto asset="LetsPlayMC-"+comparable(m_version)+"-"+assetName();for(const auto &line:lines){const auto parts=line.trimmed().split(QRegularExpression("\\s+"));if(parts.size()>=2&&QString(parts.last()).remove('*')==asset){m_sha256=parts.first().toLower();break;}}if(m_sha256.size()!=64){emit failed("校验文件中没有当前平台文件的 SHA-256。");return;}m_assetSources=sourceUrls(m_assetUrl,m_preference,m_mirrors);rankSources(m_assetSources,[this](QStringList ordered){beginDownload(ordered,0);});},"SHA256 校验文件");}
void Updater::rankSources(const QStringList &urls,const std::function<void(QStringList)> &done){
    if(DownloadSources::preference(m_preference,DownloadSources::mirrorBases(m_mirrors))!=DownloadSources::fastest||urls.size()<2){done(urls);return;}
    struct Probe { QStringList original, ranked; QHash<QNetworkReply*,QElapsedTimer> timers; QList<QPair<qint64,QString>> completed; int remaining=0; bool finished=false; std::function<void(QStringList)> callback; };
    auto state=std::make_shared<Probe>();state->original=urls;state->remaining=urls.size();state->callback=done;
    auto finish=[state]{if(state->finished)return;state->finished=true;std::sort(state->completed.begin(),state->completed.end(),[](const auto &a,const auto &b){return a.first<b.first;});for(const auto &item:state->completed)state->ranked<<item.second;for(const auto &url:state->original)if(!state->ranked.contains(url))state->ranked<<url;state->callback(state->ranked);};
    for(const auto &url:urls){auto *reply=m_net.head(requestFor(url));QElapsedTimer timer;timer.start();state->timers.insert(reply,timer);reply->setProperty("requestedSource",url);connect(reply,&QNetworkReply::finished,this,[state,reply,finish]{const int code=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();if(reply->error()==QNetworkReply::NoError&&code>=200&&code<400)state->completed.append({state->timers.value(reply).elapsed(),reply->property("requestedSource").toString()});state->timers.remove(reply);reply->deleteLater();if(--state->remaining==0)finish();});}
    QTimer::singleShot(7000,this,finish);
}
void Updater::fetch(const QStringList &urls,int index,const std::function<void(QByteArray)> &done,const QString &what){if(index>=urls.size()){emit failed("无法下载"+what+"，所有来源均失败。");return;}emit statusChanged("正在获取"+what+QString("（来源 %1/%2）").arg(index+1).arg(urls.size()));auto *reply=m_net.get(requestFor(urls[index]));connect(reply,&QNetworkReply::finished,this,[this,reply,urls,index,done,what]{auto bytes=reply->readAll();const int status=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();const bool ok=reply->error()==QNetworkReply::NoError&&status>=200&&status<300;reply->deleteLater();if(ok){done(bytes);return;}QTimer::singleShot(0,this,[this,urls,index,done,what]{fetch(urls,index+1,done,what);});});}
void Updater::beginDownload(const QStringList &urls,int index){
    if(index>=urls.size()){emit failed("所有下载源均下载失败或未通过校验，请稍后重试。");return;}
    const auto dir=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/updates";
    if(!QDir().mkpath(dir)){emit failed("无法创建更新暂存目录。");return;}
    const auto path=dir+"/LetsPlayMC-"+comparable(m_version)+"-verified."+(assetName().endsWith(".zip")?"zip":"tar.gz");
    auto file=std::make_shared<QSaveFile>(path);
    if(!file->open(QIODevice::WriteOnly)){emit failed("无法保存更新包："+file->errorString());return;}
    auto hash=std::make_shared<QCryptographicHash>(QCryptographicHash::Sha256);
    auto count=std::make_shared<qint64>(0);
    emit statusChanged(QString("正在下载新版本（来源 %1/%2）…").arg(index+1).arg(urls.size()));
    auto *reply=m_net.get(requestFor(urls[index]));
    reply->setReadBufferSize(256*1024);
    auto consume=[reply,file,hash,count]{
        const auto bytes=reply->readAll();*count+=bytes.size();
        if(*count>1024LL*1024*1024||file->write(bytes)!=bytes.size())return false;
        hash->addData(bytes);return true;
    };
    connect(reply,&QIODevice::readyRead,this,[reply,consume]{if(!consume())reply->abort();});
    connect(reply,&QNetworkReply::downloadProgress,this,&Updater::downloadProgress);
    connect(reply,&QNetworkReply::finished,this,[this,reply,urls,index,file,hash,consume,path]{
        const bool ok=reply->error()==QNetworkReply::NoError&&reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()==200&&consume();
        reply->deleteLater();
        if(!ok||hash->result().toHex()!=m_sha256.toLatin1()){
            file->cancelWriting();beginDownload(urls,index+1);return;
        }
        if(!file->commit()){emit failed("无法保存已校验的更新包。");return;}
        emit statusChanged("更新包已下载并通过 SHA-256 校验。");emit updateReady(path,comparable(m_version));
    });
}
namespace {
QString portableUpdateTarget(){
    const auto app=QCoreApplication::applicationDirPath();
#if defined(Q_OS_WIN)
    const auto root=QDir(app);
    if(root.exists(".letsplaymc-managed")||!root.exists("Qt6Core.dll"))return {};
    for(const auto *path:{"ProgramFiles","ProgramFiles(x86)","ProgramW6432"}){
        const auto folder=QDir::fromNativeSeparators(qEnvironmentVariable(path));
        if(!folder.isEmpty()&&(app.compare(folder,Qt::CaseInsensitive)==0||app.startsWith(folder+"/",Qt::CaseInsensitive)))return {};
    }
    return app;
#elif defined(Q_OS_MACOS)
    const auto bundle=QDir(app+"/../..").canonicalPath();
    return bundle.endsWith(".app")&&QFileInfo(bundle+"/Contents/MacOS/LetsPlayMC").isFile()?bundle:QString{};
#elif defined(Q_OS_LINUX)
    const auto root=QDir(app+"/..").canonicalPath();
    if(root.isEmpty()||root=="/"||root=="/opt/letsplaymc"||root=="/usr"||root.startsWith("/usr/"))return {};
    return QFileInfo(root+"/LetsPlayMC.sh").isExecutable()&&!QFileInfo(root+"/.letsplaymc-managed").exists()?root:QString{};
#else
    return {};
#endif
}
}
bool Updater::canApplyUpdate() const {
    const auto target=portableUpdateTarget();
    return !target.isEmpty()&&QFileInfo(QFileInfo(target).absolutePath()).isWritable();
}
bool Updater::launchVerifiedUpdate(const QString &archivePath,qint64 processId,QString *error){
    auto fail=[error](const QString &reason){if(error)*error=reason;return false;};
    if(!canApplyUpdate())return fail("当前安装目录由系统管理或不可写，请通过原安装渠道升级。");
    if(!QFileInfo(archivePath).isFile()||m_sha256.size()!=64)return fail("未找到已校验的更新包。");
    const auto dir=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/updates";
    const auto target=portableUpdateTarget();
    QTemporaryDir check(QFileInfo(target).absolutePath()+"/.letsplaymc-write-test-XXXXXX");
    if(!check.isValid())return fail("应用目录旁无法创建更新暂存目录。");
#if defined(Q_OS_WIN)
    const QString name="apply-update.ps1";
#else
    const QString name="apply-update.sh";
#endif
    QFile resource(":/assets/"+name);
    if(!resource.open(QIODevice::ReadOnly))return fail("无法读取更新脚本。");
    const auto bytes=resource.readAll();
    const auto script=dir+"/"+name;
    QSaveFile file(script);
    if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit())return fail("无法保存更新脚本。");
    const auto log=dir+"/last-error.txt";
    QFile::remove(log);
#if defined(Q_OS_WIN)
    const auto program=QDir::fromNativeSeparators(qEnvironmentVariable("SystemRoot"))+"/System32/WindowsPowerShell/v1.0/powershell.exe";
    const QStringList args={"-NoProfile","-ExecutionPolicy","Bypass","-WindowStyle","Hidden","-File",script,
        "-WaitFor",QString::number(processId),"-Archive",archivePath,"-Target",target,"-Log",log};
#else
    const QString program="/bin/sh";
# if defined(Q_OS_MACOS)
    const QString platform="mac";
# else
    const QString platform="linux";
# endif
    const QStringList args={script,QString::number(processId),archivePath,target,log,platform};
#endif
    if(!QProcess::startDetached(program,args,dir))return fail("无法启动更新程序。");
    return true;
}
