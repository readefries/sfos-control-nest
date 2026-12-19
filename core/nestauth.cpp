// SPDX-License-Identifier: AGPL-3.0-or-later
#include "nestauth.h"
#include "nesthttp.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrlQuery>
#include <QUuid>

namespace {

const char Scope[] = "https://www.googleapis.com/auth/sdm.service";

QString queryValue(const QUrlQuery &query, const char *key)
{
    return query.queryItemValue(QString::fromLatin1(key), QUrl::FullyDecoded);
}

QString htmlEscape(const QString &text)
{
    return text.toHtmlEscaped();
}

} // namespace

NestAuth::NestAuth(QNetworkAccessManager *nam, QObject *parent)
    : QObject(parent)
    , m_nam(nam)
    , m_consentBase(QStringLiteral("https://nestservices.google.com/partnerconnections"))
    , m_tokenUrl(QStringLiteral("https://oauth2.googleapis.com/token"))
{
    m_refreshTimer = new QTimer(this);
    m_refreshTimer->setSingleShot(true);
    connect(m_refreshTimer, &QTimer::timeout, this, [this]() {
        if (!m_refreshToken.isEmpty() && !m_refreshing && !m_exchanging)
            refreshAccessToken();
    });
}

NestAuth::~NestAuth() = default;

void NestAuth::setCredentials(const QString &projectId, const QString &clientId,
                              const QString &clientSecret)
{
    const QString project = projectId.trimmed();
    const QString client = clientId.trimmed();
    const QString secret = clientSecret.trimmed();
    const bool changed = project != m_projectId || client != m_clientId || secret != m_clientSecret;
    m_projectId = project;
    m_clientId = client;
    m_clientSecret = secret;
    if (changed) {
        // Tokens belong to the client they were issued to.
        m_accessToken.clear();
        m_refreshTimer->stop();
        if (!m_refreshToken.isEmpty()) {
            m_refreshToken.clear();
            emit refreshTokenChanged();
        }
    }
}

void NestAuth::setRefreshToken(const QString &token)
{
    if (token == m_refreshToken)
        return;
    m_refreshToken = token;
    m_accessToken.clear();
    m_accessExpires = QDateTime();
    if (token.isEmpty())
        m_refreshTimer->stop();
    emit refreshTokenChanged();
}

void NestAuth::setEndpoints(const QUrl &consentBase, const QUrl &tokenUrl)
{
    m_consentBase = consentBase;
    m_tokenUrl = tokenUrl;
}

QString NestAuth::redirectUri() const
{
    return QStringLiteral("http://127.0.0.1:%1/").arg(m_port);
}

