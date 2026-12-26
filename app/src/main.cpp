// SPDX-License-Identifier: AGPL-3.0-or-later
//
// harbour-nestcontrol: the Silica UI for the nest-schedules daemon, which
// runs at home and does the talking to Google.

#include "nestclient.h"
#include "scheduleclient.h"
#include "service.h"

#include <sailfishapp.h>

#include <QGuiApplication>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickView>
#include <QScopedPointer>

int main(int argc, char *argv[])
{
    QScopedPointer<QGuiApplication> app(SailfishApp::application(argc, argv));
    // Must match OrganizationName and ApplicationName in harbour-nestcontrol.desktop.
    app->setOrganizationName(QStringLiteral("nl.readefries"));
    app->setApplicationName(QStringLiteral("harbour-nestcontrol"));
    app->setApplicationVersion(QStringLiteral(NESTCONTROL_VERSION));

    Service service;
    NestClient nest(&service);
    ScheduleClient sched(&service);
    QObject::connect(app.data(), &QGuiApplication::applicationStateChanged, &nest,
                     [&nest](Qt::ApplicationState state) {
        nest.setApplicationActive(state == Qt::ApplicationActive);
    });

    QScopedPointer<QQuickView> view(SailfishApp::createView());
    view->rootContext()->setContextProperty(QStringLiteral("service"), &service);
    view->rootContext()->setContextProperty(QStringLiteral("nest"), &nest);
    view->rootContext()->setContextProperty(QStringLiteral("sched"), &sched);
    view->rootContext()->setContextProperty(QStringLiteral("appVersion"), app->applicationVersion());
    view->setSource(SailfishApp::pathToMainQml());
    view->show();
    nest.refresh();
    return app->exec();
}
