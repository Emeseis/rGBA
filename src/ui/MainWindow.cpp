#include "ui/MainWindow.hpp"
#include "ui/AchievementsDialog.hpp"
#include "ui/SettingsDialog.hpp"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QShortcut>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

namespace rgba {

AspectRatioHost::AspectRatioHost(QWidget* parent) : QWidget(parent) {
    setAutoFillBackground(true);
    QPalette pal = palette();
    pal.setColor(QPalette::Window, Qt::black);
    setPalette(pal);
}

void AspectRatioHost::setEmbeddedWidget(QWidget* widget) {
    clearEmbeddedWidget();
    m_embedded = widget;
    if (m_embedded != nullptr) {
        m_embedded->setParent(this);
        layoutEmbedded();
        m_embedded->show();
        // Re-sincroniza apos o KWin/XWayland concluir o reparenting e o swapchain inicial
        QTimer::singleShot(60, this, &AspectRatioHost::forceRelayout);
        QTimer::singleShot(250, this, &AspectRatioHost::forceRelayout);
    }
}

void AspectRatioHost::clearEmbeddedWidget() {
    if (m_embedded != nullptr) {
        m_embedded->hide();
        m_embedded = nullptr;
    }
}

void AspectRatioHost::forceRelayout() {
    layoutEmbedded();
}

void AspectRatioHost::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    layoutEmbedded();
}

void AspectRatioHost::layoutEmbedded() {
    if (m_embedded == nullptr) {
        return;
    }

    const int availW = width();
    const int availH = height();
    if (availW <= 0 || availH <= 0) {
        return;
    }

    int targetW = availW;
    int targetH = (availW * kGbaHeight) / kGbaWidth;
    if (targetH > availH) {
        targetH = availH;
        targetW = (availH * kGbaWidth) / kGbaHeight;
    }

    const int x = (availW - targetW) / 2;
    const int y = (availH - targetH) / 2;
    m_embedded->setGeometry(x, y, targetW, targetH);
    emit embeddedGeometryUpdated(QSize(targetW, targetH));
}

MainWindow::MainWindow(WindowHost* windowHost, QWidget* parent)
    : QMainWindow(parent),
      m_windowHost(windowHost),
      m_session(new SessionController(windowHost, nullptr, this)),
      m_settings(AppSettings::load()),
      m_lastRomDir(m_settings.romDir) {
    setupUi();
    setupMenus();
    setAcceptDrops(true);
    rebuildRecentUi();

    connect(m_session, &SessionController::stateChanged,
            this, &MainWindow::onSessionStateChanged);
    connect(m_session, &SessionController::cheevosStateChanged,
            this, &MainWindow::onCheevosStateChanged);
    connect(m_session, &SessionController::gameTitleDetected,
            this, &MainWindow::onGameTitleDetected);
    connect(m_session, &SessionController::gameIdentified,
            this, &MainWindow::onGameIdentified);
    connect(m_session, &SessionController::achievementUnlocked,
            this, &MainWindow::onAchievementUnlocked);
    connect(m_session, &SessionController::achievementSummaryDetected,
            this, &MainWindow::onAchievementSummaryDetected);
    connect(m_session, &SessionController::gameWidgetReady,
            this, &MainWindow::onGameWidgetReady);
    connect(m_session, &SessionController::gameWidgetCleared,
            this, &MainWindow::onGameWidgetCleared);
    connect(m_session, &SessionController::sessionError,
            this, &MainWindow::onSessionError);
    connect(m_windowHost, &WindowHost::hostShortcutTriggered,
            this, &MainWindow::onHostShortcutTriggered);
    connect(m_gameHost, &AspectRatioHost::embeddedGeometryUpdated,
            m_windowHost, &WindowHost::syncGeometry);

    updateActionStates();
    updateWindowTitle();

    if (m_settings.defaultScale >= 1 && m_settings.defaultScale <= 5) {
        applyScaleMultiplier(m_settings.defaultScale);
    } else {
        // Automatico: tenta 5x (1200x800) se couber confortavelmente na tela; senao usa 3x (720x480)
        const QScreen* screen = QGuiApplication::primaryScreen();
        if (screen != nullptr && screen->availableSize().width() >= 1260 && screen->availableSize().height() >= 900) {
            applyScaleMultiplier(5);
        } else {
            applyScaleMultiplier(3);
        }
    }
}

MainWindow::~MainWindow() = default;

