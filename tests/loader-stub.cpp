// 只供独立测试进程装载，禁止随 ASI 发布。仅记录注册次数，不执行游戏回调。
#include <Windows.h>
static int scripts{},keys{};
extern "C" {
void unusedApi() { RaiseException(0xE0000002,0,0,nullptr); }
void scriptRegister(HMODULE,void(*)()) { ++scripts; }
void scriptUnregister(HMODULE) { --scripts; }
void keyboardHandlerRegister(void*) { ++keys; }
void keyboardHandlerUnregister(void*) { --keys; }
__declspec(dllexport) int registrations() { return scripts*100+keys; }
#ifdef TEST_VISE
__declspec(dllexport) void vise_compat_vicehook_init() {}
__declspec(dllexport) void vise_compat_vicehook_get_stats() {}
#endif
}
