#pragma once

#include <QString>

namespace rgba {

struct DetectedPaths {
    QString retroArchBinary;
    QString mgbaCorePath;
    QString defaultRomDir;
    QString defaultBiosFile;
    QString defaultSavesDir;
    QString appConfigDir;
    QString isolatedRetroArchDir;
};

class AppPaths {
public:
    static DetectedPaths detect();

    static QString findRetroArchBinary();
    static QString findMgbaCore();
    static QString findDefaultBiosFile();
    static QString findJoypadAutoconfigDir();
    static QString findFpsLimiterLibrary();
    static QString appConfigDir();
    static QString defaultUserSavesDir();
    static QString isolatedRetroArchDir();
    static QString isolatedPocSavesDir();

    static bool isValidRomFile(const QString& path, QString* errorReason = nullptr);
};

} // namespace rgba
