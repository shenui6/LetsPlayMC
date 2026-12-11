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
int compareVersion(QString a, QString b) {
    a=comparable(a).section('-',0,0); b=comparable(b).section('-',0,0);
    const auto aa=a.split('.'), bb=b.split('.');
    for(int i=0;i<qMax(aa.size(),bb.size());++i){bool okA=false,okB=false;int x=i<aa.size()?aa[i].toInt(&okA):0;int y=i<bb.size()?bb[i].toInt(&okB):0;if(!okA)x=0;if(!okB)y=0;if(x!=y)return x<y?-1:1;}
    return 0;
}
}
Updater::Updater(QObject *parent):QObject(parent){}
QString Updater::assetName() const {
#if defined(Q_OS_WIN) && defined(Q_PROCESSOR_X86_64)
    return "Windows-x64-portable.zip";
#elif defined(Q_OS_MACOS) && defined(Q_PROCESSOR_ARM_64)
    return "macOS-arm64-portable.zip";
#elif defined(Q_OS_MACOS)
    return "macOS-x86_64-portable.zip";
#elif defined(Q_OS_LINUX)
    return "Linux-x86_64-portable.tar.gz";
#else
    return {};
#endif
}
QStringList Updater::sourceUrls(const QString &url,const QString &preference,const QStringList &mirrors) const {
    QStringList result; const QStringList list=mirrors;
    auto addMirror=[&](const QString &m){const auto clean=m.trimmed().remove(QRegularExpression("/$"));if(!clean.isEmpty())result<<clean+"/"+url;};
    if(preference=="官方源")result<<url;
    else if(preference.startsWith("镜像：")){const auto host=preference.mid(3);if(list.contains(host))addMirror(host);result<<url;for(const auto &m:list)if(m!=host)addMirror(m);}
    else {for(const auto &m:list)addMirror(m);result<<url;}
    result.removeDuplicates();return result;
}
void Updater::checkForUpdates(bool userInitiated,bool includeDev){m_userInitiated=userInitiated;m_includeDev=includeDev;emit statusChanged(includeDev?"正在检查 GitHub 最新版本（含 dev）…":"正在检查 GitHub 最新稳定版…");fetchRelease();}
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
    m_version=m_release.value("tag_name").toString();
    if(m_version.isEmpty()){emit failed("GitHub 返回的版本信息缺少版本号。");return;}
    const QString current=QStringLiteral(LETSPLAYMC_VERSION);
    m_hasUpdate=compareVersion(m_version,current)>0||(m_includeDev&&m_version!=current&&compareVersion(m_version,current)==0);
    if(!m_hasUpdate){emit statusChanged("已是最新版本 v"+current);if(m_userInitiated)emit noUpdate();return;}
    emit statusChanged("发现新版本 v"+comparable(m_version));
    emit updateAvailable(comparable(m_version),m_release.value("body").toString());
}
void Updater::downloadAndInstall(const QString &preference,const QStringList &mirrors){if(!m_hasUpdate){emit failed("没有可下载的新版本，请先检查更新。");return;}m_preference=preference;m_mirrors=mirrors;const QString wanted=assetName();if(wanted.isEmpty()){emit failed("当前系统暂不支持自动更新。");return;}for(const auto &v:m_release.value("assets").toArray()){const auto o=v.toObject();if(o.value("name").toString().endsWith(wanted))m_assetUrl=o.value("browser_download_url").toString();}if(m_assetUrl.isEmpty()){emit failed("此版本没有适用于当前系统的便携包："+wanted);return;}fetchChecksums();}
void Updater::fetchChecksums(){QString sumsUrl;for(const auto &v:m_release.value("assets").toArray())if(v.toObject().value("name").toString()=="SHA256SUMS.txt")sumsUrl=v.toObject().value("browser_download_url").toString();if(sumsUrl.isEmpty()){emit failed("该 Release 没有 SHA256SUMS.txt，已停止更新以保护现有文件。");return;}fetch(QStringList{sumsUrl},0,[this](QByteArray bytes){const auto lines=QString::fromUtf8(bytes).split('\n');const auto asset=assetName();for(const auto &line:lines){const auto parts=line.trimmed().split(QRegularExpression("\\s+"));if(parts.size()>=2&&QString(parts.last()).remove('*').endsWith(asset)){m_sha256=parts.first().toLower();break;}}if(m_sha256.size()!=64){emit failed("校验文件中没有当前平台文件的 SHA-256。");return;}m_assetSources=sourceUrls(m_assetUrl,m_preference,m_mirrors);rankSources(m_assetSources,[this](QStringList ordered){beginDownload(ordered,0);});},"SHA256 校验文件");}
void Updater::rankSources(const QStringList &urls,const std::function<void(QStringList)> &done){
    if(!m_preference.startsWith("优先选择最快")||urls.size()<2){done(urls);return;}
    struct Probe { QStringList original, ranked; QHash<QNetworkReply*,QElapsedTimer> timers; QList<QPair<qint64,QString>> completed; int remaining=0; bool finished=false; std::function<void(QStringList)> callback; };
    auto state=std::make_shared<Probe>();state->original=urls;state->remaining=urls.size();state->callback=done;
    auto finish=[state]{if(state->finished)return;state->finished=true;std::sort(state->completed.begin(),state->completed.end(),[](const auto &a,const auto &b){return a.first<b.first;});for(const auto &item:state->completed)state->ranked<<item.second;for(const auto &url:state->original)if(!state->ranked.contains(url))state->ranked<<url;state->callback(state->ranked);};
    for(const auto &url:urls){auto *reply=m_net.head(requestFor(url));QElapsedTimer timer;timer.start();state->timers.insert(reply,timer);reply->setProperty("requestedSource",url);connect(reply,&QNetworkReply::finished,this,[state,reply,finish]{const int code=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();if(reply->error()==QNetworkReply::NoError&&code>=200&&code<400)state->completed.append({state->timers.value(reply).elapsed(),reply->property("requestedSource").toString()});state->timers.remove(reply);reply->deleteLater();if(--state->remaining==0)finish();});}
    QTimer::singleShot(7000,this,finish);
}
void Updater::fetch(const QStringList &urls,int index,const std::function<void(QByteArray)> &done,const QString &what){if(index>=urls.size()){emit failed("无法下载"+what+"，所有来源均失败。");return;}emit statusChanged("正在获取"+what+QString("（来源 %1/%2）").arg(index+1).arg(urls.size()));auto *reply=m_net.get(requestFor(urls[index]));connect(reply,&QNetworkReply::finished,this,[this,reply,urls,index,done,what]{auto bytes=reply->readAll();const int status=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();const bool ok=reply->error()==QNetworkReply::NoError&&status>=200&&status<300;reply->deleteLater();if(ok){done(bytes);return;}QTimer::singleShot(0,this,[this,urls,index,done,what]{fetch(urls,index+1,done,what);});});}
void Updater::beginDownload(const QStringList &urls,int index){if(index>=urls.size()){emit failed("更新包从所有下载源均未能成功校验，请稍后重试。");return;}emit statusChanged(QString("正在下载新版本（来源 %1/%2）…").arg(index+1).arg(urls.size()));auto *reply=m_net.get(requestFor(urls[index]));connect(reply,&QNetworkReply::downloadProgress,this,[this](qint64 got,qint64 total){emit downloadProgress(got,total);if(total>0)emit statusChanged(QString("正在下载新版本… %1% ").arg(got*100/total));});connect(reply,&QNetworkReply::finished,this,[this,reply,urls,index]{const auto bytes=reply->readAll();const bool ok=reply->error()==QNetworkReply::NoError&&reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()==200;const auto err=reply->errorString();reply->deleteLater();if(!ok){beginDownload(urls,index+1);return;}const auto hash=QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex();if(QString::fromLatin1(hash)!=m_sha256){emit statusChanged("该下载源的校验值不符，切换下一个来源…");beginDownload(urls,index+1);return;}const auto dir=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/updates";if(!QDir().mkpath(dir)){emit failed("无法创建更新暂存目录。");return;}const QString path=dir+"/LetsPlayMC-"+comparable(m_version)+"-verified."+(assetName().endsWith(".zip")?"zip":"tar.gz");QFile f(path);if(!f.open(QIODevice::WriteOnly)||f.write(bytes)!=bytes.size()){emit failed("无法保存已校验的更新包。");return;}f.close();emit statusChanged("更新包已下载并通过 SHA-256 校验。");emit updateReady(path,comparable(m_version));});}
bool Updater::launchVerifiedUpdate(const QString &archivePath,qint64 processId,QString *error){
    const QString dir=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/updates";
    if(!QFileInfo::exists(archivePath)){if(error)*error="已校验的更新包不存在。";return false;}
#if defined(Q_OS_WIN)
    const QString script=dir+"/apply-update.ps1";
    const QString target=QCoreApplication::applicationDirPath();
    auto psQuote=[](QString x){x.replace("'","''");return "'"+x+"'";};
    const QString body="$ErrorActionPreference='Stop'\n$pidToWait="+QString::number(processId)+"\n$archive="+psQuote(archivePath)+"\n$target="+psQuote(target)+"\n$stage=Join-Path $env:TEMP ('LetsPlayMC-update-'+[guid]::NewGuid().ToString())\ntry { Wait-Process -Id $pidToWait -ErrorAction SilentlyContinue; Expand-Archive -LiteralPath $archive -DestinationPath $stage -Force; $root=Get-ChildItem -LiteralPath $stage -Directory | Select-Object -First 1; if(-not $root){throw 'Update archive is empty'}; Get-ChildItem -LiteralPath $root.FullName -Force | ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $target -Recurse -Force }; Start-Process (Join-Path $target 'LetsPlayMC.exe') } finally { Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue }\n";
    QSaveFile file(script);const auto bytes=body.toUtf8();if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()){if(error)*error="无法准备更新应用程序。";return false;}file.commit();
    return QProcess::startDetached("powershell.exe",{"-NoProfile","-ExecutionPolicy","Bypass","-WindowStyle","Hidden","-File",script});
#elif defined(Q_OS_MACOS)
    const QString script=dir+"/apply-update.sh";
    const QString target=QDir(QCoreApplication::applicationDirPath()+"/../../..").absolutePath();
    auto quote=[](QByteArray x){x.replace("'", QByteArray("'\\''"));return QByteArray("'")+x+"'";};
    const QByteArray body="#!/bin/sh\nwhile kill -0 "+QByteArray::number(processId)+" 2>/dev/null; do sleep 1; done\nstage=$(mktemp -d)\nunzip -q "+quote(QFile::encodeName(archivePath))+" -d \"$stage\"\napp=$(find \"$stage\" -maxdepth 3 -name '*.app' -print -quit)\nif [ -n \"$app\" ]; then ditto \"$app\" "+quote(QFile::encodeName(target))+"; open "+quote(QFile::encodeName(target))+"; fi\nrm -rf \"$stage\"\n";
    QSaveFile file(script);if(!file.open(QIODevice::WriteOnly)||file.write(body)!=body.size()){if(error)*error="无法准备更新应用程序。";return false;}file.commit();QFile::setPermissions(script,QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner);return QProcess::startDetached("/bin/sh",{script});
#elif defined(Q_OS_LINUX)
    const QString script=dir+"/apply-update.sh";
    const QString target=QDir(QCoreApplication::applicationDirPath()+"/..").absolutePath();
    auto quote=[](QByteArray x){x.replace("'", QByteArray("'\\''"));return QByteArray("'")+x+"'";};
    const QByteArray body="#!/bin/sh\nwhile kill -0 "+QByteArray::number(processId)+" 2>/dev/null; do sleep 1; done\nstage=$(mktemp -d)\ntar -xzf "+quote(QFile::encodeName(archivePath))+" -C \"$stage\"\nroot=$(find \"$stage\" -mindepth 1 -maxdepth 1 -type d -print -quit)\ncp -a \"$root/.\" "+quote(QFile::encodeName(target))+"\n"+quote(QFile::encodeName(target+"/LetsPlayMC.sh"))+"\nrm -rf \"$stage\"\n";
    QSaveFile file(script);if(!file.open(QIODevice::WriteOnly)||file.write(body)!=body.size()){if(error)*error="无法准备更新应用程序。";return false;}file.commit();QFile::setPermissions(script,QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner|QFile::ReadGroup|QFile::ExeGroup|QFile::ReadOther|QFile::ExeOther);return QProcess::startDetached("/bin/sh",{script});
#else
    Q_UNUSED(processId);if(error)*error="当前平台的自动替换功能尚不可用，请手动解压更新包覆盖程序文件。";return false;
#endif
}
