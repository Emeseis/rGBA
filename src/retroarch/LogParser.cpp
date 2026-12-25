#include "retroarch/LogParser.hpp"

#include <QCoreApplication>
#include <QRegularExpression>

namespace rgba {

bool LogParser::isVideoInitFailure(const QString& line) {
    // Match startup diagnostics, excluding unrelated input, shader, filter and core errors.
    static const QRegularExpression pattern(
        QStringLiteral(R"(cannot open (?:threaded )?video driver|)"
                       R"(failed to (?:open|init(?:ialize)?) (?:the )?video driver|)"
                       R"(video driver initialization failed|fatal error received in video_driver_init_internal|)"
                       R"(\[(?:vulkan|glcore|gl|d3d11)\]:? (?:failed to (?:get vulkan context|set video mode|)"
                       R"(create (?:vulkan instance|device|swapchain)|open vulkan loader)|)"
                       R"(hardware rendering context initialization failed))"),
        QRegularExpression::CaseInsensitiveOption);
    return pattern.match(line).hasMatch();
}

QString LogParser::sanitizeLine(const QString& line) {
    static const QRegularExpression secretPattern(
        QStringLiteral("(cheevos_(?:password|token)\\s*=\\s*\"?)([^\"\\s]+)(\"?)"),
        QRegularExpression::CaseInsensitiveOption);

    static const QRegularExpression urlTokenPattern(
        QStringLiteral("([?&](?:t|p|password|token)=)([^&\\s]+)"),
        QRegularExpression::CaseInsensitiveOption);

    QString sanitized = line;
    sanitized.replace(secretPattern, QStringLiteral("\\1[REDACTED]\\3"));
    sanitized.replace(urlTokenPattern, QStringLiteral("\\1[REDACTED]"));
    return sanitized;
}

void LogParser::reset() {
    m_cheevosState = CheevosState::Unknown;
    m_gameId = 0;
    m_romHash.clear();
    m_gameTitle.clear();
    m_achievementSummary.clear();
    m_recentLogs.clear();
    m_liveUnlocks.clear();
}

LogParseResult LogParser::feedLine(const QString& rawLine) {
    LogParseResult result;
    result.sanitizedLine = sanitizeLine(rawLine.trimmed());
    result.cheevosState = m_cheevosState;
    result.detectedGameId = m_gameId;
    result.detectedRomHash = m_romHash;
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

    // ROM MD5 hash: "[RCHEEVOS] Generated hash 074c2b4a321ae345d9f42cff9a2531ab"
    static const QRegularExpression hashRegex(
        QStringLiteral("\\[RCHEEVOS\\].*?(?:Generated hash|Fetching data for hash)\\s+([0-9a-fA-F]{32})"),
        QRegularExpression::CaseInsensitiveOption);
    const auto mHash = hashRegex.match(result.sanitizedLine);
    if (mHash.hasMatch()) {
        m_romHash = mHash.captured(1).toLower();
        result.detectedRomHash = m_romHash;
    }

    // 1) "[RCHEEVOS] Identified game: 668 "Pokémon Emerald Version" (605b89b67018abcea91e693a4dd25be3)"
    static const QRegularExpression identifiedQuotedRegex(
        QStringLiteral("\\[RCHEEVOS\\].*?Identified game:\\s*(\\d+)\\s+\"([^\"]+)\"(?:\\s*\\(([0-9a-fA-F]{32})\\))?"),
        QRegularExpression::CaseInsensitiveOption);
    // 2) Fallback: "[RCHEEVOS]: Game 515 loaded: Pokemon - FireRed Version"
    static const QRegularExpression loadedColonRegex(
        QStringLiteral("\\[RCHEEVOS\\].*?Game\\s+(\\d+)\\s+loaded:\\s*(.+)$"),
        QRegularExpression::CaseInsensitiveOption);
    // 3) Fallback Game ID: "[RCHEEVOS] Starting session for game 668"
    static const QRegularExpression gameIdOnlyRegex(
        QStringLiteral("\\[RCHEEVOS\\].*?(?:Starting session for game|Game)\\s+(\\d+)\\b"),
        QRegularExpression::CaseInsensitiveOption);

    const auto mQuoted = identifiedQuotedRegex.match(result.sanitizedLine);
    if (mQuoted.hasMatch()) {
        m_gameId = mQuoted.captured(1).toInt();
        m_gameTitle = mQuoted.captured(2).trimmed();
        if (!mQuoted.captured(3).isEmpty()) {
            m_romHash = mQuoted.captured(3).toLower();
        }
        result.detectedGameId = m_gameId;
        result.detectedGameTitle = m_gameTitle;
        result.detectedRomHash = m_romHash;
    } else {
        const auto mLoaded = loadedColonRegex.match(result.sanitizedLine);
        if (mLoaded.hasMatch()) {
            m_gameId = mLoaded.captured(1).toInt();
            m_gameTitle = mLoaded.captured(2).trimmed();
            result.detectedGameId = m_gameId;
            result.detectedGameTitle = m_gameTitle;
        } else if (m_gameId == 0) {
            const auto mId = gameIdOnlyRegex.match(result.sanitizedLine);
            if (mId.hasMatch()) {
                m_gameId = mId.captured(1).toInt();
                result.detectedGameId = m_gameId;
            }
        }
    }

    // The local trigger and the server acknowledgement can both appear for the same ID.
    static const QRegularExpression unlockRegex(
        QStringLiteral(R"(\[RCHEEVOS\]:?\s*(?:Awarding achievement\s+(\d+)\b|Achievement\s+(\d+)\s+(?:unlocked|awarded)\b))"),
        QRegularExpression::CaseInsensitiveOption);
    const auto match = unlockRegex.match(result.sanitizedLine);
    if (match.hasMatch()) {
        const int id = match.captured(match.lastCapturedIndex()).toInt();
        if (id > 0 && !m_liveUnlocks.contains(id)) {
            m_liveUnlocks.insert(id);
            result.unlockedAchievementId = id;
        }
    }

    // Achievement progress (PT or EN): "Você desbloqueou 126 de 197 conquistas" / "You have 126 of 197 achievements unlocked"
    static const QRegularExpression progressRegex(
        QStringLiteral("(?:desbloqueou|have)\\s+(\\d+)\\s+(?:de|of)\\s+(\\d+)\\s+(?:conquistas|achievements)"),
        QRegularExpression::CaseInsensitiveOption);
    const auto mProg = progressRegex.match(result.sanitizedLine);
    if (mProg.hasMatch()) {
        m_achievementSummary = QCoreApplication::translate("rGBA", "%1/%2 achievements")
                                   .arg(mProg.captured(1), mProg.captured(2));
        result.achievementSummary = m_achievementSummary;
    }

    // Check negative states first to avoid false positives on "hardcore not active"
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
