#include "modscanner.h"
#include "jarinspection.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QSet>
#include <archive.h>
#include <archive_entry.h>
#if __has_include(<toml++/toml.hpp>)
#include <toml++/toml.hpp>
#else
#include <toml++/toml.h>
#endif

#include <array>
#include <memory>

namespace {
constexpr qint64 MaxArchiveBytes = 1024LL * 1024 * 1024;
constexpr qint64 MaxMetadataBytes = 2LL * 1024 * 1024;
constexpr qint64 MaxAllMetadataBytes = 16LL * 1024 * 1024;
constexpr qint64 MaxDeclaredBytes = 4LL * 1024 * 1024 * 1024;
constexpr int MaxEntries = 20000;

struct ArchiveInput {
    QFile file;
    std::array<char, 65536> buffer{};
};

la_ssize_t archiveRead(struct archive *reader, void *data, const void **out) {
    auto *input = static_cast<ArchiveInput *>(data);
    const auto n = input->file.read(input->buffer.data(), input->buffer.size());
    if (n < 0) {
        archive_set_error(reader, EIO, "Cannot read JAR file");
        return -1;
    }
    *out = input->buffer.data();
    return n;
}

la_int64_t archiveSeek(struct archive *reader, void *data, la_int64_t offset, int whence) {
    auto *input = static_cast<ArchiveInput *>(data);
    qint64 position = offset;
    if (whence == SEEK_CUR)
        position += input->file.pos();
    else if (whence == SEEK_END)
        position += input->file.size();
    else if (whence != SEEK_SET)
        return ARCHIVE_FATAL;
    if (position < 0 || position > input->file.size() || !input->file.seek(position)) {
        archive_set_error(reader, EIO, "Cannot seek inside JAR file");
        return ARCHIVE_FATAL;
    }
    return input->file.pos();
}

QString archiveError(struct archive *reader) {
    const char *message = archive_error_string(reader);
    return message ? QString::fromUtf8(message) : QStringLiteral("归档格式无效");
}

ModInfo invalid(ModInfo mod, const QString &why) {
    mod.side = ModSide::Invalid;
    mod.selected = false;
    mod.reason = why;
    return mod;
}

bool readMetadata(const QString &path, QMap<QString, QByteArray> &files, QString &error) {
    ArchiveInput input;
    input.file.setFileName(path);
    if (!input.file.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("无法读取文件：") + input.file.errorString();
        return false;
    }
    if (input.file.size() < 22 || input.file.size() > MaxArchiveBytes) {
        error = QStringLiteral("文件为空、已截断或超过 1 GiB 扫描上限");
        return false;
    }
    // ZIP EOCD is required. Streaming archive readers can otherwise accept a ZIP
    // whose trailing central directory has been truncated after its last entry.
    input.file.seek(qMax<qint64>(0, input.file.size() - 65557));
    const QByteArray tail = input.file.readAll();
    bool hasEnd = false;
    for (qsizetype at = tail.size() - 22; at >= 0; --at) {
        if (tail.mid(at, 4) != QByteArray("PK\005\006", 4))
            continue;
        const auto commentSize = static_cast<unsigned char>(tail[at + 20])
            | (static_cast<unsigned char>(tail[at + 21]) << 8);
        if (at + 22 + commentSize == tail.size()) {
            hasEnd = true;
            break;
        }
    }
    if (!hasEnd || !input.file.seek(0)) {
        error = QStringLiteral("JAR 的 ZIP 目录缺失或文件已截断");
        return false;
    }
    const QSet<QString> wanted{
        QStringLiteral("fabric.mod.json"), QStringLiteral("quilt.mod.json"),
        QStringLiteral("META-INF/mods.toml"), QStringLiteral("META-INF/neoforge.mods.toml"),
        QStringLiteral("mcmod.info"), QStringLiteral("plugin.yml"), QStringLiteral("paper-plugin.yml")
    };
    std::unique_ptr<struct archive, decltype(&archive_read_free)> reader(archive_read_new(), &archive_read_free);
    archive_read_support_filter_none(reader.get());
    archive_read_support_format_zip_seekable(reader.get());
    archive_read_set_seek_callback(reader.get(), archiveSeek);
    if (archive_read_open(reader.get(), &input, nullptr, archiveRead, nullptr) != ARCHIVE_OK) {
        error = archiveError(reader.get());
        return false;
    }
    int count = 0;
    qint64 metadataTotal = 0;
    qint64 declaredTotal = 0;
    struct archive_entry *entry = nullptr;
    int result = ARCHIVE_OK;
    while ((result = archive_read_next_header(reader.get(), &entry)) == ARCHIVE_OK) {
        if (++count > MaxEntries) {
            error = QStringLiteral("归档条目过多（上限 20,000）");
            return false;
        }
        const auto size = archive_entry_size(entry);
        if (size < 0 || size > MaxDeclaredBytes || declaredTotal > MaxDeclaredBytes - size) {
            error = QStringLiteral("归档声明的解压体积过大或无效");
            return false;
        }
        declaredTotal += size;
        const char *rawName = archive_entry_pathname_utf8(entry);
        if (!rawName)
            rawName = archive_entry_pathname(entry);
        QString name = QString::fromUtf8(rawName ? rawName : "");
        while (name.startsWith(QStringLiteral("./")))
            name.remove(0, 2);
        if (!wanted.contains(name)) {
            if (archive_read_data_skip(reader.get()) != ARCHIVE_OK) {
                error = archiveError(reader.get());
                return false;
            }
            continue;
        }
        if (files.contains(name) || archive_entry_filetype(entry) != AE_IFREG
            || archive_entry_is_encrypted(entry) > 0) {
            error = QStringLiteral("元数据重复、被加密或不是普通文件：") + name;
            return false;
        }
        if (size > MaxMetadataBytes || metadataTotal > MaxAllMetadataBytes - size) {
            error = QStringLiteral("元数据超出扫描体积限制：") + name;
            return false;
        }
        QByteArray data;
        std::array<char, 16384> buffer{};
        la_ssize_t n = 0;
        while ((n = archive_read_data(reader.get(), buffer.data(), buffer.size())) > 0) {
            if (data.size() > MaxMetadataBytes - n || metadataTotal > MaxAllMetadataBytes - n) {
                error = QStringLiteral("元数据解压后超出扫描上限：") + name;
                return false;
            }
            data.append(buffer.data(), n);
            metadataTotal += n;
        }
        if (n < 0 || data.size() != size) {
            error = QStringLiteral("元数据已损坏：") + archiveError(reader.get());
            return false;
        }
        files.insert(name, data);
    }
    if (result != ARCHIVE_EOF || count == 0) {
        error = QStringLiteral("无效或已损坏的 JAR：") + archiveError(reader.get());
        return false;
    }
    return true;
}

QJsonObject parseObject(const QByteArray &data, QString &error) {
    QJsonParseError parseError;
    const auto document = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        error = QStringLiteral("JSON 元数据无效：") + parseError.errorString();
        return {};
    }
    return document.object();
}

