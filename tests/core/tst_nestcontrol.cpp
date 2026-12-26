// SPDX-License-Identifier: AGPL-3.0-or-later
#include "fakegoogle.h"
#include "fakemtls.h"

#include "nestauth.h"
#include "nestclient.h"
#include "scheduleclient.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtMath>
#include <QtTest>

class TestNestControl : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    int m_count = 0;

    // QTemporaryDir::filePath is Qt 5.9; Sailfish OS has 5.6.
    QString file(const QString &name) const { return m_dir.path() + QLatin1Char('/') + name; }

    // A client set up against the fake, signed in unless asked otherwise.
    NestClient *client(FakeGoogle &google, bool signIn = true)
    {
        NestClient *nest = new NestClient(file(QStringLiteral("settings%1.ini").arg(++m_count)), this);
        nest->auth()->setEndpoints(google.consentBase(), google.tokenUrl());
        nest->setApiBase(google.apiBase());
        nest->setLoginPort(0);
        nest->setCommandDelay(0);
        nest->setHoldTime(2000);
        nest->setCredentials(google.projectId, QStringLiteral("client-id"), QStringLiteral("client-secret"));
        if (signIn)
            nest->auth()->setRefreshToken(google.refreshToken);
        return nest;
    }

    void load(NestClient *nest)
    {
        nest->refresh();
        QTRY_VERIFY(nest->loaded());
    }

    // What the browser does after Google redirects it to the app.
    int browse(const QUrl &url)
    {
        QNetworkAccessManager nam;
        QNetworkReply *reply = nam.get(QNetworkRequest(url));
        QSignalSpy done(reply, &QNetworkReply::finished);
        done.wait(5000);
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        delete reply;
        return status;
    }

    static QString query(const QUrl &url, const char *key)
    {
        return QUrlQuery(url).queryItemValue(QString::fromLatin1(key), QUrl::FullyDecoded);
    }

