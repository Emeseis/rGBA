#include "retroarch/LogParser.hpp"

#include <QRegularExpression>

namespace rgba {

QString LogParser::sanitizeLine(const QString& line) {
    static const QRegularExpression secretPattern(
        QStringLiteral("(cheevos_(?:password|token)\\s*=\\s*\"?)([^\"\\s]+)(\"?)"),
        QRegularExpression::CaseInsensitiveOption);

    static const QRegularExpression urlTokenPattern(
        QStringLiteral("([?&](?:t|p|password|token)=)([^&\\s]+)"),
        QRegularExpression::CaseInsensitiveOption);

    QString sanitized = line;
    sanitized.replace(secretPattern, QStringLiteral("\\1[OCULTO]\\3"));
    sanitized.replace(urlTokenPattern, QStringLiteral("\\1[OCULTO]"));
    return sanitized;
}

void LogParser::reset() {
    m_cheevosState = CheevosState::Unknown;
    m_gameTitle.clear();
    m_achievementSummary.clear();
    m_recentLogs.clear();
}

LogParseResult LogParser::feedLine(const QString& rawLine) {
    LogParseResult result;
    result.sanitizedLine = sanitizeLine(rawLine.trimmed());
    result.cheevosState = m_cheevosState;
    result.detectedGameTitle = m_gameTitle;
    result.achievementSummary = m_achievementSummary;

    if (result.sanitizedLine.isEmpty()) {
        return result;
    }

    m_recentLogs.append(result.sanitizedLine);
    while (m_recentLogs.size() > kMaxLogLines) {
        m_recentLogs.removeFirst();
    }

    const QString lower = result.sanitizedLine.toLower();
    if (!lower.contains(QStringLiteral("[rcheevos]")) && !lower.contains(QStringLiteral("cheevos"))) {
        return result;
    }

    CheevosState nextState = m_cheevosState;

    // 1) "[RCHEEVOS] Identified game: 668 "Pokémon Emerald Version" (hash)"
    static const QRegularExpression identifiedQuotedRegex(
        QStringLiteral("\\[RCHEEVOS\\].*?Identified game:\\s*\\d+\\s+\"([^\"]+)\""),
        QRegularExpression::CaseInsensitiveOption);
    // 2) Fallback: "[RCHEEVOS]: Game 515 loaded: Pokemon - FireRed Version"
    static const QRegularExpression loadedColonRegex(
        QStringLiteral("\\[RCHEEVOS\\].*?Game\\s+\\d+\\s+loaded:\\s*(.+)$"),
        QRegularExpression::CaseInsensitiveOption);

    const auto mQuoted = identifiedQuotedRegex.match(result.sanitizedLine);
    if (mQuoted.hasMatch()) {
        m_gameTitle = mQuoted.captured(1).trimmed();
        result.detectedGameTitle = m_gameTitle;
    } else {
        const auto mLoaded = loadedColonRegex.match(result.sanitizedLine);
        if (mLoaded.hasMatch()) {
            m_gameTitle = mLoaded.captured(1).trimmed();
            result.detectedGameTitle = m_gameTitle;
        }
    }

    // Progresso de conquistas (PT ou EN): "Você desbloqueou 126 de 197 conquistas" / "You have 126 of 197 achievements unlocked"
    static const QRegularExpression progressRegex(
        QStringLiteral("(?:desbloqueou|have)\\s+(\\d+)\\s+(?:de|of)\\s+(\\d+)\\s+(?:conquistas|achievements)"),
        QRegularExpression::CaseInsensitiveOption);
    const auto mProg = progressRegex.match(result.sanitizedLine);
    if (mProg.hasMatch()) {
        m_achievementSummary = QStringLiteral("%1/%2 conquistas")
                                   .arg(mProg.captured(1), mProg.captured(2));
        result.achievementSummary = m_achievementSummary;
    }

    // Verifica primeiro estados negativos para evitar falso positivo em "hardcore not active"
    if (lower.contains(QStringLiteral("hardcore not active"))
        || lower.contains(QStringLiteral("hardcore mode disabled"))
        || lower.contains(QStringLiteral("hardcore disabled"))
        || lower.contains(QStringLiteral("softcore"))
        || lower.contains(QStringLiteral("non-hardcore"))
        || lower.contains(QStringLiteral("casual"))) {
        nextState = CheevosState::NonHardcore;
    } else if (lower.contains(QStringLiteral("hardcore mode enabled"))
               || lower.contains(QStringLiteral("hardcore enabled"))
               || lower.contains(QStringLiteral("playing in hardcore mode"))
               || lower.contains(QStringLiteral("hardcore active"))
               || lower.contains(QStringLiteral("hardcore mode active"))) {
        nextState = CheevosState::HardcoreConfirmed;
    } else if (lower.contains(QStringLiteral("unknown game"))
               || lower.contains(QStringLiteral("unidentified"))
               || lower.contains(QStringLiteral("game not found"))
               || lower.contains(QStringLiteral("not found in database"))) {
        nextState = CheevosState::UnrecognizedRom;
    } else if (lower.contains(QStringLiteral("login failed"))
               || lower.contains(QStringLiteral("invalid credentials"))
               || lower.contains(QStringLiteral("could not connect"))
               || lower.contains(QStringLiteral("failed"))
               || lower.contains(QStringLiteral("error"))) {
        nextState = CheevosState::Error;
    } else if (m_cheevosState == CheevosState::Unknown
               && (lower.contains(QStringLiteral("identifying"))
                   || lower.contains(QStringLiteral("logging in"))
                   || lower.contains(QStringLiteral("logged in as"))
                   || lower.contains(QStringLiteral("loading")))) {
        nextState = CheevosState::Pending;
    }

    if (nextState != m_cheevosState) {
        m_cheevosState = nextState;
        result.cheevosState = nextState;
        result.cheevosStateChanged = true;
    }

    return result;
}

} // namespace rgba
