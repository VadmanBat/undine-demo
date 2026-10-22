// Created by Vadim on 19.10.2026.

#include "ai/reference/reference.hpp"

#include "ai/reference/reference-cards.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>

namespace {
using explain::cards::Card;

QStringList stems_of(const QString& text) {
    QStringList words;
    QString token;
    const auto flush = [&] {
        if (token.size() >= 4) {
            words.append(token);
        }
        token.clear();
    };
    for (const QChar ch : text) {
        if (ch.isLetterOrNumber()) {
            token.append(ch);
        }
        else {
            flush();
        }
    }
    flush();
    return words;
}

int score_card(const Card& card, const QString& query, const QStringList& words) {
    int score           = 0;
    const QString title = QString::fromUtf8(card.title).toLower();
    const QString keys  = QString::fromUtf8(card.keys);
    if (query.contains(QLatin1String(card.id))) {
        score += 4;
    }
    if (query.contains(title)) {
        score += 6;
    }
    if (QLatin1String(card.id) == QLatin1String("cp") &&
        (query.contains(QString::fromUtf8("теплоёмк")) || query.contains(QStringLiteral("cp")))) {
        score += 12;
    }
    if (QLatin1String(card.id) == QLatin1String("critical") && query.contains(QString::fromUtf8("критическ"))) {
        score += 14;
    }
    if (QLatin1String(card.id) == QLatin1String("effect-p") && query.contains(QString::fromUtf8("влия")) &&
        query.contains(QString::fromUtf8("давлен"))) {
        score += 20;
    }
    if (QLatin1String(card.id) == QLatin1String("effect-T") && query.contains(QString::fromUtf8("влия")) &&
        query.contains(QString::fromUtf8("температур"))) {
        score += 20;
    }
    if (QLatin1String(card.id) == QLatin1String("effect-x") && query.contains(QString::fromUtf8("влия")) &&
        query.contains(QString::fromUtf8("сухост"))) {
        score += 20;
    }
    const QStringList key_words = keys.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    const QString body          = QString::fromUtf8(card.body).toLower();
    for (const QString& word : words) {
        bool keyed = false;
        for (const QString& key : key_words) {
            if (key.size() >= 4 && (word.startsWith(key) || key.startsWith(word))) {
                keyed = true;
                break;
            }
        }
        if (keyed) {
            score += 5;
        }
        else if (title.contains(word)) {
            score += 3;
        }
        else if (body.contains(word)) {
            score += 1;
        }
    }
    return score;
}
}

namespace explain {
QString lookup_text(const QString& query, const QString& prefer_id) {
    int card_count           = 0;
    const cards::Card* table = cards::reference_cards(card_count);
    int prefer               = -1;
    if (!prefer_id.isEmpty()) {
        for (int index = 0; index < card_count; ++index) {
            if (prefer_id.compare(QLatin1String(table[index].id), Qt::CaseInsensitive) == 0) {
                prefer = index;
                break;
            }
        }
    }
    const auto append_card = [](QJsonArray& cards, const cards::Card& card) {
        QJsonObject item;
        item.insert(QStringLiteral("id"), QLatin1String(card.id));
        item.insert(QStringLiteral("title"), QString::fromUtf8(card.title));
        item.insert(QStringLiteral("body"), QString::fromUtf8(card.body));
        item.insert(QStringLiteral("cite"), QString::fromUtf8(card.cite));
        item.insert(QStringLiteral("next_tool"), QString::fromUtf8(card.next_tool));
        cards.append(item);
    };
    QJsonArray cards;
    if (prefer >= 0) {
        append_card(cards, table[prefer]);
    }
    else {
        const QString folded    = query.trimmed().toLower();
        const QStringList words = stems_of(folded);
        int best_at[3]          = {-1, -1, -1};
        int best_score[3]       = {0, 0, 0};
        for (int index = 0; index < card_count; ++index) {
            const int score = score_card(table[index], folded, words);
            for (int place = 0; place < 3; ++place) {
                if (score > best_score[place]) {
                    for (int shift = 2; shift > place; --shift) {
                        best_score[shift] = best_score[shift - 1];
                        best_at[shift]    = best_at[shift - 1];
                    }
                    best_score[place] = score;
                    best_at[place]    = index;
                    break;
                }
            }
        }
        for (int place = 0; place < 3; ++place) {
            if (best_at[place] < 0 || best_score[place] <= 0) {
                continue;
            }
            append_card(cards, table[best_at[place]]);
        }
    }
    QJsonObject object;
    if (cards.isEmpty()) {
        object.insert(QStringLiteral("error"),
                      QStringLiteral("в справочнике нет карточки, уточни параметр или задачу"));
    }
    else {
        object.insert(QStringLiteral("cards"), cards);
        object.insert(QStringLiteral("note"),
                      QStringLiteral("Карточка объясняет смысл. Число берётся только из функции."));
    }
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}
}
