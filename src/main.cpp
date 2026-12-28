#include "vicehook-api.h"
#include <atomic>
#include <algorithm>
#include <cstdio>
#include <cstdarg>
#include <iterator>
#include <cmath>
#include <cwctype>

#include "runtime/host.h"
#include "runtime/input-block.h"
#include "menu.h"
#include "game-menu.h"
#include "meditation/feature.h"
#include "ride-input.h"
#include "ride-hud.h"
#include "ride-pad.h"
#include "ride-probe.h"
#include "mirror-probe.h"
#include "tag-probe.h"

namespace {
HMODULE pluginModule{};
bool ready{}, finishKey{};

bool down(int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; }

void keyboard(DWORD key, WORD, BYTE, BOOL, BOOL alt, BOOL repeat, BOOL up) {
    if (key == VK_RIGHT && !repeat && !up && tagProbe::active.load()) tagProbe::keyTap = true;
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
        runtime::armInputBlock();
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
    const bool connected = getPadState(&pad) != FALSE;
    const auto now = GetTickCount64();
    tagProbe::step(now, connected, pad.buttons, menu::open || menu::swallowFrame || menu::guard.closing,
        (connected && pad.leftTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD) || down(VK_RBUTTON),
        settings::current.tagEnabled);
    mirror::step(now,pad.buttons,menu::open || ((mirror::active || mirror::shopStarted || mirror::liveSalon.busy()) && gameMenu::active()));
    rideProbe::step(now, pad);
    const bool held = down(VK_ESCAPE) || menu::navigationHeld(pad.buttons);
    if (menu::guard.block(now, menu::open || menu::swallowFrame, held)) {
        runtime::blockGameInput(3);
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
    logLine(runtime::bridge ? "[LVT] VISE bridge + native hooks" : "[LVT] ViceHook");
    // VISE 无法为自定义哈希提供文字，菜单条目改用游戏自带标签哈希。
    mirror::nativeLabels=runtime::bridge;
    if (runtime::bridge) {
        story::initialize();
        runtime::inputBlock::enabled=true;
        const int hooked=runtime::inputBlock::install();
        logLine(hooked ? "[LVT] VISE keyboard block patched (single-pass)" : "[LVT] VISE keyboard block unavailable");
    }
    if (!settings::load(pluginModule)) {
        logLine("[LittleViceTweaks] Cannot initialize LittleViceTweaks/settings.ini");
        showNotification(ui::text("无法读取或创建配置，请检查写入权限", "Cannot access settings. Check file permissions."));
    }
    const bool supported = meditation::initialize();
    if (runtime::bridge && supported) logLine("[LVT] Meditation watches registered: 2/2");
    if (headlights::available()) lightStage::install(pluginModule);
    rideProbe::install(pluginModule);
    mirror::start(pluginModule);
    if (!supported) {
        logLine("[LittleViceTweaks] Meditation unavailable: unsupported build or missing native");
        showNotification(ui::text("快速冥想不可用，请检查游戏版本和插件框架", "Quick Meditation unavailable. Check game and mod loader versions."));
    }
    ready = true;
    const auto tip = ui::text("Little Vice Tweaks  ·  设置  ", "Little Vice Tweaks  ·  Settings  ") + settings::label(settings::current.menu);
    showNotification(tip.c_str());
    for (;;) {
        tick(supported);
        runtime::inputBlock::endTick();
        scriptWait(0);
    }
}
void startPlugin() {
    scriptRegister(pluginModule, run);
    keyboardHandlerRegister(keyboard);
}

void stopPlugin() {
    ready=false;
    keyboardHandlerUnregister(keyboard);
    scriptUnregister(pluginModule);
}
}

// ViceHook 也识别此入口，原版路径已由 DllMain 注册，不能再次启动业务脚本。
VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    // VISE 传入零初始化的 info，size/ABI 是插件写回的输出字段；ViceHook 会预填，两种都要接受。
    if (!vise_host_compatible(host)) return VISE_ERR_ABI_MISMATCH;
    if (!info) return VISE_ERR_INVALID_ARG;
    static constexpr char TITLE[]="LittleViceTweaks";
    *info={sizeof(*info),VISE_ABI_MAJOR,VISE_ABI_MINOR,{TITLE,sizeof(TITLE)-1},{"1.0.0",5},{}};
    if (!runtime::bridge) return VISE_OK;
    if (runtime::host) return VISE_ERR_ALREADY_REGISTERED;

    // VISE 在释放原生插件之后才清理兼容层的 Native 监听和卸载回调。
    // 保持回调代码有效，双接口模式仅支持重启游戏更新。
    HMODULE retained{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<LPCWSTR>(pluginModule),&retained)) {
        logLine("[LVT] Cannot retain bridge callbacks");
        return VISE_ERR_UNAVAILABLE;
    }
    runtime::host=host;
    startPlugin();
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host) {
    if (runtime::bridge && runtime::host==host) {
        stopPlugin();
        runtime::host=nullptr;
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        pluginModule=module;
        runtime::bridge=runtime::hasBridge();
        if (!runtime::bridge) startPlugin();
    } else if (reason == DLL_PROCESS_DETACH && !reserved && !runtime::bridge) {
        stopPlugin();
    }
    return TRUE;
}
