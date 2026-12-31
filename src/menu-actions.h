#pragma once
#include <array>
#include <string_view>
#include <Xinput.h>

namespace menu {
constexpr Cell DISABLE_CONTROL_ACTION=0xF863094301664992;
constexpr Cell ACTION_TAIL_MS=300;
// 游戏动作名使用小写 JOAAT。编译时计算，避免每帧查表或分配内存。
consteval std::uint32_t operator""_action(const char* name, std::size_t size) {
    std::uint32_t hash{};
    for (const char ch : std::string_view(name, size)) {
        hash += ch >= 'A' && ch <= 'Z' ? ch + 32 : ch;
        hash += hash << 10;
        hash ^= hash >> 6;
    }
    hash += hash << 3;
    hash ^= hash >> 11;
    return hash + (hash << 15);
}
static_assert("INPUT_VEH_NEXT_RADIO"_action == 0x22E0F7E7);

constexpr U PHONE="INPUT_PHONE"_action;
constexpr std::array ARROWS{
    "INPUT_VEH_NEXT_RADIO"_action, "INPUT_VEH_PREV_RADIO"_action, "INPUT_VEH_RADIO_ON_OFF"_action,
    "INPUT_VEH_NEXT_RADIO_TRACK"_action, "INPUT_VEH_PREV_RADIO_TRACK"_action,
    "INPUT_SCRIPT_PAD_UP"_action, "INPUT_SCRIPT_PAD_DOWN"_action, "INPUT_SCRIPT_PAD_LEFT"_action,
    "INPUT_SCRIPT_PAD_RIGHT"_action, "INPUT_FRONTEND_UP"_action, "INPUT_FRONTEND_DOWN"_action,
    "INPUT_FRONTEND_LEFT"_action, "INPUT_FRONTEND_RIGHT"_action, "INPUT_FRONTEND_NAV_UP"_action,
    "INPUT_FRONTEND_NAV_DOWN"_action, "INPUT_FRONTEND_NAV_LEFT"_action, "INPUT_FRONTEND_NAV_RIGHT"_action,
    "INPUT_GAME_MENU_UP"_action, "INPUT_GAME_MENU_DOWN"_action, "INPUT_GAME_MENU_LEFT"_action,
    "INPUT_GAME_MENU_RIGHT"_action
};
constexpr std::array ACCEPT{"INPUT_FRONTEND_ACCEPT"_action, "INPUT_GAME_MENU_ACCEPT"_action,
    "INPUT_SCRIPT_RDOWN"_action, "INPUT_CURSOR_ACCEPT"_action};
constexpr std::array CANCEL{"INPUT_FRONTEND_CANCEL"_action, "INPUT_GAME_MENU_CANCEL"_action,
    "INPUT_SCRIPT_RRIGHT"_action, "INPUT_CURSOR_CANCEL"_action, "INPUT_CELLPHONE_CANCEL"_action};
constexpr std::array PAUSE{"INPUT_FRONTEND_PAUSE"_action};

constexpr WORD DPAD=XINPUT_GAMEPAD_DPAD_UP|XINPUT_GAMEPAD_DPAD_DOWN|
    XINPUT_GAMEPAD_DPAD_LEFT|XINPUT_GAMEPAD_DPAD_RIGHT;
struct Actions {
    Cell arrows{},accept{},cancel{},pause{};
    WORD pending{};
    bool escape{};

    // 快速点按可能在两帧间已经松开，保留本帧每一种被菜单接收的操作。
    void note(WORD key) {
        if ((key>=VK_LEFT && key<=VK_DOWN) || (key>=VK_GAMEPAD_DPAD_UP && key<=VK_GAMEPAD_DPAD_RIGHT))
            pending|=DPAD;
        if (key==VK_RETURN || key==VK_GAMEPAD_A) pending|=XINPUT_GAMEPAD_A;
        if (key==VK_ESCAPE || key==VK_BACK || key==VK_GAMEPAD_B) pending|=XINPUT_GAMEPAD_B;
        if (key==VK_ESCAPE) escape=true;
    }
};
inline Actions actions{};

inline void disableAction(U control) {
    nativeInit(DISABLE_CONTROL_ACTION);
    nativePush64(0);
    nativePush64(control);
    nativePush64(FALSE);
    nativeCall();
}

inline void protect(const auto& controls,bool pressed,Cell& until,Cell now) {
    if (pressed) until=now+ACTION_TAIL_MS;
    if (now>=until) return;
    for (const U control:controls) disableAction(control);
}

inline void protectMenuActions(WORD buttons,Cell now,bool menuOpen) {
    static const bool supported=[] {
        if (getGameVersion()==1794606036 && nativeExists(DISABLE_CONTROL_ACTION)) return true;
        logLine("[LVT] Menu control blocking unavailable");
        return false;
    }();
    if (!supported) return;
    buttons|=actions.pending;
    protect(ARROWS,(buttons&DPAD)!=0,actions.arrows,now);
    // 手机可能在宿主报告方向键之前响应。菜单持有输入时提前屏蔽，收尾沿用方向键时限。
    if (menuOpen || now<actions.arrows) disableAction(PHONE);
    protect(ACCEPT,(buttons&XINPUT_GAMEPAD_A)!=0,actions.accept,now);
    protect(CANCEL,(buttons&XINPUT_GAMEPAD_B)!=0,actions.cancel,now);
    protect(PAUSE,actions.escape,actions.pause,now);
    actions.pending=0;
    actions.escape=false;
}
}
