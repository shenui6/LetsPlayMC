#include "corecatalog.h"
#include <QRegularExpression>

QString forgeArtifactCoordinate(const QString &game,const QString &promotedBuild,const QStringList &available)
{
    const QString prefix = game+"-"+promotedBuild;
    if (available.contains(prefix)) return prefix;
    for (const auto &artifact : available) if (artifact.startsWith(prefix+"-")) return artifact;
    return {};
}

QString neoForgeGameVersion(const QString &version)
{
    if (!QRegularExpression("^\\d+\\.\\d+\\.\\d+(?:\\.\\d+)?$").match(version).hasMatch()) return {};
    const auto parts = version.split('.');
    const int major = parts[0].toInt();
    // Since MC 26.1, NeoForge uses MC's three-component version plus a
    // build offset. 26.1.2.XX targets 26.1.2, while 26.3.0.XX targets 26.3.
    if (major >= 26)
        return parts[0]+"."+parts[1]+(parts[2]=="0"?QString():"."+parts[2]);
    if (major < 20 || parts.size() != 3) return {};
    return "1."+parts[0]+(parts[1]=="0"?QString():"."+parts[1]);
}

QList<CoreInfo> coreCatalog()
{
    return {
        {"vanilla", "Vanilla", "原汁原味", "Mojang 官方原版服务端。适合纯净生存、红石与原版体验，不支持 Mod 或 Bukkit 插件。", "原版", "https://www.minecraft.net/download/server"},
        {"fabric", "Fabric", "轻量 · Mod", "轻量且更新迅速的 Mod 加载器。适合性能优化与轻量整合包，需要 Fabric 生态的 Mod；不能加载 Forge Mod 或 Bukkit 插件。", "Mod", "https://fabricmc.net/"},
        {"forge", "Forge", "经典 · Mod", "成熟的 Mod 生态，适合大型整合包、科技与魔法玩法。客户端通常也需要安装相同版本的 Forge 与内容 Mod。", "Mod", "https://files.minecraftforge.net/"},
        {"neoforge", "NeoForge", "新生 · Mod", "从 Forge 发展而来的现代 Mod 平台。请使用明确支持 NeoForge 的 Mod，不要默认与 Forge 文件兼容。", "Mod", "https://neoforged.net/"},
        {"paper", "Paper", "稳定 · 插件", "注重性能与稳定性的服务端，支持 Bukkit / Spigot 插件。适合多人社区；部分原版机制经过调整，不支持 Fabric / Forge Mod。", "插件", "https://papermc.io/"},
        {"purpur", "Purpur", "自由 · 插件", "基于 Paper，提供丰富的玩法与行为配置项。兼容大多数 Paper 插件，适合希望自定义生存体验的社区。", "插件", "https://purpurmc.org/"},
        {"leaf", "Leaf", "性能 · 插件", "基于 Paper / Purpur 生态、注重性能的服务端。支持相应 Bukkit 插件，不支持 Mod；部分发行版为开发构建，正式使用前请测试并备份。", "插件", "https://www.leafmc.one/"}
    };
}
