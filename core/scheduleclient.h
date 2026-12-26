// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class Service;

// What QML sees as "sched": the schedules of the nest-schedules daemon. The daemon owns and executes
// them; this only edits them.
class ScheduleClient : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QVariantList schedules READ schedules NOTIFY schedulesChanged)

public:
    explicit ScheduleClient(Service *service, QObject *parent = nullptr);

    bool busy() const { return m_requests > 0; }
    QString error() const { return m_error; }
    QVariantList schedules() const { return m_schedules; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void addSchedule(const QVariantMap &entry);
    Q_INVOKABLE void updateSchedule(const QString &name, const QVariantMap &entry);
    Q_INVOKABLE void removeSchedule(const QString &name);

signals:
    void busyChanged();
    void errorChanged();
    void schedulesChanged();

private:
    void change(const QByteArray &verb, const QString &path, const QVariantMap &body);
    void load(bool keepError);
    void setError(const QString &error);
    void addRequests(int count);

    Service *m_service;
    int m_requests = 0;
    QString m_error;
    QVariantList m_schedules;
};
