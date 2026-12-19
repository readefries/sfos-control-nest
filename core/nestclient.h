// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "nesthttp.h"

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QUrl>
#include <QVariant>
#include <QVariantMap>

#include <functional>

class NestAuth;
class QNetworkAccessManager;
class QSettings;
class QTimer;

// What QML sees as "nest": the OAuth client and sign in, and the first thermostat the user shared
// with the app, through Google's Smart Device Management API.
//
// The API has no push without Pub/Sub, so the thermostat is polled: every minute while the app is
// in front, every five while only the cover shows. Changes show right away and stay shown while
// the command is on its way and for a little while after, since the API reports the old value
// for a moment. A dragged setpoint is sent once it stops moving, as the API allows only a few
// commands a minute.
class NestClient : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool configured READ configured NOTIFY credentialsChanged)
    Q_PROPERTY(QString projectId READ projectId NOTIFY credentialsChanged)
    Q_PROPERTY(QString clientId READ clientId NOTIFY credentialsChanged)
    Q_PROPERTY(bool hasClientSecret READ hasClientSecret NOTIFY credentialsChanged)
    Q_PROPERTY(QString redirectUri READ redirectUri CONSTANT)
    Q_PROPERTY(bool signedIn READ signedIn NOTIFY signedInChanged)
    Q_PROPERTY(bool loginPending READ loginPending NOTIFY loginPendingChanged)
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
    // settingsPath: an INI file instead of the app's own settings (for tests).
    explicit NestClient(const QString &settingsPath = QString(), QObject *parent = nullptr);
    ~NestClient() override;

    bool configured() const;
    QString projectId() const;
    QString clientId() const;
    bool hasClientSecret() const;
    QString redirectUri() const;
    bool signedIn() const;
    bool loginPending() const;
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
    bool ecoAvailable() const { return m_ecoModes.contains(QStringLiteral("MANUAL_ECO")); }
    double ecoHeat() const { return m_ecoHeat; }
    QString hvac() const { return m_hvac; }
    bool canChangeSetpoint() const;
    QDateTime lastUpdate() const { return m_lastUpdate; }
    double minSetpoint() const { return 9.0; }
    double maxSetpoint() const { return 32.0; }

    // Rounds to the thermostat's half degrees, within its range.
    static double roundSetpoint(double celsius);

    // An empty secret keeps the one there is. Changing anything signs out.
    Q_INVOKABLE void setCredentials(const QString &projectId, const QString &clientId,
                                    const QString &clientSecret);
    // The newest client_secret_*.json in Downloads or Documents, or "".
    Q_INVOKABLE QString findClientSecretFile() const;
    // {clientId, clientSecret} from a client_secret_*.json file, or {error}.
    Q_INVOKABLE QVariantMap readClientSecretFile(const QString &path) const;

    // The address to open in the browser, or "" (error says why).
    Q_INVOKABLE QString beginLogin();
    Q_INVOKABLE bool finishLogin(const QString &redirectedUrl);
    Q_INVOKABLE void cancelLogin();
    Q_INVOKABLE void signOut();

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setSetpoint(double celsius);
    Q_INVOKABLE void stepSetpoint(double delta);
    Q_INVOKABLE void setHeatingOn(bool on);
    Q_INVOKABLE void setEco(bool on);

    void setApplicationActive(bool active);

    // For tests.
    NestAuth *auth() const { return m_auth; }
    void setApiBase(const QUrl &base) { m_apiBase = base; }
    void setLoginPort(quint16 port) { m_loginPort = port; }
    void setCommandDelay(int msec);
    void setHoldTime(int msec) { m_holdTime = msec; }

signals:
    void credentialsChanged();
    void signedInChanged();
    void loginPendingChanged();
    void loggedIn();
    void loginFailed(const QString &error);
    void busyChanged();
    void errorChanged();
    void thermostatChanged();

private:
    using ApiCallback = std::function<void(const NestHttp::Result &)>;
    void api(const QByteArray &verb, const QString &path, const QJsonObject &body,
             const ApiCallback &done, bool retried = false);
    void requestStarted();
    void requestFinished();
    // A refused command stays shown for a while; a good refresh doesn't hide it.
    void setError(const QString &error, bool fromCommand = false);
    void clearRefreshError();

    void listDevices();
    void applyDevice(const QJsonObject &device);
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
    void sendCommand(const QString &field, const QString &command, const QJsonObject &params);
    void sendSetpoint();
    void updatePolling();

    QSettings *m_settings;
    QNetworkAccessManager *m_nam;
    NestAuth *m_auth;
    QUrl m_apiBase;
    quint16 m_loginPort;
    int m_requests = 0;
    QString m_error;
    bool m_errorFromCommand = false;
    QString m_deviceName;
    bool m_refreshing = false;
    bool m_active = false;
    int m_holdTime = 20000;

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
    QString m_ecoMode;
    QStringList m_ecoModes;
    double m_ecoHeat;
    QString m_hvac;
    QDateTime m_lastUpdate;
};
