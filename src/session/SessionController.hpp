#pragma once

#include "platform/WindowHost.hpp"
#include "retroarch/ConfigBuilder.hpp"
#include "retroarch/LogParser.hpp"
#include "retroarch/UdpCommandClient.hpp"
#include "session/SessionState.hpp"

#include <QLockFile>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QString>
#include <QTimer>
#include <QTemporaryDir>
#include <memory>
#include <optional>

class QWidget;

namespace rgba {

// Lightweight child-process abstraction enabling deterministic tests (P2) without real RetroArch.
class ISessionProcess : public QObject {
    Q_OBJECT

public:
    explicit ISessionProcess(QObject* parent = nullptr) : QObject(parent) {}
    ~ISessionProcess() override = default;

    virtual bool start(const QString& program,
                       const QStringList& args,
                       const QProcessEnvironment& env) = 0;
    virtual bool isRunning() const = 0;
    virtual qint64 processId() const = 0;
    virtual void terminateProcess() = 0;
    virtual void killProcess() = 0;
    virtual bool waitForFinished(int msecs) { Q_UNUSED(msecs); return true; }
    virtual QString errorString() const = 0;

signals:
    void outputLine(const QString& line);
    void finished(int exitCode, QProcess::ExitStatus exitStatus);
};

class SessionController : public QObject {
    Q_OBJECT

public:
    explicit SessionController(WindowHost* windowHost,
                               std::unique_ptr<ISessionProcess> process = nullptr,
                               QObject* parent = nullptr);
    ~SessionController() override;

    SessionState state() const { return m_state; }
    CheevosState cheevosState() const { return m_logParser.cheevosState(); }
    int detectedGameId() const { return m_logParser.detectedGameId(); }
    QString detectedRomHash() const { return m_logParser.detectedRomHash(); }
    QString detectedGameTitle() const { return m_logParser.detectedGameTitle(); }
    const RetroArchSessionConfig& activeConfig() const { return m_activeConfig; }
    QString currentRomPath() const { return m_activeConfig.romPath; }
    QString lastError() const { return m_lastError; }
    QString lastBackupPath() const { return m_lastBackupPath; }
    QStringList recentSanitizedLogs() const { return m_logParser.recentSanitizedLogs(); }

    bool startSession(const RetroArchSessionConfig& config, QWidget* hostParent);
    void restartSession(const RetroArchSessionConfig& config, QWidget* hostParent);
    void stopSession();

    bool togglePause();
    bool resetGame();
    void setGameAudio(int volume, bool muted);
    bool toggleFastForward();
    bool toggleFpsCounter();
    bool toggleRetroArchMenu();
    bool updateLiveTargetFps(int fps);
    void focusGame();

signals:
    void stateChanged(rgba::SessionState state);
    void cheevosStateChanged(rgba::CheevosState state);
    void gameTitleDetected(const QString& title);
    void gameIdentified(int gameId, const QString& romHash, const QString& title);
    void achievementUnlocked(int achievementId);
    void achievementSummaryDetected(const QString& summary);
    void gameWidgetReady(QWidget* widget);
    void gameWidgetCleared();
    void sessionWarning(const QString& message);
    void sessionError(const QString& message);

private slots:
    void onWindowEmbedded(QWidget* containerWidget);
    void onWindowLost(const QString& reason);
    void onAttachFailed(const QString& reason);
    void onProcessOutput(const QString& line);
    void onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void onStopTimeout();

private:
    void adjustGameAudio();
    bool launchNextDriver();
    void setState(SessionState next);
    void failSession(const QString& message);
    bool writeLiveTargetFpsFile(int fps);
    bool acquireSaveLock(const RetroArchSessionConfig& config, QString* errorReason);
    void releaseSessionResources();
    void createSaveBackupIfNeeded(const RetroArchSessionConfig& config);

    WindowHost* m_windowHost = nullptr;
    std::unique_ptr<ISessionProcess> m_process;
    UdpCommandClient m_udpClient;
    LogParser m_logParser;
    RetroArchSessionConfig m_activeConfig;
    QPointer<QWidget> m_hostParent;
    QStringList m_remainingDrivers;
    QStringList m_triedDrivers;
    QString m_limiterPath;
    bool m_videoInitFailed = false;
    SessionState m_state = SessionState::Idle;
    QString m_lastError;
    QString m_lastBackupPath;
    QString m_liveTargetFpsPath;
    std::unique_ptr<QLockFile> m_saveLock;
    std::unique_ptr<QTemporaryDir> m_sessionDir;
    QTimer m_stopTimer;
    QTimer m_killTimer;
    QTimer m_volumeTimer;
    int m_sentHalfDb = 0;
    bool m_sentMute = false;
    bool m_stopRequested = false;
    std::optional<RetroArchSessionConfig> m_pendingRestartConfig;
    QPointer<QWidget> m_pendingRestartParent;
};

} // namespace rgba