void MainWindow::setupUi() {
    m_stack = new QStackedWidget(this);

    m_emptyPage = new QWidget(m_stack);
    m_emptyPage->setAutoFillBackground(true);
    QPalette darkPal = m_emptyPage->palette();
    darkPal.setColor(QPalette::Window, QColor(24, 26, 30));
    darkPal.setColor(QPalette::WindowText, QColor(220, 224, 232));
    m_emptyPage->setPalette(darkPal);

    auto* emptyLayout = new QVBoxLayout(m_emptyPage);
    emptyLayout->setAlignment(Qt::AlignCenter);
    emptyLayout->setSpacing(12);

    auto* titleLabel = new QLabel(QStringLiteral("rGBA"), m_emptyPage);
    QFont titleFont = titleLabel->font();
    titleFont.setPointSize(22);
    titleFont.setBold(true);
    titleLabel->setFont(titleFont);
    titleLabel->setAlignment(Qt::AlignCenter);

    auto* hintLabel = new QLabel(
        QStringLiteral("Use Arquivo → Abrir ROM (Ctrl+O) ou arraste um arquivo .gba para esta janela."),
        m_emptyPage);
    hintLabel->setAlignment(Qt::AlignCenter);

    auto* openBtn = new QPushButton(QStringLiteral("Abrir ROM..."), m_emptyPage);
    openBtn->setMinimumWidth(180);
    connect(openBtn, &QPushButton::clicked, this, &MainWindow::openRomDialog);

    emptyLayout->addWidget(titleLabel);
    emptyLayout->addWidget(hintLabel);
    emptyLayout->addWidget(openBtn, 0, Qt::AlignCenter);

    m_recentButtonsLayout = new QVBoxLayout();
    m_recentButtonsLayout->setAlignment(Qt::AlignCenter);
    m_recentButtonsLayout->setSpacing(6);
    emptyLayout->addSpacing(12);
    emptyLayout->addLayout(m_recentButtonsLayout);

    m_gameHost = new AspectRatioHost(m_stack);

    m_stack->addWidget(m_emptyPage);
    m_stack->addWidget(m_gameHost);
    m_stack->setCurrentWidget(m_emptyPage);
    setCentralWidget(m_stack);

    m_statusLabel = new QLabel(sessionStateLabel(SessionState::Idle), this);
    m_cheevosLabel = new QLabel(this);
    m_cheevosLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    statusBar()->addWidget(m_statusLabel, 1);
    statusBar()->addPermanentWidget(m_cheevosLabel);
}

void MainWindow::setupMenus() {
    auto restoreGameFocus = [this]() {
        if (m_session->state() == SessionState::Running || m_session->state() == SessionState::Paused) {
            m_session->focusGame();
        }
    };

    // Arquivo
    QMenu* fileMenu = menuBar()->addMenu(QStringLiteral("&Arquivo"));
    connect(fileMenu, &QMenu::aboutToHide, this, restoreGameFocus);

    m_actionOpenRom = fileMenu->addAction(QStringLiteral("Abrir &ROM..."), this, &MainWindow::openRomDialog);
    m_actionOpenRom->setShortcut(QKeySequence::Open);

    m_recentMenu = fileMenu->addMenu(QStringLiteral("Abrir &recentes"));

    m_actionCloseGame = fileMenu->addAction(QStringLiteral("&Fechar jogo"), this, &MainWindow::closeCurrentGame);
    m_actionCloseGame->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_W));
    m_actionCloseGame->setShortcutContext(Qt::ApplicationShortcut);
    addAction(m_actionCloseGame);

    fileMenu->addSeparator();
    QAction* quitAction = fileMenu->addAction(QStringLiteral("&Sair"), this, &QWidget::close);
    quitAction->setShortcut(QKeySequence::Quit);
    quitAction->setShortcutContext(Qt::ApplicationShortcut);
    addAction(quitAction);

    // Emulacao
    QMenu* emuMenu = menuBar()->addMenu(QStringLiteral("&Emulação"));
    connect(emuMenu, &QMenu::aboutToHide, this, restoreGameFocus);

    m_actionPause = emuMenu->addAction(QStringLiteral("&Pausar / Continuar"), this, &MainWindow::togglePause);
    m_actionPause->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_P));
    m_actionPause->setShortcutContext(Qt::ApplicationShortcut);
    addAction(m_actionPause);

    m_actionReset = emuMenu->addAction(QStringLiteral("&Reiniciar"), this, &MainWindow::resetGame);
    m_actionReset->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_R));
    m_actionReset->setShortcutContext(Qt::ApplicationShortcut);
    addAction(m_actionReset);

    m_actionReopenSession = emuMenu->addAction(
        QStringLiteral("Reabrir &sessão"), this, &MainWindow::reopenCurrentSession);
    m_actionReopenSession->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_R));
    m_actionReopenSession->setShortcutContext(Qt::ApplicationShortcut);
    addAction(m_actionReopenSession);

    emuMenu->addSeparator();
    m_actionFastForward = emuMenu->addAction(
        QStringLiteral("Alternar &avanço rápido"), this, &MainWindow::toggleFastForward);
    emuMenu->addAction(
        QStringLiteral("Configurar &velocidade..."), this,
        [this]() { openSettingsDialog(SettingsDialog::TabSpeed); });

    // Audio/Video
    QMenu* avMenu = menuBar()->addMenu(QStringLiteral("Áudio/&Vídeo"));
    connect(avMenu, &QMenu::aboutToHide, this, restoreGameFocus);

    QMenu* scaleMenu = avMenu->addMenu(QStringLiteral("Escala da janela"));
    for (int scale = 1; scale <= 5; ++scale) {
        const QString label = QStringLiteral("%1× (%2 × %3)")
                                  .arg(scale)
                                  .arg(240 * scale)
                                  .arg(160 * scale);
        scaleMenu->addAction(label, this, [this, scale]() { applyScaleMultiplier(scale); });
    }

    m_actionFullscreen = avMenu->addAction(
        QStringLiteral("&Tela cheia"), this, &MainWindow::toggleFullscreenMode);
    m_actionFullscreen->setShortcut(QKeySequence(Qt::Key_F11));
    m_actionFullscreen->setShortcutContext(Qt::ApplicationShortcut);
    m_actionFullscreen->setCheckable(true);
    // Registra na MainWindow para continuar funcionando mesmo com a barra de menus oculta em tela cheia
    addAction(m_actionFullscreen);

    auto* altEnterFullscreen = new QShortcut(QKeySequence(Qt::ALT | Qt::Key_Return), this);
    altEnterFullscreen->setContext(Qt::ApplicationShortcut);
    connect(altEnterFullscreen, &QShortcut::activated, this, &MainWindow::toggleFullscreenMode);

    auto* escExitFullscreen = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    escExitFullscreen->setContext(Qt::ApplicationShortcut);
    connect(escExitFullscreen, &QShortcut::activated, this, [this]() {
        if (m_isFullscreen) {
            toggleFullscreenMode();
        }
    });

    avMenu->addSeparator();
    m_actionMute = avMenu->addAction(QStringLiteral("&Mudo"), this, &MainWindow::toggleMute);
    m_actionMute->setCheckable(true);
    m_actionMute->setChecked(m_settings.muteAudioOnStart);

    m_actionShowFps = avMenu->addAction(
        QStringLiteral("Mostrar contador de &FPS no jogo"), this, [this](bool checked) {
            m_settings.showFpsCounter = checked;
            m_settings.save();
            if (m_session->state() == SessionState::Running || m_session->state() == SessionState::Paused) {
                m_session->toggleFpsCounter();
            }
        });
    m_actionShowFps->setCheckable(true);
    m_actionShowFps->setChecked(m_settings.showFpsCounter);

    avMenu->addSeparator();
    QMenu* driverMenu = avMenu->addMenu(QStringLiteral("Driver de vídeo (próxima sessão)"));
    m_videoDriverGroup = new QActionGroup(this);
    m_videoDriverGroup->setExclusive(true);

