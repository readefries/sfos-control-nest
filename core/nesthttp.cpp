// SPDX-License-Identifier: AGPL-3.0-or-later
#include "nesthttp.h"

#include <QJsonDocument>
#include <QNetworkReply>
#include <QPointer>
#include <QTimer>

namespace NestHttp {

Result read(QNetworkReply *reply)
{
    Result result;
    result.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
    if (doc.isObject())
        result.json = doc.object();
    if (result.ok())
        return result;

    const QJsonValue error = result.json.value(QStringLiteral("error"));
    if (error.isObject()) {
        const QJsonObject e = error.toObject();
        result.errorCode = e.value(QStringLiteral("status")).toString();
        result.errorMessage = e.value(QStringLiteral("message")).toString();
    } else if (error.isString()) {
        result.errorCode = error.toString();
        result.errorMessage = result.json.value(QStringLiteral("error_description")).toString();
    }
    if (result.errorMessage.isEmpty()) {
        if (result.status == 0)
            result.errorMessage = reply->error() == QNetworkReply::OperationCanceledError
                    ? QStringLiteral("No answer from Google") : reply->errorString();
        else
            result.errorMessage = QStringLiteral("HTTP %1").arg(result.status);
    }
    return result;
}

void setTimeout(QNetworkReply *reply, int msec)
{
    QPointer<QNetworkReply> guard(reply);
    QTimer::singleShot(msec, reply, [guard]() {
        if (guard && guard->isRunning())
            guard->abort();
    });
}

} // namespace NestHttp
