// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "clientcert.h"

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class QNetworkAccessManager;
class QNetworkReply;
class QNetworkRequest;
class QSettings;
class QTimer;

// What QML sees as "sched": the schedule list of the nest-schedules daemon on the router.
// The daemon owns the schedules and executes them against the thermostat through Google's
// SDM API; this client only edits them over its REST API (base URL + bearer token in settings,
// so the same build works on the phone and on a Linux/Wayland laptop). Away from home the server
// only answers a client certificate it knows; see ClientCert.
class ScheduleClient : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString baseUrl READ baseUrl WRITE setBaseUrl NOTIFY settingsChanged)
    Q_PROPERTY(QString apiToken READ apiToken WRITE setApiToken NOTIFY settingsChanged)
    Q_PROPERTY(bool configured READ configured NOTIFY settingsChanged)
    Q_PROPERTY(QString certificateName READ certificateName NOTIFY certificateChanged)
    Q_PROPERTY(QDateTime certificateExpiry READ certificateExpiry NOTIFY certificateChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QVariantList schedules READ schedules NOTIFY schedulesChanged)
    Q_PROPERTY(QVariantMap status READ status NOTIFY statusChanged)

public:
    explicit ScheduleClient(const QString &settingsPath = QString(), QObject *parent = nullptr);

    QString baseUrl() const { return m_baseUrl; }
    void setBaseUrl(const QString &baseUrl);
    QString apiToken() const { return m_apiToken; }
    void setApiToken(const QString &apiToken);
    bool configured() const { return !m_baseUrl.isEmpty(); }
    QString certificateName() const { return m_certificate.name(); }
    QDateTime certificateExpiry() const { return m_certificate.expiry(); }
    bool busy() const { return m_busy; }
    QString error() const { return m_error; }
    QVariantList schedules() const { return m_schedules; }
    QVariantMap status() const { return m_status; }

    Q_INVOKABLE QString findCertificateFile() const { return ClientCert::findFile(); }
    // "" when it worked, otherwise what went wrong.
    Q_INVOKABLE QString importCertificate(const QString &path, const QString &password);
    Q_INVOKABLE void removeCertificate();

    Q_INVOKABLE void refresh();  // GET /schedules and /status
    Q_INVOKABLE void addSchedule(const QVariantMap &entry);      // POST /schedules
    Q_INVOKABLE void updateSchedule(const QString &name, const QVariantMap &entry);  // PUT
    Q_INVOKABLE void removeSchedule(const QString &name);        // DELETE

signals:
    void settingsChanged();
    void certificateChanged();
    void busyChanged();
    void errorChanged();
    void schedulesChanged();
    void statusChanged();

private:
    QNetworkRequest request(const QString &path) const;
    void get(const QString &path);
    void send(const QString &method, const QString &path, const QVariantMap &body);
    void handleReply(QNetworkReply *reply, const QString &doneSlot);

    QSettings *m_settings;
    QNetworkAccessManager *m_nam;
    ClientCert m_certificate;
    QString m_baseUrl;
    QString m_apiToken;
    bool m_busy = false;
    QString m_error;
    QVariantList m_schedules;
    QVariantMap m_status;
};
