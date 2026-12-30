#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <intrin.h>

namespace caseLink {
inline HMODULE owner{};
inline Cell base{};
inline U ready{};
// 0 表示联动关闭。每次开启分配新代次，旧触发和未执行队列随之失效。
inline std::atomic<U> session{};
inline U generation{};
inline std::atomic<bool> faulted{};
inline Cell (*originalImpact)(Cell,Cell,Cell,Cell,float){};
inline Cell (*originalEvent)(Cell,Cell,U){};

inline bool copyData(Cell address, void* dst, size_t bytes, U& error) {
    SIZE_T read{};
    if (ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(address), dst, bytes, &read)
        && read==bytes) return true;
    error=GetLastError();
    if (!error) error=ERROR_PARTIAL_COPY;
    return false;
}

// 只在异常和状态切换时写游戏日志，正常联动不刷日志。
inline void reportLine(const char* format, ...) {
    char text[256]{};
    va_list args;
    va_start(args, format);
    std::vsnprintf(text, sizeof text, format, args);
    va_end(args);
    logLine(text);
}
}
#include "case-link-group.h"
#include "case-link-queue.h"
namespace caseLink {
// 原版受击回调：先执行原版，再把同组展柜交给脚本线程逐个击碎。
inline Cell impact(Cell self,Cell actor,Cell pos,Cell extra,float amount) {
    const U token=session.load();
    group::Cabinet src{};
    U error{};
    const bool matched=token && group::consume(token,self,actor);
    const bool start=matched && group::readCabinet(self,src,error) && !src.state;
    const Cell result=originalImpact(self,actor,pos,extra,amount);
    if (start) group::run(token,self,actor,extra,amount);
    return result;
}
inline Cell eventAction(Cell self,Cell actor,U code) {
    group::action(session.load(),self,actor,code);
    return originalEvent(self,actor,code);
}

template<class Fn, size_t N>
inline void watch(const char* name,U rva,Fn callback,Fn& original,const BYTE (&prefix)[N]) {
    if (original) return;
    const int status=runtime::installHook(owner,reinterpret_cast<void*>(base+rva),
        reinterpret_cast<void*>(callback),reinterpret_cast<void**>(&original),prefix,int(N));
    if (status>0 && original) ++ready;
    else reportLine("[CaseLink] Hook %s unavailable status=%d",name,status);
}

inline void install(HMODULE module) {
    owner=module;
    if (getGameVersion()!=1794606036) {
        reportLine("[CaseLink] Unsupported game build %u, link disabled",getGameVersion());
        return;
    }
    base=reinterpret_cast<Cell>(getGameBase());
    if (!owner || !base) {
        reportLine("[CaseLink] Missing module or game base, link disabled");
        return;
    }
    watch("impact",0x2dde670,impact,originalImpact,
        {0x41,0x56,0x56,0x57,0x55,0x53,0x48,0x83,0xec,0x50,0xc5,0xf8,0x29,0x74,0x24,0x40});
    watch("event",0x2dde400,eventAction,originalEvent,
        {0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xec,0x28,0x44,0x89,0xc6,0x48,0x89,0xd7});
    group::bindPhysics();
    queue::reset();
    Cell resolver{},handler{};
    U error{};
    if (copyData(base+group::TABLE+0x238,&resolver,sizeof resolver,error) &&
        copyData(base+group::TABLE+0x120,&handler,sizeof handler,error) &&
        resolver==base+group::RESOLVE && handler==base+0x2dde670)
        group::resolve=reinterpret_cast<group::Resolve>(resolver);
    else {
        group::resolve=nullptr;
        reportLine("[CaseLink] Unexpected vtable resolver=%llX handler=%llX err=%u",resolver,handler,error);
    }
    reportLine("[CaseLink] Hooks %u/2, link=%d, queue=%d",
        ready,int(group::enabled() && queue::registry),int(queue::registry!=0));
}

inline void clear() {
    queue::batch={};
    AcquireSRWLockExclusive(&group::lock);
    group::trigger={};
    group::waiting=false;
    ReleaseSRWLockExclusive(&group::lock);
}
inline void unload() {
    session=0;
    clear();
}

// 每帧在脚本线程执行：同步菜单开关与间隔，把工作线程采集的同组展柜排入队列。
inline void step(Cell now) {
    if (settings::current.caseLinkEnabled) {
        if (!session.load()) {
            if (!++generation) ++generation;
            session=generation;
        }
    } else if (session.load()) {
        session=0;
        clear();
    }
    queue::interval=Cell(settings::current.caseInterval);
    group::Report report{};
    if (group::drain(report)) queue::schedule(report);
    queue::step(now);
}
}
