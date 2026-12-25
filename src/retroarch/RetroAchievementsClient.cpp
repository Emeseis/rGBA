#include "retroarch/RetroAchievementsClient.hpp"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QUrl>
#include <QUrlQuery>

namespace rgba {

namespace {

const QString kConnectEndpoint = QStringLiteral("https://retroachievements.org/dorequest.php");
const QString kBadgeBaseUrl = QStringLiteral("https://media.retroachievements.org/Badge/");

QString normalizeImageUrl(const QString& raw) {
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    if (trimmed.startsWith(QStringLiteral("http://")) || trimmed.startsWith(QStringLiteral("https://"))) {
        return trimmed;
    }
    if (trimmed.startsWith(QLatin1Char('/'))) {
        return QStringLiteral("https://media.retroachievements.org") + trimmed;
    }
    return QStringLiteral("https://media.retroachievements.org/") + trimmed;
}

AchievementItem parseSingleAchievement(const QJsonObject& obj, int setGameId) {
    AchievementItem item;
    item.id = obj.value(QStringLiteral("ID")).toInt(obj.value(QStringLiteral("Id")).toInt(0));
    item.setGameId = setGameId;
    item.title = obj.value(QStringLiteral("Title")).toString();
    item.description = obj.value(QStringLiteral("Description")).toString();
    item.points = obj.value(QStringLiteral("Points")).toInt(0);
    item.badgeName = obj.value(QStringLiteral("BadgeName")).toString();
    item.type = obj.value(QStringLiteral("Type")).toString().trimmed().toLower();
    item.rarityHardcore = obj.value(QStringLiteral("RarityHardcore")).toDouble(0.0);
    item.displayOrder = obj.value(QStringLiteral("DisplayOrder")).toInt(0);
    item.flags = obj.value(QStringLiteral("Flags")).toInt(3);

    const QString explicitUrl = obj.value(QStringLiteral("BadgeURL")).toString(
        obj.value(QStringLiteral("BadgeUrl")).toString());
    const QString explicitLocked = obj.value(QStringLiteral("BadgeLockedURL")).toString(
        obj.value(QStringLiteral("BadgeLockedUrl")).toString());

    if (!explicitUrl.isEmpty()) {
        item.badgeUrl = normalizeImageUrl(explicitUrl);
    } else if (!item.badgeName.isEmpty()) {
        item.badgeUrl = kBadgeBaseUrl + item.badgeName + QStringLiteral(".png");
    }

    if (!explicitLocked.isEmpty()) {
        item.badgeLockedUrl = normalizeImageUrl(explicitLocked);
    } else if (!item.badgeName.isEmpty()) {
        item.badgeLockedUrl = kBadgeBaseUrl + item.badgeName + QStringLiteral("_lock.png");
    }

    return item;
}

QList<AchievementItem> parseAchievementsContainer(const QJsonValue& value, int setGameId) {
    QList<AchievementItem> list;
    if (value.isArray()) {
        const QJsonArray arr = value.toArray();
        list.reserve(arr.size());
        for (const QJsonValue& entry : arr) {
            if (!entry.isObject()) {
                continue;
            }
            const AchievementItem item = parseSingleAchievement(entry.toObject(), setGameId);
            if (item.id > 0 && item.flags == 3) {
                list.append(item);
            }
        }
    } else if (value.isObject()) {
        const QJsonObject map = value.toObject();
        for (auto it = map.constBegin(); it != map.constEnd(); ++it) {
            if (!it.value().isObject()) {
                continue;
            }
            const AchievementItem item = parseSingleAchievement(it.value().toObject(), setGameId);
            if (item.id > 0 && item.flags == 3) {
                list.append(item);
            }
        }
    }
    return list;
}

QNetworkRequest makeConnectRequest() {
    QNetworkRequest req{QUrl(kConnectEndpoint)};
    req.setHeader(QNetworkRequest::ContentTypeHeader,
                  QStringLiteral("application/x-www-form-urlencoded"));
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("rGBA/" RGBA_VERSION));
    req.setTransferTimeout(15000);
    return req;
}

} // namespace

