#pragma once
#include "menu-window.h"

namespace menuInput {
constexpr U BLOCK_PAD_NAV=2;
struct Api {
    using Push=int (WINAPI*)(HMODULE,const char*,U);
    using Check=BOOL (WINAPI*)(int);
    using BlockKey=void (WINAPI*)(U);
    Push push{};
    Check pop{},top{},down{};
    BlockKey blockKey{};
};
inline Api api{};
inline int owner{};
inline bool published{};

inline void initialize() {
    if (runtime::bridge) return;
    const auto module=GetModuleHandleW(L"ViceHook.dll");
    if (!module) {
        logLine("[LVT] Menu input API unavailable");
        return;
    }
    api.push=reinterpret_cast<Api::Push>(GetProcAddress(module,"inputOwnerPush"));
    api.pop=reinterpret_cast<Api::Check>(GetProcAddress(module,"inputOwnerPop"));
    api.top=reinterpret_cast<Api::Check>(GetProcAddress(module,"inputOwnerIsTop"));
    api.down=reinterpret_cast<Api::Check>(GetProcAddress(module,"keyIsDown"));
    api.blockKey=reinterpret_cast<Api::BlockKey>(GetProcAddress(module,"blockGameKey"));
    if (!api.blockKey) logLine("[LVT] No blockGameKey, using menu input mask");
}
inline bool down(int key) {
    return api.down ? api.down(key)!=FALSE : (GetAsyncKeyState(key)&0x8000)!=0;
}
inline bool owns() {
    return !owner || !api.top || api.top(owner);
}
// 键盘回调早于菜单导航和配置写盘。只预拦截方向键，游戏 native 留给脚本帧。
inline void blockArrow(WORD key) {
    menu::actions.note(key);
    if (!runtime::bridge && api.blockKey) api.blockKey(key);
}
inline void detach() {
    if (published) updateMenuWindow(nullptr,{});
    published=false;
}
inline void release() {
    detach();
    if (owner && !api.pop(owner)) logLine("[LVT] Menu input already released");
    owner=0;
    menu::actions={};
}

// 其他菜单在栈顶时只暂停拦截，保留自身栈位，避免下一帧抢回输入。
inline bool claim(HMODULE module) {
    if (!owner && api.push && api.pop) {
        owner=api.push(module,"LittleViceTweaks menu",BLOCK_PAD_NAV);
        if (!owner) logLine("[LVT] Cannot claim menu input");
    }
    if (owns()) return true;
    detach();
    menu::actions={};
    return false;
}
inline void protect(HWND window,WORD buttons,Cell now) {
    constexpr int KEYS[]={VK_UP,VK_DOWN,VK_LEFT,VK_RIGHT,VK_RETURN,VK_ESCAPE,VK_BACK};
    const WORD mods=WORD((down(VK_CONTROL)?settings::CTRL:0u)|(down(VK_SHIFT)?settings::SHIFT:0u)|
                          (down(VK_MENU)?settings::ALT:0u));
    const MenuFilter filter{true,menu::mode==menu::Mode::Capture,WORD(settings::current.menu)};
    for (int key:KEYS) if (filter.captures(key,mods) && down(key)) menu::actions.note(WORD(key));
    menu::protectMenuActions(buttons,now,menu::open);
    // 关闭时让窗口层只收尾已按住的键。兼容层沿用原有按帧拦截。
    if (runtime::bridge || !api.blockKey) runtime::blockGameInput(3);
    if (runtime::bridge) return;
    if (!menu::open) {
        if (api.blockKey && (buttons&(menu::DPAD|XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_B)))
            runtime::blockGameInput(BLOCK_PAD_NAV);
        release();
        if (api.blockKey) menu::guard={};
        return;
    }
    updateMenuWindow(window,filter);
    published=true;
    if (!api.blockKey) return;
    runtime::blockGameInput(BLOCK_PAD_NAV);
    for (int key=VK_BACK;key<=VK_F12;++key)
        if (filter.captures(key,mods)) api.blockKey(U(key));
}
}
