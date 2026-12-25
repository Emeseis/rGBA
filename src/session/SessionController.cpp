#include "session/SessionController.hpp"

#include "config/AppPaths.hpp"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QWidget>
#include <QRegularExpression>
#include <QSaveFile>

namespace rgba {

namespace {

class QProcessSessionProcess final : public ISessionProcess {
public:
    explicit QProcessSessionProcess(QObject* parent = nullptr)
        : ISessionProcess(parent), m_proc(this) {
        m_proc.setProcessChannelMode(QProcess::MergedChannels);
#if defined(Q_OS_WIN)
        // Prevent RetroArch from flashing a black console window on Windows (CREATE_NO_WINDOW = 0x08000000).
        m_proc.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) {
            constexpr unsigned long kWinCreateNoWindow = 0x08000000UL;
            args->flags |= kWinCreateNoWindow;
        });
        m_logPollTimer.setInterval(100);
        connect(&m_logPollTimer, &QTimer::timeout, this, [this]() { pollLogFile(); });
#endif
        connect(&m_proc, &QProcess::readyReadStandardOutput, this, [this]() {
            m_buffer.append(m_proc.readAllStandardOutput());
            int newlineIndex = -1;
            while ((newlineIndex = m_buffer.indexOf('\n')) != -1) {
                const QByteArray rawLine = m_buffer.left(newlineIndex);
                m_buffer.remove(0, newlineIndex + 1);
                emit outputLine(QString::fromUtf8(rawLine).trimmed());
            }
        });
        connect(&m_proc, &QProcess::finished, this,
                [this](int exitCode, QProcess::ExitStatus status) {
#if defined(Q_OS_WIN)
                    m_logPollTimer.stop();
                    pollLogFile();
                    if (!m_logFileRemainder.isEmpty()) {
                        emit outputLine(QString::fromUtf8(m_logFileRemainder).trimmed());
                        m_logFileRemainder.clear();
                    }
#endif
                    if (!m_buffer.isEmpty()) {
                        emit outputLine(QString::fromUtf8(m_buffer).trimmed());
                        m_buffer.clear();
                    }
                    emit finished(exitCode, status);
                });
    }

    bool start(const QString& program,
               const QStringList& args,
               const QProcessEnvironment& env) override {
        m_buffer.clear();
#if defined(Q_OS_WIN)
        m_logPollTimer.stop();
        m_logFilePath.clear();
        m_logFileOffset = 0;
        m_logFileRemainder.clear();
        const int logIdx = args.indexOf(QStringLiteral("--log-file"));
        if (logIdx >= 0 && logIdx + 1 < args.size()) {
            m_logFilePath = args.at(logIdx + 1);
            if (QFile::exists(m_logFilePath)) {
                QFile::remove(m_logFilePath);
            }
        }
        // Run from RetroArch's install folder so side-by-side DLLs are always resolved on Windows.
        const QString workDir = QFileInfo(program).absolutePath();
        if (!workDir.isEmpty()) {
            m_proc.setWorkingDirectory(workDir);
        }
#endif
        m_proc.setProcessEnvironment(env);
        m_proc.start(program, args);
        const bool started = m_proc.waitForStarted(5000);
#if defined(Q_OS_WIN)
        if (started && !m_logFilePath.isEmpty()) {
            m_logPollTimer.start();
        }
#endif
        return started;
    }

    bool isRunning() const override {
        return m_proc.state() != QProcess::NotRunning;
    }

    qint64 processId() const override {
        return m_proc.processId();
    }

    void terminateProcess() override {
        if (m_proc.state() != QProcess::NotRunning) {
            m_proc.terminate();
        }
    }

    void killProcess() override {
        if (m_proc.state() != QProcess::NotRunning) {
            m_proc.kill();
        }
    }

    bool waitForFinished(int msecs) override {
        if (m_proc.state() == QProcess::NotRunning) {
            return true;
        }
        return m_proc.waitForFinished(msecs);
    }

