#include "retroarch/UdpCommandClient.hpp"

#include <QHostAddress>

namespace rgba {

UdpCommandClient::UdpCommandClient(QObject* parent) : QObject(parent) {}

quint16 UdpCommandClient::pickAvailablePort() {
    QUdpSocket probe;
    if (probe.bind(QHostAddress::LocalHost, 0)) {
        const quint16 selected = probe.localPort();
        probe.close();
        if (selected != 0) {
            return selected;
        }
    }
    return 55355;
}

bool UdpCommandClient::sendCommand(const QString& command, QString* errorReason) {
    if (m_port == 0) {
        if (errorReason) {
            *errorReason = QStringLiteral("Porta UDP local invalida.");
        }
        return false;
    }

    const QByteArray payload = command.trimmed().toUtf8();
    if (payload.isEmpty()) {
        if (errorReason) {
            *errorReason = QStringLiteral("Comando vazio.");
        }
        return false;
    }

    const qint64 written = m_socket.writeDatagram(payload, QHostAddress::LocalHost, m_port);
    if (written != payload.size()) {
        if (errorReason) {
            *errorReason = QStringLiteral("Falha ao enviar comando UDP '%1': %2")
                               .arg(command, m_socket.errorString());
        }
        return false;
    }

    return true;
}

bool UdpCommandClient::pauseToggle(QString* errorReason) {
    return sendCommand(QStringLiteral("PAUSE_TOGGLE"), errorReason);
}

bool UdpCommandClient::resetGame(QString* errorReason) {
    return sendCommand(QStringLiteral("RESET"), errorReason);
}

bool UdpCommandClient::quitRetroArch(QString* errorReason) {
    return sendCommand(QStringLiteral("QUIT"), errorReason);
}

bool UdpCommandClient::muteToggle(QString* errorReason) {
    return sendCommand(QStringLiteral("MUTE"), errorReason);
}

bool UdpCommandClient::menuToggle(QString* errorReason) {
    return sendCommand(QStringLiteral("MENU_TOGGLE"), errorReason);
}

bool UdpCommandClient::fastForwardToggle(QString* errorReason) {
    return sendCommand(QStringLiteral("FAST_FORWARD"), errorReason);
}

bool UdpCommandClient::fpsToggle(QString* errorReason) {
    return sendCommand(QStringLiteral("FPS_TOGGLE"), errorReason);
}

} // namespace rgba
