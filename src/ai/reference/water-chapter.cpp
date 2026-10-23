// Created by Vadim on 19.10.2026.

#include "ai/reference/water-chapter.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>

namespace explain {
namespace {
QString load_prompt(const char* file_name) {
    const QString relative = QStringLiteral("data/") + QString::fromUtf8(file_name);
    const QStringList roots{
        QCoreApplication::applicationDirPath(),
        QString::fromUtf8(UNDINE_DEMO_ROOT),
    };
    for (const QString& root : roots) {
        QFile file(QDir(root).filePath(relative));
        if (file.open(QIODevice::ReadOnly)) {
            return QString::fromUtf8(file.readAll()).trimmed();
        }
    }
    return QString::fromUtf8(
        "Числа свойств воды и пара только из функций. На вопросы вне этой темы отвечай своими знаниями.");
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
