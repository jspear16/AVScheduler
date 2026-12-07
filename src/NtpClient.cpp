#include "NtpClient.h"

#include <QHostInfo>

static const int NtpPort = 123;
static const int NtpPacketSize = 48;
static const int TimeoutMs = 4000;
static const quint32 SecondsFrom1900To1970 = 2208988800u;

NtpClient::NtpClient(QObject *parent)
    : QObject(parent)
{
    m_timeout.setSingleShot(true);
    connect(&m_timeout, &QTimer::timeout, this, &NtpClient::fallBackToSystemClock);
    connect(&m_socket, &QUdpSocket::readyRead, this, &NtpClient::readResponse);
}

void NtpClient::requestTime(const QString &server)
{
    m_finished = false;
    m_timeout.start(TimeoutMs);
    QHostInfo::lookupHost(server, this, [this](const QHostInfo &info) { sendRequest(info); });
}

void NtpClient::sendRequest(const QHostInfo &hostInfo)
{
    if (hostInfo.error() != QHostInfo::NoError || hostInfo.addresses().isEmpty()) {
        fallBackToSystemClock();
        return;
    }

    // Minimal SNTP client request: LI = 0, version = 3, mode = 3 (client).
    QByteArray request(NtpPacketSize, 0);
    request[0] = 0x1B;
    m_socket.writeDatagram(request, hostInfo.addresses().first(), NtpPort);
}

void NtpClient::readResponse()
{
    while (m_socket.hasPendingDatagrams()) {
        QByteArray response;
        response.resize(int(m_socket.pendingDatagramSize()));
        m_socket.readDatagram(response.data(), response.size());
        if (response.size() < NtpPacketSize)
            continue;

        // Transmit timestamp (seconds part) lives at bytes 40-43, big-endian, counted from 1900.
        const uchar *bytes = reinterpret_cast<const uchar *>(response.constData());
        const quint32 secondsSince1900 = (quint32(bytes[40]) << 24) | (quint32(bytes[41]) << 16)
                                       | (quint32(bytes[42]) << 8) | quint32(bytes[43]);
        const qint64 unixSeconds = qint64(secondsSince1900) - SecondsFrom1900To1970;
        finish(QDateTime::fromSecsSinceEpoch(unixSeconds, Qt::UTC).toLocalTime(), true);
        return;
    }
}

void NtpClient::fallBackToSystemClock()
{
    finish(QDateTime::currentDateTime(), false);
}

void NtpClient::finish(const QDateTime &now, bool fromNetwork)
{
    if (m_finished)
        return;
    m_finished = true;
    m_timeout.stop();
    emit finished(now, fromNetwork);
}
