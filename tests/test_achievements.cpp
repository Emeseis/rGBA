#include "ui/AchievementsDialog.hpp"

#include <QLabel>
#include <QNetworkReply>
#include <QProgressBar>
#include <QtTest/QtTest>
#include <algorithm>
#include <cstring>

using namespace rgba;

class ControlledReply final : public QNetworkReply {
public:
    ControlledReply(const QNetworkRequest& request, QObject* parent) : QNetworkReply(parent) {
        setRequest(request);
        setUrl(request.url());
        open(QIODevice::ReadOnly);
    }

    void abort() override {}

    void finish(const QByteArray& data) {
        body = data;
        setFinished(true);
        emit finished();
    }

private:
    qint64 readData(char* target, qint64 maxSize) override {
        if (body.isEmpty()) {
            return -1;
        }
        const auto size = qMin<qint64>(maxSize, body.size());
        std::memcpy(target, body.constData(), size);
        body.remove(0, size);
        return size;
    }

    QByteArray body;
};

class ControlledNetwork final : public QNetworkAccessManager {
public:
    QList<ControlledReply*> requests;

private:
    QNetworkReply* createRequest(Operation, const QNetworkRequest& req, QIODevice*) override {
        auto* reply = new ControlledReply(req, this);
        requests.append(reply);
        return reply;
    }
};

class TestAchievements final : public QObject {
    Q_OBJECT

    const QByteArray game = R"({"Success":true,"GameId":1,"Sets":[{"Achievements":[{"ID":99}]}]})";
    const QByteArray empty = R"({"Success":true,"UserUnlocks":[]})";
    const QByteArray earned = R"({"Success":true,"UserUnlocks":[99]})";

private slots:
    void testOutOfOrderResponses() {
        ControlledNetwork network;
        RetroAchievementsClient client(nullptr, &network);
        QSignalSpy loaded(&client, &RetroAchievementsClient::gameAchievementsLoaded);
        client.fetchGameAchievements("A", "fake", "a");
        client.fetchGameAchievements("B", "fake", "b");
        QCOMPARE(network.requests.at(1)->request().rawHeader("User-Agent"), QByteArray("rGBA/" RGBA_VERSION));
        network.requests.at(1)->finish(game);
        network.requests.at(0)->finish(game);
        QCOMPARE(network.requests.size(), 4);
        client.fetchGameAchievements("C", "fake", "c");
        network.requests.at(4)->finish(game);
        network.requests.at(2)->finish(earned);
        network.requests.at(3)->finish(earned);
        QCOMPARE(loaded.count(), 0);
        network.requests.at(5)->finish(empty);
        network.requests.at(6)->finish(empty);
        QCOMPARE(loaded.count(), 1);
        const auto data = loaded.first().first().value<GameAchievementsData>();
        QVERIFY(data.success);
        QCOMPARE(data.romHash, QStringLiteral("c"));
        QCOMPARE(data.unlockedHardcoreCount(), 0);
    }

    void testFailedRefreshAndAccountSwitch() {
        ControlledNetwork network;
        AchievementsDialog dialog(nullptr, &network);
        auto* bar = dialog.findChild<QProgressBar*>();
        QVERIFY(bar);
        dialog.setSessionContext("A", "fake", "hash", 1, {}, CheevosState::HardcoreConfirmed);
        network.requests.at(0)->finish(game);
        network.requests.at(1)->finish(earned);
        network.requests.at(2)->finish(empty);
        QCOMPARE(bar->value(), 100);
        dialog.refresh();
        network.requests.at(3)->finish(game);
        network.requests.at(4)->finish(R"({"Success":true})");
        network.requests.at(5)->finish(empty);
        QCOMPARE(bar->value(), 100);
        dialog.setSessionContext("B", "other", "hash", 1, {}, CheevosState::HardcoreConfirmed);
        QCOMPARE(network.requests.size(), 7);
        QCOMPARE(bar->value(), 0);
        network.requests.at(6)->finish(game);
        network.requests.at(7)->finish(empty);
        network.requests.at(8)->finish(empty);
        QCOMPARE(bar->value(), 0);
        dialog.markAchievementUnlocked(99);
        QCOMPARE(bar->value(), 100);
    }

    void testDelayedIconSurvivesListRebuild() {
        ControlledNetwork network;
        AchievementsDialog dialog(nullptr, &network);
        auto* client = dialog.findChild<RetroAchievementsClient*>();
        auto* icon = dialog.findChild<QLabel*>("gameIcon");
        QVERIFY(client && icon);
        GameAchievementsData data;
        data.success = true;
        data.imageIconUrl = "https://example.invalid/game.png";
        emit client->gameAchievementsLoaded(data);
        QVERIFY(QMetaObject::invokeMethod(&dialog, "rebuildList"));
        QPixmap image(12, 12);
        image.fill(Qt::red);
        emit client->badgeReady(data.imageIconUrl, image);
        QVERIFY(!icon->pixmap().isNull());
        dialog.setSessionContext({}, {}, {}, 0, {}, CheevosState::Unknown);
        emit client->badgeReady(data.imageIconUrl, image);
        QVERIFY(icon->pixmap().isNull());
    }

    void testSoftcoreDoesNotAwardHardcore() {
        AchievementsDialog dialog;
        dialog.setCheevosState(CheevosState::NonHardcore);
        GameAchievementsData data;
        data.success = true;
        AchievementSet set;
        AchievementItem item;
        item.id = 99;
        item.title = "Test";
        set.achievements.append(item);
        data.sets.append(set);
        auto* client = dialog.findChild<RetroAchievementsClient*>();
        QVERIFY(client);
        emit client->gameAchievementsLoaded(data);
        dialog.markAchievementUnlocked(item.id);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        auto* bar = dialog.findChild<QProgressBar*>();
        QVERIFY(bar);
        QCOMPARE(bar->value(), 0);
        const auto labels = dialog.findChildren<QLabel*>();
        QVERIFY(std::any_of(labels.cbegin(), labels.cend(), [](QLabel* label) {
            return label->text() == QStringLiteral("Softcore");
        }));
    }
};

QTEST_MAIN(TestAchievements)
#include "test_achievements.moc"