    QString errorString() const override {
        return m_proc.errorString();
    }

private:
#if defined(Q_OS_WIN)
    void pollLogFile() {
        if (m_logFilePath.isEmpty()) {
            return;
        }
        QFile file(m_logFilePath);
        if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
            return;
        }
        if (file.size() < m_logFileOffset) {
            m_logFileOffset = 0;
        }
        if (!file.seek(m_logFileOffset)) {
            return;
        }
        const QByteArray chunk = file.readAll();
        if (chunk.isEmpty()) {
            return;
        }
        m_logFileOffset += chunk.size();
        m_logFileRemainder.append(chunk);

        int newlineIndex = -1;
        while ((newlineIndex = m_logFileRemainder.indexOf('\n')) != -1) {
            const QByteArray rawLine = m_logFileRemainder.left(newlineIndex);
            m_logFileRemainder.remove(0, newlineIndex + 1);
            const QString line = QString::fromUtf8(rawLine).trimmed();
            if (!line.isEmpty()) {
                emit outputLine(line);
            }
        }
    }

    QTimer m_logPollTimer;
    QString m_logFilePath;
    qint64 m_logFileOffset = 0;
    QByteArray m_logFileRemainder;
#endif
    QProcess m_proc;
    QByteArray m_buffer;
};

} // namespace

SessionController::SessionController(WindowHost* windowHost,
                                     std::unique_ptr<ISessionProcess> process,
                                     QObject* parent)
    : QObject(parent),
      m_windowHost(windowHost),
      m_process(process ? std::move(process) : std::make_unique<QProcessSessionProcess>(this)),
      m_udpClient(this),
      m_stopTimer(this) {
    // RetroArch treats volume commands as button presses. Leave a release frame between them.
    m_volumeTimer.setInterval(50);
    connect(&m_volumeTimer, &QTimer::timeout, this, &SessionController::adjustGameAudio);
    m_stopTimer.setSingleShot(true);
    m_stopTimer.setInterval(4000);
    m_killTimer.setSingleShot(true);
    m_killTimer.setInterval(1500);
    connect(&m_killTimer, &QTimer::timeout, this, [this]() {
        if (m_process->isRunning()) {
            m_process->killProcess();
        }
    });

    connect(&m_stopTimer, &QTimer::timeout, this, &SessionController::onStopTimeout);

    connect(m_windowHost, &WindowHost::windowEmbedded,
            this, &SessionController::onWindowEmbedded);
    connect(m_windowHost, &WindowHost::windowLost,
            this, &SessionController::onWindowLost);
    connect(m_windowHost, &WindowHost::attachFailed,
            this, &SessionController::onAttachFailed);

    connect(m_process.get(), &ISessionProcess::outputLine,
            this, &SessionController::onProcessOutput);
    connect(m_process.get(), &ISessionProcess::finished,
            this, &SessionController::onProcessFinished);
}

SessionController::~SessionController() {
    m_stopTimer.stop();
    m_killTimer.stop();
    if (m_windowHost != nullptr) {
        m_windowHost->disconnect(this);
        m_windowHost->detach();
    }
    if (m_process != nullptr) {
        m_process->disconnect(this);
        if (m_process->isRunning()) {
            m_udpClient.quitRetroArch();
            if (!m_process->waitForFinished(2000)) {
                m_process->terminateProcess();
                if (!m_process->waitForFinished(1500)) {
                    m_process->killProcess();
                    m_process->waitForFinished(1000);
                }
            }
        }
    }
    releaseSessionResources();
}

