#pragma once

#include "session/SessionState.hpp"

#include <QSet>
#include <QString>
#include <QStringList>

namespace rgba {

struct LogParseResult {
    bool cheevosStateChanged = false;
    CheevosState cheevosState = CheevosState::Unknown;
    int detectedGameId = 0;
    QString detectedRomHash;
    QString detectedGameTitle;
    QString achievementSummary;
    int unlockedAchievementId = 0;
    QString sanitizedLine;
};

class LogParser {
public:
    LogParseResult feedLine(const QString& rawLine);
    void reset();

    CheevosState cheevosState() const { return m_cheevosState; }
    int detectedGameId() const { return m_gameId; }
    QString detectedRomHash() const { return m_romHash; }
    QString detectedGameTitle() const { return m_gameTitle; }
    QString achievementSummary() const { return m_achievementSummary; }
    const QStringList& recentSanitizedLogs() const { return m_recentLogs; }

    static bool isVideoInitFailure(const QString& line);
    static QString sanitizeLine(const QString& line);

private:
    CheevosState m_cheevosState = CheevosState::Unknown;
    int m_gameId = 0;
    QString m_romHash;
    QString m_gameTitle;
    QString m_achievementSummary;
    QSet<int> m_liveUnlocks;
    QStringList m_recentLogs;
    static constexpr int kMaxLogLines = 300;
};

} // namespace rgba
