#pragma once

#include <QCoreApplication>
#include <QStringList>
#include <utility>

namespace rgba::VideoDrivers {

enum class Platform { Windows, Linux };
#ifdef Q_OS_WIN
inline constexpr Platform current = Platform::Windows;
#else
inline constexpr Platform current = Platform::Linux;
#endif

inline QStringList available(Platform platform = current) {
    if (platform == Platform::Windows) {
        return {QStringLiteral("d3d11"), QStringLiteral("glcore"), QStringLiteral("vulkan")};
    }
    return {QStringLiteral("glcore"), QStringLiteral("gl"), QStringLiteral("vulkan")};
}

inline bool supportsLimiter(const QString& driver, Platform platform = current) {
    return platform == Platform::Windows ? driver == QStringLiteral("vulkan")
                                         : driver == QStringLiteral("glcore") || driver == QStringLiteral("gl");
}

// An explicit preference comes first within its compatibility group.
inline QStringList attempts(const QString& preference, bool customFps, Platform platform = current) {
    QStringList drivers = available(platform);
    if (drivers.removeOne(preference)) {
        drivers.prepend(preference);
    }
    if (!customFps) {
        return drivers;
    }
    QStringList limited, native;
    for (const QString& driver : std::as_const(drivers)) {
        (supportsLimiter(driver, platform) ? limited : native).append(driver);
    }
    return limited + native;
}

inline QString label(const QString& driver) {
    if (driver == QStringLiteral("d3d11")) return QStringLiteral("Direct3D 11");
    if (driver == QStringLiteral("glcore")) return QStringLiteral("OpenGL Core");
    if (driver == QStringLiteral("vulkan")) return QStringLiteral("Vulkan");
    if (driver == QStringLiteral("gl")) {
        return QCoreApplication::translate("rGBA", "OpenGL (compatibility)");
    }
    return QCoreApplication::translate("rGBA", "Automatic (recommended)");
}

} // namespace rgba::VideoDrivers
