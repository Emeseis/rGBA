#include "config/AppPaths.hpp"
#include "FakeWindowHost.hpp"
#include "session/SessionController.hpp"

#include "ui/MainWindow.hpp"
#include "ui/SettingsDialog.hpp"
#include <QCheckBox>
#include <QTimer>

#include <QAction>
#include <QDir>
#include <QMenu>
#include <QProcess>
#include <QScopeGuard>
#include <QSlider>
#include <QUdpSocket>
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

    void testVolumeWhileMutedAndAtZero() {
        QUdpSocket server;
        QVERIFY(server.bind(QHostAddress::LocalHost, 0));
        QTemporaryDir dir;
        QWidget parent;
        FakeWindowHost host;
        auto proc = std::make_unique<FakeSessionProcess>();
        auto* raw = proc.get();
        SessionController session(&host, std::move(proc));
        auto cfg = makeSyntheticConfig(dir);
        cfg.udpPort = server.localPort();
        cfg.muteAudio = true;
        QVERIFY(session.startSession(cfg, &parent));
        host.simulateEmbedSuccess();
        QList<QByteArray> commands;
        connect(&server, &QUdpSocket::readyRead, this, [&] {
            while (server.hasPendingDatagrams()) {
                QByteArray bytes(server.pendingDatagramSize(), Qt::Uninitialized);
                server.readDatagram(bytes.data(), bytes.size());
                commands.append(bytes);
            }
        });
        session.setGameAudio(89, true);
        QTRY_COMPARE(commands.size(), 2);
        QCOMPARE(commands, QList<QByteArray>({"VOLUME_DOWN", "VOLUME_DOWN"}));
        session.setGameAudio(0, false);
        QTest::qWait(80);
        QCOMPARE(commands.size(), 2);
        session.setGameAudio(89, false);
        QTRY_COMPARE(commands.size(), 3);
        QCOMPARE(commands.last(), QByteArray("MUTE"));
        session.setGameAudio(100, false);
        QTRY_COMPARE(commands.size(), 5);
        QCOMPARE(commands.last(), QByteArray("VOLUME_UP"));
        session.setGameAudio(1, false);
        raw->simulateExit(0);
        QTest::qWait(150);
        QCOMPARE(commands.size(), 6);
    }

    void testFpsCounterTracksLiveSession() {
        QUdpSocket server;
        QVERIFY(server.bind(QHostAddress::LocalHost, 0));
        QTemporaryDir dir;
        QWidget parent;
        FakeWindowHost host;
        SessionController session(&host, std::make_unique<FakeSessionProcess>());
        auto cfg = makeSyntheticConfig(dir);
        cfg.udpPort = server.localPort();
        QVERIFY(session.startSession(cfg, &parent));
        host.simulateEmbedSuccess();
        const bool initialFps = session.activeConfig().showFpsCounter;
        QVERIFY(session.toggleFpsCounter());
        QCOMPARE(session.activeConfig().showFpsCounter, !initialFps);
    }

