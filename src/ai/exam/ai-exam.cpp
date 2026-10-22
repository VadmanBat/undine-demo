// Created by Vadim on 19.10.2026.

#include "ai/exam/ai-exam.hpp"

#include "ai/agent/agent-session.hpp"
#include "ai/chat/chat-view.hpp"
#include "ai/exam/exam-internal.hpp"
#include "ai/math/math-paint.hpp"
#include "ai/model/llama-session.hpp"
#include "ai/reference/reference.hpp"
#include "ai/tools/water-tools.hpp"

#include <cmath>
#include <iostream>
#include <QApplication>
#include <QColor>
#include <QEventLoop>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>

namespace {
bool paint_check() {
    const QImage image = explain::paint_math(QStringLiteral(R"(\frac{h_1-h_2}{T})"), QColor(0xe7, 0xee, 0xf6), 2.0);
    if (image.isNull() || image.width() < 16 || image.height() < 16) {
        std::cerr << "math paint failed\n";
        return false;
    }
    std::cout << "math paint " << image.width() << "x" << image.height() << "\n" << std::flush;
    ChatTranscript transcript;
    transcript.resize(720, 420);
    transcript.appendAssistant(QString::fromUtf8(
        R"(Энтальпия $h = u + pv$, сухость $x = \frac{m_v}{m}$, число $Nu = 0.023 Re^{0.8} Pr^{0.4}$.)"));
    transcript.show();
    QApplication::processEvents();
    const QImage shot     = transcript.grab().toImage();
    int ink               = 0;
    const QRgb background = qRgb(0x12, 0x18, 0x1f);
    for (int y = 0; y < shot.height(); y += 2) {
        for (int x = 0; x < shot.width(); x += 2) {
            const QColor pixel(shot.pixel(x, y));
            if (pixel.alpha() < 8) {
                continue;
            }
            if (qGray(pixel.rgb()) > 80 && pixel.rgb() != background) {
                ++ink;
            }
        }
    }
    std::cout << "chat grab ink " << ink << "\n" << std::flush;
    return ink > 40;
}
}

