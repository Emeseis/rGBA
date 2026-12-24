#pragma once

#include "platform/WindowHost.hpp"

#include <QElapsedTimer>
#include <QPointer>
#include <QSocketNotifier>
#include <QTimer>

class QWindow;

namespace rgba {

class X11WindowHost final : public WindowHost {
    Q_OBJECT

public:
    explicit X11WindowHost(QObject* parent = nullptr);
    ~X11WindowHost() override;

    void attachToProcess(qint64 pid, QWidget* hostParent) override;
    void detach() override;
    void focusEmbedded() override;
    void syncGeometry(const QSize& logicalSize) override;
    bool isAttached() const override;
    QString backendName() const override;

private slots:
    void pollForWindow();
    void checkWindowAlive();
    void processX11Events();

private:
    void closeDisplay();
    void installShortcutGrabs(unsigned long windowId);
    void removeShortcutGrabs(unsigned long windowId);
    unsigned long findRetroArchWindow(qint64 pid) const;
    bool windowStillExists(unsigned long windowId) const;

    void* m_display = nullptr; // Opaque X11 Display* in header
    qint64 m_targetPid = 0;
    unsigned long m_embeddedWindowId = 0;
    QPointer<QWidget> m_hostParent;
    QPointer<QWidget> m_container;
    QPointer<QWindow> m_foreignWindow;
    QPointer<QSocketNotifier> m_x11Notifier;
    QTimer m_pollTimer;
    QTimer m_aliveTimer;
    QElapsedTimer m_elapsed;
    static constexpr qint64 kAttachTimeoutMs = 10000;
};

} // namespace rgba
