// SPDX-License-Identifier: AGPL-3.0-or-later
#include "fakemtls.h"
#include "fakeservice.h"

#include "nestclient.h"
#include "scheduleclient.h"
#include "service.h"

#include <QDir>
#include <QSettings>
#include <QStandardPaths>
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

    Service *service(const FakeService &fake)
    {
        Service *service = new Service(file(QStringLiteral("settings%1.ini").arg(++m_count)), this);
        service->setConnection(fake.url(), fake.token);
        return service;
    }

    NestClient *client(const FakeService &fake)
    {
        NestClient *nest = new NestClient(service(fake), this);
        nest->setCommandDelay(0);
        nest->setHoldTime(2000);
        return nest;
    }

    void load(NestClient *nest)
    {
        nest->refresh();
        QTRY_VERIFY(nest->loaded());
    }

    static QJsonObject command(const char *field, const QJsonValue &value)
    {
        QJsonObject command;
        command.insert(QLatin1String(field), value);
        return command;
    }

private slots:
    void roundsSetpoints()
    {
        QCOMPARE(NestClient::roundSetpoint(18.72731), 18.5);
        QCOMPARE(NestClient::roundSetpoint(18.76), 19.0);
        QCOMPARE(NestClient::roundSetpoint(4.0), 9.0);
        QCOMPARE(NestClient::roundSetpoint(40.0), 32.0);
    }

    void loadsThermostat()
    {
        FakeService fake;
        NestClient *nest = client(fake);
        load(nest);
        QCOMPARE(nest->name(), QStringLiteral("Nest"));
        QCOMPARE(nest->room(), QString::fromUtf8("Únder"));
        QVERIFY(nest->online());
        QVERIFY(qAbs(nest->ambient() - 18.93) < 0.01);
        QCOMPARE(nest->humidity(), 52);
        QVERIFY(qAbs(nest->setpoint() - 18.727) < 0.01);
        QVERIFY(nest->heatingOn());
        QCOMPARE(nest->availableModes(), QStringList() << QStringLiteral("HEAT") << QStringLiteral("OFF"));
        QVERIFY(!nest->eco());
        QVERIFY(nest->ecoAvailable());
        QVERIFY(qAbs(nest->ecoHeat() - 16.77) < 0.01);
        QCOMPARE(nest->hvac(), QStringLiteral("OFF"));
        QVERIFY(nest->canChangeSetpoint());
        QCOMPARE(nest->lastUpdate().toUTC(), QDateTime(QDate(2026, 12, 26), QTime(12, 0), Qt::UTC));
        QVERIFY(nest->error().isEmpty());
        QCOMPARE(fake.requests, QStringList() << QStringLiteral("GET /status"));
    }

    void unknownValues()
    {
        FakeService fake;
        for (const char *key : {"ambientCelsius", "ambientHumidityPercent", "heatCelsius", "ecoHeatCelsius"})
            fake.thermostat.insert(QLatin1String(key), QJsonValue());
        NestClient *nest = client(fake);
        load(nest);
        QVERIFY(qIsNaN(nest->ambient()));
        QVERIFY(qIsNaN(nest->setpoint()));
        QVERIFY(qIsNaN(nest->ecoHeat()));
        QCOMPARE(nest->humidity(), -1);
    }

    void googleTroubleKeepsTheThermostat()
    {
        FakeService fake;
        NestClient *nest = client(fake);
        load(nest);
        fake.lastError = QStringLiteral("Google is out");
        nest->refresh();
        QTRY_COMPARE(nest->error(), QStringLiteral("Google is out"));
        QVERIFY(nest->loaded());
        fake.lastError.clear();
        nest->refresh();
        QTRY_VERIFY(nest->error().isEmpty());
    }

    void noThermostat()
    {
        FakeService fake;
        fake.thermostat = QJsonObject();
        NestClient *nest = client(fake);
        nest->refresh();
        QTRY_VERIFY(!nest->error().isEmpty());
        QVERIFY(!nest->loaded());
    }

    void setpointIsDebounced()
    {
        FakeService fake;
        NestClient *nest = client(fake);
        nest->setCommandDelay(200);
        load(nest);
        nest->stepSetpoint(0.5);    // from 18.5, rounded
        QCOMPARE(nest->setpoint(), 19.0);
        nest->stepSetpoint(0.5);
        nest->setSetpoint(20.3);
        QCOMPARE(nest->setpoint(), 20.5);
        QTRY_COMPARE(fake.commands.size(), 1);
        QCOMPARE(fake.commands.first(), command("setpoint", 20.5));
        QTest::qWait(300);
        QCOMPARE(fake.commands.size(), 1);
    }

    void heldValueSurvivesStalePoll()
    {
        FakeService fake;
        NestClient *nest = client(fake);
        load(nest);
        fake.lagging = true;
        nest->setSetpoint(21.0);
        QTRY_COMPARE(fake.commands.size(), 1);
        QTRY_VERIFY(!nest->busy());
        nest->refresh();
        QTRY_COMPARE(fake.requests.size(), 3);
        QTRY_VERIFY(!nest->busy());
        QCOMPARE(nest->setpoint(), 21.0);

        // Once the hold runs out, the thermostat's word counts again.
        QTest::qWait(2100);
        nest->refresh();
        QTRY_VERIFY(qAbs(nest->setpoint() - 18.727) < 0.01);
    }

    void setpointRefusedWhileEco()
    {
        FakeService fake;
        fake.thermostat.insert(QStringLiteral("eco"), true);
        fake.thermostat.insert(QStringLiteral("heatCelsius"), QJsonValue());
        NestClient *nest = client(fake);
        load(nest);
        QVERIFY(nest->eco());
        QVERIFY(!nest->canChangeSetpoint());
        nest->stepSetpoint(0.5);
        nest->setSetpoint(20.0);
        QTest::qWait(50);
        QVERIFY(fake.commands.isEmpty());
    }

    void failedCommandReverts()
    {
        FakeService fake;
        NestClient *nest = client(fake);
        load(nest);
        // Someone switched eco on elsewhere; the app doesn't know yet.
        fake.thermostat.insert(QStringLiteral("eco"), true);
        fake.refuse = QStringLiteral("Command not allowed in current thermostat mode.");
        nest->setSetpoint(22.0);
        QCOMPARE(nest->setpoint(), 22.0);
        QTRY_COMPARE(nest->error(), fake.refuse);
        QTRY_VERIFY(nest->eco());
        QVERIFY(qAbs(nest->setpoint() - 18.727) < 0.01);
        QCOMPARE(nest->error(), fake.refuse);   // the refresh doesn't hide it
    }

    void modeAndEco()
    {
        FakeService fake;
        NestClient *nest = client(fake);
        load(nest);
        nest->setHeatingOn(false);
        QVERIFY(!nest->heatingOn());
        QVERIFY(!nest->canChangeSetpoint());
        QTRY_COMPARE(fake.commands.size(), 1);
        QCOMPARE(fake.commands.at(0), command("mode", QStringLiteral("off")));
        QTRY_VERIFY(!nest->busy());
        nest->setHeatingOn(true);
        QTRY_COMPARE(fake.commands.size(), 2);
        nest->setEco(true);
        QVERIFY(nest->eco());
        QTRY_COMPARE(fake.commands.size(), 3);
        QCOMPARE(fake.commands.at(1), command("mode", QStringLiteral("heat")));
        QCOMPARE(fake.commands.at(2), command("eco", true));
    }

    void changingTheConnectionStartsOver()
    {
        FakeService slow;
        FakeService other;
        other.thermostat.insert(QStringLiteral("name"), QStringLiteral("Other"));
        Service *connection = service(slow);
        NestClient nest(connection);
        slow.delay = 300;
        nest.refresh();
        QTRY_COMPARE(slow.requests.size(), 1);
        connection->setConnection(other.url() + QStringLiteral("/ "), other.token);
        QTRY_COMPARE(nest.name(), QStringLiteral("Other"));
        // The answer from the first one is too late to count.
        QTest::qWait(500);
        QCOMPARE(nest.name(), QStringLiteral("Other"));
        QVERIFY(!nest.busy());
    }

    void nothingWithoutAToken()
    {
        FakeService fake;
        Service *connection = service(fake);
        connection->setConnection(fake.url(), QString());
        QVERIFY(!connection->configured());
        NestClient nest(connection);
        ScheduleClient sched(connection);
        nest.refresh();
        sched.refresh();
        QTest::qWait(50);
        QVERIFY(!nest.busy() && !sched.busy());
    }

    void editsSchedules()
    {
        FakeService fake;
        ScheduleClient sched(service(fake));
        QVariantMap night;
        night.insert(QStringLiteral("name"), QStringLiteral("night"));
        sched.addSchedule(night);
        QVERIFY(sched.busy());
        QTRY_COMPARE(sched.schedules().size(), 1);
        QTRY_VERIFY(!sched.busy());
        sched.updateSchedule(QStringLiteral("night"), night);
        QTRY_VERIFY(!sched.busy());
        sched.removeSchedule(QStringLiteral("night"));
        QTRY_VERIFY(sched.schedules().isEmpty());
        QTRY_VERIFY(!sched.busy());
        QCOMPARE(fake.requests, QStringList()
                 << QStringLiteral("POST /schedules") << QStringLiteral("GET /schedules")
                 << QStringLiteral("PUT /schedules/night") << QStringLiteral("GET /schedules")
                 << QStringLiteral("DELETE /schedules/night") << QStringLiteral("GET /schedules"));

        fake.refuse = QStringLiteral("days must be a non-empty list");
        sched.addSchedule(night);
        QTRY_VERIFY(!sched.busy());
        QCOMPARE(sched.error(), fake.refuse);
    }

    void checksTheConnection()
    {
        FakeService fake;
        Service *connection = service(fake);
        connection->check();
        QVERIFY(connection->checking());
        QTRY_VERIFY(!connection->checking());
        QVERIFY(connection->checkOk());
        QVERIFY(connection->checkMessage().contains(QStringLiteral("Nest")));

        connection->setConnection(fake.url(), QStringLiteral("wrong"));
        connection->check();
        QTRY_VERIFY(!connection->checking());
        QVERIFY(!connection->checkOk());
        QVERIFY(connection->checkMessage().contains(QStringLiteral("API token")));

        connection->setConnection(fake.url(), fake.token);
        fake.thermostat = QJsonObject();
        fake.lastError = QStringLiteral("Google is out");
        connection->check();
        QTRY_COMPARE(connection->checkMessage(), fake.lastError);
        QVERIFY(!connection->checkOk());

        fake.close();
        connection->setConnection(QStringLiteral("http://127.0.0.1:1"), fake.token);
        connection->check();
        QTRY_VERIFY(!connection->checking());
        QVERIFY(!connection->checkOk());
        QVERIFY(!connection->checkMessage().isEmpty());
    }

    void clientCertificateLetsTheAppIn()
    {
        // Trust the pretend server, as the phone trusts the real one's certificate.
        QSslConfiguration trusting = QSslConfiguration::defaultConfiguration();
        trusting.setCaCertificates(QList<QSslCertificate>() << FakeMtlsServer::load("server.pem"));
        QSslConfiguration::setDefaultConfiguration(trusting);
        const QString p12 = QStringLiteral(FIXTURE_DIR "/mtls/client.p12");
        const QString password = QStringLiteral("test");
        const QString settings = file(QStringLiteral("mtls.ini"));
        const QString stored = file(QStringLiteral("client-certificate.pem"));
        const QString none = QStringLiteral("/status ");
        const QString shown = QStringLiteral("/status test-phone");
        FakeMtls server;
        {
            Service service(settings);
            service.setConnection(server.url(), QStringLiteral("wrong"));
            service.check();
            QTRY_VERIFY(!service.checking());
            QVERIFY2(service.checkMessage().contains(QStringLiteral("needs a client certificate")),
                     qPrintable(service.checkMessage()));
            QTRY_COMPARE(server.requests(), QStringList() << none);

            QVERIFY(!service.importCertificate(p12, QStringLiteral("wrong")).isEmpty());
            QVERIFY(!service.importCertificate(file(QStringLiteral("missing.p12")), password).isEmpty());
            QVERIFY(service.certificateName().isEmpty());
            QVERIFY(!QFile::exists(stored));

            // Right after the 403, so the connection without the certificate is still open.
            QCOMPARE(service.importCertificate(p12, password), QString());
            QCOMPARE(service.certificateName(), QStringLiteral("test-phone"));
            QVERIFY(service.certificateExpiry() > QDateTime::currentDateTime());
            service.check();
            QTRY_VERIFY(!service.checking());
            QVERIFY2(service.checkMessage().contains(QStringLiteral("API token")),
                     qPrintable(service.checkMessage()));
            service.setConnection(server.url(), QStringLiteral("api-token"));
            service.check();
            QTRY_VERIFY(service.checkOk());
            QTRY_COMPARE(server.requests(), QStringList() << none << shown << shown);
        }
        const QFileDevice::Permissions others = QFileDevice::ReadGroup | QFileDevice::WriteGroup
                | QFileDevice::ReadOther | QFileDevice::WriteOther;
        QVERIFY(QFile::exists(stored));
        QVERIFY(!(QFile::permissions(stored) & others));

        // After a restart the very first request has it.
        Service again(settings);
        again.check();
        QTRY_VERIFY(again.checkOk());
        QTRY_COMPARE(server.requests().value(3), shown);
        // It goes with requests to this server only, not into the default everyone uses.
        QVERIFY(QSslConfiguration::defaultConfiguration().localCertificate().isNull());

        again.removeCertificate();
        QVERIFY(!QFile::exists(stored));
        again.check();
        QTRY_VERIFY(!again.checking());
        QTRY_COMPARE(server.requests().value(4), none);
    }

    // Anywhere else Sailjail throws it away when the app closes.
    void settingsStayInTheAppsOwnDirectory()
    {
        QStandardPaths::setTestModeEnabled(true);
        const QString own = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
        QDir(own).removeRecursively();
        QVERIFY(own.endsWith(QStringLiteral("/nl.readefries/harbour-nestcontrol")));
        {
            // What a version that signed in with Google itself left behind.
            QDir().mkpath(own);
            QSettings old(own + QStringLiteral("/nestcontrol.conf"), QSettings::IniFormat);
            old.setValue(QStringLiteral("auth/refreshToken"), QStringLiteral("secret"));
            old.setValue(QStringLiteral("credentials/clientSecret"), QStringLiteral("secret"));
            old.setValue(QStringLiteral("schedules/apiToken"), QStringLiteral("api-token"));
        }
        {
            Service service;
            QCOMPARE(service.apiToken(), QStringLiteral("api-token"));
            service.setConnection(QStringLiteral("https://nest.example"), QStringLiteral("new-token"));
            QCOMPARE(service.importCertificate(QStringLiteral(FIXTURE_DIR "/mtls/client.p12"),
                                               QStringLiteral("test")), QString());
        }
        Service service;
        QCOMPARE(service.baseUrl(), QStringLiteral("https://nest.example"));
        QCOMPARE(service.apiToken(), QStringLiteral("new-token"));
        QCOMPARE(service.certificateName(), QStringLiteral("test-phone"));
        QCOMPARE(QDir(own).entryList(QDir::Files, QDir::Name),
                 QStringList() << QStringLiteral("client-certificate.pem") << QStringLiteral("nestcontrol.conf"));
        QFile conf(own + QStringLiteral("/nestcontrol.conf"));
        QVERIFY(conf.open(QIODevice::ReadOnly));
        QVERIFY(!conf.readAll().contains("secret"));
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
