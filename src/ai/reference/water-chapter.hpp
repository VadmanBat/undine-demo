#pragma once
// Created by Vadim on 19.10.2026.

#include <QString>

namespace explain {
enum class Profile { Solver, Tutor };

[[nodiscard]] QString system_text();
[[nodiscard]] QString system_text(Profile profile);
}
