// SPDX-License-Identifier: AGPL-3.0-or-later
#include "nestclient.h"
#include "service.h"

#include <QJsonArray>
#include <QTimer>
#include <QtMath>

namespace {

const int ActivePoll = 60 * 1000;
const int BackgroundPoll = 5 * 60 * 1000;

double number(const QJsonValue &value)
{
    return value.isDouble() ? value.toDouble() : qQNaN();
}

} // namespace

NestClient::NestClient(Service *service, QObject *parent)
    : QObject(parent)
    , m_service(service)
    , m_pollTimer(new QTimer(this))
    , m_setpointTimer(new QTimer(this))
    , m_ambient(qQNaN())
    , m_setpoint(qQNaN())
    , m_ecoHeat(qQNaN())
{
    connect(m_service, &Service::changed, this, [this]() {
        ++m_connection;
        m_refreshing = false;
        clearThermostat();
        setError(QString());
        updatePolling();
        refresh();
    });
    connect(m_pollTimer, &QTimer::timeout, this, &NestClient::refresh);
    m_setpointTimer->setSingleShot(true);
    m_setpointTimer->setInterval(1000);
    connect(m_setpointTimer, &QTimer::timeout, this, &NestClient::sendSetpoint);
    updatePolling();
}

double NestClient::setpoint() const
{
    return held(QStringLiteral("setpoint"), m_setpoint).toDouble();
}

QString NestClient::mode() const
{
    return held(QStringLiteral("mode"), m_mode).toString();
}

bool NestClient::eco() const
{
    return held(QStringLiteral("eco"), m_eco).toBool();
}

bool NestClient::canChangeSetpoint() const
{
    // Google refuses a setpoint while the thermostat is off or in eco.
    return m_loaded && m_online && heatingOn() && !eco();
}

double NestClient::roundSetpoint(double celsius)
{
    return qBound(9.0, qRound(celsius * 2.0) / 2.0, 32.0);
}

void NestClient::setCommandDelay(int msec)
{
    m_setpointTimer->setInterval(msec);
}

void NestClient::addRequests(int count)
{
    const bool wasBusy = busy();
    m_requests += count;
    if (busy() != wasBusy)
        emit busyChanged();
}

void NestClient::setError(const QString &error, bool fromCommand)
{
    m_errorFromCommand = fromCommand && !error.isEmpty();
    if (error == m_error)
        return;
    m_error = error;
    emit errorChanged();
}

void NestClient::setRefreshError(const QString &error)
{
    if (!error.isEmpty() || !m_errorFromCommand)
        setError(error);
}

// --- The thermostat -------------------------------------------------------------------------------

void NestClient::refresh()
{
    if (!m_service->configured() || m_refreshing)
        return;
    m_refreshing = true;
    m_lastTry = QDateTime::currentDateTimeUtc();
    addRequests(1);
    const int connection = m_connection;
    m_service->request("GET", QStringLiteral("/status"), QJsonObject(), this,
                       [this, connection](const Service::Result &result) {
        addRequests(-1);
        if (connection != m_connection)
            return;     // from before the settings changed
        m_refreshing = false;
        if (!result.ok()) {
            setRefreshError(result.error);
            return;
        }
        // When Google doesn't answer the daemon, this is the last it knew, with an error.
        const QJsonObject thermostat = result.json.value(QStringLiteral("thermostat")).toObject();
        const QString trouble = result.json.value(QStringLiteral("lastError")).toString();
        m_lastUpdate = QDateTime::fromString(result.json.value(QStringLiteral("updated")).toString(),
                                             Qt::ISODate).toLocalTime();
        if (!thermostat.isEmpty())
            apply(thermostat);
        setRefreshError(thermostat.isEmpty() && trouble.isEmpty() ? tr("The service has no thermostat")
                                                                  : trouble);
    });
}

void NestClient::apply(const QJsonObject &thermostat)
{
    m_name = thermostat.value(QStringLiteral("name")).toString();
    m_room = thermostat.value(QStringLiteral("room")).toString();
    m_online = thermostat.value(QStringLiteral("online")).toBool();
    m_ambient = number(thermostat.value(QStringLiteral("ambientCelsius")));
    const double humidity = number(thermostat.value(QStringLiteral("ambientHumidityPercent")));
    m_humidity = qIsNaN(humidity) ? -1 : qRound(humidity);
    m_mode = thermostat.value(QStringLiteral("mode")).toString();
    m_modes.clear();
    for (const QJsonValue &mode : thermostat.value(QStringLiteral("availableModes")).toArray())
        m_modes.append(mode.toString());
    m_eco = thermostat.value(QStringLiteral("eco")).toBool();
    m_ecoAvailable = thermostat.value(QStringLiteral("ecoAvailable")).toBool();
    m_ecoHeat = number(thermostat.value(QStringLiteral("ecoHeatCelsius")));
    m_hvac = thermostat.value(QStringLiteral("hvacStatus")).toString();
    // Absent while off or in eco: keep showing the last one.
    const double heat = number(thermostat.value(QStringLiteral("heatCelsius")));
    if (!qIsNaN(heat))
        m_setpoint = heat;

    // Drop holds the thermostat has caught up with, or that have run out.
    const QDateTime now = QDateTime::currentDateTimeUtc();
    for (auto it = m_holds.begin(); it != m_holds.end();) {
        const Hold &h = it.value();
        bool caughtUp;
        if (it.key() == QLatin1String("setpoint"))
            caughtUp = qAbs(roundSetpoint(m_setpoint) - h.value.toDouble()) < 0.01;
        else if (it.key() == QLatin1String("mode"))
            caughtUp = m_mode == h.value.toString();
        else
            caughtUp = m_eco == h.value.toBool();
        if (!h.sending && (caughtUp || now >= h.until))
            it = m_holds.erase(it);
        else
            ++it;
    }

    m_loaded = true;
    emit thermostatChanged();
}

