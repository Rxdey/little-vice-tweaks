#pragma once
#include <Xinput.h>
#include "menu-actions.h"

namespace menu {
struct InputGuard {
    Cell until{};
    bool closing{};

    // 关闭键松开后继续拦截短暂时间，避免游戏收到同一次返回操作。
    bool block(Cell now, bool active, bool held) {
        if (active) closing = true;
        if (!closing) return false;
        if (active || held) until = now + 150;
        else if (now >= until) closing = false;
        return closing;
    }
};
inline InputGuard guard;
inline bool usingPad{};

inline bool navigationHeld(WORD buttons) {
    constexpr WORD KEYS = XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_B | DPAD;
    return (buttons & KEYS) != 0;
}

inline unsigned navigation(unsigned key) {
    switch (key) {
    case VK_GAMEPAD_DPAD_UP: return VK_UP;
    case VK_GAMEPAD_DPAD_DOWN: return VK_DOWN;
    case VK_GAMEPAD_DPAD_LEFT: return VK_LEFT;
    case VK_GAMEPAD_DPAD_RIGHT: return VK_RIGHT;
    case VK_GAMEPAD_A: return VK_RETURN;
    case VK_GAMEPAD_B: return VK_ESCAPE;
    default: return 0;
    }
}
}
