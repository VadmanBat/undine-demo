// Created by Vadim on 19.10.2026.

#include "ai/water-tools.hpp"

#include "ai/formulas.hpp"
#include "ai/reference.hpp"
#include "undine/if97.hpp"
#include "undine/phase.hpp"

#include <cmath>
#include <initializer_list>
#include <QJsonDocument>

namespace {
QString error_text(const char* text) {
    QJsonObject object;
    object.insert(QStringLiteral("error"), QString::fromUtf8(text));
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

void put_num(QJsonObject& object, const char* key, double value) {
    if (!std::isfinite(value)) {
        return;
    }
    QString text = QString::number(value, 'g', 8);
    if (text.contains(QLatin1Char('e')) || text.contains(QLatin1Char('E'))) {
        text = QString::number(value, 'f', 5);
        while (text.endsWith(QLatin1Char('0'))) {
            text.chop(1);
        }
        if (text.endsWith(QLatin1Char('.'))) {
            text.chop(1);
        }
    }
    object.insert(QLatin1String(key), text);
}

QString phase_key(undine::Phase phase) {
    switch (phase) {
        case undine::Phase::Liquid:
            return QStringLiteral("жидкость");
        case undine::Phase::Vapor:
            return QStringLiteral("пар");
        case undine::Phase::Supercritical:
            return QStringLiteral("сверхкритическое");
        case undine::Phase::TwoPhase:
            return QStringLiteral("двухфазное");
        case undine::Phase::OutOfRange:
            return QStringLiteral("вне диапазона");
    }
    return QStringLiteral("вне диапазона");
}

QString state_text(const undine::State& state) {
    if (state.phase == undine::Phase::OutOfRange) {
        return error_text("вне области IAPWS-IF97");
    }
    QJsonObject object;
    object.insert(QStringLiteral("phase"), phase_key(state.phase));
    if (state.region > 0) {
        object.insert(QStringLiteral("region"), state.region);
    }
    put_num(object, "p_MPa", state.pressure / 1e6);
    put_num(object, "T_C", state.temperature - 273.15);
    put_num(object, "x", state.quality);
    put_num(object, "h_kJ_kg", state.enthalpy / 1000.0);
    put_num(object, "s_kJ_kgK", state.entropy / 1000.0);
    put_num(object, "u_kJ_kg", state.internal_energy / 1000.0);
    put_num(object, "rho_kg_m3", state.density);
    put_num(object, "v_m3_kg", state.specificVolume());
    put_num(object, "cp_kJ_kgK", state.cp / 1000.0);
    put_num(object, "w_m_s", state.speed_of_sound);
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

QString saturation_text(const undine::Saturation& saturation) {
    if (saturation.liquid.phase == undine::Phase::OutOfRange || saturation.vapor.phase == undine::Phase::OutOfRange) {
        return error_text("вне области IAPWS-IF97");
    }
    QJsonObject object;
    object.insert(QStringLiteral("note"), QStringLiteral("T_C — температура кипения, p_MPa — давление кипения"));
    put_num(object, "p_MPa", saturation.pressure / 1e6);
    put_num(object, "T_C", saturation.temperature - 273.15);
    put_num(object, "h_liquid_kJ_kg", saturation.liquid.enthalpy / 1000.0);
    put_num(object, "h_vapor_kJ_kg", saturation.vapor.enthalpy / 1000.0);
    put_num(object, "s_liquid_kJ_kgK", saturation.liquid.entropy / 1000.0);
    put_num(object, "s_vapor_kJ_kgK", saturation.vapor.entropy / 1000.0);
    put_num(object, "rho_liquid_kg_m3", saturation.liquid.density);
    put_num(object, "rho_vapor_kg_m3", saturation.vapor.density);
    put_num(object, "u_liquid_kJ_kg", saturation.liquid.internal_energy / 1000.0);
    put_num(object, "u_vapor_kJ_kg", saturation.vapor.internal_energy / 1000.0);
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

bool read_number(const QJsonValue& value, double& number) {
    if (value.isDouble()) {
        number = value.toDouble();
        return std::isfinite(number);
    }
    if (!value.isString()) {
        return false;
    }
    QString text = value.toString().trimmed();
    text.replace(QLatin1Char(','), QLatin1Char('.'));
    bool ok = false;
    number  = text.toDouble(&ok);
    return ok && std::isfinite(number);
}

bool pick(const QJsonObject& args, std::initializer_list<const char*> keys, double& number) {
    for (const char* key : keys) {
        const QLatin1String name(key);
        if (!args.contains(name)) {
            continue;
        }
        return read_number(args.value(name), number);
    }
    return false;
}

QJsonObject num_field(const char* text) {
    QJsonObject field;
    field.insert(QStringLiteral("type"), QStringLiteral("number"));
    field.insert(QStringLiteral("description"), QString::fromUtf8(text));
    return field;
}

QJsonObject text_field(const char* text) {
    QJsonObject field;
    field.insert(QStringLiteral("type"), QStringLiteral("string"));
    field.insert(QStringLiteral("description"), QString::fromUtf8(text));
    return field;
}

QJsonObject make_tool(const char* name, const char* description, const QJsonObject& properties,
                      const QJsonArray& required) {
    QJsonObject parameters;
    parameters.insert(QStringLiteral("type"), QStringLiteral("object"));
    parameters.insert(QStringLiteral("properties"), properties);
    parameters.insert(QStringLiteral("required"), required);
    QJsonObject function;
    function.insert(QStringLiteral("name"), QLatin1String(name));
    function.insert(QStringLiteral("description"), QString::fromUtf8(description));
    function.insert(QStringLiteral("parameters"), parameters);
    QJsonObject tool;
    tool.insert(QStringLiteral("type"), QStringLiteral("function"));
    tool.insert(QStringLiteral("function"), function);
    return tool;
}

QString tool_name(const QJsonObject& call) {
    const QJsonObject function = call.value(QStringLiteral("function")).toObject();
    const QString named        = function.value(QStringLiteral("name")).toString();
    if (!named.isEmpty()) {
        return named;
    }
    return call.value(QStringLiteral("name")).toString();
}

QJsonArray calls_in_text(const QString& content) {
    QJsonArray calls;
    int from = 0;
    const QString open_tag(QStringLiteral("<tool_call>"));
    const QString close_tag(QStringLiteral("</tool_call>"));
    while (from < content.size()) {
        const int start = content.indexOf(open_tag, from);
        if (start < 0) {
            break;
        }
        const int body_at = start + open_tag.size();
        const int end     = content.indexOf(close_tag, body_at);
        if (end < 0) {
            break;
        }
        const QJsonObject body =
            QJsonDocument::fromJson(content.mid(body_at, end - body_at).trimmed().toUtf8()).object();
        if (!body.value(QStringLiteral("name")).toString().isEmpty()) {
            calls.append(body);
        }
        from = end + close_tag.size();
    }
    return calls;
}

QString pressure_guard(double p_mpa) {
    if (p_mpa >= 1.0e4 && p_mpa < 1.0e9) {
        return error_text("давление нужно в МПа: 0.1 МПа это 1 бар, не передавай паскали");
    }
    return {};
}

QString enthalpy_guard(double h_kj) {
    if (h_kj > 8000.0 && h_kj < 1.0e8) {
        return error_text("энтальпия нужна в кДж/кг, не в Дж/кг");
    }
    return {};
}

QString entropy_guard(double s_kj) {
    if (s_kj > 30.0 && s_kj < 1.0e5) {
        return error_text("энтропия нужна в кДж/(кг·К), не в Дж/(кг·К)");
    }
    return {};
}

QString isentropic_text(double p1_mpa, double quality, double p2_mpa) {
    const QString inlet_guard = pressure_guard(p1_mpa);
    if (!inlet_guard.isEmpty()) {
        return inlet_guard;
    }
    const QString outlet_guard = pressure_guard(p2_mpa);
    if (!outlet_guard.isEmpty()) {
        return outlet_guard;
    }
    const undine::State inlet = undine::if97::twoPhase(p1_mpa * 1e6, quality);
    if (inlet.phase == undine::Phase::OutOfRange) {
        return error_text("вход вне области IAPWS-IF97");
    }
    const undine::State outlet = undine::if97::atPressureEntropy(p2_mpa * 1e6, inlet.entropy);
    if (outlet.phase == undine::Phase::OutOfRange) {
        return error_text("выход вне области IAPWS-IF97");
    }
    QJsonObject object;
    put_num(object, "h1_kJ_kg", inlet.enthalpy / 1000.0);
    put_num(object, "s_kJ_kgK", inlet.entropy / 1000.0);
    put_num(object, "x2", outlet.quality);
    put_num(object, "h2_kJ_kg", outlet.enthalpy / 1000.0);
    put_num(object, "l_kJ_kg", (inlet.enthalpy - outlet.enthalpy) / 1000.0);
    put_num(object, "p2_MPa", outlet.pressure / 1e6);
    object.insert(QStringLiteral("phase2"), phase_key(outlet.phase));
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

QString isobaric_heat_text(double mass_kg, double p_mpa, double quality, double t2_c) {
    if (!(mass_kg > 0.0) || mass_kg > 1.0e6) {
        return error_text("масса m_kg в килограммах");
    }
    const QString guard = pressure_guard(p_mpa);
    if (!guard.isEmpty()) {
        return guard;
    }
    if (quality < 0.0 || quality > 1.0) {
        return error_text("x — доля от 0 до 1");
    }
    if (t2_c > 2000.0 && t2_c < 5000.0) {
        return error_text("температура нужна в °C, не в кельвинах");
    }
    const double pressure     = p_mpa * 1.0e6;
    const undine::State inlet = undine::if97::twoPhase(pressure, quality);
    if (inlet.phase == undine::Phase::OutOfRange) {
        return error_text("вход вне области IAPWS-IF97");
    }
    const undine::State outlet = undine::if97::at(pressure, t2_c + 273.15);
    if (outlet.phase == undine::Phase::OutOfRange) {
        return error_text("выход вне области IAPWS-IF97");
    }
    const undine::Saturation curve = undine::if97::saturationAtPressure(pressure);
    const double v1                = inlet.specificVolume();
    const double v2                = outlet.specificVolume();
    const double heat              = mass_kg * (outlet.enthalpy - inlet.enthalpy);
    const double energy            = mass_kg * (outlet.internal_energy - inlet.internal_energy);
    const double work              = mass_kg * pressure * (v2 - v1);
    QJsonObject object;
    object.insert(QStringLiteral("note"),
                  QString::fromUtf8("v1_m3_kg — начальный удельный объём, не v2_m3_kg. h2_kJ_kg — конечная "
                                    "энтальпия, не u2_kJ_kg. Q_kJ, dU_kJ и L_kJ уже умножены на m_kg. "
                                    "L_kJ = Q_kJ − dU_kJ."));
    put_num(object, "m_kg", mass_kg);
    put_num(object, "p_MPa", p_mpa);
    put_num(object, "T1_C", inlet.temperature - 273.15);
    put_num(object, "x1", inlet.quality);
    put_num(object, "vf_m3_kg", curve.liquid.specificVolume());
    put_num(object, "vg_m3_kg", curve.vapor.specificVolume());
    put_num(object, "hf_kJ_kg", curve.liquid.enthalpy / 1000.0);
    put_num(object, "hg_kJ_kg", curve.vapor.enthalpy / 1000.0);
    put_num(object, "v1_m3_kg", v1);
    put_num(object, "h1_kJ_kg", inlet.enthalpy / 1000.0);
    put_num(object, "u1_kJ_kg", inlet.internal_energy / 1000.0);
    put_num(object, "T2_C", outlet.temperature - 273.15);
    put_num(object, "v2_m3_kg", v2);
    put_num(object, "h2_kJ_kg", outlet.enthalpy / 1000.0);
    put_num(object, "u2_kJ_kg", outlet.internal_energy / 1000.0);
    put_num(object, "Q_kJ", heat / 1000.0);
    put_num(object, "dU_kJ", energy / 1000.0);
    put_num(object, "L_kJ", work / 1000.0);
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}
}

namespace explain {
QJsonArray tool_schemas() {
    QJsonArray tools;
    QJsonObject pressure;
    pressure.insert(QStringLiteral("p_MPa"), num_field("Абсолютное давление, МПа"));
    QJsonObject temperature;
    temperature.insert(QStringLiteral("T_C"), num_field("Температура, °C"));
    QJsonObject enthalpy;
    enthalpy.insert(QStringLiteral("h_kJ_kg"), num_field("Удельная энтальпия, кДж/кг"));
    QJsonObject entropy;
    entropy.insert(QStringLiteral("s_kJ_kgK"), num_field("Удельная энтропия, кДж/(кг·К)"));
    QJsonObject quality;
    quality.insert(QStringLiteral("x"), num_field("Паросодержание, доля пара от 0 до 1"));

    QJsonObject pt = pressure;
    pt.insert(QStringLiteral("T_C"), num_field("Температура, °C"));
    tools.append(make_tool("props_pt", "Состояние воды по давлению и температуре.", pt,
                           {QStringLiteral("p_MPa"), QStringLiteral("T_C")}));

    QJsonObject ph = pressure;
    ph.insert(QStringLiteral("h_kJ_kg"), num_field("Удельная энтальпия, кДж/кг"));
    tools.append(make_tool("props_ph", "Состояние по давлению и энтальпии, в том числе влажный пар.", ph,
                           {QStringLiteral("p_MPa"), QStringLiteral("h_kJ_kg")}));

    QJsonObject ps = pressure;
    ps.insert(QStringLiteral("s_kJ_kgK"), num_field("Удельная энтропия, кДж/(кг·К)"));
    tools.append(make_tool("props_ps", "Состояние по давлению и энтропии. Для изоэнтропного выхода из турбины.", ps,
                           {QStringLiteral("p_MPa"), QStringLiteral("s_kJ_kgK")}));

    QJsonObject hs = enthalpy;
    hs.insert(QStringLiteral("s_kJ_kgK"), num_field("Удельная энтропия, кДж/(кг·К)"));
    tools.append(make_tool("props_hs", "Состояние по энтальпии и энтропии.", hs,
                           {QStringLiteral("h_kJ_kg"), QStringLiteral("s_kJ_kgK")}));

    QJsonObject px = pressure;
    px.insert(QStringLiteral("x"), num_field("Паросодержание от 0 до 1"));
    tools.append(make_tool("props_px", "Влажный, насыщенный пар по давлению и сухости.", px,
                           {QStringLiteral("p_MPa"), QStringLiteral("x")}));

    QJsonObject tx = temperature;
    tx.insert(QStringLiteral("x"), num_field("Паросодержание от 0 до 1"));
    tools.append(make_tool("props_tx", "Влажный пар по температуре и сухости.", tx,
                           {QStringLiteral("T_C"), QStringLiteral("x")}));

    QJsonObject expansion;
    expansion.insert(QStringLiteral("p1_MPa"), num_field("Давление на входе в турбину, МПа"));
    expansion.insert(QStringLiteral("x"), num_field("Степень сухости на входе, доля пара от 0 до 1"));
    expansion.insert(QStringLiteral("p2_MPa"), num_field("Давление на выходе из турбины, МПа"));
    tools.append(
        make_tool("isentropic_px",
                  "Изоэнтропное расширение влажного пара: по p1_MPa и сухости x считает h1, затем состояние при p2_MPa "
                  "с той же энтропией. В ответе h1_kJ_kg, x2, h2_kJ_kg и техническая работа l_kJ_kg = h1 - h2.",
                  expansion, {QStringLiteral("p1_MPa"), QStringLiteral("x"), QStringLiteral("p2_MPa")}));

    QJsonObject isobaric;
    isobaric.insert(QStringLiteral("m_kg"), num_field("Масса пара в цилиндре, кг"));
    isobaric.insert(QStringLiteral("p_MPa"), num_field("Давление изобарного процесса, МПа"));
    isobaric.insert(QStringLiteral("x"), num_field("Начальная степень сухости, доля от 0 до 1"));
    isobaric.insert(QStringLiteral("T2_C"), num_field("Конечная температура, °C"));
    tools.append(make_tool(
        "isobaric_heat",
        "Изобарный нагрев влажного пара в цилиндре с поршнем. Считает v1, h2 и на всю массу Q, dU, L. "
        "h2_kJ_kg — энтальпия, не внутренняя энергия u2. v1_m3_kg — начальный объём, не v2.",
        isobaric, {QStringLiteral("m_kg"), QStringLiteral("p_MPa"), QStringLiteral("x"), QStringLiteral("T2_C")}));

    tools.append(make_tool("sat_p", "Насыщение по давлению: температура кипения, жидкость и пар.", pressure,
                           {QStringLiteral("p_MPa")}));
    tools.append(make_tool("sat_t", "Насыщение по температуре: давление кипения, жидкость и пар.", temperature,
                           {QStringLiteral("T_C")}));
    tools.append(formula_tool_schema());
    QJsonObject lookup;
    lookup.insert(QStringLiteral("query"), text_field("Короткий запрос: параметр, зависимость или имя задачи"));
    tools.append(make_tool(
        "lookup", "Справочник: смысл параметра, зависимость и какую функцию вызвать дальше. Чисел расчёта не содержит.",
        lookup, {QStringLiteral("query")}));
    return tools;
}

QJsonArray tool_calls_from(const QJsonObject& message) {
    QJsonArray raw = message.value(QStringLiteral("tool_calls")).toArray();
    if (raw.isEmpty()) {
        raw = calls_in_text(message.value(QStringLiteral("content")).toString());
    }
    QJsonArray normalized;
    int index = 0;
    for (const QJsonValue& value : raw) {
        const QJsonObject call = value.toObject();
        const QString name     = tool_name(call);
        if (name.isEmpty()) {
            continue;
        }
        QJsonObject function = call.value(QStringLiteral("function")).toObject();
        if (function.value(QStringLiteral("name")).toString().isEmpty()) {
            function.insert(QStringLiteral("name"), name);
        }
        if (!function.contains(QStringLiteral("arguments"))) {
            function.insert(QStringLiteral("arguments"), call.value(QStringLiteral("arguments")));
        }
        QString id = call.value(QStringLiteral("id")).toString();
        if (id.isEmpty()) {
            id = QStringLiteral("call_%1").arg(++index);
        }
        QJsonObject clean;
        clean.insert(QStringLiteral("id"), id);
        clean.insert(QStringLiteral("type"), QStringLiteral("function"));
        clean.insert(QStringLiteral("function"), function);
        normalized.append(clean);
    }
    return normalized;
}

QJsonObject assistant_message(const QJsonObject& message, const QJsonArray& calls) {
    const bool native     = !message.value(QStringLiteral("tool_calls")).toArray().isEmpty();
    QJsonObject assistant = native ? message : QJsonObject();
    assistant.insert(QStringLiteral("role"), QStringLiteral("assistant"));
    assistant.insert(QStringLiteral("tool_calls"), calls);
    if (!native) {
        assistant.insert(QStringLiteral("content"), QJsonValue());
    }
    return assistant;
}

QJsonObject arguments_of(const QJsonObject& call) {
    const QJsonObject function = call.value(QStringLiteral("function")).toObject();
    QJsonValue raw             = function.value(QStringLiteral("arguments"));
    if (raw.isUndefined() || raw.isNull()) {
        raw = call.value(QStringLiteral("arguments"));
    }
    if (raw.isObject()) {
        return raw.toObject();
    }
    if (raw.isString()) {
        return QJsonDocument::fromJson(raw.toString().toUtf8()).object();
    }
    return {};
}

QString run_tool(const QString& name, const QJsonObject& arguments) {
    if (name == QStringLiteral("lookup")) {
        QString query = arguments.value(QStringLiteral("query")).toString();
        if (query.isEmpty()) {
            query = arguments.value(QStringLiteral("q")).toString();
        }
        return lookup_text(query, arguments.value(QStringLiteral("id")).toString().trimmed());
    }
    double p_mpa     = 0;
    double t_c       = 0;
    double h_kj      = 0;
    double s_kj      = 0;
    double quality   = 0;
    const bool has_p = pick(arguments, {"p_MPa", "p", "pressure", "P"}, p_mpa);
    const bool has_t = pick(arguments, {"T_C", "T", "t", "temperature"}, t_c);
    const bool has_h = pick(arguments, {"h_kJ_kg", "h", "enthalpy"}, h_kj);
    const bool has_s = pick(arguments, {"s_kJ_kgK", "s", "entropy"}, s_kj);
    const bool has_x = pick(arguments, {"x", "x1", "quality"}, quality);
    if (has_p) {
        const QString guard = pressure_guard(p_mpa);
        if (!guard.isEmpty()) {
            return guard;
        }
    }
    if (has_h) {
        const QString guard = enthalpy_guard(h_kj);
        if (!guard.isEmpty()) {
            return guard;
        }
    }
    if (has_s) {
        const QString guard = entropy_guard(s_kj);
        if (!guard.isEmpty()) {
            return guard;
        }
    }
    if (has_x && quality > 1.0 && quality <= 100.0) {
        return error_text("x — доля от 0 до 1, не проценты");
    }
    if (has_t && t_c > 2000.0 && t_c < 5000.0) {
        return error_text("температура нужна в °C, не в кельвинах");
    }
    if (name == QStringLiteral("formula")) {
        return run_formula(arguments);
    }
    if (name == QStringLiteral("props_pt") && has_p && has_t) {
        return state_text(undine::if97::at(p_mpa * 1e6, t_c + 273.15));
    }
    if (name == QStringLiteral("props_ph") && has_p && has_h) {
        return state_text(undine::if97::atPressureEnthalpy(p_mpa * 1e6, h_kj * 1000.0));
    }
    if (name == QStringLiteral("props_ps") && has_p && has_s) {
        return state_text(undine::if97::atPressureEntropy(p_mpa * 1e6, s_kj * 1000.0));
    }
    if (name == QStringLiteral("props_hs") && has_h && has_s) {
        return state_text(undine::if97::atEnthalpyEntropy(h_kj * 1000.0, s_kj * 1000.0));
    }
    if (name == QStringLiteral("props_px") && has_p && has_x) {
        return state_text(undine::if97::twoPhase(p_mpa * 1e6, quality));
    }
    if (name == QStringLiteral("props_tx") && has_t && has_x) {
        const undine::Saturation curve = undine::if97::saturationAtTemperature(t_c + 273.15);
        return state_text(undine::if97::twoPhase(curve.pressure, quality));
    }
    if (name == QStringLiteral("isentropic_px")) {
        double p1_mpa     = 0;
        double p2_mpa     = 0;
        const bool has_p1 = pick(arguments, {"p1_MPa", "p1", "p_MPa"}, p1_mpa);
        const bool has_p2 = pick(arguments, {"p2_MPa", "p2"}, p2_mpa);
        if (has_p1 && has_p2 && has_x) {
            return isentropic_text(p1_mpa, quality, p2_mpa);
        }
    }
    if (name == QStringLiteral("isobaric_heat")) {
        double mass_kg      = 0;
        double t2_c         = 0;
        const bool has_mass = pick(arguments, {"m_kg", "m", "mass_kg"}, mass_kg);
        const bool has_t2   = pick(arguments, {"T2_C", "T2", "t2", "T_C"}, t2_c);
        if (has_mass && has_p && has_x && has_t2) {
            return isobaric_heat_text(mass_kg, p_mpa, quality, t2_c);
        }
    }
    if (name == QStringLiteral("sat_p") && has_p) {
        return saturation_text(undine::if97::saturationAtPressure(p_mpa * 1e6));
    }
    if (name == QStringLiteral("sat_t") && has_t) {
        return saturation_text(undine::if97::saturationAtTemperature(t_c + 273.15));
    }
    return error_text("нужны числа в единицах функции");
}
}
