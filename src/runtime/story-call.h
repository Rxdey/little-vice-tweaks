#pragma once

#include "story-context.h"
#include <cstring>
#include <cstdio>

namespace story {
struct Function {
    U offset, padding;
    Cell program;
};
using Entry=void (*)(void*,Function*,U,const Cell*,Cell*,U);
inline bool stopped{};
inline Entry entry{};

// 仅限项目已使用的固定函数及参数布局。
inline bool supported(U module,U offset,int args,int results) {
    if (module==RIDE && results==1)
        return (offset==0x2698A4 && args==6) || (offset==0x3E54B3 && args==2);
    if (module!=SALON) return false;
    switch (offset) {
    case 0x85F4AE: return args==2 && results==1;
    case 0x78577E: case 0x78567D: return args==2 && results==0;
    case 0x13BDC4: case 0x87458E: return args==3 && results==0;
    case 0x13BE01: return args==1 && results==0;
    default: return false;
    }
}

inline void initialize() {
    entry=nullptr;
    constexpr std::array<BYTE,21> PREFIX{0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x55,0x53,
        0x48,0x83,0xEC,0x30,0x48,0x8B,0x41,0x08,0x48,0x89,0xCE};
    const auto base=reinterpret_cast<Cell>(getGameBase());
    if (base && getGameVersion()==BUILD &&
        read<std::array<BYTE,21>>(base+0x3DE1F10)==PREFIX) {
        entry=reinterpret_cast<Entry>(base+0x3DE1F10);
        logLine("[LVT] VISE story entry verified");
    } else logLine("[LVT] VISE story entry mismatch: ride and salon calls disabled");
}

// 即使游戏函数抛出结构化异常也要恢复原线程状态。未正常返回时本次运行不再尝试。
inline BOOL invoke(Context ctx,U offset,const Cell* args,int count,Cell* result,int returns) {
    if (!entry || stopped) return FALSE;
    Function function{offset,0,ctx.program};
    auto* state=reinterpret_cast<volatile BYTE*>(ctx.thread+0x10);
    DWORD fault{};
    BYTE completed{};
    __try {
        const BYTE before=*state;
        if (before!=1) return FALSE;
        __try {
            entry(reinterpret_cast<void*>(ctx.thread),&function,U(count),args,result,U(returns));
            completed=*state;
        } __finally {
            *state=before;
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        fault=GetExceptionCode();
    }
    if (!fault && completed==2) return TRUE;
    stopped=true;
    char line[144]{};
    std::snprintf(line,sizeof line,"[LVT] story call %08X failed state=%u exception=%08lX; disabled until restart",
        offset,unsigned(completed),fault);
    logLine(line);
    return FALSE;
}
}
