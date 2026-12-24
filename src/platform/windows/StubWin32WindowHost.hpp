#pragma once

#include "platform/WindowHost.hpp"

namespace rgba {

// Temporary placeholder for Windows x64 compilation during the Linux phase.
// Replaced by the native HWND Win32WindowHost implementation in stage W2.
class StubWin32WindowHost final : public WindowHost {
    Q_OBJECT

public:
    explicit StubWin32WindowHost(QObject* parent = nullptr);
    ~StubWin32WindowHost() override = default;

    void attachToProcess(qint64 pid, QWidget* hostParent) override;
    void detach() override;
    void focusEmbedded() override;
    bool isAttached() const override;
    QString backendName() const override;
};

} // namespace rgba