void classifyEnvironment(ModInfo &mod, const QJsonValue &environment) {
    if (!environment.isUndefined() && !environment.isString()) {
        mod.side = ModSide::Invalid;
        mod.reason = QStringLiteral("environment 必须是字符串");
        return;
    }
    const auto env = environment.toString(QStringLiteral("*"));
    if (env == QStringLiteral("client")) {
        mod.side = ModSide::Client;
        mod.reason = QStringLiteral("元数据明确声明 environment=client，仅客户端使用");
    } else if (env == QStringLiteral("server")) {
        mod.side = ModSide::Server;
        mod.reason = QStringLiteral("元数据明确声明 environment=server，仅专用服务端使用");
    } else if (env == QStringLiteral("*")) {
        mod.side = ModSide::Universal;
        mod.reason = QStringLiteral("元数据声明双端环境（或使用默认值 *）；仍需核对游戏版本与依赖");
    } else {
        mod.side = ModSide::Unknown;
        mod.reason = QStringLiteral("无法识别的 environment 声明：") + env;
    }
}

QString jsonConstraint(const QJsonValue &value) {
    if (value.isString())
        return value.toString();
    if (value.isArray()) {
        QStringList parts;
        for (const auto &part : value.toArray())
            if (part.isString())
                parts.append(part.toString());
        return parts.join(QStringLiteral(" | "));
    }
    return QStringLiteral("见原始元数据");
}

