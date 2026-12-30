#include <Windows.h>
#include <cassert>
#include <cstdint>
#include <cstdio>

using U=std::uint32_t;
using Cell=std::uint64_t;
int originalHooks{}, originalCalls{};
void logLine(const char* message) { puts(message); }
void* getGameBase() { return reinterpret_cast<void*>(0x100000); }
U getGameVersion() { return 1794606036; }
int hookInstall(HMODULE,void*,void*,void**,const void*,int) { return ++originalHooks; }
void* scriptStatics(U id,U module) { return id==7 && !module ? getGameBase() : nullptr; }
BOOL scriptFunctionCall(U,U,const Cell*,int,Cell*,int) { ++originalCalls; return TRUE; }

#include "runtime/host.h"

Cell expectedRva{};
vise_status_t VISE_CALL registerMock(void*,const vise_hook_desc_v1* desc,vise_handle_t* out) {
    assert(desc->target_rva==expectedRva && desc->expected_len==1 && desc->expected[0]==0x55);
    *out={1,1};
    return VISE_OK;
}

void checkRouting() {
    BYTE prefix=0x55;
    const auto base=static_cast<BYTE*>(getGameBase());
    assert(runtime::hasModule(7,0));
    assert(!runtime::hasModule(8,0));
    assert(runtime::callScript(1,2,nullptr,0,nullptr,0));
    assert(runtime::installHook(nullptr,base,nullptr,nullptr,&prefix,1)==1);
    runtime::bridge=true;
    assert(!runtime::hasModule(7,0));
    assert(!runtime::callScript(1,2,nullptr,0,nullptr,0));
    assert(!runtime::installHook(nullptr,base,nullptr,nullptr,&prefix,1));
    vise_host_api_v1 host{};
    host.register_hook=registerMock;
    runtime::host=&host;
    // 覆盖展柜联动与珠宝拾取在 VISE 桥接下的相对地址转换。
    for (Cell rva : {0x41AA50,0x2324020,0x44D0A50,
        0x2dde670,0x2dde400,
        0x3eabd20,0x3eac0e0,0x3eabb70,0x3eae0f0,0x2ed9060,0x36ec7d0,0x2de0040,
        0x2ddfb90,0x2de1fd0,0x2fae020,0x2ddfea0,0x2de2460}) {
        expectedRva=rva;
        assert(runtime::installHook(nullptr,base+rva,nullptr,nullptr,&prefix,1)==1);
    }
    assert(originalCalls==1 && originalHooks==1);
    runtime::host=nullptr;
}

// 构造独立的测试数据，不访问游戏或实际脚本。
struct Region {
    std::array<BYTE,0x300> data{};
    Cell address() { return reinterpret_cast<Cell>(data.data()); }
    template<class T> void put(size_t at,T value) { std::memcpy(data.data()+at,&value,sizeof value); }
};
void checkContext() {
    Region thread,owner,root,shared,ride;
    story::Import imports[]={{root.address(),0,0,0},{shared.address(),story::SALON,0,0},
        {ride.address(),story::RIDE,0,0}};
    thread.put(8,owner.address());
    thread.put(0x10,BYTE{1});
    thread.put(0x20,root.address());
    owner.put(0x2B8,story::HOST);
    owner.put(0x2C0,root.address());
    root.put(0x144,3u);
    root.put(0x148,reinterpret_cast<Cell>(imports));
    shared.put(0x10,story::SALON);
    shared.put(0x24,0x07AF8090u);
    shared.put(0xF8,0x009D2547u);
    ride.put(0x10,story::RIDE);
    ride.put(0xF8,0x400000u);
    assert(story::resolve(thread.address(),0).program==root.address());
    assert(story::resolve(thread.address(),story::RIDE).program==ride.address());
    assert(story::resolve(thread.address(),story::SALON).program==shared.address());
    assert(!story::resolve(thread.address(),123).program);
    root.put(0x144,513u);
    assert(!story::resolve(thread.address(),story::RIDE).program);
    root.put(0x144,3u);
    owner.put(0x2B8,0u);
    assert(!story::resolve(thread.address(),story::SALON).program);
}

void mockEntry(void* thread,story::Function* fn,U count,const Cell* args,Cell* result,U returns) {
    assert(fn->program==100 && fn->offset==0x2698A4 && count==6 && returns==1);
    static_cast<BYTE*>(thread)[0x10]=BYTE(args[0]);
    if (!args[0]) RaiseException(0xE0000001,0,0,nullptr);
    *result=17;
}

void checkCall() {
    using namespace story;
    assert(supported(RIDE,0x2698A4,6,1) && supported(RIDE,0x3E54B3,2,1));
    assert(supported(SALON,0x85F4AE,2,1) && supported(SALON,0x78577E,2,0));
    assert(supported(SALON,0x78567D,2,0) && supported(SALON,0x13BDC4,3,0));
    assert(supported(SALON,0x87458E,3,0) && supported(SALON,0x13BE01,1,0));
    assert(!supported(SALON,0x2698A4,6,1) && !supported(RIDE,0x2698A4,5,1));
    Region thread;
    thread.data[0x10]=1;
    entry=mockEntry;
    for (Cell state : {2,3,0}) {
        stopped=false;
        Cell args[6]{state}, result{};
        const BOOL ok=invoke({thread.address(),100,0x400000},0x2698A4,args,6,&result,1);
        assert(thread.data[0x10]==1 && stopped==(state!=2));
        assert(bool(ok)==(state==2) && (!ok || result==17));
        if (stopped) assert(!runtime::callScript(RIDE,0x2698A4,args,6,&result,1));
    }
}

int main() {
    checkRouting();
    checkContext();
    checkCall();
    puts("Runtime compatibility tests passed");
}