QUrl NestAuth::beginLogin(quint16 port)
{
    cancelLogin();
    m_server = new QTcpServer(this);
    if (!m_server->listen(QHostAddress::LocalHost, port)) {
        const QString error = tr("Can't listen on port %1: %2").arg(port).arg(m_server->errorString());
        delete m_server;
        m_server = nullptr;
        emit loginFailed(error);
        return QUrl();
    }
    m_port = m_server->serverPort();
    connect(m_server, &QTcpServer::newConnection, this, &NestAuth::onConnection);
    m_state = QUuid::createUuid().toString().mid(1, 36);
    emit loginPendingChanged();

    QUrl url = m_consentBase;
    url.setPath(url.path() + QLatin1Char('/') + m_projectId + QStringLiteral("/auth"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("redirect_uri"), redirectUri());
    query.addQueryItem(QStringLiteral("access_type"), QStringLiteral("offline"));
    query.addQueryItem(QStringLiteral("prompt"), QStringLiteral("consent"));
    query.addQueryItem(QStringLiteral("client_id"), m_clientId);
    query.addQueryItem(QStringLiteral("response_type"), QStringLiteral("code"));
    query.addQueryItem(QStringLiteral("scope"), QString::fromLatin1(Scope));
    query.addQueryItem(QStringLiteral("state"), m_state);
    url.setQuery(query);
    return url;
}

void NestAuth::cancelLogin()
{
    stopListening();
    m_exchanging = false;
    if (!m_state.isEmpty()) {
        m_state.clear();
        emit loginPendingChanged();
    }
}

void NestAuth::stopListening()
{
    if (m_server) {
        m_server->close();
        m_server->deleteLater();
        m_server = nullptr;
    }
}

bool NestAuth::finishLogin(const QString &redirectedUrl)
{
    const QUrlQuery query(QUrl(redirectedUrl.trimmed()));
    const QString error = queryValue(query, "error");
    if (!error.isEmpty()) {
        cancelLogin();
        emit loginFailed(error == QLatin1String("access_denied")
                         ? tr("Access was not granted") : error);
        return false;
    }
    const QString code = queryValue(query, "code");
    if (code.isEmpty()) {
        emit loginFailed(tr("That address has no code in it"));
        return false;
    }
    if (m_state.isEmpty() || queryValue(query, "state") != m_state) {
        emit loginFailed(tr("That address belongs to another sign in attempt"));
        return false;
    }
    if (m_exchanging)
        return true;
    stopListening();
    exchangeCode(code);
    return true;
}

void NestAuth::onConnection()
{
    while (m_server && m_server->hasPendingConnections()) {
        QTcpSocket *socket = m_server->nextPendingConnection();
        // Outlive the server, which goes as soon as the code is in, so the answer still gets out.
        socket->setParent(this);
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        connect(socket, &QTcpSocket::readyRead, this, [this, socket]() { handleRequest(socket); });
    }
}

void NestAuth::handleRequest(QTcpSocket *socket)
{
    // Only the request line matters; wait for the end of the headers before answering.
    QByteArray buffer = socket->property("buffer").toByteArray() + socket->readAll();
    socket->setProperty("buffer", buffer);
    if (!buffer.contains("\r\n\r\n")) {
        if (buffer.size() > 16384)
            socket->abort();
        return;
    }
    const QList<QByteArray> parts = buffer.left(buffer.indexOf("\r\n")).split(' ');
    if (parts.size() < 2 || parts.at(0) != "GET") {
        respond(socket, 400, QStringLiteral("Bad request"), QString());
        return;
    }
    const QUrl target(QString::fromLatin1(parts.at(1)));
    if (target.path() != QLatin1String("/")) {
        respond(socket, 404, QStringLiteral("Not found"), QString());
        return;
    }
    const QUrlQuery query(target);
    if (queryValue(query, "state") != m_state || m_state.isEmpty()) {
        respond(socket, 400, tr("Sign in failed"),
                tr("This page belongs to another sign in attempt. Try again from the app."));
        return;
    }
    if (!queryValue(query, "error").isEmpty()) {
        respond(socket, 200, tr("Sign in cancelled"), tr("You can go back to Nest Control."));
    } else {
        respond(socket, 200, tr("Signed in"), tr("You can close this page and go back to Nest Control."));
    }
    finishLogin(target.toString());
}

void NestAuth::respond(QTcpSocket *socket, int status, const QString &title, const QString &text)
{
    const QString html = QStringLiteral(
            "<!doctype html><html><head><meta charset=\"utf-8\">"
            "<meta name=\"viewport\" content=\"width=device-width\"><title>%1</title></head>"
            "<body style=\"font-family:sans-serif;margin:2em\"><h1>%1</h1><p>%2</p></body></html>")
            .arg(htmlEscape(title), htmlEscape(text));
    const QByteArray body = html.toUtf8();
    QByteArray reason = status == 200 ? "OK" : status == 404 ? "Not Found" : "Bad Request";
    QByteArray head = "HTTP/1.1 " + QByteArray::number(status) + ' ' + reason + "\r\n"
            "Content-Type: text/html; charset=utf-8\r\n"
            "Content-Length: " + QByteArray::number(body.size()) + "\r\n"
            "Connection: close\r\n\r\n";
    socket->write(head + body);
    socket->disconnectFromHost();
}

void NestAuth::exchangeCode(const QString &code)
{
    m_exchanging = true;
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("client_id"), m_clientId);
    form.addQueryItem(QStringLiteral("client_secret"), m_clientSecret);
    form.addQueryItem(QStringLiteral("code"), code);
    form.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("authorization_code"));
    form.addQueryItem(QStringLiteral("redirect_uri"), redirectUri());

    QNetworkRequest request(m_tokenUrl);
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      QStringLiteral("application/x-www-form-urlencoded"));
    QNetworkReply *reply = m_nam->post(request, form.toString(QUrl::FullyEncoded).toUtf8());
    NestHttp::setTimeout(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (!m_exchanging)
            return;     // cancelled meanwhile
        const NestHttp::Result result = NestHttp::read(reply);
        cancelLogin();
        const QString refresh = result.json.value(QStringLiteral("refresh_token")).toString();
        if (!result.ok()) {
            emit loginFailed(result.errorMessage);
            return;
        }
        if (refresh.isEmpty()) {
            emit loginFailed(tr("Google sent no refresh token"));
            return;
        }
        m_refreshToken = refresh;
        m_accessToken = result.json.value(QStringLiteral("access_token")).toString();
        m_accessExpires = QDateTime::currentDateTimeUtc().addSecs(
                    result.json.value(QStringLiteral("expires_in")).toInt(3600) - 60);
        scheduleTokenRefresh();
        emit refreshTokenChanged();
        emit loggedIn();
    });
}