#ifdef Q_OS_LINUX
    void testQuickMenuAndSettingsStayInSync() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto home = qgetenv("XDG_CONFIG_HOME");
        const auto restore = qScopeGuard([home] {
            if (home.isNull()) qunsetenv("XDG_CONFIG_HOME");
            else qputenv("XDG_CONFIG_HOME", home);
        });
        qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
        QVERIFY(AppPaths::appConfigDir().startsWith(dir.path() + "/"));
        AppSettings initial;
        initial.gameVolume = 85;
        initial.showFpsCounter = false;
        QVERIFY(initial.save());
        FakeWindowHost host;
        MainWindow window(&host);
        auto* volume = window.findChild<QSlider*>("gameVolume");
        auto* sound = window.findChild<QAction*>("achievementSound");
        auto* fps = window.findChild<QAction*>("showFpsCounter");
        auto* mute = window.findChild<QAction*>("muteGame");
        QVERIFY(volume && sound && fps && mute);
        sound->trigger();
        fps->trigger();
        mute->trigger();
        volume->setValue(32);
        for (auto* menu : window.findChildren<QMenu*>()) {
            if (menu->actions().contains(mute)) emit menu->aboutToHide();
        }
        for (bool save : {false, true}) {
            bool visited = false;
            QTimer::singleShot(0, &window, [&] {
                auto* dialog = window.findChild<SettingsDialog*>();
                QVERIFY(dialog);
                const auto close = qScopeGuard([dialog] {
                    if (dialog->isVisible()) dialog->reject();
                });
                auto* slider = dialog->findChild<QSlider*>("gameVolume");
                auto* enabled = dialog->findChild<QCheckBox*>("achievementSound");
                auto* counter = dialog->findChild<QCheckBox*>("showFpsCounter");
                auto* startup = dialog->findChild<QCheckBox*>("muteOnStart");
                QVERIFY(slider && enabled && counter && startup);
                QCOMPARE(slider->value(), 32);
                QVERIFY(enabled->isChecked() && counter->isChecked());
                QVERIFY(!startup->isChecked());
                slider->setValue(60);
                enabled->click();
                counter->click();
                startup->click();
                if (save) QVERIFY(QMetaObject::invokeMethod(dialog, "onSaveClicked"));
                visited = true;
            });
            QVERIFY(QMetaObject::invokeMethod(&window, "openSettingsDialog", Q_ARG(int, 0)));
            QVERIFY(visited);
            const auto saved = AppSettings::load();
            QCOMPARE(saved.gameVolume, save ? 60 : 32);
            QCOMPARE(volume->value(), saved.gameVolume);
            QCOMPARE(saved.achievementSound, !save);
            QCOMPARE(sound->isChecked(), saved.achievementSound);
            QCOMPARE(saved.showFpsCounter, !save);
            QCOMPARE(fps->isChecked(), saved.showFpsCounter);
            QCOMPARE(saved.muteAudioOnStart, save);
            QVERIFY(mute->isChecked());
        }
        volume->setValue(32);
        for (auto* menu : window.findChildren<QMenu*>()) {
            if (menu->actions().contains(mute)) emit menu->aboutToHide();
        }
        QCOMPARE(AppSettings::load().gameVolume, 32);
        mute->trigger();
        QVERIFY(!mute->isChecked());
        QVERIFY(QMetaObject::invokeMethod(&window, "onSessionStateChanged",
                                          Q_ARG(rgba::SessionState, SessionState::Idle)));
        QVERIFY(mute->isChecked());
    }

    void testMutedGamePlaysUnlockOutsideRetroArch() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto home = qgetenv("XDG_CONFIG_HOME");
        const auto path = qgetenv("PATH");
        const auto restore = qScopeGuard([home, path] {
            if (home.isNull()) qunsetenv("XDG_CONFIG_HOME");
            else qputenv("XDG_CONFIG_HOME", home);
            qputenv("PATH", path);
        });
        qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
        qputenv("PATH", dir.path().toUtf8());
        const QDir profile(AppPaths::appConfigDir());
        QVERIFY(profile.absolutePath().startsWith(dir.path() + "/"));
        AppSettings settings;
        settings.muteAudioOnStart = true;
        QVERIFY(settings.save());
        QFile effect(profile.filePath("unlock.ogg"));
        QVERIFY(effect.open(QIODevice::WriteOnly));
        effect.close();
        QFile player(dir.filePath("pw-play"));
        QVERIFY(player.open(QIODevice::WriteOnly));
        player.write("#!/bin/sh\nif [ -s \"$1\" ]; then /bin/cat \"$1\" > \"$0.wav\"; exit; fi\necho played >> \"$1.played\"\n");
        player.close();
        QVERIFY(player.setPermissions(QFile::ReadOwner | QFile::ExeOwner));

        FakeWindowHost host;
        MainWindow window(&host);
        auto* session = window.findChild<SessionController*>();
        auto* sound = window.findChild<QAction*>("achievementSound");
        auto* mute = window.findChild<QAction*>("muteGame");
        auto* volume = window.findChild<QSlider*>("gameVolume");
        QVERIFY(session && sound && mute && volume);
        QVERIFY(mute->isChecked() && !sound->isChecked());
        volume->setValue(42);
        for (auto* menu : window.findChildren<QMenu*>()) {
            if (menu->actions().contains(mute)) emit menu->aboutToHide();
        }
        QCOMPARE(AppSettings::load().gameVolume, 42);
        emit host.windowEmbedded(new QWidget(&window));
        emit session->achievementUnlocked(2);
        QVERIFY(window.findChildren<QProcess*>().size() == 1); // RetroArch only
        sound->trigger();
        QVERIFY(AppSettings::load().achievementSound);
        emit session->achievementUnlocked(3);
        QFile log(effect.fileName() + ".played");
        QTRY_VERIFY(log.size() > 0);
        QVERIFY(log.open(QIODevice::ReadOnly));
        QCOMPARE(log.readAll(), QByteArray("played\n"));
        QVERIFY(mute->isChecked());
        QCOMPARE(volume->value(), 42);

        QVERIFY(effect.remove());
        const QString source = AppPaths::findAchievementSound(settings.retroArchBinary);
        if (source.startsWith(":/")) { // No system RetroArch effect installed.
            emit session->achievementUnlocked(4);
            QFile copy(player.fileName() + ".wav");
            QFile bundled(source);
            QVERIFY(bundled.open(QIODevice::ReadOnly));
            QTRY_COMPARE(copy.size(), bundled.size());
            QVERIFY(copy.open(QIODevice::ReadOnly));
            QCOMPARE(copy.readAll(), bundled.readAll());
        }
    }
#endif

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