QString AchievementSet::displayTypeLabel() const {
    const QString t = type.trimmed().toLower();
    if (t == QStringLiteral("core") || t.isEmpty()) {
        return QStringLiteral("Base Set");
    }
    if (t == QStringLiteral("bonus")) {
        return QStringLiteral("Subset · Bonus");
    }
    if (t == QStringLiteral("specialty")) {
        return QStringLiteral("Subset · Specialty");
    }
    if (t == QStringLiteral("exclusive")) {
        return QStringLiteral("Subset · Exclusive");
    }
    return QStringLiteral("Subset · %1").arg(type);
}

int AchievementSet::unlockedHardcoreCount() const {
    int count = 0;
    for (const auto& item : achievements) {
        if (item.unlockedHardcore) {
            ++count;
        }
    }
    return count;
}

int AchievementSet::unlockedAnyCount() const {
    int count = 0;
    for (const auto& item : achievements) {
        if (item.unlockedHardcore || item.unlockedSoftcore) {
            ++count;
        }
    }
    return count;
}

int AchievementSet::earnedHardcorePoints() const {
    int pts = 0;
    for (const auto& item : achievements) {
        if (item.unlockedHardcore) {
            pts += item.points;
        }
    }
    return pts;
}

int AchievementSet::totalPoints() const {
    int pts = 0;
    for (const auto& item : achievements) {
        pts += item.points;
    }
    return pts;
}

int GameAchievementsData::totalAchievements() const {
    int count = 0;
    for (const auto& set : sets) {
        count += static_cast<int>(set.achievements.size());
    }
    return count;
}

int GameAchievementsData::unlockedHardcoreCount() const {
    int count = 0;
    for (const auto& set : sets) {
        count += set.unlockedHardcoreCount();
    }
    return count;
}

int GameAchievementsData::totalPoints() const {
    int pts = 0;
    for (const auto& set : sets) {
        pts += set.totalPoints();
    }
    return pts;
}

int GameAchievementsData::earnedHardcorePoints() const {
    int pts = 0;
    for (const auto& set : sets) {
        pts += set.earnedHardcorePoints();
    }
    return pts;
}

RetroAchievementsClient::RetroAchievementsClient(QObject* parent, QNetworkAccessManager* network)
    : QObject(parent), m_nam(network ? network : new QNetworkAccessManager(this)) {}

void RetroAchievementsClient::fetchGameAchievements(const QString& username,
                                                    const QString& token,
                                                    const QString& romHash,
                                                    int fallbackGameId) {
    ++m_generation;
    m_unlockError = false;
    m_pendingData = GameAchievementsData{};
    m_pendingData.romHash = romHash;
    m_pendingUnlockRequests = 0;
    m_hardcoreUnlocks.clear();
    m_softcoreUnlocks.clear();

    if (username.trimmed().isEmpty() || token.trimmed().isEmpty()) {
        m_pendingData.errorMessage = tr("Configure and verify your RetroAchievements account first.");
        emit gameAchievementsLoaded(m_pendingData);
        return;
    }

    if (romHash.trimmed().isEmpty()) {
        if (fallbackGameId > 0) {
            startLegacyPatchFallback(username, token, fallbackGameId);
            return;
        }
        m_pendingData.errorMessage = tr("Waiting for RetroArch to identify the game and ROM MD5 hash.");
        emit gameAchievementsLoaded(m_pendingData);
        return;
    }

    QUrlQuery form;
    form.addQueryItem(QStringLiteral("r"), QStringLiteral("achievementsets"));
    form.addQueryItem(QStringLiteral("u"), username.trimmed());
    form.addQueryItem(QStringLiteral("t"), token.trimmed());
    form.addQueryItem(QStringLiteral("m"), romHash.trimmed().toLower());

    QNetworkReply* reply = m_nam->post(makeConnectRequest(), form.toString(QUrl::FullyEncoded).toUtf8());
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, username, token, romHash, fallbackGameId, generation = m_generation]() {
                reply->deleteLater();
                if (generation != m_generation) {
                    return;
                }
                const QByteArray body = reply->readAll();
                if (reply->error() != QNetworkReply::NoError && body.isEmpty()) {
                    GameAchievementsData errData;
                    errData.errorMessage = tr("Network error fetching achievements: %1")
                                               .arg(reply->errorString());
                    emit gameAchievementsLoaded(errData);
                    return;
                }

                GameAchievementsData parsed = parseAchievementSetsResponse(body);
                parsed.romHash = romHash;
                if (!parsed.success && fallbackGameId > 0) {
                    startLegacyPatchFallback(username, token, fallbackGameId);
                    return;
                }
                if (!parsed.success) {
                    emit gameAchievementsLoaded(parsed);
                    return;
                }

                m_pendingData = parsed;
                fetchUnlocksForLoadedSets(username, token);
            });
}

