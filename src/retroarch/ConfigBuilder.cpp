#include "retroarch/ConfigBuilder.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QTextStream>
#include <cmath>

namespace rgba {

namespace {

QString trCfg(const char* text) {
    return QCoreApplication::translate("rGBA", text);
}

QString escapeCfgValue(const QString& value) {
    QString escaped = value;
    escaped.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    escaped.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    return escaped;
}

QString cfgLine(const QString& key, const QString& value) {
    return QStringLiteral("%1 = \"%2\"\n").arg(key, escapeCfgValue(value));
}

QString cfgBool(const QString& key, bool value) {
    return cfgLine(key, value ? QStringLiteral("true") : QStringLiteral("false"));
}

} // namespace

int RetroArchSessionConfig::volumeHalfDb() const {
    // RetroArch 1.22 changes the gain in 0.5 dB steps. Zero uses the mute switch.
    return qRound(40.0 * std::log10(qBound(1, gameVolume, 100) / 100.0));
}

QString RetroArchSessionConfig::effectiveStatesDir() const {
    return statesDir.isEmpty() ? QDir(sessionDir).filePath(QStringLiteral("states")) : statesDir;
}

QString ConfigBuilder::renderSessionConfig(const RetroArchSessionConfig& cfg) {
    QString out;
    out.reserve(2048);

    // Interface isolated for single-window embedding
    out += cfgBool(QStringLiteral("desktop_menu_enable"), false);
    out += cfgBool(QStringLiteral("menu_show_load_content_animation"), false);
    out += cfgBool(QStringLiteral("video_fullscreen"), false);
    out += cfgBool(QStringLiteral("video_windowed_fullscreen"), false);
    out += cfgBool(QStringLiteral("video_window_show_decorations"), false);
    out += cfgBool(QStringLiteral("video_window_save_positions"), false);
    out += cfgBool(QStringLiteral("video_scale_integer"), false);
    out += cfgBool(QStringLiteral("fps_show"), cfg.showFpsCounter);
    out += cfgLine(QStringLiteral("fps_update_interval"), QStringLiteral("15"));
    out += cfgLine(QStringLiteral("user_language"), QString::number(cfg.retroArchLanguage));
    out += cfgLine(QStringLiteral("aspect_ratio_index"), QStringLiteral("22")); // Core provided (3:2 GBA)
    out += cfgLine(QStringLiteral("video_driver"), cfg.effectiveVideoDriver());

    // Full isolation: never load personal overrides/remaps/playlists or overwrite user's retroarch.cfg
    out += cfgBool(QStringLiteral("config_save_on_exit"), false);
    out += cfgBool(QStringLiteral("auto_overrides_enable"), false);
    out += cfgBool(QStringLiteral("auto_remaps_enable"), false);
    out += cfgBool(QStringLiteral("global_core_options"), true);
    out += cfgBool(QStringLiteral("history_list_enable"), false);
    out += cfgBool(QStringLiteral("sort_savefiles_enable"), false);
    out += cfgBool(QStringLiteral("sort_savefiles_by_content_enable"), false);
    out += cfgBool(QStringLiteral("sort_savestates_enable"), false);
    if (!cfg.sessionDir.isEmpty()) {
        const QDir sDir(cfg.sessionDir);
        out += cfgLine(QStringLiteral("rgui_config_directory"),
                       QDir::toNativeSeparators(sDir.filePath(QStringLiteral("config"))));
        out += cfgLine(QStringLiteral("core_options_path"),
                       QDir::toNativeSeparators(sDir.filePath(QStringLiteral("retroarch-core-options.cfg"))));
        out += cfgLine(QStringLiteral("savestate_directory"),
                       QDir::toNativeSeparators(cfg.effectiveStatesDir()));
        out += cfgLine(QStringLiteral("playlist_directory"),
                       QDir::toNativeSeparators(sDir.filePath(QStringLiteral("playlists"))));
        out += cfgLine(QStringLiteral("system_directory"),
                       QDir::toNativeSeparators(sDir.filePath(QStringLiteral("system"))));
    }

    // Frame pacing and base emulation speed
    const bool useCustomPacer = cfg.shouldUseExternalFpsLimiter();
    if (useCustomPacer) {
        // When custom target FPS (>60) is active, disable 60 Hz locks so the frame limiter paces base speed
        // while Space/Tab trigger unlimited fast-forward via fastforward_frameskip
        out += cfgBool(QStringLiteral("video_vsync"), false);
        out += cfgBool(QStringLiteral("vrr_runloop_enable"), false);
        out += cfgBool(QStringLiteral("audio_sync"), false);
    } else {
        out += cfgBool(QStringLiteral("video_vsync"), true);
        out += cfgBool(QStringLiteral("vrr_runloop_enable"), true);
        out += cfgBool(QStringLiteral("audio_sync"), true);
    }

    out += cfgBool(QStringLiteral("audio_enable"), true);
#if defined(Q_OS_LINUX)
    out += cfgLine(QStringLiteral("audio_driver"), QStringLiteral("pipewire"));
#endif
    out += cfgBool(QStringLiteral("audio_mute_enable"), cfg.gameMuted());
    out += cfgLine(QStringLiteral("audio_volume"), QString::number(cfg.volumeHalfDb() / 2.0, 'f', 1));
    // rGBA plays this independently of game volume, even while muted.
    out += cfgBool(QStringLiteral("cheevos_unlock_sound_enable"), false);

    // Fast-forward ratio (0.0 = unlimited; >0 = target FPS cap / 59.7275)
    constexpr double kGbaNativeFps = 59.7275;
    const double ffRatio = (cfg.fastForwardLimitFps > 0)
                               ? (static_cast<double>(cfg.fastForwardLimitFps) / kGbaNativeFps)
                               : 0.0;
    out += cfgLine(QStringLiteral("fastforward_ratio"), QString::number(ffRatio, 'f', 6));
    out += cfgBool(QStringLiteral("fastforward_frameskip"), true);

    // Keep embedded window responsive when interacting with Qt menus and avoid unwanted hotkeys
    out += cfgBool(QStringLiteral("pause_nonactive"), false);
    out += cfgBool(QStringLiteral("quit_press_twice"), false);
    out += cfgBool(QStringLiteral("confirm_quit"), false);

    // Disable conflicting RetroArch built-in hotkeys (e.g. F for fullscreen, Esc to quit, save states)
    const QStringList disabledHotkeys = {
        QStringLiteral("input_exit_emulator"),
        QStringLiteral("input_toggle_fullscreen"),
        QStringLiteral("input_pause_toggle"),
        QStringLiteral("input_reset"),
        QStringLiteral("input_menu_toggle"),
        QStringLiteral("input_desktop_menu_toggle"),
        QStringLiteral("input_save_state"),
        QStringLiteral("input_load_state"),
        QStringLiteral("input_state_slot_increase"),
        QStringLiteral("input_state_slot_decrease"),
        QStringLiteral("input_rewind"),
        QStringLiteral("input_slowmotion"),
        QStringLiteral("input_slowmotion_hold"),
        QStringLiteral("input_frame_advance"),
        QStringLiteral("input_cheat_toggle"),
        QStringLiteral("input_cheat_index_plus"),
        QStringLiteral("input_cheat_index_minus"),
        QStringLiteral("input_screenshot"),
        QStringLiteral("input_movie_record_toggle"),
        QStringLiteral("input_grab_mouse_toggle"),
        QStringLiteral("input_volume_up"),
        QStringLiteral("input_volume_down"),
        QStringLiteral("input_audio_mute"),
        QStringLiteral("input_shader_next"),
        QStringLiteral("input_shader_prev"),
    };
    for (const QString& key : disabledHotkeys) {
        out += cfgLine(key, QStringLiteral("nul"));
    }

    // User-configured GBA keyboard and fast-forward bindings
    for (InputAction action : InputConfig::allActions()) {
        out += cfgLine(InputConfig::retroArchConfigKey(action), cfg.input.keyFor(action));
    }
    out += cfgLine(QStringLiteral("input_player1_x"), QStringLiteral("nul"));
    out += cfgLine(QStringLiteral("input_player1_y"), QStringLiteral("nul"));
    out += cfgLine(QStringLiteral("input_player1_l2"), QStringLiteral("nul"));
    out += cfgLine(QStringLiteral("input_player1_r2"), QStringLiteral("nul"));
    out += cfgLine(QStringLiteral("input_player1_l3"), QStringLiteral("nul"));
    out += cfgLine(QStringLiteral("input_player1_r3"), QStringLiteral("nul"));

    // Physical gamepad support (udev/xinput autoconfig)
    out += cfgBool(QStringLiteral("input_autodetect_enable"), cfg.input.gamepadEnabled);
    out += cfgLine(QStringLiteral("input_player1_joypad_index"),
                   QString::number(cfg.input.gamepadEnabled ? cfg.input.gamepadIndex : -1));
    if (!cfg.joypadAutoconfigDir.isEmpty()) {
        out += cfgLine(QStringLiteral("joypad_autoconfig_dir"),
                       QDir::toNativeSeparators(cfg.joypadAutoconfigDir));
    }

    // Local UDP loopback control interface (127.0.0.1)
    out += cfgBool(QStringLiteral("network_cmd_enable"), true);
    out += cfgLine(QStringLiteral("network_cmd_port"), QString::number(cfg.udpPort));

    // Hardcore compliance restrictions and RetroAchievements settings
    const bool hasCredentials = !cfg.cheevosUsername.trimmed().isEmpty()
                                && !cfg.cheevosToken.trimmed().isEmpty();
    out += cfgBool(QStringLiteral("cheevos_enable"), cfg.enableCheevos && hasCredentials);
    out += cfgBool(QStringLiteral("cheevos_hardcore_mode_enable"), cfg.hardcoreMode);
    out += cfgBool(QStringLiteral("cheevos_verbose_enable"), true);
    out += cfgBool(QStringLiteral("cheevos_richpresence_enable"), true);
    out += cfgBool(QStringLiteral("cheevos_leaderboards_enable"), true);
    out += cfgBool(QStringLiteral("cheevos_badges_enable"), true);
    out += cfgBool(QStringLiteral("cheevos_test_unofficial"), false);
    out += cfgBool(QStringLiteral("menu_enable_widgets"), true);
    out += cfgBool(QStringLiteral("video_font_enable"), true);
    out += cfgBool(QStringLiteral("rewind_enable"), false);
    out += cfgBool(QStringLiteral("savestate_auto_load"), false);

    if (hasCredentials) {
        out += cfgLine(QStringLiteral("cheevos_username"), cfg.cheevosUsername.trimmed());
        out += cfgLine(QStringLiteral("cheevos_token"), cfg.cheevosToken.trimmed());
        out += cfgLine(QStringLiteral("cheevos_password"), QString());
    }

    // Session directories
    if (!cfg.savesDir.isEmpty()) {
        out += cfgLine(QStringLiteral("savefile_directory"), QDir::toNativeSeparators(cfg.savesDir));
    }

    return out;
}

QString ConfigBuilder::renderMgbaCoreOptions(const RetroArchSessionConfig& cfg) {
    QString out;
    out += cfgLine(QStringLiteral("mgba_use_bios"),
                   cfg.mgbaUseBios ? QStringLiteral("ON") : QStringLiteral("OFF"));
    out += cfgLine(QStringLiteral("mgba_skip_bios"),
                   cfg.mgbaSkipBios ? QStringLiteral("ON") : QStringLiteral("OFF"));
    out += cfgLine(QStringLiteral("mgba_idle_optimization"), QStringLiteral("Remove Known"));
    return out;
}

bool ConfigBuilder::writeSessionConfigFile(const RetroArchSessionConfig& cfg,
                                           QString* outConfigPath,
                                           QString* errorReason) {
    if (cfg.sessionDir.isEmpty()) {
        if (errorReason) {
            *errorReason = trCfg("Isolated session directory was not specified.");
        }
        return false;
    }

    QDir dir(cfg.sessionDir);
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        if (errorReason) {
            *errorReason = trCfg("Could not create session directory: %1").arg(cfg.sessionDir);
        }
        return false;
    }

