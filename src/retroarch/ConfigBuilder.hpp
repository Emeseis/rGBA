#pragma once

#include "input/InputConfig.hpp"

#include <QString>
#include <QStringList>
#include <QtGlobal>

namespace rgba {

struct RetroArchSessionConfig {
    QString retroArchBinary;
    QString corePath;
    QString romPath;
    QString sessionDir;
    QString biosFile;
    QString savesDir;
    QString joypadAutoconfigDir;
    QString videoDriver = QStringLiteral("glcore");
    quint16 udpPort = 55355;
    int retroArchLanguage = 0; // 0 = English, 7 = Portuguese (Brazil)
    bool muteAudio = false;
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

    bool shouldUseExternalFpsLimiter() const {
#if defined(Q_OS_LINUX) || defined(Q_OS_WIN)
        return useCustomBaseFps && targetBaseFps > 60;
#else
        return false;
#endif
    }

    QString effectiveVideoDriver() const {
        const QString drv = videoDriver.isEmpty() ? QStringLiteral("glcore") : videoDriver;
#if defined(Q_OS_LINUX)
        // The Linux GLX/EGL frame limiter targets gl/glcore; avoid silent mismatch when vulkan is selected
        if (shouldUseExternalFpsLimiter() && drv == QStringLiteral("vulkan")) {
            return QStringLiteral("glcore");
        }
#elif defined(Q_OS_WIN)
        // The Windows built-in Vulkan layer frame limiter targets vulkan
        if (shouldUseExternalFpsLimiter() && drv != QStringLiteral("vulkan")) {
            return QStringLiteral("vulkan");
        }
#endif
        return drv;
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
