#include "platform/windows/Win32WindowHost.hpp"

#include <QApplication>
#include <QEvent>
#include <QFocusEvent>
#include <QMetaObject>
#include <QWidget>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace rgba {

namespace {

Win32WindowHost* g_activeWin32Host = nullptr;

struct EnumSearchState {
    DWORD targetPid = 0;
    bool allowHidden = false;
    HWND bestHwnd = nullptr;
    int bestScore = -1;
};

bool isIgnoredWindowClass(const QString& clsLower) {
    return clsLower == QStringLiteral("consolewindowclass")
           || clsLower == QStringLiteral("ime")
           || clsLower == QStringLiteral("msctfime ui")
           || clsLower == QStringLiteral("tooltips_class32")
           || clsLower == QStringLiteral("cicmarshalwndclass");
}

BOOL CALLBACK enumRetroArchWindowsProc(HWND hwnd, LPARAM lParam) {
    auto* state = reinterpret_cast<EnumSearchState*>(lParam);
    if (state == nullptr || hwnd == nullptr) {
        return TRUE;
    }

    DWORD winPid = 0;
    GetWindowThreadProcessId(hwnd, &winPid);
    if (winPid != state->targetPid) {
        return TRUE;
    }

    // Ignore owned popups/dialogs/splash helpers
    if (GetWindow(hwnd, GW_OWNER) != nullptr) {
        return TRUE;
    }

    const bool visible = (IsWindowVisible(hwnd) != FALSE);
    if (!visible && !state->allowHidden) {
        return TRUE;
    }

    wchar_t classBuf[256]{};
    const int classLen = GetClassNameW(hwnd, classBuf, 255);
    const QString clsLower = (classLen > 0)
                                 ? QString::fromWCharArray(classBuf, classLen).toLower()
                                 : QString();
    if (isIgnoredWindowClass(clsLower)) {
        return TRUE;
    }

    RECT rect{};
    if (!GetWindowRect(hwnd, &rect)) {
        return TRUE;
    }
    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    if (width < 64 || height < 64) {
        return TRUE;
    }

    int score = 1;
    if (visible) {
        score += 10;
    }
    if (clsLower.contains(QStringLiteral("retroarch"))) {
        score += 100;
    }

    if (score > state->bestScore) {
        state->bestScore = score;
        state->bestHwnd = hwnd;
    }
    return TRUE;
}

bool matchHostShortcut(DWORD vkCode, HostShortcut* outShortcut) {
    const bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
    const bool alt = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
    const bool meta = ((GetAsyncKeyState(VK_LWIN) & 0x8000) != 0)
                      || ((GetAsyncKeyState(VK_RWIN) & 0x8000) != 0);

    if (meta) {
        return false;
    }

    if (vkCode == VK_F11 && !ctrl && !shift && !alt) {
        *outShortcut = HostShortcut::ToggleFullscreen;
        return true;
    }
    if (vkCode == VK_RETURN && !ctrl && !shift && alt) {
        *outShortcut = HostShortcut::ToggleFullscreen;
        return true;
    }
    if (vkCode == 'P' && ctrl && !shift && !alt) {
        *outShortcut = HostShortcut::TogglePause;
        return true;
    }
    if (vkCode == 'R' && ctrl && shift && !alt) {
        *outShortcut = HostShortcut::ReopenSession;
        return true;
    }
    if (vkCode == 'R' && ctrl && !shift && !alt) {
        *outShortcut = HostShortcut::ResetGame;
        return true;
    }
    if (vkCode == 'W' && ctrl && !shift && !alt) {
        *outShortcut = HostShortcut::CloseGame;
        return true;
    }
    if (vkCode == 'Q' && ctrl && !shift && !alt) {
        *outShortcut = HostShortcut::QuitApp;
        return true;
    }
    if (vkCode == 'O' && ctrl && !shift && !alt) {
        *outShortcut = HostShortcut::OpenRom;
        return true;
    }
    if (vkCode == VK_F2 && !ctrl && !shift && !alt) {
        *outShortcut = HostShortcut::OpenAchievements;
        return true;
    }
    if (vkCode == VK_F1 && !ctrl && !shift && !alt) {
        *outShortcut = HostShortcut::ToggleRetroArchMenu;
        return true;
    }
    return false;
}

LRESULT CALLBACK lowLevelKeyboardProc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode == HC_ACTION
        && (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN)
        && g_activeWin32Host != nullptr
        && g_activeWin32Host->isForegroundForShortcuts()) {
        const auto* kb = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
        if (kb != nullptr && (kb->flags & LLKHF_INJECTED) == 0) {
            HostShortcut shortcut{};
            if (matchHostShortcut(kb->vkCode, &shortcut)) {
                Win32WindowHost* host = g_activeWin32Host;
                QMetaObject::invokeMethod(
                    host,
                    [host, shortcut]() {
                        if (host->isAttached()) {
                            emit host->hostShortcutTriggered(shortcut);
                        }
                    },
                    Qt::QueuedConnection);
                return 1;
            }
        }
    }
    return CallNextHookEx(nullptr, nCode, wParam, lParam);
}