#ifdef Q_OS_WIN
    const QStringList drivers = {QStringLiteral("d3d11"), QStringLiteral("glcore"), QStringLiteral("vulkan")};
#else
    const QStringList drivers = {QStringLiteral("glcore"), QStringLiteral("gl"), QStringLiteral("vulkan")};
#endif

    for (const QString& drv : drivers) {
        QAction* act = driverMenu->addAction(drv);
        act->setCheckable(true);
        act->setChecked(drv == m_settings.videoDriver);
        m_videoDriverGroup->addAction(act);
        connect(act, &QAction::triggered, this, [this, drv]() {
            m_settings.videoDriver = drv;
            m_settings.save();
        });
    }

    // Ferramentas (estilo mGBA)
    QMenu* toolsMenu = menuBar()->addMenu(QStringLiteral("&Ferramentas"));
    connect(toolsMenu, &QMenu::aboutToHide, this, restoreGameFocus);

    QAction* settingsAction = toolsMenu->addAction(
        QStringLiteral("&Configurações..."), this,
        [this]() { openSettingsDialog(SettingsDialog::TabRetroAchievements); });
    settingsAction->setShortcut(QKeySequence::Preferences);

    // Conquistas
    QMenu* achMenu = menuBar()->addMenu(QStringLiteral("&Conquistas"));
    connect(achMenu, &QMenu::aboutToHide, this, restoreGameFocus);

    m_actionShowAchievements = achMenu->addAction(
        QStringLiteral("&Ver conquistas e subsets do jogo..."),
        this, &MainWindow::openAchievementsDialog);
    m_actionShowAchievements->setShortcut(QKeySequence(Qt::Key_F2));
    m_actionShowAchievements->setShortcutContext(Qt::ApplicationShortcut);
    addAction(m_actionShowAchievements);

    achMenu->addAction(
        QStringLiteral("&Configurar conta RetroAchievements..."), this,
        [this]() { openSettingsDialog(SettingsDialog::TabRetroAchievements); });
    achMenu->addSeparator();

    m_actionRetroArchMenu = achMenu->addAction(
        QStringLiteral("Abrir menu interno do RetroArch"),
        this, &MainWindow::openRetroArchMenu);
    m_actionRetroArchMenu->setShortcut(QKeySequence(Qt::Key_F1));

    // Ajuda
    QMenu* helpMenu = menuBar()->addMenu(QStringLiteral("A&juda"));
    connect(helpMenu, &QMenu::aboutToHide, this, restoreGameFocus);

    helpMenu->addAction(QStringLiteral("&Diagnóstico da sessão..."), this, &MainWindow::showDiagnosticsDialog);
    helpMenu->addAction(QStringLiteral("&Sobre o rGBA"), this, &MainWindow::showAboutDialog);
}

