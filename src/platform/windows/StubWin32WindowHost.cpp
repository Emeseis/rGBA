#include "platform/windows/StubWin32WindowHost.hpp"

namespace rgba {

StubWin32WindowHost::StubWin32WindowHost(QObject* parent) : WindowHost(parent) {}

void StubWin32WindowHost::attachToProcess(qint64 /*pid*/, QWidget* /*hostParent*/) {
    emit attachFailed(QStringLiteral(
        "Win32WindowHost ainda nao implementado (previsto para a etapa W2)."));
}

void StubWin32WindowHost::detach() {}

void StubWin32WindowHost::focusEmbedded() {}

bool StubWin32WindowHost::isAttached() const {
    return false;
}

QString StubWin32WindowHost::backendName() const {
    return QStringLiteral("Win32 (stub - etapa W2)");
}

} // namespace rgba
