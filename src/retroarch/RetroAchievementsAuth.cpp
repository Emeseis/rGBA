#include "retroarch/RetroAchievementsAuth.hpp"

#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QUrlQuery>

namespace rgba {

RetroAchievementsAuth::RetroAchievementsAuth(QObject* parent)
    : QObject(parent), m_nam(this) {}

void RetroAchievementsAuth::loginWithPassword(const QString& username, const QString& password) {
    if (username.trimmed().isEmpty() || password.isEmpty()) {
        LoginResult res;
        res.errorMessage = QStringLiteral("Informe usuário e senha do RetroAchievements.");
        emit loginFinished(res);
        return;
    }
    sendLoginRequest(username.trimmed(), QStringLiteral("p"), password);
}

void RetroAchievementsAuth::verifyToken(const QString& username, const QString& token) {
    if (username.trimmed().isEmpty() || token.trimmed().isEmpty()) {
        LoginResult res;
        res.errorMessage = QStringLiteral("Nenhuma conta conectada para verificar.");
        emit loginFinished(res);
        return;
    }
    sendLoginRequest(username.trimmed(), QStringLiteral("t"), token.trimmed());
}

void RetroAchievementsAuth::sendLoginRequest(const QString& username,
                                             const QString& secretParamKey,
                                             const QString& secretValue) {
    QNetworkRequest req(QUrl(QStringLiteral("https://retroachievements.org/dorequest.php")));
    req.setHeader(QNetworkRequest::ContentTypeHeader,
                  QStringLiteral("application/x-www-form-urlencoded"));
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("rGBA/0.1.0"));
    req.setTransferTimeout(12000);

    QUrlQuery form;
    form.addQueryItem(QStringLiteral("r"), QStringLiteral("login2"));
    form.addQueryItem(QStringLiteral("u"), username);
    form.addQueryItem(secretParamKey, secretValue);

    const QByteArray payload = form.toString(QUrl::FullyEncoded).toUtf8();
    QNetworkReply* reply = m_nam.post(req, payload);

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const QByteArray body = reply->readAll();

        if (reply->error() != QNetworkReply::NoError && body.isEmpty()) {
            LoginResult res;
            res.errorMessage = QStringLiteral("Erro de rede ao conectar ao RetroAchievements: %1")
                                   .arg(reply->errorString());
            emit loginFinished(res);
            return;
        }

        LoginResult parsed = parseLoginResponse(body);
        if (!parsed.success && parsed.errorMessage.isEmpty() && reply->error() != QNetworkReply::NoError) {
            parsed.errorMessage = QStringLiteral("Erro HTTP/rede: %1").arg(reply->errorString());
        }
        emit loginFinished(parsed);
    });
}

LoginResult RetroAchievementsAuth::parseLoginResponse(const QByteArray& body) {
    LoginResult res;
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(body, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        res.errorMessage = QStringLiteral("Resposta inesperada do servidor RetroAchievements.");
        return res;
    }

    const QJsonObject obj = doc.object();
    const bool ok = obj.value(QStringLiteral("Success")).toBool(false);
    if (!ok) {
        res.errorMessage = obj.value(QStringLiteral("Error")).toString();
        if (res.errorMessage.isEmpty()) {
            res.errorMessage = QStringLiteral("Credenciais inválidas ou login recusado pelo servidor.");
        }
        return res;
    }

    res.success = true;
    res.user = obj.value(QStringLiteral("User")).toString();
    res.token = obj.value(QStringLiteral("Token")).toString();
    res.hardcoreScore = obj.value(QStringLiteral("Score")).toInt(0);
    res.softcoreScore = obj.value(QStringLiteral("SoftcoreScore")).toInt(0);

    if (res.token.isEmpty()) {
        res.success = false;
        res.errorMessage = QStringLiteral("O servidor aceitou o login, mas não retornou um token de sessão.");
    }
    return res;
}

} // namespace rgba