ModInfo parseFabric(ModInfo mod, const QByteArray &data) {
    QString error;
    const auto object = parseObject(data, error);
    if (!error.isEmpty())
        return invalid(mod, error);
    mod.loader = QStringLiteral("Fabric");
    mod.id = object.value(QStringLiteral("id")).toString();
    if (mod.id.isEmpty() || !object.value(QStringLiteral("version")).isString()
        || object.value(QStringLiteral("version")).toString().isEmpty())
        return invalid(mod, QStringLiteral("Fabric 元数据缺少有效的 id 或 version"));
    mod.name = object.value(QStringLiteral("name")).toString(mod.id);
    mod.description = object.value(QStringLiteral("description")).toString();
    mod.version = object.value(QStringLiteral("version")).toString();
    classifyEnvironment(mod, object.value(QStringLiteral("environment")));
    const auto deps = object.value(QStringLiteral("depends")).toObject();
    for (auto it = deps.begin(); it != deps.end(); ++it)
        mod.dependencies.append(it.key() + QStringLiteral(" ") + jsonConstraint(it.value()));
    const auto jars = object.value(QStringLiteral("jars"));
    if (mod.side == ModSide::Universal || mod.side == ModSide::Server) {
        if ((jars.isArray() && !jars.toArray().isEmpty()) || (!jars.isUndefined() && !jars.isArray())) {
            mod.side = ModSide::Unknown;
            mod.reason = QStringLiteral("包含嵌套 JAR 或无效的嵌套声明；未递归解包，需确认内置 Mod 的环境与依赖");
        }
    }
    return mod;
}

ModInfo parseQuilt(ModInfo mod, const QByteArray &data) {
    QString error;
    const auto object = parseObject(data, error);
    if (!error.isEmpty())
        return invalid(mod, error);
    mod.loader = QStringLiteral("Quilt");
    const auto loader = object.value(QStringLiteral("quilt_loader")).toObject();
    mod.id = loader.value(QStringLiteral("id")).toString();
    mod.version = loader.value(QStringLiteral("version")).toString();
    mod.name = loader.value(QStringLiteral("metadata")).toObject().value(QStringLiteral("name")).toString(mod.id);
    mod.description = loader.value(QStringLiteral("metadata")).toObject().value(QStringLiteral("description")).toString();
    if (mod.id.isEmpty() || mod.version.isEmpty())
        return invalid(mod, QStringLiteral("Quilt 元数据缺少有效的 id 或 version"));
    // Quilt defines the environment in the top-level minecraft object.
    // Some producers used quilt_loader.environment; accept it only if it does
    // not conflict with the canonical declaration.
    auto environment = object.value(QStringLiteral("minecraft")).toObject().value(QStringLiteral("environment"));
    const auto alternate = loader.value(QStringLiteral("environment"));
    if (!environment.isUndefined() && !alternate.isUndefined() && environment != alternate) {
        mod.side = ModSide::Unknown;
        mod.reason = QStringLiteral("Quilt 的环境声明相互冲突，需人工确认");
    } else {
        if (environment.isUndefined())
            environment = alternate;
        classifyEnvironment(mod, environment);
    }
    for (const auto &dep : loader.value(QStringLiteral("depends")).toArray()) {
        if (dep.isString())
            mod.dependencies.append(dep.toString());
        else if (dep.isObject()) {
            const auto dependency = dep.toObject();
            mod.dependencies.append(dependency.value(QStringLiteral("id")).toString()
                + QStringLiteral(" ") + jsonConstraint(dependency.value(QStringLiteral("versions"))));
        }
    }
    if (!loader.value(QStringLiteral("jars")).toArray().isEmpty()
        && (mod.side == ModSide::Universal || mod.side == ModSide::Server)) {
        mod.side = ModSide::Unknown;
        mod.reason = QStringLiteral("Quilt 包含嵌套 JAR，需确认内置 Mod 的环境与依赖");
    }
    return mod;
}

QString tomlString(const toml::node_view<const toml::node> &node) {
    return QString::fromStdString(node.value_or(std::string{}));
}

