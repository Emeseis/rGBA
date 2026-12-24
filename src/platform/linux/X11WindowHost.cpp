#include "platform/linux/X11WindowHost.hpp"

#include <QGuiApplication>
#include <QWidget>
#include <QWindow>

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>

#include <atomic>
#include <vector>

namespace rgba {

namespace {

std::atomic<bool> g_x11ErrorOccurred{false};

int safeX11ErrorHandler(Display* /*display*/, XErrorEvent* /*event*/) {
    g_x11ErrorOccurred.store(true);
    return 0;
}

class ScopedXErrorGuard {
public:
    ScopedXErrorGuard() {
        g_x11ErrorOccurred.store(false);
        m_prev = XSetErrorHandler(&safeX11ErrorHandler);
    }
    ~ScopedXErrorGuard() {
        XSetErrorHandler(m_prev);
    }
    bool hadError() const { return g_x11ErrorOccurred.load(); }

private:
    int (*m_prev)(Display*, XErrorEvent*) = nullptr;
};

qint64 queryWindowPid(Display* display, Window window, Atom pidAtom) {
    Atom actualType = 0;
    int actualFormat = 0;
    unsigned long itemCount = 0;
    unsigned long bytesAfter = 0;
    unsigned char* propData = nullptr;

    const int status = XGetWindowProperty(
        display, window, pidAtom, 0, 1, False, XA_CARDINAL,
        &actualType, &actualFormat, &itemCount, &bytesAfter, &propData);

    qint64 pid = -1;
    if (status == Success && propData != nullptr && itemCount >= 1 && actualFormat == 32) {
        const auto raw = *reinterpret_cast<unsigned long*>(propData);
        pid = static_cast<qint64>(raw);
    }
    if (propData != nullptr) {
        XFree(propData);
    }
    return pid;
}

QString queryWindowClass(Display* display, Window window) {
    XClassHint hint{};
    QString result;
    if (XGetClassHint(display, window, &hint) != 0) {
        if (hint.res_class != nullptr) {
            result = QString::fromUtf8(hint.res_class);
            XFree(hint.res_class);
        }
        if (hint.res_name != nullptr) {
            if (result.isEmpty()) {
                result = QString::fromUtf8(hint.res_name);
            }
            XFree(hint.res_name);
        }
    }
    return result;
}

bool isCandidateRetroArchWindow(Display* display,
                                Window window,
                                qint64 targetPid,
                                Atom pidAtom,
                                bool allowUnmapped) {
    if (queryWindowPid(display, window, pidAtom) != targetPid) {
        return false;
    }

    XWindowAttributes attrs{};
    if (XGetWindowAttributes(display, window, &attrs) == 0) {
        return false;
    }
    if (attrs.c_class != InputOutput || attrs.width < 64 || attrs.height < 64) {
        return false;
    }
    if (!allowUnmapped && attrs.map_state != IsViewable) {
        return false;
    }

    const QString wmClass = queryWindowClass(display, window).toLower();
    if (!wmClass.isEmpty() && !wmClass.contains(QStringLiteral("retroarch"))) {
        return false;
    }

    return true;
}

void collectTreeRecursive(Display* display, Window node, int depth, std::vector<Window>& out) {
    if (depth <= 0) {
        return;
    }
    Window rootRet = 0;
    Window parentRet = 0;
    Window* children = nullptr;
    unsigned int numChildren = 0;
    if (XQueryTree(display, node, &rootRet, &parentRet, &children, &numChildren) != 0 && children != nullptr) {
        for (unsigned int i = 0; i < numChildren; ++i) {
            out.push_back(children[i]);
            collectTreeRecursive(display, children[i], depth - 1, out);
        }
        XFree(children);
    }
}

void collectTopLevelCandidates(Display* display, Window root, std::vector<Window>& out) {
    // 1) _NET_CLIENT_LIST (janelas gerenciadas pelo WM / KWin)
    const Atom clientListAtom = XInternAtom(display, "_NET_CLIENT_LIST", True);
    if (clientListAtom != None) {
        Atom actualType = 0;
        int actualFormat = 0;
        unsigned long itemCount = 0;
        unsigned long bytesAfter = 0;
        unsigned char* propData = nullptr;

        if (XGetWindowProperty(display, root, clientListAtom, 0, 4096, False, XA_WINDOW,
                               &actualType, &actualFormat, &itemCount, &bytesAfter, &propData) == Success
            && propData != nullptr) {
            const auto* windows = reinterpret_cast<Window*>(propData);
            for (unsigned long i = 0; i < itemCount; ++i) {
                out.push_back(windows[i]);
            }
            XFree(propData);
        }
    }

    // 2) Arvore X11 ate profundidade 3 (cobre janelas reparentadas em frames do KWin)
    collectTreeRecursive(display, root, 3, out);
}

} // namespace

X11WindowHost::X11WindowHost(QObject* parent)
    : WindowHost(parent), m_pollTimer(this), m_aliveTimer(this) {
    m_pollTimer.setInterval(40);
    connect(&m_pollTimer, &QTimer::timeout, this, &X11WindowHost::pollForWindow);

    m_aliveTimer.setInterval(250);
    connect(&m_aliveTimer, &QTimer::timeout, this, &X11WindowHost::checkWindowAlive);
}

X11WindowHost::~X11WindowHost() {
    detach();
    closeDisplay();
}

QString X11WindowHost::backendName() const {
    return QStringLiteral("X11/XWayland (%1)").arg(QGuiApplication::platformName());
}

bool X11WindowHost::isAttached() const {
    return m_embeddedWindowId != 0 && m_container != nullptr;
}

void X11WindowHost::closeDisplay() {
    if (m_x11Notifier != nullptr) {
        m_x11Notifier->setEnabled(false);
        m_x11Notifier->deleteLater();
        m_x11Notifier = nullptr;
    }
    if (m_display != nullptr) {
        XCloseDisplay(static_cast<Display*>(m_display));
        m_display = nullptr;
    }
}

void X11WindowHost::installShortcutGrabs(unsigned long windowId) {
    if (m_display == nullptr || windowId == 0) {
        return;
    }

    ScopedXErrorGuard guard;
    auto* display = static_cast<Display*>(m_display);
    const auto win = static_cast<Window>(windowId);

    struct GrabSpec {
        KeySym sym;
        unsigned int mod;
    };
    const GrabSpec specs[] = {
        {XK_F11, 0},
        {XK_Return, Mod1Mask},
        {XK_p, ControlMask},
        {XK_r, ControlMask},
        {XK_r, ControlMask | ShiftMask},
        {XK_w, ControlMask},
        {XK_q, ControlMask},
        {XK_o, ControlMask},
        {XK_F2, 0},
        {XK_F1, 0},
    };
    // Cobre combinacoes com CapsLock (LockMask) e NumLock (Mod2Mask)
    const unsigned int lockMasks[] = {0, LockMask, Mod2Mask, LockMask | Mod2Mask};

    for (const auto& spec : specs) {
        const KeyCode code = XKeysymToKeycode(display, spec.sym);
        if (code == 0) {
            continue;
        }
        for (unsigned int lockMask : lockMasks) {
            XGrabKey(display, code, spec.mod | lockMask, win,
                     False, GrabModeAsync, GrabModeAsync);
        }
    }
    XFlush(display);

    if (m_x11Notifier == nullptr) {
        m_x11Notifier = new QSocketNotifier(ConnectionNumber(display), QSocketNotifier::Read, this);
        connect(m_x11Notifier, &QSocketNotifier::activated, this, &X11WindowHost::processX11Events);
    }
    m_x11Notifier->setEnabled(true);
}

void X11WindowHost::removeShortcutGrabs(unsigned long windowId) {
    if (m_x11Notifier != nullptr) {
        m_x11Notifier->setEnabled(false);
    }
    if (m_display == nullptr || windowId == 0) {
        return;
    }

    ScopedXErrorGuard guard;
    auto* display = static_cast<Display*>(m_display);
    XUngrabKey(display, AnyKey, AnyModifier, static_cast<Window>(windowId));
    XFlush(display);
}

void X11WindowHost::processX11Events() {
    if (m_display == nullptr) {
        return;
    }

    ScopedXErrorGuard guard;
    auto* display = static_cast<Display*>(m_display);

    while (XPending(display) > 0) {
        XEvent ev{};
        XNextEvent(display, &ev);
        if (ev.type != KeyPress) {
            continue;
        }

        const unsigned int mods = ev.xkey.state & (ShiftMask | ControlMask | Mod1Mask | Mod4Mask);
        const KeySym sym = XLookupKeysym(&ev.xkey, 0);

        if (sym == XK_F11 && mods == 0) {
            emit hostShortcutTriggered(HostShortcut::ToggleFullscreen);
        } else if (sym == XK_Return && mods == Mod1Mask) {
            emit hostShortcutTriggered(HostShortcut::ToggleFullscreen);
        } else if ((sym == XK_p || sym == XK_P) && mods == ControlMask) {
            emit hostShortcutTriggered(HostShortcut::TogglePause);
        } else if ((sym == XK_r || sym == XK_R) && mods == (ControlMask | ShiftMask)) {
            emit hostShortcutTriggered(HostShortcut::ReopenSession);
        } else if ((sym == XK_r || sym == XK_R) && mods == ControlMask) {
            emit hostShortcutTriggered(HostShortcut::ResetGame);
        } else if ((sym == XK_w || sym == XK_W) && mods == ControlMask) {
            emit hostShortcutTriggered(HostShortcut::CloseGame);
        } else if ((sym == XK_q || sym == XK_Q) && mods == ControlMask) {
            emit hostShortcutTriggered(HostShortcut::QuitApp);
        } else if ((sym == XK_o || sym == XK_O) && mods == ControlMask) {
            emit hostShortcutTriggered(HostShortcut::OpenRom);
        } else if (sym == XK_F2 && mods == 0) {
            emit hostShortcutTriggered(HostShortcut::OpenAchievements);
        } else if (sym == XK_F1 && mods == 0) {
            emit hostShortcutTriggered(HostShortcut::ToggleRetroArchMenu);
        }
    }
}

void X11WindowHost::attachToProcess(qint64 pid, QWidget* hostParent) {
    detach();

    if (QGuiApplication::platformName() != QStringLiteral("xcb")) {
        emit attachFailed(QStringLiteral(
            "O backend Qt ativo e '%1'. A incorporacao X11 requer QT_QPA_PLATFORM=xcb.")
                              .arg(QGuiApplication::platformName()));
        return;
    }

    if (m_display == nullptr) {
        m_display = XOpenDisplay(nullptr);
    }
    if (m_display == nullptr) {
        emit attachFailed(QStringLiteral("Nao foi possivel abrir conexao com o servidor X11/XWayland."));
        return;
    }

    m_targetPid = pid;
    m_hostParent = hostParent;
    m_elapsed.restart();
    m_pollTimer.start();
}

void X11WindowHost::detach() {
    m_pollTimer.stop();
    m_aliveTimer.stop();
    if (m_embeddedWindowId != 0) {
        removeShortcutGrabs(m_embeddedWindowId);
    }
    m_targetPid = 0;
    m_embeddedWindowId = 0;

    if (m_container != nullptr) {
        m_container->hide();
        m_container->setParent(nullptr);
        m_container->deleteLater();
        m_container = nullptr;
    }
    m_foreignWindow = nullptr;
    m_hostParent = nullptr;
}

void X11WindowHost::focusEmbedded() {
    if (!isAttached() || m_display == nullptr) {
        return;
    }

    if (m_container != nullptr) {
        m_container->setFocus(Qt::OtherFocusReason);
    }

    ScopedXErrorGuard guard;
    auto* display = static_cast<Display*>(m_display);
    XSetInputFocus(display, static_cast<Window>(m_embeddedWindowId), RevertToParent, CurrentTime);
    XFlush(display);
}

void X11WindowHost::syncGeometry(const QSize& logicalSize) {
    if (!isAttached() || m_display == nullptr || !logicalSize.isValid()) {
        return;
    }

    const qreal dpr = (m_container != nullptr) ? m_container->devicePixelRatioF() : 1.0;
    const unsigned int physW = static_cast<unsigned int>(qMax(1, qRound(logicalSize.width() * dpr)));
    const unsigned int physH = static_cast<unsigned int>(qMax(1, qRound(logicalSize.height() * dpr)));

    ScopedXErrorGuard guard;
    auto* display = static_cast<Display*>(m_display);
    // Garante origem (0, 0) dentro do container Qt e tamanho fisico exato (corrige offset aleatorio no XWayland)
    XMoveResizeWindow(display, static_cast<Window>(m_embeddedWindowId), 0, 0, physW, physH);
    XFlush(display);
}

unsigned long X11WindowHost::findRetroArchWindow(qint64 pid) const {
    if (m_display == nullptr || pid <= 0) {
        return 0;
    }

    ScopedXErrorGuard guard;
    auto* display = static_cast<Display*>(m_display);
    const Atom pidAtom = XInternAtom(display, "_NET_WM_PID", True);
    if (pidAtom == None) {
        return 0;
    }

    const Window root = DefaultRootWindow(display);
    std::vector<Window> candidates;
    candidates.reserve(64);
    collectTopLevelCandidates(display, root, candidates);

    const bool allowUnmapped = m_elapsed.elapsed() >= 600;
    for (Window candidate : candidates) {
        if (isCandidateRetroArchWindow(display, candidate, pid, pidAtom, allowUnmapped)) {
            return static_cast<unsigned long>(candidate);
        }
    }

    return 0;
}

bool X11WindowHost::windowStillExists(unsigned long windowId) const {
    if (m_display == nullptr || windowId == 0) {
        return false;
    }

    ScopedXErrorGuard guard;
    auto* display = static_cast<Display*>(m_display);
    XWindowAttributes attrs{};
    const Status status = XGetWindowAttributes(display, static_cast<Window>(windowId), &attrs);
    XSync(display, False);
    return status != 0 && !guard.hadError();
}

void X11WindowHost::pollForWindow() {
    if (m_targetPid <= 0 || m_hostParent == nullptr) {
        m_pollTimer.stop();
        return;
    }

    const unsigned long winId = findRetroArchWindow(m_targetPid);
    if (winId == 0) {
        if (m_elapsed.elapsed() >= kAttachTimeoutMs) {
            m_pollTimer.stop();
            emit attachFailed(QStringLiteral(
                "Tempo esgotado aguardando a janela X11 do RetroArch (PID %1).").arg(m_targetPid));
        }
        return;
    }

    m_pollTimer.stop();

    QWindow* foreign = QWindow::fromWinId(static_cast<WId>(winId));
    if (foreign == nullptr) {
        emit attachFailed(QStringLiteral("QWindow::fromWinId falhou para a janela X11 0x%1.")
                              .arg(QString::number(winId, 16)));
        return;
    }

    QWidget* container = QWidget::createWindowContainer(foreign, m_hostParent);
    if (container == nullptr) {
        foreign->deleteLater();
        emit attachFailed(QStringLiteral("QWidget::createWindowContainer falhou ao incorporar a janela."));
        return;
    }

    container->setFocusPolicy(Qt::StrongFocus);
    container->setAttribute(Qt::WA_NativeWindow, true);

    m_embeddedWindowId = winId;
    m_foreignWindow = foreign;
    m_container = container;
    installShortcutGrabs(winId);
    m_aliveTimer.start();

    emit windowEmbedded(container);
}

void X11WindowHost::checkWindowAlive() {
    if (m_embeddedWindowId == 0) {
        m_aliveTimer.stop();
        return;
    }

    if (!windowStillExists(m_embeddedWindowId)) {
        detach();
        emit windowLost(QStringLiteral("A janela X11 do RetroArch foi destruida."));
    }
}

} // namespace rgba
