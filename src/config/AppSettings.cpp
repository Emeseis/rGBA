#include "config/AppSettings.hpp"

#include "config/AppPaths.hpp"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace rgba {

namespace {

constexpr qint64 kOfficialGbaBiosSize = 16384;
const QString kOfficialGbaBiosMd5 = QStringLiteral("a860e8c0b6d573d191e4ec7db1b1e4f6");

QString defaultVideoDriverForPlatform() {
#ifdef Q_OS_WIN
    return QStringLiteral("d3d11");
#else
    return QStringLiteral("glcore");
#endif
}

QString resolveConfigDir(const QString& overrideDir) {
    return overrideDir.isEmpty() ? AppPaths::appConfigDir() : overrideDir;
}

bool writeJsonFile(const QString& path,
                   const QJsonObject& obj,
                   bool ownerOnlyPermissions,
                   QString* errorReason) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (errorReason) {
            *errorReason = QStringLiteral("Nao foi possivel gravar '%1': %2")
                               .arg(path, file.errorString());
        }
        return false;
    }

    const QByteArray payload = QJsonDocument(obj).toJson(QJsonDocument::Indented);
    if (file.write(payload) != payload.size()) {
        if (errorReason) {
            *errorReason = QStringLiteral("Falha ao escrever dados em '%1'.").arg(path);
        }
        return false;
    }

    if (!file.commit()) {
        if (errorReason) {
            *errorReason = QStringLiteral("Falha ao confirmar gravacao de '%1': %2")
                               .arg(path, file.errorString());
        }
        return false;
    }

    if (ownerOnlyPermissions) {
        QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
    return true;
}

bool readJsonFile(const QString& path, QJsonObject* outObj) {
    QFile file(path);
    if (!file.exists() || !file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false;
    }
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return false;
    }
    *outObj = doc.object();
    return true;
}

} // namespace

QString AppSettings::effectiveSavesDir() const {
    if (useIsolatedPocSaves || savesDir.trimmed().isEmpty()) {
        return AppPaths::isolatedPocSavesDir();
    }
    return savesDir;
}

bool AppSettings::shouldSkipBiosForRom(const QString& romPath, bool* matchedException) const {
    const QString fileName = QFileInfo(romPath).fileName();
    for (const QString& rawPattern : skipBiosRomPatterns) {
        const QString pattern = rawPattern.trimmed();
        if (!pattern.isEmpty() && fileName.contains(pattern, Qt::CaseInsensitive)) {
            if (matchedException != nullptr) {
                *matchedException = true;
            }
            return true;
        }
    }
    if (matchedException != nullptr) {
        *matchedException = false;
    }
    return skipBiosIntro;
}

void AppSettings::addRecentRom(const QString& romPath, int maxItems) {
    const QString clean = QFileInfo(romPath).absoluteFilePath();
    if (clean.isEmpty()) {
        return;
    }
    recentRoms.removeAll(clean);
    recentRoms.prepend(clean);
    while (recentRoms.size() > maxItems) {
        recentRoms.removeLast();
    }
}

void AppSettings::clearRecentRoms() {
    recentRoms.clear();
}

