#include "jarinspection.h"
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <archive.h>
#include <archive_entry.h>
#include <yaml-cpp/yaml.h>
#include <functional>
#include <memory>

namespace {
struct JarData {QStringList names;QMap<QString,QByteArray> text;bool paper=false,spigot=false,nms=false,complete=true;QString error;};
JarData read(const QString &path,bool classes) {
    JarData data;QFileInfo f(path);if(f.size()>2LL*1024*1024*1024){data.error="JAR 超过 2 GiB";return data;}
    std::unique_ptr<archive,decltype(&archive_read_free)> a(archive_read_new(),archive_read_free);archive_read_support_format_zip(a.get());archive_read_support_filter_none(a.get());
    if(archive_read_open_filename_w(a.get(),path.toStdWString().c_str(),65536)!=ARCHIVE_OK){data.error="无法读取 JAR";return data;}
    archive_entry *entry=nullptr;int n=0,result;qsizetype budget=32*1024*1024;
    while((result=archive_read_next_header(a.get(),&entry))==ARCHIVE_OK){if(++n>30000){data.error="JAR 条目超限";return data;}const QString name=QString::fromUtf8(archive_entry_pathname(entry));data.names<<name;const bool descriptor=name=="META-INF/MANIFEST.MF"||name=="plugin.yml"||name=="paper-plugin.yml"||name=="fabric-server-launch.properties"||name=="install_profile.json"||name=="version.json"||(!classes&&(name=="META-INF/versions.list"||name=="install.properties"));const bool cls=classes&&name.endsWith(".class");const auto size=archive_entry_size(entry);
        if((descriptor||cls)&&size>=0&&size<=2*1024*1024&&(!cls||budget>=size)){
            QByteArray bytes;char buffer[16384];la_ssize_t count;while((count=archive_read_data(a.get(),buffer,sizeof(buffer)))>0){bytes.append(buffer,int(count));if(bytes.size()>2*1024*1024){data.error="JAR 元数据超限";return data;}}if(count<0){data.error="损坏的 JAR 数据";return data;}if(descriptor)data.text[name]=bytes;if(cls){budget-=bytes.size();data.paper|=bytes.contains("io/papermc/paper/")||bytes.contains("com/destroystokyo/paper/");data.spigot|=bytes.contains("org/spigotmc/");data.nms|=bytes.contains("net/minecraft/")||bytes.contains("org/bukkit/craftbukkit/");}
        }else {if(cls)data.complete=false;if(archive_read_data_skip(a.get())<ARCHIVE_OK){data.error="损坏的 JAR 条目";return data;}}
    }if(result!=ARCHIVE_EOF)data.error="JAR 目录不完整";return data;
}
QString mainClass(const QByteArray &manifest){const QString unfolded=QString::fromUtf8(manifest).replace("\r\n ","").replace("\n ","");return QRegularExpression("(?im)^Main-Class:\\s*([^\\r\\n]+)").match(unfolded).captured(1).trimmed();}
}
static QString detectGameVersion(const JarData &jar,bool fabric) {
    static const QRegularExpression version(R"(^(?:[0-9]{1,3}[.][0-9]{1,3}(?:[.][0-9]{1,3})?(?:-(?:pre|rc|snapshot)[-0-9.]*)?|[0-9]{2}w[0-9]{2}[a-z])$)");
    QSet<QString> candidates;
    auto add=[&](const QString &value){const auto v=value.trimmed();if(version.match(v).hasMatch())candidates.insert(v);};
    const auto json=QJsonDocument::fromJson(jar.text.value("version.json")).object();
    const auto id=json.value("id").toString();
    add(version.match(id).hasMatch()?id:json.value("name").toString());
    for(const auto &line:jar.text.value("META-INF/versions.list").split(char(10))){
        const auto fields=line.trimmed().split(char(9));
        if(fields.size()==3)add(QString::fromUtf8(fields[1]));
    }
    if(fabric){
        for(const auto &file:{"install.properties","fabric-server-launch.properties"}){
            for(const auto &line:jar.text.value(file).split(char(10))){
                const auto equals=line.indexOf('=');
                if(equals>0&&line.left(equals).trimmed()=="game-version")add(QString::fromUtf8(line.mid(equals+1)));
            }
        }
    }
    return candidates.size()==1?*candidates.cbegin():QString();
}
CoreCapabilities JarInspection::knownCore(const QString &core){CoreCapabilities c;c.valid=true;if(core=="paper"||core=="purpur"||core=="leaf")c.pluginApi="paper";if(core=="spigot")c.pluginApi="spigot";if(core=="bukkit")c.pluginApi="bukkit";if(core=="fabric"||core=="forge"||core=="neoforge")c.modLoader=core;c.evidence="所选官方核心的已知扩展接口";return c;}
CoreCapabilities JarInspection::core(const QString &path){const auto jar=read(path,false);CoreCapabilities c;c.mainClass=mainClass(jar.text.value("META-INF/MANIFEST.MF"));if(!jar.error.isEmpty()){c.evidence=jar.error;return c;}c.valid=!c.mainClass.isEmpty();QString names=jar.names.join('\n');QString text=QString::fromUtf8(jar.text.value("META-INF/MANIFEST.MF"))+"\n"+c.mainClass;
    if(names.contains("io/papermc/paper/")||names.contains("io/papermc/paperclip/")||text.contains("paperclip",Qt::CaseInsensitive)||text.contains("Paper",Qt::CaseInsensitive))c.pluginApi="paper";
    else if(names.contains("org/spigotmc/")||text.contains("Spigot",Qt::CaseInsensitive))c.pluginApi="spigot";
    else if(names.contains("org/bukkit/")||text.contains("CraftBukkit",Qt::CaseInsensitive))c.pluginApi="bukkit";
    if(names.contains("net/fabricmc/")||jar.text.contains("fabric-server-launch.properties"))c.modLoader="fabric";
    else if(names.contains("net/neoforged/")||text.contains("neoforge",Qt::CaseInsensitive))c.modLoader="neoforge";
    else if(names.contains("net/minecraftforge/")||text.contains("minecraftforge",Qt::CaseInsensitive))c.modLoader="forge";
    if(jar.text.contains("install_profile.json")){c.valid=false;c.evidence="检测到安装器，请先安装服务端后再导入启动 JAR";return c;}
    if(c.valid)c.gameVersion=detectGameVersion(jar,c.modLoader=="fabric");
    c.evidence=c.valid?QString("Main-Class: %1；插件 API：%2；Mod 加载器：%3").arg(c.mainClass,c.pluginApi.isEmpty()?"未检测到":c.pluginApi,c.modLoader.isEmpty()?"未检测到":c.modLoader):"没有可运行的 Main-Class，不是独立启动核心";return c;
}
PluginMetadata JarInspection::plugin(const QString &path){PluginMetadata p;const auto jar=read(path,true);if(!jar.error.isEmpty()){p.error=jar.error;return p;}const bool paper=jar.text.contains("paper-plugin.yml");const auto bytes=jar.text.value(paper?"paper-plugin.yml":"plugin.yml");try{const YAML::Node y=YAML::Load(bytes.toStdString());if(!y.IsMap()){p.error="插件描述文件不是 YAML 对象";return p;}auto scalar=[&](const char *key){const auto node=y[key];return node&&node.IsScalar()?QString::fromStdString(node.Scalar()):QString();};p.name=scalar("name");p.version=scalar("version");p.apiVersion=scalar("api-version");p.description=scalar("description");p.api=paper||jar.paper?"paper":jar.spigot?"spigot":"bukkit";p.usesNms=jar.nms;p.scanComplete=jar.complete;
        if(p.name.isEmpty()){p.error="插件描述文件缺少 name";return p;}if(const auto deps=y["depend"];deps&&deps.IsSequence())for(const auto &d:deps)if(d.IsScalar())p.dependencies<<QString::fromStdString(d.Scalar());
        if(paper){const auto deps=y["dependencies"];if(deps&&deps.IsMap())for(const auto &phase:deps){if(!phase.second.IsMap())continue;for(const auto &d:phase.second){const auto required=d.second["required"];if(!required||!required.IsScalar()||required.as<bool>())p.dependencies<<QString::fromStdString(d.first.Scalar());}}}
    }catch(const YAML::Exception &){p.error="插件 YAML 元数据无效";}p.dependencies.removeDuplicates();return p;}
