#include "config/AppPaths.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <utility>

namespace rgba {

namespace {

QString firstExistingFile(const QStringList& candidates) {
    for (const QString& candidate : candidates) {
        if (candidate.isEmpty()) {
            continue;
        }
        const QFileInfo info(candidate);
        if (info.exists() && info.isFile()) {
            return info.absoluteFilePath();
        }
    }
    return {};
}

QString firstExistingDir(const QStringList& candidates) {
    for (const QString& candidate : candidates) {
        if (candidate.isEmpty()) {
            continue;
        }
        const QFileInfo info(candidate);
        if (info.exists() && info.isDir()) {
            return info.absoluteFilePath();
        }
    }
    return {};
}

} // namespace

QString AppPaths::findRetroArchBinary() {
    const QString inPath = QStandardPaths::findExecutable(QStringLiteral("retroarch"));
    if (!inPath.isEmpty()) {
        return inPath;
    }

#ifdef Q_OS_WIN
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    const QStringList candidates = {
        QStringLiteral("C:/RetroArch-Win64/retroarch.exe"),
        QStringLiteral("C:/Program Files/RetroArch/retroarch.exe"),
        QDir::homePath() + QStringLiteral("/RetroArch-Win64/retroarch.exe"),
        appData + QStringLiteral("/RetroArch/retroarch.exe"),
    };
#else
    const QStringList candidates = {
        QStringLiteral("/usr/bin/retroarch"),
        QStringLiteral("/usr/local/bin/retroarch"),
    };
#endif
    return firstExistingFile(candidates);
}

QString AppPaths::findMgbaCore() {
#ifdef Q_OS_WIN
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    const QStringList candidates = {
        QStringLiteral("C:/RetroArch-Win64/cores/mgba_libretro.dll"),
        QStringLiteral("C:/Program Files/RetroArch/cores/mgba_libretro.dll"),
        QDir::homePath() + QStringLiteral("/RetroArch-Win64/cores/mgba_libretro.dll"),
        appData + QStringLiteral("/RetroArch/cores/mgba_libretro.dll"),
    };
#else
    const QString home = QDir::homePath();
    const QStringList candidates = {
        QStringLiteral("/usr/lib64/libretro/mgba_libretro.so"),
        QStringLiteral("/usr/lib/libretro/mgba_libretro.so"),
        QStringLiteral("/usr/lib/x86_64-linux-gnu/libretro/mgba_libretro.so"),
        home + QStringLiteral("/.config/retroarch/cores/mgba_libretro.so"),
    };
#endif
    return firstExistingFile(candidates);
}

QString AppPaths::findDefaultBiosFile() {
    const QString home = QDir::homePath();
#ifdef Q_OS_WIN
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    const QStringList candidates = {
        home + QStringLiteral("/Jogos/BIOS/gba_bios.bin"),
        home + QStringLiteral("/Games/BIOS/gba_bios.bin"),
        QStringLiteral("C:/RetroArch-Win64/system/gba_bios.bin"),
        QStringLiteral("C:/Program Files/RetroArch/system/gba_bios.bin"),
        appData + QStringLiteral("/RetroArch/system/gba_bios.bin"),
        home + QStringLiteral("/Jogos/BIOS/open_gba_bios.bin"),
        home + QStringLiteral("/Games/BIOS/open_gba_bios.bin"),
    };
#else
    const QStringList candidates = {
        home + QStringLiteral("/Jogos/BIOS/gba_bios.bin"),
        home + QStringLiteral("/Games/BIOS/gba_bios.bin"),
        home + QStringLiteral("/.config/retroarch/system/gba_bios.bin"),
        home + QStringLiteral("/Jogos/BIOS/open_gba_bios.bin"),
        home + QStringLiteral("/Games/BIOS/open_gba_bios.bin"),
    };
#endif
    return firstExistingFile(candidates);
}

QString AppPaths::findJoypadAutoconfigDir() {
#ifdef Q_OS_WIN
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    const QStringList candidates = {
        QStringLiteral("C:/RetroArch-Win64/autoconfig"),
        QStringLiteral("C:/Program Files/RetroArch/autoconfig"),
        QDir::homePath() + QStringLiteral("/RetroArch-Win64/autoconfig"),
        appData + QStringLiteral("/RetroArch/autoconfig"),
    };
#else
    const QString home = QDir::homePath();
    const QStringList candidates = {
        QStringLiteral("/usr/share/libretro/autoconfig"),
        QStringLiteral("/usr/share/retroarch/autoconfig"),
        home + QStringLiteral("/.config/retroarch/autoconfig"),
    };
#endif
    return firstExistingDir(candidates);
}

QString AppPaths::findAchievementSound(const QString& retroArchBinary) {
    // Prefer local overrides, then the unlock effect installed with RetroArch.
    QStringList folders = {appConfigDir(), QCoreApplication::applicationDirPath()};
    if (!retroArchBinary.isEmpty()) {
        folders << QFileInfo(retroArchBinary).absoluteDir().filePath(QStringLiteral("assets/sounds"));
    }
    folders << QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation))
                   .filePath(QStringLiteral("retroarch/assets/sounds"));