RetroArchSessionConfig MainWindow::buildSessionConfig(const QString& romPath) const {
    RetroArchSessionConfig cfg;
    cfg.retroArchBinary = m_settings.retroArchBinary;
    cfg.corePath = m_settings.mgbaCorePath;
    cfg.romPath = romPath;
    cfg.sessionDir = AppPaths::isolatedRetroArchDir();
    cfg.biosDir = m_settings.biosDir;
    cfg.savesDir = m_settings.effectiveSavesDir();
    cfg.joypadAutoconfigDir = AppPaths::findJoypadAutoconfigDir();
    cfg.videoDriver = m_settings.videoDriver;
    cfg.udpPort = UdpCommandClient::pickAvailablePort();
    cfg.muteAudio = m_actionMute->isChecked();
    cfg.showFpsCounter = m_settings.showFpsCounter;
    cfg.enableCheevos = m_settings.enableCheevos;
    cfg.hardcoreMode = m_settings.hardcoreMode;
    cfg.cheevosUsername = m_settings.cheevosUsername;
    cfg.cheevosToken = m_settings.cheevosToken;

    bool matchedBiosException = false;
    cfg.mgbaSkipBios = m_settings.shouldSkipBiosForRom(romPath, &matchedBiosException);
    cfg.biosExceptionApplied = matchedBiosException;
    // Excecoes como Professor Oak Challenge exigem mgba_use_bios=ON + mgba_skip_bios=ON
    cfg.mgbaUseBios = matchedBiosException ? true : m_settings.useBios;
    cfg.autoBackupSaves = m_settings.autoBackupSaves;

    cfg.useCustomBaseFps = m_settings.useCustomBaseFps;
    cfg.targetBaseFps = m_settings.targetBaseFps;
    cfg.fastForwardLimitFps = m_settings.fastForwardLimitFps;
    cfg.input = m_settings.input;
    return cfg;
}

void MainWindow::rebuildRecentUi() {
    if (m_recentMenu != nullptr) {
        m_recentMenu->clear();
        if (m_settings.recentRoms.isEmpty()) {
            QAction* emptyAct = m_recentMenu->addAction(QStringLiteral("(Nenhum jogo recente)"));
            emptyAct->setEnabled(false);
        } else {
            for (const QString& path : m_settings.recentRoms) {
                const QFileInfo info(path);
                QAction* act = m_recentMenu->addAction(info.fileName(), this, [this, path]() {
                    openRomPath(path);
                });
                act->setToolTip(path);
                act->setStatusTip(path);
            }
            m_recentMenu->addSeparator();
            m_recentMenu->addAction(QStringLiteral("Limpar lista"), this, [this]() {
                m_settings.clearRecentRoms();
                m_settings.save();
                rebuildRecentUi();
            });
        }
    }

    if (m_recentButtonsLayout != nullptr) {
        while (QLayoutItem* item = m_recentButtonsLayout->takeAt(0)) {
            if (QWidget* w = item->widget()) {
                w->deleteLater();
            }
            delete item;
        }

        if (!m_settings.recentRoms.isEmpty()) {
            auto* header = new QLabel(QStringLiteral("Recentes:"), m_emptyPage);
            header->setAlignment(Qt::AlignCenter);
            header->setStyleSheet(QStringLiteral("color: #9aa0a6; font-size: 11px;"));
            m_recentButtonsLayout->addWidget(header);

            const int shown = qMin(5, static_cast<int>(m_settings.recentRoms.size()));
            for (int i = 0; i < shown; ++i) {
                const QString path = m_settings.recentRoms[i];
                auto* btn = new QPushButton(QFileInfo(path).completeBaseName(), m_emptyPage);
                btn->setFlat(true);
                btn->setToolTip(path);
                btn->setCursor(Qt::PointingHandCursor);
                btn->setStyleSheet(QStringLiteral("color: #61afef; text-decoration: underline; padding: 2px 8px;"));
                connect(btn, &QPushButton::clicked, this, [this, path]() { openRomPath(path); });
                m_recentButtonsLayout->addWidget(btn, 0, Qt::AlignCenter);
            }
        }
    }
}

