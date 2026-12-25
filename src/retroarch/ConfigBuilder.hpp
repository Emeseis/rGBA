#pragma once

#include "input/InputConfig.hpp"
#include "retroarch/VideoDrivers.hpp"

#include <QString>
#include <QStringList>
#include <QtGlobal>

namespace rgba {

struct RetroArchSessionConfig {
    QString retroArchBinary;
    QString corePath;
    QString romPath;
    QString sessionDir;
    QString statesDir;
    QString biosFile;
    QString savesDir;
    QString joypadAutoconfigDir;
    QString videoDriver = QStringLiteral("auto");
    quint16 udpPort = 55355;
    int retroArchLanguage = 0; // 0 = English, 7 = Portuguese (Brazil)
    bool muteAudio = false;
    int gameVolume = 100;
    bool gameMuted() const { return muteAudio || gameVolume == 0; }
    int volumeHalfDb() const;
    bool showFpsCounter = true;
    bool enableCheevos = true;
    bool hardcoreMode = true;
    QString cheevosUsername;
    QString cheevosToken;

    // BIOS / mGBA core options
    bool mgbaUseBios = true;
    bool mgbaSkipBios = false;
    bool biosExceptionApplied = false;
    bool autoBackupSaves = true;

    // Speed
    bool useCustomBaseFps = false;
    int targetBaseFps = 120;
    int fastForwardLimitFps = 0; // 0 = unlimited

    // Controls
    InputConfig input = InputConfig::defaults();

    QString effectiveStatesDir() const;

    bool shouldUseExternalFpsLimiter() const {
#if defined(Q_OS_LINUX) || defined(Q_OS_WIN)
        return useCustomBaseFps && targetBaseFps > 60;
#else
        return false;
#endif
    }

    QString effectiveVideoDriver() const {
        return VideoDrivers::attempts(videoDriver, shouldUseExternalFpsLimiter()).first();
    }
};

class ConfigBuilder {
public:
    static QString renderSessionConfig(const RetroArchSessionConfig& cfg);
    static QString renderMgbaCoreOptions(const RetroArchSessionConfig& cfg);
    static bool writeSessionConfigFile(const RetroArchSessionConfig& cfg,
                                       QString* outConfigPath,
                                       QString* errorReason = nullptr);
    static QString sessionLogFilePath(const RetroArchSessionConfig& cfg);
    static QStringList buildLaunchArguments(const RetroArchSessionConfig& cfg,
                                            const QString& configFilePath);
};

} // namespace rgba
