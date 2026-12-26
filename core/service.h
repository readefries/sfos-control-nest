// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "clientcert.h"

#include <QJsonObject>
#include <QObject>
#include <QString>

#include <functional>

class QNetworkAccessManager;
class QSettings;

// What QML sees as "service": the connection to the nest-schedules daemon. That runs at home, holds
// the Google account and does all the talking to Google. This is its address, the API token and the
// client certificate its server wants to see away from home.
class Service : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString baseUrl READ baseUrl NOTIFY changed)
    Q_PROPERTY(QString apiToken READ apiToken NOTIFY changed)
    Q_PROPERTY(bool configured READ configured NOTIFY changed)
    Q_PROPERTY(QString certificateName READ certificateName NOTIFY changed)
    Q_PROPERTY(QDateTime certificateExpiry READ certificateExpiry NOTIFY changed)
    // The outcome of the last check(): checking, then a message that is good news or not.
    Q_PROPERTY(bool checking READ checking NOTIFY checkChanged)
    Q_PROPERTY(bool checkOk READ checkOk NOTIFY checkChanged)
    Q_PROPERTY(QString checkMessage READ checkMessage NOTIFY checkChanged)

public:
    struct Result
    {
        int status = 0;     // 0 without an answer
        QJsonObject json;
        QString error;      // for people; "" when it worked
        bool ok() const { return error.isEmpty(); }
    };
    using Callback = std::function<void(const Result &)>;

    // settingsPath: another file than the app's own (for tests).
    explicit Service(const QString &settingsPath = QString(), QObject *parent = nullptr);

    QString baseUrl() const { return m_baseUrl; }
    QString apiToken() const { return m_apiToken; }
    bool configured() const { return !m_baseUrl.isEmpty() && !m_apiToken.isEmpty(); }
    QString certificateName() const { return m_certificate.name(); }
    QDateTime certificateExpiry() const { return m_certificate.expiry(); }
    bool checking() const { return m_checking; }
    bool checkOk() const { return m_checkOk; }
    QString checkMessage() const { return m_checkMessage; }

    Q_INVOKABLE void setConnection(const QString &baseUrl, const QString &apiToken);
    Q_INVOKABLE QString findCertificateFile() const { return ClientCert::findFile(); }
    // "" when it worked, otherwise what went wrong.
    Q_INVOKABLE QString importCertificate(const QString &path, const QString &password);
    Q_INVOKABLE void removeCertificate();
    // Sees whether the thermostat can be reached with all this.
    Q_INVOKABLE void check();
    Q_INVOKABLE void clearCheck() { setCheck(false, false, QString()); }

    // done isn't called any more once context is gone.
    void request(const QByteArray &verb, const QString &path, const QJsonObject &body,
                 QObject *context, const Callback &done);

signals:
    void changed();
    void checkChanged();

private:
    void setCheck(bool checking, bool ok, const QString &message);

    QSettings *m_settings;
    QNetworkAccessManager *m_nam;
    ClientCert m_certificate;
    QString m_baseUrl;
    QString m_apiToken;
    bool m_checking = false;
    bool m_checkOk = false;
    QString m_checkMessage;
    int m_checkGeneration = 0;
};
