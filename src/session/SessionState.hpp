#pragma once

#include <QCoreApplication>
#include <QString>

namespace rgba {

enum class SessionState {
    Idle,
    Starting,
    Running,
    Paused,
    Stopping,
    Error
};

enum class CheevosState {
    Unknown,
    Pending,
    HardcoreConfirmed,
    NonHardcore,
    UnrecognizedRom,
    Error
};

inline QString sessionStateLabel(SessionState state) {
    switch (state) {
    case SessionState::Idle:
        return QCoreApplication::translate("rGBA", "No game loaded");
    case SessionState::Starting:
        return QCoreApplication::translate("rGBA", "Starting game...");
    case SessionState::Running:
        return QCoreApplication::translate("rGBA", "Playing");
    case SessionState::Paused:
        return QCoreApplication::translate("rGBA", "Paused");
    case SessionState::Stopping:
        return QCoreApplication::translate("rGBA", "Closing...");
    case SessionState::Error:
        return QCoreApplication::translate("rGBA", "Session error");
    }
    return QCoreApplication::translate("rGBA", "Unknown");
}

inline QString cheevosStateLabel(CheevosState state) {
    switch (state) {
    case CheevosState::Unknown:
        return QString();
    case CheevosState::Pending:
        return QCoreApplication::translate("rGBA", "Checking RetroAchievements...");
    case CheevosState::HardcoreConfirmed:
        return QCoreApplication::translate("rGBA", "Hardcore confirmed");
    case CheevosState::NonHardcore:
        return QCoreApplication::translate("rGBA", "Warning: non-Hardcore mode");
    case CheevosState::UnrecognizedRom:
        return QCoreApplication::translate("rGBA", "ROM not recognized on RetroAchievements");
    case CheevosState::Error:
        return QCoreApplication::translate("rGBA", "RetroAchievements error");
    }
    return QString();
}

} // namespace rgba
