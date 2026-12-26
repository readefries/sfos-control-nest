// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

// Pretends to be the nest-schedules daemon, over plain HTTP.
class FakeService : public QTcpServer
{
    Q_OBJECT

public:
    QStringList requests;       // "GET /status"
    QList<QJsonObject> commands;
    QJsonObject thermostat;     // empty: none known
    QJsonArray schedules;
    QString lastError;
    QString token = QStringLiteral("api-token");
    QString refuse;             // answer changes with this error
    bool lagging = false;       // accept commands, but keep reporting the old values
    int delay = 0;              // before answering

    FakeService()
    {
        thermostat = QJsonDocument::fromJson(
            "{\"name\":\"Nest\",\"room\":\"\xc3\x9ander\",\"online\":true,\"mode\":\"HEAT\","
            "\"availableModes\":[\"HEAT\",\"OFF\"],\"eco\":false,\"ecoAvailable\":true,"
            "\"ecoHeatCelsius\":16.771927,\"heatCelsius\":18.72731,\"coolCelsius\":null,"
            "\"hvacStatus\":\"OFF\",\"ambientCelsius\":18.929993,\"ambientHumidityPercent\":52,"
            "\"away\":null}").object();
        connect(this, &QTcpServer::newConnection, this, [this]() {
            QTcpSocket *socket = nextPendingConnection();
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, this, [this, socket]() { read(socket); });
        });
        listen(QHostAddress::LocalHost);
    }

    QString url() const { return QStringLiteral("http://127.0.0.1:%1").arg(serverPort()); }

private:
    void read(QTcpSocket *socket)
    {
        QByteArray &buffer = m_buffers[socket];
        buffer += socket->readAll();
        for (;;) {
            const int end = buffer.indexOf("\r\n\r\n");
            if (end < 0)
                return;
            const QByteArray head = buffer.left(end);
            int length = 0;
            for (const QByteArray &line : head.split('\n')) {
                if (line.toLower().startsWith("content-length:"))
                    length = line.mid(15).trimmed().toInt();
            }
            if (buffer.size() < end + 4 + length)
                return;
            const QByteArray body = buffer.mid(end + 4, length);
            buffer.remove(0, end + 4 + length);
            const QList<QByteArray> first = head.left(head.indexOf("\r\n")).split(' ');
            const bool allowed = head.contains("Authorization: Bearer " + token.toUtf8());
            const QPair<int, QJsonObject> reply = allowed
                    ? answer(first.value(0), QString::fromLatin1(first.value(1)),
                             QJsonDocument::fromJson(body).object())
                    : failure(401, QStringLiteral("unauthorized"));
            const QByteArray json = QJsonDocument(reply.second).toJson(QJsonDocument::Compact);
            QTimer::singleShot(delay, socket, [socket, reply, json]() {
                socket->write("HTTP/1.1 " + QByteArray::number(reply.first) + " X\r\nContent-Length: "
                              + QByteArray::number(json.size()) + "\r\n\r\n" + json);
            });
        }
    }

    static QPair<int, QJsonObject> failure(int status, const QString &error)
    {
        QJsonObject json;
        json.insert(QStringLiteral("ok"), false);
        json.insert(QStringLiteral("error"), error);
        return qMakePair(status, json);
    }

    QPair<int, QJsonObject> answer(const QByteArray &verb, const QString &path, const QJsonObject &body)
    {
        requests << QString::fromLatin1(verb) + QLatin1Char(' ') + path;
        QJsonObject json;
        json.insert(QStringLiteral("ok"), true);
        if (verb == "GET" && path == QLatin1String("/status")) {
            json.insert(QStringLiteral("thermostat"),
                        thermostat.isEmpty() ? QJsonValue() : QJsonValue(thermostat));
            json.insert(QStringLiteral("lastError"), lastError);
            json.insert(QStringLiteral("updated"), QStringLiteral("2026-12-26T12:00:00Z"));
        } else if (verb == "GET" && path == QLatin1String("/schedules")) {
            json.insert(QStringLiteral("schedules"), schedules);
        } else if (!refuse.isEmpty()) {
            return failure(502, refuse);
        } else if (path == QLatin1String("/thermostat")) {
            commands << body;
            if (!lagging) {
                if (body.contains(QStringLiteral("setpoint")))
                    thermostat.insert(QStringLiteral("heatCelsius"), body.value(QStringLiteral("setpoint")));
                if (body.contains(QStringLiteral("mode")))
                    thermostat.insert(QStringLiteral("mode"),
                                      body.value(QStringLiteral("mode")).toString().toUpper());
                if (body.contains(QStringLiteral("eco")))
                    thermostat.insert(QStringLiteral("eco"), body.value(QStringLiteral("eco")));
            }
        } else if (verb == "POST" && path == QLatin1String("/schedules")) {
            schedules.append(body);
            return qMakePair(201, json);
        } else if (verb == "DELETE") {
            schedules = QJsonArray();
        } else if (verb != "PUT") {
            return failure(404, QStringLiteral("not found"));
        }
        return qMakePair(200, json);
    }

    QHash<QTcpSocket *, QByteArray> m_buffers;
};
