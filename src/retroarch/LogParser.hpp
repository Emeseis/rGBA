#pragma once

#include "session/SessionState.hpp"

#include <QString>
#include <QStringList>

namespace rgba {

struct LogParseResult {
    bool cheevosStateChanged = false;
    CheevosState cheevosState = CheevosState::Unknown;
    QString detectedGameTitle;
    QString achievementSummary;
    QString sanitizedLine;
};

class LogParser {
public:
    LogParseResult feedLine(const QString& rawLine);
    void reset();

    CheevosState cheevosState() const { return m_cheevosState; }
    QString detectedGameTitle() const { return m_gameTitle; }
    QString achievementSummary() const { return m_achievementSummary; }
    const QStringList& recentSanitizedLogs() const { return m_recentLogs; }

    static QString sanitizeLine(const QString& line);

private:
    CheevosState m_cheevosState = CheevosState::Unknown;
    QString m_gameTitle;
    QString m_achievementSummary;
    QStringList m_recentLogs;
    static constexpr int kMaxLogLines = 300;
};

} // namespace rgba
