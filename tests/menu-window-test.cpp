#include "menu-window.h"
#include <CommCtrl.h>
#include <future>
#include <iostream>
#include <stdexcept>
#include <thread>

using namespace menuInput;

extern "C" {
void (*__imp_logLine)(const char*) = +[](const char* line) { std::cout << line << '\n'; };
}

namespace {
constexpr LRESULT GAME = 17;
constexpr LPARAM REPEAT = 1L << 30;
constexpr MenuFilter MENU{true, false, 0x100 | '8'};
constexpr MenuFilter EDIT{true, true, 0x100 | '8'};
static_assert(!EDIT.captures('8', 0x100) && EDIT.captures('8', 0x200));
static_assert(!EDIT.captures(VK_F4,0x400) && !MENU.captures('R',0) && !MENU.captures('X',0));

void check(bool ok, const char* what) {
    if (!ok) throw std::runtime_error(what);
}

// 前后各放一个转发层。返回值可以区分消息到达了哪些层。
LRESULT CALLBACK other(HWND window, UINT message, WPARAM key, LPARAM flags, UINT_PTR, DWORD_PTR weight) {
    const auto result = DefSubclassProc(window, message, key, flags);
    if (message == WM_KEYDOWN || message == WM_KEYUP || message == WM_SYSKEYDOWN || message == WM_SYSKEYUP)
        return result + static_cast<LRESULT>(weight);
    return result;
}

LRESULT CALLBACK game(HWND window, UINT message, WPARAM key, LPARAM flags) {
    switch (message) {
    case WM_KEYDOWN: case WM_KEYUP: case WM_SYSKEYDOWN: case WM_SYSKEYUP: return GAME;
    case WM_APP: return SetWindowSubclass(window, other, 2, 100);
    case WM_APP+1: return SetEvent(reinterpret_cast<HANDLE>(key));
    case WM_APP+2:
        SetEvent(reinterpret_cast<HANDLE>(key));
        Sleep(150);
        return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    default: return DefWindowProcW(window, message, key, flags);
    }
}

void runWindow(std::promise<HWND> startup) {
    WNDCLASSW wc{};
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpfnWndProc = game;
    wc.lpszClassName = L"LvtInputTest";
    HWND window = RegisterClassW(&wc) ? CreateWindowW(wc.lpszClassName, L"", 0,
        0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr) : nullptr;
    if (!window || !SetWindowSubclass(window, other, 1, 10)) {
        startup.set_value(nullptr);
        return;
    }
    startup.set_value(window);
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) DispatchMessageW(&message);
}

void waitForMessage(HWND window,UINT message) {
    const auto done=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    check(done!=nullptr,"Cannot create test event");
    const bool ok=PostMessageW(window,message,reinterpret_cast<WPARAM>(done),0) &&
        WaitForSingleObject(done,2000)==WAIT_OBJECT_0;
    CloseHandle(done);
    check(ok,"Window did not process test message");
}

void verify(HWND window) {
    const auto send = [window](UINT message, int key, LPARAM flags = 0) {
        return SendMessageW(window, message, key, flags);
    };
    check(send(WM_KEYDOWN, VK_UP) == GAME + 10, "Closed menu");
    // 模拟游戏窗口线程被上一帧占用，超过旧版同步挂接的 75 ms。
    waitForMessage(window,WM_APP+2);
    updateMenuWindow(window, MENU);
    waitForMessage(window,WM_APP+1);
    updateMenuWindow(window, MENU);
    check(send(WM_KEYDOWN, VK_UP, REPEAT) == GAME + 10 && send(WM_KEYUP, VK_UP) == GAME + 10,
          "Opening menu stole an existing press");
    check(send(WM_APP, 0), "Second subclass");
    for (const int key : {VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN, VK_RETURN, VK_ESCAPE, VK_BACK}) {
        check(send(WM_KEYDOWN, key) == 100 && send(WM_KEYDOWN, key, REPEAT) == 100 &&
              send(WM_KEYUP, key) == 100, "Menu press reached game or bypassed another plugin");
    }
    check(send(WM_KEYDOWN, 'W') == GAME + 110 && send(WM_KEYUP, 'W') == GAME + 110, "Movement blocked");
    check(send(WM_SYSKEYDOWN, VK_RETURN) == GAME + 110 && send(WM_SYSKEYUP, VK_RETURN) == GAME + 110,
          "System shortcut blocked");
    updateMenuWindow(window, EDIT);
    check(send(WM_KEYDOWN, 'W') == 100, "Typing leaked");
    updateMenuWindow(window, MENU);
    check(send(WM_KEYUP, 'W') == 100, "Page switch lost release");
    check(send(WM_KEYDOWN, VK_BACK) == 100, "Backspace leaked");
    updateMenuWindow(nullptr, {});
    check(send(WM_KEYDOWN, VK_BACK, REPEAT) == 100 && send(WM_KEYUP, VK_BACK) == 100,
          "Closing press leaked");
    check(send(WM_KEYDOWN, VK_BACK) == GAME + 110 && send(WM_KEYUP, VK_BACK) == GAME + 110,
          "Next press swallowed or other subclass lost");
    updateMenuWindow(window, MENU);
    waitForMessage(window,WM_APP+1);
    updateMenuWindow(window, MENU);
    check(send(WM_KEYDOWN, VK_LEFT) == 0, "Reattach");
    send(WM_KILLFOCUS, 0);
    check(send(WM_KEYUP, VK_LEFT) == GAME + 110, "Focus loss retained input");
    updateMenuWindow(window, MENU);
    waitForMessage(window,WM_APP+1);
    updateMenuWindow(window, MENU);
    check(send(WM_KEYDOWN, VK_RETURN) == 0, "Focus recovery");
    Sleep(1100);
    check(send(WM_KEYDOWN, VK_RETURN) == GAME + 110, "Stale script retained input");
    // 取消尚未消费的挂接请求，模拟重载时先释放菜单再销毁宿主窗口。
    waitForMessage(window,WM_APP+2);
    updateMenuWindow(window, MENU);
    updateMenuWindow(nullptr, {});
    waitForMessage(window,WM_APP+1);
    check(send(WM_KEYDOWN,VK_DOWN)==GAME+110, "Cancelled hook retained Down");
    updateMenuWindow(window,MENU);
    waitForMessage(window,WM_APP+1);
    updateMenuWindow(window,MENU);
    check(send(WM_KEYDOWN,VK_DOWN)==0 && send(WM_KEYUP,VK_DOWN)==0,"Down leaked after reload");
    updateMenuWindow(nullptr,{});
}

}

int main() {
    std::promise<HWND> startup;
    auto ready = startup.get_future();
    std::jthread thread(runWindow, std::move(startup));
    const HWND window = ready.get();
    try {
        check(window != nullptr, "Cannot create message window");
        verify(window);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        if (window) PostMessageW(window, WM_CLOSE, 0, 0);
        return 1;
    }
    PostMessageW(window, WM_CLOSE, 0, 0);
    thread.join();
    updateMenuWindow(nullptr, {});
    std::cout << "Verified threaded menu filter, subclass chain, repeat, release, focus and expiry.\n";
}
