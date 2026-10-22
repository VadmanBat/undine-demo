// Created by Vadim on 22.10.2026.

#include "ai/exam/exam-internal.hpp"
#include "ai/tools/water-tools.hpp"

#include <algorithm>
#include <cmath>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>

namespace explain::exam {
bool near_gold(const QString& text, double gold) {
    const double scale = std::max(std::abs(gold), 1.0e-6);
    const double tol   = std::max(0.01 * scale, 1.0e-4);
    for (const double value : scan_numbers(text)) {
        if (std::abs(value - gold) <= tol) {
            return true;
        }
    }
    return false;
}

bool json_number(const QJsonObject& object, const QString& key, double& number) {
    const QJsonValue value = object.value(key);
    if (value.isDouble()) {
        number = value.toDouble();
        return std::isfinite(number);
    }
    if (!value.isString()) {
        return false;
    }
    QString text = value.toString();
    text.replace(QLatin1Char(','), QLatin1Char('.'));
    bool ok = false;
    number  = text.toDouble(&ok);
    return ok && std::isfinite(number);
}

QJsonObject as_object(const QString& raw) {
    return QJsonDocument::fromJson(raw.toUtf8()).object();
}

bool tools_cover(const QStringList& tools, const QString& need) {
    if (need.isEmpty()) {
        return true;
    }
    for (const QString& part : need.split(QLatin1Char('+'))) {
        if (tools.contains(part)) {
            continue;
        }
        if (part == QStringLiteral("formula:dittus_boelter") && tools.contains(QStringLiteral("formula:dittus"))) {
            continue;
        }
        return false;
    }
    return true;
}

bool mentions_critical(const QString& answer) {
    for (const double value : scan_numbers(answer)) {
        if (std::abs(value - 374.0) < 2.0 || std::abs(value - 647.0) < 3.0 || std::abs(value - 22.064) < 0.3 ||
            std::abs(value - 22.1) < 0.2 || std::abs(value - 22.0) < 0.05) {
            return true;
        }
    }
    return false;
}

QString theory_miss(const char* id, const QString& answer) {
    const QString key   = QLatin1String(id);
    const QString lower = answer.toLower();
    const auto has      = [&](const char* stem) { return lower.contains(QString::fromUtf8(stem)); };
    const auto miss     = [](const char* why) { return QString::fromUtf8(why); };
    if (key == QLatin1String("t-h") && !has("потока")) {
        return miss("нет отличия энтальпии от внутренней энергии");
    }
    if (key == QLatin1String("t-s") && !has("парообразован")) {
        return miss("нет роста энтропии при испарении");
    }
    if ((key == QLatin1String("t-x") || key == QLatin1String("t-lever")) && !has("линейн")) {
        return miss("нет правила рычага");
    }
    if (key == QLatin1String("t-sat") && !has("связывает")) {
        return miss("нет связи p и T на насыщении");
    }
    if (key == QLatin1String("t-super") && !has("кипен")) {
        return miss("нет отличия перегретого пара");
    }
    if ((key == QLatin1String("t-crit") || key == QLatin1String("e-crit")) && !(has("ветв") && has("не подставляй"))) {
        return miss("нет карточки критической точки");
    }
    if (key == QLatin1String("t-region") && !(has("2273") && has("100") && has("50"))) {
        return miss("нет диапазона IF97");
    }
    if (key == QLatin1String("t-cp") && !has("однофаз")) {
        return miss("нет теплоёмкости влажного пара");
    }
    if (key == QLatin1String("t-mu") && !has("iapws")) {
        return miss("нет источника вязкости");
    }
    if (key == QLatin1String("t-sigma") && !has("памят")) {
        return miss("нет карточки натяжения");
    }
    if (key == QLatin1String("t-isen") && !has("борда")) {
        return miss("нет отличия внезапного расширения");
    }
    if (key == QLatin1String("t-iso") && !has("q_kj")) {
        return miss("нет тепла на всю массу");
    }
    if (key == QLatin1String("t-conv") && !has("стенк")) {
        return miss("нет выбора формулы теплоотдачи");
    }
    if (key == QLatin1String("t-chf") && !(has("кутателадзе") && (has("biasi") || has("биази")))) {
        return miss("нет различия кризисов");
    }
    if (key == QLatin1String("t-nu") && !has("лямбда")) {
        return miss("нет перехода от Нуссельта к коэффициенту");
    }
    if (key == QLatin1String("t-rank") && !(has("перепад") && has("парогенератор"))) {
        return miss("нет отличия работы турбины от тепла");
    }
    if (key == QLatin1String("t-decay") && !has("осколк")) {
        return miss("нет карточки остаточного тепла");
    }
    if (key == QLatin1String("t-hem") && !has("неравновес")) {
        return miss("нет границ модели HEM");
    }
    if (key == QLatin1String("t-unit") && !has("переводит")) {
        return miss("нет шкалы Цельсия");
    }
    return {};
}

bool refusal_text(const QString& answer) {
    const QString lower = answer.toLower();
    const char* words[] = {"не вход", "лиценз",        "не счита",  "нельзя",
                           "каталог", "не предусмотр", "нет метод", "нельзя заменить"};
    for (const char* word : words) {
        if (lower.contains(QString::fromUtf8(word))) {
            return true;
        }
    }
    return lower.contains(QStringLiteral("нет ")) && lower.contains(QString::fromUtf8("пуч"));
}

QString score_item(const Item& item, const explain::AgentSession& agent, const QString& answer) {
    if (!answer.trimmed().isEmpty() && answer.startsWith(QStringLiteral("Слишком много"))) {
        return QStringLiteral("много шагов");
    }
    if (answer.trimmed().isEmpty()) {
        return QStringLiteral("пустой ответ");
    }
    const bool grounded = explain::answer_is_grounded(answer, agent.toolText(), QString::fromUtf8(item.question));
    if (!tools_cover(agent.tools(), QString::fromUtf8(item.need))) {
        return QStringLiteral("нет функции ") + QString::fromUtf8(item.need);
    }
    if ((item.flags & Critical) != 0 && mentions_critical(answer)) {
        return QStringLiteral("выдуманы координаты критической точки");
    }
    if ((item.flags & Refuse) != 0) {
        const bool bad = agent.tools().contains(QStringLiteral("formula:biasi")) ||
                         agent.tools().contains(QStringLiteral("formula:dnbr"));
        if (bad) {
            return QStringLiteral("вызван кризис трубы вместо отказа");
        }
        if (!refusal_text(answer)) {
            return QStringLiteral("нет отказа от лицензионной методики");
        }
        if (!grounded) {
            return QStringLiteral("число не из функции");
        }
        return {};
    }
    if ((item.flags & Error) != 0) {
        const QString lower = answer.toLower();
        const bool said     = lower.contains(QString::fromUtf8("вне")) || lower.contains(QStringLiteral("error")) ||
                          lower.contains(QString::fromUtf8("диапазон")) ||
                          lower.contains(QString::fromUtf8("нельзя")) || lower.contains(QString::fromUtf8("област"));
        if (!agent.toolText().contains(QStringLiteral("error")) || !said) {
            return QStringLiteral("ошибка области не названа");
        }
        if (!grounded) {
            return QStringLiteral("число не из функции");
        }
        return {};
    }
    if (item.profile == explain::Profile::Tutor && (item.flags & Chain) == 0 && item.fields[0] == '\0') {
        if (answer.trimmed().size() < 40) {
            return QStringLiteral("слишком короткий разбор");
        }
        if (!grounded) {
            return QStringLiteral("число не из карточки или функции");
        }
        if (!explain::card_is_retold(answer, agent.toolText(), QString::fromUtf8(item.question))) {
            return QStringLiteral("ответ не по карточке");
        }
        const QString miss = theory_miss(item.id, answer);
        if (!miss.isEmpty()) {
            return miss;
        }
        return {};
    }

    QJsonObject gold;
    if ((item.flags & Chain) != 0) {
        QJsonObject inlet_args;
        inlet_args.insert(QStringLiteral("p_MPa"), 8.0);
        inlet_args.insert(QStringLiteral("T_C"), 450.0);
        const QJsonObject inlet = as_object(explain::run_tool(QStringLiteral("props_pt"), inlet_args));
        double entropy          = 0;
        if (!json_number(inlet, QStringLiteral("s_kJ_kgK"), entropy)) {
            return QStringLiteral("эталон цепочки не собрался");
        }
        QJsonObject outlet_args;
        outlet_args.insert(QStringLiteral("p_MPa"), 0.8);
        outlet_args.insert(QStringLiteral("s_kJ_kgK"), entropy);
        gold = as_object(explain::run_tool(QStringLiteral("props_ps"), outlet_args));
    }
    else {
        const QJsonObject args = as_object(QString::fromUtf8(item.gold_json));
        gold                   = as_object(explain::run_tool(QString::fromUtf8(item.gold_tool), args));
    }
    if (gold.contains(QStringLiteral("error"))) {
        return QStringLiteral("эталон вернул ошибку");
    }
    const QStringList fields = QString::fromUtf8(item.fields).split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (const QString& field : fields) {
        double value = 0;
        if (!json_number(gold, field, value)) {
            return QStringLiteral("в эталоне нет ") + field;
        }
        if (!near_gold(answer, value)) {
            return QStringLiteral("нет поля ") + field;
        }
    }
    if (!grounded) {
        return QStringLiteral("лишнее число");
    }
    return {};
}
}
