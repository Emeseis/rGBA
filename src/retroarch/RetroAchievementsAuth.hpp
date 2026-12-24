#pragma once

#include <QByteArray>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>

namespace rgba {

struct LoginResult {
    bool success = false;
    QString user;
    QString token;
    int hardcoreScore = 0;
    int softcoreScore = 0;
    QString errorMessage;
};

class RetroAchievementsAuth final : public QObject {
    Q_OBJECT

public:
    explicit RetroAchievementsAuth(QObject* parent = nullptr);

    void loginWithPassword(const QString& username, const QString& password);
    void verifyToken(const QString& username, const QString& token);

    static LoginResult parseLoginResponse(const QByteArray& body);

signals:
    void loginFinished(const rgba::LoginResult& result);

private:
    void sendLoginRequest(const QString& username, const QString& secretParamKey, const QString& secretValue);

    QNetworkAccessManager m_nam;
};

} // namespace rgba
