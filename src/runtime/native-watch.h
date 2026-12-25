#pragma once

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>

// VISE 兼容层的 nativeWatch 会钩住脚本解释器的所有 native 调用，且每次调用都要查表并加全局锁；
// ITEMDATABASE、UIAPPS 这类高频 native 被监听后开销很大。VISE 模式下改为从 VISE 自带的原版
// native 表（profiles/natives.<build>.json）查出处理器 RVA，再用原生 register_hook 逐个钩住。
namespace runtime {
using WatchCallback = void (*)(Cell, const Cell*, int, const Cell*);
extern "C" __declspec(dllimport) BOOL nativeWatch(Cell, WatchCallback);

namespace watch_detail {
constexpr size_t MAX_WATCHES = 24;
struct Slot {
    Cell hash{};
    WatchCallback watcher{};
    void* original{};
};
inline Slot slots[MAX_WATCHES]{};
inline size_t used{};

// 与 VISE 核心的 Gta6NativeCallCtx 布局一致。
struct Frame {
    Cell* args;
    Cell* result;
    int argCount;
    int reserved;
};
using Handler = void (*)(Frame*);

inline bool profileRva(Cell hash, unsigned long long& rva) {
    static std::string content;
    if (content.empty()) {
        wchar_t path[MAX_PATH]{};
        HMODULE core = GetModuleHandleW(L"vise_core.dll");
        if (!core) core = GetModuleHandleW(nullptr);
        const DWORD n = core ? GetModuleFileNameW(core, path, MAX_PATH) : 0;
        if (!n || n >= MAX_PATH) return false;
        if (auto* slash = wcsrchr(path, L'\\')) slash[1] = 0;
        std::wstring file = path;
        file += L"profiles\\natives.1.0.2.1.json";
        const HANDLE handle = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle == INVALID_HANDLE_VALUE) return false;
        LARGE_INTEGER size{};
        if (GetFileSizeEx(handle, &size) && size.QuadPart > 0 && size.QuadPart < 32 * 1024 * 1024) {
            std::string data(size_t(size.QuadPart), '\0');
            DWORD read{};
            if (ReadFile(handle, data.data(), DWORD(data.size()), &read, nullptr) && read == data.size())
                content = std::move(data);
        }
        CloseHandle(handle);
    }
    if (content.empty()) return false;
    char key[32]{};
    std::snprintf(key, sizeof key, "\"0x%016llX\"", static_cast<unsigned long long>(hash));
    const size_t at = content.find(key);
    if (at == std::string::npos) return false;
    const size_t rvaAt = content.find("\"rva\"", at + std::strlen(key));
    if (rvaAt == std::string::npos || rvaAt - at > 512) return false;
    const size_t hexAt = content.find("0x", rvaAt);
    if (hexAt == std::string::npos || hexAt - rvaAt > 32) return false;
    unsigned long long value{};
    size_t digits{};
    for (size_t i = hexAt + 2; i < content.size() && digits < 16; ++i) {
        const char c = content[i];
        unsigned digit{};
        if (c >= '0' && c <= '9') digit = unsigned(c - '0');
        else if (c >= 'A' && c <= 'F') digit = unsigned(c - 'A' + 10);
        else if (c >= 'a' && c <= 'f') digit = unsigned(c - 'a' + 10);
        else break;
        value = (value << 4) | digit;
        ++digits;
    }
    if (!digits) return false;
    rva = value;
    return true;
}

template<size_t I>
void VISE_CALL thunk(Frame* frame) {
    Slot& slot = slots[I];
    if (slot.original) reinterpret_cast<Handler>(slot.original)(frame);
    if (!frame || !slot.watcher || frame->argCount < 0) return;
    if (!frame->args && frame->argCount > 0) return;
    Cell zero{};
    const Cell* ret = frame->result ? frame->result : &zero;
    const int argc = std::min(frame->argCount, 32);
    __try { slot.watcher(slot.hash, frame->args, argc, ret); }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

template<size_t... I>
std::array<void*, sizeof...(I)> makeThunks(std::index_sequence<I...>) {
    return {reinterpret_cast<void*>(&thunk<I>)...};
}
inline const std::array<void*, MAX_WATCHES> thunks = makeThunks(std::make_index_sequence<MAX_WATCHES>{});
} // namespace watch_detail

inline BOOL watchNative(Cell hash, WatchCallback watcher) {
    if (!bridge || !host || !host->register_hook)
        return nativeWatch(hash, watcher);
    if (!watcher || watch_detail::used >= watch_detail::MAX_WATCHES) return FALSE;
    watch_detail::Slot& slot = watch_detail::slots[watch_detail::used];
    slot = {hash, watcher, nullptr};
    unsigned long long rva{};
    if (!watch_detail::profileRva(hash, rva)) {
        char line[112]{};
        std::snprintf(line, sizeof line, "[LVT] VISE native watch not in profile: %016llX",
            static_cast<unsigned long long>(hash));
        logLine(line);
        slot = {};
        return FALSE;
    }
    vise_hook_desc_v1 desc{};
    desc.size = sizeof(desc);
    desc.target_rva = rva;
    desc.detour = watch_detail::thunks[watch_detail::used];
    desc.original = &slot.original;
    vise_handle_t handle{};
    const auto status = host->register_hook(host->ctx, &desc, &handle);
    if (status != VISE_OK || handle.id == 0) {
        char line[144]{};
        std::snprintf(line, sizeof line, "[LVT] VISE native watch failed hash=%016llX rva=%llX status=%d",
            static_cast<unsigned long long>(hash), rva, int(status));
        logLine(line);
        slot = {};
        return FALSE;
    }
    ++watch_detail::used;
    return TRUE;
}
}
