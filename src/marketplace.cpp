#include "marketplace.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QQueue>
#include <QRegularExpression>
#include <QTextDocument>
#include <QTimer>
#include <algorithm>
#include <memory>
#include <QUrlQuery>

namespace {
QStringList strings(const QJsonValue &value) {
    QStringList result;
    for (const auto &entry : value.toArray()) if (entry.isString()) result.append(entry.toString());
    return result;
}
QString text(const QJsonObject &object, const QString &key) { return object.value(key).toString(); }
QString cfLoader(const QString &loader) {
    if (loader.compare("forge", Qt::CaseInsensitive) == 0) return "1";
    if (loader.compare("fabric", Qt::CaseInsensitive) == 0) return "4";
    if (loader.compare("quilt", Qt::CaseInsensitive) == 0) return "5";
    if (loader.compare("neoforge", Qt::CaseInsensitive) == 0) return "6";
    return {};
}
QString cfCategory(const QString &category, bool plugin) {
    static const QMap<QString,QString> mods{{"adventure","422"},{"decoration","424"},{"utility","425"},
        {"technology","412"},{"magic","419"},{"worldgen","406"},{"library","421"},
        {"optimization","430"},{"storage","420"},{"food","423"}};
    static const QMap<QString,QString> plugins{{"admin-tools","6484"},{"economy","6485"},
        {"game-mechanics","6486"},{"minigame","6487"},{"protection","6488"}};
    return plugin ? plugins.value(category) : mods.value(category);
}
QVector<MarketplaceItem> modrinthItems(const QByteArray &body) {
    QVector<MarketplaceItem> result;
    const auto doc = QJsonDocument::fromJson(body);
    for (const auto &value : doc.object().value("hits").toArray()) {
        const auto o = value.toObject(); MarketplaceItem item;
        item.source="Modrinth"; item.id=text(o,"project_id"); item.slug=text(o,"slug");
        item.projectType=text(o,"project_type"); item.title=text(o,"title");
        item.description=text(o,"description"); item.iconUrl=text(o,"icon_url");
        item.modified=text(o,"date_modified"); item.categories=strings(o.value("categories"));
        item.gameVersions=strings(o.value("versions")); item.downloads=qint64(o.value("downloads").toDouble());
        result.append(item);
    }
    return result;
}
QVector<MarketplaceItem> curseForgeItems(const QByteArray &body,const QString &projectType) {
    QVector<MarketplaceItem> result;
    const auto doc=QJsonDocument::fromJson(body);
    for(const auto &value:doc.object().value("data").toArray()){
        const auto o=value.toObject();MarketplaceItem item;
        item.source="CurseForge";item.id=QString::number(o.value("id").toInteger());item.slug=text(o,"slug");
        item.projectType=projectType;item.title=text(o,"name");item.description=text(o,"summary");
        item.iconUrl=text(o.value("logo").toObject(),"url");item.modified=text(o,"dateModified");
        item.downloads=qint64(o.value("downloadCount").toDouble());
        const auto files=o.value("latestFiles").toArray();if(!files.isEmpty())item.latestVersion=text(files.first().toObject(),"displayName");
        for(const auto &category:o.value("categories").toArray())item.categories.append(text(category.toObject(),"slug"));
        result.append(item);
    }
    return result;
}
QString searchFacets(const QString &projectType,const QString &game,const QString &category,const QStringList &loaders){
    QJsonArray facets;auto single=[&](const QString &value){QJsonArray group;group.append(value);facets.append(group);};
    single("project_type:"+projectType);if(!game.isEmpty())single("versions:"+game);if(!category.isEmpty())single("categories:"+category);
    if(!loaders.isEmpty()){QJsonArray group;for(const auto &loader:loaders)group.append("categories:"+loader.toLower());facets.append(group);}
    return QString::fromUtf8(QJsonDocument(facets).toJson(QJsonDocument::Compact));
}
}

