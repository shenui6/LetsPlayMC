#include "extensioncheck.h"
#include "jarinspection.h"
#include <QVersionNumber>
#include <QRegularExpression>

ExtensionCompatibility ExtensionCheck::check(const ModInfo &mod,const ServerProfile &server,const QStringList &available){ExtensionCompatibility result;QStringList reasons;auto caps=JarInspection::knownCore(server.core);const QString pluginApi=server.pluginApi.isEmpty()?caps.pluginApi:server.pluginApi;const QString loader=server.modLoader.isEmpty()?caps.modLoader:server.modLoader;
    if(mod.side==ModSide::Invalid){result.compatible=false;result.forceAllowed=false;result.warning="文件无效："+mod.reason;return result;}
    if(mod.side==ModSide::Plugin){if(pluginApi.isEmpty())reasons<<"您的核心貌似不支持使用插件";else {auto rank=[](const QString &s){return s=="paper"?3:s=="spigot"?2:s=="bukkit"?1:0;};if(rank(mod.pluginApi)>rank(pluginApi))reasons<<QString("此插件要求 %1 API，当前核心仅检测到 %2 API").arg(mod.pluginApi,pluginApi);}
        if(!mod.apiVersion.isEmpty()&&QVersionNumber::fromString(mod.apiVersion)>QVersionNumber::fromString(server.gameVersion))reasons<<QString("插件 api-version %1 高于游戏版本 %2").arg(mod.apiVersion,server.gameVersion);
        for(const auto &dependency:mod.dependencies)if(!available.contains(dependency,Qt::CaseInsensitive))reasons<<"缺少前置插件："+dependency;
        if(mod.usesNms)reasons<<"此插件引用 NMS / CraftBukkit 内部 API，静态分析无法确认是否匹配当前准确构建";
        if(!mod.apiScanComplete)reasons<<"插件较大，API 引用扫描未覆盖全部类，无法确认兼容性";
    }else {if(loader.isEmpty())reasons<<"您的核心貌似不支持使用 Mod";else if(!ModScanner::canImport(mod,loader))reasons<<ModScanner::compatibilityWarning(mod,loader);if(mod.side==ModSide::Unknown)reasons<<"运行端尚未确认："+mod.reason;
        for(const auto &dep:mod.dependencies){if(!dep.startsWith("minecraft ",Qt::CaseInsensitive))continue;const QString range=dep.mid(10).trimmed();const auto exact=QRegularExpression("^(?:=)?(\\d+(?:\\.\\d+)+)$").match(range);if(exact.hasMatch()&&QVersionNumber::fromString(exact.captured(1))!=QVersionNumber::fromString(server.gameVersion))reasons<<"模组要求 Minecraft "+range;else if(!exact.hasMatch()&&!range.isEmpty()&&range!="*")reasons<<"请核对模组的 Minecraft 版本范围："+range;}
    }
    reasons.removeAll(QString());reasons.removeDuplicates();result.compatible=reasons.isEmpty();result.warning=reasons.join('\n');return result;
}
