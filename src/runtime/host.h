#pragma once

#include "../vendor/vise.h"
#include "story-call.h"

namespace runtime {
inline const vise_host_api_v1* host{};
inline bool bridge{};

// 以实际提供导入的 DLL 为准，避免双框架共存时误把原版 ViceHook 当成兼容层。
inline bool hasBridge() {
    HMODULE dll{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&getGameBase),&dll)) return false;
    return dll && GetProcAddress(dll,"vise_compat_vicehook_init") &&
        GetProcAddress(dll,"vise_compat_vicehook_get_stats");
}

inline int installHook(HMODULE owner,void* target,void* callback,void** original,
                       const void* prefix,int bytes) {
    if (!bridge) return hookInstall(owner,target,callback,original,prefix,bytes);
    const auto base=reinterpret_cast<Cell>(getGameBase());
    const auto address=reinterpret_cast<Cell>(target);
    if (!host || !host->register_hook || !base || address<=base || !prefix ||
        bytes<=0 || bytes>int(VISE_HOOK_MAX_EXPECTED_BYTES)) {
        logLine("[LVT] VISE hook unavailable or invalid descriptor");
        return 0;
    }
    // 保留各功能原有的指令校验。VISE 在宿主关闭时按插件自动移除 Hook。
    const vise_hook_desc_v1 desc{sizeof(vise_hook_desc_v1),0,address-base,callback,original,
        static_cast<const BYTE*>(prefix),U(bytes),0};
    vise_handle_t handle{};
    const auto status=host->register_hook(host->ctx,&desc,&handle);
#ifndef LVT_DEV
    if (status==VISE_OK && handle.id) return 1;
#endif
    char line[112]{};
    std::snprintf(line,sizeof line,"[LVT] VISE hook rva=%llX status=%d handle=%u",
        desc.target_rva,int(status),handle.id);
    logLine(line);
    return status==VISE_OK && handle.id!=0 ? 1 : 0;
}

// 项目只需要确认当前线程模块可用，不向业务代码暴露静态区指针。
inline bool hasModule(U threadId,U module) {
    if (!bridge) return scriptStatics(threadId,module)!=nullptr;
    if (!threadId || !story::entry || story::stopped) return false;
    const bool found=story::current(module).program!=0;
#ifdef LVT_DEV
    // 仅开发构建追踪脚本模块状态切换。
    static int last[3]{-1,-1,-1};
    const int index=module==story::SALON ? 1 : module==story::RIDE ? 2 : 0;
    if (last[index]!=int(found)) {
        char line[96]{};
        std::snprintf(line,sizeof line,"[LVT] VISE story module=%08X ready=%d",module,int(found));
        logLine(line);
        last[index]=int(found);
    }
#endif
    return found;
}

inline BOOL callScript(U module,U offset,const Cell* args,int count,Cell* result,int returns) {
    if (!bridge) return scriptFunctionCall(module,offset,args,count,result,returns);
    if (!story::entry || story::stopped) return FALSE;
    if (!args || !result || !story::supported(module,offset,count,returns)) {
        logLine("[LVT] Refused unknown story call signature");
        return FALSE;
    }
    const auto ctx=story::current(module);
    if (!ctx.program || offset>=ctx.length) {
        logLine("[LVT] Story context changed or offset outside program");
        return FALSE;
    }
    return story::invoke(ctx,offset,args,count,result,returns);
}
}
#include "native-watch.h"
