#include "config/AppPaths.hpp"
#include "config/AppSettings.hpp"
#include "i18n/JsonTranslator.hpp"
#include "retroarch/ConfigBuilder.hpp"
#include "retroarch/LogParser.hpp"
#include "retroarch/RetroAchievementsAuth.hpp"
#include "retroarch/RetroAchievementsClient.hpp"
#include "retroarch/UdpCommandClient.hpp"
#include "ui/SettingsDialog.hpp"

#include <QCheckBox>
#include <QPushButton>
#include <QSlider>
#include <QStackedWidget>
#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QRadioButton>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QUdpSocket>
#include <QtTest/QtTest>

using namespace rgba;

class TestConfigAndLogs final : public QObject {
    Q_OBJECT

private slots:
    void testAudioPreferencesAndPreview() {
        AppSettings initial;
        initial.gameVolume = 37;
        initial.showFpsCounter = false;
        SettingsDialog dialog(initial);
        auto* pages = dialog.findChild<QStackedWidget*>();
        QVERIFY(pages);
        auto* av = pages->widget(SettingsDialog::TabAudioVideo);
        auto* ra = pages->widget(SettingsDialog::TabRetroAchievements);
        auto* volume = av->findChild<QSlider*>("gameVolume");
        auto* fps = av->findChild<QCheckBox*>("showFpsCounter");
        auto* mute = av->findChild<QCheckBox*>("muteOnStart");
        auto* sound = ra->findChild<QCheckBox*>("achievementSound");
        auto* preview = ra->findChild<QPushButton*>("testUnlockSound");
        QVERIFY(volume && fps && mute && sound && preview);
        QCOMPARE(volume->minimum(), 0);
        QCOMPARE(volume->maximum(), 100);
        QCOMPARE(volume->value(), 37);
        QVERIFY(!sound->isChecked() && !fps->isChecked());
        QSignalSpy requests(&dialog, &SettingsDialog::testUnlockSoundRequested);
        preview->click();
        QCOMPARE(requests.count(), 1);
        QVERIFY(!sound->isChecked());
        sound->click();
        fps->click();
        volume->setValue(0);
        QVERIFY(QMetaObject::invokeMethod(&dialog, "onSaveClicked"));
        QCOMPARE(dialog.result(), int(QDialog::Accepted));
        const auto saved = dialog.resultSettings();
        QCOMPARE(saved.gameVolume, 0);
        QVERIFY(saved.achievementSound && saved.showFpsCounter && !saved.muteAudioOnStart);
    }

    void testBundledAchievementSound() {
        QFile sound(QStringLiteral(":/sounds/achievement.wav"));
        QVERIFY(sound.open(QIODevice::ReadOnly));
        QCOMPARE(sound.read(4), QByteArray("RIFF"));
        QVERIFY(sound.seek(8));
        QCOMPARE(sound.read(4), QByteArray("WAVE"));
        QVERIFY(sound.size() > 44);
    }

    void testLegacySaveLocations_data() {
        QTest::addColumn<bool>("isolated");
        QTest::addColumn<bool>("custom");
        QTest::newRow("custom") << false << true;
        QTest::newRow("isolated-with-custom") << true << true;
        QTest::newRow("automatic") << false << false;
        QTest::newRow("isolated") << true << false;
    }

