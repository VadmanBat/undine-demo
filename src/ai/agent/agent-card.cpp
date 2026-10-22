// Created by Vadim on 22.10.2026.

#include "ai/agent/agent-detail.hpp"

#include <algorithm>
#include <cmath>
#include <QJsonDocument>
#include <QRegularExpression>

namespace explain::detail {
QString first_card_body(const QString& tools) {
    const QString key = QStringLiteral("\"body\":\"");
    const int at      = tools.indexOf(key);
    if (at < 0) {
        return {};
    }
    QString body;
    for (int index = at + key.size(); index < tools.size(); ++index) {
        const QChar ch = tools.at(index);
        if (ch == QLatin1Char('\\') && index + 1 < tools.size()) {
            body.append(tools.at(index + 1));
            ++index;
            continue;
        }
        if (ch == QLatin1Char('"')) {
            break;
        }
        body.append(ch);
    }
    return body;
}

QString json_field(const QString& object, const char* key) {
    const QString marker = QStringLiteral("\"") + QLatin1String(key) + QStringLiteral("\":\"");
    const int at         = object.indexOf(marker);
    if (at < 0) {
        return {};
    }
    QString value;
    for (int index = at + marker.size(); index < object.size(); ++index) {
        const QChar ch = object.at(index);
        if (ch == QLatin1Char('\\') && index + 1 < object.size()) {
            value.append(object.at(index + 1));
            ++index;
            continue;
        }
        if (ch == QLatin1Char('"')) {
            break;
        }
        value.append(ch);
    }
    return value;
}

QString object_around_id(const QString& tools, const QString& id) {
    if (id.isEmpty()) {
        return {};
    }
    const QString marker = QStringLiteral("\"id\":\"") + id + QStringLiteral("\"");
    const int id_at      = tools.indexOf(marker);
    if (id_at < 0) {
        return {};
    }
    const int start = tools.lastIndexOf(QLatin1Char('{'), id_at);
    const int end   = tools.indexOf(QLatin1Char('}'), id_at);
    if (start < 0 || end < start) {
        return {};
    }
    return tools.mid(start, end - start + 1);
}

QString relevant_card_body(const QString& tools, const QString& question) {
    const QString object = object_around_id(tools, route_card_id(question));
    const QString named  = json_field(object, "body");
    if (named.size() >= 40) {
        return named;
    }
    return first_card_body(tools);
}

QString card_publication(const QString& tools, const QString& question) {
    const QString object = object_around_id(tools, route_card_id(question));
    QString body         = json_field(object, "body");
    QString cite         = json_field(object, "cite");
    if (body.size() < 40) {
        body = first_card_body(tools);
        cite.clear();
    }
    if (!cite.isEmpty()) {
        body += QLatin1Char('\n');
        body += cite;
    }
    return body;
}

QStringList fresh_stems(const QString& body, const QString& question) {
    QStringList stems;
    QString token;
    const QString lower_q = question.toLower();
    const auto flush      = [&] {
        if (token.size() >= 6) {
            const QString stem = token.left(5);
            if (!lower_q.contains(stem) && !stems.contains(stem)) {
                stems.append(stem);
            }
        }
        token.clear();
    };
    for (const QChar ch : body.toLower()) {
        if (ch.isLetter()) {
            token.append(ch);
        }
        else {
            flush();
        }
    }
    flush();
    return stems;
}
}

namespace explain {
using namespace detail;

bool card_is_retold(const QString& answer, const QString& tools, const QString& question) {
    const QStringList stems = fresh_stems(relevant_card_body(tools, question), question);
    if (stems.size() < 2) {
        return true;
    }
    const QString lower = answer.toLower();
    int hits            = 0;
    for (const QString& stem : stems) {
        if (lower.contains(stem)) {
            ++hits;
        }
    }
    return hits >= 2;
}

bool answer_is_grounded(const QString& answer, const QString& tools, const QString& question) {
    QList<double> found = scan_numbers(tools);
    found += scan_numbers(question);
    for (const double value : scan_numbers(answer)) {
        if (!number_covered(value, found)) {
            return false;
        }
    }
    return true;
}
}
