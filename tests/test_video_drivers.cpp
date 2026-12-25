#include "FakeWindowHost.hpp"
#include "config/AppPaths.hpp"
#include "ui/SettingsDialog.hpp"

#include <QComboBox>
#include <QLabel>
#include <QRadioButton>
#include <QTemporaryDir>
#include <QtTest/QtTest>

using namespace rgba;
using namespace rgba::test;

class TestVideoDrivers final : public QObject {
    Q_OBJECT

    static RetroArchSessionConfig config(const QTemporaryDir& temp) {
        RetroArchSessionConfig cfg;
        cfg.romPath = temp.filePath("test.gba");
        cfg.corePath = temp.filePath("core");
        cfg.retroArchBinary = temp.filePath("retroarch");
        cfg.sessionDir = temp.filePath("sessions");
        cfg.savesDir = temp.path();
        for (const auto& path : {cfg.romPath, cfg.corePath, cfg.retroArchBinary, temp.filePath("test.srm")}) {
            QFile file(path);
            if (file.open(QIODevice::WriteOnly)) file.write("test");
        }
        return cfg;
    }

private slots:
    void testPlatformOrder() {
        using namespace VideoDrivers;
        QCOMPARE(attempts("auto", false, Platform::Windows), QStringList({"d3d11", "glcore", "vulkan"}));
        QCOMPARE(attempts("auto", true, Platform::Windows), QStringList({"vulkan", "d3d11", "glcore"}));
        QCOMPARE(attempts("auto", false, Platform::Linux), QStringList({"glcore", "gl", "vulkan"}));
        QCOMPARE(attempts("vulkan", true, Platform::Linux), QStringList({"glcore", "gl", "vulkan"}));
        QCOMPARE(attempts("gl", true, Platform::Linux), QStringList({"gl", "glcore", "vulkan"}));
        QCOMPARE(attempts("vulkan", false, Platform::Linux), QStringList({"vulkan", "glcore", "gl"}));
        QCOMPARE(attempts("d3d11", true, Platform::Windows).first(), QStringLiteral("vulkan"));
    }

    void testRetryWithLimiterAndSingleBackup() {
        QVERIFY(!AppPaths::findFpsLimiterLibrary().isEmpty());
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        auto cfg = config(dir);
        cfg.useCustomBaseFps = true;
        QWidget parent;
        FakeWindowHost host;
        auto process = std::make_unique<FakeSessionProcess>();
        auto* raw = process.get();
        SessionController session(&host, std::move(process));
        QSignalSpy errors(&session, &SessionController::sessionError);
        QSignalSpy warnings(&session, &SessionController::sessionWarning);
        QVERIFY(session.startSession(cfg, &parent));
        const auto runtime = session.activeConfig().sessionDir;
        const auto order = VideoDrivers::attempts(cfg.videoDriver, true);
        for (const auto& driver : order) {
            QCOMPARE(session.state(), SessionState::Starting);
            QCOMPARE(session.activeConfig().sessionDir, runtime);
            QCOMPARE(session.activeConfig().videoDriver, driver);
            const bool limited = VideoDrivers::supportsLimiter(driver);
            QCOMPARE(session.activeConfig().shouldUseExternalFpsLimiter(), limited);
            QCOMPARE(raw->lastEnvironment.value("RGBA_TARGET_FPS_FILE").isEmpty(), !limited);
            QFile file(runtime + "/session_retroarch.cfg");
            QVERIFY(file.open(QIODevice::ReadOnly));
            const auto contents = file.readAll();
            file.close();
            QVERIFY(contents.contains("video_driver = \"" + driver.toUtf8() + "\""));
            QVERIFY(contents.contains(limited ? "video_vsync = \"false\"" : "video_vsync = \"true\""));
            QVERIFY(QFile::exists(dir.filePath(".test.srm.lock")));
            raw->simulateLog("[ERROR] [Video] Cannot open video driver. Exiting...");
            raw->simulateExit(1);
        }
        QCOMPARE(raw->startCalls, 3);
        QCOMPARE(warnings.count(), 2);
        QCOMPARE(errors.count(), 1);
        QCOMPARE(session.state(), SessionState::Error);
        QVERIFY(!QFile::exists(dir.filePath(".test.srm.lock")));
        QCOMPARE(QDir(dir.filePath(".rgba-backups")).entryList(QDir::Files).size(), 1);
        QVERIFY(!QDir(runtime).exists());
    }

