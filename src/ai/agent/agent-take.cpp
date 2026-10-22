// Created by Vadim on 22.10.2026.

#include "ai/agent/agent-detail.hpp"
#include "ai/agent/agent-session.hpp"
#include "ai/tools/water-tools.hpp"

#include <algorithm>
#include <cmath>
#include <QJsonDocument>
#include <QRegularExpression>

namespace explain {
using namespace detail;

AgentStep AgentSession::take_calls(const QJsonObject& message, QJsonArray calls) {
    const bool last_round = ++rounds_ > 6;
    if (last_round && cap_nudged_) {
        AgentStep step;
        step.status = QStringLiteral("Слишком много шагов расчёта.");
        step.answer = step.status;
        freeze_first();
        return step;
    }
    tool_used_ = true;
    messages_.append(assistant_message(message, calls));
    QStringList names;
    for (const QJsonValue& value : calls) {
        const QJsonObject call = value.toObject();
        QString name     = call.value(QStringLiteral("function")).toObject().value(QStringLiteral("name")).toString();
        QJsonObject args = arguments_of(call);
        if (name == QStringLiteral("sat_p") || name == QStringLiteral("sat_t")) {
            name = correct_saturation(name, args, question_);
        }
        if ((name == QStringLiteral("props_ps") || name == QStringLiteral("props_ph") ||
             name == QStringLiteral("props_tx") || name == QStringLiteral("props_px")) &&
            !asks_superheat(question_) && !asks_expansion(question_)) {
            const QString text = normalized_question(question_);
            if (text.contains(QString::fromUtf8("мпа")) && text.contains(QChar(0x00B0))) {
                name = QStringLiteral("props_pt");
            }
        }
        if (name == QStringLiteral("props_pt")) {
            const QString text            = normalized_question(question_);
            const QList<double> pressures = capture_numbers(text, QStringLiteral("(\\d+(?:\\.\\d+)?)\\s*мпа"));
            const QList<double> temps = capture_numbers(text, QStringLiteral("(\\d+(?:\\.\\d+)?)\\s*") + QChar(0x00B0));
            if (!pressures.isEmpty()) {
                args.insert(QStringLiteral("p_MPa"), pressures.first());
            }
            if (!temps.isEmpty()) {
                args.insert(QStringLiteral("T_C"), temps.first());
            }
        }
        if (name == QStringLiteral("formula")) {
            const QString routed = route_formula_id(question_);
            if (!routed.isEmpty()) {
                args.insert(QStringLiteral("id"), routed);
            }
            fill_formula_args(args, question_);
        }
        if (name == QStringLiteral("isentropic_px")) {
            isentropic_used_ = true;
        }
        if (name == QStringLiteral("isobaric_heat")) {
            isobaric_used_ = true;
        }
        if (name == QStringLiteral("formula")) {
            formula_used_ = true;
        }
        if (name == QStringLiteral("lookup")) {
            const QString routed = route_card_id(question_);
            if (!routed.isEmpty()) {
                args.insert(QStringLiteral("id"), routed);
            }
            lookup_used_ = true;
        }
        thought_.append(thought_line(name, args));
        if (!thought_.endsWith(QLatin1Char('\n'))) {
            thought_.append(QLatin1Char('\n'));
        }
        const QString result = run_tool(name, args);
        tool_text_.append(result);
        tools_.append(name);
        if (name == QStringLiteral("formula")) {
            QString id              = args.value(QStringLiteral("id")).toString().trimmed().toLower();
            const QString canonical = QJsonDocument::fromJson(result.toUtf8())
                                          .object()
                                          .value(QStringLiteral("id"))
                                          .toString()
                                          .trimmed()
                                          .toLower();
            if (!canonical.isEmpty()) {
                id = canonical;
            }
            if (!id.isEmpty()) {
                tools_.append(QStringLiteral("formula:") + id);
            }
        }
        QJsonObject tool;
        tool.insert(QStringLiteral("role"), QStringLiteral("tool"));
        tool.insert(QStringLiteral("tool_call_id"), call.value(QStringLiteral("id")));
        tool.insert(QStringLiteral("name"), name);
        tool.insert(QStringLiteral("content"), result);
        messages_.append(tool);
        names.append(name);
        if (name == QStringLiteral("props_pt") && asks_superheat(question_) &&
            !tools_.contains(QStringLiteral("props_ps"))) {
            const QJsonObject state       = QJsonDocument::fromJson(result.toUtf8()).object();
            const QString entropy         = state.value(QStringLiteral("s_kJ_kgK")).toString();
            const QString text            = normalized_question(question_);
            const QList<double> pressures = capture_numbers(text, QStringLiteral("(\\d+(?:\\.\\d+)?)\\s*мпа"));
            if (!entropy.isEmpty() && pressures.size() >= 2) {
                QJsonObject outlet;
                outlet.insert(QStringLiteral("p_MPa"), pressures.at(1));
                outlet.insert(QStringLiteral("s_kJ_kgK"), entropy);
                thought_.append(QStringLiteral("Считаю состояние на выходе по давлению и энтропии входа.\n"));
                const QString outlet_result = run_tool(QStringLiteral("props_ps"), outlet);
                tool_text_.append(outlet_result);
                tools_.append(QStringLiteral("props_ps"));
                QJsonObject outlet_tool;
                outlet_tool.insert(QStringLiteral("role"), QStringLiteral("tool"));
                outlet_tool.insert(QStringLiteral("name"), QStringLiteral("props_ps"));
                outlet_tool.insert(QStringLiteral("content"), outlet_result);
                messages_.append(outlet_tool);
                names.append(QStringLiteral("props_ps"));
            }
        }
    }
    if (last_round) {
        cap_nudged_ = true;
        push_user(QStringLiteral("Больше функции не вызывай. Перепиши числовые поля последнего ответа функции."));
    }
    AgentStep step;
    step.callModel = true;
    step.status    = QStringLiteral("Считаю…");
    return step;
}
}
