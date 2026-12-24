#pragma once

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
    QString videoDriver = QStringLiteral("glcore");
    quint16 udpPort = 55355;
    bool muteAudio = true;
    bool enableCheevos = true;
    bool hardcoreMode = true;
    QString cheevosUsername;
    QString cheevosToken;
};

class ConfigBuilder {
public:
    static QString renderSessionConfig(const RetroArchSessionConfig& cfg);
    static bool writeSessionConfigFile(const RetroArchSessionConfig& cfg,
                                       QString* outConfigPath,
                                       QString* errorReason = nullptr);
    static QStringList buildLaunchArguments(const RetroArchSessionConfig& cfg,
                                            const QString& configFilePath);
};

} // namespace rgba
