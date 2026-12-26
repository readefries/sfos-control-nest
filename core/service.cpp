// SPDX-License-Identifier: AGPL-3.0-or-later
#include "service.h"
#include "settingspath.h"

#include <QBuffer>
#include <QFileInfo>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QSettings>
#include <QTimer>
#include <QUrl>

namespace {

const int Timeout = 20 * 1000;  // the daemon gives Google 15 seconds

const char KeyBaseUrl[] = "schedules/baseUrl";
const char KeyApiToken[] = "schedules/apiToken";

QString key(const char *k)
{
    return QString::fromLatin1(k);
}

} // namespace

Service::Service(const QString &settingsPath, QObject *parent)
    : QObject(parent)
    , m_settings(new QSettings(settingsPath.isEmpty() ? defaultSettingsPath() : settingsPath,
                               QSettings::IniFormat, this))
    , m_nam(new QNetworkAccessManager(this))
    , m_certificate(QFileInfo(m_settings->fileName()).absolutePath()
                    + QStringLiteral("/client-certificate.pem"))
{
    // A Caddy HTTPS site with a real certificate. It lets in the LAN, where AdGuard rewrites
    // the name, and from outside only the client certificates it knows.
    m_baseUrl = m_settings->value(key(KeyBaseUrl), QStringLiteral("https://nest.xs4some.nl")).toString();
    m_apiToken = m_settings->value(key(KeyApiToken)).toString();

    // Earlier versions signed in with Google themselves. Don't leave that lying around.
    for (const char *group : {"credentials", "auth", "device"})
        m_settings->remove(key(group));
    m_settings->sync();
}

void Service::setConnection(const QString &baseUrl, const QString &apiToken)
{
    QString url = baseUrl.trimmed();
    while (url.endsWith(QLatin1Char('/')))
        url.chop(1);
    const QString token = apiToken.trimmed();
    if (url == m_baseUrl && token == m_apiToken)
        return;
    m_baseUrl = url;
    m_apiToken = token;
    m_settings->setValue(key(KeyBaseUrl), m_baseUrl);
    m_settings->setValue(key(KeyApiToken), m_apiToken);
    m_settings->sync();
    emit changed();
}

QString Service::importCertificate(const QString &path, const QString &password)
{
    const QString error = m_certificate.import(path, password);
    if (error.isEmpty()) {
        m_nam->clearAccessCache();  // also drops the connections made without it
        emit changed();
    }
    return error;
}

void Service::removeCertificate()
{
    m_certificate.remove();
    m_nam->clearAccessCache();
    emit changed();
}

void Service::check()
{
    setCheck(true, false, QString());
    const int generation = m_checkGeneration;
    request("GET", QStringLiteral("/status"), QJsonObject(), this, [this, generation](const Result &result) {
        if (generation != m_checkGeneration)
            return;
        const QJsonObject thermostat = result.json.value(QStringLiteral("thermostat")).toObject();
        const QString trouble = result.json.value(QStringLiteral("lastError")).toString();
        if (!result.ok())
            setCheck(false, false, result.error);
        else if (thermostat.isEmpty())
            setCheck(false, false, trouble.isEmpty() ? tr("The service has no thermostat") : trouble);
        else
            setCheck(false, true, tr("Connected to %1").arg(thermostat.value(QStringLiteral("name")).toString()));
    });
}

void Service::setCheck(bool checking, bool ok, const QString &message)
{
    ++m_checkGeneration;
    m_checking = checking;
    m_checkOk = ok;
    m_checkMessage = message;
    emit checkChanged();
}

void Service::request(const QByteArray &verb, const QString &path, const QJsonObject &body,
                      QObject *context, const Callback &done)
{
    QNetworkRequest request(QUrl(m_baseUrl + path));
    request.setSslConfiguration(m_certificate.sslConfiguration());
    if (!m_apiToken.isEmpty())
        request.setRawHeader("Authorization", "Bearer " + m_apiToken.toUtf8());
    QNetworkReply *reply;
    if (verb == "GET") {
        reply = m_nam->get(request);
    } else {
        request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        QBuffer *buffer = new QBuffer;
        buffer->setData(QJsonDocument(body).toJson(QJsonDocument::Compact));
        buffer->open(QIODevice::ReadOnly);
        reply = m_nam->sendCustomRequest(request, verb, buffer);
        buffer->setParent(reply);
    }
    // Qt 5.6 has no timeout on QNetworkRequest.
    QTimer *timeout = new QTimer(reply);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, reply, &QNetworkReply::abort);
    timeout->start(Timeout);

    const QPointer<QObject> guard(context);
    connect(reply, &QNetworkReply::finished, this, [this, reply, guard, done]() {
        reply->deleteLater();
        Result result;
        result.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        result.json = QJsonDocument::fromJson(reply->readAll()).object();
        const bool good = result.status >= 200 && result.status < 300
                && result.json.value(QStringLiteral("ok")).toBool();
        if (!good) {
            // The daemon answers 401 for a wrong token; 403 is the server in front of it.
            if (result.status == 401)
                result.error = tr("The service doesn't accept the API token");
            else if (result.status == 403)
                result.error = m_certificate.isNull()
                        ? tr("Away from home this needs a client certificate")
                        : tr("The server doesn't accept this client certificate");
            else
                result.error = result.json.value(QStringLiteral("error")).toString();
            if (result.error.isEmpty()) {
                if (reply->error() == QNetworkReply::OperationCanceledError)
                    result.error = tr("No answer from the service");
                else if (reply->error() != QNetworkReply::NoError)
                    result.error = reply->errorString();
                else
                    result.error = tr("That address isn't a schedule service");
            }
        }
        if (guard)
            done(result);
    });
}
