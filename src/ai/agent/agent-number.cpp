// Created by Vadim on 22.10.2026.

#include "ai/agent/agent-detail.hpp"

#include <algorithm>
#include <cmath>
#include <QJsonDocument>
#include <QRegularExpression>

namespace explain::detail {
bool has_digit(const QString& question) {
    for (const QChar ch : question) {
        if (ch.isDigit()) {
            return true;
        }
    }
    return false;
}

QList<double> scan_numbers(const QString& text) {
    QList<double> found;
    QString token;
    const auto take = [&] {
        if (token.isEmpty()) {
            return;
        }
        QString piece = token;
        piece.replace(QLatin1Char(','), QLatin1Char('.'));
        bool ok            = false;
        const double value = piece.toDouble(&ok);
        token.clear();
        if (ok && std::isfinite(value)) {
            found.append(value);
        }
    };
    for (int index = 0; index < text.size(); ++index) {
        const QChar ch = text.at(index);
        if (ch.isDigit() || (ch == QLatin1Char('.') && index + 1 < text.size() && text.at(index + 1).isDigit())) {
            token.append(ch);
            continue;
        }
        const bool decimal_comma = ch == QLatin1Char(',') && !token.isEmpty() && token.back().isDigit() &&
                                   index + 1 < text.size() && text.at(index + 1).isDigit();
        if (decimal_comma) {
            token.append(ch);
            continue;
        }
        if (ch.isSpace() && !token.isEmpty()) {
            int cursor = index + 1;
            while (cursor < text.size() && text.at(cursor).isSpace()) {
                ++cursor;
            }
            const bool keep =
                cursor < text.size() && (text.at(cursor) == QLatin1Char('\\') || text.at(cursor) == QChar(0x00B7) ||
                                         text.at(cursor) == QChar(0x22C5) || text.at(cursor) == QChar(0x00D7) ||
                                         text.at(cursor) == QLatin1Char('*'));
            if (keep) {
                continue;
            }
        }
        if (ch == QLatin1Char('\\') && !token.isEmpty() && token.back().isDigit()) {
            const QString rest = text.mid(index + 1);
            const int marker   = rest.startsWith(QStringLiteral("cdot"))    ? 4
                                 : rest.startsWith(QStringLiteral("times")) ? 5
                                                                            : 0;
            if (marker > 0) {
                int cursor = index + 1 + marker;
                while (cursor < text.size() && (text.at(cursor).isSpace() || text.at(cursor) == QLatin1Char('$'))) {
                    ++cursor;
                }
                const bool braced = text.mid(cursor, 4) == QStringLiteral("10^{");
                const bool plain  = text.mid(cursor, 3) == QStringLiteral("10^");
                if (braced || plain) {
                    cursor += plain && !braced ? 3 : 4;
                    int sign = 1;
                    if (cursor < text.size() && text.at(cursor) == QLatin1Char('+')) {
                        ++cursor;
                    }
                    else if (cursor < text.size() && text.at(cursor) == QLatin1Char('-')) {
                        sign = -1;
                        ++cursor;
                    }
                    int exponent_value = 0;
                    const int exp_at   = cursor;
                    while (cursor < text.size() && text.at(cursor).isDigit()) {
                        exponent_value = exponent_value * 10 + text.at(cursor).digitValue();
                        ++cursor;
                    }
                    if (cursor > exp_at) {
                        token.append(QLatin1Char('e'));
                        if (sign < 0) {
                            token.append(QLatin1Char('-'));
                        }
                        token.append(QString::number(exponent_value));
                        index = cursor - 1;
                        continue;
                    }
                }
            }
        }
        const bool times =
            !token.isEmpty() && token.back().isDigit() &&
            (ch == QChar(0x00B7) || ch == QChar(0x22C5) || ch == QChar(0x00D7) || ch == QLatin1Char('*'));
        if (times) {
            int cursor = index + 1;
            while (cursor < text.size() && text.at(cursor).isSpace()) {
                ++cursor;
            }
            if (cursor + 1 < text.size() && text.at(cursor) == QLatin1Char('1') &&
                text.at(cursor + 1) == QLatin1Char('0')) {
                cursor += 2;
                while (cursor < text.size() && text.at(cursor).isSpace()) {
                    ++cursor;
                }
                if (cursor < text.size() && text.at(cursor) == QLatin1Char('^')) {
                    ++cursor;
                    while (cursor < text.size() && text.at(cursor).isSpace()) {
                        ++cursor;
                    }
                    int sign = 1;
                    if (cursor < text.size() && text.at(cursor) == QLatin1Char('+')) {
                        ++cursor;
                    }
                    else if (cursor < text.size() && text.at(cursor) == QLatin1Char('-')) {
                        sign = -1;
                        ++cursor;
                    }
                    int exponent_value = 0;
                    const int exp_at   = cursor;
                    while (cursor < text.size() && text.at(cursor).isDigit()) {
                        exponent_value = exponent_value * 10 + text.at(cursor).digitValue();
                        ++cursor;
                    }
                    if (cursor > exp_at) {
                        token.append(QLatin1Char('e'));
                        if (sign < 0) {
                            token.append(QLatin1Char('-'));
                        }
                        token.append(QString::number(exponent_value));
                        index = cursor - 1;
                        continue;
                    }
                }
            }
        }
        const bool exponent =
            (ch == QLatin1Char('e') || ch == QLatin1Char('E')) && !token.isEmpty() && token.back().isDigit();
        if (exponent) {
            const int sign_at = index + 1;
            const bool sign =
                sign_at < text.size() && (text.at(sign_at) == QLatin1Char('+') || text.at(sign_at) == QLatin1Char('-'));
            const int digit_at = index + (sign ? 2 : 1);
            if (digit_at < text.size() && text.at(digit_at).isDigit()) {
                token.append(QLatin1Char('e'));
                if (sign) {
                    token.append(text.at(sign_at));
                    ++index;
                }
                continue;
            }
        }
        take();
    }
    take();
    return found;
}

bool number_covered(double value, const QList<double>& found) {
    if (std::abs(value - std::round(value)) < 1e-9 && std::abs(value) < 20.0) {
        return true;
    }
    if (std::abs(value - 100.0) < 0.05) {
        for (const double have : found) {
            if (std::abs(have - 99.6) < 0.5) {
                return true;
            }
        }
    }
    for (const double have : found) {
        const double scale = std::max(1.0, std::abs(have));
        if (std::abs(value - have) <= 0.005 * scale) {
            return true;
        }
    }
    return false;
}

bool asks_number(const QString& question) {
    if (has_digit(question)) {
        return true;
    }
    const QString lower = question.toLower();
    const char* words[] = {"кипен",   "энтальп", "энтроп", "сухост",  "работ",  "плотност",
                           "определ", "найд",    "вычисл", "сколько", "давлен", "температур"};
    for (const char* word : words) {
        if (contains_word(lower, word)) {
            return true;
        }
    }
    return false;
}

QString plain_answer(QString text) {
    const int think_end = text.indexOf(QStringLiteral("</think>"));
    if (think_end >= 0) {
        text = text.mid(think_end + 8);
    }
    text.remove(QStringLiteral("<|im_end|>"));
    text.remove(QStringLiteral("<|im_start|>"));
    int from = 0;
    while (from < text.size()) {
        const int start = text.indexOf(QStringLiteral("<tool_call>"), from);
        if (start < 0) {
            break;
        }
        const int end = text.indexOf(QStringLiteral("</tool_call>"), start);
        if (end < 0) {
            text.remove(start, text.size() - start);
            break;
        }
        text.remove(start, end + 12 - start);
        from = start;
    }
    QString kept;
    kept.reserve(text.size());
    for (int index = 0; index < text.size(); ++index) {
        const QChar ch = text.at(index);
        if (ch.isHighSurrogate()) {
            ++index;
            continue;
        }
        const ushort code = ch.unicode();
        if (code < 32 && code != '\n' && code != '\t') {
            continue;
        }
        if (code >= 0x2E80 && code <= 0x9FFF) {
            continue;
        }
        if (code >= 0xAC00 && code <= 0xD7AF) {
            continue;
        }
        if (code >= 0xF900 && code <= 0xFAFF) {
            continue;
        }
        if (code >= 0xFF00 && code <= 0xFFEF) {
            continue;
        }
        if (code == 0xFFFD) {
            continue;
        }
        kept.append(ch);
    }
    return kept.trimmed();
}
}
