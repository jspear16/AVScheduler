#pragma once

#include <QDateTime>
#include <QObject>
#include <QTimer>
#include <QUdpSocket>

class QHostInfo;

// Asks an NTP server for the current time. Always emits finished() exactly once:
// with the network time on success, or with the system clock if the server
// can't be reached within a few seconds.
class NtpClient : public QObject
{
    Q_OBJECT

public:
    explicit NtpClient(QObject *parent = nullptr);

    void requestTime(const QString &server = "pool.ntp.org");

signals:
    void finished(const QDateTime &now, bool fromNetwork);

private:
    void sendRequest(const QHostInfo &hostInfo);
    void readResponse();
    void finish(const QDateTime &now, bool fromNetwork);
    void fallBackToSystemClock();

    QUdpSocket m_socket;
    QTimer m_timeout;
    bool m_finished = false;
};
