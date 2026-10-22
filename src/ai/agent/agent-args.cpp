// Created by Vadim on 22.10.2026.

#include "ai/agent/agent-detail.hpp"

#include <algorithm>
#include <cmath>
#include <QJsonDocument>
#include <QRegularExpression>

namespace explain::detail {
QString normalized_question(const QString& question) {
    QString text = question.toLower();
    text.replace(QRegularExpression(QStringLiteral("(\\d),(\\d)")), QStringLiteral("\\1.\\2"));
    return text;
}

QString correct_saturation(QString name, QJsonObject& args, const QString& question) {
    QString text = question.toLower();
    text.replace(QRegularExpression(QStringLiteral("(\\d),(\\d)")), QStringLiteral("\\1.\\2"));
    const bool boiling      = text.contains(QString::fromUtf8("кипен")) || text.contains(QString::fromUtf8("насыщ"));
    const bool wants_temp   = boiling && text.contains(QString::fromUtf8("температур"));
    const bool has_degree   = text.contains(QChar(0x00B0));
    const bool has_pressure = text.contains(QString::fromUtf8("мпа"));
    if (wants_temp && has_pressure && !has_degree) {
        name = QStringLiteral("sat_p");
    }
    if (boiling && text.contains(QString::fromUtf8("давлен")) && has_degree && !has_pressure) {
        name = QStringLiteral("sat_t");
    }
    if (name == QStringLiteral("sat_p")) {
        const QList<double> pressures = capture_numbers(text, QStringLiteral("(\\d+(?:\\.\\d+)?)\\s*мпа"));
        if (!pressures.isEmpty()) {
            args.insert(QStringLiteral("p_MPa"), pressures.first());
        }
    }
    if (name == QStringLiteral("sat_t")) {
        const QList<double> temps = capture_numbers(text, QStringLiteral("(\\d+(?:\\.\\d+)?)\\s*") + QChar(0x00B0));
        if (!temps.isEmpty()) {
            args.insert(QStringLiteral("T_C"), temps.first());
        }
    }
    return name;
}

void fill_formula_args(QJsonObject& args, const QString& question) {
    if (args.value(QStringLiteral("id")).toString().trimmed().isEmpty()) {
        return;
    }
    QString text = question.toLower();
    text.replace(QRegularExpression(QStringLiteral("(\\d),(\\d)")), QStringLiteral("\\1.\\2"));
    const QList<double> pressures = capture_numbers(text, QStringLiteral("(\\d+(?:\\.\\d+)?)\\s*мпа"));
    const QList<double> temps     = capture_numbers(text, QStringLiteral("(\\d+(?:\\.\\d+)?)\\s*") + QChar(0x00B0));
    QList<double> flux            = capture_numbers(text, QString::fromUtf8("(\\d+(?:\\.\\d+)?)\\s*кг/\\(м"));
    if (flux.isEmpty()) {
        flux = capture_numbers(text, QStringLiteral("g\\s*=\\s*(\\d+(?:\\.\\d+)?)"));
    }
    const QList<double> diameters = capture_numbers(text, QString::fromUtf8("диаметр[^\\d]{0,16}(\\d+(?:\\.\\d+)?)"));
    const QList<double> quality   = capture_numbers(text, QString::fromUtf8("сухост[^\\d]{0,12}(\\d+(?:\\.\\d+)?)"));
    const QList<double> reynolds  = capture_numbers(text, QStringLiteral("re\\s*=\\s*(\\d+(?:\\.\\d+)?)"));
    const QList<double> lengths   = capture_numbers(text, QString::fromUtf8("длин[^\\d]{0,16}(\\d+(?:\\.\\d+)?)"));
    const QList<double> heights   = capture_numbers(text, QString::fromUtf8("высот[^\\d]{0,16}(\\d+(?:\\.\\d+)?)"));
    const QList<double> rods      = capture_numbers(text, QString::fromUtf8("стержн[^\\d]{0,16}(\\d+(?:\\.\\d+)?)"));
    const QList<double> pitches   = capture_numbers(text, QString::fromUtf8("шаг[^\\d]{0,16}(\\d+(?:\\.\\d+)?)"));
    const QList<double> seconds   = capture_numbers(text, QString::fromUtf8("(\\d+(?:\\.\\d+)?)\\s*с(?![а-яa-z])"));
    const QList<double> kelvins   = capture_numbers(text, QString::fromUtf8("(\\d+(?:\\.\\d+)?)\\s*к(?![а-яa-z])"));
    const QList<double> volume    = capture_numbers(
        text, QString::fromUtf8("(\\d+(?:\\.\\d+)?)\\s*м(?:") + QChar(0x00B3) + QStringLiteral("|3)/с"));
    const QList<double> efficiency = capture_numbers(text, QString::fromUtf8("кпд\\s*(\\d+(?:\\.\\d+)?)"));
    const QList<double> linear     = capture_numbers(text, QString::fromUtf8("(\\d+(?:\\.\\d+)?)\\s*вт/м(?!\\s*\\()"));
    const QList<double> conductivity = capture_numbers(text, QString::fromUtf8("(\\d+(?:\\.\\d+)?)\\s*вт/\\(м"));
    const QList<double> mass_flow    = capture_numbers(text, QString::fromUtf8("(\\d+(?:\\.\\d+)?)\\s*кг/с"));
    const QList<double> enthalpy     = capture_numbers(text, QString::fromUtf8("(\\d+(?:\\.\\d+)?)\\s*кдж/кг"));
    const QList<double> speed        = capture_numbers(text, QString::fromUtf8("(\\d+(?:\\.\\d+)?)\\s*м/с"));
    if (!pressures.isEmpty()) {
        put_missing(args, "p_MPa", pressures.first());
        if (pressures.size() >= 2) {
            put_missing(args, "p1_MPa", pressures.at(0));
            put_missing(args, "p2_MPa", pressures.at(1));
        }
        if (text.contains(QString::fromUtf8("перепад")) || text.contains(QString::fromUtf8("насос"))) {
            put_missing(args, "dp_Pa", pressures.first() * 1.0e6);
        }
    }
    if (!temps.isEmpty()) {
        put_missing(args, "T_C", temps.first());
        put_missing(args, "T1_C", temps.first());
    }
    if (!flux.isEmpty()) {
        put_missing(args, "G", flux.first());
    }
    if (!diameters.isEmpty()) {
        put_missing(args, "d_m", diameters.first());
    }
    if (!quality.isEmpty()) {
        put_missing(args, "x", quality.first());
    }
    if (!reynolds.isEmpty()) {
        put_missing(args, "Re", reynolds.first());
    }
    if (!lengths.isEmpty()) {
        put_missing(args, "L_m", lengths.first());
    }
    if (!heights.isEmpty()) {
        put_missing(args, "dz_m", heights.first());
    }
    if (!rods.isEmpty()) {
        put_missing(args, "d_rod_m", rods.first());
    }
    if (!pitches.isEmpty()) {
        put_missing(args, "pitch_m", pitches.first());
    }
    if (!seconds.isEmpty()) {
        put_missing(args, "t_s", seconds.first());
        if (seconds.size() >= 2) {
            put_missing(args, "T_op_s", seconds.at(1));
        }
    }
    if (!kelvins.isEmpty()) {
        put_missing(args, "dT_K", kelvins.first());
        if (kelvins.size() >= 2) {
            put_missing(args, "dT1_K", kelvins.at(0));
            put_missing(args, "dT2_K", kelvins.at(1));
        }
    }
    if (!volume.isEmpty()) {
        put_missing(args, "Q_m3_s", volume.first());
    }
    if (!efficiency.isEmpty()) {
        put_missing(args, "eta", efficiency.first());
        put_missing(args, "eta_oi", efficiency.first());
    }
    if (!linear.isEmpty()) {
        put_missing(args, "q_l_W_m", linear.first());
    }
    if (!conductivity.isEmpty()) {
        put_missing(args, "lambda_W_mK", conductivity.first());
    }
    if (!mass_flow.isEmpty()) {
        put_missing(args, "D_kg_s", mass_flow.first());
    }
    if (!enthalpy.isEmpty()) {
        put_missing(args, "h_fw_kJ_kg", enthalpy.first());
    }
    if (!speed.isEmpty()) {
        put_missing(args, "dv_m_s", speed.first());
    }
    if (text.contains(QString::fromUtf8("нагрев"))) {
        put_missing(args, "heat", 1.0);
    }
    if (text.contains(QString::fromUtf8("один ряд"))) {
        put_missing(args, "n_rows", 1.0);
    }
    if (text.contains(QString::fromUtf8("треуг")) && !args.contains(QStringLiteral("lattice"))) {
        args.insert(QStringLiteral("lattice"), QStringLiteral("tri"));
    }
    if (text.contains(QString::fromUtf8("ренкин")) && !text.contains(QString::fromUtf8("сухост")) &&
        (text.contains(QChar(0x00B0)) || text.contains(QString::fromUtf8("температур")))) {
        args.remove(QStringLiteral("x"));
        args.remove(QStringLiteral("x1"));
    }
}
}
