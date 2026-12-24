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

// Contrato multiplataforma para hospedagem da janela de video do RetroArch.
// Nenhum identificador nativo (X11 Window ou Win32 HWND) deve vazar nesta interface.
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
