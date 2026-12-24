#include "session/SessionController.hpp"

#include "config/AppPaths.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QWidget>

namespace rgba {

namespace {

class QProcessSessionProcess final : public ISessionProcess {
public:
    explicit QProcessSessionProcess(QObject* parent = nullptr)
        : ISessionProcess(parent), m_proc(this) {
        m_proc.setProcessChannelMode(QProcess::MergedChannels);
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
        m_proc.setProcessEnvironment(env);
        m_proc.start(program, args);
        return m_proc.waitForStarted(5000);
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

    QString errorString() const override {
        return m_proc.errorString();
    }

private:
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
    m_stopTimer.setSingleShot(true);
    m_stopTimer.setInterval(4000);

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
    if (m_windowHost) {
        m_windowHost->detach();
    }
    if (m_process && m_process->isRunning()) {
        m_udpClient.quitRetroArch();
        m_process->terminateProcess();
    }
}

bool SessionController::startSession(const RetroArchSessionConfig& config, QWidget* hostParent) {
    if (m_state != SessionState::Idle && m_state != SessionState::Error) {
        failSession(QStringLiteral("Encerre a sessao atual antes de iniciar outra ROM."));
        return false;
    }

    QString errorReason;
    if (!AppPaths::isValidRomFile(config.romPath, &errorReason)) {
        failSession(errorReason);
        return false;
    }

    if (config.retroArchBinary.isEmpty() || !QFileInfo::exists(config.retroArchBinary)) {
        failSession(QStringLiteral("Executavel do RetroArch nao encontrado: %1").arg(config.retroArchBinary));
        return false;
    }

    if (config.corePath.isEmpty() || !QFileInfo::exists(config.corePath)) {
        failSession(QStringLiteral("Nucleo mGBA Libretro nao encontrado: %1").arg(config.corePath));
        return false;
    }

    m_activeConfig = config;
    if (m_activeConfig.udpPort == 0) {
        m_activeConfig.udpPort = UdpCommandClient::pickAvailablePort();
    }
    m_udpClient.setPort(m_activeConfig.udpPort);

    QString generatedConfigPath;
    if (!ConfigBuilder::writeSessionConfigFile(m_activeConfig, &generatedConfigPath, &errorReason)) {
        failSession(errorReason);
        return false;
    }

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

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
#if defined(Q_OS_LINUX)
    // Remove WAYLAND_DISPLAY para forcar o RetroArch (OpenGL/Vulkan/SDL2) a criar janela X11/XWayland.
    env.remove(QStringLiteral("WAYLAND_DISPLAY"));
    env.remove(QStringLiteral("WAYLAND_SOCKET"));
    env.insert(QStringLiteral("XDG_SESSION_TYPE"), QStringLiteral("x11"));
    env.insert(QStringLiteral("SDL_VIDEODRIVER"), QStringLiteral("x11"));
    env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("xcb"));

    // Carrega o limitador GLX/EGL somente quando o usuario escolheu FPS alvo personalizado (>60)
    if (m_activeConfig.shouldUseExternalFpsLimiter()) {
        const QString limiterLib = AppPaths::findFpsLimiterLibrary();
        if (!limiterLib.isEmpty()) {
            const QString existingPreload = env.value(QStringLiteral("LD_PRELOAD"));
            env.insert(QStringLiteral("LD_PRELOAD"),
                       existingPreload.isEmpty() ? limiterLib
                                                 : (limiterLib + QLatin1Char(':') + existingPreload));
            env.insert(QStringLiteral("RGBA_TARGET_FPS_FILE"), m_liveTargetFpsPath);
            env.insert(QStringLiteral("RGBA_TARGET_FPS"), QString::number(m_activeConfig.targetBaseFps));
        }
    }
#endif

    const QStringList args = ConfigBuilder::buildLaunchArguments(m_activeConfig, generatedConfigPath);
    if (!m_process->start(m_activeConfig.retroArchBinary, args, env)) {
        failSession(QStringLiteral("Falha ao iniciar o RetroArch: %1").arg(m_process->errorString()));
        return false;
    }

    const qint64 pid = m_process->processId();
    if (pid <= 0) {
        m_process->killProcess();
        failSession(QStringLiteral("RetroArch iniciou sem identificador de processo valido."));
        return false;
    }

    m_windowHost->attachToProcess(pid, hostParent);
    return true;
}

void SessionController::restartSession(const RetroArchSessionConfig& config, QWidget* hostParent) {
    if (m_state == SessionState::Idle || m_state == SessionState::Error) {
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
        // Solicita encerramento limpo via UDP local para gravar o .srm antes de fechar.
        m_udpClient.quitRetroArch();
        m_stopTimer.start();
    } else {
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

bool SessionController::toggleMute() {
    if (m_state != SessionState::Running && m_state != SessionState::Paused) {
        return false;
    }
    return m_udpClient.muteToggle();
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
    return m_udpClient.fpsToggle();
}

bool SessionController::updateLiveTargetFps(int fps) {
    if (m_state != SessionState::Running && m_state != SessionState::Paused) {
        return false;
    }
    if (!m_activeConfig.shouldUseExternalFpsLimiter()) {
        return false;
    }
    m_activeConfig.targetBaseFps = fps;
    return writeLiveTargetFpsFile(fps);
}

bool SessionController::writeLiveTargetFpsFile(int fps) {
    if (m_liveTargetFpsPath.isEmpty()) {
        return false;
    }
    QFile file(m_liveTargetFpsPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        return false;
    }
    const QByteArray payload = QByteArray::number(fps) + '\n';
    const bool ok = (file.write(payload) == payload.size());
    file.close();
    return ok;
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
    failSession(QStringLiteral("Superficie de video perdida: %1").arg(reason));
}

void SessionController::onAttachFailed(const QString& reason) {
    if (m_stopRequested) {
        return;
    }
    if (m_process && m_process->isRunning()) {
        m_udpClient.quitRetroArch();
        m_stopTimer.start();
    }
    failSession(QStringLiteral("Nao foi possivel incorporar a janela do RetroArch: %1").arg(reason));
}

void SessionController::onProcessOutput(const QString& line) {
    const LogParseResult res = m_logParser.feedLine(line);
    if (res.cheevosStateChanged) {
        emit cheevosStateChanged(res.cheevosState);
    }
    if (!res.detectedGameTitle.isEmpty()) {
        emit gameTitleDetected(res.detectedGameTitle);
    }
    if (!res.achievementSummary.isEmpty()) {
        emit achievementSummaryDetected(res.achievementSummary);
    }
}

void SessionController::onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus) {
    m_stopTimer.stop();
    if (m_windowHost) {
        m_windowHost->detach();
    }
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
            failSession(QStringLiteral("RetroArch encerrou inesperadamente (codigo %1).").arg(exitCode));
        } else {
            setState(SessionState::Idle);
        }
    }
}

void SessionController::onStopTimeout() {
    if (m_process && m_process->isRunning()) {
        m_process->terminateProcess();
        QTimer::singleShot(1500, this, [this]() {
            if (m_process && m_process->isRunning()) {
                m_process->killProcess();
            }
        });
    }
}

void SessionController::setState(SessionState next) {
    if (m_state == next) {
        return;
    }
    m_state = next;
    emit stateChanged(m_state);
}

void SessionController::failSession(const QString& message) {
    m_lastError = message;
    setState(SessionState::Error);
    emit sessionError(message);
}

} // namespace rgba
