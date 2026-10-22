// Created by Vadim on 22.10.2026.

#include "ai/agent/agent-detail.hpp"

#include <algorithm>
#include <cmath>
#include <QJsonDocument>
#include <QRegularExpression>

namespace explain::detail {
QString show_num(const QString& token) {
    QString copy = token;
    copy.replace(QLatin1Char('.'), QLatin1Char(','));
    return copy;
}

QString json_num(const QJsonValue& value) {
    if (value.isString()) {
        return value.toString();
    }
    if (value.isDouble()) {
        return QString::number(value.toDouble(), 'g', 8);
    }
    return {};
}

QString field_phrase(const char* key, const QString& token) {
    const QString number = show_num(token);
    const QString id     = QLatin1String(key);
    if (id == QLatin1String("phase") || id == QLatin1String("phase2")) {
        return QStringLiteral("фаза %1").arg(number);
    }
    if (id == QLatin1String("T_C") || id == QLatin1String("T2_C")) {
        return QStringLiteral("температура %1 °C").arg(number);
    }
    if (id == QLatin1String("p_MPa") || id == QLatin1String("p1_MPa") || id == QLatin1String("p2_MPa")) {
        return QStringLiteral("давление %1 МПа").arg(number);
    }
    if (id == QLatin1String("x") || id == QLatin1String("x1")) {
        return QStringLiteral("сухость %1").arg(number);
    }
    if (id == QLatin1String("x2")) {
        return QStringLiteral("сухость на выходе %1").arg(number);
    }
    if (id == QLatin1String("h_kJ_kg")) {
        return QStringLiteral("энтальпия %1 кДж/кг").arg(number);
    }
    if (id == QLatin1String("h1_kJ_kg")) {
        return QStringLiteral("энтальпия на входе %1 кДж/кг").arg(number);
    }
    if (id == QLatin1String("h2_kJ_kg")) {
        return QStringLiteral("энтальпия на выходе %1 кДж/кг").arg(number);
    }
    if (id == QLatin1String("h_liquid_kJ_kg")) {
        return QStringLiteral("энтальпия жидкости %1 кДж/кг").arg(number);
    }
    if (id == QLatin1String("h_vapor_kJ_kg")) {
        return QStringLiteral("энтальпия пара %1 кДж/кг").arg(number);
    }
    if (id == QLatin1String("s_kJ_kgK")) {
        return QStringLiteral("энтропия %1 кДж/(кг·К)").arg(number);
    }
    if (id == QLatin1String("rho_kg_m3")) {
        return QStringLiteral("плотность %1 кг/м³").arg(number);
    }
    if (id == QLatin1String("l_kJ_kg")) {
        return QStringLiteral("работа %1 кДж/кг").arg(number);
    }
    if (id == QLatin1String("Q_kJ")) {
        return QStringLiteral("теплота %1 кДж").arg(number);
    }
    if (id == QLatin1String("dU_kJ")) {
        return QStringLiteral("изменение внутренней энергии %1 кДж").arg(number);
    }
    if (id == QLatin1String("L_kJ")) {
        return QStringLiteral("работа поршня %1 кДж").arg(number);
    }
    if (id == QLatin1String("v1_m3_kg")) {
        return QStringLiteral("начальный удельный объём %1 м³/кг").arg(number);
    }
    if (id == QLatin1String("alpha_W_m2K")) {
        return QStringLiteral("коэффициент теплоотдачи %1 Вт/(м²·К)").arg(number);
    }
    if (id == QLatin1String("q_W_m2")) {
        return QStringLiteral("тепловой поток %1 Вт/м²").arg(number);
    }
    if (id == QLatin1String("dp_Pa")) {
        return QStringLiteral("перепад давления %1 Па").arg(number);
    }
    if (id == QLatin1String("lambda_darcy")) {
        return QStringLiteral("коэффициент трения %1").arg(number);
    }
    if (id == QLatin1String("Re")) {
        return QStringLiteral("число Рейнольдса %1").arg(number);
    }
    if (id == QLatin1String("P_over_P0")) {
        return QStringLiteral("доля остаточной мощности %1").arg(number);
    }
    if (id == QLatin1String("N_W")) {
        return QStringLiteral("мощность %1 Вт").arg(number);
    }
    if (id == QLatin1String("LMTD_K")) {
        return QStringLiteral("средний температурный напор %1 К").arg(number);
    }
    if (id == QLatin1String("alpha")) {
        return QStringLiteral("объёмное паросодержание %1").arg(number);
    }
    if (id == QLatin1String("dT_K")) {
        return QStringLiteral("перепад температуры %1 К").arg(number);
    }
    if (id == QLatin1String("Q_W")) {
        return QStringLiteral("тепловая мощность %1 Вт").arg(number);
    }
    if (id == QLatin1String("d_h_m")) {
        return QStringLiteral("гидравлический диаметр %1 м").arg(number);
    }
    return {};
}

QString formula_title(const QString& id) {
    if (id == QLatin1String("dittus_boelter")) {
        return QStringLiteral("Теплоотдача по Диттусу–Боелтеру");
    }
    if (id == QLatin1String("mikheev")) {
        return QStringLiteral("Теплоотдача по Михееву");
    }
    if (id == QLatin1String("gnielinski")) {
        return QStringLiteral("Теплоотдача по Гниелински");
    }
    if (id == QLatin1String("biasi")) {
        return QStringLiteral("Кризис в трубе по Биази");
    }
    if (id == QLatin1String("kutateladze")) {
        return QStringLiteral("Кризис в большом объёме по Кутателадзе");
    }
    if (id == QLatin1String("zuber")) {
        return QStringLiteral("Кризис в большом объёме по Зуберу");
    }
    if (id == QLatin1String("darcy")) {
        return QStringLiteral("Потеря давления по Дарси");
    }
    if (id == QLatin1String("blasius")) {
        return QStringLiteral("Трение по Блазиусу");
    }
    if (id == QLatin1String("reynolds")) {
        return QStringLiteral("Число Рейнольдса");
    }
    if (id == QLatin1String("rankine")) {
        return QStringLiteral("Работа турбины цикла Ренкина");
    }
    if (id == QLatin1String("decay_heat")) {
        return QStringLiteral("Остаточное тепловыделение");
    }
    if (id == QLatin1String("pump")) {
        return QStringLiteral("Мощность насоса");
    }
    if (id == QLatin1String("lmtd")) {
        return QStringLiteral("Средний температурный напор");
    }
    if (id == QLatin1String("void_hom")) {
        return QStringLiteral("Объёмное паросодержание");
    }
    if (id == QLatin1String("nusselt_tube") || id == QLatin1String("nusselt_plate")) {
        return QStringLiteral("Конденсация по Нуссельту");
    }
    if (id == QLatin1String("fuel_pellet")) {
        return QStringLiteral("Перепад температуры в таблетке");
    }
    if (id == QLatin1String("sg_power")) {
        return QStringLiteral("Мощность парогенератора");
    }
    if (id == QLatin1String("bundle_dh")) {
        return QStringLiteral("Гидравлический диаметр ячейки");
    }
    if (id == QLatin1String("head")) {
        return QStringLiteral("Нивелирный перепад");
    }
    if (id == QLatin1String("joukowsky")) {
        return QStringLiteral("Удар Жуковского");
    }
    return QStringLiteral("Формула по заданным величинам");
}
}