Marketplace::Marketplace(QObject *parent):QObject(parent){
    m_nameTimer.setSingleShot(true);m_nameTimer.setInterval(350);
    connect(&m_nameTimer,&QTimer::timeout,this,&Marketplace::processNextName);
}
Marketplace::~Marketplace(){if(m_output){m_output->cancelWriting();delete m_output;m_output=nullptr;}}
QNetworkRequest Marketplace::request(const QUrl &url,const QString &key) const{
    QNetworkRequest r(url);r.setHeader(QNetworkRequest::UserAgentHeader,QString("LetsPlayMC/%1 (https://github.com/shenui6/LetsPlayMC)").arg(QStringLiteral(LETSPLAYMC_VERSION)));
    r.setTransferTimeout(20000);r.setRawHeader("Accept","application/json");if(!key.isEmpty())r.setRawHeader("x-api-key",key.toUtf8());return r;
}
void Marketplace::search(const QString &source,const QString &projectType,const QString &query,
                         const QString &gameVersion,const QString &category,const QStringList &loaders,const QString &key,const QString &sort,int offset){
    ++m_generation;m_pendingSearch=0;m_searchErrors.clear();m_searchItems.clear();m_searchSort=sort;const auto generation=m_generation;
    const bool useModrinth=source=="全部"||source=="Modrinth";
    const bool useCurseForge=source=="全部"||source=="CurseForge";
    const bool curseForgeHasPlatformFilter=projectType!="plugin"||loaders.isEmpty();
    const bool searchCurse=useCurseForge&&!key.isEmpty()&&curseForgeHasPlatformFilter;
    if(useModrinth)++m_pendingSearch;
    if(searchCurse)++m_pendingSearch;
    if(useCurseForge&&!curseForgeHasPlatformFilter)m_searchErrors<<"CurseForge 无法按 Paper、Spigot 或 Bukkit 分别筛选，请使用 Modrinth。";
    else if(useCurseForge&&key.isEmpty())m_searchErrors<<"CurseForge 需要 API Key，请到设置配置。";
    if(m_pendingSearch==0){emit searchFinished({},m_searchErrors.join("\n"));return;}
    if(useModrinth)searchModrinth(generation,projectType,query,gameVersion,category,loaders,sort,offset);
    if(searchCurse)searchCurseForge(generation,projectType,query,gameVersion,category,loaders,key,sort,offset);
}
void Marketplace::completeSearch(quint64 generation,const QVector<MarketplaceItem> &items,const QString &error){
    if(generation!=m_generation)return;
    m_searchItems+=items;if(!error.isEmpty())m_searchErrors<<error;
    if(--m_pendingSearch>0)return;
    if(m_searchSort=="downloads")std::stable_sort(m_searchItems.begin(),m_searchItems.end(),[](const auto &a,const auto &b){return a.downloads>b.downloads;});
    emit searchFinished(m_searchItems,m_searchErrors.join("\n"));
}
void Marketplace::searchModrinth(quint64 generation,const QString &type,const QString &query,const QString &game,const QString &category,const QStringList &loaders,const QString &sort,int offset){
    QUrl url("https://api.modrinth.com/v2/search");QUrlQuery q;q.addQueryItem("query",query);q.addQueryItem("limit","50");q.addQueryItem("offset",QString::number(qMax(0,offset)));q.addQueryItem("index",sort);
    q.addQueryItem("facets",searchFacets(type,game,category,loaders));url.setQuery(q);
    auto *reply=m_network.get(request(url));connect(reply,&QNetworkReply::finished,this,[this,reply,generation]{const auto body=reply->readAll();const QString error=reply->error()==QNetworkReply::NoError?QString():"Modrinth: "+reply->errorString();reply->deleteLater();completeSearch(generation,error.isEmpty()?modrinthItems(body):QVector<MarketplaceItem>{},error);});
}
void Marketplace::searchCurseForge(quint64 generation,const QString &type,const QString &query,const QString &game,const QString &category,const QStringList &loaders,const QString &key,const QString &sort,int offset){
    QUrl url("https://api.curseforge.com/v1/mods/search");QUrlQuery q;q.addQueryItem("gameId","432");q.addQueryItem("classId",type=="plugin"?"5":"6");q.addQueryItem("searchFilter",query);q.addQueryItem("pageSize","50");q.addQueryItem("index",QString::number(qMax(0,offset)));if(!game.isEmpty())q.addQueryItem("gameVersion",game);
    if(sort!="relevance"){
        q.addQueryItem("sortField",sort=="downloads"?"6":sort=="newest"?"11":"3");
        q.addQueryItem("sortOrder","desc");
    }
    const QString cat=cfCategory(category,type=="plugin");if(!cat.isEmpty())q.addQueryItem("categoryId",cat);if(!loaders.isEmpty()){const auto loader=cfLoader(loaders.first());if(!loader.isEmpty())q.addQueryItem("modLoaderType",loader);}url.setQuery(q);
    auto *reply=m_network.get(request(url,key));connect(reply,&QNetworkReply::finished,this,[this,reply,generation,type]{const auto body=reply->readAll();const QString error=reply->error()==QNetworkReply::NoError?QString():"CurseForge: "+reply->errorString();reply->deleteLater();completeSearch(generation,error.isEmpty()?curseForgeItems(body,type):QVector<MarketplaceItem>{},error);});
}
void Marketplace::prepareDownload(const MarketplaceItem &item,const QString &game,const QStringList &loaders,const QString &key){
    if(item.source=="CurseForge"){if(item.projectType=="plugin"&&!loaders.isEmpty()){emit filesReady(item,{},"CurseForge 无法验证所选插件平台，请使用 Modrinth。");return;}if(key.isEmpty()){emit filesReady(item,{},"CurseForge API Key 未配置。请在 CurseForge 开发者控制台申请个人密钥后，在此会话内输入；LetsPlayMC 不会保存或内置密钥。");return;}fetchCurseForgeDownload(item,game,loaders,key);return;}
    QUrl url("https://api.modrinth.com/v2/project/"+item.id+"/version");QUrlQuery q;if(!game.isEmpty())q.addQueryItem("game_versions",QJsonDocument(QJsonArray{game}).toJson(QJsonDocument::Compact));if(!loaders.isEmpty())q.addQueryItem("loaders",QJsonDocument(QJsonArray::fromStringList(loaders)).toJson(QJsonDocument::Compact));url.setQuery(q);
    auto *reply=m_network.get(request(url));connect(reply,&QNetworkReply::finished,this,[this,reply,item]{const auto body=reply->readAll();const QString error=reply->error()==QNetworkReply::NoError?QString():reply->errorString();reply->deleteLater();if(!error.isEmpty()){emit filesReady(item,{},"Modrinth 版本查询失败："+error);return;}QVector<MarketplaceFile> result;const auto versions=QJsonDocument::fromJson(body).array();for(const auto &value:versions){const auto v=value.toObject();const auto files=v.value("files").toArray();for(const auto &entry:files){const auto file=entry.toObject();if(!file.value("primary").toBool()&&!result.isEmpty())continue;MarketplaceFile f;f.name=text(file,"filename");f.version=text(v,"version_number");f.url=text(file,"url");f.modified=text(v,"date_published");f.downloads=qint64(v.value("downloads").toDouble());if(!f.url.isEmpty())result.append(f);if(result.size()>=100)break;}if(result.size()>=100)break;}if(result.isEmpty()){emit filesReady(item,{},"没有找到符合当前 Minecraft 版本 / 加载器的文件。");return;}emit filesReady(item,result,{});});
}
void Marketplace::fetchCurseForgeDownload(const MarketplaceItem &item,const QString &game,const QStringList &loaders,const QString &key){
    QUrl url(QString("https://api.curseforge.com/v1/mods/%1/files").arg(item.id));QUrlQuery q;q.addQueryItem("pageSize","50");q.addQueryItem("index","0");q.addQueryItem("sortField","4");q.addQueryItem("sortOrder","desc");if(!game.isEmpty())q.addQueryItem("gameVersion",game);if(!loaders.isEmpty()){const auto loader=cfLoader(loaders.first());if(!loader.isEmpty())q.addQueryItem("modLoaderType",loader);}url.setQuery(q);
    auto *reply=m_network.get(request(url,key));connect(reply,&QNetworkReply::finished,this,[this,reply,item,key]{const auto body=reply->readAll();const QString error=reply->error()==QNetworkReply::NoError?QString():reply->errorString();reply->deleteLater();if(!error.isEmpty()){emit filesReady(item,{},"CurseForge 文件列表获取失败："+error);return;}QVector<MarketplaceFile> result;const auto files=QJsonDocument::fromJson(body).object().value("data").toArray();for(const auto &value:files){const auto f=value.toObject();if(!f.value("isAvailable").toBool(true))continue;MarketplaceFile file;file.name=text(f,"fileName");file.version=text(f,"displayName");file.modified=text(f,"fileDate");file.downloads=qint64(f.value("downloadCount").toDouble());file.url=text(f,"downloadUrl");if(file.url.isEmpty()){const auto fileId=QString::number(f.value("id").toInteger());QUrl downloadUrl(QString("https://api.curseforge.com/v1/mods/%1/files/%2/download-url").arg(item.id,fileId));auto *downloadReply=m_network.get(request(downloadUrl,key));connect(downloadReply,&QNetworkReply::finished,this,[this,downloadReply,item,file]() mutable {const auto data=QJsonDocument::fromJson(downloadReply->readAll()).object();const QString err=downloadReply->error()==QNetworkReply::NoError?QString():downloadReply->errorString();downloadReply->deleteLater();file.url=data.value("data").toString();if(!file.url.isEmpty())emit filesReady(item,{file},{});else if(err.isEmpty())emit filesReady(item,{},"CurseForge 未返回下载链接。"+err);});continue;}result.append(file);}if(!result.isEmpty())emit filesReady(item,result,{});else if(files.isEmpty())emit filesReady(item,{},"没有找到符合当前 Minecraft 版本 / 加载器的文件。");});
}
void Marketplace::download(const QString &url,const QString &destination){
    if(m_output)return;
    m_outputPath=destination;m_output=new QSaveFile(destination);if(!m_output->open(QIODevice::WriteOnly)){delete m_output;m_output=nullptr;emit downloadFinished({},"无法创建目标文件："+destination);return;}
    auto *reply=m_network.get(request(QUrl(url)));connect(reply,&QNetworkReply::downloadProgress,this,&Marketplace::downloadProgress);
    connect(reply,&QIODevice::readyRead,this,[this,reply]{if(m_output&&m_output->write(reply->readAll())<0){reply->abort();}});
    connect(reply,&QNetworkReply::finished,this,[this,reply]{if(m_output&&reply->error()==QNetworkReply::NoError&&m_output->write(reply->readAll())>=0&&m_output->commit()){delete m_output;m_output=nullptr;reply->deleteLater();emit downloadFinished(m_outputPath,{});return;}const QString error=reply->errorString();if(m_output){m_output->cancelWriting();delete m_output;m_output=nullptr;}reply->deleteLater();emit downloadFinished({},"下载失败："+error);});
}

