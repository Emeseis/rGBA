#pragma once

#include "platform/WindowHost.hpp"

namespace rgba {

// Implementacao temporaria para compilacao da base comum no Windows x64 durante a fase Linux.
// Sera substituida pelo Win32WindowHost real na etapa W2.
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
