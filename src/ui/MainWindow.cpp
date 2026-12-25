#include "ui/MainWindow.hpp"
#include "i18n/JsonTranslator.hpp"
#include "ui/AchievementsDialog.hpp"
#include "ui/GameVolumeControl.hpp"
#include "ui/SettingsDialog.hpp"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QDesktopServices>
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
#include <QMoveEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QShortcut>
#include <QStackedWidget>
#include <QSlider>
#include <QWidgetAction>
#include <QStandardPaths>
#ifdef Q_OS_WIN
#include <QAudioOutput>
#include <QMediaPlayer>
#endif
#include <QStatusBar>
#include <QTimer>
#include <QTemporaryFile>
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
        // Re-sync after KWin/XWayland finishes reparenting and initial swapchain creation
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
    connect(m_session, &SessionController::sessionWarning, this, [this](const QString& warning) {
        statusBar()->showMessage(warning, 10000);
    });
    connect(m_session, &SessionController::sessionError,
            this, &MainWindow::onSessionError);
    connect(m_windowHost, &WindowHost::hostShortcutTriggered,
            this, &MainWindow::onHostShortcutTriggered);
    connect(m_gameHost, &AspectRatioHost::embeddedGeometryUpdated,
            m_windowHost, &WindowHost::syncGeometry);

    updateActionStates();
    updateWindowTitle();

    if (m_settings.defaultScale >= 1 && m_settings.defaultScale <= 8) {
        applyScaleMultiplier(m_settings.defaultScale);
    } else {
        // Automatic: prefer 5x (1200x800) if it fits comfortably on screen; otherwise 3x (720x480)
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
        tr("Use File → Open ROM (Ctrl+O) or drag and drop a .gba file onto this window."),
        m_emptyPage);
    hintLabel->setAlignment(Qt::AlignCenter);

    auto* openBtn = new QPushButton(tr("Open ROM..."), m_emptyPage);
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
        if (m_session->state() != SessionState::Running && m_session->state() != SessionState::Paused) {
            return;
        }
        auto focusIfIdle = [this]() {
            if ((m_session->state() == SessionState::Running || m_session->state() == SessionState::Paused)
                && QApplication::activePopupWidget() == nullptr
                && QApplication::activeModalWidget() == nullptr) {
                m_session->focusGame();
            }
        };
        // Defer past QMenu::aboutToHide so Qt finishes dismissing the popup before restoring native focus
        QTimer::singleShot(0, this, focusIfIdle);
        QTimer::singleShot(60, this, focusIfIdle);
    };

    // File
    QMenu* fileMenu = menuBar()->addMenu(tr("&File"));
    connect(fileMenu, &QMenu::aboutToHide, this, restoreGameFocus);

    m_actionOpenRom = fileMenu->addAction(tr("Open &ROM..."), this, &MainWindow::openRomDialog);
    m_actionOpenRom->setShortcut(QKeySequence::Open);

    m_recentMenu = fileMenu->addMenu(tr("Open &Recent"));

    m_actionCloseGame = fileMenu->addAction(tr("&Close Game"), this, &MainWindow::closeCurrentGame);
    m_actionCloseGame->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_W));
    m_actionCloseGame->setShortcutContext(Qt::ApplicationShortcut);
    addAction(m_actionCloseGame);

    fileMenu->addSeparator();
    QAction* quitAction = fileMenu->addAction(tr("&Exit"), this, &QWidget::close);
    quitAction->setShortcut(QKeySequence::Quit);
    quitAction->setShortcutContext(Qt::ApplicationShortcut);
    addAction(quitAction);

    // Emulation
    QMenu* emuMenu = menuBar()->addMenu(tr("&Emulation"));
    connect(emuMenu, &QMenu::aboutToHide, this, restoreGameFocus);

    m_actionPause = emuMenu->addAction(tr("&Pause / Resume"), this, &MainWindow::togglePause);
    m_actionPause->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_P));
    m_actionPause->setShortcutContext(Qt::ApplicationShortcut);
    addAction(m_actionPause);

    m_actionReset = emuMenu->addAction(tr("&Reset"), this, &MainWindow::resetGame);
    m_actionReset->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_R));
    m_actionReset->setShortcutContext(Qt::ApplicationShortcut);
    addAction(m_actionReset);

    emuMenu->addSeparator();
    m_actionFastForward = emuMenu->addAction(
        tr("Toggle &Fast-Forward"), this, &MainWindow::toggleFastForward);
    emuMenu->addAction(
        tr("Configure &Speed..."), this,
        [this]() { openSettingsDialog(SettingsDialog::TabSpeed); });

    // Audio/Video
    QMenu* avMenu = menuBar()->addMenu(tr("Audio/&Video"));
    connect(avMenu, &QMenu::aboutToHide, this, restoreGameFocus);

    QMenu* scaleMenu = avMenu->addMenu(tr("Window Scale"));
    for (int scale = 1; scale <= 8; ++scale) {
        const QString label = QStringLiteral("%1× (%2 × %3)")
                                  .arg(scale)
                                  .arg(240 * scale)
                                  .arg(160 * scale);
        scaleMenu->addAction(label, this, [this, scale]() { applyScaleMultiplier(scale); });
    }

    m_actionFullscreen = avMenu->addAction(
        tr("&Fullscreen"), this, &MainWindow::toggleFullscreenMode);
    m_actionFullscreen->setShortcut(QKeySequence(Qt::Key_F11));
    m_actionFullscreen->setShortcutContext(Qt::ApplicationShortcut);
    m_actionFullscreen->setCheckable(true);
    // Register on MainWindow so it remains active even when the menu bar is hidden in fullscreen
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
    m_actionMute = avMenu->addAction(tr("&Mute"), this, &MainWindow::applyGameAudio);
    m_actionMute->setObjectName(QStringLiteral("muteGame"));
    m_actionMute->setCheckable(true);
    m_actionMute->setChecked(m_settings.muteAudioOnStart);

    auto* volumeAction = new QWidgetAction(avMenu);
    auto* volumeRow = new QWidget(avMenu);
    auto* volumeLayout = new QHBoxLayout(volumeRow);
    volumeLayout->setContentsMargins(12, 4, 12, 6);
    m_gameVolume = addGameVolumeControl(volumeLayout, m_settings.gameVolume, tr("Game volume"));
    volumeAction->setDefaultWidget(volumeRow);
    avMenu->addAction(volumeAction);
    connect(m_gameVolume, &QSlider::valueChanged, this, [this](int value) {
        if (value == m_settings.gameVolume) return;
        m_settings.gameVolume = value;
        m_volumeDirty = true;
        applyGameAudio();
    });
    // Persist only once after dragging, including keyboard and wheel adjustments.
    connect(avMenu, &QMenu::aboutToHide, this, [this]() {
        if (m_volumeDirty) {
            QString error;
            if (m_settings.save({}, &error)) {
                m_volumeDirty = false;
            } else {
                statusBar()->showMessage(error, 10000);
            }
        }
    });

    m_actionShowFps = avMenu->addAction(
        tr("Show In-Game &FPS Counter"), this, [this](bool checked) {
            m_settings.showFpsCounter = checked;
            QString error;
            if (!m_settings.save({}, &error)) {
                m_settings.showFpsCounter = !checked;
                m_actionShowFps->setChecked(!checked);
                statusBar()->showMessage(error, 10000);
                return;
            }
            if (m_session->state() == SessionState::Running || m_session->state() == SessionState::Paused) {
                m_session->toggleFpsCounter();
            }
        });
    m_actionShowFps->setObjectName(QStringLiteral("showFpsCounter"));
    m_actionShowFps->setCheckable(true);
    m_actionShowFps->setChecked(m_settings.showFpsCounter);

    avMenu->addSeparator();
    QMenu* driverMenu = avMenu->addMenu(tr("Video Driver (next session)"));
    m_videoDriverGroup = new QActionGroup(this);
    m_videoDriverGroup->setExclusive(true);

    QStringList drivers = VideoDrivers::available();
    drivers.prepend(QStringLiteral("auto"));
    for (const QString& drv : std::as_const(drivers)) {
        QAction* act = driverMenu->addAction(VideoDrivers::label(drv));
        act->setData(drv);
        act->setCheckable(true);
        act->setChecked(drv == m_settings.videoDriver);
        m_videoDriverGroup->addAction(act);
        connect(act, &QAction::triggered, this, [this, drv]() {
            const auto previous = m_settings.videoDriver;
            m_settings.videoDriver = drv;
            QString error;
            if (!m_settings.save({}, &error)) {
                m_settings.videoDriver = previous;
                for (auto* action : m_videoDriverGroup->actions()) {
                    if (action->data().toString() == previous) action->setChecked(true);
                }
                statusBar()->showMessage(error, 10000);
            }
        });
    }

    // Tools (mGBA-style)
    QMenu* toolsMenu = menuBar()->addMenu(tr("&Tools"));
    connect(toolsMenu, &QMenu::aboutToHide, this, restoreGameFocus);

    QAction* settingsAction = toolsMenu->addAction(
        tr("&Settings..."), this,
        [this]() { openSettingsDialog(SettingsDialog::TabRetroAchievements); });
    settingsAction->setShortcut(QKeySequence::Preferences);

    // Achievements
    QMenu* achMenu = menuBar()->addMenu(tr("&Achievements"));
    connect(achMenu, &QMenu::aboutToHide, this, restoreGameFocus);

    m_actionShowAchievements = achMenu->addAction(
        tr("&View Game Achievements & Subsets..."),
        this, &MainWindow::openAchievementsDialog);
    m_actionShowAchievements->setShortcut(QKeySequence(Qt::Key_F2));
    m_actionShowAchievements->setShortcutContext(Qt::ApplicationShortcut);
    addAction(m_actionShowAchievements);

    achMenu->addAction(
        tr("&Configure RetroAchievements Account..."), this,
        [this]() { openSettingsDialog(SettingsDialog::TabRetroAchievements); });
    achMenu->addSeparator();
    m_actionAchievementSound = achMenu->addAction(tr("Play sound when an achievement is unlocked"));
    m_actionAchievementSound->setObjectName(QStringLiteral("achievementSound"));
    m_actionAchievementSound->setCheckable(true);
    m_actionAchievementSound->setChecked(m_settings.achievementSound);
    connect(m_actionAchievementSound, &QAction::triggered, this, [this](bool enabled) {
        m_settings.achievementSound = enabled;
        QString error;
        if (!m_settings.save({}, &error)) {
            m_settings.achievementSound = !enabled;
            m_actionAchievementSound->setChecked(!enabled);
            statusBar()->showMessage(error, 10000);
        }
    });
    achMenu->addSeparator();

    m_actionRetroArchMenu = achMenu->addAction(
        tr("Open Internal RetroArch Menu"),
        this, &MainWindow::openRetroArchMenu);
    m_actionRetroArchMenu->setShortcut(QKeySequence(Qt::Key_F1));

    // Help
    QMenu* helpMenu = menuBar()->addMenu(tr("&Help"));
    connect(helpMenu, &QMenu::aboutToHide, this, restoreGameFocus);

    helpMenu->addAction(tr("Session &Diagnostics..."), this, &MainWindow::showDiagnosticsDialog);
    helpMenu->addAction(tr("&About rGBA"), this, &MainWindow::showAboutDialog);
}