bool SessionController::startSession(const RetroArchSessionConfig& config, QWidget* hostParent) {
    if (m_state == SessionState::Error && m_sessionDir) {
        restartSession(config, hostParent);
        return true;
    }
    if (m_process->isRunning() || (m_state != SessionState::Idle && m_state != SessionState::Error)) {
        emit sessionError(tr("Close the current session before opening another ROM."));
        return false;
    }

    QString errorReason;
    if (!AppPaths::isValidRomFile(config.romPath, &errorReason)) {
        failSession(errorReason);
        return false;
    }

    if (config.retroArchBinary.isEmpty() || !QFileInfo::exists(config.retroArchBinary)) {
        failSession(tr("RetroArch executable not found: %1").arg(config.retroArchBinary));
        return false;
    }

    if (config.corePath.isEmpty() || !QFileInfo::exists(config.corePath)) {
        failSession(tr("mGBA Libretro core not found: %1").arg(config.corePath));
        return false;
    }

    m_activeConfig = config;
    if (m_activeConfig.udpPort == 0) {
        m_activeConfig.udpPort = UdpCommandClient::pickAvailablePort();
    }
    m_udpClient.setPort(m_activeConfig.udpPort);

    if (!acquireSaveLock(m_activeConfig, &errorReason)) {
        m_activeConfig.cheevosToken.clear();
        failSession(errorReason);
        return false;
    }

    const QDir root(config.sessionDir);
    if (config.sessionDir.isEmpty() || !root.mkpath(QStringLiteral("."))) {
        releaseSessionResources();
        failSession(tr("Could not create session directory: %1").arg(config.sessionDir));
        return false;
    }
    auto runtime = std::make_unique<QTemporaryDir>(root.absoluteFilePath(QStringLiteral("run-XXXXXX")));
    if (!runtime->isValid()) {
        releaseSessionResources();
        failSession(tr("Could not create session directory: %1").arg(runtime->errorString()));
        return false;
    }
    m_activeConfig.sessionDir = runtime->path();
    m_activeConfig.statesDir = QFileInfo(config.effectiveStatesDir()).absoluteFilePath();

    m_limiterPath = m_activeConfig.shouldUseExternalFpsLimiter() ? AppPaths::findFpsLimiterLibrary() : QString();
    if (m_activeConfig.shouldUseExternalFpsLimiter() && m_limiterPath.isEmpty()) {
        m_activeConfig.useCustomBaseFps = false;
        emit sessionWarning(tr("FPS limiter not found. Using native speed."));
    }

    m_sessionDir = std::move(runtime);
    m_hostParent = hostParent;
    m_triedDrivers.clear();
    m_remainingDrivers = VideoDrivers::attempts(config.videoDriver, m_activeConfig.shouldUseExternalFpsLimiter());
    return launchNextDriver();
}

bool SessionController::launchNextDriver() {
    const QString driver = m_remainingDrivers.takeFirst();
    const bool dropLimiter = m_activeConfig.shouldUseExternalFpsLimiter() && !VideoDrivers::supportsLimiter(driver);
    if (dropLimiter) {
        m_activeConfig.useCustomBaseFps = false;
        m_limiterPath.clear();
    }
    if (!m_triedDrivers.isEmpty()) {
        const QString message = dropLimiter
            ? tr("%1 failed. Trying %2 at native speed without custom FPS.")
            : tr("%1 failed. Trying %2.");
        emit sessionWarning(message.arg(VideoDrivers::label(m_triedDrivers.last()), VideoDrivers::label(driver)));
    }
    m_activeConfig.videoDriver = driver;
    m_videoInitFailed = false;
    QString errorReason;
    QString generatedConfigPath;
    if (!ConfigBuilder::writeSessionConfigFile(m_activeConfig, &generatedConfigPath, &errorReason)) {
        releaseSessionResources();
        failSession(errorReason);
        return false;
    }
    // Keep one lock, one backup and one runtime directory across attempts.
    if (m_triedDrivers.isEmpty()) {
        m_lastBackupPath.clear();
        createSaveBackupIfNeeded(m_activeConfig);
    }
    m_triedDrivers.append(driver);
    m_sentHalfDb = m_activeConfig.volumeHalfDb();
    m_sentMute = m_activeConfig.gameMuted();

    m_logParser.reset();
    m_lastError.clear();
    m_stopRequested = false;
    setState(SessionState::Starting);
    emit cheevosStateChanged(CheevosState::Unknown);

    const QDir sessionDir(m_activeConfig.sessionDir);
    m_liveTargetFpsPath = sessionDir.filePath(QStringLiteral("live_target_fps.txt"));
    writeLiveTargetFpsFile(m_activeConfig.shouldUseExternalFpsLimiter()
                               ? m_activeConfig.targetBaseFps
                               : 0);

    const QString& limiter = m_limiterPath;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
#if defined(Q_OS_LINUX)
    // Unset WAYLAND_DISPLAY to force RetroArch (OpenGL/Vulkan/SDL2) onto X11/XWayland for embedding.
    env.remove(QStringLiteral("WAYLAND_DISPLAY"));
    env.remove(QStringLiteral("WAYLAND_SOCKET"));
    env.insert(QStringLiteral("XDG_SESSION_TYPE"), QStringLiteral("x11"));
    env.insert(QStringLiteral("SDL_VIDEODRIVER"), QStringLiteral("x11"));
    env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("xcb"));

    // Load the GLX/EGL frame limiter only when custom base target FPS (>60) is enabled.
    if (!limiter.isEmpty()) {
        const QString existingPreload = env.value(QStringLiteral("LD_PRELOAD"));
        env.insert(QStringLiteral("LD_PRELOAD"),
                   existingPreload.isEmpty() ? limiter
                                             : (limiter + QLatin1Char(':') + existingPreload));
        env.insert(QStringLiteral("RGBA_TARGET_FPS_FILE"), m_liveTargetFpsPath);
        env.insert(QStringLiteral("RGBA_TARGET_FPS"), QString::number(m_activeConfig.targetBaseFps));
    }
