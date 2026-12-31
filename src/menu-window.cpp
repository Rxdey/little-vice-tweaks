#include "menu-window.h"
#include "vicehook-api.h"

#include <CommCtrl.h>
#include <Psapi.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <bitset>
#include <cstdio>
#include <new>

namespace menuInput {
namespace {

constexpr ULONGLONG LEASE_MS = 1000;
std::atomic<HWND> target{}, installed{};
std::atomic<MenuFilter> policy{};
std::atomic<ULONGLONG> expires{};
std::atomic<bool> resident{};
using HeldKeys = std::bitset<256>;

WORD modifiers(LPARAM flags) {
    return static_cast<WORD>(((GetKeyState(VK_SHIFT) & 0x8000) ? 0x200 : 0) |
        ((GetKeyState(VK_CONTROL) & 0x8000) ? 0x100 : 0) | ((flags & (1L << 29)) ? 0x400 : 0));
}

// 首次按下决定这一整次按键的归属。窗口先收到的按下，松开也必须还给窗口。
bool consume(HeldKeys& held, UINT message, WPARAM vk, LPARAM flags, MenuFilter filter) {
    if (vk >= held.size()) return false;
    if (message == WM_KEYUP || message == WM_SYSKEYUP) {
        const bool owned = held[vk];
        held.reset(vk);
        return owned;
    }
    if (message != WM_KEYDOWN && message != WM_SYSKEYDOWN) return false;
    if (!(flags & (1L << 30))) {
        const bool system = message == WM_SYSKEYDOWN && (vk == VK_RETURN || vk == VK_ESCAPE);
        held[vk] = !system && filter.captures(static_cast<int>(vk), modifiers(flags));
    }
    return held[vk];
}

LRESULT CALLBACK menuProc(HWND window, UINT message, WPARAM key, LPARAM flags, UINT_PTR id, DWORD_PTR data) {
    auto* held = reinterpret_cast<HeldKeys*>(data);
    const bool currentTarget = window == target.load();
    // 正常关闭后不再接管新按键；已经按住的键即使长按超过一秒，也要等松开。
    const bool expired = currentTarget && GetTickCount64() >= expires.load();
    const bool active = !expired && currentTarget;
    const bool lost = message == WM_KILLFOCUS || (message == WM_ACTIVATEAPP && !key);
    if (lost || expired) held->reset();
    const bool eat = consume(*held, message, key, flags, active ? policy.load() : MenuFilter{});
    if (message == WM_NCDESTROY || lost || (!active && held->none())) {
        if (RemoveWindowSubclass(window, menuProc, id)) {
            HWND current = window;
            installed.compare_exchange_strong(current, nullptr);
            delete held;
        } else {
            logLine("[LVT] Menu window filter removal failed");
        }
    }
    if (eat) return 0;
    return DefSubclassProc(window, message, key, flags);
}

void reportFailure(const char* stage,DWORD error) {
    char text[128]{};
    std::snprintf(text,sizeof text,"[LVT] Menu window filter %s failed, error=%lu",stage,error);
    logLine(text);
}

void attach(HWND window) {
    const auto id = reinterpret_cast<UINT_PTR>(&menuProc);
    DWORD_PTR existing{};
    if (!GetWindowSubclass(window, menuProc, id, &existing)) {
        auto* held = new (std::nothrow) HeldKeys{};
        if (!held || !SetWindowSubclass(window, menuProc, id, reinterpret_cast<DWORD_PTR>(held))) {
            reportFailure("subclass",held ? GetLastError() : ERROR_OUTOFMEMORY);
            delete held;
            return;
        }
    }
    installed = window;
}

// 目标线程可能正等脚本帧结束。只异步唤醒它，绝不在脚本中等待窗口响应。
HHOOK pending{};
ULONGLONG started{};
std::atomic<bool> waiting{};
void cancelInstall() {
    waiting=false;
    if (pending && !UnhookWindowsHookEx(pending)) reportFailure("unhook",GetLastError());
    pending=nullptr;
}

LRESULT CALLBACK installOnWindowThread(int code, WPARAM w, LPARAM l) {
    if (code == HC_ACTION && waiting && GetTickCount64()<expires.load()) {
        const auto window=target.load();
        if (window && installed.load()!=window &&
            GetWindowThreadProcessId(window,nullptr)==GetCurrentThreadId() && waiting.exchange(false))
            attach(window);
    }
    return CallNextHookEx(nullptr, code, w, l);
}

bool install(HWND window) {
    DWORD process{};
    const DWORD thread = GetWindowThreadProcessId(window, &process);
    if (!thread || process != GetCurrentProcessId()) {
        reportFailure("target",thread ? ERROR_INVALID_WINDOW_HANDLE : GetLastError());
        return false;
    }
    if (thread == GetCurrentThreadId()) {
        attach(window);
    } else {
        pending=SetWindowsHookExW(WH_GETMESSAGE,installOnWindowThread,nullptr,thread);
        if (!pending) {
            reportFailure("thread hook",GetLastError());
            return false;
        }
        started=GetTickCount64();
        waiting=true;
        if (PostMessageW(window,WM_NULL,0,0)) return true;
        reportFailure("wake",GetLastError());
        cancelInstall();
        return false;
    }
    return installed.load() == window;
}

// 热重载后只向首个驻留模块传值。窗口回调不引用任何可卸载模块的对象或函数。
using Publish = void (WINAPI*)(HWND, MenuFilter);
void WINAPI publish(HWND window, MenuFilter filter) {
    static ULONGLONG retry{};
    const auto now = GetTickCount64();
    if (!window && !target.load()) return;
    policy = filter;
    if (window) expires = now + LEASE_MS;
    const auto previous = target.exchange(window);
    if (previous != window) {
        cancelInstall();
        retry=0;
    }
    if (previous && previous != window) {
        if (IsWindow(previous) && !PostMessageW(previous, WM_NULL, 0, 0))
            logLine("[LVT] Menu window cleanup request failed");
    }
    if (!window) return;
    if (installed.load()==window) {
        if (pending) {
            cancelInstall();
            logLine("[LVT] Menu window filter attached");
        }
        return;
    }
    if (pending) {
        if (now-started<LEASE_MS) return;
        const bool timedOut=waiting.load();
        cancelInstall();
        if (timedOut) reportFailure("message pump",ERROR_TIMEOUT);
        retry=now+3000;
    }
    if (now < retry) return;
    if (!install(window)) {
        retry = now + 3000;
        logLine("[LVT] Menu window filter unavailable, retrying with ViceHook controls");
    }
}

} // namespace

extern "C" __declspec(dllexport) Publish WINAPI lvtMenuFilterV2() {
    return resident.load() ? publish : nullptr;
}

namespace {
Publish findPublisher() {
    std::array<HMODULE, 1024> modules{};
    DWORD bytes{};
    if (!EnumProcessModules(GetCurrentProcess(), modules.data(), sizeof(modules), &bytes)) {
        logLine("[LVT] Cannot locate resident menu filter");
        return nullptr;
    }
    const auto count = std::min<std::size_t>(modules.size(), bytes / sizeof(HMODULE));
    for (std::size_t i = 0; i < count; ++i) {
        const auto lookup = reinterpret_cast<decltype(&lvtMenuFilterV2)>(
            GetProcAddress(modules[i], "lvtMenuFilterV2"));
        if (lookup) {
            if (const auto existing = lookup()) return existing;
        }
    }
    HMODULE self{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                             reinterpret_cast<LPCWSTR>(&resident), &self)) {
        logLine("[LVT] Cannot retain menu filter module");
        return nullptr;
    }
    resident = true;
    return publish;
}
}

void updateMenuWindow(HWND window, MenuFilter filter) {
    static const auto send = findPublisher();
    if (!send) return;
    if (window) {
        // 部分启动器把键盘焦点交给渲染子窗口。排除独立对话框及其他进程。
        GUITHREADINFO info{sizeof(GUITHREADINFO)};
        if (GetGUIThreadInfo(GetWindowThreadProcessId(window, nullptr), &info) &&
            info.hwndFocus && IsChild(window, info.hwndFocus)) window = info.hwndFocus;
    }
    send(window, filter);
}

}
