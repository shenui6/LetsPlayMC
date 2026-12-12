#include "modscanner.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>
#ifndef Q_MOC_RUN
#include <archive.h>
#include <archive_entry.h>

namespace {
la_ssize_t appendArchive(struct archive *, void *client, const void *data, size_t size) {
    static_cast<QByteArray *>(client)->append(static_cast<const char *>(data), static_cast<qsizetype>(size));
    return static_cast<la_ssize_t>(size);
}

QByteArray zip(const QList<QPair<QString, QByteArray>> &entries) {
    QByteArray bytes;
    auto *writer = archive_write_new();
    archive_write_set_bytes_per_block(writer, 0);
    archive_write_set_format_zip(writer);
    archive_write_set_options(writer, "zip:compression=store");
    if (archive_write_open(writer, &bytes, nullptr, appendArchive, nullptr) != ARCHIVE_OK)
        qFatal("Cannot create test ZIP");
    for (const auto &[name, data] : entries) {
        auto *entry = archive_entry_new();
        const auto encodedName = name.toUtf8();
        archive_entry_set_pathname_utf8(entry, encodedName.constData());
        archive_entry_set_size(entry, data.size());
        archive_entry_set_filetype(entry, AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        if (archive_write_header(writer, entry) != ARCHIVE_OK
            || archive_write_data(writer, data.constData(), data.size()) != data.size())
            qFatal("Cannot write test ZIP");
        archive_entry_free(entry);
    }
    archive_write_close(writer);
    archive_write_free(writer);
    return bytes;
}
}
#endif

class ModScannerTests final : public QObject {
    Q_OBJECT
    QTemporaryDir temporary;
    int serial = 0;

    QString save(const QByteArray &data, const QString &name = {}) {
        const auto path = temporary.filePath(name.isEmpty() ? QString::number(++serial) + QStringLiteral(".jar") : name);
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size())
            qFatal("Cannot write test fixture");
        return path;
    }

    ModInfo scanJson(const QByteArray &metadata) {
        return ModScanner::scan(save(zip({{QStringLiteral("fabric.mod.json"), metadata}})));
    }

private slots:
    void fabricEnvironment_data() {
        QTest::addColumn<QByteArray>("declaration");
        QTest::addColumn<ModSide>("side");
        QTest::addColumn<bool>("selected");
        QTest::newRow("client") << QByteArray(",\"environment\":\"client\"") << ModSide::Client << false;
        QTest::newRow("server") << QByteArray(",\"environment\":\"server\"") << ModSide::Server << true;
        QTest::newRow("universal") << QByteArray(",\"environment\":\"*\"") << ModSide::Universal << true;
        QTest::newRow("default") << QByteArray() << ModSide::Universal << true;
        QTest::newRow("unknown-value") << QByteArray(",\"environment\":\"desktop\"") << ModSide::Unknown << false;
        QTest::newRow("invalid-type") << QByteArray(",\"environment\":true") << ModSide::Invalid << false;
    }

    void fabricEnvironment() {
        QFETCH(QByteArray, declaration);
        QFETCH(ModSide, side);
        QFETCH(bool, selected);
        const auto result = scanJson("{\"schemaVersion\":1,\"id\":\"testmod\",\"version\":\"1.0\"" + declaration + "}");
        QCOMPARE(result.side, side);
        QCOMPARE(result.selected, selected);
        QCOMPARE(result.id, QStringLiteral("testmod"));
    }

    void entrypointsDoNotClassifySide() {
        auto result = scanJson(R"({"id":"testmod","version":"1","entrypoints":{"client":["example.Client"]}})");
        QCOMPARE(result.side, ModSide::Universal);
        QVERIFY(!result.reason.contains(QStringLiteral("entrypoints")));
    }

    void nestedJarsNeedConfirmation() {
        const auto result = scanJson(R"({"id":"testmod","version":"1","jars":[{"file":"nested/client.jar"}]})");
        QCOMPARE(result.side, ModSide::Unknown);
        QVERIFY(!result.selected);
    }

    void fabricDependenciesAreReported() {
        const auto result = scanJson(R"({"id":"testmod","version":"1","description":"A descriptive test mod","depends":{"minecraft":"~1.21","fabricloader":">=0.16"}})");
        QCOMPARE(result.dependencies.size(), 2);
        QCOMPARE(result.description, QStringLiteral("A descriptive test mod"));
        QVERIFY(result.dependencies.contains(QStringLiteral("minecraft ~1.21")));
    }

    void malformedJsonAndMissingIdsAreInvalid() {
        QCOMPARE(scanJson("{oops}").side, ModSide::Invalid);
        QCOMPARE(scanJson("[]").side, ModSide::Invalid);
        QCOMPARE(scanJson(R"({"name":"pretend","version":"1"})").side, ModSide::Invalid);
        QCOMPARE(scanJson(R"({"id":"pretend"})").side, ModSide::Invalid);
    }

