#pragma once

#include "input/InputConfig.hpp"

#include <QString>
#include <QStringList>

namespace rgba {

struct AppSettings {
    int schemaVersion = 2;

    // Transferable preferences
    QString language = QStringLiteral("auto"); // "auto", "en", "pt_BR"
    QString videoDriver = QStringLiteral("auto");
    int defaultScale = 0; // 0 = automatic (5x if it fits, otherwise 3x), 1..8 = fixed
    bool muteAudioOnStart = false;
    int gameVolume = 100;
    bool achievementSound = false;
    bool showFpsCounter = true;
    bool enableCheevos = true;
    bool hardcoreMode = true;

    // BIOS and mGBA core options
    bool useBios = true;
    bool skipBiosIntro = false;
    // ROM filename substrings that force mgba_use_bios=ON + mgba_skip_bios=ON
    QStringList skipBiosRomPatterns = {QStringLiteral("Professor Oak")};

    // Speed controls:
    // useCustomBaseFps == false -> native 1x GBA speed (~59.73 FPS)
    // useCustomBaseFps == true  -> custom base target FPS (e.g. 90, 120, 180 FPS)
    //                              keeping Space/Tab free for unlimited fast-forward
    bool useCustomBaseFps = false;
    int targetBaseFps = 120;
    // Fast-forward cap: 0 = unlimited, >0 = max FPS during fast-forward
    int fastForwardLimitFps = 0;

    // Keyboard and gamepad bindings
    InputConfig input = InputConfig::defaults();

    // Machine-local paths (kept separate from transferable preferences)
    QString retroArchBinary;
    QString mgbaCorePath;
    QString romDir;
    QString biosFile;
    QString savesDir; // Remember the custom choice while using the internal folder.
    QString internalSavesOverride; // Only for profiles that already used the old isolated folder.
    bool useInternalSaves = true;
    bool autoBackupSaves = true;
    QStringList recentRoms;

    // Credentials stored separately in credentials.json (username + session token only)
    QString cheevosUsername;
    QString cheevosToken;

    bool hasCheevosCredentials() const {
        return !cheevosUsername.trimmed().isEmpty() && !cheevosToken.trimmed().isEmpty();
    }

    QString internalSavesDir() const;
    QString effectiveSavesDir() const;
    QString effectiveLanguage(const QString& systemLocaleName = QString()) const;
    bool shouldSkipBiosForRom(const QString& romPath, bool* matchedException = nullptr) const;
    void addRecentRom(const QString& romPath, int maxItems = 10);
    void clearRecentRoms();

    static AppSettings load(const QString& configDir = QString());
    bool save(const QString& configDir = QString(), QString* errorReason = nullptr) const;
    bool clearCredentials(const QString& configDir = QString(), QString* errorReason = nullptr);

    enum class BiosStatus {
        NotConfigured,
        OfficialVerified,
        AlternativeValid,
        Invalid,
    };

    // Inspects a specific GBA BIOS file (size and official MD5 check)
    static BiosStatus inspectGbaBiosFile(const QString& biosFilePath, QString* statusMessage = nullptr);
};

} // namespace rgba
