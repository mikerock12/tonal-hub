#pragma once

#include <QDateTime>
#include <QLocale>
#include <QRegularExpression>
#include <QString>
#include <QTimeZone>
#include <limits>

namespace spotify_request {
constexpr qint64 unknownProbeMs = 60000;
constexpr qint64 windowMs = 30000;
constexpr int massPerWindow = 24;

inline qint64 seconds(qint64 millis) { return millis / 1000 + (millis % 1000 != 0); }
inline qint64 millis(qint64 value) {
    return value > std::numeric_limits<qint64>::max() / 1000
        ? std::numeric_limits<qint64>::max() : value * 1000;
}
inline qint64 deadline(qint64 now, qint64 delay) {
    return delay > std::numeric_limits<qint64>::max() - now
        ? std::numeric_limits<qint64>::max() : now + delay;
}
inline QDateTime httpDate(const QByteArray &raw) {
    auto value = QString::fromLatin1(raw).simplified();
    const int comma = value.indexOf(',');
    if (comma >= 0 && value.endsWith(" GMT")) {
        // HTTP dates use English names and UTC, independent of the system locale.
        const auto payload = value.mid(comma + 1, value.size() - comma - 5).trimmed();
        auto parsed = QLocale::c().toDateTime(payload, "dd MMM yyyy HH:mm:ss");
        if (!parsed.isValid()) parsed = QLocale::c().toDateTime(payload, "dd-MMM-yy HH:mm:ss",
            QDate::currentDate().year()-49);
        if (parsed.isValid()) return QDateTime(parsed.date(), parsed.time(), QTimeZone::UTC);
    }
    const auto parsed = QLocale::c().toDateTime(value, "ddd MMM d HH:mm:ss yyyy");
    if (parsed.isValid()) return QDateTime(parsed.date(), parsed.time(), QTimeZone::UTC);
    return QDateTime::fromString(value, Qt::RFC2822Date);
}
inline qint64 retryAfter(const QByteArray &raw, const QByteArray &date, qint64 received) {
    const auto header = QString::fromLatin1(raw.trimmed());
    static const QRegularExpression digits(QStringLiteral("^[0-9]+$"));
    if (digits.match(header).hasMatch()) {
        bool ok = false;
        const qint64 value = header.toLongLong(&ok);
        return ok ? value : std::numeric_limits<qint64>::max();
    }
    const auto target = httpDate(raw);
    if (!target.isValid()) return -1;
    const auto server = httpDate(date);
    return seconds(qMax<qint64>(0, target.toMSecsSinceEpoch() - (server.isValid() ? server.toMSecsSinceEpoch() : received)));
}
inline QString reason(const QString &wire) {
    return wire == "QUOTA_EXCEEDED" || wire == "RATE_LIMIT" || wire == "ENDPOINT_LIMIT" ? wire : QStringLiteral("UNKNOWN_429");
}
inline QString units(qint64 count, const QString &singular, const QString &plural) {
    return QString::number(count) + ' ' + (count == 1 ? singular : plural);
}
inline QString duration(qint64 value, bool spoken = false) {
    const auto days = value / 86400, hours = value / 3600 % 24, minutes = value / 60 % 60, secs = value % 60;
    if (spoken) {
        QString prefix;
        if (days) prefix += units(days, "dia", "dias") + ", ";
        if (days || hours) prefix += units(hours, "hora", "horas") + ", ";
        if (minutes || !prefix.isEmpty()) prefix += units(minutes, "minuto", "minutos") + " e ";
        return prefix + units(secs, "segundo", "segundos");
    }
    const auto tail = QStringLiteral("%1 s").arg(secs, days || hours || minutes ? 2 : 0, 10, QLatin1Char('0'));
    if (!days && !hours && !minutes) return tail;
    const auto minutesText = QStringLiteral("%1 min ").arg(minutes, days || hours ? 2 : 0, 10, QLatin1Char('0')) + tail;
    if (!days && !hours) return minutesText;
    const auto hoursText = QStringLiteral("%1 h ").arg(hours, days ? 2 : 0, 10, QLatin1Char('0')) + minutesText;
    return days ? units(days, "dia", "dias") + ' ' + hoursText : hoursText;
}
inline QString message(const QString &why, qint64 remaining, bool spoken = false) {
    const bool quota = why == "QUOTA_EXCEEDED";
    if (remaining < 0) return quota ? QStringLiteral("Quota de consultas do Spotify esgotada. Prazo de liberação não informado.")
                                     : QStringLiteral("Spotify limitou as consultas. Prazo de liberação não informado.");
    if (remaining == 0) return QStringLiteral("Você já pode tentar novamente.");
    return (quota ? QStringLiteral("Quota de consultas do Spotify esgotada. Novas tentativas em ")
                  : QStringLiteral("Spotify temporariamente limitado. Tente novamente em ")) + duration(remaining, spoken) + '.';
}
}
