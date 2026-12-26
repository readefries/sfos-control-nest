// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QVariant>

class QTimer;
class Service;

// What QML sees as "nest": the thermostat, seen and controlled through the nest-schedules daemon.
//
// The thermostat is polled: every minute while the app is in front, every five while only the
// cover shows. Changes show right away and stay shown while the command is on its way and for a
// little while after, since Google reports the old value for a moment. A dragged setpoint is sent
// once it stops moving, as Google allows only a few commands a minute.
class NestClient : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

    Q_PROPERTY(bool loaded READ loaded NOTIFY thermostatChanged)
    Q_PROPERTY(QString name READ name NOTIFY thermostatChanged)
    Q_PROPERTY(QString room READ room NOTIFY thermostatChanged)
    Q_PROPERTY(bool online READ online NOTIFY thermostatChanged)
    Q_PROPERTY(double ambient READ ambient NOTIFY thermostatChanged)
    Q_PROPERTY(int humidity READ humidity NOTIFY thermostatChanged)
    Q_PROPERTY(double setpoint READ setpoint NOTIFY thermostatChanged)
    Q_PROPERTY(QString mode READ mode NOTIFY thermostatChanged)
    Q_PROPERTY(QStringList availableModes READ availableModes NOTIFY thermostatChanged)
    Q_PROPERTY(bool heatingOn READ heatingOn NOTIFY thermostatChanged)
    Q_PROPERTY(bool eco READ eco NOTIFY thermostatChanged)
    Q_PROPERTY(bool ecoAvailable READ ecoAvailable NOTIFY thermostatChanged)
    Q_PROPERTY(double ecoHeat READ ecoHeat NOTIFY thermostatChanged)
    Q_PROPERTY(QString hvac READ hvac NOTIFY thermostatChanged)
    Q_PROPERTY(bool canChangeSetpoint READ canChangeSetpoint NOTIFY thermostatChanged)
    Q_PROPERTY(QDateTime lastUpdate READ lastUpdate NOTIFY thermostatChanged)
    Q_PROPERTY(double minSetpoint READ minSetpoint CONSTANT)
    Q_PROPERTY(double maxSetpoint READ maxSetpoint CONSTANT)

public:
    explicit NestClient(Service *service, QObject *parent = nullptr);

    bool busy() const { return m_requests > 0; }
    QString error() const { return m_error; }

    bool loaded() const { return m_loaded; }
    QString name() const { return m_name; }
    QString room() const { return m_room; }
    bool online() const { return m_online; }
    double ambient() const { return m_ambient; }   // NaN when unknown
    int humidity() const { return m_humidity; }    // -1 when unknown
    double setpoint() const;                       // NaN when unknown
    QString mode() const;
    QStringList availableModes() const { return m_modes; }
    bool heatingOn() const { return mode() == QLatin1String("HEAT"); }
    bool eco() const;
    bool ecoAvailable() const { return m_ecoAvailable; }
    double ecoHeat() const { return m_ecoHeat; }
    QString hvac() const { return m_hvac; }
    bool canChangeSetpoint() const;
    QDateTime lastUpdate() const { return m_lastUpdate; }   // when the daemon last heard from Google
    double minSetpoint() const { return 9.0; }
    double maxSetpoint() const { return 32.0; }

    // Rounds to the thermostat's half degrees, within its range.
    static double roundSetpoint(double celsius);

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setSetpoint(double celsius);
    Q_INVOKABLE void stepSetpoint(double delta);
    Q_INVOKABLE void setHeatingOn(bool on);
    Q_INVOKABLE void setEco(bool on);

    void setApplicationActive(bool active);

    // For tests.
    void setCommandDelay(int msec);
    void setHoldTime(int msec) { m_holdTime = msec; }

signals:
    void busyChanged();
    void errorChanged();
    void thermostatChanged();

private:
    void addRequests(int count);
    // A refused command stays shown for a while; a good refresh doesn't hide it.
    void setError(const QString &error, bool fromCommand = false);
    void setRefreshError(const QString &error);

    void apply(const QJsonObject &thermostat);
    void clearThermostat();

    // A value shown before the thermostat reports it.
    struct Hold
    {
        QVariant value;
        int generation = 0;
        bool sending = true;
        QDateTime until;
    };
    void hold(const QString &field, const QVariant &value);
    QVariant held(const QString &field, const QVariant &reported) const;
    // field is what the hold and the daemon's command are called: setpoint, mode or eco.
    void sendCommand(const QString &field, const QJsonValue &value);
    void sendSetpoint();
    void updatePolling();

    Service *m_service;
    int m_requests = 0;
    QString m_error;
    bool m_errorFromCommand = false;
    bool m_refreshing = false;
    int m_connection = 0;   // counts changes of address, token and certificate
    bool m_active = false;
    int m_holdTime = 20000;
    QDateTime m_lastTry;

    QTimer *m_pollTimer;
    QTimer *m_setpointTimer;
    QHash<QString, Hold> m_holds;
    int m_generation = 0;

    bool m_loaded = false;
    QString m_name;
    QString m_room;
    bool m_online = false;
    double m_ambient;
    int m_humidity = -1;
    double m_setpoint;
    QString m_mode;
    QStringList m_modes;
    bool m_eco = false;
    bool m_ecoAvailable = false;
    double m_ecoHeat;
    QString m_hvac;
    QDateTime m_lastUpdate;
};
