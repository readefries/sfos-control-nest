// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QDateTime>
#include <QList>
#include <QObject>
#include <QUrl>

#include <functional>

class QNetworkAccessManager;
class QTcpServer;
class QTcpSocket;
class QTimer;

// Google OAuth for the Smart Device Management API.
//
// Signing in goes through Nest's partner connection page, where the user also picks which devices
// the app may see. Google then redirects the browser to http://127.0.0.1:<port>/ with a code,
// which a small listener here catches; when that doesn't work (the browser can't reach the app),
// the address the browser ended on can be handed to finishLogin(). The redirect URI must be
// registered on the OAuth client (type "Web application") exactly, port and trailing slash
// included.
//
// The access token is renewed a little before it expires while the app runs, which keeps the
// refresh token in regular use (Google expires ones that aren't) and keeps a rotated refresh
// token from being missed.
class NestAuth : public QObject
{
    Q_OBJECT
public:
    static const quint16 DefaultPort = 8765;

    explicit NestAuth(QNetworkAccessManager *nam, QObject *parent = nullptr);
    ~NestAuth() override;

    void setCredentials(const QString &projectId, const QString &clientId,
                        const QString &clientSecret);
    QString projectId() const { return m_projectId; }
    QString clientId() const { return m_clientId; }
    QString clientSecret() const { return m_clientSecret; }

    QString refreshToken() const { return m_refreshToken; }
    void setRefreshToken(const QString &token);

    // For tests.
    void setEndpoints(const QUrl &consentBase, const QUrl &tokenUrl);
    void setRefreshMargin(int msec) { m_refreshMargin = msec; }

    // Starts listening for the redirect and returns the address to open in the browser, or an
    // empty URL when the port can't be opened (loginFailed tells why). Port 0 picks a free one.
    QUrl beginLogin(quint16 port = DefaultPort);
    // The address the browser ended on, with ?code=...&state=...
    bool finishLogin(const QString &redirectedUrl);
    void cancelLogin();
    bool loginPending() const { return !m_state.isEmpty(); }
    QString redirectUri() const;

    // Hands a valid access token to done, refreshing it first when needed. On failure the token
    // is empty and error says why.
    using TokenCallback = std::function<void(const QString &token, const QString &error)>;
    void withAccessToken(const TokenCallback &done);
    // The API rejected the token (401): fetch a new one next time.
    void invalidateAccessToken();

signals:
    void loggedIn();
    void loginFailed(const QString &error);
    void loginPendingChanged();
    void refreshTokenChanged();
    // Google no longer accepts the refresh token: sign in again.
    void signedOut(const QString &reason);

private:
    void onConnection();
    void handleRequest(QTcpSocket *socket);
    void exchangeCode(const QString &code);
    void refreshAccessToken();
    void finishRefresh(const QString &token, const QString &error);
    // Renew the access token a little before it expires, so a running app keeps using the
    // refresh token regularly (Google expires unused ones) and no request finds it expired.
    void scheduleTokenRefresh();
    void stopListening();
    void respond(QTcpSocket *socket, int status, const QString &title, const QString &text);

    QNetworkAccessManager *m_nam;
    QString m_projectId;
    QString m_clientId;
    QString m_clientSecret;
    QString m_refreshToken;
    QString m_accessToken;
    QDateTime m_accessExpires;
    QUrl m_consentBase;
    QUrl m_tokenUrl;

    QTcpServer *m_server = nullptr;
    quint16 m_port = DefaultPort;
    QString m_state;
    bool m_exchanging = false;

    bool m_refreshing = false;
    QList<TokenCallback> m_waiting;

    QTimer *m_refreshTimer = nullptr;
    int m_refreshMargin = 5 * 60 * 1000;    // renew this long before the access token expires
};