#elif defined(Q_OS_WIN)
    // Load the official Vulkan explicit layer (zero DLL injection) when custom base target FPS (>60) is enabled.
    if (!limiter.isEmpty()) {
        const QString layerDir = QDir::toNativeSeparators(QFileInfo(limiter).absolutePath());
        const QString existingLayerPath = env.value(QStringLiteral("VK_LAYER_PATH"));
        env.insert(QStringLiteral("VK_LAYER_PATH"),
                   existingLayerPath.isEmpty() ? layerDir
                                               : (layerDir + QLatin1Char(';') + existingLayerPath));
        const QString existingLayers = env.value(QStringLiteral("VK_INSTANCE_LAYERS"));
        const QString ourLayer = QStringLiteral("VK_LAYER_RGBA_fps_limiter");
        env.insert(QStringLiteral("VK_INSTANCE_LAYERS"),
                   existingLayers.isEmpty() ? ourLayer
                                            : (ourLayer + QLatin1Char(';') + existingLayers));
        env.insert(QStringLiteral("RGBA_TARGET_FPS_FILE"),
                   QDir::toNativeSeparators(m_liveTargetFpsPath));
        env.insert(QStringLiteral("RGBA_TARGET_FPS"), QString::number(m_activeConfig.targetBaseFps));
    }
#endif

    const QStringList args = ConfigBuilder::buildLaunchArguments(m_activeConfig, generatedConfigPath);
    if (!m_process->start(m_activeConfig.retroArchBinary, args, env)) {
        if (m_process->isRunning()) {
            m_process->killProcess();
        } else {
            releaseSessionResources();
        }
        failSession(tr("Failed to start RetroArch: %1").arg(m_process->errorString()));
        return false;
    }

    const qint64 pid = m_process->processId();
    if (pid <= 0) {
        m_process->killProcess();
        failSession(tr("RetroArch started without a valid process ID."));
        return false;
    }

    m_windowHost->attachToProcess(pid, m_hostParent);
    return true;
}

void SessionController::restartSession(const RetroArchSessionConfig& config, QWidget* hostParent) {
    if (!m_sessionDir && (m_state == SessionState::Idle || m_state == SessionState::Error)) {
        startSession(config, hostParent);
        return;
    }
    m_pendingRestartConfig = config;
    m_pendingRestartParent = hostParent;
    stopSession();
}

