// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QCoreApplication>
#include <QFile>
#include <QProcess>
#include <QSslConfiguration>
#include <QSslKey>
#include <QSslSocket>
#include <QTcpServer>

// Stands in for Caddy with the nest-schedules daemon behind it: the client certificate is
// optional during the handshake, and without the one it knows every request gets a 403,
// and with it but without the API token a 401.
// Prints its port, and then for each request the path and the name on the certificate.
class FakeMtlsServer : public QTcpServer
{
    Q_OBJECT

public:
    FakeMtlsServer()
    {
        m_known = load("client.pem");
        listen(QHostAddress::LocalHost);
        print(QByteArray::number(serverPort()));
    }

    static QSslCertificate load(const char *name)
    {
        return QSslCertificate(read(name), QSsl::Pem);
    }

protected:
    void incomingConnection(qintptr descriptor) override
    {
        QSslSocket *socket = new QSslSocket(this);
        socket->setSocketDescriptor(descriptor);
        socket->setLocalCertificate(load("server.pem"));
        socket->setPrivateKey(QSslKey(read("server.key"), QSsl::Rsa));
        socket->setPeerVerifyMode(QSslSocket::QueryPeer);
        connect(socket, &QSslSocket::disconnected, socket, &QObject::deleteLater);
        connect(socket, &QSslSocket::readyRead, this, [this, socket]() { answer(socket); });
        socket->startServerEncryption();
    }

private:
    static QByteArray read(const char *name)
    {
        QFile file(QStringLiteral(FIXTURE_DIR "/mtls/") + QLatin1String(name));
        file.open(QIODevice::ReadOnly);
        return file.readAll();
    }

    static void print(const QByteArray &line)
    {
        QFile out;
        out.open(stdout, QIODevice::WriteOnly);
        out.write(line + '\n');
    }

    void answer(QSslSocket *socket)
    {
        // GETs only, so a request is complete at the empty line.
        QByteArray &buffer = m_buffers[socket];
        buffer += socket->readAll();
        int end;
        while ((end = buffer.indexOf("\r\n\r\n")) >= 0) {
            const QList<QByteArray> line = buffer.left(buffer.indexOf("\r\n")).split(' ');
            const bool token = buffer.left(end).contains("\r\nAuthorization: Bearer api-token");
            buffer.remove(0, end + 4);
            const QSslCertificate peer = socket->peerCertificate();
            print(line.value(1) + ' '
                  + peer.subjectInfo(QSslCertificate::CommonName).join(QString()).toLatin1());
            const bool known = !peer.isNull() && peer == m_known;
            const QByteArray body = !known ? "Forbidden" : !token ? "{\"ok\":false}"
                    : "{\"ok\":true,\"schedules\":[{\"name\":\"night\"}],\"thermostat\":{\"name\":\"Nest\"}}";
            // Kept open, like Caddy does: the client must not reuse it after an import.
            socket->write(QByteArray(!known ? "HTTP/1.1 403 Forbidden"
                                     : !token ? "HTTP/1.1 401 Unauthorized" : "HTTP/1.1 200 OK")
                          + "\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
        }
    }

    QSslCertificate m_known;
    QHash<QSslSocket *, QByteArray> m_buffers;
};

// Runs FakeMtlsServer as a process of its own, by starting the test again with serveOption():
// Qt 5.6 deadlocks when it is both ends of a TLS connection in one process.
class FakeMtls
{
public:
    static const char *serveOption() { return "--serve-mtls"; }

    FakeMtls()
    {
        m_process.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        m_process.start(QCoreApplication::arguments().first(),
                        QStringList() << QLatin1String(serveOption()));
        if (m_process.waitForReadyRead(20000))
            m_port = m_process.readLine().trimmed();
    }
    ~FakeMtls()
    {
        m_process.kill();
        m_process.waitForFinished();
    }

    QString url() const { return QStringLiteral("https://localhost:") + QString::fromLatin1(m_port); }

    // The requests so far, as "/schedules test-phone", or "/schedules " without a certificate.
    QStringList requests()
    {
        while (m_process.canReadLine())
            m_requests << QString::fromLatin1(m_process.readLine()).remove(QLatin1Char('\n'));
        return m_requests;
    }
    // Only the names on the certificates.
    QStringList certificates()
    {
        QStringList names;
        for (const QString &request : requests())
            names << request.section(QLatin1Char(' '), 1);
        return names;
    }

private:
    QProcess m_process;
    QByteArray m_port;
    QStringList m_requests;
};
