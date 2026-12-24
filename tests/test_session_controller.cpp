#include "FakeWindowHost.hpp"
#include "session/SessionController.hpp"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QWidget>
#include <QtTest/QtTest>

using namespace rgba;
using namespace rgba::test;

class TestSessionController final : public QObject {
    Q_OBJECT

private:
    RetroArchSessionConfig makeSyntheticConfig(const QTemporaryDir& tempDir) {
        const auto createDummyFile = [&tempDir](const QString& name) {
            const QString path = QDir(tempDir.path()).filePath(name);
            QFile f(path);
            if (f.open(QIODevice::WriteOnly)) {
                f.write("dummy");
                f.close();
            }
            return path;
        };

        RetroArchSessionConfig cfg;
        cfg.retroArchBinary = createDummyFile(QStringLiteral("fake_retroarch"));
        cfg.corePath = createDummyFile(QStringLiteral("mgba_libretro.so"));
        cfg.romPath = createDummyFile(QStringLiteral("Jogo Teste [BR].gba"));
        cfg.sessionDir = QDir(tempDir.path()).filePath(QStringLiteral("session"));
        cfg.savesDir = QDir(tempDir.path()).filePath(QStringLiteral("saves"));
        cfg.udpPort = 56200;
        return cfg;
    }

private slots:
    // P2: fluxo completo (abrir -> incorporar -> log Hardcore -> pausar -> encerrar limpo)
    void testHappyPathLifecycle() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        QWidget hostParent;
        FakeWindowHost host;
        auto proc = std::make_unique<FakeSessionProcess>();
        auto* rawProc = proc.get();

        SessionController controller(&host, std::move(proc));
        QSignalSpy readySpy(&controller, &SessionController::gameWidgetReady);
        QSignalSpy cheevosSpy(&controller, &SessionController::cheevosStateChanged);

        const auto cfg = makeSyntheticConfig(tempDir);
        QVERIFY(controller.startSession(cfg, &hostParent));
        QCOMPARE(controller.state(), SessionState::Starting);
        QCOMPARE(host.attachCalls, 1);

        host.simulateEmbedSuccess();
        QCOMPARE(controller.state(), SessionState::Running);
        QCOMPARE(readySpy.count(), 1);

        rawProc->simulateLog(QStringLiteral("[INFO] [RCHEEVOS]: Hardcore mode enabled"));
        QCOMPARE(controller.cheevosState(), CheevosState::HardcoreConfirmed);
        QVERIFY(cheevosSpy.count() >= 1);

        QVERIFY(controller.togglePause());
        QCOMPARE(controller.state(), SessionState::Paused);
        QVERIFY(controller.togglePause());
        QCOMPARE(controller.state(), SessionState::Running);

        controller.stopSession();
        QCOMPARE(controller.state(), SessionState::Stopping);
        rawProc->simulateExit(0, QProcess::NormalExit);
        QCOMPARE(controller.state(), SessionState::Idle);
    }

    // P2: falha na incorporacao da janela deve colocar sessao em erro e preservar UI utilizavel
    void testAttachFailureRecovery() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        QWidget hostParent;
        FakeWindowHost host;
        auto proc = std::make_unique<FakeSessionProcess>();
        auto* rawProc = proc.get();

        SessionController controller(&host, std::move(proc));
        QSignalSpy errorSpy(&controller, &SessionController::sessionError);

        QVERIFY(controller.startSession(makeSyntheticConfig(tempDir), &hostParent));
        host.simulateAttachFailure(QStringLiteral("Timeout simulado"));

        QCOMPARE(controller.state(), SessionState::Error);
        QCOMPARE(errorSpy.count(), 1);
        QVERIFY(controller.lastError().contains(QStringLiteral("Timeout simulado")));

        rawProc->simulateExit(0);
        // Apos erro, deve permitir iniciar uma nova tentativa
        QVERIFY(controller.startSession(makeSyntheticConfig(tempDir), &hostParent));
        QCOMPARE(controller.state(), SessionState::Starting);
    }

    // P2: perda inesperada da janela embutida durante a partida
    void testWindowLostMidSession() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        QWidget hostParent;
        FakeWindowHost host;
        auto proc = std::make_unique<FakeSessionProcess>();

        SessionController controller(&host, std::move(proc));
        QSignalSpy clearedSpy(&controller, &SessionController::gameWidgetCleared);
        QSignalSpy errorSpy(&controller, &SessionController::sessionError);

        QVERIFY(controller.startSession(makeSyntheticConfig(tempDir), &hostParent));
        host.simulateEmbedSuccess();
        QCOMPARE(controller.state(), SessionState::Running);

        host.simulateWindowLost(QStringLiteral("Janela destruida"));
        QCOMPARE(controller.state(), SessionState::Error);
        QVERIFY(clearedSpy.count() >= 1);
        QCOMPARE(errorSpy.count(), 1);
    }

    // P2: crash inesperado do processo filho do RetroArch
    void testUnexpectedProcessCrash() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        QWidget hostParent;
        FakeWindowHost host;
        auto proc = std::make_unique<FakeSessionProcess>();
        auto* rawProc = proc.get();

        SessionController controller(&host, std::move(proc));
        QSignalSpy errorSpy(&controller, &SessionController::sessionError);

        QVERIFY(controller.startSession(makeSyntheticConfig(tempDir), &hostParent));
        host.simulateEmbedSuccess();
        rawProc->simulateExit(139, QProcess::CrashExit);

        QCOMPARE(controller.state(), SessionState::Error);
        QCOMPARE(errorSpy.count(), 1);
        QVERIFY(host.detachCalls >= 1);
    }

    // D2: backup automatico do .srm e bloqueio contra duas sessoes gravando o mesmo save
    void testSaveBackupAndDuplicateLockProtection() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        auto cfg = makeSyntheticConfig(tempDir);
        cfg.autoBackupSaves = true;

        QVERIFY(QDir().mkpath(cfg.savesDir));
        const QString srmPath = QDir(cfg.savesDir).filePath(QStringLiteral("Jogo Teste [BR].srm"));
        {
            QFile srm(srmPath);
            QVERIFY(srm.open(QIODevice::WriteOnly));
            srm.write("SAVE_DATA_12345");
            srm.close();
        }

        QWidget hostParent;
        FakeWindowHost host1;
        auto proc1 = std::make_unique<FakeSessionProcess>();
        auto* rawProc1 = proc1.get();
        SessionController ctrl1(&host1, std::move(proc1));

        QVERIFY(ctrl1.startSession(cfg, &hostParent));
        QVERIFY(!ctrl1.lastBackupPath().isEmpty());
        QVERIFY(QFile::exists(ctrl1.lastBackupPath()));

        // Segunda sessao tentando abrir o mesmo save simultaneamente deve ser bloqueada
        FakeWindowHost host2;
        auto proc2 = std::make_unique<FakeSessionProcess>();
        SessionController ctrl2(&host2, std::move(proc2));
        QVERIFY(!ctrl2.startSession(cfg, &hostParent));
        QCOMPARE(ctrl2.state(), SessionState::Error);
        QVERIFY(ctrl2.lastError().contains(QStringLiteral("em uso")));

        // Ao encerrar a primeira sessao, o lock e liberado
        ctrl1.stopSession();
        rawProc1->simulateExit(0, QProcess::NormalExit);
        QCOMPARE(ctrl1.state(), SessionState::Idle);
        QVERIFY(ctrl2.startSession(cfg, &hostParent));
    }
};

QTEST_MAIN(TestSessionController)
#include "test_session_controller.moc"
