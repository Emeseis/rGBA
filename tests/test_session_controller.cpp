#include "config/AppPaths.hpp"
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
    void initTestCase() {
        qRegisterMetaType<QWidget*>("QWidget*");
    }

    void testOldTimeoutCannotKillNewSession() {
        QTemporaryDir dir;
        QWidget parent;
        FakeWindowHost host;
        auto proc = std::make_unique<FakeSessionProcess>();
        auto* raw = proc.get();
        SessionController ctrl(&host, std::move(proc));
        auto cfg = makeSyntheticConfig(dir);
        QVERIFY(ctrl.startSession(cfg, &parent));
        host.simulateEmbedSuccess();
        ctrl.restartSession(cfg, &parent);
        QVERIFY(QMetaObject::invokeMethod(&ctrl, "onStopTimeout"));
        QCOMPARE(raw->terminateCalls, 1);
        raw->fakePid++;
        raw->simulateExit(0);
        host.simulateEmbedSuccess();
        QCOMPARE(raw->startCalls, 2);
        QTest::qWait(1800);
        QCOMPARE(raw->killCalls, 0);
    }

    void testRejectedLaunchPreservesActiveConfig() {
        QTemporaryDir dir;
        QWidget parent;
        FakeWindowHost first, second;
        SessionController a(&first, std::make_unique<FakeSessionProcess>());
        SessionController b(&second, std::make_unique<FakeSessionProcess>());
        auto cfg = makeSyntheticConfig(dir);
        QVERIFY(a.startSession(cfg, &parent));
        QFile file(a.activeConfig().sessionDir + "/session_retroarch.cfg");
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto original = file.readAll();
        file.close();
        cfg.udpPort++;
        QVERIFY(!b.startSession(cfg, &parent));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(file.readAll() == original);
    }

    void testRetryWhileOldProcessIsAlive() {
        QTemporaryDir dir;
        QWidget parent;
        FakeWindowHost host;
        auto proc = std::make_unique<FakeSessionProcess>();
        auto* raw = proc.get();
        SessionController ctrl(&host, std::move(proc));
        auto cfg = makeSyntheticConfig(dir);
        QVERIFY(ctrl.startSession(cfg, &parent));
        host.simulateAttachFailure("timeout");
        QVERIFY(raw->isRunning());
        ctrl.restartSession(cfg, &parent);
        QCOMPARE(raw->startCalls, 1);
        FakeWindowHost other;
        SessionController competing(&other, std::make_unique<FakeSessionProcess>());
        QVERIFY(!competing.startSession(cfg, &parent));
        raw->simulateExit(0);
        QCOMPARE(raw->startCalls, 2);
        QCOMPARE(ctrl.state(), SessionState::Starting);
    }

    void testConcurrentRomsHaveSeparateFiles() {
        QTemporaryDir dir;
        QWidget parent;
        FakeWindowHost first, second;
        SessionController a(&first, std::make_unique<FakeSessionProcess>());
        auto proc = std::make_unique<FakeSessionProcess>();
        auto* raw = proc.get();
        SessionController b(&second, std::move(proc));
        auto cfg = makeSyntheticConfig(dir);
        QVERIFY(a.startSession(cfg, &parent));
        cfg.romPath = dir.filePath("Other.gba");
        QFile other(cfg.romPath);
        QVERIFY(other.open(QIODevice::WriteOnly));
        other.write("rom");
        other.close();
        cfg.cheevosUsername = "user";
        cfg.cheevosToken = "fake-token";
        QVERIFY(b.startSession(cfg, &parent));
        const auto runtime = b.activeConfig().sessionDir;
        QVERIFY(runtime != a.activeConfig().sessionDir);
        QVERIFY(QFile::exists(runtime + "/session_retroarch.cfg"));
        second.simulateEmbedSuccess();
        QVERIFY(!b.updateLiveTargetFps(90));
        raw->simulateExit(0);
        QVERIFY(!QDir(runtime).exists());
        QVERIFY(QDir(cfg.sessionDir + "/states").exists());
        QVERIFY(QFile::exists(a.activeConfig().sessionDir + "/session_retroarch.cfg"));
    }

    void testLaunchFailureCleansFilesAndLock() {
        QTemporaryDir dir;
        QWidget parent;
        FakeWindowHost host;
        auto proc = std::make_unique<FakeSessionProcess>();
        auto* raw = proc.get();
        raw->shouldStart = false;
        SessionController ctrl(&host, std::move(proc));
        auto cfg = makeSyntheticConfig(dir);
        cfg.cheevosUsername = "user";
        cfg.cheevosToken = "fake-token";
        QVERIFY(!ctrl.startSession(cfg, &parent));
        QVERIFY(!QDir(ctrl.activeConfig().sessionDir).exists());
        QVERIFY(ctrl.activeConfig().cheevosToken.isEmpty());
        raw->shouldStart = true;
        QVERIFY(ctrl.startSession(cfg, &parent));
    }

    void testMissingLimiterUsesNativeSync() {
        // Test executables live in tests/, outside the packaged limiter directory.
        QVERIFY(AppPaths::findFpsLimiterLibrary().isEmpty());
        QTemporaryDir dir;
        QWidget parent;
        FakeWindowHost host;
        SessionController ctrl(&host, std::make_unique<FakeSessionProcess>());
        QSignalSpy warning(&ctrl, &SessionController::sessionWarning);
        auto cfg = makeSyntheticConfig(dir);
        cfg.useCustomBaseFps = true;
        QVERIFY(ctrl.startSession(cfg, &parent));
        QCOMPARE(warning.count(), 1);
        QVERIFY(!ctrl.activeConfig().shouldUseExternalFpsLimiter());
        QFile file(ctrl.activeConfig().sessionDir + "/session_retroarch.cfg");
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto rendered = file.readAll();
        QVERIFY(rendered.contains(R"(video_vsync = "true")"));
        QVERIFY(rendered.contains(R"(audio_sync = "true")"));
    }

    void testBackupRotation_data() {
        QTest::addColumn<QString>("base");
        QTest::addColumn<QString>("other");
        QTest::newRow("brackets") << QString("Jogo [BR]") << QString("Outro");
        QTest::newRow("prefix") << QString("Jogo") << QString("Jogo.USA");
    }

    void testBackupRotation() {
        QFETCH(QString, base);
        QFETCH(QString, other);
        QTemporaryDir dir;
        auto cfg = makeSyntheticConfig(dir);
        cfg.romPath = dir.filePath(base + ".gba");
        const QDir backups(cfg.savesDir + "/.rgba-backups");
        QVERIFY(QDir().mkpath(backups.path()));
        const auto create = [](const QString& name) {
            QFile file(name);
            return file.open(QIODevice::WriteOnly) && file.write("data") == 4;
        };
        QVERIFY(create(cfg.romPath));
        QVERIFY(create(cfg.savesDir + "/" + base + ".srm"));
        for (const auto& name : {base, other}) {
            for (int i = 1; i <= 3; ++i) {
                QVERIFY(create(backups.filePath(name + QString(".2020010%1-120000.srm.bak").arg(i))));
            }
        }
        QWidget parent;
        FakeWindowHost host;
        SessionController ctrl(&host, std::make_unique<FakeSessionProcess>());
        QVERIFY(ctrl.startSession(cfg, &parent));
        QVERIFY(QFile::exists(ctrl.lastBackupPath()));
        QCOMPARE(backups.entryList(QDir::Files).size(), 6);
        QVERIFY(!QFile::exists(backups.filePath(base + ".20200101-120000.srm.bak")));
        for (int i = 1; i <= 3; ++i) {
            QVERIFY(QFile::exists(backups.filePath(other + QString(".2020010%1-120000.srm.bak").arg(i))));
        }
    }

    void testBiosSourceIsPreserved() {
        QTemporaryDir dir;
        auto cfg = makeSyntheticConfig(dir);
        cfg.biosFile = cfg.sessionDir + "/system/gba_bios.bin";
        QVERIFY(QDir().mkpath(cfg.sessionDir + "/system"));
        QFile bios(cfg.biosFile);
        QVERIFY(bios.open(QIODevice::WriteOnly));
        QCOMPARE(bios.write(QByteArray(16384, 'b')), 16384);
        bios.close();
        QString path;
        QVERIFY(ConfigBuilder::writeSessionConfigFile(cfg, &path));
        QVERIFY(bios.open(QIODevice::ReadOnly));
        QCOMPARE(bios.readAll(), QByteArray(16384, 'b'));
    }

    // P2: full lifecycle (start -> embed -> Hardcore log -> pause -> clean stop)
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

    // P2: window attach failure must put session in Error state while keeping UI usable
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
        host.simulateAttachFailure(QStringLiteral("Simulated timeout"));

        QCOMPARE(controller.state(), SessionState::Error);
        QCOMPARE(errorSpy.count(), 1);
        QVERIFY(controller.lastError().contains(QStringLiteral("Simulated timeout")));

        rawProc->simulateExit(0);
        // After an error, starting a fresh session attempt must succeed
        QVERIFY(controller.startSession(makeSyntheticConfig(tempDir), &hostParent));
        QCOMPARE(controller.state(), SessionState::Starting);
    }

    // P2: unexpected loss of embedded window mid-session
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

        host.simulateWindowLost(QStringLiteral("Window destroyed"));
        QCOMPARE(controller.state(), SessionState::Error);
        QVERIFY(clearedSpy.count() >= 1);
        QCOMPARE(errorSpy.count(), 1);
    }

    // P2: unexpected crash of the RetroArch child process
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

    // D2: automatic .srm backup and duplicate session lock protection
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

        // A second session opening the same save concurrently must be rejected
        FakeWindowHost host2;
        auto proc2 = std::make_unique<FakeSessionProcess>();
        SessionController ctrl2(&host2, std::move(proc2));
        QVERIFY(!ctrl2.startSession(cfg, &hostParent));
        QCOMPARE(ctrl2.state(), SessionState::Error);
        QVERIFY(ctrl2.lastError().contains(QStringLiteral("already in use")));

        // Stopping the first session releases the lock
        ctrl1.stopSession();
        rawProc1->simulateExit(0, QProcess::NormalExit);
        QCOMPARE(ctrl1.state(), SessionState::Idle);
        QVERIFY(ctrl2.startSession(cfg, &hostParent));
    }
};

QTEST_MAIN(TestSessionController)
#include "test_session_controller.moc"