#ifdef Q_OS_LINUX
    folders << QStringLiteral("/usr/share/libretro/assets/sounds")
            << QStringLiteral("/usr/share/retroarch/assets/sounds")
            << QStringLiteral("/usr/local/share/libretro/assets/sounds");
#endif
    for (const auto& folder : std::as_const(folders)) {
        const QDir dir(folder);
        const QString file = firstExistingFile({dir.filePath(QStringLiteral("unlock.wav")),
                                                dir.filePath(QStringLiteral("unlock.ogg"))});
        if (!file.isEmpty()) {
            return file;
        }
    }
    return QStringLiteral(":/sounds/achievement.wav");
}

QString AppPaths::findFpsLimiterLibrary() {
#if defined(Q_OS_LINUX)
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        QDir(appDir).filePath(QStringLiteral("librgba_fps_limiter.so")),
        QDir(appDir).filePath(QStringLiteral("../lib/librgba_fps_limiter.so")),
        QDir(appDir).filePath(QStringLiteral("../lib64/librgba_fps_limiter.so")),
    };
    return firstExistingFile(candidates);
#elif defined(Q_OS_WIN)
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString dllPath = QDir(appDir).filePath(QStringLiteral("rgba_fps_limiter.dll"));
    const QString manifestPath = QDir(appDir).filePath(QStringLiteral("VK_LAYER_RGBA_fps_limiter.json"));
    if (QFileInfo(dllPath).isFile() && QFileInfo(manifestPath).isFile()) {
        return QFileInfo(dllPath).absoluteFilePath();
    }
    return {};
#else
    return {};
#endif
}

QString AppPaths::appConfigDir() {
    QString base = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (base.isEmpty()) {
        base = QDir::homePath() + QStringLiteral("/.config/rgba");
    }
    return base;
}

QString AppPaths::legacyDefaultSavesDir() {
    const QString home = QDir::homePath();
    const QString existing = firstExistingDir({
        home + QStringLiteral("/Jogos/Saves/GBA"),
        home + QStringLiteral("/Games/Saves/GBA"),
    });
    return existing.isEmpty() ? internalSavesDir() : existing;
}

QString AppPaths::internalSavesDir() {
    const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (!dataDir.isEmpty()) {
        return QDir(dataDir).filePath(QStringLiteral("saves"));
    }
    return QDir(appConfigDir()).filePath(QStringLiteral("saves"));
}

QString AppPaths::isolatedRetroArchDir() {
    return QDir(appConfigDir()).filePath(QStringLiteral("retroarch"));
}

DetectedPaths AppPaths::detect() {
    DetectedPaths paths;
    paths.retroArchBinary = findRetroArchBinary();
    paths.mgbaCorePath = findMgbaCore();
    paths.appConfigDir = appConfigDir();
    paths.isolatedRetroArchDir = isolatedRetroArchDir();

    const QString home = QDir::homePath();
    paths.defaultRomDir = firstExistingDir({
        home + QStringLiteral("/Jogos/ROMs/GBA"),
        home + QStringLiteral("/Games/ROMs/GBA"),
        home,
    });
    paths.defaultBiosFile = findDefaultBiosFile();

    return paths;
}

bool AppPaths::isValidRomFile(const QString& path, QString* errorReason) {
    if (path.trimmed().isEmpty()) {
        if (errorReason) {
            *errorReason = QCoreApplication::translate("rGBA", "No ROM file selected.");
        }
        return false;
    }

    const QFileInfo info(path);
    if (!info.exists()) {
        if (errorReason) {
            *errorReason = QCoreApplication::translate("rGBA", "ROM file does not exist: %1").arg(path);
        }
        return false;
    }
    if (!info.isFile() || !info.isReadable()) {
        if (errorReason) {
            *errorReason = QCoreApplication::translate("rGBA", "ROM file cannot be read: %1").arg(path);
        }
        return false;
    }

    const QString suffix = info.suffix().toLower();
    if (suffix != QStringLiteral("gba") && suffix != QStringLiteral("zip") && suffix != QStringLiteral("7z")) {
        if (errorReason) {
            *errorReason = QCoreApplication::translate(
                               "rGBA", "Unsupported file format (.%1). Use .gba, .zip, or .7z.")
                               .arg(suffix);
        }
        return false;
    }

    return true;
}

} // namespace rgba