    void testManualFallbackSuccess() {
        QTemporaryDir dir;
        auto cfg = config(dir);
        cfg.videoDriver = "vulkan";
        QWidget parent;
        FakeWindowHost host;
        auto process = std::make_unique<FakeSessionProcess>();
        auto* raw = process.get();
        SessionController session(&host, std::move(process));
        QVERIFY(session.startSession(cfg, &parent));
        QCOMPARE(session.activeConfig().videoDriver, QStringLiteral("vulkan"));
        raw->simulateLog("[ERROR] [Vulkan] Failed to create Vulkan instance (-9).");
        host.simulateAttachFailure("timeout");
        QCOMPARE(raw->startCalls, 1);
        raw->simulateExit(1);
        QCOMPARE(session.activeConfig().videoDriver, VideoDrivers::available().first());
        QCOMPARE(cfg.videoDriver, QStringLiteral("vulkan"));
        host.simulateEmbedSuccess();
        QCOMPARE(session.state(), SessionState::Running);
        raw->simulateLog("[ERROR] Cannot open video driver.");
        raw->simulateExit(1);
        QCOMPARE(raw->startCalls, 2);
        QCOMPARE(session.state(), SessionState::Error);
    }

    void testNoRetryOnUnrelatedFailuresOrStop() {
        QTemporaryDir dir;
        const auto cfg = config(dir);
        QWidget parent;
        FakeWindowHost host;
        auto process = std::make_unique<FakeSessionProcess>();
        auto* raw = process.get();
        SessionController session(&host, std::move(process));
        QVERIFY(session.startSession(cfg, &parent));
        raw->simulateLog("[ERROR] [Video] Cannot initialize input driver. Exiting...");
        raw->simulateLog("[ERROR] Failed to initialize audio driver.");
        raw->simulateLog("[ERROR] Failed to load content.");
        raw->simulateExit(1);
        QCOMPARE(session.state(), SessionState::Error);
        QCOMPARE(raw->startCalls, 1);
        QVERIFY(session.startSession(cfg, &parent));
        raw->simulateLog("[ERROR] Failed to initialize video driver.");
        session.stopSession();
        raw->simulateExit(1);
        QCOMPARE(session.state(), SessionState::Idle);
        QCOMPARE(raw->startCalls, 2);
    }

#ifdef Q_OS_LINUX
    void testProcessOutputTriggersRetry() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        auto cfg = config(dir);
        QFile script(cfg.retroArchBinary);
        QVERIFY(script.open(QIODevice::WriteOnly | QIODevice::Truncate));
        script.write(R"(#!/bin/sh
if grep -q 'video_driver = "glcore"' "$3"; then
    echo '[ERROR] [Video] Cannot open video driver. Exiting...' >&2
    exit 1
fi
exit 0
)");
        script.close();
        QVERIFY(script.setPermissions(QFile::ReadOwner | QFile::ExeOwner));
        QWidget parent;
        FakeWindowHost host;
        SessionController session(&host);
        QSignalSpy errors(&session, &SessionController::sessionError);
        QVERIFY(session.startSession(cfg, &parent));
        QTRY_COMPARE(session.state(), SessionState::Idle);
        QCOMPARE(host.attachCalls, 2);
        QCOMPARE(session.activeConfig().videoDriver, QStringLiteral("gl"));
        QCOMPARE(errors.count(), 0);
    }
#endif

    void testPreferencesAndPreview() {
        QTemporaryDir dir;
        const auto initial = AppSettings::load(dir.path());
        QCOMPARE(initial.videoDriver, QStringLiteral("auto"));
        SettingsDialog dialog(initial, SettingsDialog::TabAudioVideo);
        auto* drivers = dialog.findChild<QComboBox*>("videoDriver");
        auto* custom = dialog.findChild<QRadioButton*>("customSpeed");
        auto* note = dialog.findChild<QLabel*>("videoDriverNote");
        QVERIFY(drivers && custom && note);
        QCOMPARE(drivers->currentData().toString(), QStringLiteral("auto"));
        QCOMPARE(drivers->count(), 4);
        QVERIFY(note->text().contains(VideoDrivers::label(VideoDrivers::available().first())));
        const QString manual = VideoDrivers::current == VideoDrivers::Platform::Windows ? "d3d11" : "vulkan";
        drivers->setCurrentIndex(drivers->findData(manual));
        custom->click();
        const QString effective = VideoDrivers::attempts(manual, true).first();
        QVERIFY(note->text().contains(VideoDrivers::label(effective)));
        QVERIFY(note->text().contains("120 FPS"));
        dialog.setActiveVideo(effective, 180);
        QVERIFY(note->text().contains("180 FPS"));
        QVERIFY(QMetaObject::invokeMethod(&dialog, "onSaveClicked"));
        QCOMPARE(dialog.resultSettings().videoDriver, manual);
        QVERIFY(dialog.resultSettings().save(dir.path()));
        QCOMPARE(AppSettings::load(dir.path()).videoDriver, manual);
    }
};

QTEST_MAIN(TestVideoDrivers)
#include "test_video_drivers.moc"
