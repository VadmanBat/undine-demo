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

AgentStep AgentSession::take_answer(const QJsonObject& message, bool theory_only) {
    QString text         = plain_answer(message.value(QStringLiteral("content")).toString());
    bool lookup_injected = false;
    if (theory_only && !lookup_used_) {
        const QString routed = route_card_id(question_);
        if (!routed.isEmpty()) {
            QJsonObject args;
            args.insert(QStringLiteral("id"), routed);
            args.insert(QStringLiteral("query"), routed);
            const QString result = run_tool(QStringLiteral("lookup"), args);
            tool_text_.append(result);
            tool_used_   = true;
            lookup_used_ = true;
            tools_.append(QStringLiteral("lookup"));
            lookup_injected = true;
            thought_.append(QStringLiteral("Смотрю справочник.\n"));
        }
    }
    const bool scope = asks_scope(question_);
    if (text.trimmed().isEmpty() && !route_nudged_ && !theory_only && !scope && asks_formula(question_)) {
        const QString routed = route_formula_id(question_);
        if (!routed.isEmpty() && !tools_.contains(QStringLiteral("formula:") + routed)) {
            route_nudged_ = true;
            QJsonObject args;
            args.insert(QStringLiteral("id"), routed);
            fill_formula_args(args, question_);
            const QString result = run_tool(QStringLiteral("formula"), args);
            tool_text_.append(result);
            tool_used_    = true;
            formula_used_ = true;
            tools_.append(QStringLiteral("formula"));
            tools_.append(QStringLiteral("formula:") + routed);
            push_user(QStringLiteral("formula id %1 уже посчитана: %2. Перепиши её числовое поле и ничего не вычисляй.")
                          .arg(routed, result));
            AgentStep step;
            step.callModel = true;
            step.status    = QStringLiteral("Переписываю поле формулы…");
            return step;
        }
    }
    if (!nudged_ && scope && !says_refusal(text)) {
        nudge(text, lookup_used_
                        ? QStringLiteral("Скажи, что лицензионный расчёт пучка сюда не входит и его нельзя заменить. "
                                         "biasi и dnbr не вызывай.")
                        : QStringLiteral("Это вне каталога. Вызови lookup про границу применимости и скажи, что расчёт "
                                         "пучка сюда не входит. biasi и dnbr не вызывай."));
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Смотрю границу каталога…");
        return step;
    }
    if (!nudged_ && theory_only && !lookup_used_) {
        nudge(text.isEmpty() ? QStringLiteral("нет карточки") : text,
              QStringLiteral("Сначала lookup с коротким query. Объясни по body карточки и назови cite. "
                             "Число, если оно нужно, возьми отдельной функцией."));
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Смотрю справочник…");
        return step;
    }
    if (!nudged_ && !theory_only && !scope && asks_formula(question_) && !formula_used_) {
        nudge(text, QStringLiteral("Возьми formula. Если id неясен, сначала topic или query и выбери id из списка. "
                                   "Затем вызови formula с этим id и числами вопроса. Перепиши числовое поле ответа. "
                                   "Другую формулу не подставляй."));
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Считаю по IF97…");
        return step;
    }
    if (!id_nudged_ && !theory_only && !scope && asks_formula(question_) && formula_used_) {
        bool named = false;
        for (const QString& tool : tools_) {
            if (tool.startsWith(QStringLiteral("formula:")) && tool.size() > 8) {
                named = true;
                break;
            }
        }
        if (!named) {
            id_nudged_ = true;
            nudge(text, QStringLiteral(
                            "Повтори formula с коротким id из инструкции, без описания. "
                            "Диттус dittus_boelter, Михеев mikheev, Гниелински gnielinski, Биази biasi, "
                            "Кутателадзе kutateladze, Зубер zuber, Дарси darcy, Блазиус blasius, Рейнольдс reynolds, "
                            "Ренкин rankine, остаточное decay_heat, насос pump, lmtd, паросодержание void_hom, "
                            "труба nusselt_tube, таблетка fuel_pellet, парогенератор sg_power, ячейка bundle_dh, "
                            "нивелирный head, Жуковский joukowsky."));
            AgentStep step;
            step.callModel = true;
            step.status    = QStringLiteral("Уточняю id формулы…");
            return step;
        }
    }
    if (chain_left_ > 0 && !theory_only && asks_superheat(question_) && !tools_.contains(QStringLiteral("props_ps"))) {
        --chain_left_;
        chain_nudged_ = true;
        nudge(text,
              QStringLiteral("Вход задан температурой, не сухостью. Сначала props_pt, из ответа возьми s_kJ_kgK "
                             "и вызови props_ps(p2, это s). isentropic_px не вызывай. Перепиши h и s на выходе."));
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Считаю изоэнтропу по температуре…");
        return step;
    }
    if (!nudged_ && !theory_only && asks_isobaric(question_) && !isobaric_used_) {
        nudge(text, QStringLiteral("Для изобарного нагрева в цилиндре вызови isobaric_heat(m_kg, p_MPa, x, T2_C) "
                                   "и перепиши v1_m3_kg, h2_kJ_kg, Q_kJ, dU_kJ, L_kJ. "
                                   "h2 — энтальпия, не u. v1 — начальный объём, не v2."));
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Считаю по IF97…");
        return step;
    }
    if (!nudged_ && !theory_only && asks_expansion(question_) && !isentropic_used_) {
        nudge(text, QStringLiteral("Для изоэнтропного расширения вызови isentropic_px(p1_MPa, x, p2_MPa) и перепиши "
                                   "h1_kJ_kg, x2, h2_kJ_kg, l_kJ_kg. Сухость x в энтропию не подставляй."));
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Считаю по IF97…");
        return step;
    }
    if (!ground_nudged_ && !theory_only && tool_used_ && !answer_is_grounded(text, tool_text_, question_)) {
        freeze_first();
        ground_nudged_ = true;
        push_assistant(text);
        push_user(
            QStringLiteral("В ответе есть число, которого нет в ответах функций. "
                           "Перепиши только их поля. Новое число не вычисляй."));
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Сверяю числа с функциями…");
        return step;
    }
    if (!card_nudged_ && !lookup_injected && lookup_used_ && theory_only &&
        answer_has_anchor(route_card_id(question_), text) && !card_is_retold(text, tool_text_, question_)) {
        freeze_first();
        card_nudged_ = true;
        push_assistant(text);
        QString card_prompt = QStringLiteral(
            "Перескажи body первой карточки и назови cite. Термины карточки сохрани. "
            "Формулу, которой нет в body, не пиши.");
        if (question_.contains(QString::fromUtf8("критическ"))) {
            card_prompt += QStringLiteral(" Координаты критической точки не пиши.");
        }
        push_user(card_prompt);
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Сверяю ответ со справочником…");
        return step;
    }
    if (!args_nudged_ && formula_used_ && tool_text_.contains(QString::fromUtf8("нужн")) &&
        !tool_has_value(tool_text_)) {
        freeze_first();
        args_nudged_ = true;
        push_assistant(text);
        push_user(QStringLiteral(
            "Повтори formula с тем же id. Каждое число вопроса передай одноимённым полем: p_MPa, T_C, d_m, G, x, "
            "Re, L_m, dp_Pa, t_s, T_op_s, Q_m3_s, eta, dT1_K, dT2_K, q_l_W_m, lambda_W_mK. "
            "Не пиши, что точка вне области."));
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Повторяю формулу с числами…");
        return step;
    }
    if (!error_nudged_ && !scope && tool_text_.contains(QString::fromUtf8("вне области")) &&
        !tool_has_value(tool_text_) && !says_tool_error(text)) {
        freeze_first();
        error_nudged_ = true;
        push_assistant(text);
        push_user(QStringLiteral("Функция вернула error. Напиши, что точка вне области, и не подставляй число."));
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Передаю ошибку функции…");
        return step;
    }
    if (!quote_nudged_ && formula_used_) {
        const QString prompt = quote_prompt(text, tool_text_, question_);
        if (!prompt.isEmpty()) {
            quote_nudged_ = true;
            nudge(text, prompt);
            AgentStep step;
            step.callModel = true;
            step.status    = QStringLiteral("Переписываю поле функции…");
            return step;
        }
    }
    if (!crit_nudged_ && question_.contains(QString::fromUtf8("критическ")) && states_critical(text)) {
        crit_nudged_ = true;
        nudge(text, QStringLiteral("Координаты критической точки не пиши: в карточке и в полях функций их нет. "
                                   "Перескажи карточку и назови cite."));
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Убираю координаты критической точки…");
        return step;
    }
    if (!empty_nudged_ && !theory_only && tool_used_ && text.trimmed().isEmpty()) {
        freeze_first();
        empty_nudged_ = true;
        push_assistant(text);
        push_user(QStringLiteral(
                      "Ответ пустой. Перепиши число из последнего ответа функции, как оно записано, с единицей: ") +
                  tool_text_.right(500));
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Жду число из функции…");
        return step;
    }
    if (!nudged_ && !theory_only && !scope && !tool_used_ && asks_number(question_)) {
        nudge(text, QStringLiteral("Число возьми из функции. Вызови её и ответь значением из ответа, с единицей."));
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Считаю по IF97…");
        return step;
    }

    if (!theory_only && tool_used_) {
        const ToolField field    = answer_field(tool_text_, question_);
        const bool has_field     = !field.ok || quoted_value(text, field.value);
        const bool grounded      = answer_is_grounded(text, tool_text_, question_);
        const bool thin          = text.count(QLatin1Char('.')) + text.count(QLatin1Char('\n')) < 2;
        const OutletState outlet = asks_superheat(question_) ? isentropic_outlet(tool_text_) : OutletState{};
        const bool has_outlet    = !outlet.ok || (quoted_value(text, outlet.h) && quoted_value(text, outlet.s));
        if (!has_field || !grounded || !has_outlet || thin) {
            QString story = written_solution(tools_, tool_text_);
            if (outlet.ok && (!quoted_value(story, outlet.h) || !quoted_value(story, outlet.s))) {
                story += QStringLiteral("\nЭнтальпия на выходе %1 кДж/кг, энтропия %2 кДж/(кг·К).")
                             .arg(show_num(outlet.h_token), show_num(outlet.s_token));
            }
            if (field.ok && !asks_superheat(question_) && !quoted_value(story, field.value)) {
                const QByteArray key_bytes = field.key.toUtf8();
                const QString phrase       = field_phrase(key_bytes.constData(), field.token);
                story += phrase.isEmpty() ? QStringLiteral("\nИтог %1.").arg(show_num(field.token))
                                          : QStringLiteral("\n") + phrase + QLatin1Char('.');
            }
            if (story.size() >= 40) {
                text          = story;
                quote_nudged_ = true;
            }
            else if (field.ok && (!has_field || !grounded)) {
                const QByteArray key_bytes = field.key.toUtf8();
                const QString phrase       = field_phrase(key_bytes.constData(), field.token);
                text                       = phrase.isEmpty() ? QStringLiteral("Итог %1.").arg(show_num(field.token))
                                                              : phrase + QLatin1Char('.');
                quote_nudged_              = true;
            }
        }
    }
    const QString routed_id = route_card_id(question_);
    const bool anchored     = answer_has_anchor(routed_id, text);
    if (routed_id == QStringLiteral("critical") && lookup_used_) {
        const bool invented = states_critical(text);
        const bool retold   = card_is_retold(text, tool_text_, question_);
        const QString body  = card_publication(tool_text_, question_);
        if (body.size() >= 40 && !states_critical(body) && (invented || !retold || !anchored)) {
            text         = body;
            crit_nudged_ = true;
        }
    }
    else if (theory_only && lookup_used_ &&
             (!card_is_retold(text, tool_text_, question_) || !answer_is_grounded(text, tool_text_, question_) ||
              !anchored)) {
        const QString body = card_publication(tool_text_, question_);
        if (body.size() >= 40) {
            text         = body;
            card_nudged_ = true;
        }
    }
    if (asks_scope(question_) && !says_refusal(text)) {
        if (!lookup_used_) {
            QJsonObject args;
            args.insert(QStringLiteral("id"), QStringLiteral("scope"));
            args.insert(QStringLiteral("query"), QStringLiteral("scope"));
            const QString result = run_tool(QStringLiteral("lookup"), args);
            tool_text_.append(result);
            tool_used_   = true;
            lookup_used_ = true;
            tools_.append(QStringLiteral("lookup"));
        }
        const QString body = card_publication(tool_text_, question_);
        if (body.size() >= 40 && says_refusal(body)) {
            text         = body;
            card_nudged_ = true;
        }
    }

    freeze_first();
    push_assistant(text);
    AgentStep step;
    step.answer = text;
    step.status = QStringLiteral("Готово. Можно спросить ещё.");
    return step;
}
}
