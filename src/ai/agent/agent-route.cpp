// Created by Vadim on 22.10.2026.

#include "ai/agent/agent-detail.hpp"

#include <algorithm>
#include <cmath>
#include <QJsonDocument>
#include <QRegularExpression>

namespace explain::detail {
QString route_formula_id(const QString& question) {
    const QString text = question.toLower();
    const auto has     = [&](const char* stem) { return text.contains(QString::fromUtf8(stem)); };
    if (has("диттус")) {
        return QStringLiteral("dittus_boelter");
    }
    if (has("михеев")) {
        return QStringLiteral("mikheev");
    }
    if (has("гниелин")) {
        return QStringLiteral("gnielinski");
    }
    if (has("биази")) {
        return QStringLiteral("biasi");
    }
    if (has("кутателадзе")) {
        return QStringLiteral("kutateladze");
    }
    if (has("зубер")) {
        return QStringLiteral("zuber");
    }
    if (has("блазиус")) {
        return QStringLiteral("blasius");
    }
    if (has("дарси")) {
        return QStringLiteral("darcy");
    }
    if (has("рейнольд")) {
        return QStringLiteral("reynolds");
    }
    if (has("ренкин")) {
        return QStringLiteral("rankine");
    }
    if (has("остаточн")) {
        return QStringLiteral("decay_heat");
    }
    if (has("насос")) {
        return QStringLiteral("pump");
    }
    if (has("среднелогарифм")) {
        return QStringLiteral("lmtd");
    }
    if (has("паросодержан")) {
        return QStringLiteral("void_hom");
    }
    if (has("нуссельт")) {
        return has("труб") ? QStringLiteral("nusselt_tube") : QStringLiteral("nusselt_plate");
    }
    if (has("таблетк")) {
        return QStringLiteral("fuel_pellet");
    }
    if (has("парогенератор")) {
        return QStringLiteral("sg_power");
    }
    if (has("ячейк")) {
        return QStringLiteral("bundle_dh");
    }
    if (has("нивелирн")) {
        return QStringLiteral("head");
    }
    if (has("жуковск")) {
        return QStringLiteral("joukowsky");
    }
    return {};
}

QString route_card_id(const QString& question) {
    const QString text = question.toLower();
    const auto has     = [&](const char* stem) { return text.contains(QString::fromUtf8(stem)); };
    if (has("ввэр") || has("лиценз") || has("гидропресс") || has("подканаль") || has("гренефельд")) {
        return QStringLiteral("scope");
    }
    if (has("остаточн") || has("гласстоун") || has("ans-5") || has("ans5")) {
        return QStringLiteral("decay");
    }
    if (has("hem") || has("истечен")) {
        return QStringLiteral("safety");
    }
    if (has("критическ")) {
        return QStringLiteral("critical");
    }
    if (has("диапазон") || has("if97") || (has("област") && has("формулир"))) {
        return QStringLiteral("regions");
    }
    if (has("теплоёмк") || has("теплоемк")) {
        return QStringLiteral("cp");
    }
    if (has("вязкост") || has("теплопровод")) {
        return QStringLiteral("transport");
    }
    if (has("натяжен")) {
        return QStringLiteral("sigma");
    }
    if (has("рычаг")) {
        return QStringLiteral("lever");
    }
    if (has("кризис")) {
        return QStringLiteral("chf");
    }
    if (has("нуссельт") || has("диттус") || has("михеев") || has("гниелин") || has("теплоотдач")) {
        return QStringLiteral("convection");
    }
    if (has("ренкин")) {
        return QStringLiteral("rankine");
    }
    if (has("изоэнтроп") || (has("адиабат") && has("турбин"))) {
        return QStringLiteral("isentropic");
    }
    if (has("изобар") || has("поршн")) {
        return QStringLiteral("isobaric");
    }
    if (has("влия") && has("давлен")) {
        return QStringLiteral("effect-p");
    }
    if (has("влия") && has("температур")) {
        return QStringLiteral("effect-T");
    }
    if (has("влия") && has("сухост")) {
        return QStringLiteral("effect-x");
    }
    if (has("сухост") || has("паросодержан")) {
        return QStringLiteral("x");
    }
    if (has("энтальп")) {
        return QStringLiteral("h");
    }
    if (has("энтропи")) {
        return QStringLiteral("s");
    }
    if (has("внутренн")) {
        return QStringLiteral("u");
    }
    if (has("насыщ") || has("кипен") || has("перегрет")) {
        return QStringLiteral("sat");
    }
    if (has("цельс") || has("кельвин")) {
        return QStringLiteral("T");
    }
    if (has("плотност") || (has("удельн") && has("объём"))) {
        return QStringLiteral("rho");
    }
    return {};
}

bool answer_has_anchor(const QString& id, const QString& answer) {
    if (id.isEmpty()) {
        return true;
    }
    const QString lower = answer.toLower();
    const auto has      = [&](const char* stem) { return lower.contains(QString::fromUtf8(stem)); };
    if (id == QLatin1String("regions")) {
        return has("2273") && has("100") && has("50");
    }
    if (id == QLatin1String("cp")) {
        return has("однофаз");
    }
    if (id == QLatin1String("h")) {
        return has("потока");
    }
    if (id == QLatin1String("s")) {
        return has("парообразован");
    }
    if (id == QLatin1String("x") || id == QLatin1String("lever")) {
        return has("линейн");
    }
    if (id == QLatin1String("sat")) {
        return has("связывает") && has("кипен");
    }
    if (id == QLatin1String("critical")) {
        return has("ветв") && has("не подставляй");
    }
    if (id == QLatin1String("transport")) {
        return has("iapws");
    }
    if (id == QLatin1String("sigma")) {
        return has("памят");
    }
    if (id == QLatin1String("isentropic")) {
        return has("борда");
    }
    if (id == QLatin1String("isobaric")) {
        return has("q_kj");
    }
    if (id == QLatin1String("convection")) {
        return has("стенк") && has("лямбда");
    }
    if (id == QLatin1String("chf")) {
        return has("кутателадзе") && (has("biasi") || has("биази"));
    }
    if (id == QLatin1String("rankine")) {
        return has("перепад") && has("парогенератор");
    }
    if (id == QLatin1String("decay")) {
        return has("осколк");
    }
    if (id == QLatin1String("safety")) {
        return has("неравновес");
    }
    if (id == QLatin1String("T")) {
        return has("переводит");
    }
    if (id == QLatin1String("scope")) {
        return has("не вход") || has("нельзя");
    }
    return true;
}
}
