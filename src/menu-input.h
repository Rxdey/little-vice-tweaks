#pragma once
#include <Xinput.h>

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

// 部分启动器仍会把方向键传给游戏。仅在菜单及松键缓冲期间按帧禁用电台动作。
constexpr Cell DISABLE_CONTROL_ACTION = 0xF863094301664992;
constexpr U RADIO_CONTROLS[]{
    0x22E0F7E7, 0x9785CE13, // INPUT_VEH_NEXT_RADIO / PREV_RADIO
    0xF7FA2DDC, 0x0A94C4FF, // INPUT_VEH_NEXT_RADIO_TRACK / PREV_RADIO_TRACK
    0xCD5E4FF4              // INPUT_VEH_RADIO_ON_OFF
};
inline void blockRadioActions() {
    static const bool supported = [] {
        if (getGameVersion() == 1794606036 && nativeExists(DISABLE_CONTROL_ACTION)) return true;
        logLine("[LittleViceTweaks] Radio control blocking unavailable");
        return false;
    }();
    if (!supported) return;
    for (U control : RADIO_CONTROLS) {
        nativeInit(DISABLE_CONTROL_ACTION);
        nativePush64(0);
        nativePush64(control);
        nativePush64(1);
        nativeCall();
    }
}

inline bool navigationHeld(WORD buttons) {
    constexpr WORD KEYS = XINPUT_GAMEPAD_B | XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_RIGHT;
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
