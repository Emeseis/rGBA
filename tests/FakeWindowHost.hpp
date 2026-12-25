#pragma once

#include "platform/WindowHost.hpp"
#include "session/SessionController.hpp"

#include <QPointer>
#include <QWidget>

namespace rgba::test {

class FakeWindowHost final : public WindowHost {
    Q_OBJECT

public:
    explicit FakeWindowHost(QObject* parent = nullptr) : WindowHost(parent) {}

    void attachToProcess(qint64 pid, QWidget* hostParent) override {
        lastPid = pid;
        lastParent = hostParent;
        attachCalls++;
    }

    void detach() override {
        attached = false;
        detachCalls++;
        if (dummyWidget != nullptr) {
            dummyWidget->deleteLater();
            dummyWidget = nullptr;
        }
    }

    void focusEmbedded() override {
        focusCalls++;
    }

    bool isAttached() const override {
        return attached;
    }

    QString backendName() const override {
        return QStringLiteral("FakeWindowHost");
    }

    void simulateEmbedSuccess() {
        attached = true;
        dummyWidget = new QWidget(lastParent);
        emit windowEmbedded(dummyWidget);
    }

    void simulateAttachFailure(const QString& reason) {
        attached = false;
        emit attachFailed(reason);
    }

    void simulateWindowLost(const QString& reason) {
        attached = false;
        emit windowLost(reason);
    }

    qint64 lastPid = 0;
    QPointer<QWidget> lastParent;
    QPointer<QWidget> dummyWidget;
    bool attached = false;
    int attachCalls = 0;
    int detachCalls = 0;
    int focusCalls = 0;
};

class FakeSessionProcess final : public ISessionProcess {
    Q_OBJECT

public:
    explicit FakeSessionProcess(QObject* parent = nullptr) : ISessionProcess(parent) {}

    bool start(const QString& program,
               const QStringList& args,
               const QProcessEnvironment& env) override {
        lastEnvironment = env;
        lastProgram = program;
        lastArgs = args;
        startCalls++;
        if (!shouldStart) {
            return false;
        }
        running = true;
        return true;
    }

    bool isRunning() const override { return running; }
    qint64 processId() const override { return fakePid; }

    void terminateProcess() override {
        terminateCalls++;
        running = false;
    }

    void killProcess() override {
        killCalls++;
        running = false;
    }

    QString errorString() const override { return fakeError; }

    void simulateLog(const QString& line) {
        emit outputLine(line);
    }

    void simulateExit(int exitCode, QProcess::ExitStatus status = QProcess::NormalExit) {
        running = false;
        emit finished(exitCode, status);
    }

    bool shouldStart = true;
    bool running = false;
    qint64 fakePid = 4242;
    QString fakeError = QStringLiteral("Simulated process start error");
    QProcessEnvironment lastEnvironment;
    QString lastProgram;
    QStringList lastArgs;
    int startCalls = 0;
    int terminateCalls = 0;
    int killCalls = 0;
};

} // namespace rgba::test