void RetroAchievementsClient::startLegacyPatchFallback(const QString& username,
                                                       const QString& token,
                                                       int gameId) {
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("r"), QStringLiteral("patch"));
    form.addQueryItem(QStringLiteral("u"), username.trimmed());
    form.addQueryItem(QStringLiteral("t"), token.trimmed());
    form.addQueryItem(QStringLiteral("g"), QString::number(gameId));

    QNetworkReply* reply = m_nam->post(makeConnectRequest(), form.toString(QUrl::FullyEncoded).toUtf8());
    connect(reply, &QNetworkReply::finished, this, [this, reply, username, token, generation = m_generation]() {
        reply->deleteLater();
        if (generation != m_generation) {
            return;
        }
        const QByteArray body = reply->readAll();
        if (reply->error() != QNetworkReply::NoError && body.isEmpty()) {
            GameAchievementsData errData;
            errData.errorMessage = tr("Network error fetching achievements: %1")
                                       .arg(reply->errorString());
            emit gameAchievementsLoaded(errData);
            return;
        }

        GameAchievementsData parsed = parseAchievementSetsResponse(body);
        if (!parsed.success) {
            emit gameAchievementsLoaded(parsed);
            return;
        }

        m_pendingData = parsed;
        fetchUnlocksForLoadedSets(username, token);
    });
}

void RetroAchievementsClient::fetchUnlocksForLoadedSets(const QString& username, const QString& token) {
    QSet<int> uniqueGameIds;
    for (const auto& set : m_pendingData.sets) {
        if (set.gameId > 0) {
            uniqueGameIds.insert(set.gameId);
        }
    }
    if (uniqueGameIds.isEmpty() && m_pendingData.gameId > 0) {
        uniqueGameIds.insert(m_pendingData.gameId);
    }

    if (uniqueGameIds.isEmpty()) {
        emit gameAchievementsLoaded(m_pendingData);
        return;
    }

    m_pendingUnlockRequests = static_cast<int>(uniqueGameIds.size()) * 2;

    for (int gid : uniqueGameIds) {
        for (int hardcoreFlag : {1, 0}) {
            QUrlQuery form;
            form.addQueryItem(QStringLiteral("r"), QStringLiteral("unlocks"));
            form.addQueryItem(QStringLiteral("u"), username.trimmed());
            form.addQueryItem(QStringLiteral("t"), token.trimmed());
            form.addQueryItem(QStringLiteral("g"), QString::number(gid));
            form.addQueryItem(QStringLiteral("h"), QString::number(hardcoreFlag));

            QNetworkReply* reply = m_nam->post(
                makeConnectRequest(), form.toString(QUrl::FullyEncoded).toUtf8());
            connect(reply, &QNetworkReply::finished, this, [this, reply, hardcoreFlag, generation = m_generation]() {
                reply->deleteLater();
                if (generation != m_generation) {
                    return;
                }
                bool ok = false;
                const QSet<int> unlocked = parseUnlocksResponse(reply->readAll(), &ok);
                if (ok) {
                    if (hardcoreFlag == 1) {
                        m_hardcoreUnlocks.unite(unlocked);
                    } else {
                        m_softcoreUnlocks.unite(unlocked);
                    }
                }
                if (!ok || reply->error() != QNetworkReply::NoError) {
                    m_unlockError = true;
                }
                --m_pendingUnlockRequests;
                finalizeIfUnlocksDone();
            });
        }
    }
}

