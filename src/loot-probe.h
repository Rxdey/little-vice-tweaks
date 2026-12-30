#pragma once
#include "loot-capture.h"
#include "loot-bags.h"
#include "loot-transactions.h"

namespace lootProbe {
inline U hooks{};
inline Cell nextBag{};
inline void configure() {
    if (mode!=settings::current.jewelryMode) mode=settings::current.jewelryMode;
}
inline void step(Cell now) {
    if (!active) return;
    configure();
    // 切换设置不会中止已确认的拾取。没有交互、没有待入包物品时不访问库存。
    if (transactions::produced.load()!=transactions::consumed.load()) {
        shop::refreshAfter=now+100;
        transactions::advance(now);
    }
    if (expectedTask && now>taskExpiry) expectedTask=0;
    if (now>=nextBag && now>=shop::refreshAfter && now<shop::watchUntil.load() && (mode.load() || expectedTask.load())) {
        bags::snapshot(now);
        nextBag=now+300;
    }
}
inline void unload() {
    active=false;
    transactions::reportPending();
}
template<class Fn,size_t N>
inline void hook(const char* name,U offset,Fn callback,Fn& original,const BYTE (&prefix)[N]) {
    const int status=runtime::installHook(caseLink::owner,reinterpret_cast<void*>(caseLink::base+offset),
        reinterpret_cast<void*>(callback),reinterpret_cast<void**>(&original),prefix,int(N));
    if (status>0 && original) ++hooks;
    else line("Hook %s unavailable status=%d",name,status);
}
inline bool install(HMODULE module) {
    using namespace transactions;
    if (!caseLink::base || !caseLink::group::playerSlot || getGameVersion()!=1794606036 ||
        !bags::supported() || !nativeExists(CREATE_NATIVE)) {
        line("Inventory API or game version unavailable");
        return false;
    }
    constexpr BYTE FRAME_28[]={0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x83,0xec,0x28};
    constexpr BYTE FRAME_58[]={0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x83,0xec,0x58};
    if (!caseLink::group::matches(0x2ddfda0,FRAME_28)) return false;
    shop::primary=reinterpret_cast<shop::Primary>(caseLink::base+0x2ddfda0);
    hook("create",0x3eabd20,create,originalCreate,
        {0x41,0x57,0x41,0x56,0x56,0x57,0x55,0x53,0x48,0x83,0xec,0x28,0x89,0xcf});
    hook("route",0x3eac0e0,route,originalRoute,
        {0x56,0x57,0x53,0x48,0x81,0xec,0xb0,0,0,0,0x48,0x89,0xd7,0x89,0xcb});
    hook("cancel",0x3eabb70,cancel,originalCancel,
        {0x56,0x53,0x48,0x83,0xec,0x28,0x89,0xce,0xe8,0x33,0x56,0xa6,0xfd,0x89,0xc3});
    hook("commit",0x3eae0f0,commit,originalCommit,
        {0x56,0x57,0x53,0x48,0x83,0xec,0x30,0x89,0xce,0xe8,0xb2,0x30,0xa6,0xfd});
    hook("txadd",0x2ed9060,addTx,originalTxAdd,
        {0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xec,0x58,0x44,0x88,0x44,0x24,0x27,0x48,0x89,0xce});
    hook("shopStart",0x36ec7d0,shop::start,shop::originalStart,
        {0x41,0x57,0x41,0x56,0x56,0x57,0x53,0x48,0x81,0xec,0x70,0x01,0,0});
    hook("shopAdvance",0x2de0040,shop::advanceGroup,shop::originalAdvance,
        {0x56,0x57,0x53,0x48,0x83,0xec,0x20,0x8b,0xb9,0xf0,0x01,0,0,0x48,0x89,0xce});
    hook("dispatch",0x2ddfb90,dispatch,originalDispatch,FRAME_58);
    hook("state",0x2de1fd0,state,originalState,
        {0x56,0x57,0x48,0x83,0xec,0x28,0x39,0x91,0xc0,0,0,0,0x75,0x07});
    hook("build",0x2fae020,build,originalBuild,FRAME_28);
    hook("group",0x2ddfea0,group,originalGroup,FRAME_28);
    hook("plan",0x2de2460,countGroups,originalCount,
            {0x56,0x57,0x53,0x48,0x83,0xec,0x20,0x48,0x89,0xce,0xe8,0x01,0xd6,0xff,0xff});
    if (hooks!=12) return false;
    configure();
    unloadHandlerRegister(module,unload);
    active=true;
    line("Ready mode=%d",mode.load());
    return true;
}
}