void NestAuth::withAccessToken(const TokenCallback &done)
{
    if (!m_accessToken.isEmpty() && QDateTime::currentDateTimeUtc() < m_accessExpires) {
        done(m_accessToken, QString());
        return;
    }
    if (m_refreshToken.isEmpty()) {
        done(QString(), tr("Not signed in"));
        return;
    }
    m_waiting.append(done);
    if (!m_refreshing)
        refreshAccessToken();
}

void NestAuth::invalidateAccessToken()
{
    m_accessToken.clear();
}

void NestAuth::refreshAccessToken()
{
    m_refreshing = true;
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("client_id"), m_clientId);
    form.addQueryItem(QStringLiteral("client_secret"), m_clientSecret);
    form.addQueryItem(QStringLiteral("refresh_token"), m_refreshToken);
    form.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("refresh_token"));

    QNetworkRequest request(m_tokenUrl);
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      QStringLiteral("application/x-www-form-urlencoded"));
    QNetworkReply *reply = m_nam->post(request, form.toString(QUrl::FullyEncoded).toUtf8());
    NestHttp::setTimeout(reply);
    const QString usedToken = m_refreshToken;
    connect(reply, &QNetworkReply::finished, this, [this, reply, usedToken]() {
        reply->deleteLater();
        const NestHttp::Result result = NestHttp::read(reply);
        if (result.ok()) {
            // Google sometimes hands out a new refresh token with the access token; the old one
            // stops working once the new one is used, so keep the new one.
            const QString rotated = result.json.value(QStringLiteral("refresh_token")).toString();
            if (!rotated.isEmpty() && rotated != m_refreshToken) {
                m_refreshToken = rotated;
                emit refreshTokenChanged();
            }
            m_accessToken = result.json.value(QStringLiteral("access_token")).toString();
            m_accessExpires = QDateTime::currentDateTimeUtc().addSecs(
                        result.json.value(QStringLiteral("expires_in")).toInt(3600) - 60);
            scheduleTokenRefresh();
            finishRefresh(m_accessToken, QString());
            return;
        }
        // invalid_grant: revoked, expired (7 days while the consent screen is in Testing), or
        // issued to another client. Anything else (offline, 5xx) is worth retrying later.
        if (result.errorCode == QLatin1String("invalid_grant") && usedToken == m_refreshToken) {
            const QString reason = tr("Google no longer accepts the sign in (%1). "
                                      "Your details are saved — sign in again.")
                    .arg(result.errorMessage);
            m_refreshTimer->stop();
            m_refreshToken.clear();
            m_accessToken.clear();
            emit refreshTokenChanged();
            emit signedOut(reason);
            finishRefresh(QString(), reason);
            return;
        }
        // Transient (offline, 5xx): try again on the timer instead of waiting for the next
        // request to notice the token is gone.
        if (!m_refreshToken.isEmpty())
            m_refreshTimer->start(60 * 1000);
        finishRefresh(QString(), result.errorMessage);
    });
}

void NestAuth::scheduleTokenRefresh()
{
    if (m_refreshToken.isEmpty() || m_accessToken.isEmpty() || !m_accessExpires.isValid()) {
        m_refreshTimer->stop();
        return;
    }
    const qint64 now = QDateTime::currentDateTimeUtc().toMSecsSinceEpoch();
    qint64 msec = m_accessExpires.toMSecsSinceEpoch() - now - m_refreshMargin;
    if (msec < 1000)
        msec = 1000;
    m_refreshTimer->start(int(msec));
}

void NestAuth::finishRefresh(const QString &token, const QString &error)
{
    m_refreshing = false;
    const QList<TokenCallback> waiting = m_waiting;
    m_waiting.clear();
    for (const TokenCallback &done : waiting)
        done(token, error);
}