RetroArchSessionConfig MainWindow::buildSessionConfig(const QString& romPath) const {
    RetroArchSessionConfig cfg;
    cfg.retroArchBinary = m_settings.retroArchBinary;
    cfg.corePath = m_settings.mgbaCorePath;
    cfg.romPath = romPath;
    cfg.sessionDir = AppPaths::isolatedRetroArchDir();
    cfg.biosFile = m_settings.biosFile;
    cfg.savesDir = m_settings.effectiveSavesDir();
    cfg.joypadAutoconfigDir = AppPaths::findJoypadAutoconfigDir();
    cfg.videoDriver = m_settings.videoDriver;
    cfg.udpPort = UdpCommandClient::pickAvailablePort();
    cfg.retroArchLanguage = JsonTranslator::retroArchLanguageCode(m_settings.effectiveLanguage());
    cfg.muteAudio = m_actionMute->isChecked();
    cfg.gameVolume = m_settings.gameVolume;
    cfg.showFpsCounter = m_settings.showFpsCounter;
    cfg.enableCheevos = m_settings.enableCheevos;
    cfg.hardcoreMode = m_settings.hardcoreMode;
    cfg.cheevosUsername = m_settings.cheevosUsername;
    cfg.cheevosToken = m_settings.cheevosToken;

    bool matchedBiosException = false;
    cfg.mgbaSkipBios = m_settings.shouldSkipBiosForRom(romPath, &matchedBiosException);
    cfg.biosExceptionApplied = matchedBiosException;
    // Per-game exceptions (e.g. Professor Oak Challenge) require mgba_use_bios=ON + mgba_skip_bios=ON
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
            QAction* emptyAct = m_recentMenu->addAction(tr("(No recent games)"));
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
            m_recentMenu->addAction(tr("Clear list"), this, [this]() {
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
            auto* header = new QLabel(tr("Recent:"), m_emptyPage);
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
        QMessageBox::warning(this, tr("Invalid ROM — rGBA"), validationErr);
        return;
    }

    bool hasRetroArch = !m_settings.retroArchBinary.isEmpty()
                        && QFileInfo(m_settings.retroArchBinary).isFile();
    bool hasCore = !m_settings.mgbaCorePath.isEmpty()
                   && QFileInfo(m_settings.mgbaCorePath).isFile();

    // Auto-redetect if the user just installed RetroArch or the mGBA core in a default location
    if (!hasRetroArch || !hasCore) {
        bool updatedPaths = false;
        if (!hasRetroArch) {
            const QString detectedRa = AppPaths::findRetroArchBinary();
            if (!detectedRa.isEmpty()) {
                m_settings.retroArchBinary = detectedRa;
                hasRetroArch = true;
                updatedPaths = true;
            }
        }
        if (!hasCore) {
            const QString detectedCore = AppPaths::findMgbaCore();
            if (!detectedCore.isEmpty()) {
                m_settings.mgbaCorePath = detectedCore;
                hasCore = true;
                updatedPaths = true;
            }
        }
        if (updatedPaths) {
            m_settings.save();
        }
    }

    if (!hasRetroArch || !hasCore) {
        QStringList missing;
        if (!hasRetroArch) {
            missing.append(QStringLiteral("• RetroArch"));
        }
        if (!hasCore) {
            missing.append(tr("• mGBA Libretro core (mgba_libretro)"));
        }

        QMessageBox box(this);
        box.setIcon(QMessageBox::Information);
        box.setWindowTitle(tr("Engine setup required — rGBA"));
        box.setText(
            tr("rGBA could not find the following required component(s):\n\n%1\n\n"
               "How to set up:\n"
               "1. Download and install the official RetroArch from retroarch.com.\n"
               "2. Open RetroArch, go to Online Updater → Core Downloader, and install "
               "\"Nintendo - Game Boy Advance (mGBA)\".\n"
               "3. Restart rGBA after finishing (or select the paths manually in Settings → Paths & BIOS).")
                .arg(missing.join(QLatin1Char('\n'))));

        QPushButton* downloadBtn = box.addButton(tr("Download RetroArch..."), QMessageBox::ActionRole);
        QPushButton* settingsBtn = box.addButton(tr("Open Settings..."), QMessageBox::AcceptRole);
        box.addButton(tr("Close"), QMessageBox::RejectRole);
        box.setDefaultButton(downloadBtn);
        box.exec();

        if (box.clickedButton() == downloadBtn) {
            QDesktopServices::openUrl(QUrl(QStringLiteral("https://www.retroarch.com/?page=platforms")));
        } else if (box.clickedButton() == settingsBtn) {
            openSettingsDialog(SettingsDialog::TabPathsAndBios);
        }
        return;
    }

    const bool active = (m_session->state() != SessionState::Idle
                         && m_session->state() != SessionState::Error);
    if (active) {
        const auto reply = QMessageBox::question(
            this,
            tr("Switch game"),
            tr("A game is currently running. Close the current session and open \"%1\"?")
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

    auto cfg = buildSessionConfig(romPath);
    if (active) {
        // Switching ROMs starts a new game, independent of the previous game's mute toggle.
        cfg.muteAudio = m_settings.muteAudioOnStart;
        m_session->restartSession(cfg, m_gameHost);
    } else {
        m_session->startSession(cfg, m_gameHost);
    }
}

void MainWindow::openRomDialog() {
    const QString romPath = QFileDialog::getOpenFileName(
        this,
        tr("Open Game Boy Advance ROM"),
        m_lastRomDir,
        tr("GBA ROMs (*.gba *.zip *.7z);;All files (*)"));

    if (romPath.isEmpty()) {
        return;
    }

    openRomPath(romPath);
}

void MainWindow::closeCurrentGame() {
    const SessionState state = m_session->state();
    if (state == SessionState::Idle || state == SessionState::Error || state == SessionState::Stopping) {
        return;
    }
    if (state == SessionState::Running || state == SessionState::Paused) {
        const auto reply = QMessageBox::question(
            this,
            tr("Close game"),
            tr("Close the current game? Unsaved in-game progress will be lost."));
        if (reply != QMessageBox::Yes) {
            m_session->focusGame();
            return;
        }
    }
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
        tr("Reset game"),
        tr("Reset the current game? Unsaved in-game progress will be lost."));
    if (reply == QMessageBox::Yes) {
        m_session->resetGame();
    }
    m_session->focusGame();
}

void MainWindow::applyGameAudio() {
    m_session->setGameAudio(m_settings.gameVolume, m_actionMute->isChecked());
}

void MainWindow::playAchievementSound() {
    const QString path = AppPaths::findAchievementSound(m_settings.retroArchBinary);
    const auto fallback = [this]() {
        QApplication::beep();
        statusBar()->showMessage(tr("Unlock sound unavailable. Using the system alert."), 6000);
    };
    const bool bundled = path.startsWith(QStringLiteral(":/"));
#ifdef Q_OS_WIN
    auto* player = new QMediaPlayer(this);
    player->setAudioOutput(new QAudioOutput(player));
    connect(player, &QMediaPlayer::errorOccurred, this, [player, fallback]() {
        player->deleteLater();
        fallback();
    });
    connect(player, &QMediaPlayer::mediaStatusChanged, player, [player](QMediaPlayer::MediaStatus status) {
        if (status == QMediaPlayer::EndOfMedia) {
            player->deleteLater();
        }
    });
    player->setSource(bundled ? QUrl(QStringLiteral("qrc") + path) : QUrl::fromLocalFile(path));
    player->play();
#else
    QString program = QStandardPaths::findExecutable(QStringLiteral("pw-play"));
    if (program.isEmpty()) {
        program = QStandardPaths::findExecutable(QStringLiteral("paplay"));
    }
    if (program.isEmpty()) {
        fallback();
        return;
    }
    auto* player = new QProcess(this);
    connect(player, &QProcess::errorOccurred, this, [player, fallback](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            player->deleteLater();
            fallback();
        }
    });
    connect(player, &QProcess::finished, this, [player, fallback](int code, QProcess::ExitStatus status) {
        player->deleteLater();
        if (code != 0 || status == QProcess::CrashExit) {
            fallback();
        }
    });
    // External players need a filesystem path until playback finishes.
    QString playbackPath = path;
    if (bundled) {
        auto* file = QTemporaryFile::createNativeFile(path);
        if (!file) {
            player->deleteLater();
            fallback();
            return;
        }
        file->setParent(player);
        playbackPath = file->fileName();
        file->close();
    }
    player->start(program, {playbackPath});
#endif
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
            tr("RetroAchievements account not configured"),
            tr("Connect your RetroAchievements account to view achievements and subsets.\n\n"
               "Open account settings now?"));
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
    connect(&dialog, &SettingsDialog::testUnlockSoundRequested, this, &MainWindow::playAchievementSound);
    const auto updateActiveDriver = [this, &dialog](SessionState state) {
        const bool active = state == SessionState::Running || state == SessionState::Paused;
        dialog.setActiveVideo(active ? m_session->activeConfig().videoDriver : QString(),
                              active && m_session->activeConfig().shouldUseExternalFpsLimiter()
                                  ? m_session->activeConfig().targetBaseFps : 0);
    };
    connect(m_session, &SessionController::stateChanged, &dialog, updateActiveDriver);
    updateActiveDriver(m_session->state());
    if (dialog.exec() != QDialog::Accepted) {
        m_session->focusGame();
        return;
    }

    const auto updated = dialog.resultSettings();
    QString saveError;
    if (!updated.save(QString(), &saveError)) {
        QMessageBox::warning(this, tr("Error saving settings"), saveError);
        return;
    }

    m_settings = updated;
    m_volumeDirty = false;
    m_gameVolume->setValue(updated.gameVolume);
    m_actionAchievementSound->setChecked(updated.achievementSound);
    if (previous.gameVolume != updated.gameVolume) {
        applyGameAudio();
    }
    if (previous.cheevosUsername != updated.cheevosUsername || previous.cheevosToken != updated.cheevosToken) {
        delete m_achievementsDialog.data();
    }

    if (!m_settings.romDir.isEmpty()) {
        m_lastRomDir = m_settings.romDir;
    }

    for (QAction* act : m_videoDriverGroup->actions()) {
        if (act->data().toString() == m_settings.videoDriver) {
            act->setChecked(true);
            break;
        }
    }

    const bool languageChanged = (m_settings.effectiveLanguage() != previous.effectiveLanguage());
    if (languageChanged) {
        QMessageBox::information(
            this,
            tr("Language changed"),
            tr("Restart rGBA to apply the new interface language across all menus and windows."));
    }

    const bool gameActive = (m_session->state() == SessionState::Running
                             || m_session->state() == SessionState::Paused);
    if (!gameActive && previous.muteAudioOnStart != updated.muteAudioOnStart) {
        m_actionMute->setChecked(m_settings.muteAudioOnStart);
    }
    m_actionShowFps->setChecked(m_settings.showFpsCounter);

    if (gameActive) {
        // 1) Apply live without restarting: FPS counter and target FPS when already in custom speed mode
        if (m_settings.showFpsCounter != previous.showFpsCounter) {
            m_session->toggleFpsCounter();
        }
        if (previous.useCustomBaseFps && m_settings.useCustomBaseFps
            && m_settings.targetBaseFps != previous.targetBaseFps) {
            if (m_session->updateLiveTargetFps(m_settings.targetBaseFps)) {
                updateSessionStatus();
            }
        }

        // 2) Detect changes that RetroArch only reads on startup
        const bool inputsChanged = (m_settings.input.bindings != previous.input.bindings)
                                   || (m_settings.input.gamepadEnabled != previous.input.gamepadEnabled)
                                   || (m_settings.input.gamepadIndex != previous.input.gamepadIndex);
        const bool speedModeChanged = (m_settings.useCustomBaseFps != previous.useCustomBaseFps)
                                      || (m_settings.fastForwardLimitFps != previous.fastForwardLimitFps);
        const bool engineOrAccountChanged = (m_settings.videoDriver != previous.videoDriver)
                                            || (m_settings.biosFile != previous.biosFile)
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
                tr("Reopen session to apply settings"),
                tr("Some changes (such as controls, speed mode, BIOS, or video driver) "
                   "only take effect after restarting RetroArch.\n\n"
                   "Reopen the current game now? (Make sure you saved in-game first.)"));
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
    dialog.setWindowTitle(tr("Diagnostics — rGBA"));
    dialog.resize(680, 440);

    auto* layout = new QVBoxLayout(&dialog);

    QString summary;
    summary += tr("Qt: %1 (platform: %2)\n")
                   .arg(QString::fromLatin1(qVersion()), QGuiApplication::platformName());
    summary += tr("Language (config / effective): %1 / %2\n")
                   .arg(m_settings.language, m_settings.effectiveLanguage());
    summary += tr("WindowHost: %1\n").arg(m_windowHost->backendName());
    summary += tr("RetroArch: %1\n")
                   .arg(m_settings.retroArchBinary.isEmpty() ? tr("(not found)")
                                                             : m_settings.retroArchBinary);
    summary += tr("mGBA core: %1\n")
                   .arg(m_settings.mgbaCorePath.isEmpty() ? tr("(not found)")
                                                          : m_settings.mgbaCorePath);
    summary += tr("Video driver (config / effective): %1 / %2\n")
                   .arg(VideoDrivers::label(m_settings.videoDriver),
                        m_session->state() == SessionState::Idle || m_session->state() == SessionState::Error
                            ? QStringLiteral("—") : VideoDrivers::label(m_session->activeConfig().videoDriver));
    const auto& active = m_session->activeConfig();
    summary += tr("Base speed: %1\n")
                   .arg(active.shouldUseExternalFpsLimiter()
                            ? tr("%1 FPS (~%2%)")
                                  .arg(active.targetBaseFps)
                                  .arg(qRound((static_cast<double>(active.targetBaseFps) / 59.7275) * 100.0))
                            : tr("1× native (~59.73 FPS)"));
    summary += tr("Built-in FPS limiter: %1\n")
                   .arg(AppPaths::findFpsLimiterLibrary().isEmpty() ? tr("(not found)")
                                                                    : AppPaths::findFpsLimiterLibrary());
    summary += tr("Controller autoconfig: %1\n")
                   .arg(AppPaths::findJoypadAutoconfigDir().isEmpty() ? tr("(not found)")
                                                                      : AppPaths::findJoypadAutoconfigDir());
    summary += tr("Local UDP port (127.0.0.1): %1\n").arg(m_session->activeConfig().udpPort);
    summary += tr("Effective saves directory: %1\n").arg(m_settings.effectiveSavesDir());
    if (!m_session->lastBackupPath().isEmpty()) {
        summary += tr("Latest save backup: %1\n").arg(m_session->lastBackupPath());
    }
    summary += tr("GBA BIOS file: %1\n")
                   .arg(m_settings.biosFile.isEmpty() ? tr("(built-in HLE)")
                                                      : m_settings.biosFile);
    summary += tr("mGBA BIOS (use / skip): %1 / %2%3\n")
                   .arg(m_session->activeConfig().mgbaUseBios ? QStringLiteral("ON") : QStringLiteral("OFF"),
                        m_session->activeConfig().mgbaSkipBios ? QStringLiteral("ON") : QStringLiteral("OFF"),
                        m_session->activeConfig().biosExceptionApplied
                            ? tr(" (per-game exception applied)")
                            : QString());
    summary += tr("RetroAchievements account: %1\n")
                   .arg(m_settings.hasCheevosCredentials() ? m_settings.cheevosUsername
                                                           : tr("(not configured)"));
    summary += tr("Session state: %1\n").arg(sessionStateLabel(m_session->state()));
    summary += tr("RetroAchievements state: %1\n")
                   .arg(cheevosStateLabel(m_session->cheevosState()));

    if (!m_session->recentSanitizedLogs().isEmpty()) {
        summary += tr("\n--- Recent sanitized logs ---\n");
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
    m_session->focusGame();
}

void MainWindow::showAboutDialog() {
    QMessageBox::about(
        this,
        tr("About rGBA"),
        tr("rGBA %1\n\n"
           "mGBA-inspired Qt 6 desktop frontend for Game Boy Advance using official "
           "RetroArch + mGBA core with RetroAchievements Hardcore support.").arg(QCoreApplication::applicationVersion()));
    m_session->focusGame();
}

void MainWindow::updateSessionStatus() {
    const auto state = m_session->state();
    QString text = sessionStateLabel(state);
    if (state == SessionState::Running || state == SessionState::Paused) {
        const auto& cfg = m_session->activeConfig();
        text += QStringLiteral(" · ") + VideoDrivers::label(cfg.videoDriver);
        if (cfg.shouldUseExternalFpsLimiter()) {
            text += tr(" · Target %1 FPS").arg(cfg.targetBaseFps);
        }
    }
    m_statusLabel->setText(text);
    m_statusLabel->setToolTip(text);
}

void MainWindow::onSessionStateChanged(SessionState state) {
    if (state == SessionState::Starting) {
        m_actionMute->setChecked(m_session->activeConfig().muteAudio);
    } else if (state == SessionState::Running) {
        // Preferences can change while RetroArch is starting.
        const auto& config = m_session->activeConfig();
        if (config.gameVolume != m_settings.gameVolume) applyGameAudio();
        if (config.showFpsCounter != m_settings.showFpsCounter) m_session->toggleFpsCounter();
    } else if (state == SessionState::Idle || state == SessionState::Error) {
        m_actionMute->setChecked(m_settings.muteAudioOnStart);
    }
    updateSessionStatus();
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
    if (m_settings.achievementSound && (m_session->state() == SessionState::Running
                                        || m_session->state() == SessionState::Paused)) {
        playAchievementSound();
    }
    // Account changes can be saved while the previous RetroArch session keeps running.
    const auto& active = m_session->activeConfig();
    if (m_achievementsDialog && active.cheevosUsername == m_settings.cheevosUsername
        && active.cheevosToken == m_settings.cheevosToken) {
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
    m_session->focusGame();
}

void MainWindow::onGameWidgetCleared() {
    if (m_achievementsDialog) {
        m_achievementsDialog->setSessionContext(m_settings.cheevosUsername, m_settings.cheevosToken,
                                                {}, 0, {}, CheevosState::Unknown);
    }
    m_gameHost->clearEmbeddedWidget();
    m_stack->setCurrentWidget(m_emptyPage);
    m_detectedGameTitle.clear();
    m_achievementSummary.clear();
    m_cheevosLabel->clear();
    updateWindowTitle();
}

void MainWindow::onSessionError(const QString& message) {
    QMessageBox::warning(this, tr("Session error — rGBA"), message);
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
    m_actionMute->setEnabled(!busy);
    m_gameVolume->setEnabled(!busy);
    m_actionCloseGame->setEnabled(active || st == SessionState::Starting);
    m_actionPause->setEnabled(active);
    m_actionReset->setEnabled(active);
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
            // Safety fallback in case the child process hangs on shutdown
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

void MainWindow::moveEvent(QMoveEvent* event) {
    // Under XWayland/KWin, dragging the title bar does not dismiss open QMenu popups automatically.
    if (QWidget* popup = QApplication::activePopupWidget()) {
        popup->close();
    }
    QMainWindow::moveEvent(event);
}

void MainWindow::resizeEvent(QResizeEvent* event) {
    if (QWidget* popup = QApplication::activePopupWidget()) {
        popup->close();
    }
    QMainWindow::resizeEvent(event);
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