void RetroAchievementsClient::finalizeIfUnlocksDone() {
    if (m_pendingUnlockRequests != 0) {
        return;
    }

    if (m_unlockError) {
        GameAchievementsData error;
        error.errorMessage = tr("Could not load unlocks. Try refreshing.");
        emit gameAchievementsLoaded(error);
        return;
    }

    for (auto& set : m_pendingData.sets) {
        for (auto& item : set.achievements) {
            item.unlockedHardcore = m_hardcoreUnlocks.contains(item.id);
            item.unlockedSoftcore = m_softcoreUnlocks.contains(item.id);
        }
    }

    emit gameAchievementsLoaded(m_pendingData);
}

GameAchievementsData RetroAchievementsClient::parseAchievementSetsResponse(const QByteArray& body) {
    GameAchievementsData data;

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(body, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        data.errorMessage = tr("Invalid JSON response from RetroAchievements.");
        return data;
    }

    const QJsonObject root = doc.object();
    if (!root.value(QStringLiteral("Success")).toBool(false)) {
        data.errorMessage = root.value(QStringLiteral("Error")).toString();
        if (data.errorMessage.isEmpty()) {
            data.errorMessage = tr("RetroAchievements returned no achievements for this ROM.");
        }
        return data;
    }

    // Modern multiset/subsets format (r=achievementsets)
    if (root.contains(QStringLiteral("Sets")) && root.value(QStringLiteral("Sets")).isArray()) {
        data.gameId = root.value(QStringLiteral("GameId")).toInt(
            root.value(QStringLiteral("GameID")).toInt(root.value(QStringLiteral("ID")).toInt(0)));
        data.title = root.value(QStringLiteral("Title")).toString();
        data.imageIconUrl = normalizeImageUrl(
            root.value(QStringLiteral("ImageIconUrl")).toString(
                root.value(QStringLiteral("ImageIconURL")).toString()));

        const QJsonArray setsArr = root.value(QStringLiteral("Sets")).toArray();
        for (const QJsonValue& val : setsArr) {
            if (!val.isObject()) {
                continue;
            }
            const QJsonObject setObj = val.toObject();
            AchievementSet set;
            set.gameId = setObj.value(QStringLiteral("GameId")).toInt(
                setObj.value(QStringLiteral("GameID")).toInt(data.gameId));
            set.achievementSetId = setObj.value(QStringLiteral("AchievementSetId")).toInt(
                setObj.value(QStringLiteral("AchievementSetID")).toInt(0));
            set.type = setObj.value(QStringLiteral("Type")).toString(QStringLiteral("core")).toLower();
            set.title = setObj.value(QStringLiteral("Title")).toString().trimmed();
            if (set.title.isEmpty()) {
                set.title = (set.type == QStringLiteral("core"))
                                ? QStringLiteral("Base Set")
                                : QStringLiteral("Subset #%1").arg(set.gameId);
            }
            set.imageIconUrl = normalizeImageUrl(
                setObj.value(QStringLiteral("ImageIconUrl")).toString(
                    setObj.value(QStringLiteral("ImageIconURL")).toString()));
            set.achievements = parseAchievementsContainer(
                setObj.value(QStringLiteral("Achievements")), set.gameId);

            if (!set.achievements.isEmpty()) {
                data.sets.append(set);
            }
        }

        data.success = !data.sets.isEmpty();
        if (!data.success) {
            data.errorMessage = tr("No active achievement sets were returned for this game.");
        }
        return data;
    }

    // Legacy format (r=patch -> PatchData)
    if (root.contains(QStringLiteral("PatchData")) && root.value(QStringLiteral("PatchData")).isObject()) {
        const QJsonObject pd = root.value(QStringLiteral("PatchData")).toObject();
        data.gameId = pd.value(QStringLiteral("ID")).toInt(0);
        data.title = pd.value(QStringLiteral("Title")).toString();
        data.imageIconUrl = normalizeImageUrl(
            pd.value(QStringLiteral("ImageIconURL")).toString(
                pd.value(QStringLiteral("ImageIcon")).toString()));

        AchievementSet baseSet;
        baseSet.gameId = data.gameId;
        baseSet.type = QStringLiteral("core");
        baseSet.title = QStringLiteral("Base Set");
        baseSet.imageIconUrl = data.imageIconUrl;
        baseSet.achievements = parseAchievementsContainer(pd.value(QStringLiteral("Achievements")), data.gameId);

        if (!baseSet.achievements.isEmpty()) {
            data.sets.append(baseSet);
            data.success = true;
        } else {
            data.errorMessage = tr("This game has no official achievements.");
        }
        return data;
    }

    data.errorMessage = tr("Unrecognized achievements response format.");
    return data;
}