void MainWindow::openRomPath(const QString& romPath) {
    QString validationErr;
    if (!AppPaths::isValidRomFile(romPath, &validationErr)) {
        QMessageBox::warning(this, QStringLiteral("ROM inválida — rGBA"), validationErr);
        return;
    }

    const bool active = (m_session->state() != SessionState::Idle
                         && m_session->state() != SessionState::Error);
    if (active) {
        const auto reply = QMessageBox::question(
            this,
            QStringLiteral("Trocar jogo"),
            QStringLiteral("Há uma partida aberta. Deseja encerrar a sessão atual e abrir \"%1\"?")
                .arg(QFileInfo(romPath).fileName()));
        if (reply != QMessageBox::Yes) {
            m_session->focusGame();
            return;
        }
    }

    m_lastRomDir = QFileInfo(romPath).absolutePath();
    m_detectedGameTitle.clear();
    m_settings.addRecentRom(romPath);
    m_settings.save();
    rebuildRecentUi();

    const RetroArchSessionConfig cfg = buildSessionConfig(romPath);
    if (active) {
        m_session->restartSession(cfg, m_gameHost);
    } else {
        m_session->startSession(cfg, m_gameHost);
    }
}

void MainWindow::openRomDialog() {
    const QString romPath = QFileDialog::getOpenFileName(
        this,
        QStringLiteral("Abrir ROM de Game Boy Advance"),
        m_lastRomDir,
        QStringLiteral("ROMs GBA (*.gba *.zip *.7z);;Todos os arquivos (*)"));

    if (romPath.isEmpty()) {
        return;
    }

    openRomPath(romPath);
}

void MainWindow::closeCurrentGame() {
    m_session->stopSession();
}

void MainWindow::togglePause() {
    m_session->togglePause();
}

void MainWindow::resetGame() {
    if (m_session->state() != SessionState::Running && m_session->state() != SessionState::Paused) {
        return;
    }
    const auto reply = QMessageBox::question(
        this,
        QStringLiteral("Reiniciar jogo"),
        QStringLiteral("Deseja reiniciar a partida atual? Progresso não salvo no jogo será perdido."));
    if (reply == QMessageBox::Yes) {
        m_session->resetGame();
    }
    m_session->focusGame();
}

void MainWindow::reopenCurrentSession() {
    if (m_session->state() != SessionState::Running && m_session->state() != SessionState::Paused) {
        return;
    }
    const auto reply = QMessageBox::question(
        this,
        QStringLiteral("Reabrir sessão"),
        QStringLiteral("Deseja encerrar e reabrir o RetroArch com a ROM atual? "
                       "(Certifique-se de ter salvo dentro do jogo.)"));
    if (reply == QMessageBox::Yes) {
        m_session->restartSession(buildSessionConfig(m_session->currentRomPath()), m_gameHost);
    } else {
        m_session->focusGame();
    }
}

void MainWindow::toggleMute() {
    if (m_session->state() == SessionState::Running || m_session->state() == SessionState::Paused) {
        m_session->toggleMute();
    }
}

void MainWindow::toggleFastForward() {
    m_session->toggleFastForward();
}

void MainWindow::openRetroArchMenu() {
    m_session->toggleRetroArchMenu();
}

void MainWindow::openAchievementsDialog() {
    if (!m_settings.hasCheevosCredentials()) {
        const auto reply = QMessageBox::question(
            this,
            QStringLiteral("Conta RetroAchievements não configurada"),
            QStringLiteral("Conecte sua conta do RetroAchievements para ver as conquistas e subsets.\n\n"
                           "Deseja abrir a configuração da conta agora?"));
        if (reply == QMessageBox::Yes) {
            openSettingsDialog(SettingsDialog::TabRetroAchievements);
        }
        return;
    }

    if (m_achievementsDialog == nullptr) {
        m_achievementsDialog = new AchievementsDialog(this);
        connect(m_achievementsDialog, &QDialog::finished, this, [this]() {
            m_session->focusGame();
        });
    }

    const QString fallbackTitle = !m_detectedGameTitle.isEmpty()
                                      ? m_detectedGameTitle
                                      : QFileInfo(m_session->currentRomPath()).completeBaseName();
    m_achievementsDialog->setSessionContext(
        m_settings.cheevosUsername,
        m_settings.cheevosToken,
        m_session->detectedRomHash(),
        m_session->detectedGameId(),
        fallbackTitle,
        m_session->cheevosState());
    m_achievementsDialog->show();
    m_achievementsDialog->raise();
    m_achievementsDialog->activateWindow();
}

void MainWindow::toggleFullscreenMode() {
    if (m_fullscreenToggleTimer.isValid() && m_fullscreenToggleTimer.elapsed() < 150) {
        return;
    }
    m_fullscreenToggleTimer.restart();

    m_isFullscreen = !m_isFullscreen;
    m_actionFullscreen->setChecked(m_isFullscreen);
    menuBar()->setVisible(!m_isFullscreen);
    statusBar()->setVisible(!m_isFullscreen);
    if (m_isFullscreen) {
        showFullScreen();
    } else {
        showNormal();
    }
    m_session->focusGame();
}

