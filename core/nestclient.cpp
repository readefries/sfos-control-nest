// SPDX-License-Identifier: AGPL-3.0-or-later
#include "nestclient.h"
#include "settingspath.h"
#include "nestauth.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QtMath>

namespace {

const int ActivePoll = 60 * 1000;
const int BackgroundPoll = 5 * 60 * 1000;

const char KeyProject[] = "credentials/projectId";
const char KeyClient[] = "credentials/clientId";
const char KeySecret[] = "credentials/clientSecret";
const char KeyRefresh[] = "auth/refreshToken";
const char KeyDevice[] = "device/name";

QString key(const char *k)
{
    return QString::fromLatin1(k);
}

QJsonObject trait(const QJsonObject &traits, const char *name)
{
    return traits.value(QStringLiteral("sdm.devices.traits.") + QLatin1String(name)).toObject();
}

QStringList strings(const QJsonValue &value)
{
    QStringList list;
    for (const QJsonValue &v : value.toArray())
        list.append(v.toString());
    return list;
}

} // namespace

NestClient::NestClient(const QString &settingsPath, QObject *parent)
    : QObject(parent)
    , m_settings(new QSettings(settingsPath.isEmpty() ? defaultSettingsPath() : settingsPath,
                               QSettings::IniFormat, this))
    , m_nam(new QNetworkAccessManager(this))
    , m_auth(new NestAuth(m_nam, this))
    , m_apiBase(QStringLiteral("https://smartdevicemanagement.googleapis.com/v1/"))
    , m_loginPort(NestAuth::DefaultPort)
    , m_pollTimer(new QTimer(this))
    , m_setpointTimer(new QTimer(this))
    , m_ambient(qQNaN())
    , m_setpoint(qQNaN())
    , m_ecoHeat(qQNaN())
{
    m_auth->setCredentials(m_settings->value(key(KeyProject)).toString(),
                           m_settings->value(key(KeyClient)).toString(),
                           m_settings->value(key(KeySecret)).toString());
    m_auth->setRefreshToken(m_settings->value(key(KeyRefresh)).toString());
    m_deviceName = m_settings->value(key(KeyDevice)).toString();

    connect(m_auth, &NestAuth::refreshTokenChanged, this, [this]() {
        if (m_auth->refreshToken().isEmpty())
            m_settings->remove(key(KeyRefresh));
        else
            m_settings->setValue(key(KeyRefresh), m_auth->refreshToken());
        m_settings->sync();
        emit signedInChanged();
        updatePolling();
    });
    connect(m_auth, &NestAuth::loginPendingChanged, this, &NestClient::loginPendingChanged);
    connect(m_auth, &NestAuth::loginFailed, this, [this](const QString &error) {
        setError(error);
        emit loginFailed(error);
    });
    connect(m_auth, &NestAuth::loggedIn, this, [this]() {
        setError(QString());
        // The user may have picked other devices this time.
        m_deviceName.clear();
        m_settings->remove(key(KeyDevice));
        clearThermostat();
        emit loggedIn();
        refresh();
    });
    connect(m_auth, &NestAuth::signedOut, this, [this](const QString &reason) {
        clearThermostat();
        setError(reason);
    });

    m_pollTimer->setInterval(ActivePoll);
    connect(m_pollTimer, &QTimer::timeout, this, &NestClient::refresh);
    m_setpointTimer->setSingleShot(true);
    m_setpointTimer->setInterval(1000);
    connect(m_setpointTimer, &QTimer::timeout, this, &NestClient::sendSetpoint);
    updatePolling();
}

NestClient::~NestClient() = default;

bool NestClient::configured() const
{
    return !m_auth->projectId().isEmpty() && !m_auth->clientId().isEmpty()
            && !m_auth->clientSecret().isEmpty();
}

QString NestClient::projectId() const { return m_auth->projectId(); }
QString NestClient::clientId() const { return m_auth->clientId(); }
bool NestClient::hasClientSecret() const { return !m_auth->clientSecret().isEmpty(); }
bool NestClient::signedIn() const { return !m_auth->refreshToken().isEmpty(); }
bool NestClient::loginPending() const { return m_auth->loginPending(); }