void SessionController::stopSession() {
    if (m_state == SessionState::Idle) {
        return;
    }

    m_stopRequested = true;
    setState(SessionState::Stopping);

    if (m_windowHost) {
        m_windowHost->detach();
    }
    emit gameWidgetCleared();

    if (m_process && m_process->isRunning()) {
        // Request a clean shutdown via local UDP so RetroArch flushes .srm saves before exiting.
        m_udpClient.quitRetroArch();
        m_stopTimer.start();
    } else if (!m_sessionDir) {
        setState(SessionState::Idle);
    }
}

bool SessionController::togglePause() {
    if (m_state != SessionState::Running && m_state != SessionState::Paused) {
        return false;
    }
    if (!m_udpClient.pauseToggle()) {
        return false;
    }
    setState(m_state == SessionState::Running ? SessionState::Paused : SessionState::Running);
    return true;
}

bool SessionController::resetGame() {
    if (m_state != SessionState::Running && m_state != SessionState::Paused) {
        return false;
    }
    const bool ok = m_udpClient.resetGame();
    if (ok && m_state == SessionState::Paused) {
        setState(SessionState::Running);
    }
    return ok;
}

void SessionController::setGameAudio(int volume, bool muted) {
    if (m_state != SessionState::Running && m_state != SessionState::Paused) {
        return;
    }
    m_activeConfig.gameVolume = qBound(0, volume, 100);
    m_activeConfig.muteAudio = muted;
    if (!m_volumeTimer.isActive() || m_activeConfig.gameMuted() != m_sentMute) {
        adjustGameAudio();
    }
}

void SessionController::adjustGameAudio() {
    const bool mute = m_activeConfig.gameMuted();
    const int target = m_activeConfig.volumeHalfDb();
    QString error;
    // Mute immediately at zero, but never unmute at a higher gain than requested.
    if (mute != m_sentMute && (mute || m_sentHalfDb <= target)) {
        if (m_udpClient.muteToggle(&error)) {
            m_sentMute = mute;
        }
    } else if (m_activeConfig.gameVolume > 0 && target != m_sentHalfDb) {
        const bool up = target > m_sentHalfDb;
        if (m_udpClient.sendCommand(up ? QStringLiteral("VOLUME_UP") : QStringLiteral("VOLUME_DOWN"), &error)) {
            m_sentHalfDb += up ? 1 : -1;
        }
    }
    if (!error.isEmpty()) {
        m_volumeTimer.stop();
        emit sessionWarning(error);
    } else if (mute != m_sentMute || (m_activeConfig.gameVolume > 0 && target != m_sentHalfDb)) {
        m_volumeTimer.start();
    } else {
        m_volumeTimer.stop();
    }
}

bool SessionController::toggleFastForward() {
    if (m_state != SessionState::Running && m_state != SessionState::Paused) {
        return false;
    }
    return m_udpClient.fastForwardToggle();
}

bool SessionController::toggleFpsCounter() {
    if (m_state != SessionState::Running && m_state != SessionState::Paused) {
        return false;
    }
    if (!m_udpClient.fpsToggle()) {
        return false;
    }
    m_activeConfig.showFpsCounter = !m_activeConfig.showFpsCounter;
    return true;
}

bool SessionController::updateLiveTargetFps(int fps) {
    if (m_state != SessionState::Running && m_state != SessionState::Paused) {
        return false;
    }
    if (!m_activeConfig.shouldUseExternalFpsLimiter()) {
        return false;
    }
    if (!writeLiveTargetFpsFile(fps)) {
        return false;
    }
    m_activeConfig.targetBaseFps = fps;
    return true;
}

bool SessionController::writeLiveTargetFpsFile(int fps) {
    if (m_liveTargetFpsPath.isEmpty()) {
        return false;
    }
    QSaveFile file(m_liveTargetFpsPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        return false;
    }
    const QByteArray payload = QByteArray::number(fps) + '\n';
    const bool ok = (file.write(payload) == payload.size());
    return ok && file.commit();
}

bool SessionController::toggleRetroArchMenu() {
    if (m_state != SessionState::Running && m_state != SessionState::Paused) {
        return false;
    }
    const bool ok = m_udpClient.menuToggle();
    if (ok) {
        focusGame();
    }
    return ok;
}

