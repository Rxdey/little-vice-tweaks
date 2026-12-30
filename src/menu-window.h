#pragma once
#include <Windows.h>

namespace menuInput {
// 仅发布值，驻留的窗口回调不持有本次加载的设置或回调地址。
struct MenuFilter {
    bool active{},capture{};
    WORD shortcut{};

    constexpr bool captures(int key,WORD modifiers) const {
        if (!active || (key|modifiers)==shortcut) return false;
        if ((modifiers&0x400) && (key==VK_ESCAPE || key==VK_RETURN || key==VK_F4)) return false;
        if (key==VK_ESCAPE || key==VK_BACK || key==VK_RETURN || (key>=VK_LEFT && key<=VK_DOWN)) return true;
        // 改键时保留修饰键和系统快捷键的真实状态。
        if (!capture) return false;
        return (key>='A' && key<='Z') || (key>='0' && key<='9') ||
               (key>=VK_F1 && key<=VK_F12);
    }
};
void updateMenuWindow(HWND window,MenuFilter filter);
}
