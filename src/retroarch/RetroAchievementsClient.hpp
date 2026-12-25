#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPixmap>
#include <QSet>
#include <QString>

namespace rgba {

struct AchievementItem {
    int id = 0;
    int setGameId = 0;
    QString title;
    QString description;
    int points = 0;
    QString badgeName;
    QString badgeUrl;
    QString badgeLockedUrl;
    QString type; // "", "progression", "win_condition", "missable"
    double rarityHardcore = 0.0;
    int displayOrder = 0;
    int flags = 3; // 3 = core/official
    bool unlockedHardcore = false;
    bool unlockedSoftcore = false;

    QString activeBadgeUrl() const {
        return (unlockedHardcore || unlockedSoftcore) ? badgeUrl : badgeLockedUrl;
    }
};

struct AchievementSet {
    int gameId = 0;
    int achievementSetId = 0;
    QString title;
    QString type; // "core", "bonus", "specialty", "exclusive"
    QString imageIconUrl;
    QList<AchievementItem> achievements;

    QString displayTypeLabel() const;
    int unlockedHardcoreCount() const;
    int unlockedAnyCount() const;
    int earnedHardcorePoints() const;
    int totalPoints() const;
};

struct GameAchievementsData {
    bool success = false;
    int gameId = 0;
    QString title;
    QString imageIconUrl;
    QString romHash;
    QList<AchievementSet> sets;
    QString errorMessage;

    int totalAchievements() const;
    int unlockedHardcoreCount() const;
    int totalPoints() const;
    int earnedHardcorePoints() const;
};

class RetroAchievementsClient final : public QObject {
    Q_OBJECT

public:
    explicit RetroAchievementsClient(QObject* parent = nullptr, QNetworkAccessManager* network = nullptr);

    void fetchGameAchievements(const QString& username,
                               const QString& token,
                               const QString& romHash,
                               int fallbackGameId = 0);

    void requestBadge(const QString& url);
    QPixmap cachedBadge(const QString& url) const;

    static GameAchievementsData parseAchievementSetsResponse(const QByteArray& body);
    static QSet<int> parseUnlocksResponse(const QByteArray& body, bool* ok = nullptr);

signals:
    void gameAchievementsLoaded(const rgba::GameAchievementsData& data);
    void badgeReady(const QString& url, const QPixmap& pixmap);

private:
    void startLegacyPatchFallback(const QString& username, const QString& token, int gameId);
    void fetchUnlocksForLoadedSets(const QString& username, const QString& token);
    void finalizeIfUnlocksDone();
    QString badgeCacheFilePath(const QString& url) const;

    QNetworkAccessManager* m_nam;
    quint64 m_generation = 0;
    bool m_unlockError = false;
    GameAchievementsData m_pendingData;
    int m_pendingUnlockRequests = 0;
    QSet<int> m_hardcoreUnlocks;
    QSet<int> m_softcoreUnlocks;

    QHash<QString, QPixmap> m_badgeMemoryCache;
    QSet<QString> m_badgesInFlight;
};

} // namespace rgba
