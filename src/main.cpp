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
#include "menu-protection.h"
#include "game-menu.h"
#include "meditation/feature.h"
#include "ride-input.h"
#include "ride-hud.h"
#include "ride-pad.h"
#include "ride-probe.h"
#include "mirror-probe.h"
#include "tag-probe.h"
#include "random-event-probe.h"
#include "case-link.h"
#include "loot-probe.h"

namespace {
// 与 build.ps1 的打包版本保持一致。
#ifdef LVT_RANDOM_EVENT
constexpr char VERSION[] = "1.3.2-event-v4";
#else
constexpr char VERSION[] = "1.3.2";
#endif
HMODULE pluginModule{};
bool ready{}, finishKey{};

bool down(int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; }

void keyboard(DWORD key, WORD, BYTE, BOOL, BOOL alt, BOOL repeat, BOOL up) {
    if (!ready || repeat || up || key >= 256 ||
        (key >= VK_SHIFT && key <= VK_MENU) || (key >= VK_LSHIFT && key <= VK_RMENU)) return;
    if (menu::open && !menuInput::owns()) return;
    if (key >= VK_GAMEPAD_A && key <= VK_GAMEPAD_RIGHT_THUMBSTICK_LEFT) {
        if (menu::handle(key)) {
            menu::actions.note(WORD(key));
            finishKey=false;
        }
        return;
    }
    const unsigned combo = key | (menuInput::down(VK_CONTROL) ? settings::CTRL : 0u) |
        (menuInput::down(VK_SHIFT) ? settings::SHIFT : 0u) | (alt || menuInput::down(VK_MENU) ? settings::ALT : 0u);
    if (menu::open && (combo&settings::ALT) && (key==VK_RETURN || key==VK_ESCAPE || key==VK_F4)) return;
    if (menu::handle(combo)) {
        finishKey = false;
        menu::actions.note(WORD(key));
        runtime::armInputBlock();
        return;
    }
    if (key==VK_RIGHT && tagProbe::active.load()) tagProbe::keyTap=true;
    if (randomProbe::handleKey(combo)) return;
    if (combo == settings::current.finish && settings::current.enabled) finishKey = true;
}

void tick(bool supported) {
    const Cell tickStart=GetTickCount64();
    caseLink::step(tickStart);
    lootProbe::step(tickStart);
    headlights::step();
    const bool pressed = finishKey;
    finishKey = false;
    // 游戏接管菜单后立即归还输入，返回游戏时不自动重开设置。
    if ((menu::open || menu::swallowFrame || menu::guard.closing) && gameMenu::active()) {
        menu::dismiss();
        menuInput::release();
        meditation::hold = {};
        return;
    }
    VhPad pad{};
    const bool connected = getPadState(&pad) != FALSE;
    const auto now = GetTickCount64();
    if (settings::randomEventAlert) randomProbe::step(now);
    tagProbe::step(now, connected, pad.buttons, menu::open || menu::swallowFrame || menu::guard.closing,
        (connected && pad.leftTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD) || down(VK_RBUTTON),
        settings::current.tagEnabled);
    mirror::step(now,menu::open || ((mirror::shopStarted || mirror::liveSalon.busy()) && gameMenu::active()));
    rideProbe::step(now, pad);
    const bool held = menuInput::down(VK_ESCAPE) || menuInput::down(VK_BACK) || menu::navigationHeld(pad.buttons);
    if (menu::guard.block(now, menu::open || menu::swallowFrame, held)) {
        menu::swallowFrame = false;
        meditation::hold = {};
        RECT bounds{};
        DWORD process{};
        const auto window = GetForegroundWindow();
        if (!window || !GetWindowThreadProcessId(window, &process) || process != GetCurrentProcessId() ||
            !GetClientRect(window, &bounds) || bounds.right <= 0 || bounds.bottom <= 0) {
            menu::dismiss();
            menuInput::release();
            return;
        }
        if (menu::open) {
            if (!menuInput::claim(pluginModule)) return;
        } else if (!menuInput::owns()) {
            menuInput::release();
            return;
        }
        menuInput::protect(window,pad.buttons,now);
        if (menu::open) menu::draw(bounds);
        return;
    }
    if (menuInput::published || menuInput::owner || menu::actions.pending) menuInput::release();
    if (settings::randomEventAlert && (randomProbe::hud::expires || now < randomProbe::bannerUntil)
        && randomProbe::hud::visible(now, gameMenu::active())) {
        RECT bounds{};
        if (meditation::promptWindow(bounds))
            randomProbe::hud::draw(now, float(bounds.bottom)/float(bounds.right));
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
    menuInput::initialize();
    unloadHandlerRegister(pluginModule,menuInput::release);
    ready = true;
    // 启动只播报这一条就绪提示，其余启动状态写入日志。
    randomProbe::start(pluginModule);
    caseLink::install(pluginModule);
    unloadHandlerRegister(pluginModule, caseLink::unload);
    if (!lootProbe::install(pluginModule))
        showNotification(ui::text("珠宝拾取不可用，请检查日志","Jewelry pickup unavailable. Check logs."));
    else {
        char readyTip[96]{};
        std::snprintf(readyTip,sizeof readyTip,ui::text("LittleViceTweaks v%s 已加载","LittleViceTweaks v%s loaded"),VERSION);
        showNotification(readyTip);
    }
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
