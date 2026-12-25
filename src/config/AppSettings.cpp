#include "config/AppSettings.hpp"

#include "config/AppPaths.hpp"
#include "retroarch/VideoDrivers.hpp"
#include "i18n/JsonTranslator.hpp"

#include <QCoreApplication>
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

QString trText(const char* text) {
    return QCoreApplication::translate("rGBA", text);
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
            *errorReason = trText("Could not write '%1': %2").arg(path, file.errorString());
        }
        return false;
    }

    if (ownerOnlyPermissions && !file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)) {
        if (errorReason) {
            *errorReason = trText("Could not write '%1': %2").arg(path, file.errorString());
        }
        return false;
    }
    const QByteArray payload = QJsonDocument(obj).toJson(QJsonDocument::Indented);
    if (file.write(payload) != payload.size()) {
        if (errorReason) {
            *errorReason = trText("Failed to write data to '%1'.").arg(path);
        }
        return false;
    }

    if (!file.commit()) {
        if (errorReason) {
            *errorReason = trText("Failed to commit file '%1': %2").arg(path, file.errorString());
        }
        return false;
    }

    return true;
}

bool removeCredentials(const QDir& dir, QString* errorReason) {
    // Remove the migration source first so a later load cannot restore a logged-out account.
    for (const auto& name : {QStringLiteral("rGBA/credentials.json"),
                             QStringLiteral("retroarch/session_retroarch.cfg"),
                             QStringLiteral("credentials.json")}) {
        const QString path = dir.filePath(name);
        if (QFile::exists(path) && !QFile::remove(path)) {
            if (errorReason) {
                *errorReason = trText("Could not remove credentials file: %1").arg(path);
            }
            return false;
        }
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

QString AppSettings::internalSavesDir() const {
    return internalSavesOverride.isEmpty() ? AppPaths::internalSavesDir() : internalSavesOverride;
}

QString AppSettings::effectiveSavesDir() const {
    return useInternalSaves || savesDir.trimmed().isEmpty() ? internalSavesDir() : savesDir;
}

QString AppSettings::effectiveLanguage(const QString& systemLocaleName) const {
    return JsonTranslator::resolveEffectiveLanguage(language, systemLocaleName);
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
    settings.retroArchBinary = detected.retroArchBinary;
    settings.mgbaCorePath = detected.mgbaCorePath;
    settings.romDir = detected.defaultRomDir;
    settings.biosFile = detected.defaultBiosFile;

    const QDir dir(resolveConfigDir(configDir));

    // Current settings with no credentials can mean an intentional logout.
    if (configDir.isEmpty() && !dir.exists(QStringLiteral("settings.json"))) {
        const QDir legacy(dir.filePath(QStringLiteral("rGBA")));
        dir.mkpath(QStringLiteral("."));
        const QString credentials = QStringLiteral("credentials.json");
        QJsonObject oldAccount;
        if (!dir.exists(credentials) && readJsonFile(legacy.filePath(credentials), &oldAccount)) {
            writeJsonFile(dir.filePath(credentials), oldAccount, true, nullptr);
        }
        const QString settingsFile = QStringLiteral("settings.json");
        if (legacy.exists(settingsFile)) {
            QFile::copy(legacy.filePath(settingsFile), dir.filePath(settingsFile));
        }
    }

    QJsonObject obj;
    if (readJsonFile(dir.filePath(QStringLiteral("settings.json")), &obj)) {
        settings.schemaVersion = qMax(settings.schemaVersion, obj.value(QStringLiteral("version")).toInt());

        const QString lang = obj.value(QStringLiteral("language")).toString();
        if (!lang.isEmpty()) {
            settings.language = lang;
        }
        const QString drv = obj.value(QStringLiteral("videoDriver")).toString();
        if (VideoDrivers::available().contains(drv)) {
            settings.videoDriver = drv;
        }
        settings.defaultScale = qBound(0, obj.value(QStringLiteral("defaultScale")).toInt(0), 8);
        settings.gameVolume = qBound(0, obj.value(QStringLiteral("gameVolume")).toInt(100), 100);
        settings.achievementSound = obj.value(QStringLiteral("achievementSound")).toBool(false);
        settings.muteAudioOnStart = obj.value(QStringLiteral("muteAudioOnStart")).toBool(false);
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
        if (pathsObj.contains(QStringLiteral("biosFile"))) {
            settings.biosFile = pathsObj.value(QStringLiteral("biosFile")).toString().trimmed();
        } else if (pathsObj.contains(QStringLiteral("biosDir"))) {
            // Backward compatibility: migrate legacy biosDir setting to a BIOS file inside that folder
            const QString legacyDir = pathsObj.value(QStringLiteral("biosDir")).toString().trimmed();
            if (!legacyDir.isEmpty()) {
                for (const QString& fname : {QStringLiteral("gba_bios.bin"), QStringLiteral("open_gba_bios.bin")}) {
                    const QString candidate = QDir(legacyDir).filePath(fname);
                    if (QFileInfo::exists(candidate)) {
                        settings.biosFile = candidate;
                        break;
                    }
                }
            }
        }
        loadIfValidOrKeep(pathsObj, QStringLiteral("savesDir"), settings.savesDir);
        if (pathsObj.contains(QStringLiteral("useInternalSaves"))) {
            settings.useInternalSaves = pathsObj.value(QStringLiteral("useInternalSaves")).toBool(true);
            settings.internalSavesOverride = pathsObj.value(QStringLiteral("internalSavesOverride")).toString();
        } else {
            // Preserve the effective folder and the inactive custom path without moving any saves.
            if (settings.savesDir.trimmed().isEmpty()) {
                settings.savesDir = AppPaths::legacyDefaultSavesDir();
            }
            if (pathsObj.value(QStringLiteral("useIsolatedPocSaves")).toBool()) {
                settings.internalSavesOverride = dir.filePath(QStringLiteral("retroarch/poc_saves"));
            }
            settings.useInternalSaves = !settings.internalSavesOverride.isEmpty()
                                        || settings.savesDir == AppPaths::internalSavesDir();
        }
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
            *errorReason = trText("Could not create configuration directory: %1").arg(base);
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
    pathsObj.insert(QStringLiteral("biosFile"), biosFile);
    pathsObj.insert(QStringLiteral("savesDir"), savesDir);
    pathsObj.insert(QStringLiteral("useInternalSaves"), useInternalSaves);
    if (!internalSavesOverride.isEmpty()) {
        pathsObj.insert(QStringLiteral("internalSavesOverride"), internalSavesOverride);
    }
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
    obj.insert(QStringLiteral("language"), language);
    obj.insert(QStringLiteral("videoDriver"), videoDriver);
    obj.insert(QStringLiteral("defaultScale"), defaultScale);
    obj.insert(QStringLiteral("gameVolume"), gameVolume);
    obj.insert(QStringLiteral("achievementSound"), achievementSound);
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
    } else {
        return removeCredentials(dir, errorReason);
    }
    return true;
}

bool AppSettings::clearCredentials(const QString& configDir, QString* errorReason) {
    cheevosUsername.clear();
    cheevosToken.clear();
    return removeCredentials(QDir(resolveConfigDir(configDir)), errorReason);
}

AppSettings::BiosStatus AppSettings::inspectGbaBiosFile(const QString& biosFilePath,
                                                        QString* statusMessage) {
    const QString trimmed = biosFilePath.trimmed();
    if (trimmed.isEmpty()) {
        if (statusMessage) {
            *statusMessage = trText("No BIOS file selected (mGBA will use its built-in HLE BIOS).");
        }
        return BiosStatus::NotConfigured;
    }

    QFileInfo info(trimmed);
    if (!info.exists() || !info.isFile()) {
        if (statusMessage) {
            *statusMessage = trText("Selected BIOS file was not found.");
        }
        return BiosStatus::Invalid;
    }

    if (info.size() != kOfficialGbaBiosSize) {
        if (statusMessage) {
            *statusMessage = trText("Unexpected BIOS file size (%1 bytes; expected 16,384).")
                                 .arg(info.size());
        }
        return BiosStatus::Invalid;
    }

    QFile file(trimmed);
    if (!file.open(QIODevice::ReadOnly)) {
        if (statusMessage) {
            *statusMessage = trText("Could not read selected BIOS file.");
        }
        return BiosStatus::Invalid;
    }

    const QByteArray md5 = QCryptographicHash::hash(file.readAll(), QCryptographicHash::Md5).toHex();
    const QString md5Hex = QString::fromLatin1(md5).toLower();
    if (md5Hex == kOfficialGbaBiosMd5) {
        if (statusMessage) {
            *statusMessage = trText("Official GBA BIOS verified (16,384 bytes, valid MD5).");
        }
        return BiosStatus::OfficialVerified;
    }

    if (statusMessage) {
        *statusMessage = trText("Alternative GBA BIOS selected (16,384 bytes, MD5: %1).").arg(md5Hex);
    }
    return BiosStatus::AlternativeValid;
}

} // namespace rgba