ModInfo parseForge(ModInfo mod, const QByteArray &data, bool neo) {
    mod.loader = neo ? QStringLiteral("NeoForge") : QStringLiteral("Forge");
    try {
        const auto table = toml::parse(std::string_view(data.constData(), data.size()));
        const auto *mods = table["mods"].as_array();
        if (!mods || mods->empty() || !mods->get(0)->is_table())
            return invalid(mod, QStringLiteral("TOML 缺少有效的 [[mods]] 声明"));
        QStringList names;
        for (const auto &item : *mods) {
            const auto *metadata = item.as_table();
            if (!metadata)
                return invalid(mod, QStringLiteral("无效的 [[mods]] 条目"));
            const QString id = tomlString((*metadata)["modId"]);
            if (id.isEmpty())
                return invalid(mod, QStringLiteral("TOML 的 mods 声明缺少 modId"));
            if (mod.id.isEmpty()) {
                mod.id = id;
                mod.version = tomlString((*metadata)["version"]);
            }
            const auto displayName = tomlString((*metadata)["displayName"]);
            if(mod.description.isEmpty())mod.description=tomlString((*metadata)["description"]);
            names.append(displayName.isEmpty() ? id : displayName);
            const auto *dependencies = table["dependencies"][id.toStdString()].as_array();
            if (dependencies) {
                for (const auto &dependency : *dependencies) {
                    const auto *dep = dependency.as_table();
                    if (!dep)
                        continue;
                    const QString depId = tomlString((*dep)["modId"]);
                    if (!depId.isEmpty())
                        mod.dependencies.append(depId + QStringLiteral(" ") + tomlString((*dep)["versionRange"]));
                }
            }
        }
        mod.name = names.join(QStringLiteral(" / "));
        mod.dependencies.removeDuplicates();
        mod.side = ModSide::Unknown;
        mod.reason = QStringLiteral("Forge / NeoForge 通常不声明整个 Mod 的运行端；displayTest 与依赖的 side 均不能证明仅客户端，需人工确认");
    } catch (const toml::parse_error &) {
        return invalid(mod, QStringLiteral("TOML 元数据语法无效，无法安全识别"));
    }
    return mod;
}
}