// Native container widget that catches clicks on the cross-process WS_CHILD HWND (WM_PARENTNOTIFY)
// and Qt focus events so clicking the game area always restores Win32 keyboard focus to RetroArch.
class Win32EmbedContainer final : public QWidget {
public:
    Win32EmbedContainer(Win32WindowHost* host, QWidget* parent)
        : QWidget(parent), m_host(host) {
        setAttribute(Qt::WA_NativeWindow, true);
        setAttribute(Qt::WA_PaintOnScreen, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setUpdatesEnabled(false);
        setFocusPolicy(Qt::StrongFocus);
    }

protected:
    bool nativeEvent(const QByteArray& eventType, void* message, qintptr* result) override {
        if (eventType == "windows_generic_MSG" && message != nullptr && m_host != nullptr) {
            const auto* msg = static_cast<const MSG*>(message);
            if (msg->message == WM_MOUSEACTIVATE) {
                QTimer::singleShot(0, m_host, &Win32WindowHost::focusEmbedded);
            } else if (msg->message == WM_PARENTNOTIFY) {
                const WORD childEvent = LOWORD(msg->wParam);
                if (childEvent == WM_LBUTTONDOWN
                    || childEvent == WM_RBUTTONDOWN
                    || childEvent == WM_MBUTTONDOWN) {
                    QTimer::singleShot(0, m_host, &Win32WindowHost::focusEmbedded);
                }
            }
        }
        return QWidget::nativeEvent(eventType, message, result);
    }

    void focusInEvent(QFocusEvent* event) override {
        QWidget::focusInEvent(event);
        if (m_host != nullptr) {
            QTimer::singleShot(0, m_host, &Win32WindowHost::focusEmbedded);
        }
    }

private:
    QPointer<Win32WindowHost> m_host;
};

} // namespace

Win32WindowHost::Win32WindowHost(QObject* parent)
    : WindowHost(parent), m_pollTimer(this), m_aliveTimer(this) {
    m_pollTimer.setInterval(40);
    connect(&m_pollTimer, &QTimer::timeout, this, &Win32WindowHost::pollForWindow);

    m_aliveTimer.setInterval(250);
    connect(&m_aliveTimer, &QTimer::timeout, this, &Win32WindowHost::checkWindowAlive);
}

Win32WindowHost::~Win32WindowHost() {
    detach();
}

QString Win32WindowHost::backendName() const {
    return QStringLiteral("Win32 (HWND)");
}

bool Win32WindowHost::isAttached() const {
    return m_embeddedHwnd != nullptr && m_container != nullptr;
}

bool Win32WindowHost::isForegroundForShortcuts() const {
    if (!isAttached()) {
        return false;
    }

    const HWND fg = GetForegroundWindow();
    if (fg == nullptr) {
        return false;
    }

    const auto topHwnd = static_cast<HWND>(m_topLevelHwnd);
    const auto childHwnd = static_cast<HWND>(m_embeddedHwnd);
    return fg == topHwnd
           || fg == childHwnd
           || (topHwnd != nullptr && IsChild(topHwnd, fg) != FALSE);
}

bool Win32WindowHost::eventFilter(QObject* watched, QEvent* event) {
    if (watched == m_topLevelWidget && event != nullptr && isAttached()) {
        if (event->type() == QEvent::WindowActivate) {
            QTimer::singleShot(30, this, &Win32WindowHost::focusEmbedded);
        } else if (event->type() == QEvent::WindowDeactivate) {
            // Windows never sends WM_ACTIVATE to WS_CHILD windows; forward deactivation
            // so RetroArch ignores keys while dialogs/other apps are active.
            const auto childHwnd = static_cast<HWND>(m_embeddedHwnd);
            if (childHwnd != nullptr && IsWindow(childHwnd) != FALSE) {
                PostMessageW(childHwnd, WM_ACTIVATE, MAKEWPARAM(WA_INACTIVE, FALSE), 0);
                PostMessageW(childHwnd, WM_KILLFOCUS, 0, 0);
            }
        }
    }
    return WindowHost::eventFilter(watched, event);
}

