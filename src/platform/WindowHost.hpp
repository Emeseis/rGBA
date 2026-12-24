#pragma once

#include <QObject>
#include <QSize>
#include <QString>
#include <QtGlobal>

class QWidget;

namespace rgba {

enum class HostShortcut {
    ToggleFullscreen,
    TogglePause,
    ResetGame,
    ReopenSession,
    CloseGame,
    QuitApp,
    OpenRom,
    OpenAchievements,
    ToggleRetroArchMenu,
};

// Cross-platform contract for hosting the embedded RetroArch video window.
// Native window handles (X11 Window or Win32 HWND) must remain private to platform implementations.
class WindowHost : public QObject {
    Q_OBJECT

public:
    explicit WindowHost(QObject* parent = nullptr) : QObject(parent) {}
    ~WindowHost() override = default;

    virtual void attachToProcess(qint64 pid, QWidget* hostParent) = 0;
    virtual void detach() = 0;
    virtual void focusEmbedded() = 0;
    virtual void syncGeometry(const QSize& logicalSize) { Q_UNUSED(logicalSize); }
    virtual bool isAttached() const = 0;
    virtual QString backendName() const = 0;

signals:
    void windowEmbedded(QWidget* containerWidget);
    void windowLost(const QString& reason);
    void attachFailed(const QString& reason);
    void hostShortcutTriggered(rgba::HostShortcut shortcut);
};

} // namespace rgba
