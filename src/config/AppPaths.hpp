#pragma once

#include <QString>

namespace rgba {

struct DetectedPaths {
    QString retroArchBinary;
    QString mgbaCorePath;
    QString defaultRomDir;
    QString defaultBiosFile;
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
    static QString findAchievementSound(const QString& retroArchBinary);
    static QString appConfigDir();
    static QString internalSavesDir();
    static QString legacyDefaultSavesDir();
    static QString isolatedRetroArchDir();

    static bool isValidRomFile(const QString& path, QString* errorReason = nullptr);
};

} // namespace rgba
