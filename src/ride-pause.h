#pragma once

namespace pauseMonitor {
using meditation::copyField;
using meditation::Device;
using CameraFn = Cell (*)(Cell);
CameraFn original{};
HMODULE owner{};
Cell base{};
std::atomic<Cell> visibleAt{}, pending{}, destination{};
std::atomic<bool> stopping{}, running{}, english{};
std::atomic<bool> blocked{};
std::atomic<bool> enabled{};
std::atomic<Device> device{Device::Keyboard};

bool foreground(HWND window) {
    DWORD pid{};
    return window && GetWindowThreadProcessId(window,&pid) && pid == GetCurrentProcessId();
}

// 1.0.2.1 MAP::IS_WAYPOINT_ACTIVE 和 _GET_WAYPOINT_COORDS 共用的管理器。
// 只有备用标志、没有实际导航对象时，坐标函数返回零，不能叫车。
Cell waypoint() {
    Cell manager{}, pin{}, data{};
    if (!copyField(base+0x074FC268,manager) || !copyField(manager+8,pin) ||
        !copyField(pin+0xB0,data) || data<65536 || data>=meditation::MAX_ADDRESS) return 0;
    return pin;
}

// 与 Vodka 地图输入的 widget_visible 和视口条件一致。只在地图相机更新时检查。
bool visible(Cell cam) {
    U flags{};
    BYTE shown{}, active{}, pause{};
    Cell viewport{};
    return cam && copyField(base+gameMenu::FLAGS[3],pause) && pause &&
        copyField(cam+0x148,flags) && !(flags & 0x400) &&
        copyField(cam+0x153,shown) && shown==1 && copyField(cam+0x155,active) && active==1 &&
        copyField(cam+0x1C0,viewport) && viewport>=65536 && viewport<meditation::MAX_ADDRESS;
}

bool mapOpen(Cell now) {
    const Cell seen = visibleAt.load();
    BYTE paused{};
    return enabled && !stopping && seen && (now <= seen || now-seen <= 180) &&
        copyField(base+gameMenu::FLAGS[3],paused) && paused;
}

bool escape(bool up) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wScan = 1;
    input.ki.dwFlags = KEYEVENTF_SCANCODE | (up ? KEYEVENTF_KEYUP : 0);
    return SendInput(1,&input,sizeof input)==1;
}

void request(HWND game, Cell pin) {
    const Cell now = GetTickCount64();
    if (game!=GetForegroundWindow() || !foreground(game) || !mapOpen(now) ||
        blocked || !pin || pin!=waypoint() || pending || meditation::down(VK_MENU) || meditation::down(VK_ESCAPE)) return;
    destination = pin;
    pending = now;
    if (!escape(false)) {
        pending = 0;
        trace(now,"Esc down failed error=%lu",GetLastError());
        return;
    }
    Sleep(90);
    if (!escape(true)) trace(now,"Esc up failed error=%lu",GetLastError());
    trace(now,"map ride requested");
}

// 暂停时脚本线程停帧。每次打开地图只读一次 GET_ACTUAL_SCREEN_RESOLUTION 的宽高字段。
SIZE gameOutput() {
    constexpr BYTE ACCESSOR[]{0x8B,0x05,0xFE,0xBB,0x3D,0x03,0x89,0x01,
        0x8B,0x05,0xFA,0xBB,0x3D,0x03,0x89,0x02,0xC3};
    BYTE bytes[sizeof ACCESSOR]{};
    SIZE output{};
    if (copyField(base+0x5EFBD20,bytes) && !std::memcmp(bytes,ACCESSOR,sizeof ACCESSOR) &&
        copyField(base+0x92D7924,output) && output.cx>=320 && output.cx<=32768 &&
        output.cy>=240 && output.cy<=16384 && output.cx>=output.cy) return output;
    trace(GetTickCount64(),"game resolution unavailable, using client size");
    return {};
}

