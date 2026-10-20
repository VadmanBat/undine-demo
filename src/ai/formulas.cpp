// Created by Vadim on 19.10.2026.

#include "ai/formulas.hpp"

#include "ai/formulas-internal.hpp"

#include <QJsonArray>

namespace explain::formula {
namespace {
const Spec TABLE[] = {
    {"reynolds", "flow", "Число Рейнольдса и Прандтля", "p_MPa T_C d_m G",
     "Re=Gd/μ, свойства IF97", calc_reynolds},
    {"mass_flux", "flow", "Массовая скорость", "m_kg_s A_m2", "G=m/A", calc_mass_flux},
    {"bundle_dh", "flow", "Гидравлический диаметр пучка стержней", "d_rod_m pitch_m lattice",
     "Треугольная ячейка ВВЭР или квадратная PWR. d_h=4A/P", calc_bundle},
    {"darcy", "flow", "Потеря давления по Дарси", "p_MPa T_C d_m G L_m lambda eps_m",
     "Δp=λ(L/d)ρv²/2. λ: 64/Re, Филоненко или Haaland", calc_darcy},
    {"blasius", "flow", "Коэффициент трения Блазиуса", "Re", "λ=0.3164/Re^0.25, гладкая труба, λ Дарси", calc_blasius},
    {"filonenko", "flow", "Коэффициент трения Филоненко", "Re", "λ=(1.82 lg Re-1.64)^-2", calc_filonenko},
    {"haaland", "flow", "Коэффициент трения Хааланда", "Re d_m eps_m",
     "Явная запись Коулбрука, λ Дарси", calc_haaland},
    {"loss", "flow", "Местное сопротивление", "xi rho v_m_s", "Δp=ξρv²/2. ξ берёт пользователь, не таблица Идельчика", calc_loss},
    {"expansion", "flow", "Внезапное расширение, Борда–Карно", "A1_m2 A2_m2 rho v1_m_s",
     "ξ=(1-A1/A2)² по скорости в узком сечении", calc_expansion},
    {"head", "flow", "Нивелирный перепад", "dz_m p_MPa T_C", "Δp=ρgΔz", calc_head},
    {"accel", "flow", "Ускорение потока", "G rho1 rho2", "Δp=G²(1/ρ2-1/ρ1)", calc_accel},
    {"joukowsky", "flow", "Гидравлический удар Жуковского", "p_MPa T_C dv_m_s", "Δp=ρaΔv, a из IF97", calc_joukowsky},
    {"dittus_boelter", "conv", "Диттус–Боелтер", "p_MPa T_C d_m G heat",
     "Nu=0.023 Re^0.8 Pr^n, n=0.4 нагрев (heat=1), 0.3 охлаждение. Dittus, Boelter, 1930", calc_dittus},
    {"mikheev", "conv", "Михеев, турбулентная труба", "p_MPa T_C d_m G Tw_C",
     "Nu=0.021 Re^0.8 Pr^0.43 (Pr/Pr_w)^0.25. Михеев М.А.", calc_mikheev},
    {"gnielinski", "conv", "Гниелински", "p_MPa T_C d_m G",
     "Nu=(f/8)(Re-1000)Pr/(1+12.7(f/8)^0.5(Pr^2/3-1)), f Филоненко. Gnielinski, 1976", calc_gnielinski},
    {"petukhov", "conv", "Петухов", "p_MPa T_C d_m G",
     "Nu=(f/8)Re Pr/(1.07+12.7(f/8)^0.5(Pr^2/3-1)). Петухов, Кириллов", calc_petukhov},
    {"laminar_nu", "conv", "Ламинарный Nu стабилизированный", "p_MPa T_C d_m G heat_flux_bc",
     "Nu=4.364 при q=const, 3.66 при T=const (heat_flux_bc=0)", calc_laminar},
    {"churchill_plate", "conv", "Черчилль–Чу, вертикальная пластина", "p_MPa T_C Tw_C L_m",
     "Свободная конвекция, свойства плёнки, β из IF97", calc_churchill_plate},
    {"churchill_cyl", "conv", "Черчилль–Чу, горизонтальный цилиндр", "p_MPa T_C Tw_C d_m",
     "Свободная конвекция", calc_churchill_cyl},
    {"newton", "conv", "Закон Ньютона–Рихмана", "q_W_m2 alpha_W_m2K dT_K", "q=αΔT, любые два аргумента", calc_newton},
    {"rohsenow", "boil", "Пузырьковое кипение Розенау", "p_MPa dT_K C_sf n",
     "Rohsenow. C_sf по умолчанию 0.013, для воды n=1. Зависит от поверхности", calc_rohsenow},
    {"jens_lottes", "boil", "Перегрев стенки Jens–Lottes", "p_MPa q_W_m2",
     "ΔT=25 q^0.25 exp(-p/6.2), q в МВт/м², p в МПа. ANL-4627", calc_jens},
    {"kutateladze", "boil", "Кризис в большом объёме, Кутателадзе", "p_MPa k",
     "q=k r ρv^0.5 [σg(ρl-ρv)]^0.25, k=0.14", calc_kutateladze},
    {"zuber", "boil", "Кризис в большом объёме, Зубер", "p_MPa", "То же с k=π/24", calc_zuber},
    {"biasi", "boil", "Кризис в круглой трубе, Biasi", "p_MPa d_m G x q_local_W_m2",
     "Biasi et al., Energia Nucleare, 1967. Не пучок ВВЭР", calc_biasi},
    {"saha_zuber", "boil", "Начало значительного паросодержания", "p_MPa T_C q_W_m2 d_m G",
     "Saha, Zuber, 1974. Pe<70000: Nu=455, иначе St=0.0065", calc_saha},
    {"dnbr", "boil", "Запас до кризиса", "q_chf_W_m2 q_W_m2", "DNBR=q_chf/q", calc_dnbr},
    {"hom_drop", "drop", "Гомогенные потери трения", "p_MPa x d_m G L_m",
     "Вязкость МакАдамса, λ Дарси", calc_hom_drop},
    {"lockhart", "drop", "Локхарт–Мартинелли", "p_MPa x d_m G L_m", "Chisholm C=20, турбулент–турбулент", calc_lockhart},
    {"friedel", "drop", "Множитель Фриделя", "p_MPa x d_m G L_m", "Friedel, European Two-Phase Flow Group Meeting, 1979", calc_friedel},
    {"void_hom", "drop", "Объёмное паросодержание, гомогенное", "p_MPa x", "α=1/(1+((1-x)/x)ρv/ρl)", calc_void_hom},
    {"void_armand", "drop", "Арманд", "p_MPa x", "α=0.833 β, β — гомогенное", calc_void_armand},
    {"void_drift", "drop", "Дрейф, Зубер–Финдли", "p_MPa x G C0", "Пузырьковый вертикальный поток, C0=1.2", calc_void_drift},
    {"lmtd", "hx", "Среднелогарифмический напор", "dT1_K dT2_K", "ΔTл=(ΔT1-ΔT2)/ln(ΔT1/ΔT2)", calc_lmtd},
    {"ntu", "hx", "Эффективность NTU", "NTU Cr kind", "kind: counter, parallel, evap", calc_ntu},
    {"tube_u", "hx", "Коэффициент теплопередачи трубы", "d_i_m d_o_m alpha_i alpha_o lambda_W_mK R_foul_m2K_W",
     "U к наружному диаметру", calc_tube_u},
    {"nusselt_plate", "hx", "Плёночная конденсация на вертикальной стенке", "p_MPa dT_K L_m",
     "Нуссельт, средний α=0.943[...]^0.25", calc_nusselt_vert},
    {"nusselt_tube", "hx", "Плёночная конденсация на горизонтальной трубе", "p_MPa dT_K d_m n_rows",
     "α=0.729[...]^0.25, ряд труб ~N^-0.25", calc_nusselt_horiz},
    {"shah_cond", "hx", "Конденсация в трубе, Шах", "p_MPa x d_m G", "Shah, Int. J. Heat Mass Transfer, 1979", calc_shah},
    {"rankine", "plant", "Турбина и цикл Ренкина", "p1_MPa p2_MPa x T1_C eta_oi h_fw_kJ_kg",
     "Изоэнтропа IF97, l=η_oi(h1-h2s). Влажный пар — через x, перегрев — через T1_C", calc_rankine},
    {"pump", "plant", "Мощность насоса", "Q_m3_s dp_Pa eta", "N=QΔp/η", calc_pump},
    {"npsh", "plant", "Кавитационный запас", "p_in_MPa v_m_s p_MPa T_C", "NPSH=(p_in-p_sat)/(ρg)+v²/(2g)", calc_npsh},
    {"sg_power", "plant", "Мощность парогенератора по пару", "D_kg_s p_MPa x h_fw_kJ_kg",
     "Q=D(h_пара-h_пв), h_пара из IF97", calc_sg},
    {"primary_q", "plant", "Теплосъём однофазного контура", "m_kg_s p_MPa T_hot_C T_cold_C",
     "Q=m(h_hot-h_cold) по IF97, не cpΔT", calc_primary},
    {"heat_rate", "plant", "Удельный расход тепла", "eta", "q=3600/η, кДж/кВт·ч", calc_heat_rate},
    {"linear_flux", "fuel", "Линейная мощность и тепловой поток", "q_l_W_m d_m q_W_m2", "q_l=π d q", calc_linear},
    {"fuel_pellet", "fuel", "Перепад в таблетке", "q_l_W_m lambda_W_mK", "ΔT=q_l/(4πλ), равномерное энерговыделение", calc_fuel_pellet},
    {"fuel_gap", "fuel", "Перепад в зазоре", "q_l_W_m d_m h_gap_W_m2K", "ΔT=q_l/(π d h)", calc_fuel_gap},
    {"fuel_clad", "fuel", "Перепад в оболочке", "q_l_W_m d_i_m d_o_m lambda_W_mK",
     "ΔT=q_l ln(d_o/d_i)/(2πλ)", calc_fuel_clad},
    {"decay_heat", "safety", "Остаточное тепловыделение", "t_s T_op_s",
     "P/P0=0.066[t^-0.2-(t+T)^-0.2]. Glasstone, Sesonske. Не ANS-5.1", calc_decay},
    {"critical_hem", "safety", "Критическое истечение HEM", "p0_MPa h0_kJ_kg T0_C x0",
     "Гомогенное равновесие, G=ρ√(2Δh) вдоль изоэнтропы IF97", calc_hem},
    {"natural_loop", "safety", "Естественная циркуляция контура", "p_MPa T_in_C Q_W A_m2 H_m K",
     "Нивелирный напор против жидкостного K. Без двухфазного множителя трения", calc_natural},
};

struct Alias {
    const char* from;
    const char* to;
};

const Alias ALIASES[] = {
    {"dittus", "dittus_boelter"}, {"dittus-boelter", "dittus_boelter"}, {"mikheev", "mikheev"},
    {"gnilinski", "gnielinski"},  {"petuhov", "petukhov"},              {"petukhov", "petukhov"},
    {"biazi", "biasi"},           {"qcr", "kutateladze"},               {"kutateladze", "kutateladze"},
    {"saha", "saha_zuber"},       {"darcy_weisbach", "darcy"},          {"lmtd", "lmtd"},
    {"rankine", "rankine"},       {"decay", "decay_heat"},              {"hem", "critical_hem"},
    {"martinelli", "lockhart"},   {"nusselt", "nusselt_plate"},         {"shah", "shah_cond"},
    {"pump", "pump"},             {"churchill", "churchill_plate"},     {"armand", "void_armand"},
    {"zuber", "zuber"},           {"jens", "jens_lottes"},              {"rohsenow", "rohsenow"},
};

const Spec* find_spec(QString id) {
    id = id.trimmed().toLower();
    for (const Alias& alias : ALIASES) {
        if (id == QLatin1String(alias.from)) {
            id = QLatin1String(alias.to);
            break;
        }
    }
    for (const Spec& spec : TABLE) {
        if (id == QLatin1String(spec.id)) {
            return &spec;
        }
    }
    const auto has = [&](const char* stem) { return id.contains(QLatin1String(stem)); };
    const char* fuzzy = nullptr;
    if (has("dittus")) {
        fuzzy = "dittus_boelter";
    } else if (has("mikh")) {
        fuzzy = "mikheev";
    } else if (has("gniel") || has("gnilin")) {
        fuzzy = "gnielinski";
    } else if (has("petuh") || has("petukh")) {
        fuzzy = "petukhov";
    } else if (has("bias")) {
        fuzzy = "biasi";
    } else if (has("kutat") || has("kuta")) {
        fuzzy = "kutateladze";
    } else if (has("saha")) {
        fuzzy = "saha_zuber";
    } else if (has("zuber")) {
        fuzzy = "zuber";
    } else if (has("darci") || has("darsi") || has("darcy")) {
        fuzzy = "darcy";
    } else if (has("blaz") || has("blasius")) {
        fuzzy = "blasius";
    } else if (has("reynol")) {
        fuzzy = "reynolds";
    } else if (has("rankin") || has("renkin")) {
        fuzzy = "rankine";
    } else if (has("decay") || has("ostatoch")) {
        fuzzy = "decay_heat";
    } else if (has("lmttd") || has("lmtd") || has("logmean")) {
        fuzzy = "lmtd";
    } else if (has("nusselt") && (has("tube") || has("horiz") || has("trub"))) {
        fuzzy = "nusselt_tube";
    } else if (has("nusselt")) {
        fuzzy = "nusselt_plate";
    } else if (has("pump") || has("nasos")) {
        fuzzy = "pump";
    } else if (has("void")) {
        fuzzy = "void_hom";
    } else if (has("pellet") || has("tablet") || has("fuel")) {
        fuzzy = "fuel_pellet";
    } else if (has("sg_power") || has("steam_gen") || has("parogen")) {
        fuzzy = "sg_power";
    } else if (has("bundle") || has("yache")) {
        fuzzy = "bundle_dh";
    } else if (has("nivel") || has("nive") || id == QLatin1String("head")) {
        fuzzy = "head";
    } else if (has("jouk") || has("zhuk") || has("jukow") || has("hammer")) {
        fuzzy = "joukowsky";
    }
    if (fuzzy == nullptr || id.size() < 4) {
        return nullptr;
    }
    for (const Spec& spec : TABLE) {
        if (QLatin1String(fuzzy) == QLatin1String(spec.id)) {
            return &spec;
        }
    }
    return nullptr;
}

QJsonObject spec_json(const Spec& spec) {
    QJsonObject item;
    item.insert(QStringLiteral("id"), QLatin1String(spec.id));
    item.insert(QStringLiteral("topic"), QLatin1String(spec.topic));
    item.insert(QStringLiteral("title"), QString::fromUtf8(spec.title));
    item.insert(QStringLiteral("args"), QLatin1String(spec.args));
    item.insert(QStringLiteral("source"), QString::fromUtf8(spec.source));
    return item;
}

QString list_formulas(const QJsonObject& args) {
    const QString topic = args.value(QStringLiteral("topic")).toString().trimmed().toLower();
    const QString query = args.value(QStringLiteral("query")).toString().trimmed().toLower();
    if (topic.isEmpty() && query.isEmpty()) {
        QJsonObject object;
        object.insert(QStringLiteral("topics"),
                      QStringLiteral("flow conv boil drop hx plant fuel safety"));
        object.insert(QStringLiteral("hint"),
                      QString::fromUtf8("Вызови formula ещё раз с topic или query, затем с id и числами"));
        return pack(object);
    }
    QJsonArray items;
    for (const Spec& spec : TABLE) {
        const QString title  = QString::fromUtf8(spec.title).toLower();
        const QString source = QString::fromUtf8(spec.source).toLower();
        const bool topic_ok  = topic.isEmpty() || topic == QLatin1String(spec.topic);
        const bool query_ok = query.isEmpty() || title.contains(query) || source.contains(query) ||
                              QString::fromLatin1(spec.id).contains(query);
        if (topic_ok && query_ok) {
            items.append(spec_json(spec));
        }
    }
    if (items.isEmpty()) {
        return fail("нет формул по этому topic или query");
    }
    QJsonObject object;
    object.insert(QStringLiteral("items"), items);
    return pack(object);
}
}

QString run(const QJsonObject& args) {
    const QString id = args.value(QStringLiteral("id")).toString();
    if (id.trimmed().isEmpty()) {
        return list_formulas(args);
    }
    const Spec* spec = find_spec(id);
    if (spec == nullptr) {
        return fail("нет такой формулы: вызови formula с topic или query");
    }
    const QString body = spec->run(args);
    QJsonObject object = QJsonDocument::fromJson(body.toUtf8()).object();
    if (object.contains(QStringLiteral("error"))) {
        return body;
    }
    object.insert(QStringLiteral("id"), QLatin1String(spec->id));
    object.insert(QStringLiteral("source"), QString::fromUtf8(spec->source));
    return pack(object);
}
}

