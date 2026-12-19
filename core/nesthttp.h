// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QJsonObject>
#include <QString>

class QNetworkReply;

namespace NestHttp {

struct Result
{
    int status = 0;         // HTTP status, 0 when there was no answer
    QJsonObject json;       // the body, when it is a JSON object
    QString errorCode;      // "invalid_grant", "FAILED_PRECONDITION", "UNAUTHENTICATED", ...
    QString errorMessage;   // for people
    bool ok() const { return status >= 200 && status < 300; }
};

// Reads a finished reply. Google answers errors in two shapes: OAuth's
// {"error": "invalid_grant", "error_description": "..."} and the APIs'
// {"error": {"code": 400, "message": "...", "status": "FAILED_PRECONDITION"}}.
Result read(QNetworkReply *reply);

// Qt 5.6 has no transfer timeout: abort the reply when it hasn't finished after msec.
void setTimeout(QNetworkReply *reply, int msec = 20000);

} // namespace NestHttp
