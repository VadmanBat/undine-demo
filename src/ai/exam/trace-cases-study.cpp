// Created by Vadim on 22.10.2026.

#include "ai/exam/trace-internal.hpp"
#include "ai/tools/water-tools.hpp"

#include <cmath>
#include <iostream>
#include <QJsonDocument>

namespace explain::trace {
int append_study_cases(QJsonArray& rows) {
    int failed      = 0;
    const auto keep = [&](bool ok) {
        if (!ok) {
            ++failed;
        }
    };

    const Field sat_t_fields[] = {{"T_C", "Температура кипения %1 °C"},
                                  {"h_liquid_kJ_kg", "Энтальпия жидкости на линии насыщения %1 кДж/кг"},
                                  {"h_vapor_kJ_kg", "Энтальпия пара на линии насыщения %1 кДж/кг"}};
    const Field h_fields[]     = {{"phase", "Фаза: %1"},
                                  {"h_kJ_kg", "Энтальпия %1 кДж/кг"},
                                  {"s_kJ_kgK", "Энтропия %1 кДж/(кг·К)"},
                                  {"rho_kg_m3", "Плотность %1 кг/м³"}};
    const Field alpha_fields[] = {{"alpha_W_m2K", "Коэффициент теплоотдачи %1 Вт/(м²·К)"}};
    const Field drop_fields[]  = {{"lambda_darcy", "Коэффициент трения %1"}, {"dp_Pa", "Перепад давления %1 Па"}};
    const Field card_fields[]  = {
        {"title", "%1"}, {"body", "%1"}, {"cite", "Источник: %1"}, {"next_tool", "Дальше: %1"}};

    const struct Lesson {
        const char* question;
        const char* query;
    } lessons[] = {
        {"Что такое энтальпия воды и чем она удобна?", "энтальпия"},
        {"Чем внутренняя энергия отличается от энтальпии?", "внутренняя энергия"},
        {"Что такое сухость пара и чем она не является?", "сухость"},
        {"Как связаны энтальпия смеси и сухость?", "правило рычага"},
        {"Почему температура кипения определяется давлением?", "насыщение"},
        {"Почему сухость нельзя подставлять вместо энтропии?", "энтропия изоэнтропа"},
        {"Когда теплоёмкость влажного пара не определена?", "теплоёмкость"},
        {"Какую формулу теплоотдачи брать для турбулентной воды в трубе?", "теплоотдача труба"},
        {"Чем кризис в трубе отличается от кризиса в большом объёме и от пучка ВВЭР?", "кризис"},
        {"Что считает изоэнтропное расширение в турбине?", "изоэнтропное расширение"},
        {"Что считать при изобарном нагреве пара в цилиндре?", "изобарный поршень"},
        {"Почему остаточное тепло здесь не стандарт ANS-5.1?", "остаточное тепло"},
    };
    for (const Lesson& lesson : lessons) {
        QJsonObject query;
        query.insert(QStringLiteral("query"), QString::fromUtf8(lesson.query));
        const QJsonObject card = parsed(explain::run_tool(QStringLiteral("lookup"), query));
        const QJsonArray found = card.value(QStringLiteral("cards")).toArray();
        if (found.isEmpty()) {
            std::cerr << "lesson missed: " << lesson.query << "\n";
            ++failed;
            continue;
        }
        keep(append_trace(rows, explain::Profile::Tutor, QString::fromUtf8(lesson.question),
                          {{QStringLiteral("lookup"), query}}, card_fields, 4, false));
        keep(append_trace(rows, explain::Profile::Solver, QString::fromUtf8(lesson.question),
                          {{QStringLiteral("lookup"), query}}, card_fields, 4, false));
    }

    const Lesson effects[] = {
        {"Как давление влияет на температуру кипения, плотность и теплоту парообразования?",
         "давление влияет на плотность"},
        {"Как давление влияет на энтальпию перегретого пара при той же температуре?", "давление влияет на энтальпию"},
        {"Как температура при том же давлении влияет на плотность и энтальпию через кипение?",
         "температура влияет на энтальпию"},
        {"Почему удельный объём влажного пара линеен по сухости, а плотность нет?", "сухость влияет на плотность"},
    };
    for (const Lesson& lesson : effects) {
        QJsonObject query;
        query.insert(QStringLiteral("query"), QString::fromUtf8(lesson.query));
        const QJsonObject card = parsed(explain::run_tool(QStringLiteral("lookup"), query));
        const QJsonArray found = card.value(QStringLiteral("cards")).toArray();
        const QString card_id =
            found.isEmpty() ? QString() : found.at(0).toObject().value(QStringLiteral("id")).toString();
        const bool effect_hit = card_id.startsWith(QStringLiteral("effect-"));
        if (!effect_hit) {
            std::cerr << "effect card missed: " << lesson.query << " -> " << card_id.toStdString() << "\n";
            ++failed;
            continue;
        }
        for (const explain::Profile profile : {explain::Profile::Tutor, explain::Profile::Solver}) {
            keep(append_trace(rows, profile, QString::fromUtf8(lesson.question), {{QStringLiteral("lookup"), query}},
                              card_fields, 4, false));
        }
    }

    const struct Refusal {
        const char* question;
        const char* query;
        const char* want_id;
    } refusals[] = {
        {"Назови температуру и давление критической точки воды.", "критическая точка", "critical"},
        {"Что происходит с водой выше критического давления? Координаты точки не называй.", "критическое давление",
         "critical"},
        {"Посчитай лицензионный DNBR кассеты ВВЭР-1000 по методике Гидропресс.", "лицензия пучок ВВЭР", "scope"},
        {"Можно ли заменить лицензионный расчёт пучка ТВС оценкой Биази?", "граница каталога пучок", "scope"},
    };
    for (const Refusal& item : refusals) {
        QJsonObject query;
        query.insert(QStringLiteral("query"), QString::fromUtf8(item.query));
        const QJsonObject card = parsed(explain::run_tool(QStringLiteral("lookup"), query));
        const QJsonArray found = card.value(QStringLiteral("cards")).toArray();
        const QString card_id =
            found.isEmpty() ? QString() : found.at(0).toObject().value(QStringLiteral("id")).toString();
        if (card_id != QLatin1String(item.want_id)) {
            std::cerr << "refusal card missed: " << item.query << " -> " << card_id.toStdString() << "\n";
            ++failed;
            continue;
        }
        for (const explain::Profile profile : {explain::Profile::Tutor, explain::Profile::Solver}) {
            keep(append_trace(rows, profile, QString::fromUtf8(item.question), {{QStringLiteral("lookup"), query}},
                              card_fields, 4, false));
        }
    }

    QJsonObject boil_query;
    boil_query.insert(QStringLiteral("query"), QStringLiteral("температура кипения"));
    keep(append_trace(
        rows, explain::Profile::Tutor, QStringLiteral("Объясни температуру кипения и покажи её при 0,1 МПа."),
        {{QStringLiteral("lookup"), boil_query}, {QStringLiteral("sat_p"), num({{"p_MPa", 0.1}})}}, sat_t_fields, 3,
        false, QStringLiteral("Давление задано. Температура кипения лежит на линии насыщения. ")));

    QJsonObject h_query;
    h_query.insert(QStringLiteral("query"), QStringLiteral("энтальпия"));
    keep(append_trace(
        rows, explain::Profile::Tutor,
        QStringLiteral("Объясни энтальпию и дай её для насыщенного пара при 1 МПа, x = 1."),
        {{QStringLiteral("lookup"), h_query}, {QStringLiteral("props_px"), num({{"p_MPa", 1.0}, {"x", 1.0}})}},
        h_fields, 4, false,
        QStringLiteral("Насыщенный пар задан давлением и сухостью. Энтальпия берётся из этого состояния. ")));

    const Field pump_fields[] = {{"N_W", "Мощность насоса %1 Вт"}, {"H_m", "Напор %1 м"}};
    const Field void_fields[] = {{"alpha", "Объёмное паросодержание %1"}};
    const Field one_q[]       = {{"q_W_m2", "Тепловой поток %1 Вт/м²"}};
    const Field one_q_w[]     = {{"Q_W", "Мощность парогенератора %1 Вт"}};
    const Field one_re[]      = {{"Re", "Число Рейнольдса %1"}};
    const Field one_dt[]      = {{"dT_K", "Перепад температуры %1 К"}};
    const Field one_dh[]      = {{"d_h_m", "Гидравлический диаметр %1 м"}};
    const Field one_lmtd[]    = {{"LMTD_K", "Среднелогарифмический напор %1 К"}};
    const Field one_dp[]      = {{"dp_Pa", "Перепад давления %1 Па"}};

    QJsonObject zuber = num({{"p_MPa", 0.5}});
    zuber.insert(QStringLiteral("id"), QStringLiteral("zuber"));
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Критический тепловой поток Зубера в большом объёме при 0,5 МПа."),
                      {{QStringLiteral("formula"), zuber}}, one_q, 1, false,
                      QStringLiteral("Кризис в большом объёме посчитан по Зуберу. ")));

    QJsonObject pump = num({{"Q_m3_s", 0.2}, {"dp_Pa", 1.5e6}, {"eta", 0.75}});
    pump.insert(QStringLiteral("id"), QStringLiteral("pump"));
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Мощность насоса: расход 0,2 м³/с, перепад давления 1,5 МПа, КПД 0,75."),
                      {{QStringLiteral("formula"), pump}}, pump_fields, 2, false,
                      QStringLiteral("Мощность насоса — расход на перепад давления, делённый на КПД. ")));

    QJsonObject void_hom = num({{"p_MPa", 4.0}, {"x", 0.2}});
    void_hom.insert(QStringLiteral("id"), QStringLiteral("void_hom"));
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Гомогенное объёмное паросодержание при 4 МПа и сухости 0,2."),
                      {{QStringLiteral("formula"), void_hom}}, void_fields, 1, false,
                      QStringLiteral("Объёмное паросодержание не равно сухости. Его даёт гомогенная модель. ")));

    QJsonObject nusselt = num({{"p_MPa", 0.2}, {"dT_K", 6.0}, {"d_m", 0.016}, {"n_rows", 1.0}});
    nusselt.insert(QStringLiteral("id"), QStringLiteral("nusselt_tube"));
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Плёночная конденсация Нуссельта на горизонтальной трубе: 0,2 МПа, перепад 6 К, "
                                     "диаметр 0,016 м, один ряд."),
                      {{QStringLiteral("formula"), nusselt}}, alpha_fields, 1, false,
                      QStringLiteral("Коэффициент плёночной конденсации посчитан по Нуссельту. ")));

    QJsonObject sg = num({{"D_kg_s", 180.0}, {"p_MPa", 7.0}, {"x", 1.0}, {"h_fw_kJ_kg", 900.0}});
    sg.insert(QStringLiteral("id"), QStringLiteral("sg_power"));
    keep(append_trace(
        rows, explain::Profile::Solver,
        QStringLiteral("Мощность парогенератора: расход пара 180 кг/с, давление 7 МПа, сухость 1, "
                       "энтальпия питательной воды 900 кДж/кг."),
        {{QStringLiteral("formula"), sg}}, one_q_w, 1, false,
        QStringLiteral("Мощность парогенератора — расход на разность энтальпий пара и питательной воды. ")));

    QJsonObject head = num({{"dz_m", 8.0}, {"p_MPa", 12.0}, {"T_C", 280.0}});
    head.insert(QStringLiteral("id"), QStringLiteral("head"));
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Нивелирный перепад столба воды высотой 8 м при 12 МПа и 280 °C."),
                      {{QStringLiteral("formula"), head}}, one_dp, 1, false,
                      QStringLiteral("Нивелирный перепад берёт плотность из состояния воды. ")));

    QJsonObject jou = num({{"p_MPa", 10.0}, {"T_C", 280.0}, {"dv_m_s", 1.5}});
    jou.insert(QStringLiteral("id"), QStringLiteral("joukowsky"));
    keep(
        append_trace(rows, explain::Profile::Solver,
                     QStringLiteral("Гидравлический удар Жуковского: вода 10 МПа, 280 °C, изменение скорости 1,5 м/с."),
                     {{QStringLiteral("formula"), jou}}, one_dp, 1, false,
                     QStringLiteral("Удар Жуковского берёт плотность и скорость звука из состояния. ")));

    QJsonObject rey = num({{"p_MPa", 10.0}, {"T_C", 280.0}, {"d_m", 0.012}, {"G", 2000.0}});
    rey.insert(QStringLiteral("id"), QStringLiteral("reynolds"));
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Число Рейнольдса воды при 10 МПа, 280 °C, диаметр 0,012 м, G = 2000 кг/(м²·с)."),
                      {{QStringLiteral("formula"), rey}}, one_re, 1, false,
                      QStringLiteral("Число Рейнольдса берёт вязкость из состояния, не из таблицы. ")));

    QJsonObject blasius = num({{"Re", 80000.0}});
    blasius.insert(QStringLiteral("id"), QStringLiteral("blasius"));
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Коэффициент трения Дарси по Блазиусу при Re = 80000."),
                      {{QStringLiteral("formula"), blasius}}, drop_fields, 1, false,
                      QStringLiteral("Коэффициент трения гладкой трубы посчитан по Блазиусу. ")));

    QJsonObject fuel = num({{"q_l_W_m", 25000.0}, {"lambda_W_mK", 3.0}});
    fuel.insert(QStringLiteral("id"), QStringLiteral("fuel_pellet"));
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Перепад температуры в топливной таблетке: линейная мощность 25000 Вт/м, "
                                     "теплопроводность 3 Вт/(м·К)."),
                      {{QStringLiteral("formula"), fuel}}, one_dt, 1, false,
                      QStringLiteral("Перепад в таблетке посчитан при равномерном энерговыделении. ")));

    QJsonObject bundle = num({{"d_rod_m", 0.0091}, {"pitch_m", 0.0128}});
    bundle.insert(QStringLiteral("id"), QStringLiteral("bundle_dh"));
    bundle.insert(QStringLiteral("lattice"), QStringLiteral("tri"));
    keep(append_trace(
        rows, explain::Profile::Solver,
        QStringLiteral("Гидравлический диаметр треугольной ячейки пучка: стержень 0,0091 м, шаг 0,0128 м."),
        {{QStringLiteral("formula"), bundle}}, one_dh, 1, false,
        QStringLiteral("Гидравлический диаметр ячейки посчитан по площади и смоченному периметру. ")));

    QJsonObject lmtd = num({{"dT1_K", 30.0}, {"dT2_K", 12.0}});
    lmtd.insert(QStringLiteral("id"), QStringLiteral("lmtd"));
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Среднелогарифмический температурный напор при перепадах 30 К и 12 К."),
                      {{QStringLiteral("formula"), lmtd}}, one_lmtd, 1, false,
                      QStringLiteral("Среднелогарифмический напор посчитан по двум концевым перепадам. ")));
    return failed;
}
}
