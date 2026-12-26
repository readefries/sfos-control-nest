// SPDX-License-Identifier: AGPL-3.0-or-later
#include "scheduleclient.h"
#include "settingspath.h"

#include <QBuffer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QTimer>
#include <QUrl>

static const char KeyBaseUrl[] = "schedules/baseUrl";
static const char KeyApiToken[] = "schedules/apiToken";

// QStringLiteral needs a literal; for const char[] keys use fromLatin1 (as nestclient.cpp does).
static QString key(const char *k)
{
    return QString::fromLatin1(k);
}

ScheduleClient::ScheduleClient(const QString &settingsPath, QObject *parent)
    : QObject(parent)
    , m_settings(new QSettings(settingsPath.isEmpty() ? defaultSettingsPath() : settingsPath,
                               QSettings::IniFormat, this))
    , m_nam(new QNetworkAccessManager(this))
    , m_certificate(QFileInfo(m_settings->fileName()).absolutePath()
                    + QStringLiteral("/client-certificate.pem"))
{
    // A Caddy HTTPS site with a real certificate. It lets in the LAN, where AdGuard rewrites
    // the name, and from outside only the client certificates it knows.
    m_baseUrl = m_settings->value(key(KeyBaseUrl),
                                  QStringLiteral("https://nest.xs4some.nl")).toString();
    m_apiToken = m_settings->value(key(KeyApiToken)).toString();
}

void ScheduleClient::setBaseUrl(const QString &baseUrl)
{
    QString url = baseUrl.trimmed();
    while (url.endsWith(QLatin1Char('/')))
        url.chop(1);
    if (url == m_baseUrl)
        return;
    m_baseUrl = url;
    m_settings->setValue(key(KeyBaseUrl), m_baseUrl);
    emit settingsChanged();
}

void ScheduleClient::setApiToken(const QString &apiToken)
{
    if (apiToken == m_apiToken)
        return;
    m_apiToken = apiToken;
    m_settings->setValue(key(KeyApiToken), m_apiToken);
    emit settingsChanged();
}

QString ScheduleClient::importCertificate(const QString &path, const QString &password)
{
    const QString error = m_certificate.import(path, password);
    if (error.isEmpty()) {
        m_nam->clearAccessCache();  // also drops the connections made without it
        emit certificateChanged();
    }
    return error;
}

void ScheduleClient::removeCertificate()
{
    m_certificate.remove();
    m_nam->clearAccessCache();
    emit certificateChanged();
}

void ScheduleClient::refresh()
{
    get(QStringLiteral("/schedules"));
    get(QStringLiteral("/status"));
}

void ScheduleClient::addSchedule(const QVariantMap &entry)
{
    send(QStringLiteral("POST"), QStringLiteral("/schedules"), entry);
}

void ScheduleClient::updateSchedule(const QString &name, const QVariantMap &entry)
{
    send(QStringLiteral("PUT"), QStringLiteral("/schedules/") + name, entry);
}

void ScheduleClient::removeSchedule(const QString &name)
{
    send(QStringLiteral("DELETE"), QStringLiteral("/schedules/") + name, QVariantMap());
}

QNetworkRequest ScheduleClient::request(const QString &path) const
{
    QNetworkRequest request(QUrl(m_baseUrl + path));
    request.setSslConfiguration(m_certificate.sslConfiguration());
    if (!m_apiToken.isEmpty())
        request.setRawHeader("Authorization", "Bearer " + m_apiToken.toUtf8());
    return request;
}

void ScheduleClient::get(const QString &path)
{
    QNetworkReply *reply = m_nam->get(request(path));
    handleReply(reply, QStringLiteral("refresh"));
}

void ScheduleClient::send(const QString &method, const QString &path, const QVariantMap &body)
{
    QNetworkRequest request = this->request(path);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    const QJsonObject obj = QJsonObject::fromVariantMap(body);
    const QByteArray payload = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    QBuffer *buffer = new QBuffer;
    buffer->setData(payload);
    buffer->open(QIODevice::ReadOnly);
    QNetworkReply *reply = m_nam->sendCustomRequest(request, method.toLatin1(), buffer);
    connect(reply, &QNetworkReply::finished, buffer, &QObject::deleteLater);
    handleReply(reply, QStringLiteral("refresh"));
}

void ScheduleClient::handleReply(QNetworkReply *reply, const QString &doneSlot)
{
    Q_UNUSED(doneSlot);
    if (!m_busy) {
        m_busy = true;
        emit busyChanged();
    }
    // A timeout Qt 5.6 doesn't have on QNetworkRequest.
    QTimer *timeout = new QTimer(reply);
    timeout->setSingleShot(true);
    timeout->setInterval(15000);
    connect(timeout, &QTimer::timeout, reply, &QNetworkReply::abort);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const QByteArray data = reply->readAll();
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString netError = reply->errorString();
        if (reply->error() != QNetworkReply::NoError) {
            // The daemon itself answers 401 for a wrong token; 403 is Caddy, in front of it.
            m_error = httpStatus == 401 ? tr("The schedule service doesn't accept the API token")
                    : httpStatus != 403 ? netError
                    : m_certificate.isNull() ? tr("Away from home this needs a client certificate")
                                             : tr("The server doesn't accept this client certificate");
            emit errorChanged();
            m_busy = false;
            emit busyChanged();
            return;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(data);
        const QJsonObject obj = doc.object();
        if (httpStatus < 200 || httpStatus >= 300 || !obj.value(QStringLiteral("ok")).toBool(true)) {
            m_error = obj.value(QStringLiteral("error")).toString(
                        QStringLiteral("request failed (%1)").arg(httpStatus));
            emit errorChanged();
        } else {
            m_error.clear();
            emit errorChanged();
        }
        const QString path = reply->url().path();
        if (path == QStringLiteral("/schedules")) {
            m_schedules = obj.value(QStringLiteral("schedules")).toArray().toVariantList();
            emit schedulesChanged();
        } else if (path == QStringLiteral("/status")) {
            m_status = obj.toVariantMap();
            emit statusChanged();
        }
        m_busy = false;
        emit busyChanged();
    });
}
