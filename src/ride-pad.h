#pragma once
#include <Xinput.h>
#pragma comment(lib, "Xinput.lib")

namespace ridePad {
using meditation::Device;
struct State {
    bool pressed{}, cancel{}, active{};
    Device kind{Device::Xbox};
};

// 暂停时 ViceHook.getPadState 不能在工作线程调用。只读已连接的手柄，不打开或接管设备。
struct Reader {
    HMODULE sdl{GetModuleHandleW(L"SDL3.dll")};
    template<class T> T api(const char* name) const {
        return sdl ? std::bit_cast<T>(GetProcAddress(sdl,name)) : nullptr;
    }
    using Button = bool (*)(void*,int);
    using Axis = short (*)(void*,int);
    U* (*list)(int*) = api<U* (*)(int*)>("SDL_GetGamepads");
    void* (*get)(U) = api<void* (*)(U)>("SDL_GetGamepadFromID");
    void (*release)(void*) = api<void (*)(void*)>("SDL_free");
    int (*kind)(void*) = api<int (*)(void*)>("SDL_GetGamepadType");
    Button button = api<Button>("SDL_GetGamepadButton");
    Axis axis = api<Axis>("SDL_GetGamepadAxis");
    U ids[4]{}, count{}, mask{};
    Cell refresh{};

    State poll(Cell now) {
        State result{};
        if (now >= refresh) {
            refresh = now + 1500;
            count = mask = 0;
            if (list && get && release && button && kind && axis) {
                int n{};
                if (U* pads = list(&n)) {
                    for (int i=0; i<n && count<4; ++i) ids[count++] = pads[i];
                    release(pads);
                }
            }
            XINPUT_STATE state{};
            for (U i=0; i<4; ++i)
                if (XInputGetState(i,&state) == ERROR_SUCCESS) mask |= 1u << i;
        }
        for (U i=0; i<4; ++i) {
            XINPUT_STATE state{};
            if (!(mask & (1u<<i)) || XInputGetState(i,&state) != ERROR_SUCCESS) continue;
            const auto& p = state.Gamepad;
            result.pressed |= (p.wButtons & XINPUT_GAMEPAD_Y) != 0;
            result.cancel |= (p.wButtons & (XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_B|XINPUT_GAMEPAD_X|XINPUT_GAMEPAD_START|XINPUT_GAMEPAD_BACK)) != 0;
            result.active |= p.wButtons || std::abs(p.sThumbLX)>10000 || std::abs(p.sThumbLY)>10000;
        }
        for (U i=0; i<count; ++i) {
            auto p = get(ids[i]);
            if (!p) continue;
            const bool y = button(p,3);
            const bool other = button(p,0) || button(p,1) || button(p,2) || button(p,4) || button(p,6);
            if (!(y || other || std::abs(axis(p,0))>10000 || std::abs(axis(p,1))>10000)) continue;
            const int model = kind(p);
            result.kind = model>=3 && model<=5 ? Device::PlayStation : Device::Xbox;
            result.pressed |= y;
            result.cancel |= other;
            result.active = true;
        }
        return result;
    }
};
}