void Win32WindowHost::installShortcutHook() {
    removeShortcutHook();
    g_activeWin32Host = this;
    HHOOK hook = SetWindowsHookExW(WH_KEYBOARD_LL, &lowLevelKeyboardProc, GetModuleHandleW(nullptr), 0);
    m_keyboardHook = static_cast<void*>(hook);
}

void Win32WindowHost::removeShortcutHook() {
    if (m_keyboardHook != nullptr) {
        UnhookWindowsHookEx(static_cast<HHOOK>(m_keyboardHook));
        m_keyboardHook = nullptr;
    }
    if (g_activeWin32Host == this) {
        g_activeWin32Host = nullptr;
    }
}

void Win32WindowHost::attachToProcess(qint64 pid, QWidget* hostParent) {
    detach();

    if (pid <= 0 || hostParent == nullptr) {
        emit attachFailed(tr("Invalid process ID or host widget for Win32 embedding."));
        return;
    }

    m_targetPid = pid;
    m_hostParent = hostParent;
    AllowSetForegroundWindow(static_cast<DWORD>(pid));
    m_elapsed.restart();
    m_pollTimer.start();
}

void Win32WindowHost::detach() {
    m_pollTimer.stop();
    m_aliveTimer.stop();
    removeShortcutHook();

    auto* childHwnd = static_cast<HWND>(m_embeddedHwnd);
    m_embeddedHwnd = nullptr;
    m_topLevelHwnd = nullptr;
    m_targetPid = 0;

    // Detach child HWND before destroying the Qt container so RetroArch stays alive
    // long enough to process UDP QUIT and flush .srm saves cleanly.
    if (childHwnd != nullptr && IsWindow(childHwnd) != FALSE) {
        ShowWindow(childHwnd, SW_HIDE);
        SetParent(childHwnd, nullptr);
    }

    if (m_topLevelWidget != nullptr) {
        m_topLevelWidget->removeEventFilter(this);
        m_topLevelWidget = nullptr;
    }

    if (m_container != nullptr) {
        m_container->hide();
        m_container->setParent(nullptr);
        m_container->deleteLater();
        m_container = nullptr;
    }
    m_hostParent = nullptr;
}

void Win32WindowHost::focusEmbedded() {
    focusEmbeddedNow();
    // Retry shortly after modal dialogs, menus, or fresh session restarts finish settling Win32 focus
    QTimer::singleShot(60, this, &Win32WindowHost::focusEmbeddedNow);
    QTimer::singleShot(220, this, &Win32WindowHost::focusEmbeddedNow);
}

void Win32WindowHost::focusEmbeddedNow() {
    if (!isAttached()) {
        return;
    }

    // Never steal focus while a Qt menu popup or modal dialog is open
    if (QApplication::activePopupWidget() != nullptr || QApplication::activeModalWidget() != nullptr) {
        return;
    }

    const auto childHwnd = static_cast<HWND>(m_embeddedHwnd);
    if (childHwnd == nullptr || IsWindow(childHwnd) == FALSE) {
        return;
    }

    const auto topHwnd = static_cast<HWND>(m_topLevelHwnd);
    const HWND fg = GetForegroundWindow();
    if (topHwnd != nullptr && fg != topHwnd && fg != childHwnd && IsChild(topHwnd, fg) == FALSE) {
        return;
    }

    if (m_container != nullptr && !m_container->hasFocus()) {
        m_container->setFocus(Qt::OtherFocusReason);
    }

    // Forward WM_ACTIVATE(WA_ACTIVE) explicitly because Win32 never sends WM_ACTIVATE to WS_CHILD windows.
    PostMessageW(childHwnd, WM_ACTIVATE, MAKEWPARAM(WA_ACTIVE, FALSE), 0);

    const DWORD myTid = GetCurrentThreadId();
    const DWORD childTid = GetWindowThreadProcessId(childHwnd, nullptr);
    if (childTid != 0 && childTid != myTid) {
        if (AttachThreadInput(myTid, childTid, TRUE) != FALSE) {
            SetFocus(childHwnd);
            AttachThreadInput(myTid, childTid, FALSE);
        }
    } else {
        SetFocus(childHwnd);
    }
}