ModInfo ModScanner::scan(const QString &path) {
    ModInfo mod;
    const QFileInfo file(path);
    mod.path = file.absoluteFilePath();
    mod.fileName = file.fileName();
    mod.name = file.completeBaseName();
    if (!file.isFile() || file.suffix().compare(QStringLiteral("jar"), Qt::CaseInsensitive) != 0)
        return invalid(mod, QStringLiteral("请选择可读取的 .jar 文件"));
    QMap<QString, QByteArray> metadata;
    QString error;
    if (!readMetadata(mod.path, metadata, error))
        return invalid(mod, error);
    const bool fabric = metadata.contains(QStringLiteral("fabric.mod.json"));
    const bool quilt = metadata.contains(QStringLiteral("quilt.mod.json"));
    const bool forge = metadata.contains(QStringLiteral("META-INF/mods.toml"));
    const bool neo = metadata.contains(QStringLiteral("META-INF/neoforge.mods.toml"));
    if (fabric)
        mod = parseFabric(mod, metadata.value(QStringLiteral("fabric.mod.json")));
    else if (quilt)
        mod = parseQuilt(mod, metadata.value(QStringLiteral("quilt.mod.json")));
    else if (neo || forge)
        mod = parseForge(mod, metadata.value(neo ? QStringLiteral("META-INF/neoforge.mods.toml") : QStringLiteral("META-INF/mods.toml")), neo);
    else if (metadata.contains(QStringLiteral("paper-plugin.yml")) || metadata.contains(QStringLiteral("plugin.yml"))) {
        const auto plugin=JarInspection::plugin(path);
        if(!plugin.error.isEmpty())return invalid(mod,plugin.error);
        mod.name=plugin.name;mod.description=plugin.description;mod.id=plugin.name;mod.version=plugin.version;mod.pluginApi=plugin.api;mod.apiVersion=plugin.apiVersion;mod.dependencies=plugin.dependencies;mod.usesNms=plugin.usesNms;mod.apiScanComplete=plugin.scanComplete;
        mod.loader=plugin.api=="paper"?"Paper":plugin.api=="spigot"?"Spigot":"Bukkit";
        mod.side = ModSide::Plugin;
        mod.reason=QString("要求 %1 API%2；%3").arg(mod.loader,mod.apiVersion.isEmpty()?QString():" "+mod.apiVersion,mod.usesNms?"引用 NMS / CraftBukkit，需核对准确服务端版本":"已读取描述文件与 API 引用，运行兼容性仍需验证");
    } else if (metadata.contains(QStringLiteral("mcmod.info"))) {
        QJsonParseError parseError;
        const auto document = QJsonDocument::fromJson(metadata.value(QStringLiteral("mcmod.info")), &parseError);
        if (parseError.error != QJsonParseError::NoError || (!document.isArray() && !document.isObject()))
            return invalid(mod, QStringLiteral("旧版 mcmod.info 元数据无效"));
        mod.loader = QStringLiteral("Forge (legacy)");
        mod.side = ModSide::Unknown;
        mod.reason = QStringLiteral("旧版 Forge 元数据不提供可靠的运行端声明，需人工确认");
        const auto entries = document.isArray() ? document.array() : document.object().value(QStringLiteral("modList")).toArray();
        if (!entries.isEmpty()) {
            const auto first = entries.first().toObject();
            mod.id = first.value(QStringLiteral("modid")).toString();
            mod.name = first.value(QStringLiteral("name")).toString(mod.name);
            mod.description = first.value(QStringLiteral("description")).toString();
            mod.version = first.value(QStringLiteral("version")).toString();
        }
    } else {
        mod.side = ModSide::Unknown;
        mod.reason = QStringLiteral("未找到受支持的 Mod 元数据；不会根据文件名猜测或自动导入");
    }
    // A malformed secondary descriptor is still malformed metadata. Do not let
    // a valid Fabric descriptor conceal invalid Forge / Quilt metadata.
    if (mod.side != ModSide::Invalid && quilt && fabric) {
        const auto secondary = parseQuilt(mod, metadata.value(QStringLiteral("quilt.mod.json")));
        if (secondary.side == ModSide::Invalid)
            return secondary;
    }
    if (mod.side != ModSide::Invalid && forge && (fabric || quilt || neo)) {
        const auto secondary = parseForge(mod, metadata.value(QStringLiteral("META-INF/mods.toml")), false);
        if (secondary.side == ModSide::Invalid)
            return secondary;
    }
    if (mod.side != ModSide::Invalid && neo && (fabric || quilt)) {
        const auto secondary = parseForge(mod, metadata.value(QStringLiteral("META-INF/neoforge.mods.toml")), true);
        if (secondary.side == ModSide::Invalid)
            return secondary;
    }
    const int declarations = static_cast<int>(fabric) + static_cast<int>(quilt)
        + static_cast<int>(forge) + static_cast<int>(neo);
    if (declarations > 1 && mod.side != ModSide::Invalid) {
        mod.side = ModSide::Unknown;
        mod.loader = QStringLiteral("多加载器");
        mod.reason = QStringLiteral("包含多个加载器描述文件，运行环境与兼容性需人工确认");
    }
    mod.selected = mod.side == ModSide::Server || mod.side == ModSide::Universal;
    return mod;
}

QList<ModInfo> ModScanner::scanFiles(const QStringList &paths) {
    QList<ModInfo> result;
    QSet<QString> seen;
    for (const auto &path : paths) {
        const QFileInfo file(path);
        QString canonical = file.canonicalFilePath();
        if (canonical.isEmpty())
            canonical = file.absoluteFilePath();
        if (!seen.contains(canonical)) {
            seen.insert(canonical);
            result.append(scan(canonical));
        }
    }
    return result;
}