namespace explain {
QJsonObject formula_tool_schema() {
    struct Field {
        const char* name;
        const char* text;
        bool as_text;
    };
    const Field fields[] = {
        {"id", "formula id, empty lists the catalog", true},
        {"topic", "flow conv boil drop hx plant fuel safety", true},
        {"query", "search word", true},
        {"lattice", "tri or square", true},
        {"p_MPa", "MPa", false},
        {"T_C", "C", false},
        {"d_m", "m", false},
        {"G", "kg/m2s", false},
        {"x", "0..1", false},
        {"Re", "1", false},
        {"L_m", "m", false},
        {"heat", "1 heat 0 cool", false},
        {"dp_Pa", "Pa", false},
        {"Q_m3_s", "m3/s", false},
        {"eta", "0..1", false},
        {"t_s", "s", false},
        {"T_op_s", "s", false},
        {"dT1_K", "K", false},
        {"dT2_K", "K", false},
        {"dT_K", "K", false},
        {"p1_MPa", "MPa", false},
        {"p2_MPa", "MPa", false},
        {"T1_C", "C", false},
        {"eta_oi", "0..1", false},
        {"q_l_W_m", "W/m", false},
        {"lambda_W_mK", "W/mK", false},
        {"D_kg_s", "kg/s", false},
        {"h_fw_kJ_kg", "kJ/kg", false},
        {"d_rod_m", "m", false},
        {"pitch_m", "m", false},
        {"dz_m", "m", false},
        {"dv_m_s", "m/s", false},
        {"n_rows", "1", false},
    };
    QJsonObject properties;
    for (const Field& field : fields) {
        QJsonObject item;
        item.insert(QStringLiteral("type"), field.as_text ? QStringLiteral("string") : QStringLiteral("number"));
        item.insert(QStringLiteral("description"), QString::fromLatin1(field.text));
        properties.insert(QLatin1String(field.name), item);
    }
    QJsonObject parameters;
    parameters.insert(QStringLiteral("type"), QStringLiteral("object"));
    parameters.insert(QStringLiteral("properties"), properties);
    parameters.insert(QStringLiteral("additionalProperties"), QJsonValue(true));
    QJsonObject function;
    function.insert(QStringLiteral("name"), QStringLiteral("formula"));
    function.insert(QStringLiteral("description"),
                    QString::fromUtf8(
                        "База формул промышленной теплогидравлики АЭС. Свойства воды берёт из IAPWS-IF97 сама. "
                        "Без id верни список: передай topic или query. С id передай каждое число вопроса одноимённым "
                        "полем этой схемы и перепиши поля ответа. Другую формулу не подставляй. "
                        "Перепад насоса dp_Pa — в паскалях. Это инженерная оценка, не лицензионный расчёт пучка ВВЭР."));
    function.insert(QStringLiteral("parameters"), parameters);
    QJsonObject tool;
    tool.insert(QStringLiteral("type"), QStringLiteral("function"));
    tool.insert(QStringLiteral("function"), function);
    return tool;
}

QString run_formula(const QJsonObject& arguments) {
    return formula::run(arguments);
}
}
