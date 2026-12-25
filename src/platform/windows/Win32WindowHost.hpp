#pragma once

#include "platform/WindowHost.hpp"

#include <QElapsedTimer>
#include <QPointer>
#include <QTimer>

namespace rgba {

// Native Win32 HWND window host for embedding RetroArch inside the Qt container on Windows x64.
// Keeps all Win32 headers private to Win32WindowHost.cpp.
class Win32WindowHost final : public WindowHost {
    Q_OBJECT

public:
    explicit Win32WindowHost(QObject* parent = nullptr);
    ~Win32WindowHost() override;

    void attachToProcess(qint64 pid, QWidget* hostParent) override;
    void detach() override;
    void focusEmbedded() override;
    void syncGeometry(const QSize& logicalSize) override;
    bool isAttached() const override;
    QString backendName() const override;

    // Internal helper invoked by the foreground-scoped WH_KEYBOARD_LL hook
    bool isForegroundForShortcuts() const;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void pollForWindow();
    void checkWindowAlive();
    void focusEmbeddedNow();

private:
    void installShortcutHook();
    void removeShortcutHook();
    void* findRetroArchWindow(qint64 pid) const;

    qint64 m_targetPid = 0;
    void* m_embeddedHwnd = nullptr; // Opaque HWND
    void* m_topLevelHwnd = nullptr; // Opaque top-level rGBA HWND
    void* m_keyboardHook = nullptr; // Opaque HHOOK
    QPointer<QWidget> m_hostParent;
    QPointer<QWidget> m_topLevelWidget;
    QPointer<QWidget> m_container;
    QTimer m_pollTimer;
    QTimer m_aliveTimer;
    QElapsedTimer m_elapsed;
    static constexpr qint64 kAttachTimeoutMs = 10000;
};

} // namespace rgba
