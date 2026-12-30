#pragma once

namespace tagAction {
// 1aad9000.pso 的交互配置：INPUT_TAG_TARGET 对应原生标记输入。
constexpr U INPUT_TAG = 0x953B1C10;
constexpr Cell DOWN = 0xE224B6D0A7FBE8EF, HELD = 0x6A8DA5B50C5DE432, UP = 0x62C7BE19AF06BFDA;

inline bool controls{}, priorHeld{};

inline void install() {
    controls = nativeExists(DOWN) && nativeExists(HELD) && nativeExists(UP);
}

inline void reset() {
    priorHeld = false;
}

// 仅用原生标记动作的上升沿触发联动。
inline bool poll() {
    if (!controls) return false;
    const auto read = [](Cell id) { return U(headlights::call(id, {0, INPUT_TAG})[0]) != 0; };
    const bool down = read(DOWN), held = read(HELD), up = read(UP);
    const bool edge = (down || held) && !priorHeld;
    priorHeld = held || (down && !up);
    return edge;
}
}
