#include "javadiscovery.h"
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QSet>
#include <QThreadPool>
#include <QtConcurrent/QtConcurrentRun>
#include <QVersionNumber>
#include <algorithm>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

JavaRuntime JavaDiscovery::inspect(const QString &executable,const QString &source) {
    JavaRuntime runtime;runtime.source=source;
    QString path=executable;if(!QFileInfo(path).isAbsolute())path=QStandardPaths::findExecutable(path);
    QFileInfo file(path);if(path.isEmpty()||!file.isFile()||!file.isExecutable())return runtime;
    runtime.path=file.canonicalFilePath();
    QProcess process;process.setProcessChannelMode(QProcess::MergedChannels);
#ifdef Q_OS_WIN
    process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args){args->flags|=CREATE_NO_WINDOW;});
#endif
    process.start(runtime.path,{"-XshowSettings:properties","-version"});
    if(!process.waitForFinished(4500)){process.kill();process.waitForFinished(1000);return {};}
    const QString output=QString::fromUtf8(process.readAll());
    auto prop=[&](const QString &name){return QRegularExpression("(?m)^\\s*"+QRegularExpression::escape(name)+"\\s*=\\s*([^\\r\\n]+)").match(output).captured(1).trimmed();};
    runtime.version=prop("java.version");runtime.vendor=prop("java.vendor");runtime.architecture=prop("os.arch");
    if(runtime.version.isEmpty())runtime.version=QRegularExpression("(?:version\\s+\"|openjdk\\s+)([0-9][^\"\\s]*)").match(output).captured(1);
    auto parts=runtime.version.split('.');runtime.major=parts.value(0).toInt();if(runtime.major==1)runtime.major=parts.value(1).toInt();
    runtime.is64Bit=prop("sun.arch.data.model")=="64"||runtime.architecture.contains("64")||output.contains("64-Bit");
    if(process.exitCode()!=0||runtime.major<8)return {};
    return runtime;
}