    void testLegacySaveLocations() {
        QFETCH(bool, isolated);
        QFETCH(bool, custom);
        QTemporaryDir profile;
        QVERIFY(profile.isValid());
        const QString previous = custom ? profile.filePath("Meus saves [GBA]") : AppPaths::legacyDefaultSavesDir();
        const QString expected = isolated ? profile.filePath("retroarch/poc_saves") : previous;
        QJsonObject paths{{"useIsolatedPocSaves", isolated}, {"autoBackupSaves", false}};
        if (custom) {
            paths.insert("savesDir", previous);
        }
        QFile settings(profile.filePath("settings.json"));
        QVERIFY(settings.open(QIODevice::WriteOnly));
        settings.write(QJsonDocument(QJsonObject{{"version", 1}, {"localPaths", paths}}).toJson());
        settings.close();

        const auto migrated = AppSettings::load(profile.path());
        QCOMPARE(migrated.effectiveSavesDir(), expected);
        QCOMPARE(migrated.savesDir, previous);
        QCOMPARE(migrated.useInternalSaves, isolated || previous == AppPaths::internalSavesDir());
        QVERIFY(!migrated.autoBackupSaves);
        QVERIFY(migrated.save(profile.path()));
        QVERIFY(settings.open(QIODevice::ReadOnly));
        const auto saved = QJsonDocument::fromJson(settings.readAll()).object();
        QCOMPARE(saved.value("version").toInt(), 2);
        QVERIFY(!saved.value("localPaths").toObject().contains("useIsolatedPocSaves"));
        settings.close();
        auto reloaded = AppSettings::load(profile.path());
        QCOMPARE(reloaded.effectiveSavesDir(), expected);
        reloaded.useInternalSaves = false;
        QCOMPARE(reloaded.effectiveSavesDir(), previous);
    }

    void testSaveDirectoryControls() {
        QTemporaryDir profile;
        QVERIFY(profile.isValid());
        const auto initial = AppSettings::load(profile.path());
        QVERIFY(initial.useInternalSaves);
        QCOMPARE(initial.effectiveSavesDir(), AppPaths::internalSavesDir());

        SettingsDialog dialog(initial, SettingsDialog::TabPathsAndBios);
        auto* internal = dialog.findChild<QRadioButton*>("internalSaves");
        auto* custom = dialog.findChild<QRadioButton*>("customSaves");
        auto* edit = dialog.findChild<QLineEdit*>("savesDirectory");
        auto* browse = dialog.findChild<QPushButton*>("browseSaves");
        QVERIFY(internal && custom && edit && browse);
        QVERIFY(internal->isChecked());
        QVERIFY(!edit->isEnabled() && !browse->isEnabled());
        QCOMPARE(edit->text(), initial.effectiveSavesDir());
        custom->click();
        QVERIFY(edit->isEnabled() && browse->isEnabled());
        edit->clear();
        QVERIFY(QMetaObject::invokeMethod(&dialog, "onSaveClicked"));
        QVERIFY(dialog.result() != QDialog::Accepted);
        const QString chosen = profile.filePath("Saves GBA");
        edit->setText(chosen);
        internal->click();
        QCOMPARE(edit->text(), initial.effectiveSavesDir());
        QVERIFY(QMetaObject::invokeMethod(&dialog, "onSaveClicked"));
        QCOMPARE(dialog.result(), int(QDialog::Accepted));
        QVERIFY(dialog.resultSettings().save(profile.path()));

        SettingsDialog reopened(AppSettings::load(profile.path()), SettingsDialog::TabPathsAndBios);
        reopened.findChild<QRadioButton*>("customSaves")->click();
        QCOMPARE(reopened.findChild<QLineEdit*>("savesDirectory")->text(), chosen);
        QVERIFY(QMetaObject::invokeMethod(&reopened, "onSaveClicked"));
        QCOMPARE(reopened.resultSettings().effectiveSavesDir(), chosen);
        QVERIFY(reopened.resultSettings().save(profile.path()));
        QCOMPARE(AppSettings::load(profile.path()).effectiveSavesDir(), chosen);
    }

    void testConfigBuilderWithAccentsSpacesAndBrackets() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        const QString specialDir = QDir(tempDir.path()).filePath(QStringLiteral("Jogos [GBA] Ação"));
        QVERIFY(QDir().mkpath(specialDir));

        RetroArchSessionConfig cfg;
        cfg.retroArchBinary = QStringLiteral("/usr/bin/retroarch");
        cfg.corePath = QStringLiteral("/usr/lib64/libretro/mgba_libretro.so");
        cfg.romPath = QDir(specialDir).filePath(QStringLiteral("Pokémon FireRed (USA) [Rev 1].gba"));
        cfg.sessionDir = QDir(specialDir).filePath(QStringLiteral("sessao isolada"));
        cfg.savesDir = QDir(specialDir).filePath(QStringLiteral("Saves"));
        cfg.videoDriver = QStringLiteral("glcore");
        cfg.udpPort = 56123;
        cfg.muteAudio = true;
        cfg.cheevosUsername = QStringLiteral("jogador_teste");
        cfg.cheevosToken = QStringLiteral("tok_12345");

