// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/live_link.h"

#include <QDateTime>
#include <QNetworkInterface>
#include <QStandardPaths>

#include <algorithm>
#include <utility>

using namespace groundseen;

LiveLink::LiveLink(QObject *parent)
    : QObject(parent),
      m_logFolder(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
                  + QStringLiteral("/GroundSeen")),
      m_link(new UdpLink)
{
    m_link->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_link, &QObject::deleteLater);

    connect(m_link, &UdpLink::opened, this, [this] {
        setActive(true);
        if (m_flight)
            m_flight->startLive();
    });
    connect(m_link, &UdpLink::openFailed, this, &LiveLink::setProblem);
    // When the screen is busy for a moment, everything that has come meanwhile is shown at once. A queue
    // would show the past, one old state after another.
    connect(m_link, &UdpLink::received, m_link, [this](const std::vector<ReceivedMessage> &messages, qint64 nowUs) {
        const QMutexLocker lock(&m_mutex);
        m_waiting.insert(m_waiting.end(), messages.begin(), messages.end());
        m_waitingUs = nowUs;
        if (!std::exchange(m_asked, true))
            QMetaObject::invokeMethod(this, &LiveLink::takeMessages, Qt::QueuedConnection);
    });
    connect(m_link, &UdpLink::recordingStarted, this, [this](const QByteArray &firstBytes) {
        if (m_flight)
            m_flight->setLiveId(flightIdOf(firstBytes));
    });
    connect(m_link, &UdpLink::recordingFailed, this, [this](const QString &reason) {
        if (m_flight)
            m_flight->showError(tr("The flight is not being recorded: %1").arg(reason));
    });
    connect(m_link, &UdpLink::closed, this, [this] {
        if (m_flight)
            m_flight->finishLive();
        setActive(false);
    });
    m_thread.start();
}

LiveLink::~LiveLink()
{
    // Finishes the recording properly.
    QMetaObject::invokeMethod(m_link, &UdpLink::close, Qt::BlockingQueuedConnection);
    m_thread.quit();
    m_thread.wait();
}

void LiveLink::takeMessages()
{
    std::vector<ReceivedMessage> messages;
    qint64 nowUs = 0;
    {
        const QMutexLocker lock(&m_mutex);
        messages.swap(m_waiting);
        nowUs = m_waitingUs;
        m_asked = false;
    }
    if (m_flight)
        m_flight->addLive(messages, nowUs);
    emit received(messages, nowUs);
}

void LiveLink::start()
{
    if (m_active)
        return;
    setProblem({});
    const QString name = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_HH-mm-ss'.tlog'"));
    const QString path = m_logFolder + QLatin1Char('/') + name;
    const QHostAddress address(m_localOnly ? QHostAddress::LocalHost : QHostAddress::AnyIPv4);
    QMetaObject::invokeMethod(m_link, [link = m_link, port = std::uint16_t(m_port), path, address] {
        link->open(port, path, address);
    });
}

void LiveLink::stop()
{
    QMetaObject::invokeMethod(m_link, &UdpLink::close);
}

void LiveLink::setFlight(FlightReplay *flight)
{
    if (m_flight == flight)
        return;
    m_flight = flight;
    emit flightChanged();
}

void LiveLink::setTarget(std::uint8_t systemId)
{
    QMetaObject::invokeMethod(m_link, [link = m_link, systemId] { link->setTarget(systemId); });
}

void LiveLink::send(const Command &command, int attempt)
{
    QMetaObject::invokeMethod(m_link, [link = m_link, command, attempt] { link->sendCommand(command, attempt); });
}

void LiveLink::send(const Speeds &speeds)
{
    QMetaObject::invokeMethod(m_link, [link = m_link, speeds] { link->sendSpeeds(speeds); });
}

void LiveLink::send(const PlanMessage &message)
{
    QMetaObject::invokeMethod(m_link, [link = m_link, message] { link->sendPlanMessage(message); });
}

QStringList LiveLink::addresses()
{
    QStringList addresses;
    for (const QNetworkInterface &network : QNetworkInterface::allInterfaces()) {
        const auto flags = network.flags();
        if (!flags.testFlag(QNetworkInterface::IsRunning) || flags.testFlag(QNetworkInterface::IsLoopBack))
            continue;
        for (const QNetworkAddressEntry &entry : network.addressEntries()) {
            const QHostAddress address = entry.ip();
            if (address.protocol() == QAbstractSocket::IPv4Protocol && !address.isLinkLocal())
                addresses.append(address.toString());
        }
    }
    return addresses;
}

void LiveLink::setPort(int port)
{
    port = std::clamp(port, 1, 65'535);
    if (m_port == port)
        return;
    m_port = port;
    emit portChanged();
}

void LiveLink::setActive(bool active)
{
    if (m_active == active)
        return;
    m_active = active;
    emit activeChanged();
}

void LiveLink::setProblem(const QString &problem)
{
    if (m_problem == problem)
        return;
    m_problem = problem;
    emit problemChanged();
}
