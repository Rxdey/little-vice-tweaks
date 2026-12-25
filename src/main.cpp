#include "vicehook-api.h"
#include <atomic>
#include <algorithm>
#include <cstdio>
#include <cstdarg>
#include <iterator>
#include <cmath>
#include <cwctype>

#include "menu.h"
#include "game-menu.h"
#include "meditation/feature.h"
#include "ride-input.h"
#include "ride-hud.h"
#include "ride-pad.h"
#include "ride-probe.h"
#include "mirror-probe.h"

namespace {
HMODULE pluginModule{};
bool ready{}, finishKey{};

bool down(int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; }

void keyboard(DWORD key, WORD, BYTE, BOOL, BOOL alt, BOOL repeat, BOOL up) {
    if (!ready || repeat || up || key >= 256 ||
        (key >= VK_SHIFT && key <= VK_MENU) || (key >= VK_LSHIFT && key <= VK_RMENU)) return;
    if (key >= VK_GAMEPAD_A && key <= VK_GAMEPAD_RIGHT_THUMBSTICK_LEFT) {
        if (menu::handle(key)) finishKey = false;
        return;
    }
    mirror::navigation(key);
    const unsigned combo = key | (down(VK_CONTROL) ? settings::CTRL : 0u) |
        (down(VK_SHIFT) ? settings::SHIFT : 0u) | (alt || down(VK_MENU) ? settings::ALT : 0u);
    if (menu::handle(combo)) {
        finishKey = false;
        return;
    }
    if (combo == (settings::ALT | '9')) {
        mirror::toggle = true;
        return;
    }
    if (combo == (settings::ALT | '7') || combo == (settings::ALT | '8')) {
        mirror::launchKey=key;
        return;
    }
    if (combo == settings::current.finish && settings::current.enabled) finishKey = true;
}

void tick(bool supported) {
    headlights::step();
    const bool pressed = finishKey;
    finishKey = false;
    // 游戏接管菜单后立即归还输入，返回游戏时不自动重开设置。
    if ((menu::open || menu::swallowFrame || menu::guard.closing) && gameMenu::active()) {
        menu::dismiss();
        meditation::hold = {};
        return;
    }
    VhPad pad{};
    getPadState(&pad);
    const auto now = GetTickCount64();
    mirror::step(now,pad.buttons,menu::open || ((mirror::active || mirror::shopStarted || mirror::liveSalon.busy()) && gameMenu::active()));
    rideProbe::step(now, pad);
    const bool held = down(VK_ESCAPE) || menu::navigationHeld(pad.buttons);
    if (menu::guard.block(now, menu::open || menu::swallowFrame, held)) {
        blockGameInput(3);
        menu::blockRadioActions();
        menu::swallowFrame = false;
        meditation::hold = {};
        RECT bounds{};
        DWORD process{};
        const auto window = GetForegroundWindow();
        if (!window || !GetWindowThreadProcessId(window, &process) || process != GetCurrentProcessId() ||
            !GetClientRect(window, &bounds) || bounds.right <= 0 || bounds.bottom <= 0) {
            menu::dismiss();
            return;
        }
        if (menu::open) menu::draw(bounds);
        return;
    }
    if (supported && settings::current.enabled) meditation::step(GetTickCount64(), pressed);
    else {
        meditation::hold = {};
        if (meditation::instance.revision) meditation::instance = {};
    }
}

void run() {
    if (!settings::load(pluginModule)) {
        logLine("[LittleViceTweaks] Cannot initialize LittleViceTweaks/settings.ini");
        showNotification(ui::text("无法读取或创建配置，请检查写入权限", "Cannot access settings. Check file permissions."));
    }
    const bool supported = meditation::initialize();
    if (headlights::available()) lightStage::install(pluginModule);
    rideProbe::install(pluginModule);
    mirror::start(pluginModule);
    if (!supported) {
        logLine("[LittleViceTweaks] Meditation unavailable: unsupported build or missing native");
        showNotification(ui::text("快速冥想不可用，请检查游戏版本和 ViceHook", "Quick Meditation unavailable. Check game and ViceHook versions."));
    }
    ready = true;
    const auto tip = ui::text("Little Vice Tweaks  ·  设置  ", "Little Vice Tweaks  ·  Settings  ") + settings::label(settings::current.menu);
    showNotification(tip.c_str());
    for (;;) {
        tick(supported);
        scriptWait(0);
    }
}
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        pluginModule = module;
        scriptRegister(module, run);
        keyboardHandlerRegister(keyboard);
    } else if (reason == DLL_PROCESS_DETACH && !reserved) {
        keyboardHandlerUnregister(keyboard);
        scriptUnregister(module);
    }
    return TRUE;
}