QString NestClient::redirectUri() const
{
    return QStringLiteral("http://127.0.0.1:%1/").arg(NestAuth::DefaultPort);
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
    return held(QStringLiteral("eco"), m_ecoMode).toString() == QLatin1String("MANUAL_ECO");
}

bool NestClient::canChangeSetpoint() const
{
    // The API refuses a setpoint while the thermostat is off or in eco.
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

// --- Credentials and sign in -------------------------------------------------------------------

void NestClient::setCredentials(const QString &projectId, const QString &clientId,
                                const QString &clientSecret)
{
    const QString secret = clientSecret.trimmed().isEmpty() ? m_auth->clientSecret() : clientSecret;
    const bool wasSignedIn = signedIn();
    m_auth->setCredentials(projectId, clientId, secret);
    m_settings->setValue(key(KeyProject), m_auth->projectId());
    m_settings->setValue(key(KeyClient), m_auth->clientId());
    m_settings->setValue(key(KeySecret), m_auth->clientSecret());
    m_settings->sync();
    if (wasSignedIn && !signedIn()) {
        m_deviceName.clear();
        m_settings->remove(key(KeyDevice));
        clearThermostat();
    }
    emit credentialsChanged();
}

QString NestClient::findClientSecretFile() const
{
    QFileInfo newest;
    const QStringList dirs = QStringList()
            << QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)
            << QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    for (const QString &dir : dirs) {
        const QFileInfoList files = QDir(dir).entryInfoList(
                    QStringList() << QStringLiteral("client_secret_*.json"), QDir::Files);
        for (const QFileInfo &file : files) {
            if (!newest.exists() || file.lastModified() > newest.lastModified())
                newest = file;
        }
    }
    return newest.exists() ? newest.absoluteFilePath() : QString();
}

QVariantMap NestClient::readClientSecretFile(const QString &path) const
{
    QVariantMap result;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        result.insert(QStringLiteral("error"), file.errorString());
        return result;
    }
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    QJsonObject client = root.value(QStringLiteral("web")).toObject();
    if (client.isEmpty())
        client = root.value(QStringLiteral("installed")).toObject();
    const QString id = client.value(QStringLiteral("client_id")).toString();
    const QString secret = client.value(QStringLiteral("client_secret")).toString();
    if (id.isEmpty() || secret.isEmpty()) {
        result.insert(QStringLiteral("error"), tr("Not an OAuth client file"));
        return result;
    }
    result.insert(QStringLiteral("clientId"), id);
    result.insert(QStringLiteral("clientSecret"), secret);
    return result;
}

QString NestClient::beginLogin()
{
    if (!configured()) {
        setError(tr("Enter the project ID, client ID and client secret first"));
        return QString();
    }
    setError(QString());
    return m_auth->beginLogin(m_loginPort).toString(QUrl::FullyEncoded);
}

bool NestClient::finishLogin(const QString &redirectedUrl)
{
    return m_auth->finishLogin(redirectedUrl);
}

void NestClient::cancelLogin()
{
    m_auth->cancelLogin();
}

void NestClient::signOut()
{
    m_auth->setRefreshToken(QString());
    m_deviceName.clear();
    m_settings->remove(key(KeyDevice));
    m_settings->sync();
    clearThermostat();
    setError(QString());
}

// --- Requests -------------------------------------------------------------------------------------

