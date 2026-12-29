// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QElapsedTimer>
#include <QFile>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

// Sends a transport stream file to everyone who connects, as fast as it was filmed. Only for this
// computer, or Windows asks about the firewall.
class CameraStandIn : public QObject
{
public:
    CameraStandIn(const QString &path, double seconds) : m_seconds(seconds)
    {
        QFile file(path);
        if (file.open(QIODevice::ReadOnly))
            m_bytes = file.readAll();
        m_server.listen(QHostAddress::LocalHost);
        connect(&m_server, &QTcpServer::newConnection, this, [this] {
            m_socket = m_server.nextPendingConnection();
            m_sent = 0;
            ++connectionCount;
            m_time.start();
        });
        connect(&m_timer, &QTimer::timeout, this, &CameraStandIn::send);
        m_timer.start(10);
    }

    QString address() const { return QStringLiteral("tcp://127.0.0.1:%1").arg(m_server.serverPort()); }
    void hangUp()
    {
        if (m_socket)
            m_socket->disconnectFromHost();
    }

    int connectionCount = 0;
    bool silent = false;

private:
    void send()
    {
        if (!m_socket || silent)
            return;
        const qint64 due = std::min<qint64>(m_bytes.size(), qint64(double(m_bytes.size()) * m_time.elapsed() / 1000 / m_seconds));
        if (due > m_sent)
            m_socket->write(m_bytes.constData() + m_sent, due - m_sent);
        m_sent = std::max(due, m_sent);
        if (m_sent == m_bytes.size())
            hangUp();
    }

    QByteArray m_bytes;
    double m_seconds;
    QTcpServer m_server;
    QPointer<QTcpSocket> m_socket;
    qint64 m_sent = 0;
    QElapsedTimer m_time;
    QTimer m_timer;
};