    void quiltEnvironment() {
        const QByteArray metadata = R"({"quilt_loader":{"id":"quiltmod","version":"1","metadata":{"name":"Quilt mod"}},"minecraft":{"environment":"client"}})";
        const auto result = ModScanner::scan(save(zip({{QStringLiteral("quilt.mod.json"), metadata}})));
        QCOMPARE(result.side, ModSide::Client);
        QCOMPARE(result.name, QStringLiteral("Quilt mod"));
        QVERIFY(!result.selected);
    }

    void forgeSideAndDisplayTestDoNotClassifyWholeMod() {
        const QByteArray metadata = "modLoader=\"javafml\"\n"
            "loaderVersion=\"[47,)\"\n"
            "license=\"MIT\"\n"
            "[[mods]]\n"
            "modId=\"testmod\"\n"
            "version=\"1.0\"\n"
            "displayName=\"Test mod\"\n"
            "displayTest=\"IGNORE_SERVER_VERSION\"\n"
            "[[dependencies.testmod]]\n"
            "modId=\"minecraft\"\n"
            "mandatory=true\n"
            "versionRange=\"[1.20.1,1.21)\"\n"
            "side=\"CLIENT\"\n";
        const auto result = ModScanner::scan(save(zip({{QStringLiteral("META-INF/mods.toml"), metadata}})));
        QCOMPARE(result.loader, QStringLiteral("Forge"));
        QCOMPARE(result.side, ModSide::Unknown);
        QVERIFY(!result.selected);
        QCOMPARE(result.dependencies, QStringList{QStringLiteral("minecraft [1.20.1,1.21)")});
    }

    void neoforgeMetadataIsRecognized() {
        const auto result = ModScanner::scan(save(zip({{QStringLiteral("META-INF/neoforge.mods.toml"), "[[mods]]\nmodId=\"neo\"\nversion=\"1\"\n"}})));
        QCOMPARE(result.loader, QStringLiteral("NeoForge"));
        QCOMPARE(result.side, ModSide::Unknown);
        QVERIFY(!ModScanner::compatibilityWarning(result, QStringLiteral("forge")).isEmpty());
    }

    void malformedTomlIsInvalid() {
        const auto result = ModScanner::scan(save(zip({{QStringLiteral("META-INF/mods.toml"), "[[mods]]\nmodId=\"unterminated"}})));
        QCOMPARE(result.side, ModSide::Invalid);
        QVERIFY(!result.selected);
    }

    void pluginCompatibility() {
        const auto result = ModScanner::scan(save(zip({{QStringLiteral("plugin.yml"), "name: Example\nmain: example.Plugin\nversion: 1\ndescription: Test plugin description\n"}})));
        QCOMPARE(result.side, ModSide::Plugin);
        QCOMPARE(result.description, QStringLiteral("Test plugin description"));
        QVERIFY(!result.selected);
        QVERIFY(ModScanner::compatibilityWarning(result, QStringLiteral("paper")).isEmpty());
        QVERIFY(ModScanner::compatibilityWarning(result, QStringLiteral("leaf")).isEmpty());
        QVERIFY(!ModScanner::compatibilityWarning(result, QStringLiteral("fabric")).isEmpty());
    }

    void metadataMissingRemainsUnknownRegardlessOfFilename() {
        const auto path = save(zip({{QStringLiteral("META-INF/MANIFEST.MF"), "Manifest-Version: 1.0\n"}}), QStringLiteral("sodium-client-server.jar"));
        const auto result = ModScanner::scan(path);
        QCOMPARE(result.side, ModSide::Unknown);
        QVERIFY(!result.selected);
    }

    void truncatedAndNonZipFilesAreInvalid() {
        const auto bytes = zip({{QStringLiteral("fabric.mod.json"), R"({"id":"testmod","version":"1"})"}});
        QCOMPARE(ModScanner::scan(save(bytes.chopped(10))).side, ModSide::Invalid);
        QCOMPARE(ModScanner::scan(save(QByteArray(1024, 'A'))).side, ModSide::Invalid);
        QCOMPARE(ModScanner::scan(temporary.filePath(QStringLiteral("does-not-exist.jar"))).side, ModSide::Invalid);
    }

    void duplicateAndOversizedMetadataAreInvalid() {
        const QByteArray metadata = R"({"id":"testmod","version":"1"})";
        QCOMPARE(ModScanner::scan(save(zip({{QStringLiteral("fabric.mod.json"), metadata},
            {QStringLiteral("fabric.mod.json"), metadata}}))).side, ModSide::Invalid);
        QCOMPARE(ModScanner::scan(save(zip({{QStringLiteral("fabric.mod.json"), QByteArray(2 * 1024 * 1024 + 1, ' ')}}))).side, ModSide::Invalid);
    }