ModSide Marketplace::declaredModSide(const QString &client,const QString &server){
    const auto supported=[](const QString &side){return side=="required"||side=="optional";};
    if(server=="unsupported"&&supported(client))return ModSide::Client;
    if(client=="unsupported"&&supported(server))return ModSide::Server;
    if(supported(client)&&supported(server))return ModSide::Universal;
    return ModSide::Unknown;
}
void Marketplace::resolveModSides(const QHash<QString,QString> &hashes,std::function<void(QHash<QString,ModSide>)> done){
    if(hashes.isEmpty()){done({});return;}
    auto query=request(QUrl("https://api.modrinth.com/v2/version_files"));
    query.setHeader(QNetworkRequest::ContentTypeHeader,"application/json");
    auto values=hashes.values();values.removeDuplicates();
    auto *reply=m_network.post(query,QJsonDocument(QJsonObject{{"hashes",QJsonArray::fromStringList(values)},{"algorithm","sha512"}}).toJson(QJsonDocument::Compact));
    connect(reply,&QNetworkReply::finished,this,[this,reply,hashes,done=std::move(done)]{
        const auto matches=reply->error()==QNetworkReply::NoError?QJsonDocument::fromJson(reply->readAll()).object():QJsonObject{};
        reply->deleteLater();
        QHash<QString,QStringList> projectPaths;
        for(auto it=hashes.cbegin();it!=hashes.cend();++it){
            const auto id=matches.value(it.value()).toObject().value("project_id").toString();
            if(!id.isEmpty())projectPaths[id]<<it.key();
        }
        const auto ids=projectPaths.keys();
        if(ids.isEmpty()){done({});return;}
        struct Lookup { int pending=0;QHash<QString,ModSide> sides; };
        auto lookup=std::make_shared<Lookup>();lookup->pending=(ids.size()+49)/50;
        for(int offset=0;offset<ids.size();offset+=50){
            QUrl url("https://api.modrinth.com/v2/projects");QUrlQuery params;
            params.addQueryItem("ids",QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(ids.mid(offset,50))).toJson(QJsonDocument::Compact)));url.setQuery(params);
            auto *projects=m_network.get(request(url));
            connect(projects,&QNetworkReply::finished,this,[projects,projectPaths,lookup,done]{
                const auto result=projects->error()==QNetworkReply::NoError?QJsonDocument::fromJson(projects->readAll()).array():QJsonArray{};
                projects->deleteLater();
                for(const auto &value:result){
                    const auto project=value.toObject();if(project.value("project_type").toString()!="mod")continue;
                    const auto side=declaredModSide(project.value("client_side").toString(),project.value("server_side").toString());
                    if(side==ModSide::Unknown)continue;
                    for(const auto &path:projectPaths.value(project.value("id").toString()))lookup->sides.insert(path,side);
                }
                if(--lookup->pending==0)done(lookup->sides);
            });
        }
    });
}
void Marketplace::resolveMcmodName(const QString &key){const auto clean=key.trimmed();if(clean.isEmpty())return;const auto id=clean.toLower();if(m_nameCache.contains(id)){emit translatedName(clean,m_nameCache.value(id));return;}if(m_nameQueued.contains(id)||m_nameInFlight.contains(id))return;m_nameQueue.enqueue(clean);m_nameQueued.insert(id);if(!m_nameTimer.isActive())m_nameTimer.start();}
void Marketplace::processNextName(){if(m_nameQueue.isEmpty())return;const QString key=m_nameQueue.dequeue(),id=key.toLower();m_nameQueued.remove(id);m_nameInFlight.insert(id);QUrl url("https://search.mcmod.cn/s");QUrlQuery query;query.addQueryItem("key",key);url.setQuery(query);auto htmlRequest=request(url);htmlRequest.setRawHeader("Accept","text/html");auto *reply=m_network.get(htmlRequest);connect(reply,&QNetworkReply::finished,this,[this,reply,key,id]{const auto body=reply->readAll();reply->deleteLater();m_nameInFlight.remove(id);QString localized;if(reply->error()==QNetworkReply::NoError){const QString html=QString::fromUtf8(body);const auto match=QRegularExpression(R"(<a[^>]+href=["'](?:https?:)?//(?:www\.)?mcmod\.cn/class/\d+\.html["'][^>]*>(.*?)</a>)",QRegularExpression::CaseInsensitiveOption|QRegularExpression::DotMatchesEverythingOption).match(html);if(match.hasMatch()){QTextDocument doc;doc.setHtml(match.captured(1));localized=doc.toPlainText().simplified();localized.replace(QRegularExpression(R"(^\[[^\]]+\]\s*)"),"");localized.remove(QRegularExpression(R"(\s*\([^()]*\)\s*$)"));if(!localized.contains(QRegularExpression("[\\x{4e00}-\\x{9fff}]")))localized.clear();}}m_nameCache.insert(id,localized);emit translatedName(key,localized);if(!m_nameQueue.isEmpty())m_nameTimer.start();});}
