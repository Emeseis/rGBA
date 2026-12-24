#pragma once

#include <QObject>
#include <QString>
#include <QUdpSocket>
#include <QtGlobal>

namespace rgba {

// Client for RetroArch's Network Control Interface (NCI), strictly bound to 127.0.0.1.
class UdpCommandClient : public QObject {
    Q_OBJECT

public:
    explicit UdpCommandClient(QObject* parent = nullptr);

    void setPort(quint16 port) { m_port = port; }
    quint16 port() const { return m_port; }

    static quint16 pickAvailablePort();

    bool sendCommand(const QString& command, QString* errorReason = nullptr);

    bool pauseToggle(QString* errorReason = nullptr);
    bool resetGame(QString* errorReason = nullptr);
    bool quitRetroArch(QString* errorReason = nullptr);
    bool muteToggle(QString* errorReason = nullptr);
    bool menuToggle(QString* errorReason = nullptr);
    bool fastForwardToggle(QString* errorReason = nullptr);
    bool fpsToggle(QString* errorReason = nullptr);

private:
    QUdpSocket m_socket;
    quint16 m_port = 55355;
};

} // namespace rgba