int run_ai_exam(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", QByteArray("offscreen"));
    QApplication application(argc, argv);
    if (!paint_check()) {
        return 1;
    }
    const QString region_card = explain::lookup_text(QStringLiteral("давление"), QStringLiteral("regions"));
    const QString heat_card   = explain::lookup_text(QStringLiteral("кипение"), QStringLiteral("cp"));
    if (!region_card.contains(QStringLiteral("\"id\":\"regions\"")) ||
        !region_card.contains(QString::fromUtf8("2273")) || region_card.contains(QStringLiteral("\"id\":\"p\"")) ||
        !heat_card.contains(QString::fromUtf8("однофаз"))) {
        std::cerr << "lookup card id failed\n";
        return 1;
    }
    const LlamaRuntime runtime = locate_llama_runtime();
    if (runtime.server.isEmpty() || runtime.model.isEmpty()) {
        std::cerr << "llama runtime not found\n";
        return 2;
    }
    int total                        = 0;
    const explain::exam::Item* items = explain::exam::exam_items(total);
    int begin                        = 0;
    int limit                        = total;
    if (argc > 2) {
        const QString arg = QString::fromLocal8Bit(argv[2]);
        const int dash    = arg.indexOf(QLatin1Char('-'));
        if (dash > 0) {
            begin = std::max(0, arg.left(dash).toInt());
            limit = arg.mid(dash + 1).toInt();
            if (limit <= begin) {
                limit = total;
            }
        }
        else {
            bool ok       = false;
            const int ask = arg.toInt(&ok);
            if (ok && ask > 0) {
                limit = std::min(total, ask);
            }
        }
    }
    begin = std::min(begin, total);
    limit = std::min(std::max(limit, begin), total);

    LlamaSession session;
    session.setRuntime(runtime.server, runtime.model);
    QEventLoop boot;
    QString boot_error;
    QTimer::singleShot(180000, &boot, &QEventLoop::quit);
    QObject::connect(&session, &LlamaSession::readyChanged, &boot, [&](bool ready) {
        if (ready) {
            boot.quit();
        }
    });
    QObject::connect(&session, &LlamaSession::failed, &boot, [&](const QString& message) {
        boot_error = message;
        boot.quit();
    });
    session.ensureStarted();
    boot.exec();
    if (!session.isReady()) {
        std::cerr << "model not ready " << boot_error.toUtf8().constData() << "\n";
        return 2;
    }

    explain::AgentSession agent;
    QString report;
    int passed     = 0;
    int unaided    = 0;
    int theory_n   = 0;
    int theory_ok  = 0;
    int problem_n  = 0;
    int problem_ok = 0;
    for (int index = begin; index < limit; ++index) {
        const explain::exam::Item& item = items[index];
        agent.clear();
        agent.setProfile(item.profile);
        agent.ask(QString::fromUtf8(item.question));
        QEventLoop loop;
        QString answer;
        QString error;
        QTimer timer;
        timer.setSingleShot(true);
        QObject::connect(&timer, &QTimer::timeout, &loop, [&] {
            error = QStringLiteral("timeout");
            session.cancel();
            loop.quit();
        });
        QObject::connect(&session, &LlamaSession::failed, &loop, [&](const QString& message) {
            error = message.left(180);
            loop.quit();
        });
        QObject::connect(&session, &LlamaSession::turnReady, &loop, [&](const QJsonObject& message) {
            const explain::AgentStep step = agent.take(message);
            if (step.callModel) {
                session.complete(agent.messages(), explain::tool_schemas());
                return;
            }
            answer = step.answer;
            loop.quit();
        });
        timer.start(180000);
        session.complete(agent.messages(), explain::tool_schemas());
        loop.exec();
        timer.stop();
        QString reason = error.isEmpty() ? explain::exam::score_item(item, agent, answer) : error;
        const bool ok  = reason.isEmpty();
        if (ok) {
            ++passed;
            if (!agent.assisted()) {
                ++unaided;
            }
        }
        const bool theory = item.profile == explain::Profile::Tutor && (item.flags & explain::exam::Chain) == 0 &&
                            item.fields[0] == '\0';
        if (theory) {
            ++theory_n;
            theory_ok += ok ? 1 : 0;
        }
        else {
            ++problem_n;
            problem_ok += ok ? 1 : 0;
        }
        const QString shown = (ok ? answer : reason + QStringLiteral(" :: ") + answer)
                                  .left(180)
                                  .replace(QLatin1Char('\n'), QLatin1Char(' '));
        const QString line = QStringLiteral("%1 %2 %3 | %4")
                                 .arg(ok ? (agent.assisted() ? QStringLiteral("NUDGE") : QStringLiteral("PASS "))
                                         : QStringLiteral("FAIL "),
                                      QString::fromUtf8(item.id), agent.tools().join(QLatin1Char(',')), shown);
        report.append(line);
        report.append(QLatin1Char('\n'));
        std::cout << line.toUtf8().constData() << "\n" << std::flush;
    }
    const int asked       = limit - begin;
    const QString summary = QStringLiteral("summary %1/%2 unaided %3/%2 theory %4/%5 problems %6/%7\n")
                                .arg(passed)
                                .arg(asked)
                                .arg(unaided)
                                .arg(theory_ok)
                                .arg(theory_n)
                                .arg(problem_ok)
                                .arg(problem_n);
    report.append(summary);
    std::cout << summary.toUtf8().constData() << std::flush;
    QFile file(QString::fromUtf8(UNDINE_DEMO_ROOT "/data/ai-exam-report.txt"));
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.write(report.toUtf8());
    }
    const bool good = asked > 0 && passed * 100 >= asked * 85 && (problem_n == 0 || problem_ok * 100 >= problem_n * 70);
    return good ? 0 : 1;
}