        QString configFilePath;
        QString errorReason;
        QVERIFY2(ConfigBuilder::writeSessionConfigFile(cfg, &configFilePath, &errorReason),
                 qPrintable(errorReason));
        QVERIFY(QFile::exists(configFilePath));

        QFile f(configFilePath);
        QVERIFY(f.open(QIODevice::ReadOnly | QIODevice::Text));
        const QString content = QString::fromUtf8(f.readAll());

        QVERIFY(content.contains(QStringLiteral("desktop_menu_enable = \"false\"")));
        QVERIFY(content.contains(QStringLiteral("network_cmd_enable = \"true\"")));
        QVERIFY(content.contains(QStringLiteral("network_cmd_port = \"56123\"")));
        QVERIFY(content.contains(QStringLiteral("cheevos_enable = \"true\"")));
        QVERIFY(content.contains(QStringLiteral("cheevos_hardcore_mode_enable = \"true\"")));
        QVERIFY(content.contains(QStringLiteral("cheevos_username = \"jogador_teste\"")));
        QVERIFY(content.contains(QStringLiteral("cheevos_token = \"tok_12345\"")));
        QVERIFY(content.contains(QStringLiteral("cheevos_password = \"\"")));
        QVERIFY(content.contains(QStringLiteral("rewind_enable = \"false\"")));
        QVERIFY(content.contains(QStringLiteral("audio_mute_enable = \"true\"")));
        QVERIFY(content.contains(QStringLiteral("vrr_runloop_enable = \"true\"")));
        QVERIFY(content.contains(QStringLiteral("auto_overrides_enable = \"false\"")));
        QVERIFY(content.contains(QStringLiteral("config_save_on_exit = \"false\"")));
        QVERIFY(content.contains(QStringLiteral("input_toggle_fullscreen = \"nul\"")));
        QVERIFY(content.contains(QStringLiteral("input_player1_select = \"backspace\"")));