void MainWindow::applyScaleMultiplier(int scale) {
    if (m_isFullscreen) {
        toggleFullscreenMode();
    }
    const int gameW = 240 * scale;
    const int gameH = 160 * scale;
    const int extraH = menuBar()->sizeHint().height() + statusBar()->sizeHint().height();
    resize(gameW, gameH + extraH);
}

void MainWindow::openSettingsDialog(int initialTab) {
    const AppSettings previous = m_settings;

    SettingsDialog dialog(m_settings, initialTab, this);
    if (dialog.exec() != QDialog::Accepted) {
        m_session->focusGame();
        return;
    }

    m_settings = dialog.resultSettings();
    QString saveError;
    if (!m_settings.save(QString(), &saveError)) {
        QMessageBox::warning(this, QStringLiteral("Erro ao salvar configurações"), saveError);
        return;
    }

    if (!m_settings.romDir.isEmpty()) {
        m_lastRomDir = m_settings.romDir;
    }

    for (QAction* act : m_videoDriverGroup->actions()) {
        if (act->text() == m_settings.videoDriver) {
            act->setChecked(true);
            break;
        }
    }

    const bool gameActive = (m_session->state() == SessionState::Running
                             || m_session->state() == SessionState::Paused);
    if (!gameActive) {
        m_actionMute->setChecked(m_settings.muteAudioOnStart);
    }
    m_actionShowFps->setChecked(m_settings.showFpsCounter);

    if (gameActive) {
        // 1) Aplica ao vivo sem reiniciar: contador de FPS e alteracao do FPS alvo quando ja em modo personalizado
        if (m_settings.showFpsCounter != previous.showFpsCounter) {
            m_session->toggleFpsCounter();
        }
        if (previous.useCustomBaseFps && m_settings.useCustomBaseFps
            && m_settings.targetBaseFps != previous.targetBaseFps) {
            m_session->updateLiveTargetFps(m_settings.targetBaseFps);
        }

        // 2) Detecta mudancas que o RetroArch so le na inicializacao
        const bool inputsChanged = (m_settings.input.bindings != previous.input.bindings)
                                   || (m_settings.input.gamepadEnabled != previous.input.gamepadEnabled)
                                   || (m_settings.input.gamepadIndex != previous.input.gamepadIndex);
        const bool speedModeChanged = (m_settings.useCustomBaseFps != previous.useCustomBaseFps)
                                      || (m_settings.fastForwardLimitFps != previous.fastForwardLimitFps);
        const bool engineOrAccountChanged = (m_settings.videoDriver != previous.videoDriver)
                                            || (m_settings.biosDir != previous.biosDir)
                                            || (m_settings.useBios != previous.useBios)
                                            || (m_settings.skipBiosIntro != previous.skipBiosIntro)
                                            || (m_settings.skipBiosRomPatterns != previous.skipBiosRomPatterns)
                                            || (m_settings.effectiveSavesDir() != previous.effectiveSavesDir())
                                            || (m_settings.enableCheevos != previous.enableCheevos)
                                            || (m_settings.hardcoreMode != previous.hardcoreMode)
                                            || (m_settings.cheevosUsername != previous.cheevosUsername)
                                            || (m_settings.cheevosToken != previous.cheevosToken);

        if (inputsChanged || speedModeChanged || engineOrAccountChanged) {
            const auto reply = QMessageBox::question(
                this,
                QStringLiteral("Reabrir sessão para aplicar configurações"),
                QStringLiteral("Algumas alterações (como controles, modo de velocidade ou vídeo) "
                               "só entram em vigor ao reiniciar o RetroArch.\n\n"
                               "Deseja reabrir o jogo atual agora? (Salve no jogo antes se necessário.)"));
            if (reply == QMessageBox::Yes) {
                const QString currentRom = m_session->currentRomPath();
                m_session->restartSession(buildSessionConfig(currentRom), m_gameHost);
                return;
            }
        }
    }

    m_session->focusGame();
}

