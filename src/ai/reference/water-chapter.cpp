// Created by Vadim on 19.10.2026.

#include "ai/reference/water-chapter.hpp"

#include <QFile>

namespace explain {
namespace {
QString load_prompt(const char* file_name) {
    const QString path = QString::fromUtf8(UNDINE_DEMO_ROOT) + QStringLiteral("/data/") + QString::fromUtf8(file_name);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return QString::fromUtf8(
            "Числа свойств воды и пара только из функций. На вопросы вне этой темы отвечай своими знаниями.");
    }
    return QString::fromUtf8(file.readAll()).trimmed();
}
}

QString system_text() {
    return load_prompt("system-solver.txt");
}

QString tutor_text() {
    return load_prompt("system-tutor.txt");
}

QString system_text(Profile profile) {
    if (profile == Profile::Tutor) {
        return tutor_text();
    }
    return system_text();
}
}