void Win32WindowHost::syncGeometry(const QSize& logicalSize) {
    if (!isAttached() || !logicalSize.isValid()) {
        return;
    }

    const auto childHwnd = static_cast<HWND>(m_embeddedHwnd);
    if (childHwnd == nullptr || IsWindow(childHwnd) == FALSE) {
        return;
    }

    int physW = 0;
    int physH = 0;
    if (m_container != nullptr) {
        const auto containerHwnd = reinterpret_cast<HWND>(m_container->winId());
        RECT clientRect{};
        if (containerHwnd != nullptr && GetClientRect(containerHwnd, &clientRect) != FALSE) {
            physW = clientRect.right - clientRect.left;
            physH = clientRect.bottom - clientRect.top;
        }
    }
    if (physW <= 0 || physH <= 0) {
        const qreal dpr = (m_container != nullptr) ? m_container->devicePixelRatioF() : 1.0;
        physW = qMax(1, qRound(logicalSize.width() * dpr));
        physH = qMax(1, qRound(logicalSize.height() * dpr));
    }

    SetWindowPos(childHwnd,
                 nullptr,
                 0,
                 0,
                 physW,
                 physH,
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
}

void* Win32WindowHost::findRetroArchWindow(qint64 pid) const {
    if (pid <= 0) {
        return nullptr;
    }

    EnumSearchState state;
    state.targetPid = static_cast<DWORD>(pid);
    state.allowHidden = m_elapsed.elapsed() >= 600;
    EnumWindows(&enumRetroArchWindowsProc, reinterpret_cast<LPARAM>(&state));
    return static_cast<void*>(state.bestHwnd);
}

void Win32WindowHost::pollForWindow() {
    if (m_targetPid <= 0 || m_hostParent == nullptr) {
        m_pollTimer.stop();
        return;
    }

    auto* childHwnd = static_cast<HWND>(findRetroArchWindow(m_targetPid));
    if (childHwnd == nullptr) {
        if (m_elapsed.elapsed() >= kAttachTimeoutMs) {
            m_pollTimer.stop();
            emit attachFailed(tr("Timed out waiting for RetroArch Win32 window (PID %1).").arg(m_targetPid));
        }
        return;
    }

    m_pollTimer.stop();

    auto* container = new Win32EmbedContainer(this, m_hostParent);

    const auto containerHwnd = reinterpret_cast<HWND>(container->winId());
    if (containerHwnd == nullptr) {
        container->deleteLater();
        emit attachFailed(tr("Failed to create native Win32 container window."));
        return;
    }

    // Hide briefly while switching from top-level to WS_CHILD so RetroArch disappears
    // from the Windows Taskbar and Alt+Tab cleanly.
    ShowWindow(childHwnd, SW_HIDE);

    LONG_PTR style = GetWindowLongPtrW(childHwnd, GWL_STYLE);
    style &= ~(WS_POPUP | WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX
               | WS_SYSMENU | WS_BORDER | WS_DLGFRAME);
    style |= (WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN);
    SetWindowLongPtrW(childHwnd, GWL_STYLE, style);

    LONG_PTR exStyle = GetWindowLongPtrW(childHwnd, GWL_EXSTYLE);
    exStyle &= ~(WS_EX_APPWINDOW | WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE
                 | WS_EX_DLGMODALFRAME | WS_EX_STATICEDGE);
    SetWindowLongPtrW(childHwnd, GWL_EXSTYLE, exStyle);

    SetLastError(0);
    if (SetParent(childHwnd, containerHwnd) == nullptr && GetLastError() != 0) {
        container->deleteLater();
        emit attachFailed(tr("Win32 SetParent failed while embedding the RetroArch window."));
        return;
    }

    QWidget* topWidget = m_hostParent->window();
    m_topLevelWidget = topWidget;
    if (m_topLevelWidget != nullptr) {
        m_topLevelWidget->installEventFilter(this);
    }
    m_topLevelHwnd = (topWidget != nullptr) ? reinterpret_cast<void*>(topWidget->winId()) : nullptr;
    m_embeddedHwnd = static_cast<void*>(childHwnd);
    m_container = container;

    SetWindowPos(childHwnd,
                 nullptr,
                 0,
                 0,
                 qMax(1, container->width()),
                 qMax(1, container->height()),
                 SWP_NOZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    ShowWindow(childHwnd, SW_SHOW);

    installShortcutHook();
    m_aliveTimer.start();

    emit windowEmbedded(container);
    focusEmbedded();
}

void Win32WindowHost::checkWindowAlive() {
    if (m_embeddedHwnd == nullptr) {
        m_aliveTimer.stop();
        return;
    }

    const auto childHwnd = static_cast<HWND>(m_embeddedHwnd);
    if (IsWindow(childHwnd) == FALSE) {
        detach();
        emit windowLost(tr("RetroArch Win32 window was destroyed."));
    }
}

} // namespace rgba