        const QStringList args = ConfigBuilder::buildLaunchArguments(cfg, configFilePath);
        QVERIFY(args.contains(QStringLiteral("--verbose")));
        QVERIFY(args.contains(configFilePath));
        QVERIFY(args.contains(cfg.romPath));
    }

    void testLogParserCheevosStatesAndSanitization() {
        LogParser parser;

        auto res1 = parser.feedLine(QStringLiteral("[INFO] [RCHEEVOS]: Logging in user..."));
        QCOMPARE(res1.cheevosState, CheevosState::Pending);

        auto res2 = parser.feedLine(
            QStringLiteral("[INFO] [RCHEEVOS] Identified game: 668 \"Pokémon Emerald Version\" (605b89b67018abcea91e693a4dd25be3)"));
        QCOMPARE(res2.detectedGameId, 668);
        QCOMPARE(res2.detectedGameTitle, QStringLiteral("Pokémon Emerald Version"));
        QCOMPARE(res2.detectedRomHash, QStringLiteral("605b89b67018abcea91e693a4dd25be3"));

        auto res3 = parser.feedLine(QStringLiteral("[INFO] [RCHEEVOS] Game 668 loaded, hardcore enabled"));
        QVERIFY(res3.cheevosStateChanged);
        QCOMPARE(res3.cheevosState, CheevosState::HardcoreConfirmed);

        auto res4 = parser.feedLine(QStringLiteral("[INFO] [RCHEEVOS] Você desbloqueou 126 de 197 conquistas"));
        QCOMPARE(res4.achievementSummary, QStringLiteral("126/197 achievements"));

        auto res5 = parser.feedLine(QStringLiteral("[INFO] [RCHEEVOS] Awarding achievement 77123"));
        QCOMPARE(res5.unlockedAchievementId, 77123);

        // Must not false-positive on "hardcore not active"
        LogParser parser2;
        auto neg = parser2.feedLine(QStringLiteral("[INFO] [RCHEEVOS]: Load started, hardcore not active"));
        QCOMPARE(neg.cheevosState, CheevosState::NonHardcore);

        const QString sanitized = LogParser::sanitizeLine(
            QStringLiteral("cheevos_token = \"super_secret_123\" https://example/api?t=xyz987&u=player"));
        QVERIFY(!sanitized.contains(QStringLiteral("super_secret_123")));
        QVERIFY(!sanitized.contains(QStringLiteral("xyz987")));
        QVERIFY(sanitized.contains(QStringLiteral("[REDACTED]")));
    }

    void testRetroAchievementsLoginParsing() {
        const auto ok = RetroAchievementsAuth::parseLoginResponse(
            R"({"Success":true,"User":"Maycon","Token":"abc123tok","Score":4250,"SoftcoreScore":100})");
        QVERIFY(ok.success);
        QCOMPARE(ok.user, QStringLiteral("Maycon"));
        QCOMPARE(ok.token, QStringLiteral("abc123tok"));
        QCOMPARE(ok.hardcoreScore, 4250);

        const auto bad = RetroAchievementsAuth::parseLoginResponse(
            R"({"Success":false,"Error":"Invalid User/Password combination."})");
        QVERIFY(!bad.success);
        QVERIFY(bad.errorMessage.contains(QStringLiteral("Invalid")));

        const auto invalidJson = RetroAchievementsAuth::parseLoginResponse("not-json");
        QVERIFY(!invalidJson.success);
    }

    void testLogoutAfterMigration() {
#ifndef Q_OS_LINUX
        QSKIP("Linux only");
#else
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto original = qgetenv("XDG_CONFIG_HOME");
        const auto restore = qScopeGuard([original] {
            if (original.isNull()) qunsetenv("XDG_CONFIG_HOME");
            else qputenv("XDG_CONFIG_HOME", original);
        });
        qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
        const QDir base(AppPaths::appConfigDir());
        QVERIFY(base.absolutePath().startsWith(dir.path() + "/"));
        AppSettings legacy;
        legacy.cheevosUsername = "test";
        legacy.cheevosToken = "fake-token";
        QVERIFY(legacy.save(base.filePath("rGBA")));
        auto migrated = AppSettings::load();
        QVERIFY(migrated.hasCheevosCredentials());
        QVERIFY(base.mkpath("retroarch"));
        QFile oldSession(base.filePath("retroarch/session_retroarch.cfg"));
        QVERIFY(oldSession.open(QIODevice::WriteOnly));
        oldSession.write("cheevos_token = fake-token");
        oldSession.close();
        migrated.cheevosUsername.clear();
        migrated.cheevosToken.clear();
        QVERIFY(migrated.save());
        QVERIFY(!oldSession.exists());
        QVERIFY(!base.exists("rGBA/credentials.json"));
        QVERIFY(!AppSettings::load().hasCheevosCredentials());
        // Simulate a stale source left behind by an older installation.
        QVERIFY(legacy.save(base.filePath("rGBA")));
        QVERIFY(!AppSettings::load().hasCheevosCredentials());
#endif
    }

    void testLogoutReportsRemovalFailure() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QVERIFY(QDir(dir.path()).mkdir("credentials.json"));
        QString error;
        QVERIFY(!AppSettings{}.save(dir.path(), &error));
        QVERIFY(!error.isEmpty());
    }

    void testAppSettingsPersistenceAndCredentialSeparation() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        AppSettings s;
        s.videoDriver = QStringLiteral("vulkan");
        s.defaultScale = 8;
        s.muteAudioOnStart = true;
        s.cheevosUsername = QStringLiteral("PlayerOne");
        s.cheevosToken = QStringLiteral("secret_session_token");

        QString err;
        QVERIFY2(s.save(tempDir.path(), &err), qPrintable(err));

        // settings.json must never contain the secret token
        QFile settingsFile(QDir(tempDir.path()).filePath(QStringLiteral("settings.json")));
        QVERIFY(settingsFile.open(QIODevice::ReadOnly));
        const QString settingsText = QString::fromUtf8(settingsFile.readAll());
        settingsFile.close();
        QVERIFY(!settingsText.contains(QStringLiteral("secret_session_token")));

        const AppSettings loaded = AppSettings::load(tempDir.path());
        QCOMPARE(loaded.videoDriver, QStringLiteral("vulkan"));
        QCOMPARE(loaded.defaultScale, 8);
        QCOMPARE(loaded.muteAudioOnStart, true);
        QCOMPARE(loaded.cheevosUsername, QStringLiteral("PlayerOne"));
        QCOMPARE(loaded.cheevosToken, QStringLiteral("secret_session_token"));

        AppSettings cleared = loaded;
        QVERIFY2(cleared.clearCredentials(tempDir.path(), &err), qPrintable(err));
        const AppSettings afterClear = AppSettings::load(tempDir.path());
        QVERIFY(!afterClear.hasCheevosCredentials());
    }

    void testInputConfigConflictsAndCustomSpeedConfig() {
        InputConfig input = InputConfig::defaults();
        QVERIFY(input.findConflicts().isEmpty());
        QCOMPARE(InputConfig::qtKeyToRetroArchName(Qt::Key_Tab), QStringLiteral("tab"));
        QCOMPARE(InputConfig::qtKeyToRetroArchName(Qt::Key_Space), QStringLiteral("space"));
        QCOMPARE(InputConfig::qtKeyToRetroArchName(Qt::Key_Backspace), QStringLiteral("backspace"));
        QVERIFY(InputConfig::isReservedHostKey(QStringLiteral("f11")));

        // Create an intentional conflict between Button A and Button B
        input.setKey(InputAction::ButtonB, QStringLiteral("z"));
        const auto conflicts = input.findConflicts();
        QCOMPARE(conflicts.size(), 1);
        QVERIFY(conflicts.contains(QStringLiteral("z")));

        // Resolve conflict and test JSON round-trip
        input.setKey(InputAction::ButtonB, QStringLiteral("k"));
        input.gamepadIndex = 2;
        const InputConfig restored = InputConfig::fromJson(input.toJson());
        QCOMPARE(restored.keyFor(InputAction::ButtonB), QStringLiteral("k"));
        QCOMPARE(restored.gamepadIndex, 2);

        // Test ConfigBuilder with custom target FPS (152 FPS) + unlimited fast-forward
        RetroArchSessionConfig cfg;
        cfg.videoDriver = QStringLiteral("vulkan");
        cfg.useCustomBaseFps = true;
        cfg.targetBaseFps = 152;
        cfg.fastForwardLimitFps = 0;
        cfg.showFpsCounter = true;
        cfg.input = restored;

        const QString rendered = ConfigBuilder::renderSessionConfig(cfg);
#if defined(Q_OS_LINUX) || defined(Q_OS_WIN)
        QVERIFY(rendered.contains(QStringLiteral("video_vsync = \"false\"")));
        QVERIFY(rendered.contains(QStringLiteral("vrr_runloop_enable = \"false\"")));
        QVERIFY(rendered.contains(QStringLiteral("audio_sync = \"false\"")));
#endif
#if defined(Q_OS_LINUX)
        QVERIFY(rendered.contains(QStringLiteral("video_driver = \"glcore\"")));
#elif defined(Q_OS_WIN)
        QVERIFY(rendered.contains(QStringLiteral("video_driver = \"vulkan\"")));
#endif
        QVERIFY(rendered.contains(QStringLiteral("fastforward_ratio = \"0.000000\"")));
        QVERIFY(rendered.contains(QStringLiteral("fastforward_frameskip = \"true\"")));
        QVERIFY(rendered.contains(QStringLiteral("fps_show = \"true\"")));
        QVERIFY(rendered.contains(QStringLiteral("input_player1_b = \"k\"")));
        QVERIFY(rendered.contains(QStringLiteral("input_player1_joypad_index = \"2\"")));
    }

    void testBiosExceptionRecentRomsAndCoreOptions() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        AppSettings s;
        s.useBios = true;
        s.skipBiosIntro = false;
        s.skipBiosRomPatterns = {QStringLiteral("Professor Oak")};

        bool matched = false;
        QVERIFY(!s.shouldSkipBiosForRom(QStringLiteral("/roms/Pokémon FireRed (USA).gba"), &matched));
        QVERIFY(!matched);

        QVERIFY(s.shouldSkipBiosForRom(
            QStringLiteral("/roms/Pokémon FireRed - Professor Oak Challenge.gba"), &matched));
        QVERIFY(matched);

        // Recent ROMs: deduplicate and move latest to top
        s.addRecentRom(QStringLiteral("/roms/A.gba"), 3);
        s.addRecentRom(QStringLiteral("/roms/B.gba"), 3);
        s.addRecentRom(QStringLiteral("/roms/A.gba"), 3);
        QCOMPARE(s.recentRoms.size(), 2);
        QVERIFY(s.recentRoms.first().endsWith(QStringLiteral("A.gba")));

        QString err;
        QVERIFY2(s.save(tempDir.path(), &err), qPrintable(err));
        const AppSettings reloaded = AppSettings::load(tempDir.path());
        QCOMPARE(reloaded.recentRoms.size(), 2);
        QCOMPARE(reloaded.skipBiosRomPatterns, QStringList{QStringLiteral("Professor Oak")});

        // Verify isolated retroarch-core-options.cfg and custom BIOS file staging
        const QString altBiosPath = QDir(tempDir.path()).filePath(QStringLiteral("open_gba_bios.bin"));
        {
            QFile altBios(altBiosPath);
            QVERIFY(altBios.open(QIODevice::WriteOnly));
            altBios.write(QByteArray(16384, 'B'));
            altBios.close();
        }
        QString biosMsg;
        QCOMPARE(AppSettings::inspectGbaBiosFile(QString(), &biosMsg),
                 AppSettings::BiosStatus::NotConfigured);
        QCOMPARE(AppSettings::inspectGbaBiosFile(QDir(tempDir.path()).filePath(QStringLiteral("missing.bin")), &biosMsg),
                 AppSettings::BiosStatus::Invalid);
        QCOMPARE(AppSettings::inspectGbaBiosFile(altBiosPath, &biosMsg),
                 AppSettings::BiosStatus::AlternativeValid);

        RetroArchSessionConfig cfg;
        cfg.sessionDir = QDir(tempDir.path()).filePath(QStringLiteral("session"));
        cfg.savesDir = QDir(tempDir.path()).filePath(QStringLiteral("saves"));
        cfg.biosFile = altBiosPath;
        cfg.mgbaUseBios = true;
        cfg.mgbaSkipBios = true;

        QString cfgPath;
        QVERIFY2(ConfigBuilder::writeSessionConfigFile(cfg, &cfgPath, &err), qPrintable(err));
        const QString coreOptsPath = QDir(cfg.sessionDir).filePath(QStringLiteral("retroarch-core-options.cfg"));
        const QString mgbaOptPath = QDir(cfg.sessionDir).filePath(QStringLiteral("config/mGBA/mGBA.opt"));
        const QString stagedBiosPath = QDir(cfg.sessionDir).filePath(QStringLiteral("system/gba_bios.bin"));
        QVERIFY(QFile::exists(coreOptsPath));
        QVERIFY(QFile::exists(mgbaOptPath));
        QVERIFY(QFile::exists(stagedBiosPath));
        QCOMPARE(QFileInfo(stagedBiosPath).size(), 16384);
        QVERIFY(QDir(QDir(cfg.sessionDir).filePath(QStringLiteral("states"))).exists());

        QFile cfgFile(cfgPath);
        QVERIFY(cfgFile.open(QIODevice::ReadOnly | QIODevice::Text));
        QVERIFY(QString::fromUtf8(cfgFile.readAll()).contains(QStringLiteral("system_directory = \"")));
        cfgFile.close();

        QFile coreOpts(coreOptsPath);
        QVERIFY(coreOpts.open(QIODevice::ReadOnly | QIODevice::Text));
        const QString coreOptsText = QString::fromUtf8(coreOpts.readAll());
        coreOpts.close();
        QVERIFY(coreOptsText.contains(QStringLiteral("mgba_use_bios = \"ON\"")));
        QVERIFY(coreOptsText.contains(QStringLiteral("mgba_skip_bios = \"ON\"")));

        // Disabling BIOS must remove any previously staged gba_bios.bin
        cfg.mgbaUseBios = false;
        QVERIFY2(ConfigBuilder::writeSessionConfigFile(cfg, &cfgPath, &err), qPrintable(err));
        QVERIFY(!QFile::exists(stagedBiosPath));
    }

    void testMultisetAndLegacyAchievementsParsing() {
        const QByteArray multisetJson = R"({
            "Success": true,
            "GameId": 515,
            "Title": "Pokémon FireRed Version",
            "ImageIconUrl": "/Images/066123.png",
            "Sets": [
                {
                    "GameId": 515,
                    "AchievementSetId": 100,
                    "Title": "Base Set",
                    "Type": "core",
                    "Achievements": [
                        {
                            "ID": 1001,
                            "Title": "Boulder Badge",
                            "Description": "Defeat Brock",
                            "Points": 5,
                            "BadgeName": "11111",
                            "Type": "progression",
                            "Flags": 3
                        },
                        {
                            "ID": 1002,
                            "Title": "Unofficial Test",
                            "Description": "Ignored",
                            "Points": 1,
                            "Flags": 5
                        }
                    ]
                },
                {
                    "GameId": 28505,
                    "AchievementSetId": 200,
                    "Title": "Professor Oak Challenge",
                    "Type": "specialty",
                    "Achievements": [
                        {
                            "ID": 2001,
                            "Title": "Pre-Brock Dex",
                            "Description": "Catch all available Pokemon before Brock",
                            "Points": 25,
                            "BadgeName": "22222",
                            "Type": "missable",
                            "Flags": 3
                        }
                    ]
                }
            ]
        })";

        const auto parsed = RetroAchievementsClient::parseAchievementSetsResponse(multisetJson);
        QVERIFY(parsed.success);
        QCOMPARE(parsed.gameId, 515);
        QCOMPARE(parsed.sets.size(), 2);
        QCOMPARE(parsed.sets[0].title, QStringLiteral("Base Set"));
        QCOMPARE(parsed.sets[0].achievements.size(), 1); // Flags==5 ignored
        QCOMPARE(parsed.sets[1].title, QStringLiteral("Professor Oak Challenge"));
        QCOMPARE(parsed.sets[1].type, QStringLiteral("specialty"));
        QCOMPARE(parsed.totalAchievements(), 2);
        QCOMPARE(parsed.totalPoints(), 30);

        bool unlocksOk = false;
        const QSet<int> unlocks = RetroAchievementsClient::parseUnlocksResponse(
            R"({"Success":true,"UserUnlocks":[1001,2001]})", &unlocksOk);
        QVERIFY(unlocksOk);
        QVERIFY(unlocks.contains(1001));
        QVERIFY(unlocks.contains(2001));
    }

    void testLocalizationAndTranslatorCatalog() {
        QCOMPARE(JsonTranslator::resolveEffectiveLanguage(QStringLiteral("auto"), QStringLiteral("pt_BR")),
                 QStringLiteral("pt_BR"));
        QCOMPARE(JsonTranslator::resolveEffectiveLanguage(QStringLiteral("auto"), QStringLiteral("en_US")),
                 QStringLiteral("en"));
        QCOMPARE(JsonTranslator::resolveEffectiveLanguage(QStringLiteral("en"), QStringLiteral("pt_BR")),
                 QStringLiteral("en"));
        QCOMPARE(JsonTranslator::resolveEffectiveLanguage(QStringLiteral("pt_BR"), QStringLiteral("en_US")),
                 QStringLiteral("pt_BR"));

        QCOMPARE(JsonTranslator::retroArchLanguageCode(QStringLiteral("en")), 0);
        QCOMPARE(JsonTranslator::retroArchLanguageCode(QStringLiteral("pt_BR")), 7);

        JsonTranslator trPt;
        QVERIFY(trPt.loadFromResource(QStringLiteral(":/translations/pt_BR.json")));
        QVERIFY(!trPt.isEmpty());
        QCOMPARE(trPt.translate("rGBA", "Open ROM..."), QStringLiteral("Abrir ROM..."));
        QCOMPARE(trPt.translate("rGBA", "Hardcore confirmed"), QStringLiteral("Hardcore confirmado"));
        QCOMPARE(trPt.translate("rGBA", "! Missable Only (%1)"), QStringLiteral("! Somente perdíveis (%1)"));

        RetroArchSessionConfig cfg;
        cfg.retroArchLanguage = 7;
        QVERIFY(ConfigBuilder::renderSessionConfig(cfg).contains(QStringLiteral("user_language = \"7\"")));
    }

    void testUdpLoopbackCommandDelivery() {
        QUdpSocket server;
        QVERIFY(server.bind(QHostAddress::LocalHost, 0));
        const quint16 port = server.localPort();
        QVERIFY(port != 0);

        UdpCommandClient client;
        client.setPort(port);

        QString err;
        QVERIFY2(client.pauseToggle(&err), qPrintable(err));
        QVERIFY(server.waitForReadyRead(1000));

        QByteArray datagram;
        datagram.resize(static_cast<qsizetype>(server.pendingDatagramSize()));
        server.readDatagram(datagram.data(), datagram.size());
        QCOMPARE(datagram, QByteArrayLiteral("PAUSE_TOGGLE"));
    }

    void testIndependentAudioSettings() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        auto settings = AppSettings::load(dir.path());
        QCOMPARE(settings.gameVolume, 100);
        QVERIFY(!settings.achievementSound);
        settings.muteAudioOnStart = true;
        settings.gameVolume = 50;
        settings.achievementSound = true;
        QVERIFY(settings.save(dir.path()));
        auto saved = AppSettings::load(dir.path());
        QCOMPARE(saved.gameVolume, 50);
        QVERIFY(saved.muteAudioOnStart && saved.achievementSound);
        RetroArchSessionConfig cfg;
        cfg.gameVolume = saved.gameVolume;
        QCOMPARE(cfg.volumeHalfDb(), -12);
        cfg.muteAudio = true;
        const auto text = ConfigBuilder::renderSessionConfig(cfg);
        QVERIFY(text.contains(R"(audio_volume = "-6.0")"));
        QVERIFY(text.contains(R"(audio_mute_enable = "true")"));
        QVERIFY(text.contains(R"(cheevos_unlock_sound_enable = "false")"));
        cfg.muteAudio = false;
        cfg.gameVolume = 0;
        QVERIFY(cfg.gameMuted());
        cfg.gameVolume = 100;
        QVERIFY(!cfg.gameMuted());
        QCOMPARE(cfg.volumeHalfDb(), 0);
    }

    void testSingleNotificationForEachUnlock() {
        LogParser parser;
        QCOMPARE(parser.feedLine("[RCHEEVOS] Error awarding achievement 70: retrying").unlockedAchievementId, 0);
        QCOMPARE(parser.feedLine("[RCHEEVOS] Awarding achievement 70: Win").unlockedAchievementId, 70);
        QCOMPARE(parser.feedLine("[RCHEEVOS] Achievement 70 awarded, new score: 120").unlockedAchievementId, 0);
        QCOMPARE(parser.feedLine("[RCHEEVOS]: Achievement 71 unlocked").unlockedAchievementId, 71);
        QCOMPARE(parser.feedLine("[RCHEEVOS] You have 12 of 60 achievements unlocked").unlockedAchievementId, 0);
        parser.reset();
        QCOMPARE(parser.feedLine("[RCHEEVOS] Achievement 70 awarded after 2 attempts").unlockedAchievementId, 70);
    }

    void testRomValidation() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        QString err;
        QVERIFY(!AppPaths::isValidRomFile(QStringLiteral("/caminho/inexistente/jogo.gba"), &err));
        QVERIFY(!err.isEmpty());

        const QString badFile = QDir(tempDir.path()).filePath(QStringLiteral("notas.txt"));
        QFile f1(badFile);
        QVERIFY(f1.open(QIODevice::WriteOnly));
        f1.write("texto");
        f1.close();
        QVERIFY(!AppPaths::isValidRomFile(badFile, &err));

        const QString goodRom = QDir(tempDir.path()).filePath(QStringLiteral("Pokémon [Teste].gba"));
        QFile f2(goodRom);
        QVERIFY(f2.open(QIODevice::WriteOnly));
        f2.write("GBA");
        f2.close();
        QVERIFY(AppPaths::isValidRomFile(goodRom, &err));
    }
};

QTEST_MAIN(TestConfigAndLogs)
#include "test_config_and_logs.moc"