QSet<int> RetroAchievementsClient::parseUnlocksResponse(const QByteArray& body, bool* ok) {
    QSet<int> ids;
    if (ok != nullptr) {
        *ok = false;
    }

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(body, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return ids;
    }

    const QJsonObject root = doc.object();
    if (!root.value(QStringLiteral("Success")).toBool(false)) {
        return ids;
    }

    const auto unlocks = root.value(QStringLiteral("UserUnlocks"));
    if (!unlocks.isArray()) {
        return {};
    }
    for (const auto& val : unlocks.toArray()) {
        const int id = val.toInt(0);
        if (id <= 0) {
            return {};
        }
        ids.insert(id);
    }
    if (ok != nullptr) {
        *ok = true;
    }
    return ids;
}

QString RetroAchievementsClient::badgeCacheFilePath(const QString& url) const {
    const QString cacheBase = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (cacheBase.isEmpty()) {
        return {};
    }
    const QDir dir(QDir(cacheBase).filePath(QStringLiteral("ra-badges")));
    if (!dir.exists()) {
        dir.mkpath(QStringLiteral("."));
    }
    const QByteArray hash = QCryptographicHash::hash(url.toUtf8(), QCryptographicHash::Sha1).toHex();
    return dir.filePath(QString::fromLatin1(hash) + QStringLiteral(".png"));
}

QPixmap RetroAchievementsClient::cachedBadge(const QString& url) const {
    return m_badgeMemoryCache.value(url);
}

void RetroAchievementsClient::requestBadge(const QString& url) {
    if (url.isEmpty() || m_badgeMemoryCache.contains(url) || m_badgesInFlight.contains(url)) {
        return;
    }

    const QString diskPath = badgeCacheFilePath(url);
    if (!diskPath.isEmpty() && QFile::exists(diskPath)) {
        QPixmap pix;
        if (pix.load(diskPath)) {
            m_badgeMemoryCache.insert(url, pix);
            emit badgeReady(url, pix);
            return;
        }
    }

    m_badgesInFlight.insert(url);
    QNetworkRequest req{QUrl(url)};
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("rGBA/" RGBA_VERSION));
    req.setTransferTimeout(10000);

    QNetworkReply* reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, url, diskPath]() {
        reply->deleteLater();
        m_badgesInFlight.remove(url);

        if (reply->error() != QNetworkReply::NoError) {
            return;
        }

        const QByteArray imgBytes = reply->readAll();
        QPixmap pix;
        if (!pix.loadFromData(imgBytes)) {
            return;
        }

        if (!diskPath.isEmpty()) {
            QFile f(diskPath);
            if (f.open(QIODevice::WriteOnly)) {
                f.write(imgBytes);
                f.close();
            }
        }

        m_badgeMemoryCache.insert(url, pix);
        emit badgeReady(url, pix);
    });
}

} // namespace rgba
