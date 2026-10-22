#include "ai/ai-exam.hpp"
#include "ai/llama-session.hpp"
#include "ai/trace-export.hpp"
#include "app/main-window.hpp"

#include <iostream>
#include <QApplication>
#include <QCoreApplication>
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>
#include <string>

int main(int argc, char* argv[]) {
    if (argc > 1 && std::string(argv[1]) == "--export-traces") {
        QCoreApplication application(argc, argv);
        const QString path =
            argc > 2 ? QString::fromLocal8Bit(argv[2]) : QString::fromUtf8(UNDINE_DEMO_ROOT "/data/agent-traces.jsonl");
        return export_agent_traces(path);
    }
    if (argc > 1 && std::string(argv[1]) == "--explain-smoke") {
        return run_explain_smoke(argc, argv);
    }
    if (argc > 1 && std::string(argv[1]) == "--ai-exam") {
        return run_ai_exam(argc, argv);
    }
    const bool self_check = argc > 1 && std::string(argv[1]) == "--self-check";
    if (self_check) {
        qputenv("QT_QPA_PLATFORM", QByteArray("offscreen"));
    }
    QApplication application(argc, argv);
    QLocale russian(QLocale::Russian, QLocale::Russia);
    russian.setNumberOptions(QLocale::RejectGroupSeparator);
    QLocale::setDefault(russian);
    QTranslator qt_translator;
    if (qt_translator.load(russian, QStringLiteral("qtbase"), QStringLiteral("_"),
                           QLibraryInfo::path(QLibraryInfo::TranslationsPath))) {
        QApplication::installTranslator(&qt_translator);
    }
    QApplication::setStyle("Fusion");
    MainWindow window;
    if (self_check) {
        const bool ok = window.selfCheck();
        std::cout << (ok ? "self-check ok\n" : "self-check failed\n");
        return ok ? 0 : 1;
    }
    window.show();
    window.startExplain();
    return QApplication::exec();
}
