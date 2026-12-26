#pragma once
#include <cstdio>
#include <string>

namespace tagAction {
// 1aad9000.pso 的交互配置：INPUT_TAG_TARGET 对应原生标记输入。
constexpr U INPUT_TAG = 0x953B1C10;
constexpr Cell DOWN = 0xE224B6D0A7FBE8EF, HELD = 0x6A8DA5B50C5DE432, UP = 0x62C7BE19AF06BFDA;

inline bool controls{}, priorHeld{};
inline U inputs{};

inline void install() {
    controls = nativeExists(DOWN) && nativeExists(HELD) && nativeExists(UP);
}

inline void reset() {
    priorHeld = false;
    inputs = 0;
}

// 直接读游戏动作；物理按键只作为独立的采样对照，不作为触发源。
inline bool poll(Cell now, bool physical, std::string& log) {
    if (!controls) return false;
    const auto read = [](Cell id) { return U(headlights::call(id, {0, INPUT_TAG})[0]) != 0; };
    const bool down = read(DOWN), held = read(HELD), up = read(UP);
    const bool edge = (down || held) && !priorHeld;
    if (edge) ++inputs;
    if (physical || down || up || held != priorHeld) {
        char line[128]{};
        std::snprintf(line, sizeof line, "%llu INPUT_TAG_TARGET id=%08X down=%d held=%d up=%d physical=%d\n",
            now, INPUT_TAG, int(down), int(held), int(up), int(physical));
        log += line;
    }
    priorHeld = held || (down && !up);
    return edge;
}
}