    void multipleLoadersAreConservativeAndSecondaryMetadataValidated() {
        const QByteArray fabric = R"({"id":"testmod","version":"1"})";
        const QByteArray forge = "[[mods]]\nmodId=\"testmod\"\nversion=\"1\"\n";
        const auto result = ModScanner::scan(save(zip({
            {QStringLiteral("fabric.mod.json"), fabric},
            {QStringLiteral("META-INF/mods.toml"), forge}})));
        QCOMPARE(result.side, ModSide::Unknown);
        QVERIFY(!result.selected);
        const auto malformed = ModScanner::scan(save(zip({
            {QStringLiteral("fabric.mod.json"), fabric},
            {QStringLiteral("META-INF/mods.toml"), "[["}})));
        QCOMPARE(malformed.side, ModSide::Invalid);
    }

    void excessiveArchiveEntriesAreInvalid() {
        QList<QPair<QString, QByteArray>> entries;
        entries.reserve(20001);
        entries.append({QStringLiteral("fabric.mod.json"), R"({"id":"testmod","version":"1"})"});
        for (int i = 0; i < 20000; ++i)
            entries.append({QStringLiteral("empty/") + QString::number(i), {}});
        const auto result = ModScanner::scan(save(zip(entries)));
        QCOMPARE(result.side, ModSide::Invalid);
        QVERIFY(!result.selected);
    }

    void clientModsAndWrongLoaderAreBlocked() {
        const auto client = scanJson(R"({"id":"client","version":"1","environment":"client"})");
        QVERIFY(!ModScanner::compatibilityWarning(client, QStringLiteral("fabric")).isEmpty());
        const auto both = scanJson(R"({"id":"both","version":"1"})");
        QVERIFY(ModScanner::compatibilityWarning(both, QStringLiteral("fabric")).isEmpty());
        QVERIFY(!ModScanner::compatibilityWarning(both, QStringLiteral("forge")).isEmpty());
        QVERIFY(!ModScanner::compatibilityWarning(both, QStringLiteral("paper")).isEmpty());
        QVERIFY(!ModScanner::compatibilityWarning(both, QStringLiteral("vanilla")).isEmpty());
    }

    void repeatedPathsAreScannedOnce() {
        const auto path = save(zip({{QStringLiteral("fabric.mod.json"), R"({"id":"testmod","version":"1"})"}}));
        QCOMPARE(ModScanner::scanFiles({path, path}).size(), 1);
    }

    void importEligibilityDistinguishesAdvisoryAndHardIncompatibility() {
        ModInfo unknown;
        unknown.side = ModSide::Unknown;
        QVERIFY(!ModScanner::canImport(unknown, QStringLiteral("fabric")));
        unknown.loader = QStringLiteral("多加载器");
        QVERIFY(!ModScanner::canImport(unknown, QStringLiteral("forge")));
        unknown.loader = QStringLiteral("Forge");
        QVERIFY(ModScanner::canImport(unknown, QStringLiteral("forge")));
        QVERIFY(!ModScanner::compatibilityWarning(unknown, QStringLiteral("forge")).isEmpty());
        QVERIFY(!ModScanner::canImport(unknown, QStringLiteral("neoforge")));
        unknown.loader = QStringLiteral("NeoForge");
        QVERIFY(ModScanner::canImport(unknown, QStringLiteral("neoforge")));
        QVERIFY(!ModScanner::canImport(unknown, QStringLiteral("forge")));
        unknown.loader = QStringLiteral("Forge (legacy)");
        QVERIFY(ModScanner::canImport(unknown, QStringLiteral("forge")));
        unknown.loader = QStringLiteral("Fabric");
        QVERIFY(ModScanner::canImport(unknown, QStringLiteral("fabric")));
        QVERIFY(!ModScanner::canImport(unknown, QStringLiteral("unknown-core")));
        unknown.loader = QStringLiteral("Quilt");
        QVERIFY(!ModScanner::canImport(unknown, QStringLiteral("fabric")));
        QVERIFY(!ModScanner::canImport(unknown, QStringLiteral("quilt")));

        auto mod = scanJson(R"({"id":"both","version":"1"})");
        QVERIFY(ModScanner::canImport(mod, QStringLiteral("fabric")));
        QVERIFY(!ModScanner::canImport(mod, QStringLiteral("vanilla")));
        QVERIFY(!ModScanner::canImport(mod, QStringLiteral("paper")));
        mod.side = ModSide::Client;
        QVERIFY(!ModScanner::canImport(mod, QStringLiteral("fabric")));
        mod.side = ModSide::Invalid;
        QVERIFY(!ModScanner::canImport(mod, QStringLiteral("fabric")));
        mod.side = ModSide::Plugin;
        QVERIFY(ModScanner::canImport(mod, QStringLiteral("paper")));
        QVERIFY(ModScanner::canImport(mod, QStringLiteral("purpur")));
        QVERIFY(ModScanner::canImport(mod, QStringLiteral("leaf")));
        QVERIFY(!ModScanner::canImport(mod, QStringLiteral("fabric")));
    }
};

QTEST_GUILESS_MAIN(ModScannerTests)
#include "modscanner_tests.moc"
