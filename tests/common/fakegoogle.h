// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

// A pretend Google for the tests: OAuth's token endpoint and the bits of the Smart Device
// Management API the app uses, with one thermostat from device.json.

#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>
#include <QUrlQuery>

class FakeGoogle : public QObject
{
    Q_OBJECT
public:
    QString projectId = QStringLiteral("test-project");
    QString code = QStringLiteral("good-code");
    QString refreshToken = QStringLiteral("good-refresh");
    QJsonObject device;

    int unauthorized = 0;       // answer the next API requests with 401
    bool lagging = false;       // accept commands without changing the device yet
    bool shareDevice = true;    // whether the device list has the thermostat
    int expiresIn = 3599;       // access token lifetime the token endpoint reports
    bool rotateRefreshToken = false;    // hand out a new refresh token on every refresh

    int tokenRequests = 0;
    QUrlQuery lastTokenForm;
    QStringList apiRequests;    // "GET path", "POST path"
    QList<QJsonObject> commands;
    QStringList bearers;

    FakeGoogle()
    {
        QFile file(QStringLiteral(FIXTURE_DIR "/device.json"));
        file.open(QIODevice::ReadOnly);
        device = QJsonDocument::fromJson(file.readAll()).object();
        connect(&m_server, &QTcpServer::newConnection, this, &FakeGoogle::onConnection);
        m_server.listen(QHostAddress::LocalHost);
    }

    QUrl tokenUrl() const { return base(QStringLiteral("/token")); }
    QUrl consentBase() const { return base(QStringLiteral("/partnerconnections")); }
    QUrl apiBase() const { return base(QStringLiteral("/v1/")); }
    QString deviceName() const { return device.value(QStringLiteral("name")).toString(); }

    QJsonObject traits() const { return device.value(QStringLiteral("traits")).toObject(); }
    QJsonObject trait(const char *name) const
    {
        return traits().value(QStringLiteral("sdm.devices.traits.") + QLatin1String(name)).toObject();
    }
    void setTrait(const char *name, const QJsonObject &value)
    {
        QJsonObject t = traits();
        t.insert(QStringLiteral("sdm.devices.traits.") + QLatin1String(name), value);
        device.insert(QStringLiteral("traits"), t);
    }
    void setTraitValue(const char *name, const char *field, const QJsonValue &value)
    {
        QJsonObject t = trait(name);
        if (value.isUndefined())
            t.remove(QLatin1String(field));
        else
            t.insert(QLatin1String(field), value);
        setTrait(name, t);
    }

private:
    QUrl base(const QString &path) const
    {
        return QUrl(QStringLiteral("http://127.0.0.1:%1%2").arg(m_server.serverPort()).arg(path));
    }

