#pragma once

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
        return QStringLiteral("Sem jogo");
    case SessionState::Starting:
        return QStringLiteral("Abrindo jogo...");
    case SessionState::Running:
        return QStringLiteral("Jogando");
    case SessionState::Paused:
        return QStringLiteral("Pausado");
    case SessionState::Stopping:
        return QStringLiteral("Encerrando...");
    case SessionState::Error:
        return QStringLiteral("Falha na sessao");
    }
    return QStringLiteral("Desconhecido");
}

inline QString cheevosStateLabel(CheevosState state) {
    switch (state) {
    case CheevosState::Unknown:
        return QString();
    case CheevosState::Pending:
        return QStringLiteral("Verificando RetroAchievements...");
    case CheevosState::HardcoreConfirmed:
        return QStringLiteral("Hardcore confirmado");
    case CheevosState::NonHardcore:
        return QStringLiteral("Atencao: modo nao-Hardcore");
    case CheevosState::UnrecognizedRom:
        return QStringLiteral("ROM nao reconhecida no RetroAchievements");
    case CheevosState::Error:
        return QStringLiteral("Erro no RetroAchievements");
    }
    return QString();
}

} // namespace rgba