private slots:
    void roundsSetpoints()
    {
        QCOMPARE(NestClient::roundSetpoint(18.72731), 18.5);
        QCOMPARE(NestClient::roundSetpoint(18.76), 19.0);
        QCOMPARE(NestClient::roundSetpoint(4.0), 9.0);
        QCOMPARE(NestClient::roundSetpoint(40.0), 32.0);
    }

    void consentUrl()
    {
        FakeGoogle google;
        NestClient *nest = client(google, false);
        QVERIFY(nest->configured());
        QVERIFY(!nest->signedIn());
        const QUrl url(nest->beginLogin());
        QVERIFY(nest->loginPending());
        QCOMPARE(url.path(), QStringLiteral("/partnerconnections/test-project/auth"));
        QCOMPARE(query(url, "client_id"), QStringLiteral("client-id"));
        QCOMPARE(query(url, "scope"), QStringLiteral("https://www.googleapis.com/auth/sdm.service"));
        QCOMPARE(query(url, "access_type"), QStringLiteral("offline"));
        QCOMPARE(query(url, "response_type"), QStringLiteral("code"));
        QVERIFY(query(url, "redirect_uri").startsWith(QStringLiteral("http://127.0.0.1:")));
        QVERIFY(query(url, "redirect_uri").endsWith(QLatin1Char('/')));
        QVERIFY(!query(url, "state").isEmpty());
        nest->cancelLogin();
        QVERIFY(!nest->loginPending());
    }

    void loginThroughLoopback()
    {
        FakeGoogle google;
        NestClient *nest = client(google, false);
        QSignalSpy loggedIn(nest, &NestClient::loggedIn);
        const QUrl consent(nest->beginLogin());
        QUrl redirect(query(consent, "redirect_uri"));
        QUrlQuery q;
        q.addQueryItem(QStringLiteral("code"), google.code);
        q.addQueryItem(QStringLiteral("state"), query(consent, "state"));
        q.addQueryItem(QStringLiteral("scope"), QStringLiteral("https://www.googleapis.com/auth/sdm.service"));
        redirect.setQuery(q);
        QCOMPARE(browse(redirect), 200);
        QTRY_COMPARE(loggedIn.count(), 1);
        QVERIFY(nest->signedIn());
        QVERIFY(!nest->loginPending());
        QCOMPARE(google.lastTokenForm.queryItemValue(QStringLiteral("redirect_uri"), QUrl::FullyDecoded),
                 query(consent, "redirect_uri"));
        // Straight on to the thermostat.
        QTRY_VERIFY(nest->loaded());
        QCOMPARE(nest->name(), QStringLiteral("Nest"));

        // Kept for next time.
        NestClient again(file(QStringLiteral("settings%1.ini").arg(m_count)));
        QVERIFY(again.signedIn());
        QCOMPARE(again.projectId(), google.projectId);
    }

    void loginWithPastedAddress()
    {
        FakeGoogle google;
        NestClient *nest = client(google, false);
        QSignalSpy loggedIn(nest, &NestClient::loggedIn);
        const QUrl consent(nest->beginLogin());
        const QString pasted = QStringLiteral("https://www.google.com/?state=%1&code=%2&scope=x")
                .arg(query(consent, "state"), google.code);
        QVERIFY(nest->finishLogin(pasted));
        QTRY_COMPARE(loggedIn.count(), 1);
    }

    void loginRejectsForeignState()
    {
        FakeGoogle google;
        NestClient *nest = client(google, false);
        QSignalSpy failed(nest, &NestClient::loginFailed);
        nest->beginLogin();
        QVERIFY(!nest->finishLogin(QStringLiteral("https://www.google.com/?state=other&code=good-code")));
        QCOMPARE(failed.count(), 1);
        QVERIFY(nest->loginPending());
        QCOMPARE(google.tokenRequests, 0);
    }

    void loginDenied()
    {
        FakeGoogle google;
        NestClient *nest = client(google, false);
        QSignalSpy failed(nest, &NestClient::loginFailed);
        const QUrl consent(nest->beginLogin());
        QUrl redirect(query(consent, "redirect_uri"));
        redirect.setQuery(QStringLiteral("error=access_denied&state=") + query(consent, "state"));
        QCOMPARE(browse(redirect), 200);
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(!nest->signedIn());
        QVERIFY(!nest->loginPending());
    }

    void loadsThermostat()
    {
        FakeGoogle google;
        NestClient *nest = client(google);
        load(nest);
        QCOMPARE(nest->name(), QStringLiteral("Nest"));
        QCOMPARE(nest->room(), QString::fromUtf8("Únder"));
        QVERIFY(nest->online());
        QVERIFY(qAbs(nest->ambient() - 18.93) < 0.01);
        QCOMPARE(nest->humidity(), 52);
        QVERIFY(qAbs(nest->setpoint() - 18.727) < 0.01);
        QCOMPARE(nest->mode(), QStringLiteral("HEAT"));
        QVERIFY(nest->heatingOn());
        QVERIFY(!nest->eco());
        QVERIFY(nest->ecoAvailable());
        QCOMPARE(nest->hvac(), QStringLiteral("OFF"));
        QVERIFY(nest->canChangeSetpoint());
        QCOMPARE(google.apiRequests, QStringList() << QStringLiteral("GET enterprises/test-project/devices"));

        // From then on the device itself.
        nest->refresh();
        QTRY_COMPARE(google.apiRequests.size(), 2);
        QCOMPARE(google.apiRequests.last(), QStringLiteral("GET ") + google.deviceName());
        // One token for both.
        QCOMPARE(google.tokenRequests, 1);
        QCOMPARE(google.bearers.last(), QStringLiteral("access-1"));
    }

    void noThermostatShared()
    {
        FakeGoogle google;
        google.shareDevice = false;
        NestClient *nest = client(google);
        nest->refresh();
        QTRY_VERIFY(!nest->error().isEmpty());
        QVERIFY(!nest->loaded());
    }

    void deviceGoneLooksAgain()
    {
        FakeGoogle google;
        NestClient *nest = client(google);
        load(nest);
        google.shareDevice = false;
        nest->refresh();
        QTRY_COMPARE(google.apiRequests.size(), 3);
        QCOMPARE(google.apiRequests.at(2), QStringLiteral("GET enterprises/test-project/devices"));
    }

    void setpointIsDebounced()
    {
        FakeGoogle google;
        NestClient *nest = client(google);
        nest->setCommandDelay(200);
        load(nest);
        nest->stepSetpoint(0.5);    // from 18.5, rounded
        QCOMPARE(nest->setpoint(), 19.0);
        nest->stepSetpoint(0.5);
        nest->setSetpoint(20.3);
        QCOMPARE(nest->setpoint(), 20.5);
        QTRY_COMPARE(google.commands.size(), 1);
        const QJsonObject command = google.commands.first();
        QCOMPARE(command.value(QStringLiteral("command")).toString(),
                 QStringLiteral("sdm.devices.commands.ThermostatTemperatureSetpoint.SetHeat"));
        QCOMPARE(command.value(QStringLiteral("params")).toObject()
                 .value(QStringLiteral("heatCelsius")).toDouble(), 20.5);
        QTest::qWait(300);
        QCOMPARE(google.commands.size(), 1);
    }

    void heldValueSurvivesStalePoll()
    {
        FakeGoogle google;
        NestClient *nest = client(google);
        load(nest);
        google.lagging = true;
        nest->setSetpoint(21.0);
        QTRY_COMPARE(google.commands.size(), 1);
        QTRY_VERIFY(!nest->busy());
        nest->refresh();
        QTRY_COMPARE(google.apiRequests.size(), 3);   // list, the command, this refresh
        QTRY_VERIFY(!nest->busy());
        QCOMPARE(nest->setpoint(), 21.0);

        // Once the hold runs out, the thermostat's word counts again.
        QTest::qWait(2100);
        nest->refresh();
        QTRY_VERIFY(qAbs(nest->setpoint() - 18.727) < 0.01);
    }

    void setpointRefusedWhileEco()
    {
        FakeGoogle google;
        google.setTraitValue("ThermostatEco", "mode", QStringLiteral("MANUAL_ECO"));
        google.setTrait("ThermostatTemperatureSetpoint", QJsonObject());
        NestClient *nest = client(google);
        load(nest);
        QVERIFY(nest->eco());
        QVERIFY(!nest->canChangeSetpoint());
        // The last known setpoint isn't there yet; stepping does nothing.
        QVERIFY(qIsNaN(nest->setpoint()));
        nest->stepSetpoint(0.5);
        nest->setSetpoint(20.0);
        QTest::qWait(50);
        QVERIFY(google.commands.isEmpty());
    }

    void failedCommandReverts()
    {
        FakeGoogle google;
        NestClient *nest = client(google);
        load(nest);
        // Someone switched eco on elsewhere; the app doesn't know yet.
        google.setTraitValue("ThermostatEco", "mode", QStringLiteral("MANUAL_ECO"));
        nest->setSetpoint(22.0);
        QCOMPARE(nest->setpoint(), 22.0);
        QTRY_VERIFY(!nest->error().isEmpty());
        QTRY_VERIFY(nest->eco());
        QVERIFY(qAbs(nest->setpoint() - 18.727) < 0.01);
    }

    void modeAndEco()
    {
        FakeGoogle google;
        NestClient *nest = client(google);
        load(nest);
        nest->setHeatingOn(false);
        QVERIFY(!nest->heatingOn());
        QVERIFY(!nest->canChangeSetpoint());
        QTRY_COMPARE(google.commands.size(), 1);
        QCOMPARE(google.commands.at(0).value(QStringLiteral("command")).toString(),
                 QStringLiteral("sdm.devices.commands.ThermostatMode.SetMode"));
        QCOMPARE(google.commands.at(0).value(QStringLiteral("params")).toObject()
                 .value(QStringLiteral("mode")).toString(), QStringLiteral("OFF"));
        // Off has no setpoint in the API; the last one stays.
        QTRY_VERIFY(!nest->busy());
        nest->refresh();
        QTRY_COMPARE(google.apiRequests.size(), 3);
        QTRY_VERIFY(!nest->busy());
        QVERIFY(qAbs(nest->setpoint() - 18.727) < 0.01);

        nest->setHeatingOn(true);
        nest->setEco(true);
        QVERIFY(nest->eco());
        QTRY_COMPARE(google.commands.size(), 3);
        QCOMPARE(google.commands.at(2).value(QStringLiteral("params")).toObject()
                 .value(QStringLiteral("mode")).toString(), QStringLiteral("MANUAL_ECO"));
    }

    void expiredAccessTokenIsRenewed()
    {
        FakeGoogle google;
        NestClient *nest = client(google);
        load(nest);
        google.unauthorized = 1;
        nest->refresh();
        QTRY_COMPARE(google.apiRequests.size(), 3);
        QTRY_VERIFY(!nest->busy());
        QCOMPARE(google.tokenRequests, 2);
        QCOMPARE(google.bearers.last(), QStringLiteral("access-2"));
        QVERIFY(nest->error().isEmpty());
    }

    void revokedRefreshTokenSignsOut()
    {
        FakeGoogle google;
        NestClient *nest = client(google);
        load(nest);
        google.refreshToken = QStringLiteral("rotated");
        google.unauthorized = 1;
        nest->refresh();
        QTRY_VERIFY(!nest->signedIn());
        QTRY_VERIFY(!nest->busy());
        QVERIFY(!nest->loaded());
        QVERIFY(nest->error().contains(QStringLiteral("sign in again")));
    }

    void rotatedRefreshTokenIsKept()
    {
        FakeGoogle google;
        NestClient *nest = client(google);
        load(nest);
        google.rotateRefreshToken = true;
        // Force a refresh through the API rejecting the access token once.
        google.unauthorized = 1;
        nest->refresh();
        QTRY_VERIFY(!nest->busy());
        QVERIFY(nest->signedIn());
        QCOMPARE(nest->auth()->refreshToken(), QStringLiteral("rotated-2"));
        // The new token works for the next refresh; the old one would have been rejected.
        google.unauthorized = 1;
        nest->refresh();
        QTRY_VERIFY(!nest->busy());
        QVERIFY(nest->signedIn());
        QCOMPARE(nest->auth()->refreshToken(), QStringLiteral("rotated-3"));
        // And it was persisted, not just kept in memory.
        NestClient again(file(QStringLiteral("settings%1.ini").arg(m_count)));
        QVERIFY(again.signedIn());
        QCOMPARE(again.auth()->refreshToken(), QStringLiteral("rotated-3"));
    }

    void accessTokenIsRenewedBeforeItExpires()
    {
        FakeGoogle google;
        NestClient *nest = client(google);
        load(nest);
        QCOMPARE(google.tokenRequests, 1);
        const int apiCalls = google.apiRequests.size();
        // Renew right away: the timer is set for the expiry minus the margin, clamped to 1 s.
        nest->auth()->setRefreshMargin(google.expiresIn * 1000);
        google.unauthorized = 1;
        nest->refresh();    // hands out the token and schedules the proactive renewal
        QTRY_VERIFY(!nest->busy());
        // The timer fired on its own and renewed the token without any API call (the second
        // GET is the retried one after the 401, not the timer's doing).
        QTRY_VERIFY(google.tokenRequests >= 3);
        QCOMPARE(google.apiRequests.size(), apiCalls + 2);
        QVERIFY(nest->signedIn());
    }

    void credentialChangeSignsOut()
    {
        FakeGoogle google;
        NestClient *nest = client(google);
        QVERIFY(nest->signedIn());
        // The same again, secret left blank: nothing changes.
        nest->setCredentials(google.projectId, QStringLiteral("client-id"), QString());
        QVERIFY(nest->signedIn());
        QVERIFY(nest->hasClientSecret());
        nest->setCredentials(google.projectId, QStringLiteral("other-client"), QString());
        QVERIFY(!nest->signedIn());
    }

    void readsClientSecretFile()
    {
        FakeGoogle google;
        NestClient *nest = client(google, false);
        const QString path = file(QStringLiteral("client_secret_x.json"));
        QFile json(path);
        QVERIFY(json.open(QIODevice::WriteOnly));
        json.write("{\"web\":{\"client_id\":\"abc.apps.googleusercontent.com\",\"project_id\":\"p\","
                   "\"client_secret\":\"s3cret\",\"redirect_uris\":[\"https://www.google.com\"]}}");
        json.close();
        const QVariantMap read = nest->readClientSecretFile(path);
        QCOMPARE(read.value(QStringLiteral("clientId")).toString(), QStringLiteral("abc.apps.googleusercontent.com"));
        QCOMPARE(read.value(QStringLiteral("clientSecret")).toString(), QStringLiteral("s3cret"));
        QVERIFY(nest->readClientSecretFile(file(QStringLiteral("missing.json")))
                .contains(QStringLiteral("error")));
    }

    void clientCertificateOpensSchedules()
    {
        // Trust the pretend server, as the phone trusts the real one's certificate.
        QSslConfiguration trusting = QSslConfiguration::defaultConfiguration();
        trusting.setCaCertificates(QList<QSslCertificate>() << FakeMtlsServer::load("server.pem"));
        QSslConfiguration::setDefaultConfiguration(trusting);
        const QString p12 = QStringLiteral(FIXTURE_DIR "/mtls/client.p12");
        const QString password = QStringLiteral("test");
        const QString settings = file(QStringLiteral("schedules.ini"));
        const QString stored = file(QStringLiteral("client-certificate.pem"));
        FakeMtls server;
        {
            ScheduleClient sched(settings);
            sched.setBaseUrl(server.url());
            sched.refresh();
            QTRY_VERIFY(!sched.error().isEmpty());
            QVERIFY2(sched.error().contains(QStringLiteral("needs a client certificate")), qPrintable(sched.error()));
            QTRY_COMPARE(server.requests().size(), 2);
            QTRY_VERIFY(!sched.busy());
            QCOMPARE(server.certificates(), QStringList() << QString() << QString());

            QVERIFY(!sched.importCertificate(p12, QStringLiteral("wrong")).isEmpty());
            QVERIFY(!sched.importCertificate(file(QStringLiteral("missing.p12")), password).isEmpty());
            QVERIFY(sched.certificateName().isEmpty());
            QVERIFY(!QFile::exists(stored));

            // Right after the 403, so the connections without the certificate are still open.
            QCOMPARE(sched.importCertificate(p12, password), QString());
            QCOMPARE(sched.certificateName(), QStringLiteral("test-phone"));
            QVERIFY(sched.certificateExpiry() > QDateTime::currentDateTime());
            sched.refresh();
            QTRY_VERIFY2(sched.error().contains(QStringLiteral("API token")), qPrintable(sched.error()));
            QTRY_COMPARE(server.requests().size(), 4);
            QCOMPARE(QStringList(server.certificates().mid(2)),
                     QStringList() << QStringLiteral("test-phone") << QStringLiteral("test-phone"));
            sched.setApiToken(QStringLiteral("api-token"));
            sched.refresh();
            QTRY_COMPARE(sched.schedules().size(), 1);
            QTRY_COMPARE(server.requests().size(), 6);
        }
        const QFileDevice::Permissions others = QFileDevice::ReadGroup | QFileDevice::WriteGroup
                | QFileDevice::ReadOther | QFileDevice::WriteOther;
        QVERIFY(QFile::exists(stored));
        QVERIFY(!(QFile::permissions(stored) & others));

        // After a restart the very first request has it.
        ScheduleClient again(settings);
        again.refresh();
        QTRY_COMPARE(again.schedules().size(), 1);
        QCOMPARE(server.certificates().value(6), QStringLiteral("test-phone"));
        // It goes with requests to this server only, not into the default everyone uses.
        QVERIFY(QSslConfiguration::defaultConfiguration().localCertificate().isNull());

        QTRY_COMPARE(server.requests().size(), 8);
        QTRY_VERIFY(!again.busy());
        again.removeCertificate();
        QVERIFY(!QFile::exists(stored));
        again.refresh();
        QTRY_COMPARE(server.requests().size(), 10);
        QCOMPARE(server.certificates().last(), QString());
    }

    // Anywhere else Sailjail throws it away when the app closes.
    void settingsStayInTheAppsOwnDirectory()
    {
        QStandardPaths::setTestModeEnabled(true);
        const QString own = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
        QDir(own).removeRecursively();
        QVERIFY(own.endsWith(QStringLiteral("/nl.readefries/harbour-nestcontrol")));
        {
            ScheduleClient sched;
            sched.setApiToken(QStringLiteral("api-token"));
            QCOMPARE(sched.importCertificate(QStringLiteral(FIXTURE_DIR "/mtls/client.p12"),
                                             QStringLiteral("test")), QString());
            NestClient nest;
            nest.setCredentials(QStringLiteral("project"), QStringLiteral("client"), QStringLiteral("secret"));
        }
        ScheduleClient sched;
        NestClient nest;
        QCOMPARE(sched.apiToken(), QStringLiteral("api-token"));
        QCOMPARE(sched.certificateName(), QStringLiteral("test-phone"));
        QCOMPARE(nest.projectId(), QStringLiteral("project"));
        QCOMPARE(QDir(own).entryList(QDir::Files, QDir::Name),
                 QStringList() << QStringLiteral("client-certificate.pem") << QStringLiteral("nestcontrol.conf"));
        QDir(own).removeRecursively();
        QStandardPaths::setTestModeEnabled(false);
    }
};

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    // As in app/src/main.cpp; the settings directory comes from these.
    app.setOrganizationName(QStringLiteral("nl.readefries"));
    app.setApplicationName(QStringLiteral("harbour-nestcontrol"));
    if (app.arguments().contains(QLatin1String(FakeMtls::serveOption()))) {
        FakeMtlsServer server;
        return app.exec();
    }
    TestNestControl test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_nestcontrol.moc"