QList<JavaRuntime> JavaDiscovery::discover(const QStringList &extraRoots) {
    QMap<QString,QString> candidates;
    auto add=[&](QString path,const QString &source){
#ifdef Q_OS_WIN
        if(QFileInfo(path).isDir())path=QDir(path).filePath("bin/java.exe");
#else
        if(QFileInfo(path).isDir())path=QDir(path).filePath("bin/java");
#endif
        const auto file=QFileInfo(path);const QString canonical=file.canonicalFilePath();if(file.isFile()&&!canonical.isEmpty())candidates.insert(canonical,source);
    };
    QSettings settings;const auto cache=settings.value("java/discoveredPaths").toStringList();for(const auto &path:cache)add(path,"上次检测（重新验证）");add(settings.value("java/path").toString(),"手动指定");
    for(const auto &env:{"JAVA_HOME","JDK_HOME","JRE_HOME"})if(!qEnvironmentVariable(env).isEmpty())add(qEnvironmentVariable(env),QString::fromLatin1(env));
    for(auto path:qEnvironmentVariable("PATH").split(QDir::listSeparator(),Qt::SkipEmptyParts)){
        path=path.trimmed();if(path.startsWith('"')&&path.endsWith('"'))path=path.mid(1,path.size()-2);
#ifdef Q_OS_WIN
        add(QDir(path).filePath("java.exe"),"PATH");
#else
        add(QDir(path).filePath("java"),"PATH");
#endif
    }
    QStringList roots=extraRoots;
#ifdef Q_OS_WIN
    for(const auto &base:{qEnvironmentVariable("ProgramFiles"),qEnvironmentVariable("ProgramFiles(x86)"),qEnvironmentVariable("LOCALAPPDATA")})for(const auto &vendor:{"Java","Eclipse Adoptium","Eclipse Foundation","Microsoft","Zulu","BellSoft","Amazon Corretto","Programs"})if(!base.isEmpty())roots<<QDir(base).filePath(vendor);
    const QString roaming=qEnvironmentVariable("APPDATA"),local=qEnvironmentVariable("LOCALAPPDATA");
    for(const auto &folder:{".minecraft/runtime","PrismLauncher/java","ModrinthApp/meta/java_versions"})if(!roaming.isEmpty())roots<<QDir(roaming).filePath(folder);
    if(!local.isEmpty())roots<<local+"/.ftba/bin/runtime"<<local+"/Packages/Microsoft.4297127D64EC6_8wekyb3d8bbwe/LocalCache/Local/runtime";
    for(const auto &folder:{"Minecraft Launcher/runtime","Minecraft/runtime"})if(!qEnvironmentVariable("ProgramFiles(x86)").isEmpty())roots<<QDir(qEnvironmentVariable("ProgramFiles(x86)")).filePath(folder);
    roots<<QDir::homePath()+"/curseforge/minecraft/Install/runtime"<<QDir::homePath()+"/Documents/Curse/Minecraft/Install/runtime";
    for(const auto &registry:{QString("HKEY_LOCAL_MACHINE\\SOFTWARE\\JavaSoft"),QString("HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\JavaSoft"),QString("HKEY_LOCAL_MACHINE\\SOFTWARE\\Eclipse Adoptium")}){
        std::function<void(QString,int)> visit=[&](const QString &key,int depth){if(depth>4)return;QSettings reg(key,QSettings::NativeFormat);for(const auto &value:{"JavaHome","Path","InstallationPath"}){const QString path=reg.value(value).toString();if(!path.isEmpty())add(path,"系统注册表");}for(const auto &child:reg.childGroups())visit(key+"\\"+child,depth+1);};visit(registry,0);
    }
#elif defined(Q_OS_MACOS)
    roots<<"/Library/Java/JavaVirtualMachines"<<QDir::homePath()+"/Library/Java/JavaVirtualMachines"<<"/opt/homebrew/opt"<<"/usr/local/opt";
#else
    roots<<"/usr/lib/jvm"<<"/usr/java"<<"/opt/java"<<"/opt/jdk";
#endif
    roots<<QDir::homePath()+"/.jdks"<<QDir::homePath()+"/.sdkman/candidates/java"<<QDir::homePath()+"/.minecraft/runtime"<<QDir::homePath()+"/AppData/Roaming/.minecraft/runtime";
    int visited=0;QSet<QString> seen;
    std::function<void(QString,int)> walk=[&](const QString &path,int depth){if(depth>5||++visited>6000||candidates.size()>128)return;QFileInfo fi(path);const auto canonical=fi.canonicalFilePath();if(canonical.isEmpty()||seen.contains(canonical)||!fi.isDir())return;seen.insert(canonical);add(path,"常用目录 / 游戏内置运行时");add(QDir(path).filePath("Contents/Home"),"macOS JavaVM");for(const auto &dir:QDir(path).entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks))walk(dir.absoluteFilePath(),depth+1);};
    for(const auto &root:roots)walk(root,0);
    QList<JavaRuntime> runtimes;QStringList paths;
    QThreadPool pool;pool.setMaxThreadCount(4);QList<QFuture<JavaRuntime>> tasks;
    for(auto it=candidates.begin();it!=candidates.end();++it){const QString path=it.key(),source=it.value();tasks<<QtConcurrent::run(&pool,[path,source]{return inspect(path,source);});}
    for(auto &task:tasks){const auto runtime=task.result();if(runtime.major){runtimes<<runtime;paths<<runtime.path;}}
    std::sort(runtimes.begin(),runtimes.end(),[](const auto &a,const auto &b){if(a.is64Bit!=b.is64Bit)return a.is64Bit;return QVersionNumber::fromString(a.version)>QVersionNumber::fromString(b.version);});
    settings.setValue("java/discoveredPaths",paths);return runtimes;
}
int JavaDiscovery::requiredMajor(const QString &version){const auto v=QVersionNumber::fromString(version);if(v.majorVersion()>=26)return 25;if(v>=QVersionNumber(1,20,5))return 21;if(v>=QVersionNumber(1,18))return 17;if(v>=QVersionNumber(1,17))return 16;return 8;}
JavaRuntime JavaDiscovery::recommend(const QList<JavaRuntime> &runtimes,const QString &version,const QString &core,int minimum){const int gameMinimum=requiredMajor(version);const int required=qMax(gameMinimum,minimum);JavaRuntime best;int scoreBest=-10000;for(const auto &r:runtimes){if(r.major<required)continue;if(core.compare("forge",Qt::CaseInsensitive)==0&&gameMinimum==8&&r.major!=8)continue;const int score=(r.is64Bit?1000:0)+(r.major==required?500:0)-qAbs(r.major-required)*10;if(score>scoreBest){scoreBest=score;best=r;}}return best;}