void SessionController::focusGame() {
    if (m_windowHost && m_windowHost->isAttached()) {
        m_windowHost->focusEmbedded();
    }
}

void SessionController::onWindowEmbedded(QWidget* containerWidget) {
    if (m_stopRequested) {
        return;
    }
    setState(SessionState::Running);
    emit gameWidgetReady(containerWidget);
    focusGame();
}

void SessionController::onWindowLost(const QString& reason) {
    emit gameWidgetCleared();
    if (m_stopRequested || m_state == SessionState::Stopping || m_state == SessionState::Idle) {
        return;
    }
    if (m_process && m_process->isRunning()) {
        m_udpClient.quitRetroArch();
        m_stopTimer.start();
    }
    failSession(tr("Video surface lost: %1").arg(reason));
}

void SessionController::onAttachFailed(const QString& reason) {
    if (m_stopRequested) {
        return;
    }
    if (m_process && m_process->isRunning()) {
        m_udpClient.quitRetroArch();
        m_stopTimer.start();
        // If initialization failed and the process hung, wait for finished before retrying.
        if (m_state == SessionState::Starting && m_videoInitFailed) {
            return;
        }
    }
    failSession(tr("Could not embed RetroArch window: %1").arg(reason));
}

void SessionController::onProcessOutput(const QString& line) {
    if (m_state == SessionState::Starting && LogParser::isVideoInitFailure(line)) {
        m_videoInitFailed = true;
    }
    const int prevGameId = m_logParser.detectedGameId();
    const QString prevHash = m_logParser.detectedRomHash();

    const LogParseResult res = m_logParser.feedLine(line);
    if (res.cheevosStateChanged) {
        emit cheevosStateChanged(res.cheevosState);
    }
    if (!res.detectedGameTitle.isEmpty()) {
        emit gameTitleDetected(res.detectedGameTitle);
    }
    if ((res.detectedGameId > 0 && res.detectedGameId != prevGameId)
        || (!res.detectedRomHash.isEmpty() && res.detectedRomHash != prevHash && res.detectedGameId > 0)) {
        emit gameIdentified(res.detectedGameId, res.detectedRomHash, res.detectedGameTitle);
    }
    if (res.unlockedAchievementId > 0) {
        emit achievementUnlocked(res.unlockedAchievementId);
    }
    if (!res.achievementSummary.isEmpty()) {
        emit achievementSummaryDetected(res.achievementSummary);
    }
}

void SessionController::onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus) {
    m_stopTimer.stop();
    m_killTimer.stop();
    if (m_windowHost) {
        m_windowHost->detach();
    }
    if (!m_stopRequested && m_state == SessionState::Starting && m_videoInitFailed) {
        if (!m_remainingDrivers.isEmpty() && m_hostParent) {
            launchNextDriver();
            return;
        }
        releaseSessionResources();
        emit gameWidgetCleared();
        QStringList names;
        for (const auto& driver : std::as_const(m_triedDrivers)) {
            names.append(VideoDrivers::label(driver));
        }
        failSession(tr("Video initialization failed. Drivers tried: %1.").arg(names.join(", ")));
        return;
    }
    releaseSessionResources();
    emit gameWidgetCleared();

    if (m_stopRequested) {
        m_stopRequested = false;
        setState(SessionState::Idle);
        if (m_pendingRestartConfig.has_value()) {
            const RetroArchSessionConfig nextCfg = *m_pendingRestartConfig;
            QWidget* nextParent = m_pendingRestartParent;
            m_pendingRestartConfig.reset();
            m_pendingRestartParent = nullptr;
            startSession(nextCfg, nextParent);
        }
        return;
    }

    if (m_state != SessionState::Error) {
        if (exitStatus == QProcess::CrashExit || exitCode != 0) {
            failSession(tr("RetroArch exited unexpectedly (code %1).").arg(exitCode));
        } else {
            setState(SessionState::Idle);
        }
    }
}

void SessionController::onStopTimeout() {
    if (m_process && m_process->isRunning()) {
        // Arm before terminate, which can deliver finished synchronously.
        m_killTimer.start();
        m_process->terminateProcess();
    }
}

