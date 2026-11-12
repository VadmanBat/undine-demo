set(UNDINE_DEMO_SOURCES

        src/main.cpp

        src/app/window/main-window-check-formula.cpp
        src/app/window/main-window-check.cpp
        src/app/window/main-window-derivatives.cpp
        src/app/window/main-window-regions.cpp
        src/app/window/main-window-style.cpp
        src/app/window/main-window-table.cpp
        src/app/window/main-window-ui.cpp
        src/app/window/main-window.cpp
        src/app/window/main-window.hpp

        src/chart/chart-theme.cpp
        src/chart/chart-axes.cpp
        src/chart/chart-series.cpp
        src/chart/chart-panel.cpp
        src/chart/chart-panel.hpp
        src/chart/interactive-chart-view.cpp
        src/chart/interactive-chart-view.hpp

        src/plot/sample-value.cpp
        src/plot/sample-scan.cpp
        src/plot/plot-dialog.cpp
        src/plot/plot-dialog.hpp
        src/plot/plot-dialog-draw.cpp
        src/plot/region-chart.cpp
        src/plot/region-chart.hpp
        src/plot/region-chart-paint.cpp

        src/vessel/view/vessel-view.cpp
        src/vessel/view/vessel-view.hpp

        src/vessel/paint/vessel-paint-body.cpp
        src/vessel/paint/vessel-paint-edge.cpp
        src/vessel/paint/vessel-paint-specks.cpp

        src/vessel/sim/vessel-advance.cpp
        src/vessel/sim/vessel-motion.cpp
        src/vessel/sim/vessel-particles.cpp
        src/vessel/sim/vessel-state.cpp
        src/vessel/sim/vessel-surface.cpp
        src/vessel/sim/vessel-target.cpp
        src/vessel/sim/vessel-waves.cpp
        src/vessel/sim/wave-surface.cpp

        src/ai/chat/chat-view.cpp
        src/ai/chat/chat-view.hpp
        src/ai/chat/explain-panel.cpp
        src/ai/chat/explain-panel.hpp

        src/ai/model/llama-session-chat.cpp
        src/ai/model/llama-session.cpp
        src/ai/model/llama-session.hpp

        src/ai/agent/agent-args.cpp
        src/ai/agent/agent-ask.cpp
        src/ai/agent/agent-card.cpp
        src/ai/agent/agent-number.cpp
        src/ai/agent/agent-phrase.cpp
        src/ai/agent/agent-quote.cpp
        src/ai/agent/agent-route.cpp
        src/ai/agent/agent-session.cpp
        src/ai/agent/agent-story.cpp
        src/ai/agent/agent-take-answer.cpp
        src/ai/agent/agent-take.cpp

        src/ai/formula/formulas-boil.cpp
        src/ai/formula/formulas-cond.cpp
        src/ai/formula/formulas-cycle.cpp
        src/ai/formula/formulas-drop.cpp
        src/ai/formula/formulas-flow.cpp
        src/ai/formula/formulas-fuel.cpp
        src/ai/formula/formulas-heat.cpp
        src/ai/formula/formulas-hx.cpp
        src/ai/formula/formulas-loss.cpp
        src/ai/formula/formulas-mix.cpp
        src/ai/formula/formulas-props.cpp
        src/ai/formula/formulas-safety.cpp
        src/ai/formula/formulas-schema.cpp
        src/ai/formula/formulas.cpp

        src/ai/reference/reference-cards.cpp
        src/ai/reference/reference.cpp
        src/ai/reference/water-chapter.cpp

        src/ai/tools/water-process.cpp
        src/ai/tools/water-schema.cpp
        src/ai/tools/water-state.cpp
        src/ai/tools/water-tools.cpp

        src/ai/exam/ai-exam.cpp
        src/ai/exam/exam-items.cpp
        src/ai/exam/exam-numbers.cpp
        src/ai/exam/exam-score.cpp
        src/ai/exam/explain-smoke.cpp
        src/ai/exam/trace-cases-state.cpp
        src/ai/exam/trace-cases-study.cpp
        src/ai/exam/trace-export.cpp
        src/ai/exam/trace-render.cpp

        src/ai/math/math-draw.cpp
        src/ai/math/math-parse.cpp

        data/icons/undine.qrc
)

