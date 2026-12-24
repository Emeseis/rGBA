#include "retroarch/ConfigBuilder.hpp"

#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QTextStream>

namespace rgba {

namespace {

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

QString ConfigBuilder::renderSessionConfig(const RetroArchSessionConfig& cfg) {
    QString out;
    out.reserve(2048);

    // Interface isolada para incorporacao em janela unica
    out += cfgBool(QStringLiteral("desktop_menu_enable"), false);
    out += cfgBool(QStringLiteral("menu_show_load_content_animation"), false);
    out += cfgBool(QStringLiteral("video_fullscreen"), false);
    out += cfgBool(QStringLiteral("video_windowed_fullscreen"), false);
    out += cfgBool(QStringLiteral("video_window_show_decorations"), false);
    out += cfgBool(QStringLiteral("video_scale_integer"), false);
    out += cfgBool(QStringLiteral("fps_show"), cfg.showFpsCounter);
    out += cfgLine(QStringLiteral("fps_update_interval"), QStringLiteral("15"));
    out += cfgLine(QStringLiteral("aspect_ratio_index"), QStringLiteral("22")); // Core provided (3:2 GBA)
    out += cfgLine(QStringLiteral("video_driver"), cfg.effectiveVideoDriver());

    // Isolamento total: nao carrega overrides/remaps/playlists pessoais nem altera retroarch.cfg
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
                       QDir::toNativeSeparators(sDir.filePath(QStringLiteral("states"))));
        out += cfgLine(QStringLiteral("playlist_directory"),
                       QDir::toNativeSeparators(sDir.filePath(QStringLiteral("playlists"))));
    }