int ModScanner::minimumJava(const QList<ModInfo> &mods){
    static const QRegularExpression requirement(R"(^\s*(?:[>=~^\[\(]+\s*)?(?:1\.)?([0-9]{1,2})(?=\D|$))");
    int result=0;
    for(const auto &mod:mods){
        if(mod.side==ModSide::Invalid||mod.side==ModSide::Client)continue;
        for(const auto &dependency:mod.dependencies){
            if(!dependency.startsWith("java ",Qt::CaseInsensitive))continue;
            int lowest=0;
            auto alternatives=dependency.mid(5).split(QRegularExpression(R"(\s*\|\|?\s*)"));
            for(const auto &expression:alternatives){
                const auto match=requirement.match(expression);
                const int version=match.hasMatch()?match.captured(1).toInt():0;
                if(version<8){lowest=0;break;}
                lowest=lowest?qMin(lowest,version):version;
            }
            result=qMax(result,lowest);
        }
    }
    return result;
}
QString ModScanner::sideName(ModSide side) {
    switch (side) {
    case ModSide::Client: return QStringLiteral("仅客户端");
    case ModSide::Server: return QStringLiteral("仅服务端");
    case ModSide::Universal: return QStringLiteral("双端");
    case ModSide::Unknown: return QStringLiteral("待确认");
    case ModSide::Invalid: return QStringLiteral("无效文件");
    case ModSide::Plugin: return QStringLiteral("服务端插件");
    }
    return QStringLiteral("待确认");
}

bool ModScanner::canImport(const ModInfo &mod, const QString &core) {
    if (mod.side == ModSide::Client || mod.side == ModSide::Invalid)
        return false;
    const QString normalized = core.toLower();
    if (mod.side == ModSide::Plugin)
        return normalized == QStringLiteral("paper") || normalized == QStringLiteral("purpur")
            || normalized == QStringLiteral("leaf") || normalized == "spigot" || normalized == "bukkit";
    // Unknown means the declared loader is known but the runtime side needs
    // confirmation. Unknown files without a recognized loader cannot be made
    // compatible merely by acknowledging an advisory.
    return (mod.loader == QStringLiteral("Fabric") && normalized == QStringLiteral("fabric"))
        || ((mod.loader == QStringLiteral("Forge") || mod.loader == QStringLiteral("Forge (legacy)"))
            && normalized == QStringLiteral("forge"))
        || (mod.loader == QStringLiteral("NeoForge") && normalized == QStringLiteral("neoforge"));
}

QString ModScanner::compatibilityWarning(const ModInfo &mod, const QString &core) {
    const QString normalized = core.toLower();
    if (mod.side == ModSide::Invalid)
        return QStringLiteral("无效文件不能导入：") + mod.reason;
    if (mod.side == ModSide::Client)
        return QStringLiteral("此 Mod 声明仅用于客户端，请勿导入专用服务端");
    if (normalized == QStringLiteral("vanilla"))
        return QStringLiteral("原版核心不支持安装 Mod 或插件");
    const bool pluginCore = normalized == QStringLiteral("paper") || normalized == QStringLiteral("purpur") || normalized == QStringLiteral("leaf");
    if (!pluginCore && normalized != QStringLiteral("fabric") && normalized != QStringLiteral("forge")
        && normalized != QStringLiteral("neoforge"))
        return QStringLiteral("无法识别所选核心，不能确认此文件的兼容性");
    if (mod.side == ModSide::Plugin)
        return pluginCore ? QString() : QStringLiteral("Bukkit / Paper 插件仅可导入 Paper、Purpur 或 Leaf 的 plugins 目录");
    if (pluginCore)
        return QStringLiteral("此核心支持 Bukkit / Paper 插件，不能加载 Fabric / Forge / NeoForge Mod");
    if (mod.loader == QStringLiteral("Fabric") && normalized != QStringLiteral("fabric"))
        return QStringLiteral("此 Mod 需要 Fabric，不能与当前加载器混用");
    if (mod.loader == QStringLiteral("Quilt"))
        return QStringLiteral("此 Mod 需要 Quilt；本助手当前没有 Quilt 安装器，不能假定兼容 Fabric");
    if ((mod.loader == QStringLiteral("Forge") || mod.loader == QStringLiteral("Forge (legacy)")) && normalized != QStringLiteral("forge"))
        return QStringLiteral("此 Mod 需要 Forge；不能假定与 NeoForge 兼容");
    if (mod.loader == QStringLiteral("NeoForge") && normalized != QStringLiteral("neoforge"))
        return QStringLiteral("此 Mod 需要 NeoForge；不能假定与 Forge 兼容");
    if (mod.side == ModSide::Unknown)
        return QStringLiteral("运行端或加载器未确认，请核对项目说明、游戏版本及依赖后再手动导入");
    if (mod.loader.isEmpty() || mod.loader == QStringLiteral("多加载器"))
        return QStringLiteral("无法确认此文件与当前加载器兼容");
    return {};
}