void runPrompt() {
    const HWND game = GetForegroundWindow();
    if (!foreground(game)) return;
    rideHud::Prompt prompt;
    if (!prompt.create()) {
        stopping = true;
        trace(GetTickCount64(),"map overlay unavailable error=%lu",GetLastError());
        return;
    }
    const SIZE output = gameOutput();
    ridePad::Reader pads;
    rideInput::MapHold hold{};
    POINT last{};
    GetCursorPos(&last);
    Cell previous = ~Cell{};
    while (mapOpen(GetTickCount64()) && game==GetForegroundWindow() && !pending) {
        const Cell now = GetTickCount64();
        const auto pad = pads.poll(now);
        const bool key = meditation::down('T');
        POINT cursor{};
        GetCursorPos(&cursor);
        if (pad.active) device = pad.kind;
        else if (key || cursor.x!=last.x || cursor.y!=last.y || meditation::down(VK_LBUTTON))
            device = Device::Keyboard;
        last = cursor;
        const bool cancel = pad.cancel || meditation::down(VK_ESCAPE) || meditation::down(VK_MENU) ||
            meditation::down(VK_CONTROL) || meditation::down(VK_SHIFT) || meditation::down(VK_LBUTTON) ||
            meditation::down(VK_RBUTTON);
        const Cell pin = waypoint();
        if (previous != pin) {
            trace(now,"map visible waypoint=%d blocked=%d output=%ldx%ld",pin!=0,int(blocked.load()),output.cx,output.cy);
            previous = pin;
        }
        const auto source = key ? Device::Keyboard : device.load();
        const bool available = pin && !blocked;
        const bool done = hold.update(now,pin,source,key,pad.pressed,cancel || !available);
        if (!prompt.draw(game,source,hold.input.progress,available,english,output)) {
            stopping = true;
            trace(now,"map draw failed error=%lu",GetLastError());
            break;
        }
        if (done) {
            request(game,pin);
            break;
        }
        Sleep(16);
    }
}

void CALLBACK worker(PTP_CALLBACK_INSTANCE,void*) {
    const auto dpi = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    runPrompt();
    if (dpi) SetThreadDpiAwarenessContext(dpi);
    running = false;
}

Cell camera(Cell holder) {
    const Cell cam = original(holder);
    if (!enabled || stopping || !visible(cam)) return cam;
    if (const Cell sent = pending.load()) {
        if (!rideInput::timely(GetTickCount64(),sent)) {
            Cell expired = sent;
            if (pending.compare_exchange_strong(expired,0))
                trace(GetTickCount64(),"return timed out, request discarded");
        }
        return cam;
    }
    visibleAt = GetTickCount64();
    if (running || !foreground(GetForegroundWindow()) || running.exchange(true)) return cam;
    // 回调持有模块引用，热重载不等待窗口线程。
    TP_CALLBACK_ENVIRON env{};
    InitializeThreadpoolEnvironment(&env);
    SetThreadpoolCallbackLibrary(&env,owner);
    if (!TrySubmitThreadpoolCallback(worker,nullptr,&env)) {
        stopping = true;
        trace(GetTickCount64(),"map worker failed error=%lu",GetLastError());
    }
    DestroyThreadpoolEnvironment(&env);
    return cam;
}

void unload() {
    stopping = true;
    pending = 0;
}

bool install(HMODULE module) {
    owner = module;
    base = reinterpret_cast<Cell>(getGameBase());
    constexpr BYTE CAMERA[]{0x56,0x57,0x48,0x83,0xEC,0x28,0xE8,0x45,0x9C,0xFE,0x02};
    constexpr BYTE MANAGER[]{0x48,0x8B,0x05,0x01,0x1B,0x77,0x06,0xC3};
    constexpr BYTE ACTIVE_CHECK[]{0x48,0x83,0x79,0x08,0,0x0F,0x95,0xC0,0x0A,0x41,0x2E,0xC3};
    constexpr BYTE PIN_DATA[]{0x48,0x8B,0x91,0xB0,0,0,0,0x48,0x89,0xF1};
    BYTE bytes[sizeof ACTIVE_CHECK]{};
    if (!base || getGameVersion()!=1794606036 ||
        !copyField(base+0xD8A760,bytes) || std::memcmp(bytes,MANAGER,sizeof MANAGER) ||
        !copyField(base+0x22ADAC9,bytes) || std::memcmp(bytes,PIN_DATA,sizeof PIN_DATA) ||
        !copyField(base+0xD8A770,bytes) || std::memcmp(bytes,ACTIVE_CHECK,sizeof ACTIVE_CHECK)) return false;
    unloadHandlerRegister(module,unload);
    return runtime::installHook(module,reinterpret_cast<void*>(base+0x2324020),reinterpret_cast<void*>(camera),
        reinterpret_cast<void**>(&original),CAMERA,sizeof CAMERA)>0;
}
}
