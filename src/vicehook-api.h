#pragma once

#include <Windows.h>
#include <cstdint>

// 使用 ViceHook 的公开 C ABI；只声明本项目使用的接口。
extern "C" {
__declspec(dllimport) BOOL memRead(const void*, void*, size_t);
__declspec(dllimport) int hookInstall(HMODULE, void*, void*, void**, const void*, int);
__declspec(dllimport) void unloadHandlerRegister(HMODULE, void (*)());
__declspec(dllimport) void blockGameInput(std::uint32_t what);
__declspec(dllimport) void drawRect(float x, float y, float width, float height, std::uint32_t color);
__declspec(dllimport) void drawText(const char* text, float x, float y, float size, std::uint32_t color, int align);
__declspec(dllimport) void scriptRegister(HMODULE module, void (*entry)());
__declspec(dllimport) void scriptUnregister(HMODULE module);
__declspec(dllimport) void scriptWait(DWORD milliseconds);
__declspec(dllimport) void* scriptStatics(std::uint32_t threadId, std::uint32_t module);
__declspec(dllimport) BOOL scriptFunctionCall(std::uint32_t program, std::uint32_t offset,
    const std::uint64_t* args, int argc, std::uint64_t* result, int retc);

using KeyboardHandler = void (*)(
    DWORD key, WORD repeats, BYTE scanCode, BOOL extended, BOOL alt, BOOL wasDown, BOOL isUp);
__declspec(dllimport) void keyboardHandlerRegister(KeyboardHandler handler);
__declspec(dllimport) void keyboardHandlerUnregister(KeyboardHandler handler);

__declspec(dllimport) void nativeInit(std::uint64_t id);
__declspec(dllimport) void nativePush64(std::uint64_t cell);
__declspec(dllimport) std::uint64_t* nativeCall();
__declspec(dllimport) BOOL nativeExists(std::uint64_t id);

__declspec(dllimport) std::uint32_t getGameVersion();
__declspec(dllimport) void* getGameBase();
__declspec(dllimport) void logLine(const char* utf8);
__declspec(dllimport) void showNotification(const char* utf8);
__declspec(dllimport) BOOL textLabelSet(std::uint32_t label, const char* text);
__declspec(dllimport) void textLabelClear(std::uint32_t label);
__declspec(dllimport) int textLabelGet(std::uint32_t label, char* out, int cap);
}

using Cell = std::uint64_t;
using U = std::uint32_t;
// ViceHook 0.20.0 的回调来自游戏工作线程，仅复制参数，不执行游戏调用。
using Watcher = void (*)(Cell, const Cell*, int, const Cell*);
extern "C" __declspec(dllimport) BOOL nativeWatch(Cell, Watcher);
struct VhPad {
    WORD buttons;
    BYTE leftTrigger, rightTrigger;
    SHORT thumbLX, thumbLY, thumbRX, thumbRY;
};
static_assert(sizeof(VhPad) == 12);
extern "C" {
__declspec(dllimport) BOOL getPadState(VhPad*);
__declspec(dllimport) int getPadKind();
__declspec(dllimport) void drawPoly(const float*, int, U);
__declspec(dllimport) void drawLine(float, float, float, float, float, U);
}
