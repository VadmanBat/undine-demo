// Created by Vadim on 22.10.2026.
#pragma once

namespace explain::cards {
struct Card {
    const char* id;
    const char* title;
    const char* keys;
    const char* body;
    const char* cite;
    const char* next_tool;
};

[[nodiscard]] const Card* reference_cards(int& count);
}
