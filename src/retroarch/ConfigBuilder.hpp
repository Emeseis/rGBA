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
    QString biosDir;
    QString savesDir;
    QString joypadAutoconfigDir;
    QString videoDriver = QStringLiteral("glcore");
    quint16 udpPort = 55355;
    bool muteAudio = true;
    bool showFpsCounter = true;
    bool enableCheevos = true;
    bool hardcoreMode = true;
    QString cheevosUsername;
    QString cheevosToken;

    // BIOS / opcoes do nucleo mGBA
    bool mgbaUseBios = true;
    bool mgbaSkipBios = false;
    bool biosExceptionApplied = false;
    bool autoBackupSaves = true;

    // Velocidade
    bool useCustomBaseFps = false;
    int targetBaseFps = 120;
    int fastForwardLimitFps = 0; // 0 = ilimitado

    // Controles
    InputConfig input = InputConfig::defaults();

    bool shouldUseExternalFpsLimiter() const {
        return useCustomBaseFps && targetBaseFps > 60;
    }

    QString effectiveVideoDriver() const {
        const QString drv = videoDriver.isEmpty() ? QStringLiteral("glcore") : videoDriver;
#if defined(Q_OS_LINUX)
        // O limitador GLX/EGL atua sobre gl/glcore; evita falha silenciosa com vulkan
        if (shouldUseExternalFpsLimiter() && drv == QStringLiteral("vulkan")) {
            return QStringLiteral("glcore");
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
    static QStringList buildLaunchArguments(const RetroArchSessionConfig& cfg,
                                            const QString& configFilePath);
};

} // namespace rgba
