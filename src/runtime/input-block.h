#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <Windows.h>

// VISE 兼容层的 blockGameInput 只在启动时替换一次主程序（vodka.exe）的键盘导入；
// VISE 环境里后加载的 Kerosene 会再次包住这些导入并直接读 user32，
// 导致设置菜单打开时方向键/回车仍传给游戏。这里在主程序导入表最外层再挂一层，
// 只在我们的 blockGameInput(键盘) 生效期间隐藏键盘状态，其余时间原样转交。
namespace runtime {
namespace inputBlock {
constexpr ULONGLONG LAPSE_MS = 500;
constexpr std::uint32_t KEYBOARD = 1u;

using AsyncFn = SHORT (WINAPI *)(int);
using KeyStateFn = SHORT (WINAPI *)(int);
using KeyboardStateFn = BOOL (WINAPI *)(PBYTE);
using RawDataFn = UINT (WINAPI *)(HRAWINPUT, UINT, LPVOID, PUINT, UINT);
using RawBufferFn = UINT (WINAPI *)(PRAWINPUT, PUINT, UINT);

inline bool enabled{};
inline bool armed{};
inline std::atomic<ULONGLONG> until{};
inline std::atomic<void*> originalAsync{};
inline std::atomic<void*> originalKey{};
inline std::atomic<void*> originalState{};
inline std::atomic<void*> originalRawData{};
inline std::atomic<void*> originalRawBuffer{};
inline std::atomic<void*> systemAsync{};
inline std::atomic<void*> systemKey{};
inline std::atomic<void*> systemState{};
inline std::atomic<void*> systemRawData{};
inline std::atomic<void*> systemRawBuffer{};
inline thread_local bool reenteredAsync{};
inline thread_local bool reenteredKey{};
inline thread_local bool reenteredState{};
inline thread_local bool reenteredRawData{};
inline thread_local bool reenteredRawBuffer{};

// 其他 Mod 可能在启动后再次包装同一批导入；运行时重复 patch 会把对方包住我们的
// Hook 当成原始函数保存，形成环。这里只在 install 时 patch 一次，并在同一 Hook
// 重入时直接转交 user32 的真实实现作为兜底。
struct HookScope {
    bool& reentered;
    bool first;
    explicit HookScope(bool& flag) : reentered(flag), first(!flag) {
        if (first) reentered = true;
    }
    ~HookScope() {
        if (first) reentered = false;
    }
};

inline bool active() {
    return enabled && GetTickCount64() < until.load(std::memory_order_acquire);
}

inline bool keyboardKey(int vk) {
    return vk >= VK_BACK && vk <= 254;
}

inline bool rawKeyboard(const RAWINPUT* raw, UINT bytes) {
    constexpr UINT need = static_cast<UINT>(offsetof(RAWINPUT, data) + sizeof(RAWKEYBOARD));
    return raw && bytes >= need && raw->header.dwType == RIM_TYPEKEYBOARD &&
        raw->header.dwSize >= need && raw->header.dwSize <= 65536u;
}

inline void maskRaw(RAWINPUT* raw, UINT bytes) {
    if (!rawKeyboard(raw, bytes)) return;
    auto& key = raw->data.keyboard;
    key.Flags = static_cast<USHORT>(key.Flags | RI_KEY_BREAK);
    const WORD vk = key.VKey;
    key.Message = (vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU) ? WM_SYSKEYUP : WM_KEYUP;
}

inline SHORT WINAPI asyncHook(int vk) {
    const HookScope scope{reenteredAsync};
    if (!scope.first) {
        const auto real = reinterpret_cast<AsyncFn>(systemAsync.load(std::memory_order_relaxed));
        return real ? real(vk) : 0;
    }
    if (active() && keyboardKey(vk)) return 0;
    const auto next = reinterpret_cast<AsyncFn>(originalAsync.load(std::memory_order_acquire));
    return next ? next(vk) : 0;
}

inline SHORT WINAPI keyHook(int vk) {
    const HookScope scope{reenteredKey};
    if (!scope.first) {
        const auto real = reinterpret_cast<KeyStateFn>(systemKey.load(std::memory_order_relaxed));
        return real ? real(vk) : 0;
    }
    if (active() && keyboardKey(vk)) return 0;
    const auto next = reinterpret_cast<KeyStateFn>(originalKey.load(std::memory_order_acquire));
    return next ? next(vk) : 0;
}

inline BOOL WINAPI stateHook(PBYTE state) {
    const HookScope scope{reenteredState};
    if (!scope.first) {
        const auto real = reinterpret_cast<KeyboardStateFn>(systemState.load(std::memory_order_relaxed));
        return real ? real(state) : FALSE;
    }
    const auto next = reinterpret_cast<KeyboardStateFn>(originalState.load(std::memory_order_acquire));
    const BOOL ok = next ? next(state) : FALSE;
    if (ok && state && active()) {
        for (int vk = VK_BACK; vk <= 254; ++vk)
            state[vk] = static_cast<BYTE>(state[vk] & ~0x80u);
    }
    return ok;
}

inline UINT WINAPI rawDataHook(HRAWINPUT input, UINT command, LPVOID data, PUINT size, UINT header) {
    const HookScope scope{reenteredRawData};
    if (!scope.first) {
        const auto real = reinterpret_cast<RawDataFn>(systemRawData.load(std::memory_order_relaxed));
        return real ? real(input, command, data, size, header) : static_cast<UINT>(-1);
    }
    const auto next = reinterpret_cast<RawDataFn>(originalRawData.load(std::memory_order_acquire));
    const UINT result = next ? next(input, command, data, size, header) : static_cast<UINT>(-1);
    if (result != static_cast<UINT>(-1) && active() && data && command == RID_INPUT)
        maskRaw(static_cast<RAWINPUT*>(data), result);
    return result;
}

inline UINT WINAPI rawBufferHook(PRAWINPUT data, PUINT size, UINT header) {
    const HookScope scope{reenteredRawBuffer};
    if (!scope.first) {
        const auto real = reinterpret_cast<RawBufferFn>(systemRawBuffer.load(std::memory_order_relaxed));
        return real ? real(data, size, header) : static_cast<UINT>(-1);
    }
    const auto next = reinterpret_cast<RawBufferFn>(originalRawBuffer.load(std::memory_order_acquire));
    const UINT count = next ? next(data, size, header) : static_cast<UINT>(-1);
    if (count == static_cast<UINT>(-1) || count == 0u || !active() || !data || !size || *size == 0u)
        return count;
    const UINT total = *size;
    size_t offset = 0;
    auto* bytes = reinterpret_cast<BYTE*>(data);
    for (UINT i = 0; i < count; ++i) {
        if (offset + sizeof(RAWINPUTHEADER) > total) break;
        auto* raw = reinterpret_cast<RAWINPUT*>(bytes + offset);
        const UINT item = raw->header.dwSize;
        if (item < sizeof(RAWINPUTHEADER) || item > 65536u || offset + item > total) break;
        maskRaw(raw, item);
        const size_t stride = (size_t(item) + 7u) & ~size_t(7u);
        if (stride < item || offset + stride > total) break;
        offset += stride;
    }
    return count;
}

inline void* hookFor(const char* name) {
    if (std::strcmp(name, "GetAsyncKeyState") == 0) return reinterpret_cast<void*>(&asyncHook);
    if (std::strcmp(name, "GetKeyState") == 0) return reinterpret_cast<void*>(&keyHook);
    if (std::strcmp(name, "GetKeyboardState") == 0) return reinterpret_cast<void*>(&stateHook);
    if (std::strcmp(name, "GetRawInputData") == 0) return reinterpret_cast<void*>(&rawDataHook);
    if (std::strcmp(name, "GetRawInputBuffer") == 0) return reinterpret_cast<void*>(&rawBufferHook);
    return nullptr;
}

inline std::atomic<void*>* originalFor(const char* name) {
    if (std::strcmp(name, "GetAsyncKeyState") == 0) return &originalAsync;
    if (std::strcmp(name, "GetKeyState") == 0) return &originalKey;
    if (std::strcmp(name, "GetKeyboardState") == 0) return &originalState;
    if (std::strcmp(name, "GetRawInputData") == 0) return &originalRawData;
    if (std::strcmp(name, "GetRawInputBuffer") == 0) return &originalRawBuffer;
    return nullptr;
}

inline int patchModule() {
    HMODULE module = GetModuleHandleW(nullptr);
    auto* base = reinterpret_cast<BYTE*>(module);
    if (!base || base[0] != 'M' || base[1] != 'Z') return 0;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 || dos->e_lfanew > 0x1000000) return 0;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;
    const size_t image = nt->OptionalHeader.SizeOfImage;
    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!image || dir.VirtualAddress == 0 || dir.Size == 0 || dir.VirtualAddress >= image) return 0;
    const BYTE* end = base + image;
    auto* desc = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress);
    int patched = 0;
    for (int d = 0; d < 4096 && desc->Name != 0 && desc->FirstThunk != 0; ++d, ++desc) {
        if (!desc->OriginalFirstThunk || desc->OriginalFirstThunk >= image || desc->FirstThunk >= image) continue;
        const auto* names = reinterpret_cast<const IMAGE_THUNK_DATA*>(base + desc->OriginalFirstThunk);
        auto* slots = reinterpret_cast<IMAGE_THUNK_DATA*>(base + desc->FirstThunk);
        for (int i = 0; i < 4096; ++i) {
            const auto* nameSlot = reinterpret_cast<const BYTE*>(&names[i]);
            auto* valueSlot = reinterpret_cast<BYTE*>(&slots[i]);
            if (nameSlot + sizeof(IMAGE_THUNK_DATA) > end || valueSlot + sizeof(IMAGE_THUNK_DATA) > end) break;
            const auto entry = names[i].u1.AddressOfData;
            if (!entry) break;
            if (IMAGE_SNAP_BY_ORDINAL(entry)) continue;
            if (entry < 2 || entry >= image) break;
            const auto* rawName = reinterpret_cast<const char*>(base + entry + 2);
            const size_t avail = image - size_t(entry + 2);
            const size_t limit = avail < 63u ? avail : 63u;
            char api[64]{};
            std::memcpy(api, rawName, limit);
            if (!std::memchr(api, '\0', limit)) continue;
            void* hook = hookFor(api);
            auto* original = originalFor(api);
            if (!hook || !original) continue;
            auto* place = reinterpret_cast<void**>(&slots[i].u1.Function);
            void* current = *place;
            if (!current || current == hook) continue;
            original->store(current, std::memory_order_release);
            DWORD old{};
            if (!VirtualProtect(place, sizeof(void*), PAGE_READWRITE, &old)) continue;
            *place = hook;
            DWORD ignored{};
            (void)VirtualProtect(place, sizeof(void*), old, &ignored);
            ++patched;
        }
    }
    return patched;
}