void NestClient::clearThermostat()
{
    m_setpointTimer->stop();
    m_holds.clear();
    m_loaded = false;
    m_name.clear();
    m_room.clear();
    m_online = false;
    m_ambient = qQNaN();
    m_humidity = -1;
    m_setpoint = qQNaN();
    m_mode.clear();
    m_modes.clear();
    m_eco = false;
    m_ecoAvailable = false;
    m_ecoHeat = qQNaN();
    m_hvac.clear();
    m_lastUpdate = QDateTime();
    emit thermostatChanged();
}

// --- Commands -------------------------------------------------------------------------------------

void NestClient::hold(const QString &field, const QVariant &value)
{
    Hold h;
    h.value = value;
    h.generation = ++m_generation;
    m_holds.insert(field, h);
    emit thermostatChanged();
}

QVariant NestClient::held(const QString &field, const QVariant &reported) const
{
    const auto it = m_holds.constFind(field);
    return it == m_holds.constEnd() ? reported : it.value().value;
}

void NestClient::setSetpoint(double celsius)
{
    if (!canChangeSetpoint() || qIsNaN(celsius))
        return;
    const double value = roundSetpoint(celsius);
    if (qAbs(value - setpoint()) < 0.01 && !m_holds.contains(QStringLiteral("setpoint")))
        return;
    hold(QStringLiteral("setpoint"), value);
    m_setpointTimer->start();
}

void NestClient::stepSetpoint(double delta)
{
    const double current = setpoint();
    if (qIsNaN(current))
        return;
    setSetpoint(roundSetpoint(current) + delta);
}

void NestClient::sendSetpoint()
{
    sendCommand(QStringLiteral("setpoint"), setpoint());
}

void NestClient::setHeatingOn(bool on)
{
    const QString value = on ? QStringLiteral("HEAT") : QStringLiteral("OFF");
    if (!m_loaded || value == mode() || !m_modes.contains(value))
        return;
    hold(QStringLiteral("mode"), value);
    sendCommand(QStringLiteral("mode"), value.toLower());
}

void NestClient::setEco(bool on)
{
    if (!m_loaded || on == eco() || !m_ecoAvailable)
        return;
    hold(QStringLiteral("eco"), on);
    sendCommand(QStringLiteral("eco"), on);
}

void NestClient::sendCommand(const QString &field, const QJsonValue &value)
{
    const int generation = m_holds.value(field).generation;
    QJsonObject body;
    body.insert(field, value);
    addRequests(1);
    m_service->request("POST", QStringLiteral("/thermostat"), body, this,
                       [this, field, generation](const Service::Result &result) {
        addRequests(-1);
        auto it = m_holds.find(field);
        const bool current = it != m_holds.end() && it.value().generation == generation;
        if (!result.ok()) {
            if (current) {
                m_holds.erase(it);
                emit thermostatChanged();
            }
            const QString error = result.error;
            setError(error, true);
            QTimer::singleShot(10000, this, [this, error]() {
                if (m_errorFromCommand && m_error == error)
                    setError(QString());
            });
            refresh();
            return;
        }
        setError(QString());
        if (current) {
            it.value().sending = false;
            it.value().until = QDateTime::currentDateTimeUtc().addMSecs(m_holdTime);
        }
        // Have a look once the thermostat has had a moment.
        QTimer::singleShot(qMin(m_holdTime / 4, 5000), this, &NestClient::refresh);
    });
}

void NestClient::setApplicationActive(bool active)
{
    m_active = active;
    updatePolling();
    if (active && (!m_lastTry.isValid() || m_lastTry.secsTo(QDateTime::currentDateTimeUtc()) > 30))
        refresh();
}

void NestClient::updatePolling()
{
    if (!m_service->configured()) {
        m_pollTimer->stop();
        return;
    }
    const int interval = m_active ? ActivePoll : BackgroundPoll;
    if (m_pollTimer->interval() != interval || !m_pollTimer->isActive())
        m_pollTimer->start(interval);
}