void SessionController::setState(SessionState next) {
    if (m_state == next) {
        return;
    }
    if (next != SessionState::Running && next != SessionState::Paused) {
        m_volumeTimer.stop();
    }
    m_state = next;
    emit stateChanged(m_state);
}

void SessionController::failSession(const QString& message) {
    m_lastError = message;
    setState(SessionState::Error);
    emit sessionError(message);
}

bool SessionController::acquireSaveLock(const RetroArchSessionConfig& config, QString* errorReason) {
    if (config.savesDir.trimmed().isEmpty()) {
        return true;
    }

    QDir savesDir(config.savesDir);
    if (!savesDir.exists() && !savesDir.mkpath(QStringLiteral("."))) {
        if (errorReason) {
            *errorReason = tr("Could not access saves directory: %1").arg(config.savesDir);
        }
        return false;
    }

    const QString romBase = QFileInfo(config.romPath).completeBaseName();
    const QString lockPath = savesDir.filePath(QStringLiteral(".%1.srm.lock").arg(romBase));
    auto lock = std::make_unique<QLockFile>(lockPath);
    lock->setStaleLockTime(0); // Only treat as stale when the owning PID is no longer running
    if (!lock->tryLock(0)) {
        if (errorReason) {
            *errorReason = tr(
                "This save file (.srm) is already in use by another rGBA session (%1). "
                "Close the other instance first to avoid corrupting progress.")
                               .arg(romBase);
        }
        return false;
    }

    m_saveLock = std::move(lock);
    return true;
}

void SessionController::releaseSessionResources() {
    m_sessionDir.reset();
    m_activeConfig.cheevosToken.clear();
    if (m_saveLock != nullptr) {
        m_saveLock->unlock();
        m_saveLock.reset();
    }
}

void SessionController::createSaveBackupIfNeeded(const RetroArchSessionConfig& config) {
    if (!config.autoBackupSaves || config.savesDir.trimmed().isEmpty()) {
        return;
    }

    const QString romBase = QFileInfo(config.romPath).completeBaseName();
    const QDir savesDir(config.savesDir);
    const QString srmPath = savesDir.filePath(romBase + QStringLiteral(".srm"));
    if (!QFileInfo::exists(srmPath)) {
        return;
    }

    const QDir backupDir(savesDir.filePath(QStringLiteral(".rgba-backups")));
    if (!backupDir.exists() && !backupDir.mkpath(QStringLiteral("."))) {
        return;
    }

    // Use a literal prefix and a complete timestamp suffix, including legacy backups.
    static const QRegularExpression stampPattern(
        QStringLiteral("^[0-9]{8}-[0-9]{6}(?:-[0-9]{3})?$"));
    const QString prefix = romBase + QLatin1Char('.');
    const QString suffix = QStringLiteral(".srm.bak");
    QStringList existing;
    for (const QString& name : backupDir.entryList(QDir::Files | QDir::Hidden)) {
        if (!name.startsWith(prefix) || !name.endsWith(suffix)) {
            continue;
        }
        const QString stamp = name.mid(prefix.size(), name.size() - prefix.size() - suffix.size());
        if (stampPattern.match(stamp).hasMatch()) {
            existing.append(stamp);
        }
    }

    QDateTime now = QDateTime::currentDateTime();
    QString backupPath;
    do {
        const QString stamp = now.toString(QStringLiteral("yyyyMMdd-HHmmss-zzz"));
        backupPath = backupDir.filePath(prefix + stamp + suffix);
        now = now.addMSecs(1);
    } while (QFile::exists(backupPath));

    if (!QFile::copy(srmPath, backupPath)) {
        return;
    }
    m_lastBackupPath = backupPath;
    // Keep this copy and the two newest previous copies, even if the clock moved back.
    existing.sort();
    for (qsizetype i = 0; i + 2 < existing.size(); ++i) {
        QFile::remove(backupDir.filePath(prefix + existing[i] + suffix));
    }
}

} // namespace rgba