void MainWindow::showDiagnosticsDialog() {
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Diagnóstico — rGBA"));
    dialog.resize(680, 440);

    auto* layout = new QVBoxLayout(&dialog);

    QString summary;
    summary += QStringLiteral("Qt: %1 (plataforma: %2)\n")
                   .arg(QString::fromLatin1(qVersion()), QGuiApplication::platformName());
    summary += QStringLiteral("WindowHost: %1\n").arg(m_windowHost->backendName());
    summary += QStringLiteral("RetroArch: %1\n")
                   .arg(m_settings.retroArchBinary.isEmpty() ? QStringLiteral("(não encontrado)")
                                                             : m_settings.retroArchBinary);
    summary += QStringLiteral("Núcleo mGBA: %1\n")
                   .arg(m_settings.mgbaCorePath.isEmpty() ? QStringLiteral("(não encontrado)")
                                                          : m_settings.mgbaCorePath);
    summary += QStringLiteral("Driver de vídeo (config / efetivo): %1 / %2\n")
                   .arg(m_settings.videoDriver, m_session->activeConfig().effectiveVideoDriver());
    summary += QStringLiteral("Velocidade base: %1\n")
                   .arg(m_settings.useCustomBaseFps
                            ? QStringLiteral("%1 FPS (~%2%)")
                                  .arg(m_settings.targetBaseFps)
                                  .arg(qRound((static_cast<double>(m_settings.targetBaseFps) / 59.7275) * 100.0))
                            : QStringLiteral("1× nativo (~59,73 FPS)"));
    summary += QStringLiteral("Limitador FPS embutido: %1\n")
                   .arg(AppPaths::findFpsLimiterLibrary().isEmpty() ? QStringLiteral("(não encontrado)")
                                                                    : AppPaths::findFpsLimiterLibrary());
    summary += QStringLiteral("Autoconfig de controles: %1\n")
                   .arg(AppPaths::findJoypadAutoconfigDir().isEmpty() ? QStringLiteral("(não encontrado)")
                                                                      : AppPaths::findJoypadAutoconfigDir());
    summary += QStringLiteral("Porta UDP local (127.0.0.1): %1\n").arg(m_session->activeConfig().udpPort);
    summary += QStringLiteral("Pasta de saves efetiva: %1\n").arg(m_settings.effectiveSavesDir());
    if (!m_session->lastBackupPath().isEmpty()) {
        summary += QStringLiteral("Último backup de save: %1\n").arg(m_session->lastBackupPath());
    }
    summary += QStringLiteral("BIOS mGBA (use / skip): %1 / %2%3\n")
                   .arg(m_session->activeConfig().mgbaUseBios ? QStringLiteral("ON") : QStringLiteral("OFF"),
                        m_session->activeConfig().mgbaSkipBios ? QStringLiteral("ON") : QStringLiteral("OFF"),
                        m_session->activeConfig().biosExceptionApplied
                            ? QStringLiteral(" (exceção por jogo aplicada)")
                            : QString());
    summary += QStringLiteral("Conta RetroAchievements: %1\n")
                   .arg(m_settings.hasCheevosCredentials() ? m_settings.cheevosUsername
                                                           : QStringLiteral("(não configurada)"));
    summary += QStringLiteral("Estado da sessão: %1\n").arg(sessionStateLabel(m_session->state()));
    summary += QStringLiteral("Estado RetroAchievements: %1\n")
                   .arg(cheevosStateLabel(m_session->cheevosState()));

    if (!m_session->recentSanitizedLogs().isEmpty()) {
        summary += QStringLiteral("\n--- Últimos logs sanitizados ---\n");
        summary += m_session->recentSanitizedLogs().join(QLatin1Char('\n'));
    }

    auto* text = new QPlainTextEdit(&dialog);
    text->setReadOnly(true);
    text->setPlainText(summary);
    layout->addWidget(text);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);

    dialog.exec();
}

void MainWindow::showAboutDialog() {
    QMessageBox::about(
        this,
        QStringLiteral("Sobre o rGBA"),
        QStringLiteral("rGBA 0.1.0 (PoC)\n\n"
                       "Frontend Qt 6 estilo mGBA para Game Boy Advance usando o "
                       "RetroArch oficial + núcleo mGBA com RetroAchievements Hardcore."));
}

void MainWindow::onSessionStateChanged(SessionState state) {
    m_statusLabel->setText(sessionStateLabel(state));
    updateActionStates();
    updateWindowTitle();

    if (m_closingAfterStop && (state == SessionState::Idle || state == SessionState::Error)) {
        m_closingAfterStop = false;
        QTimer::singleShot(0, this, &QWidget::close);
    }
}

void MainWindow::onCheevosStateChanged(CheevosState state) {
    updateCheevosStatusBar();
    if (m_achievementsDialog != nullptr) {
        m_achievementsDialog->setCheevosState(state);
    }
}

void MainWindow::onGameTitleDetected(const QString& title) {
    m_detectedGameTitle = title;
    updateWindowTitle();
}

void MainWindow::onGameIdentified(int gameId, const QString& romHash, const QString& title) {
    if (m_achievementsDialog != nullptr && m_achievementsDialog->isVisible()) {
        m_achievementsDialog->setSessionContext(
            m_settings.cheevosUsername,
            m_settings.cheevosToken,
            romHash,
            gameId,
            title,
            m_session->cheevosState());
    }
}

void MainWindow::onAchievementUnlocked(int achievementId) {
    if (m_achievementsDialog != nullptr) {
        m_achievementsDialog->markAchievementUnlocked(achievementId);
    }
}

void MainWindow::onAchievementSummaryDetected(const QString& summary) {
    m_achievementSummary = summary;
    updateCheevosStatusBar();
}

