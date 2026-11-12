// Created by Vadim on 19.10.2026.
#pragma once

#include <QString>

namespace explain {
[[nodiscard]] QString lookup_text(const QString& query, const QString& prefer_id = {});
}