AppSettings AppSettings::load(const QString& configDir) {
    const DetectedPaths detected = AppPaths::detect();
    AppSettings settings;
    settings.videoDriver = defaultVideoDriverForPlatform();
    settings.retroArchBinary = detected.retroArchBinary;
    settings.mgbaCorePath = detected.mgbaCorePath;
    settings.romDir = detected.defaultRomDir;
    settings.biosDir = detected.defaultBiosDir;
    settings.savesDir = detected.defaultSavesDir;

    const QDir dir(resolveConfigDir(configDir));

    // Migracao transparente caso uma execucao anterior tenha gravado em ~/.config/rGBA/rGBA/
    if (configDir.isEmpty()) {
        const QDir legacyDir(dir.filePath(QStringLiteral("rGBA")));
        const QStringList migrateFiles = {QStringLiteral("settings.json"), QStringLiteral("credentials.json")};
        for (const QString& fname : migrateFiles) {
            const QString dst = dir.filePath(fname);
            const QString src = legacyDir.filePath(fname);
            if (!QFile::exists(dst) && QFile::exists(src)) {
                dir.mkpath(QStringLiteral("."));
                QFile::copy(src, dst);
                if (fname == QStringLiteral("credentials.json")) {
                    QFile::setPermissions(dst, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
                }
            }
        }
    }

    QJsonObject obj;
    if (readJsonFile(dir.filePath(QStringLiteral("settings.json")), &obj)) {
        settings.schemaVersion = obj.value(QStringLiteral("version")).toInt(1);

        const QString drv = obj.value(QStringLiteral("videoDriver")).toString();
        if (!drv.isEmpty()) {
            settings.videoDriver = drv;
        }
        settings.defaultScale = qBound(0, obj.value(QStringLiteral("defaultScale")).toInt(0), 5);
        settings.muteAudioOnStart = obj.value(QStringLiteral("muteAudioOnStart")).toBool(true);
        settings.showFpsCounter = obj.value(QStringLiteral("showFpsCounter")).toBool(true);
        settings.enableCheevos = obj.value(QStringLiteral("enableCheevos")).toBool(true);
        settings.hardcoreMode = obj.value(QStringLiteral("hardcoreMode")).toBool(true);

        const QJsonObject biosObj = obj.value(QStringLiteral("bios")).toObject();
        if (!biosObj.isEmpty()) {
            settings.useBios = biosObj.value(QStringLiteral("useBios")).toBool(true);
            settings.skipBiosIntro = biosObj.value(QStringLiteral("skipBiosIntro")).toBool(false);
            if (biosObj.contains(QStringLiteral("skipBiosRomPatterns"))) {
                settings.skipBiosRomPatterns.clear();
                for (const QJsonValue& val : biosObj.value(QStringLiteral("skipBiosRomPatterns")).toArray()) {
                    const QString pat = val.toString().trimmed();
                    if (!pat.isEmpty()) {
                        settings.skipBiosRomPatterns.append(pat);
                    }
                }
            }
        }

        const QJsonObject speedObj = obj.value(QStringLiteral("speed")).toObject();
        if (!speedObj.isEmpty()) {
            settings.useCustomBaseFps = speedObj.value(QStringLiteral("useCustomBaseFps")).toBool(false);
            settings.targetBaseFps = qBound(60, speedObj.value(QStringLiteral("targetBaseFps")).toInt(120), 600);
            settings.fastForwardLimitFps = qBound(0, speedObj.value(QStringLiteral("fastForwardLimitFps")).toInt(0), 2000);
        }

        const QJsonObject inputObj = obj.value(QStringLiteral("input")).toObject();
        if (!inputObj.isEmpty()) {
            settings.input = InputConfig::fromJson(inputObj);
        }

        const QJsonObject pathsObj = obj.value(QStringLiteral("localPaths")).toObject();
        auto loadIfValidOrKeep = [](const QJsonObject& parent, const QString& key, QString& target) {
            const QString val = parent.value(key).toString();
            if (!val.isEmpty()) {
                target = val;
            }
        };
        loadIfValidOrKeep(pathsObj, QStringLiteral("retroArchBinary"), settings.retroArchBinary);
        loadIfValidOrKeep(pathsObj, QStringLiteral("mgbaCorePath"), settings.mgbaCorePath);
        loadIfValidOrKeep(pathsObj, QStringLiteral("romDir"), settings.romDir);
        loadIfValidOrKeep(pathsObj, QStringLiteral("biosDir"), settings.biosDir);
        loadIfValidOrKeep(pathsObj, QStringLiteral("savesDir"), settings.savesDir);
        settings.useIsolatedPocSaves = pathsObj.value(QStringLiteral("useIsolatedPocSaves")).toBool(true);
        settings.autoBackupSaves = pathsObj.value(QStringLiteral("autoBackupSaves")).toBool(true);

        settings.recentRoms.clear();
        for (const QJsonValue& val : pathsObj.value(QStringLiteral("recentRoms")).toArray()) {
            const QString path = val.toString().trimmed();
            if (!path.isEmpty() && !settings.recentRoms.contains(path)) {
                settings.recentRoms.append(path);
            }
        }
    }

    QJsonObject credObj;
    if (readJsonFile(dir.filePath(QStringLiteral("credentials.json")), &credObj)) {
        settings.cheevosUsername = credObj.value(QStringLiteral("cheevosUsername")).toString().trimmed();
        settings.cheevosToken = credObj.value(QStringLiteral("cheevosToken")).toString().trimmed();
    }

    return settings;
}

bool AppSettings::save(const QString& configDir, QString* errorReason) const {
    const QString base = resolveConfigDir(configDir);
    QDir dir(base);
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        if (errorReason) {
            *errorReason = QStringLiteral("Nao foi possivel criar diretorio de configuracoes: %1").arg(base);
        }
        return false;
    }

    QJsonArray recentArr;
    for (const QString& rom : recentRoms) {
        recentArr.append(rom);
    }

    QJsonObject pathsObj;
    pathsObj.insert(QStringLiteral("retroArchBinary"), retroArchBinary);
    pathsObj.insert(QStringLiteral("mgbaCorePath"), mgbaCorePath);
    pathsObj.insert(QStringLiteral("romDir"), romDir);
    pathsObj.insert(QStringLiteral("biosDir"), biosDir);
    pathsObj.insert(QStringLiteral("savesDir"), savesDir);
    pathsObj.insert(QStringLiteral("useIsolatedPocSaves"), useIsolatedPocSaves);
    pathsObj.insert(QStringLiteral("autoBackupSaves"), autoBackupSaves);
    pathsObj.insert(QStringLiteral("recentRoms"), recentArr);

    QJsonArray skipPatternsArr;
    for (const QString& pat : skipBiosRomPatterns) {
        if (!pat.trimmed().isEmpty()) {
            skipPatternsArr.append(pat.trimmed());
        }
    }
    QJsonObject biosObj;
    biosObj.insert(QStringLiteral("useBios"), useBios);
    biosObj.insert(QStringLiteral("skipBiosIntro"), skipBiosIntro);
    biosObj.insert(QStringLiteral("skipBiosRomPatterns"), skipPatternsArr);

    QJsonObject speedObj;
    speedObj.insert(QStringLiteral("useCustomBaseFps"), useCustomBaseFps);
    speedObj.insert(QStringLiteral("targetBaseFps"), targetBaseFps);
    speedObj.insert(QStringLiteral("fastForwardLimitFps"), fastForwardLimitFps);

    QJsonObject obj;
    obj.insert(QStringLiteral("version"), schemaVersion);
    obj.insert(QStringLiteral("videoDriver"), videoDriver);
    obj.insert(QStringLiteral("defaultScale"), defaultScale);
    obj.insert(QStringLiteral("muteAudioOnStart"), muteAudioOnStart);
    obj.insert(QStringLiteral("showFpsCounter"), showFpsCounter);
    obj.insert(QStringLiteral("enableCheevos"), enableCheevos);
    obj.insert(QStringLiteral("hardcoreMode"), hardcoreMode);
    obj.insert(QStringLiteral("bios"), biosObj);
    obj.insert(QStringLiteral("speed"), speedObj);
    obj.insert(QStringLiteral("input"), input.toJson());
    obj.insert(QStringLiteral("localPaths"), pathsObj);

    if (!writeJsonFile(dir.filePath(QStringLiteral("settings.json")), obj, false, errorReason)) {
        return false;
    }

    const QString credPath = dir.filePath(QStringLiteral("credentials.json"));
    if (hasCheevosCredentials()) {
        QJsonObject credObj;
        credObj.insert(QStringLiteral("cheevosUsername"), cheevosUsername.trimmed());
        credObj.insert(QStringLiteral("cheevosToken"), cheevosToken.trimmed());
        if (!writeJsonFile(credPath, credObj, true, errorReason)) {
            return false;
        }
    } else if (QFile::exists(credPath)) {
        QFile::remove(credPath);
    }

    return true;
}