void MainWindow::updateCheevosStatusBar() {
    const CheevosState state = m_session->cheevosState();
    const QString stateText = cheevosStateLabel(state);

    QString combined = stateText;
    if (!m_achievementSummary.isEmpty() && !stateText.isEmpty()) {
        combined = QStringLiteral("%1 · %2").arg(m_achievementSummary, stateText);
    } else if (!m_achievementSummary.isEmpty()) {
        combined = m_achievementSummary;
    }

    m_cheevosLabel->setText(combined);
    switch (state) {
    case CheevosState::HardcoreConfirmed:
        m_cheevosLabel->setStyleSheet(QStringLiteral("color: #4ec970; font-weight: bold;"));
        break;
    case CheevosState::NonHardcore:
    case CheevosState::Error:
    case CheevosState::UnrecognizedRom:
        m_cheevosLabel->setStyleSheet(QStringLiteral("color: #e06c75; font-weight: bold;"));
        break;
    default:
        m_cheevosLabel->setStyleSheet(QString());
        break;
    }
}

void MainWindow::onGameWidgetReady(QWidget* widget) {
    m_gameHost->setEmbeddedWidget(widget);
    m_stack->setCurrentWidget(m_gameHost);
}

void MainWindow::onGameWidgetCleared() {
    m_gameHost->clearEmbeddedWidget();
    m_stack->setCurrentWidget(m_emptyPage);
    m_detectedGameTitle.clear();
    m_achievementSummary.clear();
    m_cheevosLabel->clear();
    updateWindowTitle();
}

void MainWindow::onSessionError(const QString& message) {
    QMessageBox::warning(this, QStringLiteral("Erro na sessão — rGBA"), message);
}

void MainWindow::onHostShortcutTriggered(HostShortcut shortcut) {
    switch (shortcut) {
    case HostShortcut::ToggleFullscreen:
        toggleFullscreenMode();
        break;
    case HostShortcut::TogglePause:
        togglePause();
        break;
    case HostShortcut::ResetGame:
        resetGame();
        break;
    case HostShortcut::ReopenSession:
        reopenCurrentSession();
        break;
    case HostShortcut::CloseGame:
        closeCurrentGame();
        break;
    case HostShortcut::QuitApp:
        close();
        break;
    case HostShortcut::OpenRom:
        openRomDialog();
        break;
    case HostShortcut::OpenAchievements:
        openAchievementsDialog();
        break;
    case HostShortcut::ToggleRetroArchMenu:
        openRetroArchMenu();
        break;
    }
}

void MainWindow::updateActionStates() {
    const SessionState st = m_session->state();
    const bool active = (st == SessionState::Running || st == SessionState::Paused);
    const bool busy = (st == SessionState::Starting || st == SessionState::Stopping);

    m_actionOpenRom->setEnabled(!busy);
    m_actionCloseGame->setEnabled(active || st == SessionState::Starting);
    m_actionPause->setEnabled(active);
    m_actionReset->setEnabled(active);
    m_actionReopenSession->setEnabled(active);
    m_actionFastForward->setEnabled(active);
    m_actionShowAchievements->setEnabled(active);
    m_actionRetroArchMenu->setEnabled(active);
}

void MainWindow::updateWindowTitle() {
    const SessionState st = m_session->state();
    if (st == SessionState::Idle || st == SessionState::Error) {
        setWindowTitle(QStringLiteral("rGBA"));
        return;
    }

    const QString title = !m_detectedGameTitle.isEmpty()
                              ? m_detectedGameTitle
                              : QFileInfo(m_session->currentRomPath()).completeBaseName();
    setWindowTitle(QStringLiteral("rGBA — %1").arg(title));
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (m_achievementsDialog != nullptr) {
        m_achievementsDialog->close();
    }

    const SessionState st = m_session->state();
    if (st != SessionState::Idle && st != SessionState::Error) {
        if (!m_closingAfterStop) {
            m_closingAfterStop = true;
            m_session->stopSession();
            // Garantia de fechamento caso o processo filho demore a responder
            QTimer::singleShot(4500, this, [this]() {
                if (m_closingAfterStop) {
                    m_closingAfterStop = false;
                    close();
                }
            });
        }
        event->ignore();
        return;
    }

    QMainWindow::closeEvent(event);
}

void MainWindow::changeEvent(QEvent* event) {
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::ActivationChange && isActiveWindow()) {
        m_session->focusGame();
    }
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    if (!event->mimeData()->hasUrls()) {
        return;
    }
    const QList<QUrl> urls = event->mimeData()->urls();
    if (urls.size() == 1 && urls.first().isLocalFile()) {
        if (AppPaths::isValidRomFile(urls.first().toLocalFile())) {
            event->acceptProposedAction();
        }
    }
}

void MainWindow::dropEvent(QDropEvent* event) {
    if (!event->mimeData()->hasUrls()) {
        return;
    }
    const QList<QUrl> urls = event->mimeData()->urls();
    if (urls.size() == 1 && urls.first().isLocalFile()) {
        const QString filePath = urls.first().toLocalFile();
        event->acceptProposedAction();
        openRomPath(filePath);
    }
}

} // namespace rgba
