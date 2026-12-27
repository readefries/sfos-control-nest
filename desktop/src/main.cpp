// SPDX-License-Identifier: AGPL-3.0-or-later
//
// nestcontrol: the desktop UI (Kirigami) for the nest-schedules daemon, on the same core as the
// phone's harbour-nestcontrol.

#include "desktopsettings.h"
#include "nestclient.h"
#include "scheduleclient.h"
#include "service.h"

#include <QGuiApplication>
#include <QIcon>
#include <QLoggingCategory>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QStyleHints>

#ifdef NESTCONTROL_HAVE_KCOLORSCHEME
#include <KColorSchemeManager>
#endif

Q_LOGGING_CATEGORY(lcTheme, "nestcontrol.theme", QtWarningMsg)

namespace {

// Breeze's colours come from KDE's colour scheme, which only Plasma sets; elsewhere (Sway, GNOME)
// it stays light whatever the desktop prefers. So pick Breeze Dark or Light by the preference
// Qt reads from the desktop portal (org.freedesktop.appearance color-scheme), and follow it when
// it changes. On Plasma, its own scheme stays.
void followColorScheme(QGuiApplication *app)
{
#ifdef NESTCONTROL_HAVE_KCOLORSCHEME
    if (qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains(QLatin1String("KDE"), Qt::CaseInsensitive))
        return;
    KColorSchemeManager *manager = KColorSchemeManager::instance();
    manager->setAutosaveChanges(false);
    auto apply = [manager](Qt::ColorScheme scheme) {
        qCDebug(lcTheme) << "colour scheme" << scheme;
        if (scheme == Qt::ColorScheme::Dark)
            manager->activateSchemeId(QStringLiteral("BreezeDark"));
        else if (scheme == Qt::ColorScheme::Light)
            manager->activateSchemeId(QStringLiteral("BreezeLight"));
    };
    apply(app->styleHints()->colorScheme());
    QObject::connect(app->styleHints(), &QStyleHints::colorSchemeChanged, manager, apply);
#else
    Q_UNUSED(app)
#endif
}

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    // Settings go to ~/.config/nl.readefries/nestcontrol/ (in the Flatpak, under ~/.var/app/).
    app.setOrganizationName(QStringLiteral("nl.readefries"));
    app.setApplicationName(QStringLiteral("nestcontrol"));
    app.setApplicationDisplayName(QStringLiteral("Nest Control"));
    app.setApplicationVersion(QStringLiteral(NESTCONTROL_VERSION));
    // The Wayland app id: matches nl.readefries.NestControl.desktop, for its icon and name.
    app.setDesktopFileName(QStringLiteral("nl.readefries.NestControl"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("nl.readefries.NestControl"),
                                       QIcon(QStringLiteral(":/icons/nestcontrol.svg"))));

    // Plasma's style where there is one; Fusion elsewhere (Sway, GNOME without it installed).
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE"))
        QQuickStyle::setStyle(QStringLiteral("org.kde.desktop"));
    QQuickStyle::setFallbackStyle(QStringLiteral("Fusion"));
    followColorScheme(&app);

    Service service;
    NestClient nest(&service);
    ScheduleClient sched(&service);
    QObject::connect(&app, &QGuiApplication::applicationStateChanged, &nest,
                     [&nest](Qt::ApplicationState state) {
        nest.setApplicationActive(state == Qt::ApplicationActive);
    });
    DesktopSettings desktop;

    QQmlApplicationEngine engine;
    QQmlContext *context = engine.rootContext();
    context->setContextProperty(QStringLiteral("service"), &service);
    context->setContextProperty(QStringLiteral("nest"), &nest);
    context->setContextProperty(QStringLiteral("sched"), &sched);
    context->setContextProperty(QStringLiteral("desktop"), &desktop);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return 1;
    nest.refresh();
    return app.exec();
}
