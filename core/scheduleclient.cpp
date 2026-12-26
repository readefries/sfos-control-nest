// SPDX-License-Identifier: AGPL-3.0-or-later
#include "scheduleclient.h"
#include "service.h"

#include <QJsonArray>

ScheduleClient::ScheduleClient(Service *service, QObject *parent)
    : QObject(parent)
    , m_service(service)
{
}

void ScheduleClient::refresh()
{
    load(false);
}

void ScheduleClient::addSchedule(const QVariantMap &entry)
{
    change("POST", QStringLiteral("/schedules"), entry);
}

void ScheduleClient::updateSchedule(const QString &name, const QVariantMap &entry)
{
    change("PUT", QStringLiteral("/schedules/") + name, entry);
}

void ScheduleClient::removeSchedule(const QString &name)
{
    change("DELETE", QStringLiteral("/schedules/") + name, QVariantMap());
}

void ScheduleClient::change(const QByteArray &verb, const QString &path, const QVariantMap &body)
{
    addRequests(1);
    m_service->request(verb, path, QJsonObject::fromVariantMap(body), this,
                       [this](const Service::Result &result) {
        setError(result.error);
        // Show what the daemon has now, and what went wrong if it did.
        load(!result.ok());
        addRequests(-1);
    });
}

void ScheduleClient::load(bool keepError)
{
    if (!m_service->configured())
        return;
    addRequests(1);
    m_service->request("GET", QStringLiteral("/schedules"), QJsonObject(), this,
                       [this, keepError](const Service::Result &result) {
        if (!keepError)
            setError(result.error);
        if (result.ok()) {
            m_schedules = result.json.value(QStringLiteral("schedules")).toArray().toVariantList();
            emit schedulesChanged();
        }
        addRequests(-1);
    });
}

void ScheduleClient::setError(const QString &error)
{
    if (error == m_error)
        return;
    m_error = error;
    emit errorChanged();
}

void ScheduleClient::addRequests(int count)
{
    const bool wasBusy = busy();
    m_requests += count;
    if (busy() != wasBusy)
        emit busyChanged();
}