    void onConnection()
    {
        while (m_server.hasPendingConnections()) {
            QTcpSocket *socket = m_server.nextPendingConnection();
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, this, [this, socket]() { onData(socket); });
        }
    }

    void onData(QTcpSocket *socket)
    {
        QByteArray &buffer = m_buffers[socket];
        buffer += socket->readAll();
        const int end = buffer.indexOf("\r\n\r\n");
        if (end < 0)
            return;
        const QByteArray head = buffer.left(end);
        int length = 0;
        for (const QByteArray &line : head.split('\n')) {
            const QByteArray l = line.trimmed();
            if (l.toLower().startsWith("content-length:"))
                length = l.mid(15).trimmed().toInt();
        }
        if (buffer.size() < end + 4 + length)
            return;
        const QByteArray body = buffer.mid(end + 4, length);
        const QList<QByteArray> lines = head.split('\n');
        const QList<QByteArray> request = lines.first().trimmed().split(' ');
        QByteArray bearer;
        for (const QByteArray &line : lines) {
            if (line.toLower().startsWith("authorization: bearer "))
                bearer = line.mid(22).trimmed();
        }
        m_buffers.remove(socket);
        handle(socket, request.value(0), QString::fromLatin1(request.value(1)), bearer, body);
    }

    void reply(QTcpSocket *socket, int status, const QJsonObject &json)
    {
        const QByteArray body = QJsonDocument(json).toJson(QJsonDocument::Compact);
        socket->write("HTTP/1.1 " + QByteArray::number(status) + " X\r\n"
                      "Content-Type: application/json\r\n"
                      "Content-Length: " + QByteArray::number(body.size()) + "\r\n"
                      "Connection: close\r\n\r\n" + body);
        socket->disconnectFromHost();
    }

    static QJsonObject apiError(int code, const char *status, const char *message)
    {
        QJsonObject e;
        e.insert(QStringLiteral("code"), code);
        e.insert(QStringLiteral("status"), QLatin1String(status));
        e.insert(QStringLiteral("message"), QLatin1String(message));
        QJsonObject o;
        o.insert(QStringLiteral("error"), e);
        return o;
    }

    void handle(QTcpSocket *socket, const QByteArray &verb, const QString &target,
                const QByteArray &bearer, const QByteArray &body)
    {
        const QString path = QUrl(target).path();
        if (path == QLatin1String("/token")) {
            ++tokenRequests;
            lastTokenForm = QUrlQuery(QString::fromUtf8(body));
            const QString grant = lastTokenForm.queryItemValue(QStringLiteral("grant_type"));
            QJsonObject o;
            const bool good = grant == QLatin1String("authorization_code")
                    ? lastTokenForm.queryItemValue(QStringLiteral("code")) == code
                    : lastTokenForm.queryItemValue(QStringLiteral("refresh_token")) == refreshToken;
            if (!good) {
                o.insert(QStringLiteral("error"), QStringLiteral("invalid_grant"));
                o.insert(QStringLiteral("error_description"), QStringLiteral("Bad Request"));
                reply(socket, 400, o);
                return;
            }
            o.insert(QStringLiteral("access_token"), QStringLiteral("access-%1").arg(tokenRequests));
            o.insert(QStringLiteral("expires_in"), expiresIn);
            if (grant == QLatin1String("authorization_code")) {
                o.insert(QStringLiteral("refresh_token"), refreshToken);
            } else if (rotateRefreshToken) {
                refreshToken = QStringLiteral("rotated-%1").arg(tokenRequests);
                o.insert(QStringLiteral("refresh_token"), refreshToken);
            }
            reply(socket, 200, o);
            return;
        }

        const QString api = path.mid(4);    // after "/v1/"
        apiRequests.append(QString::fromLatin1(verb) + QLatin1Char(' ') + api);
        bearers.append(QString::fromLatin1(bearer));
        if (unauthorized > 0) {
            --unauthorized;
            reply(socket, 401, apiError(401, "UNAUTHENTICATED", "Request had invalid authentication credentials."));
            return;
        }
        if (verb == "GET" && api == QStringLiteral("enterprises/%1/devices").arg(projectId)) {
            QJsonArray devices;
            if (shareDevice)
                devices.append(device);
            QJsonObject o;
            o.insert(QStringLiteral("devices"), devices);
            reply(socket, 200, o);
        } else if (verb == "GET" && api == deviceName()) {
            if (shareDevice)
                reply(socket, 200, device);
            else
                reply(socket, 404, apiError(404, "NOT_FOUND", "Device not found."));
        } else if (verb == "POST" && api == deviceName() + QStringLiteral(":executeCommand")) {
            const QJsonObject command = QJsonDocument::fromJson(body).object();
            commands.append(command);
            execute(socket, command);
        } else {
            reply(socket, 404, apiError(404, "NOT_FOUND", "Not found."));
        }
    }

    void execute(QTcpSocket *socket, const QJsonObject &command)
    {
        const QString name = command.value(QStringLiteral("command")).toString();
        const QJsonObject params = command.value(QStringLiteral("params")).toObject();
        const QString mode = trait("ThermostatMode").value(QStringLiteral("mode")).toString();
        const QString eco = trait("ThermostatEco").value(QStringLiteral("mode")).toString();
        if (name == QLatin1String("sdm.devices.commands.ThermostatTemperatureSetpoint.SetHeat")) {
            if (eco == QLatin1String("MANUAL_ECO") || mode != QLatin1String("HEAT")) {
                reply(socket, 400, apiError(400, "FAILED_PRECONDITION", "Command not allowed in current thermostat mode."));
                return;
            }
            if (!lagging)
                setTraitValue("ThermostatTemperatureSetpoint", "heatCelsius", params.value(QStringLiteral("heatCelsius")));
        } else if (name == QLatin1String("sdm.devices.commands.ThermostatMode.SetMode")) {
            if (!lagging) {
                setTraitValue("ThermostatMode", "mode", params.value(QStringLiteral("mode")));
                if (params.value(QStringLiteral("mode")).toString() == QLatin1String("OFF"))
                    setTrait("ThermostatTemperatureSetpoint", QJsonObject());
            }
        } else if (name == QLatin1String("sdm.devices.commands.ThermostatEco.SetMode")) {
            if (!lagging)
                setTraitValue("ThermostatEco", "mode", params.value(QStringLiteral("mode")));
        } else {
            reply(socket, 400, apiError(400, "INVALID_ARGUMENT", "Unknown command."));
            return;
        }
        reply(socket, 200, QJsonObject());
    }

    QTcpServer m_server;
    QHash<QTcpSocket *, QByteArray> m_buffers;
};