void NestClient::api(const QByteArray &verb, const QString &path, const QJsonObject &body,
                     const ApiCallback &done, bool retried)
{
    requestStarted();
    m_auth->withAccessToken([=](const QString &token, const QString &error) {
        if (token.isEmpty()) {
            requestFinished();
            NestHttp::Result result;
            result.errorCode = QStringLiteral("NOT_SIGNED_IN");
            result.errorMessage = error;
            done(result);
            return;
        }
        QNetworkRequest request(QUrl(m_apiBase.toString() + path));
        request.setRawHeader("Authorization", "Bearer " + token.toUtf8());
        QNetworkReply *reply;
        if (verb == "GET") {
            reply = m_nam->get(request);
        } else {
            request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
            reply = m_nam->post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
        }
        NestHttp::setTimeout(reply);
        connect(reply, &QNetworkReply::finished, this, [=]() {
            reply->deleteLater();
            requestFinished();
            const NestHttp::Result result = NestHttp::read(reply);
            if (result.status == 401 && !retried) {
                m_auth->invalidateAccessToken();
                api(verb, path, body, done, true);
                return;
            }
            done(result);
        });
    });
}

void NestClient::requestStarted()
{
    if (m_requests++ == 0)
        emit busyChanged();
}

void NestClient::requestFinished()
{
    if (--m_requests == 0)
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

void NestClient::clearRefreshError()
{
    if (!m_errorFromCommand)
        setError(QString());
}

// --- The thermostat -------------------------------------------------------------------------------

void NestClient::refresh()
{
    if (!signedIn() || !configured() || m_refreshing)
        return;
    if (m_deviceName.isEmpty()) {
        listDevices();
        return;
    }
    m_refreshing = true;
    api("GET", m_deviceName, QJsonObject(), [this](const NestHttp::Result &result) {
        m_refreshing = false;
        if (result.status == 404 || result.status == 403) {
            // No longer shared with the app: look again.
            m_deviceName.clear();
            m_settings->remove(key(KeyDevice));
            listDevices();
            return;
        }
        if (!result.ok()) {
            setError(result.errorMessage);
            return;
        }
        clearRefreshError();
        applyDevice(result.json);
    });
}

void NestClient::listDevices()
{
    m_refreshing = true;
    const QString path = QStringLiteral("enterprises/%1/devices").arg(m_auth->projectId());
    api("GET", path, QJsonObject(), [this](const NestHttp::Result &result) {
        m_refreshing = false;
        if (!result.ok()) {
            setError(result.errorMessage);
            return;
        }
        for (const QJsonValue &value : result.json.value(QStringLiteral("devices")).toArray()) {
            const QJsonObject device = value.toObject();
            if (device.value(QStringLiteral("type")).toString()
                    == QLatin1String("sdm.devices.types.THERMOSTAT")) {
                m_deviceName = device.value(QStringLiteral("name")).toString();
                m_settings->setValue(key(KeyDevice), m_deviceName);
                m_settings->sync();
                clearRefreshError();
                applyDevice(device);
                return;
            }
        }
        clearThermostat();
        setError(tr("No thermostat was shared with the app. Sign in again and pick it."));
    });
}

void NestClient::applyDevice(const QJsonObject &device)
{
    const QJsonObject traits = device.value(QStringLiteral("traits")).toObject();
    m_name = trait(traits, "Info").value(QStringLiteral("customName")).toString();
    const QJsonArray parents = device.value(QStringLiteral("parentRelations")).toArray();
    m_room = parents.isEmpty() ? QString()
                               : parents.first().toObject().value(QStringLiteral("displayName")).toString();
    if (m_name.isEmpty())
        m_name = m_room.isEmpty() ? tr("Thermostat") : m_room;
    m_online = trait(traits, "Connectivity").value(QStringLiteral("status")).toString()
            == QLatin1String("ONLINE");

    const QJsonValue ambient = trait(traits, "Temperature").value(QStringLiteral("ambientTemperatureCelsius"));
    m_ambient = ambient.isDouble() ? ambient.toDouble() : qQNaN();
    const QJsonValue humidity = trait(traits, "Humidity").value(QStringLiteral("ambientHumidityPercent"));
    m_humidity = humidity.isDouble() ? qRound(humidity.toDouble()) : -1;

    const QJsonObject mode = trait(traits, "ThermostatMode");
    m_mode = mode.value(QStringLiteral("mode")).toString();
    m_modes = strings(mode.value(QStringLiteral("availableModes")));

    const QJsonObject eco = trait(traits, "ThermostatEco");
    m_ecoMode = eco.value(QStringLiteral("mode")).toString();
    m_ecoModes = strings(eco.value(QStringLiteral("availableModes")));
    const QJsonValue ecoHeat = eco.value(QStringLiteral("heatCelsius"));
    m_ecoHeat = ecoHeat.isDouble() ? ecoHeat.toDouble() : qQNaN();

    m_hvac = trait(traits, "ThermostatHvac").value(QStringLiteral("status")).toString();

    // Absent while off or in eco: keep showing the last one.
    const QJsonValue heat = trait(traits, "ThermostatTemperatureSetpoint").value(QStringLiteral("heatCelsius"));
    if (heat.isDouble())
        m_setpoint = heat.toDouble();

    // Drop holds the thermostat has caught up with, or that have run out.
    const QDateTime now = QDateTime::currentDateTimeUtc();
    for (auto it = m_holds.begin(); it != m_holds.end();) {
        const Hold &h = it.value();
        QVariant reported;
        if (it.key() == QLatin1String("setpoint"))
            reported = roundSetpoint(m_setpoint);
        else if (it.key() == QLatin1String("mode"))
            reported = m_mode;
        else
            reported = m_ecoMode;
        const bool caughtUp = it.key() == QLatin1String("setpoint")
                ? qAbs(reported.toDouble() - h.value.toDouble()) < 0.01
                : reported == h.value;
        if (!h.sending && (caughtUp || now >= h.until))
            it = m_holds.erase(it);
        else
            ++it;
    }

    m_loaded = true;
    m_lastUpdate = QDateTime::currentDateTime();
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
    m_ecoMode.clear();
    m_ecoModes.clear();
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
    QJsonObject params;
    params.insert(QStringLiteral("heatCelsius"), setpoint());
    sendCommand(QStringLiteral("setpoint"),
                QStringLiteral("ThermostatTemperatureSetpoint.SetHeat"), params);
}

void NestClient::setHeatingOn(bool on)
{
    const QString value = on ? QStringLiteral("HEAT") : QStringLiteral("OFF");
    if (!m_loaded || value == mode() || !m_modes.contains(value))
        return;
    hold(QStringLiteral("mode"), value);
    QJsonObject params;
    params.insert(QStringLiteral("mode"), value);
    sendCommand(QStringLiteral("mode"), QStringLiteral("ThermostatMode.SetMode"), params);
}

void NestClient::setEco(bool on)
{
    const QString value = on ? QStringLiteral("MANUAL_ECO") : QStringLiteral("OFF");
    if (!m_loaded || on == eco() || !m_ecoModes.contains(value))
        return;
    hold(QStringLiteral("eco"), value);
    QJsonObject params;
    params.insert(QStringLiteral("mode"), value);
    sendCommand(QStringLiteral("eco"), QStringLiteral("ThermostatEco.SetMode"), params);
}

void NestClient::sendCommand(const QString &field, const QString &command,
                             const QJsonObject &params)
{
    const int generation = m_holds.value(field).generation;
    QJsonObject body;
    body.insert(QStringLiteral("command"), QStringLiteral("sdm.devices.commands.") + command);
    body.insert(QStringLiteral("params"), params);
    api("POST", m_deviceName + QStringLiteral(":executeCommand"), body,
        [this, field, generation](const NestHttp::Result &result) {
        auto it = m_holds.find(field);
        const bool current = it != m_holds.end() && it.value().generation == generation;
        if (!result.ok()) {
            if (current) {
                m_holds.erase(it);
                emit thermostatChanged();
            }
            const QString error = result.errorMessage;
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
    if (active && signedIn()
            && (!m_lastUpdate.isValid() || m_lastUpdate.secsTo(QDateTime::currentDateTime()) > 30))
        refresh();
}

void NestClient::updatePolling()
{
    if (!signedIn()) {
        m_pollTimer->stop();
        return;
    }
    const int interval = m_active ? ActivePoll : BackgroundPoll;
    if (m_pollTimer->interval() != interval || !m_pollTimer->isActive())
        m_pollTimer->start(interval);
}