bool AppSettings::clearCredentials(const QString& configDir, QString* errorReason) {
    cheevosUsername.clear();
    cheevosToken.clear();
    const QString credPath = QDir(resolveConfigDir(configDir)).filePath(QStringLiteral("credentials.json"));
    if (QFile::exists(credPath) && !QFile::remove(credPath)) {
        if (errorReason) {
            *errorReason = QStringLiteral("Nao foi possivel remover o arquivo de credenciais: %1").arg(credPath);
        }
        return false;
    }
    return true;
}

bool AppSettings::verifyOfficialGbaBios(const QString& biosDir, QString* statusMessage) {
    if (biosDir.trimmed().isEmpty()) {
        if (statusMessage) {
            *statusMessage = QStringLiteral("Pasta de BIOS não configurada.");
        }
        return false;
    }

    const QString biosFile = QDir(biosDir).filePath(QStringLiteral("gba_bios.bin"));
    QFile file(biosFile);
    if (!file.exists()) {
        if (statusMessage) {
            *statusMessage = QStringLiteral("gba_bios.bin não encontrado nesta pasta (o mGBA usará BIOS interna).");
        }
        return false;
    }

    if (file.size() != kOfficialGbaBiosSize) {
        if (statusMessage) {
            *statusMessage = QStringLiteral("gba_bios.bin encontrado, mas tamanho inesperado (%1 bytes; esperado 16.384).")
                                 .arg(file.size());
        }
        return false;
    }

    if (!file.open(QIODevice::ReadOnly)) {
        if (statusMessage) {
            *statusMessage = QStringLiteral("Não foi possível ler gba_bios.bin.");
        }
        return false;
    }

    const QByteArray md5 = QCryptographicHash::hash(file.readAll(), QCryptographicHash::Md5).toHex();
    const QString md5Hex = QString::fromLatin1(md5).toLower();
    if (md5Hex != kOfficialGbaBiosMd5) {
        if (statusMessage) {
            *statusMessage = QStringLiteral("gba_bios.bin tem 16.384 bytes, mas MD5 diferente (%1).").arg(md5Hex);
        }
        return false;
    }

    if (statusMessage) {
        *statusMessage = QStringLiteral("BIOS oficial de GBA verificada (16.384 bytes, MD5 válido).");
    }
    return true;
}

} // namespace rgba