    // Ensure isolated subdirectories exist so RetroArch does not ignore them
    if (!dir.mkpath(QStringLiteral("config/mGBA")) || !dir.mkpath(QStringLiteral("playlists"))
        || !dir.mkpath(QStringLiteral("system")) || !QDir().mkpath(cfg.effectiveStatesDir())) {
        if (errorReason) {
            *errorReason = trCfg("Could not create session directory: %1").arg(cfg.sessionDir);
        }
        return false;
    }

    // Stage the selected GBA BIOS file as <sessionDir>/system/gba_bios.bin (mGBA's expected filename)
    const QString stagedBiosPath = dir.filePath(QStringLiteral("system/gba_bios.bin"));
    const QFileInfo source(cfg.biosFile.trimmed());
    const QFileInfo destination(stagedBiosPath);
    const bool sameFile = destination.exists() && source.exists() && source == destination;
    const bool useFile = cfg.mgbaUseBios && !cfg.biosFile.trimmed().isEmpty();
    if (!sameFile) {
        if ((useFile && !source.isFile())
            || (destination.exists() && !QFile::remove(stagedBiosPath))
            || (useFile && !QFile::copy(source.filePath(), stagedBiosPath))) {
            if (errorReason) {
                *errorReason = trCfg("Failed to stage GBA BIOS file: %1").arg(source.filePath());
            }
            return false;
        }
        if (useFile) {
            QFile::setPermissions(stagedBiosPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        }
    }

    if (!cfg.savesDir.isEmpty()) {
        QDir savesDir(cfg.savesDir);
        if (!savesDir.exists() && !savesDir.mkpath(QStringLiteral("."))) {
            if (errorReason) {
                *errorReason = trCfg("Could not create saves directory: %1").arg(cfg.savesDir);
            }
            return false;
        }
    }

    const QString filePath = dir.filePath(QStringLiteral("session_retroarch.cfg"));
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (errorReason) {
            *errorReason = trCfg("Failed to open session config file: %1").arg(file.errorString());
        }
        return false;
    }

