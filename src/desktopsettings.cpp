#include "desktopsettings.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFontDatabase>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QXmlStreamWriter>

namespace {
constexpr auto key = "LetsPlayMC";
#ifndef Q_OS_WIN
QString loginFile() {
#ifdef Q_OS_MACOS
    return QDir::homePath()+"/Library/LaunchAgents/io.shenshui6.letsplaymc.plist";
#else
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)+"/autostart/io.shenshui6.LetsPlayMC.desktop";
#endif
}
#endif
}

QString DesktopSettings::launchCommand() {
    const QString executable=QCoreApplication::applicationFilePath();
#if defined(Q_OS_LINUX)
    const QString wrapper=QCoreApplication::applicationDirPath()+"/../LetsPlayMC.sh";
    if(QFileInfo(wrapper).isExecutable())return QDir::cleanPath(wrapper);
#endif
    return executable;
}

bool DesktopSettings::startsAtLogin() {
#ifdef Q_OS_WIN
    return QSettings("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run",QSettings::NativeFormat).contains(key);
#else
    return QFileInfo::exists(loginFile());
#endif
}

bool DesktopSettings::setStartsAtLogin(bool enabled) {
#ifdef Q_OS_WIN
    QSettings run("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run",QSettings::NativeFormat);
    if(enabled)run.setValue(key,'"'+QDir::toNativeSeparators(launchCommand())+"\" --background");
    else run.remove(key);
    run.sync();return run.status()==QSettings::NoError;
#else
    const QString path=loginFile();
    if(!enabled)return !QFileInfo::exists(path)||QFile::remove(path);
    if(!QDir().mkpath(QFileInfo(path).absolutePath()))return false;
    QSaveFile file(path);if(!file.open(QIODevice::WriteOnly))return false;
#ifdef Q_OS_MACOS
    QXmlStreamWriter xml(&file);xml.writeStartDocument();xml.writeStartElement("plist");xml.writeAttribute("version","1.0");xml.writeStartElement("dict");
    xml.writeTextElement("key","Label");xml.writeTextElement("string","io.shenshui6.letsplaymc");
    xml.writeTextElement("key","ProgramArguments");xml.writeStartElement("array");xml.writeTextElement("string",launchCommand());xml.writeTextElement("string","--background");xml.writeEndElement();
    xml.writeTextElement("key","RunAtLoad");xml.writeEmptyElement("true");xml.writeEndElement();xml.writeEndElement();xml.writeEndDocument();
    return !xml.hasError()&&file.commit();
#else
    QString escaped;
    for(QChar c:launchCommand()){
        if(c=='%' )escaped+='%';
        if(c=='\\'||c=='"'||c=='$'||c=='`')escaped+="\\\\";
        if(c=='\n'||c=='\r')return false;
        escaped+=c;
    }
    const auto bytes=("[Desktop Entry]\nType=Application\nName=LetsPlayMC\nExec=\""+escaped+"\" --background\nTerminal=false\n").toUtf8();
    return file.write(bytes)==bytes.size()&&file.commit();
#endif
#endif
}

QString DesktopSettings::preferredFont(const QString &id) {
    if(id=="system")return QFontDatabase::systemFont(QFontDatabase::GeneralFont).family();
    if(id=="pingfang"&&QFontDatabase::hasFamily("PingFang SC"))return "PingFang SC";
    if(id=="material")for(const auto &family:{"Roboto","Noto Sans"})if(QFontDatabase::hasFamily(family))return family;
    for(const auto &family:{"Source Han Sans SC","Source Han Sans CN","Noto Sans SC"})if(QFontDatabase::hasFamily(family))return family;
    return QFontDatabase::systemFont(QFontDatabase::GeneralFont).family();
}
