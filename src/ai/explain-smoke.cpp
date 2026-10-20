// Created by Vadim on 19.10.2026.

#include "ai/formulas.hpp"
#include "ai/llama-session.hpp"
#include "ai/water-chapter.hpp"
#include "ai/water-tools.hpp"

#include <cmath>
#include <iostream>
#include <QApplication>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <QTimer>

int run_explain_smoke(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", QByteArray("offscreen"));
    QApplication application(argc, argv);
    const LlamaRuntime runtime = locate_llama_runtime();
    if (runtime.server.isEmpty() || runtime.model.isEmpty()) {
        std::cerr << "llama runtime not found\n";
        return 2;
    }

    const QString system_text = explain::system_text();
    const QStringList questions = {
        QStringLiteral("Какая температура кипения воды при давлении 0,1 МПа? Напиши значение"),
        QStringLiteral("В парогенераторе влажный пар при p1 = 1,0 МПа и x1 = 0,85. Пар изоэнтропно расширяется до "
                       "p2 = 0,1 МПа. Найди h1, x2, h2 и техническую работу l = h1 - h2, кДж/кг."),
        QStringLiteral("Коэффициент теплоотдачи воды по формуле Диттуса–Боелтера: 15 МПа, 300 °C, диаметр 0,01 м, "
                       "массовая скорость 3000 кг/(м²·с), нагрев. Напиши альфа."),
        QStringLiteral("В цилиндре с подвижным поршнем находится 0,8 кг влажного водяного пара при давлении "
                       "0,5 МПа и степени сухости 0,7. Пар изобарно нагревается до 300 °C. "
                       "Найди v1, h2, Q, изменение внутренней энергии и работу расширения."),
    };
    QJsonObject gold_args;
    gold_args.insert(QStringLiteral("id"), QStringLiteral("dittus_boelter"));
    gold_args.insert(QStringLiteral("p_MPa"), 15.0);
    gold_args.insert(QStringLiteral("T_C"), 300.0);
    gold_args.insert(QStringLiteral("d_m"), 0.01);
    gold_args.insert(QStringLiteral("G"), 3000.0);
    const QJsonObject gold = QJsonDocument::fromJson(explain::run_formula(gold_args).toUtf8()).object();
    bool gold_ok = false;
    const double gold_alpha = gold.value(QStringLiteral("alpha_W_m2K")).toString().toDouble(&gold_ok);
    if (!gold_ok) {
        std::cerr << "dittus gold missing\n";
        return 1;
    }

    LlamaSession session;
    QString answer;
    QString error;
    QStringList tools_used;
    bool done   = false;
    bool nudged = false;
    int rounds  = 0;
    int step    = 0;
    QJsonArray messages;
    QEventLoop loop;
    QTimer::singleShot(300000, &loop, &QEventLoop::quit);

    const auto ask_next = [&] {
        if (step >= questions.size()) {
            done = true;
            loop.quit();
            return;
        }
        messages = QJsonArray();
        QJsonObject system;
        system.insert(QStringLiteral("role"), QStringLiteral("system"));
        system.insert(QStringLiteral("content"), system_text);
        QJsonObject user;
        user.insert(QStringLiteral("role"), QStringLiteral("user"));
        user.insert(QStringLiteral("content"), questions.at(step));
        messages.append(system);
        messages.append(user);
        rounds = 0;
        nudged = false;
        tools_used.clear();
        answer.clear();
        session.complete(messages, explain::tool_schemas());
    };

    QObject::connect(&session, &LlamaSession::failed, &loop, [&](const QString& message) {
        error = message;
        loop.quit();
    });
    QObject::connect(&session, &LlamaSession::turnReady, &application, [&](const QJsonObject& message) {
        const QJsonArray calls = explain::tool_calls_from(message);
        if (!calls.isEmpty() && rounds < 6) {
            ++rounds;
            messages.append(explain::assistant_message(message, calls));
            for (const QJsonValue& value : calls) {
                const QJsonObject call = value.toObject();
                const QString name =
                    call.value(QStringLiteral("function")).toObject().value(QStringLiteral("name")).toString();
                const QJsonObject args = explain::arguments_of(call);
                const QString result   = explain::run_tool(name, args);
                QJsonObject tool;
                tool.insert(QStringLiteral("role"), QStringLiteral("tool"));
                tool.insert(QStringLiteral("tool_call_id"), call.value(QStringLiteral("id")));
                tool.insert(QStringLiteral("name"), name);
                tool.insert(QStringLiteral("content"), result);
                messages.append(tool);
                tools_used.append(name);
                if (name == QStringLiteral("formula")) {
                    const QString id = args.value(QStringLiteral("id")).toString().trimmed().toLower();
                    if (!id.isEmpty()) {
                        tools_used.append(QStringLiteral("formula:") + id);
                    }
                }
                std::cout << "tool " << name.toStdString() << " "
                          << QJsonDocument(args).toJson(QJsonDocument::Compact).toStdString() << "\n"
                          << std::flush;
            }
            session.complete(messages, explain::tool_schemas());
            return;
        }
        answer = message.value(QStringLiteral("content")).toString();
        std::cout << answer.toUtf8().toStdString() << "\n" << std::flush;
        const bool boiling_ok = answer.contains(QStringLiteral("99")) || answer.contains(QStringLiteral("100"));
        const bool turbine_numbers = (answer.contains(QStringLiteral("2474")) || answer.contains(QStringLiteral("2475"))) &&
                                     (answer.contains(QStringLiteral("0,76")) || answer.contains(QStringLiteral("0.76"))) &&
                                     answer.contains(QStringLiteral("213")) &&
                                     (answer.contains(QStringLiteral("336")) || answer.contains(QStringLiteral("337")) ||
                                      answer.contains(QStringLiteral("338")));
        const bool turbine_ok = tools_used.contains(QStringLiteral("isentropic_px")) && turbine_numbers;
        const bool formula_called = tools_used.contains(QStringLiteral("formula:dittus_boelter")) ||
                                    tools_used.contains(QStringLiteral("formula:dittus"));
        bool alpha_near = false;
        QString token;
        const auto take = [&](QString piece) {
            piece.replace(QLatin1Char(','), QLatin1Char('.'));
            bool parsed = false;
            const double value = piece.toDouble(&parsed);
            if (parsed && std::abs(value - gold_alpha) <= 0.05 * gold_alpha) {
                alpha_near = true;
            }
        };
        for (const QChar ch : answer) {
            if (ch.isDigit() || ch == QLatin1Char('.') || ch == QLatin1Char(',') || ch == QLatin1Char('e') ||
                ch == QLatin1Char('E')) {
                token.append(ch);
            } else if (!token.isEmpty()) {
                take(token);
                token.clear();
            }
        }
        if (!token.isEmpty()) {
            take(token);
        }
        const bool heat_ok = formula_called && alpha_near;
        const bool cylinder_called = tools_used.contains(QStringLiteral("isobaric_heat"));
        const bool cylinder_v1 = answer.contains(QStringLiteral("0,262")) || answer.contains(QStringLiteral("0.262")) ||
                                 answer.contains(QStringLiteral("0,263")) || answer.contains(QStringLiteral("0.263"));
        const bool cylinder_h2 = answer.contains(QStringLiteral("3064")) || answer.contains(QStringLiteral("3065"));
        const bool cylinder_q  = answer.contains(QStringLiteral("759"));
        const bool cylinder_u  = answer.contains(QStringLiteral("655"));
        const bool cylinder_l  = answer.contains(QStringLiteral("103,9")) || answer.contains(QStringLiteral("103.9")) ||
                                 answer.contains(QStringLiteral("104"));
        const bool cylinder_ok = cylinder_called && cylinder_v1 && cylinder_h2 && cylinder_q && cylinder_u && cylinder_l;
        const bool no_handles = !answer.contains(QStringLiteral("ручк"));
        if (step == 1 && !turbine_ok && !nudged) {
            nudged = true;
            QJsonObject missed;
            missed.insert(QStringLiteral("role"), QStringLiteral("assistant"));
            missed.insert(QStringLiteral("content"), answer);
            messages.append(missed);
            QJsonObject nudge;
            nudge.insert(QStringLiteral("role"), QStringLiteral("user"));
            nudge.insert(QStringLiteral("content"),
                         QStringLiteral("Для изоэнтропного расширения вызови isentropic_px(p1_MPa, x, p2_MPa) и "
                                        "перепиши h1_kJ_kg, x2, h2_kJ_kg, l_kJ_kg. Сухость x в энтропию не подставляй."));
            messages.append(nudge);
            rounds = 0;
            session.complete(messages, explain::tool_schemas());
            return;
        }
        if (step == 2 && !heat_ok && !nudged) {
            nudged = true;
            QJsonObject missed;
            missed.insert(QStringLiteral("role"), QStringLiteral("assistant"));
            missed.insert(QStringLiteral("content"), answer);
            messages.append(missed);
            QJsonObject nudge;
            nudge.insert(QStringLiteral("role"), QStringLiteral("user"));
            nudge.insert(QStringLiteral("content"),
                         QStringLiteral("Вызови formula с id dittus_boelter, p_MPa=15, T_C=300, d_m=0.01, G=3000 "
                                        "и перепиши alpha_W_m2K."));
            messages.append(nudge);
            rounds = 0;
            session.complete(messages, explain::tool_schemas());
            return;
        }
        if (step == 3 && !cylinder_ok && !nudged) {
            nudged = true;
            QJsonObject missed;
            missed.insert(QStringLiteral("role"), QStringLiteral("assistant"));
            missed.insert(QStringLiteral("content"), answer);
            messages.append(missed);
            QJsonObject nudge;
            nudge.insert(QStringLiteral("role"), QStringLiteral("user"));
            nudge.insert(QStringLiteral("content"),
                         QStringLiteral("Вызови isobaric_heat с m_kg=0.8, p_MPa=0.5, x=0.7, T2_C=300 и перепиши "
                                        "v1_m3_kg, h2_kJ_kg, Q_kJ, dU_kJ, L_kJ. h2 — энтальпия, не u. "
                                        "v1 — начальный объём, не v2."));
            messages.append(nudge);
            rounds = 0;
            session.complete(messages, explain::tool_schemas());
            return;
        }
        const bool step_ok = step == 0 ? boiling_ok : step == 1 ? turbine_ok : step == 2 ? heat_ok : cylinder_ok;
        if (error.isEmpty() && no_handles && step_ok) {
            ++step;
            ask_next();
            return;
        }
        done = false;
        loop.quit();
    });
    QObject::connect(&session, &LlamaSession::readyChanged, &application, [&](bool ready) {
        if (!ready) {
            return;
        }
        ask_next();
    });
    session.setRuntime(runtime.server, runtime.model);
    session.ensureStarted();
    loop.exec();

    if (!error.isEmpty()) {
        std::cerr << error.toUtf8().toStdString() << "\n";
    }
    return done && error.isEmpty() ? 0 : 1;
}