    // Restrict access before committing the file containing the session token.
    if (!file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)) {
        if (errorReason) {
            *errorReason = trCfg("Failed to write session config file: %1").arg(file.errorString());
        }
        return false;
    }
    QTextStream stream(&file);
    stream << renderSessionConfig(cfg);
    stream.flush();

    if (!file.commit()) {
        if (errorReason) {
            *errorReason = trCfg("Failed to write session config file: %1").arg(file.errorString());
        }
        return false;
    }

    // Write isolated mGBA core options to both core_options_path and config/mGBA/mGBA.opt
    const QString coreOptsContent = renderMgbaCoreOptions(cfg);
    const QStringList coreOptsTargets = {
        dir.filePath(QStringLiteral("retroarch-core-options.cfg")),
        dir.filePath(QStringLiteral("config/mGBA/mGBA.opt")),
    };
    for (const QString& targetPath : coreOptsTargets) {
        QSaveFile coreOptsFile(targetPath);
        if (!coreOptsFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
            if (errorReason) {
                *errorReason = trCfg("Failed to open mGBA core options file: %1")
                                   .arg(coreOptsFile.errorString());
            }
            return false;
        }
        QTextStream coreOptsStream(&coreOptsFile);
        coreOptsStream << coreOptsContent;
        coreOptsStream.flush();
        if (!coreOptsFile.commit()) {
            if (errorReason) {
                *errorReason = trCfg("Failed to write mGBA core options file: %1")
                                   .arg(coreOptsFile.errorString());
            }
            return false;
        }
    }

    if (outConfigPath) {
        *outConfigPath = filePath;
    }
    return true;
}

QString ConfigBuilder::sessionLogFilePath(const RetroArchSessionConfig& cfg) {
    if (cfg.sessionDir.isEmpty()) {
        return {};
    }
    return QDir(cfg.sessionDir).filePath(QStringLiteral("retroarch.log"));
}

QStringList ConfigBuilder::buildLaunchArguments(const RetroArchSessionConfig& cfg,
                                                const QString& configFilePath) {
    QStringList args;
    args << QStringLiteral("--verbose");
#if defined(Q_OS_WIN)
    const QString logPath = sessionLogFilePath(cfg);
    if (!logPath.isEmpty()) {
        args << QStringLiteral("--log-file") << QDir::toNativeSeparators(logPath);
    }
#endif
    args << QStringLiteral("--config") << configFilePath;
    args << QStringLiteral("-L") << cfg.corePath;
    args << cfg.romPath;
    return args;
}

} // namespace rgba
