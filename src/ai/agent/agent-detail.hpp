// Created by Vadim on 22.10.2026.
#pragma once

#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QString>
#include <QStringList>

namespace explain::detail {
struct ToolField {
    QString key;
    QString token;
    double value = 0;
    bool ok      = false;
};

struct OutletState {
    QString h_token;
    QString s_token;
    double h = 0;
    double s = 0;
    bool ok  = false;
};

bool contains_word(const QString& lower, const char* word);
bool asks_formula(const QString& question);
bool asks_isobaric(const QString& question);
bool asks_expansion(const QString& question);
bool asks_theory(const QString& question);
bool asks_superheat(const QString& question);
bool says_refusal(const QString& text);
bool says_tool_error(const QString& text);
bool tool_has_value(const QString& tool_text);
bool asks_scope(const QString& question);
QList<double> capture_numbers(const QString& text, const QString& pattern);
void put_missing(QJsonObject& args, const char* key, double value);
QString route_formula_id(const QString& question);
QString route_card_id(const QString& question);
bool answer_has_anchor(const QString& id, const QString& answer);
QString normalized_question(const QString& question);
QString correct_saturation(QString name, QJsonObject& args, const QString& question);
void fill_formula_args(QJsonObject& args, const QString& question);
bool has_digit(const QString& question);
QList<double> scan_numbers(const QString& text);
bool number_covered(double value, const QList<double>& found);
bool asks_number(const QString& question);
QString plain_answer(QString text);
QString first_card_body(const QString& tools);
QString json_field(const QString& object, const char* key);
QString object_around_id(const QString& tools, const QString& id);
QString relevant_card_body(const QString& tools, const QString& question);
QString card_publication(const QString& tools, const QString& question);
QStringList fresh_stems(const QString& body, const QString& question);
QString show_num(const QString& token);
QString json_num(const QJsonValue& value);
QString field_phrase(const char* key, const QString& token);
QString formula_title(const QString& id);
QString tool_title(const QString& name, const QJsonObject& object);
QString object_story(const QString& name, const QJsonObject& object);
QStringList top_objects(const QString& tools);
QString written_solution(const QStringList& names, const QString& tools);
QString thought_line(const QString& name, const QJsonObject& args);
bool states_critical(const QString& answer);
bool quoted_value(const QString& answer, double value);
bool read_tool_token(const QString& tools, int at, int marker_size, QString& token, double& value);
ToolField last_tool_field(const QString& tools);
ToolField field_by_key(const QString& tools, const char* key);
const char* asked_formula_key(const QString& question);
ToolField field_of_formula(const QString& tools, const QString& id, const char* key);
const char* asked_state_key(const QString& question);
OutletState isentropic_outlet(const QString& tools);
QString quote_line(const ToolField& field);
ToolField answer_field(const QString& tools, const QString& question);
QString quote_prompt(const QString& answer, const QString& tools, const QString& question);
}
