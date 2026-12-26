// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QDir>
#include <QStandardPaths>
#include <QString>

// Where the app keeps its settings. Sailjail only gives it its own directory under
// ~/.config/<org>/<app>/. QSettings' own <app>.conf next to that is in a tmpfs, so everything in
// it is gone when the app closes.
inline QString defaultSettingsPath()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/nestcontrol.conf");
}