    // Sincronizacao de quadros e velocidade base
    const bool useCustomPacer = cfg.shouldUseExternalFpsLimiter();
    if (useCustomPacer) {
        // Com FPS alvo personalizado (>60), desabilita travas de 60 Hz para o limitador controlar a base
        // enquanto Espaco/Tab disparam avanco rapido ilimitado via fastforward_frameskip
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
    out += cfgBool(QStringLiteral("audio_mute_enable"), cfg.muteAudio);

    // Razao de avanco rapido (0.0 = ilimitado; >0 = FPS limite / 59.7275)
    constexpr double kGbaNativeFps = 59.7275;
    const double ffRatio = (cfg.fastForwardLimitFps > 0)
                               ? (static_cast<double>(cfg.fastForwardLimitFps) / kGbaNativeFps)
                               : 0.0;
    out += cfgLine(QStringLiteral("fastforward_ratio"), QString::number(ffRatio, 'f', 6));
    out += cfgBool(QStringLiteral("fastforward_frameskip"), true);

    // Evita que a janela nativa trave ao clicar nos menus do Qt ou dispare hotkeys indesejadas
    out += cfgBool(QStringLiteral("pause_nonactive"), false);
    out += cfgBool(QStringLiteral("quit_press_twice"), false);
    out += cfgBool(QStringLiteral("confirm_quit"), false);

    // Desativa hotkeys internas conflitantes (ex.: F para fullscreen, Esc para sair, save states)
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

    // Mapeamento GBA configuravel pelo usuario (teclado + avanco rapido)
    for (InputAction action : InputConfig::allActions()) {
        out += cfgLine(InputConfig::retroArchConfigKey(action), cfg.input.keyFor(action));
    }
    out += cfgLine(QStringLiteral("input_player1_x"), QStringLiteral("nul"));
    out += cfgLine(QStringLiteral("input_player1_y"), QStringLiteral("nul"));
    out += cfgLine(QStringLiteral("input_player1_l2"), QStringLiteral("nul"));
    out += cfgLine(QStringLiteral("input_player1_r2"), QStringLiteral("nul"));
    out += cfgLine(QStringLiteral("input_player1_l3"), QStringLiteral("nul"));
    out += cfgLine(QStringLiteral("input_player1_r3"), QStringLiteral("nul"));

    // Controle fisico (deteccao automatica via udev/xinput)
    out += cfgBool(QStringLiteral("input_autodetect_enable"), cfg.input.gamepadEnabled);
    out += cfgLine(QStringLiteral("input_player1_joypad_index"),
                   QString::number(cfg.input.gamepadEnabled ? cfg.input.gamepadIndex : -1));
    if (!cfg.joypadAutoconfigDir.isEmpty()) {
        out += cfgLine(QStringLiteral("joypad_autoconfig_dir"),
                       QDir::toNativeSeparators(cfg.joypadAutoconfigDir));
    }

    // Controle local via UDP loopback (127.0.0.1)
    out += cfgBool(QStringLiteral("network_cmd_enable"), true);
    out += cfgLine(QStringLiteral("network_cmd_port"), QString::number(cfg.udpPort));

    // Restricoes de Hardcore e configuracao do RetroAchievements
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

    // Diretorios isolados da sessao
    if (!cfg.biosDir.isEmpty()) {
        out += cfgLine(QStringLiteral("system_directory"), QDir::toNativeSeparators(cfg.biosDir));
    }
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
            *errorReason = QStringLiteral("Diretorio de sessao isolada nao informado.");
        }
        return false;
    }

    QDir dir(cfg.sessionDir);
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        if (errorReason) {
            *errorReason = QStringLiteral("Nao foi possivel criar o diretorio de sessao: %1").arg(cfg.sessionDir);
        }
        return false;
    }

    // Garante que os subdiretorios isolados existam para o RetroArch nao ignora-los
    dir.mkpath(QStringLiteral("config/mGBA"));
    dir.mkpath(QStringLiteral("states"));
    dir.mkpath(QStringLiteral("playlists"));

    if (!cfg.savesDir.isEmpty()) {
        QDir savesDir(cfg.savesDir);
        if (!savesDir.exists() && !savesDir.mkpath(QStringLiteral("."))) {
            if (errorReason) {
                *errorReason = QStringLiteral("Nao foi possivel criar o diretorio de saves: %1").arg(cfg.savesDir);
            }
            return false;
        }
    }

    const QString filePath = dir.filePath(QStringLiteral("session_retroarch.cfg"));
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (errorReason) {
            *errorReason = QStringLiteral("Falha ao abrir arquivo de configuracao da sessao: %1").arg(file.errorString());
        }
        return false;
    }

    QTextStream stream(&file);
    stream << renderSessionConfig(cfg);
    stream.flush();

    if (!file.commit()) {
        if (errorReason) {
            *errorReason = QStringLiteral("Falha ao gravar arquivo de configuracao da sessao: %1").arg(file.errorString());
        }
        return false;
    }

    // Restringe permissoes porque o arquivo de sessao pode conter cheevos_token
    QFile::setPermissions(filePath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);

    // Grava opcoes isoladas do nucleo mGBA tanto em core_options_path quanto em config/mGBA/mGBA.opt
    const QString coreOptsContent = renderMgbaCoreOptions(cfg);
    const QStringList coreOptsTargets = {
        dir.filePath(QStringLiteral("retroarch-core-options.cfg")),
        dir.filePath(QStringLiteral("config/mGBA/mGBA.opt")),
    };
    for (const QString& targetPath : coreOptsTargets) {
        QSaveFile coreOptsFile(targetPath);
        if (!coreOptsFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
            if (errorReason) {
                *errorReason = QStringLiteral("Falha ao abrir arquivo de opcoes do nucleo mGBA: %1")
                                   .arg(coreOptsFile.errorString());
            }
            return false;
        }
        QTextStream coreOptsStream(&coreOptsFile);
        coreOptsStream << coreOptsContent;
        coreOptsStream.flush();
        if (!coreOptsFile.commit()) {
            if (errorReason) {
                *errorReason = QStringLiteral("Falha ao gravar opcoes do nucleo mGBA: %1")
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

QStringList ConfigBuilder::buildLaunchArguments(const RetroArchSessionConfig& cfg,
                                                const QString& configFilePath) {
    QStringList args;
    args << QStringLiteral("--verbose");
    args << QStringLiteral("--config") << configFilePath;
    args << QStringLiteral("-L") << cfg.corePath;
    args << cfg.romPath;
    return args;
}

} // namespace rgba
