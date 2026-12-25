#include <Windows.h>
#include <cassert>
#include <cstring>
#include <cstdio>
#include "vendor/vise.h"

template<typename T>
T symbol(HMODULE module,const char* name) {
    auto address=GetProcAddress(module,name);
    assert(address);
    T result{};
    static_assert(sizeof(result)==sizeof(address));
    std::memcpy(&result,&address,sizeof(result));
    return result;
}

int main(int argc,char* argv[]) {
    assert(argc==3);
    const bool bridge=std::strcmp(argv[1],"vise")==0;
    HMODULE dll=LoadLibraryW(L"ViceHook.dll");
    assert(dll);
    auto counts=symbol<int(*)()>(dll,"registrations");
    HMODULE plugin=LoadLibraryA(argv[2]);
    assert(plugin && counts()==(bridge ? 0 : 101));
    auto init=symbol<vise_plugin_entry_fn>(plugin,"vise_plugin_init");
    auto stop=symbol<vise_plugin_shutdown_fn>(plugin,"vise_plugin_shutdown");
    vise_host_api_v1 host{};
    vise_plugin_info_v1 info{};
    host.size=sizeof(host);
    host.abi_major=1;
    host.abi_minor=7;
    assert(init(&host,&info)==VISE_ERR_ABI_MISMATCH);
    host.abi_minor=bridge ? 10 : 8;
    // VISE 风格：真实 VISE 传入零初始化结构体，size 和 ABI 由插件写回。
    vise_plugin_info_v1 zero{};
    assert(init(&host,&zero)==VISE_OK && counts()==101);
    assert(zero.size==sizeof(zero) && zero.abi_major==VISE_ABI_MAJOR && zero.abi_minor==VISE_ABI_MINOR);
    if (bridge) {
        assert(init(&host,&zero)==VISE_ERR_ALREADY_REGISTERED && counts()==101);
        stop(&host);
        assert(!counts());
    }
    // ViceHook 风格：ViceHook 调用前已预填 size 和 ABI。
    vise_plugin_info_v1 prefilled{sizeof(prefilled),VISE_ABI_MAJOR,VISE_ABI_MINOR,{},{},{}};
    assert(init(&host,&prefilled)==VISE_OK && counts()==101);
    assert(prefilled.size==sizeof(prefilled) && prefilled.abi_major==VISE_ABI_MAJOR);
    if (bridge) {
        stop(&host);
        assert(!counts());
    }
    assert(FreeLibrary(plugin));
    assert(!counts());
    std::printf("%s loader test passed\n",argv[1]);
}
