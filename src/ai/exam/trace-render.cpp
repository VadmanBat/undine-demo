// Created by Vadim on 22.10.2026.

#include "ai/exam/trace-internal.hpp"
#include "ai/tools/water-tools.hpp"

#include <cmath>
#include <iostream>
#include <QJsonDocument>

namespace explain::trace {
QString comma_num(const QString& text) {
    QString copy = text;
    copy.replace(QLatin1Char('.'), QLatin1Char(','));
    return copy;
}

QJsonObject parsed(const QString& body) {
    return QJsonDocument::fromJson(body.toUtf8()).object();
}

QString think_call(const QString& name, int index, int total) {
    if (name == QLatin1String("lookup")) {
        return QStringLiteral(
            "Вид: теория. Просят смысл, определение или зависимость, не число точки. "
            "props_pt не вызываю, температуру и давление не выдумываю. "
            "Цепочка: lookup, затем пересказ карточки.");
    }
    if (name == QLatin1String("sat_p")) {
        return QStringLiteral(
            "Вид: задача. Нужна температура кипения при давлении из вопроса. "
            "Цепочка: sat_p, поле T_C. Сам не считаю.");
    }
    if (name == QLatin1String("sat_t")) {
        return QStringLiteral(
            "Вид: задача. Нужно давление кипения при температуре из вопроса. "
            "Цепочка: sat_t, поле p_MPa. Сам не считаю.");
    }
    if (name == QLatin1String("isentropic_px")) {
        return QStringLiteral(
            "Вид: задача. Сухость на входе задана. Цепочка: одна функция isentropic_px. "
            "Сухость в энтропию не подставляю. Сам разность энтальпий не считаю.");
    }
    if (name == QLatin1String("isobaric_heat")) {
        return QStringLiteral(
            "Вид: задача. Изобарный нагрев в цилиндре. Цепочка: isobaric_heat. "
            "Q, dU и L уже на всю массу. Сам не считаю.");
    }
    if (name == QLatin1String("formula")) {
        return QStringLiteral(
            "Вид: задача. Коэффициент или поток считает formula с id по имени метода. "
            "Коэффициент из памяти не беру.");
    }
    if (name == QLatin1String("props_pt") && total > 1) {
        return QStringLiteral(
            "Вид: задача, цепочка. Вход задан давлением и температурой, сухости нет. "
            "isentropic_px не вызываю и x=0 не подставляю. Сначала props_pt, из ответа возьму s_kJ_kgK.");
    }
    if (name == QLatin1String("props_ps") && index > 1) {
        return QStringLiteral(
            "Вид: задача, следующий шаг. Энтропия уже в ответе функции, это не сухость. "
            "Цепочка: props_ps по s_kJ_kgK и давлению выхода. Сам не считаю.");
    }
    if (name == QLatin1String("props_px") || name == QLatin1String("props_tx")) {
        return QStringLiteral(
            "Вид: задача. Влажный пар задан сухостью. Цепочка: двухфазное состояние. "
            "Правило рычага считает функция, не я. Сам не считаю.");
    }
    return QStringLiteral("Вид: задача. Число берёт функция. Аргументы только из вопроса. Сам не считаю.");
}

QString think_answer(bool expect_error, bool card_only, bool card_then_number) {
    if (expect_error) {
        return QStringLiteral("Функция вернула error. Точка вне области. Число не подставляю.");
    }
    if (card_only) {
        return QStringLiteral(
            "Карточка открыта. Пересказываю body, cite и next_tool: смысл и направление зависимости. "
            "Чисел расчёта в карточке нет, свои не добавляю.");
    }
    if (card_then_number) {
        return QStringLiteral("Сначала смысл карточки, затем только поля функции. Новую величину не вычисляю.");
    }
    return QStringLiteral("Числа только из ответа функции. Единицы из имени поля. Новую величину не вычисляю.");
}

QJsonObject call_message(const QString& name, const QJsonObject& args, const QString& id, const QString& think) {
    QJsonObject function;
    function.insert(QStringLiteral("name"), name);
    function.insert(QStringLiteral("arguments"), QString::fromUtf8(QJsonDocument(args).toJson(QJsonDocument::Compact)));
    QJsonObject call;
    call.insert(QStringLiteral("id"), id);
    call.insert(QStringLiteral("type"), QStringLiteral("function"));
    call.insert(QStringLiteral("function"), function);
    QJsonArray calls;
    calls.append(call);
    QJsonObject assistant;
    assistant.insert(QStringLiteral("role"), QStringLiteral("assistant"));
    assistant.insert(QStringLiteral("content"), QJsonValue());
    assistant.insert(QStringLiteral("tool_calls"), calls);
    assistant.insert(QStringLiteral("think"), think);
    return assistant;
}

QJsonObject tool_message(const QString& id, const QString& name, const QString& body) {
    QJsonObject tool;
    tool.insert(QStringLiteral("role"), QStringLiteral("tool"));
    tool.insert(QStringLiteral("tool_call_id"), id);
    tool.insert(QStringLiteral("name"), name);
    tool.insert(QStringLiteral("content"), body);
    return tool;
}

QString render_fields(const QJsonObject& object, const Field* fields, int count) {
    QStringList lines;
    for (int index = 0; index < count; ++index) {
        const QJsonValue value = object.value(QLatin1String(fields[index].key));
        if (value.isUndefined() || value.isNull()) {
            continue;
        }
        const QString text = value.isString() ? value.toString() : QString::number(value.toDouble(), 'g', 6);
        if (text.isEmpty()) {
            continue;
        }
        lines.append(QString::fromUtf8(fields[index].label).arg(comma_num(text)));
    }
    return lines.join(QStringLiteral(". "));
}

bool append_trace(QJsonArray& rows, explain::Profile profile, const QString& question, const QList<Step>& steps,
                  const Field* fields, int field_count, bool expect_error, const QString& preface) {
    QJsonArray messages;
    QJsonObject system;
    system.insert(QStringLiteral("role"), QStringLiteral("system"));
    system.insert(QStringLiteral("content"), explain::system_text(profile));
    QJsonObject user;
    user.insert(QStringLiteral("role"), QStringLiteral("user"));
    user.insert(QStringLiteral("content"), question);
    messages.append(system);
    messages.append(user);

    QString meaning;
    QJsonObject last;
    int index            = 0;
    bool saw_lookup      = false;
    const int step_count = steps.size();
    for (const Step& step : steps) {
        const QString id     = QStringLiteral("call_%1").arg(++index);
        const QString result = explain::run_tool(step.name, step.args);
        if (step.name == QLatin1String("lookup")) {
            saw_lookup = true;
        }
        last              = parsed(result);
        const bool failed = last.contains(QStringLiteral("error"));
        if (failed != expect_error && index == steps.size()) {
            std::cerr << "trace failed: " << question.toStdString() << " -> " << result.toStdString() << "\n";
            return false;
        }
        if (failed && !expect_error) {
            std::cerr << "trace failed: " << question.toStdString() << " -> " << result.toStdString() << "\n";
            return false;
        }
        if (!failed && index < steps.size()) {
            const QJsonArray earlier = last.value(QStringLiteral("cards")).toArray();
            if (!earlier.isEmpty()) {
                const QString body = earlier.at(0).toObject().value(QStringLiteral("body")).toString();
                if (!body.isEmpty()) {
                    meaning += body;
                    meaning += QLatin1Char('\n');
                }
            }
        }
        messages.append(call_message(step.name, step.args, id, think_call(step.name, index, step_count)));
        messages.append(tool_message(id, step.name, result));
    }

    QJsonObject shown      = last;
    const QJsonArray cards = last.value(QStringLiteral("cards")).toArray();
    if (!cards.isEmpty()) {
        shown = cards.at(0).toObject();
    }
    QString answer;
    if (expect_error) {
        answer = last.value(QStringLiteral("error")).toString();
    }
    else {
        answer = meaning + preface + render_fields(shown, fields, field_count);
    }
    if (answer.isEmpty()) {
        std::cerr << "trace empty answer: " << question.toStdString() << "\n";
        return false;
    }
    const bool card_only = !steps.isEmpty() && steps.last().name == QLatin1String("lookup");
    QJsonObject assistant;
    assistant.insert(QStringLiteral("role"), QStringLiteral("assistant"));
    assistant.insert(QStringLiteral("content"), answer);
    assistant.insert(QStringLiteral("think"), think_answer(expect_error, card_only, saw_lookup && !card_only));
    messages.append(assistant);

    QJsonObject row;
    row.insert(QStringLiteral("profile"),
               profile == explain::Profile::Tutor ? QStringLiteral("tutor") : QStringLiteral("solver"));
    row.insert(QStringLiteral("messages"), messages);
    rows.append(row);
    return true;
}

QJsonObject num(std::initializer_list<std::pair<const char*, double>> values) {
    QJsonObject object;
    for (const auto& value : values) {
        object.insert(QLatin1String(value.first), value.second);
    }
    return object;
}

QString mpa_text(double pressure) {
    const int digits = std::abs(pressure - std::round(pressure)) < 1e-6 ? 0 : 1;
    return QString::number(pressure, 'f', digits).replace(QLatin1Char('.'), QLatin1Char(','));
}
}