inline void resolveSystem() {
    const HMODULE user = GetModuleHandleW(L"user32.dll");
    if (!user) return;
    systemAsync.store(reinterpret_cast<void*>(GetProcAddress(user, "GetAsyncKeyState")), std::memory_order_relaxed);
    systemKey.store(reinterpret_cast<void*>(GetProcAddress(user, "GetKeyState")), std::memory_order_relaxed);
    systemState.store(reinterpret_cast<void*>(GetProcAddress(user, "GetKeyboardState")), std::memory_order_relaxed);
    systemRawData.store(reinterpret_cast<void*>(GetProcAddress(user, "GetRawInputData")), std::memory_order_relaxed);
    systemRawBuffer.store(reinterpret_cast<void*>(GetProcAddress(user, "GetRawInputBuffer")), std::memory_order_relaxed);
}

inline int install() {
    if (!enabled) return 0;
    resolveSystem();
    return patchModule();
}

inline void arm() {
    if (!enabled) return;
    until.store(GetTickCount64() + LAPSE_MS, std::memory_order_release);
}

inline void block(std::uint32_t what) {
    if (!enabled || !(what & KEYBOARD)) return;
    armed = true;
    until.store(GetTickCount64() + LAPSE_MS, std::memory_order_release);
}

inline void endTick() {
    if (!armed) until.store(0, std::memory_order_release);
    armed = false;
}
} // namespace inputBlock

inline void armInputBlock() {
    inputBlock::arm();
}

inline void blockGameInput(std::uint32_t what) {
    ::blockGameInput(what);
    inputBlock::block(what);
}
} // namespace runtime
